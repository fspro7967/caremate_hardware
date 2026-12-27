# caremate_hardware

双板真机联调使用 `pio run -e s3-radar-phone -e c3-panel-phone`。S3 负责雷达和按键，C3 通过 GPIO0 驱动灯板。分别烧录对应环境，两个板子都向手机热点网关的 8080 端口轮询。

在本地 `include/secrets.h` 配置热点，按[配对说明](docs/BOARD_PROTOCOL.md)让两块板和 Wi-Fi 版 App 使用同一份配对密钥。更换密钥后需重新构建并部署三端。热点凭据和配对密钥不随仓库分发。

单板版使用 `pio run -e s3-wifi-phone`，蓝牙备用版本为 `s3-phone`。下文的默认环境为电脑 HTTP 调试版。

颐伴外设板固件（第二阶段 W1 起）。ESP32-S3 + 16×16 灯板 + 雷达 + 确认键，负责"板子看得见人、亮得对、按得动"，**不做业务判断**。

## 目录

```
include/board_config.h     接线与驱动选择（型号确认后只改这里）
include/secrets.example.h  WiFi / 主机地址模板，复制成 secrets.h
src/main.cpp               入口：雷达上报、按键 ack、掉线降级
src/led_matrix.*           灯板抽象（WS2812B / 无灯板）+ 优先级渲染
src/radar.*                雷达抽象（LD2410 / 模拟器）
src/http_link.*            主机 ↔ 板 HTTP 链路（板子轮询 /home/display，上报 presence/ack）
docs/BOARD_PROTOCOL.md     协议与显示优先级（冻结草案）
tools/host_stub.py         电脑上的主机桩：收 presence、发 display
```

## 接线清单

已确认（2026-12-05，实物照片）：

| 项 | 结果 |
| --- | --- |
| 灯板 | 16×16 可寻址灯珠（WS2812B 类），背面 3 针 `D0 / − / +`（HX2.54-3），有 In/Out 两组可级联 |
| 灯板供电 | 5V 独立电源；256 颗全白约 15A，**不要从开发板 USB 取电**，GND 必须与开发板共地 |
| 雷达 | LD2410，UART |
| 按键 | S3-DevKitC-1 的 BOOT(0)，后续换外接大按钮 |

还要你按实际接线填：

| 项 | 现状 | 要填 |
| --- | --- | --- |
| 灯板数据线 | `GPIO6` | 接灯板 `D0`（标 In/DIN 的一侧）的实际引脚 |
| 灯板走线 | 蛇形 | 若图案错位，改 `MATRIX_SERPENTINE=0` |
| 颜色顺序 | GRB | 红绿颠倒时改 `led_matrix.cpp` 的 `NEO_GRB` → `NEO_RGB` |
| 雷达 UART | RX=GPIO4 / TX=GPIO5，256000 | 按采购清单 §3：雷达 TX→GPIO4、RX→GPIO5，模块自带电平，不用转接 |
| 确认键 | BOOT(0) | 外接大按钮后改 `BUTTON_PIN` |

> 3.3V 数据电平偏低：如果灯板闪烁或第一颗灯不受控，加 74HCT245 电平转换，或把灯板电源降到 4.5V。

## 编译与烧录

两个板型都支持：

```powershell
pio run -e esp32-s3-devkitc-1                    # 主开发板（默认）
pio run -e esp32-c3-devkitm-1                    # 备件/联调板
pio run -e esp32-s3-devkitc-1 -t upload          # 烧录
pio device monitor -b 115200                     # 串口日志
```

两块板引脚一致（雷达 RX4/TX5、灯板 6）；C3 是单核，动画帧间隔由 33 ms 调到 50 ms，避免 Wi-Fi 与逐灯刷新互相干扰。

WiFi：复制 `include/secrets.example.h` 为 `include/secrets.h` 并填写 SSID / 密码 / 主机地址（模板里的 `HOST_BASE_URL` 填电脑的局域网 IP，同时运行 `python tools/host_stub.py`）。

没填 secrets 也能跑：灯板/状态灯、雷达模拟器、串口日志都正常，只是不发网络包。

## W1 验收（G0 冒烟）

1. 上电：串口打印驱动与版本；灯板彩虹 3 秒（未接灯板时状态灯走色轮）。
2. 雷达：串口每 1 秒输出 `presence/moving/dist`（模拟器 30 秒一个周期）。
3. HTTP：电脑上 `python tools/host_stub.py serve`，板子连同一 WiFi 后，电脑端能看到 1 Hz 的 `home/presence`。
4. 下发：另开一个终端 `python tools/host_stub.py display 2 breath amber` → 板子下一轮轮询（200 ms）后变琥珀呼吸。
5. 按键：按下 → 电脑端收到 `home/ack {"src":"button"}`。

## 下一步（W1 剩余）

- 接上灯板后跑真彩虹，确认颜色顺序与蛇形走线（G0 → G1 语义表静态色）
- 接上 LD2410，核对 `docs/BOARD_PROTOCOL.md` 的 presence 字段与真实距离
- 8 个表情的 16×16 图案（与 QA 实拍对照）
- 灯板电流实测（限流目标 ≤0.9A 来自计划 §7，按实测再定亮度上限）
