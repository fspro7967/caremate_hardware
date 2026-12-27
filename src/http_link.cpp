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

#ifdef PHONE_WIFI
#include "wifi_pair.h"
#endif

namespace {
String hostUrl() {
#if defined(PHONE_WIFI) && !defined(ANDROID_EMULATOR_HOST)
    return String("http://") + WiFi.gatewayIP().toString() + ":8080";
#else
    return HOST_BASE_URL;
#endif
}
void configure(HTTPClient &http, const String &path) {
    http.begin(hostUrl() + path);
    http.setConnectTimeout(400);
    http.setTimeout(800);
#ifdef PHONE_WIFI
    http.addHeader("X-Board-Key", BOARD_PAIR_KEY);
#ifdef C3_PANEL_PC
    http.addHeader("X-Board-Role", "panel");
#else
    http.addHeader("X-Board-Role", "sensor");
#endif
#endif
}

LedMode parseMode(const char *s)
{
    if (!s) return LedMode::Off;
    if (!strcmp(s, "solid")) return LedMode::Solid;
    if (!strcmp(s, "breath")) return LedMode::Breath;
    if (!strcmp(s, "flash")) return LedMode::Flash;
#ifndef PHONE_WIFI
    if (!strcmp(s, "rainbow")) return LedMode::Rainbow;
#endif
    return LedMode::Off;
}

LedColor parseColor(const char *s)
{
    if (!s) return LedColor::Off;
    if (!strcmp(s, "yellow")) return LedColor::Yellow;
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
    m_lastWifiAttemptMs = millis() - 10000;
    ensureWifi();
#ifdef PHONE_WIFI
    Serial.println("[http] " + hostUrl());
#else
    Serial.printf("[http] polling %s every %d ms\n", HOST_BASE_URL, POLL_INTERVAL_MS);
#endif
}

void HttpLink::loop()
{
    ensureWifi();
    if (!wifiConnected() || !hostUrl().length())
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
#ifdef C3_PANEL_PC
    // Let the 10 s retry timer own reconnects, avoiding competing begin() calls.
    WiFi.setAutoReconnect(false);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

bool HttpLink::getJson(const String &path, String &out)
{
    HTTPClient http;
    configure(http, path);
    const int code = http.GET();
    bool ok = false;
    if (code == 200) {
        out = http.getString();
        m_lastOkMs = millis();
        ok = true;
    } else if (code == 204) {
        m_lastOkMs = millis(); // 主机活着，只是这次没内容
        ok = true;
    }
    http.end();
    return ok;
}

void HttpLink::pollDisplay()
{
    String body;
#ifdef PHONE_WIFI
    if (offline()) m_lastDisplayRaw = "";
#endif
    if (!getJson("/home/display", body) || body.length() == 0)
        return;
#ifdef PHONE_WIFI
    if (body == m_lastDisplayRaw && hostAlive()) return;
#else
    if (body == m_lastDisplayRaw)
        return; // 没变化，不重绘
    #endif

    JsonDocument doc;
    if (deserializeJson(doc, body))
        return;
    if (doc["unchanged"] | false)
        return;

#ifdef PHONE_WIFI
    if (!doc["revision"].is<const char *>()) return;
    m_revision = doc["revision"].as<const char *>();
    m_active = doc["occurrence_id"] | int64_t(0);
#endif
    m_lastDisplayRaw = body;
    DisplayCommand cmd;
#if defined(C3_PANEL_PC) && defined(PHONE_WIFI)
    // The phone sends an explicit idle frame, distinct from a missing command.
    cmd.idleSmile = doc["mode"] == "off" && doc["color"] == "off"
        && doc["occurrence_id"] == 0 && doc["ttl_s"] == 0;
#endif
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
    if (!wifiConnected() || !hostUrl().length())
        return;
    HTTPClient http;
    configure(http, path);
    http.addHeader("Content-Type", "application/json");
    const int code = http.POST(payload);
    if (code >= 200 && code < 300)
        Serial.printf("[http] %s ok\n", path.c_str());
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
#ifdef PHONE_WIFI
    if (!m_active || offline()) return;
    doc["occurrence_id"] = m_active;
    doc["revision"] = m_revision;
    doc["action"] = src;
#else
    doc["src"] = src;
#endif
    doc["up_ms"] = millis();
    String body;
    serializeJson(doc, body);
    postJson("/home/ack", body);

}

bool HttpLink::offline() const
{
#ifdef PHONE_WIFI
    return !wifiConnected() || !hostAlive();
#else
    return wifiConnected() && !hostAlive();
#endif
}

#ifdef PHONE_WIFI
void HttpLink::buttonDown()
{
    m_downAt = millis();
    m_pressedRevision = offline() ? String() : m_revision;
}

void HttpLink::buttonUp()
{
    if (m_pressedRevision.length() && m_revision == m_pressedRevision)
        sendAck(millis() - m_downAt >= 1200 ? "snooze" : "confirm");
    m_pressedRevision = "";
}
#endif
