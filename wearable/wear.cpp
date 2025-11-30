#include <Arduino.h>
#include <ArduinoBLE.h>
#include <Arduino_BMI270_BMM150.h>
#include <new> 

// === Edge Impulse Includes ===
#include "../sleep_model/sleephook_inferencing.h"
#include "../workout_model/minor1_inferencing.h"
#include "edge-impulse-sdk/tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "edge-impulse-sdk/tensorflow/lite/micro/micro_interpreter.h"
#include "edge-impulse-sdk/tensorflow/lite/micro/system_setup.h"
#include "edge-impulse-sdk/tensorflow/lite/schema/schema_generated.h"

// Model Data Arrays
#include "workout/tflite-model/tflite_learn_805245_3.h"
#include "sleep/tflite-model/tflite_learn_806239_4.h"

// === LED PINS ===
#ifndef LEDR
  #define LEDR 22
#endif
#ifndef LEDG
  #define LEDG 23
#endif
#ifndef LEDB
  #define LEDB 24
#endif

// === BLE Setup ===
BLEService modelService("19B10000-E8F2-537E-4F6C-D104768A1214");
BLEStringCharacteristic commandChar("19B10002-E8F2-537E-4F6C-D104768A1214", BLEWrite, 20);
// Used for Sleep Streaming AND Workout Summary
BLEStringCharacteristic dataChar("19B10003-E8F2-537E-4F6C-D104768A1214", BLERead | BLENotify, 100); 

// === Memory & Model ===
constexpr int kArenaSize = 60 * 1024; 
alignas(16) static uint8_t tensor_arena[kArenaSize];

tflite::MicroInterpreter* interpreter = nullptr;
TfLiteTensor* input  = nullptr;
TfLiteTensor* output = nullptr;
const tflite::Model* model = nullptr;

// Constants
const float CONVERT_G_TO_MS2 = 9.81f;
const int SAMPLE_RATE_HZ = 50;
const int INPUT_AXES     = 6;
const int WINDOW_SIZE    = 128;
const int FEATURE_SIZE   = WINDOW_SIZE * INPUT_AXES;

// Data Buffer
static float features[FEATURE_SIZE];
int sampleIndex = 0;
unsigned long lastSampleMicros = 0;
unsigned long SAMPLE_PERIOD_US = (1000000UL / SAMPLE_RATE_HZ);

// === COUNTERS (Workout Only) ===
uint32_t workoutCounters[3] = {0, 0, 0}; 

// Logic Globals
enum Mode { WORKOUT_MODE = 0, SLEEP_MODE = 1 };
volatile Mode currentMode = WORKOUT_MODE;

const char* WORKOUT_LABELS[] = { "idle", "pushup", "squat" };
const char* SLEEP_LABELS[]   = { "back", "bad", "idle" };

// --- Helper Functions ---
void setRgb(bool r, bool g, bool b) {
  digitalWrite(LEDR, r ? LOW : HIGH);
  digitalWrite(LEDG, g ? LOW : HIGH);
  digitalWrite(LEDB, b ? LOW : HIGH);
}

void blinkFeedback(int classIndex) {
    if (classIndex == 1) { // Pushup -> Green
        setRgb(false, true, false); delay(100); setRgb(false, false, false); 
    } else if (classIndex == 2) { // Squat -> Blue
        setRgb(false, false, true); delay(100); setRgb(false, false, false); 
    }
}

void sendWorkoutSummary() {
    Serial.println("\n--- FINISHING WORKOUT ---");
    // Format: "SUMMARY: Pushups: 12 | Squats: 8"
    String report = "SUMMARY: Pushups: " + String(workoutCounters[1]) + " | Squats: " + String(workoutCounters[2]);
    
    Serial.println(report);
    dataChar.writeValue(report); 
    
    // Give BLE time to transmit before we wipe the memory for Sleep Mode
    delay(500); 
    
    // Reset Counters
    workoutCounters[0] = 0; workoutCounters[1] = 0; workoutCounters[2] = 0;
}

// === MODEL LOADER ===
bool loadModel(const unsigned char* data) {
  model = tflite::GetModel(data);
  if (model->version() != TFLITE_SCHEMA_VERSION) return false;

  static tflite::MicroMutableOpResolver<24> resolver;
  static bool initialized = false;
  if (!initialized) {
      resolver.AddFullyConnected(); resolver.AddSoftmax(); resolver.AddReshape();      
      resolver.AddConv2D(); resolver.AddDepthwiseConv2D(); resolver.AddRelu();
      resolver.AddRelu6(); resolver.AddAdd(); resolver.AddMean();
      resolver.AddQuantize(); resolver.AddDequantize();
      resolver.AddPad(); resolver.AddPack(); resolver.AddSplit();
      resolver.AddConcatenation(); resolver.AddMul(); resolver.AddSub();
      initialized = true;
  }

  if (interpreter != nullptr) {
      delete interpreter;
      interpreter = nullptr;
  }
  interpreter = new tflite::MicroInterpreter(model, resolver, tensor_arena, kArenaSize);

  if (interpreter->AllocateTensors(true) != kTfLiteOk) return false;
  input  = interpreter->input(0);
  output = interpreter->output(0);
  return true;
}

