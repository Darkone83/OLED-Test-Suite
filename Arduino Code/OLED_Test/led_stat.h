#pragma once

enum class LedStatus {
    Booting,          // White - startup/initialization
    Scanning,         // Blinking purple - scanning I2C buses
    Display0_Only,    // Green - only bus 0 has display
    Display1_Only,    // Blue - only bus 1 has display
    Both_Displays,    // Cyan - both buses have displays
    Testing,          // Blinking yellow - running test patterns
    BleConnected,     // Breathing RGB rainbow - BLE client connected
    Error             // Red - no displays found or I2C failure
};

namespace LedStat {
    void begin();
    void setStatus(LedStatus status);
    void loop();
}