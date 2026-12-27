#ifdef C3_PANEL_PC
#include <Adafruit_NeoPixel.h>
#include <WiFi.h>
#include "http_link.h"

namespace {
Adafruit_NeoPixel panel(256, 0, NEO_GRB + NEO_KHZ800);
HttpLink host;
DisplayCommand current;

// Symmetric rows work with either straight or serpentine wiring.
constexpr uint16_t smileRows[16] = {
    0, 0, 0,
    0b0001110000111000,
    0b0001110000111000,
    0b0001110000111000,
    0, 0, 0,
    0b0011000000001100,
    0b0001100000011000,
    0b0000111111110000,
    0b0000011111100000,
    0, 0, 0
};

// Limit the entire panel to one channel at 1/255 per pixel.
uint32_t output(uint32_t now) {
    uint32_t elapsed = now - current.receivedAtMs;
    if (!host.wifiConnected() || !host.hostAlive()) return 0;
#ifdef PHONE_WIFI
    if (current.idleSmile) return panel.Color(1, 1, 0);
#endif
    if (current.ttlSec && elapsed / 1000 >= current.ttlSec) return 0;
    if (current.mode == LedMode::Flash && elapsed % 1000 >= 500) return 0;
    // At minimum brightness, pulse the lit area instead of increasing current.
    if (current.mode != LedMode::Solid && current.mode != LedMode::Flash &&
        current.mode != LedMode::Breath) return 0;
    switch (current.color) {
    case LedColor::Red: return panel.Color(1, 0, 0);
    case LedColor::Green: return panel.Color(0, 1, 0);
    case LedColor::Blue: return panel.Color(0, 0, 1);
    case LedColor::Yellow:
    case LedColor::Amber: return panel.Color(1, 1, 0);
    default: return 0;
    }
}
}

void setup() {
    Serial.begin(115200);
    panel.begin();
    panel.clear();
    panel.show();
    host.onDisplay = [](const DisplayCommand &cmd) {
        current = cmd;
        current.receivedAtMs = millis();
    };
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
        Serial.printf("[wifi] disconnect reason=%u\n", info.wifi_sta_disconnected.reason);
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    host.begin();
}

void loop() {
    host.loop();
    static uint32_t report = 0;
    if (millis() - report >= 3000) {
        report = millis();
        Serial.printf("[wifi] status=%d rssi=%d host=%d\n", (int)WiFi.status(),
                      host.wifiConnected() ? (int)WiFi.RSSI() : 0, host.hostAlive());
    }
    static uint32_t previous = UINT32_MAX;
    const uint32_t now = millis();
    const uint32_t rgb = output(now);
    const bool yellow = rgb == panel.Color(1, 1, 0);
    const int phase = (now - current.receivedAtMs) % 2400;
    const int rows = current.mode == LedMode::Breath ? 1 + (1200 - abs(phase - 1200)) / 80 : 16;
    static int previousRows = 0;
#ifdef PHONE_WIFI
    const bool smile = rgb && current.idleSmile;
#else
    constexpr bool smile = false;
#endif
    static bool previousSmile = false;
    if (rgb != previous || smile != previousSmile || (rgb && rows != previousRows)) {
        panel.clear();
        for (int i = 0; i < rows * 16; ++i) {
            const bool lit = smile ? (smileRows[i / 16] & (1u << (i % 16))) != 0
                                   : !yellow || ((i + i / 16) % 2 == 0);
            if (lit) panel.setPixelColor(i, rgb);
        }
        panel.show();
        previousSmile = smile;
        previousRows = rows;
        Serial.printf("[panel] GPIO0 rgb=%06lx\n", (unsigned long)rgb);
        previous = rgb;
    }
    delay(5);
}
#endif
