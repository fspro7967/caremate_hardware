# 外设板通信协议（W1 冻结草案）

来源：`第二阶段计划与分工` §3.3 / §3.4。**JSON 字段与优先级冻结后只追加**，HTTP 与后续 BLE 共用同一份 payload。

## 1. 主机 → 板

| 传输 | 端点 | payload | 频率 |
| --- | --- | --- | --- |
| HTTP | `POST /home/display` | `{"prio":2,"mode":"breath","color":"amber","expr":null,"ttl_s":0}` | 状态变化时 |
| HTTP | `POST /home/heartbeat` | `{"ts":1793...}` | 5 秒 |

`mode`：`off` / `solid` / `breath` / `flash` / `rainbow`
`color`：`amber` / `green` / `red` / `blue` / `white`
`expr`：表情名（第二阶段固件只记录，不绘制）
`ttl_s`：0 = 不自动回落；非 0 到期回待机

## 2. 板 → 主机

| 传输 | 端点 | payload | 频率 |
| --- | --- | --- | --- |
| HTTP | `POST {HOST}/home/presence` | `{"presence":1,"moving":0,"dist_cm":180,"still_s":3600,"up_ms":123456}` | 1 Hz，变化立即 |

`still_s` 由**固件计时**：雷达只报"有没有动"，固件记录最后一次检测到动作的时刻，到现在就是静止秒数（采购清单 §8.4）。
| HTTP | `POST {HOST}/home/ack` | `{"src":"button","up_ms":...}` | 按下时 |

## 3. 显示优先级（数字小的高）

| 优先级 | 状态 | 建议显示 |
| --- | --- | --- |
| 1 | SOS / 三级升级 | 红色快闪 |
| 2 | 到点提醒（待确认 / 稍后 / 升级 1–2 级） | 琥珀呼吸 → 琥珀快闪 |
| 3 | 久未活动询问中 | 黄色 + 关心表情 |
| 4 | 在听 / 在说 | 蓝色波纹 / 口型动画 |
| 5 | agent 表情（30 秒后回待机） | 表情库之一 |
| 6 | 待机 / 已完成 / 夜间 / 掉线 | 暗绿呼吸 / 绿勾 / 全暗 / 角上灰点 |

## 4. 掉线降级

- 板子 15 秒收不到 `home/heartbeat` → 认为主机掉线：当前实现是暗红常亮，等型号与灯板确认后改成"角上灰点"。
- 主机侧对应要求：15 秒未收到 `home/presence` → 显示板子掉线（HW2 负责）。

## 5. 调试接口

`GET /status` 返回：

```json
{
  "uptime_ms": 12345,
  "wifi": true,
  "host_alive": true,
  "matrix_attached": false,
  "radar_driver": "simulator"
}
```
