# 树莓派 4B 基于 DTB 的驱动接入计划

本计划依据 [`_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb`](../_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb)
整理，并与[驱动集成清单](rpi4b-driver-checklist.md)及[硬件指南](rpi4b-hardware.md)
配合使用。目标是在真实 Raspberry Pi 4 Model B 上按依赖顺序补齐板载驱动；
每次只推进一个可独立验证的小步，保留可回退的 RAM 诊断和现有 SD 启动路径。

## 1. 基准、约束与 DTB 说明

- 当前板卡使用 `bcm2711-rpi-4-b.dtb`；`_build/raspi4b-cli/sd-root/` 下的
  `bcm2711-rpi-400.dtb`、`bcm2711-rpi-cm4.dtb` 不是当前主测试板的目标。
- 基础 DTB 按自身及全部祖先状态过滤后包含 60 个活动 compatible 节点；
  58 个 compatible 节点为禁用状态或被禁用祖先屏蔽。`spidev@0/1` 自身状态为
  `okay`，但父节点 SPI 被禁用，不能视为活动设备。
- 真机固件会根据 `_build/raspi4b-cli/sd-root/config.txt` 应用 overlay；实际
  运行时 DTB 与基础 DTB 可能不同。当前已知的 overlay/配置影响包括：
  - `disable-bt`：禁用蓝牙节点和 aux mini UART，并将 `serial0` 指向 PL011；
  - `dwc2`：可启用 USB OTG 节点；
  - `vc4-kms-v3d`：改变 framebuffer/GPU/显示节点；
  - `cma`：影响 CMA 保留内存；
  - `config.txt` 引用的 `dtoverlay=rpivid-v4l2` 当前在
    `_build/raspi4b-cli/sd-root/overlays/` 中没有对应 `rpivid-v4l2.dtbo`。
- 因此集成流程必须先用基础 DTB 列出候选，再在真机启动日志中核对固件传入的
  运行时 DTB；不得只凭基础 DTB 就访问禁用节点或修改共享引脚。
- 每个驱动遵循既有约束：优先使用许可证兼容的现成驱动；公共实现放
  `drivers/` 并维护该目录 README；板级代码负责 DTB 资源发现、映射范围、
  引脚归属和失败恢复；不得覆盖启动卡或启用未确认安全的外设。

## 2. DTB 活动节点与驱动状态

### 2.1 已部分接入、仍需继续完成

| 节点 / 功能 | 当前实现 | 本次计划后续工作 |
| --- | --- | --- |
| `/soc/gpio@7e200000` `brcm,bcm2711-gpio` | GPIO 2–27 基础读取/功能检查；输出仅 QEMU 验证 | 引脚归属、复用、上下拉、中断及用户 GPIO 设备 |
| `/soc/serial@7e201000` `arm,pl011` | `/dev/console` 轮询 TX、可选 RX IRQ/缓冲/阻塞读取，4096 字节真机通过 | 通用 UART/termios、流控、其他 UART、按运行时 DTB 的 `stdout-path` 选择 |
| `/soc/mailbox@7e00b880` `brcm,bcm2835-mbox` | 固件版本、温度、UART 时钟查询 | 多客户端、通道隔离、恢复语义，及固件 clock/reset/GPIO/power 客户端 |
| `/soc/rng@7e104000` `brcm,bcm2711-rng200` | 原始 `/dev/hwrng0`，有界读取 | 可选熵池接入；不改变原始读取语义 |
| `/soc/watchdog@7e100000` `brcm,bcm2711-pm` | 整机复位、标准设备 ioctl 启动/喂狗/停止/超时复位真机通过 | 长期故障恢复、power-domain 切换 |
| `/emmc2bus/mmc@7e340000` `brcm,bcm2711-emmc2` | PIO 单核 SD 读写与 FAT 验证 | DMA、中断、卡检测/热插拔、错误恢复和 `emmc2bus` DMA 范围 |
| `/scb/ethernet@7d580000` `brcm,bcm2711-genet-v5` | MDIO/PHY/MAC、物理 ARP/IRQ、IPv4/ARP/UDP 网卡；100 Mbps 529 次往返及两轮启停通过 | 千兆丢包/对端 CRC 定位、持续压力、在途停止、链路变化和冷启动 |
| `/scb/pcie@7d500000` `brcm,bcm2711-pcie` | PM 看门狗保护下初始化桥/窗口/链路、发现 VL805 并枚举板载 Hub | 通用 PCI/USB 框架、INTx/MSI、设备类与热插拔 |
| `/timer`、GIC-400、`/cpus/*` | 单核固定配置的定时器和 GIC 基线 | DTB 驱动的定时器/GIC、SMP 与多核验收 |

