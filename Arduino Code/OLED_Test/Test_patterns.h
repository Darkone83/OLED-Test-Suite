#pragma once
#include <Arduino.h>

enum class TestPattern {
    FILL_CHAR,        // Fill with single character
    CHECKERBOARD,     // Alternating # and spaces
    CHARACTER_SET,    // Display all printable ASCII
    SCROLLING_TEXT,   // Scrolling message
    CONTRAST_SWEEP,   // Fade contrast up and down
    ROW_ADDRESS_TEST, // Test row mapping
    ALIGNMENT_TEST,   // Test column alignment
    CURSOR_BLINK,     // Show cursor and blink
    ALL_PIXELS,       // Fill with # to test all pixels
    NUMBERS,          // Fill with sequential numbers
    ALPHABET,         // Fill with alphabet
    CLEAR_TEST,       // Clear and verify
    ANIMATION_TEST,   // HW display shift, invert flash, fade out, blink
    BRIGHTNESS_TEST   // SW contrast sweep + HW fade out comparison
};

namespace TestPatterns {
    // Execute a test pattern on specified display(s)
    void run(uint8_t target, TestPattern pattern, const String& param = "");
    
    // Individual test functions
    void fillChar(uint8_t target, char ch);
    void checkerboard(uint8_t target);
    void characterSet(uint8_t target);
    void scrollingText(uint8_t target, const String& text);
    void contrastSweep(uint8_t target);
    void rowAddressTest(uint8_t target);
    void alignmentTest(uint8_t target);
    void cursorBlink(uint8_t target);
    void allPixels(uint8_t target);
    void numbers(uint8_t target);
    void alphabet(uint8_t target);
    void clearTest(uint8_t target);
    void animationTest(uint8_t target);
    void brightnessTest(uint8_t target);

    // Get pattern name
    const char* getPatternName(TestPattern pattern);
}