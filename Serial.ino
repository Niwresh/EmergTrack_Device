#include <WiFi.h>  // Use WiFi.h for ESP32

uint64_t chipId;

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Get unique chip ID
  chipId = ESP.getEfuseMac();

  Serial.println("Type 'Serial' and press Enter to get ESP32 Unique ID");
}

void loop() {
  if (Serial.available()) {
    String input = Serial.readStringUntil('\n'); // Read until Enter is pressed
    input.trim(); // Remove spaces and newlines

    if (input.equalsIgnoreCase("Serial")) {
      Serial.println("=== ESP32 Unique Serial Number ===");

      // Print in HEX format (uppercase, 12 characters)
      char chipIdHex[13];
      sprintf(chipIdHex, "%012llX", chipId);
      Serial.print("Chip ID (HEX): 0x");
      Serial.println(chipIdHex);

      // Print in DEC format
      Serial.print("Chip ID (DEC): ");
      Serial.println((uint32_t)(chipId & 0xFFFFFFFF)); // Lower 32 bits

      Serial.println("===================================");
    } else {
      Serial.println("Unknown command. Type 'Serial' to get the ID.");
    }
  }
}
