#include "test_patterns.h"
#include "display_manager.h"
#include "led_stat.h"
#include "ble_commands.h"

void TestPatterns::run(uint8_t target, TestPattern pattern, const String& param) {
    LedStat::setStatus(LedStatus::Testing);
    
    switch (pattern) {
        case TestPattern::FILL_CHAR:
            fillChar(target, param.length() > 0 ? param[0] : '#');
            break;
        case TestPattern::CHECKERBOARD:
            checkerboard(target);
            break;
        case TestPattern::CHARACTER_SET:
            characterSet(target);
            break;
        case TestPattern::SCROLLING_TEXT:
            scrollingText(target, param.length() > 0 ? param : "OLED Test Pattern");
            break;
        case TestPattern::CONTRAST_SWEEP:
            contrastSweep(target);
            break;
        case TestPattern::ROW_ADDRESS_TEST:
            rowAddressTest(target);
            break;
        case TestPattern::ALIGNMENT_TEST:
            alignmentTest(target);
            break;
        case TestPattern::CURSOR_BLINK:
            cursorBlink(target);
            break;
        case TestPattern::ALL_PIXELS:
            allPixels(target);
            break;
        case TestPattern::NUMBERS:
            numbers(target);
            break;
        case TestPattern::ALPHABET:
            alphabet(target);
            break;
        case TestPattern::CLEAR_TEST:
            clearTest(target);
            break;
    }
    
    // Restore LED - but not if BLE is connected (leave breathing rainbow)
    if (BLE_Commands::isConnected()) return;
    if (displayMgr.isDisplay0Connected() && displayMgr.isDisplay1Connected()) {
        LedStat::setStatus(LedStatus::Both_Displays);
    } else if (displayMgr.isDisplay0Connected()) {
        LedStat::setStatus(LedStatus::Display0_Only);
    } else if (displayMgr.isDisplay1Connected()) {
        LedStat::setStatus(LedStatus::Display1_Only);
    }
}

void TestPatterns::fillChar(uint8_t target, char ch) {
    String line = "";
    for (int i = 0; i < 20; ++i) line += ch;
    displayMgr.clear(target);
    for (int row = 0; row < 4; ++row) {
        displayMgr.writeRow(target, row, line);
    }
}

void TestPatterns::checkerboard(uint8_t target) {
    displayMgr.clear(target);
    for (int row = 0; row < 4; ++row) {
        String line = "";
        for (int col = 0; col < 20; ++col) {
            line += ((row + col) % 2 == 0) ? '#' : ' ';
        }
        displayMgr.writeRow(target, row, line);
    }
}

void TestPatterns::characterSet(uint8_t target) {
    displayMgr.clear(target);
    char ch = 0x20;
    for (int row = 0; row < 4; ++row) {
        String line = "";
        for (int col = 0; col < 20 && ch <= 0x7E; ++col) {
            line += ch++;
        }
        displayMgr.writeRow(target, row, line);
    }
}

void TestPatterns::scrollingText(uint8_t target, const String& text) {
    displayMgr.clear(target);
    String scrollText = "    " + text + "    ";
    int len = scrollText.length();
    for (int offset = 0; offset < len - 19; ++offset) {
        displayMgr.writeRow(target, 1, scrollText.substring(offset, offset + 20));
        delay(200);
        LedStat::loop();
    }
}

void TestPatterns::contrastSweep(uint8_t target) {
    displayMgr.clear(target);
    displayMgr.writeRow(target, 0, "Contrast Sweep");
    displayMgr.writeRow(target, 1, "0 -> 255 -> 0");
    for (int i = 0; i <= 255; i += 5) {
        displayMgr.setContrast(target, i);
        char buf[21];
        snprintf(buf, 21, "Level: %3d", i);
        displayMgr.writeRow(target, 2, buf);
        delay(50);
        LedStat::loop();
    }
    for (int i = 255; i >= 0; i -= 5) {
        displayMgr.setContrast(target, i);
        char buf[21];
        snprintf(buf, 21, "Level: %3d", i);
        displayMgr.writeRow(target, 2, buf);
        delay(50);
        LedStat::loop();
    }
    displayMgr.setContrast(target, 127);
    displayMgr.writeRow(target, 3, "Restored to 127");
}

