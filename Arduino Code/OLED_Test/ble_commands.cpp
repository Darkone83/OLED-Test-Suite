/*
 * ble_commands.cpp - BLE Nordic UART Service (NimBLE stack)
 *
 * Requires: NimBLE-Arduino library by h2zero
 *   Arduino IDE: Sketch → Include Library → Manage Libraries → "NimBLE-Arduino"
 *
 * Why NimBLE: ESP32 Arduino 3.x Bluedroid stack has a confirmed unfixed bug
 * where GATT services return Unreachable to all clients. NimBLE works correctly.
 */

#include "ble_commands.h"
#include "display_manager.h"
#include "test_patterns.h"
#include "config.h"
#include <NimBLEDevice.h>

#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

static NimBLEServer*          pServer           = nullptr;
static NimBLECharacteristic*  pTxCharacteristic = nullptr;
static bool  deviceConnected    = false;
static bool  oldDeviceConnected = false;
static String commandBuffer     = "";
static bool  respondToSerial    = false;  // true when command came from serial

void (*g_autoTestStopCallback)()  = nullptr;
void (*g_bleConnectCallback)()    = nullptr;
void (*g_bleDisconnectCallback)() = nullptr;

// ================================================================
// Server callbacks - NimBLE 2.x signatures
// ================================================================

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pSrv, NimBLEConnInfo& connInfo) {
        deviceConnected = true;
        Serial.println(">>> BLE CLIENT CONNECTED <<<");
        if (g_autoTestStopCallback) g_autoTestStopCallback();
        if (g_bleConnectCallback)   g_bleConnectCallback();
    }

    void onDisconnect(NimBLEServer* pSrv, NimBLEConnInfo& connInfo, int reason) {
        deviceConnected = false;
        Serial.println(">>> BLE CLIENT DISCONNECTED <<<");
        if (g_bleDisconnectCallback) g_bleDisconnectCallback();
    }
};

// ================================================================
// Command parser
// ================================================================

static void executeCommand(String cmd) {
    cmd.trim();
    if (cmd.length() == 0) return;

    if (g_autoTestStopCallback) g_autoTestStopCallback();

    int colonPos = cmd.indexOf(':');
    if (colonPos <= 0) { BLE_Commands::sendResponse("ERROR: Invalid format"); return; }

    uint8_t target;
    char t = cmd.charAt(0);
    if      (t == '0') target = DISPLAY_0;
    else if (t == '1') target = DISPLAY_1;
    else if (t == '*') target = DISPLAY_BOTH;
    else { BLE_Commands::sendResponse("ERROR: Invalid target"); return; }

    String cmdPart = cmd.substring(colonPos + 1);
    cmdPart.trim();

    if (cmdPart.startsWith("WRITE:")) {
        String p = cmdPart.substring(6);
        int c1 = p.indexOf(','), c2 = p.indexOf(',', c1 + 1);
        if (c1 > 0 && c2 > c1) {
            displayMgr.writeText(target, p.substring(0,c1).toInt(),
                                          p.substring(c1+1,c2).toInt(),
                                          p.substring(c2+1));
            BLE_Commands::sendResponse("OK");
        } else { BLE_Commands::sendResponse("ERROR: WRITE needs row,col,text"); }
    }
    else if (cmdPart.equals("CLEAR")) {
        displayMgr.clear(target);
        BLE_Commands::sendResponse("OK");
    }
    else if (cmdPart.startsWith("TEST:")) {
        String tn = cmdPart.substring(5);
        int    ci = tn.indexOf(':');
        String testName = (ci > 0) ? tn.substring(0, ci) : tn;
        String param    = (ci > 0) ? tn.substring(ci + 1) : "";

        TestPattern pat = TestPattern::FILL_CHAR;
        bool found = true;
        if      (testName.equals("FILL"))     { pat = TestPattern::FILL_CHAR;       }
        else if (testName.equals("CHECKER"))  { pat = TestPattern::CHECKERBOARD;    }
        else if (testName.equals("CHARSET"))  { pat = TestPattern::CHARACTER_SET;   }
        else if (testName.equals("SCROLL"))   { pat = TestPattern::SCROLLING_TEXT;  }
        else if (testName.equals("CONTRAST")) { pat = TestPattern::CONTRAST_SWEEP;  }
        else if (testName.equals("ROWTEST"))  { pat = TestPattern::ROW_ADDRESS_TEST;}
        else if (testName.equals("ALIGN"))    { pat = TestPattern::ALIGNMENT_TEST;  }
        else if (testName.equals("CURSOR"))   { pat = TestPattern::CURSOR_BLINK;    }
        else if (testName.equals("PIXELS"))   { pat = TestPattern::ALL_PIXELS;      }
        else if (testName.equals("NUMBERS"))  { pat = TestPattern::NUMBERS;         }
        else if (testName.equals("ALPHABET")) { pat = TestPattern::ALPHABET;        }
        else found = false;

        if (found) { TestPatterns::run(target, pat, param); BLE_Commands::sendResponse("OK"); }
        else         BLE_Commands::sendResponse("ERROR: Unknown test pattern");
    }
    else if (cmdPart.startsWith("CONFIG:CONTRAST:")) {
        int lv = cmdPart.substring(16).toInt();
        if (lv >= 0 && lv <= 255) { displayMgr.setContrast(target, lv); BLE_Commands::sendResponse("OK"); }
        else BLE_Commands::sendResponse("ERROR: Contrast 0-255");
    }
    else if (cmdPart.startsWith("CONFIG:ROWMAP:")) {
        String type = cmdPart.substring(14);
        if      (type.equals("SEQ")) { displayMgr.setRowMapping(target, ROW_MAPPING_SEQUENTIAL);  BLE_Commands::sendResponse("OK"); }
        else if (type.equals("STD")) { displayMgr.setRowMapping(target, ROW_MAPPING_STANDARD);    BLE_Commands::sendResponse("OK"); }
        else if (type.equals("ALT")) { displayMgr.setRowMapping(target, ROW_MAPPING_ALTERNATIVE); BLE_Commands::sendResponse("OK"); }
        else BLE_Commands::sendResponse("ERROR: ROWMAP must be SEQ STD or ALT");
    }
    else if (cmdPart.startsWith("CONFIG:OFFSET:")) {
        displayMgr.setColumnOffset(target, cmdPart.substring(14).toInt());
        BLE_Commands::sendResponse("OK");
    }
    else if (cmdPart.equals("READ:ALL")) {
        if (target == DISPLAY_BOTH) BLE_Commands::sendResponse("ERROR: READ needs display 0 or 1");
        else BLE_Commands::sendResponse(displayMgr.getDisplayContent(target));
    }
    else if (cmdPart.equals("INFO:STATUS")) {
        BLE_Commands::sendResponse(displayMgr.getStatusJSON());
    }
    else {
        BLE_Commands::sendResponse("ERROR: Unknown command");
    }
}

