#pragma once
#include <Arduino.h>

namespace BLE_Commands {
    // Initialize BLE with device name
    void begin(const char* deviceName);
    
    // Process any pending commands (call in loop)
    void loop();
    
    // Send response back to client
    void sendResponse(const String& response);
    
    // Check if BLE client is connected
    bool isConnected();
    
    // Get connection status string
    String getStatus();
    
    // Auto-test control (called from main sketch)
    void setAutoTestCallback(void (*stopCallback)());
    
    // BLE connection state callbacks
    void setConnectionCallbacks(void (*onConnect)(), void (*onDisconnect)());
}

// Global auto-test stop callback
extern void (*g_autoTestStopCallback)();

// Global BLE connection callbacks
extern void (*g_bleConnectCallback)();
extern void (*g_bleDisconnectCallback)();