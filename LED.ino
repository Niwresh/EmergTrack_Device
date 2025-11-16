#include <TinyGPSPlus.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Preferences.h>

// --------------------
// Pin Definitions
// --------------------
#define BUTTON_PIN 14
#define LED_GREEN 12   // WiFi Connected
#define LED_BLUE 13    // GPS Status
#define LED_RED 25     // Error / Emergency
#define GPS_RX 16
#define GPS_TX 17
#define SIM_RX 26
#define SIM_TX 27

// --------------------
// Objects
// --------------------
TinyGPSPlus gps;
HardwareSerial gpsSerial(2);   // GPS UART2
HardwareSerial sim900(1);      // SIM900 UART1
Preferences prefs;

// --------------------
// WiFi + Supabase Credentials
// --------------------
const char* ssid = "realme 6i";
const char* password = "12345678";

const char* SUPABASE_URL = "https://uymnepnaarqikjiseynf.supabase.co";
const char* SUPABASE_KEY = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6InV5bW5lcG5hYXJxaWtqaXNleW5mIiwicm9sZSI6ImFub24iLCJpYXQiOjE3NTQ5OTU0NjYsImV4cCI6MjA3MDU3MTQ2Nn0.yY0ihOGvqbwOelIP57-I3U4OxSzt8LuUHtgD8r5LfQY";

// --------------------
// Global Variables
// --------------------
bool buttonPressed = false;
unsigned long lastPressTime = 0;
int pressCount = 0;
const unsigned long PRESS_INTERVAL = 700; // ms to detect double press

// --------------------
// Function Prototypes
// --------------------
void handleEmergency(bool emergency);
void sendToSupabase(double lat, double lng);
void sendLocationSMS(bool emergency, double lat, double lng);
void sendSMS(String number, String message);
void waitForPrompt(char target, unsigned long timeout);
bool fetchStudentData();
void blinkLED(int pin, int times, int delayMs);
void setLED(bool green, bool blue, bool red);

// --------------------
// Setup
// --------------------
void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  setLED(false, false, false);

  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
  sim900.begin(9600, SERIAL_8N1, SIM_RX, SIM_TX);
  prefs.begin("studentData", false);

  // Startup Blink (all LEDs once)
  setLED(true, true, true);
  delay(800);
  setLED(false, false, false);

  // Configure SIM900
  sim900.println("AT");
  delay(500);
  sim900.println("AT+CMGF=1");
  delay(500);
  sim900.println("AT+CSCS=\"GSM\"");
  delay(500);

  // Connect to WiFi
  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
    blinkLED(LED_BLUE, 1, 300); // Blue blinks while connecting
    WiFi.begin(ssid, password);
    delay(500);
  }

  if (WiFi.status() == WL_CONNECTED) {
    setLED(true, false, false); // Green ON (WiFi connected)
    delay(1500);
    setLED(false, false, false);

    // Fetch student data
    String student_id = prefs.getString("student_id", "");
    String parent_number = prefs.getString("parent_number", "");

    if (student_id == "" || parent_number == "") {
      if (fetchStudentData()) {
        blinkLED(LED_GREEN, 2, 200); // Data fetched OK
      } else {
        blinkLED(LED_RED, 5, 300); // Fetch failed
      }
    } else {
      blinkLED(LED_GREEN, 2, 200); // Cached data used
    }
  } else {
    blinkLED(LED_RED, 5, 300); // WiFi failed (SMS-only mode)
  }
}

// --------------------
// Main Loop
// --------------------
void loop() {
  while (gpsSerial.available()) gps.encode(gpsSerial.read());

  if (digitalRead(BUTTON_PIN) == LOW && !buttonPressed) {
    buttonPressed = true;
    pressCount++;
    lastPressTime = millis();
    delay(50); // debounce
  }

  if (digitalRead(BUTTON_PIN) == HIGH && buttonPressed) {
    buttonPressed = false;
  }

  if (pressCount > 0 && millis() - lastPressTime > PRESS_INTERVAL) {
    if (pressCount == 1) {
      handleEmergency(false); // Normal
    } else {
      handleEmergency(true); // Emergency
    }
    pressCount = 0;
  }
}

