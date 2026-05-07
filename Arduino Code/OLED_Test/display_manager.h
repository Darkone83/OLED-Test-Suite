#pragma once
#include "us2066.h"
#include <Arduino.h>
#include <Wire.h>

// Display target identifiers
#define DISPLAY_0     0
#define DISPLAY_1     1
#define DISPLAY_BOTH  0xFF

class DisplayManager {
public:
    DisplayManager();

    // Initialize both displays
    void begin();

    // Scan I2C buses and detect displays
    bool scanBuses();

    // Display control - target: 0, 1, or 0xFF for both
    void writeText(uint8_t target, uint8_t row, uint8_t col, const String& text);
    void writeRow(uint8_t target, uint8_t row, const String& text);
    void clear(uint8_t target);
    void home(uint8_t target);
    void setCursor(uint8_t target, uint8_t col, uint8_t row);
    
    // Display configuration
    void setContrast(uint8_t target, uint8_t level);
    void setRowMapping(uint8_t target, RowMappingType type);
    void setColumnOffset(uint8_t target, int8_t offset);
    void testAlignment(uint8_t target);
    void displayOn(uint8_t target);
    void displayOff(uint8_t target);
    void setInvert(uint8_t target, bool invert);
    void setFadeMode(uint8_t target, uint8_t mode, uint8_t interval);

    // Query functions
    bool isDisplay0Connected() const { return _disp0_present; }
    bool isDisplay1Connected() const { return _disp1_present; }
    String getDisplayContent(uint8_t display);
    String getStatusJSON();

    // Get display objects (for advanced control)
    US2066LCD* getDisplay0() { return _disp0_present ? &_lcd0 : nullptr; }
    US2066LCD* getDisplay1() { return _disp1_present ? &_lcd1 : nullptr; }

private:
    TwoWire _wire0 = TwoWire(0);  // I2C bus 0 for display 0
    TwoWire _wire1 = TwoWire(1);  // I2C bus 1 for display 1
    
    US2066LCD _lcd0;  // Bus 0 (SDA0_PIN, SCL0_PIN)
    US2066LCD _lcd1;  // Bus 1 (SDA1_PIN, SCL1_PIN)
    
    bool _disp0_present = false;
    bool _disp1_present = false;
    uint8_t _disp0_addr = 0x3C;
    uint8_t _disp1_addr = 0x3C;

    // Helper to check if target is valid
    bool _isValidTarget(uint8_t target, uint8_t display);
};

extern DisplayManager displayMgr;  // Global instance