// ================================================================
// RX characteristic callbacks - NimBLE 2.x signature
// ================================================================

class RxCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& connInfo) {
        std::string val = pChar->getValue();
        for (char c : val) {
            if (c == '\n' || c == '\r') {
                if (commandBuffer.length() > 0) {
                    executeCommand(commandBuffer);
                    commandBuffer = "";
                }
            } else {
                commandBuffer += c;
            }
        }
    }
};

// ================================================================
// Public API
// ================================================================

void BLE_Commands::begin(const char* deviceName) {
    Serial.println("\n========================================");
    Serial.println("Initializing BLE (NimBLE 2.x)");
    Serial.println("========================================");

    NimBLEDevice::init(deviceName);
    NimBLEDevice::setMTU(517);

    // CRITICAL for Windows: configure "Just Works" pairing with no PIN/bond
    // Without this, Windows sets CanPair=False and blocks GATT access entirely
    NimBLEDevice::setSecurityAuth(false, false, false);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

    pServer = NimBLEDevice::createServer();
    pServer->setCallbacks(new ServerCallbacks());

    NimBLEService* pService = pServer->createService(SERVICE_UUID);

    // TX - NimBLE auto-creates CCCD for NOTIFY, no BLE2902 needed
    pTxCharacteristic = pService->createCharacteristic(
        CHARACTERISTIC_UUID_TX,
        NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ
    );

    // RX - both write types for client compatibility
    NimBLECharacteristic* pRx = pService->createCharacteristic(
        CHARACTERISTIC_UUID_RX,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
    );
    pRx->setCallbacks(new RxCallbacks());

    pService->start();

    // Build advertisement data explicitly so Windows sees the name
    NimBLEAdvertising* pAdv = NimBLEDevice::getAdvertising();
    pAdv->addServiceUUID(SERVICE_UUID);

    // Put name in scan response so it doesn't eat advertising payload space
    NimBLEAdvertisementData scanResp;
    scanResp.setName(deviceName);
    pAdv->setScanResponseData(scanResp);
    pAdv->enableScanResponse(true);
    pAdv->start();

    Serial.println("========================================");
    Serial.print("BLE READY - ");
    Serial.println(deviceName);
    Serial.println("========================================\n");
}

void BLE_Commands::loop() {
    if (!deviceConnected && oldDeviceConnected) {
        delay(500);
        pServer->startAdvertising();
        Serial.println("BLE re-advertising");
        oldDeviceConnected = deviceConnected;
    }
    if (deviceConnected && !oldDeviceConnected) {
        oldDeviceConnected = deviceConnected;
    }
}

void BLE_Commands::sendResponse(const String& response) {
    if (respondToSerial) {
        Serial.println(response);
    } else if (deviceConnected && pTxCharacteristic) {
        String r = response + "\n";
        pTxCharacteristic->setValue(r.c_str());
        pTxCharacteristic->notify();
    }
}

bool   BLE_Commands::isConnected() { return deviceConnected; }
String BLE_Commands::getStatus()   { return deviceConnected ? "BLE Connected" : "BLE Advertising"; }

void BLE_Commands::setAutoTestCallback(void (*cb)())                       { g_autoTestStopCallback = cb; }
void BLE_Commands::setConnectionCallbacks(void (*onConn)(), void (*onDisc)()) {
    g_bleConnectCallback    = onConn;
    g_bleDisconnectCallback = onDisc;
}