### 2.2 DTB 活动但尚未接入的主要驱动

| 阶段 | DTB 节点 / compatible | 驱动与验收目标 | 前置依赖 |
| --- | --- | --- | --- |
| 0 | `/soc/avs-monitor@7d5d2000`、`/thermal` `brcm,bcm2711-thermal` | AVS RO 温度传感器公共驱动、DTB 系数解析、`/dev/thermal0`、真机诊断 | DTB、MMIO 映射、缓存/设备访问边界 |
| 1 | `/soc/firmware/gpio`、`/leds`、SD/camera regulators | firmware GPIO、`gpio-leds`、`regulator-gpio`/`regulator-fixed`；先只读/受控输出 | 固件 mailbox 属性扩展；引脚安全确认 |
| 1 | `/soc/cprman@7e101000`、`/soc/firmware/clocks`、`/soc/firmware/reset`、固定时钟节点 | CPRMAN 时钟树及固件 clock/reset provider | DTB、时钟寄存器核对、避免破坏现有控制台/SD |
| 1 | `/soc/dma-controller@7e007000`、`/scb/dma@7e007b00` | `bcm2835-dma` 与 `bcm2711-dma` 通道管理、DMA 地址转换、缓存/超时 | 时钟、内存/保留区策略、设备树 `dma-ranges` |
| 2 | `/soc/watchdog@7e100000`、`/soc/power`、`/soc/mailbox@7e00b840` | PM watchdog/reset/power-domain、固件 power、VCHIQ 客户端 | 时钟、mailbox 多通道与隔离 |
| 2 | `/soc/mmcnr@7e300000` `brcm,bcm2835-mmc`/`sdhci` | SDIO/SDHCI 主机驱动；之后才接入 BCM43455 Wi-Fi 固件和协议栈 | 时钟、DMA、固件 GPIO/电源 |
| 2 | `/soc/serial@7e215040`、`/soc/aux@7e215000` | aux/mini UART 驱动 | 时钟、引脚归属；注意 `disable-bt` 运行时会禁用 |
| 2 | `/soc/serial@7e201000/bluetooth` | 蓝牙 UART/HCI、BCM 固件和蓝牙协议栈 | UART、固件许可、协议栈 |
| 3 | `/scb/pcie@7d500000` 及 `/scb/xhci@7e9c0000`、`dwc2` overlay | PCIe 安全访问、VL805/xHCI USB 栈、USB OTG | 异常/EL2、DMA、时钟/电源、USB 栈 |
| 3 | `/soc/fb`、`/scb/codec@7eb10000`、VC4/HDMI/V3D overlay 节点 | framebuffer/VC4 KMS/HDMI/V3D、rpivid 视频解码器 | CMA、时钟、电源、显示/媒体栈 |
| 3 | `/soc/nvmem/*`、`/arm-pmu`、`/reserved-memory/linux,cma` | OTP/nvmem、ARM PMU、CMA/保留内存分配 | 保留区安全策略、多核/性能支持 |

### 2.3 当前 DTB 中禁用、暂不接入

SPI（含 aux SPI）、I²C（含 `i2c0mux`）、PWM、I²S/音频、CSI、DSI、基础
DTB 中的 HDMI/显示/GPU/USB OTG/部分 MMC 和 UART2–5 节点均为禁用状态。
这些节点只在明确的外设需求、overlay 和引脚/电气确认后才立项；不得为了
增加驱动数量而修改设备树状态。

## 3. 分阶段执行顺序

### 阶段 0：DTB 基线与小步驱动（当前）

