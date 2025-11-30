# Smart Fitness and Sleep Monitoring System using TinyML

A standalone wearable system that brings **Intelligence to the Edge**. Built on the **Arduino Nano 33 BLE Sense**, this device demonstrates how complex ML inference can run entirely on microcontrollers.

🚀 Core Features:

**Dual-Mode Operation**: Seamlessly switches between Silent Workout Counting (*Edge Computing*) and Real-Time Sleep Streaming.

**Zero Latency**: All inference happens on-chip using TensorFlow Lite for Microcontrollers.

**Privacy-First**: No raw sensor data is ever sent to the cloud.

**Optimized:** Runs two neural networks on limited hardware using *dynamic memory management*.

---

## System Overview

The project is divided into two main components:

| Module | Role | Description |
|---------|------|-------------|
| **Wearable Unit (Arduino 1)** | BLE Peripheral | Runs TinyML inference for both workout recognition and sleep posture classification using IMU data. Sends predictions and rep counts to the central unit via BLE. |
| **Central Unit (Arduino 2 + TinyML Shield)** | BLE Central | Connects to the wearable over BLE, receives live prediction data and rep counts, and displays them through serial monitor (or camera interface in extended version). |

---

## Hardware Components

- **Arduino Nano 33 BLE Sense Rev2**
  - Nordic **nRF52840** MCU (64 MHz ARM Cortex-M4F)
  - 1 MB Flash, 256 KB SRAM  
  - Built-in **BMI270 (6-axis IMU)** and **BMM150 Magnetometer**
- **Arduino TinyML Shield**
  - OV7675 Camera Module (for future camera-based posture correction)
  - Built-in button used for switching between modes
- **BLE Communication**
  - UUID-based service for model communication  
  - Low-power connection for wearable–central sync

---

## Software Stack

- **Edge Impulse SDK** (for model deployment & inference)
- **TensorFlow Lite for Microcontrollers**
- **ArduinoBLE Library**
- **PlatformIO** (for project build & management)

---

## Machine Learning Models

| Model | Type | Input | Output Classes | Accuracy |
|-------|------|--------|----------------|-----------|
| **Workout Model** | Dense Neural Network | IMU (6-axis) | `idle`, `pushup`, `squat` | 99.4% |
| **Sleep Model** | Dense Neural Network | IMU (6-axis) | `back`, `bad`, `idle` | ~54.3% |

### Features
- Sliding window (2s) data segmentation  
- Spectral feature extraction using **FFT**  
- Quantized (int8) model for on-device inference  
- Unified tensor arena for dual-model handling  

---

## BLE Service Structure

| Component | UUID | Description |
|------------|------|-------------|
| **Service** | `19B10000-E8F2-537E-4F6C-D104768A1214` | Smart Fitness Service |
| **Command Characteristic** | `19B10002-E8F2-537E-4F6C-D104768A1214` | Used by central to switch modes or reset reps |
| **Prediction Characteristic** | `19B10003-E8F2-537E-4F6C-D104768A1214` | Transmits predicted activity and confidence |
| **Reps Characteristic** | `19B10004-E8F2-537E-4F6C-D104768A1214` | Sends total repetition count |

---

## System Workflow

1. **Wearable** starts and advertises BLE service.  
2. **Central** scans and connects to wearable.  
3. IMU data sampled at 50 Hz.  
4. Pre-processed data → TinyML inference (workout/sleep model).  
5. Prediction and rep count sent via BLE.  
6. **Central** displays live output on serial monitor.

---

## System Architecture

![System Architecture](<System Architecture .png>)

---

## Key Features

- On-device inference using **TinyML**
- Dual-mode operation (Workout / Sleep)
- BLE communication for low-latency sync
- Offline operation, privacy preserved
- Efficient memory usage (90% RAM utilization)

---

## Performance Summary

| Metric | Workout Model | Sleep Model |
|--------|----------------|--------------|
| Accuracy | 98.64% | 54% |
| Latency | < 100 ms | < 100 ms |
| RAM Usage | ~136 KB (52.1%) | (Shared Dynamic Memory) |
| Flash Usage | 536 KB (54.5%) | (Shared Dynamic Memory) |

---

### Future Improvements
- Improve sleep model accuracy (data expansion)
- Add real-time camera-based posture correction
- Optimize BLE throughput and power efficiency

---

### License
MIT License © 2025 AJ