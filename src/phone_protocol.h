#pragma once
#include <ArduinoJson.h>
#include <cstring>
#include <string>
#include "led_matrix.h"
#include "radar.h"

// One JSON object per line, independent of BLE packet boundaries.
class PhoneProtocol {
public:
    std::string device;
    DisplayCommand display;
    int64_t active = 0;

    bool alive(uint32_t now) const {
        return synced && uint32_t(now - beat) < HEARTBEAT_TIMEOUT_MS;
    }

    bool feed(char c, uint32_t now) {
        if (c != '\n') {
            if (line.size() >= 4096) overflow = true;
            if (!overflow) line += c;
            return false;
        }
        JsonDocument msg;
        bool valid = !overflow && !deserializeJson(msg, line);
        line.clear();
        overflow = false;
        if (!valid) return false;
        const char *topic = msg["topic"] | "";
        auto p = msg["payload"].as<JsonObjectConst>();
        if (!strcmp(topic, "home/host/heartbeat")) {
            int64_t ts = p["ts"] | int64_t(0);
            if (ts > 0) {
                synced = true;
                beat = now;
                epoch = ts;
            }
            return false;
        }
        // BoardVM may send the current reminder before its first heartbeat.
        if (topic != "home/reminder/" + device) return false;
        int64_t id = p["occurrence_id"] | int64_t(0);
        if (id <= 0) return false;
        std::string state = p["state"] | "";
        DisplayCommand cmd;
        cmd.prio = PRIO_REMINDER;
        cmd.mode = LedMode::Solid;
        bool actionable = false;
        if (state == "notified" || state == "escalated" || state == "snoozed") {
            actionable = true;
            cmd.color = state == "escalated" ? LedColor::Red : LedColor::Yellow;
            if (state == "snoozed") cmd.mode = LedMode::Breath;
        } else if (state == "confirmed" || state == "missed" || state == "cleared") {
            if (active && id != active) return false;
            cmd.color = state == "confirmed" ? LedColor::Green : LedColor::Red;
            cmd.ttlSec = 3;
            if (state == "cleared") cmd.mode = LedMode::Off;
        } else return false;
        active = actionable ? id : 0;
        display = cmd;
        return true;
    }

    std::string presence(const RadarReading &r, uint32_t now) const {
        if (!alive(now) || !r.valid) return {};
        JsonDocument msg;
        msg["topic"] = "home/sensor/presence";
        auto p = msg["payload"].to<JsonObject>();
        p["room"] = "living";
        p["present"] = r.present;
        p["moving"] = r.moving;
        p["dist_cm"] = r.distCm;
        p["still_s"] = r.stillSec;
        return encode(msg, now);
    }

    std::string ack(bool snooze, uint32_t now) const {
        if (!alive(now) || !active) return {};
        JsonDocument msg;
        msg["topic"] = "home/ack/" + device;
        msg["payload"]["occurrence_id"] = active;
        msg["payload"]["action"] = snooze ? "snooze" : "confirm";
        return encode(msg, now);
    }

private:
    std::string encode(JsonDocument &msg, uint32_t now) const {
        msg["payload"]["ts"] = epoch + uint32_t(now - beat);
        std::string result;
        serializeJson(msg, result);
        return result + '\n';
    }
    std::string line;
    bool overflow = false, synced = false;
    uint32_t beat = 0;
    int64_t epoch = 0;
};
