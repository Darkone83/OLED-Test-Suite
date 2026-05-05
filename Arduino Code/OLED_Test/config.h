#pragma once

// ========================================
// OLED_Test - Configuration
// ========================================

// --- I2C Bus 0 ---
#define SDA0_PIN  6
#define SCL0_PIN  7

// --- I2C Bus 1 ---
#define SDA1_PIN  8
#define SCL1_PIN  9

// --- Display Configuration ---
#define LCD_ADDR_DEFAULT  0x3C  // Most common US2066 address
#define LCD_ADDR_ALT      0x3D  // Alternative address (rare)

// --- RGB LED (Status) ---
#define RGB_LED_PIN       21
#define RGB_BRIGHTNESS    50    // 0-255, reasonable for status indication

// --- BLE Configuration ---
#define BLE_DEVICE_NAME   "OLED_Test"
#define BLE_MTU_SIZE      185   // Maximum BLE packet size

// --- Serial Configuration ---
#define SERIAL_BAUD       115200

// --- Version ---
#define FIRMWARE_VERSION  "1.1.0"