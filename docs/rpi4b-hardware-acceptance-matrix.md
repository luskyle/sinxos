# Raspberry Pi 4B 真机验收矩阵

这份矩阵只列出需要上板执行的项目。模型、ARM64 构建、符号检查和 QEMU
结果都不是真机证据。每项执行后记录镜像 SHA-256、源码提交、板卡修订、
固件版本、接线、命令输出和失败后的恢复结果；在证据归档前不把
`hardware_verified` 改为 `true`。

## 安全前置条件

1. 使用独立测试板卡和可恢复的 SD 卡，先保存原启动镜像和设备树。
2. 逐项确认外设接线、3V3/5V 电源、电平、地线和主机侧测量条件。
3. 不要在未确认显示面板 DCS 表、I²S/PWM 负载、USB 供电预算和电源域
   消费者静默时上电。
4. 需要系统重启的测试前，确认看门狗故障保留状态、串口控制台和 SD 启动
   恢复方式。
5. 每个镜像在使用前执行镜像 SHA-256；不要把旧镜像或未更新 DTB 当成当前
   提交证据。

## 优先级 1：可独立执行且已有显式命令的外设

| 项目 | 建议镜像 | 上板命令序列 | 需保存的证据 | 失败恢复 |
| --- | --- | --- | --- | --- |
| I²C | `--i2c-cli` | 先确认接线和目标地址；`i2c open 1 0x3c 100000`、`i2c write 0000`、`i2c read 2`、`i2c close` | 启动日志、命令输出、示波器/逻辑分析仪上的 SDA/SCL 地址与 ACK、上拉电平 | 命令失败后保留 `status` 错误；必要时 `i2c close`，检查总线是否被占用或控制器 fault |
| SPI | `--spi-cli` | 在 DTB 已声明设备后：`spi open 0 0 0 1000000`、`spi exchange 9f000000`、`spi close` | CS/SCLK/MOSI/MISO 波形、模式、频率、外设返回、无其它 CS 受影响 | 不自动重试；关闭后确认 CS 已释放，故障状态由控制器 close/reboot 恢复 |
| 摄像头 | `--camera-cli` | 先确认 CSI 排线与摄像头供电；`camera open`、`camera status`、`camera capture`、`camera close` | 传感器 I²C ID、模式配置日志、帧长度/CRC/非零数、稳定帧或失败阶段 | 失败后执行 `camera recover` 或关闭；检查摄像头电源、CSI lane、GIC134/135 和 Unicam fault |
| I²S | `--i2s-cli` | `i2s open 1`、`i2s format 48000 16 1 1000`、`i2s write <pattern>`、`i2s close` | BCLK/LRCLK/DIN/DOUT 波形、采样率、双声道数据、DAC/接收器结果 | 失败后 `i2s restore` 或 `recover`；核对时钟、GPIO 复用、FIFO 欠载/溢出 |
| UART2..5 | `--uart-cli` | 确认 UART 节点已启用并对端已连接；`uart open 2`、`uart config 115200 8 0 1 0 1000`、`uart write <pattern>`、`uart read <n>`、`uart close` | 对端回环内容、TX/RX 电平、波特率、GIC153、break/CTS/RTS 物理波形 | 错误后 `uart recover`；检查对端、线序、pinmux、流控和共享 IRQ |
| SD | `--sd-cli` | 使用专用卡先执行只读：`sd open ro`、`sd status`、`sd read 0`、`sd close`；写测试仅在 `SD_WRITE` 和独立数据分区已确认时进行 | 卡容量、扇区 CRC、介质错误状态、写后回读和 FAT 分区边界 | 失败后关闭会话，核对介质、控制器状态和 SD 数据分区；必要时重启 |
| RNG200 随机节点 | `--rng-cli` | `rng open urandom`、`rng read 64`、`rng status`、`rng close` | 原始 RNG200 健康筛查、ChaCha20 播种、随机节点读取长度/CRC 和重复次数 | 失败后关闭；重新启动验证控制位恢复和未播种节点不被发布 |
| watchdog | `--watchdog-cli` | 在可控测试镜像中 `wdt open`、`wdt timeout 3000`、`wdt start`、`wdt feed 1`、`wdt status`、`wdt stop`、`wdt close` | 超时寄存器、剩余时间、喂狗前后差异、停止后时间归零；另一次专门验证超时复位 | 失败后保持句柄并检查 guard 状态；必要时外部复位，不能当作正常停止 |
| GPIO/LED/thermal/OTP | 各自专用镜像 | `gpio open PIN MODE [latch]`、`gpio read`、`gpio write 0\|1`、`gpio status`、`gpio close`、`leds`、`thermal status`、`otp probe` | 引脚电平/边沿、`GPIOC_READ/WRITE` 返回、LED 目标状态、温度样本、OTP 非零字节计数 | 对输出类使用原状态 restore；检查 pinctrl lease、设备节点关闭和文件错误，必要时 `gpio recover` |

