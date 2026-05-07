/*
 * OLED_Test - Dual US2066 Display Tester
 * 
 * Hardware:
 *   - ESP32 (any variant with RGB LED)
 *   - Two I2C buses for testing displays independently
 *     - Bus 0: SDA=6, SCL=7
 *     - Bus 1: SDA=8, SCL=9
 *   - Status RGB LED on pin 21
 * 
 * Features:
 *   - Dual display testing (0x3C on each bus)
 *   - BLE command interface (Nordic UART service)
 *   - Serial command mirror
 *   - Comprehensive test patterns
 *   - Visual status indication via RGB LED
 *   - Auto-test mode (cycles through patterns)
 * 
 * LED Status:
 *   White   - Booting
 *   Purple  - Scanning (blinking)
 *   Green   - Display 0 only
 *   Blue    - Display 1 only
 *   Cyan    - Both displays
 *   Yellow  - Running tests (blinking)
 *   Red     - Error / No displays
 * 
 * BLE Commands:
 *   [target]:[command]:[params]
 *   
 *   Targets: 0 (display 0), 1 (display 1), * (both)
 *   
 *   Examples:
 *     0:WRITE:0,0,Hello World
 *     1:CLEAR
 *     *:TEST:FILL:#
 *     0:CONFIG:CONTRAST:200
 *     *:TEST:CHECKER
 *     0:READ:ALL
 *     *:INFO:STATUS
 * 
 * Version: 1.2.0
 * Team: Team Resurgent
 */

#include "config.h"
#include "led_stat.h"
#include "display_manager.h"
#include "test_patterns.h"
#include "ble_commands.h"

// Auto-test mode state
static bool autoTestEnabled = false;
static unsigned long lastTestMs = 0;
static uint8_t currentTestIndex = 0;
static const uint32_t TEST_INTERVAL_MS = 3000;

// Non-blocking serial input buffer
static char   serialBuf[256];
static uint8_t serialBufLen = 0;

// Test pattern sequence for auto-test
static const TestPattern autoTestSequence[] = {
    TestPattern::FILL_CHAR,
    TestPattern::CHECKERBOARD,
    TestPattern::CHARACTER_SET,
    TestPattern::NUMBERS,
    TestPattern::ALPHABET,
    TestPattern::ALIGNMENT_TEST,
    TestPattern::ROW_ADDRESS_TEST,
    TestPattern::ANIMATION_TEST
};
static const uint8_t NUM_AUTO_TESTS = sizeof(autoTestSequence) / sizeof(autoTestSequence[0]);

void startAutoTest();
void stopAutoTest();
void runAutoTestLoop();
void onBLEConnect();
void onBLEDisconnect();
void printHelp();
void printHelpTopic(const String& topic);
void printStatus();

