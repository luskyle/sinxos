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
| `/soc/gpio@7e200000` `brcm,bcm2711-gpio` | GPIO2–27 基础读取/功能检查；公共 pinctrl 占用、mux/pull、回滚模型通过，BSP 只读快照已构建；真机写入未验收 | `--pinctrl-test` 真机核对、peripheral 归属/接线、复用/上下拉/输出电气验收、中断及用户 GPIO 设备 |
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
这些节点的板级启用和真机访问须先明确外设、overlay 和引脚/电气条件；
公共驱动及故障模型可独立开发，不得为了增加驱动数量而修改设备树状态。
2026-12-18 已先补 GPIO/pinctrl 共用占用与失败恢复基础，当前 BSP 写入
固定拒绝。I²C/SPI/PWM 后续仍需运行时 DTB 与指定外设验收。
随后新增基于固定 Apache NuttX 来源的 BSC 轮询/重复起始核心，691 个
单消息和 1556 个 Sr MMIO 故障用例通过。OS I²C master 已实现本树
STOP/NOSTOP/NOSTART 语义、跨组全部预检、部分接收回填、共用 deadline
和 mutex/硬件故障隔离，I2C_RESET 开/关 ABI 模型及 ARM64 驱动库编译
通过。新增 `raspi4b_i2c_resources` 纯 DTB 校验，覆盖直接
BSC0/1/3/4/5/6、CPRMAN/IRQ/MMIO、合法 pin 对及声明的 pin/GPIO/hog
冲突；57 个独立用例、含基准基础 DTB 的 75 个用例和 ARM64 链接通过。
基础 DTB 的 GPIO 范围 `0xb4` 现由只读 pinctrl 的独立 BSP 策略
处理：保留原始长度，完整范围/映射/冲突校验后才显式允许 BCM2711
pull 跨度至 `0xf4`。带基础 DTB 的 48 个窗口/准备模型及三种反向
控制通过，新只读镜像已构建，真机快照仍待验收。I²C 资源解析本身
不执行该策略或授予 lease。基础串口仍有待固件修补的 pinctrl 占位
值，不能以基础 DTB 代替最终运行时 DTB。未启用节点或注册板级
总线；接下来补稳定时钟/实际 pin lease、OS 客户端/字符入口和指定
外设 Sr 波形/收发/恢复验收。
时钟依赖检查已修正 VPU/core 没有普通 ENABLE 位的读取语义，通用
enable 接口拒绝写 VPU；另修正 PLL channel 零编码为 256。30 个
mux/channel/gate 组合、边界及三种反向控制通过，ARM64 实际链接
通过。该修正只保证已覆盖的读取/拒绝语义，尚未取得 firmware
稳定频率契约，不能直接把观察值当 BSC 的稳定父时钟。
随后补齐 gate 的带密码写入、读回/屏障、有界 BUSY 等待、分频范围
拒绝和失败恢复；124 个 MMIO 故障/时钟用例（含 19 种描述）及四种
反向控制通过。BSP 重新发现保留未恢复故障，SDIO/WLAN 沿用已有
运行时钟、只对关闭 gate 调用启用；74 个冷时钟故障边界和 250 MHz
沿用模型通过。ARM64 WLAN runtime 及只读候选均已重建，尚未上板。
成功 gate 的完整归还、parent/firmware lease 与 BSC 时序契约仍未完成。
现已增加 BSC core/OS master 的条件性 parent-ceiling 入口，30 组频率
模型及两种 OS ABI 的 Sr 用例通过；上界模式明确报告 actual=0，
不以瞬时频率作固定值。固件 max/min/current/min/max 五查询和
CPRMAN 前后采样已形成只读观测，29+24 个用例及五种反向控制通过，
`--firmware-test` 可输出 `CORECLOCKINFO ... lease=none`。
这些入口没有提供持续频率上界保证或 pin lease，实际 BSP 准入仍缺
可验证契约；不得直接把广告 max 或本次采样用于注册总线。
随后新增默认关闭的 `RASPI4B_I2C_BUS` 资源生命周期，组合实际
resources/BSC master/pinctrl：要求 platform 持有控制器、接线和
持续频率范围保证，先确认 BSC 停机才 claim/apply 整组 pin，关闭时
按 BSC→pin 核对/恢复/释放→platform 顺序处理。故障保留必要资源，
仅在 owner 确认归属后显式恢复关闭，不重试事务；普通客户端不能
单独关闭底层 master。两种 ABI 各 676 个跨资源故障用例、五种
反向控制、配置拒绝和完整 ARM64 链接通过。
实际 platform provider、可写 BSP policy、启动/字符入口及真机
外设条件仍未完成，不启用节点或将模型资源 lease 当作真机接纳。

2026-12-22 I²C字符上层后续：新增默认关闭的 `I2C_DRIVER`，通过显式
`i2c_register`/`i2c_unregister` 把已有 master 发布为 `/dev/i2c0..99`，
实现1..16消息有界 `I2CIOC_TRANSFER` 和可选 `I2CIOC_RESET`。短spinlock
保护节点/引用/打开计数并把发布、注销和等待中的open同步；每节点mutex
串行化transfer/reset与注销排空。仍有打开句柄时注销返回EBUSY，VFS返回
不确定移除错误后永久隔离master/path；mutex lock/unlock故障拒绝后续操作
并保留可观察EUCLEAN，迟到open无法解引用已释放对象。模型覆盖两种reset
ABI、两线程串行化、全部描述符预检、错误注入和quarantine，8份反向控制
均被拒绝；两套实际ARM64配置编译一次上层，普通镜像没有上层/master启动
入口，强制保留注册/注销和master初始化四API的ELF无未解析符号。尚无BSP
启动调用、实际platform/clock/pin provider、运行时DTB接纳或真机外设
波形/收发验收，不能将字符节点模型视为I²C完成，也不启用禁用节点。

2026-12-22 I²C板级设备组合后续：新增默认关闭的
`RASPI4B_I2C_DEVICE`，在真实 `raspi4b_i2c_bus_initialize` 完成
resources/BSC/pinctrl/platform 收养后才用 `i2c_register` 发布
`/dev/i2cN`。字符注册失败回滚完整 bus；回滚清理失败保留对象供
recover_close。close 先 `i2c_unregister`，忙打开或注销失败保持原状；
`-ENOENT` 表明旧上层已被前次故障移除，继续关闭 bus；bus close 失败保留
资源供显式恢复。5 份组合层反向控制及真实 ARM64 三层组合链接通过，
普通镜像无组合/bus/上层/master 入口。仍缺实际 platform provider、可写
BSP pin policy、boot 调用和指定外设真机波形/收发验收。

2026-12-19 SPI公共核心后续：默认关闭的 `BCM2711_SPI` 从固定Apache NuttX
字节FIFO路径适配为有界轮询，normal控制器与AUX/slave分开。8位mode0..3、
active-low native CS0/1、连续片选、收发/dummy/discard/原地交换、向上偶数
分频、绝对期限和停机读回/完整配置恢复已实现。494个独立设备侧模型场景、
37处MMIO两种失败写入结果、16种编译后被拒绝的错误变体、配置隔离以及两个
ARM64库/独立四API ELF通过。正常ELF没有SPI调用；尚无资源解析/映射、
实际fixed clock/pin provider、OS master、设备入口或真机收发，不启用禁用
节点。下一步须先明确normal/AUX资源与引脚/持续时钟归属，再做指定外设
CS连续性、模式/速率、收发和失败恢复，不以公共核心模型完成替代SPI验收。

2026-12-19 SPI板级资源后续：默认关闭 `RASPI4B_SPI_RESOURCES` 现校验五normal
控制器、固定MMIO/IRQ150/clock20、35条合法信号路由和1..2显式外设，native
active-low CS/mode0..3/单lane；未知SPI能力、GPIO CS和冲突拒绝。105独立/
130含基础DTB用例及I²C完整回归通过。provider/pin/GPIO/MMIO只读逻辑与I²C
共享，未接纳持续频率或写pin policy。基础SPI0的GPIO CS、SPI3..6缺外设及
未修补UART占位均记录为真实阻碍；内存测试变体不用于板卡。下一步完成OS
SPI客户端和运行时clock/pin生命周期，再按指定接线/外设验收；AUX及其余
20类缺项、原SD恢复顺序保持。

2026-12-19 SPI任务接口后续：默认关闭 `BCM2711_SPI_MASTER` 使用现有OS序列
描述并直接返回errno，不以void select/exchange隐藏失败或伪装跨调用CS。
显式设备表、全请求预检/TX快照、按连续CS组合并、完整已收字节回填、请求
总期限与mutex/core故障保留已实现；485/489双ABI用例、20种各双ABI编译后
被拒绝变体、五种配置拒绝和三种ARM64库/独立五API ELF通过。正常ELF没有
SPI调用；通用spi_dev_s、字符节点与实际BSP生命周期/clock/pin provider仍
未接入。下一步组合实际resources/master/pinctrl并保留依赖故障，再接显式
设备入口和指定外设验收；AUX/IRQ/DMA及其余20类范围、原SD恢复顺序保持。


2026-12-19 SPI生命周期后续：默认关闭 `RASPI4B_SPI_BUS` 已组合真实资源/
master/pinctrl，显式完整设备ID/CS表与DTB mode/限速；平台持续fixed-parent/
排他controller契约覆盖失败恢复，初始化不探测外设。关闭先完整detach master，
再核对/恢复/释放pin，最后归还platform；部分初始化和故障保留资源，仅owner
显式恢复关闭。外层bus别名拒绝。两ABI各976次跨资源故障、17种双ABI编译后
被拒绝变体、七种配置拒绝和两种ARM64库/独立四API ELF通过；113个mutex
不确定模拟OS每ABI只验证隔离后丢弃，不冒充恢复。真实provider、可写pin
policy、启动/字符入口及指定外设/逻辑分析仪验收仍未完成，普通镜像无SPI调用。
下一步取得可验证的持续clock/controller/pin保证再接入显式客户端；AUX/IRQ/
DMA、其他片选/位宽及全部20类缺项和原SD恢复顺序继续保留。


2026-12-19 SPI条件性时钟后续：三层显式initialize_ceiling已实现，保留原
fixed API，平台可在另行证明持续上界/无毛刺/外设时序容忍后选择可变父时钟
路径。actual=0和上界标记避免伪报恒定速率；请求/清理期限不延长。1032 core、
972/980 master、两ABI各1952次跨资源故障、11种双ABI反向控制、两种ARM64
七API ELF通过。普通镜像无SPI入口；物理持续上界、pin/controller归属和设备
接线/验收仍未完成。下一步核对真实固件/启动策略能保证的范围、接入provider
和显式设备，再按原SD恢复及指定外设/逻辑分析仪完成验收，全部20类范围保持。

2026-12-19 AUX SPI公共核心后续：默认关闭的 `BCM2711_AUX_SPI` 已实现AUX
SPI1/2的mode0/2、MSB-first、1..65535字节、四包有界FIFO、外部GPIO CS、
固定或显式上界父时钟、绝对期限和先停机后撤销/恢复/保留故障。1047个独立
设备侧场景、22种编译成功反向控制、配置拒绝和三个ARM64配置的库/正常镜像/
独立四API ELF通过；普通镜像没有AUX调用。核心不访问共享AUX ENABLE/IRQ/
mini UART，要求native CS全部未路由。CPHA1/native CS、实际AUX DTB资源/
映射/gate/clock/pin/GPIO provider、OS入口和指定外设/逻辑分析仪验收仍未
完成，不能把模型或独立ELF当作AUX或全硬件支持完成。

2026-12-21 AUX SPI板级资源后续：默认关闭的
`RASPI4B_AUX_SPI_RESOURCES` 已校验Pi 4B SPI1节点/MMIO/共享IRQ拓扑、
CPRMAN→AUX clock1门控链、显式active-low GPIO CS、1..32个mode0/2单lane
外设、GPIO19..21 ALT4路由及pin/GPIO/MMIO冲突；只读失败不发布、不改DTB。
真实基础DTB默认禁用且启用后仍缺CS/pinctrl，SPI2无Pi 4B可用路由证据，
明确拒绝。86个场景、20个编译成功反向控制、配置拒绝和两种ARM64实际库/
普通镜像/独立五API ELF通过。下一步实现真实AUX gate/clock/pin/GPIO
provider与失败保留/恢复生命周期，再接OS入口和指定外设；尚未新增真机证据。

2026-12-21 共享pinctrl租约输出后续：`bcm2711_pinctrl_output` 允许已取得并
应用为OUTPUT的单个lease引脚通过原子SET/CLR切换，写前后核对完整状态、
barrier及外部漂移处理，不确定失败保留FAULT并显式restore恢复。28个新增
操作故障边界、12种编译成功反向控制、完整GPIO回归和ARM64库/独立API ELF
通过；不保证多pin同步或无瞬态，外设静止及setup/hold由调用者负责。下一步
用它驱动AUX外部GPIO CS并组合共享门控/时钟/pin生命周期；无新增真机证据。

2026-12-21 AUX SPI板级生命周期后续：默认关闭的
`RASPI4B_AUX_SPI_BUS` 已组合DTB资源、AUX核心、共享pinctrl/GPIO及外部平台
契约；平台原子取得AUX门控掩码2并证明固定/持续上界父时钟，租约pinctrl
通过原子输出和平台时序回调驱动active-low CS。transfer按设备mask/mode/
限速准入；关闭按核心停机/解绑→pin核对/恢复/释放→平台释放，失败保留资源。
双设备固定/ceiling收发、设备限制、22种非法配置、正返回/平台/pin故障及
显式恢复场景通过，15种编译成功反向控制、配置隔离和ARM64实际库/普通镜像/
独立五API ELF通过。下一步实现真实AUX门控/时钟platform provider、可写板级
pinctrl policy和任务串行化/OS入口；尚无新增真机证据。

2026-12-21 PWM公共核心后续：默认关闭的 `BCM2711_PWM` 已实现两个通道的
直接数据PWM模式，保存原停机快照、验证全部写入读回、先停两个通道才改
RNG/DAT、支持极性/idle与固定或显式持续上界父时钟，失败恢复原快照并保留
FAULT供显式recover。23组场景、100个MMIO故障边界、18种编译成功反向控制、
配置拒绝和QEMU/实际板ARM64库/普通镜像/独立六API ELF通过，普通镜像无PWM
入口。尚未接DTB资源、时钟/pin/GPIO生命周期或输出节点；serialiser/FIFO/
DMA/M-S模式和音频/物理波形验收仍未完成。

2026-12-21 PWM板级资源后续：默认关闭的 `RASPI4B_PWM_RESOURCES` 已校验
PWM0/PWM1精确映射、CPRMAN clock30、可选assigned提示、无DMA、每通道合法
外部路由（GPIO12/13/18/19/40/41/45）及共享pin/GPIO/MMIO冲突。68个只读
用例、16种编译成功反向控制、配置拒绝和ARM64实际库/普通镜像/独立七API
ELF通过。真实基础DTB仍保守拒绝；下一步实现真实连续时钟/platform provider、
可写pin生命周期与OS输出，再接指定波形/音频。

2026-12-21 PWM板级生命周期后续：默认关闭的 `RASPI4B_PWM_BUS` 已组合
真实资源/双通道核心/共享pinctrl/平台契约；平台固定或显式上界父时钟覆盖
输出和失败恢复，apply启用路由通道前只读核对pin且不允许外部漂移后输出，
停止PWM后才恢复pin并最后释放平台。固定/ceiling、外部漂移、平台/核心/pin
故障及显式关闭通过，14种编译成功反向控制、配置七拒绝和ARM64真实库/
普通镜像/独立十三API ELF通过。下一步实现实际持续clock/platform provider、
可写pinctrl policy与OS输出节点；尚无真机波形或音频证据。

2026-12-21 固件framebuffer后续：mailbox新增多tag原子property请求和零长度
tag，完整校验/不发布/超时隔离保持；framebuffer核心通过原子配置+分配和
二次pitch/offset验证，处理alignment、32位DMA范围、尺寸上界和失败不发布，
并提供显式release（不恢复旧像素）。13种多tag/framebuffer式模式、16种
framebuffer模式及两模块合计22种编译成功反向控制、配置拒绝和ARM64真实库/
普通镜像/独立三API ELF通过。尚无Board映射/DMA/cache、HDMI模式/EDID、
OS帧缓冲节点或真机显示验收；配置可能隐式释放旧firmware缓冲。

2026-12-21 framebuffer surface后续：默认关闭的
`BCM2835_FRAMEBUFFER_SURFACE` 把调用者证明对应DMA地址的CPU映射绑定到geometry，
使用真实pitch进行原始32位像素读写/矩形填充，并只flush目标脏范围或完整
buffer；严格拒绝格式/对齐/pitch/size/DMA回绕/对象重叠和越界矩形。15种编译
成功反向控制、配置拒绝和ARM64真实库/普通镜像/独立九API ELF通过。它不映射
内存、不转换颜色字节、不释放firmware缓冲；实际板级映射/cache provider、
HDMI模式/EDID、OS节点与真机显示仍待完成。

2026-12-21 framebuffer板级生命周期后续：默认关闭的
`RASPI4B_FRAMEBUFFER_BUS` 在纯预检后按display/mailbox独占→原子配置+分配→
平台完整DMA范围映射/cache契约→surface绑定执行；关闭依次flush/卸载surface、
release firmware、unmap、release display，失败保留剩余资源和FAULT，显式
recover_close只继续前向清理。17种编译成功反向控制、四类配置拒绝和ARM64
真实库/普通镜像/独立16 API ELF通过。尚无真实保留内存/映射/cache provider、
HDMI模式/EDID/HPD、OS节点、页翻转或真机显示验收。

2026-12-21 framebuffer固定保留区provider后续：默认关闭的
`RASPI4B_FRAMEBUFFER_PLATFORM` 要求/soc/fb通过唯一mailbox phandle且无直接
MMIO/DMA，只接纳显式compatible=framebuffer、固定reg、非reusable/no-map、
严格高于初始堆并位于编译期RAM内的DTB保留区。真实heap limiter确认堆在保留区
前截断；map把DMA alias 0xc0000000+physical还原为identity CPU指针，flush
调用up_clean_dcache，21种编译成功反向控制、六类配置拒绝和ARM64清洁库/
普通镜像/独立21 API ELF通过。当前实际DTB没有该固定保留区，provider会安全
拒绝；HDMI模式/EDID/HPD、OS节点、页翻转和真机显示仍待完成。

2026-12-21 framebuffer early启动保留后续：默认关闭的
`RASPI4B_FRAMEBUFFER_EARLY` 在堆发布前申请并保留640x480 RGB32 firmware缓冲，
只接受完整位于候选堆及768 MiB映射RAM内、起点严格高于heap_start的范围，并
把heap终点截到physical起点；失败保守release，清理不确定则停止启动。provider
保存单次claim的原始info，bus `adopt`不再次allocate并核对完整metadata，平台
acquire拒绝normal/adopt模式错配。18种编译成功反向控制、六类配置拒绝、
ARM64 early镜像/真实库/强制29 API ELF通过。默认仍关闭，尚无真实板启动或
显示验收。

2026-12-21 framebuffer会话与启动图样后续：默认关闭的
RASPI4B_FRAMEBUFFER_SELFTEST 通过session接管early缓冲，绘制八条RGB32图样、
逐块/全量clean并读回样本，保留图样且只打印FRAMEBUFFERTEST DRAWN
visual=unverified。session/平台/early合计25个编译成功反向控制、配置拒绝、
ARM64诊断启动镜像/真实库/强制36 API ELF通过。尚无真实板启动或物理画面证据。

2026-12-21 framebuffer /dev/fb0后续：默认关闭的BCM2835/RASPI4B_FRAMEBUFFER_DEV
注册0666字符设备，提供有界原始字节读写、逐fd seek和VIDEO/PLANE/VSCREEN/
FSCREEN只读metadata ioctl，写入精确flush；不支持mmap/pan/blank/模式/overlay/
release。19个device/BSP反向控制、配置与互斥拒绝、ARM64启动设备镜像/真实库/
强制38 API ELF通过。仍无真机VFS或物理显示验收。

2026-12-21 I²S主模式核心后续：默认关闭的BCM2835_I2S支持两声道16/24/32位、
精确持续BCLK契约、停止态预检、轮询FIFO TX/RX、绝对期限、错误撤销与完整
寄存器恢复；21个反向控制、配置拒绝及ARM64真实库/普通镜像/强制9 API ELF
通过。尚无DTB/真实时钟/引脚/DMA/IRQ/音频栈或真机波形验收。

2026-12-21 I²S板级资源后续：默认关闭的RASPI4B_I2S_RESOURCES校验唯一启用节点、
精确0x24映射、CPRMAN clock31、GPIO18..21 ALT0/28..31 ALT2的CLK/FS加数据
子集、可选标准DMA 2/3描述和共享pin/GPIO/MMIO冲突；内部路由拒绝。59个
只读场景、18个反向控制、配置拒绝及ARM64核心/资源库、普通镜像和强制10
API ELF通过。仍无真实持续clock/pin/DMA租约、BSP生命周期、OS音频或真机验收。

2026-12-21 I²S板级生命周期后续：默认关闭的RASPI4B_I2S_BUS组合真实资源、核心、
共享pinctrl和平台精确连续BCLK契约；仅允许带DOUT/DIN的方向，收发前核对
pin，restore后才可换速率，关闭依次停/恢复核心、恢复释放pin和平台release，
失败保留供显式恢复。20个反向控制、完整配置隔离及ARM64真实库、普通镜像/
强制17 API ELF通过。仍无实际clock/pin/DMA provider、OS音频或真机验收。

2026-12-21 PCM clock31事务核心后续：CPRMAN新增精确12.12分频PCM对象，仅接受
xosc/PLLD_PER和可由MASH平均表达的速率；停止态改频、密码/屏障/读回、有界
BUSY、原配置恢复、漂移/FAULT隔离及显式recover。通用enable拒绝PCM，只读
id31可观察。22反向控制、完整时钟回归和ARM64真实库/普通镜像/强制7 API
ELF通过；尚未接真实父PLL/provider或完成模拟时钟/波形验收。

2026-12-21 板级pinctrl受限写升级后续：raspi4b_pinctrl保持默认只读，仅显式
调用enable_writes、无租约/占用且完整0xb4→0xf4窗口成立时安装FSEL/SET/CLR/
PUP_PDN写回调；非对齐/只读偏移、映射不足和活动lease拒绝。6反向控制、GPIO
完整回归及ARM64真实库/普通镜像/强制3 API ELF通过；尚未接I²S平台真机。

2026-12-21 I²S时钟桥后续：默认关闭的RASPI4B_I2S_CLOCK_ADAPTER绑定PCM
clock31 acquire/set_rate/release，精确分频、串行释放、故障重试和ARM64 4 API
链接通过；仍无真实父PLL/GPIO provider。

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

### 阶段 1：固件基础与板级低风险外设（真机部分验证）

- 扩展 mailbox 属性请求能力，接入 firmware GPIO、fixed/gpio regulator 和
  `gpio-leds`；先做只读或受控诊断，不驱动未知引脚。
- 接入 CPRMAN 时钟树及 firmware clock/reset；先做只读频率/父时钟验证，再
  逐步让控制台、SD 和 aux UART 使用 DTB 时钟。
- 验收：每个驱动有主机测试、构建隔离测试、README 和真机 RAM 诊断；
  不破坏现有控制台、SD FAT 与 reboot。
- 状态：**只读 provider 及基础诊断已验收，阶段未完成**。新增通用 mailbox property、firmware GPIO、GPIO LED、
  fixed/GPIO regulator、CPRMAN、firmware clock/reset 驱动及板级 DTB
  发现；`--firmware-test` 真机输出 `FWFIRMTEST PASS` 和
  `CLOCKTEST PASS`（Rev 1.4，镜像 SHA-256
  `45531847c89553c72b2d98de6b0e72c5af5dc9080a087b508f60b0c4d03bf675`），SD 启动恢复且启动区 CRC32 不变。主机测试
  `tests/firmware/run_tests.sh`、`tests/clock/run_tests.sh` 与构建隔离
  测试通过。通用时钟占用/切换、可写 GPIO/调压及更多复位恢复场景
  仍需资源契约与对应真机验收；上述只读诊断不证明整个阶段完成。
  随后新增默认关闭的 `RASPI4B_LED_CONTROL`：仅当 ACT(BCM GPIO42) 与
  PWR(expgpio 2) 已为输出时允许显式会话，保存两灯原始逻辑状态、写入后
  回读、关闭恢复，恢复失败保留会话供重试；6 份反向控制及 ARM64 强制
  四 API ELF 通过，普通镜像无 LED 控制入口或调用。真机点灯/亮度/触发
  器、方向改变和恢复验收仍未完成，EEPROM/OTP 与电源控制也未完成。
  新增默认关闭的 `RASPI4B_LED_CLI`，注册 `leds` 的 status/open/restore
  与 act/pwr on/off；status 只读，open 显式建立会话，restore 失败保留
  会话供重试。6 份命令反向控制与 ARM64 真实镜像构建通过；启动阶段只
  注册命令，不执行任何 LED 写入，真机点灯/恢复验收仍需人工执行命令。
  另新增纯 DTB 的 `RASPI4B_OTP_RESOURCES` 与默认关闭的
  `RPI_OTP`/`RASPI4B_OTP`：校验 `/soc/nvmem` 的 otp/customer/private
  三个固定 `raspberrypi,rpi-otp` 子节点、firmware phandle、唯一 block 与
  192 字上限，再通过 26 值字 mailbox property 分块读取，全部响应成功
  才发布原始字。实现严格只读，DTB 的 `rw` 不会开启写入口；7 份反向
  控制与 ARM64 强制四 API ELF 通过，尚无 boot 调用、设备节点或真机 OTP
  读取，EEPROM 更新和 PoE/电源控制仍未实现。
  新增默认关闭的 `RASPI4B_OTP_CLI`，注册 `otp open|status|close|probe
  otp|cust|priv`；probe 读取完整块、擦除缓冲后仅输出了字节数与非零计数，
  不打印 OTP 值，也没有写命令。6 份命令反向控制与 ARM64 真实镜像构建
  通过；启动只注册命令，不触 mailbox，真机读取验收仍需人工执行 probe。

### 阶段 2：DMA、电源与存储基础（真机部分验证）

- 接入 `bcm2835-dma`/`bcm2711-dma`，覆盖通道申请、描述符、DMA 地址转换、
  缓存维护、超时和复位恢复。
- 完成 `bcm2711-pm` watchdog/reset/power-domain；将 eMMC2 从 PIO 逐步迁移
  到中断/DMA 路径并验证错误恢复。
- 验收：先主机故障注入，再在真机 RAM 镜像验证；DMA 缓冲区失败后不得
  被错误回收，SD 启动区保持不变。
- 状态：**基础诊断及 SD DMA 读路径已验收，阶段未完成**。新增公共 DMA、PM 看门狗/设备、固件电源域驱动及
  板级 DTB 校验；eMMC2 ADMA2+IRQ 扇区读取已切换进 `sd_read_sector()`
  并在真机与 PIO 结果比对。`--dma-test` 输出 `DMATEST PASS`；
  `--dma-irq-test` 已在真机输出 `DMAIRQTEST PASS error=0 channel=0
  lite=0 irq=112 irq_count=1 irq_waits=1 bytes=1024 copies=1
  en=0x00007fff en_after=0x00007fff restored=1 ints=0x00000000
  detached=1`；原 SD 启动及 CRC 恢复成功。该路径只覆盖单通道、单控制块和非共享 IRQ。另有
  `--dma-shared-irq-test` 双通道诊断和 `memcpy_start/wait` 模型已真机通过：
  GIC IRQ119、`irq_count=2 irq_waits=1`、`DMA_ENABLE=0x7fff` 保存恢复、
  原 SD/CRC 恢复。
  `--pm-test` 输出 `PMTEST PASS`（固件 domain 标签 `0x00030030` 读取到
  23 个域、4 个上电），`--sd-dma-test` 输出 `SDDMATEST PASS`；主机
  `tests/dma`、`tests/watchdog`、`tests/power` 和构建隔离测试通过，
  SD 启动区 CRC32 保持不变。后续 `--watchdog-reset-test` 通过标准设备
  ioctl 的启动/喂狗/停止/重启及故意超时复位。限制：DMA 已有单通道完成
  IRQ 诊断，但尚无通用通道调度、共享 IRQ、分散聚集或持续压力验收；
  电源域切换尚未在真机验证。SD 写路径 DMA、介质故障与在途停机等验收
  仍未完成，不能以这些诊断结束阶段。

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
  后续 `--wifi-bus-test --sd-dma-test` 已真机核对 BCM43455 800 KiB TCM，
  通过 1/4 位总线共 4096 字节的跨窗口块写读、四次比较、原 RAM 和
  已停止 CR4 状态恢复；共享 IRQ 回归仍有 192 次 SDIO 读取和 10 次
  SD DMA/PIO 比较。公共 `drivers/wireless/bcmf_sdio_bus.*` 为下一步
  固件/NVRAM 上传提供背板分段、核心下载准备及清理接口。
  `--wifi-firmware-test --sd-dma-test` 已真机验证外部固件/NVRAM 共
  645379 字节上传/读回、长度 token、CR4/HT/Function 2 与 SDPCM v4
  mailbox 就绪及 inactive 核心/控制资源恢复。首轮 NVRAM 起址错误退回
  字节模式导致 R5 拒绝，修复四字节对齐块传输后通过；失败恢复记录保留。
  `--wifi-control-test` 已真机通过 SDPCM/CDC 版本/MAC 查询及恢复；
  `--wifi-clm-test` 已真机通过 CLM 4733 字节七段下载、零状态和版本检查，
  `--wifi-caps-test` 已真机通过 ioctl v2、合法信道/双频/country 查询与
  事件掩码读回恢复；`--wifi-scan-test` 已真机收到事件26并解析16条2.4 GHz
  BSS，DOWN/掩码/核心/SD 恢复通过，5 GHz 实际发现仍待已知 AP 验收。
  显式开放/WPA2 关联控制、独立 worker WLAN 网卡和常驻 BSP 入口
  已有主机故障模型及 ARM64 链接；实际握手仍待指定 AP 验收。
  无关联 runtime 真机首轮完成关闭，二次 SDIO 枚举超时；修正已构建，
  两轮启停和原 SD 启动恢复尚需重验。详细验收及失败恢复见硬件指南。
  DMA、SDIO function IRQ、并发压力和无线联网仍待验证。
  station 已接入常驻网络设备：串行维护 SDPCM session，RX 回调中
  不重入 TX/CDC，credit 背压时保留待发数据，断链立即停止交付。
  先解决并重验 runtime 的重复枚举和失败后 shell/复位恢复；
  常驻传输已拆到独立 BSP 模块，直接模型覆盖首次/复用初始化及关闭
  边界，补上看门狗文件关闭失败后的重启保护；模型不代替真机重验。
  随后使用指定测试 AP 验证双频发现、开放/WPA2 关联、实际 ARP/IPv4/UDP、
  重复启停、错误凭据和在途断链恢复；每轮保持 watchdog 与原 SD 恢复。
  测试 SSID/认证/部署地区需显式配置，不依据扫描结果选择网络或改 country。
  WL_ON 写请求未获有效 firmware 响应，当前诊断要求芯片已上电，
  只恢复原停止核心状态并读回电源；输出控制不得算作通过。
  PCIe 在当前桥/窗口/固件复位顺序及 PM
  看门狗保护下已通过 `PCIEBRINGUP` 和 `PCIEXHCI`，历史 SError 根因
  未完全隔离，不得移除保护。`--xhci-test` 枚举并配置板载 VIA Hub，
  128 次状态读取与 128 条命令通过，结束时确认 DMA 已停；仍无 USB
  设备类、下游设备和热插拔验收。
  2026-12-18 已实现多根端口独立 EP0/context、显式 Disable Slot 归还、
  全速描述符的 8 字节起始和 Evaluate Context、命令故障隔离及失败
  数据映射保留。三设备 1920 次交替控制、20 种命令故障/停机后重建、
  4 种 EP0 隔离、72 种初始 DMA 别名拒绝和 16 个 BSP 编排模型通过；
  十份反向控制被断言拒绝，ARM64 `--xhci-test` 镜像已构建但未上板。
  此后新增 Hub Slot Context 配置、五级 route、最近/继承 TT 和父子
  资源归属；USB 2.0 端口库提供上电、100 ms 去抖、有界复位、新
  C_RESET 读回和 10 ms recovery。独立 `--xhci-hub-test` 读取下游
  设备描述符，再按 child slot→port disable→原逻辑电源→root→Halt
  关闭；端口清理失败单独报告，Halt 失败保留资源/watchdog。
  拓扑/8 种命令故障、27 个端口状态/时间场景、92 个事务故障、
  23 个 BSP 编排和 13 份新增反向控制通过；根/Hub 两种 ARM64
  镜像已构建，尚未上板。先恢复原 SD/CRC、WLAN 两轮启停和只读
  pinctrl/core，再做已知测试设备的 Hub 诊断。
  后续已新增 FS/HS bulk endpoint 准备/同步传输：独立 ring/DCI、
  先 xHC 配置再成功 SET_CONFIGURATION 才开放数据，失败数据保留到
  slot/Halt。1028 次四 endpoint 交替传输、10 类传输/8 类 xHC
  配置/4 类 USB 配置故障和 13 份 bulk 反向控制通过，两种 ARM64
  镜像重建；未接 BSP bulk 路径和设备类，未上板。
  为类恢复先补显式 `xhci_bulk_reset`：Stop/Reset→Drop 并核对
  Disabled→最近 HS TT 清理（实际 USB 地址、single-TT index=1）→
  USB clear halt/GET_STATUS→重建 ring→Add/Running，配对 DATA0。
  失败保留对象/DMA，隔离设备及后代；命令状态不可信隔离 controller。
  24 次成功恢复、4680 次恢复后 TD、191 个阶段故障、24 个拒绝及
  22 份反向控制通过，两种 ARM64 链接通过；无 BSP reset 调用、
  类协议重置或真机证据。该依赖不能替代 BOT/SCSI 本身。
  现已新增完整 USB 2.0 配置读取及 FS/HS alternate 0 的唯一两
  bulk pipe 选择，最多 4096 字节；完整结构、interface/alternate、
  endpoint 数/归属及 header/full 一致性校验，失败不发布结果。
  68 个有效配置、101 个拒绝、57 个读取故障、40000 个畸形输入和
  22 份反向控制通过；6 个组合模型经 EP0 读取后完成 792 个 bulk TD。
  两种 ARM64 库与正常镜像构建、独立显式保留 API 的 ELF 链接通过，
  正常 BSP 仍未引用该对象。接下来需配置选择的 BSP/类绑定、
  BOT/SCSI 事务及类层恢复、指定存储类只读验收和 interrupt
  endpoint/键盘，再补 IRQ/热插拔、USB-C 和完整 USB 3，
  USB 支持状态不升级为完成。
  此后已补 BOT GET_MAX_LUN 合法 STALL 所需的显式 EP0 恢复：
  匹配 STALL→Reset/Stopped→最近 HS TT 双方向清理→Set TR Dequeue→
  地址/DCS/Stopped 核对→重建 ring，才释放失败 span；不自动提交
  新 Setup 或类 fallback。119 次成功会话、15470 次恢复后 control/
  10010 个 bulk TD、336 个阶段故障、27 个拒绝和 26 份反向控制、
  两种 ARM64 链接通过，仍无 BSP/类/真机调用。类层 reset recovery
  还需先停止旧 host bulk TD，再协调 class reset→IN clear→OUT clear，
  不把 EP0 恢复等同于存储已支持。
  host 停止阶段现已由独立 `xhci_bulk_quiesce` 提供：Running→Stop、
  Halted→Reset、Stopped 不发命令；成功不归还 DMA、不重建 ring，
  不允许新 transfer。289 个配对会话、37570 个恢复后 TD、467 个
  阶段故障、19 个拒绝及 19 份反向控制和两种 ARM64 链接通过；
  延迟 DMA、两管停止后的实际 class reset→IN clear→OUT clear、
  根/继承 TT 连续恢复模型通过。这些 host 原语本身不代表存储类
  已支持；之后新增的 BOT 层及其剩余边界如下。
  此后新增生产 `usb_bot`，直接组合配置选择和 xHCI API：GET_MAX_LUN
  及匹配 EP0 STALL 回退、CBW/data/CSW、data STALL/一次 CSW 重取、
  显式双 quiesce→class reset→IN/OUT reset，不重放 CBW/data。
  CPU/bus 工作区预检、CSW relevant 边界及未知 IN STALL 前缀
  ENODATA 保守处理已实现。1035 个正常/十三种关系场景、532 个故障、
  61 个拒绝和 29 份反向控制通过；两种 ARM64 库与正常镜像、独立
  保留 BOT API 的 ELF 链接通过。正常 BSP 尚未提取 BOT 对象，
  随后新增只读公共 SCSI/MSC：INQUIRY/TUR/CAPACITY10/16、
  READ10/16 和一次 REQUEST SENSE；CPU staging 隔离完整 chunk，
  失败不发布该 chunk、不重放，需显式恢复/reprobe。1426 个通用场景、
  117 个实际 SCSI/MSC/BOT/xHCI 组合场景（719 条命令链）及 24 份
  编译成功的反向控制通过；完整 USB suite、两种 ARM64 库/正常
  镜像和独立保留新 API 的 ELF 链接通过。正常 BSP 尚未提取新对象。
  此后默认关闭的只读 block/VFS 已实现：精确 VFS geometry、
  显式共享 owner、offline/一次 detach/tombstone。四组各 83 个
  block 场景、两 ABI 各 30 实际 USB 会话（145/185 命令）及 19 份
  双 ABI 反向控制、四种配置拒绝通过；两个隔离 ARM64 ABI 构建及
  独立 11 API ELF 链接通过。此后新增实际常驻 BSP controller owner，
  根/Hub 自测及控制传输已统一串行。270 个锁场景、实际 owner/block/
  SCSI 两 ABI 组合及 12 份编译成功的反向控制通过；两种正常 ARM64
  ELF 已实际链接 owner。随后新增默认关闭的 BSP 只读存储会话 helper，
  显式选择/上游供电额度、首末块重复比较/独立 CRC、slot/Halt 后退役；
  144 个实际 helper/owner/SCSI/MSC/BOT/xHCI 会话及750条命令通过，
  共用 DMA 窗口4242个边界、18份反向控制、六种配置拒绝通过。
  ARM64 库/正常 ELF、独立显式保留 helper API 的 ELF 链接通过；正常
  ELF 未提取 helper，无专用镜像生成或上板。尚未注册存储节点，接下来
  将 helper 接到显式 BSP RAM 入口、端口/watchdog 生命周期和成功停机
  后退役，再做指定设备真机验收。

  最新阶段已实现独立 `--usb-storage-test` 和必填的八字段目标/供电
  参数，可选外部首末块 CRC。启动入口同时检查 PCIe bring-up/VL805
  能力检查成功，跳过原广泛根端口自测，只访问选定 root 和已识别
  板载 HS single-TT Hub 的直接 child。共享 owner/15秒 watchdog 下
  child close→选定端口 disable/逻辑电源核对→root close/PP核对→
  Halt→retire，清理失败保留 watchdog/常驻故障，直到外部复位。
  173个实际 BSP/Hub/helper/SCSI/MSC/BOT/xHCI场景、280条命令、
  54个启动入口和87个单根电源场景、18份编译成功反向控制通过。
  完整 USB suite/配置隔离及 CRC/仅重复读取两种 ARM64 专用镜像、
  原 root/Hub 镜像通过。专用 ELF 已实际链接存储对象，仍有 RWX
  LOAD 告警；未上板，尚无块节点或下游存储真机证据。下一步先核对
  原 SD/CRC→WLAN两轮启停→只读 pinctrl/core 的恢复证据，再以明确
  目标及独立期望 CRC 做 USB RAM 真机验收。保持全部20类硬件范围，
  不以模型、链接或重复读取一致把 USB/全硬件标完成。

  为键盘补齐下一依赖：公共 xHCI 已有 USB2 LS/FS/HS interrupt
  IN/OUT 的 submit/poll，HS 带宽/周期、独立 DMA lease、跨slot/
  endpoint pending、同步等待期间完成分发和有界处理已建模。
  85会话/5135次TD、52故障、38预检拒绝、26份编译成功反向控制及
  完整USB/storage/GENET回归通过；四种ARM64镜像重建、两个独立
  三API ELF链接通过。没有BSP periodic调用或新增真机证据。
  接下来需补显式取消/停止与错误恢复约定、HID配置选择/boot协议/
  报告解析、输入队列及BSP生命周期，再做指定键盘真机验收；不将
  NAK 当失败，不自动重放未知TD，不用bulk恢复接口操作periodic。
  物理恢复及指定存储验收仍需继续，全部20类目标保持未完成。

  此后已补健康 interrupt 的显式取消：Stop/FSE/Stopped→Set Dequeue
  并核对完整64位输出与DCS后才释放旧TD，保持USB2 toggle及周期带宽。
  空队列/缓存成功完成/部分TD/正常完成竞态、输出状态滞后和环边界
  均建模；394成功会话、25090个新TD、312故障和29份编译成功
  反向控制通过。完整USB suite、四种ARM64镜像和两个独立四API
  ELF链接通过，无BSP/新真机证据。继续显式错误恢复及HID配置/
  boot协议/报告/输入队列/板级生命周期，不能将健康取消当STALL
  恢复、设备类完成或xHC IRQ接入。

  现已新增仅接受匹配当前TD STALL的显式恢复：
  Reset(TSP0)/Stopped→USB CLEAR_HALT→两零字节GET_STATUS→Set Dequeue/
  完整64位指针/DCS/Stopped读回后才退役旧ring/data。保留周期带宽，
  不发TT clear/Drop/Add，不发布失败前缀或重放。84会话及84次同对象
  再次恢复、5544个新TD、576阶段故障、26预检拒绝、36份编译成功
  反向控制及完整USB suite通过；四种ARM64镜像和两个独立五API ELF
  链接通过。仍无BSP/HID或新增真机证据。下一依赖是HID配置选择、
  boot协议/报告、输入队列及共享owner下的板级生命周期；物理恢复、
  指定介质bulk/CRC和全部20类硬件目标继续保持。

  boot HID公共类已补齐：显式匹配USB2 keyboard/mouse、完整配置/HID
  元数据和周期端点校验；SET/GET_PROTOCOL及键盘SET/GET_IDLE，独立DMA/
  CPU报告、32事件原子队列和背压、rollover/相对鼠标/LED控制。取消或
  匹配STALL恢复后合成松键；关闭后排空旧/释放事件才允许retire，绑定
  cookie阻止同endpoint重复类绑定。222实际组合会话/1579报告、150控制
  故障、32传输/恢复故障、49份编译成功反向控制通过；完整USB suite、
  四种ARM64镜像和两个独立16 API ELF链接通过。尚无BSP调用、OS输入
  节点、布局/控制台或键鼠真机。下一步接共享owner下的常驻板级会话、
  显式目标/供电与输入适配；IRQ/热插拔/非boot报告解析仍待实现。原物理
  恢复及全部20类目标保持，不以公共类和模型作为键盘/全硬件验收。

  默认关闭的 `RASPI4B_USB_HID_SESSION` 现提供共享owner下的常驻板级会话，
  显式root/Hub child、VID/PID、配置index、接口、boot协议和供电额度；
  先预检私有DMA再读身份/配置，open IN→配置→实际类绑定，逐份显式请求
  报告，关闭后先排空旧输入、生成并读完松键再退役。132组合会话、71故障、
  25预检、18份编译成功反向控制、六种非法构建拒绝、完整USB suite和两个
  ARM64独立11 API ELF链接通过；正常ELF仍未调用/提取helper。尚无启动/
  端口/watchdog编排、worker、输入节点或键鼠真机验收，下一步接显式入口
  和OS输入适配。串口被动读0字节，未盲发恢复命令，原恢复次序保持。

  2026-12-19 已接默认关闭的 `--usb-hid-test` 显式启动入口，必填八字段
  目标/供电及独立COUNT/CRC/TIMEOUT；两项PCIe门禁、指定root/已识别板载
  Hub child、共享owner/watchdog生命周期与storage共用。非空输入准确数量/
  固定八字节CRC及同一绝对期限通过后，仍须close、核对逻辑电源、Halt、
  排空旧输入、生成并排空松键再退役；松键不混入输入CRC。清理故障保留
  看门狗和隔离状态，Halt但仍retained的类也阻止重新初始化。202个BSP/wire
  场景、54个实际启动门禁、25份编译成功反向控制、完整USB/config suite及
  五种ARM64正常库/ELF/镜像通过；HID正常ELF已实际提取启动/helper/类。
  没有新增真机验收，下一依赖是项目实际input上层、键码映射与worker，再
  接指定键鼠的RAM验收；键盘原始code命名空间由lower约定，USB适配明确采用X11，不能与HID
  usage或legacy kbd_codec混用。原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立CRC的物理
  恢复顺序及全部20类硬件清单保持。

  随后已补默认关闭的OS keyboard/mouse上层与USB→US level-one X11/相对
  鼠标转换，checked enqueue对所有读者全有/全无，队列满保留待投递事件，
  不重放USB；注销清inode private并按旧句柄保留lower，故障保持隔离。
  两种wheel ABI各256映射/100轮实际阻塞pthread竞态、17反向控制、USB/
  config回归和两个ARM64配置的正常库/ELF/镜像、全部12 API独立ELF通过。
  仍无实际BSP输入调用/节点/worker和新真机；下一步接共享owner下常驻
  start/poll/stop、CPU待投递事件与合成释放排空，再做物理恢复及指定键鼠
  验收。未引入布局/控制台、非boot/IRQ/热插拔支持。

  2026-12-19 后续新增默认关闭的 `USB_HID_INPUTDEV`，显式配置一个键盘或
  鼠标节点/私有worker，start/stop异步请求按代数先关闭旧会话；保留CPU
  pending输入并在owner外投递，close→旧输入排空→release→释放排空→retire。
  cleanup失败不重试/不再喂狗，失败guard也不再keepalive；旧unlink文件和
  同名新设备分开管理。两种ABI各200轮启停、42隔离故障、16种双ABI反向
  控制通过；实际worker/input upper/adapter/helper/owner/class/xHCI组合
  各18个LS/FS/HS root/TT会话、4个wire失败、2个close/Halt隔离失败和
  1087次owner-free输入加锁检查通过。两种ARM64正常库/ELF/镜像和全部
  19 API独立ELF链接通过，既有USB/config回归通过。
  指定端口引擎内部拆成open/close-hardware/finish，原诊断顺序保持。
  **尚未接BSP常驻启动/端口/电源/guard回调**：USB raw PM watchdog与WLAN
  `/dev/watchdog0`共用硬件，后者没有per-file lease；不能以一个布尔授权
  或is_running快照代替协调。下一步先实现真实多客户端guard，再绑定常驻
  入口和真机验收。完整20类范围及原物理恢复顺序保持。

  2026-12-19 共享依赖后续：真实PM多调用者协调已实现，raw接口与字符设备
  都按独立绝对期限取最早值；16槽、每open/dup独立、失败STOP恢复原期限、
  故障后拒绝正常续期及显式reset终止状态。1600租约周期、19隔离故障、51个
  逐寄存器故障边界和14份编译成功反向控制通过；实际USB端口/Hub/HID/xHCI
  与协调器24会话及失败Halt期限保持通过。两种ABI、storage/键盘/鼠标与
  WLAN+HID同配置共六种ARM64镜像和两个33 API ELF通过。没有新增真机，
  常驻HID worker尚未绑定真实端口/电源/guard；接下来在共享协调之上完成
  显式BSP入口和节点生命周期，再按既定顺序恢复原SD和验收指定键鼠。
  所有20类支持项保持原边界，未以协调器完成替代任何外设功能验收。

  2026-12-19 常驻BSP绑定后续：默认关闭的 `RASPI4B_USB_HID_RUNTIME` 已把
  实际worker/input节点API接到指定root/Hub端口、电源、DMA和独立PM租约。
  注册CPU-only；异步start在owner内执行两个PCIe门禁。公共PCIe诊断也改为
  同owner/同准入，Halt后CPU事件与松键排空期间仍禁止控制器重建。关闭/释放/
  retire各最多一次，guard或owner不确定保留故障；busy打开不触其他helper。
  两种ABI各24组合会话、4次同板启停、29隔离故障和874次owner-free输入
  加锁检查通过，含PM丢写/到期peer/满租约/健康peer掩盖失败Halt的拒绝。
  仍无CLI/boot启动入口、默认节点/目标/供电或新真机。下一步接显式入口与
  端到端验收，再按原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/
  独立介质CRC恢复与验收；全部20类硬件目标未缩减。

  2026-12-19 显式控制后续：新增 `--usb-hid-runtime` 和实际shell的usbhid
  register/start/stop/status/watch/unregister；runtime跳过启动时PCIe/xHCI
  硬件自测，仅start的worker操作指定目标。watch通过真实input字符上层读取
  键盘X11事件/相对鼠标，数量和绝对期限均显式，文件不确定时隔离binding、
  关闭一次后保留guard且不再续期。两种ABI各24命令全链会话/14读取故障、
  5个boot场景、20份编译成功反向控制和六种ARM64正常镜像通过；QEMU普通
  shell输入通过，不代表USB。没有新增真机，按既定顺序恢复原SD后验证指定
  键鼠；非boot/布局/控制台/IRQ/热插拔/USB3及全部20类缺项继续推进。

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

2026-12-21 I²S端到端设备组合后续：新增默认关闭RASPI4B_I2S_DEVICE，
组合真实资源/引脚快照/受限pinctrl/CPRMAN父源/PCM clock31/I²S映射与timer，
修复局部对象发布时bus/core/PCM身份、platform context和pinctrl lease链重绑；
端到端apply/write/close及父源拒绝通过，ARM64真实库/普通镜像/强制7 API通过。
仍无启动入口、父PLL持续租约或真机波形。

2026-12-21 I²S板级发现入口后续：RASPI4B_I2S_DEVICE新增initialize_board，
从当前FDT、已初始化全局CPRMAN观察xosc/PLLD_PER父源并调用真实平台组合；
依赖RASPI4B_FIRMWARE及完整驱动集合。端到端/配置隔离与ARM64八API通过，
仍无自动启动调用或持续父PLL租约。

2026-12-21 I²S恢复关闭探针：RASPI4B_I2S_PROBE默认关闭，专用镜像在板级
clock发现后调用initialize_board(1)并立即close，不设速率/方向；PASS仅在完整
恢复后输出且标visual=unverified，失败输出unknown/retained与reboot recovery。

2026-12-21 I²S字符FIFO设备后续：BCM2835_I2S_DEV提供0666独占流、格式/状态/
restore ioctl、有界raw 32位read/write、方向/超时/FAULT保护和关闭注销约束；
TX不重放、RX失败清整段。12反向控制、主机fops、完整I²S/配置隔离和
ARM64真实库/普通镜像/强制2 API通过。尚无BSP节点、ALSA/异步/DMA或真机。

2026-12-21 I²S板级字符节点后续：RASPI4B_I2S_AUDIO_DEV注册/dev/i2s0，
桥接真实设备与FIFO核心；字符fault先recover_close再按source重建，关闭先
注销节点，忙open不改两层。联合模型、配置隔离和ARM64强制3 API通过；
仍无启动调用、持续父PLL租约或真机节点验收。

2026-12-21 I²S节点启动注册后续：RASPI4B_I2S_AUDIO_BOOT与恢复探针互斥，
在时钟发现后audio_initialize(xosc)并注册/dev/i2s0，不配置流/不启用方向；
REGISTERED仅成功时输出且标visual=unverified，失败保留并需reboot。配置隔离
和ARM64专用镜像验证通过；未上板read/write。

2026-12-21 I²S有限TX诊断：RASPI4B_I2S_TONE与probe/audio boot互斥，
xosc下48kHz/16-bit TX写4800帧frame-packed方波再restore/close；仅成功恢复
输出DONE visual=unverified，失败recover_close并保留。模型/配置/ARM64专用镜像
通过；启用真实输出，须审核接线/电气且未上板验证。

2026-12-21 蓝牙AUX UART资源后续：第14类新增默认关闭RASPI4B_BT_RESOURCES，
校验AUX UART1/aux/CPRMAN/IRQ93/clock0、BCM43438 230400、固件GPIO0 shutdown、
GPIO30..33 ALT5与共享冲突；真实DTB因PL011控制台占GPIO32/33返回EBUSY。
36场景、配置与ARM64强制1 API通过；无mini UART/HCI/真机。

2026-12-21 蓝牙AUX UART核心后续：新增默认关闭的BCM2835_AUX_UART轮询核心，
要求调用者独占AUX clock0/MMIO/GPIO，保存并恢复原始寄存器；只从停止态配置
8N1和2%以内实际baud，写读回失败恢复原值并保留故障。轮询TX受THRE/TEMT与
可选CTS约束，RX只等待DR，检查CTS或RX错误位不得阻断反向路径；RX错误清零
整段缓冲，所有错误停用RX/TX并通过显式恢复解除。12份编译成功反向控制、
36个资源场景、配置隔离及ARM64真实库/普通镜像/强制9 API ELF通过，普通
镜像无入口、独立ELF无未解析符号。尚无板级AUX时钟/GPIO/BT_ON生命周期、
HCI/固件/协议栈或真机证据，第14类保持进行中。

随后修复恢复状态协调：`recover`先关闭RX/TX/IER并把LCR/BAUD/MCR写回原值，
形成可核对的停止态，保留原CNTL供`restore`最后恢复；原CNTL非零的开机
交接不会再因软件记录与硬件不一致而误报漂移。13份反向控制、配置隔离
与ARM64真实库/普通镜像/强制9 API重新通过，仍未上板。

2026-12-21 蓝牙UART板级总线后续：新增默认关闭的`RASPI4B_BT_BUS`，真实组合
DTB资源、mini UART和共享pinctrl，持有GPIO14/15与GPIO30..33六脚租约；
核验控制台ALT0且不写这两脚，BT四脚由调用者原状态切换ALT5。平台契约必须
独占AUX UART/clock0、给出持续稳定父频率、持有BT_ON并先保证关断；总线按
取得平台→初始化UART→引脚→230400/自动流控→上电顺序发布。关闭按UART停止/
恢复/注销→断电→核对恢复释放六脚→归还平台，任何不确定失败都保留余下资源，
`recover_close`不重放数据。模型覆盖部分初始化、UART/CTS/RX错误、引脚与
时钟漂移、上电/下电及释放故障；13份反向控制、完整配置隔离和ARM64真实库/
普通镜像/强制5 API ELF通过。普通镜像无蓝牙入口；仍缺真实AUX门控、CPRMAN
稳定父时钟与固件GPIO0适配器、HCI/协议栈和真机。

2026-12-21 蓝牙平台依赖后续：新增默认关闭的公共`BCM2835_AUX_GATE`，把
`AUX_ENABLES`三位做成共享控制器/独立租约。初始化保存完整原值；取得先
登记租约再核对，读失败可恢复；使能/停用/恢复只改拥有位，保留其他位及
未知高位。写后失败不再盲写整寄存器，只锁存故障租约；显式恢复先核对所有
非拥有位未变，再归还原门控位。9份反向控制、完整时钟回归、配置隔离及
ARM64普通镜像/强制8 API通过；这是蓝牙真实平台适配器的门控基础，尚无
真实AUX外设、稳定父时钟或硬件证据。

2026-12-21 蓝牙真实平台适配器后续：新增默认关闭的`RASPI4B_BT_PLATFORM`，把
BT bus平台回调接到共享AUX门控bit0、CPRMAN VPU观测和固件expgpio `BT_ON`。
取得前/后各核对调用者稳定父频，强制无线模块先关断并取得UART门控租约；
上电写后读回并等待120ms，再复核父频，关闭先断电再恢复/释放门控，结果
不确定时保留供重试。12份反向控制、配置隔离和ARM64真实库/普通镜像/强制
3 API通过。父频两次/多次观测仍不等于持续稳定保证；尚无boot参数/引脚
快照绑定、HCI固件下载、协议或真机。

2026-12-21 蓝牙端到端设备组合后续：新增默认关闭的`RASPI4B_BT_DEVICE`，
以进程内唯一owner串接真实provider与BT bus。板级初始化从当前运行时FDT
解析资源，要求全局CPRMAN已初始化，准备mailbox/固件GPIO，再在无租约/占用
时开放受限pinctrl写入，读取GPIO14/15和GPIO30..33准确原状态后进入真实
bus；identity AUX映射和ARM generic timer作为UART I/O。bus初始化完整清理
失败不发布，保留故障则发布供`recover_close`继续，普通close失败不清owner；
11份反向控制、配置隔离及ARM64真实库/普通镜像/强制6 API通过。尚无boot
调用该入口、HCI命令/固件/协议或真机，蓝牙及全硬件目标保持未完成。

2026-12-21 HCI H4协议后续：新增默认关闭的公共`HCI_H4`，实现参数≤255的
Command编码、仅Event指示符的严格逐字节解析和Command Complete/Status的
精确opcode/长度校验；非零协议状态保留供上层策略，错误响应不污染结果。
12份反向控制、配置隔离及ARM64真实库/普通镜像/强制5 API通过。尚无UART
命令/事件事务、ACL、异步事件策略、BCM固件下载或真机控制器。

2026-12-21 HCI有界事务后续：新增默认关闭的`HCI_TRANSPORT`，把Command
编码/写入和逐字节Event接收置于同一个1..1000000µs绝对期限；非零HCI状态
原样作为响应交给上层，其他完整事件须由显式回调处理。超时、I/O、畸形包、
未匹配事件或回调失败均锁存FAULT并禁止自动重试/重放，只有owner确认底层
排空后清除；返回参数仅在下一次事务前有效。10份反向控制、配置隔离及
ARM64真实库/普通镜像/强制4 API通过。尚未绑定真实蓝牙设备UART、加入ACL/
异步事件队列、下载BCM固件或取得控制器/真机证据。

2026-12-21 HCI控制器发现后续：新增默认关闭的`HCI_CONTROLLER`，仅实现
Reset、Read Local Version与Read BD_ADDR三个标准命令。要求同opcode
Command Complete、状态0及精确/规定字段长度，小端解析HCI/LMP版本、
Broadcom manufacturer、subversion和6字节BD_ADDR；失败不发布。9份反向
控制、配置隔离及ARM64真实库/普通镜像/强制3 API通过。尚未绑定设备UART、
读取commands/features/buffer、厂商固件/协议或真机控制器。

2026-12-21 蓝牙设备HCI绑定后续：新增默认关闭的`RASPI4B_BT_HCI`，只接受
已健康就绪的真实蓝牙设备，把UART写读与同一微秒时基接至transport，提供
Reset/Version/BD_ADDR及原始exchange。正常close先关闭设备再注销transport；
故障或设备状态不确定时拒绝普通close，recover_close先让设备停止/断电并
完整恢复，成功后清HCI解析器和FAULT，绝不重发命令。8份反向控制、配置
隔离及ARM64真实库/普通镜像/强制7 API通过。尚无boot命令流、厂商固件、
ACL/连接或真机验收。

2026-12-21 HCI只读能力后续：在HCI_CONTROLLER中增加Read Local Commands、
Read Local Features与Read Buffer Size，分别严格校验64/8/7字节返回；小端解析
ACL MTU、SCO MTU和ACL/SCO最大包数，位图原样发布，失败不改输出。
RASPI4B_BT_HCI同步包装三项能力。14份反向控制、完整蓝牙回归及ARM64真实
库/普通镜像/强制10 API通过。尚无能力位策略、LE命令、厂商固件/命令、ACL
或真实控制器，不能把查询通过算作蓝牙完成。

2026-12-21 BCM补丁下载核心后续：新增默认关闭的`HCI_BCM_PATCH`，接收
外部许可HCD minidriver blob，在写硬件前完整验证全部opcode/plen/参数及
1..4096数量；通过后先Download Minidriver、等待50ms，再逐条有界命令并要求
Complete/status0，最后250ms。中途或末尾畸形均拒绝，不自动重试/重放。
9份反向控制、配置隔离及ARM64真实库/普通镜像/强制2 API通过。尚无许可HCD
输入、型号/补丁策略、下载后Reset/版本复核或真机。

2026-12-21 BCM4345初始化序列后续：新增默认关闭`HCI_BCM_BRINGUP`，调用者
显式提供C0/C5许可patch。预先验证完整blob，Reset+100ms后要求Broadcom
manufacturer15及subversion`0x6119`/`0x6606`精确匹配patch型号，再下载、
再次Reset/100ms核对型号并读BD_ADDR；只有全链成功才发布。6份反向控制、
配置隔离及ARM64强制1 API通过。离线验证了`bluez-firmware1.2-7`的C0文件
57622字节/291命令及许可要求，但未嵌入、未安装或上板，仍需资源输入/启动
调用、实机下载与协议验收。

2026-12-21 BCM外部固件资源后续：新增prepare_bcm_hcd_resources.py，严格接受
BCM4345C0/C5文件名、完整记录结构与1..4096上限，核对BlueZ/Broadcom/Cypress
许可声明后生成HCD、许可、manifest和只读resources.c；失败不建输出。默认关闭
RASPI4B_BT_FIRMWARE_RESOURCE只嵌入显式CMake生成源，缺源拒绝。4个Python
单测及真实外部C0/许可生成通过，ARM64真实库/普通镜像/强制2 API通过。尚无
CLI文件选择、boot消费者、型号策略运行或真机下载。

2026-12-21 蓝牙固件RAM诊断入口后续：新增默认关闭`RASPI4B_BT_FIRMWARE_TEST`，
在已初始化固件/CPRMAN后以当前VPU观测作为显式父频契约，组合真实设备/HCI、
嵌入C0/C5 HCD和bring-up；成功后正常close，失败recover且不重放。build脚本
新增`--bt-firmware-test --bt-hcd FILE --bt-license FILE`，只接受真实硬件并
生成可审计资源。主机orchestration模型、完整蓝牙/配置隔离及实际CLI ARM64
镜像通过；输出PASS仅标visual=unverified，留有重试/保留失败标记。未加载
板卡，不能把构建成功当作真机固件下载完成。

2026-12-21 HCI ACL编解码后续：HCI_H4新增handle/PB/BC/长度编码与0..1021
字节ACL流解析，拒绝超长声明/未知指示符且完成后需begin；编码支持安全重叠
输入且失败不改输出。19份反向控制、完整蓝牙回归、ARM64真实库/普通镜像/
强制8 API通过。尚无ACL分片重组、连接/L2CAP或真实数据包。

2026-12-21 HCI收发多路复用后续：transport按指示符分流Event/ACL，新增
exchange_mux和poll；Command期间可回调ACL，旧接口仍拒绝。poll空闲超时不
锁FAULT，部分包/错误回调/未允许包型则隔离，成功回调后复位解析器。16份
反向控制、完整蓝牙回归及ARM64真实库/普通镜像/强制6 API通过。尚无持续
接收worker、ACL流控/重组、L2CAP、连接或真机数据。

2026-12-21 ACL分片重组后续：新增默认关闭HCI_ACL_REASSEMBLY，4个handle槽
最多2048字节完整L2CAP PDU，支持1字节起始、PB0/2/1/3、交错与同handle新
start替换；错序、零续片、超长声明/续片、溢出、槽满和无效PB只清受影响槽。
8份反向控制、配置隔离及ARM64真实库/普通镜像/强制2 API通过。尚无L2CAP
信令/CID路由、连接表、流控或真实包。

2026-12-21 L2CAP基础信令后续：新增默认关闭L2CAP_BASIC，把ACL重组校验
为基本帧，只解析CID1信令并顺序遍历Frame内命令；类型化解码Connection
Request/Response、Configure Request/Response、Disconnection的小端/固定最小
长度，错误不发布。9份反向控制、配置隔离及ARM64真实库/普通镜像/强制8
API通过。尚无编码/信道管理/选项协商/ERTM或LE credit流控/连接状态机。

2026-12-21 L2CAP信令编码后续：L2CAP_BASIC增加基本帧、通用信令及Connection
Request/Response、Configure Request/Response、Disconnection编码；16位长度/
容量/回绕/输出长度别名预检，重叠输入安全移动，失败不改输出。解码/编码往返
与17份反向控制、完整蓝牙回归及ARM64强制15 API通过。仍无通道状态机/选项
协商/流控/连接。

2026-12-21 HCI ACL完成包流控后续：新增默认关闭的`HCI_FLOW_CONTROL`，严格
解析Number Of Completed Packets事件并校验1..63条目、精确长度、12位handle
和小端完成数；8个handle槽按packet-based总包额度记账，预留同时检查全局
额度和单handle 16位累计，完成事件先在快照上验证后一次提交，未知handle、
重复超量或畸形条目均不留下部分更新，pending非零时禁止forget。14份反向
控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF与镜像/强制六API ELF
通过。尚无block-based流控、异步事件接线、发送调度、完成包关联或真机，
蓝牙及全部20类硬件目标继续未完成。

2026-12-21 HCI ACL发送调度后续：`HCI_TRANSPORT`新增单ACL包有界写入；
默认关闭的`HCI_ACL_TX`拥有4个handle常驻PDU槽，按MTU 1..1021轮转分片，
发送前从`HCI_FLOW_CONTROL`预留1包额度，使用PB3/PB2/PB1完成分片。完成事件
同时核验调度槽和额度后原子提交，只有全部字节写出且全部分片确认才退役槽；
`receive`把0x13直接归还额度，其他Event/ACL仍由显式回调处理。空闲超时
健康，部分超时/协议/回调/写失败锁存FAULT且不重放。17份反向控制、完整
蓝牙回归、配置隔离及ARM64真实库/普通ELF/镜像/强制七API ELF通过；尚无
持续worker、每handle多PDU队列、故障重建、L2CAP通道队列、boot绑定或真机，
蓝牙及全部20类硬件目标继续未完成。

2026-12-21 蓝牙设备ACL生命周期后续：`RASPI4B_BT_HCI`现依赖并可选绑定
`HCI_ACL_TX`，用Read Buffer Size中的MTU/包数初始化；新增队列、单包发送和
接收包装统一复核设备健康。普通close在任何PDU尚未完成确认时返回EBUSY且
不关闭设备，空健康时按设备→ACL调度器→transport顺序释放；新增owner显式
`hci_acl_tx_reset`在停机排空后丢弃在途PDU并重建额度，`recover`只接受已锁存
FAULT。`recover_close`仅在设备完整恢复后重置调度器、清transport并解绑，
失败保留原状态且不重放。10份反向控制、完整蓝牙回归、配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制六API ELF通过。尚无boot常驻worker、L2CAP通道或
真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 HCI控制器配置命令后续：`HCI_CONTROLLER`新增Set Event Mask、
LE Set Event Mask、Write Scan Enable、Write LE Host Support、LE Set Scan
Parameters与LE Set Scan Enable，严格校验opcode、参数长度、掩码/标志、小端
interval/window范围与关系、type/address/filter，并要求零状态、同opcode
Command Complete及空返回参数。`RASPI4B_BT_HCI`六包装统一检查真实设备健康。
14份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十二API ELF
通过。尚无默认掩码策略、能力组合初始化、真实扫描、连接、配对或真机，蓝牙
及全部20类硬件目标继续未完成。

2026-12-21 HCI事件解码后续：新增默认关闭的`HCI_EVENTS`，严格解码经典
Connection/Disconnection/Hardware Error与LE Connection Complete/Advertising
Report，校验精确长度、12位handle、link/role/address、0..31字节广播数据、
1..25条报告和尾部边界，非零status仍作为协议数据。容量不足和任何畸形都不
发布部分输出。16份反向控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF/
镜像/强制五API ELF通过。尚无事件队列、连接状态机、报告筛选或真机扫描，蓝牙
及全部20类硬件目标继续未完成。

2026-12-21 HCI控制器组合初始化后续：新增调用者显式策略的
`hci_controller_initialize`，顺序执行Reset与五项能力发现，要求真实ACL
MTU 1..1021/包数非零并核对LE/BR-EDR能力后，再发送Event Mask、可选LE Event
Mask和LE Host Support；不匹配在任何配置写入前拒绝，仅全序列成功才发布
结果，不重试。14份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/
强制两API ELF通过。尚无默认策略、配置持久化、boot调用或真机，蓝牙及全部
20类硬件目标继续未完成。

2026-12-21 LE扫描会话后续：新增默认关闭的`HCI_LE_SCANNER`，要求显式LE
事件掩码含Advertising Report位，组合控制器初始化后由start按序写扫描参数和
enable，全部成功才进入扫描；receive只在扫描态解码并整组交付最多25条类型化
报告，其他Event走显式回调，空闲超时健康，协议/回调/IO故障锁存；stop失败
保留扫描态且已停止时幂等。11份反向控制、完整蓝牙回归、配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制五API ELF通过。尚无worker、连接发起、报告缓存/
筛选、boot调用或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 LE连接发起后续：HCI_CONTROLLER新增LE Create Connection/Cancel，
严格校验扫描/连接窗口、interval/latency/supervision关系、CE顺序、地址与25
字节小端请求；Create只接受Command Status零状态，Cancel要求零状态Complete。
默认关闭的`HCI_LE_INITIATOR`一次跟踪一个尝试，取消失败保留pending，terminal
Connection Complete统一收敛并保留错误/取消status。23份反向控制、完整蓝牙
回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过。尚无
worker、通用多连接管理、GATT/配对、boot调用或真机，蓝牙及全部20类硬件目标
继续未完成。

2026-12-21 LE连接跟踪与断连后续：HCI_CONTROLLER新增Disconnect `0x0406`，
要求handle/非零reason与Command Status零状态。默认关闭的`HCI_LE_CONNECTIONS`
维护4个成功LE连接槽，本地disconnect仅在命令成功后标disconnecting；Disconn
Complete status0释放、非零保留连接并清标记，未追踪/其他事件交显式回调；
超时健康、畸形/回调/IO错误锁存，卸载优先报告FAULT并拒绝活动槽。16份反向
控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF
通过。尚无worker、L2CAP/GATT清理、配对/boot调用或真机，蓝牙及全部20类硬件
目标继续未完成。

2026-12-21 ATT基础PDU后续：新增默认关闭的`ATT_BASIC`，对LE固定CID4实现
Error、MTU Exchange、Read/Read Blob、Write Request/Command/Response、
Notification/Indication与Confirmation编解码；校验1..517字节、最小MTU23、
精确/最小长度、容量/别名/重叠及失败输出不变。16份反向控制、完整蓝牙回归、
配置隔离及真实BSP ARM64库/普通ELF/镜像/强制十七API ELF通过。尚无GATT发现/
handle数据库/事务队列/配对或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 ATT发现编解码后续：`ATT_BASIC`增加Find Information、Find By Type
Value与Read By Type请求/响应，校验handle范围、UUID16/128、格式1/2的4/18
字节记录及handle对/read-by-type表整除，支持前缀负载安全编码与最大517字节
边界。累计27份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制
二十八API ELF通过。尚无GATT属性数据库/发现事务/配对或真机，蓝牙及全部20类
硬件目标继续未完成。

2026-12-21 GATT MTU端到端事务后续：新增`hci_acl_tx_sent`查询与默认关闭
`GATT_CLIENT`，把ATT Exchange MTU编成L2CAP CID4经ACL额度调度器分片发送，
receive经真实transport/重组/L2CAP/ATT只接受匹配Response或Error Response，
成功取local/peer最小MTU；额度暂停/补额、完成包、意外帧/错误CID/低MTU/畸形
续片及回调错误均建模。15份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64
库/普通ELF/镜像/强制五API ELF通过。尚无worker、多事务/服务发现/订阅/配对或
真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 GATT主服务发现后续：`GATT_CLIENT`增加Read By Type 0x2800发现，
经CID4/ACL事务发布最多8个UUID16/UUID128服务声明，校验范围与严格递增并推导
end handle；Error Response合法收敛，非法长度/越界/乱序/超容量进入FAULT且
不发布部分结果。GATT累计23份反向控制、完整蓝牙回归及真实BSP ARM64库/普通
ELF/镜像/强制六API ELF通过。尚无特征/描述符发现、属性库、订阅/worker/配对
或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 GATT特征声明发现后续：`GATT_CLIENT`增加Read By Type 0x2803，经
同一CID4/ACL端到端事务发布1..16个UUID16/UUID128特征，解析properties和value
handle，校验范围、严格递增、value=declaration+1与end界限；Error Response
收敛，非法长度/value/范围/顺序/容量/opcode进入FAULT且不发布部分表。GATT
累计32份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制七API
ELF通过。尚无描述符发现/属性读写/订阅/worker/配对或真机，蓝牙及全部20类
硬件目标继续未完成。

2026-12-21 GATT描述符发现后续：`GATT_CLIENT`增加Find Information发现，经
同一CID4/ACL事务发布1..16个Format 1 UUID16/Format 2 UUID128描述符，校验
handle范围与严格递增；Error Response收敛，错误格式/越界/乱序/容量/opcode
进入FAULT且不发布部分数组。GATT累计39份反向控制、完整蓝牙回归及真实BSP
ARM64库/普通ELF/镜像/强制八API ELF通过。尚无属性读写/订阅/worker/配对或
真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 GATT属性读取后续：修正有效ATT MTU为初始23、只在成功Exchange后
提升且事务间保持；`GATT_CLIENT`新增Read Request/Response端到端事务，响应同时
受516字节缓冲与`mtu-1`约束，成功后原子发布value和handle，匹配Error Response
收敛，错误opcode/过大/回调/IO进入FAULT。模型验证默认23、协商48后47字节读、
默认小值及拒绝边界。GATT累计47份反向控制、完整蓝牙回归及真实BSP ARM64库/
普通ELF/镜像/强制九API ELF通过。尚无写入/长读/订阅/worker/配对或真机，蓝牙
及全部20类硬件目标继续未完成。

2026-12-21 GATT属性写入后续：ATT新增Write Response/Confirmation精确空参数
解码；`GATT_CLIENT`新增Write Request事务，value受516与当前MTU-3限制，请求
复制进CID4/ACL队列，仅空Write Response原子发布WRITE_COMPLETE/handle/length，
Error Response保留码但不发布字段，错误/畸形/超长进入FAULT。GATT累计54份、
ATT累计29份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十API
GATT与三十API ATT ELF通过。尚无长写/Read Blob/订阅/worker/配对或真机，蓝牙
及全部20类硬件目标继续未完成。

2026-12-21 GATT Read Blob单事务后续：`GATT_CLIENT`新增read_blob(handle,
offset)，经CID4/ACL发送Read Blob Request，仅接受Read Blob Response或匹配Error，
响应继续受516与mtu-1约束并原子发布handle/offset/value。GATT累计58份反向
控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十一API ELF通过。
尚无自动长读循环/长写/订阅/worker/配对或真机，蓝牙及全部20类硬件目标继续
未完成。

2026-12-21 GATT通知与指示确认后续：`GATT_CLIENT`新增单槽通知缓冲，可在
IDLE或请求SENDING/WAITING期间消费Notification/Indication且不破坏事务；重复
通知未清槽时返回EBUSY并隔离。clear纯释放，confirm仅在IDLE对指示排队CID4
Confirmation，队列成功才清槽，pump写出后发布CONFIRMATION_SENT。GATT累计65份
反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十三API ELF通过。
尚无自动订阅策略/持久队列/worker/配对或真机，蓝牙及全部20类硬件目标继续
未完成。

2026-12-21 GATT CCCD订阅后续：`GATT_CLIENT`新增subscribe将mask1/2/3/0写入
CCCD 0x2902，等待期间不改变已发布订阅，仅空Write Response才原子发布
handle/mask/active，Error Response保留旧订阅。模型验证位编码、关闭、成功发布
与失败保留。GATT累计69份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/
镜像/强制十四API ELF通过。尚无CCCD自动发现/订阅持久化/通知队列/worker/配对
或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 GATT显式长读后续：`GATT_CLIENT`新增两阶段read_long_start/
read_long_continue，把首段Read Response满块转成按累计offset的Read Blob续读，
短/零块或516上限才原子发布完整长值，不在回调里嵌套发包。模型验证默认MTU
22+3字节读取、短首块与状态边界。GATT累计76份反向控制、完整蓝牙回归及真实
BSP ARM64库/普通ELF/镜像/强制十六API ELF通过。尚无自动worker/并发多长读/
长写/配对或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 ATT可靠写原语后续：ATT层新增Prepare Write Request/Response与
Execute Write Request/Response，覆盖小端handle/offset、0..512分段值、517总长、
重叠/容量/短头与Execute flags 0/1及空响应。ATT累计36份反向控制、完整蓝牙
回归及真实BSP ARM64库/普通ELF/镜像/强制三十六API ATT与强制十六API GATT ELF
通过。尚无GATT长写调度/提交策略、worker/配对或真机，蓝牙及全部20类硬件
目标继续未完成。

2026-12-21 GATT可靠长写后续：`GATT_CLIENT`新增write_long_start/
write_long_continue/write_long_cancel，按当前MTU-5发送Prepare Write并逐段校验
handle、offset、长度和完整字节回显；全部确认后由调用者显式发Execute Write
flags1，取消发flags0，只有严格空响应才发布COMPLETE/CANCELLED。活跃期间所有
常规GATT事务BUSY且状态不变；短/长/字节/handle/offset/opcode错回显、畸形
Execute Response及Error Response均不误报提交，故障清active。105份反向控制
（新增29份）、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十九API GATT
ELF通过。尚无持续worker、配对/加密、LE流控/ERTM、完整GATT数据库或真机，
蓝牙及全部20类硬件目标继续未完成。

2026-12-21 GATT队列Worker后续：新增默认关闭`GATT_WORKER`，以8深队列封装MTU、
发现、读写、订阅、长读与可靠长写10类操作；每次step最多写一个ACL分片或接收
一个包，长事务自动按结果继续、不嵌套回调、不重放。完成回调前不启动下一项，
回调内可继续入队但重入step返回EBUSY；普通通知释放槽位，Indication经CID4自动
确认并保留分片在途状态，其他HCI Event显式透传。45份反向控制、完整蓝牙回归
及真实BSP ARM64库/普通ELF/镜像/强制三十二API ELF通过。尚无OS线程、扫描/连接
与GATT联合调度、配对/加密、LE流控/ERTM、完整属性库或真机，蓝牙及全部20类
硬件目标继续未完成。

2026-12-21 LE GATT会话后续：新增默认关闭`HCI_LE_GATT_SESSION`，前置校验扫描、
连接、地址和ATT MTU后按精确地址匹配报告，停止扫描、发起连接并在成功后用真实
控制器ACL MTU/额度建立ACL、GATT客户端和Worker。连接态组合GATT Worker与连接
跟踪器纯事件入口；空闲断连完整卸载回IDLE，活动GATT事务中断连进入FAULT且不
误清理。新增GATT客户端安全卸载。30份反向控制、完整蓝牙回归及真实BSP ARM64
库/普通ELF/镜像/强制四十九API ELF通过。尚无OS线程、配对/加密、LE Credit/ERTM、
多连接调度、完整属性库或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 SMP密码工具箱后续：新增默认关闭`HCI_SMP_CRYPTO`，实现AES-128、
RFC 4493 AES-CMAC及Core `f4/f5/f6/g2/h6/h7/h8`，严格处理SMP little-endian
数值与wire-order地址，提供别名安全、原子失败与key schedule清零。38份反向控制、
官方NIST/RFC/Bluetooth向量、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制
十API ELF通过。尚无P-256 ECDH/密钥生成、LE Rand、SMP PDU与配对状态机、密钥
分发/持久化或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 SMP P-256 ECDH后续：新增默认关闭`HCI_SMP_ECC`，实现NIST P-256密钥
生成、公钥推导/验证与ECDH，采用块范围校验、显式密码学安全RNG回调、失败原子
输出、重入拒绝、内部绑定清理和临时秘密擦除；关闭POSIX默认RNG，修正d=1边界
并按Core允许基点G。25份反向控制、NIST/RFC6979向量、完整蓝牙回归及真实BSP
ARM64库/普通ELF/镜像/强制十四API ELF通过。尚无LE Rand绑定、SMP PDU/状态机、
Confirm/DHKeyCheck、密钥分发/存储或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 SMP固定信道PDU后续：新增默认关闭`HCI_SMP_BASIC`，实现CID6上13种
命令解析/编码、1..65边界、opcode/精确长度、字段与保留位校验、wire字节序、
别名和失败原子性；ASan发现并修复Identity Address 7/8字节长度错误。36份反向
控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制二十七API ELF通过。
尚无事务状态机、L2CAP CID6绑定、控制器密码命令、密钥分发/存储或真机，蓝牙及
全部20类硬件目标继续未完成。

2026-12-21 HCI LE安全命令与事件后续：`HCI_CONTROLLER`新增LE Encrypt、Rand、LTK
Request Reply/Negative、Start Encryption、Generate DHKey；同步命令严格校验
Complete/长度/状态/handle回显，异步命令要求零状态Command Status。`HCI_EVENTS`
新增Encryption Change、LTK Request与Generate DHKey Complete解码。29份反向控制、
完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过。尚无SMP状态
协调器、LE Rand策略、密钥持久化/请求回调、加密建立后继处理或真机，蓝牙及全部
20类硬件目标继续未完成。

2026-12-21 SMP Initiator状态机后续：新增默认关闭`HCI_SMP_INITIATOR`，用submit/
step动作模型实现LE Secure Connections Just Works与Numeric Comparison，完成P-256
公钥、Confirm/Random、f5 LTK/MacKey、g2 passkey、f6双向DHKey Check并给出Start
Encryption动作；显式拒绝Passkey/OOB/密钥分发，成功/失败擦除临时秘密。32份反向
控制、真实对端LTK一致性、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制六API
ELF通过。尚无CID6传输适配、LE Rand/Start Encryption接线、密钥持久化或真机，
蓝牙及全部20类硬件目标继续未完成。

2026-12-21 SMP Client传输闭环后续：新增默认关闭`HCI_SMP_CLIENT`，独占ACL handle
以CID6发送/重组SMP，使用HCI LE Rand提供密钥和nonce熵，在poll外推进Initiator
动作，发送本地Pairing Failed，槽退役后发Start Encryption并等待matching
Encryption Change。27份反向控制、完整真实链路、完整蓝牙回归及真实BSP ARM64
库/普通ELF/镜像/强制五API ELF通过。尚无长期GATT共享协调、Passkey/OOB、密钥
分发/持久化、Responder、并发连接或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 安全GATT会话协调后续：新增默认关闭`HCI_LE_SECURE_GATT_SESSION`，
连接后先启动SMP Client，经HCI Rand/CID6/Start Encryption/Encryption Change完成
Just Works或Numeric Comparison，只有PAIRED后才开放GATT；Pairing Failed、断连、
加密/GATT故障均隔离，GATT断连完整卸载回可复用IDLE。18份反向控制、完整回归及
真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过。尚无Passkey/OOB、密钥持久化、
Responder、多连接或真机，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 SMP绑定密钥分发后续：`HCI_SMP_INITIATOR`可按配置请求responder的
Identity/Signing密钥，并只接受本地请求子集的Pairing Response，拒绝Encryption/
Link Key与未请求位。`HCI_SMP_CLIENT`在加密成功后按Identity Information→Identity
Address Information→Signing Information接收所需密钥，支持identity-only、
signing-only或两者，`received_key_mask`只报告已完成的SMP协议位；错序、畸形、
未请求PDU或远端Pairing Failed都擦除部分IRK/身份地址/CSRK并按协议失败收敛。
`HCI_LE_SECURE_GATT_SESSION`在全部分发完成前不返回PAIRED，成功后仅在RAM保留
LTK、IRK、CSRK、身份地址、配对方法、密钥长度和密钥位，新一次成功start或
uninitialize清零，不实现磁盘持久化。Initiator 33份、Client 38份、安全GATT 29份
反向控制、完整蓝牙回归与配置隔离通过；真实BSP ARM64库/普通ELF/镜像/强制五API
ELF通过，普通镜像无安全会话入口。尚无Passkey/OOB、持久化安全数据库与重连、
Encryption/Link Key或本地分发、Responder、多连接、boot常驻或真机配对，蓝牙及
全部20类硬件目标继续未完成。

2026-12-21 LE绑定记录存储后续：新增默认关闭`HCI_LE_BOND_STORE`，4槽RAM保存peer
连接地址、身份地址、方法、密钥长度、Identity/Signing位、LTK/IRK/CSRK；校验
方法/键长/分布及缺省密钥全零一致性，put按peer类型和地址原位更新，满槽不改旧
记录，find/remove原子，clear/uninitialize擦除密钥。serialize/restore定义284字节
版本化镜像、规范空槽/保留字节和CRC-32，恢复先完整校验再替换，损坏不改旧状态。
48份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制八API
ELF通过；模块不包含平台后端、可信密钥封装、自动配对落盘或旧LTK重连，蓝牙及
全部20类硬件目标继续未完成。

2026-12-21 绑定重连与安全GATT集成后续：新增默认关闭`HCI_LE_RECONNECT_CLIENT`，
按peer查RAM绑定并以LTK/零Random/零EDIV发Start Encryption，等待匹配Encryption
Change；匹配LTK Request在轮询外回复LTK或发Negative Reply，断连/错误擦除副本。
`HCI_LE_SECURE_GATT_SESSION`增加可选bond_store：配对成功后保存绑定，后续连接优先
重加密并返回REENCRYPTED、不启动SMP/RNG；缺失或因MITM策略不合格的绑定回退配对，
无store保持原流程。存储失败会在开放GATT前隔离，GATT断连仍回可复用IDLE。
Reconnect 36份、安全GATT累计50份反向控制、完整蓝牙回归与配置隔离通过；真实BSP
ARM64库/普通ELF/镜像/强制九API ELF通过。记录仍只在调用者提供的RAM，尚无线程/
平台持久化加载、Passkey/OOB、Responder、Legacy LTK、多连接并发或真机验收，蓝牙
及全部20类硬件目标继续未完成。

2026-12-21 LE SC Passkey Entry后续：`HCI_SMP_INITIATOR`增加local display/entry
方向选择与20轮Confirm/Random，`f4`使用`0x80|passkey_bit`，第20轮末轮Random派生
f5 MacKey/LTK，f6 R使用4字节小端passkey。display端无偏生成0..999999；entry端由
`passkey_available/passkey`显式提供，缺失或非法方法返回Pairing Failed。要求MITM
但任一方No I/O不再降级Just Works。Client/安全会话传播passkey配置，Bond Store保存
四类方法，Reconnect把Passkey视为MITM合格绑定。Initiator 51份、Client 39份、
安全GATT 56份、Bond Store 48份、Reconnect 38份反向控制、完整回归与配置隔离通过；
真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过。仍无OOB、平台持久化后端/自动
加载、Responder、Legacy LTK、多连接并发或真机配对/重连，蓝牙及全部20类硬件目标
继续未完成。

2026-12-21 板级蓝牙运行时组合后续：新增默认关闭`RASPI4B_BT_RUNTIME`，显式组合
真实BCM4345许可HCD bring-up、BSP设备/HCI ACL、runtime自有RAM Bond Store、安全
配对/Passkey、绑定重连与GATT会话。initialize只在显式调用时上电并初始化；start/
step/numeric_confirm推进有界阶段；close只从READY/IDLE卸载会话、关闭HCI并擦除RAM；
FAILED只能经BSP恢复设备/电源/UART/pins且成功后才清除会话/密钥，恢复失败继续
保留并不重放HCI。33份反向控制、完整蓝牙回归和配置隔离通过；真实BSP ARM64库/
普通ELF/镜像/强制六API ELF通过。首次证据漏开HCD资源/Bring-up/Patch依赖的配置
失败已保留归档，补齐后1074个普通文件的最终构建通过并逐项校验清理。仍无
OS worker线程、boot/CLI入口、默认扫描目标/策略、持久化或真机BCM4345验收，蓝牙
及全部20类硬件目标继续未完成。

2026-12-21 蓝牙协作worker后续：Runtime新增显式abort取消READY/ACTIVE，先BSP恢复
设备/电源/UART/pins并清在途ACL，成功后才擦除会话/密钥。新增默认关闭
`RASPI4B_BT_WORKER`，用单work item协作调度初始化/重新start/每步runtime step/
Numeric决定；pending stop同步取消，running回调stop转STOPPING由当前step收尾，
FAILED只接受显式recover_close。Runtime 37份、Worker 34份反向控制、完整回归和
配置隔离通过；真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过。Worker尚无GATT
命令注入队列、CLI/boot入口、默认目标/策略、平台持久化或真机验收，蓝牙及全部
20类硬件目标继续未完成。

2026-12-21 Worker GATT命令队列后续：Worker增加8槽有界队列，控制任务只在临界区
复制10类GATT操作与disconnect；worker以独立64位order保持跨槽和job回绕后的FIFO，
每轮最多提交一条到底层GATT Worker。sequence仅在工作任务绑定，完成回调原子保存
status/result/error/client并调用观察回调，调用者按job领取释放；discard只接受
QUEUED。底层拒绝形成完成错误，停止、断连、失败与回到IDLE会将未完成命令收敛为
-ECONNRESET或实际错误，未领取的DONE槽阻止卸载。Worker 73份反向控制、完整回归、
配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十API ELF通过。仍无CLI/boot入口、
默认目标/策略、平台持久化或真机验收，蓝牙及全部20类硬件目标继续未完成。

2026-12-21 蓝牙显式命令入口后续：新增默认关闭`RASPI4B_BT_CLI`，依赖worker并在
Pi 4B shell注册`bt`。`open`要求完整peer/local地址、地址类型、IO、AuthReq、
Identity/Signing分布、可选passkey及超时，只在入口校验后创建worker，不触硬件；
AuthReq在open阶段即与安全会话一致拒绝缺LE SC、非法bonding、Keypress/CT2/保留位
和MITM+NoInputOutput。`start`才上电；stop/recover/uninit/status/numeric及全部
GATT队列命令、completion/discard可由shell显式调用。Worker公开状态只在Passkey
display方向显示生成码，entry不暴露调用者输入。Shell 56份、Worker 74份反向控制、
完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十API ELF通过，
普通镜像含命令表和worker调用链。证据归档校验后清理，未访问板卡，
`hardware_verified=false`。下一步仍须优先补平台持久化安全后端与可信密钥封装/
自动加载、OOB、Responder/peripheral、Legacy LTK、多连接/ACL并发调度，并在恢复
方案明确后完成真实BCM4345固件、配对、GATT、重连和失败恢复验收；蓝牙与全部
20类硬件目标均未完成。

2026-12-21 LE传统广播后续：`HCI_CONTROLLER`新增Set Advertising Parameters/Data、
Set Scan Response Data和Set Advertising Enable，校验interval、legacy类型、
own/peer地址、非零37/38/39通道子集、filter policy和0..31字节payload。新增默认
关闭`HCI_LE_ADVERTISER`，要求Connection Complete事件掩码，按参数→数据→扫描响应→
enable写四命令且全成功才发布状态；失败不重放。receive只在广播态消费合法LE
Connection Complete，成功要求peripheral角色，任何合法完成事件在回调前清广播
标记；其他事件显式转交，超时保持广播，协议/回调/传输失败锁存FAULT。stop失败
保留状态，uninitialize拒绝广播中或故障对象。控制器与状态机51份反向控制、完整
蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过，普通镜像
无广告入口。下一步在同一控制器上组合广播、peripheral连接与SMP Responder，再接
本地GATT服务端/绑定和真实硬件验收；外设角色、Responder及全部20类硬件目标仍未
完成，`hardware_verified=false`。

2026-12-21 Responder前置互操作修正：核对Core后确认Initiator必须在公钥处理完成后
先发送本端Pairing Confirm，收到对端Confirm再发送Random；原Just Works/Numeric
路径等待对端先发，无法与标准Responder互通。现三种方法统一主动发Confirm，
Passkey后续20轮保持新Random/Confirm。Initiator 54份、Client 39份、安全GATT 56份
反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF
通过，证据归档校验后清理，`hardware_verified=false`。下一步在同一标准顺序上实现
SMP Responder，再接peripheral连接/GATT服务端；全部20类硬件目标仍未完成。

2026-12-21 SMP Responder后续：新增默认关闭`HCI_SMP_RESPONDER`，按标准顺序
完成Pairing Request/Response、公钥、Confirm/Random、DHKey Check，支持Just Works、
Numeric和Passkey display/entry，Numeric在本端随机数发出后显式提示。响应仅请求
对端提供的Identity/Signing密钥交集，不声明本地分发；失败、篡改、Pairing Failed
和卸载擦除临时秘密/LTK。真实Initiator/Responder双端模型核对相同LTK、Passkey每轮
新Random及DHKey Check；59份反向控制、完整回归、配置隔离及ARM64库/普通ELF/
镜像/强制六API ELF通过，`hardware_verified=false`。下一步把Responder接到CID6
ACL收发和peripheral连接会话，再做本地密钥分发/GATT服务端与真机验收；外设角色
与全部20类硬件目标仍未完成。

2026-12-21 Responder CID6/ACL后续：新增默认关闭`HCI_SMP_RESPONDER_CLIENT`，
用HCI LE Rand驱动Responder密钥生成，经真实ACL分片/CID6重组推进配对，最终
DHKey Check完整写出后等待发起方加密；支持HCI完成包前的ACL输入暂存、Encryption
Change后的直接加密或Identity/地址/CSRK分发接收、部分密钥失败擦除和传输故障。
真实Initiator双端Just Works/Numeric及分发模型、41份反向控制、完整回归、配置
隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，普通镜像无客户端入口，
`hardware_verified=false`。下一步组合广告→外设连接→Responder Client形成持续
peripheral会话，再接本地密钥分发/GATT服务端；外设角色及全部20类硬件目标未完成。

2026-12-21 LE peripheral会话组合后续：新增默认关闭`HCI_LE_PERIPHERAL_SESSION`，
将传统广播、peripheral连接、连接跟踪、控制器缓冲区ACL调度和Responder Client
组合为显式ADVERTISING→PAIRING→ENCRYPTED生命周期。连接完成按真实MTU/包数建TX，
HCI Rand驱动配对；加密连接可请求Disconnect，终态事件清秘密、释放空调度器并允许
重新广播。真实Initiator全链、连接失败、配置/停止/清理门禁及27份反向控制、完整
回归、配置隔离和ARM64普通ELF/镜像/强制七API ELF通过，普通镜像无入口，
`hardware_verified=false`。ENCRYPTED仅处理控制器事件，GATT服务端、本地密钥分发/
重连/持久化及真机验收仍缺；下一步补外设GATT/ATT服务端与本地密钥分发。

2026-12-21 外设GATT数据路径后续：ATT_BASIC补Find Information Request及Read By
Group Type请求/响应与错误码。新增默认关闭GATT_SERVER，以最多24项调用者属性表
处理MTU、服务/特征/描述符发现、Read/Blob、Write/Command、CCCD、Notification/
Indication确认和错误响应，支持输入槽背压与FAULT隔离。HCI_LE_PERIPHERAL_SESSION
可在PAIRED后挂载服务端，在加密连接上真实完成CID4读与通知，断开先清服务端。
ATT 46份、GATT服务端43份、外设会话28份反向控制、完整回归、配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制二十一API ELF通过，首次漏开GATT_SERVER的证据构建
已归档，`hardware_verified=false`。下一步补可靠服务端长写与安全分级权限、本地
密钥分发/绑定持久化，再做真机GATT验收；全部20类硬件目标仍未完成。

2026-12-21 GATT服务端可靠长写后续：GATT_SERVER限制同一目标1..8个顺序Prepare
分片，首片offset0并逐片回显，校验权限/容量/offset/目标一致性，Execute flags1在
最终CCCD/权限复核后原子提交，flags0取消，无可执行事务返回Invalid PDU，成功/
取消/错误/卸载均清除暂存秘密/值。两段提交、取消、间隙、不同handle、空分片、
无活动执行和缓冲清零均建模；服务端反向控制51份、ATT46份、外设会话28份，完整
回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十一API ELF通过，
`hardware_verified=false`。下一步补安全分级权限、本地密钥分发/平台持久化与真机
GATT验收；全部20类硬件目标仍未完成。

2026-12-22 SMP本地密钥分发后续：SMP Initiator/Responder与Central/Peripheral
Client新增本端Identity/Signing分发配置和IRK/CSRK指针校验，只协商Identity/
Signing位。Pairing Request/Response按双方声明取交集；外设Responder在加密后先按
Identity Information→Identity Address→Signing Information发送本端密钥，再接收
Central密钥；Central先校验Responder密钥，再发送本端协商密钥。每个分片等待ACL
完成额度，最后一片完成才报告加密完成，失败、错序或远端终止清除本地与对端分发
状态。安全GATT会话与外设会话透传配置并拒绝缺密钥或非法地址类型。Initiator 58份、
Responder 62份、Central Client 44份、Responder Client 48份、安全GATT 56份、
外设会话28份反向控制、完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/
镜像/强制三十一API ELF通过，`hardware_verified=false`。下一步优先补平台安全持久化
后端/可信密钥封装/自动加载与密钥生成入口，再补Encryption/Link Key分发、OOB、
Responder重连与多连接调度；全部20类硬件目标仍未完成。

2026-12-22 安全绑定日志后续：新增默认关闭`HCI_LE_BOND_JOURNAL`，依赖RAM绑定
存储与SMP密码箱，以上下文注入的双512字节槽读写、96位RNG和16字节平台根封装密钥
实现持久化协议。初始化派生独立AES-CTR加密与AES-CMAC认证密钥且不保留根密钥；
每槽包含版本/算法/代次/nonce/284字节绑定镜像/零填充/CMAC，认证成功后才解密和
恢复内部规范镜像。load选择最新有效代次并支持较新槽部分写损坏回退；保存写非活动
槽下一64位代次且只在持久写成功后提交内存元数据。clear连续提交两个认证空代以覆盖
旧槽密文，第一步成功即保持逻辑空状态并清RAM。36份反向控制、完整蓝牙回归、Pi 4B
配置隔离及开启模块的真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，普通镜像
无日志入口，`hardware_verified=false`。下一步把日志接到实际持久块或VFS适配器和
平台密钥托管，再接入运行时上电加载与绑定更新；尚未声称物理防回滚或真机验收。

2026-12-22 VFS绑定适配后续：新增默认关闭`HCI_LE_BOND_VFS`，将日志固定绑定到调用者
提供的既有绝对VFS目录下两个文件，初始化拒绝相对/尾斜线/空段/点段/越界路径且不
挂载、不建目录、不打开文件。读取用`O_NOFOLLOW`，短文件补零交给日志MAC拒绝并
回退，超长文件清空输出作为损坏槽；写入用`O_CREAT|O_TRUNC|O_NOFOLLOW`分段写满
512字节，只有`file_fsync`及close均成功才报告持久成功，故障传播首个错误。23份
反向控制、完整蓝牙回归、Pi 4B配置隔离及开启适配层的真实BSP ARM64库/普通ELF/
镜像/强制八API组合ELF通过，普通镜像无日志/VFS入口，`hardware_verified=false`。
下一步选择板级持久目录并接入安全根密钥下发、平台RNG和运行时加载/保存；尚需真实
FAT断电/介质故障与板卡验收。

2026-12-22 GATT链路安全后续：GATT服务端属性新增独立NONE/ENCRYPTED/AUTHENTICATED
安全级、可选7..16字节密钥下限及上下文set/get API；读、Blob、写、命令、Prepare/
Execute在权限后返回Encryption/Authentication/KeySize不足，命令无响应且拒绝，Execute
重新核对并保证失败不提交。set_security拒绝活动输出、延迟输入、未确认指示或Prepare
修改。外设会话挂载服务时从真实配对方法/密钥长度自动发布Just Works加密或Numeric/
Passkey认证状态，未知方法/长度清除服务端。新增20份GATT+6份外设会话反向控制，累计
71/34份、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制七API组合ELF通过，
`hardware_verified=false`。下一步补应用级授权/多连接策略与真实GATT安全验收，并继续
板级持久目录、根密钥/平台RNG和worker/CLI配置。

2026-12-22 GATT应用授权后续：GATT服务端新增可选应用授权回调，接收opcode、handle、
链路安全级和密钥长度，0允许、负值返回Insufficient Authorization、正值锁存FAULT。
Read/Blob/Write/Command/Prepare/Execute在协议/安全校验后调用，失败保持值/事务语义；
回调仅静默时可改，并拒绝重入写API。ACL输入改为先暂存，由receive在transport轮询
返回后解析，确保回调不在传输读栈内。新增15份控制使GATT累计86份反向控制，完整
蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制八API组合ELF通过，`hardware_verified=false`。
下一步补内置授权策略/用户同意、多连接隔离、签名写及真机GATT安全验收。

2026-12-22 持续热监控后续：新增默认关闭`BCM2711_THERMAL_MONITOR`，在调用者单调
时间上按周期单次采样已验证AVS传感器，支持警告/严重级独立迟滞、连续故障上限、
FAULT锁存、瞬时健康清零、显式recover立即重采样及uint64时钟回绕；初始化、WAIT和
FAULT不访问传感器，失败不发布温升/级别。31份反向控制、完整thermal回归以及真实
BSP ARM64库/普通ELF/镜像/强制五API ELF通过，普通镜像无监控入口，
`hardware_verified=false`。下一步接入板级定时worker与告警/降频或冷却执行器，并做
真实Pi 4B长期温升与故障恢复验收；全部20类硬件目标仍未完成。

2026-12-22 板级热监控worker后续：新增默认关闭`RASPI4B_THERMAL_WORKER`，组合已验证
AVS传感器快照、监控状态机和独立work queue。start调度首采样并按tick周期重排，
callback在poll后报告动作且跳过WAIT；回调内stop在当前轮收尾，外部stop同步取消
待执行work。取消/重排/free失败保留FAILED，监控FAULT需显式recover。27份反向控制、
完整thermal回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，
`hardware_verified=false`。下一步接告警/日志与CPU降频或冷却执行器，并做真实Pi 4B
持续温升和恢复验收；全部20类硬件目标仍未完成。

2026-12-22 运行时绑定持久化后续：`RASPI4B_BT_RUNTIME`启用`HCI_LE_BOND_VFS`时新增
可选目录/根封装密钥/RNG配置，initialize在硬件上电前绑定VFS与日志并加载绑定，空库
`-ENOENT`允许首次启动，其他加载错误不触硬件。step只在`HCI_LE_SECURE_GATT_PAIRED`
后同步save，成功返回PAIRED，失败将runtime置FAILED并传播错误；重连不重复写，
close成功后卸载日志/VFS并擦除派生密钥/RAM，abort/recover擦除整个runtime。模型以
启用/不启用持久化两种编译覆盖25份反向控制；使用显式许可BCM4345C0资源的外部
构建通过真实BSP ARM64库/普通ELF/镜像/强制十五API组合ELF，普通镜像无runtime/
持久化入口，`hardware_verified=false`。下一步提供板级目录选择、根密钥安全
供给/托管与平台RNG，再接入worker/CLI显式配置并做真实FAT断电与BCM4345验收。

2026-12-22 GPIO中断后续：新增默认关闭的 `BCM2711_GPIO_IRQ` 核心，
初始化只快照 bank0/1 的六组触发寄存器；仅允许 `claimed|reserved` 引脚
挂接同步/异步上升、下降或双边沿回调，配置写入后核对并在失败时恢复原
触发位，恢复不确定锁存 FAULT。dispatch 只清除已挂接引脚对应的 GPEDS
位，在释放公共 GPIO 锁后以当前电平通知回调；detach 恢复该引脚原始触发
状态而非简单清零。水平中断、GIC IRQ145/146 注册、板级权限策略和真机
事件验收尚未实现；当前进度仍属于核心模型。

2026-12-22 GPIO中断板级路由后续：新增legacy与SinxOS两套
`irq_attach_exclusive`/`irq_detach_exclusive`，拒绝覆盖已有处理器并要求按
精确handler/arg解除。`RASPI4B_GPIO_IRQ_RESOURCES`校验运行时DTB中的唯一
BCM2711 GPIO provider、完整窗口、`interrupt-controller`、`#interrupt-cells=2`
及恰好两组level-high SPI 113/114，规范化为GIC IRQ145/146；21个用例拒绝
错误顺序、flags、额外中断、禁用GIC和窗口冲突。默认关闭的
`RASPI4B_GPIO_IRQ`只在显式生命周期初始化时注册独占bank处理器并保持屏蔽；
attach在启用共享bank前读取GPEDS与实时触发位，任何未挂接状态或触发均回滚
并返回`-EBUSY`。dispatch故障在ISR内屏蔽bank并保留FAULT，close按屏蔽→卸载
处理器→恢复原触发快照顺序执行，清理失败保留供recover_close，不重放回调。
12份反向控制全部被拒绝，完整GPIO/IRQ回归、Pi 4B配置隔离及真实BSP ARM64库/
普通ELF/镜像/强制板级六API ELF通过，普通镜像无板级GPIO中断入口，
`hardware_verified=false`。下一步接客户端级边沿消费、水平触发策略、真实外设
接线与真机事件验收，并继续保留未处理共享bank源；全部20类硬件目标仍未完成。

2026-12-22 RNG200受控会话后续：保持现有原始`/dev/hwrng0`语义不变，新增
默认关闭的`RASPI4B_RNG200_SESSION`。核心在共享mutex下保存原CONTROL而不
写入，仅接纳全零禁用态或已有合法使能态；首次读取置使能并读回，活动会话
拒绝第二会话和原始读取。硬件健康位、全零/全一、连续四个相同字、超时、
控制漂移或解锁失败均不发布输出并保留FAULT。close/recover_close恢复原始
低位掩码并保留未知高位，要求读回一致；外部改动不会被覆盖。板级封装严格
校验Pi 4B根、唯一RNG200节点与精确映射。新增10条RNG用例、10份编译成功
反向控制、完整RNG200回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制
板级一会话四核心API ELF通过，普通镜像无会话入口，`hardware_verified=false`。
下一步把健康筛选后的硬件输出接入明确设计并评估的熵池/CSPRNG与设备接口，
再做真机会话及长期健康验收；全部20类硬件目标仍未完成。

2026-12-22 RNG200播种CSPRNG与随机设备后续：新增独立Apache-2.0
`CHACHA20_RNG`核心，按RFC 8439和HChaCha20规范实现两块HChaCha20种子派生
及32字节组快速密钥擦除；每次块前半替换256位状态密钥、仅发布后半并擦除
整块。默认关闭的`RASPI4B_RNG200_RANDOM`用RNG200受控会话采集16个健康筛选字，
初始化后立即擦除原始种子并关闭/恢复原RNG200控制，再显式发布只读
`/dev/random`与`/dev/urandom`（每次至多4096字节、支持O_NONBLOCK）。注册
回滚、忙打开/关闭、卸载与锁故障均保留状态供recover_close；默认不注册。
`RASPI4B_RNG200_RANDOM_BOOT`显式在late init执行initialize→register→
recover_close，失败不发布未播种节点；启用random配置时arc4random优先通过
getrandom获取。RFC/HChaCha20官方向量、确定性输出、11份反向控制、完整
RNG200回归、配置隔离、非boot ARM64普通ELF/镜像/强制十API ELF与boot镜像
通过，`hardware_verified=false`。下一步执行真机播种/随机设备读取、长期与
掉电复验、独立熵质量估计、密码学实现审查和侧信道评估；全部20类硬件目标
仍未完成。

2026-12-22 电源域显式会话后续：新增 raspi_firmware_power_session_* 及默认
关闭的 RASPI4B_PM_POWER_SESSION 板级包装，把已初始化 Pi 4B firmware power
provider 交给调用者显式允许域掩码控制的单域会话。初始化只 GET 快照；set
前再次 GET 核对外部漂移，SET 后强制重新 GET 确认精确状态，错误、静默丢写
或状态不符锁存 FAULT。restore/close 仅在健康且无漂移时还原原状态；
recover_close 显式还原并核对，不重放 set。9 份反向控制全部被拒绝，完整
power 回归、Pi 4B 配置隔离和 ARM64 强制板级加核心 API ELF 通过，普通镜像
无会话入口，hardware_verified=false。下一步为具体外设定义经确认的域身份、
关键域保护与消费者静默协议，再做真机开关、功耗和恢复验收；全部 20 类硬件
目标仍未完成。

2026-12-22 CPRMAN固定父时钟租约：新增 acquire_fixed_clock/release_clock，
限定禁用非VPU/PCM外设时钟，显式使用常驻振荡器source1并保存CTL/DIV；写后
读回、失败即时恢复，租约期间拒绝第二租约/通用enable/回调替换，健康释放与
故障恢复还原原状态，未文档化漂移保留FAULT。5份反向控制被拒绝，完整clock
回归、ARM64普通ELF/镜像/强制二API ELF通过，hardware_verified=false。下一步
把租约接入PWM等平台适配器并验证GPIO/消费者/电源与真机固定频率波形；全部
20类硬件目标仍未完成。

2026-12-22 PWM CPRMAN时钟适配器：新增默认关闭的RASPI4B_PWM_CLOCK，
将PWM平台acquire/release绑定到CPRMAN clock30固定振荡器租约；initialize
只安装回调，acquire仅接受clock_id30并返回实际parent_hz，第二获取拒绝，
release恢复原CTL/DIV且失败保留acquired/FAULT供重试。5份反向控制被拒绝，
完整PWM回归、配置隔离及ARM64普通ELF/镜像/强制一API ELF通过，
hardware_verified=false。下一步接完整PWM控制器/pin/电源provider、OS/音频
与真机频率/占空比波形；全部20类硬件目标仍未完成。

2026-12-22 热保护转换guard：新增默认关闭的RASPI4B_THERMAL_GUARD与写入
专门镜像的GUARD_BOOT，绑定AVS sensor和worker，记录warning/critical/fault
转换与最后状态；初始化不采样，start显式启动，无温控写/降频/冷却器。主机
guard回归、配置隔离及ARM64显式boot镜像通过，hardware_verified=false。
下一步实现告警传输/冷却或降频执行器和长期真机温升恢复；全部20类硬件目标
仍未完成。

2026-12-22 只读thermal状态命令：新增thermal_service与RASPI4B_THERMAL_CLI，
guard未启动时一次AVS读取，guard启动后仅取快照，输出计数/温度/错误，无写/
降频/冷却入口。service/shell主机回归、配置隔离及GUARD_BOOT+CLI ARM64镜像
通过，hardware_verified=false。下一步真机命令与告警执行器、冷却/降频长期验收；
全部20类硬件目标仍未完成。

2026-12-22 PWM板级设备组合：新增默认关闭RASPI4B_PWM_DEVICE，按可写pinctrl→
精确资源/原pin→CPRMAN固定时钟→PWM bus顺序组合，初始化不输出，bus清理失败
保留对象供recover_close，apply/restore/close委托并保留fault。完整PWM回归、
配置隔离及ARM64普通ELF/镜像/强制五API ELF通过，hardware_verified=false。
下一步真实GPIO/power provider、boot/OS/音频节点与真机波形；全部20类硬件目标
仍未完成。

2026-12-22 PWM board provider绑定：RASPI4B_PWM_BOARD新增initialize_board，
从raspi4b_clock取真实CPRMAN，绑定实例MMIO窗口和有界IO工厂到PWM设备组合；
无boot输出/OS。完整PWM/配置隔离及含firmware+CPRMAN ARM64强制链接通过，
hardware_verified=false。下一步真实GPIO/power provider、boot/OS和真机波形；
全部20类硬件目标仍未完成。

2026-12-22 GPIO事件队列：RASPI4B_GPIO_EVENT在板级路由上增加32项有界队列、
watch/unwatch/drain/status/close、ISR只入队、满队列丢弃计数和逐pin撤销；
完整GPIO/配置隔离及ARM64强制六API ELF通过，hardware_verified=false。下一步
OS事件节点、唤醒/阻塞消费者、水平触发与真机接线边沿验收；全部20类硬件目标
仍未完成。

2026-12-22 PWM显式控制面：新增默认关闭的RASPI4B_PWM_SESSION与
RASPI4B_PWM_CLI。会话保持单owner，open只接受实例0/1和非零时钟上界，
通过既有板级设备取得固定振荡器clock30、原pin与停止PWMsnapshot，两通道开始
时保持禁用；apply更新单通道并保留另一通道上次配置，严格拒绝非法channel、
range<2或duty>range，无效参数不访问硬件，失败恢复或保留fault。restore停
输出但保留pin/clock/session以便再次apply；正常close和显式recover_close按
设备顺序释放，fault状态不重放请求。CLI只注册命令，支持status、open、set、
restore、close和recover，并严格解析十进制、范围、极性/idle/enable与实例；
启动不打开会话，不启用DTB禁用节点。6份会话和4份shell反向控制编译后被拒绝，
完整PWM回归、Pi 4B配置隔离及含firmware/CPRMAN的真实ARM64库/普通ELF/
raw镜像/强制六API ELF通过，hardware_verified=false。下一步真实GPIO/power
所有权、授权DTB/接线、示波器频率与占空比、FIFO/DMA/serialiser模式及长期
恢复验收；全部20类硬件目标仍未完成。

2026-12-22 I²C板级VPU范围组合：新增默认关闭的RASPI4B_I2C_BOARD及只读
raspi4b_i2c_vpu_clock。调用者显式给出覆盖会话/失败恢复的连续VPU范围；
acquire/release只读取CPRMAN clock20并核对资源、源、父频、观测范围和故障，
不写VPU/PLL/gate，单次观测和固件limits都不是lease。板级组合从实际FDT取得
BSC资源，开启受限板级pinctrl、读取SDA/SCL原状态，绑定direct MMIO、ARM
generic timer、1us relax和IRQ transition，并进入真实bus/resources/BSC核心
生命周期；bus清理失败保留供recover_close，close不重放事务。
test_vpu_clock/test_bsp_board覆盖范围/故障/保留/状态/MMIO边界，11份反向控制
编译后被拒绝；完整I²C回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/
强制六API ELF通过，普通镜像无board入口。连续时钟仍须外部证明，尚无真实
总线收发、电气/DEL范围、Sr波形或接线验收，hardware_verified=false；全部
20类硬件目标仍未完成。

2026-12-22 normal SPI板级VPU范围组合：新增默认关闭的RASPI4B_SPI_BOARD及
只读raspi4b_spi_vpu_clock。调用者明确给出连续VPU范围及两个native-CS设备
ID；acquire/release只读CPRMAN clock20并核对源/父频/观测范围/故障，不写
VPU/PLL/gate。board读取资源signal_mask对应的五路原始pin，绑定direct
MMIO/ARM generic timer与1us relax，并按等范围(fixed)或宽范围(ceiling)调用
既有SPI bus；不探测、不注册、不启用禁用DTB。bus清理失败保留供recover_close，
close不重放。test_vpu_clock/test_bsp_board覆盖范围/模式/故障/保留/MMIO边界，
12份反向控制编译后被拒绝；完整SPI回归、Pi 4B配置隔离及真实BSP ARM64普通
ELF/raw镜像/强制六API ELF通过，普通镜像无board入口，hardware_verified=false。
连续时钟仍为调用者契约，尚无真实DTB/接线、设备时序/波形或真机收发验收；
全部20类硬件目标仍未完成。

2026-12-22 AUX SPI1板级门控/时序契约：新增共享只读raspi4b_vpu_range_observe
和默认关闭的RASPI4B_AUX_SPI_BOARD。调用者显式提供连续VPU范围、GPIO CS
隐藏输出latch断言及外设select_timing回调；不从输入电平/DTB频率猜值。board
初始化真实bcm2835_aux_gate控制器，校验clock/gate index1与bit1、可写pinctrl、
三信号/CS原mux/pull、direct AUX/SPI MMIO/ARM timer，并进入fixed或ceiling
AUX SPI bus。acquire只写所属gate bit并保留其它AUX位；release先恢复/释放
gate再复核/释放VPU，漂移或清理失败保留供recover_close。初始化不发事务/不
探测/不注册/不启用禁用DTB。2份共享VPU观测和10份board反向控制被拒绝，完整
I²C/SPI回归、配置隔离及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，
普通镜像无board入口，hardware_verified=false。真实外设timing/接线/隐藏latch
及真机接收器/逻辑分析仪验收仍缺；全部20类硬件目标仍未完成。

2026-12-22 HDMI EDID只读发现：新增默认关闭的RASPBERRYPI_EDID与
RASPI4B_EDID，按官方mailbox tag0x30020读取最多8块/1024字节EDID；请求4字、
响应136字节，要求34字response、block回显、status语义、EDID头/manufacturer/
version/checksum和扩展块check；额外下一块探测防止声明与固件不一致，失败
不发布输出。为容纳152字节协议消息，持久mailbox缓冲从128扩为256字节（58
值字），所有既有客户端回归通过。9份反向控制编译后被拒绝，完整mailbox/
video、firmware/power/OTP回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/
强制两API ELF通过，普通镜像无EDID入口。仍无自然真实显示器EDID、HPD、
模式切换/像素验收，hardware_verified=false；全部20类硬件目标仍未完成。

2026-12-22 EDID只读shell入口：新增默认关闭RASPI4B_EDID_CLI，注册`edid
status|read`。status只读上次成功内存快照、不访问硬件；read显式执行一次
mailbox读取并报告manufacturer/product/serial/version/input/size/blocks，
失败保留旧快照与last_error并返回原错误，不打印原始EDID字节、不修改HDMI/
HPD/framebuffer。7份shell反向控制编译后被拒绝；完整video回归、Pi 4B配置
隔离及启用CLI的真实BSP ARM64普通ELF/raw镜像/强制三符号ELF通过，普通镜像含
命令与完整读链，强制ELF nm -u为空，hardware_verified=false；真实显示器
读取、模式/像素验收仍缺，全部20类硬件目标仍未完成。

2026-12-22 PL011 UART2..5资源校验：新增默认关闭RASPI4B_UART_RESOURCES，
只读校验四个启用PL011的精确0x200映射、共享GIC153、CPRMAN clock19/20及
clock-names、PrimeCell ID、ALT4 TX/RX或四针流控引脚、pull约束与pin/GPIO/
MMIO冲突，拒绝disabled/未知索引/DMA和不完整方案。夹具覆盖反序引脚、flow
control、11份反向控制编译后被拒绝；真实基础DTB因UART2..5均disabled而拒绝。
完整serial回归、配置隔离及真实BSP ARM64普通ELF/raw镜像/强制一API ELF通过，
普通镜像无入口，hardware_verified=false。尚无通用PL011控制器/clock/irq/flow
provider、TX/RX真机会话或流控电气验收；全部20类硬件目标仍未完成。

2026-12-22 通用PL011有界轮询核心：新增默认关闭的`CONFIG_PL011_UART`，
支持独占PL011停止态快照、8N1/FIFO与可选自动RTS/CTS配置、2%波特率误差、
CTS约束TX、RX错误整段清零、单绝对期限及冻结/倒退时源预算。停止/失败通过
FEN边沿清空FIFO，恢复核对外部漂移并按IFLS先于原CR的顺序写回完整快照，
FAULT仅由owner修复后显式recover清除且不重放数据。独立模型覆盖传递边界、
配置/恢复写读回、流控、超时、MMIO/清理失败、漂移和生命周期；14份反向控制
编译成功并被拒绝，完整serial回归与Pi 4B配置隔离通过。真实BSP ARM64构建
编译核心库、普通ELF/raw镜像及强制十API ELF，强制ELF未解析符号为空，普通
镜像无入口；hardware_verified=false。下一步接入UART2..5的clock19/clock20、
GIC153、GPIO ALT4租约和板级会话，再做指定波特率/流控接线与真机收发验收；
全部20类硬件目标仍未完成。

2026-12-22 UART2..5板级总线和CPRMAN时钟组合：新增默认关闭的
`RASPI4B_UART_BUS`和`RASPI4B_UART_CLOCK`。总线按DTB/原pin→平台时钟→
PL011停止快照→整组ALT4租约顺序初始化，两针路线拒绝流控，四针路线允许
自动RTS/CTS；每次数据操作前核对pin，仅健康核心故障可在线recover，其他
故障和清理失败保留至recover_close，按核心→pin→平台顺序释放。时钟适配器
以调用者持续APB范围为契约，在acquire/release前后只读核对clock20，并从
振荡器取得/恢复固定clock19租约；失败保留acquired/FAULT供显式重试，不把单次
观察当作持续证明。新测试覆盖顺序、引脚、流控、MMIO/平台/清理故障和漂移，
14份反向控制编译后被拒绝，完整serial回归与Pi 4B配置隔离通过。真实BSP
ARM64生成库、普通ELF/raw镜像及强制十一API ELF，普通镜像无入口、强制ELF
未解析符号为空；hardware_verified=false。仍无全局板级对象/启动调用、共享
GIC153中断消费、OS/termios、实际接线电气和真机收发验收；全部20类硬件目标
仍未完成。

2026-12-22 UART2..5真实provider板级对象：新增默认关闭的
`RASPI4B_UART_BOARD`，从当前FDT、已初始化全局CPRMAN与受限可写pinctrl读取
原引脚，绑定direct 0x200 MMIO、ARM Generic Timer、`up_udelay(1)`和clock19/20
适配器后进入真实bus生命周期。提供configure/write/read/flush/stop/restore/
recover/close/recover_close/status及全局provider入口，失败状态和last_error
保留；核心故障可在租约健康时在线恢复，时钟/pin不确定状态只能显式关闭。
`test_uart_board_device.c`覆盖provider拒绝、映射、clock19部分取得、pin apply
失败、中断上下文、CTS超时恢复、pin漂移与clock释放失败；7份反向控制被拒绝，
完整serial/配置隔离及ARM64库/普通ELF/raw镜像/强制十二板级API ELF通过，
强制ELF无未解析符号、普通镜像无入口；hardware_verified=false。仍无自动boot
实例、共享GIC153消费、OS/termios、真实接线电气和真机收发；全部20类硬件目标
仍未完成。

2026-12-22 UART2..5共享GIC153分发：新增默认关闭的`RASPI4B_UART_IRQ`，
只校验DTB已启用UART资源，首次attach安装唯一独占level-high handler，随后
按UART2..5的pending/handle/quiesce回调登记。未覆盖任何已启用UART时禁止
enable，ISR异常屏蔽GIC并锁存FAULT；detach和recover_close必须先静默源并
核验pending为零，最后槽位解除handler且不重放或重新使能。`test_uart_irq.c`
覆盖子集/disabled、attach失败、多源顺序、pending/handle故障、静默与未清
pending、handler解除失败和中断上下文；8份反向控制被拒绝，完整serial/配置
隔离及ARM64库/普通ELF/raw镜像/强制七API ELF通过，普通镜像无入口。
hardware_verified=false，仍无PL011 IMSC/RX队列接线、板级handler、boot使能或
真实GIC153中断验收；全部20类硬件目标仍未完成。

2026-12-22 UART2..5共享RX IRQ适配：新增默认关闭的`RASPI4B_UART_RX_IRQ`，
把活动板级PL011、PL011_RX有界环与共享GIC153连接。start准备255字节环、清
RTIM、登记pending/handle/quiesce、核对并启用IMSC RX/RT；分发器允许已使能
共享线上的热挂接，注册窗口短暂屏蔽GIC后恢复。stop核对完整IMSC为零并清
ICR/MIS，读接口用单绝对期限和预算取环，错误/超时清整段缓冲。`test_uart_rx_irq.c`
覆盖双UART热挂接/分派、通知/坏字节/溢出、静默/回滚失败、RTIM清理和时源；
9份RX和1份热挂接反向控制被拒绝，完整serial/配置隔离及ARM64库/普通ELF/
raw镜像/强制六RX API ELF通过，普通镜像无入口。hardware_verified=false，
仍无自动boot、OS阻塞唤醒/节点、termios、真实GIC153中断或串口对端验收；
全部20类硬件目标仍未完成。

2026-12-22 PL011独占raw字符设备上层：新增默认关闭的`PL011_UART_DEV`，把
调用者拥有的lower配置/读写/flush/restore/recover回调发布为0666独占设备。
显式SET/GET_CONFIG与STATUS、4096字节读写、FLUSH/RESTORE、seek=ESPIPE；写/
flush/配置/恢复故障锁存FAULT，读错误清整段缓冲而仅EUCLEAN锁存，超时/行错误
可重试。注册/注销/锁失败不发布假成功，unregister拒绝open/配置/故障。
`test_pl011_uart_dev.c`覆盖上述路径；11份反向控制被拒绝，完整serial/配置
隔离及ARM64库/普通ELF/raw镜像/强制两设备API ELF通过，普通镜像无入口。
hardware_verified=false，仍无板级lower适配、自动boot/OS节点、termios/阻塞
唤醒/poll/输入编辑/DMA/TX IRQ或真机节点验收；全部20类硬件目标仍未完成。

2026-12-22 UART2..5共享UARTCLK：把`raspi4b_uart_clock`改为按UART消费者位
共享唯一CPRMAN clock19租约；后续acquire复用并复核APB，release只移除对应位，
最后一个消费者释放才恢复clock19。最后释放后APB失败保留reconcile UART与
FAULT供幂等重试；板级对象可注入同一shared_clock指针保持各bus/status状态。
`test_uart_clock.c`和`test_uart_board_device.c`覆盖引用计数、首个/最后释放、
重复取得、APB故障恢复与指针注入；10份反向控制被拒绝，完整serial/配置隔离
及ARM64库/普通ELF/raw镜像/强制十三板级/时钟API ELF通过，普通镜像无入口。
hardware_verified=false，仍无多实例并发运行/共享IRQ整体恢复编排、自动boot
或真机时钟/串口验收；全部20类硬件目标仍未完成。

2026-12-22 UART2..5多实例管理组合：新增默认关闭的
`RASPI4B_UART_MANAGER`，组合一个共享clock19/20、一个GIC153 owner、
UART2..5独立board/RX槽和`/dev/ttyS2..5`。初始化逐实例核对`IMSC==0`、记录
静默覆盖和建立RX，之后才注册节点；configure回滚失败、共享/局部recover、
已打开流FAULT隔离、整组关闭预检和部分清理重试均有主机断言。新增GIC静默
覆盖与设备故障只卸载接口，22份反向控制编译后被拒绝，完整serial、Pi 4B配置
隔离和QEMU UART回归通过；真实BSP ARM64完整栈、普通ELF/raw镜像和强制六API
ELF链接通过且强制ELF未解析符号为空、普通镜像无入口。尚无自动boot、
termios/阻塞唤醒/poll/行规则、TX IRQ/DMA、UART PWM/调制或真机GIC/串口证据，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HDMI资源：新增`RASPI4B_HDMI_RESOURCES`，只读核对HDMI0/HDMI1
各十个窗口、L2六中断及GIC parent、DVP reset/108MHz父时钟、firmware clock
13/14、27MHz固定时钟、DDC窗口和音频DMA描述符；24场景含真实disabled DTB，
6份反向控制、完整video回归、Clean ARM64 845步及默认镜像通过。尚无HDMI
控制器、PHY、HPD/EDID/DDC、音频、KMS或真机像素，`hardware_verified=false`。



2026-12-22 UART2..5 late-init注册：新增默认关闭的
`RASPI4B_UART_MANAGER_BOOT`，在固件/CPRMAN初始化后以固定48 MHz上限和
250..500 MHz APB范围初始化唯一管理器并注册FDT已启用设备的原始独占节点。
不配置流、不传输数据；拒绝重复启动，保留失败自动recover_close，清理失败
保留并返回`-EUCLEAN`，提供显式重试/关闭/状态。boot状态机、参数和失败路径
经`test_uart_manager_boot.c`验证，7份反向控制编译后被拒绝；完整serial与配置
隔离通过，真实BSP ARM64普通ELF含实际board init调用链、强制四API ELF无未
解析符号。默认配置未启用，真实DTB尚未启用UART2..5，仍无termios/阻塞/
poll、TX IRQ/DMA、UART PWM/调制或真机验收；`hardware_verified=false`，全部
20类硬件目标仍未完成。

2026-12-22 PL011独占设备poll就绪：新增设备`poll`回调和IRQ安全
`pl011_uart_dev_signal`，按访问模式报告读写就绪、未配置/FAULT错误，lower
ready失败锁存故障；在配置/写/flush/恢复/硬读错误时唤醒waiter。管理器接入
RX通知与软件环查询，并把用户通知失败映射为`POLLERR`。设备及管理器新增10份
反向控制编译后被拒绝；完整serial、video回归通过，真实BSP ARM64普通ELF
包含实际poll路径、强制API ELF无未解析符号。仍无termios、阻塞read/write、
行规则、TX IRQ/DMA或真机poll/串口验收；`hardware_verified=false`，全部20类
硬件目标仍未完成。

2026-12-22 PL011独占设备有界阻塞读：引入每设备read等待信号量和IRQ安全单
token提交，空读释放设备锁后按配置超时等待，唤醒重查ready/configured/fault；
O_NONBLOCK空读返回EAGAIN，超时/EINTR/ready故障与缓冲清零均有测试。等待中
close、unregister/recover_close拒绝拆除，信号量初始化失败不发布节点，RX通知
提交错误回传IRQ owner。12份反向控制编译后被拒绝，完整serial和真实BSP ARM64
完整UART栈链接通过，普通ELF含wait_readable/nxsem_tickwait。非空O_NONBLOCK、
部分读、termios/VMIN/VTIME、行规则、阻塞写和真机验收仍未完成；
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 PL011原始模式termios与RX flush：设备支持TCGETS/TCSETS/TCSETSW/
TCSETSF/TCFLSH/TCDRN，校验指针、原始8N1、CREAD|CLOCAL、对称流控、VMIN=1/
VTIME=0与速率并映射BOTHER，保留timeout及故障恢复；RX新增临界区有界FIFO/
软件环flush，失败保留软件环，管理器桥接discard。15份反向控制编译后被拒绝，
完整serial和真实BSP ARM64栈构建通过，强制ELF链接四个标准termios入口且无
未解析符号。仍无行规则/信号/回显、可变VMIN/VTIME、校验/停止位、独立速率、
软件流控、阻塞写或真机验收；`hardware_verified=false`，全部20类目标未完成。

2026-12-22 raw UART部分读取与VMIN/VTIME：read改为按单字节消费，VMIN>0等待到
阈值后短读，VMIN=0/VTIME=0立即返回，VMIN=0/VTIME>0定时，VMIN>0/VTIME>0按
字节重置interbyte timer，O_NONBLOCK有数据即短读，timeout保持外层安全边界。
超时/EINTR保留已复制部分计数，硬件故障仍锁存；10份反向控制编译后被拒绝，
完整serial和真实BSP ARM64栈构建通过，普通ELF含read_raw_locked/定时路径。
仍无阻塞写、行规则/信号/回显、校验/停止位、软件流控或真机验收；
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 PL011有界阻塞写与TX就绪：核心加入FR/CTS只读查询和单字节FIFO本
写入，BSP核对pin；设备逐字节写，阻塞模式释放锁并1-tick睡眠重试，O_NONBLOCK
短写/EAGAIN，超时/EINTR/错误保留部分计数并锁存硬件故障，等待中拒绝关闭和
配置。13份反向控制编译后被拒绝，完整serial/video和真实BSP ARM64栈构建通过；
当前无TX IRQ事件唤醒，poll POLLOUT可查询真实背压但不会由TX完成主动唤醒。
仍无TX IRQ/DMA、行规则/信号/回显、校验/停止位、软件流控或真机验收；
`hardware_verified=false`，全部20类目标仍未完成。

2026-12-22 PL011 TX IRQ事件唤醒：共享GIC153 handler加入按需TXIM，仅FIFO满
arm，事件先关TXIM再IRQ安全通知，quiesce清理RX/RT/TX；管理器复核pin并
arm/cancel，设备tx_signal唤醒POLLOUT和write_wait，FIFO满阻塞写改为事件等待，
CTS/非满保留有界sleep-retry。14份反向控制编译后被拒绝，完整serial/video和
真实BSP ARM64栈构建通过；尚无真实GIC153 TX中断验收、CTS modem event或DMA，
`hardware_verified=false`，全部20类目标仍未完成。

2026-12-22 PL011 CTS modem-status事件唤醒：共享handler接纳TXIM|CTSMIM，事件
关闭两掩码、清ICR并核验MIS；arm在FIFO满时优先TXIM，在流控开启且CTS低时
先清旧状态再arm CTSMIM，cancel/quiesce清两源，其余状态保留有界重试。7份
反向控制编译后被拒绝，完整serial/video及真实BSP ARM64栈构建通过。尚无真实
CTS/RTS电气或GIC153中断验收，DMA及标准tty其余语义仍未完成，
`hardware_verified=false`，全部20类目标仍未完成。

2026-12-22 PL011帧格式：核心支持5..8位、无/偶/奇/stick校验及1/2停止位并校验
组合，BSP/管理器透传，自定义配置保持8N1；设备termios接受CS5..8、
PARENB/PARODD/CSTOPB并完整回读，仍是raw零iflag/oflag/lflag配置。10份反向
控制编译后被拒绝，完整serial/video和真实BSP ARM64构建通过。尚无真机帧格式/
break/CMSPAR termios、软件流控或DMA，`hardware_verified=false`。

2026-12-22 PL011 break：核心设置/清除LCR.BRK并处理漂移/故障，break期间拒绝
TX/flush，stop/restore清BRK；设备实现TIOCSBRK/TIOCCBRK和0→400ms/正值≤60s
的TCSBRK/TCSBRKP，先drain、释放锁定时并阻止close/重配，结束强制清break。
11份反向控制编译后被拒绝，完整serial/video和真实BSP ARM64栈构建通过。尚无
真实对端break验收，输入IGNBRK/BRKINT及DMA/软件流控/canonical尚未实现，
`hardware_verified=false`，全部20类目标仍未完成。

2026-12-22 I²C节点与启动注册组合：新增默认关闭的`RASPI4B_I2C_NODE`与
`RASPI4B_I2C_BOOT`。node只在显式250..500MHz父源契约下的真实board ready后
发布`/dev/i2cN`；注册失败回滚board，二次清理失败保留对象供恢复，健康close
先注销后关闭，忙打开不改底层；外部底层故障时recover_close也先注销再恢复
关闭。boot逐个尝试FDT启用的BSC0..6，disabled跳过，其他错误回滚先前节点；
清理失败保留mask/fault，恢复时按每个节点实际fault分别调用close或
recover_close，避免把健康节点送入只接受故障状态的恢复接口。late-init在
firmware/CPRMAN与UART之后调用，不传输、不扫描、不打开客户端、不改DTB。
7份node与12份boot反向控制编译后被断言拒绝；完整I²C回归、Pi 4B配置依赖/
隔离、启用组合的真实BSP ARM64库/普通ELF/raw镜像/强制十API ELF通过，普通
镜像的late-init实际调用boot_start且两ELF无未解析符号，关闭组合基线不编译
或包含入口。参考SD-root DTB中i2c0mux及全部BSC仍disabled，尚无真实节点/
外设收发、持续父源或接线验收，hardware_verified=false；全部20类硬件目标仍
未完成。下一步需要受控overlay/接线与逻辑分析仪/指定I²C外设验收，再决定
DMA/IRQ、GPIO恢复、i2c0mux和电气策略；不能把模型、配置启用或ARM64链接
当作真机支持完成。

2026-12-22 SPI字符上层：新增默认关闭的`SPI_DRIVER`，通过错误返回型
`spi_master_s`发布`/dev/spi0..99`，避免旧`spi_dev_s`的void exchange
掩盖控制器/分配/清理错误。SPIIOC_TRANSFER在锁和下层前完整预检
sequence/transfer、16段/65535字节、mode/nbits/frequency、末尾deselect、
delay/cmd/hwfeature、指针回绕及TX/RX与描述符重叠；下层负错误原样传播，
非法正返回归一为`-EIO`。节点生命周期包含打开引用、忙注销、mutex故障
隔离、迟到open拒绝和VFS失败quarantine。
可选字段两ABI的主机回归、18份反向控制、完整SPI套件和Pi 4B配置隔离
通过；启用SPI_DRIVER的真实BSP ARM64库/普通ELF/raw镜像及强制二API ELF
通过，普通镜像无字符入口且nm -u为空。尚无BSP节点/boot、外设枚举或真实
SPI传输，hardware_verified=false；全部20类硬件目标仍未完成。下一步将
normal SPI board接到该错误返回型master并实现显式节点/启动与设备ID策略。

2026-12-22 SPI节点与启动注册组合：新增默认关闭的`RASPI4B_SPI_NODE`与
`RASPI4B_SPI_BOOT`。node只接受normal SPI0/3/4/5/6和显式250..500MHz父源
契约，以`SPIDEV_USER((bus<<1)|cs)`提供稳定native-CS设备ID；仅在真实board
ready后发布`/dev/spiN`，字符传输直接委托bus并保留错误。注册失败回滚
board，二次清理失败保留对象；忙打开或注销失败不释放板级，健康close与
外部故障recover_close均先注销字符节点。boot逐个尝试FDT启用normal总线，
明确跳过SPI2(AUX)，disabled跳过，其他错误逆序回滚；清理失败保留mask/
fault，恢复按节点实际fault选择close/recover_close。late-init在
firmware/CPRMAN、UART和I²C之后调用，不传输、不探测、不扫描或改DTB。
10份node与13份boot反向控制被拒绝；完整SPI回归、Pi 4B配置隔离及启用
组合ARM64普通ELF/raw镜像/强制十API ELF通过，普通镜像含实际启动链，普通
与强制ELF均nm -u为空，关闭组合基线不编译或包含入口。参考DTB七个SPI
节点仍全部disabled，尚无受控overlay、native-CS外设、真实片选/时序/收发
或恢复验收，hardware_verified=false；全部20类硬件目标仍未完成。下一步
用受控overlay连接指定SPI外设，核对设备ID/模式/限速并完成波形与故障恢复
验收；GPIO CS、SPI2 AUX、IRQ/DMA及其他位宽仍由各自模块推进。

2026-12-22 AUX SPI1字符节点：新增默认关闭的`RASPI4B_AUX_SPI_NODE`，
把AUX board接错误返回型`SPI_DRIVER`并发布`/dev/spi1`。显式VPU范围、
隐藏CS latch known/value和select_timing仍由调用者提供，不提供自动boot
或猜测值；设备ID使用`SPIDEV_USER(0x100 | (bus<<5)|cs)`，只匹配资源中
实际启用的GPIO-CS设备。节点在MMIO前快照全部TX，按deselect拆连续CS组，
限制16段/65535字节、mode0/2、设备频率和100ms总期限；失败只回填完整RX
前缀，不再执行后续组且不重放，时钟倒退立即失败。忙打开、注册回滚、清理
失败保留、先注销后关闭和外部故障恢复与normal节点一致。
20份反向控制被拒绝；完整SPI回归、Pi 4B配置隔离及启用组合BSP ARM64
库/普通镜像/强制四API ELF通过，普通镜像无自动节点入口且nm -u为空。
尚无真实latch/timing授权、GPIO-CS外设、片选/时序/收发或恢复验收，
hardware_verified=false；全部20类硬件目标仍未完成。下一步需用受控overlay
和指定AUX外设提供真实latch/timing，验证mode0/2、GPIO CS连续性、最长频率
及失败恢复；SPI2、CPHA1、IRQ/DMA等继续独立推进。

2026-12-22 I²C0 mux显式通道：新增`raspi4b_i2c0mux_resources`、
`raspi4b_i2c_board_initialize_mux`和`raspi4b_i2c_node_initialize_mux`。
资源层只接受启用mux、启用直接BSC0父节点、两个唯一子reg0/1及精确
`i2c0\0i2c_csi_dsi`状态；两套pin group均校验，只对显式选择通道做冲突
检查并排除BSC0/mux自身。channel0走GPIO0/1 ALT4，channel1走GPIO44/45
ALT5；物理bus仍为BSC0并发布/dev/i2c0。直接节点与已启用mux并存会冲突
拒绝，不按别名或电平猜通道，也不新增自动boot。79个DTB资源用例、
board/node显式通道生命周期及18份反向控制通过；完整I²C回归、配置隔离
及BSP ARM64普通ELF/raw镜像/强制三mux API ELF通过，普通和强制ELF均
nm -u为空。参考DTB的mux仍disabled，尚无受控overlay、切换上电时序或
真实i2c0/i2c_csi_dsi外设验收，hardware_verified=false；全部20类硬件目标
仍未完成。下一步需用真实DTB/overlay和指定外设验证两路接线、pull/电气、
通道切换及失败恢复。

2026-12-22 GPIO字符上层：新增默认关闭的`DEV_GPIO`，把既有
`gpio_dev_s`/`GPIOC_*`接口发布为`/dev/gpio0..99`或合法`/dev/NAME`，
实现输入/输出pin type、读取、写入、类型查询和转换。下层回调错误原样
传播，正返回归一`-EIO`；输入写、非法参数、中断pin类型和缺失回调被拒绝，
`GPIOC_REGISTER/UNREGISTER`在当前无signal/poll宿时明确ENOTSUP。打开引用、
mutex故障隔离、忙注销和VFS quarantine保持owner对象不被误释放。
17份反向控制、完整GPIO回归、Pi 4B配置隔离及启用DEV_GPIO的ARM64
库/普通ELF/raw镜像/强制四注册注销API ELF通过，普通镜像不导出任何pin
且nm -u为空。尚无Pi 4B pin节点、显式pinctrl lease/原输出latch、自动boot、
GPIO信号或真实读写验收，hardware_verified=false；全部20类硬件目标仍未
完成。下一步在一个显式pin节点中绑定pinctrl lease、方向/上下拉、原latch、
read/write与恢复顺序，再扩展已审查的中断事件和用户信号。

2026-12-22 Pi 4B单pin GPIO节点：新增默认关闭的`RASPI4B_GPIO_NODE`，
绑定调用者显式选择的GPIO2..27并发布`/dev/gpioN`。节点启用受限板级
pinctrl写入、读取原mux/pull，要求原隐藏输出latch断言；原pin为OUTPUT
却无法确认latch、ALT外设pin、范围外pin、开漏或中断类型均拒绝。通过
真实pinctrl lease申领pin并保存原始状态，支持输入浮空/上拉/下拉与
推挽输出；每次读取前check，写走原子output并记录值，类型切换重新apply。
关闭先注销字符节点，再restore/release；忙打开或任一步失败保留对象供
recover_close，不自动boot或选择pin。
18份反向控制、完整GPIO回归、Pi 4B配置隔离及启用节点的ARM64库/普通
ELF/raw镜像/强制四API ELF通过，普通镜像不导出pin且nm -u为空。尚无真实
排针接线/电平、中断信号或长期并发验收，hardware_verified=false；全部
20类硬件目标仍未完成。下一步结合现有GPIO IRQ/event队列加入显式中断
pin类型与任务安全事件投递，再在受控接线板上验证输入/输出/上下拉/中断。

2026-12-22 PL011 modem状态与手动RTS：新增`pl011_uart_modem_status`/
`pl011_uart_set_rts`，在完整寄存器快照核对后读取CTS并维护手动
`UARTCR.RTS`。自动硬件流控接管RTS时报告`rts_known=false`并拒绝手动改写，
读故障与写/读回故障按既有策略停机清FIFO、保留FAULT且不重放。总线只在
四针TX/RX/CTS/RTS路线提供并在操作前复核pin租约，两针查询和写入均明确
ENOTSUP，不伪造低电平。板级与管理器桥接保留/归一错误，字符设备新增
TIOCMGET/TIOCMSET/TIOCMBIC/TIOCMBIS，只暴露CTS与手动RTS；自动流控下
TIOCMGET隐藏RTS，其他modem控制位返回ENOTSUP，ENOTSUP/EBUSY不锁存而
硬件错误锁存。30份反向控制、完整serial/video、Pi 4B配置隔离及启用
manager boot的真实BSP ARM64普通ELF/强制API ELF通过；普通ELF实际保留
核心→总线→板级→manager桥接链，`g_bridge_ops`指向两个桥接函数，两ELF
`nm -u`均为空。尚无真实四针接线/电平/波形或对端握手验收；DTR/DSR/
DCD/RI、软件流控、canonical/DMA、实际启用UART2..5的DTB与故障恢复真机
验收仍未完成，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 GPIO中断信号与节点IRQ：`DEV_GPIO_NSIGNALS`默认4槽（0..8），
`GPIOC_REGISTER`按调用PID登记1..63号信号，同PID只更新信号号，槽满返回
ENOSPC；首个注册attach/enable，末个注销disable/detach，最后一个打开句柄
关闭时清空全部槽，注册期间拒绝改动pin type。ISR回调只递增int_count并以
SI_QUEUE发送pin值，不在中断执行用户代码；下层失败传播，清理不确定保留
FAULT，0槽编译继续返回ENOTSUP。`RASPI4B_GPIO_NODE_IRQ`允许显式GPIO节点
绑定同控制器且已初始化健康的IRQ owner，新增上升/下降/双边沿输入类型，
拒绝水平/wakeup/通用不确定触发；使能前复核pinctrl lease，关闭/注销先撤
本pin回调，不关闭调用者IRQ路由。39份反向控制、完整GPIO回归、Pi 4B配置
隔离及启用IRQ链路/信号配置的真实BSP ARM64普通ELF与强制23符号API ELF
通过；普通镜像无自动入口，两ELF的`nm -u`均为空。尚无真实排针接线、
GIC145/146边沿事件、任务信号实机投递或长期并发验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。下一步在受控接线板上核对边沿/电平、异步唤醒、
任务信号处理和中断风暴/恢复，再继续其他板载接口。

2026-12-22 GPIO IRQ板级绑定：新增`raspi4b_gpio_irq_initialize_board`，
从当前运行时FDT和唯一BSP GPIO provider取得映射；provider未建立时调用
`raspi4b_gpio_initialize`，已存在时绝不清空或替换。用
`raspi4b_gpio_irq_mmio_io`安装有界直接MMIO，再把FDT、GPIO、基址、原始
长度和IO交给既有IRQ owner初始化，由后者复核资源/window、快照触发并安装
独占GIC145/146 handler。该API不选择或申领pin、不启用borrowed GIC线、
不改变路由关闭所有权，使显式GPIO节点可直接使用真实BSP provider。
13份反向控制、完整GPIO回归、配置隔离及启用IRQ链路的BSP ARM64构建/强制
16符号API ELF通过；普通镜像无新增入口，两ELF的`nm -u`均为空，编译记录
896个唯一源文件。尚无真实排针接线、GIC边沿或任务信号实机投递，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 GPIO显式shell会话：新增默认关闭的`RASPI4B_GPIO_CLI`，注册
`gpio status|open|close|recover`。open要求显式GPIO2..27、模式与需要时的原
隐藏latch断言，支持float/up/down、output-low/output-high及rising/falling/both；
输出必须提供latch断言，输入或边沿在原pin为OUTPUT时也必须提供。启用
`RASPI4B_GPIO_NODE_IRQ`时边沿模式先绑定板级IRQ owner，再创建节点；节点
初始化失败且未保留对象时立即关闭新路由，cleanup失败保留供recover。close
先节点后路由，recover同样顺序执行显式恢复关闭，任一失败保留剩余状态。
命令不在boot阶段选pin、claim pin或创建节点，用户仍需打开`/dev/gpioN`执行
读写、poll及GPIOC_REGISTER信号注册。23份反向控制、完整GPIO回归、Pi 4B
配置隔离及真实BSP ARM64构建通过；普通ELF实际链接并注册`g_raspi4b_gpio_command`及节点/IRQ链，强制19符号API ELF无未解析符号，编译记录897个唯一
源文件。尚无真实排针接线、GIC145/146边沿或任务信号实机投递，
`hardware_verified=false`，全部20类硬件目标仍未完成。下一步在受控接线板上
执行`gpio open`、设备读写/信号注册与边沿触发验收，确认恢复和电气边界。

2026-12-22 PL011 modem变化等待与计数：`pl011_rx_counters`在临界区快照
正常接收、FE/PE/BE/OE和软件环溢出；字符设备新增Linux兼容
`serial_icounter_struct`/`TIOCGICOUNT`，发送计数由成功写入FIFO的字节累计并
饱和到INT_MAX。板级RX在共享GIC153上分开维护TX背压与modem等待：两者可
共用CTSMIM但分别通知、分别disarm，CTS arm覆盖清旧pending→取基线→开中断→
复读FR窗口，quiesce统一撤销，软件观察与ISR更新串行，接收累计跨stop/start
保留。管理器桥接`modem_wait/cancel/counters`，正armed状态保持为1。设备新增
独立信号量，`TIOCMIWAIT`只接受CTS并按configured timeout有界等待，处理即时
快照变化、超时边界复核、EINTR、取消失败与关闭/ioctl隔离。

34份反向控制全部编译成功并被断言拒绝，完整serial/video和Pi 4B配置隔离
通过；真实BSP ARM64普通ELF保留共享中断arm/cancel、管理器桥接和字符ioctl
路径，普通及强制6个新API ELF的`nm -u`均为空，编译记录897个唯一源文件。
尚无真实四针握手、GIC153 CTS边沿、快速连续翻转或长期并发等待验收；两次
采样间可能合并翻转，软件流控、DTR/DSR/DCD/RI、canonical/信号、DMA及UART
PWM/调制仍未完成，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 固件时钟实测与受控改频：`firmware_clock_get_measured_rate`增加
0x30047实测查询，保留精确ID/长度/非零校验和非持续保证。
`firmware_clock_set_rate`先验证五查询limits，再用0x38002提交目标；SET回显、
后续GET及最终范围全部一致才返回实际配置值，允许报告固件合法钳制。写后
GET失败映射EUCLEAN，回显不一致EAGAIN，越界ERANGE；无自动回滚/lease/并发
所有权，调用者负责独占、保存原速率和恢复策略。板级入口检查mailbox已发现
且CPRMAN无FAULT，boot/selftest/observe均不改频。34组模型、板级测试与16份
反向控制通过；完整clock/配置隔离及ARM64普通/强制四API ELF通过，普通ELF
没有非包装器的改频调用，两ELF `nm -u`均为空。尚无真实固件改频、热保护
钳制、CPU/GPU/V3D或视频时钟切换验收，`hardware_verified=false`，全部20类
硬件目标仍未完成。

2026-12-22 固件时钟会话与CPU频率执行器：新增`firmware_clock_session`，按
clock ID提供互斥所有权、范围准入、原频率快照、确认写入和精确恢复；任何
写入/确认错误或越界进入FAULT，健康release与FAULT recover_close分开，成功
恢复才释放所有权。新增默认关闭的`RASPI4B_CPU_FREQUENCY`，把ARM clock映射为
original/normal/warning/critical；start不改频，warning/critical不得确认到
高于目标，original必须精确，stop/recover恢复原值，未自动接入热保护。
板级clock provider同时提供已验证mailbox副本，未准备或CPRMAN FAULT时拒绝。

两层会话/CPU模型、完整clock回归、18份编译后断言拒绝的反向控制及更新后的
Pi 4B配置隔离通过；启用新Kconfig的真实ARM64构建编入898个唯一源文件，普通
ELF没有自动CPU改频调用，普通与强制15个新API ELF均无未解析符号。尚无真实
CPU频率/电压/功耗/热保护联调或长期测试，`hardware_verified=false`，全部20类
硬件目标仍未完成。

2026-12-22 热保护到CPU频率适配：热guard新增可选action回调，仅对entered
normal/warning/critical/fault在临界区外执行，保存last_action_error与累计
action_failures，动作失败不停止温度采样。默认关闭的thermal frequency
adapter把normal/warning映射到CPU同档，把critical/sensor fault映射到CPU
critical，非转换动作不改频，并原样传播CPU执行错误。9份反向控制编译后被
断言拒绝，完整thermal回归、组合配置隔离与ARM64构建通过，编入909个唯一
源文件，普通ELF无自动guard/CPU改频调用，两ELF `nm -u`为空；尚无真实
升温降频、电压/功耗、冷却器或长期
验收，也未由boot自动安装策略，`hardware_verified=false`，全部20类硬件目标
仍未完成。

2026-12-22 热频率组合策略：新增组合对象管理CPU频率控制器与热guard，start
先取得原CPU频率再启动worker，guard失败时恢复worker并回滚CPU，回滚不确定
保留FAULT；stop先停guard再恢复CPU，recover处理worker后按CPU状态恢复原频率，
避免回调与释放竞态。`RASPI4B_THERMAL_FREQUENCY_BOOT`显式以1.5GHz/1GHz/
600MHz和80/75/85/80°C late-init启动，原频率越界或启动失败返回错误，与
guard-only boot互斥，无电压/风扇/冷却器控制。新增11份反向控制编译后由断言
拒绝；完整thermal回归、配置隔离及启用BOOT的ARM64普通ELF/强制API ELF通过，
普通ELF实际包含完整boardinit→策略→guard/CPU链，编入909个唯一源文件，
两ELF `nm -u`为空。尚无真机升温降频、电压/功耗、冷却器或长期验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 四核 spin-table 启动：默认单核配置不变，`--smp` 选择四个 CPU，
`--smp-test` 启用四核自检。Pi 4B 运行时 DTB 的 `cpu@0..cpu@3` spin-table
槽位为 `0xd8/e0/e8/f0`，CPU1..3 从各自槽位等待到 `__start` 后进入公共启动；
这兼容固件先停放和 QEMU 同时启动全部 CPU 两种模型。公共 ARM64 启动修正
次级核空闲栈顶，平台释放钩子返回错误并由 `up_cpu_start` 传播，Pi 4B 门禁
检查 SMP 配置能力、2..4 核上限及拒绝 PSCI。

主机测试核对 CPU1..3 的精确 `0xe0/0xe8/0xf0` 地址、CPU0/越界、配置边界、
空/未对齐/溢出输入不改槽位，并通过两份源码突变反向控制。QEMU 四核自检
让四任务同时到达绑核屏障，各自从 20 ms 定时休眠返回，完成 80,000 次共享
自旋锁计数，并对四核各发送一次 GIC SGI；随后软件重启重复整套自检通过。
正常四核 QEMU shell 冒烟、真机配置 ARM64 链接和默认单核 QEMU 冒烟也通过。
证据构建 847 个唯一源文件、两个 ELF 的 `nm -u` 均为空；详见
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-qemu-smp-20261222-arm64`。

真机四核仍须在已有恢复方案的 Pi 4B 上验收：核对固件读取槽位、四核启动
日志/调度、逐核 Generic Timer 与 GIC SGI、并发自旋锁/缓存一致性、内存压力、
长时间运行和复位恢复。当前只能声明软件实现、主机测试和 QEMU 四核通过，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 ARM PMUv3 周期与单事件计数：新增默认关闭的`ARM64_PMU`驱动和
`RASPI4B_PMU` DTB 校验。驱动按 CPU 绑定，probe 验证 PMUVer、计数器数量、
PMCR、PMCEID0/1 和事件 ID。显式周期会话保存/恢复 PMCR、PMCNTENSET、
PMCCFILTR 和 PMCCNTR。单事件会话先以 PMCEID 验证公共事件号，再用
PMSELR/PMXEVTYPER/PMXEVCNTR 配置一个可编程槽位，保存并恢复原事件类型、
计数、PMCR、使能位和 PMOVSCLR 溢出位；read 先取计数再取溢出状态并返回两者，
stop 可用 PMOVSSET 恢复原先挂起的溢出。周期与事件会话互斥，失败先回滚，
回滚不确定则锁存 FAULT 仅允许同核 recover_close。Pi 4B 资源层要求精确
`/arm-pmu`、Cortex-A72 PMUv3、四个 GIC 中断、四 CPU affinity 和无 MMIO reg。

`--qemu --smp --pmu-test` 与单核`--qemu --pmu-test` 都在 QEMU 中实际探测
PMU，取得正周期与 CPU cycles 事件计数，并把事件槽位推到溢出后从 PMOVSCLR
观察溢出；`--pmu-test` 的真机配置 ARM64 构建和链接通过。主机测试覆盖状态/
参数错误、跨 CPU、周期与事件寄存器保存恢复、事件能力准入、单事件读写与
溢出、启动和停止读写故障、FAULT 恢复与失败不发布；DTB 夹具和当前 DTB
覆盖全部非法绑定，六份源码突变编译后由断言拒绝。证据构建 850 个唯一源文件，
两个 ELF 无未解析符号，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-20261222-arm64`。

2026-12-22 ARM PMUv3 分组与溢出中断：`ARM64_PMU`新增最多31槽位的分组，
统一保存/恢复PMCR、计数/中断使能、选择、每槽类型/计数和溢出；一次武装整组
中断，ISR先关闭整组请求、只清命中溢出位并向read/stop合并观察结果，start/
read/interrupt/stop以本地IRQ回调串行化。新增`RASPI4B_PMU_IRQ`独占绑定并
路由GIC SPI48–51，先武装PMU后开GIC、先关GIC后恢复，错误屏蔽并保留FAULT
供显式恢复；当前是一次性整组确认，无自动重装、过滤器、EL0或OS perf接口。

主机新增分组与适配器单核/SMP故障模型、十三份源码/DTB反向控制，完整PMU
回归通过；单核/四核QEMU取得逐核周期、单事件、双槽位计数并完成中断处理。
QEMU BCM2838实际把PMU线接PPI7而DTB是SPI48–51，故QEMU构建仅在确认计数器
溢出后注入对应SPI并报告`gic_injected`，真机构建不注入并等待真实线；该结果
不证明真机PMU到SPI直连。真实Pi 4B配置ARM64构建链接通过，下一步先在受控
真机验收真实溢出线、逐核路由、屏蔽/恢复和长期计数，再评估自动重装、过滤
器、EL0及OS perf接口；完整证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-group-irq-20261222-arm64`。
证据构建编入851个唯一源文件，两个ELF无未解析符号；
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 ARM PMUv3 有限重装：新增`armv8_pmu_group_start_reload`，为所选
中断槽位保存重装值并在ISR内按剩余次数写回`PMXEVCNTR`、重新武装中断；
耗尽后关闭源并保留最后计数。read新增硬件挂起位与累计中断数，`overflow_mask`
继续合并观察历史；重装/武装失败进入FAULT并可由recover_close完整恢复。
板级`raspi4b_pmu_irq_start_reload`透传参数，自检每核等待两次独立溢出，QEMU
每次确认挂起位后注入SPI，输出单核`interrupt_dispatches=2 gic_injected=2`、
四核`8/8`，真机构建不注入。主机新增有限重装与反向控制，累计十八份源码/
DTB突变，单核/四核QEMU、配置隔离和真机ARM64构建通过。证据构建851个唯一
源文件，两个ELF无未解析符号，归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-rearm-20261222-arm64`。
下一步仍需真机验证
真实连续溢出、重装精度与中断延迟；无限采样、过滤器、EL0和OS perf接口未
实现，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 4.2 只读识别：新增默认关闭的 `BCM2711_V3D`，
使用注入只读后端读取hub/core七个IDENT字并验证技术版本42、单core、MMU及
非全1身份；失败不发布。板级新增 `RASPI4B_V3D_RESOURCES` 与
`RASPI4B_V3D`，精确核对 `/v3dbus/v3d@7ec04000` 经ranges转换后的双窗口、
GIC IRQ106、CPRMAN clock5、PM domain1/reset0，并在late-init确认firmware
power/clock已开、读取后复核稳定状态，不写电源/时钟/复位。原厂DTB节点为
disabled，校验安全返回 `-ENODEV`；`--v3d-test` 将缓存结果输出为
`V3DTEST PASS/SKIP/FAIL`。主机ASan/UBSan、Pi DTB夹具/真实DTB、六份源码
反向控制、完整配置隔离及真机配置ARM64镜像通过；证据构建编入854个唯一
源文件，三个ELF的 `nm -u` 均为空，默认镜像无V3D符号或 `V3DTEST` 字符串。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-probe-20261222-arm64`。
尚无真机ID读取、reset、MMU、IRQ、调度、命令提交、渲染或视频编解码，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 复位与 ASB 所有权：新增默认关闭的
`BCM2711_V3D_RESET`，以注入读写/delay/power/clock 回调快照 GRAFX reset 与
RPiVid ASB master/slave，校验 ASB bridge ID。execute 依次停 slave/master、
断言并释放 reset、启用 master/slave，所有写入带 password 并回读，ACK
轮询限制1000次；失败锁存FAULT，健康restore/close检测外部漂移，
recover_close只在电源/时钟健康时恢复原状态且不重放reset。Pi 4B新增
`RASPI4B_V3D_RESET` 原生精确地址适配和 `RASPI4B_V3D_RESET_SELFTEST`/
`--v3d-reset-test`，在显式overlay下读取身份、reset、重读并比较、恢复快照，
原厂disabled节点不访问MMIO返回SKIP。主机正常/故障/超时/漂移模型及六份
新增反向控制、完整配置隔离和ARM64专用镜像通过；尚无真机复位、ASB时序、
MMU、IRQ、作业调度、渲染或视频编解码，`hardware_verified=false`，全部20类
硬件目标仍未完成。证据构建编入856个唯一源文件，ARM64 evidence ELF
SHA-256为
`a420cfd3bfb53d7d6c5745cb40f52d6b7ff123af6b268b96f1262d060802b4d2`，
raw镜像为
`857c05d3ef26c9f4b223e51404def71b313a87d37c32eaa73bcafddc88c47f0e`，
三个ELF的`nm -u`均为空，默认/QEMU镜像无V3D符号或`V3DRESETTEST`字符串；
反汇编核对写路径仅允许`0xfe10010c`、`0xfec11008`和`0xfec1100c`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-reset-20261222-arm64`。

2026-12-22 BCM2711 V3D 显式设备事务：新增默认关闭的
`BCM2711_V3D_DEVICE`，组合注入的 firmware power、clock、reset/ASB 与身份
读取。初始化只记录原始 power domain1 状态并要求 clock5 已启用；start 只在
原域关闭时请求开启，随后 reset/ASB、读取身份并在每个完成点复核状态；
restore/close 先恢复 reset/ASB 快照再恢复原 domain，健康路径拒绝漂移，
recover_close 会在 reset 仍占用时先恢复并使掉电域重新上电，失败保持 FAULT。
Pi 4B 新增 `RASPI4B_V3D_DEVICE` 原生组合和
`RASPI4B_V3D_DEVICE_SELFTEST`/`--v3d-session-test`，原厂 disabled 节点在
firmware/MMIO 前返回 SKIP。主机模型与六份新增反向控制、完整配置隔离及
ARM64专用镜像通过；尚无真机上电/复位、clock所有权、MMU、IRQ、调度、
渲染或视频编解码，`hardware_verified=false`，全部20类硬件目标仍未完成。
证据构建编入858个唯一源文件，evidence ELF SHA-256为
`18db25a057eb81f9ced2c34083fb9320c531d5108aea3f5c383ec9c6d6fee4ca`，
raw镜像为
`811deef8a73a3eaa13a7afabba9c4acd11a5e8a94c402e14a5657fec2523b1e5`；
三个ELF的`nm -u`均为空，默认/QEMU镜像无V3D符号或`V3DSESSIONTEST`字符串。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-session-20261222-arm64`。

2026-12-22 固件时钟状态与 V3D clock5 所有权：新增 `firmware_clock_set_state`
（SET_CLOCK_STATE 0x38001）和 `firmware_clock_state_session_s`，共享 rate/state
全局 clock owner，校验 bit1 不存在、保留位、SET 回显及紧邻 GET，支持漂移
检测、FAULT、健康恢复和显式 recover_close。V3D 设备事务按电源→clock5
顺序按需开启，并按 reset/ASB→clock5→原始电源顺序恢复，覆盖四种原始组合；
`--v3d-session-test` 增加 `clocked`。六份 clock-state 反向控制与九份设备
事务反向控制、完整回归、配置隔离和ARM64镜像通过；尚无真机 clock5 开关、
父源稳定或并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
证据构建编入858个唯一源文件，ELF SHA-256为
`693ea530e48f5159f9d9229a3fef2f33b35507a6003b47e630fed6b32b67c6df`，
默认/QEMU ELF分别无未解析符号且不含V3D符号；证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-clock-20261222-arm64`。

2026-12-22 BCM2711 V3D 共享 IRQ106：新增默认关闭的 `BCM2711_V3D_IRQ`，
独占绑定 GIC IRQ106，只拥有 core `0xA7`/hub `0x3A` 状态位，按先掩码全源、
只清拥有挂起位、解除拥有掩码、最后启用 GIC 的顺序启动；ISR 只读取并清除
观察到的拥有位，虚假中断或 MMIO 错误关闭 GIC 并锁存 FAULT；restore/close
先关 GIC，再掩码/清位/detach，recover_close 不重新启用。Pi 4B新增原生
`RASPI4B_V3D_IRQ` 与 `--v3d-irq-test`，软件触发 core FRDONE/hub TFUC 等待
一次 ISR 后恢复，原厂 disabled 节点 SKIP。六份 IRQ 反向控制、完整配置隔离
和 ARM64 专用镜像通过；尚无真机中断路由、压力、调度语义、MMU 或渲染验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。证据构建编入860个唯一
源文件，ELF SHA-256为
`09672b7f1836d4bb9aa560b7f8033c198c920dceb19e6340e7e0f63c8f9574df`，
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-irq-20261222-arm64`。

2026-12-22 BCM2711 V3D 单级页表 MMU：新增默认关闭的 `BCM2711_V3D_MMU`，
管理调用者提供的连续 4 MiB 页表/4 KiB scratch，解析 MMU 位宽，提供 4 KiB
PTE 映射/解除、缓存同步、flush/TLB 清除、范围/重叠/缺失拒绝、漂移检测与
原寄存器恢复。`--v3d-mmu-test` 在 IRQ106 所有权下使用静态表验证映射、刷新
和恢复，原厂 disabled 节点 SKIP。六份 MMU 反向控制、配置隔离与 ARM64 专用
镜像通过；尚无真机 MMU、DMA 一致性、superpage、作业调度、命令提交或渲染
验收，`hardware_verified=false`，全部20类硬件目标仍未完成。证据构建编入862个
唯一源文件，ELF SHA-256为
`68e229ccd096b72e34fe12c1a35e35fbf4a08f1b9d8957c7a8d36851ee6a7d0d`，
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-mmu-20261222-arm64`。

2026-12-22 BCM2711 V3D 有界控制列表队列：新增默认关闭的
`BCM2711_V3D_QUEUE`，通过活动 MMU 校验只读控制列表与 256 字节 CLE readahead
尾部，校验 BIN `QMA/QMS` 和可选 `QTS` 的完整可写映射，拒绝 RENDER 携带
binner 参数和未消费的拥有 IRQ。提交按公开寄存器顺序写 core0 QMA/QMS/QTS/
QBA/QEA 或 CT1 QBA/QEA；等待只消费拥有事件并要求对应 FLDONE/FRDONE。
OUTOMEM、GMPV、MMU、意外事件、IRQ 故障、超时与写入失败均锁存 FAULT，超时/
错误保留 busy 直到外部确认 reset；健康 close 和 recover_close 不越过未确认
作业。主机 ASan/UBSan 组合真实 queue/IRQ/MMU，覆盖八份源码反向控制。

Pi 4B 新增 `RASPI4B_V3D_QUEUE` 精确 core0 写窗口和
`RASPI4B_V3D_QUEUE_SELFTEST`/`--v3d-queue-test`。诊断使用 MESA 公开 V3D 4.2
规范确认的三字节 NOP 加单字节 End of Rendering，映射一页只读控制列表并填满
NOP 以满足预读，清理数据缓存后提交并等待一秒上界。失败路径先停 IRQ，执行
GRAFX/ASB reset，确认 queue reset，再恢复 MMU/IRQ/设备快照。原厂 disabled
节点在 firmware/MMIO/清表前 SKIP。配置隔离、默认真机/QEMU 与专用 ARM64
evidence 构建通过；evidence 编入 864 个唯一源文件，ELF/raw SHA-256 为
`a012645a7148330354445529a75644147e78a55358763381c8e616908bfc2fa2` 与
`496d7f018c13a3eb292169753b401e9de0eefa9d1797fc9e76349bd5d33ec303`，
三个 ELF 无未解析符号，默认/QEMU 镜像无 V3D 符号或诊断字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-queue-20261222-arm64`。
尚无真机队列、GPU cache、完成中断或渲染验收；图形命令编码/ABI、完整调度与
视频编解码仍未实现，`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 4.2 GPU 缓存失效：新增默认关闭的
`BCM2711_V3D_CACHE`，只读初始化并检查 L2T flush/写合并空闲；invalidate 在
1000 次有界轮询后写 `L2TFLS|FLM_FLUSH`，再写 texture/data/uniform/instruction
slice 全失效值 `0x0f0f0f0f`，保持 Linux 公开的 V3D 4.2 顺序。缓存失效是动作，
close/recover_close 只排空异步活动，不伪造旧缓存恢复；任何读、等待或写错误
锁存 FAULT。Pi 4B `RASPI4B_V3D_CACHE` 限定 `0xfec04024`/`0xfec04030` 并在
写后 DSB。队列提交必须注入 cache 回调，成功失效后才写队列；失败锁存队列
FAULT 且不置 busy。新增六份 cache 与第九份 queue 反向控制，完整 GPU
ASan/UBSan、配置隔离及默认真机/QEMU/专用 ARM64 evidence 构建通过。evidence
编入 866 个唯一源文件，ELF/raw SHA-256 为
`594bdf3fe5bda9b6f5a925d5040187f71cfb537ab28e3982c20c6aebf3fbc04d` 与
`46afe128b3b4f705f1ae19580f3d5ce199850fca5ae5757e63da217a0673930f`；
三个 ELF 无未解析符号，默认/QEMU 无 V3D 符号或诊断字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-cache-20261222-arm64`。
尚无真机缓存、队列、FRDONE、渲染或媒体验收，`hardware_verified=false`，
全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D TFU/CSD 与缓存写回：队列扩展为 BIN、RENDER、TFU、CSD
四类单作业。TFU 校验输入/可选色度/输出范围的 MMU 映射、宽高、图块格式与
coefficient，按公开顺序写 TFU 寄存器并以 `TFUC` 完成。CSD 校验三维工作组、
shader 低 29 位地址及 uniform 映射，按 `CFG1..6→CFG0` 启动，并在 `CSDDONE`
后执行新增的有界 cache clean（`TMUWCF` → `L2TFLS|FLM_CLEAN`）才发布完成。
Pi 4B 写白名单加入 core0 TFU/CSD 精确窗口并共用 cache 回调。新增 cache clean
及 TFU/CSD 的 ASan/UBSan、故障和恢复测试，累计九份 cache、十三份 queue 反向
控制被拒绝；完整配置隔离及默认真机/QEMU/专用 ARM64 evidence 构建通过。
evidence 编入 866 个唯一源文件，ELF/raw SHA-256 为
`4fafe14200522cb04901875a7ccc3fea4c549320612ecf683924fa8248051ad0` 与
`8879cf09eb8a327e3cd152e388b8bd657dcc89b66fb423bbf4fc5047541a8a91`；
三个 ELF 无未解析符号，默认/QEMU 无 V3D 符号或诊断字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-20261222-arm64`。
尚无真机 TFU/CSD、缓存回写、渲染或媒体验收，`hardware_verified=false`，
全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D TFU/CSD 可执行诊断：`--v3d-queue-test` 在 render 后
运行 4×4 R32F raster→lineartile TFU 拷贝，完成后失效 CPU 缓存并逐字核对 16
个输出字；随后提交单条 QPU `NOP ; NOP ; THRSW` 计算 shader（1×1×1，单线程、
单 segment、propagate-NaN），验证 `CSDDONE` 与随后 cache clean。修正 CSD
`CFG5` 为高 29 位 8 字节对齐地址、低 3 位标志。完整 ASan/UBSan、55 份 V3D
反向控制、配置隔离、默认真机/QEMU 与专用 ARM64 evidence 构建通过；evidence
编入 866 个唯一源文件，ELF/raw SHA-256 为
`c18cc1e48762507790e85cb36bfe90acf8ff8faea946e0c2c2552acd3b068d6c` 与
`13f3be6ce83e9ba3ccf2e8b511d8ee4115bceecaa167fe828c64a1bbfad8ceef`；
三个 ELF 无未解析符号，默认/QEMU 无 V3D 符号或诊断字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-diag-20261222-arm64`。
尚无真机 TFU/CSD 结果；shader 编译、图形命令编码/ABI、rpivid 与全硬件目标
仍未完成，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 只读探测：新增 `BCM2711_RPIVID`、
`RASPI4B_RPIVID_RESOURCES`、`RASPI4B_RPIVID` 与 `--rpivid-test`。资源层验证
启用的 `/scb/codec@7eb10000`、精确 `intc/hevc` 转换窗口、IRQ130 和 firmware
HEVC clock11；探测只在 clock11 前后启用时读取 ICTRL 与 RPI_VERSION，拒绝
全1 bus-fault version，不写硬件。主机 ASan/UBSan、DTB 夹具与当前 Pi 4B DTB、
五份反向控制、配置隔离及默认真机/QEMU/专用 ARM64 evidence 构建通过；evidence
编入 854 个唯一源文件，ELF/raw SHA-256 为
`7140dd9bbb1d2e8dbbc7d45b5bc7a57b2c267eeed64f74275746ecd12081dab5` 与
`f676ead7e22a9ec81cf242b3975df92f6ed84801ec226fc17bb9fab5b6f226ba`。
尚无真机读取、RPiVid IRQ/clock 所有权或 HEVC 解码，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC clock 显式事务：新增 `BCM2711_RPIVID_DEVICE`、
`RASPI4B_RPIVID_DEVICE` 与 `--rpivid-session-test`。state machine 初始化只读，
start claim firmware clock11 owner、按需开启、读身份并复核状态；失败保留所有权
和 FAULT，restore 健康回原状态，recover_close 不重放开启。RPiVid MMIO 仍无写
路径。5 份 device 反向控制、完整媒体/GPU 回归、配置隔离、默认真机/QEMU 及
专用 ARM64 evidence 通过；evidence 编入 856 个唯一源文件，ELF/raw SHA-256 为
`77bcd274312cc0d25ea371144c4bd9ed38c64595ecbd5ff1a23f4f873d2161fd` 与
`bdce541229927e99c8175e56b5c6f3eae7e57f410d240636731c7e44df8ad8cc`。
尚无真机时钟切换或 HEVC 解码，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid 独占 IRQ130：新增 `BCM2711_RPIVID_IRQ`、
`RASPI4B_RPIVID_IRQ` 与 `--rpivid-irq-test`。初始化只读 ICTRL；start 独占
attach IRQ130，按 mask active→W1C clear owned→readback→enable active→readback
→enable GIC 的顺序建立所有权；ISR 只在观察到 owned latch 时清位并保守拒绝
虚假中断，MMIO/回读故障关 GIC、尽力静默并保留 FAULT/attach 供 recover_close。
原生适配限定精确 intc 窗口、clock11 前置启用和 IRQ130；诊断不伪造中断、
不提交 HEVC 作业。六份 IRQ 反向控制、完整媒体/GPU 回归、配置隔离、默认
真机/QEMU 和专用 ARM64 evidence 构建通过；evidence 编入 858 个唯一源文件，
ELF/raw SHA-256 为
`29c0ca36fdb9ac4fd3246adf06fc4cc9c7690469fa5ea2fd50d7fc044ddbc1d6` 与
`b630957f6fd992e28b4cc0f2e59074d25356e197455ad8420aa064768956c2cd`。
尚无真机中断、时钟切换、媒体缓冲或 HEVC 解码验收，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid phase-1 命令与启动控制：新增
`BCM2711_RPIVID_COMMAND`/`BCM2711_RPIVID_PHASE1` 和 Pi 4B 原生适配。
命令构建器生成小端 `(offset,value)` FIFO，只开放 phase-1 标量、probability、
scaling 和 slice-message 窗口；封存时补零 64 字节尾部并 clean cache。启动
控制器验证命令、PU/系数 DMA 区间、步长、高度和 IRQ130 代次，写 PU/系数/
CFNUM 后最后写 CFBASE；轮询要求新 active1 事件和 `CFSTATUS==CFNUM`。
`CFBASE` 前错误可安全恢复，启动尝试后、超时、状态/计数异常保留 busy/FAULT。
`--rpivid-command-test` 只执行命令内存、缓存、规划和 DTB 绑定诊断，不调用
start 或访问 HEVC MMIO。七份 command、七份 phase-1 反向控制、完整媒体/GPU
回归、配置隔离与默认/QEMU/专用 ARM64 构建通过；evidence 编入 858 个唯一源
文件，ELF/raw SHA-256 为
`aa83d4eac5132d1e2143ad60906f56e8715158878d24bd9be8883a7303d0256b` 与
`579501cab89e0415b109fd19b4f5ebfbcb7eabfe517df4886887be429edc3224`。
下一步需要受控真机验证 phase-1 命令/完成中断，并实现实际 HEVC 参数集/切片
解析、缓冲池/帧输出、phase-2 与 V4L2 媒体栈；`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC CABAC 概率初始化：新增
`BCM2711_RPIVID_HEVC_PROB`，实现 I/P/B 与 `cabac_init_flag` 的三表映射、
QP0..51 校验、154 值计算、156 字节补零、39 字小端打包和
`TRANSFER=PROB_BACKUP`。命令缓冲区新增全项地址/容量预检后的批量原子追加；
ENOSPC/EINVAL 不修改既有命令和输出快照。五组完整硬件字向量、两份命令布局、
七份源码突变被主机 ASan/UBSan 验证；完整媒体/GPU 回归、配置隔离及默认/QEMU/
专用 ARM64 构建通过，evidence 编入 859 个唯一源文件，ELF/raw SHA-256 为
`71f86762d7c16cbb94b33f7e206b39feaa8f3f8cb3795cea4de99889eaecc967` 与
`7e5022277e66dd0251336dd077c3a0ad3fe1f1cf4356346735810adfcfefce94`。
后续仍需真机概率表/命令执行、HEVC SPS/PPS/slice 解析、CU/QP 命令生成、
缓冲池、phase-2 帧输出和媒体栈；`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 位流 FIFO 命令：新增
`BCM2711_RPIVID_HEVC_BITSTREAM`，支持直接 38 位 DMA 地址与 64 字节对齐
bounce，校验源 byte_offset/bit_size/长度和地址范围，生成
`BFBASE/BFNUM/BFCONTROL-stop/BFCONTROL-start` 四条原子命令。bounce 逐片按
缓存行推进、尾部清零并先做 cache clean；容量不足或 flush 失败不改变命令或
已用偏移。七份反向控制使 RPiVid 累计 44 份，完整媒体/GPU 回归、配置隔离及
默认/QEMU/专用 ARM64 构建通过；evidence 编入 860 个唯一源文件，ELF/raw
SHA-256 为
`fe067d1f52a6cad0b3267369b7e4ad403b0d96c98073c68f88fea08e8a2e7bc8` 与
`d3d313313d4630f83bb6dfabdee9e9d092b914b12e4004a71226d4ce56697dfb`。
下一步需实现 HEVC SPS/PPS/slice 解析及对应的切片寄存器/消息命令、真实缓冲池、
phase-2 帧输出与媒体栈，并在受控真机执行；`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 基线 SPS 解析：新增 `BCM2711_RPIVID_HEVC_SPS`，
流式去防竞争并严格解析 NAL、PTL/子层、尺寸/裁剪、位深、CTB/TB/层次和关键
标志；缩放表、PCM、参考集、VUI、扩展明确返回 ENOTSUP，失败不发布。固定 27
字节防竞争 NAL 与 profile5/子层/10位/1920x1080 向量、错误/截断/范围测试及
七份反向控制通过，累计 51 份，完整媒体/GPU、配置隔离和默认/QEMU/专用 ARM64
构建通过；evidence 861 个唯一源文件，ELF/raw SHA-256 为
`45105ee2c79b36422eea1e4a09b281691a8924d266d5e5a3f8c224134c2671bd` 与
`875954bf4f04bd226c2dc5a17358a8044ece696346273a6a4a339035cb899d15`。
下一步扩展现有 SPS 可选结构，再实现 PPS、slice header、切片命令、缓冲池和
phase-2，并在受控真机验收；`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 基线 PPS 解析：新增 `BCM2711_RPIVID_HEVC_PPS`，
关联 SPS 校验全部基线 PPS 字段并展开均匀/显式 tile 网格，缩放表/PPS扩展返回
ENOTSUP，失败不发布。7份反向控制使RPiVid累计58份，完整回归、配置隔离和
三组ARM64构建通过；evidence 862个唯一源文件，ELF/raw SHA-256为
`b88b945b2439dcdba95823a64b08722909bc35dcd67e8f5eb289c0d28297ccfc` 与
`315aaabae21b0ad51fa46d73491061946efbc8bb214ceb2b93775c56f37412bc`。
下一步实现 slice header、切片寄存器和消息命令，再接缓冲池/phase-2；
`hardware_verified=false`。

2026-12-23 BCM2711 PWM控制镜像：新增`--pwm-cli`，组合PWM core/resources/bus/clock/
device/board/session/CLI、pinctrl、CPRMAN和firmware，ARM64镜像包含PWM session
控制入口与`pwm status|open|...`命令字符串且零未解析符号；证据ELF/raw为
`d2e763f8decd525387d6e9a0f944abadc21447c88a627b8d2ebde1c6b9531bca` /
`dc1369a533e13535f1fb81b020769b4996e8536a28eeea54fc39039a93bfd228`。
启动不自动开启输出，QEMU拒绝，真机电气输出未验收。

2026-12-23 BCM2711 UART manager启动镜像：新增`--uart-manager-boot`，启用PL011、
RX环、GIC153、CPRMAN、firmware与UART resources/bus/clock/board/manager/boot。
ARM64镜像包含UART manager启动路径和`/dev/ttyS2..5`，零未解析符号；证据
ELF/raw为`ae8775adf53b3b889a8d059783f0de429edc83e95019dfbd1b6aeb1a9af5b8b9` /
`0696afe2e98cfe0eb70f2bc29d490797db09c8b500138e044fb0c2e02210d74a`。
仅注册已启用节点，不配置流或传输，QEMU拒绝，真机未验收。

2026-12-23 BCM2711热保护启动镜像：新增`--thermal-boot`，组合AVS thermal、
monitor、worker、guard、CPU frequency与thermal-frequency boot，ARM64镜像包含
频率/guard启动路径且零未解析符号；证据ELF/raw为
`f0d5a29cda55c9d2576f1ad548762ec9844b5d091db9de8f90ed03b0b56ef21a` /
`ba345dbd4d0392d7ac01d5fda053a0e9f7c7fd962963b87bfa98a36f4bb3ec27`。
启动采用明确1.5/1.0/0.6 GHz档位，QEMU拒绝，真机温升/降频未验收。

2026-12-23 BCM2711 RNG启动镜像：新增`--rng-boot`，启用RNG200 session/random与
ChaCha20，ARM64镜像包含`raspi4b_rng200_random_initialize/register`及
`sinxos_chacha20_block`，包含`/dev/random`、`/dev/urandom`路径且零未解析符号。
B证据ELF/raw为
`a6e0eb42f68629259fa2e7f6f84e4f6ad052659b1d12fcdeb24168ae1e3c962d` /
`9a79d5a1581f1410d51db36b9404a91e2d8c4dfee8da14f480cf3179d08b3997`。
QEMU拒绝，真机熵质量与设备读取未验收。

2026-12-23 BCM2711 I2S启动镜像：新增`--i2s-boot`，启用I2S核心/字符流、
pinctrl、CPRMAN、firmware与board/audio boot，ARM64镜像包含
`raspi4b_i2s_audio_initialize`和`bcm2835_i2s_dev_register`且零未解析符号；证据
ELF/raw为`c8f7e7259b20dc39f6095b148fd6e20d369062277902243e2eea0db0c68f9462` /
`7b607a71d2e977adc973c54ae07d722d2b12fc45cc5ba424e750e0357ecf16e4`。
启动不配置流/不启用PCM时钟，QEMU拒绝，真机未验收。

2026-12-23 BCM2711 SPI启动镜像：新增`--spi-boot`，启用SPI exchange/driver、
master、pinctrl、CPRMAN、firmware与board/node/boot，ARM64镜像包含
`raspi4b_spi_boot_start`和`spi_register`且零未解析符号；证据ELF/raw为
`1135058eca006485fc03afc26fc33b1964f1b32a5d2ee53e7e16fcd2d7f65f21` /
`71b1b7533021897a8985af2eaca27223d0b51d96d152fb4315d3cee0a6f14f50`。
配置隔离确认QEMU拒绝，真机未验收。

2026-12-23 BCM2711 I2C启动镜像：新增`--i2c-boot`，启用BSC master、pinctrl、
CPRMAN、firmware与I2C board/node/boot，ARM64镜像包含`raspi4b_i2c_boot_start`和
`i2c_register`且零未解析符号；B证据ELF/raw为
`566dfd61a2b25fa43927ec66eb2f274487bc85d34f9b0c24c12876ba390507bd` /
`02dbcac4cdf06236bf424134f0525206fee70c6fd1fd804f27e72f44d82f117e`。
配置隔离确认QEMU拒绝，真机未验收。

2026-12-23 BCM2711 RPiVid IDR/RASL状态修正：仅BLA16–18和带重置CRA设置RASL
输出抑制，IDR重置不再遗留错误抑制标志；定向DPB用例确认IDR后的
`suppress_rasl_output=false`。真机未验收。

2026-12-23 BCM2711 RPiVid非参考B显示复制：三表面runner在B提交后通过
`copy_next_output`成功复制槽2非参考B并在成功复制后释放槽，随后P仍按reorder
延迟保留并可被flush取出。定向用例通过，真机未验收。

2026-12-23 BCM2711 RPiVid显示取图复制：DPB新增只读peek选择，runner新增
`copy_next_output`原子执行显示选择、表面复制和输出释放；缓冲不足时保留pending。
P完成后成功按顺序复制槽0 IDR，短缓冲ENOSPC不消费输出，真机未验收。

2026-12-23 BCM2711 RPiVid PCM块下界：SPS现同时校验PCM最小块不小于luma最小
编码块且最大块不超过CTB尺寸；低于最小编码块的非法PCM配置原子拒绝。定向SPS
用例通过，真机未验收。

2026-12-23 BCM2711 RPiVid显示顺序输出复制：复制API从仅当前槽改为任意仍驻留的
DPB表面，允许按take_output顺序读取IDR/B/P；未占用槽仍返回ENODATA。三表面runner
在P完成后验证槽0与槽1均可复制、槽2拒绝，真机未验收。

2026-12-23 BCM2711 RPiVid输出复制API：runner新增DONE态当前槽原始表面复制接口，
校验对象、槽号、CPU地址、尺寸和调用方容量；错误槽返回ENODATA，短缓冲ENOSPC。
三表面runner首图完成后复制12288字节的定向用例通过，真机未验收。

2026-12-23 BCM2711 RPiVid连续CRA语义：重置规则改为IDR/BLA始终重置，CRA仅在
`no_output_of_prior_pics`置位时重置；普通连续CRA保留DPB并正常解析RPS，只有
重置CRA/BLA才设置RASL输出抑制。定向DPB用例覆盖两种CRA，真机未验收。

2026-12-23 BCM2711 RPiVid非IDR I图片路由：IDR/I作业入口接受TRAIL_N/TRAIL_R
I-slice，runner按slice_type=I选择IRAP构造路径，由DPB决定是否重置。60条I作业
定向用例通过；真机未验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid RASL隐藏输出：CRA/BLA重置后DPB记录RASL输出抑制状态，
NAL8/9仍可解码和保留参考但不进入显示队列；首个后续TRAIL清除抑制。P/B作业与
phase-2接受RASL N/R，定向DPB用例验证隐藏RASL不被take_output返回。真机未验收，
`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid runner IRAP路由修正：`prepare_frame`不再只把IDR交给
IRAP I作业，而是把SPS 16..21的CRA/BLA统一路由；三表面runner用CRA首图完成
60条phase-1和80写phase-2后，后续P/B仍按DPB顺序运行。定向runner用例通过，
RASL与真机未验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid只读字符设备：新增默认关闭的`BCM2711_RPIVID_DEV`与
`RASPI4B_RPIVID_DEV`，注册`/dev/rpivid0`，每次读取返回二进制顺序/时钟探测记录；
设备不claim clock、不挂IRQ、不分配DMA或启动解码。主机验证只读门禁、分次读取、
探测失败不发布、打开期间拒绝注销及正常关闭。应用侧ARM64专用构建与真机未验收。

2026-12-23 BCM2711 RPiVid IRAP随机接入入口：CRA与BLA I-slice在DPB作为重置点，
独立入口无历史TID0时以POC LSB建立当前POC，清除旧DPB后提交当前参考；IDR作业与
phase-2接受SPS 16..21的I-slice，PCM/缩放不再在phase-2被二次拒绝。定向CRA DPB
用例通过；RASL隐藏输出与真机仍未实现，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid POC LSB宽度修正：slice与DPB从错误的12位上限放宽到
SPS允许的16位，60000 POC LSB解析用例通过；真机未验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid HEVC PCM配置：SPS解析亮/色PCM位深、最小/最大块尺寸
与环路滤波禁用；所有IDR/P/B及当前多slice构造器按实际PCM字段编码SPS1低16位，
不再硬编码8位/3→3尺寸。定向SPS与IDR作业验证通过，真机未验收，
`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid IDR多slice缩放命令：WPP与tile多slice图片在第一片
PPS后仅注入一次1016条缩放写，后续slice不重复；命令计数与容量检查同步增加1016，
两片WPP回归命令数152→1168。P/B的WPP/tile仍拒绝缩放，真机未验收，
`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid单-slice IDR tile/WPP缩放命令：两条路径在首批SPS/PPS后
插入1016条缩放写并同步命令计数；单tile/单行检查均得到1076条。多slice图片及P/B
WPP/tile仍拒绝缩放，真机未验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid HEVC单-slice IDR缩放因子命令：按Pi Linux RPiVid布局把
码流对角线扫描还原为4×4/8×8栅格，并展开16×16/32×32与DC，依次生成0x2000起
1016条32位寄存器写。IDR命令计数由60增至1076；缩放命令位于PPS之后、SLICESTART
之前，uniform矩阵与DC在首字/16×16/32×32边界校验。P/B与WPP/tile路径仍显式拒绝，
因此该能力只覆盖单-slice无WPP/tile IDR，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid 基线 IDR phase-1 作业：新增
`BCM2711_RPIVID_HEVC_IDR_JOB`，生成固定60条SPS/PPS/slice/概率/位流/entry/
status命令，支持8/10位4:2:0单片单tile且关闭WPP/缩放/PCM；不支持和DMA/flush
失败在提交前收敛为原子拒绝。7份反向控制使RPiVid累计72份，完整回归、配置隔离
和三组ARM64构建通过；evidence 864个唯一源文件，ELF/raw SHA-256为
`eeacf1462bf706126ff8ec153aad08ab0fa1f79e5e0fdbb296ffc93facb1cf99` 与
`47e0ade2fe1af491c2cdc5a23b66486d1e1dfb50a00d42e071fa247b801c7387`。下一步
接入真实缓冲分配/输出平面与phase-1提交/phase-2完成后验收。

2026-12-22 BCM2711 RPiVid phase-2控制：新增核心和Pi4B原生适配，验证输出/
辅助表面并生成80条直接写序列，最后NUMROWS启动并以新active2 IRQ判完成；启动前
可恢复、启动后/超时保留FAULT。7份反向控制使RPiVid累计79份，完整回归、配置隔离
和ARM64构建通过；evidence 866个唯一源文件，ELF/raw SHA-256为
`93e32ff86dbbbd44adbaff6643873737f6380c2c672ec73832062de639c3417a` 与
`07069817ec1319709b68ce31989ef6cd6a5427950a79d550894ddb6c89784b67`。
下一步连接真实DMA分配、phase1→phase2作业状态机和受控真机验收。

2026-12-22 BCM2711 RPiVid DMA工作区：新增核心与Pi4B kmm_memalign适配，管理
命令/PU/系数/位流/输出/辅助六区，完成尺寸与38位地址校验、清零、缓存丢弃、
失败回滚、显式释放和输出invalidate。7份反向控制使RPiVid累计86份，完整回归、
配置隔离和ARM64构建通过；evidence 868个唯一源文件，ELF/raw SHA-256为
`03106d742287d48b65ca95322a736f41b019a84504284e3665d27ab078eb8a69` 与
`dca97fa33739a86e33c030ab80d55865769252bb3ec72052ed2f6d05811cb750`。
下一步连接工作区到phase1→phase2完整作业状态机，并准备安全真机码流验收。

2026-12-22 BCM2711 RPiVid作业状态机：新增runner绑定工作区、phase1与phase2，
prepare生成完整计划且不写硬件，submit后按新active1→phase2→新active2→invalidate
推进，错误/超时保留FAULT。7份反向控制使RPiVid累计93份，完整回归、配置隔离和
ARM64构建通过；evidence 869个唯一源文件，ELF/raw SHA-256为
`48637ca293cbe96823b506f51c80e5a75c8cc5c04339ef625a1b4ae594e2b0f4` 与
`13b396fccd45e9b18e6b447b382306d9b8e93d9615e2e11105ffc99fef38b341`。下一步
准备已知有效HEVC码流与受控overlay真机验收。

2026-12-22 BCM2711 RPiVid真实x265 IDR夹具：固定105字节64x64码流，SHA-256
`0ce12ee7c78c838b4d695c55ea5e01e6b98c2fee69d226a8a4b456df7e57b84a`；
补全SPS VUI/HRD并修正PPS去块覆盖语义，真实NAL贯通解析/60条phase-1命令/
80写phase-2计划。3份VUI反向控制使RPiVid累计96份，完整回归、配置隔离与
ARM64构建通过；evidence 869个唯一源文件，ELF/raw SHA-256为
`b6c82bc8c2e5a9c43b7ccc78d263f4c7e7b8110b16e07017b55b6493eb36f089` 与
`4debc3ab5bd89a214bd3bdb6fa2a326c855d3da57caeca033f7fc2e5872a9c95`。下一步
把该夹具接入受控真机runner提交，并保存输出帧与冷启动恢复证据。

2026-12-22 BCM2711 RPiVid受控真机解码诊断：新增 `--rpivid-decode-test`专属
镜像，内嵌105字节x265 IDR，组装clock/IRQ/DMA/phase1/phase2 runner，以15秒PM
看门狗保护提交和2秒轮询，核对COL128黑帧并正常恢复；无法确认停止则保留内存/
看门狗等待复位。decode evidence 874个唯一源文件，ELF/raw SHA-256为
`d7aa3615677cc8999cf559736b1d702598a5ac0bb0c455829bda9090e3059adb` 与
`6e8c5730919535796317d8d9349d27ffb9e077c8fb039c7f59c254a202aeea44`。
下一步是在受控Pi 4B/overlay上运行该镜像，记录`RPIVIDDECODETEST`、实际输出
哈希及看门狗恢复结果，再扩展到非IDR、tiles/WPP、参考帧和媒体栈。

2026-12-22 BCM2711 RPiVid IDR slice header：新增 `BCM2711_RPIVID_HEVC_SLICE`，
校验首片 IDR I-slice、SPS/PPS 关联、SAO/QP/去块/entry point/字节对齐并输出
slice data 偏移；其他 slice 类型和扩展显式拒绝。7份反向控制使 RPiVid 累计65
份，完整回归、配置隔离与三组ARM64构建通过；evidence 863个唯一源文件，
ELF/raw SHA-256为
`5ed1c84362a7db0f35ab9bd82050400c768cef4498b5bd167c11b2dd55bddb24` 与
`563a85b1590edb6cab5b7e4fb27b511b7551e1ed349eaf5ed2637abcfc7701b3`。下一步把
SPS/PPS/slice 转成真实 RPiVid 切片命令、缓冲和 phase-2 作业；
`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC WPP 行级作业：`BCM2711_RPIVID_HEVC_IDR_JOB`
新增精确命令计数和最多17个CTB行的波前序列，保留无WPP的60条基线；行间按
Linux顺序生成STATUS/PROB_BACKUP/MODE/CONTROL暂停、PROB_RELOAD、带行位移的
TILEEND、逐行SLICE/QP/MODE/CONTROL，末行暂停后写最终STATUS。256x256、CTB64、
4列4行WPP真实x265夹具生成100条命令，并验证非对齐末行高度、17行上限和缺失
entry point offsets拒绝；phase-2复用`NUMROWS`，runner按动态命令数校验容量。
固定139字节夹具SHA-256为
`f961c51a118837ae4e81f4690e1368ac69156c93be9812a83a6387c6a6a3c888`。7份WPP
反向控制使RPiVid累计103份；完整媒体/GPU/配置/冒烟回归、命令/解码/默认/QEMU
四组ARM64构建通过。命令image 869个唯一源文件，ELF/raw SHA-256为
`4b8a7bab3c1cadbea59cbb603cb8f4f117578854a9d9156fa1849c646893cb0d` 与
`e666e38874763ab87367a68db3389d43668f554ff812e6be6504dd2fe92bb686`；
解码image 874个唯一源文件，ELF/raw SHA-256为
`f40e8eeb318a5f7c02f35d4b072031f017eba974a4cfcd5749e88800147b8af8` 与
`49fd2258e0d520dae6bc6ee11c9534c9c9976bcfaf1c39ff1e83e979fdaf7dd4`；
默认真机/QEMU各834个唯一源文件且无RPiVid符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-wpp-20261222-arm64`。
下一步在受控overlay上先执行既有无WPP诊断，再扩展为多行WPP真机影像与输出
哈希验收；WPP尚无真机运行结果，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC平面tile网格作业：同一IDR构造器接受PPS展开的
tile网格，校验各列/行非零且和等于图像CTB尺寸，按raster顺序生成整幅单slice
命令。一个tile保持60条，每增加一个tile追加STATUS、PROB_RELOAD、TILESTART、
TILEEND、SLICE、QP、MODE、CONTROL 8条，2×2网格输出84条；TILEEND/TILESTART/
CONTROL携带完整CTB坐标，MODE在0xffff基础上逐tile标记图像右/下边界，SLICE仅
在最右/最下tile使用非对齐余宽高。tile与WPP同时启用、网格和不为图像尺寸、
缺失tile entry point offsets均在写命令前拒绝；phase-2不设独立tile寄存器，
继续由NUMROWS描述CTB行数。Kvazaar 2.3.2（commit
`e5f407fb94639e54ad9be62013d692dd0445fbbf`）生成的351字节512×256、CTB64、
2×2均匀tile IDR夹具SHA-256为
`c1dd21728792db406158bf860c3711b78b39c068f74655b8410e1d6712878386`；测试
覆盖500×200非均匀网格的末tile宽度52/高度8。8份tile反向控制使RPiVid累计
111份，完整媒体/GPU/配置/冒烟回归及四组ARM64构建通过；命令869源文件
ELF/raw SHA-256为
`bbc05f3cff328f2e28457ce4ed18321f9684f4c24af0e339fbbe77eea02f2567` 与
`324794e0ff57847ab356c6d047bb7fc5a99bed6daa6e586a1ae88c05241d7121`；解码
874源文件为
`4d7435307a5905517af2af1a5a3798034572b31d77e631fcbed7ef3e8ba4a1c8` 与
`ae667721d5b519844455bbd94d521c646875896f0d64800d588a6a2b7773b101`；
默认真机/QEMU各834源文件且无RPiVid符号，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-20261222-arm64`。
下一步接入受控overlay真机验证并把同一网格能力扩展到多slice/非IDR；tile尚无
真机运行结果，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC多slice WPP作业：slice解析器接受非首独立IDR
I-slice，读取IRAP no_output位、可选dependent flag和固定宽度
`slice_segment_address`，拒绝dependent、零地址和越界地址。新增picture计数/
追加API接受1..17个按CTB行对齐且地址递增的独立slice，逐片验证entry points等于
本片行数减一，并在任何命令或bounce游标变化前预检全部NAL、直接DMA或bounce
范围与总容量。命令按Linux `wpp_end_previous_slice`/`wpp_decode_slice`顺序：
后一片前补齐前片行项、最终pause（宽度>2）及前片STATUS；每片写位流4条、概率
40条、带`slice-id<<8`的slice消息块、SPS0/SPS1/PPS/SLICESTART及15条初始WPP
项。最后一片补齐余下行、pause并写图像末状态；晚期flush/append失败回滚已发布
命令数和bounce游标。runner新增`prepare_picture`接入同一phase1→phase2状态机。
x265 WPP+`slices=2`的159字节256×256夹具两个IDR_N_LP地址为0/8、各1个entry
point，SHA-256为
`dde8af419b3aaa7709753647070ba89de6202aa9dbc1638044934c77ece4c538`，精确生成
152条命令。新增13份解析/构造反向控制使RPiVid累计124份；完整媒体/GPU/配置/
冒烟回归和四组ARM64构建通过。命令869源文件ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码
874源文件为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；
默认真机/QEMU各834源文件且无RPiVid符号，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-multislice-20261222-arm64`。
下一步扩展tile多slice、任意CTB起点及非IDR/参考帧；多slice仍无真机运行结果，
`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC tile多slice作业：picture API在tiles启用且WPP关闭
时把固定宽度`slice_segment_address`映射回PPS tile列/行网格，要求slice从有序
tile原点开始并覆盖一个或多个完整tile，最多17个slice且每片entry points等于
tile数减一。S个slice、T个tile需要`60*S+8*(T-S)`条phase-1命令：每片重复
位流、概率、带slice-id消息、SPS/PPS/起始tile和初始entry；片内额外tile追加
STATUS(2)/PROB_RELOAD及下一tile坐标与状态，跨slice边界写前tile末STATUS(1)，
末片写图像末状态；QP/SAO按所属slice绑定。Kvazaar 2.3.2生成372字节512×256、
CTB64、2×2均匀tile的`--slices tiles` IDR夹具，四个地址0/4/16/20、各0个entry
offset，SHA-256为
`7c00b35eca4bcdfc0d52919ef131b0ec9e6fd77c9c808bb8c04ee9b3d6b8694d`，精确规划
240条命令；另一个每片2 tile的136条向量验证tile步进status/reload/坐标和
boundary status。9份tile-picture反向控制使RPiVid累计133份；完整媒体/GPU/配置/
冒烟回归和四组ARM64构建通过。命令869源文件ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码
874源文件为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；
默认真机/QEMU各834源文件且无RPiVid符号，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-multislice-20261222-arm64`。
下一步扩展tile内部任意CTB起点及非IDR/参考帧；tile多slice尚无真机运行结果，
`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC dependent WPP：slice解析记录dependent flag，
解析IRAP no-output、PPS id、固定地址、entry points和字节对齐；画面构造器允许
PPS开启dependent且首片独立后的单行dependent链，逐片继承前独立片的QP/SAO/
去块/消息与SLICESTART。宽度>1时dependent片不重写40字概率，只发一条
`PROB_RELOAD`；初始entry写本行TILEEND/CONTROL、省略BEGINTILEEND，每片19条而非
59条。Kvazaar 2.3.2 `--slices wpp`的332字节256×256夹具首片独立地址0/3个全局
entry offsets，后三片dependent地址4/8/12/0 entry offset，SHA-256为
`302d36d8e3e5fe85ee75d094218caf7cdaa6951431b3c055b81bc9fe467bd7c3`，生成
136条命令。8份dependent反向控制使RPiVid累计141份；完整媒体/GPU/配置/冒烟
回归和四组ARM64构建通过。命令869源文件ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码
874源文件为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；
默认真机/QEMU各834源文件且无RPiVid符号，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-wpp-20261222-arm64`。
下一步扩展dependent tile及非IDR/参考帧；dependent WPP尚无真机运行结果，
`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid dependent-WPP真机诊断：新增
`--rpivid-dependent-decode-test`专用镜像，原60条诊断保持不变；新镜像使用2048字节
命令区和332字节夹具提交136条多slice作业，保留15秒PM看门狗、2秒轮询及恢复
路径，验证首个64×256 COL128列的16384个Y=16/8192个C=128，输出
`RPIVIDDEPDECODETEST`。配置隔离与QEMU拒绝通过；dependent/command/默认真机/
QEMU分别874/869/834/834源文件，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-decode-20261222-arm64`。
下一步在受控Pi 4B/overlay执行并保存串口、看门狗及输出帧证据；尚未上板，
`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid tile多slice真机诊断：新增
`--rpivid-tile-decode-test`，以2048字节命令区提交372字节四slice tile夹具的
240条作业，保留15秒PM看门狗、2秒轮询、恢复和首个64×256 COL128列样本校验，
输出`RPIVIDTILEDECODETEST`。配置隔离、QEMU拒绝及tile/command/默认真机/QEMU
四组ARM64构建通过（874/869/834/834源文件，四ELF无未解析符号）。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-decode-20261222-arm64`。
下一步在受控overlay执行并保存串口、看门狗及输出；尚未上板，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid dependent tile：允许dependent slice在同一tile内继续，
继承前片寄存器，无概率/QP/BEGINTILEEND，CONTROL为实际CTB，跨dependent边界STATUS
为前一CTB。新增102条合成验证向量；7份反向控制使RPiVid累计148份，完整媒体回归
与四组ARM64构建通过，命令/解码符号181/228，默认零RPiVid符号，四ELF无未解析
符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-tile-20261222-arm64`。
仍无真机结果，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid tile内独立起点：允许独立slice在同一tile内后续CTB起始，
完整重载概率/寄存器，SLICESTART和CONTROL使用实际坐标，边界STATUS为前一CTB；
同一tile后一独立片验证单tile段，tile步进按独立起始tile去重。两独立片同tile
向量144条，完整媒体回归和四组ARM64构建通过，默认零RPiVid符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-inner-start-20261222-arm64`。
仍需非IDR/参考帧与真机验收，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC SPS显式RPS：解析最多16套显式short-term RPS，
保存负/正POC列表和used flags，预测型/long-term保持ENOTSUP。3份反向控制使
RPiVid累计151份，完整媒体回归和四组ARM64构建通过。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-sps-rps-20261222-arm64`；
下一步接slice-local RPS和P-slice，真机未验收，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC I/P slice头：除IDR I-slice外，定义的VCL NAL
现在可严格解析非IDR POC、SPS选择或切片内显式short-term RPS、temporal MVP及
P-slice活动L0参考数、列表修改位、CABAC init、collocated索引、完整加权预测表
和merge候选数。B-slice、预测RPS、long-term、真实列表修改、保留NAL类型及
不支持的扩展继续原子拒绝；硬件作业保持IDR-only，参考面/DPB和P/B命令尚未
实现。新增116字节64×64 x265双帧夹具SHA-256
`1f0e90e3d7ca04b585b1e37834a7a700cb7a3180495995be39e55ba26be116d3`，
真实TRAIL_R P片确认POC=1、负向RPS -1、temporal MVP、collocated L0、权重分母
7/−1及merge语法。10份新增反向控制使RPiVid累计161份；完整媒体/GPU/配置/
冒烟回归通过。四组ARM64 evidence中命令869源文件ELF/raw为
`4534601f21bc562a7f2de0def423acad98459131e4b947f7dcfe81252ce06815` /
`6e33de416577a89a922f1d40e0150d3c9b73341e718812825ff78ce0021b53ba`，
解码874源文件为
`a0ebd1a57f3146675595f58f27fc4836ef910df40607329113ed11e572911ae5` /
`d577512d40897a680ac851d003d3e283296300748b1572461972a7f174a66297`；
命令/解码RPiVid符号189/236，默认硬件/QEMU各834源文件且零符号，四ELF无
未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-slice-20261222-arm64`。
尚未在真机提交非IDR或P帧，`hardware_verified=false`；下一步实现参考面存储、
DPB选择与P/B硬件作业。


2026-12-22 BCM2711 RPiVid HEVC DPB与P参考规划：新增1..16槽固定表面池，校验地址/大小/aux
互不重叠，派生带MSB回绕的完整POC，按完整POC匹配显式short-term RPS，构造负向在前
的L0顺序、no_backward_prediction、collocated L0及aux、复用槽与generation原子提交；
输出释放保留仍被引用的槽，IDR no-output清空旧输出，缺参考/满池/旧计划均不改状态。
新增真实x265 P基线作业：11条slice消息、68条phase-1命令，编码DPB槽、参考POC、
加权分母/派生权重与裁剪后的chroma偏移；关闭加权时为5条消息/62条命令。phase-2
新增16槽参考映射与完整CURRPOC/collocated aux，真实P规划为80条寄存器写并保留
原IDR API。18份反向控制使RPiVid累计179份；媒体/GPU/配置/冒烟回归通过。四组
ARM64 evidence中命令870源文件ELF/raw为
`75a0e99c6a5bebefd5aec806c5c7866549164b1413abf9e58903b6bdba546938` /
`1344bb4c419c6acd65a8549760b2826e48339f550c4bf27f50df6b6d3f92aaed`，
解码875源文件为
`907d97b0bc74c9e0282debc7906dc1336b69a893a0049395064f77df7af0c491` /
`bba94516bf41484ca8d0dd4db91ee83088fbf97279035971318f2a53452710b6`；
命令/解码RPiVid符号210/257，默认硬件/QEMU各834源文件且零符号，四ELF无未解析
符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dpb-p-20261222-arm64`。
job runner尚无多表面工作区并保持IDR-only，显示重排和B-slice未实现，真机未执行，
`hardware_verified=false`；下一步把DPB表面池接入runner和板级缓冲。


2026-12-22 BCM2711 RPiVid多表面runner：buffer配置支持1..16输出槽，槽0兼容原output/aux，
额外Y/aux独立64字节对齐分配、清零、cache discard、槽级失效及完整失败回滚/释放。
新增DPB绑定runner初始化与frame准备：先按DPB选择槽和引用，再构造IDR/P phase-1、
参考感知phase-2；prepare/submit/phase1完成均不提交DPB，只有phase2完成且失效
对应输出/aux表面后才原子提交，准备失败、提交失败、超时/关闭均不污染DPB。真实
x265双帧流完成IDR槽0的60条phase-1+80写phase-2，再完成P槽1的68条phase-1+
80写phase-2，核对槽0参考地址、完整POC=1、当前MVBASE与collocated COLBASE。
4份buffer及4份P-runner反向控制使RPiVid累计187份；媒体/GPU/配置/冒烟回归通过。
四组ARM64 evidence中命令870源文件ELF/raw为
`48174e1863d0fc5271ac6674eb192cd25706227c0a62551959f47a029915b820` /
`7a56d3ab1f00163fe999870399d697a7def8f94fc05b479ea5d4872cedfd52b4`，
解码875源文件为
`9f535a6f653bab17081576067391618e98808073ab9c2b540826d2eda3c31947` /
`7675ae310db40d9dc0c052ebd5934aeb3ffccbc0c953b8e946d0f6b3bd26fc7f`；
命令/解码RPiVid符号218/265，默认真机/QEMU各834源文件且零符号，四ELF无未解析
符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-runner-20261222-arm64`。
尚无为P帧分配两表面并上板执行的Pi 4B诊断，显示重排/B-slice仍未实现，
`hardware_verified=false`；下一步新增受控双表面IDR→P真机诊断并执行。


2026-12-22 BCM2711 RPiVid双表面IDR→P诊断：新增`--rpivid-p-decode-test`与
`RASPI4B_RPIVID_P_DECODE_SELFTEST`，只进入真机专用ARM64镜像并拒绝QEMU/普通镜像。
镜像内嵌116字节x265双帧夹具，分配两套Y/aux内核堆DMA表面，以同一DPB依次提交
IDR槽0（60条phase-1/80写phase-2，generation 1）与引用槽0的P槽1（68条/
80写，generation 2）；完成后分别校验两个64×64黑帧并复核槽0参考输出未被覆盖。
15秒PM看门狗覆盖两个作业，每个2秒有界轮询；正常恢复runner/phase/六个基础
缓冲之外的额外两表面/IRQ/clock/看门狗，无法确认停机则保留DMA和看门狗等待复位。
配置隔离、P专用/命令/IDR诊断/默认真机/QEMU五组ARM64构建通过：P专用875源文件
ELF/raw为`264f9122f9d95ea96806f37d785120c51067304004fcc8712732d42c6ca4a518` /
`957ea417a31a65a95d478dbe627f7b2fb15b7be1f06b3a38e53dd0538072bd30`，
RPiVid符号266；命令870源文件218符号，IDR诊断875源文件265符号，默认真机/QEMU
各834源文件且零符号，五ELF均无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-decode-20261222-arm64`。
反向控制维持187份；尚未上板运行该诊断，真实P帧输出仍待验收，
`hardware_verified=false`。下一步在受控Pi 4B/overlay执行并保存串口、看门狗和
两槽输出证据，再处理B-slice与显示重排。


2026-12-22 BCM2711 RPiVid HEVC B-slice头：slice解析新增B类型，完整解析L0/L1活动参考
覆盖、mvd_l1_zero、双向列表修改位、B collocated_from_l0选择、所选列表collocated索引、
共享denominator的L0/L1加权预测表、合并候选及公共SAO/QP/去块。非双向weighted_pred
不误用于隐藏B表；L0/L1任一实际列表修改、越界参考/权重/collocated、long-term与IRAP B
保持原子拒绝。133字节x265三帧夹具SHA-256
`860762283ef88284d018900b7cef84bed313cbeb9efadca17eb9a81d4e0bc795`验证
IDR(0)→P(2)→B(1)：B的局部RPS -1/+1均used、L1 collocated、mvd_l1_zero=0及双向
权重分母7/−1。6份新增反向控制使RPiVid累计193份；完整媒体/GPU/配置/冒烟回归通过。
五组ARM64 evidence中命令870源文件ELF/raw为
`4df058b1b48d8572f263214a22feefd80457f5f40a7ec4bc98ed2af9d0c09984` /
`feca85217b132ad7379ffa0cb44a326d1fa2774618d83ace6a3f099e8e049108`，
解码875源文件为
`d866d5ec4b1a03e021978edb8d4a3fc0ceec47cb75f476cd668f4c52bf664dac` /
`1e72b483e524297bbb8db0b476cb8d1e7046948e21bf84c8d3ea17c7aaf7f15b`；
P专用875源文件且RPiVid符号268，命令/IDR诊断符号220/267，默认真机/QEMU各834
源文件且零符号，五ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-slice-20261222-arm64`。
DPB/P作业/phase-2仍拒绝B，尚未实现L1列表构造、参考排序和显示重排，真机未执行，
`hardware_verified=false`；下一步实现B的L1 DPB选择与硬件消息规划。


2026-12-22 BCM2711 RPiVid HEVC B DPB与硬件规划：DPB新增初始L0（过去used→未来）与
L1（未来→过去used）列表，同时检查两列表生成no_backward_prediction，并按B的
collocated_from_l0从对应列表解析槽和aux；提交校验L1引用，保留RPS参考，非参考
TRAIL_N B完成后释放输出即可清槽。Linux RPiVid B消息选择type3、L0/L1数量、merge、
no_backward和collocated位，依次编码L0/L1槽号、完整参考POC及各自权重/偏移，最终
输出filter/QP；B slice寄存器同时携带L0/L1活动数和mvd_l1_zero。真实133字节x265
IDR(0)→P(2)→B(1)夹具生成19条消息/76条phase-1命令，phase-2为80写并映射槽0/1
参考、完整POC=1、槽2 MVBASE及L1 collocated槽1 COLBASE，runner完成事务后提交
DPB generation。9份新增DPB/job/phase-2/runner反向控制使RPiVid累计202份；完整
媒体/GPU/配置/冒烟回归通过。五组ARM64 evidence中命令870源文件ELF/raw为
`0d28f5bea5c3cdaf3f366824632083d6e6df1572f8c7e0d2d0edc018dd85347c` /
`e6fb2ce6462d8cdd4f24e21c706e4b9bd98410de5add10cdb1c7f23838d82dae`，
解码875源文件为
`190641bd0a48bb4f3771e244eaa1b564ae1f1a61a166f41f2e8abd1ae4e25921` /
`3ff583c152a20270d198b56a117aa77861ec648b303d550301f5eaed192f6d11`；
P专用875源文件且RPiVid符号273，命令/IDR诊断225/272，默认真机/QEMU各834源文件
且零符号，五ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-job-20261222-arm64`。
显示重排、B专用真机诊断和真实B输出仍未实现，`hardware_verified=false`；下一步
加入按POC输出队列/显示重排并构建三表面IDR→P→B专用诊断。


2026-12-22 BCM2711 RPiVid HEVC显示重排：DPB计划保存当前temporal sublayer的
`max_num_reorder_pics`，提交时更新重排延迟；新增take_output只在待输出数超过延迟后
按最小display epoch、再按最小POC取图，消费输出时仅清pending并保留仍被引用表面。
IDR重置递增epoch，旧序列待输出先于新序列；flush_output提供显式流末排空。真实
IDR(0)→P(2)→B(1)验证IDR提交后暂不输出、P后输出IDR、B后先输出B再保留P，最后
flush输出P，显示顺序IDR(0)→B(1)→P(2)，非参考B释放后槽2可复用。runner在P/B
完成事务后通过同一API取显示序列。3份阈值/POC排序/flush反向控制使RPiVid累计
205份；完整媒体/GPU/配置/冒烟回归通过。五组ARM64 evidence中命令870源文件
ELF/raw为`0ed0994a902105d8ef56f9ee7ca5619d38333647e422500bb279f0d228f0d405` /
`ad3be5f305ecfbf2e56b63d97954e34a44767713b28ac7e6ed5fb19ce33e531e`，
解码875源文件为
`654271f4413f7c6716648ea7e278103bc3ecc8e53116179d1698904bd34ab60f` /
`bdfc9e2f829d64a9411f4b7490eadd09f3bcab8c4207dc7e31813984d66e133c`；
P专用875源文件且RPiVid符号276，命令/IDR诊断228/275，默认真机/QEMU各834源文件
且零符号，五ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-reorder-20261222-arm64`。
尚无三表面IDR→P→B专用Pi 4B诊断或真实输出验收，`hardware_verified=false`；
下一步新增B专用诊断并执行受控真机验收。

2026-12-22 BCM2711 RPiVid三表面IDR→P→B诊断：新增`--rpivid-b-decode-test`与
`RASPI4B_RPIVID_B_DECODE_SELFTEST`，只进入真机专用ARM64镜像并拒绝QEMU/普通镜像。
镜像内嵌133字节x265三帧夹具（SHA-256
`860762283ef88284d018900b7cef84bed313cbeb9efadca17eb9a81d4e0bc795`），为同一DPB
分配三套Y/aux连续DMA表面，依次提交IDR槽0（POC0、60条phase-1）、引用槽0的
P槽1（POC2、68条）和非参考B槽2（POC1、76条），每个作业均为80写phase-2。
诊断检查IDR后暂不输出、P后输出槽0、B后先输出槽2并由flush输出槽1，要求显示顺序
严格为0→2→1；B完成后还重新校验槽0/1/2的三个64×64黑帧及参考面保留。15秒PM
看门狗覆盖三个各2秒有界轮询作业；正常恢复runner/phase/额外表面/IRQ/clock/看门狗，
任何不确定busy状态保留DMA与看门狗等待复位。

配置隔离、B专用/命令/IDR/P专用/默认真机/QEMU六组ARM64 evidence通过，源文件数/
RPiVid符号数/ELF SHA-256/raw SHA-256分别为：B专用875/277/
`26aba8fbea363ed6e2e2ed379341a4ac9263c65f756c75e1f4807a15d4d27db9` /
`8380ace5d64a53186c75282f40af1848121a54c789f6e908fdf2f505b6513a6f`；P专用
875/276/`7a482fc80e493ef69108c6b458ccfe7a1afd67dc985008e83b4b195e63ed2499` /
`f411f0bb397f5e5c76d4fd982d19046275b03fc76b26db1b365238e7c598c05f`；命令
870/228/`19184c4ba5f5b969861d6703a55add42871e127d1fa61fde9095df7b32e747fc` /
`0a712206f543998645ee9b0ee541233abb7e2adf7c7fa08a7a2cabbb9cef4664`；IDR诊断
875/275/`4dbcb13c5b18600fff340f3f607b6e44fb5430f845403c4c169e7a02d30e19cc` /
`c63fd4d330341485a6f450795c44565781d648a1e49cd8886f7eb430137f96db`；默认
真机/QEMU均834源文件、零RPiVid符号，ELF SHA-256/raw SHA-256分别为
`8f6b7ffdb1a3fcbf52c9b250d52decac07538a8962d1d1822e63ef24ec186816` /
`ba47c8f6dc722100fad2de6477e0621ab327313ec2f852589cc5cdcf6a3a5596` 与
`f80b4311e5cef2c00766103278d89583482014b73c91140bb79042bfcbf1668c` /
`8ef8d3cdfb6a790bee5d2c1b08b82e01c167b74f77d7874ecca3e20882a1d4f2`。六个ELF
均无未解析符号，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-decode-20261222-arm64`。
本阶段尚未在Pi 4B执行该诊断，真实P/B帧输出仍待验收，`hardware_verified=false`；
下一步在受控overlay运行并保存串口、看门狗与三表面输出证据，再继续补齐剩余媒体/
图形和板载外设支持。

2026-12-22 BCM2711 RPiVid HEVC参考列表重排：P/B slice解析按
`CeilLog2(NumPicTotalCurr)`固定宽度读取`list_entry_l0`/`list_entry_l1`，两列表
独立携带修改标志，完整校验条目小于已使用RPS图数；截断、错误宽度、越界条目及
B L1缺项均不发布结果。DPB先生成L0负向在前、L1正向在前的临时列表，再按显式
条目直接映射槽；`no_backward_prediction`和collocated列表/索引改用最终列表，
phase-1作业因此把重排后的槽号、完整POC与同位置权重/偏移一起写入消息。

ASan/UBSan新增P/B固定宽度解析、3参考条目边界、独立L0/L1标志、P/B重排、
collocated选择、DPB非法条目及双参考加权B的92条命令槽位/POC/权重顺序验证。
9份新反向控制替换2份过期拒绝控制，RPiVid累计212份；完整媒体/GPU/配置/冒烟
回归通过。六组ARM64 evidence均无未解析符号：
B诊断875源文件/279个RPiVid符号，ELF/raw为
`f0c456d262e79c850f7bc2eefa3d2273c8c442e41b9c0c3ce4014c1742baa2ba` /
`7ed1c81f78b0d4c3b4365dd6ee4867878f57bcd28b9be24bf91849f31240426f`；P诊断
875/278（`a94f9ac12cd19e0778d63223e37a2b566e9a47d6b9ea82b23781c3f657bc759a` /
`269b0b8f36a7635da48550e608e4483f985f152ce48b394191311df0795074f5`）；命令
870/230（`1590b1dd9db80feb910f81df1033d5f2ef1a316f6d2eca8cf229948ff34622d8` /
`e88eddfdc01e85bea249151528bd3ce282b7ea6d3099395acbea2075825e3243`）；IDR
诊断875/277（`688995960c6b0a9ab76af8e166abebc997dff3ab4e1b3828b1cce443dcf69b02` /
`4d24f1691b922cb43387364e81bb392901be921dc9c099facbb37bc077e93c5d`）；默认
真机/QEMU各834源文件、零RPiVid符号（ELF/raw分别为
`3b9842320abfeef8d92490999c6ddd178ca4fbae74152c06dbb7d2e135c204aa` /
`d3681255ea6554c4da37ebad47978cd97e54938f13bbcbcba87d6e723afe70dc` 与
`46225fe848e8d2f2af9ad689214b2bbe4d7113db36a07406622f770e991b00fb` /
`3775e14fa11c822345fd9384de5a5a70a20c18c1900fb0969d63318952797888`）。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-list-modification-20261222-arm64`。
尚无真机P/B输出，`hardware_verified=false`；下一步继续实现预测型/长期RPS和媒体
作业接口，同时保留受控真机验收路径。

2026-12-23 BCM2711 RPiVid HEVC预测型短参考集：SPS除首套外的short-term RPS支持
`inter_ref_pic_set_prediction_flag`，读取有符号`delta_rps`及源集合加当前图槽的
used/use-delta位，按H.265顺序展开S0/S1并拒绝负数折叠溢出、越界和超过16图；
slice-local集合先读取有界`delta_idx_minus1`选择SPS源集合，再生成相同派生数组。
解析结果继续进入现有RPS/DPB参考匹配，不需要改变参考槽或命令格式。

ASan/UBSan覆盖SPS前一集合预测、正负delta、跳过可选delta、范围/16图上界、
slice选择任意SPS集合预测、非法引用及原子失败。8份新增反向控制使RPiVid累计220份；
完整媒体/GPU/配置/冒烟回归通过。六组ARM64 evidence均无未解析符号：B/P/命令/
IDR诊断分别为875/875/870/875源文件、284/283/235/282个RPiVid符号，默认真机/
QEMU各834源文件且零符号。B诊断ELF/raw为
`f8a03239ead0e0d7739868174584fa64c02d632f89a8332611b926c7afd335d2` /
`96a1c43676c4e630147ac9d355d96f869698713c8d3e7d8412aa8bc32475f7a4`；P诊断
`1c67ea8bde75a4109e1b66e612651ecd755fc2eac380040178e7ef08c171ab43` /
`dd4f367a3b94a49e5f568faeed424aa35248334f9e4e5ac4478e71bebd44a09c`；命令
`37df535fe1f5e24b2ebfb391576f8ad682b5cbce3bc06fc8145dc10f92e171ee` /
`c69f83ed4dc406b3c4d6092accaab7e01a6603ee394686a0b6fa7112055dea17`；IDR诊断
`4b4a8b921fee0b38508bc9c9ebc188ee2d47c672183f453b4035355ab167a1d3` /
`8d1b9ea7a289c4c963cd7cd4726c6578da91708b725befea54f300e1ebd4e632`；默认
真机/QEMU分别为`ee7131e3ff241995b124fff41d548281df27e3e03f25692468b1cbcfadd6ae69` /
`4382c51bc3e5f360317e4a459c09800e2a2cb5d80a23787644e531a3b82fe479` 与
`4abcb37bacd9ab85979a59da112379ef8c6f6af8a9bb22d1b19329aa641cbcb8` /
`aa5864a1f14d879a3cdd2ca71b0981e106e893ac4451a5760cb6e4465884b1bb`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-predicted-rps-20261223-arm64`。
尚无真机码流或像素输出，`hardware_verified=false`；下一步实现长期参考及剩余媒体/
图形接口，继续保留受控overlay验收。

2026-12-23 BCM2711 RPiVid HEVC长期参考：SPS保存最多32个候选的POC LSB与used位；
slice解析SPS候选索引和显式POC，按组累计`delta_poc_msb_cycle_lt`，总当前参考及
与short-term合并后在16图上界内。DPB按当前POC的MSB减去累计cycle匹配实际槽，
把未用长期参考也纳入保留mask，更新槽long-term标记，并把LtCurr按协议顺序放在
short-term之后构造最终L0/L1；参考列表修改、no_backward和collocated继续使用最终
顺序。P作业在双参考场景生成76条命令，消息依次携带short-term槽3/POC17与长期
槽0/POC0。

ASan/UBSan新增SPS候选表/边界、显式与SPS长期条目、累计MSB cycle、跨回绕匹配、
LSB无MSB路径、长参考保留/转换标记、列表顺序和P作业消息验证。8份新反向控制使
RPiVid累计228份；完整媒体/GPU/配置/冒烟回归通过。六组ARM64 evidence无未解析
符号：B/P/命令/IDR诊断分别875/875/870/875源文件、287/286/238/285个RPiVid符号，
默认真机/QEMU各834源文件且零符号。B诊断ELF/raw为
`bcdf7d84fa0bb01d1131b60b6b45391b017478605b2880667573e477d26da0c0` /
`7754ab2c3c49f002814328a7de50b0692fb744497c020f1e1b12226ed8dec63d`；P诊断
`75f0687de88f92d5d1cbd30ab625ae6b330bbb3f3579e0fc46cf67dd30621329` /
`cd3d0dc2e8c5eeaaa2cb618747c03efb503cc701476253a7b1e8a3b018b6b5b8`；命令
`730eb4c22a1cc707db17e62541e64db3860cecb0ed20fb46018f618e80e96c93` /
`7b5f9480de73cc771c0d120d12e33e77622603f3ab756f1867a71c2ecdb541bd`；IDR
诊断`c9ebf576e76183c87d936fcc317b42c4f397485ced097e5566e177d1107762f1` /
`9f1a4dd2fac7aca4735e7d9d452f38808d40549cefdb18f7fe6093a0c8ea11e8`；默认
真机/QEMU分别为`e100bc9b2205a7bf2575c7b1f2e1051518744452c0f527ede1debce971693961` /
`7dd7d36020a89a78c8b3de13a0736422b62d5d398abfbba1c5a0811fbd466dbf` 与
`2d30806ca1d0858d28f53e528134f55e3c4d7874685415f63d4f4f0baa51fe37` /
`913f840ce845ea383c246b4163dc24cdefcd3d8910d12545214a78cded7621a9`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-long-term-refs-20261223-arm64`。
尚无真机长期参考流或HEVC像素验收，`hardware_verified=false`；下一步补齐整数/媒体
接口和真实overlay验收，继续向全板载硬件目标推进。

2026-12-23 BCM2711 RPiVid长期参考描述符修正：对照Pi Linux `rpivid_h265.c`的
`pre_slice_decode`确认参考描述符bit4表示长期参考。作业规划现按当前DPB计划的LT
used槽集合设置该位，并与weighted描述符bit5/6组合；P双参考作业的short-term槽3
仍为0x0063，长期槽0为0x0070、POC0。新增1份反向控制拒绝遗漏长期标志，使RPiVid
累计229份；完整媒体/GPU/配置/冒烟回归通过。六组ARM64 evidence无未解析符号：
B/P/命令/IDR诊断分别287/286/238/285个RPiVid符号，默认真机/QEMU仍为零符号。
B诊断ELF/raw为`8e69fabcd4cd2d8cfbcbb39e6c8294e205a4c357ce04ffa5f013b4f34f9aeb14` /
`b472f04c3281a1f93c10db60a86b2d4f92c29988da7bb2ad2c181b133ff31267`；P诊断
`d35689385c00526f812aef8149cf6a5c5edc51c0c8932ff64d9e0e85fb2a4bcf` /
`245cf543032c43b90599c9ae6e15bd61e3f11eaa0553e03b3c6aac14b5a215cc`；命令
`7372d0027515b1628cd01bbf2195a5c0b695728cc3a57ac3f7a4850a8f39429a` /
`d9739d7440bb84e478f647475e1d114aa003f37256c7e5f4fba1f6e2e1403ead`；IDR
诊断`629f22036bc4b0a860311df6f62e31cccd89970e6ebab6e57029b3dabf02977f` /
`69909ca7ba24e691c024ae5b0a345c7e772e687ceb6a4bbb9c817576b3ba04e2`；默认
真机/QEMU分别为`8addfba0773262588881ab0b1a8459a22b3c28ce97e933d40c65303d660091be` /
`8c9800cb00647e0748edb63fbfa70cb10e4e28efe8c95b4d480b60d437da832e` 与
`48e9d35971926ec951bc9b05c45b47e3e8a964d35a2518a4589a6e0d2fb268bf` /
`2bf8e10717283304d30b882dd4f84afe3905fe49b75d2a44cca572c7bc2a9730`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-lt-descriptor-20261223-arm64`。
真机仍未执行，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid HEVC缩放矩阵解析：SPS支持scaling-list默认矩阵及显式
delta递推、系数折叠和DC范围，PPS支持缺省继承SPS或在启用SPS矩阵时覆盖；两组分别
保存4×4/8×8/16×16/32×32码流系数与DC。新增1份反向控制使RPiVid累计230份，完整
媒体回归与六组ARM64构建通过，B诊断875源文件/291 RPiVid符号，默认硬件/QEMU零
符号，六ELF无未解析符号。B诊断ELF/raw为
`701438946e85dec28141d43fe4b8aa51e81e22a0d5612caf5cf044db8f2988e1` /
`399d5a5b2e17fa8d79077ec4eac76b24dd1dedad32d5e2b9b1c2509836daf9c2`。
当前作业构造器仍拒绝启用缩放矩阵，因此未宣称该能力可用于硬件；下一步按Pi Linux
RPiVid的对角扫描还原、16/32扩展和0x2000起始1016条寄存器写接入作业。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-scaling-parse-20261223-arm64`；
`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid单-slice P/B缩放因子命令：复用IDR的栅格还原、
16/32/DC展开与1016条寄存器写，P/B计数增加1016，命令位于PPS之后和SLICESTART
之前；P双参考作业由76增至1092条。WPP/tile及多slice仍拒绝缩放，真机未验收，
`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid只读设备镜像：新增`--rpivid-dev`，ARM64镜像包含`/dev/rpivid0`及设备注册API，零未解析符号；B证据ELF/raw为`11459d67c6e0b60ff6aa4e36c499cf7bcbdaa4e85413b09b4d0fdfd724f5f75f` / `a85ae916b39d8cdc462e6126d2f5d42cc5bb780584e36f2da2664a39b9886227`。配置隔离确认QEMU拒绝，真机未验收，`hardware_verified=false`。

2026-12-23 BCM2711 EDID只读命令镜像：新增`--edid-cli`真机flat专用构建，组合
RASPBERRYPI_EDID、BCM2835 mailbox、BSP firmware/GPIO/regulator/clock/reset、
BCM2711 CPRMAN与RASPI4B_EDID/RASPI4B_EDID_CLI。镜像启动时仅注册
`edid status|read`，不读取EDID、不修改HDMI模式或像素；命令执行时才经mailbox
读取。QEMU拒绝该配置，普通与QEMU镜像均不启用入口。ARM64真实构建完成，
`nm -u`为空，ELF/raw SHA-256为
`0580e8e8c0d0ae7d6c492cc235fbf2fd1c044660fd0b4396c2dd9d73c113861a` /
`26d71301b64bf42b2c3d8181d75aae4f601e33431eae89d59b31a3a4c3f6c277`。
尚无真机命令执行、真实显示器EDID/HPD、HDMI模式及物理像素验收，
`hardware_verified=false`。

2026-12-23 BCM2711 firmware framebuffer设备镜像：新增`--framebuffer-dev`真机
flat专用构建，组合`BCM2835_FRAMEBUFFER`/`SURFACE`/`DEV`与
`RASPI4B_FRAMEBUFFER_EARLY`/`PLATFORM`/`BUS`/`DEV`。启动在OS堆发布前申请并
保留640×480 RGB32 firmware缓冲，以返回物理起点截断候选堆；late init经平台
adopt现有缓冲并注册`/dev/fb0`，提供有界原始字节读写、逐fd seek、精确脏区
flush和VIDEO/PLANE/VSCREEN/FSCREEN只读ioctl。镜像不绘制测试图、不改变HDMI
模式、HPD、blank或像素时序。构建同时修正framebuffer early/platform组合未编入
`raspi4b_mailbox.c`导致`raspi4b_mailbox_resources`未解析的依赖缺口。QEMU拒绝
该选项，普通/QEMU镜像不启用入口。ARM64构建846个编译单元，`nm -u`为空，含
early reserve、mailbox资源、framebuffer dev注册和`/dev/fb0`；ELF/raw SHA-256为
`31fc65599a1c7664d3e9a7be80a5f9ca353385b312f71b70f3b0e3f3e6dd6384` /
`132b0c5690fb749018f3bcf2f7852c5ee280e199a3694d6265287857d52df19e`。尚无
真机堆截断、VFS、物理画面、模式切换、mmap/pan/blank/vsync或恢复验收，
`hardware_verified=false`。

2026-12-23 BCM2711 I2S有限TX诊断镜像：新增`--i2s-tone`真机flat专用构建，
启用`RASPI4B_I2S_TONE`及真实I2S resources/bus、CPRMAN PCM clock31适配器、
设备组合、可写pinctrl和firmware，不注册`/dev/i2s0`也不启动恢复探针，且与
`--i2s-boot`显式互斥。启动从xosc取得48 kHz/16-bit stereo TX，分150次写入
4800帧frame-packed方波；仅restore与close均成功后输出
`I2STEST DONE frames=4800 writes=150 restored=1 visual=unverified`，失败走
recover_close并保留需重启恢复的状态。QEMU拒绝该选项，普通/QEMU镜像不启用。
全部7组I2S主机模型测试通过；ARM64构建854个编译单元，`nm -u`为空，ELF/raw
SHA-256为
`2724a0f742691f785b3960a4b66f398ad78650cc1a1c81699d59e192fe2c9681` /
`3c13d6891d81a232b9d27a81b67a19dab4d33aca69963cee16395b8053f30a26`。
尚无真机时钟/引脚/DMA、接线电气、示波器或音频接收器验收，
`hardware_verified=false`。

2026-12-23 BCM2711 GPIO会话镜像：新增`--gpio-cli`真机flat专用构建，启用
`DEV_GPIO`、4个信号槽、BCM2711 GPIO/core IRQ/pinctrl，以及RASPI4B pinctrl、
GPIO IRQ资源与路由、GPIO node/node-IRQ和shell命令。启动仅注册命令，不申领、
复用或驱动任何引脚；`gpio open PIN`只接受GPIO2..27的float/up/down、带原始
latch断言的output-low/high，或rising/falling/both。边沿模式先初始化GIC145/146
路由再创建节点，close/recover按节点→路由顺序恢复，失败保留可重试状态。该
构建拒绝QEMU、SMP及`--gpio-test`组合，普通/QEMU镜像不启用入口。完整
`tests/gpio/run_tests.sh`回归通过；ARM64构建844个编译单元、`nm -u`为空，含
`g_raspi4b_gpio_command`和板级IRQ/node初始化关闭API，ELF/raw SHA-256为
`e1b70b75f21190dceeeb1c467693e15153549fc25abaa94ad9ed191d49616b27` /
`fd644aadae20896340f7d386a4647e0fc768479f72c960cae4c0799cd7937f3d`。尚无
真机排针接线/电平、GIC145/146边沿、任务信号投递或并发恢复验收，
`hardware_verified=false`。

2026-12-23 BCM2711 LED管理镜像：新增`--led-cli`真机flat专用构建，组合
`RASPI4B_FIRMWARE`的mailbox/GPIO/LED/regulator/clock/reset/CPRMAN依赖与
`RASPI4B_LED_CONTROL`/`RASPI4B_LED_CLI`。启动仅注册
`leds status|open|restore|act/pwr on|off`，不写LED；open要求ACT/PWR均为已配置
输出并保存原状态，写后有读回核对，restore/close恢复两灯，恢复失败保留会话。
QEMU与SMP拒绝，普通/QEMU镜像不启用。固件与LED shell主机回归通过；ARM64构建
846个编译单元、`nm -u`为空，含`g_raspi4b_led_command`，ELF/raw SHA-256为
`831003c686ee0b89848c599afae1687b652b25007e4d8b12e9f21a06d8ef968d` /
`3c9325a7be36e02253d02bdf646bad7fa902e451c4aee1f2992ccb280bde46b2`。尚无
真机LED电平/回读、断点恢复或外壳交互验收，`hardware_verified=false`。

2026-12-23 BCM2711 OTP只读镜像：新增`--otp-cli`真机flat专用构建，组合
`RPI_OTP` mailbox与`RASPI4B_OTP_RESOURCES`/`RASPI4B_OTP`/`RASPI4B_OTP_CLI`。
启动不访问OTP或发布节点；`otp open`解析当前DTB三块，`probe otp|cust|priv`
显式经mailbox分块读取整块，只报告字节数与非零计数并在返回前擦除缓冲，仍不
开放任何OTP写入。QEMU与SMP拒绝，普通/QEMU镜像不启用。OTP core/resources/
shell主机回归通过；ARM64构建841个编译单元、`nm -u`为空，含
`g_raspi4b_otp_command`/`raspi4b_otp_initialize`/`raspi4b_otp_read`，ELF/raw
SHA-256为
`06e5425d76ffd82a4758898befb1c5e6104ec4948a05f8fdc458debc35751330` /
`6b09bc6f1c19f3db9c9f45dfbbad3de030b6d803845ecbca3e8d95589f39a437`。尚无
真机OTP读取、mailbox超时恢复或熔丝布局验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid多slice P/B WPP与tile：对照Linux
`rpivid_h265.c`的`pre_slice_decode()`确认每片独立写入参考描述、权重与过滤消息。
新增`dpb_prepare_slice()`保持原首片门禁不变，为后续独立切片解析其参考列表和
权重；新增prediction-picture计数/追加API，接受1..17个同类型独立P或B切片，
使用WPP或无WPP冲突的平面tile。每片写完整bitstream/概率/动态消息/SPS/PPS，
缩放仅首片一次，后续复用既有行暂停或tile步进。追加前要求所有切片DPB
generation、当前槽、POC、RPS、长期状态、输出标志、参考面与collocated选择
一致；当时仅支持独立预测切片，dependent由后续阶段扩展。runner新增
`bcm2711_rpivid_hevc_job_prepare_prediction_frame()`并继续只在硬件完成后提交
DPB。真实x265 256×256 WPP+`slices=2` P夹具两片各11消息、168条命令（缩放
1184条）；B夹具两片各9消息、164条命令；2×2 tile双slice P图152条。新增
runner prepare、tile/WPP与失败模式测试及5项反向控制。完整媒体ASan/UBSan回归
通过。ARM64 B诊断镜像875编译单元、321个RPiVid符号且`nm -u`为空，ELF/raw
SHA-256为
`7f603faaddd3be2e0ec32c6cf5707c6ec11764754301c72a891c812364835bd9` /
`5f4ee8c1494df1ffb8d6b2864bf4963d282efb2b0c5206e925f96a1b7a6ec5ad`。尚无
真机多slice预测流或像素验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid单slice P/B tile与WPP：预测作业现接受首个独立P或B
slice使用平面tile网格，或使用entropy-sync WPP，但两者仍互斥且不接受多slice/
dependent预测切片。DPB生成的L0/L1、长期参考、权重与过滤消息作为动态header写入，
随后按需写入1016条缩放因子，再进入tile步进或WPP行暂停/恢复几何序列；后半
tile的局部宽度/高度由每个tile边界重新计算。计数与追加均要求tile模式
`entry_points=tiles-1`、WPP模式`entry_points=height-1`，无WPP时为零，并在写
命令前校验tile和与CTB几何。新增P 2×2 partial-width tile+缩放1102条、B 2×2
tile 100条和P 4×2 CTB WPP 78条命令布局测试，验证缩放插入位置、第二tile局部
宽度、WPP暂停及末状态；新增对应反向控制，并清理已过期的PCM拒绝和旧源码匹配。
完整媒体ASan/UBSan回归通过。ARM64 RPiVid B诊断镜像构建875个编译单元、304个
RPiVid符号且`nm -u`为空，ELF/raw SHA-256为
`c916bffb16e40e62fbec225b2b9b2e06df319a68ccd1b5d88ac08debfb82b268` /
`4ecc7bc0397daff12b7106425873d0eb128a97fccbc3aae34d20b095b529e4d4`。尚无
真机多tile/WPP预测码流或输出像素验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid dependent P/B切片：prediction-picture API扩展首片
独立、后续dependent继承；dependent须PPS启用，WPP每段限定一个CTB行，tile段
限定在同一tile且地址递增。几何状态、slice_base/QP和预测消息继承最近独立片，
DPB只对独立片解析并核对整帧一致性，dependent不重复创建DPB计划。WPP dependent
在宽画面发送`PROB_RELOAD`、保留QP、省略`BEGINTILEEND`；tile dependent省略
概率/QP/BEGINTILEEND；header仍携带继承消息和切片号。四切片WPP P链（独立+
三dependent）规划168条，tile独立+同tile dependent+后独立规划178条；runner
四切片prepare验证168命令/phase1及80写phase2。新增3项dependent反向控制，完整
媒体ASan/UBSan回归通过。ARM64 B诊断镜像875编译单元、321个RPiVid符号且
`nm -u`为空，ELF/raw SHA-256为
`1874fbea1ef977d826bdafa3ac3f81e18396b5ebacb20ddfd2e63cfb85022ac1` /
`e9a5269158b05c88eb2ae133e2ca8cebd332ce369ed94a152fe57e9540b6ffc7`。尚无
真机dependent预测流或像素验收，`hardware_verified=false`。

2026-12-23 CSI/DSI只读资源：新增默认关闭的`RASPI4B_CSI_DSI_RESOURCES`，先把
运行时 DTB 接纳做成独立可验证边界。解析器核对Pi 4B、活动simple-bus `/soc`、
CSI0/1与DSI0/1精确路径、MMIO窗口、GIC IRQ、CPRMAN/固件clock、PM domain及
provider cells。CSI共享compatible时只接受两个已知路径，额外匹配或错误路径
拒绝；被禁用节点仅报告present/active，不检查被缺省资源。活动节点的一跳
graph只允许本地`port/endpoint`或`ports/port/endpoint`，远端必须活动且反向
引用本端；桥接节点可保留其它端口。data-lanes必须为1..4中严格递增的唯一值，
CSI本端必须声明，DSI允许无lane桥接，双方声明时必须一致，CSI1最多两lane。

主机夹具同时在四控制器活动时验证简单/`ports` endpoint、bridge多端口、无lane
DSI及规范化lane，并检查错误board/provider/phandle/reg/IRQ/clock/power、
断链、自环、禁用endpoint、错误反向、坏长度、lane零/重复/越界/逆序/过多和
多余本端端口；失败不发布部分输出。`tests/csi/run_tests.sh`通过50个场景并读取
真实基础DTB，确认四节点present且active=false。专用ARM64配置835个编译单元，
普通镜像保持零CSI/DSI资源符号；强制链接解析API的ELF无未解析符号。上述仅为
资源层，尚无MMIO映射、时钟/电源/IRQ/引脚lease、控制器编程、DMA、媒体帧、
DSI模式、KMS、overlay真机启动或物理摄像头/显示验收；CSI/DSI第18项继续，
`hardware_verified=false`。

2026-12-23 Unicam CSI-2单帧轮询核心：新增默认关闭的`BCM2835_UNICAM`公共驱动，
用注入读写/屏障/relax回调操作CSI0/1的Unicam核心窗口与独立密码clock gate。
initialize快照全部受管配置且要求CPE/CPR/SOE清空；start校验32位32字节对齐DMA
窗口、stride、1..4 lane及实例上限、CSI-2 data type、unpack/pack和地址/长度
溢出，只启用本事务lane gate，配置lane、模拟、接收、pack/unpack、image ID、
DMA和状态寄存器后逐字段回读。`wait_frame`有界轮询并区分overflow与packet/line
错误，校验IBWP范围后W1C仅观察状态，失败不发布结果。stop先检测配置漂移，
保持gate可访问以停机并恢复原配置，最后恢复/验证原gate；MMIO或回读任何不
确定都保留FAULT/所有权，recover_close是显式恢复出口。

主机97个ASan/UBSan场景覆盖lane1..4、连续/非连续时钟、CSI1双lane、全部配置
边界、超时/状态/IBWP错误、漂移及start/stop每个写入的应用与未应用两种故障；
5份错误源码突变均编译成功后被拒绝。专用ARM64配置835对象，普通库/镜像无
Unicam符号，强制保留7个公开API的ELF零未解析，ELF/raw SHA-256为
`1543032486c04052a4d226a51352e5e5e888d2275a3662d20c4f624c57304f74` /
`9c0cf43773a5915b55ea354314af57df0cd73c0dfece1a4c39f582fbf3565058`。
尚无实际VPU/CSI连续频率与PM、pin、cache/DMA provider连接、传感器配置、GIC/
DMA队列、节点或真机帧验收，`hardware_verified=false`；下一步须先建立真实
运行时资源与持续时钟/电源生命周期，再接指定IMX219/OV5647和输出验证。

2026-12-23 Unicam平台事务层：新增默认关闭的`BCM2835_UNICAM_DEVICE`，把完整
捕获/CPU/32位DMA校验置于任何平台动作之前。prepare成功后依次执行before_dma、
core initialize/start；部分失败按core→platform逆序回滚，prepare或回滚失败保留
FAULT/所有权供recover_close。wait仅在core完成后执行after_dma成功才发布帧，
缓存失败同样保留活动事务；stop使用健康平台release并在core释放后清空对象，
故障/外部漂移拒绝正常close而走显式recover。主机18个ASan/UBSan场景覆盖两轮
启停复用、所有阶段失败、回滚清理失败及恢复重试，3份源码突变被拒绝；专用
ARM64配置836对象、强制14API ELF零未解析，普通库/镜像零Unicam符号，ELF/raw
SHA-256为`e04b4652040d57982aa1427f74a1034dfdd9e7d402d825f7e1270348243c4fd4` /
`2e4d41364beb5a5d32545f6bb71cc0ef4821015f27a2ff30f7ca557f5c6c288c`。该层尚未
提供Pi 4B电源/VPU-CSI时钟/pinctrl/cache/sensor的具体provider，下一步须绑定
固件power domain12/13、firmware VPU clock4、CPRMAN CAM0/1与服务实际缓冲区。

2026-12-23 Pi 4B Unicam原生与资源控制器：`RASPI4B_UNICAM_NATIVE`把已接纳活动
CSI0/1资源变成严格的getreg32/putreg32白名单，IBWP只读、全1读报EIO、每次写
DSB，并核对CPU/32位DMA窗口后维护缓存。`RASPI4B_UNICAM`再组合固件单域电源
session、firmware VPU clock4、CPRMAN CAM0/1和原生核心/cache；不设boot入口。
start/acquire核验VPU实测>=250MHz与CAM<=100MHz，stop按CAM→VPU→电源逆序，
任何部分失败保留状态；若CPRMAN在自身恢复失败后仍持有lease，控制器记录并在
显式recover中归还。25个native与15个controller ASan/UBSan场景、6份新增反向
控制通过；完整ARM64配置855对象、强制25API ELF零未解析，默认库/镜像零Unicam
符号，ELF/raw SHA-256为
`c58477752be14ad3f40f15e63184c6f73719c3c83160372d18454eaa362934af` /
`09e65c8cc5f17d5d02ba3de5632e660321312f95c3bd45c775175b6f8049521e`。当前
仍缺真实传感器I2C/寄存器与stream on/off、pin/regulator归属、GIC或DMA队列、
CSI节点和真实Pi 4B像素帧；DSI/KMS与全部其余硬件范围不变。

2026-12-23 摄像头传感器I2C transport：新增默认关闭`BCM2835_CAMERA_SENSOR`，
固定IMX219 0x10/OV5647 0x36和16位大端寄存器方式，逐次校验100..400kHz。
identify只读芯片ID（IMX219 0x0000=0x0219，OV5647 0x300a/0x300b=0x56/0x47），
不写reset，只在该步成功后才允许stream。set_stream对0x0100做读→必要写→回读，
幂等且任何读/写/回读歧义锁存FAULT；recover_stream_off显式写并验证standby。
主机10个分组ASan/UBSan场景及2份源码突变拒绝通过；ARM64专用配置835对象，
强制5API ELF零未解析，默认库/镜像无sensor符号，ELF/raw SHA-256为
`719ba448d108457c349ff14f6af8717c58cad682f9134ae34e07e4d9aa33fecf` /
`c94c6abc668d9a92de0a4b3c602ade7609233e65e83d086e5828dfea1251474b`。
尚未绑定具体regulator/XCLK/reset GPIO、完整模式寄存器表、I2C总线生命周期或
真实传感器，后续须按IMX219与OV5647分别验身份、standby/stream和输出帧。

2026-12-23 摄像头运行时overlay资源：新增默认关闭
`RASPI4B_CAMERA_SENSOR_RESOURCES`。先扫描唯一活动IMX219/OV5647；无活动节点时
仅报告present/inactive且不要求provider完整。活动节点须位于i2c0mux通道0/1，
固定0x10/0x36、24/25MHz唯一fixed-clock及可选xclk名、三项活动fixed supply，
主supply的gpio必须指向唯一firmware expgpio、line<8、active-high及
enable-active-high。再结合CSI0/1资源沿remote endpoint有界祖先链确认关联，
保留CSI1双lane限制；多活动摄像头、断链及任一资源/图篡改原子拒绝。18个
ASan/UBSan场景和3份源码突变拒绝通过；专用ARM64配置837对象、强制解析API
ELF零未解析，默认库/镜像无资源符号。该层不执行GPIO上电、I2C事务或模式编程，
后续须绑定真实firmware GPIO/电源时序、I2C0mux channel1和模式表后验证画面。

2026-12-23 摄像头真实探测事务：新增默认关闭`RASPI4B_CAMERA_PROBE`。initialize
只解析overlay并保存mailbox/expgpio坐标和调用者连续VPU范围，不触硬件。
identify保存GPIO原状态，核对output/active-high，按需上电回读；随后初始化验证
过的I²C0mux通道与真实BSC/pin/clock，再建立传感器transport并读取ID。close按
传感器→I²C board→核对供电漂移并恢复原电平；部分/不确定失败保留FAULT与资源，
recover先保证已识别传感器standby，再恢复I²C/引脚/时钟，最后恢复并验证原
GPIO。主机16个ASan/UBSan场景及3份源码突变拒绝通过；完整ARM64配置862对象，
强制探针4API ELF包含解析器与5个传感器API且零未解析，默认库/镜像无探针符号。
仍无完整IMX219/OV5647模式表、stream、CSI节点/DMA或真机芯片ID验收，下一步
须为两种传感器选择具体模式并进入捕获事务。

2026-12-23 摄像头固定模式与回滚：传感器transport新增IMX219 1640×1232
stride3296和OV5647 640×480 stride1280两个2-lane RAW10模式。configure逐项读取
目标原值，写common/lane/window/format/binning序列，OV5647软复位后调用注入的
5ms delay，再回读关键寄存器；任一步失败逆序恢复并核对，回滚不可确认则保留
FAULT。Pi 4B probe新增configure并绑定真实up_udelay。sensor 13分组/4突变、probe
19场景/3突变通过；完整ARM64配置862对象，强制探针ELF包含解析器与8传感器API
且零未解析，ELF/raw SHA-256为
`a16873f27ac00d5aac35cb567faa5f98dd0e3fdc01b1b29457b92a334452cbb3` /
`a55891b7a3e62bf27cab4d330714c97f208e7813985b0d7ab6c580cc1d57469e`。下一步
需将模式描述转为Unicam配置，并实现“start receiver→stream on、stream off→stop”
联合事务与真机像素验证。

2026-12-23 摄像头联合采集事务：新增默认关闭`RASPI4B_CAMERA_CAPTURE`，绑定已
识别/已配置/standby的probe与空闲Unicam。start从固定sensor mode生成完整Unicam
参数（2-lane RAW10、unpack/pack、非连续clock、宽度/高度/stride），先start
receiver再sensor stream on；sensor失败立即停receiver并保留FAULT。wait委托
有界轮询并传播Unicam fault；stop先sensor standby再停receiver；recover先确保
sensor standby，再recover/close Unicam。主机9场景及3份源码突变拒绝通过；完整
ARM64联合配置873对象，强制probe/capture ELF实际带入45个probe/capture/sensor/
Unicam符号且零未解析，ELF/raw SHA-256为
`3df8cc3240067e85ad82139c3d411925401f3861c1524b5c3095d20213afa758` /
`7a748cce0896b69bb31a227468b6be3a232b579d8a02fb572b5cfd69c6bc1190`。尚需
绑定实际内存池/缓存映射、CSI字符节点或帧队列，并在真机执行stream/像素验收。

2026-12-23 摄像头固定帧缓冲池：新增默认关闭`BCM2835_CAMERA_BUFFER_POOL`，在
调用者工作区内固定分区1..8帧并强制32字节CPU/DMA对齐、官方模式、尺寸和映射
溢出检查。状态机只允许单帧CAPTURE，完成进入FIFO READY，显式take/release管理
USER，generation跳过0回绕，健康close要求全部FREE。联合capture的start_pool
自动预留下一帧，wait成功入READY，stop或recover仅在Unicam硬件关闭后abort，
失败期间不释放DMA帧。主机增至271场景/30反向控制；完整ARM64配置874对象，
强制ELF带入53个probe/capture/缓冲/传感器/Unicam API且零未解析，ELF/raw
SHA-256为`5466e633bafa8701abd13fb795caa1829b6135cd16dbb317d5d811568157b160` /
`ef9380d052702fad8b90778bcdf26575bfd51131c880fc08322354e39344e179`。下一步需
提供实际内存池/DMA映射与字符frame队列，并做真机连续帧验收。

2026-12-23 摄像头捕获字符设备：新增默认关闭
`BCM2835_CAMERA_CAPTURE_DEV`与`RASPI4B_CAMERA_CAPTURE_DEV`。公共VFS层只
接受单打开`O_RDONLY`，以IDLE/READING/DRAINED/FAULT区分未取帧、同一USER帧
短读、读尽待释放与故障；首次读取使用100000次有限轮询，末次短读不重新
采集，下一次read/close才释放。STATUS和RECOVER为私有`_VIDIOC`过渡命令；
故障保留最后错误并拒绝普通读取，健康recover幂等。注销拒绝打开、故障和
待释放帧；VFS注销失败保留对象。Pi 4B绑定在一次回调内执行start_pool→wait→
take_ready→stop，确认硬件关闭后发布帧；恢复先关闭传感器/Unicam，再释放
残留USER帧，并按Unicam→sensor configure→capture重建，支持关闭Unicam后
abort失败的部分恢复重试。主机新增10场景和10份反向控制，总数为281场景/
40份反向控制；完整ARM64配置876对象，强制5个新增API ELF零未解析，默认
镜像无新增符号。下一步仍需实际静态工作区映射、可选boot节点/命令、DMA/IRQ
帧队列与完整V4L2 ABI，然后在真机验证ID、模式、连续stream和像素。

2026-12-23 摄像头工作区与完整服务：新增默认关闭
`RASPI4B_CAMERA_CAPTURE_SERVICE`。start先解析camera/overlay与Unicam并验证
两者CSI索引相同，再在触碰probe供电/I²C前分配32字节对齐、32位DMA范围内、
CPU/DMA恒等的连续1..8帧工作区；随后初始化固定池、识别/配置传感器、建立
绑定并注册`/dev/camera0`，返回时不启动stream。正常close按节点→capture/
binding→池→Unicam→probe→工作区顺序关闭；任一失败保留剩余对象。显式恢复
处理已发布故障、部分关闭和重初始化失败，只在硬件全部关闭后释放内存，打开
文件时返回EBUSY。公共字符层新增不依赖fd的直接recover供服务注销前清理。
主机新增5场景/6份反向控制，总数为291场景/46份反向控制；完整ARM64配置
877对象，强制服务/设备/绑定ELF零未解析，默认镜像无新增符号。下一步仍需
显式boot/命令入口、真实heap与DMA工作区运行证据、DMA/GIC帧队列和完整
V4L2 ABI，之后才能进行真机ID/模式/连续帧/像素验收。

2026-12-23 摄像头显式启动入口：服务配置增加`CSI_AUTO`，仅接受overlay解析出
的CSI0/1；新增默认关闭的`RASPI4B_CAMERA_CAPTURE_BOOT`和构建脚本
`--camera-boot`。脚本补齐PM watchdog、固件/I²C/pinctrl/Unicam/摄像头全部
依赖并拒绝QEMU；late init在PM与固件设备初始化完成后启动两帧服务并打印
`CAMERA0 REGISTERED`，启动路径不stream/不采集，失败打印可能保留状态。主机
新增2份自动CSI反向控制，总回归291场景/47份反向控制；专用flat镜像875个
编译单元、零未解析，反汇编确认board late init调用服务，普通镜像无服务符号、
CAMERA0字符串或未解析符号。下一步需在受控Pi 4B上运行该专用镜像，记录GPIO/
I²C/ID/模式与`/dev/camera0`首帧读结果和失败恢复；随后实现DMA/GIC中断帧队列
与完整V4L2 ABI，仍不能宣称摄像头或全硬件完成。

2026-12-23 Unicam独占GIC中断：新增默认关闭`BCM2835_UNICAM_IRQ`与
`RASPI4B_UNICAM_IRQ`。通用层在core已上电/active后attach独占线，保留ICTL
行计数字段，屏蔽FS/FE/IBOB/LIP、仅清owned陈旧ISTA、写回请求事件并核对，
最后启用GIC；ISR只W1C实际观察且已启用位，不影响未拥有pending。arm支持运行期
换事件集，正常stop先关GIC并恢复core编程的ICTL，供core通过漂移检查后停止；
恢复路径不恢复不确定mask，只在quiesce成功后detach。Pi 4B绑定校验CSI0/1与
IRQ134/135、调用实际native MMIO及GIC API，不自动启动。主机新增6场景/9份
反向控制，总回归297场景/56份反向控制；完整ARM64配置879对象，强制14 API
ELF零未解析，默认镜像无IRQ符号。下一步需把中断事件与Unicam状态验证、DMA
帧池组合成可唤醒字符读取的帧队列，并替换当前有限轮询路径；真机GIC触发、
连续帧与像素仍待验收。

2026-12-23 Unicam非轮询完成与IRQ帧桥：核心新增`complete_frame`，一次读取
STA/IBWP验证完成状态与活动DMA窗口；未就绪返回EAGAIN且保留活动事务，错误
状态供健康stop清理，MMIO/指针歧义保留FAULT。平台封装仅在核心完成验证后执行
after-DMA再发布，Pi 4B控制器暴露complete包装。新增IRQ capture桥，只有观察
FE/IBOB才调用非轮询完成，EAGAIN消耗本次事件并在调用者poll期限内继续，桥不
改变核心/设备的故障与恢复所有权。核心100、设备20、IRQ/桥5场景，新增5份
反向控制，总回归303场景/61份；完整ARM64配置880对象，强制完成/设备/控制器/
IRQ桥ELF零未解析，默认镜像无新符号。下一步需实现FS提前切换下一DMA缓冲、
FE/超时/无空闲缓冲的队列状态机和字符唤醒，才能形成持续多帧stream；真机
GIC触发、连续帧和像素仍未验收。

2026-12-23 双缓冲持续流队列：新增默认关闭`BCM2835_UNICAM_STREAM`。缓冲池
在同一固定工作区维护当前CAPTURE与下一QUEUED角色；FS时预约FREE帧并写新
IBSA0/IBEA0，FE验证完成后当前帧进入READY并晋升QUEUED，无FREE时写dummy
DMA窗口。合并FE+FS按FE先处理，符合BCM Unicam双缓冲时序；重复FS、IBOB、
完成、缓存、程序和IRQ故障保留池归属，要求恢复IRQ、停止硬件后再显式abort。
核心102、设备22、缓冲池4、流队列3场景，新增10份反向控制，总回归311场景/
71份；完整ARM64配置881对象，强制流/池/完成API ELF零未解析，默认镜像无
新符号。下一步需让Pi 4B捕获服务在core start后先启动流队列IRQ，再stream on，
以队列READY唤醒字符读取并替换当前每帧start/stop轮询；真机连续帧、GIC和
像素仍未验收。

2026-12-23 持续流接入Pi 4B服务：联合capture拆为start_receiver/start_sensor，
允许在Unicam上电后先建IRQ+双缓冲再打开sensor stream。服务工作区改为frame_count
个用户帧加1个dummy帧；持续绑定首次read完成acquire→receiver→IRQ/队列start→
sensor start，读取循环服务FE/FS并把READY FIFO帧交给USER，后续read复用尚未
停止的流水线。release允许硬件保持active；close按IRQ stop→sensor standby/
Unicam stop→queue abort→READY drain；恢复重建IRQ/Unicam/模式和capture。新增
持续绑定2场景/5反向控制，总回归313场景/76份；完整ARM64配置881对象，强制
服务/流/字符节点API ELF零未解析，`--camera-boot`已包含IRQ/stream链但启动
仍不取帧。下一步需受控真机确认FS换页、FE提交、dummy丢帧和字符连续读取，再
增加非阻塞/poll及完整V4L2/mmaps；当前仍不能宣称摄像头或全硬件完成。

2026-12-23 摄像头ISR下半部与字符poll：Unicam IRQ新增可选notify，ISR在
W1C并核对owned状态、累计pending事件后仅调用短回调；Pi 4B持续绑定把回调
限制为向HPWORK排入单个work。HPWORK在非中断上下文以中断临界区取得事件、
服务FS/FE、保留服务错误、发布READY并唤醒等待者；工作执行期间保留
`work_queued`，最后一次原子排空后才清零，ISR在通知期间追加的事件进入下一
轮而不丢失或自排队。持续read改为按原100ms预算换算tick的信号量等待，先清
旧token再复查READY/fault，故障保留实际错误。关闭和恢复先原子解除ISR通知，
再同步取消工作；初始化和清理负责信号量创建/销毁，并修正了忙碌对象销毁顺序。
通用字符设备新增单waiter `poll`：READY/READ、DRAINED报告`POLLIN`，FAULT与
后端ready错误报告`POLLERR`，注销失败重新绑定通知。Kconfig显式选择工作队列，
构建脚本在`--camera-boot`中加入`SCHED_WORKQUEUE`，修复了配置虽有HPWORK但
ARM64链接不包含`work_queue`/`work_cancel_sync`的实际缺口。

17个CSI/DSI专项测试二进制全部通过，脚本输出共310个场景；反向控制由76份
增至86份，覆盖漏绑ISR通知、漏取消工作、漏处理队列/服务失败、poll ready查询、
唤醒和故障映射退化。专用ARM64 `--camera-boot`镜像编译链接成功，强制包含
服务、流、IRQ通知、字符poll和后端signal的12 API ELF零未解析；默认
`raspi4b-cli`镜像零未解析且无摄像头服务或Unicam流符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-camera-hpwork-poll-20261223-arm64`，
专用ELF/raw SHA-256为
`25308ddec2e8a6f0f3d4c0398649fe21d7d8c4d62c0c77aab9a6878d37ce729c` /
`41539b1f7cd2a1847b8314c923fb85feee64616882c2f43edb997d0802649a78`，`hardware_verified=false`。仍缺受控Pi 4B上的首次read、连续多帧、poll
唤醒、dummy丢帧和故障恢复验证，以及完整V4L2/mmap；DSI/KMS、HDMI显示链和
其余USB3、Wi-Fi、音频等板载硬件目标继续未完成。

2026-12-23 摄像头只读帧映射：`/dev/camera0`新增原生 `mmap`，只接纳偏移0、
完整帧长度、`PROT_READ|MAP_SHARED`以及空start提示。映射沿用同一单USER帧，
把固定工作区的CPU地址发布给恒等映射的flat调用者并登记`munmap`回调；映射期间
read、再次映射、重开和注销均拒绝。关闭描述符只释放open权，不释放仍被映射
持有的帧；`munmap`先移除映射记录，再经后端release归还帧，失败保留FAULT并
要求显式恢复。映射登记在释放设备mutex后执行，unmap路径保持mm-map→设备的
锁顺序；映射登记失败会回滚已取得的USER帧。flat地址空间不能提供真正的只读
MMU保护，移除记录也不能撤销调用者已保存的指针，因此该契约不是恶意调用者
隔离，也尚不是V4L2的ioctl/队列ABI。字符设备测试增至7场景、反向控制由86
份增至92份，17组主机测试输出合计311场景；专用ARM64镜像和强制ELF零未解析，
默认镜像无摄像头映射或服务符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-camera-mmap-20261223-arm64`，
强制ELF/raw SHA-256为
`8d598ee12291a2539ff9e085138a38eec82b739de09d8a467db28981160ee87e` /
`b926e995085d684293c1e2e04aee8522b2b98471036ffdc3bc0dc92b12c6596d`。当前仍缺
受控Pi 4B映射读回、V4L2 ioctl、完整色彩转换及DSI/KMS/HDMI与其余板载硬件，
`hardware_verified=false`。

2026-12-23 帧缓冲共享映射：`BCM2835_FRAMEBUFFER_DEV`新增整surface `mmap`，仅
接受空start提示、offset0、与surface完全相等的长度及`MAP_SHARED`，并按描述符
读写权限拒绝越权prot；映射指出已证明恒等的固定CPU地址。描述符关闭不撤销映射，
`mappings`计数独立于open，存在映射时拒绝注销。`msync`验证精确子范围后调用
平台flush；`munmap`先移除映射记录，再整缓冲flush并释放计数，映射登记失败回滚
计数。flat构建增加该Kconfig依赖；逐页只读保护仍由调用者遵守，不是内核强制
保护。视频回归新增5份反向控制并全部拒绝；`--framebuffer-dev`真实ARM64镜像
和强制mmap/msync/munmap/设备API ELF零未解析，默认镜像不编入该设备。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-framebuffer-mmap-20261223-arm64`，
强制ELF/raw SHA-256为
`d28bbbbd2e68b62d6ac52ac54f5a98416b2b26a6b652926cb972709959b57007` /
`5c76328fed577f7ea69e537b403a8659ea9b5f9e26d2446023394a7bb30926fd`。
`hardware_verified=false`；仍缺真实显示器、EDID/HPD/模式切换、page flip、vsync、
blank以及V4L2/DSI/KMS与其余板载硬件完成。

2026-12-23 CPRMAN多路时钟组：为DSI0/1所需PHY/escape/pixel三类CPRMAN时钟
新增1..4路固定父源组事务。组初始化只校验唯一、可描述、非VPU/PCM及范围，
不触MMIO；acquire独占controller，逐路保存/配置/核对，失败逆序回滚，只有整组
成功才发布actual。普通单lease、enable和gate_ops被reservation拒绝，防止夹入；
回滚或释放遇到漂移/写故障时保留剩余lease、reservation与FAULT，显式重试只
继续清理。主机新增多路时钟组及4份反向控制，完整clock回归和ARM64强制五API
ELF零未解析。该层没有consumer、GPIO、电源、持续父源契约或真实DSI时序，
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-cprman-group-20261223-arm64`，
强制ELF/raw SHA-256为
`26a29a2aa6f105d56942894d56f93b7ab05aff4419c719de38b17cc18320452c` /
`828515a5f3bb1dcace9cfb82135946f8af01f501edf2aa48629e795c35cf6458`。
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 帧缓冲显式blank：按照仓库已固定的firmware mailbox属性文档
（SHA-256 `1197d7f5...`），新增单tag `Blank Screen` 0x00040002调用；只接受
1字响应且回显必须精确等于请求的0/1。`/dev/fb0`通过可选控制回调实现
`FBIOSET_BLANK`，只接纳`UNBLANK(0)..POWERDOWN(4)`，其余返回EINVAL；无控制
回调返回ENOTSUP，mailbox/回显错误原样传播。公共fb.h补齐不受overlay配置影响的
ioctl编号和标准blank级别。该属性没有对应get tag，无法快照/自动恢复原状态；
关闭设备只发出明确的flush/release，不隐式unblank。新增5份核心/设备反向控制，
视频回归和framebuffer专用镜像通过，证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-framebuffer-blank-20261223-arm64`，
强制ELF/raw SHA-256为
`b63062ceaee3d56519c52db874c8a5e49ec2981c8391464b2aa48e8eda8285ce` /
`a1256668803a70a667045a7bfcc7ce50f36095cb32b192b005d269e847f4717b`。
`hardware_verified=false`。仍无物理显示器blank/unblank、HPD、模式/时序、page flip、
vsync或DSI/KMS验收，全部20类硬件目标未完成。

2026-12-23 DSI视频控制器核心：新增默认关闭`BCM2711_DSI`，依据固定Linux v6.6
`vc4_dsi.c`寄存器/时序定义独立实现DSI0/DSI1及注入MMIO。初始化不触硬件并校验
1..4 lane与R565/R666 packed/R666/R888的整数divider；identify只读variant ID。
start在任何写前完成全部CLT/DLT字段范围检查，再依次执行软复位/FIFO、AFE校准、
PHY/高速时序、timeout、DISP1、port和DISP0；持久register逐写barrier/readback，
软复位与STAT W1C仅验总线。任何失败保留active/FAULT，recover_close只执行
DISP0→port→lane disable且不重放编程。主机覆盖DSI0/DSI1格式、连续/非连续时钟、
错误ID、mid-program失败、readback腐蚀、健康stop和recover，新增4份反向控制；
ARM64专用配置、强制七API ELF和默认隔离通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-core-20261223-arm64`，
强制ELF/raw SHA-256为
`80f7074fa81376c104c20603333ac6db601b28bd43bf461ea39a53a6faf4bc39` /
`f4006d1e7c401e4945b65d990d848a2102af34d38b454e6af91c54b1d7e9a1cd`。
仍无真实CPRMAN/供电/面板provider、DSI命令、TE/背光、HVS/KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标未完成。

2026-12-23 DSI DCS收发：控制器新增短写0/1、long write及1/2字节短读，按硬件将长payload拆到命令FIFO与pixel FIFO，限制1024字节；channel/低功耗模式进入MIPI头，清对应INT_STAT并安装variant完成/always-error掩码，1秒有界轮询HSTX超时和协议错误。读响应核对VD/DT及ECC/CRC/DET/截断，long或不匹配响应返回ENXIO且不发布部分输出；任意失败先TX disable、FIFO reset并恢复INT_EN/STAT，清理失败保留FAULT。DSI0/DSI1、错误中断/响应和清理由主机模型覆盖，反向控制增至8份，ARM64强制九API ELF零未解析；仍无真实面板或板级时钟provider，`hardware_verified=false`。

DCS阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-dcs-20261223-arm64`，强制ELF/raw SHA-256为
`2c114d442f92aa0acd6afe3e9774b8dd4389702d2566f7a03ac718d0ebbcf403` /
`d012c720f5e402c9788ddfacfe51b2fc50b632ea920bf9e61afcfabc1d08f40a`，`hardware_verified=false`。

2026-12-23 PLLD DSI专用整数分频通道：新增PLLD_DSI0/1事务，initialize无MMIO；acquire要求PLLD启用且通道关闭，在共享父速率不变的条件下选择1..256最小整数divider并核对输出区间，保存CM/通道原值、独占reservation、写分频并脉冲LOAD/回读后启用。release先核对PLLD父速率未漂移，再禁用通道、恢复原divider/CM并清占用；失败保留lease/FAULT供重试。测试覆盖精确/区间率、已启用拒绝、写失败回滚、LOAD脉冲、父PLL漂移与释放重试，新增4反向控制，完整clock回归及强制五API ARM64 ELF通过；仍缺escape/pixel CM组合、板级provider或真机时钟验收，`hardware_verified=false`。

PLLD DSI阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-plld-dsi-clock-20261223-arm64`，强制ELF/raw SHA-256为
`8d40fd73d28aede9cee31e3a6289109363f3e6772dd3511bce0677cb97fed7a6` /
`7eca4d846ecf784785d2640e3f15a28d6b82544c4702c5e2c2eec6f27a4fdb06`，`hardware_verified=false`。

2026-12-23 DSI原生资源适配：新增默认关闭`RASPI4B_DSI_NATIVE`，仅接纳活动DSI0/1并核对精确MMIO、IRQ132/140、clock34/35、47/48、49/50、power domain17/18和lane/clock连续性，构造白名单get/put和延迟回调绑定通用DSI核心。初始化不触硬件；ID只读，DSI1的0x8c ID寄存器位于DT reg长度0x8c之后一字，仅放行该特定只读访问，其他越界/ID写入拒绝。测试覆盖两variant、错误资源、全1总线、白名单与完整start/stop；4反向控制、完整video回归、`--dsi` ARM64 847对象配置及强制API ELF通过。仍无power/CPRMAN/GPIO/panel联合provider或真机显示，`hardware_verified=false`。

DSI原生适配阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-native-20261223-arm64`，强制ELF/raw SHA-256为
`c5c77b487a7128e64649bc956ffb336e84eafc2190f30288fee2122a8ceaeb5d` /
`ab79573207ecbd8a353d77bc8db5738d14433fe5fdc2a816b6de09c689ddf5e6`，`hardware_verified=false`。

2026-12-23 DSI三钟事务：PLLD DSI时钟对象扩展`acquire_dsi_clocks`，要求escape/pixel CM原本关闭，escape从已启用PLLD_PER选择4.8分频并核对区间，pixel选择DSI byte mux并报告PLLD-DSI/8。保存全部CTL/DIV并独占CPRMAN，任何CM写或父速率检查失败按pixel→escape→PLLD通道逆序回滚；释放先检查并恢复两路CM，最后恢复PLLD通道。双variant、运行中CM拒绝、窄区间ERANGE、CM漂移及释放失败重试通过，累计8份PLLD DSI反向控制、完整clock回归及ARM64强制四API ELF零未解析。仍缺power/GPIO/panel provider、真实DCS与显示验收，`hardware_verified=false`。

DSI三钟阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-clocks-20261223-arm64`，强制ELF/raw SHA-256为
`bf01baa1fe0a159b586a9d643d01b3a1fc6544f948ac9e5b4c0c15c7f408018e` /
`eeb69e74ca331d629c21bd4bbbec9ddfc60bd6f65b40b747140d0c2dba0fb8a8`，`hardware_verified=false`。

2026-12-23 DSI板级事务：新增默认关闭`RASPI4B_DSI`，把活动DSI0/1资源、固件
电源会话、三路CPRMAN时钟、原生白名单MMIO和通用DSI/DCS核心组合为显式
生命周期。bind/initialize不触硬件；start在任何写入前校验PHY/escape范围，
快照并开启对应电源域，初始化并取得三个时钟，随后读取ID，只有显式请求才用
刚取得的实际PHY频率开启视频端口；任意部分失败保留仍持有的所有权和FAULT。
stop按视频→三钟→电源逆序恢复，recover_close只向前清理已失败层，不重放
上电、取钟或视频编程。DCS封装只在视频已启用时转发，控制器FAULT同步到
板级会话。模型覆盖两variant、可选视频、短/长DCS、IRQ拒绝、每个启动阶段、
retained clock lease、时钟释放/电源恢复/视频停止失败和停止后重启；新增7份
源码反向控制全部被拒绝。完整video回归、`--dsi` ARM64 864对象镜像及强制
28 API ELF零未解析通过，默认镜像无provider/native/core DSI符号。仍无GPIO
复位/供电/背光、真实panel初始化序列、TE、DSI IRQ消费、HVS/KMS或真机显示
验收，`hardware_verified=false`，全部20类硬件目标未完成。

DSI板级事务阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-session-20261223-arm64`，强制ELF/raw SHA-256为
`838a7fca0151d177c2709adefddc5ef4f6ec8dca9d047048b49aa9083726eb5f` /
`eb23e91054c39a0cf2ddc08a81e7d3b6c4ba3de232ff5565abcdda1b2aea7c4d`；
证据同时归档完整video/clock回归、864对象ARM64构建、28 API强制ELF及默认/普通镜像符号隔离，
`hardware_verified=false`。

2026-12-23 DSI面板时序：新增默认关闭`BCM2711_DSI_PANEL`，把调用者明确给出的
MIPI DCS初始化/关闭表与注入的reset、supply、backlight、delay回调组成有界
面板会话。initialize无硬件访问，限制每表128命令、单条/复位/供电延迟与整个
启停组合10秒预算，并拒绝超长payload、缺失参数或缺少回调却配置延迟。start
按供稳→reset断言/释放→init表→背光顺序执行；stop先关背光，再发送显式off表、
断言reset并断电。任一失败保留FAULT与可能触及的侧带状态；recover_close只关闭
背光、断言reset和断电，不重放命令或重新上电。模型覆盖成功/无侧带、各侧带与
DCS/延时故障、逐阶段停止失败、重启和IRQ拒绝；新增7份源码反向控制全部被
拒绝。完整video回归、`--dsi` ARM64 865对象镜像及强制33 API ELF零未解析，
默认镜像无面板入口。该层不含具体panel命令表、DTB GPIO/regulator绑定、TE、
真实面板响应或像素验收，`hardware_verified=false`，全部20类硬件目标未完成。

DSI面板时序阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-20261223-arm64`，强制ELF/raw SHA-256为
`af847e6e9a72d11ec2c0e9dbcf2f19f9128c7e52e194fa830c338fda11a6ecf0` /
`8cb059b7e6888aec87aa0a49688488e756a04696f246db32ed55ec947bc9cd0d`；
证据含完整video回归、7份panel反向控制、865构建步骤、33 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI错误中断：新增默认关闭`BCM2711_DSI_IRQ`与板级
`RASPI4B_DSI_IRQ`。错误集合按固定Linux v6.6定义为DSI0
`0x020007f8`、DSI1 `0x00403fc0`，超时子集分别`0x780`/`0x3c00`。板级绑定
核对已就绪DSI0/1、控制器窗口及IRQ132/140；初始化无MMIO/GIC。显式start
只在视频活动后执行，attach后先屏蔽GIC、保存INT_EN并写0读回，清自有陈旧
状态，再写入精确错误掩码并开放GIC。armed期间DCS、stop、close、uninitialize
和核心recover均返回EBUSY。ISR只W1C并复查自有位，记录错误、关闭GIC并在
读/写失败时隔离控制器；健康stop验证INT_EN无漂移、无未处理错误后才恢复原
掩码并解绑，recover_close仅屏蔽、清自有错误、解绑并释放owner，再由DSI
provider继续停视频和恢复电源。模型覆盖DSI0/1、错误/超时分类、spurious、
漂移、pending错误、attach/enable/GIC/MMIO失败及IRQ上下文；新增11份源码
反向控制全部被拒绝。完整video回归、`--dsi` ARM64 867对象镜像及强制49 API
ELF零未解析，默认镜像无DSI IRQ入口；仍缺真实GIC132/140、实际MIPI错误、
具体面板接线/响应或像素验收，`hardware_verified=false`，20类目标未完成。

DSI错误中断阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-irq-20261223-arm64`，强制ELF/raw SHA-256为
`68f1ab2f6c79ae78f8da3375111ccb1bc4c76c4f39a2d9ccda94a6e32725e3c6` /
`13c7bb305d6cce6583d104f9dbad06633761733dfb8b537ee167fc611c371e6c`；
证据含完整video回归、11份新反向控制、867构建步骤、49 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI面板生命周期组合：新增默认关闭`RASPI4B_DSI_PANEL`，把DSI
session、已初始化IRQ binding与调用者reset/supply/backlight回调绑定为一个
显式事务，不解析或猜GPIO/稳压器。bind无硬件；start固定执行DSI视频→面板
供电/复位/DCS/背光→可选IRQ；stop固定执行IRQ→面板off/侧带→DSI。任一步
失败保留已完成阶段的touched状态；recover按IRQ、仅侧带的面板清理、DSI
顺序前进，不重放面板命令。IRQ对象清空后若下游仍失败，binding继续保留并在
下一次恢复中只重试余下阶段。模型覆盖绑定mismatch、无侧带、完整启停/重启、
各阶段启动和停止失败、IRQ清空后的恢复重试与IRQ上下文；新增8份源码反向
控制全部被拒绝。完整video回归、`--dsi` ARM64 868对象镜像及强制54 API ELF
零未解析，默认镜像无lifecycle入口；仍无DTB GPIO/regulator绑定、具体panel
命令/响应、TE、HVS/KMS或真机像素验收，`hardware_verified=false`，20类目标
仍未完成。

DSI面板生命周期阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-lifecycle-20261223-arm64`，强制ELF/raw SHA-256为
`d5d0a2f04dd9df60de30cdec2b849d5c213fbd89f66006276ad82ed1d6391096` /
`f0d68769669e7a8f81077cd3e93db2eae149a512f650078200ee6a50ddcc1588`；
证据含完整video回归、8份新反向控制、868构建步骤、54 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI面板资源解析：新增默认关闭`RASPI4B_DSI_PANEL_RESOURCES`，只读
接受调用者指定的活动面板compatible，并经活动DSI0/1 endpoint及其直接或嵌套
ports容器反查面板节点。匹配节点存在但禁用或未连接活动DSI时报告
present/inactive；多于一个活动匹配或端点图不互惠时原子拒绝。可从面板节点
解析各一个可选`reset-gpios`/`enable-gpios`，严格要求唯一活动BCM2711 header
GPIO控制器、`#gpio-cells=2`、引脚2..27、12字节spec和active-high/low 0/1
极性，禁止两项功能同引脚。可选backlight phandle仅验证目标活动并记录节点，
不选具体PWM/regulator驱动。模型以真实libfdt DTB改动覆盖成功、缺省、禁用、
未连接、重复活动面板、错误phandle/范围/极性/长度、禁用GPIO/背光、同pin冲突
和不互惠endpoint；7份源码反向控制全部拒绝。完整video回归、`--dsi` ARM64
869对象镜像及强制55 API ELF零未解析，默认镜像无资源入口；尚无实际
pinctrl/GPIO/backlight行为、真实面板响应或像素验收，`hardware_verified=false`，
20类目标未完成。

DSI面板资源阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-resources-20261223-arm64`，强制ELF/raw SHA-256为
`ce37cd972f9ed40db6ab03afbb5c7bb70288e3fe322e930c8ef3ed1f73e6a30f` /
`442b09b7adf6c66d15c36375c270427d28c2f2891fdff7c3241a0cd7988bad3a`；
证据含完整video回归、7份新反向控制、869构建步骤、55 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI面板GPIO事务：新增默认关闭`RASPI4B_DSI_PANEL_GPIO`。initialize
只保存验证后的资源与调用者明确断言的隐藏latch，每个被使用的引脚必须known，
拒绝根据输入电平猜原输出状态。显式acquire启用板级pinctrl写，核对当前INPUT/
OUTPUT而非ALT、以reset→enable顺序取得同一组lease，再预装安全电平：reset
asserted、supply enable off，并按active-high/low映射。sideband回调仅在lease
active时调用pinctrl_output逐脚核验；backlight保持NULL，不猜驱动。restore先
恢复原mux/pull/latch再release；任何输出、apply或恢复失败保留lease/FAULT，
recover_close可显式重试。真实pinctrl模型覆盖两极性、单脚、ALT/占用、IRQ、
输出/apply/restore失败与原始latch回写；7份源码反向控制全部拒绝。完整video
回归、`--dsi` ARM64 873对象镜像及强制63 API ELF零未解析，默认镜像无入口；
仍无PWM/regulator背光绑定、真实引脚波形或面板验收，`hardware_verified=false`，
20类目标未完成。

DSI面板GPIO阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-gpio-20261223-arm64`，强制ELF/raw SHA-256为
`bbcb94e8ee7d42a4feebc6e57d7b4c985aaea7e8744dcf7ed084aa2eeb8ae35a` /
`075456de24225255c9fe3801e8ecd9124df32e163af1645d0bec0252f459c2eb`；
证据含完整video回归、7份新反向控制、873构建步骤、63 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI完整组合：新增默认关闭`RASPI4B_DSI_DISPLAY`，从当前DTB精确
匹配活动面板和活动DSI endpoint，构造DSI session、IRQ binding、面板命令/
sideband及pinctrl GPIO对象，初始化不触硬件。start先取得reset/enable整组
lease并预装安全电平，再执行DSI视频→面板供电/复位/DCS/背光→可选IRQ；stop
先逆序排空IRQ/面板/视频，最后恢复并释放GPIO；recover先完成面板/视频链，
再恢复pinctrl，若面板恢复失败则GPIO仍保留，若GPIO恢复失败则下次只重试 GPIO。
close仅在健康stop后依次关闭panel/GPIO/IRQ/DSI对象，不提供boot调用。模型
覆盖每层初始化失败、启动/停止顺序、面板/GPIO失败及分段重试；7份源码反向
控制全部被拒绝。完整video回归、`--dsi` ARM64 874对象镜像及强制68 API ELF
零未解析，默认镜像无入口；仍无自动命令表、背光驱动、TE、HVS/KMS、显示
合成或像素验收，`hardware_verified=false`，20类目标未完成。

DSI显示组合阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-display-20261223-arm64`，强制ELF/raw SHA-256为
`cff5094990682f0e7020a64b983503318a6219fe65f0d8bb80932138eef608f1` /
`9389211088070a9e46d797768d65141e9447378ece12950ee0313de39f5e9cfc`；
证据含完整video回归、7份新反向控制、874构建步骤、68 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI面板PWM背光：扩展面板资源解析，将`backlight` phandle限定为
活动`pwm-backlight`与精确PWM0/1节点，严格要求16字节`pwms`（控制phandle、
channel0/1、非零纳秒周期、normal/inverted极性），禁用或错实例/通道/周期/极性
原子拒绝。新增默认关闭`RASPI4B_DSI_PANEL_BACKLIGHT`，在显式max-clock契约下
打开既有独占PWM session，经实测parent_hz按最近整数换算cycle range并验证
2..UINT32_MAX。on只请求满占空、off请求0，保持同一极性且enabled=true，
不发明亮度等级；restore保留session并还原PWM快照，close与recover使用PWM层
既有清理路径，fault session必须走recover_close。资源模型28场景、背光新增
7份反向控制全部拒绝，完整video回归、`--dsi` ARM64 882对象镜像及强制75 API
ELF零未解析，默认镜像无入口。背光适配器尚未合入display组合，仍无真实PWM
波形/背光验收，`hardware_verified=false`，20类目标未完成。

DSI背光阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-backlight-20261223-arm64`，强制ELF/raw SHA-256为
`41a167d94ffe62b54f63888ddd562dc4291fd69fda71d14f4ce7a01d179f5c40` /
`996f1a51a0d59e409768d48c99569c6e0bf9d58cfec468938b7445b7518999d3`；
证据含完整video回归、28资源场景、7份背光反向控制、882构建步骤、75 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI背光接入组合：`RASPI4B_DSI_DISPLAY`现在持有背光PWM适配器，
以display自身context组合reset/enable/backlight回调；存在backlight资源时要求
显式max-clock并初始化。start顺序为GPIO acquire→backlight PWM acquire→面板
初始化/视频/可选IRQ；stop先让面板关背光并排空视频链，再release PWM、最后
restore GPIO。recover在面板侧带清理后先恢复backlight再恢复GPIO，分段失败
只重试未完成层。背光适配器新增release：恢复并关闭PWM session但保留描述符，
使display stop后可重新start；close才清空。display反向控制由7增至11份并全部
拒绝，完整video回归、`--dsi` 882对象ARM64镜像及强制76 API ELF零未解析，
默认镜像无入口。尚无真实PWM/背光、自动命令表、TE、HVS/KMS或像素验收，
`hardware_verified=false`，20类目标未完成。

DSI背光组合阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-backlight-lifecycle-20261223-arm64`，强制ELF/raw SHA-256为
`77508867d84521421f6e00023144b6330c537efbe0cf736fd8ed6ae2aa35ea84` /
`fb6c943848d3ae639ead30d78934e3937ab18ab6448261c554862321c34de7b3`；
证据含完整video回归、11份display反向控制、882构建步骤、76 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 BCM2711 HVS5扫描核心：新增默认关闭的`BCM2711_HVS`，按固定
Linux v6.6 `vc4_regs.h`、`vc4_hvs.c`、`vc4_plane.c`与`vc4_crtc.c`定义独立
编码HVS5单通道全屏线性单平面XRGB8888/ARGB8888。start要求三个通道均关闭，
快照全局mux/控制、COB及目标通道状态，写HVS5 COB、8字平面DList和END，
持久写均回读，通道ENABLE放在最后；stop确认disabled/empty后还原，失败保留
ACTIVE/FAULT，recover仅正向禁用并按快照清理。10份源码反向控制、完整video
回归、`--hvs` Clean ARM64 845步、强制6 API ELF和默认/普通镜像隔离通过；
证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hvs-core-20261223-arm64`。
仍缺板级HVS资源、clock/power/IRQ、PixelValve时序、内存缓冲所有者和真机
像素，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HVS板级资源：新增默认关闭的`RASPI4B_HVS_RESOURCES`，从当前
运行时DTB只读校验唯一`/soc/hvs@7e400000`。基础DTB为disabled，故报告
present/inactive且不触碰硬件；active须翻译为`0xfe400000/0x8000`、GIC
IRQ129高电平、唯一firmware clock id4，且当前层拒绝未拥有的power domain。
29个DTB场景（含当前基础DTB）、9份反向控制、完整video回归、Clean `--hvs`
846步和强制7 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hvs-resources-20261223-arm64`。
尚无HVS直接MMIO与core clock事务、PixelValve、HVS IRQ或真机像素，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HVS时钟/MMIO会话：新增默认关闭的`RASPI4B_HVS`，把active HVS
资源、firmware core clock状态会话和HVS5核心组合为显式事务。start先在claim
前复用framebuffer预检，再acquire/preserve/enable clock 4，之后才写HVS；stop
先还原HVS再恢复clock，故障分段前进。直接MMIO只允许控制寄存器和DList区。
9份反向控制、完整video回归、Clean `--hvs` 857步和强制14 API ELF通过；证据
位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hvs-session-20261223-arm64`。
独占core clock当前排斥并发Unicam；尚无HVS IRQ、PixelValve、帧缓冲分配和
真机像素，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 PixelValve DSI时序核心：新增默认关闭的`BCM2711_PIXELVALVE`，按
固定v6.6定义实现PV0/DSI0与PV1/DSI1非隔行时序，含精确消隐、双时钟倍率、
24bpp/DSIV24格式、FIFO46、no-swap mux和最后VIDEN启用。停止按VIDEN→20ms→
FIFO复位→快照还原执行；9份反向控制、完整video回归、Clean `--hvs` 858步及
强制21 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-20261223-arm64`。
尚无板级窗口直接映射、IRQ/vsync/page-flip、HVS组装或真机像素，
`hardware_verified=false`。

2026-12-23 PixelValve资源：新增默认关闭的`RASPI4B_PIXELVALVE_RESOURCES`，
只读验证PV0..PV4翻译窗口、GIC IRQ与无未拥有clock/reset/power，并从固定
v6.6表登记HVS输出/通道、FIFO和PPC。25个DTB场景、7份反向控制、完整
video回归、Clean `--hvs` 859步及强制22 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-resources-20261223-arm64`。
尚无板级MMIO包装和HVS/DSI/HDMI/VEC组装，`hardware_verified=false`。

2026-12-23 HVS输出路由与PixelValve/DSI组合：HVS现有output0/1直接路径及
output3/4/5的DSP mux路由，累计14份HVS反向控制；新增PV直接MMIO和
`RASPI4B_DSI_PIPELINE`，组合HVS→DSI/面板→背光灭→PV→背光亮并实现逆序
停止和分段恢复，累计7份PV会话和8份管线反向控制。完整video回归、
`--dsi-pipeline` Clean ARM64 889步及强制33 API ELF通过；综合证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-pipeline-20261223-arm64`。
仍缺帧缓冲DMA/映射所有者、自动像素时钟推导、HVS/PV IRQ、vsync/page flip、
TE、KMS和真机像素；`hardware_verified=false`。

2026-12-23 显示管线DMA表面接入：`RASPI4B_DSI_PIPELINE`新增映射表面入口，
消费既有framebuffer表面的DMA地址/几何/pitch/顺序/alpha并在HVS前整表面flush。
当前仅接受BGR顺序，ignored/enabled alpha分别映射XRGB/ARGB，拒绝RGB、
reversed alpha和尺寸不符。强制链接发现并修正framebuffer/surface构建依赖；
管线反向控制累计12份，完整video回归、Clean `--dsi-pipeline` 891步及强制
34 API ELF通过；最终证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-pipeline-surface-20261223-arm64`。
仍无时钟自动推导、IRQ/vsync/TE、RGB/reversed alpha、KMS或真机像素，
`hardware_verified=false`。

2026-12-23 PixelValve事件与VSync IRQ：新增事件owner、PV0..PV4共享GIC路由、
Pi 4B原生独占GIC绑定及DSI管线VSync arm/disarm/take。PV1/PV4共享142必须
完整覆盖或显式断言companion quiet；停止先关GIC并恢复INTEN，未取事件阻止
stop，故障分段清理。23份相关反向控制、完整video回归、Clean
`--dsi-pipeline` 894步及强制65 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-irq-20261223-arm64`。
尚无真实GIC/时序波形、page flip/KMS/TE或真机像素，`hardware_verified=false`。

2026-12-23 PixelValve全端口：核心与板级profile现覆盖PV0/DSI0、PV1/DSI1、
PV2/HDMI0、PV3/VEC、PV4/HDMI1，包含2ppc、FIFO238/32、clock-select、隔行
even/odd场延迟、NTSC858 odd-first和even快照恢复。板级直接MMIO/原生IRQ可
接纳五端口，12份PixelValve反向控制、完整video回归、Clean
`--dsi-pipeline` 894步及强制65 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-all-ports-20261223-arm64`。
尚无HDMI/VEC encoder、HPD/EDID模式选择、音频、page flip/KMS或真机像素，
`hardware_verified=false`。

2026-12-23 BCM2711 VEC复合视频核心：新增默认关闭的`BCM2711_VEC`与显式
`--vec`构建入口。核心按固定Linux v6.6契约支持NTSC、NTSC-443、NTSC-J、PAL、
PAL-60、PAL-M、PAL-N和SECAM，校验858/864行及垂直约束，快照十四个修改
寄存器，配置BCM2711 DAC和可选定制子载波，持久写逐项回读并把`VEC_EN`放到
最后；健康stop将输出关闭、DAC四路下电并还原，故障只执行向前清理。9份源码
反向控制、完整video回归、Clean `--vec` ARM64 845步及强制7 API ELF零未解析
通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bcm2711-vec-core-20261223-arm64`。
尚无VEC DTB资源、clock 15/power domain 7事务、PV3/HVS组合、复合波形或真机
验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 Pi 4B VEC运行时：新增`RASPI4B_VEC_RESOURCES`，只读核对
`/soc/vec@7ec13000`的`0xfec13000/0x1000`、IRQ155、firmware clock15和
`/soc/power` domain7；34个libfdt场景含原厂disabled DTB。新增`RASPI4B_VEC`，
以advertised limits和108MHz目标建立显式clock range并取得独占所有权，保存
power/clock原状态，按power→108MHz→clock→VEC启用，停止按VEC→clock→power
逆序恢复，支持恢复失败重试；9份资源和12份会话反向控制全部拒绝。完整video
回归、Clean `--vec` ARM64 863步及强制14 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bcm2711-vec-session-20261223-arm64`。
尚无VEC IRQ、PV3/HVS组合、模式策略、复合波形或真机验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HVS/PV3/VEC组合：`RASPI4B_VEC`增加prepare/enable、disable/release
和output-only recovery，使VEC电源与108MHz时钟可先于编码器/DAC准备。新增
`RASPI4B_VEC_PIPELINE`固定HVS output1/channel1与PV3/VEC，start按HVS→VEC
准备→PV3→VEC/DAC使能，surface入口在硬件访问前flush完整DMA范围并仅接受
BGR/非reversed alpha。stop逆向关闭后归还VEC时钟/电源，故障按VEC输出→PV3→
HVS→VEC资源分段恢复并可重试。11份组合反向控制、完整video回归、Clean
`--vec-pipeline` ARM64 872步及强制25 API ELF零未解析通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-20261223-arm64`。
尚无PV3 IRQ/VSync、HPD/模式策略、复合电气/时序波形或真机验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 VEC管线VSync：`RASPI4B_VEC_PIPELINE`接入PV3 `VFP_START`事件
owner与独占GIC IRQ138，只有HVS/PV3/VEC全链路活动后才能arm；pending事件
阻止disarm，停止先关GIC、恢复INTEN和detach，故障恢复先解除VSync所有权再
执行VEC输出→PV3→HVS→VEC资源清理。组合源码反向控制累计18份全部拒绝；
完整video回归、Clean `--vec-pipeline` ARM64 875步及强制28 API ELF零未解析
通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-irq-20261223-arm64`。
尚无真实GIC138/时序波形、page flip、HPD/模式策略、KMS或真机复合输出验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HDMI观察核心：新增默认关闭的`BCM2711_HDMI`，绑定调用者的十组
HDMI0/1窗口并只读`HDMI_CORE_REV`/`HDMI_HOTPLUG`；拒绝全1或错误读且只发布
完整快照，connected限bit0。4份反向控制、完整video回归、Clean `--hdmi-core`
ARM64 845步及强制3 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-core-20261223-arm64`。
尚无时钟/复位/PHY/L2 IRQ/HPD/DDC/音频或真机验收，`hardware_verified=false`。

2026-12-23 Pi 4B HDMI显式观察：新增`RASPI4B_HDMI_OBSERVE`，把HDMI0/1
十窗口与firmware HSM clock13状态会话结合；开启clock13并确认配置频率非零后才
读取CORE_REV/HOTPLUG，完成后恢复原时钟状态。恢复失败保留所有权供下一调用
重试。6份反向控制、完整video回归、Clean `--hdmi-observe` ARM64 857步及
强制9 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-observe-20261223-arm64`。
尚无DVP复位/PHY/L2 IRQ/DDC/音频或真机验收，`hardware_verified=false`。

2026-12-23 BCM2711 HDMI安全停流：核心与`RASPI4B_HDMI_OBSERVE`新增受控reset，
清`HDMI_DVP_CTL`并置位`HDMI_CLOCK_STOP.PIXEL`，两次写均barrier/回读。失败保留
clock13及FAULT，recover先完成幂等停流再恢复时钟。7份核心和7份会话反向控制
全部拒绝，完整video回归、Clean ARM64 857步及强制12 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-dvp-stop-20261223-arm64`。
尚无外部reset provider/PHY/L2 IRQ/DDC/音频或真机验收，`hardware_verified=false`。

2026-12-23 HDMI HSM/BVB时钟规划与会话：新增`BCM2711_HDMI`的
`bcm2711_hdmi_clock_plan`和默认关闭的`RASPI4B_HDMI_CLOCKS`。规划按HDMI0/1
600/340MHz上限、120MHz HSM下限及148.5/297MHz BVB阈值生成目标；双会话确认
firmware clock 13/14声明上限，以原频率和目标建立范围，设置精确频率并开启。
stop按BVB→HSM校验漂移、关闭、恢复原频率/状态及release；失败保留所有权，
recover_close忽略漂移并可重试。6份反向控制、完整video回归、Clean
`--hdmi-clocks` ARM64 856步、强制11 API ELF零未解析及默认镜像隔离通过；证据
位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-clocks-20261223-arm64`。
尚无DVP共享clock gate/reset、clock27、PHY、L2 IRQ、HPD/DDC/EDID、音频、
PixelValve/HVS组合、KMS或真机验收，`hardware_verified=false`，全部20类硬件
目标仍未完成。

HDMI DVP共享门控阶段（2026-12-23）：新增默认关闭的`BCM2711_DVP`和
`RASPI4B_HDMI_DVP`，共享0xfef00000的MISC_CONFIG寄存器，为HDMI0/1提供独立
active-low gate租约。start/stop通过RMW、barrier和回读确认位状态，失败保留租约
和FAULT，recover只恢复自己的位并拒绝其他位漂移；release要求门位已恢复。固定
v6.6 reset-simple没有reset_us，reset明确返回ENOTSUP而不伪造脉冲成功。12份
核心/BSP测试、6份反向控制、完整video回归、Clean `--hdmi-dvp` ARM64 846步、
强制17 API ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-dvp-20261223-arm64`。
尚无真实外设DVP reset脉冲、clock27、PHY、L2 IRQ、HPD/DDC/EDID、音频、
PixelValve/HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件
目标仍未完成。

HDMI L2边界阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_L2`与
`RASPI4B_HDMI_L2`。核心只接管同一`0xfef00100/0x30` edge-L2中尚未屏蔽的
HDMI0六线或HDMI1六线，mask/clear分别使用write-one寄存器，只修改本端口位并
做barrier/回读；外部mask漂移或清除未屏蔽线时锁存FAULT并保留租约。板级会话
从已校验的HDMI资源取得共享窗口与线列表，不触碰其他26条L2线。6份反向控制、
完整video回归、Clean `--hdmi-l2` ARM64 847步、强制20 API ELF零未解析及
默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-20261223-arm64`。
尚无GIC父中断attach/enable、HPD事件策略、PHY、DDC/EDID、音频、PixelValve/
HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI L2 GIC父中断阶段（2026-12-23）：`BCM2711_HDMI_L2`新增共享GIC128父中断
owner，仅在L2全32线屏蔽时attach；enable要求存在已解屏蔽的拥有租约和有效分发器，
ISR只清除并分发本模块拥有的pending线。父中断开启时拒绝修改子mask；attach、
detach、mask漂移或ISR分发失败会保留父/子所有权，`parent_recover_close`按关闭
父源、恢复mask/clear、释放租约、detach顺序清理。6份父中断源码反向控制、完整
video回归、Clean `--hdmi-l2` ARM64 847步、强制32符号ELF零未解析及默认镜像
隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-parent-20261223-arm64`。
尚无HPD GPIO/DDC事务、EDID模式策略、PHY、音频、PixelValve/HVS组合、KMS或
真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI HPD事件阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_HPD`与
`RASPI4B_HDMI_HPD`，只暴露L2的HDMI0/1 HPD两条子线。ISR只锁存
connected/removed事件，线程上下文通过clock13保护的HDMI观测读取hotplug并发布
连接状态；观测失败保留pending和旧状态并锁存fault，恢复/close按显式顺序清理。
6份反向控制、完整video回归、Clean `--hdmi-hpd` ARM64 861步、强制14符号ELF
零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-hpd-20261223-arm64`。
尚无实际HPD GPIO/DDC事务、EDID模式策略、PHY、音频、PixelValve/HVS组合、KMS
或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI VC5时序规划阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_TIMING`，
按Linux v6.6 `vc5_hdmi_set_timings`计算HDMI0/HDMI1的HORZA/HORZB、
VERTA0/1、VERTB0/1、MISC_CONTROL、VID_CTL和调度器位。规划器严格校验时序
顺序和每个VC5字段的实际位宽，支持双像素重复、隔行奇偶场VBP和同步极性，
任何越界均在发布前拒绝。6份源码反向控制、完整video回归、Clean
`--hdmi-timing` ARM64 845步、强制1 API ELF零未解析和默认镜像隔离通过；
证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-timing-20261223-arm64`。
尚无HDMI寄存器写入、PHY、调度器激活、PixelValve/HVS组合、DDC/EDID模式选择、
音频、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI时序写入会话阶段（2026-12-23）：`BCM2711_HDMI_TIMING`新增寄存器会话，在
clock13所有权下快照HD窗口的scheduler/HORZ/VERT/MISC八个寄存器，按VC5规划
写入并在每次持久写后barrier/回读。stop恢复全部快照；快照不完整时recover只
清理会话，不重放不可靠寄存器值。板级`raspi4b_hdmi_apply_timing`和
`raspi4b_hdmi_restore_timing`复用clock13及DVP安全停流。4份会话反向控制、完整
video回归、Clean `--hdmi-observe` ARM64 858步、强制7符号ELF零未解析及默认镜像
隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-timing-session-20261223-arm64`。
尚无调度器激活、PHY、PixelValve/HVS组合、DDC/EDID模式选择、音频、KMS或真机
显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI PHY规划阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_PHY`，按Linux
v6.6 VC5 HDMI PHY频段表计算TMDS→VCO/分频、RM offset、clock word select、
VCO增益/电流和四路lane振幅规划；HDMI0和HDMI1分别使用原厂lane映射。
严格拒绝HDMI1超过340MHz、任意端口超过600MHz或无效输入，失败不修改输出。
6份源码反向控制、完整video回归、Clean `--hdmi-phy` ARM64 845步、强制1 API
ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-phy-plan-20261223-arm64`。
尚无PHY寄存器写入、复位序列、调度器/控制器激活、DDC/EDID、音频、KMS或真机
显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI PHY寄存器会话阶段（2026-12-23）：`BCM2711_HDMI_PHY`新增快照/写入/恢复
会话，在clock13所有权下覆盖18个PHY/RM寄存器。apply按Linux v6.6 VC5顺序
执行reset/powerdown、PLL/RM/lane配置和逐写回读；stop先隔离TX/PLL再恢复完整
快照，快照不完整时recover只清理状态，不重放不可靠值。板级
`raspi4b_hdmi_apply_phy`与`raspi4b_hdmi_restore_phy`复用clock13与PHY白名单。
6份会话反向控制、完整video回归、Clean `--hdmi-observe` ARM64 859步、强制7符号
ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-phy-session-20261223-arm64`。
尚无调度器/控制器激活、PixelValve/HVS组合、DDC/EDID模式选择、音频、KMS或真机
显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI调度器集成阶段（2026-12-23）：`BCM2711_HDMI_TIMING`的scheduler状态机
负责VID_CTL、MODE_HDMI、HDMI_ACTIVE轮询和保存/恢复；板级提供
`raspi4b_hdmi_start_scheduler`/`stop_scheduler`，复用clock13白名单并强制
timing与PHY已经应用。活动期间拒绝下游恢复和close，故障由recover按顺序清理。
5份调度器反向控制、11份板级反向控制、完整video回归、Clean
`--hdmi-observe` ARM64 859步、强制2 API ELF零未解析和默认镜像符号隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-scheduler-20261223-arm64`。
下一步接入PixelValve/HVS像素源、DDC/EDID、音频、KMS和真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI输出组合集成阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_PIPELINE`，
将HDMI0/HDMI1分别接到HVS output4/5与PV2/PV4，并由pipeline统一管理
clock13/14、timing、PHY、PV和scheduler的生命周期。任一启动或停止阶段失败
后保留明确阶段状态，通过逆序recover_close收敛；surface适配先刷完整DMA范围。
完整video回归、11份pipeline反向控制、Clean `--hdmi-pipeline` ARM64 869步、
强制6 API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-pipeline-20261223-arm64`。
下一步是DDC/EDID模式选择、音频、KMS、boot接入和真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI DDC/EDID阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_DDC`和
`RASPBERRYPI_EDID_TIMING`。HDMI板级会话接入HDMI专属BSC/auto-I2C窗口，快照
BSC控制状态、释放auto-I2C、以97.5kHz读取0x50 EDID，支持32字节FIFO分段、
E-DDC segment 0x30和0x54字节寄存器白名单；失败保留fault并由recover_close
清理，清理失败继续保留板级故障。E-DDC读取的完整EDID现在会填充解析后的
`raspberrypi_edid_info_s`，pipeline新增`raspi4b_hdmi_pipeline_start_edid`入口
读取EDID、解析首个详细时序并启动输出。新增DDC核心、EDID timing与板级
DDC/EDID测试，覆盖block 2 segment、多块、额外块拒绝、NOACK、超时、恢复失败
和pipeline EDID入口。完整video回归、4份DDC反向控制、Clean
`--hdmi-pipeline` ARM64构建、强制7 API ELF零未解析和默认镜像符号隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-ddc-edid-20261223-arm64`。
尚无真实显示器DDC/Sr/STOP/clock-stretch/热插拔、扩展块模式策略、音频、KMS、
boot模式选择和真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI MAI音频阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_AUDIO`，按Linux v6.6
VC5 HDMI路径计算PCM MAI控制/格式/阈值、通道映射、Audio Packet、CTS/N与CRP配置，
并提供HDMI0/1 HD窗口寄存器的快照、逐写回读、恢复和故障清理会话；板级
`raspi4b_hdmi_apply_audio`通过clock13配置速率、释放auto-I2C之外的资源并
只开放音频寄存器白名单。新增规划/会话/板级测试，覆盖48k/44.1k、2/5/8声道、
非法参数、寄存器故障恢复和中断拒绝。完整video回归、配置隔离、Clean
`--hdmi-audio` ARM64 845步、强制6 API ELF零未解析和默认镜像符号隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-20261223-arm64`。
尚无真实HDMI音频DMA、infoframe/声道电气输出、音频驱动节点、时钟持续租约、音频
编解码和真机播放验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI Audio InfoFrame阶段（2026-12-23）：新增默认关闭的`bcm2711_hdmi_audio_infoframe`
构造/校验和VC5 Packet RAM写入路径，校验CEA-861头、长度、声道载荷和checksum，
按Audio信息包ID 4停止旧包、将10字节载荷按小端写入0x24步长槽位并清空剩余
槽位后启用；板级`raspi4b_hdmi_apply_audio_infoframe`通过共享packet窗口和
HD音频窗口白名单调用，失败保留fault。完整video回归、3份InfoFrame反向控制、
Clean `--hdmi-audio` ARM64 846步、强制9 API ELF零未解析和默认镜像符号隔离
通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-infoframe-20261223-arm64`。
尚无真实Power/DMA提交、InfoFrame真机解析、音频播放、音频电气或HDMI接收端验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI音频DMA阶段（2026-12-23）：新增BCM2835 DMA的memory-to-peripheral单次
传输接口，按Linux v6.6控制块位编码DREQ、固定目标地址、源地址递增、WAIT_RESP
和INT完成条件，失败/超时自动reset；新增`BCM2711_HDMI_AUDIO_DMA`会话，按
HDMI0/1选择DREQ10/17，接收调用者验证过的DMA通道、32字节对齐控制块和DMA地址，
提交前拒绝未初始化/无效/占用通道，失败保留FAULT并由recover_close清理。板级
HDMI资源解析明确暴露audio DMA DREQ，`raspi4b_hdmi_submit_audio_dma`把
`HD_MAI_DATA`（HDMI0 +0x1c，HDMI1 +0x3c）作为固定外设地址接入。完整video
和DMA回归、配置隔离、Clean `--hdmi-audio` ARM64 848步、强制6 API ELF零
未解析及默认镜像DMA符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-dma-20261223-arm64`。
尚无真实连续音频流、DREQ握手时序、DMA中断、MAI FIFO underflow/overflow、
InfoFrame接收端、音频节点或真机播放验收，`hardware_verified=false`，全部20类
硬件目标仍未完成。

HDMI音频生命周期阶段（2026-12-23）：`RASPI4B_HDMI_PIPELINE`和板级HDMI会话现在
常驻持有一个`BCM2711_HDMI_AUDIO`会话，apply后保持寄存器快照与所有权直到显式
stop；`raspi4b_hdmi_stop_audio`负责恢复host寄存器，重复apply返回忙，未stop
不能关闭HDMI会话，故障由板级recover_close先清理音频寄存器再关闭其余组件。
新增板级生命周期、重复apply、中断拒绝和stop后close测试，修复临时会话
`uninitialize`误报忙的问题；强制DMA/InfoFrame/音频入口ELF零未解析。完整video
回归、Clean `--hdmi-audio` ARM64 864步、强制2 API生命周期ELF零未解析和默认
镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-lifecycle-20261223-arm64`。
尚无真实MAI持续音频流、DMA中断、I2S/音频节点、HDMI接收端解析或真机播放验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC寄存器会话阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC`与
`RASPI4B_HDMI_CEC`。该阶段最初的寄存器会话一度把内部CPU mask纳入所有权；随后
按Linux v6.6 Pi 4B VC5的外部AON L2路径校正为只管理CEC窗口，不再依赖或改写
内部CPU状态/mask。当前会话快照CEC配置和TX数据，支持40 kHz分频、逻辑地址、
最长16字节发送与有界完成轮询、接收长度检查、持久写回读以及故障后的前向恢复。
板级`raspi4b_hdmi_cec_*`通过clock13租约执行启用、地址、收发和停止，启用后持续
保持时钟和寄存器所有权，正常stop后释放，异常保留供`recover_close`清理；默认
配置以及QEMU配置均不启用该功能。该阶段的初始完整video回归和ARM64构建证据
保留在`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-20261223-arm64`；
中断路径由下一阶段补齐，故本阶段记录不能视为完整CEC支持。

HDMI CEC中断事件阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC_IRQ`与
`RASPI4B_HDMI_CEC_IRQ`，并按Linux v6.6 Pi 4B VC5路径把CEC TX/RX视为外部
AON L2线而不是内部CPU mask。CEC寄存器会话只管理CEC窗口，事件核心在外部中断
上下文锁存cec-tx/cec-rx，在线程上下文解码TX结果、清receive latch并捕获最长
16字节RX消息；事件pending在临界区内维护，未读接收消息不会被新帧覆盖。
板级共享L2层用一个端口租约同时服务HPD和CEC客户端，按HDMI0/HDMI1真实端口位
各自解除和屏蔽两条线，不改变其他四线；CEC服务要求clock13持续持有。完整
video回归、CEC/CEC IRQ反向控制、配置隔离、清洁`--hdmi-cec` ARM64 864步构建、
强制CEC/CEC IRQ API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-irq-20261223-arm64`。
尚无CEC协议状态机、L2/GIC父级自动启用、CEC适配器、OS节点、物理总线电气、
电源序列、显示器握手或源/接收端真机验收，`hardware_verified=false`，全部20类
硬件目标仍未完成。

HDMI CEC协议阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC_PROTOCOL`与
`RASPI4B_HDMI_CEC_PROTOCOL`，并增加不轮询的`bcm2711_hdmi_cec_session_transmit_start`
异步启动入口。协议核心校验1..16字节CEC消息，维护4项FIFO发送队列、1..5次
总尝试上限、NACK重试和超时故障锁存，队列和活动帧状态在短临界区内维护，硬件
回调在临界区外执行；RX使用单槽背压，未取走接收帧时拒绝覆盖。板级所有者把
寄存器启动、CEC事件核心、共享L2客户端和协议队列串联起来，按TX/RX事件完成
重试与接收转交，正常停止先确认协议空闲和事件清空再屏蔽L2，故障恢复按
协议→事件→L2→寄存器会话的顺序清理。完整video回归、协议与板级反向控制
（共8项）、配置隔离、清洁`--hdmi-cec`和默认ARM64构建（后者866步）、强制
协议/板级API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-protocol-20261223-arm64`。
尚无GIC父级自动启用、CEC适配器、OS节点、物理总线电气、电源序列、显示器
握手或源/接收端真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI L2共享GIC父中断租约阶段（2026-12-23）：`RASPI4B_HDMI_L2`控制器新增引用计数
管理父中断租约，首个客户端取得租约时仅attach GIC128，客户端可先停用父中断修改
专属子线后再arm；多个HPD/CEC客户端共享父中断，最后一个租约释放时才disable并
detach。旧的显式父中断API在托管租约存在时返回忙，避免绕过引用计数。板级HPD和
CEC IRQ所有者改为按租约执行acquire→disarm→client start→arm、disarm→client
stop→release，操作或恢复失败时根据已持有状态回滚或转入控制器recover_close。
完整video回归（新增L2租约2项、HPD托管父中断3项反向控制）、配置隔离、清洁
`--hdmi-cec`和默认ARM64构建通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-parent-lease-20261223-arm64`。
尚无真实GIC128投递、物理HDMI总线/HPD电气事件、CEC互操作、适配器或OS节点验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级运行所有者阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_CEC_RUNTIME`，
以独立所有者显式串联HDMI clock13与CEC寄存器会话启用、逻辑地址、共享L2/GIC128
父中断租约、CEC事件核心、协议发送队列及接收背压。只有显式start才操作硬件，
发送校验发起地址与逻辑地址一致，正常stop按协议→L2/GIC→寄存器会话顺序释放，
故障按协议恢复→父中断/事件清理→HDMI/寄存器清理处理并保留可重试状态。完整
video回归（含运行时3项反向控制）、配置隔离、清洁`--hdmi-cec`与默认ARM64构建、
强制9 API runtime ELF零未解析及默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-runtime-20261223-arm64`。
尚无真实GIC128投递、物理CEC总线电气、HDMI时钟/电源序列、CEC适配器、OS节点或
源/接收端互操作验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC字符设备阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC_DEV`，提供
独占CEC字符设备适配器：open建立句柄，START设置逻辑地址并启动，ioctl支持地址
设置/查询、状态与显式恢复，write提交1..16字节帧，read取走一帧；使用互斥锁
串行化设备状态，拒绝中断上下文、未启动、空帧、溢出、错误访问模式和未授权
注销。完整media回归（含2项设备反向控制）、配置隔离、清洁`--hdmi-cec`与默认
ARM64构建、强制设备API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-dev-20261223-arm64`。
尚无真实`/dev/cec`节点执行、CEC framework适配器、物理总线电气、源/接收端
协议互操作或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级设备绑定阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_CEC_DEV`，
把显式CEC运行时绑定到独占`/dev/cec0`字符设备。设备open不启动硬件，START
经运行时完成逻辑地址与L2/GIC/协议启动，write最多16字节帧，read一次取一帧；
已启动时地址切换要求发送队列空闲且必须经过HDMI寄存器更新，设备故障保留
所有权并由显式recover_close清理。完整video回归、配置隔离、清洁`--hdmi-cec`
与默认ARM64构建、强制3 API绑定ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-board-dev-20261223-arm64`。
尚无真实`/dev/cec0`执行、自动启动注册、CEC framework适配器、物理总线电气、
源/接收端互操作或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级服务与显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_CEC_SERVICE`与`RASPI4B_HDMI_CEC_CLI`。服务组合器解析当前Pi 4B活动HDMI0 DTB，按HDMI→L2控制器→L2会话→CEC runtime→独占字符设备的顺序绑定，初始化不访问硬件；`cec open`只绑定资源与`/dev/cec0`，`cec start ADDR`才启用clock13、CEC、L2/GIC128和协议队列。runtime现显式启动/停止L2 session，服务按device→runtime→L2→控制器→HDMI逐层关闭，初始化失败和恢复路径逐层恢复后关闭并保留首个错误。完整video回归（新增服务2项、shell2项反向控制）、配置隔离、清洁`--hdmi-cec`877步和默认844步ARM64构建、CEC对象30个未解析引用零缺失及默认镜像符号隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-cli-20261224-arm64`。尚无真实`/dev/cec0`执行、GIC128投递、物理CEC总线电气、CEC framework适配器、适配显示的KMS/OS节点或源/接收端真机互操作验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI热插拔显示服务阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_DISPLAY`，组合活动HDMI0/1的HPD、共享L2、EDID读取和HVS/PixelValve/HDMI pipeline；新增不消费pending边沿的HPD只读观察接口、pipeline的surface+EDID启动入口和`--hdmi-display`专用配置。显式start依次启动L2/HPD、观察当前连接状态，仅在connected时读EDID并启动显示；HPD service先停止视频释放clock13，再消费connected/removed边沿，connected需显式重新start，removed保持HPD并断开视频。stop按video→HPD→L2释放，失败恢复按video→HPD→L2逐层清理；初始化无硬件访问。完整video回归（含3项display反向控制、HPD observe回归）、配置隔离、清洁`--hdmi-display`877步和默认844步ARM64构建、显示服务对象未解析引用零缺失及默认镜像符号隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-20261224-arm64`。尚无显式shell/boot调用入口、真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示显式入口与EDID协商阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_DISPLAY_CLI`，提供显式`hdmi open|start|service|status|stop|close|recover`命令；显示服务现持有framebuffer session，`hdmi start`在确认连接后先读EDID、按首选时序分配匹配的RGB/BGR framebuffer，再启动HVS/PixelValve/HDMI pipeline。service先停止视频释放clock13再消费HPD边沿，connected要求再次显式start，removed保持HPD并关闭视频；stop按video→framebuffer→HPD→L2释放，恢复路径逐层推进。`--hdmi-display`启用pipeline、HPD、L2、framebuffer bus/platform和CLI，且HDMI音频代码按`BCM2711_HDMI_AUDIO`条件隔离以保持视频专用镜像可链接。完整video回归（含display 3项、display shell2项反向控制）、配置隔离、清洁`--hdmi-display`883步和默认844步ARM64构建、启用镜像含`hdmi`命令与全部display入口、默认镜像无display符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-cli-20261224-arm64`。尚无真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI热插拔重协商修复阶段（2026-12-24）：显示服务在HPD service消费边沿前通过统一`display_stop_video`释放pipeline与EDID匹配的framebuffer，确保断线后释放clock13与framebuffer资源、重插后显式`hdmi start`可重新读取EDID并创建新framebuffer；同时修正无故障recover路径识别framebuffer并清理、`hdmi start`成功后清除reconnect状态。完整video回归（新增断线不释放framebuffer反向控制，共display4项、display shell2项反向控制）、配置隔离、清洁`--hdmi-display`883步与默认844步ARM64构建、启用镜像符号存在及默认镜像隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-reconnect-20261224-arm64`。尚无真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示framebuffer节点阶段（2026-12-24）：`RASPI4B_HDMI_DISPLAY`与`RASPI4B_HDMI_DISPLAY_CLI`在EDID匹配framebuffer注册成功后，通过新增的附加式framebuffer设备接口发布`/dev/fb0`。该接口不重复分配、不拥有显示服务的session；停止或断线时先注销节点再释放surface，重插后重新attach新节点。保留既有`RASPI4B_FRAMEBUFFER_DEV`早期预留约束不变，HDMI显示配置可在无early配置下独立编译动态fbdev桥接源。完整video回归（含framebuffer设备1项反向控制、display4项和display shell2项反向控制）、配置隔离、清洁`--hdmi-display`885步与默认844步ARM64构建、启用镜像包含`hdmi`命令/显示服务/fbdev attach入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-fbdev-20261224-arm64`。尚无真实`/dev/fb0`挂载、HPD/DDC/EDID、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示VSync事件阶段（2026-12-24）：HDMI pipeline新增PV2/PV4 VFP_START事件所有权、PixelValve IRQ attach/arm/enable/disarm/stop/recover生命周期，HDMI1共享IRQ142时要求显式确认DSI1静默，stop/recover先释放VSync IRQ再停PixelValve。显示服务与显式`hdmi`命令新增`vsync`查询入口，视频活动时按需arm并取走`VFP_START`事件（0x80），停止前自动disarm；`--hdmi-display`补齐generic PixelValve IRQ/event依赖。完整video回归（HDMI pipeline反向控制增至14项、display4项、display shell2项、framebuffer device1项）、配置隔离、清洁`--hdmi-display`888步和默认844步ARM64构建、启用镜像包含vsync/display/command符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-vsync-20261224-arm64`。尚无真实GIC133/142投递、HPD/DDC/EDID、VSync/页翻转锁相、KMS/OS显示节点或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI页翻转生命周期阶段（2026-12-24）：HVS5核心新增prepare→commit→complete/abort页翻转状态机，只在非重叠的调用者保留槽位写入同尺寸、格式和stride的备用DList；commit在关中断区间内写入`DISPLIST`、丢弃旧VFP_START并记录事件服务计数，complete只在新的`VFP_START`服务后读取`DISPLACT`等于目标槽位时提交新framebuffer，否则保留pending；commit后禁止abort，读写错误锁存FAULT并走recover。板级HVS会话保留时钟/MMIO所有权，HDMI pipeline公开页翻转入口并要求先拥有活动VSync；PixelValve事件服务计数只在真正清除并记录自有事件时递增。完整video回归（HVS反向控制18项、HDMI pipeline反向控制17项，display4项、display shell2项、framebuffer device1项，PixelValve events7项）、配置隔离、清洁`--hdmi-display`888步和默认844步ARM64构建、启用镜像包含核心/会话/pipeline页翻转符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-page-flip-20261224-arm64`。尚无真实GIC133/142投递、HPD/DDC/EDID、真实VSync/页翻转锁相、显示服务双缓冲/CLI或KMS/OS显示节点，无真机像素或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示服务双缓冲与显式换页阶段（2026-12-24）：显示服务新增与framebuffer session分离的HVS换页缓冲对象：前缓冲仍由firmware framebuffer session和`/dev/fb0`持有，后缓冲使用板级`kmm_memalign`、identity物理映射、`0xc0000000` DMA别名和整面cache clean，并校验P4B RAM窗口、32位上限、完整前后区间不重叠及同尺寸/格式/stride。`hdmi flip prepare|commit|poll`分别完成备用DList写入与VSync武装、关中断提交、新VFP_START后读`DISPLACT`确认；`hdmi abort`只撤销未提交显示列表。完成后交换前后缓冲所有权但保留内部缓冲对，停止和失败恢复严格在pipeline stop/recover之后释放私有后缓冲；`/dev/fb0`继续绑定原始framebuffer，后缓冲不通过该节点暴露。完整video回归（显示服务反向控制7项、display shell2项、HDMI flip buffer5项，HVS反向控制18项、HDMI pipeline反向控制18项）、配置隔离、清洁`--hdmi-display`890步和默认844步ARM64构建、启用镜像包含display/flip/pipeline/command符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-page-flip-20261224-arm64`。尚无真实HPD/DDC/EDID、GIC133/142投递、真实VSync/页翻转锁相、显示节点双缓冲页翻转语义、KMS/OS显示节点、物理像素或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²C显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_I2C_CLI`与`--i2c-cli`专用构建。`i2c status|open|read|write|close`复用已注册的`/dev/i2c0..6`和`I2CIOC_TRANSFER`，显式选择7位地址与100..400kHz频率；读写各执行一次有界1..32字节传输，所有参数在ioctl前验证，不扫描、不reset、不自动重试，不在启动时访问总线。完整I²C回归（新增shell单元及5项反向控制、原有资源81场景、总线676故障、BSC 1556 MMIO场景）、配置隔离、清洁`--i2c-cli`869步和默认844步ARM64构建、启用镜像包含i2c命令与boot状态入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-cli-20261224-arm64`。尚无真实排针接线/电平、外设ACK/寄存器读写、i2c0mux物理通道、时钟漂移、热插拔或长期压力验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_SPI_CLI`与`--spi-cli`专用构建。`spi status|open|read|write|exchange|close`复用已注册的normal `/dev/spi0/3/4/5/6`和`SPIIOC_TRANSFER`，显式选择原生CS0/1、MODE0..3与1 kHz..125 MHz；每种数据操作只发起一次1..32字节、8位、末尾取消片选的传输，所有参数在ioctl前验证，不扫描、不reset、不自动重试，不在启动时访问总线。完整SPI回归（新增shell单元及8项反向控制、normal/AUX核心与故障注入、字符层、节点与启动恢复、DTB资源及总线生命周期）、配置隔离、清洁`--spi-cli`869步和默认844步ARM64构建、启用镜像包含SPI命令与启动状态入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-cli-20261224-arm64`。尚无真实排针接线/电平、外设命令与寄存器读写、片选/SCLK时序、模式/频率精度、热插拔或长期压力验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

CSI摄像头显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_CAMERA_CAPTURE_CLI`与`--camera-cli`专用构建。`camera status|open|capture|close|recover`在当前DTB/overlay下显式建立传感器供电与I²C识别、程序配置和固定帧池，`open`不启动采集；`capture`按256字节分块读完一帧并报告长度、CRC32与非零字节数，第一读启动stream，`close`先停采集再按帧池/Unicam/传感器恢复释放，`recover`只重试显式故障。完整CSI回归（新增shell单元及5项反向控制，原有Unicam、传感器probe、帧池、IRQ/stream、采集设备与服务反向控制）、配置隔离、清洁`--camera-cli`893步和默认844步ARM64构建、启用镜像含摄像头命令与服务入口、默认镜像无相关符号及不启用启动注册通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-camera-cli-20261224-arm64`。尚无真实CSI排线/摄像头供电与I²C识别、IMX219/OV5647模式配置、帧数据/CRC、GIC134/135 IRQ、热插拔或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²S显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_I2S_CLI`与`--i2s-cli`专用构建。`i2s status|open|format|restore|write|read|close|recover`显式选择xosc/DSI时钟源并打开`/dev/i2s0`，`format`校验采样率8000..384000Hz、16/24/32位、TX/RX方向及1..1000000us超时；读写各执行一次4字节FIFO字对齐、最多256字节的原始传输，失败不重放并通过`restore`/`recover`显式恢复，启动不配置或访问流。完整I²S回归（新增shell单元及7项反向控制，原有核心、时钟适配、资源、总线、字符层、音频包装及tone测试）、配置隔离、清洁`--i2s-cli`866步和默认844步ARM64构建、启用镜像含i2s命令与音频入口、默认镜像无相关符号且不启用启动注册通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2s-cli-20261224-arm64`。尚无真实BCM/I²S排针电平、PCM时钟精度、FIFO欠载/溢出、DMA音频、外接编解码器/接收端、热插拔或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

UART显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_UART_CLI`与`--uart-cli`专用构建。`uart status|open|config|write|read|flush|break|rts|modem|close|recover`只选择已注册的`/dev/ttyS2..5`，通过真实termios配置5..8位、校验、停止位、RTS/CTS与有界超时；每个读写执行一次最多128字节的传输，break为1..400ms，modem/RTS经现有TIOCM路径，错误不重放并通过显式restore/recover关闭。完整serial回归（新增shell单元及6项反向控制，原有PL011、IRQ、RX、字符设备、manager与boot组合）、配置隔离、清洁`--uart-cli`871步和默认844步ARM64构建、启用镜像含uart命令与manager入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cli-20261224-arm64`。尚无真实UART2..5排针/TTL电平、对端波特率/帧格式、GIC153中断、break/CTS/RTS物理信号、热插拔或长期故障恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SD块设备显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_SD_CLI`与`--sd-cli`专用构建。`sd status|open ro|rw|read sector|write sector byte|close`通过真实`open_blockdriver`打开已注册的`/dev/mmcsd0`，先读geometry再按512字节扇区范围校验；只读会话始终可用，写入仅在`RASPI4B_SD_WRITE`下开放并继续受现有FAT数据分区写边界约束。命令不扫描、不自动切换写权限、不重放扇区，启动时不访问介质。完整storage回归（新增只读/写两种ABI的SD shell单元及反向控制）、配置隔离、清洁`--sd-cli`846步和默认844步ARM64构建、启用镜像含sd命令与块驱动入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-sd-cli-20261224-arm64`。尚无真实SD卡扇区读写、介质错误/热插拔、FAT分区边界真机验证、写回数据持久性或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Watchdog显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_WATCHDOG_CLI`与`--watchdog-cli`专用构建。`wdt status|open|timeout|start|feed|stop|close`只操作已注册的`/dev/watchdog0`；timeout限制1000..60000ms，feed为1..16次有界keepalive，stop/close始终尝试关狗，失败保留错误供显式关闭，启动时不访问或启动看门狗。完整watchdog回归（新增shell单元及4项反向控制，原有PM、设备、guard、共享期限与故障测试）、配置隔离、清洁`--watchdog-cli`853步和默认844步ARM64构建、启用镜像含wdt命令与PM/设备入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-cli-20261224-arm64`。尚无真实看门狗超时复位、暂停/停止、硬件寄存器异常、长时间guard共存或复位后启动恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RNG显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_RNG200_CLI`与`--rng-cli`专用构建。`rng status|open random|urandom|read bytes|close`只打开已注册的已播种`/dev/random`或`/dev/urandom`；读取1..4096字节并只输出长度、CRC32，不打印随机字节；命令不访问原始RNG200寄存器、不重新播种、不自动恢复或启动时采样。完整RNG200回归（新增shell单元及反向控制，原有RNG200、会话、ChaCha20、随机设备、DTB与配置模型）、配置隔离、清洁`--rng-cli`850步和默认844步ARM64构建、启用镜像含rng命令与随机生成器入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng-cli-20261224-arm64`。尚无真实RNG200播种、熵质量/健康字统计、随机节点连续读取、端口复用、断电/低功耗或长期并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Framebuffer显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_FRAMEBUFFER_CLI`与`--framebuffer-cli`专用构建。`fb status|open|fill RGB32HEX|color R,G,B[,A]|blank mode|close`只打开已注册的`/dev/fb0`，通过真实framebuffer ioctl读取宽高、pitch、bpp、长度及`FBIOGET_VSCREENINFO`位域；`fill`以1024字节分块沿真实write路径填满帧缓冲，由设备层逐次flush，`color`只按设备报告的RGB/RGBA位域转换8位分量，alpha字段存在时必须显式给出alpha，拒绝未知格式、越界分量和偏移；`blank`只调用设备公开的`FBIOSET_BLANK`路径，不猜颜色偏移、不修改显示模式。完整video回归（新增framebuffer shell单元、12项shell反向控制和既有HVS/HDMI/DSI/frame设备测试）、配置隔离、清洁`--framebuffer-cli`857步和默认844步ARM64构建、启用镜像含fb命令与framebuffer入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-fb-color-cli-20261224-arm64`。尚无真实HDMI/DSI显示、HPD/DDC、物理像素、颜色布局、刷新/VSync或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。


GPIO显式字符读写阶段（2026-12-24）：`RASPI4B_GPIO_CLI`的`gpio open`在节点注册后打开对应`/dev/gpioN`，新增`gpio read`与`gpio write 0|1`经真实`GPIOC_READ/WRITE`执行；输入引脚写由字符设备返回`EPERM`，未打开、非法值、ioctl错误和文件关闭失败均显式返回并保留会话。`close`与`recover`改为先关闭文件，再关闭节点和IRQ路由，避免字符设备打开引用阻止节点注销。完整GPIO回归（新增5项shell反向控制及文件故障、关闭顺序和输入写拒绝测试）、配置隔离、清洁`--gpio-cli`854步和默认844步ARM64构建、启用镜像含GPIO命令/节点/字符设备注册入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-io-cli-20261224-arm64`。尚无真实GPIO2..27排针电平、逻辑分析仪、GIC145/146边沿、任务信号或高负载并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI bulk端点关闭阶段（2026-12-24）：公共xHCI新增`xhci_bulk_close`，只退役一个已归属的bulk endpoint；Running先Stop、Halted先Reset、Stopped直接继续，核对Stopped后用Drop-only Configure Endpoint并确认Disabled，成功才清空端点对象、保留的ring和数据映射。该路径不重加端点、不发USB控制请求、不改Slot/配置/其他端点；任何阶段失败保留对象/ring/数据并隔离设备，重复关闭拒绝，直至显式Slot close或确认Halted。完整USB回归新增关闭单元（4个成功退役、7阶段故障、12预检/状态拒绝、5项源码反向控制）及既有HID/存储启动测试、配置隔离、清洁`--xhci-test`862步和默认844步ARM64构建、启用镜像含`xhci_bulk_close`符号、默认镜像无该符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-xhci-close-20261224-arm64`。尚无真实USB bulk端点关闭、设备类生命周期、物理热插拔或恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI主控制器组末延迟阶段（2026-12-24）：`BCM2711_SPI_MASTER`现在只在CS组最后一段（`deselect=true`）接受`spi_trans_s.delay`；组内delay、控制器delay、hwfeat和cmd仍明确拒绝。组末delay在整组数据成功结束后使用同一绝对期限、单调时钟和relax回调有界等待，拒绝时钟冻结/倒退和剩余期限不足，失败不产生额外CS边沿、不重放数据且保留已完成组计数；所有组末delay总和在MMIO/分配前预检，超过本次期限直接`-ETIMEDOUT`。完整SPI回归（master固定/上限时钟各996用例、5项新源码反向控制、SPI设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SCLK/CS波形或逻辑分析仪验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI字符层组末延迟传递阶段（2026-12-24）：`SPI_DRIVER`的`SPIIOC_TRANSFER`预检现在只放行CS组末的`spi_trans_s.delay`并要求原样传给下层，组内delay继续返回`-ENOTSUP`。字符层不复制、不等待、不拆组、不重放，继续检查长度、地址、指针别名和可选字段；合法组末delay可以由`BCM2711_SPI_MASTER`的有界期限路径执行。完整SPI回归（新增3项字符层源码反向控制，原有SPI master 992用例、设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SPI排针、CS/SCLK时延或外设接收验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

GPIO显式信号注册阶段（2026-12-24）：`gpio open`后的`gpio signal SIG`和`gpio unsignal`通过真实`/dev/gpioN`调用`GPIOC_REGISTER/UNREGISTER`，只接受1..63信号号并把任务信号槽、中断类型和回调可用性检查留给字符设备。未打开、空/越界信号号、下层错误均显式返回；`close`先关闭文件再撤销节点/IRQ路由。完整GPIO回归（新增4项信号反向控制，原有9项shell反向控制及GPIO核心/设备/节点/IRQ测试）通过；尚无真实GIC145/146边沿、任务信号投递或排针接线验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²C组合传输阶段（2026-12-24）：`i2c xfer TXHEX RXCOUNT`在已打开会话上发起一次二消息事务，第一段写带`I2C_M_NOSTOP`，第二段带`I2C_M_READ`，由底层BSC master保持片选并执行repeated START；写/读长度均限制1..32字节，全部参数在ioctl前校验。命令不扫描、不拆为独立STOP事务、不自动重试，错误和既有失败恢复语义原样传播。完整I²C回归（新增xfer单元及8项shell反向控制、BSC 691/1556 MMIO场景、master STOP/NOSTOP/NOSTART、总线676故障与资源81场景）通过；尚无真实目标ACK、排针电平、repeated START波形或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

UART modem等待与中断计数阶段（2026-12-24）：`uart wait cts`在已打开会话上调用真实`TIOCMIWAIT`，只接受`cts`并使用配置的timeout作有界等待；`uart counters`调用`TIOCGICOUNT`，只输出真实CTS、收发、帧错误、溢出、校验、break和缓冲溢出计数，不制造未接线的DTR/DSR/DCD/RI数据。两者未打开、参数错误和下层错误均显式返回，`uart open`后的config/session恢复语义不变。完整serial回归（新增2项shell反向控制，原有UART核心/IRQ/RX/设备/manager和shell回归）通过；尚无真实CTS边沿、GIC153 modem等待、计数准确性或排针电平验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

USB存储显式恢复后续：`raspi4b_usb_storage_reset`组合真实`usb_bot_reset`，只接受已保留的BOT会话，先quiesce两条bulk pipe，再执行BOT class reset、CLEAR_FEATURE、GET_STATUS和端点重建。恢复不清除SCSI ready的判断，调用者必须显式reprobe；不重放旧命令，不改变Slot/端口/watchdog/DMA。完整USB回归和两种ARM64镜像已通过，仍无真实介质故障或端点恢复证据，块节点绑定和全部20类硬件验收继续保留。

PCIe只读能力发现后续：`pcie_capability_enumerate/read_msi/read_msix`提供 capability list、MSI/MSI-X 与 INTx 字段只读解析，BCM2711 配16位配置读取适配器；`PCIEBRINGUP CAP`接入VL805诊断。没有启用中断、分配IVT或实现通用PCI设备生命周期；下一步才是INTx/MSI路由和运行中恢复，真机能力字段仍待验收。

BCM2711 MSI接收器后续（2026-12-24）：新增`pcie_brcmstb_msi_initialize`和`pcie_brcmstb_msi_mask`，按Linux v6.12的BCM2711寄存器合同初始化内部MSI接收器，选择目标地址、配置数据、屏蔽全部32路、清除旧pending并在写入后回读；失败撤销配置并保留隔离状态。此处仍只有硬件接收器层，没有端点MSI能力配置、向量分配、GIC中断路由或ISR，不能据此声明MSI/INTx投递。硬件模型和失败注入测试通过，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI接收器接入后续：资源解析现在校验BCM2711 DTB的`msi-controller`、自引用`msi-parent`和`pcie\0msi`中断名；`PCIEBRINGUP`在能力枚举后初始化接收器并显式屏蔽全32路，输出`PCIEBRINGUP MSI`诊断。该阶段未写设备MSI capability，未接GIC/ISR，失败不会启用向量；合成夹具、捕获Pi 4B DTB和主机回归通过。

PCIe MSI端点与GIC层后续（2026-12-24）：新增端点MSI capability事务配置和BCM2711父GIC/向量分发层。端点层只在已初始化接收器上绑定，支持单向量32位模式、回读验证、失败回滚和原状态恢复；GIC层支持32路槽位、显式arm、全屏蔽/清理、ISR分发与失败隔离。该层没有默认启用、设备消费者或真实中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI组合会话后续（2026-12-24）：新增显式`pcie_msi_session_*`编排层，把内部接收器、端点MSI capability、父GIC和单路向量串成可回滚事务；start在端点启用前完成GIC和arm，stop先禁用端点。主机组合测试覆盖正常分发、回调失败、端点配置故障和恢复关闭，仍未选择VL805或其他真实设备请求，未有真机GIC投递证据。

xHCI端口变更监测后续：新增端口级change位读取与显式W1C清除，要求运行且无活动根槽，拒绝过流并保留未确认变化，写后回读。设备重枚举/热插拔状态机、xHC IRQ和真实端口拔插仍待实现与验收。

SDIO功能中断主机层后续：SDHCI支持在活动event IRQ上显式使能/禁用SDIO CCCR功能中断、读取INTx pending并保留CARD_INT主机信号。尚无真实function消费、无线外部中断和板级卡中断状态机，不能据此宣称Wi-Fi/蓝牙IRQ完成。

PL011接收行错误分类后续：保留最近待消费硬件字的FE/PE/BE/OE分类并提供一致快照；错误被一次`pop`消费或成功`flush`后清除位图。误码仍按既有`-EIO`锁存返回，未实现termios `IGNBRK`/`BRKINT`等策略或真实ECR按类确认，需真机误码/break验收。

xHCI主中断器后续：为主中断器增加显式IE切换和IP确认，确认先读pending再写1清除，保留其余控制位。它尚未连接PCIe INTx/MSI或GIC，也没有真实xHC中断/HPD处理，事件环仍由轮询推进。

PCI INTx命令状态后续：能力枚举快照command，新增只管理COMMAND.INTx Disable的可恢复状态机；写入精确读回，写结果不确定时保留active供调用者复核恢复。尚未建立桥级INTx路由、GIC连接或实际VL805中断。

SDIO中断恢复关闭后续：`sdhci_sdio_recover_close`在CCCR.IENx和CARD_INT主机mask均读回关闭后才释放事件会话；失败保留回调上下文供重试，尚待真实功能设备中断和板级清理验收。

SDIO板级中断路由关闭后续：`sdhci_sdio_irq_close`把host关闭与共享路由注销组合，关闭失败不解绑、注销失败不重放寄存器；Pi 4B释放与自检清理共用该入口，仍需真实SDIO功能中断与GIC共享IRQ验收。

PL011接收错误上层查询后续：`PL011_UARTIOC_RX_ERRORS`经板级/管理器/字符设备返回待消费错误分类，`uart errors`提供显式只读命令；不实现termios行策略、硬件ECR分类清除或真机误码注入。

PL011 IGNBRK后续：接受并保存`IGNBRK`与`ISTRIP`，错误取走接口要求分类完全匹配允许掩码，纯break被忽略而组合错误保留，正常字节可剥离最高位；BRKINT信号、PARMRK、完整行规则和真实break仍待实现与验收。

PL011输入映射后续：接受并保存`IGNBRK`、`ISTRIP`、`ICRNL`、`INLCR`、`IGNCR`，错误取走要求分类完全匹配，纯break被忽略而组合错误保留，正常字节可剥离最高位并按CR/NL规则映射；BRKINT信号、PARMRK、完整行规则和真实break仍待实现。

BCM43455 SDIO Function 2中断后续：显式提供SDIO core intstatus地址后，poll联合CCCR Function 2 pending与I_RI，ACK精确清除并读回；真实core地址解析、worker唤醒、共享IRQ并发和真机无线中断仍待接入。

PCI INTx会话后续：设备INTx Disable状态机与调用方显式GIC路由组成可回滚会话，启动先接GIC再开设备、停止先关设备，失败保留recover路径；桥级接线、VL805请求和真机投递仍待实现。

BCM43455 SDIO Function 2确认限定后续：中断状态只有在CCCR.INTx的Function 2 pending与设备`I_RI`同时置位时才形成ACK快照；单独设备位不会成为本层可确认状态，新增反向控制验证旧快照行为会被拒绝。真实中断路由、worker通知和板级验收仍未完成。

SDIO卡中断通知主机后续：主机ISR进入CARD_INT时先屏蔽Signal Enable并发出合并通知，普通命令等待不会提前重开卡中断；新增`sdhci_sdio_wait_function_irq`在任务上下文等待，ACK在读回主机Status Enable后重新武装Signal Enable。BCM43455 ACK改为先清除并读回设备`I_RI`、后调用主机ACK，5份反向控制覆盖通知屏蔽、读回和错误顺序。真实GIC投递、worker调度和板卡验收仍未完成。

WLAN worker设备中断服务后续：`bcmf_netdev_config_s.irq`允许单一WLAN worker在已连接状态查询Function 2设备源，只有排空SDPCM FIFO后才调用ACK；预算耗尽保留设备中断到下一轮，pending/ACK半配置和非空context校验被拒绝。该层不启用CCCR或绑定GIC，真实板级中断唤醒仍待接入。

BCM43455 HOSTINTMASK后续：固件与中断层共享SDIO core地址，Function 2 poll联合读取CCCR pending、`INTSTATUS`和实际`HOSTINTMASK`，只有mask允许的设备事件才形成精确W1C快照；新增mask enable/disable及读回失败测试，6份反向控制确认漏mask和无关位不会被确认。真实板级CCCR使能、worker唤醒与GIC投递仍未接入。

BCM43455 Function 2组合生命周期后续：`bcmf_sdio_interrupt_start`先写入并读回设备HOSTINTMASK，再启用CCCR Function 2；CCCR失败会回滚mask。`stop`先关闭CCCR，再清设备HOSTINTMASK；任一步失败保留armed状态供调用者检查/重试。主机和无线回归通过，真实板级调用、worker调度与中断投递仍待接入。

Pi 4B Function 2板级装配后续：传输会话保存设备中断对象，固件/CLM/MAC通过后适配器才启动Function 2，worker通过pending/ACK回调驱动SDPCM；close先停止中断再恢复芯片，停止失败保留会话。传输故障边界从74扩展到75，适配器IRQ回调、重复启动、停止失败重试及75个首次open/76个复用open故障边界通过；真实GIC投递、硬件寄存器值和长期并发仍未验收。

SDIO CARD_INT到WLAN worker唤醒后续：SDHCI event接口拆分普通命令通知与Function 2专属`function_notify`，板级回调只转发到`bcmf_netdev_notify`，ISR不访问SDIO寄存器或pump队列；netdev用独立合并wake work以及运行中唤醒标志，保留10 ms fallback并避免队列替换丢事件。完整MMC/无线回归（7个SDHCI反向控制、6个BCMF反向控制、75/76传输故障边界）通过；真实GIC投递、唤醒时延与长期并发仍待上板验收。

BCM43455 Function 2默认掩码与伪中断恢复后续：Pi 4B WLAN启动现按Linux v6.12启用`I_HMB_SW_MASK|I_CHIPACTIVE`。SDHCI新增`sdhci_sdio_rearm_function_irq`，WLAN worker仅在真实设备IRQ唤醒且pending查询确认无源时重武装CARD_INT；保留并发唤醒和下一轮调度标志，重武装失败进入故障关闭。完整MMC/无线回归及2条worker反向控制通过；真实GIC投递、硬件mask值、伪中断时限和长期并发仍待上板验收，`hardware_verified=false`。

SDIO DMA能力核对：Linux v6.12对`brcm,bcm2835-sdhci`使用`missing_caps`，能力仅有3.3 V、高速和1024字节块，未声明ADMA2；Pi 4B eMMC2的ADMA2不能外推给SDIO，因此SDIO数据路径保持PIO。

Function 2启动失败清理后续：`bcmf_sdio_interrupt_start`在CCCR使能失败、随后设备mask回滚成功时可能保留`enabled=true/armed=false`。`stop`现按实际状态只清已设置设备mask，避免因未armed跳过`HOSTINTMASK`；未armed时不会误写CCCR。新增2条反向控制并通过无线回归，尚无真机失败注入。

Function 2板级中断诊断阶段：新增默认关闭的`RASPI4B_WIFI_CONTROL_IRQ_SELFTEST`和独立`--wifi-control-irq-test`镜像。诊断在固件查询前武装Function 2默认HOSTINTMASK，查询后等待GIC CARD_INT，联合读取CCCR/INTSTATUS/实际mask并精确ACK，结束时停止CCCR、清设备mask、释放共享IRQ并核对detach。配置隔离、MM C/无线回归及871步ARM64清洁构建通过；尚无真机GIC 158投递、硬件寄存器值或ACK验收，`hardware_verified=false`。

蓝牙CLI入口阶段：新增默认关闭的`--bt-cli --bt-hcd FILE --bt-license FILE`独立镜像，显式注册`bt`命令而不自动启动，首次`bt open`只创建worker、`bt start`才操作蓝牙硬件；构建拒绝QEMU、缺失资源和与`--bt-firmware-test`同时使用。完整蓝牙回归、配置隔离及默认/固件诊断/CLI三种ARM64清洁构建通过；测试HCD只证明链接与符号隔离，真实HCD/许可、PL011控制台引脚迁移和真机下载/配对/GATT/重连仍未验收，`hardware_verified=false`。

真实蓝牙HCD资源阶段（2026-12-24）：从Ubuntu官方`bluez-firmware` 1.2-7取得`BCM4345C0.hcd`（57622字节、291条命令）与包内`copyright`许可文本，经`prepare_bcm_hcd_resources.py`校验通过并构建真实`--bt-cli` ARM64镜像。镜像只验证真实资源接入、符号隔离与构建；PL011控制台占用GPIO32/33导致的AUX UART `-EBUSY`、下载、HCI配对/GATT/重连和失败恢复仍未真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

AUX mini UART中断接收核心阶段（2026-12-24）：`drivers/serial/bcm2835_aux_uart.c`新增IIR/IER驱动的RX中断核心，保存寄存器、只开IER bit0、8字节FIFO预算与64字节软件环、接收错误和软件溢出分离、合并通知及计数器，错误/通知失败关闭RX；主机回归和真实`--bt-cli` ARM64镜像构建通过。尚无板级GIC 125共享分发装配、真实AUX中断收发和蓝牙真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Pi 4B AUX IRQ分发器阶段（2026-12-24）：新增默认关闭的`RASPI4B_AUX_IRQ`，独占GIC 125并分发AUX顶层UART/SPI1/SPI2源，支持pending/handle/quiesce、未归属源报错屏蔽、失败FAULT和恢复关闭；模型、蓝牙回归、配置隔离与903步`--bt-cli` ARM64构建通过，尚无板级槽位装配或真机中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

共享DMA IRQ真机验收（2026-12-24）：`--dma-shared-irq-test`在Pi 4B通过，GIC IRQ119上双通道各一次完成中断（`irq_count=2 irq_waits=1`），`DMA_ENABLE`保存恢复、IRQ解绑并恢复原SD；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dma-shared-irq-20261224-arm64`。分散聚集、持续调度、外设请求IRQ和在途停机仍未验收，全部20类硬件保持`hardware_verified=false`。

Wi-Fi Function 2中断真机验收（2026-12-24）：修复BCM43455经Function 1上报中断及SDHCI使能CARD_INT与已挂起ISR的竞态后，`--wifi-control-irq-test`在Pi 4B通过：两次CDC查询的GIC 158 CARD_INT均投递、轮询、ACK并恢复原SD/CRC（`WIFICTRLTEST PASS error=0`、`WIFICTRLIRQTEST stage=4 start_error=0 card_irq=5 polls=2 pending=2 acks=2 reads=2 clears=2 stopped=1 detached=1`）。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-wifi-function2-irq-pass-20261224-arm64`。worker驱动RX、netdev吞吐、长期并发与真实无线联网仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Watchdog CLI真机验收（2026-12-24）：`--watchdog-cli`在Pi 4B执行open→timeout 10000→start→feed 3→stop→close全部`error=0`，状态回读`timeleft=9992`、停止后`active=0`，原SD/CRC恢复；同时修复`wdt timeout`按指针调用`WDIOC_SETTIMEOUT`（恒`-EINVAL`）及60000ms超出驱动15秒上限。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-cli-hw-20261224-arm64`。故意超时复位、长期guard共存与断电恢复仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RNG随机节点CLI真机验收（2026-12-24）：`--rng-cli`在Pi 4B完成`rng status→open urandom→read 64→read 512→close`，全部`error=0`且只输出长度与CRC32，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng-cli-hw-20261224-arm64`。熵质量、再播种、长期健康与并发读取仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

OTP只读CLI真机验收（2026-12-24）：`--otp-cli`在Pi 4B完成`otp open→status→probe otp|cust|priv→close`，`otp`区664字节60非零，`cust`/`priv`各32字节全零，仅输出计数，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-cli-hw-20261224-arm64`。熔丝写入、ECC、EEPROM更新与断电行为仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

LED控制CLI真机验收（2026-12-24）：`--led-cli`在Pi 4B验证`leds act on/off`写入回读`error=0`、`leds pwr`对固件持有expgpio line 2返回`-EIO`；修复restore对已满足目标状态跳过写后`leds restore error=0`且会话正常关闭，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-cli-hw-20261224-arm64`。PWR灯控制、LED触发器、断电行为与启动写仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Watchdog故意超时复位真机验收（2026-12-24）：`--watchdog-reset-test`在Pi 4B完成`WATCHDOGTEST PASS error=0 timeout_ms=3000 before=1949 after=2998 restart=2998`并在`WATCHDOGRESET ARMED timeout_ms=3000`后触发复位（观测10.273s），原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-reset-hw-20261224-arm64`。多客户端仲裁、寄存器故障与断电恢复仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Wi-Fi运行时启停真机验收（2026-12-24）：`--wifi-runtime-test`在Pi 4B通过两轮常驻WLAN启停（`rounds=2 uploaded=645379 verified=645379 irq=23246 waits=23246 conflicts=2 closed=1 cleanup=0`），函数2中断投递与所有权冲突拒绝均通过，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-wifi-runtime-hw-20261224-arm64`。关联/WPA2、真实TCP/IP、在途断链、吞吐与长期并发仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PMU真机验收（2026-12-24）：`--pmu-test`在Pi 4B通过，Cortex-A72 PMUv3（version=1、implementer=0x41、7计数器）完成周期/公共事件/事件组/近溢出计数，溢出中断经真实GIC SPI送达（`interrupt_dispatches=2 gic_injected=0`）并恢复原状态，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-hw-20261224-arm64`。四核每CPU路由、长期计数与电源联动仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

四核SMP真机验收（2026-12-24）：`--smp-test`在Pi 4B通过`SMPTEST PASS cpus=0x0000000f arrived=4 counter=80000 iterations=20000 ipi_calls=4 ipi_mask=0x0000000f error=0`，四核经真实spin-table释放并完成自旋锁与SGI投递，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-smp-hw-20261224-arm64`。长期压力、缓存/MMU一致性、CPU热插拔、保护模式与PMU每CPU路由仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

四核PMU真机验收（2026-12-24）：`--smp --pmu-test`在Pi 4B通过，四核各自完成PMUv3探测与周期/事件/事件组/近溢出计数，溢出中断经各自GIC SPI真实送达（`overflows=4 interrupt_overflows=4 interrupt_dispatches=8 gic_injected=0`），原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-smp-pmu-hw-20261224-arm64`。长期计数、互斥与温控/时钟联动仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SD只读块设备CLI真机验收（2026-12-24）：`--sd-cli`在Pi 4B执行只读open/status/read/close，扇区0 CRC `2d26bb8d`与U-Boot一致（报告CRC改为标准CRC32），原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-sd-cli-hw-20261224-arm64`。写模式、介质错误、热插拔与长期恢复仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

只读thermal状态CLI真机验收（2026-12-24）：新增`--thermal-cli`构建开关（编译guard但不自动启动），Pi 4B执行`thermal status`两次均`THERMAL mode=direct guard=0 temp_mC=55017 raw=0x000106d9 error=0`，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-cli-hw-20261224-arm64`。guard快照模式、告警传输与冷却/降频执行器仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

GPIO显式CLI真机验收（2026-12-24）：`--gpio-cli`在Pi 4B验证引脚17输入`gpio read`与输出`gpio write 0/1`回读，pinctrl租约保存/恢复与关闭后原状态恢复生效，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-hw-20261224-arm64`。GIC145/146边沿中断、任务信号、电气测量与并发仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

可恢复BRK异常真机验收（2026-12-24）：`--exception-test`在Pi 4B通过`BRKTEST PASS error=0`，临时调试钩子捕获两次`brk #0x5a5a`并恢复执行，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-exception-hw-20261224-arm64`。其他异常类、嵌套异常与EL2/EL3交互仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SD只读自检真机验收（2026-12-24）：`--sd-read-test`在Pi 4B通过`SDREADTEST PASS stage=ready sectors=62333952 first=2d26bb8d second=b2aa7578 last=b2aa7578 error=0`，覆盖只读几何、扇区读取与越界拒绝（末扇区与扇区1同为全零，经U-Boot独立核对），原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-sd-read-hw-20261224-arm64`。写路径、介质错误、热插拔与长期恢复仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid只读探测真机验收（2026-12-24）：`--rpivid-test`在Pi 4B通过`RPIVIDTEST PASS error=0 version=0x00000202 ictrl=0x88800044 active1=0 active2=0 clock=1/1`，经准入DTB读到版本与控制寄存器且未写硬件，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-probe-hw-20261224-arm64`。复位、时钟/电源所有权、IRQ、作业调度、HEVC输出与渲染仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid时钟会话真机验收（2026-12-24）：`--rpivid-session-test`在Pi 4B通过`RPIVIDSESSIONTEST PASS error=0 clocked=0 version=0x00000202 ictrl=0x88800044 restored=1 recovery_error=0`，firmware clock-state所有权与精确恢复生效，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-session-hw-20261224-arm64`。clock关闭/开启路径、IRQ130投递、复位、作业与HEVC输出仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid IRQ130真机验收（2026-12-24）：`--rpivid-irq-test`在Pi 4B通过`RPIVIDIRQTEST PASS error=0 restored=1 recovery_error=0`，完成独占GIC IRQ130安装、owned latch W1C清理回读与逆序恢复，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-irq-hw-20261224-arm64`。真实owned源中断交付、HEVC作业提交/解码输出与渲染仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid命令自检失败修复（2026-12-24）：`--rpivid-command-test`真机发现两处缺陷：复制命令块导致`plan_command.identity`失效（恒`plan=0`），以及16432字节栈帧超过8192字节init栈导致板卡无响应；已修复identity并把大结构改静态（栈帧32字节）。主机媒体回归通过，镜像待上板复验，`hardware_verified=false`。

RPiVid栈帧溢出修复后续（2026-12-24）：新增`tests/test_arm64_stack_frame.sh`检查镜像内函数栈帧（阈值6144字节），据此修复`rpivid_job_initialize_internal`/`rpivid_job_begin_build`在栈上复制约6.8KB runner的问题（改为原地更新）。`--rpivid-command-test`镜像栈帧检查通过、媒体主机回归通过；板卡需断电恢复，镜像待上板复验，`hardware_verified=false`。

AUX共享中断板级适配（2026-12-24）：新增`raspi4b_aux_irq_board.c/.h`完成DTB校验、独占GIC 125、直接`AUX_IRQ`读取与`board_ops`，初始化不触硬件；新增夹具测试，蓝牙回归及`--bt-cli` ARM64构建通过。尚无板级槽位装配和真机中断验收，`hardware_verified=false`。

AUX UART共享中断槽位适配（2026-12-24）：新增`raspi4b_aux_uart_irq.c/.h`和只读`bcm2835_aux_uart_rx_pending`，将已配置UART挂为共享AUX分发器bit0（pending/handle/quiesce），attach拒绝RX已启用者；主机测试、完整蓝牙回归及`--bt-cli` ARM64构建通过。尚无板级槽位装配或真机AUX中断验收，`hardware_verified=false`。

AUX UART中断生命周期适配（2026-12-25）：`raspi4b_aux_uart_irq`增加显式`start`、`stop`、故障状态和`recover_close`：start按共享GIC125→UART RX顺序启用并在失败时逆序回滚，stop按UART RX→共享GIC顺序禁用，recover清理UART slot而不代替共享dispatcher所有者关闭GIC。主机生命周期测试、完整蓝牙回归及真实`--bt-cli` ARM64构建通过；尚无板级slot装配或真实AUX中断收发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

BT AUX IRQ板级收包接入（2026-12-25）：BT bus新增可选receive后端，按UART配置→receive prepare/attach→BT_ON→receive start顺序初始化，读取从中断环弹出，关闭先stop并保留失败供recover；未配置时维持原轮询路径。板级在`RASPI4B_AUX_IRQ`启用时创建共享AUX dispatcher、UART slot适配器和收包桥接，关闭先停止bus再释放共享GIC。主机回调/失败恢复测试、完整蓝牙回归、`RASPI4B_AUX_IRQ`配置隔离及真实`--bt-cli` ARM64构建通过；尚无真机AUX UART中断收发、HCI下载或蓝牙设备验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid P/B解码作业真机验收（2026-12-25）：当前提交重建的P/B诊断镜像通过 U-Boot XMODEM-1K 加载到 Pi 4B RAM，SD启动文件未改写，两轮测试前后的 MBR/system CRC32 保持`2d26bb8d`/`bff4c85f`并恢复原SD启动。P帧通过`commands=60/68 phase2=80 dpb=2 irq=2/2`及IDR/P/ref亮度色度样本校验；B帧通过`order=1 commands=60/68/76 phase2=80 dpb=4 irq=3/3`及三帧亮度色度样本校验。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-pb-hw-20261225-arm64`。仅验收指定64×64 x265 P/B作业；任意HEVC码流、多slice/tile组合、渲染、V3D输出和长期稳定性仍未验收，`hardware_verified=false`。

RPiVid dependent WPP与tile解码真机验收（2026-12-25）：当前提交重建的两个诊断镜像经U-Boot XMODEM-1K 加载到Pi 4B RAM，SD启动文件未改写；测试前后MBR/system CRC32保持`2d26bb8d`/`bff4c85f`并恢复原SD启动。dependent WPP输出`commands=136/136 irq=1/1`且完成16384亮度/8192色度样本校验；tile输出`commands=240/240 irq=1/1`且完成同量样本校验。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-tile-hw-20261225-arm64`。验收仅覆盖指定x265夹具；任意HEVC码流、混合多slice/tile组合、渲染、V3D输出和长期稳定性仍未验收，`hardware_verified=false`。

RPiVid命令/phase-1当前提交复验（2026-12-25）：在完成共享scratch与栈路径修复、蓝牙恢复改动后，重建`--rpivid-command-test`并通过U-Boot XMODEM-1K加载到Pi 4B RAM，SD文件未修改，测试前后MBR/system CRC32保持`2d26bb8d`/`bff4c85f`并恢复原SD启动。输出`RPIVIDCMDTEST PASS error=0 commands=27 bytes=216 padded=256 sealed=1 rejected=1/1/1 plan=1 prob=1 packet=1 sps=1 pps=1 slice=1 job=1 phase2=1 buffers=1 runner=1 native=1 reset=1 recovery_error=0`。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-command-current-hw-20261225-arm64`。此复验仅确认命令/phase-1以及恢复路径，不扩大真机HEVC码流或渲染范围。

RPiVid命令/phase-1自检真机验收（2026-12-25）：修复identity复制与栈溢出后`--rpivid-command-test`在Pi 4B通过`RPIVIDCMDTEST PASS error=0 ... plan=1 ... runner=1 native=1 reset=1 recovery_error=0`，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-command-hw-20261225-arm64`。真实HEVC解码输出、作业执行与渲染仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid IDR解码作业真机验收（2026-12-25）：修复自检把
`bcm2711_rpivid_hevc_job_poll()` 的成功返回码 `1` 当作错误的问题后，
`--rpivid-decode-test` 在 Pi 4B 输出 `RPIVIDDECODETEST PASS error=0
decoded=1 verified=1 restored=1 watchdog=1/0 luma=4096/4096
chroma=2048/2048 commands=60/60 irq=1/1 recovery_error=0`。真实RPiVid硬件
完成内嵌64×64 x265 IDR作业，两路active完成中断各到达1次，4096个亮度样本
（Y=16）与2048个色度样本（C=128）全部校验通过，15秒PM看门狗正常停止，
硬件状态恢复并重启原SD系统；MBR/system CRC32保持
`2d26bb8d`/`bff4c85f`。同一轮还修正了dependent、tile两个自检变体
复制自同一返回码误判的问题，并新增构建配置门禁。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-decode-hw-20261225-arm64`。
本轮只验收64×64 x265 IDR作业与真实完成路径；dependent/tile/P/B真机
解码、任意HEVC码流、参考帧和渲染仍待验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

Framebuffer早期预留调查（2026-12-25）：真机首次`--framebuffer-cli`在早期
framebuffer预留阶段PANIC，失败日志已归档；原因为内部代码把firmware返回地址
错误地假定为已经是`0xc0000000`别名。修复统一接受physical、`0x40000000`和
`0xc0000000`编码并转换为Pi 4外设DMA alias；已安全release时记录具体错误并
继续进入无framebuffer shell，只有release不确定才停止。完整video回归、
配置隔离和ARM64构建通过；板卡需先物理断电，修复镜像尚未真机验证。
`hardware_verified=false`，全部20类硬件目标仍未完成。

Framebuffer真实DTB与release响应阶段（2026-12-25）：修正`/soc/fb -> /soc/firmware -> mailbox`两级绑定校验并新增三类反向控制；零长度`0x00048001` release只接受消息/长度/终止符均有效的精确零响应。真机配置已运行，release不确定日志已归档；需对GLOBAL_EN完整断电后复验新镜像。`hardware_verified=false`，全硬件目标仍未完成。

Framebuffer原始响应诊断阶段（2026-12-25）：新增逐tag mailbox快照、framebuffer配置/几何/归一化/范围阶段记录及早期release快照；启动失败日志输出原始状态和长度，不追加firmware请求。普通接口语义不变，主机回归、配置隔离和ARM64构建通过；仍需物理断电后真机确认，`hardware_verified=false`，全硬件目标仍未完成。

DMA scatter-gather阶段（2026-12-25）：新增连续控制块链表接口和`--dma-test`三段80字节校验，完成范围/重叠/别名检查、源和目的缓存维护、完成中断/轮询等待以及超时或寄存器错误后的通道复位。DMA主机回归和9份反向控制通过；ARM64诊断镜像无未解析符号，板卡不可达，真机尚未执行，`hardware_verified=false`。

PCIe MSI板级适配器阶段（2026-12-25）：新增`raspi4b_pcie_msi_board_*`，把BCM2711 PCIe MSI会话接入Pi 4B DTB的父GIC中断和`irq_attach_exclusive`/enable/disable/detach；构造只校验资源，显式生命周期覆盖start、stop、recover和close。新增主机组合测试、反向控制、配置隔离、`--pcie-msi-test` ARM64构建和`PCIEBRINGUP MSIBOARD`只构造/关闭诊断；真机VL805 MSI请求与GIC投递未验收。
