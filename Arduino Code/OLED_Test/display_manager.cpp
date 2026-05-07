#include "display_manager.h"
#include "config.h"

DisplayManager displayMgr;  // Global instance

DisplayManager::DisplayManager() {}

void DisplayManager::begin() {
    _disp0_present = false;
    _disp1_present = false;
}

bool DisplayManager::scanBuses() {
    Serial.println("Scanning I2C buses for displays...");
    
    // Try to initialize display 0 on bus 0 (pins 6/7)
    Serial.print("  Bus 0 (SDA:");
    Serial.print(SDA0_PIN);
    Serial.print(" SCL:");
    Serial.print(SCL0_PIN);
    Serial.print(") ... ");
    
    // Try 0x3C first
    _disp0_present = _lcd0.begin(SDA0_PIN, SCL0_PIN, -1, LCD_ADDR_DEFAULT, &_wire0);
    uint8_t disp0_addr = LCD_ADDR_DEFAULT;
    
    if (!_disp0_present) {
        // Try alternate address 0x3D
        _disp0_present = _lcd0.begin(SDA0_PIN, SCL0_PIN, -1, LCD_ADDR_ALT, &_wire0);
        disp0_addr = LCD_ADDR_ALT;
    }
    
    if (_disp0_present) {
        _disp0_addr = disp0_addr;
        Serial.print("FOUND at 0x");
        Serial.println(disp0_addr, HEX);
        _lcd0.clear();
        _lcd0.writeRow(0, "Display 0: Ready");
        char buf[21];
        snprintf(buf, 21, "SDA:%d SCL:%d", SDA0_PIN, SCL0_PIN);
        _lcd0.writeRow(1, buf);
        snprintf(buf, 21, "I2C Addr: 0x%02X", disp0_addr);
        _lcd0.writeRow(2, buf);
    } else {
        Serial.println("NOT FOUND");
    }

    // Try to initialize display 1 on bus 1 (pins 8/9)
    Serial.print("  Bus 1 (SDA:");
    Serial.print(SDA1_PIN);
    Serial.print(" SCL:");
    Serial.print(SCL1_PIN);
    Serial.print(") ... ");
    
    // Try 0x3C first
    _disp1_present = _lcd1.begin(SDA1_PIN, SCL1_PIN, -1, LCD_ADDR_DEFAULT, &_wire1);
    uint8_t disp1_addr = LCD_ADDR_DEFAULT;
    
    if (!_disp1_present) {
        // Try alternate address 0x3D
        _disp1_present = _lcd1.begin(SDA1_PIN, SCL1_PIN, -1, LCD_ADDR_ALT, &_wire1);
        disp1_addr = LCD_ADDR_ALT;
    }
    
    if (_disp1_present) {
        _disp1_addr = disp1_addr;
        Serial.print("FOUND at 0x");
        Serial.println(disp1_addr, HEX);
        _lcd1.clear();
        _lcd1.writeRow(0, "Display 1: Ready");
        char buf[21];
        snprintf(buf, 21, "SDA:%d SCL:%d", SDA1_PIN, SCL1_PIN);
        _lcd1.writeRow(1, buf);
        snprintf(buf, 21, "I2C Addr: 0x%02X", disp1_addr);
        _lcd1.writeRow(2, buf);
    } else {
        Serial.println("NOT FOUND");
    }

    Serial.print("\nScan complete: ");
    if (_disp0_present && _disp1_present) {
        Serial.println("Both displays detected");
    } else if (_disp0_present) {
        Serial.println("Display 0 only (Bus 0: pins 6/7)");
    } else if (_disp1_present) {
        Serial.println("Display 1 only (Bus 1: pins 8/9)");
    } else {
        Serial.println("No displays found!");
    }

    return _disp0_present || _disp1_present;
}

bool DisplayManager::_isValidTarget(uint8_t target, uint8_t display) {
    if (target == DISPLAY_BOTH) return true;
    if (target == display) return true;
    return false;
}