void setup() {
    // Start serial but DO NOT wait for USB host.
    // With CDC enabled, waiting here stalls boot entirely when running on
    // standalone power (no PC connected). BLE is independent of USB and
    // must come up regardless.
    Serial.begin(SERIAL_BAUD);
    // Brief non-blocking pause - if a host connects in this window we get
    // early output, but we never block on it.
    unsigned long t = millis();
    while (!Serial && millis() - t < 500) {}

    Serial.println("\n\n========================================");
    Serial.println("OLED_Test v" FIRMWARE_VERSION);
    Serial.println("Dual US2066 Display Tester");
    Serial.println("========================================\n");

    // Initialize status LED
    LedStat::begin();
    Serial.println("LED: Initialized");

    // Initialize display manager
    displayMgr.begin();
    
    // Scan for displays
    LedStat::setStatus(LedStatus::Scanning);
    bool found = displayMgr.scanBuses();

    if (!found) {
        Serial.println("\nERROR: No displays detected!");
        Serial.println("Check I2C connections and display addresses.");
        LedStat::setStatus(LedStatus::Error);
    } else {
        // Set LED based on detection results
        Serial.println("\n========================================");
        Serial.println("DETECTION SUMMARY:");
        if (displayMgr.isDisplay0Connected()) {
            Serial.println("  ✓ Display 0: Bus 0 (GPIO 6/7)");
        } else {
            Serial.println("  ✗ Display 0: Not found");
        }
        if (displayMgr.isDisplay1Connected()) {
            Serial.println("  ✓ Display 1: Bus 1 (GPIO 8/9)");
        } else {
            Serial.println("  ✗ Display 1: Not found");
        }
        Serial.println("========================================\n");
        
        if (displayMgr.isDisplay0Connected() && displayMgr.isDisplay1Connected()) {
            LedStat::setStatus(LedStatus::Both_Displays);
            Serial.println("Status: Both displays ready");
        } else if (displayMgr.isDisplay0Connected()) {
            LedStat::setStatus(LedStatus::Display0_Only);
            Serial.println("Status: Display 0 ready (Bus 0 only)");
        } else {
            LedStat::setStatus(LedStatus::Display1_Only);
            Serial.println("Status: Display 1 ready (Bus 1 only)");
        }

        // Show version on displays
        delay(2000);
        displayMgr.clear(DISPLAY_BOTH);
        displayMgr.writeRow(DISPLAY_BOTH, 0, "OLED_Test v" FIRMWARE_VERSION);
        displayMgr.writeRow(DISPLAY_BOTH, 1, "Auto-Test Starting..");
        delay(2000);

        // Start auto-test mode
        Serial.println("\n*** AUTO-TEST MODE ENABLED ***");
        Serial.println("Send 'stop' to halt, 'start' to resume");
        startAutoTest();
    }

    // Initialize BLE
    Serial.println("\nInitializing BLE...");
    BLE_Commands::begin(BLE_DEVICE_NAME);
    BLE_Commands::setAutoTestCallback(stopAutoTest);  // Stop auto-test on BLE commands
    BLE_Commands::setConnectionCallbacks(onBLEConnect, onBLEDisconnect);  // Handle BLE connect/disconnect
    
    Serial.println("\n========================================");
    Serial.println("Setup complete!");
    Serial.println("BLE device name: " BLE_DEVICE_NAME);
    Serial.println("Serial commands enabled");
    Serial.println("========================================\n");
    
    printHelp();
}

