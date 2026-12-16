#include "led_matrix.h"

#include <math.h>

#include "board_config.h"

#if MATRIX_DRIVER == 1
#include <Adafruit_NeoPixel.h>
static Adafruit_NeoPixel s_panel(MATRIX_WIDTH * MATRIX_HEIGHT, MATRIX_PIN,
                                 NEO_GRB + NEO_KHZ800);
#endif

#if MATRIX_DRIVER == 1 && defined(MATRIX_SINGLE_PIXEL_TEST)
// 独立测试构建。发送整帧清零其余灯珠，禁止远程命令切换到全屏。
bool LedMatrix::matrixAttached() const { return true; }

void LedMatrix::begin()
{
    s_panel.begin();
    s_panel.clear();
    s_panel.show();
    Serial.println("[led] single-pixel test only: pixel 0, green 8/255");
}

void LedMatrix::selfTest(uint32_t)
{
    s_panel.setPixelColor(0, 0, 8, 0);
    s_panel.show();
}

void LedMatrix::apply(const DisplayCommand &) {}

void LedMatrix::tick()
{
    const uint32_t now = millis();
    if (now - m_lastRenderMs < 1000)
        return;
    m_lastRenderMs = now;
    s_panel.show();
}
#else
namespace {

uint32_t colorToRgb(LedColor color)
{
    switch (color) {
    case LedColor::Yellow: return 0xFFFF00;
    case LedColor::Amber: return 0xFF9A00;
    case LedColor::Green: return 0x00C853;
    case LedColor::Red:   return 0xE53935;
    case LedColor::Blue:  return 0x2A6FDB;
    case LedColor::White: return 0xFFFFFF;
    default:              return 0;
    }
}

uint16_t xyToIndex(int x, int y)
{
#if MATRIX_SERPENTINE
    // 蛇形走线：奇数行反向
    return static_cast<uint16_t>(y * MATRIX_WIDTH
                                 + ((y % 2 == 0) ? x : (MATRIX_WIDTH - 1 - x)));
#else
    return static_cast<uint16_t>(y * MATRIX_WIDTH + x);
#endif
}

uint32_t scale(uint32_t rgb, uint8_t brightness)
{
    const uint32_t r = ((rgb >> 16) & 0xFF) * brightness / 255;
    const uint32_t g = ((rgb >> 8) & 0xFF) * brightness / 255;
    const uint32_t b = (rgb & 0xFF) * brightness / 255;
    return (r << 16) | (g << 8) | b;
}

void statusWrite(uint32_t rgb)
{
#if STATUS_LED_PIN >= 0
    neopixelWrite(STATUS_LED_PIN, (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
#else
    (void)rgb;
#endif
}

} // namespace

bool LedMatrix::matrixAttached() const
{
    return MATRIX_DRIVER == 1;
}

void LedMatrix::begin()
{
#if MATRIX_DRIVER == 1
    s_panel.begin();
#if defined(PHONE_BLE) || defined(PHONE_WIFI)
    s_panel.setBrightness(12);
#else
    s_panel.setBrightness(96); // 计划 §9：限流；真机按电流实测再调（见 board_config.h 的供电说明）
#endif
    s_panel.clear();
    s_panel.show();
#endif
    statusWrite(0);
}

void LedMatrix::selfTest(uint32_t durationMs)
{
    m_rainbow = true;
    m_rainbowStartMs = millis();
    m_rainbowDurationMs = durationMs;
}

void LedMatrix::apply(const DisplayCommand &cmd)
{
    const uint32_t now = millis();
    const bool expired = m_hasCommand && m_deadlineMs != 0 && now > m_deadlineMs;
    // 优先级数字小的盖住大的；同优先级后到的覆盖先到的。
    if (m_hasCommand && !expired && cmd.prio > m_current.prio)
        return;

    m_current = cmd;
    m_current.receivedAtMs = now;
    m_hasCommand = true;
    m_deadlineMs = cmd.ttlSec == 0 ? 0 : now + cmd.ttlSec * 1000UL;
    m_rainbow = false;

    if (cmd.expr[0] != 0) {
        Serial.printf("[led] expression requested: %s (第二章阶段只记录，不绘制)\n", cmd.expr);
    }
    tick();
}

void LedMatrix::tick()
{
    const uint32_t now = millis();

    if (m_rainbow) {
        renderRainbow(now);
        if (now - m_rainbowStartMs >= m_rainbowDurationMs) {
            m_rainbow = false;
            if (!m_hasCommand)
                renderOff();
        }
        return;
    }

    if (m_hasCommand && m_deadlineMs != 0 && now > m_deadlineMs) {
        if (now - m_lastRenderMs < ANIM_FRAME_MS) return;
        m_hasCommand = false; // ttl 到期回待机
        renderOff();
        return;
    }
    if (!m_hasCommand)
        return;

    switch (m_current.mode) {
    case LedMode::Off:
        renderOff();
        break;
    case LedMode::Solid:
        renderColor(m_current.color, 160);
        break;
    case LedMode::Breath: {
        // 0.4–1.0 之间呼吸，周期约 2.4 秒
        const float phase = (now % 2400) / 2400.0f * 2.0f * 3.14159265f;
        const uint8_t level = static_cast<uint8_t>(102 + 153 * (0.5f + 0.5f * sinf(phase)));
        renderColor(m_current.color, level);
        break;
    }
    case LedMode::Flash: {
        const bool on = (now / 250) % 2 == 0;
        renderColor(m_current.color, on ? 220 : 0);
        break;
    }
    case LedMode::Rainbow:
        renderRainbow(now);
        break;
    }
}

void LedMatrix::renderColor(LedColor color, uint8_t brightness)
{
    if (millis() - m_lastRenderMs < ANIM_FRAME_MS)
        return; // ~30 fps
    m_lastRenderMs = millis();
    const uint32_t rgb = scale(colorToRgb(color), brightness);

#if MATRIX_DRIVER == 1
#if defined(PHONE_BLE) || defined(PHONE_WIFI)
    s_panel.setPixelColor(0, rgb);
#else
    s_panel.fill(rgb);
#endif
    s_panel.show();
#else
    statusWrite(rgb);
#endif
}

void LedMatrix::renderOff()
{
    if (millis() - m_lastRenderMs < ANIM_FRAME_MS)
        return;
    m_lastRenderMs = millis();
#if MATRIX_DRIVER == 1
    s_panel.clear();
    s_panel.show();
#else
    statusWrite(0);
#endif
}

void LedMatrix::renderRainbow(uint32_t nowMs)
{
    if (nowMs - m_lastRenderMs < ANIM_FRAME_MS)
        return;
    m_lastRenderMs = nowMs;
    const uint8_t phase = (nowMs / 8) & 0xFF;

#if MATRIX_DRIVER == 1
    for (int y = 0; y < MATRIX_HEIGHT; ++y) {
        for (int x = 0; x < MATRIX_WIDTH; ++x) {
            const uint8_t hue = static_cast<uint8_t>(phase + (x * 8) + (y * 3));
            uint8_t r, g, b;
            // 简化色轮：分三段线性插值
            if (hue < 85) {
                r = 255 - hue * 3; g = hue * 3; b = 0;
            } else if (hue < 170) {
                r = 0; g = 255 - (hue - 85) * 3; b = (hue - 85) * 3;
            } else {
                r = (hue - 170) * 3; g = 0; b = 255 - (hue - 170) * 3;
            }
            s_panel.setPixelColor(xyToIndex(x, y), s_panel.Color(r, g, b));
        }
    }
    s_panel.show();
#else
    // 未接灯板：状态灯按色轮慢速走一圈，作为"板子活着"的证据
    uint8_t r, g, b;
    if (phase < 85) {
        r = 255 - phase * 3; g = phase * 3; b = 0;
    } else if (phase < 170) {
        r = 0; g = 255 - (phase - 85) * 3; b = (phase - 85) * 3;
    } else {
        r = (phase - 170) * 3; g = 0; b = 255 - (phase - 170) * 3;
    }
    statusWrite((static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b);
#endif
}
#endif
