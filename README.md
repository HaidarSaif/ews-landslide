# ⚠️ EWS Landslide

## 📖 Deskripsi Proyek
EWS (Early Warning System) Landslide adalah proyek penelitian kolaboratif bersama pakar akademis Universitas Negeri Yogyakarta (UNY). Sistem ini dirancang untuk mendeteksi potensi tanah longsor sejak dini dan memberikan peringatan cepat kepada warga sekitar lokasi rawan bencana.

Sistem memadukan pembacaan dari sensor *gyro-accelerometer* (untuk mendeteksi pergerakan/kemiringan tanah) dan sensor kelembapan tanah. Data sensor diolah menggunakan metode *Fuzzy Logic* untuk menghasilkan keputusan tingkat peringatan bahaya yang akurat. 

**Fitur Utama:**
*   Pengolahan keputusan multi-sensor menggunakan *Fuzzy Logic*.
*   Pelaporan titik koordinat lokasi rawan menggunakan GPS.
*   Komunikasi nirkabel berbasis *Mesh Network* untuk area minim sinyal.
*   Ditenagai penuh oleh sistem surya (Mini PLTS).
*   Visualisasi data melalui *dashboard* web interaktif.

## 🚀 Teknologi yang Digunakan
*   **Hardware:** ESP32, Modul GPS, Sensor MPU6050, Sensor Kelembapan Tanah, Mini PLTS.
*   **Software:** C++, Algoritma Fuzzy Logic, HTML, JavaScript, CSS.

## 📂 Struktur Direktori
*   `/microcontroller` - Berisi *source code* (C++) untuk akuisisi data sensor dan *fuzzy logic*.
*   `/web_app` - Berisi kode antarmuka *dashboard* pemantauan bencana.
*   `/documentation` - Berisi dokumentasi riset.