- 固化本计划，并以基础 DTB + 运行时 DTB 复核活动节点。
- 接入 `brcm,bcm2711-thermal`：解析父 syscon/AVS 节点、thermal zone
  `coefficients`、valid/data 位和温度换算；提供公共读取接口及
  `/dev/thermal0` 只读设备；增加 DTB/寄存器主机测试、构建配置隔离测试和
  真机 RAM 诊断。
- 验收：主机测试通过；真机诊断输出 `THERMALTEST PASS`，读数处于合理范围
  并与 mailbox 温度进行合理对照；恢复原 SD 启动，启动区 CRC32 不变。
- 状态：**已完成（thermal 子项）**：`drivers/thermal` 公共驱动、只读
  `/dev/thermal0`、DTB 发现、主机测试、配置隔离测试和 Pi 4B 真机
  `THERMALTEST PASS error=0 temp_mC=49660 raw=0x000106e4` 已通过；
  后续继续阶段 1 的 firmware GPIO/regulator、LED 和时钟基础。

### 阶段 1：固件基础与板级低风险外设（已完成）

- 扩展 mailbox 属性请求能力，接入 firmware GPIO、fixed/gpio regulator 和
  `gpio-leds`；先做只读或受控诊断，不驱动未知引脚。
- 接入 CPRMAN 时钟树及 firmware clock/reset；先做只读频率/父时钟验证，再
  逐步让控制台、SD 和 aux UART 使用 DTB 时钟。
- 验收：每个驱动有主机测试、构建隔离测试、README 和真机 RAM 诊断；
  不破坏现有控制台、SD FAT 与 reboot。
- 状态：**已完成**。新增通用 mailbox property、firmware GPIO、GPIO LED、
  fixed/GPIO regulator、CPRMAN、firmware clock/reset 驱动及板级 DTB
  发现；`--firmware-test` 真机输出 `FWFIRMTEST PASS` 和
  `CLOCKTEST PASS`（Rev 1.4，镜像 SHA-256
  `45531847c89553c72b2d98de6b0e72c5af5dc9080a087b508f60b0c4d03bf675`），SD 启动恢复且启动区 CRC32 不变。主机测试
  `tests/firmware/run_tests.sh`、`tests/clock/run_tests.sh` 与构建隔离
  测试通过。

### 阶段 2：DMA、电源与存储基础（已完成，阶段 3 进行中）

- 接入 `bcm2835-dma`/`bcm2711-dma`，覆盖通道申请、描述符、DMA 地址转换、
  缓存维护、超时和复位恢复。
- 完成 `bcm2711-pm` watchdog/reset/power-domain；将 eMMC2 从 PIO 逐步迁移
  到中断/DMA 路径并验证错误恢复。
- 验收：先主机故障注入，再在真机 RAM 镜像验证；DMA 缓冲区失败后不得
  被错误回收，SD 启动区保持不变。
- 状态：**已完成**。新增公共 DMA、PM 看门狗/设备、固件电源域驱动及
  板级 DTB 校验；eMMC2 ADMA2+IRQ 扇区读取已切换进 `sd_read_sector()`
  并在真机与 PIO 结果比对。`--dma-test` 输出 `DMATEST PASS`，
  `--pm-test` 输出 `PMTEST PASS`（固件 domain 标签 `0x00030030` 读取到
  23 个域、4 个上电），`--sd-dma-test` 输出 `SDDMATEST PASS`；主机
  `tests/dma`、`tests/watchdog`、`tests/power` 和构建隔离测试通过，
  SD 启动区 CRC32 保持不变。后续 `--watchdog-reset-test` 通过标准设备
  ioctl 的启动/喂狗/停止/重启及故意超时复位。限制：DMA 仅轮询内存拷贝
  接口，电源域切换尚未在真机验证。

### 阶段 3：SDIO、以太网与 USB（进行中）

- 接入 `/soc/mmcnr@7e300000` 的 SDIO/SDHCI 主机驱动，之后单独评估
  BCM43455 固件、Wi-Fi 与蓝牙协议栈。