## 优先级 2：需要完整链路和外部测量

| 项目 | 前置镜像/入口 | 上板验收重点 | 未完成前禁止结论 |
| --- | --- | --- | --- |
| GENET | `--genet-*` 与网络测试镜像 | 千兆持续压力、背压、对端 CRC、链路变化和在途停机 | 不能把 ARP/UDP 单帧通过写成千兆完成 |
| DMA/eMMC2 | `--sd-dma-test` | ADMA2/IRQ 读写一致性、压力、写路径、介质错误 | 不能把单次扇区读取写成存储完整支持 |
| PCIe/USB | `--xhci-test`、`--usb-hid-runtime`、存储诊断 | VL805、Hub、根/子端口、USB2 IRQ、HID 输入、只读存储探针、热插拔和物理恢复 | 不能把主机模型或一次性 RAM 诊断写成 USB 设备类完成 |
| WiFi | `--wifi-*` | 固件上传、SDIO IRQ/DMA、扫描、关联、TCP/IP 和断连恢复 | 不能把固件启动或扫描写成无线网络完成 |
| Bluetooth | `--bt-firmware-test`、`--bt-cli` | 许可固件、UART/GPIO/电源、HCI、扫描、配对、加密、GATT 和恢复 | 不能把模型、ARM64 链接写成蓝牙完成 |
| PWM/音频 | `--pwm-cli`、`--i2s-cli` | 波形、占空比、时钟精度、欠载、编码器/接收设备和热状态 | 不能把寄存器回读写成音频或 PWM 真机验收 |
| HDMI/DSI/显示 | `--hdmi-display`、后续 DSI 专用镜像 | EDID/HPD/DDC、GIC、VSync/page flip、物理像素、面板 DCS、背光和热插拔 | 不能把 framebuffer/服务模型写成显示完成 |
| 摄像头/CSI | `--camera-cli` | 摄像头供电、I²C ID、RAW10、DMA、GIC、实际帧内容和恢复 | 不能把单次帧长度/CRC 写成摄像头完成 |
| PM/Power | 受控电源域实验镜像 | 冷启动、消费者静默、域切换、功耗、失败回退和依赖外设 | 不能暴露任意域开关，也不能把只读快照写成电源管理完成 |

## 证据归档格式

每个通过或失败项目都保存：

- `verification.txt`：日期、提交、镜像路径与 SHA-256、板卡与固件版本、接线图或
  外部设备型号、执行的命令、通过/失败条件、失败后的硬件状态。
- `commands.log`：完整串口输出，包含初始状态、执行命令、失败和恢复。
- `hardware/`：逻辑分析仪、示波器、摄像头帧、显示画面或网络抓包等原始证据。
- `recovery.log`：停止、恢复、重启及再次运行的结果。

只有全部证据与验收范围匹配后，才在清单中改变某项状态。自动化测试和
ARM64 构建记录继续单独保存，不替代上述真机证据。

Framebuffer早期预留阶段（2026-12-25）：RAM加载的`--framebuffer-cli`首次因真实DTB链路误判返回`-19`，随后修正为`fb -> firmware -> mbox`并进入configure；固件零长度release不带成功位导致第二次PANIC。代码、主机回归和镜像已修正，第三次因板卡未恢复未加载。此项仍为未验收，需一次GLOBAL_EN物理断电后执行，`hardware_verified=false`。

Framebuffer原始响应诊断阶段（2026-12-25）：板卡对上一提交镜像仍在早期release处PANIC；新镜像在失败现场输出configure、几何查询和release的原始tag状态、长度、消息大小、终止符及firmware返回地址/大小，不追加mailbox请求。需一次GLOBAL_EN完整物理断电后复验；真实早期堆截断、`/dev/fb0`及物理显示仍未验收，`hardware_verified=false`。

USB继电器自动复位验收（2026-12-28）：单路CH340 USB继电器按`COM→J2 pin 1(GLOBAL_EN)`、`NO→J2 pin 2(GND)`、`NC`与`RUN`悬空接线，主机脚本发一次1秒脉冲（`A0 01 01 A2`→`A0 01 00 A1`）。脉冲后约3秒CP2102串口（115200 8N1）输出完整冷启动日志：`RPI 4 Model B (0xd03114)`、`PCIe BRCM: link up, 5.0 Gbps x1`、`Starting kernel`、`SinxOS Raspberry Pi 4B shell ready`、`SD: FAT root mounted read-write`并出现`sinxos-rpi4b>`提示符，发送`help`能正常响应。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpi4b-relay-reset-20261228-arm64`（`console.log` SHA-256 `11902391826ca151070851b820bd4191e9618f018965cb0b6c66981944fb0c4d`、`verification.txt`）。这仅证明自动复位路径可用，不改变各驱动项的`hardware_verified=false`状态。
