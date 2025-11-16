#include <EEPROM.h>

#define EEPROM_SIZE 512  // adjust to your usage

// EEPROM address offsets for student data
#define ADDR_STUDENT_ID 0
#define ADDR_PARENT_ID 100
#define ADDR_STUDENT_NAME 200
#define ADDR_PARENT_NUMBER 300
#define MAX_STR_LEN 100   // max length for each string

void setup() {
  Serial.begin(115200);
  EEPROM.begin(EEPROM_SIZE);
  Serial.println("\nESP32 EEPROM Manager");
  Serial.println("Commands:");
  Serial.println("CHECK - display stored student info");
  Serial.println("RESET - clear all EEPROM data");
}

void loop() {
  if (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    command.trim(); // remove whitespace

    if (command.equalsIgnoreCase("CHECK")) {
      checkEEPROM();
    } else if (command.equalsIgnoreCase("RESET")) {
      resetEEPROM();
    } else {
      Serial.println("Unknown command. Use CHECK or RESET.");
    }
  }
}

// Function to read and display EEPROM-stored strings
void checkEEPROM() {
  Serial.println("\nReading EEPROM for student info...");

  String student_id = readStringFromEEPROM(ADDR_STUDENT_ID);
  String parent_id = readStringFromEEPROM(ADDR_PARENT_ID);
  String student_name = readStringFromEEPROM(ADDR_STUDENT_NAME);
  String parent_number = readStringFromEEPROM(ADDR_PARENT_NUMBER);

  if (student_id.length() == 0) {
    Serial.println("No student data found in EEPROM.");
    return;
  }

  Serial.println("Student info found:");
  Serial.println("Student ID: " + student_id);
  Serial.println("Parent ID: " + parent_id);
  Serial.println("Student Name: " + student_name);
  Serial.println("Parent Phone: " + parent_number);
}

// Function to clear EEPROM
void resetEEPROM() {
  Serial.println("\nResetting EEPROM...");
  for (int i = 0; i < EEPROM_SIZE; i++) {
    EEPROM.write(i, 0);
  }
  EEPROM.commit();
  Serial.println("EEPROM Reset Complete! All student data cleared.");
}

// Helper: read string from EEPROM
String readStringFromEEPROM(int addr) {
  char buffer[MAX_STR_LEN];
  for (int i = 0; i < MAX_STR_LEN; i++) {
    buffer[i] = EEPROM.read(addr + i);
  }
  buffer[MAX_STR_LEN - 1] = '\0'; // ensure null termination
  String result = String(buffer);
  result.trim(); // remove trailing nulls/spaces
  return result;
}