void loop() {
    LedStat::loop();
    BLE_Commands::loop();

    if (autoTestEnabled && !BLE_Commands::isConnected()) {
        runAutoTestLoop();
    }

    // Non-blocking serial: consume all available bytes this tick
    while (Serial.available()) {
        char c = (char)Serial.read();

        if (c == '\n' || c == '\r') {
            if (serialBufLen > 0) {
                serialBuf[serialBufLen] = '\0';
                String cmd = String(serialBuf);
                serialBufLen = 0;
                cmd.trim();

                if (cmd.equalsIgnoreCase("help")) {
                    printHelp();
                } else if (cmd.length() > 5 && cmd.substring(0, 5).equalsIgnoreCase("help ")) {
                    printHelpTopic(cmd.substring(5));
                } else if (cmd.equalsIgnoreCase("status")) {
                    printStatus();
                } else if (cmd.equalsIgnoreCase("ping")) {
                    Serial.println("PONG v" FIRMWARE_VERSION);
                } else if (cmd.equalsIgnoreCase("start"))  startAutoTest();
                else if (cmd.equalsIgnoreCase("stop"))   stopAutoTest();
                else if (cmd.equalsIgnoreCase("demo"))   { stopAutoTest(); runDemo(); }
                else if (cmd.equalsIgnoreCase("reboot")) {
                    Serial.println("Rebooting...");
                    Serial.flush();
                    delay(100);
                    ESP.restart();
                }
                else if (cmd.equalsIgnoreCase("blank")) {
                    stopAutoTest();
                    displayMgr.clear(DISPLAY_BOTH);
                    Serial.println("OK");
                }
                else {
                    stopAutoTest();
                    // Parse and execute display command directly
                    // Same format as BLE: target:command:params
                    int colonPos = cmd.indexOf(':');
                    if (colonPos <= 0) {
                        Serial.println("ERROR: Invalid format. Use target:command:params");
                        return;
                    }
                    char t = cmd.charAt(0);
                    uint8_t target;
                    if      (t == '0') target = DISPLAY_0;
                    else if (t == '1') target = DISPLAY_1;
                    else if (t == '*') target = DISPLAY_BOTH;
                    else { Serial.println("ERROR: Invalid target (use 0, 1, or *)"); return; }

                    String cmdPart = cmd.substring(colonPos + 1);
                    cmdPart.trim();

                    if (cmdPart.startsWith("WRITE:")) {
                        String p = cmdPart.substring(6);
                        int c1 = p.indexOf(','), c2 = p.indexOf(',', c1 + 1);
                        if (c1 > 0 && c2 > c1) {
                            displayMgr.writeText(target, p.substring(0, c1).toInt(),
                                                         p.substring(c1+1, c2).toInt(),
                                                         p.substring(c2+1));
                            Serial.println("OK");
                        } else { Serial.println("ERROR: WRITE needs row,col,text"); }
                    } else if (cmdPart.equals("CLEAR")) {
                        displayMgr.clear(target);
                        Serial.println("OK");
                    } else if (cmdPart.startsWith("TEST:")) {
                        String tn = cmdPart.substring(5);
                        int ci = tn.indexOf(':');
                        String testName = (ci > 0) ? tn.substring(0, ci) : tn;
                        String param    = (ci > 0) ? tn.substring(ci + 1) : "";
                        TestPattern pat;
                        bool found = true;
                        if      (testName.equals("FILL"))     pat = TestPattern::FILL_CHAR;
                        else if (testName.equals("CHECKER"))  pat = TestPattern::CHECKERBOARD;
                        else if (testName.equals("CHARSET"))  pat = TestPattern::CHARACTER_SET;
                        else if (testName.equals("NUMBERS"))  pat = TestPattern::NUMBERS;
                        else if (testName.equals("ALPHABET")) pat = TestPattern::ALPHABET;
                        else if (testName.equals("ALIGN"))    pat = TestPattern::ALIGNMENT_TEST;
                        else if (testName.equals("ROWTEST"))  pat = TestPattern::ROW_ADDRESS_TEST;
                        else if (testName.equals("SCROLL"))   pat = TestPattern::SCROLLING_TEXT;
                        else if (testName.equals("CONTRAST")) pat = TestPattern::CONTRAST_SWEEP;
                        else if (testName.equals("CURSOR"))   pat = TestPattern::CURSOR_BLINK;
                        else if (testName.equals("PIXELS"))   pat = TestPattern::ALL_PIXELS;
                        else if (testName.equals("ANIMATE"))  pat = TestPattern::ANIMATION_TEST;
                        else { Serial.println("ERROR: Unknown test pattern"); found = false; }
                        if (found) { TestPatterns::run(target, pat, param); Serial.println("OK"); }
                    } else if (cmdPart.startsWith("CONFIG:CONTRAST:")) {
                        int lv = cmdPart.substring(16).toInt();
                        if (lv >= 0 && lv <= 255) { displayMgr.setContrast(target, lv); Serial.println("OK"); }
                        else Serial.println("ERROR: Contrast must be 0-255");
                    } else if (cmdPart.startsWith("CONFIG:ROWMAP:")) {
                        String type = cmdPart.substring(14);
                        if      (type.equals("SEQ")) { displayMgr.setRowMapping(target, ROW_MAPPING_SEQUENTIAL);  Serial.println("OK"); }
                        else if (type.equals("STD")) { displayMgr.setRowMapping(target, ROW_MAPPING_STANDARD);    Serial.println("OK"); }
                        else if (type.equals("ALT")) { displayMgr.setRowMapping(target, ROW_MAPPING_ALTERNATIVE); Serial.println("OK"); }
                        else Serial.println("ERROR: ROWMAP must be SEQ, STD, or ALT");
                    } else if (cmdPart.startsWith("CONFIG:OFFSET:")) {
                        displayMgr.setColumnOffset(target, cmdPart.substring(14).toInt());
                        Serial.println("OK");
                    } else if (cmdPart.equals("READ:ALL")) {
                        if (target == DISPLAY_BOTH) Serial.println("ERROR: READ needs display 0 or 1");
                        else Serial.println(displayMgr.getDisplayContent(target));
                    } else if (cmdPart.equals("INFO:STATUS")) {
                        Serial.println(displayMgr.getStatusJSON());
                    } else if (cmdPart.equals("INFO:VERSION")) {
                        Serial.println("v" FIRMWARE_VERSION);
                    } else if (cmdPart.equals("DISPLAY:ON")) {
                        displayMgr.displayOn(target);
                        Serial.println("OK");
                    } else if (cmdPart.equals("DISPLAY:OFF")) {
                        displayMgr.displayOff(target);
                        Serial.println("OK");
                    } else if (cmdPart.equals("CONFIG:INVERT:ON")) {
                        displayMgr.setInvert(target, true);
                        Serial.println("OK");
                    } else if (cmdPart.equals("CONFIG:INVERT:OFF")) {
                        displayMgr.setInvert(target, false);
                        Serial.println("OK");
                    } else {
                        Serial.println("ERROR: Unknown command. Type 'help' for reference.");
                    }
                }
            }
        } else {
            // Guard against buffer overflow
            if (serialBufLen < sizeof(serialBuf) - 1) {
                serialBuf[serialBufLen++] = c;
            }
        }
    }
}

