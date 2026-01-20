/**
 * @file camera_pins.h
 * @brief Camera GPIO pin definitions for XIAO ESP32S3 Sense
 *
 * This header defines the GPIO pin mapping for the OV2640 camera
 * module on the Seeed Studio XIAO ESP32S3 Sense board.
 *
 * Camera Interface:
 * - 8-bit parallel data bus (D0-D7 mapped to Y2-Y9)
 * - SCCB (I2C-like) control interface for camera registers
 * - Sync signals: VSYNC, HREF, PCLK
 * - External clock: XCLK (16MHz)
 */

#pragma once

// Power control pins (unused on XIAO ESP32S3 Sense)
#define PWDN_GPIO_NUM     -1    // Power down (not connected)
#define RESET_GPIO_NUM    -1    // Hardware reset (not connected)

// Clock pins
#define XCLK_GPIO_NUM     10    // External clock output to camera

// SCCB (I2C) control interface
#define SIOD_GPIO_NUM     40    // SCCB data (SDA)
#define SIOC_GPIO_NUM     39    // SCCB clock (SCL)

// 8-bit parallel data bus
// Y2-Y9 map to D0-D7 of the camera sensor
#define Y9_GPIO_NUM       48    // D7 (MSB)
#define Y8_GPIO_NUM       11    // D6
#define Y7_GPIO_NUM       12    // D5
#define Y6_GPIO_NUM       14    // D4
#define Y5_GPIO_NUM       16    // D3
#define Y4_GPIO_NUM       18    // D2
#define Y3_GPIO_NUM       17    // D1
#define Y2_GPIO_NUM       15    // D0 (LSB)

// Sync signals
#define VSYNC_GPIO_NUM    38    // Vertical sync (frame start)
#define HREF_GPIO_NUM     47    // Horizontal reference (line valid)
#define PCLK_GPIO_NUM     13    // Pixel clock
