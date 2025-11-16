#include <TinyGPSPlus.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>

// ----------------------------------------------------
// PIN DEFINITIONS
// ----------------------------------------------------
#define BUTTON_PIN 14
#define GPS_RX 16
#define GPS_TX 17
#define GSM_RX 26
#define GSM_TX 27

// ----------------------------------------------------
// OBJECTS
// ----------------------------------------------------
TinyGPSPlus gps;
HardwareSerial gpsSerial(2);   // UART2 = GPS
HardwareSerial sim900(1);      // UART1 = GSM
Preferences prefs;

// WiFi Credentials
const char* ssid = "realme 6i";
const char* password = "12345678";

// Supabase Credentials
const char* SUPABASE_URL = "https://uymnepnaarqikjiseynf.supabase.co";
const char* SUPABASE_KEY = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6InV5bW5lcG5hYXJxaWtqaXNleW5mIiwicm9sZSI6ImFub24iLCJpYXQiOjE3NTQ5OTU0NjYsImV4cCI6MjA3MDU3MTQ2Nn0.yY0ihOGvqbwOelIP57-I3U4OxSzt8LuUHtgD8r5LfQY";
// ----------------------------------------------------
void setupGSM();
void sendSMS(String number, String message);
bool fetchStudentData(uint32_t chipID32);
void sendToSupabase(double lat, double lng);
void handleEmergency(bool emergency); // Modified to accept flag
// ----------------------------------------------------

// --------------------
// Button Press Tracking
// --------------------
bool buttonPressed = false;
int pressCount = 0;
unsigned long lastPressTime = 0;
const unsigned long PRESS_INTERVAL = 700; // 700ms for double press detection

void setup() {
  Serial.begin(115200);

  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
  sim900.begin(9600, SERIAL_8N1, GSM_RX, GSM_TX);

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  prefs.begin("studentData", false);

  setupGSM();

  Serial.println("Setup Complete. Waiting for button press...");
}

void loop() {
  // --------------------
  // Button Press Logic
  // --------------------
  if (digitalRead(BUTTON_PIN) == LOW && !buttonPressed) {
    buttonPressed = true;
    pressCount++;
    lastPressTime = millis();
    delay(50); // debounce
  }

  if (digitalRead(BUTTON_PIN) == HIGH && buttonPressed) {
    buttonPressed = false;
  }

  // Check if press interval elapsed
  if (pressCount > 0 && millis() - lastPressTime > PRESS_INTERVAL) {
    if (pressCount == 1) {
      Serial.println("\n📍 Single Press: Normal GPS Update");
      handleEmergency(false); // Normal
    } else {
      Serial.println("\n🚨 Multiple Press: EMERGENCY ALERT");
      handleEmergency(true);  // Emergency
    }
    pressCount = 0; // reset counter
  }
}

// ----------------------------------------------------
// GSM INIT
// ----------------------------------------------------
void setupGSM() {
  Serial.println("Initializing SIM900A...");
  sim900.println("AT");
  delay(500);
  sim900.println("AT+CMGF=1");     // SMS Text mode
  delay(500);
  sim900.println("AT+CSCS=\"GSM\""); 
  delay(500);
  Serial.println("SIM900A Ready!");
}

// ----------------------------------------------------
// SEND SMS
// ----------------------------------------------------
void sendSMS(String number, String message) {
  Serial.println("Sending SMS...");

  sim900.println("AT+CMGF=1");
  delay(300);

  sim900.print("AT+CMGS=\"");
  sim900.print(number);
  sim900.println("\"");
  delay(500);

  sim900.print(message);
  delay(300);

  sim900.write(26);  // CTRL+Z
  delay(4000);

  Serial.println("SMS SENT.");
}