void printHelp() {
    Serial.println("\n========================================");
    Serial.println(" OLED_Test v" FIRMWARE_VERSION " Command Reference");
    Serial.println("========================================");
    Serial.println(" Usage: help <topic> for details");
    Serial.println(" Topics: serial, format, display, test, config, query");
    Serial.println("========================================");

    Serial.println("\n-- Serial-Only Commands --");
    Serial.println("  help [topic]       This reference, or detail on a topic");
    Serial.println("  status             Hardware and BLE status summary");
    Serial.println("  ping               Returns PONG vX.X.X - port alive check");
    Serial.println("  start              Start auto-test pattern cycle");
    Serial.println("  stop               Stop auto-test pattern cycle");
    Serial.println("  blank              Clear both displays, stop auto-test");
    Serial.println("  demo               Run built-in demo sequence");
    Serial.println("  reboot             Flush serial and restart device");

    Serial.println("\n-- BLE/Serial Commands (Format: target:command:params) --");
    Serial.println("  Target REQUIRED: 0 = Disp 0, 1 = Disp 1, * = Both");
    Serial.println("  e.g.  *:INFO:STATUS   *:CLEAR   0:DISPLAY:OFF");
    Serial.println("  Display : WRITE, CLEAR, READ, DISPLAY:ON, DISPLAY:OFF");
    Serial.println("  Test    : TEST:FILL/CHECKER/CHARSET/NUMBERS/ALPHABET");
    Serial.println("            TEST:ALIGN/ROWTEST/SCROLL/CONTRAST/CURSOR/PIXELS");
    Serial.println("            TEST:ANIMATE");
    Serial.println("  Config  : CONFIG:CONTRAST/ROWMAP/OFFSET/INVERT");
    Serial.println("  Query   : INFO:STATUS, INFO:VERSION");
    Serial.println("\n  Type 'help <topic>' for details.");
    Serial.println("  Topics : serial, format, display, test, config, query");
    Serial.println("========================================\n");
}