void TestPatterns::rowAddressTest(uint8_t target) {
    displayMgr.clear(target);
    displayMgr.writeRow(target, 0, "Row 0: 0123456789AB");
    displayMgr.writeRow(target, 1, "Row 1: CDEFGHIJKLMN");
    displayMgr.writeRow(target, 2, "Row 2: OPQRSTUVWXYZ");
    displayMgr.writeRow(target, 3, "Row 3: abcdefghijkl");
}

void TestPatterns::alignmentTest(uint8_t target) {
    displayMgr.testAlignment(target);
}

void TestPatterns::cursorBlink(uint8_t target) {
    displayMgr.clear(target);
    displayMgr.writeRow(target, 0, "Cursor Test");
    displayMgr.setCursor(target, 0, 2);
    if (target == DISPLAY_0 || target == DISPLAY_BOTH) {
        US2066LCD* lcd0 = displayMgr.getDisplay0();
        if (lcd0) { lcd0->cursor(); lcd0->blink(); }
    }
    if (target == DISPLAY_1 || target == DISPLAY_BOTH) {
        US2066LCD* lcd1 = displayMgr.getDisplay1();
        if (lcd1) { lcd1->cursor(); lcd1->blink(); }
    }
    for (int i = 0; i < 50; ++i) { delay(100); LedStat::loop(); }
    if (target == DISPLAY_0 || target == DISPLAY_BOTH) {
        US2066LCD* lcd0 = displayMgr.getDisplay0();
        if (lcd0) { lcd0->noCursor(); lcd0->noBlink(); }
    }
    if (target == DISPLAY_1 || target == DISPLAY_BOTH) {
        US2066LCD* lcd1 = displayMgr.getDisplay1();
        if (lcd1) { lcd1->noCursor(); lcd1->noBlink(); }
    }
}

void TestPatterns::allPixels(uint8_t target) {
    displayMgr.clear(target);
    for (int row = 0; row < 4; ++row) {
        displayMgr.writeRow(target, row, "####################");
    }
}

void TestPatterns::numbers(uint8_t target) {
    displayMgr.clear(target);
    int num = 0;
    for (int row = 0; row < 4; ++row) {
        String line = "";
        for (int col = 0; col < 20; ++col) {
            line += String(num++ % 10);
        }
        displayMgr.writeRow(target, row, line);
    }
}

void TestPatterns::alphabet(uint8_t target) {
    displayMgr.clear(target);
    char ch = 'A';
    for (int row = 0; row < 4; ++row) {
        String line = "";
        for (int col = 0; col < 20; ++col) {
            line += ch;
            if (++ch > 'Z') ch = 'A';
        }
        displayMgr.writeRow(target, row, line);
    }
}

void TestPatterns::clearTest(uint8_t target) {
    displayMgr.clear(target);
}

const char* TestPatterns::getPatternName(TestPattern pattern) {
    switch (pattern) {
        case TestPattern::FILL_CHAR:        return "FILL";
        case TestPattern::CHECKERBOARD:     return "CHECKER";
        case TestPattern::CHARACTER_SET:    return "CHARSET";
        case TestPattern::SCROLLING_TEXT:   return "SCROLL";
        case TestPattern::CONTRAST_SWEEP:   return "CONTRAST";
        case TestPattern::ROW_ADDRESS_TEST: return "ROWTEST";
        case TestPattern::ALIGNMENT_TEST:   return "ALIGN";
        case TestPattern::CURSOR_BLINK:     return "CURSOR";
        case TestPattern::ALL_PIXELS:       return "PIXELS";
        case TestPattern::NUMBERS:          return "NUMBERS";
        case TestPattern::ALPHABET:         return "ALPHABET";
        case TestPattern::CLEAR_TEST:       return "CLEAR";
        default:                            return "UNKNOWN";
    }
}