void DisplayManager::writeText(uint8_t target, uint8_t row, uint8_t col, const String& text) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.setCursor(col, row);
        _lcd0.print(text);
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.setCursor(col, row);
        _lcd1.print(text);
    }
}

void DisplayManager::writeRow(uint8_t target, uint8_t row, const String& text) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.writeRow(row, text);
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.writeRow(row, text);
    }
}

void DisplayManager::clear(uint8_t target) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.clear();
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.clear();
    }
}

void DisplayManager::home(uint8_t target) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.home();
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.home();
    }
}

void DisplayManager::setCursor(uint8_t target, uint8_t col, uint8_t row) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.setCursor(col, row);
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.setCursor(col, row);
    }
}

void DisplayManager::setContrast(uint8_t target, uint8_t level) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.setContrast(level);
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.setContrast(level);
    }
}

void DisplayManager::setRowMapping(uint8_t target, RowMappingType type) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.setRowMapping(type);
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.setRowMapping(type);
    }
}

void DisplayManager::setColumnOffset(uint8_t target, int8_t offset) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.setGlobalColumnOffset(offset);
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.setGlobalColumnOffset(offset);
    }
}

void DisplayManager::testAlignment(uint8_t target) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) {
        _lcd0.testAlignment();
    }
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) {
        _lcd1.testAlignment();
    }
}

void DisplayManager::displayOn(uint8_t target) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) _lcd0.displayOn();
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) _lcd1.displayOn();
}

void DisplayManager::displayOff(uint8_t target) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) _lcd0.noDisplay();
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) _lcd1.noDisplay();
}

void DisplayManager::setInvert(uint8_t target, bool invert) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) _lcd0.setInvert(invert);
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) _lcd1.setInvert(invert);
}

void DisplayManager::setFadeMode(uint8_t target, uint8_t mode, uint8_t interval) {
    if (_disp0_present && _isValidTarget(target, DISPLAY_0)) _lcd0.setFadeMode(mode, interval);
    if (_disp1_present && _isValidTarget(target, DISPLAY_1)) _lcd1.setFadeMode(mode, interval);
}

String DisplayManager::getDisplayContent(uint8_t display) {
    if (display == DISPLAY_0 && _disp0_present) {
        return _lcd0.getAllContent();
    } else if (display == DISPLAY_1 && _disp1_present) {
        return _lcd1.getAllContent();
    }
    return "";
}

String DisplayManager::getStatusJSON() {
    String json = "{";
    
    // Display 0 status
    json += "\"display0\":{";
    json += "\"connected\":";
    json += _disp0_present ? "true" : "false";
    if (_disp0_present) {
        char addr[7];
        snprintf(addr, sizeof(addr), "0x%02X", _disp0_addr);
        json += ",\"addr\":\"" + String(addr) + "\"";
        json += ",\"sda\":" + String(SDA0_PIN);
        json += ",\"scl\":" + String(SCL0_PIN);
        json += ",\"rows\":4,\"cols\":20";
    }
    json += "},";
    
    // Display 1 status
    json += "\"display1\":{";
    json += "\"connected\":";
    json += _disp1_present ? "true" : "false";
    if (_disp1_present) {
        char addr[7];
        snprintf(addr, sizeof(addr), "0x%02X", _disp1_addr);
        json += ",\"addr\":\"" + String(addr) + "\"";
        json += ",\"sda\":" + String(SDA1_PIN);
        json += ",\"scl\":" + String(SCL1_PIN);
        json += ",\"rows\":4,\"cols\":20";
    }
    json += "},";
    
    // Overall status
    unsigned long s = millis() / 1000;
    char uptime[16];
    snprintf(uptime, sizeof(uptime), "%02lu:%02lu:%02lu", s/3600, (s%3600)/60, s%60);
    json += "\"firmware\":\"" + String(FIRMWARE_VERSION) + "\"";
    json += ",\"uptime\":\"" + String(uptime) + "\"";
    json += "}";
    
    return json;
}