void printHelpTopic(const String& topic) {
    if (topic.equalsIgnoreCase("serial")) {
        Serial.println("\n========================================");
        Serial.println(" Serial-Only Commands");
        Serial.println("========================================");
        Serial.println("");
        Serial.println("  help [topic]");
        Serial.println("    Show command reference. Optional topic:");
        Serial.println("    serial, format, display, test, config, query");
        Serial.println("    Example: help test");
        Serial.println("");
        Serial.println("  ping");
        Serial.println("    Returns 'PONG vX.X.X'. Use from PC app to verify");
        Serial.println("    the serial port is connected and firmware is running.");
        Serial.println("");
        Serial.println("  status");
        Serial.println("    Print firmware version, display connection state,");
        Serial.println("    BLE connection state, and auto-test state.");
        Serial.println("");
        Serial.println("  start");
        Serial.println("    Start the auto-test cycle. Cycles through all test");
        Serial.println("    patterns every 3 seconds. Requires at least one");
        Serial.println("    display to be connected.");
        Serial.println("");
        Serial.println("  stop");
        Serial.println("    Stop the auto-test cycle. Displays retain last content.");
        Serial.println("");
        Serial.println("  blank");
        Serial.println("    Stop auto-test and clear both displays immediately.");
        Serial.println("    Equivalent to: stop + *:CLEAR");
        Serial.println("");
        Serial.println("  demo");
        Serial.println("    Run a built-in demo sequence showing welcome screen,");
        Serial.println("    fill, checkerboard, charset, numbers, alignment, and");
        Serial.println("    scrolling text. Stops auto-test first.");
        Serial.println("");
        Serial.println("  reboot");
        Serial.println("    Flush serial output then call ESP.restart().");
        Serial.println("    BLE connection will drop and re-advertise after boot.");
        Serial.println("========================================\n");

    } else if (topic.equalsIgnoreCase("format")) {
        Serial.println("\n========================================");
        Serial.println(" Command Format");
        Serial.println("========================================");
        Serial.println("");
        Serial.println("  Syntax: [target]:[command]:[params]");
        Serial.println("");
        Serial.println("  target:");
        Serial.println("    0  = Display 0 only (Bus 0, SDA=6, SCL=7)");
        Serial.println("    1  = Display 1 only (Bus 1, SDA=8, SCL=9)");
        Serial.println("    *  = Both displays");
        Serial.println("");
        Serial.println("  Commands are case-sensitive (uppercase).");
        Serial.println("  Terminate with newline (\\n or \\r\\n).");
        Serial.println("  Responses: OK on success, ERROR: <reason> on failure.");
        Serial.println("");
        Serial.println("  Examples:");
        Serial.println("    0:WRITE:0,0,Hello World");
        Serial.println("    *:CLEAR");
        Serial.println("    1:TEST:CHECKER");
        Serial.println("    0:CONFIG:CONTRAST:200");
        Serial.println("    *:INFO:STATUS");
        Serial.println("========================================\n");

    } else if (topic.equalsIgnoreCase("display")) {
        Serial.println("\n========================================");
        Serial.println(" Display Commands");
        Serial.println("========================================");
        Serial.println("");
        Serial.println("  [t]:WRITE:row,col,text");
        Serial.println("    Write text to display at given row and column.");
        Serial.println("    row  : 0-3");
        Serial.println("    col  : 0-19");
        Serial.println("    text : up to (20 - col) characters");
        Serial.println("    Example: 0:WRITE:0,0,Hello World");
        Serial.println("    Example: *:WRITE:2,4,Centered-ish");
        Serial.println("");
        Serial.println("  [t]:CLEAR");
        Serial.println("    Clear all rows on target display(s).");
        Serial.println("    Example: *:CLEAR");
        Serial.println("    Example: 1:CLEAR");
        Serial.println("");
        Serial.println("  [t]:READ:ALL");
        Serial.println("    Dump buffered display content as text.");
        Serial.println("    Target must be 0 or 1 (not *).");
        Serial.println("    Example: 0:READ:ALL");
        Serial.println("");
        Serial.println("  [t]:DISPLAY:ON");
        Serial.println("    Turn display on (pixels visible).");
        Serial.println("    Example: *:DISPLAY:ON");
        Serial.println("");
        Serial.println("  [t]:DISPLAY:OFF");
        Serial.println("    Turn display off (blank, no power saving).");
        Serial.println("    Content is preserved in buffer.");
        Serial.println("    Example: *:DISPLAY:OFF");
        Serial.println("========================================\n");

    } else if (topic.equalsIgnoreCase("test")) {
        Serial.println("\n========================================");
        Serial.println(" Test Pattern Commands");
        Serial.println("========================================");
        Serial.println("");
        Serial.println("  [t]:TEST:FILL:X");
        Serial.println("    Fill all 4 rows with character X.");
        Serial.println("    Example: *:TEST:FILL:#");
        Serial.println("");
        Serial.println("  [t]:TEST:CHECKER");
        Serial.println("    Alternating # and space checkerboard.");
        Serial.println("");
        Serial.println("  [t]:TEST:CHARSET");
        Serial.println("    Display ASCII characters 0x20 through 0x7E.");
        Serial.println("    Useful for verifying character ROM.");
        Serial.println("");
        Serial.println("  [t]:TEST:NUMBERS");
        Serial.println("    Fill display with 0-9 repeating.");
        Serial.println("");
        Serial.println("  [t]:TEST:ALPHABET");
        Serial.println("    Fill display with A-Z repeating.");
        Serial.println("");
        Serial.println("  [t]:TEST:ALIGN");
        Serial.println("    Column alignment ruler: 0123456789abcdefghij");
        Serial.println("    Use to verify column 0 position and width.");
        Serial.println("");
        Serial.println("  [t]:TEST:ROWTEST");
        Serial.println("    Label each row with its row number and sample text.");
        Serial.println("    Use to verify row addressing.");
        Serial.println("");
        Serial.println("  [t]:TEST:SCROLL:text");
        Serial.println("    Scroll text across row 1 at 200ms per step.");
        Serial.println("    Example: *:TEST:SCROLL:Team Resurgent");
        Serial.println("");
        Serial.println("  [t]:TEST:CONTRAST");
        Serial.println("    Sweep contrast level 0->255->0, then restore to 127.");
        Serial.println("    Shows contrast range of the display.");
        Serial.println("");
        Serial.println("  [t]:TEST:CURSOR");
        Serial.println("    Enable hardware cursor blink for 5 seconds.");
        Serial.println("    Cursor placed at row 2, col 0.");
        Serial.println("");
        Serial.println("  [t]:TEST:PIXELS");
        Serial.println("    Fill all cells with ## to test all pixel columns.");
        Serial.println("");
        Serial.println("  [t]:TEST:ANIMATE");
        Serial.println("    Hardware animation test (4 phases, ~15 seconds):");
        Serial.println("    1) HW display shift (0x18/0x1C)  2) Invert flash (REV bit)");
        Serial.println("    3) HW fade out (0x23 fade mode)   4) HW blink (0x23 blink mode)");
        Serial.println("    Tests all US2066 animation commands end-to-end.");
        Serial.println("");
        Serial.println("========================================\n");

    } else if (topic.equalsIgnoreCase("config")) {
        Serial.println("\n========================================");
        Serial.println(" Configuration Commands");
        Serial.println("========================================");
        Serial.println("");
        Serial.println("  [t]:CONFIG:CONTRAST:n");
        Serial.println("    Set display contrast. n = 0 (off) to 255 (max).");
        Serial.println("    Default after power-on is typically 127.");
        Serial.println("    Example: 0:CONFIG:CONTRAST:200");
        Serial.println("    Example: *:CONFIG:CONTRAST:128");
        Serial.println("");
        Serial.println("  [t]:CONFIG:ROWMAP:SEQ");
        Serial.println("    Sequential mapping (default) — NHD-0420CW-AB3 correct mapping.");
        Serial.println("    Row order: 0x00, 0x20, 0x40, 0x60 (matches datasheet DDRAM table).");
        Serial.println("");
        Serial.println("  [t]:CONFIG:ROWMAP:STD");
        Serial.println("    HD44780 20x4 mapping — does NOT match NHD-0420CW-AB3 DDRAM.");
        Serial.println("    Row order: 0x00, 0x40, 0x14, 0x54");
        Serial.println("    Use only if SEQ produces wrong row order on a different module.");
        Serial.println("");
        Serial.println("  [t]:CONFIG:ROWMAP:ALT");
        Serial.println("    Alternative mapping for non-standard vendor configurations.");
        Serial.println("    Row order: 0x00, 0x20, 0x14, 0x34");
        Serial.println("");
        Serial.println("  [t]:CONFIG:OFFSET:n");
        Serial.println("    Shift display content by n columns.");
        Serial.println("    Use if character columns don't start at left edge.");
        Serial.println("    Example: 0:CONFIG:OFFSET:2");
        Serial.println("");
        Serial.println("  [t]:CONFIG:INVERT:ON");
        Serial.println("  [t]:CONFIG:INVERT:OFF");
        Serial.println("    Invert display pixels (0xA7 / 0xA6 command).");
        Serial.println("    Useful for verifying display polarity.");
        Serial.println("    Example: *:CONFIG:INVERT:ON");
        Serial.println("========================================\n");

    } else if (topic.equalsIgnoreCase("query")) {
        Serial.println("\n========================================");
        Serial.println(" Query Commands");
        Serial.println("========================================");
        Serial.println("");
        Serial.println("  *:INFO:STATUS");
        Serial.println("    Returns a JSON object with system state:");
        Serial.println("    display0, display1 connection, BLE state,");
        Serial.println("    firmware version, and uptime.");
        Serial.println("    Example: *:INFO:STATUS");
        Serial.println("");
        Serial.println("  *:INFO:VERSION");
        Serial.println("    Returns firmware version string e.g. v1.1.0");
        Serial.println("    Useful for PC app version checking.");
        Serial.println("");
        Serial.println("  0:READ:ALL");
        Serial.println("  1:READ:ALL");
        Serial.println("    Returns buffered content of the specified display");
        Serial.println("    as 4 lines of text. Target must be 0 or 1.");
        Serial.println("========================================\n");

    } else {
        Serial.print("Unknown help topic: ");
        Serial.println(topic);
        Serial.println("Valid topics: serial, format, display, test, config, query");
    }
}

