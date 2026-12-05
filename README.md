# caremate_hardware

颐伴外设板固件（第二阶段 W1 起）。ESP32-S3 + 16×16 灯板 + 雷达 + 确认键，负责"板子看得见人、亮得对、按得动"，**不做业务判断**。

## 目录

```
include/board_config.h     接线与驱动选择（型号确认后只改这里）
include/secrets.example.h  WiFi / 主机地址模板，复制成 secrets.h
src/main.cpp               入口：雷达上报、按键 ack、掉线降级
src/led_matrix.*           灯板抽象（WS2812B / 无灯板）+ 优先级渲染
src/radar.*                雷达抽象（LD2410 / 模拟器）
src/http_link.*            主机 ↔ 板 HTTP 链路与 /status
docs/BOARD_PROTOCOL.md     协议与显示优先级（冻结草案）
tools/host_stub.py         电脑上的主机桩：收 presence、发 display
```

## 接线清单（⚠ 待确认）

拿到板子后对照丝印把下表填完，再改 `include/board_config.h`：

| 项 | 现状 | 要填 |
| --- | --- | --- |
| S3 型号 | DevKitC-1 | flash/PSRAM 版本 |
| 灯板类型 | 未知 | WS2812B 还是 HUB75；确认后设 `MATRIX_DRIVER=1` |
| 灯板数据线 | `GPIO5` 占位 | 实际接的引脚 |
| 灯板走线 | 蛇形 | 直角也支持（`MATRIX_SERPENTINE=0`） |
| 雷达型号 | 未知 | LD2410 系列 → `RADAR_DRIVER=1`；LD6002 需另写驱动 |
| 雷达 UART | RX16 / TX17 | 实际引脚与波特率（LD2410 默认 256000） |
| 确认键 | BOOT(0) | 外接大按钮后改 `BUTTON_PIN` |

## 编译与烧录

```powershell
pio run                      # 编译
pio run -t upload            # 烧录
pio device monitor -b 115200 # 串口日志
```

WiFi：复制 `include/secrets.example.h` 为 `include/secrets.h` 并填写 SSID / 密码 / 主机地址（模板里的 `HOST_BASE_URL` 填电脑的局域网 IP，同时运行 `python tools/host_stub.py`）。

没填 secrets 也能跑：灯板/状态灯、雷达模拟器、串口日志都正常，只是不发网络包。

## W1 验收（G0 冒烟）

1. 上电：串口打印驱动与版本；灯板彩虹 3 秒（未接灯板时状态灯走色轮）。
2. 雷达：串口每 1 秒输出 `presence/moving/dist`（模拟器 30 秒一个周期）。
3. HTTP：电脑上 `python tools/host_stub.py`，板子连同一 WiFi 后，电脑端能看到 1 Hz 的 `home/presence`。
4. 下发：`python tools/host_stub.py display 2 breath amber` → 灯板琥珀呼吸。
5. 按键：按下 → 电脑端收到 `home/ack {"src":"button"}`。

## 下一步（W1 剩余）

- 确认灯板型号 → 接上后跑真彩虹与静态色（G1 语义表）
- 确认雷达型号 → 换真实驱动，核对 `docs/BOARD_PROTOCOL.md` 的字段
- 8 个表情的 16×16 图案（与 QA 实拍对照）