void switchToMode(Mode m) {
  currentMode = m;
  sampleIndex = 0; 
  if (m == WORKOUT_MODE) {
    Serial.println(">>> MODE: WORKOUT (Counting enabled)");
    loadModel(tflite_learn_805245_3);
    setRgb(true, false, false); delay(300); setRgb(false, false, false); // Red Flash
  } else {
    Serial.println(">>> MODE: SLEEP (Streaming enabled)");
    loadModel(tflite_learn_806239_4);
    setRgb(false, false, true); delay(300); setRgb(false, false, false); // Blue Flash
  }
  // Reset counters on switch
  workoutCounters[0] = 0; workoutCounters[1] = 0; workoutCounters[2] = 0;
}

// === SETUP ===
void setup() {
  Serial.begin(115200);
  delay(3000); 

  Serial.println("\n--- HYBRID WEARABLE STARTING ---");

  pinMode(LEDR, OUTPUT); pinMode(LEDG, OUTPUT); pinMode(LEDB, OUTPUT);
  setRgb(false, false, false);

  if (!IMU.begin()) { Serial.println("IMU Fail"); while(1); }
  if (!BLE.begin()) { Serial.println("BLE Fail"); while(1); }
  
  BLE.setLocalName("WearableUnit");
  BLE.setAdvertisedService(modelService);
  modelService.addCharacteristic(commandChar);
  modelService.addCharacteristic(dataChar);
  BLE.addService(modelService);
  
  dataChar.writeValue("Ready");
  BLE.advertise();
  
  // Default to Workout
  switchToMode(WORKOUT_MODE);
  lastSampleMicros = micros();
}

// === LOOP ===
void loop() {
  BLEDevice central = BLE.central();
  
  // 1. DATA COLLECTION & INFERENCE
  unsigned long now = micros();
  if ((now - lastSampleMicros) >= SAMPLE_PERIOD_US) {
    lastSampleMicros += SAMPLE_PERIOD_US;

    float ax, ay, az, gx, gy, gz;
    IMU.readAcceleration(ax, ay, az);
    IMU.readGyroscope(gx, gy, gz);
    ax *= CONVERT_G_TO_MS2; ay *= CONVERT_G_TO_MS2; az *= CONVERT_G_TO_MS2;

    int base = sampleIndex * INPUT_AXES;
    features[base + 0] = ax; features[base + 1] = ay; features[base + 2] = az;
    features[base + 3] = gx; features[base + 4] = gy; features[base + 5] = gz;
    sampleIndex++;

    if (sampleIndex >= WINDOW_SIZE) {
      // Quantize
      if (input->type == kTfLiteInt8) {
          for (int i = 0; i < FEATURE_SIZE; i++) 
              input->data.int8[i] = (int8_t)(features[i] / input->params.scale + input->params.zero_point);
      } else {
          for (int i = 0; i < FEATURE_SIZE; i++) input->data.f[i] = features[i];
      }

      if (interpreter->Invoke() == kTfLiteOk) {
          float maxConf = 0.0;
          int maxIdx = 0;
          int num_labels = (currentMode == WORKOUT_MODE) ? 3 : 4;
          
          for (int i = 0; i < num_labels; i++) {
              float val;
              if (output->type == kTfLiteInt8) 
                  val = (float)(output->data.int8[i] - output->params.zero_point) * output->params.scale;
              else 
                  val = output->data.f[i];
              if (val > maxConf) { maxConf = val; maxIdx = i; }
          }

          // === HYBRID LOGIC ===
          
          if (currentMode == WORKOUT_MODE) {
              // WORKOUT: Internal Count + Blink (No BLE)
              if (maxIdx < 3) workoutCounters[maxIdx]++;
              blinkFeedback(maxIdx);
              Serial.print("Workout: "); Serial.println(WORKOUT_LABELS[maxIdx]);

          } else {
              // SLEEP: Stream BLE
              const char* label = SLEEP_LABELS[maxIdx];
              String msg = "SLEEP: " + String(label) + " (" + String(maxConf, 2) + ")";
              
              if (central && central.connected()) {
                  dataChar.writeValue(msg);
              }
              Serial.println(msg);
          }
      }
      sampleIndex = 0;
    }
  }

  // 2. BLE COMMANDS (Triggered by Central/Shield Button)
  if (central && central.connected()) {
      if (commandChar.written()) {
        String cmd = commandChar.value();
        
        if (cmd == "SLEEP_MODE") {
             // AUTO-TRIGGER: Send Summary BEFORE switching
             if (currentMode == WORKOUT_MODE) {
                 sendWorkoutSummary();
             }
             switchToMode(SLEEP_MODE);
        }
        else if (cmd == "WORKOUT_MODE") {
             switchToMode(WORKOUT_MODE);
        }
      }
  }
}