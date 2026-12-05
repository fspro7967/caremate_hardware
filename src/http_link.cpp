#include "http_link.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WebServer.h>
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
WebServer s_server(BOARD_HTTP_PORT);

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

    s_server.on("/home/display", HTTP_POST, [this] { handleDisplay(); });
    s_server.on("/home/heartbeat", HTTP_POST, [this] { handleHeartbeat(); });
    s_server.on("/status", HTTP_GET, [this] { handleStatus(); });
    s_server.begin();
    m_serverStarted = true;
    Serial.printf("[http] server on :%d\n", BOARD_HTTP_PORT);
}

void HttpLink::loop()
{
    ensureWifi();
    if (m_serverStarted)
        s_server.handleClient();
}

bool HttpLink::wifiConnected() const
{
    return WiFi.status() == WL_CONNECTED;
}

bool HttpLink::hostAlive() const
{
    return m_lastHeartbeatMs != 0
        && millis() - m_lastHeartbeatMs < HEARTBEAT_TIMEOUT_MS;
}

void HttpLink::ensureWifi()
{
    if (WIFI_SSID[0] == 0) {
        if (millis() - m_lastWifiAttemptMs > 10000) {
            m_lastWifiAttemptMs = millis();
            Serial.println("[wifi] 未配置 include/secrets.h，跳过联网（离线可测灯板与雷达）");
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

void HttpLink::handleDisplay()
{
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, s_server.arg("plain"));
    if (err) {
        s_server.send(400, "application/json", "{\"error\":\"bad_json\"}");
        return;
    }

    DisplayCommand cmd;
    cmd.prio = doc["prio"] | PRIO_IDLE;
    cmd.mode = parseMode(doc["mode"] | "");
    cmd.color = parseColor(doc["color"] | "");
    cmd.ttlSec = doc["ttl_s"] | 0;
    const char *expr = doc["expr"] | "";
    strncpy(cmd.expr, expr, sizeof(cmd.expr) - 1);

    if (onDisplay)
        onDisplay(cmd);
    s_server.send(200, "application/json", "{\"ok\":true}");
}

void HttpLink::handleHeartbeat()
{
    m_lastHeartbeatMs = millis();
    if (onHeartbeat)
        onHeartbeat();
    s_server.send(200, "application/json", "{\"ok\":true}");
}

void HttpLink::handleStatus()
{
    JsonDocument doc;
    doc["uptime_ms"] = millis();
    doc["wifi"] = wifiConnected();
    doc["host_alive"] = hostAlive();
    doc["matrix_attached"] = MATRIX_DRIVER == 1;
    doc["radar_driver"] = m_radarName;
    String body;
    serializeJson(doc, body);
    s_server.send(200, "application/json", body);
}

void HttpLink::postJson(const String &path, const String &payload)
{
    if (HOST_BASE_URL[0] == 0 || !wifiConnected())
        return;
    HTTPClient http;
    http.begin(String(HOST_BASE_URL) + path);
    http.addHeader("Content-Type", "application/json");
    const int code = http.POST(payload);
    if (code <= 0)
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
