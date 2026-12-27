#pragma once

#include <Arduino.h>

enum class LedColor : uint8_t { Off, Amber, Green, Red, Blue, White, Yellow };
enum class LedMode : uint8_t { Off, Solid, Breath, Flash, Rainbow };

struct DisplayCommand {
    int prio = 6;                       // 计划 §3.3 优先级，1 最高
    LedMode mode = LedMode::Off;
    LedColor color = LedColor::Off;
    char expr[16] = {0};                // 表情名；第二阶段先只记日志
    uint32_t ttlSec = 0;                // 0 = 不自动回落
    uint32_t receivedAtMs = 0;
#if defined(C3_PANEL_PC) && defined(PHONE_WIFI)
    bool idleSmile = false;
#endif
};

// 灯板抽象：WS2812B 16×16 与"未接板子"共用一套接口。
// 型号确认前 MATRIX_DRIVER=0，G0 用板载状态灯做冒烟。
class LedMatrix {
public:
    void begin();
    // 开机自检：彩虹跑一遍（G0 的验收动作之一）
    void selfTest(uint32_t durationMs);
    // 主机下发 home/display 后调用；按优先级决定是否覆盖当前显示
    void apply(const DisplayCommand &cmd);
    void tick();
    bool matrixAttached() const;

private:
    void renderColor(LedColor color, uint8_t brightness);
    void renderRainbow(uint32_t nowMs);
    void renderOff();
    void blinkStatusLed(uint8_t times);

    DisplayCommand m_current;
    uint32_t m_deadlineMs = 0;
    bool m_hasCommand = false;
    bool m_rainbow = false;
    uint32_t m_rainbowStartMs = 0;
    uint32_t m_rainbowDurationMs = 0;
    uint32_t m_lastRenderMs = 0;
};