void printStatus() {
    bool d0 = displayMgr.isDisplay0Connected();
    bool d1 = displayMgr.isDisplay1Connected();
    unsigned long s = millis() / 1000;
    char uptime[16];
    snprintf(uptime, sizeof(uptime), "%02lu:%02lu:%02lu", s/3600, (s%3600)/60, s%60);

    Serial.println("\n========================================");
    Serial.println(" System Status");
    Serial.println("========================================");
    Serial.println("  Firmware : v" FIRMWARE_VERSION);
    Serial.printf ("  Uptime   : %s\n", uptime);
    Serial.printf ("  Display 0: %s (Bus 0 SDA=6 SCL=7)\n", d0 ? "Connected" : "Not found");
    Serial.printf ("  Display 1: %s (Bus 1 SDA=8 SCL=9)\n", d1 ? "Connected" : "Not found");
    Serial.printf ("  BLE      : %s\n", BLE_Commands::getStatus().c_str());
    Serial.printf ("  Auto-test: %s\n", autoTestEnabled ? "Running" : "Stopped");
    Serial.println("========================================\n");
}

void runDemo() {
    Serial.println("\n=== Running Demo Sequence ===\n");
    
    if (!displayMgr.isDisplay0Connected() && !displayMgr.isDisplay1Connected()) {
        Serial.println("ERROR: No displays to demo!");
        return;
    }
    
    uint8_t target = DISPLAY_BOTH;
    
    Serial.println("1. Clear");
    displayMgr.clear(target);
    delay(1000);
    
    Serial.println("2. Welcome message");
    displayMgr.writeRow(target, 0, "  OLED_Test Demo");
    displayMgr.writeRow(target, 1, "   Team Resurgent");
    displayMgr.writeRow(target, 2, "  Xbox Hardware");
    delay(2000);
    
    Serial.println("3. Fill test");
    TestPatterns::run(target, TestPattern::FILL_CHAR, "#");
    delay(1500);
    
    Serial.println("4. Checkerboard");
    TestPatterns::run(target, TestPattern::CHECKERBOARD);
    delay(1500);
    
    Serial.println("5. Character set");
    TestPatterns::run(target, TestPattern::CHARACTER_SET);
    delay(2000);
    
    Serial.println("6. Numbers");
    TestPatterns::run(target, TestPattern::NUMBERS);
    delay(1500);
    
    Serial.println("7. Alignment test");
    TestPatterns::run(target, TestPattern::ALIGNMENT_TEST);
    delay(2000);
    
    Serial.println("8. Scrolling text");
    TestPatterns::run(target, TestPattern::SCROLLING_TEXT, "OLED Test Complete!");
    delay(1000);
    
    Serial.println("\n=== Demo Complete ===\n");
    
    displayMgr.clear(target);
    displayMgr.writeRow(target, 1, "  Demo Complete!");
}

