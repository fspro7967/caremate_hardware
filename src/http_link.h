#pragma once

#include <Arduino.h>
#include <functional>

#include "led_matrix.h"
#include "radar.h"

// 主机 ↔ 板子的 HTTP 链路（计划 H4：先 HTTP 轮询，后 BLE）。
// 方向：板子是 client，主机是 server。链路断开不影响本地灯效与雷达。
//   GET  {HOST}/home/display    → 最新显示状态（JSON）；无变化可返回 {"unchanged":true}
//   POST {HOST}/home/presence   ← 1 Hz 上报
//   POST {HOST}/home/ack        ← 按键确认
class HttpLink {
public:
    void begin();
    void loop();
    bool wifiConnected() const;
    bool hostAlive() const;               // 最近 15 秒内有成功轮询

    bool offline() const;
#ifdef PHONE_WIFI
    void buttonDown();
    void buttonUp();
#endif
    void sendPresence(const RadarReading &r);
    void sendAck(const char *src);
    void setRadarName(const char *name) { m_radarName = name; }

    std::function<void(const DisplayCommand &)> onDisplay;

private:
    void pollDisplay();
    bool getJson(const String &path, String &out);
    void postJson(const String &path, const String &payload);
    void ensureWifi();

    uint32_t m_lastPollMs = 0;
    uint32_t m_lastOkMs = 0;
    uint32_t m_lastWifiAttemptMs = 0;
    bool m_everConnected = false;
#ifdef PHONE_WIFI
    int64_t m_active = 0;
    String m_revision, m_pressedRevision;
    uint32_t m_downAt = 0;
#endif
    String m_lastDisplayRaw;
    const char *m_radarName = "";
};
