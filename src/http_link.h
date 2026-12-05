#pragma once

#include <Arduino.h>
#include <functional>

#include "led_matrix.h"
#include "radar.h"

// 主机 ↔ 板子的 HTTP 链路（计划 §3.4 的落地形式）：
//   主机 → 板：POST /home/display、POST /home/heartbeat
//   板 → 主机：POST {HOST_BASE_URL}/home/presence、/home/ack
// 后续换 BLE 时保持同一份 JSON，只换传输层。
class HttpLink {
public:
    void begin();
    void loop();
    bool wifiConnected() const;
    bool hostAlive() const;               // 15 秒内收到过主机心跳

    void sendPresence(const RadarReading &r);
    void sendAck(const char *src);
    void setRadarName(const char *name) { m_radarName = name; }

    // 由 main 注入：收到 home/display 时回调
    std::function<void(const DisplayCommand &)> onDisplay;
    std::function<void()> onHeartbeat;

private:
    void handleDisplay();
    void handleHeartbeat();
    void handleStatus();
    void postJson(const String &path, const String &payload);
    void ensureWifi();

    uint32_t m_lastHeartbeatMs = 0;
    uint32_t m_lastWifiAttemptMs = 0;
    bool m_serverStarted = false;
    bool m_everConnected = false;
    const char *m_radarName = "";
};
