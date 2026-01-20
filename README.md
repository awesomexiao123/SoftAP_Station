# Hand Gesture Control System

A two-device system where a camera recognizes hand gestures and wirelessly controls a servo motor.

## System Overview

```
┌─────────────────────────┐         WiFi          ┌─────────────────────────┐
│    GESTURE-SENDER       │ ───────────────────── │     ARM-RECEIVER        │
│    (ESP32-S3 + Camera)  │   HTTP GET /arm?cmd=  │     (ESP32 + Servo)     │
├─────────────────────────┤                       ├─────────────────────────┤
│ • Creates WiFi AP       │                       │ • Connects to WiFi      │
│ • Captures camera       │                       │ • Hosts HTTP server     │
│ • Detects hands (ML)    │                       │ • Controls servo + LED  │
│ • Classifies gestures   │                       │                         │
│ • Sends HTTP commands   │                       │                         │
└─────────────────────────┘                       └─────────────────────────┘
     IP: 192.168.4.1                                   IP: 192.168.4.2
```

## Directory Structure

```
Station01/
├── gesture-sender/              # Camera + ML device (ESP32-S3)
│   ├── main/
│   │   ├── main.cpp             # Application code
│   │   └── camera_pins.h        # Camera GPIO definitions
│   ├── components/
│   │   ├── hand_detect/         # Hand detection model
│   │   │   ├── models/s3/       # Model binary (.espdl)
│   │   │   └── *.cpp, *.hpp     # C++ wrapper code
│   │   └── hand_gesture_recognition/  # Gesture classifier
│   │       ├── models/s3/       # Model binary (.espdl)
│   │       └── *.cpp, *.hpp     # C++ wrapper code
│   ├── CMakeLists.txt
│   ├── partitions.csv
│   └── sdkconfig.defaults
│
├── arm-receiver/                # Servo control device (ESP32)
│   ├── main/
│   │   └── main.c               # Application code
│   ├── CMakeLists.txt
│   └── sdkconfig.defaults
│
├── station/                     # (OLD - can be deleted)
├── README.md                    # This file
└── CLAUDE.md                    # AI assistant guidance
```

## Hardware Requirements

### Gesture-Sender (Camera Device)
- **Board:** XIAO ESP32S3 Sense (or similar ESP32-S3 with camera)
- **Camera:** OV2640 (built into XIAO Sense)

### Arm-Receiver (Servo Device)
- **Board:** Any ESP32 (ESP32, ESP32-S2, ESP32-S3, etc.)
- **Servo:** Standard hobby servo (connected to GPIO 18)
- **LED:** Built-in LED on GPIO 2 (or external)

### Wiring for Arm-Receiver
```
ESP32          Servo
─────          ─────
GPIO 18  ───── Signal (orange/yellow wire)
5V       ───── VCC (red wire)
GND      ───── GND (brown/black wire)
```

## Quick Start

### Prerequisites
1. Install ESP-IDF v5.3 or later: https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/
2. Set up the IDF environment in your terminal

### Step 1: Build and Flash Gesture-Sender

```bash
# Navigate to gesture-sender directory
cd Station01/gesture-sender

# Set target to ESP32-S3
idf.py set-target esp32s3

# Build the project
idf.py build

# Flash to device (replace COM3 with your port)
idf.py -p COM3 flash

# Monitor output
idf.py -p COM3 monitor
```

### Step 2: Build and Flash Arm-Receiver

```bash
# Navigate to arm-receiver directory
cd Station01/arm-receiver

# Set target to ESP32 (or esp32s3 if using that chip)
idf.py set-target esp32

# Build the project
idf.py build

# Flash to device (replace COM4 with your port)
idf.py -p COM4 flash

# Monitor output
idf.py -p COM4 monitor
```

### Step 3: Test the System

1. Power on both devices
2. Wait for arm-receiver to connect to gesture-sender's WiFi
3. Show hand gestures to the camera:
   - **Open hand (5 fingers)** → Servo starts moving, LED turns ON
   - **Peace sign (2 fingers)** → Servo stops, LED turns OFF
   - **OK gesture** → Servo starts moving, LED turns ON

## Gesture Commands

| Gesture | Command | Action |
|---------|---------|--------|
| Open hand (5 fingers) | `five` | Start servo, LED ON |
| OK sign | `ok` | Start servo, LED ON |
| Peace sign (2 fingers) | `two` | Stop servo, LED OFF |
| (via HTTP) | `stop` | Stop servo, LED OFF |

## Manual Testing

You can test the arm-receiver independently by sending HTTP requests:

```bash
# Start servo and LED
curl "http://192.168.4.2/arm?cmd=five"

# Stop servo and LED
curl "http://192.168.4.2/arm?cmd=stop"
```

## Configuration

### WiFi Settings
Both devices use these default settings:
- **SSID:** `HAND_AP`
- **Password:** `12345678`

To change, edit the `#define` values in:
- `gesture-sender/main/main.cpp` (lines 42-43)
- `arm-receiver/main/main.c` (lines 33-34)

### Gesture Confidence Threshold
Default: 80% confidence required to trigger a command.
Edit in `gesture-sender/main/main.cpp` line 50.

### Servo Angles
Default: Oscillates between 60° and 90°.
Edit in `arm-receiver/main/main.c` line 124.

## Troubleshooting

### Gesture-sender won't detect hands
- Ensure good lighting
- Keep hand 1-2 feet from camera
- Hand should fill ~50% of frame
- Check serial monitor for detection logs

### Arm-receiver won't connect to WiFi
- Ensure gesture-sender is powered on first
- Check that SSID and password match
- Verify arm-receiver is within WiFi range

### Servo not moving
- Check wiring (signal to GPIO 18, power to 5V)
- Verify servo is receiving commands in serial monitor
- Try different servo angles in code

### HTTP commands not received
- Both devices must be on same network
- Check arm-receiver's IP is 192.168.4.2
- Verify HTTP server started (check serial log)

## Project Architecture

### Gesture-Sender Flow
```
Camera (240x240 JPEG)
    ↓
JPEG Decode → RGB888
    ↓
Hand Detection (ESPDet neural network)
    ↓
For each detected hand:
    ↓
Gesture Classification (MobileNetV2)
    ↓
If confidence >= 80%:
    ↓
HTTP GET to arm-receiver
```

### Arm-Receiver Flow
```
HTTP Server (port 80)
    ↓
GET /arm?cmd={command}
    ↓
Parse command parameter
    ↓
Apply action:
  - five/ok → LED ON, servo oscillate
  - two/stop → LED OFF, servo stop
```

## File Descriptions

### gesture-sender/main/main.cpp
Main application for the camera device. Handles WiFi AP setup, camera initialization, ML inference loop, and HTTP command transmission.

### gesture-sender/main/camera_pins.h
GPIO pin definitions for the XIAO ESP32S3 Sense camera. Modify this file if using a different camera board.

### gesture-sender/components/hand_detect/
C++ wrapper for the ESPDet hand detection model. Locates hands in images and returns bounding boxes.

### gesture-sender/components/hand_gesture_recognition/
C++ wrapper for the MobileNetV2 gesture classification model. Classifies detected hand regions into gesture categories.

### arm-receiver/main/main.c
Main application for the servo control device. Handles WiFi station connection, HTTP server, and servo/LED control.

## Cleaning Up

After confirming everything works, you can delete the old `station/` directory:

```bash
rm -rf Station01/station
```

## License

This project uses components from ESP-DL (MIT License) by Espressif Systems.