// ----------------------------------------------------
// HANDLE EMERGENCY
// Modified to connect WiFi on button press
// ----------------------------------------------------
void handleEmergency(bool emergency) {
  Serial.println("\n🚨 BUTTON TRIGGERED!");

  // Step 1 — Get GPS Fix
  unsigned long start = millis();
  bool gotFix = false;
  double lat = 0, lng = 0;

  while (millis() - start < 10000) {
    while (gpsSerial.available()) {
      gps.encode(gpsSerial.read());
      if (gps.location.isUpdated()) {
        lat = gps.location.lat();
        lng = gps.location.lng();
        gotFix = true;
        break;
      }
    }
    if (gotFix) break;
  }

  if (!gotFix) {
    Serial.println("⚠️ No GPS Fix!");
    return;
  }

  Serial.printf("GPS: %.6f, %.6f\n", lat, lng);

  // Step 2 — Read lower 32-bit chip ID
  uint32_t chipID32 = (uint32_t)(ESP.getEfuseMac() & 0xFFFFFFFF);

  // Step 3 — Load or Fetch Student Data
  String student_id = prefs.getString("student_id", "");
  String parent_phone = prefs.getString("parent_phone", "");
  String student_name = prefs.getString("student_name", "");

  if (student_id == "" || parent_phone == "" || student_name == "") {
    Serial.println("Fetching student info...");
    if (!fetchStudentData(chipID32)) {
      Serial.println("❌ FAILED to fetch student!");
      return;
    }
    student_id = prefs.getString("student_id", "");
    parent_phone = prefs.getString("parent_phone", "");
    student_name = prefs.getString("student_name", "");
  }

  // Step 4 — Connect to WiFi now (after button press)
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Connecting to WiFi...");
    WiFi.begin(ssid, password);
    unsigned long wifiStart = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 10000) { // 10s timeout
      delay(300);
      Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\nWiFi Connected!");
    } else {
      Serial.println("\nWiFi NOT Connected!");
    }
  }

  // Step 5 — Send to Supabase only if WiFi connected
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi Connected: Sending to Supabase & SMS");
    sendToSupabase(lat, lng);
  } else {
    Serial.println("WiFi NOT Connected: Sending SMS only");
  }

  // Step 6 — Send SMS always
  String msg;
  if (emergency) {
    msg = "🚨 EMERGENCY ALERT!\n" +
          student_name + "\nLat: " + String(lat, 6) +
          "\nLng: " + String(lng, 6);
  } else {
    msg = "📍 Location Update:\n" +
          student_name + "\nLat: " + String(lat, 6) +
          "\nLng: " + String(lng, 6);
  }

  sendSMS(parent_phone, msg);
}

// ----------------------------------------------------
// FETCH STUDENT FROM SUPABASE
// ----------------------------------------------------
bool fetchStudentData(uint32_t chipID32) {
  HTTPClient http;
  String url = String(SUPABASE_URL)
               + "/rest/v1/students?select=student_id,parent_id,student_name,parent_phone&nodemcu_serial=eq."
               + chipID32;

  http.begin(url);
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", "Bearer " + String(SUPABASE_KEY));

  int httpCode = http.GET();
  if (httpCode != 200) {
    Serial.print("HTTP Error: ");
    Serial.println(httpCode);
    http.end();
    return false;
  }

  String payload = http.getString();
  DynamicJsonDocument doc(1024);
  if (deserializeJson(doc, payload)) {
    Serial.println("JSON Error");
    http.end();
    return false;
  }

  if (doc.size() == 0) {
    Serial.println("No student found!");
    http.end();
    return false;
  }

  JsonObject s = doc[0];
  prefs.putString("student_id", s["student_id"].as<String>());
  prefs.putString("parent_phone", s["parent_phone"].as<String>());
  prefs.putString("student_name", s["student_name"].as<String>());
  prefs.putString("parent_id", s["parent_id"].as<String>());

  Serial.println("Student stored locally.");
  http.end();
  return true;
}

// ----------------------------------------------------
// SEND TO SUPABASE
// ----------------------------------------------------
void sendToSupabase(double lat, double lng) {
  HTTPClient http;

  String url = String(SUPABASE_URL) + "/rest/v1/emergency_alerts";
  http.begin(url);
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", "Bearer " + String(SUPABASE_KEY));
  http.addHeader("Content-Type", "application/json");

  String json =
    "{\"student_id\":\"" + prefs.getString("student_id") +
    "\",\"parent_id\":\"" + prefs.getString("parent_id") +
    "\",\"latitude\":" + String(lat, 6) +
    ",\"longitude\":" + String(lng, 6) + "}";

  int code = http.POST(json);

  Serial.print("Supabase Response: ");
  Serial.println(code);
  Serial.println(http.getString());

  http.end();
}
