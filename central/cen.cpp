#include <Arduino.h>
#include <ArduinoBLE.h>

// === CONFIGURATION ===
// The TinyML Shield button is usually connected to Pin 2 (D2)
const int SHIELD_BUTTON_PIN = 13; 

// === BLE UUIDs (Must match Wearable) ===
const char* DEVICE_NAME       = "WearableUnit";
const char* SERVICE_UUID      = "19B10000-E8F2-537E-4F6C-D104768A1214";
const char* COMMAND_CHAR_UUID = "19B10002-E8F2-537E-4F6C-D104768A1214"; // Write (Commands)
const char* DATA_CHAR_UUID    = "19B10003-E8F2-537E-4F6C-D104768A1214"; // Read/Notify (Summary + Stream)

// === GLOBALS ===
BLEDevice peripheral;
BLECharacteristic commandCharacteristic;
BLECharacteristic dataCharacteristic;

bool isConnected = false;
bool workoutMode = true; // We assume we start in workout mode

// Button Debounce logic
int lastButtonState = HIGH;
unsigned long lastDebounceTime = 0;
const unsigned long DEBOUNCE_DELAY = 50;

// --- FUNCTIONS ---

void startScan() {
  Serial.println("Scanning for Wearable...");
  BLE.scanForUuid(SERVICE_UUID);
}

void connectToPeripheral() {
  Serial.println("Connecting...");

  if (peripheral.connect()) {
    Serial.println("Connected!");
  } else {
    Serial.println("Failed to connect.");
    return;
  }

  Serial.println("Discovering attributes...");
  if (peripheral.discoverAttributes()) {
    Serial.println("Attributes discovered.");
    
    // Get Characteristics
    commandCharacteristic = peripheral.characteristic(COMMAND_CHAR_UUID);
    dataCharacteristic    = peripheral.characteristic(DATA_CHAR_UUID);

    if (!commandCharacteristic || !dataCharacteristic) {
      Serial.println("Error: Characteristics not found!");
      peripheral.disconnect();
      return;
    }

    // Subscribe to Data (Summary/Sleep stream)
    if (dataCharacteristic.canSubscribe()) {
      dataCharacteristic.subscribe();
      Serial.println("Subscribed to Data Stream.");
    }

    isConnected = true;
    Serial.println("------------------------------------------------");
    Serial.println("SYSTEM READY.");
    Serial.println("Current Mode: WORKOUT (Wearable is counting silently)");
    Serial.println("Press Shield Button to Finish Workout & Sleep.");
    Serial.println("------------------------------------------------");

  } else {
    Serial.println("Attribute discovery failed.");
    peripheral.disconnect();
  }
}

void handleButton() {
  // Read the button pin
  int reading = digitalRead(SHIELD_BUTTON_PIN);

  // If the switch changed, reset the debouncing timer
  if (reading != lastButtonState) {
    lastDebounceTime = millis();
  }

  if ((millis() - lastDebounceTime) > DEBOUNCE_DELAY) {
    // If state has stabilized
    static int stableState = HIGH;
    if (reading != stableState) {
      stableState = reading;

      // TRIGGER ON PRESS (LOW)
      if (stableState == LOW) {
        if (workoutMode) {
            // SWITCH TO SLEEP
            // 1. Send Command
            Serial.println("\n[CMD] Sending SLEEP_MODE...");
            commandCharacteristic.writeValue("SLEEP_MODE");
            
            // 2. Update Local State
            workoutMode = false;
            Serial.println("--> Waiting for Workout Summary...");
        } 
        else {
            // SWITCH TO WORKOUT
            Serial.println("\n[CMD] Sending WORKOUT_MODE...");
            commandCharacteristic.writeValue("WORKOUT_MODE");
            
            workoutMode = true;
            Serial.println("--> Switched to WORKOUT (Counting Started)");
        }
      }
    }
  }
  lastButtonState = reading;
}

void readIncomingData() {
  if (dataCharacteristic.valueUpdated()) {
    // 1. Get the length of the data
    int len = dataCharacteristic.valueLength();
    
    // 2. Get the pointer to the raw bytes
    const uint8_t* val = dataCharacteristic.value();
    
    // 3. Construct the String manually
    String data = "";
    for (int i = 0; i < len; i++) {
      data += (char)val[i];
    }
    
    // 4. Print it
    Serial.print("[RX] ");
    Serial.println(data);
  }
}

// --- MAIN SETUP ---
void setup() {
  Serial.begin(115200);
  while (!Serial); // Wait for monitor (Central is attached to PC usually)
  
  Serial.println("Central Unit (Shield) Starting...");
  
  pinMode(SHIELD_BUTTON_PIN, INPUT_PULLUP); // Button on D2

  if (!BLE.begin()) {
    Serial.println("BLE Failed!");
    while (1);
  }

  startScan();
}

// --- MAIN LOOP ---
void loop() {
  // 1. If not connected, scan
  if (!isConnected) {
    peripheral = BLE.available();
    if (peripheral) {
      if (peripheral.localName() == "WearableUnit") {
        BLE.stopScan();
        connectToPeripheral();
      }
    }
  } 
  // 2. If connected, run logic
  else {
    if (peripheral.connected()) {
        BLE.poll(); // Keep stack alive
        
        handleButton();     // Check for Mode Switch press
        readIncomingData(); // Check for Summaries or Sleep Stream
        
    } else {
      Serial.println("Disconnected from Wearable.");
      isConnected = false;
      startScan();
    }
  }
}