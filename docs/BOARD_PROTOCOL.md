# 手机热点 Wi-Fi 联调

本次展示使用 `s3-wifi-phone` 和同一配对密钥构建的 ARM64 手机 App。S3 自动连接 `include/secrets.h` 中的热点，通过 DHCP 网关访问开热点的手机。此版本忽略电脑的 HOST_BASE_URL。无需电脑服务器或蓝牙配对。适用于手机自己开热点的场景，普通路由器的网关通常不是手机。

1. 在安装 App 的安卓手机上开启 2.4 GHz 个人热点。使用之前配置的热点名称和密码。打开颐伴，进入管理后台的外设板卡片，保持应用在前台。
2. 卡片应显示 Wi-Fi 热点和等待 S3 连接。板子烧录 Wi-Fi 手机固件并重启后，卡片应显示 S3 已连接。若提示端口占用，先释放手机 8080，再点开启监听。
3. 接好雷达后检查距离、静止与移动。雷达 5 秒未更新就清除旧读数。若 15 秒没有显示轮询则视为板子掉线。手机热点如限制客户端访问本机端口，需另行排查。
4. 用一条测试提醒验证到期黄灯、长按 BOOT 至少 1.2 秒稍后提醒（黄色呼吸）、短按确认（绿灯约 3 秒）。升级和错过为红色。仅用第 0 颗灯珠，亮度 12/255，未启用开机彩虹。软件亮度不能替代电源核验。
5. 关闭监听可停止接收，新连接仍需匹配配对密钥。仅限可信测试热点，HTTP 不加密。固件含热点凭据，不要公开上传或转发。

| S3 请求 | 手机处理 |
|---|---|
| GET /home/display | 每 200 ms 轮询，返回 revision、occurrence_id、mode、color、prio、ttl_s。无活动提醒时编号为 0 |
| POST /home/presence | presence、moving 为 0/1，另含 dist_cm、still_s、up_ms。手机转换为 present 与 moving 布尔字段 |
| POST /home/ack | occurrence_id、revision、action、up_ms。仅接受当前版本的 confirm 或 snooze，重复及过期请求返回 409 |

三个端点均校验 X-Board-Key，未配对返回 403。重新构建前运行 `python tools/pair_wifi.py --app ../yiban-stage2-hardware`，复用或生成两份被 Git 忽略的 wifi_pair.h。硬件用 `pio run -e s3-wifi-phone`，App 重新配置 CMake 并确认日志有 `Board transport: Wi-Fi HTTP`。Qt 需有 HttpServer 组件。桌面测试目标为 tst_wifi（本机 8080 须空闲）。关闭 YIBAN_WIFI_BOARD 或缺少配对头时为原蓝牙构建。

## 备用蓝牙版

在硬件仓库运行 `pio run -e s3-phone`，使用 Arduino-ESP32 4 的 BLEStream。搭配颐伴手机联调分支 `feat/stage2-hardware`（基于 `440643e`）。默认 S3 环境仍为 Wi-Fi 调试版，两种固件单独烧录。展示版不开 Wi-Fi，不需要热点密码，跳过彩虹，使用 GPIO6 控制 0 号灯珠，亮度 12/255。软件亮度设置不能保证电源容量足够。

手机在外设板管理页扫描 `YB-xxxx`。S3 广播 Nordic UART Service，服务、RX 写入、TX 通知的 UUID 分别以 6e400001、6e400002、6e400003 开头，后缀均为 `-b5a3-f393-e0a9-e50e24dcca9e`。消息为 UTF-8 单行 JSON，以换行符结束，最多 4096 字节，允许分包。仅用于受控环境演示，未增加设备认证。

| 方向 | topic | payload |
|---|---|---|
| 手机到板 | `home/host/heartbeat` | `ts` 为手机 Unix 毫秒，每 5 秒发送。超时 15 秒显示暗白并停发，断连清空旧编号 |
| 板到手机 | `home/sensor/presence` | `room` 默认 living，`present` 和 `moving` 为布尔值，另有 `dist_cm`、`still_s`、`ts` |
| 手机到板 | `home/reminder/<蓝牙名>` | `occurrence_id`、`title`、`state`、`light_color`、`due_ts` |
| 板到手机 | `home/ack/<蓝牙名>` | `occurrence_id`、`action`、`ts`。运行时短按 BOOT 松开确认 confirm，按住至少 1.2 秒松开稍后提醒 snooze |

手机只推送一条当前提醒。升级优先于已通知，已通知优先于稍后提醒，同级按到期时间排序。板端按 state 显示，notified 黄、escalated 红、snoozed 黄呼吸。无下一条时，confirmed 绿、missed 红，持续约 3 秒后熄灭。暂停或删除时 cleared 熄灭。没有活动编号就不发确认。按钮不触发 SOS。

### 复测

1. 确认连接后手机显示雷达距离与活动状态。还未接雷达时可单独测试提醒。
2. 创建即将到期的提醒，验证到期前不亮，到期黄灯，长按后手机显示稍后提醒，短按确认后核对手机记录及绿灯。只用测试提醒。
3. 断开并重连，核对未完成提醒恢复，已结束提醒不重播。
4. 桌面交叉测试需要 Qt 6、已编译的 s3-phone 依赖和同级 yiban-stage2-hardware 仓库。用 `cmake -S tests/phone -B build-contract` 和 `cmake --build build-contract` 构建，再运行 phone_contract。可用 `-DAPP=路径` 指定手机仓库。

# 电脑调试版（原 W1 HTTP 协议）

以下端点仅供原 HTTP 固件和 host_stub.py 使用。

## 1. 主机 → 板（板子轮询）

板子是 client，每 **200 ms** 轮询一次主机（计划 H4：先 HTTP 轮询，后 BLE）：

| 传输 | 端点 | 返回 | 说明 |
| --- | --- | --- | --- |
| HTTP | `GET {HOST}/home/display` | 最新状态 JSON（见下） | 没变化时可以返回 `{"unchanged":true}` |
| HTTP | `GET {HOST}/home/display` | （主机存活） | 轮询成功即视为主机在线，不再单独发心跳 |

```json
{"prio":2,"mode":"breath","color":"amber","expr":null,"ttl_s":0}
```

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

## 5. 调试

板子不再对外提供 HTTP 服务（是 client）。调试看串口 `pio device monitor -b 115200`：
启动打印驱动信息，之后每秒一行雷达数据、收到 display 时打印优先级与模式。
