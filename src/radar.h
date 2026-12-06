#pragma once

#include <Arduino.h>

#include "board_config.h"

struct RadarReading {
    bool valid = false;     // 本次是否有可信数据
    bool present = false;   // 有人在场
    bool moving = false;    // 有动作（否则视为静止/久未活动判断的基础）
    int distCm = -1;
    uint32_t stillSec = 0;  // 连续静止时长（模拟器直接给，LD2410 由上层累计）
};

// 雷达抽象：型号确认前默认走模拟器，G0 的"雷达出帧"用模拟数据完成协议联调。
class RadarSensor {
public:
    void begin();
    // 读一次；有新数据返回 true
    bool poll(RadarReading &out);
    const char *driverName() const;

private:
#if RADAR_DRIVER == 1
    bool parseLd2410(RadarReading &out);
    uint8_t m_buf[64] = {0};
    size_t m_len = 0;
#endif
    RadarReading m_last;
    uint32_t m_nextSimMs = 0;
    // LD2410 只给"有没有动"，不给"静止了多久"；still_s 由固件自己累计。
    uint32_t m_lastMotionMs = 0;
    bool m_hadPresence = false;
};
