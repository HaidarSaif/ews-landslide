#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

#include <time.h>

#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <MadgwickAHRS.h>

#include <TinyGPS++.h>
#include <HardwareSerial.h>

#include <EEPROM.h>

// === KONFIGURASI FIREBASE ===
#define API_KEY "API_KEY"
#define DATABASE_URL "URL"

#define SENSOR_PIN 33
#define BUTTON_PIN 12
#define BUZZER_PIN 13

#define EEPROM_SIZE 64

#define ADDR_DRY 0   // int (2 byte)
#define ADDR_WET 4   // int (2 byte)
#define ADDR_FLAG 8  // byte penanda sudah kalibrasi

int dryPoint = 3000;
int wetPoint = 1500;

bool lastButtonState = HIGH;
unsigned long lastDebounce = 0;
bool isCalibrating = false;

// === WIFI ===
const char* ssid = "AgriMesh";
const char* password = "12349876";

// === MPU ===
Adafruit_MPU6050 mpu;
Madgwick filter;
unsigned long microsPerReading, microsPrevious;

// === FIREBASE OBJECTS ===
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

bool signupOK = false;

unsigned long lastSend = 0;
unsigned long readMoist = 0;

unsigned long lastVibraTime = 0;
bool vibraActive = false;
bool vibraEvent = false;

float moist, vibra;
float prev_ax = 0, prev_ay = 0;

int dangerLevel = 0;
int lastDangerLevel = -1;  // untuk deteksi perubahan status

enum CalibState {
  CALIB_IDLE,
  CALIB_DRY_WAIT,
  CALIB_WET_WAIT
};

CalibState calibState = CALIB_IDLE;

// === NTP Server ===
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 7 * 3600;  // WIB
const int daylightOffset_sec = 0;
bool timeSynced = false;
double gpsLat = 0.0;
double gpsLng = 0.0;
int gpsSats = 0;
bool gpsValid = false;

TinyGPSPlus gps;
HardwareSerial gpsSerial(2);  // UART2

void setup() {
  Serial.begin(115200);

  // RX = GPIO16, TX = GPIO17
  gpsSerial.begin(9600, SERIAL_8N1, 16, 17);

  EEPROM.begin(EEPROM_SIZE);
  loadCalibration();

  pinMode(BUTTON_PIN, INPUT_PULLUP);  // Tombol terhubung ke GND
  pinMode(BUZZER_PIN, OUTPUT);

  // Inisialisasi MPU6050
  if (!mpu.begin()) {
    Serial.println("MPU6050 tidak terdeteksi!");
    while (1)
      ;
  }
  Serial.println("MPU6050 terdeteksi!");

  // Konfigurasi Rentang Sensor
  mpu.setAccelerometerRange(MPU6050_RANGE_2_G);
  mpu.setGyroRange(MPU6050_RANGE_250_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  // === WIFI ===
  WiFi.begin(ssid, password);
  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 30) {
    delay(500);
    Serial.print(".");
    tries++;
  }

  // === NTP ===
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    Serial.println("NTP time synced");
  } else {
    Serial.println("NTP failed");
  }

  // === FIREBASE ===
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  if (Firebase.signUp(&config, &auth, "", "")) {
    signupOK = true;
    Serial.printf("Berhasil konek firebase");
  } else {
    Serial.printf("Signup error: %s\n", config.signer.signupError.message.c_str());
  }

  config.token_status_callback = tokenStatusCallback;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  // Mulai Filter Madgwick
  filter.begin(25);  // 25 Hz

  // Waktu per bacaan (untuk frekuensi 25 Hz)
  microsPerReading = 1000000 / 25;
  microsPrevious = micros();
  beep(100);
  delay(100);
  beep(100);
}

void loop() {
  handleButton();
  updateGPS();

  if (!timeSynced) {
    checkTimeSync();
    delay(200);  // kecil & aman
    return;      // STOP loop sampai waktu siap
  }

  unsigned long microsNow = micros();
  if (microsNow - microsPrevious >= microsPerReading) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    // Ambil data akselerometer dalam satuan g
    float ax = a.acceleration.x / 9.81;
    float ay = a.acceleration.y / 9.81;

    // Ambil data gyroscope dalam satuan derajat per detik
    float gx = g.gyro.x * 180 / PI;
    float gy = g.gyro.y * 180 / PI;

    // Update Filter Madgwick (hanya X dan Y)
    filter.updateIMU(gx, gy, 0, ax, ay, 0);

    // Hitung perubahan akselerasi untuk mendeteksi getaran
    float delta_ax = abs(ax - prev_ax);
    float delta_ay = abs(ay - prev_ay);

    // Simpan nilai sebelumnya
    prev_ax = ax;
    prev_ay = ay;

    const float vibraLow = 0.01;  // Batas getaran low
    const float vibraMed = 0.10;  // Batas getaran low
    const float vibraHi = 0.20;   // Batas getaran low

    if (delta_ax < vibraLow && delta_ay < vibraLow) vibra = 0;
    else if (delta_ax <= vibraMed || delta_ay <= vibraMed) vibra = 1;
    else if (delta_ax <= vibraHi || delta_ay <= vibraHi) vibra = 2;
    else vibra = 3;

    dangerLevel = classifyDanger(moist, vibra);

    unsigned long now = millis();

    // Jika getaran terdeteksi
    if (vibra > 0) {
      sendData();           // kirim setiap event vibra
      lastVibraTime = now;  // reset timer
      vibraActive = true;
      vibraEvent = true;
    }

    // Jika getaran sudah berhenti selama 2 detik
    if (vibraActive && vibra == 0 && (now - lastVibraTime >= 2000)) {
      sendData();           // kirim status normal
      vibraActive = false;  // reset status
    }

    // Perbarui waktu terakhir
    microsPrevious = microsPrevious + microsPerReading;
  }
  if (millis() - readMoist > 300) {
    readMoist = millis();
    moist = readMoistPercent();
    Serial.println("moist: " + String(moist));
  }
}

