#pragma once

// ---------------------------------------------------------------------------
// 接线与驱动选择：硬件型号确认前，全部集中在这一个文件里。
// 板子/灯板/雷达的丝印确认后，只改这里，不动业务代码。
//
// 待确认（见 README 的"接线清单"）：
//   * 16×16 灯板是 WS2812B 还是 HUB75 —— 决定 MATRIX_DRIVER
//   * 雷达是 LD2410 系列还是 LD6002 系列 —— 决定 RADAR_DRIVER
// ---------------------------------------------------------------------------

// 灯板驱动：0 = 未接（G0 用板载状态灯代替），1 = WS2812B(NeoPixel)
#ifndef MATRIX_DRIVER
#define MATRIX_DRIVER 0
#endif

#define MATRIX_PIN 5         // WS2812B 数据线
#define MATRIX_WIDTH 16
#define MATRIX_HEIGHT 16
#define MATRIX_SERPENTINE 1  // 1 = 蛇形走线（逐行反向），0 = 顺时针逐行

// 板载状态灯：S3-DevKitC-1 常见为 GPIO48 的 WS2812；没有就设 -1
#define STATUS_LED_PIN 48

// 雷达驱动：0 = 模拟器（G0 阶段用），1 = LD2410 系列（UART）
#ifndef RADAR_DRIVER
#define RADAR_DRIVER 0
#endif

#define RADAR_UART_RX 16     // 板 RX ← 雷达 TX
#define RADAR_UART_TX 17     // 板 TX → 雷达 RX
#define RADAR_BAUD 256000    // LD2410 默认 256000

// 板载确认键：按下即发 home/ack（计划 §3.3 优先级 2 的人工确认）
#define BUTTON_PIN 0         // S3-DevKitC-1 的 BOOT 键；外接大按钮时改这里
#define BUTTON_ACTIVE_LOW 1

// 与主机（手机 App）的链路
#define BOARD_HTTP_PORT 80
#define PRESENCE_INTERVAL_MS 1000   // 计划 §3.4：1 Hz，变化时立即
#define HEARTBEAT_TIMEOUT_MS 15000  // 15 秒收不到主机的 home/heartbeat 视为掉线

// 灯板显示优先级（数字越小越高，计划 §3.3）
#define PRIO_SOS 1
#define PRIO_REMINDER 2
#define PRIO_CARE 3
#define PRIO_VOICE 4
#define PRIO_EXPRESSION 5
#define PRIO_IDLE 6