void startAutoTest() {
    if (!displayMgr.isDisplay0Connected() && !displayMgr.isDisplay1Connected()) {
        Serial.println("ERROR: No displays connected");
        return;
    }
    autoTestEnabled = true;
    currentTestIndex = 0;
    lastTestMs = millis();
}

void stopAutoTest() {
    if (!autoTestEnabled) return;
    autoTestEnabled = false;
    if (displayMgr.isDisplay0Connected() && displayMgr.isDisplay1Connected()) {
        LedStat::setStatus(LedStatus::Both_Displays);
    } else if (displayMgr.isDisplay0Connected()) {
        LedStat::setStatus(LedStatus::Display0_Only);
    } else if (displayMgr.isDisplay1Connected()) {
        LedStat::setStatus(LedStatus::Display1_Only);
    }
}

void runAutoTestLoop() {
    unsigned long now = millis();
    
    if (now - lastTestMs >= TEST_INTERVAL_MS) {
        lastTestMs = now;
        
        TestPattern pattern = autoTestSequence[currentTestIndex];
        
        if (pattern == TestPattern::FILL_CHAR) {
            const char fillChars[] = {'#', '*', '=', '+', '-', 'X'};
            char fillChar = fillChars[currentTestIndex % 6];
            TestPatterns::run(DISPLAY_BOTH, pattern, String(fillChar));
        } else {
            TestPatterns::run(DISPLAY_BOTH, pattern);
        }
        
        currentTestIndex = (currentTestIndex + 1) % NUM_AUTO_TESTS;
    }
}

