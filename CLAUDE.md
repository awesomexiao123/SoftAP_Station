# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

This is a **two-device hand gesture control system**:
1. **gesture-sender** (ESP32-S3 + Camera): Recognizes hand gestures using ML and sends HTTP commands
2. **arm-receiver** (ESP32): Receives commands and controls a servo motor + LED

The devices communicate over WiFi, with gesture-sender acting as the Access Point.

## Build Commands

Both projects use ESP-IDF. Always set up the environment first:
```bash
. $IDF_PATH/export.sh   # Linux/Mac
%IDF_PATH%\export.bat   # Windows CMD
```

### gesture-sender (ESP32-S3)
```bash
cd gesture-sender
idf.py set-target esp32s3
idf.py build
idf.py -p COMX flash monitor
```

### arm-receiver (ESP32)
```bash
cd arm-receiver
idf.py set-target esp32
idf.py build
idf.py -p COMX flash monitor
```

## Key Files

| File | Purpose |
|------|---------|
| `gesture-sender/main/main.cpp` | Camera capture, ML inference, HTTP client |
| `gesture-sender/main/camera_pins.h` | GPIO mapping for XIAO ESP32S3 Sense camera |
| `gesture-sender/components/hand_detect/` | ESPDet hand detection model wrapper |
| `gesture-sender/components/hand_gesture_recognition/` | MobileNetV2 gesture classifier wrapper |
| `arm-receiver/main/main.c` | HTTP server, servo PWM control, LED control |

## System Architecture

```
gesture-sender                    arm-receiver
(192.168.4.1)                    (192.168.4.2)
     │                                │
     │  WiFi AP: "HAND_AP"            │
     │◄───────────────────────────────┤ connects as station
     │                                │
     │  Camera → ML Inference         │
     │      ↓                         │
     │  HTTP GET /arm?cmd=five  ─────►│ servo starts, LED on
     │  HTTP GET /arm?cmd=two   ─────►│ servo stops, LED off
```

## Configuration Constants

### gesture-sender/main/main.cpp
```cpp
#define WIFI_SSID      "HAND_AP"      // WiFi network name
#define WIFI_PASS      "12345678"     // WiFi password
#define RECEIVER_IP    "192.168.4.2"  // arm-receiver's IP
#define RECEIVER_PORT  80             // HTTP port
#define CONFIDENCE_THRESHOLD  0.80f   // Min gesture confidence
#define INFERENCE_INTERVAL_MS 500     // Frame processing interval
```

### arm-receiver/main/main.c
```cpp
#define WIFI_SSID      "HAND_AP"      // Must match gesture-sender
#define WIFI_PASS      "12345678"     // Must match gesture-sender
#define LED_GPIO       GPIO_NUM_2     // LED pin
#define SERVO_GPIO     GPIO_NUM_18    // Servo signal pin
```

## HTTP Protocol

**Endpoint:** `GET http://192.168.4.2/arm?cmd={command}`

| Command | Effect |
|---------|--------|
| `five` | Start servo oscillation, LED ON |
| `ok` | Start servo oscillation, LED ON |
| `two` | Stop servo, LED OFF |
| `stop` | Stop servo, LED OFF |

## ML Models

Both models are stored in `components/*/models/s3/` as `.espdl` files:

| Model | File | Input Size | Purpose |
|-------|------|------------|---------|
| Hand Detection | `espdet_pico_224_224_hand.espdl` | 224×224 | Locate hands in frame |
| Gesture Classification | `mobilenetv2_0_5_128_128_gesture.espdl` | 128×128 | Classify gesture type |

Models are embedded in flash RODATA by default (configured in Kconfig).

## Adding New Gestures

To map a new gesture to a command, edit `gesture-sender/main/main.cpp`:

```cpp
static void on_gesture_event(const char *name, float score)
{
    if (score < CONFIDENCE_THRESHOLD) return;

    if (!strcmp(name, "FIVE") || !strcmp(name, "five")) {
        send_http_cmd("five");
    } else if (!strcmp(name, "TWO") || !strcmp(name, "two")) {
        send_http_cmd("two");
    }
    // Add new gesture here:
    // else if (!strcmp(name, "THUMBS_UP")) {
    //     send_http_cmd("thumbsup");
    // }
}
```

Then handle the new command in `arm-receiver/main/main.c`:

```c
static void apply_cmd(const char *cmd)
{
    if (strcmp(cmd, "five") == 0) {
        // existing action
    }
    // Add new command here:
    // else if (strcmp(cmd, "thumbsup") == 0) {
    //     // new action
    // }
}
```

## Component Dependencies

### gesture-sender
```
main
 └── hand_gesture_recognition (local)
      └── hand_detect (local)
           └── esp-dl (from Espressif registry)
               └── esp_new_jpeg, dl_fft, esp-dsp
```

The `esp-dl` framework is downloaded automatically by the IDF Component Manager on first build.

### arm-receiver
No external dependencies - uses only built-in ESP-IDF components.

## Hardware Notes

### Camera (gesture-sender)
- XIAO ESP32S3 Sense with OV2640
- 240×240 JPEG capture at ~2 FPS
- Pin definitions in `camera_pins.h`

### Servo (arm-receiver)
- Standard 50Hz hobby servo
- PWM via LEDC peripheral
- Pulse range: 500μs (0°) to 2500μs (180°)
- Default oscillation: 60° ↔ 90° at 500ms intervals

## Debugging Tips

1. **Check serial output** - Both devices print status to UART
2. **Test HTTP independently** - `curl http://192.168.4.2/arm?cmd=five`
3. **Verify WiFi connection** - arm-receiver logs "Connected!" when ready
4. **Check gesture confidence** - Logged as "GESTURE: name (0.xx)"

## Old Files

The `station/` directory contains the original arm-receiver code before reorganization. It can be safely deleted after verifying the new `arm-receiver/` works correctly.
