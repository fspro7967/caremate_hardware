// caremate_hardware · 颐伴外设板固件入口
// W1 目标（G0 冒烟）：板载/灯板彩虹、雷达出帧、收到一次主机 HTTP。
//
// 逻辑边界：固件只负责"板子看得见人、亮得对、按得动"，业务判断在主机侧。

#include <Arduino.h>

#include "board_config.h"
#ifdef PHONE_BLE
#include "phone_link.h"
#else
#include "http_link.h"
#endif
#include "led_matrix.h"
#include "radar.h"

namespace {
LedMatrix g_led;
RadarSensor g_radar;
#ifdef PHONE_BLE
PhoneLink g_link;
#else
HttpLink g_link;
#endif

bool g_buttonDown = false;
uint32_t g_buttonChangedMs = 0;
uint32_t g_lastPresenceMs = 0;
bool g_lastPresent = false;
#ifndef PHONE_BLE
uint32_t g_lastOfflineCheckMs = 0;
#endif
} // namespace

void setup()
{
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("caremate_hardware boot");
    Serial.printf("  matrix driver : %s\n", MATRIX_DRIVER == 1 ? "WS2812B" : "none (status led)");
    Serial.printf("  radar driver  : %s\n", RADAR_DRIVER == 1 ? "LD2410" : "simulator");

    pinMode(BUTTON_PIN, BUTTON_ACTIVE_LOW ? INPUT_PULLUP : INPUT);

    g_led.begin();
#if !defined(PHONE_BLE) && !defined(PHONE_WIFI)
    g_led.selfTest(3000); // G0：开机彩虹 / 状态灯走色轮
#endif
    g_radar.begin();
#ifndef PHONE_BLE
    g_link.setRadarName(g_radar.driverName());

    g_link.onDisplay = [](const DisplayCommand &cmd) {
        Serial.printf("[display] prio=%d mode=%d color=%d ttl=%lus\n", cmd.prio,
                      static_cast<int>(cmd.mode), static_cast<int>(cmd.color), cmd.ttlSec);
        g_led.apply(cmd);
    };
#endif
    g_link.begin();
}

void loop()
{
#ifdef PHONE_BLE
    g_link.loop(g_led);
#else
    g_link.loop();
#endif
    g_led.tick();

    // ---- 雷达 → home/presence（1 Hz，变化时立即）
    RadarReading reading;
    if (g_radar.poll(reading) && reading.valid) {
        const bool changed = reading.present != g_lastPresent;
        if (changed || millis() - g_lastPresenceMs >= PRESENCE_INTERVAL_MS) {
            g_lastPresenceMs = millis();
            g_lastPresent = reading.present;
            g_link.sendPresence(reading);
            Serial.printf("[radar] presence=%d moving=%d dist=%d\n", reading.present,
                          reading.moving, reading.distCm);
        }
    }

    // ---- 板载确认键 → home/ack
    const bool pressed = BUTTON_ACTIVE_LOW ? digitalRead(BUTTON_PIN) == LOW
                                           : digitalRead(BUTTON_PIN) == HIGH;
    static bool raw = false;
    if (pressed != raw) {
        raw = pressed;
        g_buttonChangedMs = millis();
    }
    if (raw != g_buttonDown && millis() - g_buttonChangedMs >= 50) {
        g_buttonDown = raw;
#if defined(PHONE_BLE) || defined(PHONE_WIFI)
        if (raw) g_link.buttonDown();
        else g_link.buttonUp();
#else
        if (raw) g_link.sendAck("button");
#endif
    }
#ifndef PHONE_BLE
    // ---- 掉线降级：WiFi 在、但 15 秒没收到主机心跳 → 暗红常亮
    if (millis() - g_lastOfflineCheckMs > 3000) {
        g_lastOfflineCheckMs = millis();
        if (g_link.offline()) {
            DisplayCommand offline;
#ifdef PHONE_WIFI
            offline.prio = PRIO_REMINDER;
#else
            offline.prio = PRIO_IDLE;
#endif
            offline.mode = LedMode::Solid;
#ifdef PHONE_WIFI
            offline.color = LedColor::White;
#else
            offline.color = LedColor::Red;
#endif
            g_led.apply(offline);
        }
    }
#endif
}
