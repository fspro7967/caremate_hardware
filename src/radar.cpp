#include "radar.h"

#include "board_config.h"

const char *RadarSensor::driverName() const
{
#if RADAR_DRIVER == 1
    return "LD2410(uart)";
#else
    return "simulator";
#endif
}

void RadarSensor::begin()
{
#if RADAR_DRIVER == 1
    Serial1.begin(RADAR_BAUD, SERIAL_8N1, RADAR_UART_RX, RADAR_UART_TX);
    Serial.println("[radar] LD2410 uart started");
#else
    Serial.println("[radar] simulator (hardware model unconfirmed)");
    m_nextSimMs = millis() + 3000;
#endif
}

bool RadarSensor::poll(RadarReading &out)
{
    bool fresh = false;
#if RADAR_DRIVER == 1
    fresh = parseLd2410(out);
#else
    // 模拟器：30 秒一个周期，前 18 秒有人，其余无人；只为跑通协议。
    const uint32_t now = millis();
    if (now >= m_nextSimMs) {
        m_nextSimMs = now + PRESENCE_INTERVAL_MS;
        const uint32_t phase = (now / 1000) % 30;
        out.valid = true;
        out.present = phase < 18;
        out.moving = phase < 6;
        out.distCm = out.present ? static_cast<int>(150 + (phase % 5) * 10) : -1;
        fresh = true;
    }
#endif
    if (!fresh)
        return false;

    // LD2410 不报"静止了多久"：最后一次检测到动作到现在，就是 still_s。
    // （采购清单 §8.4 明确要求由固件计时，否则"久未活动"做不出来。）
    const uint32_t nowMs = millis();
    if (out.present) {
        if (!m_hadPresence || out.moving)
            m_lastMotionMs = nowMs;
        m_hadPresence = true;
        out.stillSec = (nowMs - m_lastMotionMs) / 1000;
    } else {
        m_hadPresence = false;
        out.stillSec = 0;
    }
    return true;
}

#if RADAR_DRIVER == 1
// LD2410 系列的最小可用解析：只取"目标数据帧"里的距离与能量。
// 型号确认后按实际固件版本核对帧头/字段偏移。
bool RadarSensor::parseLd2410(RadarReading &out)
{
    static uint32_t lastReport = 0, received = 0;
    if (millis() - lastReport >= 3000) {
        Serial.printf("[radar] rx_bytes=%lu in 3s\n", (unsigned long)received);
        lastReport = millis();
        received = 0;
    }
    while (Serial1.available()) {
        ++received;
        if (m_len < sizeof(m_buf))
            m_buf[m_len++] = static_cast<uint8_t>(Serial1.read());
        else
            m_len = 0; // 溢出丢弃，重新找帧头

        // 帧头 F4 F3 F2 F1
        if (m_len >= 4 && !(m_buf[0] == 0xF4 && m_buf[1] == 0xF3 && m_buf[2] == 0xF2
                            && m_buf[3] == 0xF1)) {
            memmove(m_buf, m_buf + 1, --m_len);
            continue;
        }
        if (m_len < 8)
            continue;

        const uint16_t len = static_cast<uint16_t>(m_buf[4] | (m_buf[5] << 8));
        if (len < 13 || len > sizeof(m_buf) - 10) {
            memmove(m_buf, m_buf + 1, --m_len);
            continue;
        }
        if (m_len < static_cast<size_t>(len + 10))
            continue;

        const uint8_t type = m_buf[6];
        const uint8_t *payload = m_buf + 8;
        if (((type == 0x02 && len == 13) || type == 0x01) &&
            m_buf[7] == 0xAA && payload[0] <= 3 &&
            m_buf[len + 4] == 0x55 && m_buf[len + 5] == 0 &&
            memcmp(m_buf + len + 6, "\xF8\xF7\xF6\xF5", 4) == 0) {
            const uint16_t movingDist = static_cast<uint16_t>(payload[1] | (payload[2] << 8));
            const uint16_t stillDist = static_cast<uint16_t>(payload[4] | (payload[5] << 8));
            const uint16_t detectDist = static_cast<uint16_t>(payload[7] | (payload[8] << 8));

            out.valid = true;
            out.present = payload[0] != 0;
            out.moving = (payload[0] & 1) != 0;
            out.distCm = !out.present ? -1 : detectDist > 0 ? detectDist :
                         (out.moving ? movingDist : stillDist);
            m_len = 0;
            return true;
        }
        m_len = 0; // 非目标数据帧（命令回执等）直接丢弃
    }
    return false;
}
#endif
