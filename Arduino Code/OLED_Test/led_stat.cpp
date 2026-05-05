#include "led_stat.h"
#include "config.h"
#include <Arduino.h>

static LedStatus currentStatus = LedStatus::Booting;
static unsigned long lastBlink  = 0;
static bool ledOn = true;

// Breathing / rainbow state
static float breathPhase    = 0.0f;   // 0..2π brightness envelope
static float huePhase       = 0.0f;   // 0..1 hue cycle position
static unsigned long lastBreath = 0;

extern "C" void neopixelWrite(uint8_t pin, uint8_t r, uint8_t g, uint8_t b);

static void setLedColor(uint8_t r, uint8_t g, uint8_t b) {
    neopixelWrite(RGB_LED_PIN, g, r, b);
}

// HSV → RGB, all values 0..1, output scaled to 0..255
static void hsvToRgb(float h, float s, float v, uint8_t &r, uint8_t &g, uint8_t &b) {
    float hh = h * 6.0f;
    int   i  = (int)hh;
    float ff = hh - i;
    float p  = v * (1.0f - s);
    float q  = v * (1.0f - s * ff);
    float t  = v * (1.0f - s * (1.0f - ff));

    float rf, gf, bf;
    switch (i % 6) {
        case 0: rf=v; gf=t; bf=p; break;
        case 1: rf=q; gf=v; bf=p; break;
        case 2: rf=p; gf=v; bf=t; break;
        case 3: rf=p; gf=q; bf=v; break;
        case 4: rf=t; gf=p; bf=v; break;
        default:rf=v; gf=p; bf=q; break;
    }
    r = (uint8_t)(rf * 255.0f);
    g = (uint8_t)(gf * 255.0f);
    b = (uint8_t)(bf * 255.0f);
}

void LedStat::begin() {
    setStatus(LedStatus::Booting);
}

void LedStat::setStatus(LedStatus status) {
    currentStatus = status;
    ledOn         = true;
    lastBlink     = millis();
    breathPhase   = 0.0f;
    huePhase      = 0.0f;
    lastBreath    = millis();

    switch (currentStatus) {
        case LedStatus::Booting:
            setLedColor(RGB_BRIGHTNESS, RGB_BRIGHTNESS, RGB_BRIGHTNESS); // White
            break;
        case LedStatus::Scanning:
            setLedColor(16, 0, 16); // Purple (will blink in loop)
            break;
        case LedStatus::Display0_Only:
            setLedColor(0, RGB_BRIGHTNESS, 0);  // Green
            break;
        case LedStatus::Display1_Only:
            setLedColor(0, 0, RGB_BRIGHTNESS);  // Blue
            break;
        case LedStatus::Both_Displays:
            setLedColor(0, RGB_BRIGHTNESS, RGB_BRIGHTNESS); // Cyan
            break;
        case LedStatus::Testing:
            setLedColor(RGB_BRIGHTNESS, RGB_BRIGHTNESS, 0); // Yellow (will blink)
            break;
        case LedStatus::BleConnected:
            // Kick off breathing immediately at a nice starting color
            setLedColor(0, 0, RGB_BRIGHTNESS); // Start at blue
            break;
        case LedStatus::Error:
            setLedColor(RGB_BRIGHTNESS, 0, 0); // Red
            break;
    }
}

void LedStat::loop() {
    unsigned long now = millis();

    switch (currentStatus) {

        case LedStatus::Scanning:
            if (now - lastBlink > 400) {
                ledOn = !ledOn;
                setLedColor(ledOn ? 16 : 0, 0, ledOn ? 16 : 0);
                lastBlink = now;
            }
            break;

        case LedStatus::Testing:
            if (now - lastBlink > 250) {
                ledOn = !ledOn;
                setLedColor(ledOn ? RGB_BRIGHTNESS : 0, ledOn ? RGB_BRIGHTNESS : 0, 0);
                lastBlink = now;
            }
            break;

        case LedStatus::BleConnected: {
            // Update every 20ms (~50fps) for smooth animation
            if (now - lastBreath < 20) break;
            lastBreath = now;

            // Breathing envelope: sine wave, 2s period, range 0.04..1.0
            // keeps LED from going fully dark (always a hint of color visible)
            breathPhase += 0.0628f; // 2π / 100 steps at 50fps ≈ 2s period
            if (breathPhase > 6.2832f) breathPhase -= 6.2832f;
            float brightness = 0.04f + 0.96f * (0.5f + 0.5f * sinf(breathPhase));

            // Hue slowly cycles full rainbow, ~8s per full rotation
            huePhase += 0.00025f;
            if (huePhase > 1.0f) huePhase -= 1.0f;

            uint8_t r, g, b;
            hsvToRgb(huePhase, 1.0f, brightness, r, g, b);

            // Scale to LED brightness cap
            float scale = RGB_BRIGHTNESS / 255.0f;
            setLedColor(
                (uint8_t)(r * scale),
                (uint8_t)(g * scale),
                (uint8_t)(b * scale)
            );
            break;
        }

        default:
            break;
    }
}