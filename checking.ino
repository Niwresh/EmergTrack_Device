#include <HardwareSerial.h>

HardwareSerial sim900(1);  // UART1 (TX=27, RX=26)

// Function to read all GSM responses
void readGSM() {
  while (sim900.available()) {
    Serial.write(sim900.read());
  }
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  Serial.println("=== SIM900A GSM TEST ===");
  Serial.println("Initializing SIM900A...");

  sim900.begin(9600, SERIAL_8N1, 26, 27);  // RX=26, TX=27
  delay(1000);

  sendCommand("AT");           // Basic OK?
  sendCommand("AT+CPIN?");     // SIM status
  sendCommand("AT+CSQ");       // Signal quality
  sendCommand("AT+CREG?");     // Network registration
  sendCommand("AT+CMGF=1");    // SMS Text mode
  sendCommand("AT+CSCS=\"GSM\""); // GSM character set

  Serial.println("\nReady to send test SMS...");
  delay(2000);

  sendTestSMS("+639750572101", "SIM900A Test SMS!");
}

void loop() {
  // nothing here
}

void sendCommand(String cmd) {
  Serial.println("\n> " + cmd);
  sim900.println(cmd);
  delay(1000);
  readGSM();
}

void sendTestSMS(String number, String message) {
  Serial.println("\n=== Sending Test SMS ===");

  sim900.println("AT+CMGF=1");
  delay(500);
  readGSM();

  sim900.print("AT+CMGS=\"");
  sim900.print(number);
  sim900.println("\"");

  delay(1500);   // Wait for '>'
  readGSM();

  sim900.print(message);
  delay(500);

  sim900.write(26);  // CTRL+Z
  Serial.println("CTRL+Z sent");
  delay(5000);

  Serial.println("=== GSM RESPONSE ===");
  readGSM();
}
