#pragma once
#include <Arduino.h>
#include <Wire.h>

// I2C control bytes for US2066
static constexpr uint8_t CTRL_CMD  = 0x80;  // Command
static constexpr uint8_t CTRL_DATA = 0x40;  // Data

enum RowMappingType : uint8_t {
  ROW_MAPPING_SEQUENTIAL,      // 0x00, 0x20, 0x40, 0x60 — matches NHD-0420CW-AB3 DDRAM table (default)
  ROW_MAPPING_STANDARD,        // 0x00, 0x40, 0x14, 0x54 — common HD44780 20x4 (not this display)
  ROW_MAPPING_ALTERNATIVE,     // 0x00, 0x20, 0x14, 0x34 — some alternate vendor configs
};

class US2066LCD {
public:
  US2066LCD();

  bool begin(int sda, int scl, int rst = -1, uint8_t addr = 0x3C, TwoWire* wire = &Wire);

  // --- Alignment Configuration ---
  void setRowMapping(RowMappingType type);
  void setGlobalColumnOffset(int8_t offset);  // -3 to +3 typical
  void setCustomRowMapping(uint8_t r0, uint8_t r1, uint8_t r2, uint8_t r3);
  void testAlignment();  // Writes test pattern

  // --- Display Control ---
  void command(uint8_t cmd);
  size_t write(uint8_t ch);
  void print(const char* s);
  void print(const String& s) { print(s.c_str()); }

  void clear();
  void home();
  void displayOn(bool cursor = false, bool blink = false);
  void noDisplay();
  void setInvert(bool invert);  // REV bit via Function Set RE=1: 0x2B=inverted, 0x2A=normal
  void cursor();
  void noCursor();
  void blink();
  void noBlink();

  void setCursor(uint8_t col, uint8_t row);
  void writeRow(uint8_t row, const String& text);

  // --- US2066-specific Features ---
  bool setContrast(uint8_t level);  // 0x00–0xFF
  bool supportsContrast() const { return _contrastCapable; }
  void setI2CClock(uint32_t hz);
  void shiftDisplay(bool right, uint8_t steps, uint16_t stepDelayMs); // Fundamental cmd 0x18/0x1C
  void setFadeMode(uint8_t mode, uint8_t interval);                   // OLED cmd 0x23 — mode: 0=off 1=fade 2=blink

  // --- Content Retrieval ---
  String getRowContent(uint8_t row) const;
  String getAllContent() const;

  // --- Accessors ---
  uint8_t address() const { return _addr; }
  int8_t  pinSDA()  const { return _sda; }
  int8_t  pinSCL()  const { return _scl; }
  int8_t  pinRST()  const { return _rst; }
  uint8_t cols()    const { return _cols; }
  uint8_t rows()    const { return _rows; }
  bool    isInitialized() const { return _inited; }

private:
  void writeCmd(uint8_t c);
  void writeData(uint8_t d);
  void enterOledCmdSet();
  void exitOledCmdSet();

  // --- Hardware State ---
  TwoWire* _wire  = nullptr;  // I2C bus instance
  uint8_t _addr   = 0x3C;
  int8_t  _sda    = -1;
  int8_t  _scl    = -1;
  int8_t  _rst    = -1;
  bool    _inited = false;
  bool    _contrastCapable = true;
  bool    _i2cError = false;

  // --- Display Configuration ---
  uint8_t _cols = 20;
  uint8_t _rows = 4;
  uint8_t _row_addresses[4] = {0x00, 0x20, 0x40, 0x60};  // Sequential default
  int8_t  _global_col_offset = 0;

  // --- Display State ---
  bool     _disp_on = true;
  bool     _cur_on  = false;
  bool     _blink   = false;
  uint8_t  _cursor_row = 0;
  uint8_t  _cursor_col = 0;
  char     _rows_buf[4][21] = {{0}};  // Content buffer
};