void onBLEConnect() {
    Serial.println("\n*** BLE CLIENT CONNECTED - TAKING CONTROL ***");
    
    // Stop auto-test
    stopAutoTest();
    
    // Breathing RGB rainbow while BLE is active
    LedStat::setStatus(LedStatus::BleConnected);
    
    // Display BLE connected message
    displayMgr.clear(DISPLAY_BOTH);
    displayMgr.writeRow(DISPLAY_BOTH, 0, "  BLE CONNECTED");
    displayMgr.writeRow(DISPLAY_BOTH, 1, "");
    displayMgr.writeRow(DISPLAY_BOTH, 2, "Awaiting commands...");
    displayMgr.writeRow(DISPLAY_BOTH, 3, "Ready for control");
    
    Serial.println("Display ready for BLE commands\n");
}

void onBLEDisconnect() {
    Serial.println("\n*** BLE CLIENT DISCONNECTED ***");
    
    // Restore LED to display detection status
    bool d0 = displayMgr.isDisplay0Connected();
    bool d1 = displayMgr.isDisplay1Connected();
    if      (d0 && d1) LedStat::setStatus(LedStatus::Both_Displays);
    else if (d0)       LedStat::setStatus(LedStatus::Display0_Only);
    else if (d1)       LedStat::setStatus(LedStatus::Display1_Only);
    else               LedStat::setStatus(LedStatus::Error);
    
    // Display disconnected message
    displayMgr.clear(DISPLAY_BOTH);
    displayMgr.writeRow(DISPLAY_BOTH, 0, " BLE DISCONNECTED");
    displayMgr.writeRow(DISPLAY_BOTH, 1, "");
    displayMgr.writeRow(DISPLAY_BOTH, 2, "Resuming auto-test");
    displayMgr.writeRow(DISPLAY_BOTH, 3, "in 3 seconds...");
    
    delay(3000);
    
    // Resume auto-test if displays are connected
    if (d0 || d1) {
        startAutoTest();
    }
}