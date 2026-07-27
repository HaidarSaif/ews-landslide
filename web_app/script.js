// 🔥 Firebase Config
const firebaseConfig = {
  apiKey: "API_KEY",
  authDomain: "PROJECT_ID",
  databaseURL: "URL",
  projectId: "PROJECT_ID"
};

firebase.initializeApp(firebaseConfig);
const db = firebase.database();

// 🔗 Referensi data
const dataRef = db.ref("landslide");

// 📡 Listener realtime
dataRef.on("value", snapshot => {
  const data = snapshot.val();
  if (!data) return;

  document.getElementById("moisture").innerText = data.moisture + " %";
  document.getElementById("vibration").innerText = data.vibration ? "TERDETEKSI" : "NORMAL";

  const dangerText = document.getElementById("danger");
  const dangerBox = document.getElementById("dangerBox");

  // Mapping level bahaya
  if (data.danger_level === 0) {
    dangerText.innerText = "AMAN";
    dangerBox.className = "card safe";
  } 
  else if (data.danger_level === 1) {
    dangerText.innerText = "WASPADA";
    dangerBox.className = "card warn";
  } 
  else {
    dangerText.innerText = "BAHAYA";
    dangerBox.className = "card alert";
  }

  // Timestamp
  const time = new Date(data.timestamp * 1000);
  document.getElementById("time").innerText =
    "Update: " + time.toLocaleString("id-ID");
});