- 完成 GENET 物理 RGMII/PHY 收发、中断、持续流量和停止/恢复。
  目前物理 ARP、513 次 IRQ 收发及 IPv4/ARP/UDP 适配已通过；
  100 Mbps 下 529 次往返与两轮启停通过，千兆持续测试仍丢包且
  对端记录 CRC 错误，根因尚未隔离。持续压力、在途停止和冷启动仍待验证。
- 当前 PCIe 初始化和 VL805/板载 Hub 枚举已通过看门狗保护的真机诊断；
  继续接入 USB 主机框架、Hub 子设备、传输 endpoint、设备类及中断。
- 验收：每个驱动分别有真机诊断、失败恢复和文档记录；不得用 U-Boot
  网络或 QEMU 结果替代 SinxOS 真机功能验收。
- 当前状态：SDIO 板级发现与轮询识别驱动（`drivers/mmc/sdhci_sdio.*`、
  `raspi4b_sdio.*`、`--sdio-test`）已实现，主机测试、构建隔离测试和
  真机 RAM 诊断 `SDIOTEST PASS` 均通过（镜像 SHA-256
  `5725e9227f40cf0e5c4323b58b243841387acee98179439f79fdfe0f1572ee05`），
  SD 启动区 CRC32 不变并恢复原 SD 启动。CMD53 轮询字节模式读写、最多
  511 块的块模式读写、R5 错误和复位恢复已实现并通过主机测试；
  `--sdio-cmd53-test` 在真机完成 I/O Reset、重新初始化和 Function 1
  背板读取，输出 `SDIOCMD53TEST PASS`，读回 ChipCommon 核心 ID
  `0x15264345` 并恢复 FBR/时钟/窗口（最终镜像 SHA-256
  `bb0dbf68e6734293a60c9fec52458284e6cabcfc4289f0ff25a8b7916cda9f30`），
  启动区 CRC32 保持不变。`--sdio-data-test` 后续通过单/多块读取、拒绝
  写入后的恢复、4-bit 读取及恢复 1-bit；`--sdio-irq-test` 后续通过主机
  command/PIO/transfer IRQ、额外 192 次读取、680 次 IRQ/等待及解绑。
  与 eMMC2 通过共享 IRQ 分发器完成交替读取和 SDIO 解绑后的 SD DMA 读取。
  成功数据写入、DMA、SDIO function IRQ、并发压力和无线固件/协议栈仍待验证。PCIe 在当前桥/窗口/固件复位顺序及 PM
  看门狗保护下已通过 `PCIEBRINGUP` 和 `PCIEXHCI`，历史 SError 根因
  未完全隔离，不得移除保护。`--xhci-test` 枚举并配置板载 VIA Hub，
  128 次状态读取与 128 条命令通过，结束时确认 DMA 已停；仍无 USB
  设备类、下游设备和热插拔验收。

### 阶段 4：显示、GPU、视频和平台收尾

- 按 DTB overlay 实际启用情况推进 framebuffer、VC4 KMS/HDMI、V3D、
  rpivid 和 CMA；先验证保留内存与时钟/电源，再接入显示/媒体栈。
- 完成 OTP/nvmem、ARM PMU、DTB 驱动的 GIC/定时器、多核和内存压力。
- 验收：显示/媒体使用指定设备验证；多核和 MMU 单独记录，不以单核 CLI
  通过代替。

## 4. 每个驱动的交付清单

1. 在 `drivers/<类别>/` 放公共实现、`README.md` 记录来源/许可、配置、
   接口、测试和限制；板级适配放 `bsp/arm64/raspi4b/src/`。
2. 为 DTB 发现增加资源、权限、地址转换、状态及错误路径主机测试；为
   寄存器逻辑增加桩测试和故障注入。
3. 增加构建选项及 `tests/test_rpi4b_build_config.sh` 配置隔离检查。
4. 真机使用 RAM 诊断镜像和 `tests/test_rpi4b_hardware_ram.py`，确认
   MBR/系统分区 CRC32 不变并恢复原 SD 启动；保存镜像 SHA-256 和输出。
5. 更新 `docs/rpi4b-hardware.md`、`docs/rpi4b-driver-checklist.md`、
   `tests/README.md`、`tests/regression-test-cases.md` 和相关驱动 README。
6. 清理本次创建的专用 `_build` 子目录，避免积累临时构建产物。