// --------------------
// Handle Emergency Logic
// --------------------
void handleEmergency(bool emergency) {
  double lat = 0, lng = 0;
  bool gotFix = false;
  unsigned long start = millis();

  // Blue blinks slowly while searching GPS
  while (millis() - start < 10000) {
    blinkLED(LED_BLUE, 1, 400);
    while (gpsSerial.available() > 0) {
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
    blinkLED(LED_RED, 5, 300); // No GPS fix
    return;
  }

  // GPS fix acquired — blue solid ON briefly
  setLED(false, true, false);
  delay(2000);
  setLED(false, false, false);

  if (WiFi.status() == WL_CONNECTED) {
    sendToSupabase(lat, lng);
  }

  sendLocationSMS(emergency, lat, lng);
}

// --------------------
// Fetch Student + Parent Data
// --------------------
bool fetchStudentData() {
  HTTPClient http;
  String chipID = String((uint32_t)(ESP.getEfuseMac() & 0xFFFFFFFF));
  String url = String(SUPABASE_URL) +
               "/rest/v1/students?select=id,parent_id,student_name,parent_phone&nodemcu_serial=eq." + chipID;

  http.begin(url);
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", String("Bearer ") + SUPABASE_KEY);
  int code = http.GET();

  if (code == 200) {
    String payload = http.getString();
    int sidIndex = payload.indexOf("\"id\":\"");
    int pidIndex = payload.indexOf("\"parent_id\":\"");
    int nameIndex = payload.indexOf("\"student_name\":\"");
    int phoneIndex = payload.indexOf("\"parent_phone\":\"");

    if (sidIndex > 0 && pidIndex > 0 && nameIndex > 0 && phoneIndex > 0) {
      String student_id = payload.substring(sidIndex + 6, payload.indexOf("\"", sidIndex + 6));
      String parent_id = payload.substring(pidIndex + 13, payload.indexOf("\"", pidIndex + 13));
      String student_name = payload.substring(nameIndex + 16, payload.indexOf("\"", nameIndex + 16));
      String parent_phone = payload.substring(phoneIndex + 16, payload.indexOf("\"", phoneIndex + 16));

      prefs.putString("student_id", student_id);
      prefs.putString("parent_id", parent_id);
      prefs.putString("student_name", student_name);
      prefs.putString("parent_number", parent_phone);

      http.end();
      return true;
    }
  }
  http.end();
  return false;
}

// --------------------
// Send GPS Data to Supabase
// --------------------
void sendToSupabase(double lat, double lng) {
  HTTPClient http;
  String student_id = prefs.getString("student_id", "");
  String parent_id = prefs.getString("parent_id", "");

  String url = String(SUPABASE_URL) + "/rest/v1/emergency_alerts";
  http.begin(url);
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", String("Bearer ") + SUPABASE_KEY);
  http.addHeader("Content-Type", "application/json");

  String json = "{\"student_id\":\"" + student_id +
                "\",\"parent_id\":\"" + parent_id +
                "\",\"latitude\":" + String(lat, 6) +
                ",\"longitude\":" + String(lng, 6) + "}";

  int code = http.POST(json);
  if (code == 201)
    blinkLED(LED_GREEN, 3, 150); // Success
  else
    blinkLED(LED_RED, 4, 300); // Failure

  http.end();
}

// --------------------
// Send Location SMS
// --------------------
void sendLocationSMS(bool emergency, double lat, double lng) {
  String parent_number = prefs.getString("parent_number", "");
  if (parent_number == "") {
    blinkLED(LED_RED, 5, 300);
    return;
  }

  String message;
  if (emergency) {
    message = "🚨 EMERGENCY ALERT! I am in danger!\nLat: " + String(lat, 6) + "\nLng: " + String(lng, 6);
  } else {
    message = "📍 Location Update:\nLat: " + String(lat, 6) + "\nLng: " + String(lng, 6);
  }

  sendSMS(parent_number, message);
  blinkLED(LED_RED, 3, 200); // Flash red when SMS sent
}

// --------------------
// SIM900 SMS Sender
// --------------------
void sendSMS(String number, String message) {
  sim900.println("AT");
  delay(300);
  sim900.println("AT+CMGF=1");
  delay(300);
  sim900.print("AT+CMGS=\"");
  sim900.print(number);
  sim900.println("\"");
  waitForPrompt('>', 5000);
  sim900.print(message);
  delay(200);
  sim900.write(26); // Ctrl+Z
  delay(4000);
}

// --------------------
// Wait for SIM900 prompt
// --------------------
void waitForPrompt(char target, unsigned long timeout) {
  unsigned long start = millis();
  while (millis() - start < timeout) {
    if (sim900.available()) {
      char c = sim900.read();
      if (c == target) return;
    }
  }
}

// --------------------
// LED Helper Functions
// --------------------
void blinkLED(int pin, int times, int delayMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(pin, HIGH);
    delay(delayMs);
    digitalWrite(pin, LOW);
    delay(delayMs);
  }
}

void setLED(bool green, bool blue, bool red) {
  digitalWrite(LED_GREEN, green ? HIGH : LOW);
  digitalWrite(LED_BLUE, blue ? HIGH : LOW);
  digitalWrite(LED_RED, red ? HIGH : LOW);
}
