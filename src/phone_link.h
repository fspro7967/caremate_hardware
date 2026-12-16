#pragma once
#include <BLE.h>
#include <atomic>
#include "phone_protocol.h"

class PhoneLink {
public:
    void begin() {
        char name[16];
        snprintf(name, sizeof(name), "YB-%04X", unsigned(ESP.getEfuseMac() >> 32) & 0xffff);
        protocol.device = name;
        uart.onDisconnect([this](const BLEConnInfo &, uint8_t) { lost = true; });
        auto status = uart.begin(name);
        Serial.printf("[ble] %s %s\n", name, status.toString());
    }

    void loop(LedMatrix &led) {
        if (lost.exchange(false)) {
            auto name = protocol.device;
            protocol = PhoneProtocol{};
            protocol.device = name;
            online = false;
            offline(led);
        }
        while (uart.available()) {
            int c = uart.read();
            if (c < 0) break;
            if (protocol.feed(char(c), millis())) {
                led.apply(protocol.display);
                Serial.printf("[ble] reminder active=%lld\n", (long long)protocol.active);
            }
        }
        bool live = protocol.alive(millis());
        if (online && !live) offline(led);
        if (!online && live) {
            if (protocol.active) led.apply(protocol.display);
            else if (showingOffline) {
                DisplayCommand clear;
                clear.prio = PRIO_REMINDER;
                led.apply(clear);
            }
            showingOffline = false;
        }
        online = live;
    }

    void sendPresence(const RadarReading &r) { send(protocol.presence(r, millis())); }
    void buttonDown() {
        pressedId = protocol.alive(millis()) ? protocol.active : 0;
        downAt = millis();
    }
    void buttonUp() {
        if (pressedId && pressedId == protocol.active)
            send(protocol.ack(millis() - downAt >= 1200, millis()));
        pressedId = 0;
    }

private:
    void offline(LedMatrix &led) {
        DisplayCommand cmd;
        cmd.prio = PRIO_REMINDER;
        cmd.mode = LedMode::Solid;
        pressedId = 0;
        showingOffline = true;
        cmd.color = LedColor::White;
        led.apply(cmd);
    }
    void send(const std::string &s) {
        if (s.empty() || !uart.isConnected()) return;
        if (uart.write(reinterpret_cast<const uint8_t *>(s.data()), s.size()) != s.size()) {
            uart.write(uint8_t('\n'));
            Serial.println("[ble] incomplete notification");
        }
    }
    BLEStream uart{8192};
    PhoneProtocol protocol;
    std::atomic<bool> lost{false};
    bool online = false, showingOffline = false;
    int64_t pressedId = 0;
    uint32_t downAt = 0;
};
