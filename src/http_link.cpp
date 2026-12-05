#include "http_link.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "board_config.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define HOST_BASE_URL ""
#endif

namespace {
LedMode parseMode(const char *s)
{
    if (!s) return LedMode::Off;
    if (!strcmp(s, "solid")) return LedMode::Solid;
    if (!strcmp(s, "breath")) return LedMode::Breath;
    if (!strcmp(s, "flash")) return LedMode::Flash;
    if (!strcmp(s, "rainbow")) return LedMode::Rainbow;
    return LedMode::Off;
}

LedColor parseColor(const char *s)
{
    if (!s) return LedColor::Off;
    if (!strcmp(s, "amber")) return LedColor::Amber;
    if (!strcmp(s, "green")) return LedColor::Green;
    if (!strcmp(s, "red")) return LedColor::Red;
    if (!strcmp(s, "blue")) return LedColor::Blue;
    if (!strcmp(s, "white")) return LedColor::White;
    return LedColor::Off;
}
} // namespace

void HttpLink::begin()
{
    ensureWifi();
    Serial.printf("[http] polling %s every %d ms\n", HOST_BASE_URL, POLL_INTERVAL_MS);
}

void HttpLink::loop()
{
    ensureWifi();
    if (HOST_BASE_URL[0] == 0 || !wifiConnected())
        return;
    if (millis() - m_lastPollMs < POLL_INTERVAL_MS)
        return;
    m_lastPollMs = millis();
    pollDisplay();
}

bool HttpLink::wifiConnected() const
{
    return WiFi.status() == WL_CONNECTED;
}

bool HttpLink::hostAlive() const
{
    return m_lastOkMs != 0 && millis() - m_lastOkMs < HEARTBEAT_TIMEOUT_MS;
}

void HttpLink::ensureWifi()
{
    if (WIFI_SSID[0] == 0) {
        if (millis() - m_lastWifiAttemptMs > 10000) {
            m_lastWifiAttemptMs = millis();
            Serial.println("[wifi] 未配置 include/secrets.h，离线运行（灯板/雷达仍可用）");
        }
        return;
    }
    if (WiFi.status() == WL_CONNECTED) {
        if (!m_everConnected) {
            m_everConnected = true;
            Serial.printf("[wifi] connected, ip=%s\n", WiFi.localIP().toString().c_str());
        }
        return;
    }
    if (millis() - m_lastWifiAttemptMs < 10000)
        return;
    m_lastWifiAttemptMs = millis();
    Serial.printf("[wifi] connecting to %s ...\n", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

bool HttpLink::getJson(const String &path, String &out)
{
    HTTPClient http;
    http.begin(String(HOST_BASE_URL) + path);
    http.setTimeout(800);
    const int code = http.GET();
    bool ok = false;
    if (code == 200) {
        out = http.getString();
        m_lastOkMs = millis();
        ok = true;
    } else if (code > 0) {
        m_lastOkMs = millis(); // 主机活着，只是这次没内容
        ok = true;
    }
    http.end();
    return ok;
}

void HttpLink::pollDisplay()
{
    String body;
    if (!getJson("/home/display", body) || body.length() == 0)
        return;
    if (body == m_lastDisplayRaw)
        return; // 没变化，不重绘
    m_lastDisplayRaw = body;

    JsonDocument doc;
    if (deserializeJson(doc, body))
        return;
    if (doc["unchanged"] | false)
        return;

    DisplayCommand cmd;
    cmd.prio = doc["prio"] | PRIO_IDLE;
    cmd.mode = parseMode(doc["mode"] | "");
    cmd.color = parseColor(doc["color"] | "");
    cmd.ttlSec = doc["ttl_s"] | 0;
    const char *expr = doc["expr"] | "";
    strncpy(cmd.expr, expr, sizeof(cmd.expr) - 1);

    if (onDisplay)
        onDisplay(cmd);
}

void HttpLink::postJson(const String &path, const String &payload)
{
    if (HOST_BASE_URL[0] == 0 || !wifiConnected())
        return;
    HTTPClient http;
    http.begin(String(HOST_BASE_URL) + path);
    http.setTimeout(800);
    http.addHeader("Content-Type", "application/json");
    const int code = http.POST(payload);
    if (code > 0)
        m_lastOkMs = millis();
    else
        Serial.printf("[http] POST %s failed: %d\n", path.c_str(), code);
    http.end();
}

void HttpLink::sendPresence(const RadarReading &r)
{
    JsonDocument doc;
    doc["presence"] = r.present ? 1 : 0;
    doc["moving"] = r.moving ? 1 : 0;
    doc["dist_cm"] = r.distCm;
    doc["still_s"] = r.stillSec;
    doc["up_ms"] = millis();
    String body;
    serializeJson(doc, body);
    postJson("/home/presence", body);
}

void HttpLink::sendAck(const char *src)
{
    JsonDocument doc;
    doc["src"] = src;
    doc["up_ms"] = millis();
    String body;
    serializeJson(doc, body);
    postJson("/home/ack", body);
    Serial.printf("[ack] %s pushed\n", src);
}