void sendData() {
  if (isCalibrating) return;
  if (!timeSynced) return;

  dangerLevel = classifyDanger(moist, vibra);

  bool statusChanged = (dangerLevel != lastDangerLevel);

  // kirim hanya jika status berubah
  if (!statusChanged && !vibraEvent) return;

  lastDangerLevel = dangerLevel;
  vibraEvent = false;

  FirebaseJson json;
  json.set("moistValue", moist);
  json.set("vibraValue", vibra);
  json.set("dangerLevel", dangerLevel);
  json.set("timestamp", getTimestamp());

  if (gpsValid) {
    json.set("gps/lat", gpsLat);
    json.set("gps/lng", gpsLng);
    json.set("gps/sat", gpsSats);
  } else {
    json.set("gps/status", "NO_FIX");
  }

  if (Firebase.RTDB.setJSON(&fbdo, "/ESP32_UART_Data/ConnectionTest", &json)) {
    Serial.println("Firebase connected & data sent");
  } else {
    Serial.println("Error: " + fbdo.errorReason());
  }
}


void handleButton() {
  bool current = digitalRead(BUTTON_PIN);

  if (lastButtonState == HIGH && current == LOW) {
    onButtonPressed();
    delay(50);  // debounce kecil
  }

  lastButtonState = current;
}

void onButtonPressed() {
  int adc = analogRead(SENSOR_PIN);

  switch (calibState) {

    case CALIB_IDLE:
      isCalibrating = true;
      dryPoint = adc;
      beep(200);
      Serial.println("Dry calibration stored");
      calibState = CALIB_DRY_WAIT;
      break;

    case CALIB_DRY_WAIT:
      wetPoint = adc;
      saveCalibrationToEEPROM();
      beep(1000);  // beep panjang
      isCalibrating = false;
      Serial.println("Wet calibration stored");
      calibState = CALIB_IDLE;
      break;
  }
}

void beep(unsigned long duration) {
  digitalWrite(BUZZER_PIN, HIGH);
  delay(duration);
  digitalWrite(BUZZER_PIN, LOW);
}

void checkTimeSync() {
  struct tm timeinfo;
  if (getLocalTime(&timeinfo) && timeinfo.tm_year > 120) {
    timeSynced = true;
    Serial.println("Time synced & valid");
  }
}

void updateGPS() {
  while (gpsSerial.available()) {
    gps.encode(gpsSerial.read());
  }

  if (gps.location.isValid()) {
    gpsLat = gps.location.lat();
    gpsLng = gps.location.lng();
    gpsValid = true;
  }

  if (gps.satellites.isValid()) {
    gpsSats = gps.satellites.value();
  }
}

void saveCalibrationToEEPROM() {
  EEPROM.put(ADDR_DRY, dryPoint);
  EEPROM.put(ADDR_WET, wetPoint);
  EEPROM.write(ADDR_FLAG, 0xA5);  // tanda valid
  EEPROM.commit();

  Serial.println("Kalibrasi disimpan ke EEPROM");
  Serial.print("Dry: ");
  Serial.println(dryPoint);
  Serial.print("Wet: ");
  Serial.println(wetPoint);
}

void loadCalibration() {
  byte flag = EEPROM.read(ADDR_FLAG);

  if (flag == 0xA5) {
    EEPROM.get(ADDR_DRY, dryPoint);
    EEPROM.get(ADDR_WET, wetPoint);

    Serial.println("Kalibrasi dibaca dari EEPROM");
    Serial.print("Dry: ");
    Serial.println(dryPoint);
    Serial.print("Wet: ");
    Serial.println(wetPoint);
  } else {
    Serial.println("EEPROM kosong, pakai default");
  }
}

String getTimestamp() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return "NTP_NOT_READY";

  char buffer[25];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buffer);
}

int readMoistPercent() {
  int raw = analogRead(SENSOR_PIN);
  int percent = map(raw, wetPoint, dryPoint, 100, 0);
  return constrain(percent, 0, 100);
}

int classifyDanger(float moist, int vibra) {

  // RULE BASE PRIORITAS TERTINGGI
  if (vibra == 3) {
    return 3;  // BAHAYA
  }

  if (moist >= 80 && vibra >= 2) {
    return 3;  // BAHAYA
  }

  if (moist >= 65 && vibra >= 1) {
    return 2;  // SIAGA
  }

  if (moist >= 50 && vibra == 0) {
    return 1;  // WASPADA
  }

  return 0;  // NORMAL
}