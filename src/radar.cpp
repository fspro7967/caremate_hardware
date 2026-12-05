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
#if RADAR_DRIVER == 1
    return parseLd2410(out);
#else
    // 模拟器：30 秒一个周期，前 18 秒有人且静止，其余时间无人；
    // 只为跑通 home/presence 的协议与主机侧显示，不代表真实检测效果。
    const uint32_t now = millis();
    if (now < m_nextSimMs)
        return false;
    m_nextSimMs = now + PRESENCE_INTERVAL_MS;

    const uint32_t phase = (now / 1000) % 30;
    out.valid = true;
    out.present = phase < 18;
    out.moving = phase < 6;
    out.distCm = out.present ? static_cast<int>(150 + (phase % 5) * 10) : -1;
    out.stillSec = out.present && !out.moving ? (phase - 6) * 5 : 0;
    return true;
#endif
}

#if RADAR_DRIVER == 1
// LD2410 系列的最小可用解析：只取"目标数据帧"里的距离与能量。
// 型号确认后按实际固件版本核对帧头/字段偏移。
bool RadarSensor::parseLd2410(RadarReading &out)
{
    while (Serial1.available()) {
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
        if (m_len < static_cast<size_t>(len + 10))
            continue;

        const uint8_t type = m_buf[6];
        const uint8_t *payload = m_buf + 8;
        out.valid = true;
        if (type == 0x02 && len >= 11 && payload[0] == 0xAA) {
            const uint16_t movingDist = static_cast<uint16_t>(payload[1] | (payload[2] << 8));
            const uint8_t movingEnergy = payload[3];
            const uint16_t stillDist = static_cast<uint16_t>(payload[4] | (payload[5] << 8));
            const uint8_t stillEnergy = payload[6];
            const uint16_t detectDist = static_cast<uint16_t>(payload[8] | (payload[9] << 8));

            out.present = (movingEnergy > 0) || (stillEnergy > 0);
            out.moving = movingEnergy >= stillEnergy && movingEnergy > 0;
            out.distCm = detectDist > 0 ? detectDist : (movingDist > 0 ? movingDist : stillDist);
        }
        m_len = 0;
        return true;
    }
    return false;
}
#endif
