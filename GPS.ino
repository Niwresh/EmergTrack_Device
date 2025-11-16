#include <TinyGPSPlus.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Preferences.h>

#define BUTTON_PIN 14
#define GPS_RX 16
#define GPS_TX 17

TinyGPSPlus gps;
HardwareSerial SerialGPS(1);
Preferences prefs;

// WiFi Credentials
const char* ssid = "realme 6i";
const char* password = "12345678";

// Supabase Credentials
const char* SUPABASE_URL = "https://uymnepnaarqikjiseynf.supabase.co";
const char* SUPABASE_KEY = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6InV5bW5lcG5hYXJxaWtqaXNleW5mIiwicm9sZSI6ImFub24iLCJpYXQiOjE3NTQ5OTU0NjYsImV4cCI6MjA3MDU3MTQ2Nn0.yY0ihOGvqbwOelIP57-I3U4OxSzt8LuUHtgD8r5LfQY";

void handleEmergency();

void setup() {
  Serial.begin(115200);
  SerialGPS.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  Serial.println("Connecting to WiFi...");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n✅ Connected to WiFi");

  prefs.begin("studentData", false);
}

void loop() {
  if (digitalRead(BUTTON_PIN) == LOW) {
    delay(200);
    if (digitalRead(BUTTON_PIN) == LOW) {
      handleEmergency();
      while (digitalRead(BUTTON_PIN) == LOW); // Wait for button release
    }
  }
}

void handleEmergency() {
  Serial.println("\n🚨 Button Pressed! Gathering GPS...");

  // Step 1: Gather GPS coordinates
  unsigned long start = millis();
  bool gotFix = false;
  double lat = 0, lng = 0;

  while (millis() - start < 10000) {
    while (SerialGPS.available() > 0) {
      gps.encode(SerialGPS.read());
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
    Serial.println("⚠️ No GPS fix. Try again outdoors.");
    return;
  }

  Serial.printf("✅ GPS fix: %.6f, %.6f\n", lat, lng);

  // Step 2: Get chip ID
  char chipID[20];
  sprintf(chipID, "%llu", ESP.getEfuseMac());
  Serial.print("Chip ID: ");
  Serial.println(chipID);

  // Step 3: Check local storage first
  String student_id = prefs.getString("student_id", "");
  String parent_id = prefs.getString("parent_id", "");
  String student_name = prefs.getString("student_name", "");

  if (student_id == "" || parent_id == "" || student_name == "") {
    Serial.println("📡 Fetching student info from Supabase...");

    HTTPClient http;
    String url = String(SUPABASE_URL) +
                 "/rest/v1/students?select=id,parent_id,student_name&nodemcu_serial=eq." + chipID;
    http.begin(url);
    http.addHeader("apikey", SUPABASE_KEY);
    http.addHeader("Authorization", String("Bearer ") + SUPABASE_KEY);

    int httpCode = http.GET();
    if (httpCode == 200) {
      String payload = http.getString();
      Serial.println(payload);

      // Extract data manually
      int sidIndex = payload.indexOf("\"id\":\"");
      int pidIndex = payload.indexOf("\"parent_id\":\"");
      int nameIndex = payload.indexOf("\"student_name\":\"");

      if (sidIndex > 0 && pidIndex > 0 && nameIndex > 0) {
        String sid = payload.substring(sidIndex + 6, payload.indexOf("\"", sidIndex + 6));
        String pid = payload.substring(pidIndex + 13, payload.indexOf("\"", pidIndex + 13));
        String sname = payload.substring(nameIndex + 16, payload.indexOf("\"", nameIndex + 16));

        prefs.putString("student_id", sid);
        prefs.putString("parent_id", pid);
        prefs.putString("student_name", sname);

        student_id = sid;
        parent_id = pid;
        student_name = sname;

        Serial.println("✅ Student data saved locally:");
        Serial.println("  ID        : " + sid);
        Serial.println("  Name      : " + sname);
        Serial.println("  Parent ID : " + pid);
      } else {
        Serial.println("⚠️ Student not found for this Chip ID.");
        http.end();
        return;
      }
    } else {
      Serial.printf("❌ Error fetching student data: %d\n", httpCode);
      http.end();
      return;
    }
    http.end();
  }

  // Step 4: Send GPS alert to Supabase (✅ fixed table name)
  Serial.println("📤 Sending Emergency Alert...");

  HTTPClient http;
  String url = String(SUPABASE_URL) + "/rest/v1/emergency_alerts";  // ✅ fixed lowercase table name
  http.begin(url);
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", String("Bearer ") + SUPABASE_KEY);
  http.addHeader("Content-Type", "application/json");

  String json = "{\"student_id\":\"" + student_id +
                "\",\"parent_id\":\"" + parent_id +
                "\",\"latitude\":" + String(lat, 6) +
                ",\"longitude\":" + String(lng, 6) + "}";

  int httpCode = http.POST(json);
  if (httpCode == 201) {
    Serial.println("✅ Emergency Alert sent successfully!");
  } else {
    Serial.printf("❌ Failed to send alert: %d\n", httpCode);
    Serial.println(http.getString());
  }
  http.end();
}
