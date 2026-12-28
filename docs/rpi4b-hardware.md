# 树莓派 4B 硬件支持

驱动集成顺序和当前状态见[驱动集成清单](rpi4b-driver-checklist.md)。
接板时的命令、外部测量和失败恢复步骤见
[真机验收矩阵](rpi4b-hardware-acceptance-matrix.md)。
需要外部主机自动触发整板断电重启时，接线、时序、隔离和恢复步骤见
[自动复位方案](rpi4b-auto-reset.md)。

## 目标范围与验证依据

长期目标是在真实 Raspberry Pi 4 Model B 上支持全部板载硬件和接口。外部接口使用明确指定的代表性外设进行验证，不承诺兼容所有 USB 设备、HAT、摄像头、显示器或协议。设备出现在 DTB 中，或 QEMU 提供了对应模型，并不等于 SinxOS 已支持该设备。允许使用合法可获得的专有固件，但使用前必须记录其许可证、版本、再分发条件和依赖关系。

当前 CLI 为单核 flat 配置，已在 QEMU 和真实 Pi 4B 上进入串口 shell；真机根据 DTB 检查内存及保留区，不使用 QEMU 的未验证 RAM 回退。这不代表全部 RAM、保护模式或其他硬件已经支持。`libs/fs/fat` 已参与实验性 `--sd-fat` 真机测试；`libs/net` 已通过可选 GENET 网卡接入 IPv4/ARP/UDP，100 Mbps 真机双向流量及两轮启停通过；千兆持续测试仍有丢包和对端 CRC 错误未定位。

状态定义：

- **QEMU 已测试**：所引用的测试在当前 QEMU 环境中验证了所述功能，不代表真实硬件已通过验证。
- **真机部分验证**：只验证了记录中列出的具体操作，不代表整个设备或领域已完成支持。
- **尚未验证**：尚无对应的树莓派 4B 端到端测试记录。
- **受阻**：明确的依赖或测试条件阻碍了验证。

真机记录应包含板卡修订版本、内存容量、固件和 DTB、内核版本与配置、连接的外设、测试方法、实际输出和剩余限制；缺失的信息必须明确标注。只有下列约定范围内的每个项目和功能都在目标板上通过验证，才能宣称全部完成；将未解决项目标记为受阻不等于通过。

## 当前基础与能力矩阵

下表只是初始清单，并非所有控制器和功能的完整列表。后续应根据目标板的实际修订版本、经固件修改的 DTB、硬件文档及测试外设扩充。

| 领域                         | 当前 SinxOS 依据                                                                                                                                             | 依赖及真机验收要求                                                                                                                    |
| ---------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------- |
| CPU 和内存                   | **真机部分验证，QEMU 四核通过**：单核 CLI 从 SD 装载成功，检查了 U-Boot RAM/保留区和基本堆统计；默认配置仍为单核。显式 `--smp` 按运行时 DTB 的 `0xd8/e0/e8/f0` spin-table 槽位启动四核，已修正次级核空闲栈顶并完成 QEMU 四核调度、定时唤醒、自旋锁和重启自检；未验证真机四核、全部 8 GiB、内存压力和保护模式。 | 固件启动交接、DTB 内存与保留区域、MMU。在真机上确认四核释放、缓存/MMU、调度和压力，再测试全部可用内存。 |
| GIC 和定时器                 | **真机部分验证，QEMU 四核中断路径通过**：单核真机 CLI 交互和 `uptime` 递增通过；`--smp-test` 在 QEMU 中从四个 CPU 收到 GIC SGI 回调，且每核在定时中断后从 20 ms 休眠返回。仍未验证真机四核中断时序、FIQ、中断屏蔽和实时性。 | GIC 配置、定时器中断及异常处理。在真机上测量周期中断和运行时间，测试四核 SGI、屏蔽与错误处理。 |
| ARM PMU 性能监控              | **主机与 QEMU 验证，真机未验收**：PMUv3 周期、单事件和最多31槽位分组、有限重装与重复溢出中断、GIC SPI48–51 独占适配/按核路由、状态恢复和 FAULT 路径已接入；QEMU 单核/四核均取得逐核正计数并完成两次中断，但 QEMU 把 PMU 线接 PPI7，故明确输出 `gic_injected=2/8`，不证明 Pi DTB SPI 直连。真机溢出线、周期频率、无限采样、过滤和长期行为未验收。 | ARM Cortex-A72 PMUv3 系统寄存器、逐核周期/分组事件计数、真实溢出中断与过滤；在真机上核对外部时钟、原状态和长期计数。 |
| 启动固件和 mailbox           | **真机部分验证**：固件经 U-Boot 启动内存中的 SinxOS 镜像并传递 DTB。SinxOS 的 mailbox 功能尚未验证。                                                   | 兼容的启动文件、时钟、电源和 mailbox 协议。记录固件版本，验证实际启动交接和所需服务。                                                 |
| 启动 EEPROM 和板级控制       | **仅只读模型/命令**：运行时 DTB 的 `/soc/nvmem` 三个 `raspberrypi,rpi-otp` 块已由只读驱动、板级资源/组合层和 `otp open|status|close|probe` 命令接纳，probe 只报计数并擦除缓冲，未写 OTP，未真机读取。 | 先做真机只读核对；任何固件/EEPROM/OTP 更新都需要单独的恢复方案和授权，当前不提供写路径。 |
| PL011 控制台与通用 UART      | **真机部分验证**：现有控制台轮询交互及可选 RX IRQ/有界缓冲/阻塞读取可用，4096 字节中断接收和后续 shell 通过；节点固定，时钟、波特率和引脚沿用固件配置。新增默认关闭的通用 PL011 轮询核心、UART2..5资源/总线/共享UARTCLK/真实provider、共享GIC153、RX IRQ适配和独占raw字符设备上层，主机故障模型与ARM64强制链接通过；尚无板级字符设备组装、自动boot/termios或通用UART真机收发。 | 将板级UART/RX接入字符设备并验收共享GIC153 RX/流控电气/termios/阻塞唤醒/poll/TX中断、路由和真机收发。 |
| GPIO 和引脚控制              | **部分验证**：BCM2711 GPIO 只读和公共pinctrl/lease模型已验证；板级受限写升级仅显式启用且未接外设，输入/输出及复用电气仍未真机验收；GPIO中断边沿核心、运行时DTB资源校验和显式GIC IRQ145/146板级生命周期已通过主机/ARM64链接，新增默认关闭DEV_GPIO字符上层与显式Pi pin节点，后者绑定pinctrl lease、原latch并先注销后恢复；尚无boot调用、客户端中断消费或真机边沿事件。 | 引脚归属、复用和电气限制。在确认外部接线安全后，通过外部测量验证真机输入、输出和中断；完整上下拉策略、水平触发和共享bank外设接线尚未验收。 |
| 时钟、复位和电源             | **部分验证**：CPRMAN 只读/门控事务、PCM clock31 与看门狗/固件 power 读取已有模型；新增默认关闭的显式单域 power session，未自动切换、未在真机验收。 | 确认固件和硬件提供者、消费者静默、关键域保护、依赖顺序及失败处理；冷启动后验证依赖这些资源的外设。；新增CPRMAN固定父源租约模型与ARM64链接，未接PWM适配器或真机验收。 | 固件接口及板级资源 |
| SD/MMC、分区和 FAT           | **真机部分验证**：用户分区 FAT 创建、写入、复制覆盖、路径保护及正常重启读回通过；完整 MBR/48 MiB 启动分区 CRC32 不变。默认 CLI 仍为 TMPFS，持久性须显式启用 `--sd-fat`。 | 真机 fsck、介质错误、断电恢复、中断、DMA、热插拔和其他卡型号尚未验证。 |
| PCIe                         | **真机部分验证**：看门狗保护下的桥/窗口/链路初始化、配置空间发现 VL805 和 BAR 设置已通过。                                                                                                     | PCI 地址转换、地址窗口、配置空间、INTx/MSI 和 DMA。枚举并测试真实板载拓扑。                                                           |
| USB 2/3                      | **真机部分验证**：VL805 xHCI 枚举板载 VIA Hub、128 次状态读取、环回绕与 DMA 停机；多设备 EP0、Hub route/TT、端口复位、FS/HS bulk、显式恢复、配置选择、BOT、只读 SCSI/MSC、显式 block/VFS 及 LS/FS/HS interrupt submit/poll/健康取消已有模型和 ARM64 构建。BSP 共享 owner/显式存储 RAM 诊断已有全链模型/专用镜像；实际BSP常驻HID端口/电源/guard/worker/input API及显式usbhid命令已有组合模型和正常镜像，runtime启动不自动操作USB；块节点及下游设备真机仍未验收。 | 主控制器、适用时的 PCIe、中断、DMA 和 USB 协议栈。枚举并使用指定型号的键盘与存储设备，包括拔除和错误场景。 |
| 有线以太网                   | **真机部分验证**：PHY/MAC/RGMII、物理 ARP/IRQ 和 IPv4/ARP/UDP 网卡适配；100 Mbps 下 529 次往返及两轮启停通过。 | 千兆仍有丢包及对端 CRC 错误未定位；持续压力、背压、在途停机、链路变化和独立冷启动。 |
| Wi-Fi                        | 真机部分验证：SDIO/主机 IRQ/800 KiB RAM、固件/NVRAM/CLM、SDPCM/CDC 和 2.4 GHz 被动扫描通过；WLAN worker/station/常驻 BSP 的主机模型及 ARM64 链接通过；无关联 runtime 二次枚举超时，修正与原 SD 恢复尚待重验。 | 验证重复启停与失败恢复，再用指定 AP 验证双频发现、开放/WPA2 关联和 ARP/IPv4/UDP；function IRQ、SDIO DMA、无线配置 ioctl、WL_ON 输出控制仍待实现/验收。 |
| 蓝牙                         | **模型与 ARM64 链接证据，尚无真机验收**：AUX UART/GPIO/电源、许可BCM4345 HCD bring-up、HCI transport/controller、4槽ACL/流控/重组、扫描/连接/重连、ATT/GATT、SMP Initiator/Responder 动作引擎、双向本地 Identity/Signing 密钥分发、认证双槽绑定日志、VFS 双文件适配及显式 runtime 持久化加载/提交、Responder CID6/ACL 适配、GATT 服务端安全分级授权及应用回调/CID4 应用数据及广告→连接→加密配对外设会话（Just Works/Numeric/Passkey display/entry）、RAM 绑定、安全会话、传统 LE 广播及显式 runtime/worker/`bt` 命令已组合；Worker 含 8 槽 GATT 队列，普通 ARM64 镜像含命令与调用链，`hardware_verified=false`。 | 在已确认恢复方案上验收真实固件 bring-up、扫描、LE 配对、加密绑定、GATT 读写通知、断连重连和失败恢复；继续补 OOB、板级持久目录/根密钥供给与托管、worker/CLI 持久化配置、内置 GATT 授权策略/多连接隔离、密钥生成 UI、Encryption/Link Key 分发、Legacy LTK 和多连接并发。 |
| SPI 和 I2C                   | **尚无真机收发验收**：I²C BSC/core/master、条件性资源生命周期、默认关闭的通用字符上层、BSP设备组合层、节点/late-init注册组合，以及显式i2c0mux通道已有模型（ARM64链接通过但目前DTB节点禁用）；normal SPI轮询核心已通过494个FIFO/故障场景及ARM64库/独立API链接，新增BSP纯DTB资源校验105独立/130含基础DTB用例通过，新增OS序列任务接口两ABI各485/489用例通过，新增默认关闭SPI_DRIVER错误返回型字符上层、normal SPI节点/late-init组合及显式AUX SPI1字符节点（ARM64链接通过但目前DTB全禁用）；尚无真实外设传输或旧void spi_dev_s接入。实际持续时钟与可写pin provider仍未接纳；当前DTB中相关节点禁用。 | 引脚复用、时钟、中断和总线驱动。使用指定的兼容外设测试每个开放接口。                                                                  |
| PWM 和音频                   | **尚无真机验收**：PWM核心/生命周期、主模式I²S核心、I²S只读DTB资源准入及BSP资源生命周期已有模型和ARM64链接；尚无真实持续clock/pinctrl/DMA provider、音频设备或波形证据。 | 引脚复用、时钟和适用的音频路径。通过电气测量验证 PWM 输出，并使用指定接收设备验证每种声明支持的音频输出。；新增CPRMAN固定振荡器PWM clock30适配器模型与ARM64链接，未接完整平台/真机。 | 时钟、引脚控制、外设 |
| HDMI 和显示                  | **尚无真机验收**：firmware framebuffer配置/表面、固定保留区与early截断堆provider、一次性adopt会话、启动彩色条诊断及默认关闭的/dev/fb0只读metadata字符设备已有模型和ARM64链接；没有真实板启动、实际VFS/物理显示输出证据。 | 固件、显示控制器、显示链路及指定显示器。验证图像输出和声明支持的显示模式；仅在声明支持热插拔时测试该功能。                            |
| GPU 和视频编解码 | **进行中，主机与 ARM64 构建验证，真机未验收**：V3D 4.2 完整引擎控制、MMU/cache、render/TFU/CSD 可执行诊断已实现；RPiVid 已加入 DTB 资源校验、只读身份探测、HEVC clock11 所有权/恢复、独占 IRQ130、白名单命令 FIFO、phase-1 启动控制（DMA 预检→PU/系数/CFNUM→最后 CFBASE，按新 active1 代次轮询）、I/P/B CABAC 概率初始化（39字+PROB_BACKUP）、位流 FIFO（直接/bounce、`BFBASE/BFNUM/STOP/start`，四条原子追加）、严格基线 SPS 与显式/预测型 RPS、长期参考及缩放矩阵解析及硬件描述符标记、关联 SPS 的 PPS/tile 网格解析、I/P/B-slice头部解析（B支持L1、mvd_l1_zero、dual weighted、collocated列表和初始L0/L1 DPB/硬件消息）、DPB槽位/POC/RPS/L0/L1/collocated状态机、P/B参考列表重排和epoch/POC显示重排/flush、真实x265 P的68条与B的76条phase-1规划、16槽参考phase-2映射、1..16表面DMA池及DPB绑定runner的IDR→P/B门控提交和槽级缓存失效、双表面IDR→P及三表面IDR→P→B专用诊断镜像（已构建未运行）、60条基线/最多17行WPP/多slice行对齐/dependent WPP/平面tile及tile多slice/dependent tile网格动态命令的可执行phase-1 IDR作业、80写phase-2输出控制、六区DMA工作区、phase1→phase2完整作业状态机、真实x265 IDR/P切片码流夹具及看门狗保护的专用真机解码诊断镜像（尚未运行）。P被解析为TRAIL_R、POC 1、切片内负向RPS、temporal MVP、collocated与L0加权预测；P/B参考列表固定宽度修改已贯通解析、DPB最终顺序与作业消息；P/B低层命令、phase-2参考映射、多表面DMA池和DPB绑定runner已实现；runner只在phase-2完成并失效对应槽后提交DPB，真实x265 IDR→P→B宿主链通过，旧单表面runner入口保持兼容。WPP、双slice/dependent WPP、2×2 tile与四slice tile真实夹具在主机模型中分别规划100/152/84/240条命令并覆盖ARM64构建；单slice P/B现已支持平面tile或无冲突WPP，动态DPB参考/权重消息header后插缩放写并执行tile步进或WPP行暂停；P 2×2 partial tile+缩放1102条、B 2×2 tile100条、P 4×2 CTB WPP78条通过主机布局，多slice独立P/B及受控dependent P/B已由prediction-picture API与runner prepare支持：真实WPP双slice P168/缩放1184、B164、2×2 tile P152、WPP依赖链168及tile依赖混合178条，整帧DPB一致性及失败不提交均有主机验证；P双表面与B三表面诊断已在ARM64构建中贯通60/68/76条phase-1、各自80写phase-2和IDR/B/P重排，但尚无真机 V3D/RPiVid 验收、真实命令执行与HEVC/P帧像素输出，P/B专用诊断真机执行、真实P/B硬件输出、媒体缓冲池/作业调度和图形命令编码/ABI仍未完成。 | 在受控overlay验收现有V3D/RPiVid基线、WPP/多slice/tile及P专用双表面诊断，在受控overlay执行P/B专用诊断并验收，再完善PU/系数/帧/参考缓冲、媒体API、图形ABI与调度。 |
| CSI 摄像头和 DSI 显示        | 尚未验证。                                                                                                                                                   | 确认物理接口、指定的兼容外设、固件、驱动及媒体或显示链路；对每个声明支持的组合测试采集或显示。                                        |
| 温度传感器、RNG 和看门狗     | **真机部分验证**：看门狗设备启动/喂狗/停止/重启及超时复位已通过；RNG200 可在专用测试镜像读取原始字，并新增显式受控会话、健康/重复筛选与原控制恢复模型。默认关闭的 RNG200 播种 ChaCha20 快速密钥擦除核心和显式 boot 路径可发布只读 `/dev/random`、`/dev/urandom`；AVS thermal 传感器已通过只读 `/dev/thermal0` 与 `--thermal-test` 单次采样验证。默认关闭的 BCM2711 监控状态机与 Pi 4B 独立 work queue worker 已实现周期采样、迟滞、回调、停止、FAULT/恢复和故障保留。 | RNG200 播种随机设备尚未真机验收，也无独立熵质量估计、密码学认证或侧信道测量；thermal 已有监控与显式协作 worker，但尚无告警传输、CPU 降频/冷却执行、boot 启动或长期真机连续验收。；新增默认关闭热保护转换计数guard与显式boot启动，未接告警/降频/冷却执行器或真机连续验收。 | RNG/thermal 实际执行器与真机长期验收尚未完成。 |
| 固件 GPIO、LED、稳压器和时钟 | **真机部分验证**：`--firmware-test` 只读验证 8 线 VideoCore expgpio、ACT/PWR LED、SD IO/SD VCC 和一个/两个固定稳压器、CPRMAN/firmware UART/EMMC2 时钟及 DTB 发现；默认关闭的显式 LED 控制会话和 `leds` 命令支持安全输出门禁、快照/回读/恢复模型。 | LED 真机写入尚未验收；不改变 GPIO 方向/稳压器/时钟，尚无设备节点、引脚中断/归属、时钟切换或多通道 mailbox。 |
| 状态指示灯、USB-C 和可选 PoE | 尚未验证。实际存在的功能取决于具体板卡和连接的配件。                                                                                                         | 在制定并执行安全测试前，先确认指示灯和电源控制器归属、USB-C 数据与角色能力，以及可选 PoE 硬件。                                       |

### 官方资料与当前板卡设备树

- [BCM2711 ARM Peripherals 手册](https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf)
  涵盖地址映射、GPIO、DMA、UART、SPI、I2C 等，但不是完整 SoC
  手册；不能仅凭中断表推断 GENET 或 PCIe 控制器的寄存器协议。
- [Pi 4B 产品手册](https://datasheets.raspberrypi.com/rpi4/raspberry-pi-4-datasheet.pdf)
  和[精简原理图](https://datasheets.raspberrypi.com/rpi4/raspberry-pi-4-reduced-schematics.pdf)
  用于核对板级接口、电气约束和连接；精简原理图不是完整 BOM。
- [BCM2711 官方介绍](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/processors/bcm2711.adoc)
  说明以太网控制器原生连接 SoC，PCIe 连接 USB 控制器。
  [官方 USB 说明](https://github.com/raspberrypi/documentation/blob/master/documentation/asciidoc/computers/raspberry-pi/usb-bus-on-raspberry-pi.adoc)
  指出四个 USB-A 口连接 VL805，USB-C 上另有默认禁用的控制器。
  Pi 4B 的 USB-A 支持因此需要 PCIe、VL805 和 USB 协议栈，不能用
  USB-C 控制器的设备树节点代表四个 USB-A 口。
- [官方 Pi 4B Linux 设备树](https://github.com/raspberrypi/linux/blob/rpi-6.12.y/arch/arm/boot/dts/broadcom/bcm2711-rpi-4-b.dts)
  可作为板级连接参考，不代替运行时设备树或控制器手册；PHY 芯片、
  固件接口和许可仍需按实际板卡核对。
  [EEPROM 项目](https://github.com/raspberrypi/rpi-eeprom)提供
  工具和预编译固件，不等于完整启动固件源码。

本轮通过串口在现运行镜像中只读执行 `dtinfo --summary` 和指定节点
查询，未访问外设寄存器、改变引脚或重启。固件传入的 DTB 标识
Rev 1.4，列出四个 CPU 节点；这不意味着四核已启用。该次 DTB 中：

| 节点 | 观察到的属性 | 边界 |
| --- | --- | --- |
| `/scb/ethernet@7d580000` | `brcm,bcm2711-genet-v5`，`status = "okay"` | 内部 MAC 环回及物理 RGMII/PHY 单帧 ARP 收发已验证；尚未接入网络协议栈。 |
| `/scb/pcie@7d500000` | `brcm,bcm2711-pcie`，节点本身未指定 `status`，有 `dma-ranges` | 仍须检查祖先状态和正确转换；未枚举 PCIe。 |
| `/soc/rng@7e104000` | `brcm,bcm2711-rng200`，`status = "okay"` | 不代表已初始化或可作为安全熵源。 |
| `/soc/mailbox@7e00b880` | `brcm,bcm2835-mbox`，节点本身未指定 `status` | 不代表 SinxOS 已实现固件属性协议。 |
| `/soc/usb@7e980000`、`/soc/i2c@7e804000`、`/soc/spi@7e204000` | 均为 `status = "disabled"` | 不自动启用，也不改动共享引脚。 |

节点 `reg` 是总线地址，必须按其父总线 `ranges` 转换；DMA 地址必须
另行处理 `dma-ranges` 和缓存一致性。固件或配置变化可能改变这些
结果，设备树内容不是外设实际工作的证明。
默认 Pi 4B 固定设备映射是 `0xfe000000..0xffffffff`，不包括 GENET
的 CPU 地址 `0xfd580000` 或 AVS monitor 的 `0xfd5d2000`。仅 PHY
诊断选项额外映射 `0xfd580000..0xfd58ffff`，仅 thermal 配置额外映射
`0xfd5d2000..0xfd5d2fff`，并在启用 MMU 前分别检查 DTB 的 `no-map`；
资源发现本身不允许解引用未映射地址。

### 后续可验收的小步

1. **GENET 基础**：设备树资源发现、PHY 状态读取、MAC/RGMII 快照配置
   和单帧内部 MAC 环回 DMA 收发已完成下述验证；优先移植许可证兼容的
   GENET/PHY 驱动，而非重新编写完整驱动。仍需核实实际 PHY 型号和
   时钟、独立冷启动及物理链路收发。
2. **有线链路**：已为受限 DMA 建立地址转换、缓冲区所有权、缓存同步和
   越界保护，并验证单帧内部 MAC 环回；仍需实现物理链路 MAC/PHY 收发、
   中断、持续流量和失败恢复，再接入网络栈。验收要求在指定对端验证
   链路上下线、双向流量及重启恢复；U-Boot 的 TFTP 不算 SinxOS 网络。
3. **PCIe 与 USB**：独立验证 PCIe 配置空间、窗口、DMA 与中断，枚举
   板载 VL805 后再实现 xHCI 和 USB 枚举；使用指定键盘和可丢弃存储
   介质验证，不将枚举成功当作存储写入或热插拔完成。
4. **其他接口**：按时钟、复位、引脚、电源及固件依赖分别推进 I2C、
   SPI、Wi-Fi、蓝牙和显示。每项先确认接线或外设、定义失败恢复及
   真机验收，再启用相应功能；未配置的引脚不主动驱动。

上述是分阶段工作，资源发现不代表网络驱动已完成。新镜像优先在
RAM 启动并验证，更新 SD 前仍须保留配对的启动环境和镜像备份。

### 现成驱动的复用

优先选择与目标硬件匹配、许可证可用且能在本项目维护的现成驱动；移植
时保留原版权、许可及来源，并检查其依赖与安全假设。以下是已核查的
候选，各项移植和真机验收状态见下表：

Linux 是硬件行为、设备树和依赖的重要参考，但 SinxOS 不是 Linux：
Linux 的 `CONFIG_*` 不能直接启用 SinxOS 不具备的 Linux 驱动框架。
例如 Linux v6.12 的 [`CONFIG_BCMGENET`](https://github.com/torvalds/linux/blob/v6.12/drivers/net/ethernet/broadcom/Kconfig)
依赖 PHY、MDIO 和内核网络设施；[`CONFIG_BRCMFMAC_SDIO`](https://github.com/torvalds/linux/blob/v6.12/drivers/net/wireless/broadcom/brcm80211/brcmfmac/Kconfig)
还依赖 MMC、无线栈和固件加载器，蓝牙需要
[`BT_HCIUART_BCM`](https://github.com/torvalds/linux/blob/v6.12/drivers/bluetooth/Kconfig)
等 UART/HCI 支持。Pi 4B 的无线设备通常需要对应的 brcmfmac 固件、
板级 NVRAM 和蓝牙补丁；具体名称及许可须按实际芯片、板卡和驱动
匹配，SinxOS 目前尚无这些固件的加载路径，不能直接使用 Linux 的
固件安装说明。

Linux 的 [Pi 4B USB 复位实现](https://github.com/torvalds/linux/blob/v6.12/drivers/reset/reset-raspberrypi.c)
记录 VL805 固件可能由 EEPROM 或 VideoCore 加载；PCIe 和 xHCI 之外
仍需处理适用的固件复位接口，不能假定任何启动环境都自动加载。
Linux 驱动可能有 GPL 许可，直接复用须保留许可并审查整体组合及
再分发义务；不得将其改标为 Apache-2.0。

| 组件 | 上游候选 | 集成现状 |
| --- | --- | --- |
| GENET 网卡 | Zephyr 的 [GENET 驱动](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/eth_bcmgenet.c)、[MDIO](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/mdio/mdio_bcmgenet.c) 和[通用 PHY](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/phy/phy_mii.c)，均标注 Apache-2.0；其 [BCM2711 设备树](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/dts/arm64/broadcom/bcm2711.dtsi)包含 GENET。 | 已适配 MDIO/PHY、MAC/RGMII、DMA/IRQ 和本项目的单核 IPv4/ARP 网卡路径，100 Mbps UDP 真机通过，千兆稳定性未通过。Zephyr 通用网络接口未直接移植；它依赖 Zephyr 的设备、网络包、PHY、线程和缓存接口。其设备树兼容串也不同于本板实际启动 DTB。上游直接将缓冲区指针写入 DMA 描述符，移植时必须处理本板 `dma-ranges`、缓存、缓冲区生命周期和停止/错误路径，不能直接拷贝启用。 |
| GENET 另一候选 | RT-Thread 的 [BCM GENET 驱动](https://github.com/RT-Thread/rt-thread/blob/9ec9427767a06ceaf4baeb6fb7c536c607bcd73b/bsp/raspberry-pi/dm/ethernet/eth-bcmgenet.c)，标注 Apache-2.0。 | 依赖 RT-Thread 设备、DMA、PHY 与网络接口，可与 Zephyr 版本比较，但也不是即插即用。 |
| GENET Linux/U-Boot | [Linux 驱动](https://github.com/torvalds/linux/blob/master/drivers/net/ethernet/broadcom/genet/bcmgenet.c)为 GPL-2.0-only；[U-Boot 驱动](https://github.com/u-boot/u-boot/blob/master/drivers/net/bcmgenet.c)为 GPL-2.0-or-later。 | 可用于核对接口；不能当作 Apache-2.0 代码直接移植并重新标注许可证。任何源码复用需先审查组合及再分发义务。U-Boot 中网络可用不等于 SinxOS 已有网络。 |
| I2C、SPI、mailbox、PWM、SDIO 等 | NuttX 上游已有 [BCM2711 板级驱动目录](https://github.com/apache/nuttx/tree/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/arch/arm64/src/bcm2711)，相关源码标注 Apache-2.0。 | 优先对照本项目已有继承接口与实际 DTB，逐项移植和真机验收；不得仅凭源码存在就开启禁用节点或声明支持。 |
| PCIe | Zephyr 的 [BCM PCIe 控制器驱动](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/pcie/controller/pcie_brcmstb.c)标注 Apache-2.0。 | 有 BCM2711 路径，但依赖 Zephyr 的 PCIe、MMIO 和设备框架，且使用不同兼容串及固定窗口布局；尚未在 SinxOS 使用或验证。 |
| RNG200 | Broadcom 的 [OP-TEE RNG200 驱动](https://github.com/OP-TEE/optee_os/blob/bce2f88ab347b28f4149dacef2ad48ac67a500b6/core/drivers/bcm_hwrng.c)，BSD-2-Clause；[NetBSD RNG200 驱动](https://github.com/NetBSD/src/blob/dabee985462148ad41020de313e1139b621d1312/sys/dev/ic/rng200.c)用于核对健康状态位。 | 已移植公共原始字读取接口到 `drivers/random`，许可见 [BSD-2-Clause 通知](licenses/bcm-rng200.txt)。默认关闭，不向熵池记账，不声明密码学安全。 |
| Thermal 传感器 | [Linux v6.12 BCM2711 AVS RO thermal 驱动](https://github.com/torvalds/linux/blob/v6.12/drivers/thermal/broadcom/bcm2711_thermal.c)为 GPL-2.0+，仅用于核对寄存器、有效位和系数换算行为。 | 已独立实现 `drivers/thermal` Apache-2.0 驱动、只读 `/dev/thermal0` 与 DTB 校验；完成单次真机采样，尚无 thermal 框架、持续监控、告警或降频策略。 |

离线检查此前捕获的 Rev 1.4 运行时 DTB：PCIe 节点及其祖先均未
指定 `status`；`reg` 经父 `/scb` 的 `ranges` 转换为 CPU 地址
`0xfd500000`、长度 `0x9310`，两个 GIC SPI 编号为 147、148，
触发标志均为 4。节点声明一个 PCIe 内存输出窗口：PCI 总线起始
`0x80000000`、父总线起始 `0x600000000`、长度 `0x80000000`；
其 `dma-ranges` 另行描述 PCI 总线 `0x400000000` 到父总线 `0`
的长度 `0xc0000000` 的窗口。这里是设备树原始资源，不证明映射、
链路或设备可用，也不能替代运行时验证。

`--pcie-test` 在运行时解析设备树，分别经 `/scb` 的 `ranges`
及 `dma-ranges` 翻译窗口；仅接受一个 PCI 32 位内存窗口、
一个 DMA 窗口，拒绝越界、重叠和 IOMMU 路径。PCIe 控制器本身
的 `interrupt-map` 用于其子设备，不用于翻译控制器自身的两个
中断；父级中断映射仍不支持。Rev 1.4 真机 RAM 镜像 SHA-256
`ad4d339874c2c2512cbfd6b4afde1cd749a694f2109da9ec5b9d49e3a04bcf92`
输出 `PCIETEST PASS`，CPU 寄存器地址 `0xfd500000`、GIC ID
179/180，窗口数值与以上记录一致；启动区 CRC32 前后为
`2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。此诊断没有映射或
读取 PCIe 寄存器，更没有枚举设备或启用 DMA。

另一次仅供实验的 RAM 镜像
`1087283c6253de5f25500cc5dc752c424cc06d8373982e0804bb8d1e5b9aa696`
在成功输出 `PCIETEST PASS` 后，尝试读取控制器状态寄存器
`0xfd504068`，未输出状态测试结果，随后报告 `Synchronous Abort`、
`esr 0x02000000` 并复位。启动区 CRC32 前后仍为
`2d26bb8d` / `bff4c85f`，原 SD 启动已恢复。实验访问代码已撤除；
异常原因尚未确定，不能仅凭设备树、U-Boot 的链路状态或 no-map
检查推断寄存器可安全访问。再次访问前必须先查明异常原因并验证
供电、时钟、映射与异常恢复；不得试探下游配置空间。

异常报告的实际 ELR 为 `0x3b329580`，LR 为 `0x9c8d8`。
对照本地保存的同版本 U-Boot 二进制，按报告的重定位差值换算后，
ELR 落在偏移 `0x2580` 的常量池，日志中的指令字也与其重定位后的
内容一致；因此该 ELR 不是 PCIe 的加载指令地址。这个对照不能证明
跳转原因或首次异常的位置，需在安全条件下捕获原始异常级、ESR、
FAR、ELR 和向量状态后才能继续判断。

独立只读诊断 `--el2-test` 在另一次真机 RAM 启动报告
`HCR_EL2=0x80000020`、`VBAR_EL2=0x3b329000`、
`VBAR_EL1=0xad000`；EL1 向量地址与该镜像的链接符号一致。
HCR 的 AMO 位为 1，存在将物理 SError 路由到 EL2 的可能。
上次异常 ELR 恰好等于本次 VBAR_EL2 加 `0x580`，即低异常级
AArch64 SError 向量入口；两次启动不等同于一次原始故障捕获，因此
这只是异常跳转路径的线索，不能断定原始异常类型或 PCIe 根因。
该诊断镜像 SHA-256
`75717cc86d20caf453c54cfc9e12cdc285cf03a9312a5b5eea74d60710caf0ab`；
MBR/系统分区 CRC32 前后分别为 `2d26bb8d` / `bff4c85f`，
原 SD 启动已恢复；诊断不访问 PCIe 寄存器或更改异常路由。

随后在 U-Boot 只读检查确认本次重定位基址 `0x3b327000`，地址
`0x3b329580` 处前两个字为 `3b3e45a8 00000000`，与上次异常日志
中的重定位后常量一致；该地址不是有效的 SError 入口指令。此检查
未复现 PCIe 访问，也未捕获最初的异常。测试前后启动区 CRC32
仍为 `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。当前启动路径
保留固件的 EL2 向量和 HCR 路由；建立独立、可验证的 EL2 异常
处理及恢复策略之前，不能依赖该入口处理来自 EL1 的 SError。
作为独立佐证，[上游 U-Boot v2025.01 ARM64 向量表](https://github.com/u-boot/u-boot/blob/v2025.01/arch/arm/cpu/armv8/exceptions.S)
只提供当前异常级的前八个入口；板上使用的构建是不同修订，不能仅凭
该上游文件断定其二进制内容，以上真机内存读取才是本次证据。

独立真机诊断 `--el2-amo-test` 在 EL2 启动时清除 HCR 的 AMO 位，
不更改其他 HCR 位；默认及 `--el2-test` 均不启用该修改。镜像
SHA-256 `a11937161d32254330956ae6e590b576cce8f49e9fbd02168af4238ef366c293`
输出 `EL2AMOTEST PASS before=0x0000000080000020 after=0x0000000080000000`，
MBR/系统分区 CRC32 前后为 `2d26bb8d` / `bff4c85f` 并恢复原 SD 启动。
诊断仅验证寄存器读回和正常启动，没有产生或处理 SError；更高异常级
路由、EL1 异常处理和恢复均未验证，不能据此重新访问 PCIe。

异常入口检查还发现可恢复异常处理器返回时缺少回到异常恢复代码的
链接，以及保存的异常深度与退出时减一不一致。现已改为可返回调用，
并让保存帧包含当前异常深度；新任务的合成帧和已有信号合成帧均使用
深度 1。单核真机 RAM 联合诊断镜像 SHA-256
`3335a6c34ec540f4ef80949240de228631f4f993fe7de76f427475734aeff6a0`
输出 `BRKTEST PASS error=0`：同一受控断点执行两次，返回后深度为零；
IRQ、定时器、补偿 tick、调度队列、FIFO 和任务生命周期测试也通过。
测试前后启动区 CRC32 为 `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。
进一步检查 SGI 处理时深度为 1、返回后为 0，以及 132 个新建任务
运行时深度为 0。真机镜像 SHA-256
`beb6d57c1af967cb8d8c6117e00172072c5a76ffa9bd274b49b2559baf318311`
通过上述诊断，启动区 CRC32 不变并恢复 SD 启动。后续镜像 SHA-256
`bb7cbe78c253a8a6a3ea122fd73bd2a438c9585a67b687f1c7fc5c1639b74161`
将信号发给正在休眠的另一个任务，验证处理器和恢复后的异常深度为 0，
输出 `SIGNALTEST PASS error=0`，SD 启动及分区 CRC 不变。该测试发现
信号中断休眠时 `nanosleep` 返回 0，且被忽略的信号会提前唤醒休眠。
修复后真机镜像 SHA-256
`908abc52467de3ee6d348f026d881c2267e8cf8a8c998de6de65d95b59b5b115`
验证相对和绝对休眠的中断返回、相对休眠的剩余时间、忽略信号、正常
超时、信号处理器内的嵌套休眠及同步等待被屏蔽的信号；启动区 CRC
不变并恢复 SD 启动。这不验证 SMP、取消、受保护构建、嵌套信号、
真实 SError、EL2 故障恢复、FPU 或 PCIe。

该 Zephyr 固定版本使用 `brcm,brcmstb-pcie` 兼容串，并假定两个
输出窗口和第三个数组项用于 DMA；本板 DTB 的兼容串为
`brcm,bcm2711-pcie`，只有一个输出窗口，DMA 单独位于
`dma-ranges`。移植须正确解析两类窗口及父总线转换，验证完整地址
范围和 PCIe 配置空间访问条件；不能直接启用其初始化：该路径会复位
控制器和端点，并启用总线主控。DMA 所有权、故障恢复、固件复位及
PCIe 中断仍需单独解决。

本仓库保留 PCI 公共头文件，仍无 `pci_register_controller` 公共实现；
现有 `drivers/pci/pcie_brcmstb.*` 和 `drivers/usb/xhci.*` 为受限的独立
诊断接口，最新真机结果见下文阶段 3。Apache-2.0 NuttX 上游提供
[PCI 核心](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/drivers/pci/pci.c)
及 [PCI xHCI 适配](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/drivers/usbhost/usbhost_xhci_pci.c)，
但该版本的 xHCI PCI ID 表尚未包含 VL805，仍须适配设备匹配、主机
控制器映射、中断、DMA 和固件复位；源码存在不等于已集成。

`--mailbox-test` 是默认关闭的单核真机诊断，复用 Apache-2.0
NuttX BCM2711 mailbox 的寄存器与 property 协议。它仅查询固件版本、
SoC 温度和配置时钟频率；
板级代码检查唯一设备、祖先状态、MMIO 和当前板卡的 `dma-ranges`，
将内核 BSS 内的固定缓冲区转换为 VideoCore 总线地址。驱动串行化请求、
同步数据缓存并有界等待；提交后超时、状态读取错误或响应地址不匹配
时隔离缓冲区，不再发送请求。调用者必须独占 mailbox；不支持其他
通道和并发客户端。动态保留区仍未分配，这不是通用 DMA 内存管理。

Rev 1.4 真机从 RAM 启动 SHA-256
`18501178594aeb7f55e9cf2e462fd2cbe32b93974d9c42eee1e212165d9221d3`
的诊断镜像，输出 `MAILBOXTEST PASS error=0 revision=0x698cca87`。
测试前后 MBR/系统分区 CRC32 为 `2d26bb8d` / `bff4c85f`，已恢复
原 SD 启动，未更新 SD 镜像。主机桩覆盖超时及隔离；真机尚未注入
固件超时或验证多通道。提交后的失败可能留下固件访问，不能热重启
或重用缓冲区；仅在成功标记出现时自动恢复，失败须完整断电。
包含温度查询的 RAM 镜像 SHA-256
`4aae7f97d3a68d4cef5d3e2342e3e70c10fd412a219082abd86e36db4a4012ac`
在同一板卡输出 `MAILBOXTEST PASS error=0 revision=0x698cca87 temp_mC=51085`，
启动区 CRC32 不变并恢复 SD 启动；该结果仅为一次测量。
最终版本镜像 SHA-256
`76de059580b662e23b93b29e704ff77aa63957c643d7cc20dc9df5c088c8e97d`
输出 `MAILBOXTEST PASS error=0 revision=0x698cca87 temp_mC=52546`，
启动区 CRC32 不变并恢复 SD 启动。
增加 UART 时钟查询后的 RAM 镜像 SHA-256
`3b7a8c6ff1660a858b0e8225cbd3a2e44079ab87e3e7e238f82a8a81678af1c3`
输出 `MAILBOXTEST PASS error=0 revision=0x698cca87 temp_mC=52059 uart_hz=48000000`，
启动区 CRC32 不变并恢复 SD 启动。时钟结果是固件报告的配置频率，
不表示已经实测或验证了其他时钟。

`drivers/thermal` 新增 `brcm,bcm2711-thermal` 只读 AVS 传感器驱动，寄存器
和换算行为参考 Linux v6.12 `bcm2711_thermal.c`（GPL-2.0+，独立实现）。
`--thermal` 在真机 flat 镜像中映射 AVS monitor
`0xfd5d2000..0xfd5d2fff` 并注册只读 `/dev/thermal0`；板级代码验证
`/soc/avs-monitor@7d5d2000`、`/soc` `simple-bus`/`ranges`、thermal
节点、`#thermal-sensor-cells = 0` 及唯一匹配 `cpu-thermal` 区域的
`thermal-sensors` 和 `coefficients`。驱动读取偏移 `0x200` 的状态寄存器，
检查 bit16/bit10 有效位，取低 10 位并按 DTB 系数换算毫摄氏度；读取
输出保持为纯十进制温度加换行，较短缓冲区会截断该行。
`--thermal-test` 在启动时直接读取并与 `/dev/thermal0` 交叉核对，限制
合理温度范围后输出结果。Rev 1.4 RAM 诊断镜像 SHA-256
`3ab5cd766974cff40e53e515d7da8f12a36942693fc812eb71d461ab7792f989`
输出 `THERMALTEST PASS error=0 temp_mC=49660 raw=0x000106e4`（采样
code 740，按系数 `-487`/`410040` 得到 49660 mC）；MBR/系统分区
CRC32 前后为 `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。该结果只验证
一次只读采样，不代表持续监控、超温中断/降频、热区告警或独立冷启动
时钟配置；驱动当前未接入 NuttX thermal 框架，不能替代完整 thermal
policy。

阶段 1 固件基础驱动已接入：通用 `bcm2835_mailbox_property()` 支持最多
26 个值字并校验响应长度，firmware expgpio、GPIO LED、fixed/GPIO
regulator、CPRMAN 只读时钟及 firmware clock/reset 驱动位于 `drivers/`，
各自 README 记录来源与限制。板级代码验证 `/soc/firmware` 的 mailbox
引用、`dma-ranges`、clocks/gpio/reset 子节点、`/leds` 两个 LED、5 个
调节器节点（SD IO/VCC、cam1、3v3、5v0）和 `/soc/cprman@7e101000` 及
振荡器父时钟；`--firmware` 启用发现，`--firmware-test` 额外运行只读
诊断。Rev 1.4 真机诊断镜像 SHA-256
`45531847c89553c72b2d98de6b0e72c5af5dc9080a087b508f60b0c4d03bf675`
输出：

```text
FWFIRMTEST PASS error=0 gpio_state=0x42 gpio_out=0x7f act=0 pwr=1 sd_io_uv=3300000 sd_vcc_uv=3300000 regs=5
CLOCKTEST PASS error=0 osc_hz=54000000 cprman_uart_hz=48000001 fw_uart_hz=48000000 uart_src=6 cprman_emmc2_hz=100000002 fw_emmc2_hz=100000000 emmc2_src=6 uart_en=1 fw_uart_en=1
```

该输出只读观察现存固件配置，没有改变 ACT/PWR LED、SD 电源/IO 电压、
GPIO 方向或时钟，也没有触发固件 USB 复位；MBR/系统分区 CRC32 前后为
`2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。CPRMAN 计算值因定点舍入比
固件报告值高 1–2 Hz，在容差内；`uart_src=6`/`emmc2_src=6` 对应
PLLD_PER。阶段 1 尚未让控制台或 SD 驱动实际切换到这些时钟，也不包含
稳压器/时钟写接口、多通道 mailbox 或超时恢复后的重用。

固定版本的 [NuttX BCM2711 I2C 实现](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/arch/arm64/src/bcm2711/bcm2711_i2c.c)
还不能直接启用：消息合并条件仅在方向、地址和频率全部不同时停止，
循环向后移动消息指针时仍传入原始消息数，合并后的消息也未在外层循环
跳过；接收路径等待中断没有超时。这些路径需要在移植时修复和测试，
并正确处理重复起始、失败恢复、实际时钟与引脚归属。当前板卡 DTB 禁用
该 I2C 节点，尚无指定的外接 I2C 设备，不能将代码存在当作真机验收。
在当前 SD 启动的真机 shell 只读运行 `dtinfo /soc/i2c@7e804000`，
确认节点仍为 `disabled`，兼容串包含 `brcm,bcm2711-i2c` 和
`brcm,bcm2835-i2c`，原始 `reg` 为 `0x7e804000/0x1000`、
GIC SPI 为 117、标志为 4，声明频率 100 kHz。以上仅是固件设备树
声明，不表示控制器时钟或引脚已配置、总线可用，未启用节点或访问寄存器。

`./scripts/build_rpi4b_cli.sh --rng200` 在真机 flat 镜像中显式注册只读
`/dev/hwrng0`：板级代码检查设备树节点、父节点状态、唯一性和地址；
驱动串行读取、检查健康失败位并有界等待，不自动复位失败设备。每次
读取最多返回 128 字节，调用者应处理短读；不支持 `O_NONBLOCK`。
这是未经熵认证的原始数据接口，**不能替代 `/dev/random` 或用于加密**。
`--rng200-test` 在启动时通过设备接口读取 32 字节而不打印样本。
真机 Pi 4B Rev 1.4 通过 `RNG200TEST PASS error=0`，测试镜像 SHA-256
`774396f82353da113fc7d91285a7899666c542b26a77e8afba0add05b7df65b7`。
测试前后 MBR/系统分区 CRC32 为 `2d26bb8d` / `bff4c85f`，已恢复
原 SD 启动，未更新 SD 镜像。样本不全相同仅证明有限的基本运行，
不证明熵质量或适合加密；生产环境还需评估控制器所有权、持续健康
监测、恢复策略和熵池集成。当前调用会使控制器保持启用状态；已启用
时保留固件设置的其他控制位，不保证这些模式的熵质量。

NuttX 的 [BCM2711 mailbox 驱动](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/arch/arm64/src/bcm2711/bcm2711_mailbox.c)
提供温度及固件属性接口，标注 Apache-2.0，但尚不能直接启用：它把
请求缓冲区指针截断为 32 位后提交固件，部分请求使用栈缓冲区，超时
后未证明固件已停止访问；它还丢弃其他通道的响应。移植前须验证
VideoCore 可访问的地址转换、缓存和请求缓冲区生命周期，并处理迟到
响应及通道共享；当前已有独占真机诊断通过 mailbox 查询温度，但尚不
支持多通道和通用并发客户端。

资源发现、MDIO 和链路诊断是当前实验代码，不是完整网络驱动；后续
适配现成驱动时应尽量复用已有上游功能，并根据实际接口保留或替换这些
诊断，不能把它们误认为已完成网络收发。

已将项目现有的 Clause 22 铜缆自协商只读解析提取到公共
`drivers/net/phy/mii_link.c`，并适配 Zephyr PHY 的标识读取，通过
MDIO 回调与板级资源校验解耦。标识读取在两个寄存器全部成功且值
有效时才修改输出；还适配了显式自动协商重启。这不是完整的 PHY
驱动，不提供完整 PHY 初始化或持续链路监控，也不提供 MAC 驱动。

集成标识读取后的 Pi 4B Rev 1.4 RAM 诊断镜像 SHA-256
`5c0cd7665adcda0b14e1237293634b38376225751a6c17727ef932015edee646`
读出 `id=0x600d84a2`、1000 Mb/s 全双工，MBR/系统分区 CRC32 前后
为 `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动；未向 PHY 写入。
U-Boot 首次 ping 失败，重试成功，原因尚未确定。

### 网络栈初始化诊断

`./scripts/build_rpi4b_cli.sh --net-test` 显式配置继承的网络栈、
IPv4、UDP 与 I/O 缓冲池，并跳过尚不存在的板级网卡初始化。启动时
创建两个 UDP 套接字，验证端口绑定、重复绑定拒绝及关闭后的端口
复用，成功输出 `NETTEST PASS error=0`。这不测试收发或 DMA；默认
镜像仍关闭网络。配置读取器不
展开 Kconfig 默认值或 select；当前网络 Kconfig 尚未接入顶层菜单，
脚本显式提供此诊断所需配置，其他协议组合尚未验证。

真实 Pi 4B Rev 1.4、8 GiB 上通过 U-Boot TFTP 将脚本生成的镜像
（SHA-256 `52074bae10d4279c9fccd4e199ac33165df17a3839aff57832000b25db7bd60a`）
加载到 RAM，自检和 CLI 交互通过；测试前后 MBR/系统分区 CRC32 为
`2d26bb8d` / `bff4c85f`，已恢复原 SD 自动启动。U-Boot 报告设备树
保留区错误，内核报告动态 DTB 保留区未分配，这些提示仍需后续处理；
本次未验证网络包传输或修改 SD 镜像。

随后扩展绑定冲突和端口复用自检，真机 RAM 镜像 SHA-256 为
`49d6292568b280a05133c1c5cdc5cc28ce506737b7dcdcfd26aaee5357483c96`；
自检和 CLI 通过，MBR/系统分区 CRC32 与上述相同，已恢复原 SD 启动。

`--loopback-test` 使用移植自 Apache NuttX 固定版本
`5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38` 的公共软件回环驱动
（Apache-2.0），验证有界 IPv4 UDP 载荷发送和接收。单核 Pi 4B
真机 RAM 镜像 SHA-256
`b670d86880e94d4edcccb31e77c89d395a3fc8249c2935aaa697ca74a842f243`
输出 `LOOPBACKTEST PASS error=0` 并恢复原 SD 启动；测试前后
MBR/系统分区 CRC32 仍为 `2d26bb8d` / `bff4c85f`。该实验不测试 GENET、DMA 或
物理网络，当前只支持单核、高优先级工作队列及无组播的配置；
IPv6 和其他网络组合尚未验证。

公共 MII 解析提取后的真机 PHY 诊断镜像 SHA-256 为
`6cf85ecc4c7941f88323f1ff478d8510d540c734ce536fa8ee35a49661b61845`。
RAM 启动后读到 PHY ID `0x600d84a2`、链路 1000 Mb/s 全双工；启动区
CRC32 不变并恢复 SD 启动。首次 TFTP 传输超时，核验并恢复 SD 后重试
成功；超时原因尚未确定。

在一次额外试验中，将 U-Boot 的临时 `tftpblocksize` 设为 512 后
传输成功，但日志仍有两次超时重传；主机网卡的累计接收错误由 37
增至 39、CRC 错误由 22 增至 23。计数覆盖了启动和复位过程，不能
据此确定故障位置或证明缩小块大小解决问题；环境变量未保存到 SD。

### GENET 设备树资源诊断

- `./scripts/build_rpi4b_cli.sh --genet-test` 构建默认关闭的诊断
  镜像，解析启用的 GENET、两个 GIC 中断、MDIO 寄存器范围、
  `phy-handle` 和 PHY 地址。检查节点祖先、引用唯一性、RGMII 模式
  和 MDIO 范围；失败时报告错误，不访问或修改外设寄存器。
- `./tests/dtinfo/run_genet_tests.sh` 用主机 sanitizer 检查有效资源、
  引用缺失/重复/畸形、禁用祖先、错误模式、越界 MDIO、PHY 地址及
  中断错误，以及 DMA 地址转换的边界和冲突；可将真实启动 DTB 作为
  唯一参数核对本板预期。
- Rev 1.4 真实板使用 405504 字节 RAM 诊断镜像，SHA-256
  `1c13ce9e4ee973a0fe6e3dcd1559eba3e92088b64e55f130ce8b635263a04728`。
  输出 GENET CPU 地址 `0xfd580000`、长度 `0x10000`，MDIO 地址
  `0xfd580e14`、长度 `0x8`，GIC ID 189/190、标志均为 `0x4`，
  PHY 地址 1。诊断前后 MBR/系统分区 CRC32 为 `2d26bb8d` /
  `bff4c85f`；测试后软件复位，已恢复原 SD 自动启动。
  没有读取 PHY 寄存器、初始化网卡、发送网络数据或更新 SD 镜像。

### GENET DMA 地址窗口诊断

- 诊断从 GENET 的父总线读取 `dma-ranges`，仅接受直接位于根节点下
  的 `/scb` simple-bus、双单元数字地址和无 IOMMU 的拓扑。要求整个
  非空物理区间落入唯一窗口；物理或设备地址冲突、跨窗口、数值溢出、
  缺失或畸形属性及其他拓扑均拒绝，失败不修改输出。
- 本板实际 DTB 中 `/scb` 包含物理 `0xfc000000..0xff7fffff`
  到设备地址 `0x47c000000..0x47f7fffff` 的窗口，以及物理和设备
  地址均为 `0..0x3ffffffff` 的窗口；前者的物理范围与后者重叠，
  因此转换该重叠范围会被拒绝，而不是任意选择一个别名。
- Rev 1.4、8 GiB 真机使用 SHA-256
  `6146fb6c68268be81469817808e248e1708056bddc6894f4cc4175e1973f0365`
  的 RAM 镜像，输出
  `GENETDMATEST PASS sample=0x1000/0x1000 dma=0x1000 error=0`。
  这是虚构地址区间的设备树解析示例，并未访问该内存，不证明该区间
  可用、属于系统 RAM、设备可达或缓存一致；没有启动 DMA。诊断前后
  MBR/系统分区 CRC32 为 `2d26bb8d` / `bff4c85f`，软件复位后恢复
  原 SD 自动启动。
- PHY 诊断还对内核独占的对齐静态缓冲区进行转换，检查其位于 BSS 和
  当前 flat 恒等映射的低地址 RAM 内。Rev 1.4 RAM 镜像 SHA-256
  `cdd5b126fd787293a4e5f7297f131265b22799d2ee152d1d9fed5c0169e8369e`
  输出 `GENETDMABUFTEST PASS addr=0xe3800 size=2048 dma=0xe3800 error=0`；
  启动区校验无变化并恢复 SD 启动。这仅确认该镜像中缓冲区的地址
  落入设备树窗口，不证明 GENET 实际可访问内存、DMA 一致性或停止
  后的缓冲区生命周期；仍未启动 DMA。

### GENET PHY 诊断

- `./scripts/build_rpi4b_cli.sh --genet-phy-test` 构建默认关闭的
  flat 诊断镜像，包含资源发现和 Clause 22 PHY 寄存器读取。MDIO 操作
  使用互斥锁、有界轮询及显式错误返回；读取状态寄存器两次以获取
  当前链路状态，读取可能清除 PHY 的锁存状态。诊断不写 PHY 配置，
  不初始化 MAC、不启用 DMA。该功能目前依赖固件或 U-Boot 已配置的
  时钟、引脚及 PHY，不能视为独立冷启动初始化。
- 同一诊断读取并校验设备树中的以太网 MAC 地址，优先使用
  `mac-address`，仅在其不存在时使用 `local-mac-address`；长度错误、
  全零或组播地址均报错，不尝试生成地址或读取 NVMEM。Rev 1.4
  RAM 镜像 SHA-256
  `da28b021133a75f0a8619363bcedfd4b0a776e1fdd967261de7f28613de56a25`
  输出 `GENETMACTEST PASS error=0`，未打印地址、未设置 MAC 寄存器，
  启动区校验无变化并恢复 SD 启动。
- 公共 `drivers/net/bcmgenet` 地址寄存器操作适配自 Zephyr，要求
  调用者独占控制器；仅当 MAC 和 DMA 的启用位关闭、DMA 状态报告
  禁用时允许写入，写后校验，失败尝试恢复原始寄存器，恢复失败返回
  `-EUCLEAN`，不能假定地址未改变。独立单核真机选项
  `--genet-mac-write-test` 暂时写入不同的本地地址并恢复，不能与
  其他控制器使用者并发。Rev 1.4 RAM 镜像 SHA-256
  `4ddf6d18a94108c6e01cfd19d53d8f52839892d78f5537017d20e0869516b404`
  输出 `GENETMACWRITETEST PASS error=0`，PHY 链路正常；MBR/系统分区
  CRC32 前后为 `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。
  测试未启用 MAC 收发或 DMA，不验证排空、并发或断电恢复。
- `drivers/net/bcmgenet` 还适配同一 Zephyr 固定版本的 UMAC
   速率/双工配置，支持 10/100 Mbps 半/全双工和 1000 Mbps 全双工。
   仅允许在 MAC 和 DMA 停止、MAC 不在软件复位时设置，保留其余
   command 位，读回校验并支持原值恢复。Rev 1.4 RAM 镜像 SHA-256
   `a6da0fb161915324b04fa1b8a2ad2abd16f3420167b1b1528df51f9729a95c16`
   输出 `GENETMACLINKTEST PASS speed=1000 full=1 error=0`：临时配置
   协商的 1000 Mbps 全双工及另一编码 10 Mbps 全双工，每次读回并恢复。
   MBR/系统分区 CRC32 前后为 `2d26bb8d` / `bff4c85f`，已恢复原 SD
   启动。这不是 10 Mbps 物理链路测试，也未配置 RGMII、pause 策略、
   PHY 初始化或启动收发/DMA；其他速率/双工组合目前仅通过主机测试。
- 独立真机选项 `--genet-rgmii-test` 在停止状态配置 RGMII-RXID，
  然后恢复原始 port/OOB。采用 Zephyr 的寄存器定义，但按 Linux v6.12
  对 `rgmii-rxid` 的处理清除 `ID_MODE_DIS`，而不是照搬 Zephyr 示例
  固定设置该位的策略。Rev 1.4 RAM 镜像 SHA-256
  `9fded5f530df324436d3ca0bfbd3b5e7e718bcf669306e0fa27e6d4a35a57d82`
  输出 `GENETRGMIITEST PASS mode=rgmii-rxid error=0`，记录并恢复的
  原始 port/OOB 为 `0x00000003` / `0x00f10050`；配置时 OOB 读回为
  `0x00f00050`，不强制 link-up。MBR/系统分区 CRC32 前后为
  `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。最终镜像首次 ping
  失败后有界重试成功；这不是网络故障已修复的证明。
  测试不初始化 PHY 或启用 MAC/DMA，不证明 RGMII 电气时序正确，
  也不能将 U-Boot 遗留的 PHY 协商结果当作 SinxOS 独立网络能力。
- `drivers/net/phy` 的 `mii_phy_initialize` / `mii_phy_restore` 执行
  有界 Clause 22 软复位、按 BMSR 和扩展状态设置 10/100/1000BASE-T
  广告、重启自协商并校验三个控制寄存器的读回；`mii_phy_wait_link`
  提供有界链路等待。独立单核真机选项 `--genet-phy-init-test` 验证
  复位后重新协商并恢复链路，再恢复原 BMCR/ANAR/1000BASE-T 控制值。
  Rev 1.4 RAM 镜像 SHA-256
  `008dccf176b4f39e6f75467b2c95c53cc24b167431cd9aa8f92457608be3d756`
  输出 `GENETPHYINITTEST PASS original=0x1140/0x01e1/0x0300 speed=1000 full=1 error=0`；
  恢复后的链路仍为 1000 Mb/s 全双工。MBR/系统分区
  CRC32 前后为 `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。
- 该 PHY 初始化诊断仍运行在 U-Boot 已提供时钟、引脚和 PHY strap 的
  RAM 镜像中，不能当作无 U-Boot 的独立冷启动。软复位可能清除快照外
  的 BCM PHY 专属设置（如 EEE、LED 或 RGMII delay）；测试只恢复
  BMCR、ANAR 和 1000BASE-T 控制寄存器并验证链路，不启用 MAC/DMA
  或证明报文收发。PHY 型号仍只由 `0x600d84a2` ID 关联，未确认完整
  型号和全部厂商寄存器。
- Pi 4B 构建配置显式启用 `CONFIG_ARCH_DCACHE` 和
  `CONFIG_ARCH_ICACHE`，因为当前构建配置读取器不展开 Kconfig 的
  Cortex-A72 `select`；否则 CPU 启用缓存时维护接口会被编译为空操作。
  PHY 诊断还检查 SCTLR 数据缓存使能位，并对独占对齐的 RAM 缓冲区
  执行 clean、invalidate、flush 和数据校验。Rev 1.4 真机 RAM 镜像
  SHA-256 `ea639cf8d173f8a818ca0c35a6189692246ee75d7379f672fa1ce9b473e02f5a`
  输出 `GENETCACHETEST PASS line=64 error=0`，PHY 链路也通过；
  启动区校验无变化并恢复 SD 启动。此 CPU 侧测试不证明设备 DMA
  可达性、缓存一致性、并发安全或缓冲区生命周期。
- 真机复现并修复 ARM64 缓存几何读取沿用 `CSSELR_EL1` 层级的问题：
  预选 L2 后，修复前 L1 数据缓存查询错误返回 `1048576` 字节，
  正确值为 `32768`。读取现在在屏蔽本地中断时选择 L1、同步并
  恢复原选择。修复后 Rev 1.4 RAM 镜像 SHA-256
  `9c4e88b66c2d5fe908cdae252ffdf2687c90ebf282c83c477e8cf1ce8d98c072`
  输出 `GENETGEOMETRYTEST PASS l1=32768 read=32768 error=0`，
  缓存维护和 PHY 链路诊断也通过；启动区校验无变化并恢复 SD 启动。
  后续增加选择寄存器恢复检查后，RAM 镜像 SHA-256
  `1891bbe477e3a0c0bd8595e52d9e0960cf2fba6d98f1d74e8c74b4a47f28cfea`
  再次通过几何、缓冲区转换和 PHY 诊断，并恢复 SD 启动。
  非诊断默认构建的 RAM 镜像 SHA-256
  `1777d73a1c51113aec7fec5ae47dfc284e12f20705a9b4f3f17b34de8437028c`
  也在同一真机进入 shell，并恢复原 SD 启动。
- `./tests/genet/run_mdio_tests.sh` 使用寄存器和锁桩检查读写、非法
  参数、忙超时、读取失败、锁错误及 MAC/DMA 控制寄存器快照。寄存器
  接口参考
  [Linux UniMAC MDIO 驱动](https://github.com/torvalds/linux/blob/master/drivers/net/mdio/mdio-bcm-unimac.c)
  和 [U-Boot GENET 驱动](https://github.com/u-boot/u-boot/blob/master/drivers/net/bcmgenet.c)；
  引用不代表已经解决后续代码复用的许可证问题。
- 已从 Zephyr MDIO 适配读写传输路径至 `drivers/net/mdio`，保留上游
  版权和 Apache-2.0 许可；板级代码负责 DTB 资源和映射校验。该适配
  保留已有的锁、忙等待、超时与读取失败检查。写入提交后即使报错，
  PHY 状态也可能已改变，不可盲目重试；默认诊断不写 PHY，也未
  接入常规板级初始化或移植完整 MAC。
  Rev 1.4 真机 RAM 镜像 SHA-256
  `c47ee6c0f8f7fd75626f94cf6c419de2d9c6ce6cc5944f7b79cc6ea548923766`
  读取 PHY ID 和 1000 Mb/s 全双工协商结果成功；MBR/系统分区 CRC32
  前后为 `2d26bb8d` / `bff4c85f`，软件复位后恢复 SD 自动启动。
- 添加写接口后，Rev 1.4 真机 RAM 镜像 SHA-256
  `c8abacda56abcba73f2adaf7c3a972bf24c8a402492114cd49f78cd8a0e715e5`
  再次通过 PHY 和链路只读诊断，启动区 CRC32 不变并恢复 SD 启动；
  此测试没有调用或验证写接口。
- 独立真机选项 `--genet-phy-restart-test` 显式重启已启用的 PHY
  自动协商，并有界等待观察到重启或断链及链路恢复；会短暂中断
  以太网，不应在依赖该连接时运行。Rev 1.4 的 RAM 镜像 SHA-256
  `7cf1523f001085c27cff1702719cb95ae5d65f5d9af33b425e88908f0f322e56`
  输出 `GENETRESTARTTEST PASS error=0`，MBR/系统分区 CRC32 前后为
  `2d26bb8d` / `bff4c85f`，已恢复原 SD 启动。只验证该板和当时
  的链路协商，不代表 MAC 数据收发、异常链路恢复或所有 PHY 已支持。
- Rev 1.4、8 GiB 真机使用 SHA-256
  `0621f63977ad967ee549411132459fb38d755e503e828a3f76f4357f650dc22a`
  的 RAM 镜像，输出 `id=0x600d84a2 status=0x796d link=1 autoneg=1`。
  这只反映当时的连接状态，PHY 具体型号尚未确认。诊断前后 MBR 和
  系统分区 CRC32 为 `2d26bb8d` / `bff4c85f`；未写 SD，软件复位后
  恢复原 SD 自动启动。U-Boot 的网络加载不代表 SinxOS 网络收发。
- 同一选项额外只读 GENET 修订、MAC 命令和 RX/TX DMA 控制寄存器。
  Rev 1.4 真机 RAM 镜像 SHA-256
  `8fe80118becfb05ae2b80730aa66c1a2f901f26213e267794304398e2b5ab780`
  输出 `revision=0x06000000 mac=0x00000008 rx_dma=0x00020000
  tx_dma=0x00020000`；当时 MAC RX/TX 和 DMA 的启用位均为零。
  快照不与其他控制器使用者同步，禁用位为零也不证明在途 DMA 已排空、
  缓冲区可以复用或复位已完成；不能仅凭该结果启用新的数据通路。
  MBR/系统分区 CRC32 前后为 `2d26bb8d` / `bff4c85f`，软件复位
  后恢复原 SD 自动启动。
- 参考 Linux v6.12 的 GENET v3+ 寄存器布局，PHY 诊断还只读 RX/TX
  DMA 状态寄存器。Rev 1.4 RAM 镜像 SHA-256
  `3a6355dbe5ba0d65603a70a236cd9c41dde96adff651c2a8cd088de010c65ca1`
  输出 `GENETDMASTATUS PASS rx=0x0001ffff tx=0x0001ffff error=0`；
  启动区校验无变化并恢复 SD 启动。`PASS` 仅表示读取成功，状态
  位为一次非同步快照，不能证明先前传输已排空或允许复用缓冲区。
  Linux 的停机路径会检查 DMA 状态并等待排空。
- 公共 `CONFIG_BCMGENET_DMA` 提供有界停止流程：关闭 MAC 接收、
  关闭 TX DMA 并轮询状态、等待 10 ms、关闭 RX DMA 并轮询状态，
  最后关闭 MAC 发送；调用者须独占控制器。超时或寄存器读回失败
  可能留下部分停止状态，必须保留相关缓冲区。成功也不等于已建立
  完整的缓冲区所有权或恢复契约。
  `--genet-dma-stop-test` 只在 MAC 与 DMA 已禁用时执行；Rev 1.4
  RAM 镜像 SHA-256
  `90e32cc625d92be6296bc63ed3f37988881b31e0f55de388be1607263bc58d7d`
  输出 `GENETDMASTOPTEST PASS error=0`，MBR/系统分区校验无变化并
  恢复 SD 启动。真机尚未验证在途收发的停机、缓冲区回收和重新启动。
- `drivers/net/bcmgenet` 新增 GENET v5 UMAC 数据通路和 ring-16 DMA
  诊断接口：`bcmgenet_dma_prepare_umac` 在有界停止状态下 flush RBUF、
  复位 UMAC/MIB、设置最大帧为 1536 字节、2 字节 RX 对齐并屏蔽中断；
  `bcmgenet_dma_ring16_setup` 使用 64 字节对齐的 256 × 2048 字节 RX
  缓冲区和 2048 字节 TX 缓冲区填写 MMIO 描述符，并按硬件现有索引
  对齐 producer/consumer；`start`/`send`/`receive`/`consume` 提供有界
  DMA 环操作、缓存 clean/invalidate 和描述符校验。
  `bcmgenet_mac_loopback_start` / `stop` 提供 MAC 内部环回快照、启用、
  读回和恢复。该实现参考 Zephyr 控制寄存器思路，并与 Linux v6.12、
  U-Boot v2025.01 GENET 的寄存器顺序和行为交叉核对。
- 独立单核真机选项 `--genet-dma-loopback-test` 从内核堆分配对齐
  缓冲区，使用 DTB `dma-ranges` 转换其 DMA 地址；在 UMAC 复位后重新
  写入 MAC 地址和速率/双工，配置 RGMII-RXID，设置并启动 ring-16，
  经内部 MAC 环回发送一个 60 字节本地实验 EtherType 帧（`0x88b5`）并
  逐字节校验接收结果。随后停止 DMA，恢复原 MAC 地址、command 和
  RGMII 快照；回滚或恢复失败返回 `-EUCLEAN`。该诊断不恢复 RBUF、
  MTU、MIB 或中断数据通路配置。
  Rev 1.4 RAM 镜像 SHA-256
  `47fc0919dfd329346ca4a032835a502f8a69cb2ef2e7498df249be5f62bf820b`
  输出 `GENETLOOPBACKTEST PASS tx=60 rx=60 speed=1000 full=1 error=0`；
  链路保持 1000 Mb/s 全双工，MBR/系统分区 CRC32 前后为 `2d26bb8d` /
  `bff4c85f`，已恢复原 SD 启动。该结果验证了单帧内部 MAC 环回和
  DMA 环收发路径，不证明物理 RGMII/PHY 线缆报文、中断、多帧背压、
  在途停机、缓冲区回收、独立冷启动时钟/引脚或网络协议栈可用。
- 共享寄存器定义调整后的 MAC 诊断 RAM 镜像 SHA-256
  `40d61f90822cef00013054a2a5f9b0b9279f2ee5b64e47920ee9e02c235e7b2b`
  输出 `GENETMACWRITETEST PASS error=0` 和 `GENETPHYTEST PASS`；
  启动区校验无变化并恢复原 SD 启动。
- PHY 诊断还读取 Clause 22 的本端及对端能力，按铜缆自协商共同
  能力推算速率和双工。强制模式、不支持的选择器或模式、未完成协商、
  读取失败及千兆主从协商错误均返回错误；中途再次检查链路和控制状态，
  但多次 MDIO 读取并非原子快照，结果不能代替持续链路监控或实际流量。
  测试会读取状态寄存器，可能清除其锁存状态；不更改 PHY 配置。
  Rev 1.4 真机 RAM 镜像 SHA-256
  `acca386d62ed1b2a2d9f8d8b450f20a7b8a526ecefaa5c5542678cb8b5fe938d`
  输出 `GENETLINKTEST PASS speed=1000 full=1 error=0`，仅代表当时
  推算为 1000 Mb/s 全双工。MBR/系统分区 CRC32 前后为 `2d26bb8d` /
  `bff4c85f`，软件复位后恢复原 SD 自动启动。该镜像第一次 TFTP
  传输超时，未启动；确认启动区校验不变、恢复 SD 启动后重新传输，
  第二次完成验证。原因未确定。

### QEMU 覆盖范围

[QEMU 树莓派文档](https://www.qemu.org/docs/master/system/arm/raspi.html)列出了多个设备模型，包括 GPIO、串口、SD/MMC、SPI、I2C、PCIe 和 GENET；文档指出 PWM 和树莓派 4B PCIe MSI/MSI-X 中断投递尚未实现。

这份文档针对 QEMU 当前开发版本，并不保证每个已安装版本、板卡模型或连接方式都具有相同行为。本机 `qemu-system-aarch64 --version` 显示版本为 11.1.4，`-machine help` 列出了 `raspi4b`；现有启动日志显示，QEMU 禁用了所提供 DTB 中的部分节点。使用某个模型或中断方式前，应先实际探测并记录。没有可用模型的功能需要进行真机测试。

### GPIO 与 eMMC2 初步验证

- BCM PM 的整机复位寄存器操作已从板级代码移入 `drivers/watchdog/bcm_pm_reset.c`；板级仍先验证运行时 DTB 与地址范围。这是现有重启路径的迁移，不是支持喂狗、超时配置或设备注册的通用看门狗驱动。主机桩验证寄存器顺序、屏障、无效范围和未复位时的停止与报错。
- Pi 4B Rev 1.4 通过 RAM 启动 SHA-256 为 `d7f8de48c80b5dcdd36f15365fd845ec0d6ba7a812f151cabee4caaa62b4351c` 的诊断镜像，GPIO 只读自检通过，随后通过该镜像的 `reboot` 返回 U-Boot 并恢复原 SD 启动；MBR 和系统分区前后 CRC32 分别为 `2d26bb8d` 和 `bff4c85f`。未更新 SD 镜像，不能据此推断断电恢复或看门狗其他功能。
- 真机 DTB 的 `/soc/gpio@7e200000` 为 `brcm,bcm2711-gpio`，经 `ranges` 转换到 CPU 地址 `0xfe200000`。GPIO 寄存器依据 [BCM2711 ARM Peripherals 手册](https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf)第 5 章。板级 GPIO 接口目前只接受 40 针排针中的 BCM 编号 2–27，检查节点状态、兼容字符串、GPIO 单元数和映射范围；不自动更改任何引脚。调用者必须自行确认引脚归属和外部接线，即使引脚当前是输入，也不一定可以安全驱动。已有复用功能不会被该接口覆盖；该接口尚未注册为用户可用的 GPIO 设备，也没有实现中断、上下拉或引脚所有权管理。
- 原板级寄存器操作已提取到 `drivers/gpio/bcm2711_gpio.c`，公共实现支持 BCM 0–57 两组寄存器，但不扩大板级接口的引脚范围；这是已有实现的迁移，不是完整的上游 GPIO 驱动。主机测试覆盖寄存器组边界、映射范围、复用保护及锁配对。提取后的 Pi 4B RAM 诊断镜像 SHA-256 为 `c2e179f3d0201586de09f3e6c991e215476eeb69d22ef9e6cbb7bbcaa85b9d07`，真机输出 `GPIOTEST PASS mode=hardware-readonly error=0`，随后恢复 SD 启动；这不验证实际输出电平或电气连接。
- 使用 `./scripts/build_rpi4b_cli.sh --qemu --gpio-test` 和 `./tests/test_rpi4b_gpio.sh` 验证模拟 GPIO17 的输入、输出高低、复用保护和无效 DTB 拒绝。QEMU GPIO 模型不能代替实际电平或电气连接测试。
- 真机启动 DTB 启用 `/emmc2bus/mmc@7e340000`，兼容串为 `brcm,bcm2711-emmc2`；CPU 地址 `0xfe340000`，GIC ID 158，标志 `0x00000004`。`/soc/mmc@7e300000` 在该 DTB 中被禁用。`emmc2bus` 的 `dma-ranges` 与 CPU 地址转换不同，尚不能用于 DMA。
- `./scripts/build_rpi4b_cli.sh --qemu --storage-test` 和 `./tests/test_rpi4b_emmc2.sh` 验证 eMMC2 的只读寄存器探测、模拟 SD 卡有无和无效资源拒绝；可丢弃的虚拟 SD 镜像在测试前后 SHA-256 一致。QEMU 11.1.4 的 eMMC2 模型可通过 `bus=/generic-sdhci/sd-bus` 单独连接测试镜像；此连接方式依赖当前模型，不能代替真机验证。
- 真机组合诊断镜像通过 `./scripts/build_rpi4b_cli.sh --gpio-test --storage-test` 构建，SHA-256 `d6a96d2bf73b6e2ea12a5a205867a6a2d786f745ced37ac55713d6d8592de284`，CRC32 `57236f4a`；只加载到 RAM，GPIO 只读检查通过，eMMC2 状态为 `0x1fff0000`、能力为 `0x45ee6432`。状态寄存器报告 `present=1`，但 DTB 标注 `broken-cd`，不能据此认定插拔检测可靠。测试没有配置 GPIO 输出或向 SD 卡发送命令，之后已恢复正常网络镜像。
- 上述探测自身不发送 SD 命令。下述独立驱动支持只读扇区访问，写入和 FAT 模式另行显式启用；本轮 FAT 真机写入记录见下文，不代表 GPIO 或其他 SD 模式完成验收。

### 实验性 SD 只读块设备

- 默认构建不启用该驱动。使用 `./scripts/build_rpi4b_cli.sh --sd-readonly` 构建单独的真机镜像，启动后尝试注册只读块设备 `/dev/mmcsd0`，失败会报告阶段和错误，shell 仍可使用；`--qemu --sd-readonly` 是不能用于真机的模拟镜像。设备是块设备，不是 shell 可直接 `cat` 的字符设备；只读模式的根文件系统仍为易失性 TMPFS。
- 驱动针对 3.3 V SD v2 SDSC/SDHC/SDXC 卡提供 512 字节块读取，容量必须可由当前配置的 `blkcnt_t` 表示；不保证兼容所有卡。它使用 1 位、约 400 kHz 的 PIO 轮询和单块读取，按 CSD 检查容量，串行化访问，并拒绝写入、越界和无效资源。它不支持 SD v1、MMC/eMMC、SDIO、UHS、DMA、中断或热插拔；读取失败后设备标记不可用，当前需要重启重新初始化。`broken-cd` 表示不能依赖插拔检测，使用期间不得更换卡。实际时钟、电源和引脚依赖固件配置及控制器能力寄存器，尚无通用时钟/电源驱动。
- BCM2711 控制器使用 32 位寄存器访问，低速时写入之间需留出时钟同步间隔；参考 [Linux BCM2711 iProc SDHCI 驱动](https://github.com/torvalds/linux/blob/master/drivers/mmc/host/sdhci-iproc.c)中针对该兼容串的访问约束和最低时钟限制。此实现不使用 `dma-ranges` 或将 CPU 地址当作 DMA 地址。
- QEMU 测试使用 64 MiB SDSC 和 4 GiB SDHC 可丢弃镜像，比较首、次和末扇区内容，检查连续多扇区读取、越界、无卡超时、禁用节点、只读设备注册和镜像前后完整 SHA-256。QEMU 模型的通过不代表所有实际卡或异常均通过验证。
- 真机使用上述 Rev 1.4、8 GiB 板卡及其启动卡，仅以独立 RAM 诊断镜像执行初始化与读取，不发送写入命令。镜像 SHA-256 `1f2fd692c4f0be0cdefced47e084579e9eaba221919688c757fa0db1e5f024e2`，长度 1458176 字节、CRC32 `d14b758a`；卡报告 62333952 个扇区。SinxOS 读出的首、次和末扇区 CRC32 分别为 `fd5e6b4c`、`b2aa7578`、`b2aa7578`，均与 U-Boot 的只读结果一致。之后已软件复位并确认恢复原自动网络主镜像。此测试未验证写入、断电恢复、拔插、速度或其他型号的卡。
- 单独构建的 `--sd-readonly` 真机镜像也已通过 RAM 启动，SHA-256 `8ffde026cb9a3da0c09e379ba9a34a1b077207577a2b244c3ac34924d46bdc96`、长度 1454080 字节、CRC32 `2768f52e`；启动时成功注册只读块设备，`ls /dev` 可见 `mmcsd0`，测试后已恢复原自动网络主镜像。

### 实验性 FAT 用户分区

- 可使用 [磁盘镜像 CLI](./rpi4b-qemu-cli.md#creating-a-partitioned-disk-image) 生成包含两个 FAT32 分区的新镜像；它不会直接修改实体卡。生成的镜像尚未经过真机启动验证。
- `--sd-fat` 将经过检查的第二个 MBR 主分区 `/dev/mmcsd0p2` 挂载为可写根文件系统；系统启动分区不是根文件系统。卡必须有有效 MBR、第一和第二 FAT32 主分区（类型 `0x0b` 或 `0x0c`），第一分区位于第二分区之前；所有非空主分区范围必须在卡内且两两不重叠。不支持 GPT 和扩展分区。第二分区须是卷标 `SINXOSDATA` 的 FAT32，BPB 的隐藏扇区数必须等于其起始扇区；起始和长度目前均不超过 `INT32_MAX` 扇区。
- FAT 模式下，即使通过整卡设备 `/dev/mmcsd0` 写入，也只允许访问已验证的第二分区。校验或挂载失败时报告错误，不回退到可写 TMPFS。仅 `--sd-write` 而未启用 `--sd-fat` 时，整卡写入**不受此分区限制**，只能用于可丢弃的测试介质，不能用于启动卡。
- QEMU 的双分区镜像测试覆盖文件创建、覆盖、追加、复制、正常重启后读取、越界写入拒绝、错误布局拒绝和只读介质；同时验证 MBR 与整个系统分区不变，并对两个分区运行 `fsck.fat -n`。`writefile [--append] FILE TEXT...` 在写入后调用 `fsync` 并报告错误；`reboot` 不执行全局文件系统同步，正常重启通过不代表突然断电安全。QEMU 的结果也不能证明真实介质故障处理正确。
- 启动卡共 62333952 个 512 字节扇区。原来只有一个几乎占满卡的 FAT32 分区；离线修改前已保存完整扇区镜像，并逐字节比对原卡和备份。当前第一分区起始 2048、长度 98304 扇区（48 MiB，约 50.33 MB），第二分区起始 100352、长度 62232576 扇区（约 29.67 GiB），均为类型 `0x0c`；第二分区的 FAT32 卷标为 `SINXOSDATA`。调整到当前大小前还备份了原系统分区和分区表，重建了小容量 FAT32 启动分区并恢复文件。启动文件与备份归档逐项比较一致，两个文件系统检查通过；主机向用户分区写入测试文件、卸载、重新挂载并读取成功，随后删除测试文件。该写入测试前后 MBR 和整个系统分区内容不变。
- 上述分区操作当时只完成读卡器上的主机验证；本轮已验证重新分区后的原固件/U-Boot 启动及下文列出的 SinxOS 用户区操作。保留修改前的完整备份。准备其他卡时，也必须先离线备份并验证，再缩小 FAT 文件系统及分区；不能只改分区表或格式化现有启动分区。
- 分区前使用仅加载到 RAM 的 `--sd-fat` 真机诊断镜像（SHA-256 `0e5b6e4f36686b9097e4934676869960684bf30be43d86ecc29d716ff2c892ce`，长度 1490944，CRC32 `8ab98d43`），确认当时的单分区卡被拒绝、文件写入失败；U-Boot 对扇区 0、1、2048 和 2080 的测试前后 CRC32 一致，之后已恢复原自动网络主镜像。此结果只验证拒绝路径，不能说明真机写入已经可用。

## 真机优先迭代与 SD 镜像更新

当前迭代以真实 Pi 4B 为主要验证环境：先运行相关主机测试和真机配置
构建，再部署、启动并记录实际结果，不要求每轮先运行 QEMU。现有
QEMU 脚本仍用于一次性镜像和故障注入，不能向其传入实体卡。

本轮 VFS 点路径修改已经通过主机测试和两种真机构建。读卡器上的启动
分区已备份，并更新以下文件；卸载后以只读方式重新挂载、逐字节比较
成功，随后正常卸载两个分区。未重分区、未格式化、未向用户区写入
测试数据；固件、DTB、`config.txt` 和 `uboot.env` 保持原内容。

| SD 启动分区文件 | 配置与用途 | 本轮字节数 |
| --- | --- | --- |
| `sinxos-rpi4b.img` | 真机 `--sd-fat`，只允许向已验证的第二用户分区写入 | 446464 |
| `sinxos-cli.img` | 真机默认 TMPFS 诊断入口；不是持久文件系统 | 405504 |

本轮 FAT 镜像 SHA-256 为
`84a9b16ec0865f66f6b756e5cc8551812d3dbf9a783c12c529c15014d6942935`，
长度 `0x6d000`，CRC32 为 `ffa01231`。每次重新构建必须重新计算，
不能沿用旧值。原启动文件备份保存在项目外，不是用户区的完整备份。
读卡器更新本身不代表真机通过；本轮另行执行的真机结果如下。

这张卡的固件仍加载 `u-boot.bin`，既有自动网络启动及回退环境没有
修改，因此不会自动选中上述 SD 新镜像。将卡插回已断电的 Pi、连接
串口并上电后，中断 U-Boot 倒计时；确认板卡、启动路径、分区和设备树，
再从 SD 加载本地镜像：

```text
mmc dev 0
mmc part
fatload mmc 0:1 0x00080000 sinxos-rpi4b.img
crc32 0x00080000 ${filesize}
printenv fdt_addr fdt_addr_r
fdt move ${fdt_addr} 0x02600000 0x20000
fdt header
booti 0x00080000 - 0x02600000
```

以上是逐条检查的命令，不是失败后仍继续执行的批处理。核对读取长度、
CRC、DTB 地址和复制结果后才能 `booti`；地址约束见下文。诊断时可以
明确改用 `sinxos-cli.img`，并核对它自己的长度和 CRC，不得把 TMPFS
结果当作 FAT 持久性通过。测试期间不执行 `saveenv`，不覆盖既有 TFTP
镜像，不修改 EEPROM、GPIO 输出或共享服务。

首次验收先确认 CLI、设备树与内存、定时器和 SD 根挂载，再在确认
不存在的新测试目录内验证点路径、修改保护及写后读回。正常软件重启
后重新从 SD 加载同一镜像，核对内容及系统分区保护；突然断电另行
授权和设计，不能由正常重启结果推断。

### 本轮真机 VFS 记录

- 板卡：Pi 4 Model B Rev 1.4，8 GiB，原 32 GB SD32G 卡；串口
  115200/8N1。U-Boot 为 `2025.01-rc3-00063-g5d2c997b22ec`；
  原自动网络启动 CLI、软件复位及上述双分区布局已核对。
- 使用上表 446464 字节 FAT 镜像，实际 SD 读取长度和 RAM CRC32
  `ffa01231` 与主机一致，传入复制到 `0x02600000` 的固件 DTB。
  每次均输出 `SD: FAT root mounted read-write` 并进入 CLI。
- [真机回归入口](../tests/test_rpi4b_hardware_vfs.py)完成两轮功能
  回归，分别仅使用新目录 `/SX1215A`、`/SX1215B`。点路径、
  `/dev/..`、无效前缀拒绝、末尾点目录保护、复制覆盖后目录分配、
  大小写同文件拒绝、不同空文件复制及相对路径读取均通过。
- 正常软件重启并从 SD 装载同一镜像后，源及重命名后的副本内容
  精确保持；测试目录已删除。最终一轮另在清理后重启，确认目录
  不存在，并再次检查系统分区。新 FAT CLI 保持运行。
- 完整 MBR CRC32 为 `2d26bb8d`，完整 48 MiB 系统分区 CRC32 为
  `89e03a8d`，各检查阶段均保持一致。该 U-Boot 不支持 `hash`
  命令，首次 SHA-256 尝试在数据写入前明确失败；上述 CRC32
  不属于密码学认证，也不是 SHA-256 校验。
- 真机堆统计总量为 804335616 字节，`uptime` 递增；没有验证
  全部 8 GiB、动态 DTB 保留区分配、SMP、实时性压力或硬件故障。
  U-Boot 交接仍报告两个 FDT 保留区登记失败，SinxOS 也提示动态
  DTB 保留区未分配；这些限制未在本轮修复，不能宣称完整内存支持。
- 本轮未运行真机 fsck、突然断电、GPIO 输出、EEPROM 更新或
  介质故障测试；没有保存 U-Boot 环境或更改用户管理的共享服务。

### ARM64 周期计时器边界真机验证

- ARM64 硬件计时器将过期 tick 数交给平台回调，平台适配器调用内核
  tick 数入口；回调在中断上下文执行，必须处理全部 tick。
  [对象边界测试](../tests/test_arm64_tick_boundary.sh)验证通用计时器
  对象不再直接引用调度器，旧版对象作为反例被拒绝。
- 使用前述同一 Pi 4B 和启动卡，诊断配置 `--sd-fat --timer-test`
  构建镜像长 475136 字节，SHA-256
  `15c98bcb6e6a4e2c0bef9c4addf6425557fb536137a8084cfa0c3cedf09b21c7`，
  RAM CRC32 `7a531491`。经临时 TFTP 文件加载到 RAM，确认长度、
  CRC 和 DTB 后启动；未将诊断镜像写入 SD。
- 真机 `TIMERTEST` 约 300487 微秒，`CATCHUPTEST` 补偿 25 tick、
  睡眠任务在 25 tick 唤醒；定时器、watchdog 顺序、调度队列、FIFO、
  任务创建退出自测均 PASS，生命周期前后堆占用均为 16288 字节。
  仅说明诊断覆盖的单核周期模式，不证明 ISR 上界或其他配置。
- 随后从 RAM 启动普通 `--sd-fat` 镜像，长 446464 字节，SHA-256
  `cc1ef63396c3552915ba86d87c8fde1874479256c3a7089d58d0a1780fb821a8`，
  RAM CRC32 `a800fb06`；CLI、`uptime`、FAT 挂载及点路径、复制覆盖、
  删除保护通过。临时用户区目录清理后重启，确认不再存在；完整
  MBR CRC32 `2d26bb8d` 和系统分区 CRC32 `89e03a8d` 保持不变。
- 测试使用临时 TFTP 文件，结束后均已移除；未改 U-Boot 持久环境、
  原服务文件或 SD 启动分区。当前新普通镜像仅在 RAM 运行，
  **SD 上仍是上节的旧镜像**，正常重启也仍走原自动网络启动。
  本轮未运行 QEMU、真实介质故障、fsck 或断电测试；已知 FDT
  保留区告警仍存在。

### 周期 tick 无事件区间优化真机记录

- 后续内核 tick 数入口仅在单核、无逐 tick 调度策略/钩子、无墙钟
  更新和 CPU 采样等条件下跳过没有到期事件的区间。普通单 tick
  直接走原逻辑，到期 tick 的回调时刻及顺序保持，其他配置回退。
  主机测试覆盖 32/64 位回绕、回调重注册、到期边界、长区间及回退。
- 最终真机诊断镜像 475136 字节，SHA-256
  `57d59bf2932683d1df8084241e1eeb52beab4e5a77d4bb2d126c65fcc4ea98ab`，
  RAM CRC32 `cf97add0`。TIMERTEST 为 300444 微秒，CATCHUPTEST
  补偿/唤醒均为 25 tick；队列、FIFO、任务生命周期诊断通过，
  生命周期前后堆占用均为 16288 字节。
- 最终普通 FAT 镜像 446464 字节，SHA-256
  `0369fd95030de69ce3652a879844a7293a5e49802cc51427d873643eec3f269e`，
  RAM CRC32 `447662d0`。在新目录 `/SXBATCH` 验证点路径、
  无效前缀和删除保护、复制覆盖；正常重启后源和副本内容精确
  保持。目录清理后再次重启，确认不存在。完整 MBR/系统分区
  CRC32 仍为 `2d26bb8d` / `89e03a8d`。
- 临时 TFTP 文件均已移除，普通新镜像在 RAM 中运行；未改 SD
  启动文件、持久 U-Boot 环境和共享服务。未运行 QEMU；未测
  ISR 最坏时长、长期压力、突然断电或真机 fsck，已知内存告警
  仍存在。减少空 tick 工作量不代表已量化实时性或功耗改善。

### 周期 tick 对照构建真机记录

- 同一 Pi 4B 上，`--sd-fat --timer-test --evidence` 与另加
  `--legacy-ticks` 的镜像均经 TFTP 加载到 RAM 并核对长度和 CRC32。
  两者均为 475136 字节；batched SHA-256
  `053361bdc3205c9068921ad53f5b67b878d7a49776eb2e95222e7c52abfbbf7f`、
  CRC32 `916bd082`，legacy SHA-256
  `4f1418291d4d859bb312896bfd04abe93a4cd09eff8273bbe4ed55a100d1b2c3`、
  CRC32 `23f1d28c`。
- 两者的定时器、25 tick 补偿/唤醒、队列、FIFO、任务生命周期均
  PASS；生命周期前后均为 16288 字节。普通 batched FAT 镜像
  SHA-256 `2788045dc988432a0bf585913eb1f654bfd24a37f98c9c867a302c4ea7f4a7db`、
  长 446464 字节、CRC32 `426b8ae5`，通过 VFS、正常重启持久性和
  测试目录清理；MBR/完整系统分区 CRC32 保持 `2d26bb8d` /
  `89e03a8d`。普通镜像留在 RAM 中运行，SD 启动文件未更新。
- U-Boot 重启后多次出现 PHY 协商或 ARP 超时，重试后传输成功；
  临时文件已清理，未保存 U-Boot 环境。既有 FDT 保留区告警仍在；
  未测真机 fsck、突然断电、实时性上界或全面内存支持。

### IRQ 保存与嵌套恢复基线

- 在同一 Pi 4B 上使用 `--sd-fat --timer-test --evidence` 和另加
  `--legacy-ticks` 的 RAM 诊断镜像，分别验证 `IRQSTATETEST PASS
  error=0`：两层保存、内层恢复期间屏蔽状态和 tick 保持，外层
  恢复后原 DAIF 和 tick 进度恢复。TIMERTEST、25 tick 补偿/唤醒、
  队列、FIFO、任务生命周期均通过。诊断不验证 FIQ 投递、异常
  嵌套、SMP 或中断延迟上界。
- batched 镜像长 475136 字节，SHA-256
  `032805223d270af08e1f893138ae5352f4a3c6a080e5f5644eb74a0b48234405`，
  RAM CRC32 `fc037325`；legacy 镜像同长，SHA-256
  `041e434b53f5c0ccec079b6f2168d204f2c81f3ef651b402551d0b0cac3751a5`，
  CRC32 `e7db25b3`。
- 之后使用上节普通 FAT 镜像完成 VFS、重启持久性和临时目录清理；
  MBR / 完整系统分区 CRC32 保持 `2d26bb8d` / `89e03a8d`。首次
  U-Boot PHY 协商失败，有限重试后成功；临时 TFTP 文件已清理，
  未保存环境或更新 SD 启动文件。普通镜像留在 RAM，既有 FDT
  保留区告警仍在。

### 实验性本地 IRQ 状态路径

- 使用 `--sd-fat --timer-test --evidence` 和额外启用 `--sinxos-irq`
  的镜像分别从 RAM 启动；新旧路径均通过 IRQSTATETEST、TIMERTEST、
  25 tick 补偿/唤醒、队列、FIFO 和任务生命周期诊断。调试构建的
  调度对象与 ELF 检查确认新路径实际调用新原语且桥接无额外调用层。
  扩展诊断还检查屏蔽和已启用状态下显式启用的返回值与 DAIF 恢复。
- 新路径诊断镜像长 475136 字节，SHA-256
  `53243f5999f7cb9bb39990b1e26eca13ae20e4e42ffdb7815256a210c1d0bc7f`，
  CRC32 `50a1a86d`；对照诊断镜像同长，SHA-256
  `0b87eb1cb2df2840fd80ddb4ac4b71b4ab52c864c5f00dd9286377bbae983d1d`，
  CRC32 `83f065e4`。新路径普通 FAT 镜像长 446464 字节，SHA-256
  `46d91d6335804f3f4d7d1a24a1fd60cb421cee25316631897a798229b9f308c3`，
  CRC32 `b495cd74`。
- 普通镜像通过 VFS、重启持久性与临时目录清理，MBR/完整系统分区
  CRC32 分别保持 `2d26bb8d` / `89e03a8d`，目前留在 RAM 运行。
  PHY/ARP 首次重试后传输成功；TFTP 临时文件已清理，SD 启动文件和
  U-Boot 环境未修改。既有 FDT 保留区告警仍存在；FIQ 投递、异常
  嵌套、FIQ 解码配置、SMP、时延上界、断电安全及真机 fsck 未验证。
- 补充 QEMU 复核：新路径的定时器诊断、G0 shell/目录树/控制台/重启、
  文件命令、DTB 和虚拟 SD FAT 持久性及 fsck 均通过；虚拟磁盘结果
  不能代替真机 fsck 或断电测试。

### GIC 软件中断分发基线

- 更新后的新旧路径 RAM 诊断均输出 `IRQDISPATCHTEST PASS error=0`：
  SGI 7 注册、屏蔽期间暂不投递、恢复后带正确参数和中断上下文的
  处理器执行、注销及两种越界注册拒绝；同时原有 IRQ 状态、定时器
  和调度诊断均通过。QEMU 新路径及输出失败保护也通过。
- 新路径诊断镜像长 479232 字节，SHA-256
  `b1e2d6f18f566a7fa1bffb40488b2ed62cf105b9427583c4d1d2513e0885265b`，
  CRC32 `e3704c70`；旧路径镜像长 475136 字节，SHA-256
  `d76f0571334697db0c08d3752a04f19da1785824eedefcea23fa38172e492df7`，
  CRC32 `ead31490`。普通 FAT 镜像重新完成 VFS、重启持久性和清理；
  MBR / 完整系统分区 CRC32 不变。临时 TFTP 文件已清理，普通镜像
  留在 RAM，未更新 SD 启动文件。
- 这验证了现有注册与分发路径的一个软件中断场景，并非新分发器；
  不验证注销后投递、外设中断、FIQ、异常嵌套或 SMP。原有 DTB
  保留区告警仍在。

### 实验性 IRQ 分发器

- `--sinxos-irq --sinxos-dispatch --sd-fat --timer-test --evidence`
  的调试镜像在 Pi 4B 通过 IRQ 状态、SGI、定时器补偿、队列、
  FIFO 和任务生命周期诊断。map 显示 ARM64 异常入口实际引用
  `sinxos_irq_dispatch.c.obj`；分发器仍读取继承向量表。
- 诊断镜像长 479232 字节，SHA-256
  `9ef388157df5150f15dc9cc631688b5d6c8f73b43b428e73cfd87744afdb5421`，
  CRC32 `8684d82d`。普通 FAT 镜像长 446464 字节，SHA-256
  `6e5c527277b75e0069897d70e26cc651a1a8e1b22c7218aa62ab68cc7dd0f64d`，
  CRC32 `e7bb829d`；VFS、重启持久性和临时目录清理通过，MBR/完整
  系统分区 CRC32 不变。QEMU G0 和新分发器诊断也通过。
- 未覆盖真实外设中断、FIQ、异常嵌套或 SMP；IRQ 链和监控等不受
  支持的配置被构建拒绝。SD 启动文件未在上述 RAM 测试中修改。

随后新 IRQ 核心接管了初始化、注册、注销和独立向量表；兼容锁、
GIC、异常入口和意外中断处理仍被复用。新旧路径在 Pi 4B 上均再次
通过 SGI、定时器和调度诊断，新路径普通镜像通过 FAT VFS、重启
持久性与清理；本轮之前和之后的 MBR/系统分区 CRC32 为 `2d26bb8d`
/ `a5146da0`。诊断镜像长 479232，SHA-256
`571e4e2572e4f1d2e4abcb399f970dca1afd6904c5f8a907e9500b156f6b76ad`，
CRC32 `8c2f771a`；普通镜像长 446464，SHA-256
`ac946bf632e19efae7d89aea10539dee11bee6a1439bb82fa289e7efc6b93ab8`，
CRC32 `480a5503`。以上是 RAM 测试结果，不代表上述限制已解除。

### GICv2 特殊中断 ID

- IRQ/FIQ 解码对确认寄存器的特殊 ID 1020–1023 不执行分发或
  EOI/停用；主机寄存器桩分别检查合并和分离 EOI 模式，普通 SGI
  仍按原顺序回写完整确认值。此修改仍使用继承的 GIC 驱动。
- Pi 4B 从 RAM 启动的普通镜像 SHA-256
  `4e10685cd8bce5b6d93fdb4ccb16c8702e462b2c03fb2593d5baf2cc32c35b29`，
  诊断镜像 SHA-256
  `358c83e51a18d43031a44fa60e7cf3a25073c04f4cebb238b3f94ef10c6a54b1`；
  两次 SGI、定时器和调度诊断及 FAT 路径和正常重启持久性通过。
  测试前后 MBR/系统分区 CRC32 为 `2d26bb8d` / `bbd0b9e6`。
  未在物理设备注入特殊 ID，也未测试 FIQ 投递。
- 上述普通镜像已写入 SD 启动分区的 `sinxos-rpi4b.img`，写后
  回读校验并两次手动从 SD 启动成功。旧镜像已在主机和卡内
  `SXBAK006.IMG` 备份；写入镜像时未修改 U-Boot 环境，后续另行
  完成了下述 SD 优先启动配置。
- 后续 GICv2 分发器修复拒绝越界优先级，并避免高位寄存器掩码的
  有符号移位；实际实现的主机桩及 UBSan 测试通过。真机普通镜像
  SHA-256 `fec21498457edd058a252a20bd8c539b26550ba2f131dc1ebbbffa60da38ed04`，
  诊断镜像 SHA-256
  `86e3deddc4431c3dd76c66db130a60f570fde1f504c3554ecd2c1d7bdaf78021`；
  两次正常 IRQ/计时器/调度诊断及 FAT 路径和重启持久性通过。
  测试前后 MBR/系统分区 CRC32 为 `2d26bb8d` / `cd4e8e25`。
  普通镜像已写入 SD 并回读、更新启动校验，两次软件复位从 SD
  启动。非法优先级及各边界未在真机上注入。
- GICv2 配置寄存器读改写已使用 IRQ 保存锁，非法 SPI 亲和性目标掩码
  拒绝写入。主机桩及双线程压力测试通过；Pi 4B 单核普通镜像
  SHA-256 `21a1c9cfa58388a0bfee4b6306e1c95dcb757b319216d089c1f3debf18c922e9`，
  诊断镜像 SHA-256
  `435feac548190cc32892699c0bc939a4f2114a5d7583ed1a9436069263eca8ef`
  经 RAM 启动，两次 IRQ/定时器/调度诊断及 FAT 重启持久性通过；
  测试前后 MBR/系统分区 CRC32 为 `2d26bb8d` / `7e7f8e7f`。
  普通镜像已写入 SD 并回读，两次软件复位自动从 SD 启动。
  未在真机验证 SMP、TrustZone 或非法 CPU 掩码。
- SGI ID 和 SMP 目标掩码检查的主机桩覆盖单核/SMP 与安全/非安全
  四种构建。Pi 4B 单核普通镜像 SHA-256
  `a0af4d43aeca8a515e1864c7e9a30c68ad4519ecb89a7bb0e4351eeae3e906df`，
  诊断镜像 SHA-256
  `a4487746cff3a57b28063e8b13c7610573ef1e5915df769ec82d30d7c10935f6`
  经 RAM 启动；两次 IRQ/定时器/调度诊断及 FAT 重启持久性通过。
  测试前后 MBR/系统分区 CRC32 为 `2d26bb8d` / `f7b83f6b`。
  普通镜像已写入 SD、回读，并两次通过自动软件重启；未在真机
  验证 SMP、TrustZone 或非法 SGI 输入。
- 组合配置接口在操作寄存器前拒绝无效 IRQ 和优先级，主机桩覆盖
  四种构建。Pi 4B 单核普通镜像 SHA-256
  `88cb5b38b52f5e0704b6705647349def770965a86572bf6723aa57a079557e08`，
  诊断镜像 SHA-256
  `addc5547c43bfaa6fb9e7c0310354f501708bb7e1e500930f2c305119ab0238e`
  经 RAM 启动，两次 IRQ/定时器/调度诊断及 FAT 重启持久性通过；
  测试前后 MBR/系统分区 CRC32 为 `2d26bb8d` / `fc3ebca0`。
  普通镜像已写入 SD 并回读，两次软件复位自动从 SD 启动。
  未在真机注入非法输入或验证 SMP、TrustZone。

### SD 优先自动启动

- 当前测试卡的 U-Boot 先校验并启动 `sinxos-rpi4b.img`，失败后保留
  原网络主镜像、网络恢复镜像和原启动命令的回退顺序。当前 SD 镜像长度
  `0x6d000`、CRC32 `6fcefaa1`；CRC 只用于发现意外变化，不提供认证。
- 修改前将原 16384 字节 `uboot.env` 经串口备份至主机，并在卡内
  备份为 `SXENV007.BIN`；两份回读校验，原文件 SHA-256 为
  `12c6e170f57100d3ac793e08dbf9c83addedbfdb783f97ff56d98e6cc83c27bb`。
  保存前测试临时配置，保存后两次软件复位自动从 SD 启动。临时将
  预期 CRC 置错后实际回退到网络镜像；再次复位恢复自动从 SD 启动。
  尚未进行断电重上电验证，也未验证所有回退故障模式。
- 更新 SD 镜像后必须同时更新 U-Boot 的 `sx_sd_size` 和 `sx_sd_crc`：
  先保留旧镜像和环境备份、校验写后回读值，在串口临时设置这两个
  变量并运行 `run sx_sd_check`；成功后才可 `saveenv`，再检查自动
  启动。否则校验失败会回退到旧网络镜像，而非启动新 SD 镜像。
  `fatload` 后才检查长度，故不能防止不可信 SD 文件过大覆盖内存。
- 此卡可通过串口中断 U-Boot 后，从 `SXENV007.BIN` 恢复修改前
  环境：先 `mmc dev 0`、`fatload mmc 0:1 0x80000 SXENV007.BIN`，
  确认读入 16384 字节并用 `crc32 0x80000 0x4000` 确认
  `7308a971`；然后执行 `fatwrite mmc 0:1 0x80000 uboot.env 0x4000`，
  回读 `uboot.env` 并再次检查长度和 CRC，最后复位。此操作会覆盖
  之后保存的全部环境修改，应先备份当前环境；其他卡不得照搬。
- 后续设备映射防护镜像部署前，另将 SD 优先环境备份为卡内
  `SXENV008.BIN`（CRC32 `cb1b1e00`）及主机副本；它对应上一版
  SD 镜像 `SXBAK007.IMG`。这两个备份只应成对恢复。
- GICv2 分发器修复部署前的环境备份为 `SXENV009.BIN`（CRC32
  `7f7b6afa`），配套镜像为 `SXBAK008.IMG`；二者及主机副本均
  已校验，恢复时须配对。
- GICv2 配置锁部署前的环境备份为 `SXENV010.BIN`（CRC32
  `6aaff2c5`），配套镜像为 `SXBAK009.IMG`；二者及主机副本均
  已校验，恢复时须配对。
- SGI 边界修复部署前的环境备份为 `SXENV011.BIN`（CRC32
  `551f3330`），配套镜像为 `SXBAK010.IMG`；二者及主机副本均
  已校验，恢复时须配对。
- 组合配置修复部署前的环境备份为 `SXENV012.BIN`（CRC32
  `a8013a70`），配套镜像为 `SXBAK011.IMG`（CRC32 `7187abcc`）；
  二者及主机副本均已校验，恢复时须配对。

### 经网络更新 SD 启动镜像

- 随后的 SD 更新通过 U-Boot TFTP 接收上述普通 FAT 镜像并写入
  第一分区的 `sinxos-rpi4b.img`。写入前把原镜像经串口备份到
  主机并核对长度、CRC32 和 SHA-256，另外在同一启动分区保留
  `SXBAK001.IMG`，并回读校验。原镜像 SHA-256 为
  `84a9b16ec0865f66f6b756e5cc8551812d3dbf9a783c12c529c15014d6942935`。
- 写入后从卡回读长度 446464 和 CRC32 `e7bb829d`，两次从 SD 加载
  并启动均到达可交互 FAT shell；MBR CRC32 保持 `2d26bb8d`。
  临时 TFTP 文件已清理；未验证突然断电安全或真机 fsck。
- **该次更新后自动启动仍使用原 U-Boot 网络启动环境，并不自动选用
  更新后的 SD 文件。** 当时未执行 `saveenv`，也未覆盖原有网络启动镜像；需要
  从 SD 启动时按上面的 `fatload` / CRC32 / FDT / `booti` 步骤，
  使用当前镜像的长度和 CRC32。如需改变自动启动策略，应单独备份
  并验证启动环境。
- 后续将新 IRQ 表和注册核心的普通镜像同样通过 TFTP 写入 SD；
  原上一版镜像先经串口备份至主机，并另存卡内 `SXBAK002.IMG`。
  该版 SD 镜像长 446464 字节，SHA-256
  `ac946bf632e19efae7d89aea10539dee11bee6a1439bb82fa289e7efc6b93ab8`，
  CRC32 `480a5503`。回读校验和两次从卡启动均通过，MBR CRC32
  不变；自动网络启动配置不变。
- 此后更新了内核镜像保留区检查的普通镜像。上一版先经串口完整
  备份到主机并核对 SHA-256，另存卡内 `SXBAK003.IMG` 并回读；
  更新后的 `sinxos-rpi4b.img` 长 446464 字节，SHA-256
  `1cff4ce10bbea6583cab2cb49a6f504b5e8feb1501654acf45363cde3076bb92`，
  CRC32 `2745853e`。卡上目标文件回读校验、两次 SD 启动和 MBR
  CRC32 不变均通过；临时 TFTP 文件已清理，未保存 U-Boot 环境。
- 随后更新 RAM `no-map` 防护镜像：上一版已经串口备份至主机并核对
  SHA-256，卡内备份为 `SXBAK004.IMG` 并已回读。当前 SD 文件长
  446464 字节，SHA-256
  `4da132bd9bfaadac3205fa89d80cfd231766d0f217026be7cf809e3bdf0eb9ec`，
  CRC32 `b9b6d03e`；回读、两次 SD 启动和 MBR 校验通过。
- 更新 DTC 下载摘要配置后，普通镜像 SHA-256 为
  `7c7e0e2fdc4255b341c43dde64a7699ca00d276ac2d6c46c69bee5c578204c42`，
  CRC32 `9e0b63ad`，长度 446464；诊断镜像 SHA-256 为
  `700f7fef3cd57f4597b019c79c7ffec3adcec6c57964953e190cc6c3dfa48f3c`。
  RAM 真机诊断、FAT 测试及重启持久性通过，测试前后 MBR 和系统分区
  CRC32 为 `2d26bb8d` 和 `6f0adbeb`。此构建使用已有本地 libfdt
  源码，并未验证本地源码来源。
- 更新 SD 前，上一版已串口备份至主机并核对 SHA-256，卡内备份
  `SXBAK005.IMG` 已回读。当前 SD 文件为上述普通镜像；回读、
  两次 SD 启动和 MBR 校验通过，当前运行从 SD 加载的该镜像。
  临时 TFTP 文件已清理，未保存 U-Boot 环境，自动启动仍使用原网络镜像。

## 安全建立真机基线

1. 准备专用测试 microSD 卡，保持原启动介质及已知可用的备份不变。未经确认具体设备并取得所有者授权，不要格式化、烧录、覆盖或以可写方式挂载主机块设备。不要使用构建脚本的 `--clean` 选项：现有构建目录包含提供的 DTB 和启动文件。
2. 记录板卡修订版本及内存容量、电源、启动固件版本与文件、启动配置、内核版本和交叉编译器版本。修改测试卡前，先备份卡上现有内容。构建生成 `_build/raspi4b-cli/sinxos-rpi4b.img`，不要假设其他目录中的副本是最新版本。当前检查过的工作区中，`sinxos-sd` 内的副本与构建输出的哈希不同；部署前应比较哈希。
3. 在专用卡上使用兼容树莓派 4 的启动固件和 FAT32 启动分区。启动配置必须选择预期镜像，并启用 64 位模式、GIC 和 UART。检查固件的实际配置和覆盖层：修改 `disable-bt` 或 `stdout-path` 可能改变路由到引脚的 UART。保留之前的配置副本和恢复卡；QEMU 中可用的固件和覆盖层设置不能证明真机行为正确。
4. 断电后连接 **3.3 V 逻辑电平**的 USB-UART 转接器：树莓派引脚 8 GPIO14/TXD 接转接器 RX，引脚 10 GPIO15/RXD 接转接器 TX，地线接地线。不要连接转接器的 5 V 引脚。串口使用 115200 波特率、8 位数据位、无校验、1 位停止位、无流控。给板卡上电前先连接串口终端。
5. 优先从专用卡或可恢复的 RAM 路径启动真机；[CLI 指南](./rpi4b-qemu-cli.md)中的 QEMU 检查可选，不作为每轮真机前置条件。保存包含错误信息的完整启动日志。检查 PL011 的 DTB 地址或明确的回退提示、shell 提示符、`echo` 双向交互、递增的 `uptime`、`dtinfo --summary`，以及 `ls /dev` 中的 `console`。保存 `dtinfo` 输出，并将其中的型号、所选控制台、内存及相关节点与输入 DTB 比较；固件在传递设备树前可能对其修改，仅凭摘要无法确定两者逐字节一致。测试一次受控重启。
6. 如果没有输出或结果不符，应断电、保留日志和测试卡、恢复已知可用的启动介质，并在进一步修改前排查固件、引脚复用、UART 选择、DTB 和地址映射。如果 DTB 或串口路由不符合预期，不能仅凭出现提示符就宣称成功。

### 已记录的真机测试

- 板卡：Raspberry Pi 4 Model B Rev 1.4，板卡修订号 `0xd03114`，按[官方修订号表](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#raspberry-pi-revision-codes)是 8 GiB 型号。固件启动日志显示 `MEM GPU: 76 ARM: 948 TOTAL: 1024`；这里的 1024 MiB 不是整板 RAM 容量。
- 启动链：SD 卡上的 `start4x.elf`、`fixup4x.dat`、`bcm2711-rpi-4-b.dtb` 和 `disable-bt` 覆盖层，经 U-Boot `2025.01-rc3-00063-g5d2c997b22ec` 通过有线 TFTP 载入。此次固件版本和最终 DTB 的哈希未记录；后续资产标识见下文。
- 镜像：`raspi4b-cli` 配置，SHA-256 `5e2e932d9672d173c1e3429875a7b6e0f3c15df9d568d91c87b2aff772e39a9a`；具体源码提交和编译器版本未记录。
- 外设：以太网连接主机，CP2102N USB-UART 转接器，115200 8N1；电源型号未记录。
- 结果：TFTP 传输 1441792 字节，内存中 CRC32 为 `c5776241`，与主机镜像一致。独立 DTB 副本交接后，控制台报告 PL011 地址 `0xfe201000`、DTB 已注册并进入 shell；`help`、`version`、`uptime`、`dtinfo --summary` 和 `ls /dev` 有响应，后者列出 `console`。
- 限制：U-Boot 输出了两条 FDT 内存区域保留失败消息，但本次仍启动成功，原因尚未确认。DTB 的内存描述不等同于内核已经安全管理的内存；此次没有验证内存压力、完整计时精度、SinxOS 网络或受控重启。U-Boot 中网络可用不代表 SinxOS 的网卡驱动可用。

### 内存信息排查

固件的 `ARM: 948` 与 DTB 第一个内存区间 `0x00000000..0x3b3fffff` 一致。DTB 另外描述了 `0x40000000..0xfbffffff`、`0x100000000..0x17fffffff` 和 `0x180000000..0x1ffffffff`；四段合计 8052 MiB，与修订号对应的 8 GiB 板卡相符，不是 1 GiB 板卡虚报为 8 GiB。启动日志中的 76 MiB 和低地址的 64 MiB 外设窗口分别解释了与 8192 MiB 之间的差额。这些信息不能替代物理内存检测，也不能直接用于分配。

上述旧镜像只静态映射低 768 MiB，堆从镜像末尾的 `0x001e0000` 延伸到 `0x30000000`；当时 `meminfo` 报告堆大小 803340288 字节。该记录不是新镜像的真机验证结果。

新实现仍只使用静态映射的低 768 MiB：内核镜像起点至堆起点必须位于同一 DTB 有效 RAM 区间，堆末端不能超过该 RAM 区间或静态映射的上限，也不能越过 FDT 保留映射或 `/reserved-memory` 中的固定保留区。固定保留区覆盖内核镜像、初始栈或堆起点，设备树无效、缺少可用内存信息或堆小于 64 KiB 时，真机镜像拒绝启动。内核启动时会复制 DTB，因此 U-Boot 的 DTB 临时副本不需要一直留在堆外。此检查发生在内核已装载并开始执行之后，不能撤销启动加载器之前对保留内存的写入；加载器仍须自行保证镜像装载地址安全。

此实现**不分配动态保留区**；例如真机 DTB 中 `linux,cma` 只有动态分配约束而没有固定 `reg`，启动时会警告，不能将其视为已支持 CMA 或完整保留内存管理。Pi 4B flat 路径在启用 MMU 前检查 DTB：启用的固定 `no-map` 区若与固定 RAM 或设备映射相交，或存在未定位的动态 `no-map` 请求，则打印错误并停止启动。此保守策略不是页表拆分；也不能保护检查之前加载器和启动代码的内存访问。当前不扩展到高地址内存。

QEMU 使用独立构建的模拟器专用镜像：因 QEMU 不通过 `x0` 传递 DTB，且部分测试 DTB 的内存范围是占位值，该镜像允许固定地址取 DTB 及未验证 RAM 的回退，并输出警告。**不得将该镜像用于真机**；默认构建的真机镜像不启用此回退。

#### DTB 堆边界真机验证

- 板卡及启动链同上；固件版本和最终 DTB 哈希仍未记录。使用真机配置镜像，SHA-256 为 `a189449f1dc5dd1d1d321aae43807815511b6fe5c5726a6e04a66f0a3dbed83c`，编译器为 xPack AArch64 GCC `15.2.1 20251203`。本次测试的源码包含未提交修改。
- 通过 TFTP 加载 1445888 字节到 `0x80000`，U-Boot CRC32 `bafaf2ed` 与主机一致；复制固件 DTB 到 `0x02600000` 后使用 `booti` 启动，未写入 SD 卡。
- 内核报告动态 DTB 保留区未分配，并进入 shell。`meminfo` 报告堆大小 803336192 字节，等于本镜像的堆起点 `0x001e1000` 到静态映射上界 `0x30000000` 的距离。`dtinfo --summary` 显示低地址 RAM 覆盖此范围；`dtinfo /reserved-memory` 显示 `linux,cma` 为动态请求、固定 `nvram@0` 位于堆外。
- `uptime` 从 22139 ms 增至 24145 ms，`echo` 与 `ls /dev` 正常。固定保留区截断和错误布局拒绝启动已在 QEMU 测试，但未在真机制造此类布局；尚未进行内存压力测试。
- U-Boot 再次报告两条 FDT 内存区域保留失败消息，原因尚未确认。启动成功不能消除此风险；当时尚未检查内核自身与保留区的冲突，动态保留区分配及高地址内存支持仍待完成。

#### 内核镜像保留区检查

- 宿主夹具验证 FDT 保留映射及 `/reserved-memory` 固定区覆盖内核时被拒绝，边界紧邻时被接受；有效 RAM 必须覆盖镜像起点至堆起点。检查只针对静态保留，模拟器专用未验证 RAM 回退不适用于真机。
- Rev 1.4、8 GiB 真机固件 DTB 的保留映射为 `0x0..0xfff`，启用的固定 `nvram@0` 为 `0x3f13a260` 起 `0xe2` 字节，均不覆盖本次内核镜像；`linux,cma` 仍为未分配的动态请求。
- RAM 启动的普通镜像 SHA-256 `1cff4ce10bbea6583cab2cb49a6f504b5e8feb1501654acf45363cde3076bb92`，诊断镜像 SHA-256 `64432c19461bbaee45bb23a4bff609170f2f63487ea7771df58a1ac418453d6a`。诊断镜像两次通过 IRQ、定时器及调度测试，普通镜像通过 FAT 路径和正常重启持久性测试；测试前后 MBR 和系统分区 CRC32 均为 `2d26bb8d` 和 `43c329fe`。未在真机伪造重叠保留区或验证 `no-map` 和动态分配。

#### 启用 MMU 前的 RAM `no-map` 防护

- 宿主夹具覆盖固定区相交、边界紧邻、禁用节点、无效属性和动态 `no-map`；隔离 QEMU 故障注入验证冲突时在 MMU 设置前停机且不进入 shell。尚未在真机上伪造冲突。
- 真机 DTB 的启用 `no-map` 区 `0x3f13a260..0x3f13a341` 在固定 RAM 映射 `0x0..0x2fffffff` 之外；普通镜像 SHA-256 `4da132bd9bfaadac3205fa89d80cfd231766d0f217026be7cf809e3bdf0eb9ec`、诊断镜像 SHA-256 `609d73527a3a4783bac2dec4b101cb836f5962cefa4562b6330250a710ccb75a` 均经 RAM 启动。两次诊断及 FAT 路径、正常重启持久性通过；测试前后 MBR 和启动分区 CRC32 分别为 `2d26bb8d` 和 `3ff837a0`。

#### 固定设备映射 `no-map` 防护

- 宿主夹具覆盖设备映射起止边界及相邻区域；隔离 QEMU 故障注入
  证明冲突在 MMU 设置前停机。真实 DTB 没有注入此冲突。
- 普通镜像 SHA-256
  `01c48dbcd5cbbd7a1e0c83623c38f62d61280046f61bede32e1651c528c21fe0`，
  诊断镜像 SHA-256
  `d094d364b5433c08f2580b048ae318e791973d8b51007225a76a617d4f8032cf`
  均从 RAM 在 Pi 4B 启动；诊断两次及 FAT 操作和重启持久性通过，
  测试前后 MBR/启动分区 CRC32 为 `2d26bb8d` / `5c2e13ee`。
  普通镜像已写入 SD，回读并更新自动启动校验值后，两次软件复位
  均从 SD 启动；未测试断电。

#### 启动资产与重复复位记录

- 在同一块板上通过 U-Boot 读取 SD 卡启动文件，计算 CRC32：`start4x.elf` 为 `5cb4262d`，`fixup4x.dat` 为 `8bf557aa`，`bcm2711-rpi-4-b.dtb` 为 `6fea1247`，`disable-bt.dtbo` 为 `0cf82752`，`u-boot.bin` 为 `95c867ac`。这些值与工作区提供的对应副本一致；CRC32 不提供加密级身份验证。
- 固件实际交给 U-Boot 的 DTB 长度为 57355 字节，串口导出后 CRC32 `8b21b124` 与板上计算一致，SHA-256 为 `2b7b85b0fb98368a10381885f9d31c3be28aef8424e7a8d37a079871b3890c0d`。该值指本次启动的内存副本，不等同于 SD 卡原始 DTB。
- 既有 TFTP 镜像 CRC32 `cb4ca903` 连续三次执行 `reboot`，每次均重新载入保存的 U-Boot 环境、校验镜像、进入 shell 并完成 `echo`。这只验证短时间重复复位，不等于长期稳定性测试。
- 新增 TFTP 镜像 `sinxos-rpi4b-8634c5919e79.img`，SHA-256 `8634c5919e7925630915e37b203c7f256931d9e3171834e719c5efa25b2ed49d`，长度 1449984 字节，CRC32 `26226c66`；原 `sinxos-rpi4b.img` 保留不变。
- U-Boot 已保存新镜像自动启动及旧 TFTP 镜像回退配置。故意令主镜像文件不存在时，已验证加载旧镜像并进入 shell；随后连续三次通过 `reboot` 加载保存的环境、新镜像并校验长度及 CRC，均进入 shell 且 `echo` 正常。新镜像的 `dtinfo --summary` 显示定时器 GIC ID 27、标志 `0x00000f08`，`uptime` 递增。倒计时中断后也已恢复自动启动。这是短时间验证，不代表长期稳定。

后续真机测试按以下模板记录：

```text
板卡型号 / 修订版本 / 内存容量：
固件 / 启动配置 / DTB 标识：
内核版本 / 配置 / 镜像哈希：
电源和串口转接器：
QEMU 版本及测试结果：
真机启动日志和 shell 命令：
观察到的结果 / 失败信息：
已知限制 / 下一步：
```

## U-Boot 网络加载

以下手动流程对应上述已验证的测试环境，镜像只加载到内存，不覆盖 SD 卡。先保留可恢复的 SD 卡启动配置；不要在未备份和确认恢复方法的情况下使用 `saveenv` 覆盖已有环境。

新版 shell 提供 `reboot` 命令，通过 DTB 中的 BCM2711 电源管理/看门狗节点请求复位；复位后由现有启动链再次进入 U-Boot。该命令不会同步文件系统，未保存数据会丢失；当前使用 TMPFS，不应将它视为持久化存储安全重启方案。若 DTB 缺少该节点、节点禁用或地址不匹配，命令会报告错误而不会写入看门狗寄存器。

当前真机启动 DTB 未声明 PSCI；这不足以证明固件内部完全没有 PSCI 实现，但不能据此安全使用 PSCI 复位。本实现没有尝试未声明的 SMC/HVC 调用。首次部署带 `reboot` 的镜像时，旧内核没有该命令，仍需先进入 U-Boot；若复位未成功，也需要人工恢复。

已在上述 Raspberry Pi 4B 真机验证：镜像 SHA-256 为 `ef53941f56fd41f0da7a696ed7693d82343775e619a43bf2e62ab50a591e7419`，TFTP 传输 1445888 字节，CRC32 为 `cb4ca903`。`reboot extra` 被拒绝；执行 `reboot` 后，无需断电即可重新经过固件并通过 TFTP 再次启动同一镜像。该测试卡现已配置下述自动网络启动；复位不会将新镜像写入 SD 卡。

主机网卡示例为 `eno1`、地址 `192.168.1.2/24`，板卡使用 `192.168.1.3/24`；根据实际网络修改，避免与其他设备冲突。构建后在主机上准备当前镜像并启动只读 TFTP 服务，服务绑定指定接口，仅允许该客户端地址访问对应目录：

```sh
./scripts/build_rpi4b_cli.sh
tftp_root=$(mktemp -d)
install -d "$tftp_root/192.168.1.3"
install -m 644 _build/raspi4b-cli/sinxos-rpi4b.img \
  "$tftp_root/192.168.1.3/sinxos-rpi4b.img"
sudo dnsmasq --no-daemon --conf-file=/dev/null --port=0 --no-resolv --no-hosts \
  --interface=eno1 --listen-address=192.168.1.2 --bind-interfaces \
  --enable-tftp=eno1 --tftp-root="$tftp_root" --tftp-unique-root=ip \
  --tftp-secure --user="$(id -un)" --group="$(id -gn)" --log-facility=-
```

上面需要已安装的 `dnsmasq` 和系统授权；该服务不启用 DNS 或 DHCP。另开主机终端计算镜像 CRC32：

```sh
python3 -c 'import sys,zlib; print("%08x" % zlib.crc32(open(sys.argv[1],"rb").read()))' \
  _build/raspi4b-cli/sinxos-rpi4b.img
```

在串口 U-Boot 提示符依次输入：

```text
setenv ipaddr 192.168.1.3
setenv serverip 192.168.1.2
setenv netmask 255.255.255.0
ping 192.168.1.2
tftpboot 0x00080000 sinxos-rpi4b.img
crc32 0x00080000 ${filesize}
```

确认传输字节数和 CRC32 与主机镜像一致，再使用固件提供的设备树创建独立副本并启动：

```text
printenv fdt_addr fdt_addr_r
fdt move ${fdt_addr} ${fdt_addr_r} 0x20000
fdt header
booti 0x00080000 - ${fdt_addr_r}
```

确认 `fdt_addr` 和 `fdt_addr_r` 存在，且副本地址和容量不与镜像、U-Boot 或其他保留区重叠；测试环境的 `fdt_addr_r` 为 `0x02600000`。`fdt move` 或校验失败时不要执行 `booti`。不要直接将 `${fdtcontroladdr}` 作为待修改的启动设备树：在本次 U-Boot 配置中它会被原地修改，曾导致启动停在内核交接之前。此镜像链接在 `0x80000`，不要假设从任意地址执行均可。

新构建后需重新复制镜像到 TFTP 目录。停止测试时在运行 `dnsmasq` 的终端按 Ctrl+C，并删除刚创建的临时目录；不要删除或覆盖 SD 卡上的原始启动文件。

### 可恢复的自动网络启动

以下首次安装示例只适用于上面的已验证板卡、U-Boot 和网络地址；它只回退到原 `bootcmd`，不包含本测试卡后来新增的旧 TFTP 镜像回退。它把预期镜像长度和 CRC32 固定在 U-Boot 环境中；每次更换镜像必须同步更新这两个值。TFTP 和 CRC32 **不提供认证**，只能在可信的隔离网络使用。U-Boot 的 `tftpboot` 在接收时没有强制长度上限，后续检查不能防止不可信服务器发送过大文件覆盖内存。

首次安装前确认 `fatls mmc 0:1` 没有 `uboot.env`，保存完整的 `printenv` 输出并备份测试卡。若已有环境文件或 `sx_*` 变量，先评估并备份，不要覆盖。确认既有 TFTP 目录中的镜像是预期版本；不要修改他人的服务或目录。确保串口可用、已知原启动配置和恢复卡可用。以下命令修改临时环境；应先运行 `run sx_boot` 测试，成功后重启并重新输入配置，再运行 `saveenv` 将环境写入 FAT 分区。

```text
setenv sx_original "${bootcmd}"
setenv sx_ip 192.168.1.3
setenv sx_server 192.168.1.2
setenv sx_netmask 255.255.255.0
setenv sx_file sinxos-rpi4b.img
setenv sx_size 0x161000
setenv sx_crc 0xcb4ca903
setenv sx_check 'if itest ${sx_size} -gt 0 && itest ${sx_size} -le 0x2580000; then if tftpboot 0x80000 ${sx_file}; then if itest ${filesize} == ${sx_size}; then crc32 0x80000 ${filesize} 0x3000000; if itest.l *0x3000000 == ${sx_crc}; then true; else echo SINXOS_CRC_ERROR; false; fi; else echo SINXOS_SIZE_ERROR; false; fi; else echo SINXOS_TFTP_ERROR; false; fi; else echo SINXOS_IMAGE_BOUND_ERROR; false; fi'
setenv sx_boot 'setenv ipaddr ${sx_ip}; setenv serverip ${sx_server}; setenv netmask ${sx_netmask}; setenv netretry no; setenv tftptimeout 1000; setenv tftptimeoutcountmax 3; if run sx_check; then if fdt move ${fdt_addr} 0x02600000 0x20000; then if fdt header; then booti 0x80000 - 0x02600000; fi; fi; fi; echo SINXOS_BOOT_FAILED; false'
setenv bootcmd 'run sx_boot; echo SINXOS_FALLBACK; run sx_original'
setenv bootdelay 5
```

不要在已安装自动启动后再次执行 `setenv sx_original "${bootcmd}"`，否则会丢失原启动命令并产生循环。上述 `sx_size` 和 `sx_crc` 只适用于记录中的镜像。更新镜像前，对**即将提供给 TFTP 的同一文件**计算值：

```sh
image=_build/raspi4b-cli/sinxos-rpi4b.img
printf 'setenv sx_size 0x%x\n' "$(stat -c %s "$image")"
printf 'setenv sx_crc 0x%s\n' "$(python3 -c 'import sys,zlib; print("%08x" % zlib.crc32(open(sys.argv[1],"rb").read()))' "$image")"
```

检查镜像和目标 TFTP 文件的哈希一致后，在倒计时按键进入 U-Boot；使用新文件名时还需更新 `sx_file`。输入生成的两条命令，运行 `run sx_check` 验证；通过后执行 `saveenv`，再执行 `run bootcmd`。检查失败时不要保存，也不要启动；恢复原镜像或重新核对配置。新镜像大小不能超过 `0x2580000` 字节，以免与 `0x02600000` 的 DTB 副本重叠。此检查不保护传输过程。

倒计时五秒内按任意键可中断自动启动。首次安装示例在网络或校验失败时运行保存的原 `bootcmd`；本测试卡原命令尝试不存在的 `mmc 0:2`，最终停在 `U-Boot>`。要恢复原启动行为，在 U-Boot 输入 `setenv bootcmd "${sx_original}"`、`setenv bootdelay 2`，核对 `printenv bootcmd bootdelay` 后运行 `saveenv`；这不会删除 `uboot.env` 或其他变量。需要完整恢复原卡状态时使用事先备份或恢复卡。

本次安装前确认环境文件不存在并保存了原环境；安装后 `uboot.env` 为 16384 字节。首次配置验证了重置后自动进入 shell、倒计时中断，以及文件不存在、网络不可达、长度和 CRC 错误时拒绝启动。

本测试卡后来在原 `bootcmd` 前加入了 SD 启动；当前完整命令是 `run sx_sd_boot; echo SINXOS_SD_FAILED; run sx_boot; echo SINXOS_PRIMARY_FAILED; run sinxos_recovery_boot; echo SINXOS_FALLBACK; run sx_original`。网络主镜像使用上述新文件；`sinxos_recovery_*` 保留旧文件名、长度和 CRC，主镜像加载或校验失败时先尝试旧 TFTP 镜像，再尝试原启动命令。旧镜像仍依赖同一 TFTP 服务和网络，不能在服务或网络整体不可用时保证恢复。既有服务未停止，旧文件未覆盖；新文件位于现有服务目录的客户端子目录中。该目录位于 `/tmp`，主机重启或清理后可能丢失，需重新提供并核对这两个文件，否则 SD 启动失败时板卡可能停在 U-Boot。新构建不会自动发布或更新 U-Boot 参数。

已将两个文件另存到主机持久目录 `$HOME/.local/share/sinxos/tftp/192.168.1.3/`，并核对 SHA-256 分别为上述 `8634c591...` 和 `ef53941f...`。当前运行的服务仍使用 `/tmp`，持久副本不会自动使服务在主机重启后恢复。服务停止后，在相同网络接口和地址可用的情况下，可以从该目录手动启动等价的只读服务：

```sh
sudo dnsmasq --no-daemon --conf-file=/dev/null --port=0 --no-resolv --no-hosts \
  --interface=eno1 --listen-address=192.168.1.2 --bind-interfaces \
  --enable-tftp=eno1 --tftp-root="$HOME/.local/share/sinxos/tftp" \
  --tftp-unique-root=ip --tftp-secure --user="$(id -un)" \
  --group="$(id -gn)" --log-facility=-
```

不要与现有监听相同地址和端口的服务同时启动。该命令需要主机管理员权限；仅在可信隔离网络使用，并在重新部署后再次验证实际 TFTP 启动。当前没有安装主机自启动服务。

### U-Boot FDT 保留区告警排查

执行 `booti` 前的 `bdinfo` 已显示 `0x0..0xfff` 为 `no-overwrite`，`0x3f13a260..0x3f13a341` 为 `no-map`；固件 FDT 的 reservation map 和 `/reserved-memory/nvram@0` 分别描述了相同区域。启动时两条错误的地址、长度和标志与之相符。

对板上 U-Boot 副本（SHA-256 `aefdcb10b0246409cc02e13d305b5f7f97d04baf523b1dbc5afe1379dd510ac1`）反汇编后，FDT 保留错误打印路径调用的 LMB 保留函数先检查已有区域；重复范围发生重叠且请求标志非零时直接返回失败，未进入后续 EFI 通知路径。结合 `booti` 前 `bdinfo` 中上述区域已按相同范围和标志保留，可以将这两条日志定位为重复保留报告，而非这些区域未被 LMB 保留。

这一行为与上游记录的问题一致：[LMB 重复保留处理](https://github.com/u-boot/u-boot/commit/8b8b35a4f5edc8c3579ff82500b32655f94ec4c8)和 [FDT 启动处理](https://github.com/u-boot/u-boot/commit/5a6aa7d59133)共同区分已保留区域并避免误报。当前板卡的准确源码和配置仍未找到，尚未编译或部署修复版 U-Boot；升级或回移补丁前应核对具体版本，并测试真正冲突的保留区仍被拒绝。不要删除 DTB 保留项或仅隐藏告警。上述诊断只针对这两条日志，并不证明其他保留区处理完全安全；SinxOS 自身的动态保留区分配也仍未完成。

### 阶段 2 真机诊断结果

Phase 2 公共驱动及真机 RAM 诊断结果：

- DMA：`./scripts/build_rpi4b_cli.sh --dma-test`，镜像 SHA-256
  `a0f005fb42ca1268d46f55f0d3dc29bdc088b4eb3265d541475d3dca81405f2e`，
  真机输出 `DMATEST PASS error=0 channel=0 lite=0 bytes=1024 copies=2`；
  覆盖源/目的缓存刷新与 DMA 地址转换，通道使用后复位。
  `--dma-irq-test` 已通过真机 RAM 诊断，镜像 SHA-256
  `68e47706b2e4ad0e7126285ca1f3b7091b74a95aa73b157ee2fb49753fa2483b`，
  输出 `DMAIRQTEST PASS error=0 channel=0 lite=0 irq=112 irq_count=1
  irq_waits=1 bytes=1024 copies=1 en=0x00007fff en_after=0x00007fff
  restored=1 ints=0x00000000 detached=1`。它验证独占 GIC IRQ、1024 字节
  中断完成、`DMA_ENABLE` 本通道位保存/恢复、IRQ 解绑和 15 秒 PM 看门狗
  保护；MBR/system CRC32 保持 `2d26bb8d` / `bff4c85f`，原 SD 启动恢复。
  该路径只验收单通道、单控制块和非共享 IRQ。双通道两阶段
  `memcpy_start/wait` 与 `--dma-shared-irq-test` 已在真机通过：GIC IRQ119
  上两通道各一次完成中断（`irq_count=2 irq_waits=1`），`DMA_ENABLE`
  保存恢复、IRQ 解绑且原 SD 启动/CRC 恢复；证据见
  `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dma-shared-irq-20261224-arm64`。
  分散聚集、持续调度、外设请求 IRQ 和在途停机仍未验收。
- PM：`./scripts/build_rpi4b_cli.sh --pm-test`，修正后镜像 SHA-256
  `64fe7b6f8bf146a16225d3731558f2724ec214141e9f44564ae18894a78f0b6c`，真机输出
  `PMTEST PASS error=0 wdt=0 timeleft=0 timeout_rb=5000 domains=23 on=4
  exists=0x7fffff onmask=0x480048 clocks=4 regs=3`。固件电源域改用
  Linux 对应的 `GET_DOMAIN_STATE`/`SET_DOMAIN_STATE`（`0x00030030`/
  `0x00038030`，设备树索引 0–22），避免旧接口只支持少数域的问题。
  诊断只读电源域，不启动看门狗。
- eMMC2 DMA：`./scripts/build_rpi4b_cli.sh --sd-dma-test`，镜像 SHA-256
  `df2d3d35ceb6a6e63a05bd8622e5257a279a95c7461ab0d6bcd999b9ddda988f`，
  真机输出 `SDDMATEST PASS error=0 sector=0 bytes=512
  first_word=0x1000b8fa irq=2 attached=1`；ADMA2 描述符顺序为
  attribute/length/address，`sd_read_sector()` 在启用
  `CONFIG_RASPI4B_SD_DMA` 时使用该路径。
- 三次 RAM 测试后均恢复原 SD 启动，MBR/system CRC32 保持
  `2d26bb8d` / `bff4c85f`。限制：DMA 尚无中断驱动通道调度；看门狗
  设备 ioctl 在之后的专用诊断已通过启动/超时复位；电源域仅查询未切换。

### GENET 物理 RGMII 收发诊断

新增 `--genet-physical-test`：在已协商 1000M 全双工的物理链路上，
通过 `bcmgenet_mac_traffic_start()` 启用无环回 TX/RX，配置 ring-16
DMA，发送 60 字节 ARP 请求（源 192.168.1.3、查询 192.168.1.2），
轮询接收并校验来自对端的单播 ARP 回复，最后停止 DMA 并恢复
MAC/链路/RGMII 快照。修正了 `bcmgenet_rgmii_rxid_set()` 的 OOB
位组合：本板运行时 `EXT_RGMII_OOB_CTRL=0x00f10050`，需要保留
`RGMII_LINK`/`RGMII_MODE_EN`/`ID_MODE_DIS` 并只清除 `OOB_DISABLE`；
清除 `ID_MODE_DIS` 时链路仍显示 1000M 全双工但物理 RX 收不到帧。
镜像 SHA-256
`7b6e619136674d11a426e8873bc63f2539f3d0674982530a9b6f58c63f8c816e`
真机输出：
`GENETPHYSICALTEST PASS tx=60 rx=60 frames=1 speed=1000 full=1 peer=54:bf:64:7c:12:01 stage=0 error=0`，
随后恢复原 SD 启动，MBR/系统分区 CRC32 保持 `2d26bb8d`/`bff4c85f`。
限制：仍为单帧轮询，不包含 GENET 中断、持续流量/背压、在途停机、
PHY 链路变化或网络协议栈。

### 阶段 3 当前进展与阻塞

- **SDIO 轮询识别已通过真机诊断**：新增 `drivers/mmc/sdhci_sdio.*`、
  `bsp/arm64/raspi4b/src/raspi4b_sdio.*` 与 `--sdio-test`。诊断验证
  `/soc/mmcnr@7e300000`、`brcm,bcm2835-mmc`/`sdhci`、SDIO 引脚组、
  `clocks = <&cprman 28>`、DMA 通道 11 和 `non-removable`，启用 CPRMAN
  EMMC 时钟并读取 WL_ON 后，使用 `bcm2835-sdhci` 缺失能力寄存器对应的
  3.3 V/High-Speed/1024 字节块能力覆盖与 CPRMAN 250 MHz 基准时钟，
  以轮询 SDHCI 发起 CMD5/CMD3/CMD7 和 CMD52，读取 CCCR、Common CIS
  指针/开头及 Function 1 基本寄存器（FBR/CIS 通过 function 0 访问）。
  镜像 SHA-256 `5725e9227f40cf0e5c4323b58b243841387acee98179439f79fdfe0f1572ee05`
  真机输出：
  `SDIOTEST PASS error=0 stage=8 st=0x00000001 rsp=0x00001000 clk=1/0x00000296:0x00003000->250000007 ver=0x99020000 caps=0x01210000 wl=1/1/1 ocr=0xb0ffff00 funcs=3 rca=0001 cccr=3202000000000040 cis=0010ac/2004d00200000000 fbr=00000000`，
  SD 启动区 CRC32 前后保持 `2d26bb8d`/`bff4c85f` 并恢复原 SD 启动。
  `tests/mmc/run_tests.sh`、`tests/sdio/run_tests.sh` 与构建隔离测试
  通过；基础识别仍只使用轮询单字节 CMD52，没有中断/4-bit 总线或
  Wi-Fi 固件和协议栈。R5 响应解析按 Linux `R5_STATUS` 掩码 `0xcb00`
  处理错误位，并忽略 `0x3000` 的 I/O current state 状态位。
- **SDIO CMD53 字节模式真机通过**：SDHCI/SDIO 主机新增有界 CMD53
  字节模式（1–512 字节）和块模式（最多 511 块）PIO 读写、R5 提前失败、
  参数/块数校验及命令/数据复位恢复，主机测试覆盖 4 字节对齐与非对齐
  块、多块、读/写、CRC/超时及复位失败。真机 `--sdio-cmd53-test` 在
  完整识别后先写 `CCCR.ABORT.RES`，再执行 CMD0/两次 CMD5/CMD3/CMD7
  清除历史 I/O 数据状态；随后按 Linux `brcmfmac` 顺序在使能前设置并
  恢复 Function 1 的 64 字节 FBR block size，按 `0x28` 请求并校验 ALP
  可用位 `0x40`，切到 `0x21` 强制 ALP，选择 ChipCommon 背板窗口，使用
  CMD53 增量读 4 字节核心 ID，再以固定地址单字节和第二次增量读对照，
  最后恢复窗口、CHIPCLKCSR、FBR 和原 IOEx 位。最终 RAM 镜像 SHA-256 为
  `bb0dbf68e6734293a60c9fec52458284e6cabcfc4289f0ff25a8b7916cda9f30`，
  Rev 1.4 真机输出：
  `SDIOCMD53TEST PASS error=0 stage=8 st=0x00000001 rsp=0x00001000 clk=1/0x00000296:0x00003000->250000007 ver=0x99020000 caps=0x01210000 wl=1/1/1 ocr=0xb0ffff00 funcs=3 rca=0001 cccr=3202000000000040 cis=0010ac/2004d00200000000 fbr=00000000 cmd53=1/1/00 stage=7 dstage=5 hs=0x00000022 hr=0x00001000 chipclk=40/61 val=15264345/45 f1before=0`，
  其中 `val=15264345/45` 是 4 字节 ChipCommon 核心 ID `0x15264345`
  与固定地址单字节 CMD53 读回的 `0x45`。启动前后 MBR/系统分区 CRC32 均为
  `2d26bb8d`/`bff4c85f` 并恢复原 SD 启动。诊断不加载固件、不发网络/蓝牙
  数据；该次仅验证字节模式，后续块模式与 4-bit 结果见下。
- **早期 PCIe 访问实验（历史失败）**：当时在设备 MMU 中增加条件映射后，
  `--pcie-test` 的临时控制器寄存器读取仍触发 SError。
  同一块板卡在 U-Boot 中使用 `md.l` 读取成功：
  `0xfd504068 = 0x000000b0`（PHYLINKUP+DL_ACTIVE 均置位）、
  `0xfd504008 = 0x88003000`、`0xfd509210 = 0x00000000`。
  说明 PCIe 控制器已上电且链路活动，问题与 EL1/异常路由或映射属性
  有关，而非设备树地址或链路未起。
- **清除 HCR_EL2.AMO 的后果**：组合镜像 `--pcie-test --el2-amo-test`
  启动后 `EL2TEST`/`EL2AMOTEST` 正常，访问 PCIe 时不再出现 U-Boot
  的 EL2 SError 报告，但 CPU 随后无响应，串口不再输出且无法通过
  串口复位恢复。该实验说明仅清除 AMO 不足；当时板卡需要一次物理
  断电重启。后续诊断在访问 PCIe 前必须先具备可恢复的 EL1 SError
  处理或启用的 PM 看门狗，不得再次无防护访问。对应的 PCIe 临时
  无防护探测代码已撤除。当前专用初始化采用下面的看门狗保护路径，
  未完全隔离早期异常的每个原因。

### 2026-12-17 看门狗、PCIe、USB 与 SDIO 扩展验收

以下均在同一 Rev 1.4 Pi 4B 以 TFTP 加载 RAM 诊断镜像，测试后核对
MBR/系统分区 CRC32 为 `2d26bb8d` / `bff4c85f` 并恢复原 SD 启动，
未保存 U-Boot 环境或更新启动文件。

- **看门狗设备**：修复 keepalive 重装剩余倒计时、STOP 丢失设定超时、
  毫秒取整回报及标准 ioctl 结构问题。`--watchdog-reset-test` 镜像
  SHA-256 `75ae20585be7ed7a663ab9b9d64b7154103cb3f0bcc8cee46af50726d97748bf`，
  日志 `/tmp/sinxos-rpi4b-watchdog-reset-20261217-1345.log`：
  `WATCHDOGTEST PASS error=0 timeout_ms=3000 before=1950 after=3000 restart=3000`。
  停止后等待 3.2 秒仍运行，随后故意不喂狗，输出
  `WATCHDOGRESET ARMED timeout_ms=3000` 并复位。ARMED 至 U-Boot banner
  共 10.276 秒，含固件启动，不能据此推断纯硬件计时偏差。
- **PCIe**：当前专用初始化在 15 秒 PM watchdog 保护下配置映射、
  bridge bus/window，然后通知固件复位 VL805。镜像 SHA-256
  `1e0c3e171a8ea3fe6ee076f83c96b63e9a7b0aeafb284aa6e474ee39f974797a`，
  日志 `/tmp/sinxos-rpi4b-pcie-bringup-20261217-1400.log` 通过
  `PCIEBRINGUP PASS error=0 stage=7 link=1 rev=0x00000304 status=0x000000b0`，
  发现根桥 `14e4:2711`、VL805 `1106:3483`，BAR 从 `0x4` 配为
  `0x80000004`（4 KiB），`PCIEXHCI PASS` 读回 xHCI 1.0/5 个 root port。
  当前路径可用，早期 SError 的全部原因尚未严格隔离；INTx/MSI、
  通用 PCI 枚举与冷启动独立性仍未验证。
- **USB Hub 和连续 control transfer**：修复 EP0 dequeue cycle 位、
  PORTSC.PED 的 W1C 写法、跨环 TD/link cycle/CH 位和首 TRB 发布顺序。
  命令和传输均关联完成 TRB，IN 短包继续等待 status stage；DMA
  停机失败时不撤销 watchdog。最终 `--xhci-test` 镜像 SHA-256
  `813b072c2a0fafe67cd9fd6c7ff34d0942e65691d48da9839cda02204d8ec8cd`，
  日志 `/tmp/sinxos-rpi4b-xhci-hub-20261217-final.log`：

  ```text
  XHCITEST PASS error=0 stage=12 caplen=0x20 ver=0x0100 slots=32 intr=4 ports=5 sp=31
  XHCITEST DEV port=1 speed=3 ep0=64 desc=18/1 usb=0x0210 vid=0x2109 pid=0x3431 maxp0=64 class=9/0/1 configs=1
  XHCITEST HUB ports=4 characteristics=0x00e0 status=0x0000 change=0x0000 connected=0x00000000 reads=128 noop=128 stopped=1
  ```

  成功配置板载 USB 2.0 Hub，读取四个下游端口 32 轮，command/EP0/event
  环多次回绕，结束后确认控制器 Halted。当时没有下游连接设备；尚无
  bulk/interrupt endpoint、多设备、USB 类驱动、热插拔或 USB-C 验收。
  早期压力测试曾在第二次 EP0 回绕报告 TRB error，修复后上述诊断通过。
- **SDIO 块模式、错误恢复及 4 位总线**：新增 card/host 协调的总线宽度
  API，失败回滚两端并验证读回。`--sdio-data-test` 镜像 SHA-256
  `cf1005ddb480e15e8715dcd47ab87d9e248dbdbc3b940064bcc202fa42e887ac`，
  日志 `/tmp/sinxos-rpi4b-sdio-data-20261217-b.log` 通过
  `SDIODATATEST PASS` 和
  `SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1`。
  以 4 字节单块和两个固定地址块校验核心 ID/字节读结果；BCM43455
  拒绝 CMD53 写 Function 1 窗口选择寄存器，测试核对 R5 范围错误、
  CMD52/后续 CMD53 恢复，再切到 4 位读取并恢复 1 位及原控制状态。
  这证明拒绝写后的恢复，**不证明成功数据写入**。DMA/中断、持续吞吐、
  BCM43455 固件、Wi-Fi 和蓝牙仍待接入。

测试工具 `--recover-on-reset` 遇到非预期 U-Boot banner 时拦截 autoboot，
核对 CRC 并恢复 SD，同时保留测试失败结果。故意 watchdog reset 使用
`--expect-reset-after`，只有明确观察到标志和后续 U-Boot 才执行恢复；
未知静默状态不主动操作。

### 2026-12-17 GENET 网络栈与 PL011 IRQ 验收

以下仍使用 TFTP/RAM 镜像，测试后 MBR/system CRC32 保持
`2d26bb8d` / `bff4c85f` 并恢复原 SD 启动。

- **GENET IRQ**：`--genet-irq-test` 第二轮日志
  `/tmp/sinxos-rpi4b-genet-irq-20261217-b.log` 输出
  `tx=513 matched=513 irq_rx=513 irq_tx=513 stopped=1 error=0`，
  镜像 SHA-256
  `6af0bfda98b5f492b9b1bfccaf9b273c8390b3ae5c8f57294b4d4bc48690d29b`。
  首轮 `/tmp/sinxos-rpi4b-genet-irq-20261217-a.log` 在
  226 次发送/225 次匹配后超时，两轮间仅增加 ring 诊断，不能据后轮成功
  宣称首轮根因已修复或长期稳定。
- **100 Mbps 网络栈**：`bcmgenet_netdev` 将单核 GENET 接到 IPv4/ARP
  网络栈，ISR 屏蔽/确认后交 HPWORK 每批最多处理 32 帧，满批重新排队；
  坏帧丢弃后继续，队列/网络锁/停机/TX 超时错误停用接口。诊断使用标准
  UDP socket、软件校验和及 12/64/256/512/1400 字节变化载荷，无重传。
  `--genet-net-100m-test` 临时减少既有 PHY 广告到 100 Mbps，完成
  513 次往返、ifdown/up 后再做 16 次，结束时恢复原广告与千兆协商。
  最终日志 `/tmp/sinxos-rpi4b-genet-net-100m-20261217-final2.log`，
  镜像 SHA-256
  `1738a2cd9ceb820b9bd118911284397658700232204aa11650583ca3d9424991`：

  ```text
  GENETNETTEST PASS sent=529 matched=529 bytes=236464 cycles=2 stopped=1 stage=0 error=0
  GENETNETTEST STATS tx=531 rx=531 irq_rx=531 irq_tx=531 dropped=0 requeues=0 fault=0
  GENETNETTEST IP rx=529 drop=0 csum=0 UDP rx=529 drop=0 csum=0
  GENETNETTEST MAC tx=531 good=531 fcs=0 fragments=0 irq=0x0006c000 speed=100 restored=1000
  ```

  主机 runner 日志
  `/tmp/sinxos-rpi4b-genet-net-100m-run-20261217-final2.log` 记录收到
  529 包/236464 字节，整轮、首 UDP 前、UDP 区间的主机接收错误计数
  均无增量。永久注册的接口及 RX/TX DMA 缓冲在失败时也保留；
  尚无 IPv6、组播、SMP 或链路变化监测。
- **千兆失败保留**：`--genet-net-test` 的四次日志
  `/tmp/sinxos-rpi4b-genet-net-20261217-{a,b,c,d}.log` 分别在
  178/177、360/359、308/307、103/102（发送/匹配）失败。
  最新 `d` 轮 MAC 报 TX104/good104、FCS0/fragment0；对端 UDP 区间
  rx_errors +2、CRC +1，首次 UDP 前的 U-Boot 下载阶段亦有
  rx_errors +1、CRC +1。MAC 后的 RGMII/PHY/线缆/对端尚未隔离，
  不能认定线缆或软件中的任一项已经排除，不能用重传放宽验收。
- **PL011 RX IRQ**：公共 `drivers/serial/pl011_rx.*` 只接管
  RX/receive-timeout，不改变引脚、波特率、时钟、FIFO 或轮询 TX。
  有界 ISR 和 256 槽软件队列（有效 255），错误单次上报且保留好字节；
  semaphore 提供阻塞读取。`--uart-irq-test` 在 watchdog 保护下完成
  32×128 字节挑战，最终日志
  `/tmp/sinxos-rpi4b-uart-irq-20261217-final.log` 输出
  `UARTIRQTEST PASS bytes=4096 irq=256 error=0`，后续 shell 交互和重启
  恢复通过。镜像 SHA-256
  `b6336a826ff2bcceea946bd3bcf79adef56e325b4b5c878a8a18387a8cf6e766`。
  真机 IRQ 路径要求有效的 DTB 活动节点/IRQ153/level 配置，不做固定
  IRQ 回退；QEMU 保留原实验实现。

主机 ASAN/UBSAN 的 GENET/PHY/网卡和 PL011 桩测试、26 项 runner
单元测试、配置隔离、默认真机/QEMU 构建及旧 QEMU UART IRQ/溢出回归通过。
这些结果不替代未完成的千兆稳定性、长时间压力或其他硬件验收。

### 2026-12-17 SDIO 主机中断验收

公共 `sdhci_sdio` 新增可选事件回调和 IRQ 入口，轮询识别完成后，
command、PIO buffer-ready 和 transfer-complete 采用 semaphore 阻塞等待。
ISR 屏蔽信号、保留 W1C 状态，由任务按阶段确认；提前/合并事件和虚假
唤醒共用有界超时。通知故障保持停用直到显式重新启用。

`--sdio-irq-test` 在 15 秒 PM watchdog 保护下运行原 data 诊断，
1 位和 4 位总线分别额外重复 32 轮、每轮 3 次只读 CMD53，结束恢复
总线宽度、FBR/窗口/时钟/IOEx，屏蔽信号并解绑 IRQ158。
mmcnr 和 eMMC2 共用该 IRQ，首轮诊断配置明确拒绝与 SD DMA 同用；
后续共享分发器验收见下，SDIO function IRQ 仍未实现。

当时旧临时 TFTP 服务已停止且普通用户无法绑定 69 端口，高端口下载
尝试也未收到请求，未定位是 U-Boot 配置还是主机网络限制；测试工具已
恢复 SD。随后通过现有 U-Boot `loadx` 和主机 `sx` 以 XMODEM-1K 加载
RAM，核对镜像长度和 CRC 后启动，不写启动卡或保存 U-Boot 环境。
镜像 SHA-256
`787715de954f71c30c4938b9b6905f0968b19600f1dbbb680c7c59d0e0661dac`，
完整串口日志 `/tmp/sinxos-rpi4b-sdio-irq-20261217-serial-c.log`，
runner 日志 `/tmp/sinxos-rpi4b-sdio-irq-run-20261217-serial-c.log`：

```text
SDIOIRQTEST PASS error=0 stage=8
SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1
SDIOIRQTEST IRQ count=680 waits=680 reads=192 detached=1
```

完整 PASS 行的 ChipCommon ID 为 `0x15264345`，与轮询结果一致。
MBR/system CRC32 保持 `2d26bb8d` / `bff4c85f`，原 SD 启动恢复。
ASAN/UBSAN 的公共主机测试、板级发现、配置隔离和原轮询镜像构建通过；
runner 单元测试 32 项通过。该轮未验收 DMA、成功数据写入、function IRQ
或共享 IRQ；固件及 Wi-Fi 通信仍待接入。

### 2026-12-17 eMMC2 与 mmcnr 共享 IRQ158 验收

新增板级 `raspi4b_mmc_irq`，唯一持有 IRQ158，分别注册两个控制器的
回调。分发器总是访问两个已注册客户端，首个错误不会跳过第二个；
移除 SDIO 时只移除其回调，保留 eMMC2 的 GIC 路由。最后一个回调移除
后才禁用/解绑 GIC，即使解绑失败也先移除客户端指针。eMMC2 ISR 改为
只确认本控制器 `STATUS & SIGNAL_ENABLE`，避免由另一控制器的 IRQ
误清除 eMMC2 正在轮询的命令完成状态。

组合 `--sdio-irq-test --sd-dma-test` 镜像 SHA-256
`67212ff52bd059146fbd5936743406b39bf4fdbab793866923f4b2de7802d648`，
经同样的 XMODEM/RAM 流程运行。日志
`/tmp/sinxos-rpi4b-shared-mmc-irq-20261217-a.log`，runner 日志
`/tmp/sinxos-rpi4b-shared-mmc-irq-run-20261217-a.log`：

```text
SDDMATEST PASS error=0 sector=0 bytes=512 first_word=0x1000b8fa irq=2 attached=1
SDIOIRQTEST PASS error=0
SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1
SDIOIRQTEST IRQ count=680 waits=680 reads=192 detached=1 sd_reads=10 sd_after=1
```

额外 10 次 SD 扇区 0 的 ADMA2/PIO 比较，分别在两个回调同时注册后、
1/4 位 SDIO 读取期间每 8 轮一次、SDIO 回调解除后执行；每次 SD DMA
重新统计并要求真实 IRQ，数据全部一致。原 SD 启动恢复且 MBR/system
CRC32 不变。主机 ASAN/UBSAN 验证注册顺序、双回调/单方失败、分别移除、
身份检查、attach/detach 故障及静态分发器复用；配置检查允许组合构建，
保留禁中断/依赖缺失的拒绝。

该结果证明交替读取及回调生命周期；同时在途的 DMA/PIO 压力、SMP 和
SDIO function IRQ 仍未验收。

## 实施顺序

1. 完成真机启动基线，并根据实际板卡、DTB 和可用外设完善本清单。
2. 围绕真实驱动扩展设备发现和资源处理：兼容字符串匹配、中断、时钟、复位、引脚和安全映射；区分 CPU 地址与 DMA 地址，并保留早期诊断能力。
3. 验证 CPU、中断与定时器、GPIO 和串口功能，再实现 SD/MMC 和持久化存储。
4. 添加 PCIe/USB 和网络协议栈，再推进 Wi-Fi、蓝牙和多媒体。承诺功能覆盖范围前，先调研固件、文档、模型和许可证；能使用 QEMU 的部分先做模拟测试，所有声明支持的硬件功能都需要真机测试。

当前设备树访问层提供节点及所有祖先的状态检查，PL011 控制台和看门狗复位共用该检查；任一节点禁用或状态无效时拒绝使用。还支持通过继承的 `interrupt-parent` 解析直接连接 GICv2 的 `interrupts`：`dtinfo --summary` 可显示 ARM 虚拟定时器的 GIC ID 和原始标志。实际启动 DTB 的虚拟定时器为 PPI 11，即 GIC ID 27；现有定时器驱动仍使用固定配置，解析结果目前只用于诊断，不代表定时器已由 DTB 配置。`interrupts-extended`、中断桥接和其他控制器尚不支持，不能将 GIC ID 等同于所有平台的软件 IRQ。现有 `ranges` 转换得到的是 CPU 物理地址，不处理 `dma-ranges`，不能作为 DMA 地址。通用时钟、复位和引脚资源仍待实现。

包含该诊断的最终测试镜像 SHA-256 `8634c5919e7925630915e37b203c7f256931d9e3171834e719c5efa25b2ed49d`，长度 1449984 字节、CRC32 `26226c66`。该镜像先通过串口加载到真机 RAM 验证，随后通过上述持久化网络启动配置重复验证；`dtinfo --summary` 报告 GIC ID 27、标志 `0x00000f08`，`uptime` 递增。这不证明中断屏蔽、频率精度或 SMP 正确。

#### 定时器中断与调度验证

当前单核 CLI 使用非 tickless 周期定时器：驱动将 ARM 虚拟定时器固定为 PPI 11，即 GIC ID 27，与实际启动 DTB 的 ID 一致；中断通过平台回调将过期 tick 数交给继承调度器，默认使用批处理入口，也可选择逐 tick 对照。驱动尚未使用 DTB 配置中断或校验触发标志。

通过 `./scripts/build_rpi4b_cli.sh --qemu --timer-test` 和 `./tests/test_rpi4b_timer.sh` 构建并验证了独立 QEMU 诊断镜像。该测试让高优先级任务睡眠 300 ms，同时低优先级任务忙循环；只有睡眠任务被定时器唤醒并抢占忙任务后才会通过，并以 ARM 虚拟计数器检查耗时为 250–1500 ms。QEMU 的一次结果为 301061 微秒。

真机诊断镜像通过 `./scripts/build_rpi4b_cli.sh --timer-test` 单独构建，SHA-256 `7b328de0da9d03046374da7aa4e3a2c1ef37e9434669121f74637dd3b1cf37ec`，长度 1454080 字节，CRC32 `3aa593c8`。临时经 TFTP 加载到 RAM 并核对长度和 CRC 后，测试结果为 `TIMERTEST PASS elapsed_us=300343 error=0`，`dtinfo --summary` 显示 GIC ID 27、标志 `0x00000f08`。随后 `reboot` 已恢复保存的正常网络镜像；没有将诊断镜像设置为自动启动镜像。

这验证了当前单核配置下的周期 tick、阻塞唤醒及对忙任务的抢占；未验证 SMP、中断屏蔽与嵌套、长时间精度或独立时钟源。计数器与定时器共享架构时钟，因此耗时检查不构成对绝对频率精度的证明。

SinxOS 基于 NuttX 的抢占式实时内核，可归类为 RTOS；这不等于已证明硬实时性能。当前尚未测量最坏中断响应、调度延迟和抖动，也未对任何截止时间作保证。

此修改的真机镜像 SHA-256 为 `e136d8ead8fc9cf49aa82bccd12c99d445b444b1bf70c906f29b28893b2c3468`。通过 YMODEM 仅加载到 RAM，长度 1445888 字节、CRC32 `47f20491` 均已核对；真机进入 shell，`echo` 和 `reboot` 可用，随后自动网络启动回到原固定哈希的镜像。父节点禁用和无效状态通过主机 DTB 测试，未在真机修改设备树制造这两种情况。

### 2026-12-18 BCM43455 背板 RAM 写读验收

新增 `drivers/wireless/bcmf_sdio_bus.c/.h`、公共 README 与
`tests/wireless/run_tests.sh`。公共驱动通过已有 SDHCI 接口访问 Function 1，
保存/恢复三个窗口选择器，按 32 KiB 边界和 512 字节分段传输，读取 FBR
并使用卡端块长传输完整数据，字节尾段最多 256 字节；RAM 和寄存器均使用
OCP 32 位 aperture。选择器写入有读回校验，错误使缓存失效，
`bytes_done` 仅统计已完成的分段。核心代码只接受 BCM4345 revision 6，
验证 CR4 TCM banks 合计 800 KiB，恢复 bank index，并提供停止/复位核心
的状态恢复。没有加载固件或启用 Function 2。

组合命令及 RAM 加载步骤见 `tests/README.md`：

```sh
./scripts/build_rpi4b_cli.sh --wifi-bus-test --sd-dma-test
```

诊断在修改时钟和无线状态前确认运行时 DTB 的蓝牙节点禁用，初次识别后
拒绝已有 IOEx 客户端；要求 WL_ON 已上电和 CR4 已停止/复位。它保存
`0x19fe00..0x1a01ff` 的 1024 字节，在 1/4 位模式分别写读两种模式，
合计成功写入 4096 字节并做四次比较，最后恢复并读回原 RAM、验证 CR4
保持复位后恢复原 IOCTL/RESET、恢复卡端控制状态并移除主机 IRQ，再读回
WL_ON。任何失败保留 watchdog，不将运行中的固件当作可恢复状态。

最终真机 RAM 镜像 SHA-256：
`06e10acb07fac628574ba14768333719d88b35895440e9f2cf6327151134b9bc`。
日志 `/tmp/sinxos-rpi4b-wifi-bus-20261218-d.log`，
runner `/tmp/sinxos-rpi4b-wifi-bus-run-20261218-d.log`：

```text
SDDMATEST PASS error=0 sector=0 bytes=512 first_word=0x1000b8fa irq=2 attached=1
WIFIBUSTEST PASS error=0
SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1
SDIOIRQTEST IRQ count=3801 waits=3801 reads=192 detached=1 sd_reads=10 sd_after=1
WIFIBUSTEST RAM chip=15264345 base=00198000 size=819200 ioctl=00000021 reset=00000000 stage=10 written=4096 checks=4 restored=1 held_reset=1 core_restored=1 power=1
WIFIBUSTEST DETAIL error=0 flags=00 st=00000002 rsp=00001000
Original SD boot restored.
```

这包括成功 CMD53 块写入、跨背板窗口访问、主机 IRQ 完成及恢复。共享
IRQ 回归继续完成额外 192 次 SDIO 读取和 10 次 SD DMA/PIO 比较，SDIO
回调移除后 SD IRQ 继续工作。MBR/system CRC32 保持
`2d26bb8d` / `bff4c85f`，恢复原 SD FAT 可读写启动。
之前的 `-c` 轮也通过相同计数（镜像 SHA-256
`78fd5edad0541606f7d2c0c27718e6942f15ab7359635fb71293e7101d6bf79e`）；
最终 `-d` 轮额外包含前置蓝牙/IOEx 拒绝检查。

失败记录保留在 `-a` / `-b` 日志：最初缺少 RAM aperture 标志；
补齐后，512 字节字节模式被卡端拒绝，
`error=-34 flags=01 rsp=00001100`。驱动改用 FBR 块模式。
初版冷切换 WL_ON 的两个 set 请求都返回 `-EIO`，响应 tag 长度仍为
`0x00000008`，未含 response bit。没有放宽 mailbox 响应校验；
WL_ON 输出控制仍未验收。最终方案恢复本来已停止的 CR4 并只读确认电源，
不依赖这些 set 请求。两次失败均由 watchdog 复位并恢复原 SD。

主机 ASAN/UBSAN 覆盖跨窗口、FBR 0/1/4/64/512 和非法块长、非整块长度、
地址末端/回绕、选择器部分失败/读回不一致、R5/传输错误、完成分段统计、
清理重试、未知芯片、核心读回失败、TCM 布局错误和 bank index 恢复失败。
`tests/wireless`、`tests/mmc`、`tests/sdio` 和构建隔离测试通过；
RAM runner 等 Python 单元测试 33 项通过。

下一步接入固件/NVRAM/CLM 和 Function 2 SDPCM/CDC/BDC。
当前主机的候选固件为
`/lib/firmware/cypress/cyfmac43455-sdio.bin`，643651 字节，
版本 `7.45.234`，SHA-256
`d408faa9d0d5b1a2f9912dcea53ab0be48217288e398406d117f0edafe7c3edd`；
CLM 为同目录 `.clm_blob`，4733 字节，SHA-256
`15f50a27020b263d1bea215c8f68d0550d912932d1d9ef19ffd59f18d82dd460`。
Pi 4B 配置候选为
`/lib/firmware/brcm/brcmfmac43455-sdio.raspberrypi,4-model-b.txt`，
1883 字节，文件头标注 GPL-2.0+，SHA-256
`edb6f4e4fb19e18940004124feb4ffe160d72fc607243a07a4480338a28b2748`。
这些只是已检查的外部输入，尚未加入源码或用于真机固件启动；
下载、NVRAM 转换/边界、长度 token、固件启动和协议通信仍需实现并验收。
SDIO DMA/function IRQ、无线扫描/关联/联网以及蓝牙均未通过。

### 2026-12-18 BCM43455 外部固件与 Function 2 启动验收

新增 `bcmf_firmware.c/.h`、外部资源准备脚本及独立
`--wifi-firmware-test` 构建。资源取自本机 linux-firmware，保留原输入与
许可文件并生成 SHA-256 manifest，不将固件/NVRAM/CLM 纳入源码仓库。
使用前一节记录的 firmware 643651 字节、Pi4B NVRAM text 1883 字节与
CLM 4733 字节；NVRAM 经去注释/键值检查、双 NUL、64 字节补齐后为
1728 字节，SHA-256
`ab2f69dc57cb9905dbe91380418710a0f048fedb0d55beec39560663812803e1`。
Cypress license 解压后的 SHA-256 为
`ae0db6cc4db33941148df0f67de53e76a77b1b5a46b3165edb7040aa2750015f`。
原 NVRAM 包含 GPL-2.0+ notice；分发镜像须保留并核对外部资源许可。

驱动先验证 RAM 布局，再每 512 字节上传/读回固件和 NVRAM。NVRAM 起址
`0x25f93c`，末尾 token 地址 `0x25fffc`，token `0xfe4f01b0`；读取验证
后将固件首四字节写到背板地址 0 并释放 CR4。首四字节是固件的复位指令，
不当作 TCM 内的入口地址。之后请求 HT、启用 Function 2、检查 IOReady
并通过 SDIO core mailbox 协商 SDPCM v4。没有启用卡端 function IRQ、
应用 CLM 或发出无线数据帧。

首轮 `-a` 镜像 SHA-256
`9e2af159c2698a01279687106185e3be9cbb33fef04fecc5ff6bec11f77f1433`：
固件全部上传/读回，但 NVRAM 首段失败，`stage=3 uploaded=643651
verified=643651 error=-34 flags=01 rsp=00001100`。原块模式选择错误地
要求起址按 FBR 64 字节对齐，因 token 预留而退回字节模式。改为 OCP
四字节对齐条件，并增加 NVRAM 起址块传输模型回归。失败后保持 watchdog，
自动复位；runner 检查启动卡 CRC 并恢复原 SD FAT 启动。失败日志：
`/tmp/sinxos-rpi4b-wifi-fw-20261218-a.log` 和
`/tmp/sinxos-rpi4b-wifi-fw-run-20261218-a.log`。

复验使用：

```sh
./scripts/build_rpi4b_cli.sh --wifi-firmware-test --sd-dma-test
```

成功镜像 SHA-256：
`999126f4e037974a3945a7e1d3b5cd94fc34a7db7dbcf1a32ec85276d46025fb`。
日志 `/tmp/sinxos-rpi4b-wifi-fw-20261218-b.log` 和
`/tmp/sinxos-rpi4b-wifi-fw-run-20261218-b.log`：

```text
WIFIFWTEST PASS error=0
SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1
SDIOIRQTEST IRQ count=26855 waits=26855 reads=192 detached=1 sd_reads=10 sd_after=1
WIFIBUSTEST DETAIL error=0 flags=00 st=00000002 rsp=00001000
WIFIFWTEST FW stage=8 size=643651 nvram=1728 uploaded=645379 verified=645379 addr=0025f93c token=fe4f01b0 loaded=1 running=1 ht=d0 ready=06 mailbox=00040008 protocol=1 stopped=1
Original SD boot restored.
```

`SDDMATEST PASS` 同时通过。MBR/system CRC32 仍为 `2d26bb8d` /
`bff4c85f`。测试先完成原 RAM 诊断的局部恢复，然后上传固件；结束恢复
inactive CR4、Function 2、窗口/FBR/宽度/主机 IRQ 与电源/时钟控制资源，
固件内容留在芯片 RAM，不声称恢复整个旧 RAM。启动过程逐段喂 15 秒
watchdog，失败保持复位保护。此次没有依赖 WL_ON set 请求；输出控制和
独立冷切换仍未验收。

主机 wireless ASAN/UBSAN、MMC/shared IRQ、资源准备单测、RAM runner
31 项单测与构建隔离测试通过。串口 loader 根据镜像大小使用 300–900 秒
有界超时，继续要求传输长度和 CRC 相符才启动。构建隔离用自建小资源
fixtures，不依赖测试主机安装 linux-firmware；缺资源/依赖及 QEMU
组合均拒绝。

后续控制查询由 `bcmf_sdpcm.c/.h` 和独立 `--wifi-control-test` 提供：
Function 2 fixed FIFO、SDPCM 长度/反码/offset/channel/sequence/credit
与 CDC request ID/command/interface/status/length 检查。事件与额度更新
可穿插，部分请求错误禁止重发，终止 FIFO 后要求核心复位。主机模型已
覆盖错误、回绕与输出不变；真机版本/MAC 验收单独记录。此节只完成
固件上传和启动子项，CLM/BDC/扫描/关联/联网、SDIO DMA/function IRQ 和
蓝牙仍未完成。

### 2026-12-18 BCM43455 SDPCM/CDC 身份查询验收

新增 `bcmf_sdpcm.c/.h` 和独立 `--wifi-control-test`。Function 2 已就绪、
FBR 512 时，经 chipcommon 窗口/固定 FIFO 地址发送控制帧；首四字节读取
后严格检查长度/反码，再读有界余帧并分离填充。使用 SDPCM v4 的 sequence/
credit 和 CDC command/request ID/interface/status/长度匹配；额度更新与
事件可穿插，错误终止 FIFO 并禁止复用失败会话。此项不注册网络设备。

首轮 `-a` 镜像 SHA-256
`c59337581d4f0f66b386d06a6d02e3082919c902eb29a9b0b7eb468ecef3f456`：
版本查询成功，MAC 回复成功状态但缓冲长度超过六字节，诊断以 `-EMSGSIZE`
拒绝，`stage=3 tx=2 rx=3 ver=1 mac=0`。失败保持 watchdog，runner
恢复原 SD 启动。日志保留为 `/tmp/sinxos-rpi4b-wifi-ctrl-20261218-a.log`
和 `/tmp/sinxos-rpi4b-wifi-ctrl-run-20261218-a.log`。

核对 Linux v6.12 `bcdc.c` 后，按 CDC 低 16 位 output buflen / 高 16 位
input buflen 解码，继续要求 output buflen 不超过实际帧体和调用者容量。
`cur_etheraddr` 的请求/回复缓冲需要容纳完整 iovar 名称，改为有界 32 字节
回复，再从前六字节解码并校验非零单播 MAC；不把整个回复长度假定为六。
主机测试增加 14 字节回复、打包 input/output 长度、溢出拒绝与输出不变。

复验镜像 SHA-256：
`77208aaab8c46a9091f01715f2c95f33e546baaf8939b0ebaa235345641ec583`。
日志 `/tmp/sinxos-rpi4b-wifi-ctrl-20261218-b.log` 和
`/tmp/sinxos-rpi4b-wifi-ctrl-run-20261218-b.log`：

```text
WIFICTRLTEST PASS error=0
SDIOIRQTEST IRQ count=26897 waits=26897 reads=192 detached=1 sd_reads=10 sd_after=1
WIFIFWTEST FW stage=8 size=643651 nvram=1728 uploaded=645379 verified=645379 addr=0025f93c token=fe4f01b0 loaded=1 running=1 ht=d0 ready=06 mailbox=00040008 protocol=1 stopped=1
WIFICTRLTEST CDC stage=4 tx=2 rx=3 events=0 stale=0 status=00000000 ver=1 mac=1 addr=dc:a6:32:e2:a4:96 len=32 raw=00000020 payload=32
WIFICTRLTEST VERSION wl0: Apr 15 2021 03:03:20 version 7.45.234 (4ca95bb CY) FWID 01-996384e2
Original SD boot restored.
```

原 SD MBR/system CRC32 `2d26bb8d` / `bff4c85f` 不变，FAT 可读写启动
恢复，`SDDMATEST PASS` 与 shared IRQ 回归通过。成功回复只证明控制通道
可通信与身份有效，不代表 CLM、扫描、关联或无线数据收发已支持。

随后补充 `bcmf_cdc_setvar()` 与 `bcmf_clm.c/.h`：SET ACK 无输出数据，
检查 command/ID/interface/set flag/status，允许 CDC buffer length 回显，
不把它当作 ACK 帧体长度。CLM 按 downloader v1 / type 2 / begin/end
分段确认，再查询 `clmload_status`，只在全部确认且状态为零时成功；失败
需重新启动固件会话，不重试部分 blob。主机模型覆盖 SET ACK 回显、错误
标志、段确认统计、首尾标志、状态失败/短回复和非法输入。真机 CLM 结果
单独记录；该接口不改变 country、不启动扫描或发送无线数据帧。

### 2026-12-18 BCM43455 CLM 下载验收

新增 `bcmf_clm.c/.h` 和独立 `--wifi-clm-test`，继承完整固件与身份查询
诊断。外部 CLM 为前面 manifest 中的 4733 字节 blob，按 downloader
v1/type 2/begin/end 标志分为七段，每段最多 768 字节，收到成功 CDC
SET 回复才计为 acknowledged；全部确认后要求 `clmload_status` 为零，
并查询非空且 NUL 终止的 `clmver`。不设置 country、不扫描、不关联，
不注册网络设备或发送无线数据帧。

首轮 `-a` 镜像 SHA-256：
`17a60f3761ef60f5b9e327868b137846ef554d6aad6f504382db23efaf241088`。
首段回复已经通过 SDPCM 帧检查，但 CDC 检查返回 `-EPROTO`，
`tx=3 rx=4 raw=00000314 payload=788 acknowledged=0`；未计作下载成功。
代码错误地要求回复回显请求 SET 位。核对 Linux v6.12 `bcdc.c` 和
NuttX `bcmf_cdc.c` 后，删除这一请求方向回显条件，继续校验 command/
request ID/interface/status 与完整帧边界。SET 无调用者输出，允许 ACK
回显 buffer length/数据；GET 输出长度仍受实际帧体和容量约束。
增加清除 SET 位的有效 ACK、错误命令/接口仍拒绝的模型回归，并在诊断中
打印回复 command/flags。首轮失败保持 watchdog，runner 检查 SD CRC
并恢复 FAT 启动；日志为 `/tmp/sinxos-rpi4b-wifi-clm-20261218-a.log` 和
`/tmp/sinxos-rpi4b-wifi-clm-run-20261218-a.log`。

另修正 SDIO 诊断结果中的 CIS 缓冲为八字节，与现有八字节输出和公共
主机信息一致，避免读取四字节数组之外的数据；新的 CIS 行为
`2004d002a6a92102`，此前后四字节输出不是可靠 CIS 测量。

复验命令见 `tests/README.md`，镜像 SHA-256：
`32b59d4fa721c408bfac67223e9a3019994f4013bdebfe38fdd555000dae9eae`。
日志 `/tmp/sinxos-rpi4b-wifi-clm-20261218-b.log` 和
`/tmp/sinxos-rpi4b-wifi-clm-run-20261218-b.log`：

```text
WIFICLMTEST PASS error=0
SDIOIRQTEST IRQ count=27028 waits=27028 reads=192 detached=1 sd_reads=10 sd_after=1
WIFIFWTEST FW stage=8 size=643651 nvram=1728 uploaded=645379 verified=645379 addr=0025f93c token=fe4f01b0 loaded=1 running=1 ht=d0 ready=06 mailbox=00040008 protocol=1 stopped=1
WIFICTRLTEST CDC stage=4 tx=11 rx=12 events=0 stale=0 status=00000000 ver=1 mac=1 addr=dc:a6:32:e2:a4:96 len=32 raw=00000100 payload=256 cmd=262 flags=000b0000
WIFICLMTEST CLM stage=3 size=4733 acknowledged=4733 chunks=7 status=00000000 complete=1 version=1
WIFICLMTEST VERSION API: 12.2 Data: Cypress.CYW43455 Compiler: 1.29.4 ClmImport: 1.36.3 Customization: v1 200520 Creation: 2021-04-15 02:48:59
Original SD boot restored.
```

原 SD MBR/system CRC32 仍为 `2d26bb8d` / `bff4c85f`。公共 wireless
ASAN/UBSAN、资源准备五项、RAM runner 31 项、MMC/shared IRQ、SDIO DTB
和构建隔离测试通过。独立 firmware/control/CLM 构建均默认关闭，禁止
QEMU 混用，不修改全局 `.config`。没有覆盖 SD 启动文件或保存 U-Boot
环境。编译只有原有 linker RWX LOAD segment warning。

此轮完成了固件启动、SDPCM/CDC 身份查询与 CLM 下载子项。下一依赖是
通用 CDC ioctl、BDC 数据帧/事件处理、扫描/关联和网络设备适配，之后
继续 SDIO DMA/function IRQ、蓝牙及其他板载接口。全硬件支持目标仍未完成。

### 2026-12-18 BCM43455 能力与事件掩码验收

新增原始 `bcmf_cdc_ioctl()`、BDC v2 编解码和有界大端事件解析，
独立 `--wifi-caps-test --sd-dma-test` 在 CLM 就绪后查询能力，
临时启用 LINK/SCAN_COMPLETE 两个位并要求写入、读回、恢复、再读回一致。
该镜像没有 radio UP、扫描或关联，事件数量为零。

镜像 SHA-256：
`877d06b95493f2cf24cd8efdeb13542facddda0089f035aa46259bd4dd281d2b`。
日志 `/tmp/sinxos-rpi4b-wifi-caps-20261218-a.log` 和
`/tmp/sinxos-rpi4b-wifi-caps-run-20261218-a.log`：

```text
WIFICAPSTEST PASS error=0
SDIOIRQTEST IRQ count=27150 waits=27150 reads=192 detached=1 sd_reads=10 sd_after=1
WIFIFWTEST FW stage=8 size=643651 nvram=1728 uploaded=645379 verified=645379 addr=0025f93c token=fe4f01b0 loaded=1 running=1 ht=d0 ready=06 mailbox=00040008 protocol=1 stopped=1
WIFICTRLTEST CDC stage=4 tx=20 rx=21 events=0 stale=0 status=00000000 ver=1 mac=1
WIFICAPSTEST CAPS stage=6 ioctl=2 channels=20 2g=11 5g=9 bands=6 country=US/0 mask_verified=1 mask_restored=1 events=0 last=0
Original SD boot restored.
```

`US/0` 是本轮固件返回的当前配置，保留原值，不能依据主机时区推断部署
地区并写入。原 SD CRC32 保持 `2d26bb8d` / `bff4c85f`，恢复 FAT 启动。
主机 BDC/事件测试覆盖长度、OUI/subtype、版本、padding、输出原子失败；
SDPCM 测试覆盖 data TX credit/priority、坏帧消费后继续和回调重入。
随后为扫描扩大控制缓冲至 8 KiB，新增大回复模型和被动扫描故障模型；
扩容后的实现须由扫描镜像单独验收。

### 2026-12-18 BCM43455 被动扫描：结果读取故障定位

新增 classic passive scan 与 `--wifi-scan-test`，只使用能力查询返回的
20 个合法信道，编码 ioctl v2 D11AC 20 MHz chanspec，scan_type=passive、
nprobes=0、passive dwell=60 ms，不设置 country、不关联、不发送数据帧。
必须要求真实事件26成功、完整 v109 结果解析和 DOWN/掩码/核心/SD 恢复。

首轮 `-a` 镜像 SHA-256：
`f455b81818285baec30999ade1a7283c3e9b108713ebdc19448beeaf489d7768`，
返回 `WIFISCANTEST FAIL error=-110`，CDC `tx=29 rx=31 events=2`，
核心停止和 shared IRQ/SD DMA 回归均成功。SCAN 详情原本位于错误返回之后，
因此缺失；修正为错误返回前打印，并增加迟到事件标志和首个事件锁存。
首轮日志 `/tmp/sinxos-rpi4b-wifi-scan-20261218-a.log` 和对应 `-run-` 日志
确认 watchdog 复位后原 SD 启动恢复、CRC 不变。

第二轮 `-b` 镜像 SHA-256：
`823333289ba844968180628c993d01d550493640d8b58d3dcde222e10dca8334`，
新增详情定位到结果读取，而不是事件等待：

```text
WIFISCANTEST SCAN stage=4 count=0 2g=0 5g=0 polls=112 event=1 late=0 status=0 reason=0 up=1 down=1 mask_restored=1 complete=0
```

GET_SCAN_RESULTS 的 8192 字节回复容量被错误地当作实际发送长度，
发送了 8220 字节的 SDPCM 控制帧，未收到对应 CDC 回复。
核对已保存的 Linux v6.12 `bcdc.c`，上游保留完整 CDC len 字段，
将含 CDC header 的发送长度限制为 `BRCMF_TX_IOCTL_MAX_MSG_SIZE`；
本机 Linux 6.8 `brcmfmac.ko` 同一函数可确认常量 `0x5ee`（1518）。
修正为回复容量与发送长度分开：GET 缩短零填充，真实输入加前缀超过
1502 字节直接拒绝。主机模型覆盖 8 KiB 回复/1530 字节 SDPCM 有效帧/
1536 字节块传输，以及真实输入上限，不放宽回复和结果边界。
此处仍为失败记录，修复须另行真机验收。

### 2026-12-18 BCM43455 被动扫描真机验收

修正 CDC 发送长度后第三轮 `-c` 通过。镜像 SHA-256：
`87eee37f4b4f328c74eb3c3c90bbd844c423673b2d0addb726b0673999d8f91d`。
日志 `/tmp/sinxos-rpi4b-wifi-scan-20261218-c.log` 和
`/tmp/sinxos-rpi4b-wifi-scan-run-20261218-c.log`：

```text
WIFISCANTEST PASS error=0
SDIOIRQTEST IRQ count=27752 waits=27752 reads=192 detached=1 sd_reads=10 sd_after=1
WIFIFWTEST FW stage=8 size=643651 nvram=1728 uploaded=645379 verified=645379 addr=0025f93c token=fe4f01b0 loaded=1 running=1 ht=d0 ready=06 mailbox=00040008 protocol=1 stopped=1
WIFICTRLTEST CDC stage=4 tx=29 rx=32 events=2 stale=0 status=00000000 ver=1 mac=1
WIFICAPSTEST CAPS stage=6 ioctl=2 channels=20 2g=11 5g=9 bands=6 country=US/0 mask_verified=1 mask_restored=1 events=2 last=26
WIFISCANTEST SCAN stage=5 count=16 2g=16 5g=0 polls=112 event=1 late=0 status=0 reason=0 up=1 down=1 mask_restored=1 complete=1
Original SD boot restored.
```

16 条是本轮有效 BSS 记录数量，环境变化时可增减，不打印 SSID，
也不能解释为 16 个物理 AP。本轮没有 5 GHz BSS，仍需已知双频 AP
验证 5 GHz 的实际发现；合法信道/双频能力查询通过不等于这个验收完成。
原 SD MBR/system CRC32 保持 `2d26bb8d` / `bff4c85f`，FAT 可读写启动
恢复。两轮失败也均恢复原 SD，没有覆盖启动文件或保存 U-Boot 环境。
无线主机 ASAN/UBSAN、MMC/shared IRQ 和构建隔离测试通过。

随后新增独立 `bcmf_station.c/.h`：显式 SSID/BSSID、开放/WPA2-PSK
控制、LINK/FWSUP_COMPLETED 和 BSSID/SSID 回复匹配、断链处理、
DISASSOC/DOWN/掩码/回调恢复。主机模型验证握手未完成不能成功，
身份不匹配拒绝、链接查询期间断链、其他 BSSCFG 事件、PMK 主机缓冲
清除和故障清理。ARM64 编译通过；station object 没有被 BSP 调用，
不能把扫描回归当作关联测试。
关联/网络设备、实际 WPA2 握手与无线数据收发仍待真机验收。
全硬件清单中的蓝牙、USB 设备类和其他接口继续保持各自待完成状态。

完成 station 参数边界检查和最终构建后，用实际交付镜像再次执行 `-d`
扫描回归。镜像 SHA-256：
`42618460bf9225b702625eddf7f518a8ec276499ccd0873083f99175a1b250de`。
日志 `/tmp/sinxos-rpi4b-wifi-scan-20261218-d.log` 和
`/tmp/sinxos-rpi4b-wifi-scan-run-20261218-d.log`，runner 正常退出：

```text
WIFISCANTEST PASS error=0
SDIOIRQTEST IRQ count=27752 waits=27752 reads=192 detached=1 sd_reads=10 sd_after=1
WIFISCANTEST SCAN stage=5 count=16 2g=16 5g=0 polls=112 event=1 late=0 status=0 reason=0 up=1 down=1 mask_restored=1 complete=1
Original SD boot restored.
```

原 SD CRC32 不变。最终 wireless ASAN/UBSAN、构建隔离和 ARM64 构建通过；
最终镜像仍只调用扫描路径，没有 station join 或无线数据 TX。

### 2026-12-18：WLAN 网卡、常驻 BSP 与重复启停失败

新增 `drivers/wireless/bcmf_netdev.c/.h`，将 station 和 SDPCM 接到本树
IPv4/ARP WLAN link type。独立工作队列串行执行 open/join/poll/TX/
leave/close，ifup/ifdown 异步发布期望状态。RX 回调只复制入队，返回
SDPCM 后才进入网络栈，避免回调中重入 CDC/TX。RX/TX 各 8 帧、最大
1518 字节，每批 32 次 poll；credit/flow 背压保留原帧，代数校验清除
快速 down/up 的旧会话/旧帧。状态区分 requested、UP、DOWN、closed 和
FAULT。BSP close 失败保留资源与看门狗，不自动重试未知关闭状态。

新增 `raspi4b_wifi.c/.h` 的显式注册入口。配置提供 SSID/认证和部署
country/revision，关联前核对现有固件的 12 字节 country 结构，不依据
时区或扫描列表推断，也不自动改变 country。尚无无线配置 ioctl；
用户未提供测试 AP，未发起关联或数据收发。

`raspi4b_sdio.c` 复用已验证的 HAL/初始化/清理顺序，常驻保存 host、
bus、chip、SDPCM、GPIO 和快照；互斥诊断及后台 WLAN 所有权。open
返回 acquired，失败且未获得所有权时，BSP close 不关闭其他会话。
初始化拒绝活动的蓝牙节点、低电平 WL_ON、已启用的 Function 和运行
中的 CR4。15 秒 watchdog 保护固件/CLM 上传与恢复。完整关闭验证
F2/CR4/窗口/FBR/CHIPCLKCSR/总线宽度/IOEx、IRQ 解除和 WL_ON 读回；
不恢复上传前的 RAM 内容，CPRMAN 保持启用，不声称其原时钟状态已恢复。

独立 `--wifi-runtime-test --sd-dma-test` 真机镜像编译并链接上述真实
网卡及 BSP，执行两轮无 RF 的固件/CLM open/close，不调用 UP/scan/join。
首轮镜像 SHA-256：
`c53a96008fd6426549751019efd8326fa8ddf89fad4301c00706a10034d392d2`。
失败镜像保留在
`_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/evidence/sinxos-rpi4b-runtime-a.img`。
原始串口日志 `/tmp/sinxos-rpi4b-wifi-runtime-20261218-a.log`，
runner 日志 `/tmp/sinxos-rpi4b-wifi-runtime-run-20261218-a.log`：

```text
Before MBR/system CRC32: 2d26bb8d bff4c85f
SDDMATEST PASS error=0 sector=0 bytes=512 first_word=0x1000b8fa irq=2 attached=1
WIFIRUNTIMETEST FAIL error=-110 stage=2 rounds=1 uploaded=0 verified=0 irq=0 waits=0 closed=1 cleanup=0
RuntimeError: UART timeout waiting for b'sinxos-rpi4b> '
```

`rounds=1` 表示第一轮已完成固件/CLM 初始化和完整关闭。第二轮在
stage2 的 SDIO 初始化区域超时；该版没有细分 init stage，不能据此
确定具体命令或认定根因已经解决。`uploaded=0` 和 IRQ 零值是第二轮，
不是第一轮没有上传。失败关闭仍报告 `closed=1 cleanup=0`，但旧诊断
随后退出 shell，看门狗已停止，runner 没有收到提示符，未能发送重启。
本轮只在 RAM 加载镜像，没有写 SD 启动文件或保存 U-Boot 环境；
原 SD 启动恢复和测试后的 CRC **尚未确认**。板上旧镜像需物理断电/
上电后才能继续检查，不把这轮标记 PASS。

随后准备了修正：仅在前次已验证关闭且没有其他诊断取得所有权时，
保留 IRQ 已解除的常驻 host；在重新枚举前、watchdog 已启动后执行
CCCR I/O reset。新增 init stage/status/response 输出用于继续定位。
失败但 `closed=true` 时保留 shell，使 runner 能报告 FAIL 并恢复 SD；
关闭不确定仍保持复位保护。新增两次所有权冲突拒绝和会话活跃期间/
关闭后 SD DMA 读回检查，期望 `conflicts=2 sd_reads=4`。
上述枚举修正、两轮启停和失败恢复 **仍需真机重验**。

第一版修正镜像 SHA-256（后续传输模块修正见下文）：
`0104a8031f1bf9bd437704bea5a3b4cadbb12ad1d4d16c58564d4e13f603a8a1`，
路径仍为
`_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img`。
ARM64 编译/链接通过，`nm` 确认 `bcmf_netdev_register`、worker、station、
`raspi4b_wifi_register` 和 runtime open/close 在实际 ELF 中。
wireless ASAN/UBSAN 全部通过，含真实 station 控制的 WLAN worker 模型、
country 每字节/终止符/revision、部分所有权和关闭失败模型。
构建隔离测试通过，缺少网络依赖、QEMU、scan/其他网络混用镜像被拒绝；
RAM runner 的 34 项单元测试通过，新增关闭成功但 FAIL 时仍恢复、关闭
不确定拒绝重启、缺少提示符不推断可恢复。日志分别为
`/tmp/sinxos-wireless-tests-20261218-final.log`、
`/tmp/sinxos-build-config-tests-20261218-runtime.log`、
`/tmp/sinxos-ram-recovery-unit-20261218-runtime.log` 和
`/tmp/sinxos-wifi-runtime-build-20261218-final.log`。

恢复后重验命令（仅用于已记录且已备份的测试板/SD 卡）：

```sh
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img \
  --serial-load --server 192.168.1.2 --client 192.168.1.10 \
  --port /dev/ttyUSB0 --log /tmp/sinxos-rpi4b-wifi-runtime-20261218-b.log \
  --expect 'WIFIRUNTIMETEST PASS error=0 stage=7 rounds=2' \
  --expect 'uploaded=645379 verified=645379' \
  --expect 'closed=1 cleanup=0 conflicts=2 sd_reads=4' \
  --expect 'SDDMATEST PASS' --restore-only-after 'closed=1 cleanup=0' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

serial-load 不设置网络参数；命令中的 server/client 是 runner 参数
校验所需的地址。首轮命令误填了未验证的 restored-expect，失败还未进入
该判断；上面已改为原 SD 镜像实际 shell 的 FAT 提示。
runtime 启停通过后仍需指定 AP 的开放/WPA2 握手、双频发现、实际
ARP/UDP、错误凭据、在途断链和长期压力。其他全硬件类别继续保持原
清单状态，网络设备链接或诊断通过不代表全硬件目标完成。

### 2026-12-18：直接常驻传输模型与看门狗关闭恢复

后续串口只读状态检查仍未收到 shell 提示符，日志
`/tmp/sinxos-rpi4b-recovery-check-20261218.log`。未重复加载镜像或发送
未知状态的重启请求，真机继续等待物理重新上电。

为直接验证生命周期，将常驻传输拆到
`bsp/arm64/raspi4b/src/raspi4b_wifi_transport.c`，通过新的
`raspi4b_sdio_hal.h` 共用 MMIO、I/O reset、F1、IRQ 和所有权接口。
诊断成功取得所有权时使先前的 WLAN host 快照失效；常驻传输拥有
自己的 watchdog file，保持 host/bus/chip/session/快照全部常驻。
诊断的协议和寄存器顺序不变，仍由原 `raspi4b_sdio.c` 执行。

`test_raspi4b_wifi_transport.c` 直接链接实际传输代码，HAL 和设备
用明确状态模型替代。模型要求已 selected 的卡在新一轮枚举前执行
CCCR I/O reset，用来检查修正顺序；这是测试假设，不能据此声称
真实板卡第二轮超时的根因已经确认。

ASAN/UBSAN 通过首次 open 的 49 个边界、复用 host 时 open 的 50 个
边界，以及 close 的 24 个边界（首次 open+close 合计 73）。失败前
允许 F1/FBR/clock/宽度/F2/核心和窗口已经部分修改，验证清理后恢复；
关闭失败保留所有权、IRQ/会话对象及文件，下一次 open 被拒绝，后续
close 不执行自动重试。另验证两轮会话、排他冲突、诊断使旧 host
失效、活跃会话/关闭后共享 SD 读取、共享 SD 失败不能记 PASS、
蓝牙活动/WL_ON 低/原 Function 活动/运行中核心/R5/ALP 超时/版本/
MAC/CLM 错误及 guard 重启失败隔离。

直接模型首次在第 73 个边界发现缺口：controller 已安全关闭并
STOP watchdog，但 `file_close` 失败后缺少重新启动保护。
本树 [file_close 实现](../libs/fs/vfs/fs_close.c) 在负返回值时保留
inode，已据此加入 WDIOC_START；成功则保持复位保护，启动失败则
保留 FAULT 和全部对象，要求外部复位，不声称自动复位一定可用。
失败传输的 host status/response 也在 close 之前保存，避免恢复
命令覆盖诊断字段。

正向模型输出：

```text
WLAN resident transport: 49 fresh / 50 reused / 73 total fault boundaries, two sessions, ownership, shared SD and quarantine tests passed
```

另外在 `/tmp/sinxos-wifi-transport-negative-controls-20261218/` 编译
两份隔离源副本：移除再次枚举前的 reset、移除文件关闭失败后的
watchdog 启动，两份均编译成功并被模型断言拒绝，退出码 `-6`。
正向源码和模型都通过，不能将编译错误当作有效反向验证。
完整无线模型、配置隔离与 ARM64 编译/链接通过；当前镜像 SHA-256：
`7e1953616e2113c3af71bde6b421be793b018daf48e8969962a00583d3db1a8d`。
路径仍为 `_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img`。
`nm` 确认独立传输 open/close、共享 IRQ release 和 WLAN worker 已进入
实际 ELF。前一版 `0104a803...` 镜像另保留为同目录
`evidence/sinxos-rpi4b-runtime-prefaultmodel.img`，失败镜像 `-a` 也保留。

本轮日志：
`/tmp/sinxos-wifi-transport-model-20261218-final.log`、
`/tmp/sinxos-wifi-transport-build-20261218-final.log`、
`/tmp/sinxos-wifi-transport-config-20261218.log`。真机两轮启停、失败
恢复、原 SD 启动/CRC 以及实际关联/联网仍未补齐；全硬件清单保持
“真机部分验证”，不以故障模型通过提升为完成。

### 2026-12-18：BCM2711 pinctrl 共同依赖

继续 I²C/SPI/PWM 前先增加公共
`drivers/pinctrl/bcm2711_pinctrl.c`，与 `bcm2711_gpio` 共用唯一控制器
对象、占用/保留位图和自旋锁。接口支持整组原状态核对及占用、raw
FSEL/pull、已知 latch 的预载、自动回滚、显式恢复和 FAULT 保留。
原始输出 latch 不能硬件读取，未知 latch 从不写入；INPUT/ALT 的
已知 latent latch 也要在恢复时还原，不能只比较最终 mux/pull。
完整契约、固定参考版本、来源及限制见
[pinctrl README](../drivers/pinctrl/README.md)。

新增 `raspi4b_pinctrl` BSP 适配只读 GPIO2–27，要求已验证且至少
`0xf4` 字节的 GPIO 映射。写回调固定返回 `-EPERM`，未开放板级申请、
复用、上下拉或输出；也不启用任何禁用 DTB 节点。GPIO 在已绑定
pinctrl、有占用/保留位图时拒绝重新初始化，避免错误 DTB 检查清掉
活动映射。后续可写 peripheral 适配须先核对 DTB、接线、时钟、归属
和停机条件；公共占用不能代替电气安全确认。

`./tests/gpio/run_tests.sh` 的 ASAN/UBSAN 验证实际公共驱动，共
383 个 MMIO 故障用例，包含组占用、bank/共享字段边界、复制 lease、
外部修改、部分生效写失败、自动回滚及失败后的隔离/显式恢复。BSP
模型验证映射范围、26 个 pin 读取、保留 pull 编码失败和写回调拒绝；
DTB 模型验证活动映射不被重新初始化清掉。另在
`/tmp/sinxos-pinctrl-negative-controls-20261218/` 编译三份隔离源码，
分别去掉自动回滚、latent latch 恢复和不确定状态的 FAULT 保留，
均编译成功并被断言拒绝
（退出 `-6`）。模型不模拟真实引脚负载或 GPIO IRQ。

`./tests/test_rpi4b_build_config.sh` 通过，覆盖只读入口/诊断配置隔离、
QEMU 拒绝、DTB/公共驱动依赖、SMP 拒绝。实际 ARM64 命令：

```sh
./scripts/build_rpi4b_cli.sh --pinctrl-test
```

镜像：
`_build/raspi4b-cli-pinctrl-test/sinxos-rpi4b.img`，SHA-256：
`dbc2df27cc6146d67d13649066140153b2f80c442b41b44ab190a1fd29de4b80`。
`nm` 确认只读 BSP、公共 pinctrl 与 GPIO 共同锁进入实际 ELF。
构建仍有现有的 RWX LOAD 段链接警告。日志：
`/tmp/sinxos-pinctrl-model-20261218.log`、
`/tmp/sinxos-pinctrl-build-20261218.log`、
`/tmp/sinxos-pinctrl-config-20261218.log`。

**尚未真机验收**。待已记录测试板重新上电、原 SD shell 恢复并核对
上次失败前 CRC 后，可通过现有 RAM runner 加载；不写启动分区或保存
U-Boot 环境。候选命令：

```sh
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-pinctrl-test/sinxos-rpi4b.img \
  --serial-load --server 192.168.1.2 --client 192.168.1.10 \
  --port /dev/ttyUSB0 --log /tmp/sinxos-rpi4b-pinctrl-20261218.log \
  --expect 'PINCTRLTEST PASS mode=hardware-readonly pins=26 error=0' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

须核对 26 行 raw function/pull（NONE=0、UP=1、DOWN=2）及已知控制台
引脚、恢复原 SD 启动并比较前后 CRC。即使该只读测试通过，输出、
引脚复用/上下拉电气行为、外设收发和 GPIO IRQ 仍不算完成。

补充：共享寄存器 RMW 读回发现相邻未占用字段变化时，不越权恢复
该邻字段；即使本组自动回滚成功也保留 FAULT。新增模型要求 owner
核实外部状态后显式恢复才能释放。已占用 pin 的 pull 若变成保留编码，
也按意外外部修改保留 FAULT。最新串口安全 echo 检查仍无提示符，
日志 `/tmp/sinxos-rpi4b-pinctrl-recovery-check-20261218.log`；没有再次
加载镜像或发送 reset，上次 WLAN 失败后的原 SD/CRC 仍待确认。

### 2026-12-18：I²C BSC 有界单消息核心

在真机等待恢复期间继续公共 I²C 依赖，使用固定 Apache NuttX commit
`6aa0d42834fc9ef61278eb396ad535ab3d4a67ea` 的 BCM2711 FIFO 逻辑作为
适配来源，保留 Apache-2.0 许可；来源文件、SHA-256、协议参考及
完整限制见 [I²C README](../drivers/i2c/README.md)。未直接引入其板级
引脚初始化、固定 150 MHz 假设或无界 semaphore 等待。

新增 `drivers/i2c/bcm2711_bsc.c/.h`，`CONFIG_BCM2711_BSC` 默认关闭；
初始化只读取已停、FIFO 空且无待处理状态的控制器。单条 7 位
STOP 读写采用显式父时钟、向上偶数分频、有限 FIFO 批量、总 deadline
和轮询预算，检查 NACK、CLKT、DONE/TA 不一致、短读及超额数据。
成功和失败都恢复原配置；活动读先保持 ENABLE 做 CLEAR/abort，TA
确认清除后再停机、精确 W1C 及恢复。失败证据在清理前保存，清理
不确定保留 FAULT、对象及资源，拒绝继续传输或解除；仅允许 owner
核实排他条件后的显式恢复，不自动重试外部事务。

ASAN/UBSAN 的实际核心模型通过 691 个 MMIO 故障用例，另覆盖
1/15/16/17/31/32/64/129 字节读写及再次调用、地址/频率边界、deadline、
停滞时间源、NACK/CLKT、短读/超额数据、活动读 abort 和 TA 卡住。
在 `/tmp/sinxos-i2c-negative-controls-20261218/` 分别移除自动清理、
abort 时的 ENABLE，两份均编译成功且被断言拒绝（`-6`）。模型不
模拟真实线电平、STOP 波形、clock-stretch 或外设内部状态。

独立 CMake 配置 `_build/raspi4b-i2c-core/sinxos.config` 为 CLI
defconfig 加 `CONFIG_BCM2711_BSC=y`。使用真实交叉工具链：

```sh
cmake -S . -B _build/raspi4b-i2c-core -G Ninja \
  -DSINXOS_TRUE_KERNEL_DEBUG=ON \
  -DSINXOS_CONFIG_FILE="$PWD/_build/raspi4b-i2c-core/sinxos.config" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build _build/raspi4b-i2c-core --target drivers
```

`drivers/libdrivers.a` 已编入 initialize/transfer/recover/uninitialize，
由 `nm` 核对；**未接入 BSP 调用或注册 OS I²C 总线**。配置隔离
测试通过默认关闭和不支持 SMP 的拒绝。日志：
`/tmp/sinxos-i2c-core-model-20261218.log`、
`/tmp/sinxos-i2c-core-build-20261218.log`、
`/tmp/sinxos-i2c-pinctrl-config-20261218.log`。

当前明确拒绝 combined/repeated START、10 位地址和零长度探测；
不得把两个 STOP 操作当作重复起始。后续须补 repeated START、
OS/板级 DTB/clock/pinctrl 适配和实际外设/逻辑分析仪验收。未启用
任何禁用节点、未扫描未知总线或改变未知接线；I²C 更新为“进行中”，
不能由公共模型与驱动库编译推断真实总线已受支持。

最后回归 `tests/firmware/run_tests.sh`、`tests/clock/run_tests.sh`、
`tests/wireless/run_tests.sh` 全部通过；常驻 WLAN 直接模型仍输出
`49 fresh / 50 reused / 73 total fault boundaries`，配置隔离通过。
按当前 GPIO 共同锁代码重新构建 WLAN runtime + SD DMA，镜像 SHA-256：
`e4a6afdeb7ba211efdefca53773756a2b3d9199d2be1b52eed972d5e4f05f837`，
路径仍为 `_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img`。
旧 `7e195361...` 镜像保留在同目录
`evidence/sinxos-rpi4b-runtime-prepinctrl.img`。`nm` 核对当前 ELF 中
常驻 open/close 和 WLAN 网卡注册入口；仍未再次加载到真机。
回归/构建日志：
`/tmp/sinxos-pinctrl-firmware-regression-20261218.log`、
`/tmp/sinxos-pinctrl-clock-regression-20261218.log`、
`/tmp/sinxos-pinctrl-wireless-regression-20261218.log`、
`/tmp/sinxos-pinctrl-wifi-runtime-build-20261218.log`。

### 2026-12-18：I²C 重复起始核心与 OS master

继续上节公共核心，新增 1–16 消息的 repeated START 组；所有非最终
消息必须为写，最终消息可读或写，同组保持频率一致，最后才发 STOP。
启动前不预载前缀，以 TA+TXW 识别有效写阶段；保留最后最多 16 字节
在有界的本地 IRQ/抢占屏蔽区间完成 FIFO/下一阶段寄存器入队。阶段
之间可改变地址，活动 DLEN 不按固定值读回。Sr 前后核对 TA/DONE，
错过 Sr 或无法区分的过快完成按失败处理；最终写阶段同样等待 TXW，
避免把仍属于前一阶段的 TXD 空间误用。DIV 最小值改为 4，确保非零
DEL 小于 DIV/2。完整来源、协议参考及限制见
[I²C README](../drivers/i2c/README.md)。这取代上节“当前拒绝 Sr”
的实现状态，原单消息验证记录保留。

新增 `drivers/i2c/bcm2711_bsc_master.c/.h`，使用本树真实
`i2c_master_s` 接口。默认相邻消息之间发 STOP，NOSTOP 才是 Sr，
兼容的 NOSTART 片段合并；负长度/未知 flags/不支持的协议拒绝。
全部 STOP 分组和时钟预检、合并片段的内存申请在首次 MMIO 前完成，
错误读只 scatter 实际收到的字节。多个 STOP 组在同一 mutex 内，
共用一次总 deadline；mutex 等待和硬件清理另有有限预算。
控制器 FAULT 保留资源，只有 owner 核实归属后的显式恢复才能继续；
mutex unlock 失败隔离整个对象，禁止其他 task 重试不确定 unlock。
destroy 失败保留对象，初始化失败但 identity 非空也不得直接复用。
通用 I2C_RESET 返回 ENOTSUP，尚无物理 bus-clear 能力。

验证：

- `./tests/i2c/run_tests.sh` 的 ASAN/UBSAN 核心通过 691 个单消息和
  1556 个 Sr MMIO 故障用例，另覆盖前缀 1/15/16/17/31/64/129 字节、
  读写尾段边界、16 消息链、两次调用、阶段地址/长度/数据/guard、
  两处 STOP 竞态、NACK/CLKT、DIV=2 拒绝/DIV=4 接纳、回调成对校验、
  deadline/停滞时间源、活动读 abort 和恢复失败隔离。
- OS adapter 直接复用实际 core/MMIO 模型，I2C_RESET 开/关 ABI 均通过；
  覆盖 STOP/NOSTOP/NOSTART、跨独立 STOP 组的全部预检、不同组变频、
  总 deadline、gather/部分 scatter、两处申请失败、mutex 各阶段
  失败及控制器 FAULT/恢复。模型核对运行期 MMIO 始终持有 mutex。
- `/tmp/sinxos-i2c-master-negative-controls-20261218/` 四份隔离源码
  分别误用 TXD、延迟分组预检、为每组刷新 deadline、错误时回填全部
  RX 数据；全部编译成功且被相应断言拒绝（`-6`）。Sr 正向模型按
  每 4 次 status read 推进一步字节，并可强制 STOP 竞态；该假设不
  能证明真机可满足时序，不模拟实际线电平或从设备。
- `./tests/test_rpi4b_build_config.sh` 通过，两个 gate 默认关闭，
  OS adapter 缺 core/ARM64/flat 或启用 SMP 均拒绝；未被其他构建
  选项意外启用。`CONFIG_BCM2711_BSC_MASTER` 的 Kconfig 选择 core，
  CMake 另做依赖核对，未增加板级可写入口。

独立 `_build/raspi4b-i2c-core/sinxos.config` 为 CLI defconfig 加
`CONFIG_BCM2711_BSC=y`、`CONFIG_BCM2711_BSC_MASTER=y`。真实 ARM64
驱动库编译通过；额外强制纳入 adapter 做完整链接：

```sh
env -u CPATH -u C_INCLUDE_PATH -u CPLUS_INCLUDE_PATH -u OBJC_INCLUDE_PATH \
  cmake -S . -B _build/raspi4b-i2c-core -G Ninja \
    -DSINXOS_TRUE_KERNEL_DEBUG=ON \
    -DSINXOS_CONFIG_FILE="$PWD/_build/raspi4b-i2c-core/sinxos.config" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_EXE_LINKER_FLAGS=-Wl,--undefined=bcm2711_bsc_master_initialize
env -u CPATH -u C_INCLUDE_PATH -u CPLUS_INCLUDE_PATH -u OBJC_INCLUDE_PATH \
  cmake --build _build/raspi4b-i2c-core --target sinxos-init -j 6
```

`nm` 核对 master 初始化/传输/恢复/解除和 `nxmutex_timedlock` 进入 ELF，
`nm -u` 无未解析符号。首次完整构建因主机 `C_INCLUDE_PATH` 引入
flutter-clang/glibc 头而失败，按现有 CLI 构建脚本的环境隔离方式重试
成功；仍有已有 RWX LOAD 段链接警告。**这个 CLI 基线 ELF 仅作链接
证据，未向真机加载，不能用于硬件验收。** 日志：

- `/tmp/sinxos-i2c-master-model-20261218.log`
- `/tmp/sinxos-i2c-master-config-20261218.log`
- `/tmp/sinxos-i2c-master-build-20261218.log`
- `/tmp/sinxos-i2c-master-link-20261218.log`
- `/tmp/sinxos-i2c-master-negative-controls-20261218/result.log`

尚无 BSP 总线资源接纳、设备节点或实际 OS 客户端，未启用禁用 DTB
节点、未扫描未知地址、未改未知 pin/时钟。下一步接入运行时 DTB、
稳定时钟和 pin lease，再以明确接线/从设备及逻辑分析仪验收真实
Sr/STOP、收发、clock-stretch 和错误恢复。I²C 仍是“进行中”。
测试板物理重新上电后的原 SD/CRC 恢复、WLAN 两轮启停和只读
pinctrl 仍待确认，本轮没有向串口发送 reset 或加载镜像。

### 2026-12-18：I²C 板级 DTB 资源校验与 GPIO 范围阻塞

新增 `raspi4b_i2c_resources.c/.h`，以纯函数解析直接 BSC0/1/3/4/5/6，
不访问 MMIO、不改变 DTB，也不初始化控制器、注册总线、启用 IRQ 或
申请 clock/pin。`CONFIG_RASPI4B_I2C_RESOURCES` 默认关闭，只依赖
DEVICE_TREE/LIBC_FDT；它本身不依赖 BSC 传输驱动或公共 pinctrl。
完整契约见 [I²C README](../drivers/i2c/README.md)。

校验内容包括板型、节点/全部祖先状态、直接 `/soc` 数值地址及范围、
同级已启用窗口冲突、GIC IRQ149/level-high、唯一 CPRMAN VPU clock20
绑定、GPIO provider 和合法 SDA/SCL 组合。支持旧式 `brcm,pins`/
`brcm,function`/`brcm,pull`，以及 generic GPIO 字符串、alt function
与 bias 配置；`brcm,pull` 的 DOWN=1/UP=2 转成 BCM2711 raw
DOWN=2/UP=1，未指定 pull 不伪造为 NONE。未知电气属性、继承配置和
不支持的拓扑明确拒绝。还核对已启用节点的各 pinctrl 状态、直接
GPIO consumer、GPIO hog 冲突；aliases/symbols/overlay 元数据不会
当作 GPIO consumer。其他 owner 明确的空 pin 列表是空状态，未解析
或畸形列表仍拒绝。输出只在全部成功后发布。

当前基础 DTB SHA-256：
`d3b18f9dee8b220255203ad1b1ac52e73d6cfec261f80bfab8eb1cf6ed4b74d3`，
路径 `_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb`。本轮发现并保留
两项会影响下一阶段的事实：

- GPIO `reg=<0x7e200000 0xb4>`，而当前 `raspi4b_pinctrl` 在访问
  BCM2711 pull 前要求映射至少 `0xf4`。因此**现有 pinctrl 入口
  无法接受这份基础 DTB**；之前构建的 `--pinctrl-test` 还不能直接
  作为可验收候选。需确认最终运行时 DTB，并为 pull 范围制定有明确
  地址/归属依据的处理。资源结果保留 `gpio_base/gpio_size` 原值，
  没有默默扩大映射、修改 DTB 或放宽 pinctrl 检查。
- 基础 PL011 的 pinctrl 包含 `bt_pins`，其 `brcm,pins="-"` 是待
  固件修补的占位值；另一些组明确为空。基础 DTB 与 disable-bt 等
  overlay 处理后的最终运行时 DTB不同。只在内存启用 I²C、却保留
  未解析的串口 pin 声明时，资源解析必须失败，不能为了主机正向测试
  静默忽略该 owner。

命令：

```sh
./tests/i2c/run_tests.sh \
  _build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb
./tests/test_rpi4b_build_config.sh
```

ASAN/UBSAN 的公共核心/OS adapter 回归仍通过 691 个单消息和 1556 个
Sr MMIO 故障用例。新板级部分独立 fixture 有 57 个用例，带上述基准
基础 DTB 共 75 个，覆盖六个直接控制器、15 组真实 pin 描述、provider/
状态/地址/IRQ/时钟/速率/pin 编码、冲突、重复/畸形字段、DTB 不变和
错误输出不变。基准文件先验证禁用总线拒绝，再验证未解析串口 owner
拒绝；合法绑定变体**仅在内存副本中**排除该串口 owner、选择 bus/pin
组，从未保存到磁盘、应用 overlay 到硬件或关闭真实控制台。它们只
核对解析实现，不证明真实最终 DTB 已接纳。

三份隔离源码分别去掉 pull 编码转换、引脚归属检查和 MMIO 窗口冲突
检查，全部编译成功且被相应断言拒绝（`-6`），位于
`/tmp/sinxos-i2c-resources-negative-controls-20261218/`。
配置隔离通过默认关闭、无关选项不启用、缺 DTB/LIBC_FDT 拒绝。

独立 `_build/raspi4b-i2c-core/sinxos.config` 再增加
`CONFIG_RASPI4B_I2C_RESOURCES=y`，按上节环境隔离方式构建；
链接 flags 为：
`-Wl,--undefined=bcm2711_bsc_master_initialize,--undefined=raspi4b_i2c_resources`。
真实 ARM64 完整 ELF 链接通过，`nm` 核对两个入口，`nm -u` 无未解析
符号；保留已有 RWX LOAD 段链接警告。该 ELF 仍为 CLI 基线的链接
证据，未生成真机部署候选或加载到测试板。日志：

- `/tmp/sinxos-i2c-resources-model-20261218.log`
- `/tmp/sinxos-i2c-resources-config-20261218.log`
- `/tmp/sinxos-i2c-resources-build-20261218.log`
- `/tmp/sinxos-i2c-resources-negative-controls-20261218/result.log`

这只是板级资源校验，**不授予实际 clock/pin/MMIO 归属，也不证明
父时钟稳定**。下一步须解决 GPIO pull 范围、保留控制台/firmware pin、
取得稳定父时钟及运行时 lease，然后才接入 OS master。muxed i2c0mux、
HDMI DDC、真实 Sr/STOP/clock-stretch/收发/故障恢复仍未验收；GPIO0/1
及 camera/firmware pin 的解析结果不构成访问授权。20 类硬件清单
继续保持进行中，未因资源测试通过而标为全支持。本轮没有操作串口，
上次失败后的原 SD/CRC、WLAN 两轮启停及测试板重新上电仍待确认。

### 2026-12-18：GPIO pull 完整窗口策略与只读候选重建

本节接续上节发现的 `0xb4`/`0xf4` 阻塞，描述新代码状态；上节旧
入口拒绝的记录保留为历史。新增 `raspi4b_gpio_window.c/.h` 纯策略，
只在 root 确认为 Pi 4B/BCM2711、唯一已启用固定 GPIO provider、
整个访问跨度位于单个无歧义 `/soc/ranges` 及 BSP 已有设备映射，
且直接同级 MMIO 没有未知重叠时接纳窗口。精确 `reg` 长度 `0xb4`
可依据 BCM2711 布局显式使用到 `0xf4`；其他短长度拒绝。只允许
同基址、精确 `0x1000` 的唯一已知 `brcm,bcm2835-gpiomem` 元数据
别名，当前 SinxOS 不注册独立 gpiomem 驱动。

保留 `declared_size=0xb4` 与 `access_size=0xf4` 两份来源信息，
不改 DTB、不新增物理映射、不访问 MMIO，也不授予 pin/clock
lease。BSP prepare 将经过校验的跨度发布到唯一 GPIO 对象，重复
调用要求 provenance 一致，来源变化返回 `-EUCLEAN`；已绑定
pinctrl、有 claimed/reserved pin 时拒绝重新准备/初始化。
板级 pinctrl 写回调继续固定 `-EPERM`。诊断增加：

```text
PINCTRLWINDOW base=... dtb=... access=... source=bcm2711|dtb alias=0|1
```

BCM2711 pull 布局依据仍为 [pinctrl README](../drivers/pinctrl/README.md)
中固定 SHA 的 Linux v6.12 源码，仅核对协议、未复制 GPL 实现；
本次官方 peripherals PDF 下载重定向后返回 HTTP 403，没有取得
手册原文，不作为本次新增核对证据。

```sh
./tests/gpio/run_tests.sh \
  _build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb
./tests/i2c/run_tests.sh \
  _build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb
./tests/test_rpi4b_build_config.sh
env -u CPATH -u C_INCLUDE_PATH -u CPLUS_INCLUDE_PATH -u OBJC_INCLUDE_PATH \
  ./scripts/build_rpi4b_cli.sh --pinctrl-test
```

ASAN/UBSAN 的公共 GPIO、383 个 pinctrl MMIO 故障模型和 BSP 只读
模型均通过；新增窗口/prepare 部分带基准基础 DTB 共 48 个用例，
覆盖完整尾部范围、仅尾部歧义/冲突、别名、DTB/失败输出不变、
来源变化和实际共享绑定。不读取物理 GPIO 寄存器；对基础文件的
错误变体只发生在主机内存副本中，源文件不变。三份隔离源码分别
绕过尾部范围、重叠和来源一致性检查，全部编译成功且被断言拒绝。
I²C 691 个单消息、1556 个 Sr 故障用例、OS 两种 ABI 和 75 个 DTB
用例回归通过；构建配置隔离通过。

独立只读候选：
`_build/raspi4b-cli-pinctrl-test/sinxos-rpi4b.img`，SHA-256：
`2e55cbb9d6002185dc743461d40d72ee5be66d5ac95b71adc9eb7a04639e0355`。
完整 ARM64 ELF 包含 window/prepare/snapshot 入口，`nm -u` 无未
解析符号；保留已有 RWX LOAD 段链接警告。尚未加载到测试板。
日志：

- `/tmp/sinxos-gpio-window-model-20261218.log`
- `/tmp/sinxos-gpio-window-negative-controls-20261218/result.log`
- `/tmp/sinxos-gpio-window-i2c-regression-20261218.log`
- `/tmp/sinxos-gpio-window-config-20261218.log`
- `/tmp/sinxos-gpio-window-build-20261218.log`
- `/tmp/sinxos-gpio-window-arm64-evidence-20261218.log`

### 2026-12-18：BSC 父时钟依赖的 VPU/PLL 语义修正

检查 I²C 所引用的 CPRMAN VPU clock20 时，发现原公共实现错误地
用普通 CM_ENABLE 位判断 VPU/core 状态。该时钟没有普通 ENABLE 位；
现按 ungated 报告，仍须验证 source/rate，通用 `enable_clock`
对 VPU 固定返回 `-EPERM` 且不访问其 MMIO，避免将普通门控/选源/
分频写入用于关键总线时钟。另修正 8 位 PLL channel divider 的零
编码为 256；CM 固定点 divider 为零时仍报告未知频率，不混淆两者。

依据固定 [Linux v6.12 时钟源](https://github.com/torvalds/linux/blob/v6.12/drivers/clk/bcm/clk-bcm2835.c)，
本地只读参考 `/tmp/sinxos-linux-clk-bcm2835-v6.12.c`，SHA-256：
`d184f016cfc3b0416bb8b8cd752d4225f8d2e6635062c01d296a63ab7b853747`。
仅核对布局/编码，无 GPL 实现复制。`./tests/clock/run_tests.sh`
通过 30 个 VPU mux/channel/gate 组合、oscillator/未知源/CM 零
分频边界、普通 UART 门控语义，以及原有 firmware/reset/DTB
用例。三份隔离源码恢复旧 VPU 使能判断、放开 VPU 写入及恢复
错误 PLL 零分频处理，均编译成功并被断言拒绝。

按上述环境隔离方式运行
`./scripts/build_rpi4b_cli.sh --pinctrl-test --firmware-test`，
生成额外候选
`_build/raspi4b-cli-pinctrl-test-firmware-test/sinxos-rpi4b.img`，
SHA-256：
`7d539cdb1c51b52172d24e0fc7ed765f66ecd64ed0aaaec79f0f2efb97d8b657`。
实际 ARM64 ELF 含 CPRMAN get/enable 与 GPIO window/prepare，
`nm -u` 无未解析符号；VPU 提前拒绝分支已反汇编核对。既有
firmware 时钟诊断仍只交叉验证 UART/EMMC2，不能替代 VPU 真机
采样。日志：

- `/tmp/sinxos-i2c-clock-prerequisite-model-20261218.log`
- `/tmp/sinxos-i2c-clock-prerequisite-negative-controls-20261218/result.log`
- `/tmp/sinxos-i2c-clock-prerequisite-build-20261218.log`

**未取得 BSC 所需的稳定父时钟契约或实际 pin lease，未注册总线，
未验收真实收发。** CPRMAN/firmware 的一次频率观察或能力上下限
查询本身不锁定未来频率；后续须明确采用受约束时钟还是经过论证的
保守频率上界，并验证错误恢复及真实 Sr/STOP/clock-stretch 波形。
通用 clock 改频/门控/恢复框架也仍待补齐。当前未向串口发送命令，
未重新加载镜像、覆盖启动卡或保存 U-Boot 环境。测试板物理恢复、
原 SD 的 `SD: FAT root mounted read-write` 与 CRC、WLAN 两轮启停，
随后只读 pinctrl 仍待确认；全硬件支持目标继续进行中。

### 2026-12-18：CPRMAN gate 事务及 SDIO 时钟接纳修正

继续检查时钟依赖，发现旧 `enable_clock` 在关闭 gate 上直接写
CTL/DIV，缺密码、屏障/读回和失败恢复；分频超出能力还会截断后
报告成功。现在改为常驻、首次零初始化且不可复制的 provider，
BSP 串行化调用。调用方仍须确认唯一映射、gate/停止 consumer 的
归属和父源可用，接口本身不授予 parent/firmware lease。
协议依据仍为上节固定 SHA 的 Linux v6.12 源，只核对布局/编码，
没有复制 GPL 实现。详细契约见 [时钟 README](../drivers/clock/README.md)。

新路径核对关闭且非 BUSY/KILL 状态，预检可表示分频，正确设置
fraction/MASH 与 GATE。所有写入携带 `0x5a` 密码，使用实际设备
屏障并核对读回；BUSY 通过有界轮询等待。每次跨寄存器操作间复核
CTL/DIV，未知字段变动拒绝覆盖。可选 gate ops 覆盖 CTL/DIV；
PLL 读取仍直接使用已验证映射，故障注入不声称覆盖 PLL 总线异常。
无法表示的 PLL 父源返回未知，不再饱和成较低且貌似合法的频率。

写前发布原关闭状态，失败尝试一次恢复：先清 ENABLE 等 BUSY
消失，再恢复 DIV/CTL。不使用 KILL、不修改 PLL。恢复失败保留
fault、映射和快照，阻止进一步启用、替换 ops 或重新初始化；
`raspi4b_clock_discover/initialize` 也不能清掉未恢复状态。
owner 确认独占和异常原因后才可显式 recover。成功启用仍保持
开启，不声称已实现成功会话归还或通用时钟租约。

已运行时钟不重调频，启用 API 对超请求上限返回 `-ERANGE`。
为正确保留现有 SDIO 行为，BSP selftest 和 resident WLAN
先只读核对时钟，已启用时沿用其有效基频，只在关闭时调用新启用
事务；例如已有 250 MHz 仍由 SDHCI 自己分频，无额外改频。

验证：

```sh
./tests/clock/run_tests.sh
./tests/wireless/run_tests.sh
./tests/sdio/run_tests.sh
./tests/test_rpi4b_build_config.sh
env -u CPATH -u C_INCLUDE_PATH -u CPLUS_INCLUDE_PATH -u OBJC_INCLUDE_PATH \
  ./scripts/build_rpi4b_cli.sh --pinctrl-test --firmware-test
```

ASAN/UBSAN 的 gate 模型通过 124 个故障/时钟用例（含 19 种寄存器
描述），另覆盖 BUSY 不起/不落、跨寄存器外部修改、上下限/MASH、
已有时钟和显式恢复；原 30 组 VPU/PLL 及 firmware/reset/DTB 测试
仍通过。普通内存数组继续仅测只读换算，不冒充密码/BUSY 设备。
四种隔离源码去掉密码、截断超范围分频、去掉停钟等待和错误清除
fault，全部编译成功且被断言拒绝。BSP 模型验证 DTB 重新发现不
清故障状态。WLAN 模型通过原 49 fresh/50 reused/73 total 边界，
增加 74 个冷时钟故障边界、两轮冷时钟启动及沿用 250 MHz 场景。
SDIO 资源模型通过。以上均不是电气或真机 gate 验收。
构建配置隔离回归也通过。

重建实际 ARM64 镜像，均 `nm -u` 无未解析符号，反汇编确认
`gate_barrier_direct` 为 `dsb sy`；保留已有 RWX LOAD 段警告：

- `_build/raspi4b-cli-pinctrl-test-firmware-test/sinxos-rpi4b.img`：
  `92d112ca2168e86001c0a995802ae8998aa936abcb8deb635f06231b98fdaff8`
- `_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img`：
  `59ba9729cadd8404fe387e9074b52cc4257a2fffeb4a414c4882fbc879917151`

第二份沿用已有构建目录配置/固件资源执行 `cmake --build`，随后
objcopy；未从 QEMU 配置生成，均尚未加载到板卡。证据：

- `/tmp/sinxos-cprman-gate-model-20261218.log`
- `/tmp/sinxos-cprman-gate-negative-controls-20261218/result.log`
- `/tmp/sinxos-cprman-gate-wireless-20261218.log`
- `/tmp/sinxos-cprman-gate-sdio-20261218.log`
- `/tmp/sinxos-cprman-gate-config-20261218.log`
- `/tmp/sinxos-cprman-gate-build-20261218.log`
- `/tmp/sinxos-cprman-gate-wifi-build-20261218.log`
- `/tmp/sinxos-cprman-gate-arm64-20261218.log`

本次只独占打开串口被动观察 3 秒，没有收到新 shell 提示符：
`/tmp/sinxos-cprman-gate-passive-uart-20261218.log`。没有发送任何
串口命令/复位或加载镜像；无输出不能证明断电、死机或恢复。
原 SD/CRC、WLAN 两轮启停和只读 pinctrl 仍待真机恢复后验收。
I²C 仍缺实际 parent/pin lease、总线注册和收发；后续须确定稳定
频率或经论证的频率上界契约，再接入板级运行时，全硬件目标未完成。

### 2026-12-18：BSC 条件性父频率上界与只读 core 范围观测

继续处理 BSC 时钟依赖，保留原固定父频率入口，新增 core 和 OS
master 的 `initialize_ceiling`。调用方须保证整个使用、失败和恢复
过程中 `0 < parent <= ceiling`，接口本身不取得或修改父时钟，
目前没有 BSP 运行调用。按 ceiling 向上取偶数 DIV，向上取整报告
`frequency_ceiling`，上界模式 `frequency_is_ceiling=true` 且
`actual_frequency=0`；避免把广告上界或某次采样称为实际固定频率。
父频率降低会使传输变慢，总 deadline 仍依赖独立时源；DEL 及完整
实际范围内的电气时序仍须验收。

固定核对 Raspberry Pi 下游提交
`fefecb86ee4660ce19924b2d36c61c8e5a9e883e` 的 VPU/CORE 最大频率
查询路径及 BSC 偶数分频/向上报告语义，仅核对协议和布局，没有复制
GPL 实现。固定来源与 SHA-256 见 [I²C README](../drivers/i2c/README.md)；
原始下载及来源清单留在 `/tmp/sinxos-bsc-clock-reference-20261218/`。
该下游策略不等于本板固件已承诺连续上界。

`firmware_clock_get_limits` 按 max/min/current/min/max 做五次有界
查询，拒绝零值、错误长度/ID、逐步失败、范围变化（`-EAGAIN`）、
倒置或配置值越界（`-ERANGE`），全部成功才发布输出。
`raspi4b_clock_bsc_observe` 在前后各采样一次 CPRMAN VPU/core，
要求源/频率有效且落入广告范围，拒绝早/迟 provider fault，
允许范围内动态变化。该观察无法检测 ABA，也没有持续时钟 lease。
`--firmware-test` 在旧 CLOCKTEST 后新增只读信息：

```text
CORECLOCKINFO error=0 min_hz=... max_hz=... configured_hz=... before_hz=... after_hz=... lease=none
```

失败时输出 `CORECLOCKINFO error=<errno> lease=none`。没有新增 PASS，
不改变旧 CLOCKTEST 所覆盖的 UART/EMMC2 只读检查定义，也不自动
接纳 I²C 总线、启用节点、改变 pin/clock 或扫描从设备。

验证：

- I²C 原 691 个单消息和 1556 个 Sr MMIO 故障用例仍通过；新增 30 组
  parent/request（19.2/54/250/500/600 MHz 及 UINT32_MAX 对五种请求），
  核对不可表示时无 MMIO、以乘积不等式检查向上报告、三消息 Sr 和恢复。
  OS I2C_RESET 开/关 ABI 均通过，包括上界入口和两消息 Sr。
  新 OS 用例原先算错 500 MHz/4050 的报告值且缺少 NOSTOP 标志，
  已修正测试输入/预期后完成全部回归，没有改变 STOP/Sr API 语义。
  板级 DTB 资源 75 个用例仍通过。
- 固件 limits 29 个新用例、board observe 24 个新用例通过，包括五步
  各处失败、动态范围、边界、64 位越界及失败输出不变。
  原 30 组 VPU/PLL 与 124 个 gate 故障/时钟用例仍通过。
- 五份隔离源码分别把 ceiling 当固定值、声称非零 actual、向下报告
  上界、忽略范围变化、忽略不一致范围，均编译成功且被断言拒绝。
- GPIO/pinctrl 383 个故障及 48 个窗口/准备模型、WLAN 全部模型
  （含 74 个冷时钟故障边界）、SDIO 资源、构建配置隔离通过。
  外部 BCM43455 资源脚本 5 个 unit 和 RAM runner 34 个 unit 通过；
  unit 输出的 restored/PASS 是桩行为，不能算本轮真机恢复证据。

实际 ARM64 固件/pinctrl、独立 I²C 和 WLAN runtime 三份 ELF 链接
通过，`nm -u` 均为空；I²C 链接强制纳入 fixed/ceiling 两种 master
入口及 board resources，固件候选包含 limits/observe，WLAN 包含
register/unregister/runtime_selftest。已有 RWX LOAD 段警告保留。
重建后的候选仍未上板：

| 产物 | SHA-256 |
| --- | --- |
| `_build/raspi4b-cli-pinctrl-test-firmware-test/sinxos-rpi4b.img` | `08e3bc7c7325e1c64f4b0cc5e94ee1ac424e36b7a4aa65fd3d11e071fa9c0fa4` |
| `_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img` | `be2f1a5a67e251ff06e3deaec60eacf627dfa74fc4897924475b85e208a11b90` |
| `_build/raspi4b-i2c-core/sinxos-init`（仅链接证据） | `745a1918a332d78e64a4a0e4ceb3244d54ae849eebdfee8d68efe48bd3576efe` |

日志前缀 `/tmp/sinxos-bsc-ceiling-`，日期后缀 `-20261218.log`：
`i2c-model`、`clock-model`、`gpio-model`、`wireless-model`、
`sdio`、`config`、`resource-units`、`ram-units`、`firmware-build`、
`i2c-arm64`、`wifi-arm64`、`link-evidence`；反向控制位于
`/tmp/sinxos-bsc-ceiling-negative-controls-20261218/result.log`。
这些 `/tmp` 文件是本机本次证据，代码和模型测试保存在仓库中。

本轮未重新加载真机，也没有新的 SD/CRC 恢复证据。仍按先前故障状态
等待确认原板重新上电：先恢复原 SD 启动、核对 CRC 和
`SD: FAT root mounted read-write`，再做 WLAN 两轮启停与只读
pinctrl/core 观测。后续实际 I²C 依赖仍为可验证的持续频率契约、
可写 pin lease、OS 总线/客户端和外设收发、Sr/STOP、电气与恢复验收。
20 类清单仍有大量未完成项，不把本轮模型/构建通过当作全硬件支持。

### 2026-12-18：I²C 资源生命周期、关闭顺序与故障保留

新增默认关闭的 `CONFIG_RASPI4B_I2C_BUS`，将实际
`raspi4b_i2c_resources`、BSC OS master 和公共 pinctrl 接在同一常驻、
不可复制的 session 中。platform acquire/release 是强制外部契约：
须提供控制器/firmware 的排他归属、已核实的接线与范围内电气/DEL
时序，以及整个操作、失败、恢复期间持续有效的非零父频率范围。
**本轮没有实现实际 platform clock provider，也没有启动调用**；
不得把固件范围观察包装成已取得连续时钟 lease。

初始化先做纯 DTB/MMIO/原始 pin/参数检查，再 acquire platform。
只读确认 BSC 已停并保存状态，核对请求分频可表示后才整组 claim pin、
按 DTB apply mux/pull，全部成功才发布 master facade。固定范围选择
fixed、可变范围选择 ceiling，未指定 pull 时保留显式原状态。
初始化不发送 I²C 事务，客户端频率不得超过 DTB 上限。
现有 BSP 只读写回调保持 EPERM；若固件已经设置正确的 mux/pull，
在明确归属后可以零写入接纳。需要修改配置时仍需实际可写 BSP policy。

关闭由 BSP 在所有客户端静默后执行，顺序为确认 BSC 停机并解除
master → 只读检查当前 pin 组 → 恢复/释放 pin → 释放 platform。
acquire 部分失败也进入反向清理。检测到外部 pin 变化、恢复失败、
mutex 解锁不确定或 provider release 失败时保留必要对象/映射/
lease 和 fault，阻止重新初始化与客户端继续使用。
owner 确认归属和故障原因后才能 `recover_close`，它只恢复关闭，
不重发事务或恢复客户端；mutex unlock 故障仍需外部 OS 恢复。
release 失败的 provider 必须维持仍在使用的资源保证，不能边失败
边撤销 clock/controller lease。非规范正返回值也按错误处理。

facade 的 I2C_SHUTDOWN 返回 EPERM，防止普通客户端单独解除底层
master 而绕过完整资源生命周期；I2C_RESET 仍返回 ENOTSUP，不冒充
物理 bus-clear。未注册 `/dev/i2c*`，未扫描地址或启用 DTB 节点。

公共 pinctrl 新增 `bcm2711_pinctrl_check`：共用 GPIO 锁下核对整组
当前 mux/pull 与已知输出状态对应电平，只读、错误保留占用，外部
状态不一致标记 FAULT。该采样不读取/推断隐藏 latch，也不替代持续
排他归属。正常 close 用它避免静默覆盖未知外部更改；显式恢复仍须
owner 先确认排他条件。

验证：

- `./tests/i2c/run_tests.sh _build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb`：
  原 691 个单消息、1556 个 Sr 故障及 75 个 DTB 资源用例通过。
  新生命周期直接链接实际 DTB/core/master/pinctrl，两种 I2C_RESET
  ABI 各通过 676 个跨资源故障用例，覆盖部分写、丢写、持续错误、
  mutex/provider 失败、初始化反向清理、关闭顺序、原寄存器/相邻
  pin 恢复、故障保留及重新初始化拒绝。
- 每种 ABI 的 106 个 mutex 隔离场景，先验证显式恢复拒绝且不释放
  必要资源，再丢弃整个独立模拟 OS/设备。这是无法软件解除的边界
  验证，不是自动复位实现或真机恢复证据。
- 另覆盖 disabled DTB、错误映射/原状态、未知输出 latch 拒绝、
  初始 ENABLE/TA 保持不动、固定/上界模式、DTB 未指定 pull、
  只读 provider 的拒绝/零写接纳、明确已知输出 latch 的恢复、
  外部 mux 更改、非规范 provider 正返回值及接口频率上限。
- GPIO suite 的原 383 个 pinctrl 故障和 48 个窗口/准备模型通过；
  新组检查覆盖 11 处读错、复制 lease、外部 mux/已知输出电平变化、
  保留占用和显式恢复。
- 五份隔离源码提前释放 platform、忽略 pin 变化、忽略 MMIO 绑定、
  忽略 BSC 关闭失败、强制 fixed 模式，均编译成功且被断言拒绝。
- 配置隔离、默认关闭、五种缺依赖及 QEMU/SMP 拒绝通过。
  新 adapter 三个公开入口强制纳入完整 ARM64 ELF，连同 DTB、
  fixed/ceiling master 及 pinctrl check/apply/release 均有实际符号，
  `nm -u` 为空。保留已有 RWX LOAD 段警告。

只作链接证据的 `_build/raspi4b-i2c-bus/sinxos-init` SHA-256：
`7c0409c99d22e80f9b9fa6d21692afb310c17636df81476cb7baddce1a73cc00`。
没有从该目录生成或加载真机镜像。日志：

- `/tmp/sinxos-i2c-lifecycle-model-20261218.log`
- `/tmp/sinxos-i2c-lifecycle-gpio-20261218.log`
- `/tmp/sinxos-i2c-lifecycle-config-20261218.log`
- `/tmp/sinxos-i2c-lifecycle-negative-controls-20261218/result.log`
- `/tmp/sinxos-i2c-lifecycle-arm64-20261218.log`
- `/tmp/sinxos-i2c-lifecycle-link-evidence-20261218.log`

同步修正集成计划中阶段 1/2 的旧“完成”表述为“真机部分验证”：
只读固件诊断、DMA 内存拷贝和 SD DMA 读路径不能代替完整时钟/
电源控制、DMA 调度/分散聚集、SD 写 DMA 和在途故障恢复。
20 类硬件清单保持原范围。I²C 仍缺实际 clock/provider 契约、
可写 BSP policy、启动/字符入口及指定外设的线电平、Sr/STOP、
收发/clock-stretch/恢复真机验收；原板 SD/CRC 与 WLAN 两轮启停
的恢复顺序和未验收状态保持不变。

### 2026-12-18：USB 多根端口 EP0 资源与显式 slot 关闭（未上板）

I²C 仍缺实际持续父时钟、电气/接线及可写 pin policy。没有把 firmware
广告 max 或瞬时 CPRMAN 采样升级为 platform lease，也没有启用总线。
本阶段继续推进已有活动 VL805 路径，为多设备及后续 Hub 子设备接入
补齐独立设备资源和关闭语义。

公共 `drivers/usb/xhci.*` 新增 caller 持有的
`xhci_device_open/close/control/update_ep0_packet`。每台直接连接根端口的
设备独占完整 1024 字节 Device Context 和 EP0 ring/index/cycle；同步
命令共享 controller input context。旧接口使用 controller 的
`default_device`，可与其他设备交替传输。所有调用由同一 owner 串行化，
不支持并发/异步请求；复制对象不能取得原 slot 归属。

新建和复用的整个 ring 先清零并 flush，再发布 Address Device，
保证未使用区域的旧 cycle 不会被硬件预取。初始化和打开设备前检查
CPU/bus DMA 区间重叠、64 KiB 环边界和完整地址宽度；数据不得覆盖
controller/其他设备 workspace 或失败 TD 保留的 DMA 区间。caller 仍
负责有效映射、未声明虚拟别名和缓存回调涉及的完整 cache line 归属。

关闭顺序是 Disable Slot 完成地址/slot/成功码核对 → 清除 DCBAA →
解除归属并清空 device 对象。失败或不完整 TD 保留数据 DMA span，
同一设备 EP0 停止复用，其他设备只有使用独立缓冲才可继续；成功关闭
该 slot 或确认控制器 Halted 后才能复用数据。命令超时、错误地址、
slot 或完成码隔离整个 command/input context，不能再次排队或继续
control。普通 close 不重发这些命令；只有成功停机后才允许重新初始化。
停机失败保留 controller、device、DMA 和运行状态。

新增 Evaluate Context 仅更新 EP0 包长，复制并保留输出 endpoint
context 的其余字段。全速设备初始包长由原先 64 改为 8，先取设备描述符
前 8 字节，核对合法 `bMaxPacketSize0`，更新后再取完整 18 字节且核对
相同头部；低速/高速/SS 的包长及 SS 指数字段分别严格检查。

板级 `--xhci-test` 保留主设备，再识别其他已连接根端口的描述符。新增
设备不发 SET_CONFIGURATION 或设备类请求，也不操作 Hub 子端口的电源/
复位；原主设备若为 USB 2.0 Hub，仍执行原有配置和 128 次状态读取。
之后逐一关闭额外 slot，再关闭主设备，最后停止 DMA/看门狗。新增输出：

```text
XHCITEST ROOT port=... slot=... speed=... ep0=... vid=... pid=...
XHCITEST SLOTS identified=N closed=N
```

进入诊断前若上次 controller 仍可能运行，直接返回 EBUSY，保持原对象
和 watchdog，不再清空全局状态。早期 DTB/resource 失败也不会借用
上次保存的 op_base 做调试 MMIO 或停机。

验证：

- `./tests/usb/run_tests.sh`，ASan/UBSan 与 `-Wall -Wextra -Werror`：
  原环回绕/Hub 模型通过；三个设备 1920 次交替控制传输，含不同
  数据长度、短包/status 与各环回绕；slot 关闭/复用和全速更新通过。
- 20 种命令故障，覆盖 Enable/Address/Evaluate/Disable/No-op 各自的
  完成地址错误、slot 错误、失败完成码及无完成。均保留必要状态、
  禁止再用 command ring、拒绝运行中 initialize；先验证停机失败
  保留，再确认 Halted、重新初始化并实际完成一轮 open/control/close。
  这是模拟控制器复位验证，不是真机故障恢复。
- 4 种 EP0 故障隔离及失败数据保留；另有 72 种初始 workspace
  CPU/bus 别名拒绝、新设备资源/地址宽度/重复端口/复制对象拒绝、
  初始化 ring 完整 flush 在 Address 前的回调顺序检查。
- 实际 BSP 源码直接编译，控制器 API 使用独立模型；16 个场景覆盖
  五个根端口、全速头部→更新→完整描述符、异常/变化/短描述符、
  close/stop 失败、watchdog 保留与二次进入拒绝。五根端口同时连接
  只属模型场景，不证明当前 Pi 4B 实际布线或连接情况。
- 十份隔离错误实现均编译成功且被断言拒绝：共用 EP0 ring、Disable
  完成前清 DCBAA、故障命令复用、忽略 DMA 别名、跳过 Evaluate、
  运行中重新初始化、丢弃失败数据、跳过完整 ring flush、抹掉 BSP
  恢复 guard、全速初始 64。
- 配置隔离测试通过；ARM64 `--xhci-test` 完整构建/链接，六个 BSP/
  新设备/关闭符号均存在，`nm -u` 为空。仍有已有 RWX LOAD 段警告。

候选 `_build/raspi4b-cli-pcie-test-bringup-xhci/sinxos-rpi4b.img` SHA-256：
`105f64ca6f98845084f6398b7e6165889a2675f5f63e1607be598ad61c648349`。
对应 ELF SHA-256：
`938aad60b2c0a60d3be7c5203fe86eabdb47e0c66aa7358398f4e2610a0f3de2`。
参考来源/固定 commit 和哈希见 `drivers/usb/README.md`。日志：

- `/tmp/sinxos-xhci-multidevice-model-20261218.log`
- `/tmp/sinxos-xhci-multidevice-config-20261218.log`
- `/tmp/sinxos-xhci-multidevice-negative-controls-20261218/result.json`
- `/tmp/sinxos-xhci-multidevice-arm64-20261218.log`
- `/tmp/sinxos-xhci-multidevice-link-evidence-20261218.log`

本阶段未发送串口命令、加载镜像或访问 SD 启动文件，没有新增真机恢复/
枚举证据。仍先待确认恢复原 SD 启动及 CRC、WLAN 两轮启停和只读
pinctrl/core 核对，再安排 USB RAM 诊断。USB 真机要求原 Hub 标志、
已知根设备身份、`identified=closed`、`stopped=1` 和原 SD/CRC 恢复。
Hub 子设备路由/TT、bulk/interrupt endpoint、设备类、USB IRQ/热插拔、
USB-C/OTG 和完整 USB 3 支持均未完成；20 类清单保持完整范围。

### 2026-12-18：USB 2.0 Hub 子设备与端口恢复（未上板）

在上一阶段独立设备资源之上新增 `xhci_device_configure_hub` 和
`xhci_device_open_child`。Configure Endpoint 仅 Add Slot Context，
保留输出 EP0 状态，成功后发布 Hub 属性；子设备具有独立 context/
ring、父 Hub、真实端口、五个 route nibble 和最近 HS TT 信息。
USB 2.0 端口大于 15 时 route nibble 饱和为 15，TT 保留真实端口；
FS/LS 经 FS Hub 继承上游 TT。FS Hub 自己的硬件 MTT 清零，软件
保留上游 TT 模式。重复绑定端口、非法父子速度/层级、复制对象及
故障祖先分支被拒绝；后代未关闭时父 Hub close 返回 EBUSY。
失败 Address 仍保留父子资源归属，确认 Halted 才可整体退休。
这包括基础 SS 路由模型，不构成 USB 3 Hub 类协议支持。

公共 `usb_hub_port_power/disable/reset` 使用 USB 2.0 类请求，
要求独占测试端口。复位不自动上电：先要求已供电/连接健康，100 ms
去抖，清旧变化位并读回，SET_PORT_RESET，等待新的 C_RESET、
ENABLE 和 RESET=0，清完成位，再至少等待 10 ms recovery 并核对
连接/速度。清旧 C_RESET 也必须读回，防止清除和 RESET 都丢写时
把旧完成误判为新成功。不使用软件 CLEAR_PORT_RESET。
时间预算包含 control 回调耗时，时钟失败/倒退/冻结均有界退出；
失败不自动重试事务，输出只在成功发布。

power 请求 ACK 只是逻辑请求结果，不能证明 VBUS 电气状态。ganged
Hub 每端口仍有独立逻辑 PORT_POWER 位；本阶段逐端口保存/恢复这些
位，不假设它们必须相同，也没有测量物理 VBUS。

独立 `--xhci-hub-test` 默认关闭，依赖原 xHCI/PCIe/watchdog 诊断，
与 QEMU/SMP/non-flat/无 cache 构建不兼容。原 `--xhci-test` 保持
仅操作根设备和读取 Hub 状态的范围。新诊断：

1. 配置主 USB 2.0 Hub 的默认 alternate 0，然后配置 xHC 的 Hub Slot。
   即使 device protocol=2，也保持 single-TT；multi-TT 需要额外
   SET_INTERFACE，本诊断不选择。
2. 限最多四个 Hub 测试端口，完整采集原逻辑电源状态，再对原关闭
   端口上电并等待 power-good + 100 ms。请求前记录 attempted，
   包括“写已生效但返回失败”的恢复边界。
3. 逐端口去抖/复位、打开独立子 slot，以 8 字节头→包长更新→
   完整描述符识别 FS/LS/HS 设备。不 SET_CONFIGURATION 子设备、
   不发设备类请求，也不递归子 Hub。
4. 逆序关闭子 slot，禁用所有尝试复位的端口并读回，再恢复原逻辑
   PORT_POWER 并核对电源/过流/启用/复位状态，然后关闭根 slot，
   确认 Halted 并停止 watchdog。清理失败只报告一次，不盲目重试。

端口清理错误单独记录 `hub_cleanup_error`，不会被 DMA 停止成功掩盖。
子 slot 关闭失败时不继续 disable/power 操作。Halt 失败返回 EUCLEAN，
保留所有必要对象、DMA、运行状态和 watchdog；二次诊断返回 EBUSY
且不访问 MMIO 或抹掉恢复信息。新增输出：

```text
XHCITEST CHILD hub=... port=... slot=... route=... speed=... ep0=... tt=... vid=... pid=...
XHCITEST CHILDREN count=... power_before=... power_added=... reset=... disabled=... cleanup=... cleanup_error=...
XHCITEST SLOTS identified=N closed=N
```

验证及边界：

- `./tests/usb/run_tests.sh`，ASan/UBSan、`-Wall -Wextra -Werror`。
  沿用全部根设备/环/DMA 模型；新增多层 route/最近和继承 TT/MTT、
  五跳上限、父先关拒绝、8 种 Configure Hub/child Address 命令
  故障与故障父分支隔离。
- 端口库 27 个状态/时间场景及完整正常流程 23 个 transfer 点的
  4 类故障，共 92 个注入：写前/写后错误、正返回、错误长度。
  包括旧完成清除丢写、已经启用的端口 RESET 丢写、断连、过流、
  挂起、时钟/超时与 recovery。结果失败保持未发布。
- 直接编译真实 BSP 和 Hub 库，控制器/端口为独立模型；23 场景
  覆盖混合速度、0/3/4 子设备、默认 single-TT、上电写后失败、
  复位丢写/卡住、Address、短/变化描述符、EP0 超时、slot close、
  port disable、电源恢复/读回/最终过流、clock frequency=0、
  Halt 双故障及二次进入不改对象。检查 child→disable→power→parent
  顺序，失败 TD 的共享 buffer 在 child slot 关闭前不得复用。
- 13 份隔离错误实现都先编译成功、再被断言拒绝：丢 route 层级、
  丢继承 TT、FS Hub 保留硬件 MTT、父先关、忽略故障祖先、跳过去抖、
  跳过旧完成清除/读回、缩短 recovery、默认误选 multi-TT、跳过
  child Disable Slot、忘记失败 power 尝试、跳过最终电源读回。
- 配置隔离和真实 CMake 缺依赖/受限模式拒绝测试通过。两种 ARM64
  镜像均构建并链接，`nm -u` 为空；Hub ELF 含两个新 xHCI API、
  三个 Hub port API 和独立子工作区，原根端口 ELF 没有子工作区。
  仍有已有 RWX LOAD 段警告。

构建：

```sh
./scripts/build_rpi4b_cli.sh --xhci-test
./scripts/build_rpi4b_cli.sh --xhci-hub-test
```

候选 `_build/raspi4b-cli-pcie-test-bringup-xhci-hub/sinxos-rpi4b.img`
SHA-256：
`9495aeab3d2efd5cca78f4ec31fefe792610ef58037d230f1a81b1b85bb5affa`；
对应 ELF：
`52c192f0c639356e2e4ba57791e548869016e660a572a8f66a24c7fa801c8b91`。
本轮根端口候选 IMG：
`2fbbfbe756a62c45f6d9d996d3f99c7fdd939f29ae315b0de96e38c870d690fc`，
ELF：
`e1e8842c554b7e621a01c101dfe275c0c7b025321e3e414ff0f1771104dea1c8`。
来源/许可及固定参考哈希见 `drivers/usb/README.md`。本地证据：

- `/tmp/sinxos-usb-hub-children-tests-20261218.log`
- `/tmp/sinxos-usb-hub-children-config-20261218.log`
- `/tmp/sinxos-usb-hub-children-negative-controls-20261218/result.json`
- `/tmp/sinxos-usb-hub-children-arm64-20261218.log`
- `/tmp/sinxos-usb-hub-children-base-arm64-20261218.log`
- `/tmp/sinxos-usb-hub-children-link-evidence-20261218.log`

本轮没有发送串口字节、加载镜像、覆盖 SD 或更改 U-Boot 环境。尚无
板卡已重新上电/恢复的确认，先验收原 SD/CRC、WLAN 两轮启停、只读
pinctrl/core，再安排新 USB RAM 诊断。只连接已确定型号的测试外设，
因为 Hub reset 会改变连接设备状态。真机应逐个核对连接端口、速度、
route/TT 和 VID/PID；要求 `identified=closed`、
`cleanup=1 cleanup_error=0`、`stopped=1`，再恢复原 SD 启动并比较
CRC。没有这些证据不能升级清单状态。

下游真实设备、bulk/interrupt endpoint、键盘/存储等设备类、IRQ、
热插拔、USB-C/OTG 和完整 USB 3 仍待完成。下一步先补通用 endpoint
和传输生命周期，再接指定键盘/存储类；其他 19 类硬件仍按原清单
依赖推进，全硬件目标未完成。

### 2026-12-18：FS/HS bulk endpoint 生命周期（仅公共核心，未上板）

Hub 阶段之后继续补齐存储类所需的传输基础。新增
`xhci_bulk_open/transfer`，当前只支持 FS/HS、单 owner 同步调用、
无 streams；未添加板级 bulk 诊断或设备类。每个 endpoint 由 caller
持有独立传输环、索引/cycle、DCI、设备归属和失败数据 span。DCI
按真实 endpoint 地址/方向计算，重复或复制对象不能取得原归属。
FS bulk 包长限 8/16/32/64，HS 限 512；拒绝 LS 和 SS。

打开时先验证 DMA 环完整范围/地址宽度/64 KiB 边界及所有已登记工作区
和保留数据的 CPU/bus 别名，然后绑定对象，清零并完整 flush ring，
最后用 Configure Endpoint Add Slot + 该 DCI。保留 EP0 和原 Slot
Context 的 Hub/route/TT，Context Entries 保持最高有效 DCI；命令
失败保留 endpoint/ring，整个 command context 隔离到成功停机。

bulk endpoint 必须在 USB SET_CONFIGURATION 之前准备；只有标准
SET_CONFIGURATION(nonzero) 的完整 EP0 status 成功后才记为已配置、
开放 bulk 数据。失败时不能假设设备已配置，也不能用 prepared ring
传数据。有 bulk endpoint 时不允许再次配置、SET_INTERFACE 或独立
CLEAR/SET_FEATURE(ENDPOINT_HALT)，因为这些请求会改变设备 endpoint/
toggle，而本阶段尚无配套 xHC reset/dequeue/drop 生命周期。有已绑定
子设备的 Hub 也禁止改配置/alternate。

每次一个 Normal TRB，长度 0..65536，不跨 64 KiB bus 边界；不自动
拆大请求或追加 OUT ZLP，调用者按设备协议显式提交。IN short packet
返回实际计数；OUT short、错误 TRB/slot/DCI、Event Data 标志、残余
长度或完成码错误、STALL 和超时均使该 endpoint 停止复用并保留数据
映射。同设备其他 endpoint 可继续使用独立 buffer；所有新 endpoint/
device 工作区和 EP0 也不能覆盖失败 span。只有成功 Disable Slot 或
确认 Halted 才清空 caller endpoint 并归还映射，失败 close/stop 保留。
暂不支持独立 endpoint 关闭或恢复；不是通过重发失败 TD 模拟恢复。

验证：

- 原全部 USB/Hub 模型通过，ASan/UBSan 和编译警告视为错误。
- 两台 FS/HS 根设备、四个 endpoint 共 1028 次交替传输；0/1/63/
  512/65536 字节、IN short、环回绕、DCI 31 与低 DCI 的 Context
  Entries、cache 回调及完整 ring flush。另验证 HS multi-TT Hub
  后 FS child 的 route/TT 保留和故障父分支拒绝。
- 10 类 transfer 故障：错误地址/slot/DCI、STALL、错误完成码、
  SUCCESS 带残余、OUT short、残余超长、无完成、Event Data 标志。
  全部隔离失败 endpoint，检查其他 endpoint 继续且不能复用失败
  数据，EP0 和新工作区 CPU/bus 别名也被拒绝。
- 8 类 xHC Configure Endpoint 故障：首/第二 endpoint 各自注入错误
  地址/slot/完成码/无完成。4 类 USB SET_CONFIGURATION EP0 故障
  不发布已配置状态。Disable Slot 与 Halt 失败均保持 caller endpoint；
  之后确认 Halted 才统一清空对象。
- 地址/FS/HS 包长/复制对象、未配置提交、64 KiB/溢出/32 位范围、
  工作区别名、重复 endpoint，以及未配对配置/alternate/clear halt
  请求拒绝。13 份错误实现全部编译成功并被断言拒绝。
- 根/Hub 两种 ARM64 镜像重新构建、`xhci_bulk_open/transfer` 符号
  已链接、无未定义符号。BSP 仍未调用 bulk API；已有 RWX LOAD
  警告保留。配置脚本未变，沿用前一阶段已通过的隔离测试。

核对 Intel xHCI Revision 1.2（May 2019）的配置/Slot/Endpoint/
Normal TRB 规则，使用既有 xHCI 1.0 字段；来源哈希见 USB README。
本地日志：

- `/tmp/sinxos-usb-bulk-tests-20261218.log`
- `/tmp/sinxos-usb-bulk-negative-controls-20261218/result.json`
- `/tmp/sinxos-usb-bulk-base-arm64-20261218.log`
- `/tmp/sinxos-usb-bulk-hub-arm64-20261218.log`
- `/tmp/sinxos-usb-bulk-link-evidence-20261218.log`

最新根端口候选 IMG/ELF SHA-256：
`cfd3c27dbc66818d432c527806c5cc3a0f26f66b6405cd2b8d1245164b2a3a51` /
`506bd5a0f122f617c3ee6ca9c0d99e6f73c37557e67e224f303facace9e16e1c`。
最新 Hub 候选 IMG/ELF：
`058bf4be6d924f97f29da1bb6172de03a62365a0d68e0f3dce970d0cff5fa99d` /
`edccf91bc6145f4c55834cb234bcf1d8620e4e34ea941a9659da310a33b2327a`。
这些镜像仍只运行各自已有诊断，不会自动选择外设配置或发送 bulk。
本轮未发送串口字节、加载镜像或访问 SD 启动文件；真机恢复前置及
20 类清单保持不变。

接下来需要严格的配置/接口/endpoint 描述符选择、存储类 BOT/SCSI
只读事务与故障恢复、专用 BSP 测试及指定设备真机验收；键盘还需
interrupt endpoint 和 HID。bulk 公共核心、模型和符号存在均不能算
存储或键盘已支持，USB/全硬件目标均未完成。

### 2026-12-18：FS/HS bulk pipe 显式恢复（仅公共核心，未上板）

存储类的错误恢复需要同时同步 host/device DATA0、处理 TT 以及退役
失败 TD。新增 `xhci_bulk_reset(endpoint, scratch)`，由单一 owner
显式调用，不自动重试传输或类请求，尚未接入 BSP 或存储设备类。
独立 EP0 scratch 至少两字节，拒绝与控制器/任意设备工作区及失败
DMA span 的 CPU/bus 别名、地址溢出、无 AC64 时的高地址及跨 64 KiB。

恢复严格按硬件状态推进：

1. Running 发 Stop Endpoint，Halted 发 Reset Endpoint（TSP=0），
   Stopped 可继续；Disabled/Error/非法状态不发恢复命令并隔离设备。
2. 核对 Stopped，Configure Endpoint Drop-only，再读回 Disabled。
   旧 ring 在确认 Drop 成功之前不改写；保留 Slot/route/TT 和其他
   endpoint，Context Entries 取剩余最高 DCI。
3. 经 TT 的设备先向最近 HS Hub 发 CLEAR_TT_BUFFER，使用硬件输出
   Slot Context 的真实 USB 地址，不能用 slot ID 替代。multi-TT
   使用真实端口，single-TT 固定 index=1；经 FS Hub 仍指向上游 HS TT。
4. 设备 CLEAR_FEATURE(ENDPOINT_HALT)，GET_STATUS 必须返回完整的
   两个零字节，短读、仍 halt 或保留位非零均失败。
5. 此时才清零并完整 flush ring、初始化 producer cycle，再 Add-only，
   核对 Running 后才释放失败数据 span。Drop/Add 重置 host DATA0，
   与 USB clear halt 的 device DATA0 配对；不直接重放失败 TD。

恢复阶段失败保留 ring、对象及数据，隔离该设备及后代路径，后续 reset
和传输均拒绝，直到成功关闭 slot 或确认控制器 Halted。命令完成地址、
slot、完成码或输出状态无法确认时隔离整个 command context；USB 请求
失败不阻止独立根设备使用其他 DMA buffer。GET_STATUS 的 EP0 失败还
保留 scratch，Disable Slot/Halt 失败不释放。pipe reset 不构成 MSC
BOT reset recovery，类协议仍需单独协调。

验证结果：

- 完整 USB suite 在 ASan/UBSan 和编译警告视为错误下通过。24 次成功
  恢复、4680 次恢复后 TD（每条 ring 两次回绕），覆盖 FS/HS、IN/OUT、
  健康/未完成 Running、Halted、Stopped，single/multi-TT、直接及经
  FS Hub 继承 TT。同设备另一 endpoint 的 context/ring/对象及其他
  根设备保持不变。模型故意使 USB 地址不同于 slot，避免错误实现蒙混通过。
- 191 个恢复阶段故障，包括命令/控制请求错误、超时、错误地址/slot、
  成功完成但状态未更新、clear 丢写、status 保留位和短读；24 个
  预检/状态/TT 拒绝。每个阶段故障后再注入 Disable Slot 和 Halt 失败，
  保留所有对象/DMA，确认 Halted 后才释放。
- 22 份隔离错误实现均先编译成功、再被断言拒绝，含跳过 Stop/Reset、
  错 DCI、Drop 前覆写、缺 Drop、TT 用 slot/错端口/错父 Hub/缺清理、
  缺 USB clear/完整 status、提前释放、缺失败隔离和错误 Context Entries。
- 根/Hub 两种 ARM64 镜像重新构建，ELF 均含 `xhci_bulk_reset`，
  `nm -u` 为空。既有 RWX LOAD 链接告警仍在，不据此宣称已解决。

证据位于：

- `/tmp/sinxos-usb-bulk-reset-tests-20261218.log`
- `/tmp/sinxos-usb-bulk-reset-negative-controls-20261218/result.json`
- 同目录 `source-sha256.json`、各变体源码及编译/运行日志
- `/tmp/sinxos-usb-bulk-reset-base-arm64-20261218.log`
- `/tmp/sinxos-usb-bulk-reset-hub-arm64-20261218.log`
- `/tmp/sinxos-usb-bulk-reset-link-evidence-20261218.log`

根镜像 638976 字节、SHA-256
`970726519f7a5638bfd56455f9cde629bebb769f85b7afe17120ae72274bf67e`、
CRC32 `b6145155`；Hub 镜像 671744 字节、SHA-256
`a36fd24469e3b776a21a1bad3b18ae92cf44adf9f3bc8e806f06927211501124`、
CRC32 `67af2f6c`。它们只运行既有诊断，不会调用新 bulk/reset API。
规范依据为同一 Intel xHCI Revision 1.2 的 4.6.6/4.6.8/4.6.9，以及
USB 2.0 11.24.2.3；来源/哈希见 USB README，独立 Apache 实现。

本轮没有串口、TFTP、镜像加载或 SD 操作；WLAN 失败后的原 SD/CRC
恢复仍无新增确认。恢复后仍按原 SD/CRC→WLAN 两轮启停→只读
pinctrl/core→USB RAM 诊断顺序。下一步推进严格配置/接口选择及
BOT/SCSI 只读事务和类层恢复，再增加显式 BSP 诊断。设备类、bulk
真机、interrupt/isochronous、IRQ/热插拔、USB-C/OTG、完整 USB 3
和其余板载硬件仍未完成，20 类清单保持完整目标。

### 2026-12-18：USB 完整配置读取与两 bulk pipe 选择（未接 BSP、未上板）

新增公共 `usb_config.c/.h`，随 `CONFIG_XHCI` 编译；不依赖具体
controller 对象。`usb_config_read_bulk` 对 caller 选定的 descriptor
index 先读 9 字节配置头，再按 wTotalLength 读取完整集合，要求准确
长度和头部逐字节一致，只发 GET_DESCRIPTOR、不重试或自动遍历配置。
caller 先从已验证设备描述符确认 bNumConfigurations；callback 负责
DMA buffer 与 CPU 结果的拷贝，不能把库栈内存直接当 DMA。已有完整
不可变集合可调用 `usb_config_select_bulk`，结果只在成功时发布。

当前选择范围：FS/HS，最多 4096 字节，指定 class/subclass/protocol，
alternate 0 且恰好一条 bulk IN 和一条 bulk OUT。支持稀疏 interface
number、交错 alternate、同 interface 跨 alternate 地址复用、未知
class/vendor 描述符及标准描述符扩展。完整 walk 校验每段长度、配置
头/interface 数、每个 interface 的 default 0、重复的接口/alternate、
各 alternate 的 endpoint 数/重复地址、跨 interface endpoint 归属，
control direction 按 USB 忽略。bulk 包长按 FS/HS 校验；不解释未选
class 的私有内容或 periodic endpoint 调度。多个合法候选返回 EEXIST，
可由 owner 明确 interface 后重新解析；不跨 alternate 拼接，也不能
用有效前缀掩盖畸形后缀。结果给出配置值、接口号、地址/包长及声明
耗电量，后者不是供电许可。更大配置、非默认 alternate 或不同 endpoint
布局仍待扩展；此阶段没有自动绑定、配置外设或实现 BOT/SCSI。

测试结果：

- ASan/UBSan 完整 USB suite 通过。选择器 68 个有效配置、101 个
  结构/支持范围拒绝、57 个读取故障和 40000 份确定性畸形输入通过。
  畸形输入按实际长度分配 ASan 缓冲，检查无越界、输入不变及失败
  不发布结果；精确 4096 字节集合可解析，超过上限显式拒绝。
- 6 个组合会话使用实际配置解析器和实际 xHCI 核心，由 EP0 transfer
  ring 读取配置（12 次），准备两个 endpoint，成功 SET_CONFIGURATION
  后完成 792 个真实非零 bulk TD。覆盖 FS/HS、single/multi-TT、经
  FS Hub 继承 TT。descriptor index=4、bConfigurationValue=17、
  bInterfaceNumber=9 独立检查，未配 USB 配置时数据仍拒绝。
- 22 份错误实现先编译成功、再被断言拒绝，覆盖忽略总长/短读/头变化、
  正返回错误、缺 endpoint/interface/default/重复检查、跨接口共享、
  control direction、坏包长、错 alternate/protocol/显式接口、歧义
  选择、同向 pair、混淆配置值、提前接受前缀、失败改输出及错误处理
  endpoint 属性保留位。
- 根/Hub 两种 ARM64 正常镜像构建成功，`libdrivers.a` 含新接口。
  **正常 ELF 没有提取配置对象，因为 BSP 还未引用它。**另外保留
  原链接输入，仅对两个配置 API 增加 undefined 保留参数并另存独立
  ELF，确认新对象可实际链接且无未定义符号。这只是链接检查，没有
  替换正常 ELF/镜像，更没有运行新接口的真机证据。

证据：

- `/tmp/sinxos-usb-config-tests-20261218.log`
- `/tmp/sinxos-usb-config-negative-controls-20261218/result.json`
- 同目录 `source-sha256.json`、变体源码与编译/运行日志
- `/tmp/sinxos-usb-config-base-arm64-20261218.log`
- `/tmp/sinxos-usb-config-hub-arm64-20261218.log`
- `/tmp/sinxos-usb-config-build-isolation-20261218.log`：构建配置隔离通过。
- `/tmp/sinxos-usb-config-link-evidence-20261218.log`
- `/tmp/sinxos-usb-config-arm64-linkprobe-20261218/`：独立 ELF、原链接
  命令及输出；未生成上板镜像。

正常根镜像 638976 字节、SHA-256
`a337b7a143b470a4735148c4c259ca2ed80b9af7bc4ab71dd240e451734066b0`、
CRC32 `1fe643e2`；正常 Hub 镜像 671744 字节、SHA-256
`355bbd7220aac7bc65e2c6e2d72659b84051d2841833780209aa53520064e036`、
CRC32 `1fafaeb4`。两者不调用配置选择或 bulk/reset；既有 RWX LOAD
告警仍在。配置规则核对 USB 2.0 9.4.3/9.6.3/9.6.5/9.6.6。已取得
USB-IF BOT Revision 1.0 全文，PDF SHA-256
`9137e8eefaf366ba32c7f081719a75a403c48004d47f4252ec36d711dda84a23`，
只用于后续协议核对，没有复制其他实现源码。

本轮没有串口、TFTP、镜像加载或 SD 操作。原 SD/CRC、WLAN 两轮启停、
只读 pinctrl/core 及新 USB RAM 诊断仍按之前顺序待验收。下一步推进
BOT CBW/data/CSW、只读 SCSI 和类层 reset recovery，再接显式 BSP
诊断；配置解析、bulk 模型和独立链接检查不能算存储已可用。其余
USB 功能和全部 20 类板载硬件目标继续保持未完成项。

### 2026-12-18：匹配 EP0 STALL 的显式恢复（未接 BSP、未上板）

新增 `xhci_device_clear_ep0_stall`。只有 `control` 在当前 Setup/Data/
Status TRB 地址、slot/DCI 匹配且 Event Data=0 的事件中观察到 STALL，
才允许恢复；健康 pipe、超时或错配事件不能借此复用。预检设备归属、
父路径和最近 HS TT 后，要求硬件 EP0 Halted，执行 Reset Endpoint
（DCI=1、TSP=0），确认 Stopped；经 TT 时向最近 HS Hub 清除两方向
control buffer，再 Set TR Dequeue 到原 ring 起点/DCS=1。核对完整
64 位 dequeue、DCS 和 Stopped 后才清零并完整 flush ring、归还失败
DMA span。下一次由 caller 提供的新 Setup 清除协议 STALL；不会向
EP0 发 USB CLEAR_HALT、自动重试、选择 LUN 或改配置。

恢复开始后失败保留对象/ring/DMA，隔离设备和后代至 slot/Halt；
命令或输出不可信时隔离整个 controller。其他 endpoint/context
保持原值。此 API 仅补 BOT GET_MAX_LUN 合法 STALL 的主机依赖，
尚无类层 fallback。

验证结果：

- ASan/UBSan 完整 USB suite 通过；新增 119 次成功会话、15470 次
  恢复后 control/10010 个 bulk TD、336 个阶段故障、27 个拒绝。
  覆盖 Setup/Data/Status、零数据、31 个 Setup 起点和 Link 跨越、
  现有五种速度参数、最近/继承 single/multi-TT 及父子隔离；速度
  参数模型不能代表完整 USB 3 支持。
- 模型保留 Reset 后未消费的旧阶段，只有成功 Set Dequeue 才退役；
  各阶段检查旧 ring 字节和失败 span，注入错误/无命令完成、错误
  EPState、低/高 dequeue 地址与 DCS。每个故障再验证 Disable Slot/
  Halt 失败不能释放 DMA。26 份错误实现先成功编译、再被断言拒绝。
- 根/Hub 两种 ARM64 镜像链接新 API，`nm -u` 为空；既有 RWX LOAD
  告警仍在。BSP 尚无新 API 调用，链接包含它不能当作运行证据。

证据：

- `/tmp/sinxos-usb-ep0-stall-tests-20261218.log`
- `/tmp/sinxos-usb-ep0-stall-negative-controls-20261218/result.json`
- 同目录 `source-sha256.json`、变体源码与编译/运行日志
- `/tmp/sinxos-usb-ep0-stall-base-arm64-20261218.log`
- `/tmp/sinxos-usb-ep0-stall-hub-arm64-20261218.log`
- `/tmp/sinxos-usb-ep0-stall-link-evidence-20261218.log`

根镜像 643072 字节、SHA-256
`6bed2bacb51567946cc42f08564dc4dd1036ec80579de2ce27d84e58fbeb0cba`、
CRC32 `e50a1b94`；Hub 镜像 671744 字节、SHA-256
`d16b8b1dcfd1d614948bb6a40ae21cb079fb6c8c51aa165d75f57ac687fa1835`、
CRC32 `852b2224`。规范依据为 Intel xHCI Revision 1.2
4.6.8/4.6.10/4.10.2.1.2、USB 2.0 5.5.5/11.24.2.3 及 BOT
Revision 1.0 3.2；来源/哈希见 USB README，独立 Apache 实现。

本阶段没有串口、TFTP、镜像加载或 SD 操作。原 SD/CRC、WLAN 两轮
启停、只读 pinctrl/core 及 USB RAM 诊断仍按之前顺序待验收。继续
BOT 前须先停止两条 host bulk pipe，防止旧 TD 在 class reset 后
执行，再按 class reset→IN clear halt→OUT clear halt 协调恢复；
当前捆绑 Stop/Drop/USB clear/Add 的单 pipe reset 不足以完成该
协议。USB 存储、bulk 真机及全部 20 类目标继续保留未完成项。

### 2026-12-18：类 reset 前独立停止 host bulk（未接 BSP、未上板）

新增 `xhci_bulk_quiesce`。Running pipe 先 Stop，Halted 先 Reset
（TSP=0），命令成功后核对 Stopped；原已 Stopped 时不发命令。
成功仍保持 `running=false`，不发 USB 请求、不改 dequeue、ring
或 index/cycle，不 Drop、不归还失败 DMA。Stopped 保留内部
partial-TD 状态，不能再 doorbell 旧 ring。开始后的失败隔离设备/
后代；命令或读回不可信隔离 controller；保留全部对象/DMA 至
slot/Halt。原 `xhci_bulk_reset` 可从该 Stopped 状态显式继续。

这提供 BOT 的 host 依赖：owner 先成功停止 IN、OUT 两管，再发
class reset，随后按 IN→OUT 显式 pipe reset；整个序列成功前不能
提交新 CBW。没有生产 BOT/MSC/SCSI 驱动调用，也没有自动重放未知
请求或释放失败 span。协议依据为同一 xHCI Revision 1.2 4.6.9
及 BOT Revision 1.0 5.3.4，独立 Apache 实现。

验证：

- ASan/UBSan 完整 USB suite 通过。289 个配对会话，恢复后完成
  37570 个 bulk TD；覆盖 FS/HS、最近/继承 single/multi-TT、两管
  各四种状态（健康/部分执行超时/Halted/Stopped）及两种停止顺序。
  延迟模型的正向控制证实超时 TD 可无新 doorbell 继续 DMA；
  两管停止后 class reset 期间没有旧 DMA，Drop 才退役 cached TD。
  31 个 ring 起点及根/继承 multi-TT 各 33 轮连续恢复跨越多个
  command/event/EP0/bulk ring，实际类请求与 pipe reset 组合通过。
- 467 个阶段故障覆盖两次停止的命令/全部错误状态、类 reset、
  任一 pipe 后续 Drop/TT/clear/status/Add。19 个预检/状态拒绝、
  保留其他根设备/context、失败 Disable Slot/Halt 不释放均通过。
  19 份错误实现先成功编译、再被断言拒绝。
- 根/Hub ARM64 镜像均含 `xhci_bulk_quiesce`、`xhci_bulk_reset`
  和 EP0 恢复 API，`nm -u` 为空。既有 RWX LOAD 告警仍在。
  这些 API 仍没有 BSP 调用；链接成功不是已上板运行的证据。

证据：

- `/tmp/sinxos-usb-bulk-quiesce-tests-20261218.log`
- `/tmp/sinxos-usb-bulk-quiesce-negative-controls-20261218/result.json`
- 同目录 `source-sha256.json`、变体源码与编译/运行日志
- `/tmp/sinxos-usb-bulk-quiesce-base-arm64-20261218.log`
- `/tmp/sinxos-usb-bulk-quiesce-hub-arm64-20261218.log`
- `/tmp/sinxos-usb-bulk-quiesce-link-evidence-20261218.log`

根镜像 643072 字节、SHA-256
`1d26726c80b2dda32176f0ba790b1f27a024b4cb90ca4b59a0ff49ff5e54af88`、
CRC32 `2aa40949`；Hub 镜像 671744 字节、SHA-256
`edb92f78a615ec1aaeea2372d47dcd6c17af9d7f940dd386271f5fca3faaefd8`、
CRC32 `e87e6b4a`。仅构建，未加载。本阶段仍没有串口、TFTP 或 SD
操作，WLAN 故障后的物理恢复没有新增确认。按原 SD/CRC→WLAN
两轮启停→只读 pinctrl/core→USB RAM 诊断的顺序待验收。接下来
实现生产类层 BOT 事务/恢复、SCSI 只读命令与显式 BSP 接入；USB
存储、下游设备真机及其余 20 类硬件未完成范围保持不变。

### 2026-12-18：生产 BOT 传输类及显式类恢复（未接 SCSI/BSP、未上板）

新增 `usb_bot.c/.h`，随 `CONFIG_XHCI` 编译，直接组合实际配置解析器
和 xHCI，不使用抽象 callback 假设主机已经停止。绑定时完整匹配
class08/subclass06/protocol50、alternate 0，并核对已配置 pair 的
归属/地址/包长/配置值；不负责自动配置、供电或 endpoint 开关。
`xhci_device_check_dma` 为四个独立 CBW/CSW/data bounce/scratch
工作区提供只读别名/溢出/位宽/64 KiB 预检，不预留资源。所有操作
须由同一 owner 串行，精确对象和 DMA 映射必须跨失败保持。

`usb_bot_bind` 发 GET_MAX_LUN；只接受完整一字节、值 0..15，匹配
STALL 须经真实 EP0 恢复成功后才回退 LUN0。`usb_bot_command` 发
31 字节小端 CBW、可选一个 data TD、13 字节 CSW；tag 非零并逐次
消耗，CDB 为 1..16 字节。普通 CPU data 不直接参与 DMA，IN 只在
CSW 长度/签名/tag/status/residue/已收到长度核对后复制 relevant
前缀，不复制填充或未收到字节。成功返回仍须检查 status=0/1；
不自动发送 SCSI sense，也不重试 CBW/数据。Phase Error 忽略其
residue 值，但强制显式 reset；错误结果和 CPU 数据保持不变。

data STALL 后实际 reset 对应 pipe，继续取 CSW；首个 CSW STALL
实际 reset IN 后只重取一次 CSW。第二次失败、超时或无效 CSW
保持 NEEDS_RESET，不接受新 CBW。xHCI 在 STALL 时没有已传前缀
计数，因此当 IN STALL 的有效 CSW 声明非零 relevant 时返回
ENODATA，发布 CSW 结果、CPU data 不变，协议回到 READY。上层
仍须处理数据不可用，不能把未知前缀当作有效读取。

`usb_bot_reset` 从 READY/NEEDS_RESET 先实际 quiesce IN、OUT，
再 class reset、IN pipe reset、OUT pipe reset；整个序列前后
不重放 CBW/data，不重置 tag/LUN。任何阶段失败后 FAILED，保留
对象/DMA 至 slot/Halt；成功后才接受下一条命令。它只预检独立
scratch，允许旧失败 CBW/data/CSW span 仍处于 xHCI 持有状态。

验证：

- ASan/UBSan 完整 USB suite 通过。BOT 组合的 1035 个正常/十三种
  关系场景包含 840 条正常命令与 195 个关系/变体；FS/HS、四种最近/
  继承 TT 拓扑、合法 LUN/CDB 长度、零数据/512/65536、短包/填充、
  命令失败与一次 CSW STALL 均有真实 ring 报文核对。
- 532 个故障包含 CBW/data/两次 CSW 的错配、ED、超时、部分 TD、
  残余/签名/tag/长度/status、GET_MAX_LUN、类 reset 与任一 pipe
  恢复阶段。显式恢复前后检查不重放、CPU 输出不提前发布，失败
  Disable Slot/Halt 保留对象；61 个拒绝组覆盖 DMA/CPU 别名、
  配置/归属、复制对象、BUSY 重入与 tag 回绕。29 份错误实现先
  成功编译、再被断言拒绝，保留源码哈希和每个变体的完整日志。
- 根/Hub 两种 ARM64 库和正常镜像构建通过。**正常 ELF 尚未提取
  BOT 对象，因为 BSP 没有调用它。**另外保留当前全部链接输入，
  显式保留三个 BOT API 另存独立 ELF，两种均实际链接且无未定义
  符号。没有替换正常 ELF/镜像；既有 RWX LOAD 告警仍在。

证据：

- `/tmp/sinxos-usb-bot-tests-20261218.log`
- `/tmp/sinxos-usb-bot-negative-controls-20261218/result.json`
- 同目录 `source-sha256.json`、变体源码与编译/运行日志
- `/tmp/sinxos-usb-bot-base-arm64-20261218.log`
- `/tmp/sinxos-usb-bot-hub-arm64-20261218.log`
- `/tmp/sinxos-usb-bot-link-evidence-20261218.log`
- `/tmp/sinxos-usb-bot-arm64-linkprobe-20261218/`：独立 ELF 和精确链接
  命令，没有生成用于上板的新 probe 镜像。

正常根镜像 643072 字节、SHA-256
`61088f65b04d69d0f6aaf9e885efce450a41b8759dfe979d5247bdd10b4bc1ad`、
CRC32 `3502a4b9`；正常 Hub 镜像 675840 字节、SHA-256
`29b12cda93fcd5b8f275289c52d356ba9d454a6c72b48c1e6a859f35063a5861`、
CRC32 `dbf39d3e`。协议核对 USB-IF BOT Revision 1.0 3/5/6，
同一官方全文 SHA-256
`9137e8eefaf366ba32c7f081719a75a403c48004d47f4252ec36d711dda84a23`；
独立 Apache 实现，没有复制其他驱动源码。

本阶段仍无串口、TFTP、镜像加载或 SD 操作，WLAN 故障后的物理恢复
没有新增确认。恢复后仍按原 SD/CRC→WLAN 两轮启停→只读 pinctrl/core→
USB RAM 诊断的顺序验收。下一步推进 SCSI 只读命令/解析、块设备及
显式 BSP 诊断，再用指定 USB 存储设备上板验证；BOT 传输类通过模型
和链接不等于磁盘可用，USB 其余接口及完整 20 类硬件目标继续保留。

### 2026-12-18：只读 SCSI 与实际 MSC/BOT 适配（未接 block/VFS/BSP、未上板）

新增公共 `drivers/storage/scsi.c/.h` 和 `drivers/usb/usb_msc.c/.h`，随
`CONFIG_XHCI` 编译。MSC 直接调用生产 BOT/xHCI；没有虚构 host 操作
或自动配置设备。零初始化精确对象，owner 串行化同一 controller，
独立常驻 CPU staging 与四个 BOT DMA workspace 分离；初始化不发 I/O。

SCSI 按 INQUIRY36→TEST UNIT READY→CAPACITY10→必要的 CAPACITY16
探测 connected direct-access PDT0；检查完整长度、设备类型、块长与
容量一致性、RC_BASIS/P_TYPE，拒绝零块长和 last LBA=UINT64_MAX。
仅完整成功才发布 uint64 块数、ready 和非零 generation，不计算溢出的
总字节数。RC_BASIS0 仅使用初始连续范围，RDPROTECT0 只读 user data，
不宣称完整 zoned、PI 或 legacy SCSI 支持。

读取先验证整请求范围、字节数/CPU 溢出和别名。预检拒绝保持输出和
`*completed`；通过预检后从零计数。按 transport 上限分块，READ10
不超过 65535 块、不跨 32 位地址边界，高地址使用 READ16。每块完整
成功才从独立 staging 复制，失败 chunk 不发布，已验证前缀及 completed
保留。零块不发 READ；I/O/协议失败使 ready 失效，必须显式重新 probe。
无写、START/STOP、锁盘、模式切换、挂载或隐式重放。

只有已知 status1 发一次 REQUEST SENSE252，不递归；transport 错误
不发 sense。fixed70/71、descriptor72/73 校验声明总长、完整 descriptor
边界及类型唯一性，畸形数据不发布。NOT READY/无介质/UNIT ATTENTION/
ILLEGAL REQUEST/DATA PROTECT 分别映射并保留原 opcode 和 sense 错误。
实际 BOT 对 IN STALL 的未知前缀可返回 ENODATA：仅有效 status1 转到
一次 sense，status0 仍保留错误且不暴露数据。超时后需 owner 显式
BOT reset，再 probe；不自动重放未知命令。

验证：

- ASan/UBSan 通用 SCSI 目标 1426 个场景通过；独立预先脚本检查 CDB、
  大端、容量/块长、READ10/16 边界与 chunk、sense、publication、
  completed、ready/generation/reprobe、别名/溢出/重入。
- 真实 SCSI→MSC→BOT→xHCI 组合 117 个场景、719 条命令链通过，覆盖
  FS/HS 根设备及四种最近/继承 single/multi-TT 拓扑；wire 在真实 DMA
  ring 检查预先脚本 CDB，含短包、IN STALL、一次 CSW STALL、CBW 超时、
  显式恢复和重新探测。没有从实际 CDB 反向生成 expected。
- 完整 USB suite 回归通过，24 份先编译成功的反向控制均被断言拒绝，
  最终源文件哈希已记录；不是把编译失败计为测试拒绝。
- 两种 ARM64 库/正常镜像构建通过，既有 RWX LOAD 告警仍在。
  **正常 ELF 没有提取 SCSI/MSC/BOT 对象**；另存显式保留 API 的独立
  ELF 实际链接且无未定义符号，没有替换正常镜像或上板。

证据：

- `/tmp/sinxos-usb-msc-storage-20261218.log`
- `/tmp/sinxos-usb-msc-usb-20261218.log`
- `/tmp/sinxos-usb-msc-negative-controls-20261218/result.json`
- `/tmp/sinxos-usb-msc-negative-controls-20261218/source-sha256.json`
- `/tmp/sinxos-usb-msc-negative-controls.py`
- `/tmp/sinxos-usb-msc-base-arm64-20261218.log`
- `/tmp/sinxos-usb-msc-hub-arm64-20261218.log`
- `/tmp/sinxos-usb-msc-link-evidence-20261218.log`
- `/tmp/sinxos-usb-msc-arm64-linkprobe-20261218/`

正常根镜像 643072 字节，SHA-256
`61088f65b04d69d0f6aaf9e885efce450a41b8759dfe979d5247bdd10b4bc1ad`，
CRC32 `3502a4b9`；正常 Hub 镜像 675840 字节，SHA-256
`c5abd07c4ed37749e82e5b64814c31dd4d2b2c38e2e21d6547fa368642bbeab2`，
CRC32 `94b8757b`。命令/参数独立实现依据 Seagate SCSI Commands
Reference Manual Rev. M，章节及 PDF 哈希见公共 storage README。

本阶段没有串口、TFTP、镜像加载或 SD 操作，未获得物理恢复确认。
仍先恢复原 SD 启动/CRC，再验收 WLAN 两轮启停、只读 pinctrl/core，
最后 USB RAM 诊断。下一步为只读 block/VFS、controller 统一串行与
生命周期和显式 BSP 接入。模型/链接不能证明 USB 存储可用，完整 20 类
硬件清单及其未完成范围保持。

### 2026-12-18：只读 block/VFS、共享 owner 契约与 inode 退役（未接 BSP、未上板）

新增默认关闭的 `CONFIG_SCSI_BLOCK` 和独立 Apache-2.0
`drivers/storage/scsi_block.c/.h`，显式注册已 probe 介质的 0444 节点，
不 probe、挂载、写或 reset。数据调用生产 SCSI/MSC/BOT/xHCI；生命周期
依据本树 VFS block_operations、geometry、register/unregister/open/close
和 inode_remove 语义实现，未复制第三方驱动。公共 README 记录完整契约。

注册精确验证当前 blkcnt_t/blksize_t 和总字节 off_t 的可表示范围，
不裁剪容量；特别是当前 blksize_t 为有符号 16 位，默认 off_t 为有符号
32 位，不能向 VFS 发布 64 KiB 块长或超过 INT32_MAX 字节的介质。
FS_LARGEFILE 的 64 位 ABI 另在隔离目录构建，没有改变默认配置。
注册等待 controller owner 锁后再次检查对象，避免清掉已有注册及引用。

必须提供所有 controller/Hub/类调用、恢复与停机共用的有界
lock/unlock/quarantine；不是 MSC 局部 mutex。任何 unlock 错误保留
本对象并要求整个 owner 隔离，不能让另一 task 重试不确定 unlock。
该同步接口是必需契约，**实际 BSP controller owner 尚未提供**。

block read 返回验证过的完整 chunk 前缀并保留 last_read_error/
last_completed，失败 chunk 不发布；代次变化需新 block 对象，旧 inode
不能被 reprobe 指向新介质。geometry 仅在成功 unlock 后发布，介质
失效/代次变化时报告 unavailable/mediachanged，不发布旧容量。
write 不提供，ioctl ENOTTY、普通 unlink EPERM。

offline 等待已有操作完成后拒绝新 open/read，并断开 transport 指针；
只有成功返回后，owner 才能按 transport 本身规则关闭/停机/退役 DMA。
原 open 仍可 close，detach 要求计数归零。本树 unregister_blockdriver
调 inode_remove **先 unlink 再检查引用**，EBUSY 已经表示路径移除、
旧 inode 仍存活。因此路径移除只尝试一次，任何结果均保留 RETIRED
对象和原 namespace_error；重复 detach 为 EALREADY，不会删除同路径
后来出现的新介质。其他移除错误可能仍有离线节点，交外部 namespace
恢复处理。block 对象和 owner/lock context 常驻，不能清零复用；没有
自动 free、热插拔或常驻 BSP 存储可用性的声明。

验证与证据：

- ASan/UBSan block 模型四组各 83 个场景（32/64 位 ABI，各有/无
  pseudofs operations），包括精确容量、零/有符号边界、共享 owner、
  等待注册竞争、部分读、generation、unlock 故障、offline、EBUSY
  已 unlink、延迟 inode 回调和同路径新介质。
- 真实 block_operations→SCSI→MSC→BOT→xHCI 组合模型两个 ABI 各
  30 个会话，分别 145/185 条 wire 命令。五种 root/TT 拓扑上核对
  每个 CBW 的共享 owner 均被持有；模型调用生产 xhci_stop 后 poison
  transport，旧 inode 仍只返回错误/unavailable，不触及已退役对象。
- 完整 USB suite 和原 1426 个 SCSI 场景回归通过。19 份编译成功的
  错误实现分别被两 ABI 的断言拒绝（38 次），最终源哈希记录；原
  SCSI/MSC 的 24 份反向控制也以当前测试重新通过。
- 生产 drivers/CMakeLists 的 no-XHCI、SMP、非 flat、无 mountpoint
  四个非法组合在独立 CMake guard harness 中拒绝。不是只检查 Kconfig
  字符串；支持的两 ABI 配置另有完整 ARM64 构建。
- 两个隔离目录 `_build/raspi4b-cli-xhci-scsi-block32` 和
  `...block64` 均编译库及正常 ELF；既有 RWX LOAD 告警仍在。
  **正常 ELF 没有提取 storage/MSC/BOT 对象**；独立显式保留全部
  11 个 API 的 ELF 实际链接且无未定义符号。没有生成这两个隔离配置
  的板卡镜像、替换正常镜像或上板。

日志：

- `/tmp/sinxos-scsi-block-storage-20261218.log`
- `/tmp/sinxos-scsi-block-usb-20261218.log`
- `/tmp/sinxos-scsi-block-negative-controls-20261218/result.json`
- `/tmp/sinxos-scsi-block-negative-controls-20261218/source-sha256.json`
- `/tmp/sinxos-scsi-block-negative-controls.py`
- `/tmp/sinxos-scsi-block-config-20261218/result.json`
- `/tmp/sinxos-scsi-block-arm64-32-20261218.log`
- `/tmp/sinxos-scsi-block-arm64-64-20261218.log`
- `/tmp/sinxos-scsi-block-link-evidence-20261218.log`
- `/tmp/sinxos-scsi-block-arm64-linkprobe-20261218/`

本阶段无串口、TFTP、镜像加载或 SD 操作，物理恢复仍未确认；先恢复
原 SD/CRC→WLAN 两轮启停→只读 pinctrl/core→USB RAM 诊断的前置
顺序保持。接下来落实 BSP controller 统一 owner、显式只读 RAM 诊断，
再做指定存储设备真机验收和失败恢复。USB 其余接口及完整 20 类硬件
目标继续保留，不把模型或链接通过当作全硬件支持完成。


### 2026-12-18：实际 BSP xHCI 共享 owner（未接存储 RAM/节点、未上板）

新增永久静态 `raspi4b_xhci_owner`，同一组 block owner callbacks
统一包住根/Hub BSP 自测的 DTB、controller、Hub、关闭和 Halt。
控制回调验证当前 task 持有 owner；锁失败在 stage0 返回，不访问
MMIO/watchdog。仅支持现有单核 task context，IRQ、同 task 重入、
错误 context 均拒绝；有界等待 1000 ms。等待期间故障会在新取得
锁后释放本次锁并拒绝执行控制器操作。

核对本树 `lib_mutex.c`、`sched_lock.c` 和 `sched_unlock.c`：释放
mutex 前暂禁调度，unlock 报错则先保留首个 sticky fault，再恢复
调度，防止已被唤醒的等待者先进入。后续所有客户端返回 EUCLEAN，
不重试不确定 unlock，不销毁、清零或提供软件解隔离 API。常驻对象
和锁 context 满足旧 block inode 的 tombstone 生命周期，但尚未在
BSP 注册任何存储块节点。

验证及证据：

- ASan/UBSan 下 270 个 owner 场景：257 轮竞争/重入、IRQ、正/负
  OS 错误、unlock 报错但锁已释放/仍持有、等待期间 quarantine、
  唤醒先见隔离及首个错误保留。fixture 模型 OS 调度，不代表真实抢占。
- 根16/Hub23编排使用生产 owner，根入口另验证 lock/IRQ/重入和
  unlock 故障时不访问 MMIO/watchdog；两个 ABI 组合生产 owner/
  block/SCSI，验证完整读、offline、EBUSY 已 unlink、旧 inode
  与同路径新介质，以及释放后错误导致全 controller 隔离。
- 完整 USB suite、1426 个 SCSI 场景和四组各83个 block 场景通过。
  日志 `/tmp/sinxos-xhci-owner-final-{usb,storage}-20261218.log`。
- 12 份错误实现全部先编译成功，再被断言拒绝（`-6`），含缺 IRQ/
  重入/等待后故障检查、丢失 sticky fault、过晚隔离、绕过 BSP 锁和
  忽略 unlock 错误。脚本 `/tmp/sinxos-xhci-owner-negative-controls.py`，
  结果 `/tmp/sinxos-xhci-owner-negative-controls-20261218/result.json`。
- `--xhci-test`、`--xhci-hub-test` 两种 ARM64 正常 ELF **实际提取
  owner API 和静态对象**，`nm -u` 为空；仍有既有 RWX LOAD 告警。
  日志 `/tmp/sinxos-xhci-owner-{base,hub}-arm64-20261218.log`，
  符号/hash `/tmp/sinxos-xhci-owner-link-evidence-20261218/`。
  两种 RAM 镜像 SHA-256 分别为
  `2640c4789dbf2e63ba3544851bade7da2c9f5279a67eac4b0930a7ed5b1aded8`、
  `9a02c75cfdbbcae81477ef9599e0dc09ccf31f1f562951f5eaf62c17b69c768e`。

本阶段没有串口发送、TFTP、镜像加载、SD 或 U-Boot 环境操作，没有
新的真机恢复证据。先恢复原 SD/CRC、WLAN 两轮启停、只读 pinctrl/core，
再做指定存储设备的 USB 只读 RAM 诊断。存储类 BSP 数据路径、节点、
USB 3/IRQ/热插拔及其余20类范围仍未完成。


### 2026-12-18：显式 BSP 只读存储会话与共用 DMA 换算（无启动调用、未上板）

新增默认关闭 `CONFIG_RASPI4B_USB_STORAGE_SESSION`，构建
`raspi4b_usb_storage.c/.h`。这是供后续诊断编排调用的常驻 helper，
尚无启动/shell/端口/watchdog 调用，不注册块节点。要求实际 BSP owner
已持有，原 controller/device 对象一直存活，FS/HS 已寻址且 EP0 包长
已确定，设备未配置且无其他 bulk pipe。目标显式指定 root port、直接
root Hub child port（或0表示根设备）、VID/PID、descriptor index、
interface、LUN 和调用方已取得的上游供电额度；不自动选择设备/接口。

首次 USB 请求前换算和校验全部独立映射：4 KiB control DMA 与 CPU
完整配置缓存、两条 bulk ring、CBW/CSW/data/scratch DMA，以及分离的
CPU SCSI staging/read/reference。64 KiB DMA 按 CPU 对齐后仍检查总线
64 KiB 边界；DTB offset 必须与已初始化 controller 一致。无大栈缓冲。
重读18字节设备身份并核对 VID/PID/config index，再经生产配置解析器
校验完整配置及选中的08/06/50接口，供电需求不超过显式额度才准备
IN/OUT 两管，然后 SET_CONFIGURATION、BOT bind、MSC initialize、
SCSI probe。descriptor index=4、配置值=17、接口号=9在模型中故意不同。

probe 后读 LBA0 两次，再读最后 LBA 两次，每次一个完整逻辑块；包括
READ16 高地址和1/512/520/4096/65536字节块。重复内容逐字节比较，
输出标准 CRC32；repeat_equal 只表示重复一致，独立期望首末块 CRC
都显式提供且匹配才置 expected_crc_match。任何失败不自动 reset、重放、
挂载、写或取消配置。首次 EP0 提交起保留全部对象/DMA，成功也一样；
调用者必须原 slot 成功关闭或确认 Halt，再显式 retire。EP0-only 失败
即使两条 bulk 指针为空，也不能提前清零/复用；失败 close/Halt 保留。

原 `raspi4b_xhci` 的 DMA 换算已提取到共用 `raspi4b_xhci_dma`，补上
零长度、CPU span、完整 CPU/bus aperture 的溢出检查，保持非负 offset
约束；输出只在完整成功后发布。不映射物理内存或授予 DMA 所有权。

验证与证据：

- ASan/UBSan 组合实际 BSP helper/owner/config/SCSI/MSC/BOT/xHCI，
  144个会话、750条 wire 命令通过。目标/OS调度为模型；CBW/CDB/
  数据/CSW和每个私有 payload 的实际 cache maintenance 独立检查。
  FS/HS根设备、直接 single/multi-TT child、最大LUN/合法STALL回退、
  精确容量/高地址、独立Python zlib CRC、身份/配置/供电拒绝、两次
  endpoint配置故障、EP0/CBW超时、短读、sense、无隐式重放、重复末
  字节变化、两个期望CRC分别错误和失败退役均覆盖。
- DMA 换算4242个精确边界、零长度、溢出及输出不变场景通过。完整
  USB suite 和配置隔离脚本通过；新增六个非法 helper 配置拒绝。
  日志 `/tmp/sinxos-usb-storage-session-{usb-final,config}-20261218.log`。
- 18份有行为差异的错误实现均先编译成功再被断言拒绝（`-6`），含
  缺 owner/保留/身份/端口/配置界限/供电检查、index误作配置值、
  截断最后LBA、只比较首字节、分别漏掉首末CRC、仅按bulk指针退役、
  offset不一致、负offset、bus窗口/CPU span溢出和aperture末尾越界。
  脚本 `/tmp/sinxos-usb-storage-session-negative-controls.py`，结果
  `/tmp/sinxos-usb-storage-session-negative-controls-20261218/result.json`。
- `_build/raspi4b-cli-usb-storage-session` 完整 ARM64 库/正常 ELF 构建
  成功；初次被主机 Flutter `C_INCLUDE_PATH` 干扰，清除环境后成功，
  日志 `...-arm64-clean-env-20261218.log` 和 `...-arm64-final-20261218.log`。
  **正常 ELF 没有提取 helper**，另存显式保留3个 helper API 的实际
  ELF，包含配置/SCSI/MSC/BOT调用，二者 `nm -u` 为空，仍有既有 RWX
  LOAD 告警。独立 ELF SHA-256
  `392589ed0d135e42369e3470f872fb2263d2be5fc2dde8301adf8d5c8d55fecc`。
  证据 `/tmp/sinxos-usb-storage-session-arm64-linkprobe-20261218/`。
  使用实际编译参数加 `-fstack-usage` 得 helper 主函数416字节静态栈帧，
  不是完整调用链栈上限证明。专用构建目录无 `.img`，没有上板。
- 原 root/Hub 两种 ARM64 镜像重新构建通过，覆盖新的共用 DMA 调用，
  日志 `/tmp/sinxos-usb-storage-session-{root,hub}-arm64-20261218.log`。

本阶段没有串口发送、TFTP、镜像加载、SD/U-Boot环境操作或新增真机
恢复证据。下一步接入显式 BSP 诊断入口，绑定端口、watchdog、成功
close/Halt 后退役和失败保持；再按原 SD/CRC→WLAN两轮启停→只读
pinctrl/core→USB RAM 的顺序真机验收。USB存储可用性及完整20类
板载硬件目标继续保持未完成。

### 2026-12-18：显式 USB 存储 RAM 启动诊断（已构建，未上板）

新增默认关闭的 `CONFIG_RASPI4B_USB_STORAGE_SELFTEST`，复用前述常驻
helper 和实际 controller owner。构建参数为：

```text
--usb-storage-test
--usb-storage-target ROOT,HUB,VID,PID,CONFIG,INTERFACE,LUN,MA
[--usb-storage-crc32 FIRST,LAST]
```

八个目标字段必须显式，十进制和 `0x` 十六进制均可。CONFIG 是描述符
索引，不能当作配置值。HUB=0 指根设备，1..4 指板载 Hub 的直接 child。
MA 必须是已经确认的上游供电额度；不从描述符需求推导授权。CRC 必须
为独立取得的首/末逻辑块期望值，不能用该诊断第一次读取的结果充当
独立验收依据。日志分别报告 `repeat_equal`、`expected_requested` 和
`expected_match`；诊断 PASS 仅表示所选范围内检查通过。

实际 shell 入口要求 PCIe bring-up 和 VL805 能力检查都成功，才允许
进入新 xHCI 诊断，并跳过旧 `XHCITEST` 的广泛根端口枚举。仅指定 root
被改变逻辑 PP、复位、寻址；直接 child 场景先核对板载 VIA
`2109:3431`、HS single-TT、唯一 configuration/interface/alternate0。
父 Hub 按 USB 2.0 §11.23.1 的 device protocol1/interface protocol0
和25字节标准配置核对；**当前尚无板上完整配置描述符实证**，其他
布局会拒绝，不能当作该板 Hub 已完成新路径真机验收。Hub 需要改变
下游电源时只接受独立端口供电；成组供电/无切换能力仅在所选端口
已经供电时可测，不发送电源请求，保留的供电编码拒绝。

单根 `xhci_port_power` 按 xHCI Revision 1.2 §5.3.6/§5.4.8 的 PPC/PP
语义，保留 RWS、不确认 W1C/PED/PR，20 ms 后读回；实际变化要求 PPC，
该 root 下仍有注册设备则拒绝。PP 仅为逻辑状态，不证明 VBUS 电气隔离。

在同一真实 owner 和15秒 PM watchdog 下，按 child close 一次→选定
Hub 端口 disable/原逻辑电源核对→root Disable Slot 一次→原 root PP
核对→Halt→helper retire→停 watchdog 清理。原始操作错误与首个清理
错误分开保存。close 失败时不在活跃 DMA 下关闭端口；Halt/清理不确定
保留 watchdog、对象与常驻故障，原/新 BSP 入口均拒绝再次操作直到
外部复位。不恢复诊断前的端口 enabled 状态，无写介质、挂载或块节点。

本阶段验证：

- ASan/UBSan 实际 BSP/Hub/helper/owner/config/SCSI/MSC/BOT/xHCI 的
  173场景、280条 SCSI wire 命令通过；仅 OS、watchdog、寄存器/DMA/
  目标事件为模型。覆盖 FS/HS root/直接 single-TT child、原电源开/关、
  有/无独立 CRC、逐控制请求短读/超时、逐命令错误/超时、错误身份/
  配置/CRC/重复末字节、成组/无切换能力/保留供电编码，以及失败
  close/Halt/电源恢复和 watchdog 停止。
  每个 bulk TD 内再次调用两个实际 BSP 入口都被同一 owner 拒绝，
  无额外锁等待或 MMIO；每个原本无关 root 寄存器均保持。
- 实际 shell 编译后的两个 CRC 模式各27场景，以诊断 API 桩验证两个
  PCIe 门禁、明确 selector、跳过广泛枚举、错误/介质日志和继续 shell。
  该启动测试单独验证接入，不充当 wire 证据。新增单根电源87场景
  覆盖5根/双方向/丢写/全1/过流、PPC/活动slot/W1C及无关根保持。
- 完整 USB suite 通过。完整脚本隔离测试通过，新增坏 CSV、空/重复/
  孤立参数、算术注入、字段越界、CRC成对、QEMU/Hub混用拒绝，以及
  15种实际 CMake 非法配置拒绝。18份有行为差异的错误实现均编译
  成功后被断言拒绝（`-6`），另两个未修改基线退出0。
- CRC、仅重复读取两种专用 ARM64 ELF/镜像，以及原 root/Hub ELF/
  镜像均构建成功，`nm -u` 为空。专用正常 ELF 已实际提取
  `raspi4b_xhci_storage_selftest`、helper/retire、SCSI/MSC/BOT 与单根
  电源 API。既有 RWX LOAD 告警仍在。当前这些专用构建使用夹具目标
  `1234:5678`，不是已确认的物理设备，不能直接加载。
- 实际 ARM64 编译参数加 `-fstack-usage` 得 shell主函数1008字节、
  storage locked编排672字节、公共wrapper48字节、helper416字节；
  是各函数静态帧，不是完整调用链栈上限或真机栈水位证明。

证据前缀 `/tmp/sinxos-usb-storage-diagnostic-`，包括
`usb-final-20261218.log`、`power-final-20261218.log`、
`config-final-20261218.log` 和 `mutations-20261218/result.json`；
反向控制脚本为同前缀 `mutations.py`。四种 ARM64 日志、配置、ELF、
镜像、符号和静态栈帧位于同前缀 `arm64-20261218/`。
CRC专用 ELF SHA-256
`2e66622428bf2c03ad533e66f1911f4dedc2ea22a52e3a3538789b235d09d404`，
对应镜像 SHA-256
`59924cdef2fd6201c350a549b16b09e1841df36650c62a7f3d79e8f4e05a0182`；
仅重复读取 ELF SHA-256
`7b7c28b2806a27b8a2ccab255d26566ef4be9d5d3537c098446c13e462efa0be`。

本阶段没有串口发送、TFTP、镜像加载、SD 或 U-Boot 环境操作，没有
新增物理恢复证据。真机顺序仍为原 SD/CRC→WLAN两轮启停→只读
pinctrl/core→指定目标/独立 CRC 的 USB RAM。块节点、存储可用性、
USB 3/中断/热插拔及完整20类板载硬件目标继续保持未完成。

### 2026-12-18：USB2 interrupt endpoint 异步基础（模型/链接，未上板）

键盘的无按键状态可能持续 NAK，不能直接使用同步 bulk 等待及超时
隔离。公共 `xhci.c/.h` 新增显式 `xhci_interrupt_open/submit/poll`：
USB2 LS/FS/HS、IN/OUT，每 endpoint 一个 Normal TD，不同端点及
slot 可同时 pending；全部 API 仍由一个外部 controller owner 串行
调用。依据 xHCI Revision1.2 §4.14/§6.2.3 和 USB2 §5.7/§5.9/
§9.6.6 Tables9-13/9-14 独立编写，维持 Apache-2.0，不引入新增
GPL 源码。LS/FS 的 bInterval1..255 向下取可调度2幂，HS1..16
转指数0..15；两次/三次事务模式必须 bInterval1 且包长至少
513/683，Max ESIT Payload 为包长×事务数。

先准备所有 endpoint，再成功 SET_CONFIGURATION 才开放提交。复用
非控制 DCI 表统一配置门禁、CPU/bus 别名检测及 slot/Halt 退役；
复制对象拒绝，旧 bulk transfer/reset/quiesce 拒绝内嵌 periodic
ring state。submit 不等待，每次 poll 最多消费一圈 event ring，
NAK/无报告返回 EAGAIN，数据映射仍归硬件。IN short/ZLP 按真实
长度发布，成功 poll 才完成 cache invalidate 并归还数据映射。
command/control/bulk 同步等待消费的 interrupt 完成分发到原始
对象；cached 完成在 owner poll 前继续持有 DMA。

校验 slot/DCI、当前 TRB、Event Data=0、完成码和残余；坏/重复/
无请求事件隔离对应 endpoint，无法归属的 transfer 隔离所有
pending interrupt。未知非 transfer/port-status 事件隔离整个
command context，保留所有潜在 DMA。同步等待始终累计超时，
不能因连续 interrupt 事件无界循环。错误不重放，数据/ring 到
成功 Disable Slot 或确认 Halted 才退役；没有独立 interrupt
取消/恢复。port-status 通知尚无热插拔处理；本阶段仍轮询事件环，
没有接入 xHC IRQ。

证据：

- 实际 xHCI 的独立 periodic context/Normal TD 模型通过85会话、
  132个context、5135次TD提交/5116份报告、52故障、38预检拒绝。
  包括三速度/两方向、HS带宽下限、64KiB/long/short/ZLP、环回绕、
  NAK无写入与lease保持、两slot同DCI、single/multi/继承TT、
  command/control/bulk交错、有界处理、失败Configure/close/Halt
  保留和成功后清除整个interrupt对象。
- 26份有行为差异的错误实现均编译成功后被断言拒绝（`-6`），
  两个未修改基线退出0；包括跳过超时计时、丢失事件分发、忽略
  Host Controller Event、错误interval/burst/ESIT、重复/ED/
  指针/残余检查、提前退役和错误调用bulk恢复。
- 完整USB ASan/UBSan、storage四种VFS组合及GENET八组模型通过。
  共用主机bool头文件桩使用系统`<stdbool.h>`，USB runner清理SDK
  include污染；生产bool头文件未改动。
- root、Hub、存储CRC及重复读取四种ARM64镜像重建通过，`nm -u`
  为空。另两个独立ELF显式保留全部三个interrupt API，无未定义
  符号。正常BSP仍无periodic调用，符号/链接不能作为板级接入或
  真机数据收发证明；既有RWX LOAD告警保留。存储构建仍使用
  `1234:5678` 夹具身份，不能当作确认过的物理目标加载。

日志 `/tmp/sinxos-usb-interrupt-suite-final-20261218.log`、
`/tmp/sinxos-usb-interrupt-storage-final-20261218.log`、
`/tmp/sinxos-usb-interrupt-genet-final-20261218.log`；
反向控制脚本 `/tmp/sinxos-usb-interrupt-mutations-20261218.py`，
结果位于同名前缀目录的 `result.json`；四种ARM64配置/ELF/镜像/
符号与两个独立API ELF 位于
`/tmp/sinxos-usb-interrupt-arm64-20261218/`。
对应构建脚本为 `/tmp/sinxos-usb-interrupt-arm64-build-20261218.py`。

本阶段没有串口发送、TFTP、镜像加载、SD/U-Boot环境操作或新增
真机验收。仍需原SD/CRC→WLAN两轮启停→只读pinctrl/core→明确目标
的USB RAM恢复/验收。随后继续periodic取消/停止、HID配置/协议/
报告解析、输入队列和BSP生命周期；键盘、存储节点、isochronous、
IRQ、热插拔、USB-C/完整USB3及全部20类硬件目标均未标为完成。

### 2026-12-18：USB2 interrupt 健康取消（模型/链接，未上板）

新增 `xhci_interrupt_cancel`，按 xHCI Revision1.2 §4.6.9、§4.6.10、
§4.8.3 独立编写。处理健康的持续NAK/部分TD、已缓存成功完成和
空队列；不借此清除已有STALL或未知错误。先 Stop Endpoint，核对
强制停止事件先于命令完成、输出Stopped和完整dequeue/DCS，再
Set TR Dequeue 到原ring起点/DCS1并核对完整输出，才清零ring、
invalidate IN数据并归还数据映射。不发布部分或已取消的成功报告。
保留周期带宽、配置、原对象/ring和配对的USB2 DATA toggle，保持
硬件Stopped直到明确提交新TD；没有Drop/Add、Reset Endpoint、
USB clear halt/TT请求、endpoint doorbell或自动重放。

空队列仍产生FSE。Stopped的长度为残余，Stopped Short在SPC支持的
IN中为已传输数，Length Invalid不解释长度字段。接受已完成TRB、
next invalid-cycle及Link两侧的合法停止位置，同时核对所属TD、
顺序、cycle和输出；错误/重复/缺失停止事件均隔离。输出EP State
可能落后于doorbell，因此取消前跟踪自身已验证命令/提交，不把一次
输出读值当作真实运行状态；Stop完成后再核对规定必须更新的输出。
已成功取消的空队列重复调用只核对已知Stopped并Set Dequeue。
其他端点事件继续缓存并持有其DMA；失败不重新开放poll/submit/
cancel，整个旧ring和数据保留到成功slotclose/Halt。

证据：

- 实际xHCI与独立Stop/FSE/Set Dequeue模型通过394成功会话，
  25090个取消后的新TD及312阶段故障。根、single/multi/继承TT，
  IN/OUT、LS/FS/HS/HS高带宽、两种producer cycle、next/Link两侧、
  持续NAK、部分TD、ZLP、短包、正常完成在原TRB或next前抢先、
  缓存成功完成、空队列/重复取消和输出状态滞后均覆盖。
- 模型保留opaque部分TD和成对DATA toggle，Set Dequeue验证前
  任何覆写/释放都会失败；检查无USB请求/Reset/Drop/Add、其他
  context保持、其他endpoint lease不提前释放、成功IN invalidate，
  失败Stop/Set/close/Halt全部保持资源。错误事件包含ED、slot/DCI、
  单独错误指针及与输出一致的错TD、长度、重复/缺失/顺序；命令
  地址/slot和完整64位输出的低/高位、DCS、保留位、Stopped逐项注错。
- 29份有行为差异的错误实现均编译成功并被断言拒绝（`-6`），
  两个未修改基线退出0。包括跳过Stop/Set、提前覆写/释放、错误
  reset切换位、丢失正常完成竞态、错误FSE/SPC/长度/输出验证、
  错误cycle、相信滞后EP State和遗漏IN cache invalidate。
- 完整USB ASan/UBSan suite通过，原173个BSP/wire存储诊断、
  280条SCSI命令及启动/端口/owner/block等模型仍通过。root/Hub/
  存储CRC/重复读取四种ARM64镜像重建及两个独立保留四API的ELF
  链接通过，均无未定义符号；保留既有RWX LOAD告警。
  正常BSP仍无periodic调用，存储夹具身份`1234:5678`仍不能作为
  已确认的物理目标加载。

日志 `/tmp/sinxos-usb-interrupt-cancel-suite-final-20261218.log`；
反向控制脚本 `/tmp/sinxos-usb-interrupt-cancel-mutations-20261218.py`，
结果位于同名前缀目录的 `result.json`，只计最终编译成功的29份。
构建脚本 `/tmp/sinxos-usb-interrupt-cancel-arm64-build-20261218.py`，
四种配置/ELF/镜像/符号及两个独立四API ELF位于
`/tmp/sinxos-usb-interrupt-cancel-arm64-20261218/`。

本阶段没有串口发送、镜像加载、TFTP、SD或U-Boot环境操作，也无
新增真机验收。继续periodic错误恢复、HID配置/boot协议/报告解析、
输入队列及BSP生命周期。物理恢复顺序仍为原SD/CRC→WLAN两轮启停→
只读pinctrl/core→明确目标和独立CRC的USB RAM；全部20类目标保持
未完成，不能以健康取消或模型/链接代替键盘、USB IRQ或真机验收。

### 2026-12-18：USB2 interrupt 匹配 STALL 显式恢复（模型/链接，未上板）

公共 `xhci_interrupt_clear_stall(endpoint, scratch)` 根据 xHCI Revision1.2
§4.6.8/§4.6.10、USB2.0 §9.4.1/§9.4.5 独立实现。只接受最近TD的
匹配STALL：原始endpoint仍登记在相同slot/DCI，保留的事件是transfer、
Event Data=0、TRB指针/完成码/`-EPIPE`均匹配，允许cached或已poll返回。
健康endpoint、其他错误、失败cancel或恢复不能借此解隔离。恢复前检查
独立scratch的两字节CPU/bus范围、64KiB边界、32位限制及全部DMA别名；
同一controller owner串行执行，所有重入拒绝。

顺序为Reset Endpoint(TSP=0)→核对Stopped→设备
CLEAR_FEATURE(ENDPOINT_HALT)→GET_STATUS（恰好两字节且全部为0）→
Set TR Dequeue到原ring起点/DCS1→核对完整64位输出指针、DCS、保留位
和Stopped。Reset仍保留旧包/部分TD的执行位置；直到最后的命令完成及
读回验证成功，旧ring/data都不复用。成功后清ring、invalidate保留IN
数据并归还数据映射，清旧事件；硬件保持Stopped等待明确的新submit。
保留周期带宽、配置、原对象及ring，同步USB2 DATA0，不发TT clear或
Drop/Add，不发布失败前缀/报告、不自动重放。恢复期间任何额外目标
transfer事件都会使原STALL证据失效。各步骤失败均保持endpoint隔离，
对象/ring/data及可能失败的EP0 lease保留到成功slotclose/Halt。

验证证据：

- 实际生产xHCI、独立命令/USB设备模型通过ASan/UBSan：84个会话、
  84次同对象再次STALL恢复、5544个新TD，576个阶段故障、26个预检拒绝。
  覆盖根、single/multi/继承TT，LS/FS/HS/HS高带宽、IN/OUT、部分/ZLP、
  两producer cycle及环边界，cached/已poll的错误，以及同设备/其他slot
  的在途完成与各自仍保留的lease。模型检查DATA1→DATA0、原context/
  周期字段保持、无旧数据发布/重放，Set Dequeue前改写旧ring/归还数据
  会被断言拒绝。
- Reset/Set注入命令失败/超时/指针/slot/输出状态，Set完整高低地址、
  DCS/保留位损坏；两条USB请求注入STALL/超时/错配/ED，GET_STATUS
  包含0/1字节短读、halt及保留位错误；重复transfer/Host Controller事件、
  scratch范围/别名和错误归属拒绝。每个失败再验证close和Halt失败仍持有，
  成功Halt才清对象。恢复后的同一对象再次STALL也走完整新证据链。
- 36份有行为差异的错误实现均编译成功后被断言拒绝，退出-6；前后两份
  未修改基线退出0。包含跳过Reset/CLEAR_HALT/GET_STATUS/Set、提前
  覆写ring/归还DMA、忽略短状态/新事件/读回/失败隔离和接受错配事件等。
- 完整USB suite通过，包含健康取消、异步提交、控制/BOT/MSC/SCSI、
  owner/block、173个实际BSP/wire存储诊断场景/280条SCSI命令等既有回归。
  未更改共用bool桩，无需将本阶段记为新的standalone storage/GENET运行。
- 根/Hub/存储CRC/存储重复比较四种ARM64 ELF/镜像重建，`nm -u`为空；
  两个独立ELF显式保留open/submit/poll/cancel/clear_stall五API并逐项核对
  符号。正常BSP仍没有periodic调用；既有RWX LOAD告警保留。构建用存储
  目标1234:5678仍是模型夹具，不是物理目标授权。

本机可复核证据（`/tmp`不是永久发布物）：

- `/tmp/sinxos-usb-interrupt-stall-suite-final-20261218.log`
- `/tmp/sinxos-usb-interrupt-stall-mutations-20261218.py` 和同名目录内
  `result.json`、逐份compile/run日志。
- `/tmp/sinxos-usb-interrupt-stall-arm64-build-20261218.py`，构建配置、
  ELF/镜像、符号与日志位于 `/tmp/sinxos-usb-interrupt-stall-arm64-20261218/`。

本阶段没有串口发送、TFTP/镜像加载、SD/U-Boot环境操作或新增真机验收。
原SD/CRC→WLAN两轮启停→只读pinctrl/core→显式选择USB RAM及独立期望
CRC的恢复顺序继续保持。下一依赖是HID配置选择、boot协议/报告解析、
输入队列与共享owner下的BSP生命周期。尚无键盘/输入节点、xHC IRQ、
热插拔或其他新增USB硬件证据，全部20类硬件范围及各项缺口继续保留。

### 2026-12-18：boot HID 配置、键盘/鼠标公共类与有界输入队列（未接 BSP、未上板）

按USB-IF HID1.11 §6.2.1、§7.2、§8.3/8.4及Appendix B/C/F/G独立
实现 `usb_hid_boot.c/.h`，许可Apache-2.0，没有引用新的外部驱动代码。
本机规范保存在 `/tmp/sinxos-usb-hid-reference-20261218/hid1_11.pdf` 和
对应的layout文本，来源是USB-IF官方HID1.11文档。

配置解析沿用公共配置读取/完整walk，bulk原语义保持并回归：
`usb_config_select_hid_boot/read_hid_boot` 支持USB2 LS/FS/HS，显式
keyboard/mouse、class03/subclass01/protocol1或2、alt0，单interrupt IN
及可选interrupt OUT。验证接口/default/alternate、所有端点归属、HID
描述符在其endpoint之前、Report及可选Physical条目、BCD版本1.00..1.11、
周期packet/interval/HS burst。匹配中有不支持的profile也不自动选择另
一个接口；caller须消除歧义。Read只对显式index执行两次GET_DESCRIPTOR，
校验准确长度与配置头一致，不重试、不尝试其他配置。电力参数仍只是
描述符需求，不是供电授权；BSP必须另行确认目标/额度。

类绑定要求已经打开且空闲的原IN endpoint、已选择的匹配配置和独立
report8字节/EP0 scratch2字节映射。预检不改变类或endpoint；发布原类
对象归属后，第二个类不能再绑定同endpoint，失败也保留归属到slot/Halt。
显式SET_PROTOCOL(0)→GET_PROTOCOL确认0；键盘再SET_IDLE(0/all)→
GET_IDLE确认0，鼠标不强求可选idle。boot profile不读取/解释Report
描述符，不能由其元数据推断report协议格式。初始化失败不自动清EP0或
重试，类保持FAILED及全部对象/工作区直到slot/Halt。

同一外部controller owner串行调用所有API；类内BUSY只拒绝重入，不是
线程锁/IRQ调度器。每个submit显式请求一个8字节TD，poll有界非阻塞，
NAK保留DMA。成功报告复制到CPU staging，按整份报告原子生成32项队列
中的usage事件；空间不足保留整报告及旧状态，读队列后再poll，不提交新
TD、不部分发布或丢报告。键盘忽略OEM字节，按集合去重/换序，先松旧键、
再按modifier、再普通键；error1..3/rollover保留普通键、更新modifier并
发布错误事件。鼠标接受3..8字节/忽略扩展，三按钮绝对状态、X/Y有符号
相对位移，-128只忽略该字段。无wheel、非boot报告、布局/ASCII/重复策略。
键盘LED显式SET_REPORT(Output, ID0)，独立scratch允许IN在途时控制请求。

取消和匹配STALL恢复直接调用生产xHCI API，先检查释放事件空间，成功后
丢弃缓存报告并为保持的键/按钮排入释放事件，不自动重提或重放。硬件
操作开始后失败不发布新输入，保留DMA和FAILED。关闭/Halt后先排空旧
事件，release再排入松键并读完，最后retire；队列/保持状态非空时不能
静默清除。原对象/device/endpoint/DMA在此之前不得释放或复用。

验证证据：

- 独立配置模型7727有效、219结构/profile/归属拒绝、372读取故障、
  40000种畸形输入通过ASan/UBSan。覆盖LS/FS/HS、键鼠、OUT可选、
  各普通packet/interval及HS高带宽，HID位置/条目/版本、配置index/value
  区分、歧义和头稳定；原bulk配置的68有效/101拒绝/57读取故障/
  40000畸形输入同样通过。
- 实际class/config/xHCI组合222会话，1579报告、3116已读事件，150
  控制故障、32传输/取消恢复故障、28预检、72关闭/移除场景通过。
  从两次真实EP0配置读取→open IN→SET_CONFIGURATION→类初始化起步，
  覆盖根/single/multi/继承TT、LS/FS/HS、环回绕、报告内容/顺序、rollover、
  双向相对位移/单字段空值、LED期间IN完成、整报告背压和缓存报告取消。
  释放队列空间不足不操作硬件，失败close/Halt持有、成功后松键排空才
  退役；复制/重复绑定、CPU/bus别名、重入和NULL预检均验证。共享
  `xhci_device_owned` 增加NULL防御；关闭后API返回和NULL DMA预检已覆盖。
- 49份有行为差异的错误实现（37类/生命周期、12配置）全部编译后被
  拒绝，48份断言退出-6，移除NULL guard的一份由sanitizer退出1；三个
  未修改基线退出0。包括跳过协议/idle请求或读回、坏报告发布、错误
  modifier次序、队列满提前更新、丢rollover/释放/退役状态，以及配置
  HID位置/版本/条目/歧义/packet/头一致/接口冲突检查。
- 完整USB suite通过，旧interrupt取消/STALL、BOT/MSC/SCSI、owner/block、
  173个BSP/wire存储诊断场景/280 SCSI命令等均回归；没有改共用bool桩。
- 根/Hub/存储CRC/存储重复四种ARM64库、ELF和镜像重建，未定义符号为空；
  两个独立ELF显式保留9类/2配置/5 interrupt共16 API并逐项核对符号。
  正常BSP未调用/提取HID类对象，RWX LOAD告警保留。构建用存储身份
  1234:5678仍为模型夹具，不代表指定物理目标。

本机可复核证据（`/tmp`不是永久发布物）：

- `/tmp/sinxos-usb-hid-boot-suite-final-20261218.log`
- `/tmp/sinxos-usb-hid-boot-mutations-20261218.py`，同名目录内
  `result.json`、逐份compile/link/run日志及sanitizer报告。
- `/tmp/sinxos-usb-hid-boot-arm64-build-20261218.py`，构建配置、ELF/镜像、
  符号、日志和结果位于 `/tmp/sinxos-usb-hid-boot-arm64-20261218/`。

没有新增BSP调用/常驻会话、OS输入节点、布局/控制台、指定键鼠真机或
xHC IRQ/热插拔证据。本阶段无串口/镜像/SD/U-Boot环境操作。物理恢复
顺序仍是原SD/CRC→WLAN两轮启停→只读pinctrl/core→显式选择USB RAM及
独立期望CRC。下一依赖是共享owner下的板级资源/目标/供电生命周期和
OS输入适配；全部20类硬件范围及各项验收缺口继续保留，不把公共类和
模型/链接作为键盘或全硬件支持完成。

### 2026-12-18：共享 owner 下的常驻 BSP boot HID 会话（未接启动入口、未上板）

新增 `raspi4b_usb_hid.c/.h` 和默认关闭的 `RASPI4B_USB_HID_SESSION`，
仅在真实硬件、single-core flat、xHCI及cache/DMA配置下构建。所有会话
操作要求原共享controller owner已持有；纯选择器校验/retained查询除外。
没有内部worker、IRQ、锁或输入注册。NAK期间可以释放owner，让另一个合法
任务访问同controller，再由持锁任务继续poll。

八个字段全部由caller给出：root1..5、直接root-Hub child0..4、VID/PID、
配置descriptor index、接口、boot键盘/鼠标协议及上游供电额度0..500mA。
不搜索其他设备、配置或接口，不把描述符功耗当成授权。caller先完成
controller/端口/EP0地址与最终packet准备；helper先预检私有control/ring/
report/scratch完整DMA窗口/偏移和冲突，再GET_DESCRIPTOR重读18字节设备
身份、两次读取完整配置，核对身份/index和供电需求。先open interrupt IN，
再SET_CONFIGURATION和实际boot类绑定。可选OUT不打开，LED使用独立EP0
scratch；report/scratch各占独立64字节cache line。start不提交报告，
每份新输入由caller显式submit、非阻塞poll/read，不重试失败请求。

第一次USB请求前就retain会话，成功和失败都不得覆盖对象。实际类完成
取消/STALL恢复、LED和输入排队；slot close/Halt后先读旧输入，再release
合成松键/松按钮、读完后retire。旧事件、保持状态或松键未排空时，不能
静默清除会话。失败close/Halt始终保留DMA和原始对象。

验证证据：

- 实际BSP/helper、共享owner、配置/boot类/xHCI组合132会话，71个启动/
  选择/传输故障、25预检和180已读事件通过ASan/UBSan。覆盖LS/FS/HS、
  根/直接single-/multi-TT child、键鼠、OUT可选，完整初始化每阶段
  STALL/timeout/坏完成/短长度/读回错误；错误目标/额度/DMA窗口拒绝、
  Configure失败、畸形报告、取消/恢复/LED失败和失败关闭/Halt均验证。
  检查NAK期间换合法持锁任务发command和poll，未持锁/IRQ及BUSY重入
  不操作硬件；关闭后旧按下、保持键/按钮、未读释放各自阻止退役。
- 18份行为错误实现全部编译后被断言拒绝，前后未修改基线退出0；
  移除owner/retain/目标/身份/功耗/精确接口/配置/绑定/退役检查均能检测。
- 完整USB suite通过，旧interrupt/类/BOT/MSC/SCSI/owner/block及173个
  存储诊断组合均回归。配置隔离脚本检查默认关闭和六种非法构建拒绝。
- 根/存储CRC两种隔离ARM64库和正常ELF构建成功，独立ELF显式保留全部
  11个板级API并实际链接boot类/interrupt，未定义符号为空。正常ELF
  未提取helper、没有启动调用路径；未生成或加载专用HID板卡镜像。
  既有RWX LOAD告警保留。构建夹具1234:5678仍不是物理目标。

本机证据（`/tmp`不是永久发布物）：

- `/tmp/sinxos-usb-hid-session-suite-final-20261218.log`
- `/tmp/sinxos-usb-hid-session-mutations-20261218.py` 及同名目录内结果、
  编译和运行日志。
- `/tmp/sinxos-usb-hid-session-arm64-build-20261218.py` 及同名构建证据目录
  `/tmp/sinxos-usb-hid-session-arm64-20261218/`。
- 被动串口读取 `/tmp/sinxos-usb-hid-boot-passive-uart-20261218.bin` 为0字节。

本阶段没有发送串口、TFTP/镜像加载、SD/U-Boot环境操作或新增真机验收。
原SD/CRC→WLAN两轮启停→只读pinctrl/core→指定USB RAM/独立CRC恢复顺序
和全部20类硬件范围继续保持。下一步接显式启动/端口/watchdog生命周期、
常驻worker及OS输入适配；布局/控制台、指定键鼠真机、IRQ/热插拔仍未完成。

### 2026-12-19：显式 USB boot HID 输入启动验收（已构建，未上板）

`raspi4b_xhci_hid_selftest()` 已接到真实 `sinxos_shell_main()`，默认关闭。
构建脚本新增三个配套选项，目标和期望值必须明确给出：

```text
--usb-hid-test
--usb-hid-target ROOT,HUB,VID,PID,CONFIG,INTERFACE,PROTOCOL,MA
--usb-hid-expect COUNT,CRC,TIMEOUT_MS
```

ROOT=1..5、HUB=0为直接root/1..4为板载Hub child；CONFIG是配置descriptor
index，PROTOCOL=1键盘/2鼠标，MA为显式上游供电额度0..500mA。其余身份/
接口字段与helper一致，无默认目标或功耗授权。COUNT=1..32、CRC=uint32、
TIMEOUT_MS=1..5000。支持十进制和0x十六进制，拒绝缺失/重复/孤立/空值/
越界和与广泛Hub或存储诊断混用。输出目录为
`_build/raspi4b-cli-pcie-test-bringup-xhci-hid`。

两个PCIe检查都成功后才进入BSP，HID镜像跳过广泛XHCITEST。存储原先的
指定端口流程抽成内部shared target engine，storage公共结果布局和打印
保持；HID允许USB2 LS/FS/HS，存储仍仅FS/HS。父Hub严格限定板载
2109:3431 single-TT默认布局，不扫描其他目标，不为未供电的ganged Hub
隐式切换全部端口电源。共享owner覆盖诊断生命周期，watchdog先于硬件
访问启用。普通诊断和指定目标诊断都拒绝覆盖尚retained的storage/HID类，
即使controller已经Halt；该门禁独立于sticky fault。

实际boot报告必须产生非空、准确数量的事件。每事件以
`type, usage, value, buttons, dx LE16, dy LE16` 固定八字节编码计算
CRC32/IEEE，初值/终值各异或0xffffffff，不包含C结构padding。期望值来自
独立已知输入序列，不能从刚收到的输入回填。收到末份报告中超量事件返回
EOVERFLOW、HID ERROR返回EPROTO、CRC错返回EILSEQ。每次poll前后核对同一
绝对期限，恰好到期即失败；无效时钟频率或倒退失败。NAK和立即就绪的空
报告不能PASS，每轮有界延迟，不自动恢复STALL、重试控制请求或重放输入。

退出时按child close→指定Hub端口disable/逻辑电源核对→root close/PP
核对→Halt→排空旧输入→release并排空合成松键/松按钮→retire→停watchdog
清理。旧输入不冒充合成释放，`released` 单列计数，不进入期望输入CRC。
失败close/Halt不得提前释放DMA；清理不确定时保留对象、看门狗和sticky
故障，后续诊断拒绝。终端打印 `USBHIDTEST BEGIN/PASS/FAIL/TARGET/INPUT`
及最多32条EVENT，包含operation/cleanup/owner/helper错误、逻辑电源、
Halt、retained、期望/实际count与CRC和各原始事件。

验证证据：

- `test_raspi4b_usb_hid_boot.c` 分别编译protocol1/2的实际shell入口，各
  27场景核对两项PCIe门禁、selector/count/CRC/期限、打印及继续shell；
  API桩仅用于入口检查，不代替下一项实际组合。
- `test_raspi4b_usb_hid_diagnostic.c` 组合实际BSP编排/helper/共享owner/
  Hub/HID/config/xHCI，共202场景；仅OS/watchdog/寄存器及USB设备侧数据
  建模。root/Hub、LS/FS/HS、键鼠、原先供电/未供电、32事件、真实按下/
  松开及cleanup单独释放，所有控制/命令阶段故障、NAK/立即空报告/错误/
  超量/独立CRC错、poll前/内到期、时钟错误，失败close/Halt/power和
  sticky quarantine、Halt后类retained门禁均检查。其他root保持不变。
  CRC由Python `zlib.crc32(struct.pack('<BBBBhh', ...))` 独立产生，
  输入数组逐字段核对。强化空报告模型后重新通过完整USB suite。
- 25份行为错误实现全部成功编译后被拒绝：24份断言退出-6，1份移除poll
  前期限导致NAK循环被外部10秒期限终止；前后未修改基线退出0。覆盖CRC/
  超量/错误事件、捕获/字节序、绝对期限/空报告节流/时钟、retained门禁、
  watchdog、Hub身份/供电和close/Halt/恢复/旧输入/释放/退役/隔离。
- 原storage组合173场景/280 SCSI、原有owner/class/interrupt/BOT/MSC/
  SCSI/block等完整USB suite回归通过。配置隔离脚本通过两种protocol
  正向、20个坏target、22个选项/expect错误、11字段missing/range及
  无helper/Hub混用/storage混用拒绝。
- root、Hub、storage、HID键盘/鼠标五种隔离ARM64正常库、ELF和镜像全部
  构建成功，`nm -u`为空。HID正常ELF实际提取启动入口、helper/class/
  interrupt及打印文本；其他三种无HID入口，HID镜像无storage诊断入口。
  既有RWX LOAD告警保留。1234:5678仅为构建/模型夹具，不是物理目标。

键盘构建夹具镜像SHA-256：
`02eb22c8b65006cf41cd4e060f5aa69326043bb23a33b62c9b345a3942fe4199`。
鼠标构建夹具镜像SHA-256：
`215d963f2ea0fbe7d88b011097af607b93044ea06e5264b15d42771e338346bd`。
这两个镜像未加载到板卡。

本机证据（`/tmp`不是永久发布物）：

- `/tmp/sinxos-usb-hid-diagnostic-suite-final-20261219.log`
- `/tmp/sinxos-usb-hid-diagnostic-build-config-20261219.log`
- `/tmp/sinxos-usb-hid-diagnostic-mutations-20261219.py`、同名目录内结果及日志。
- `/tmp/sinxos-usb-hid-diagnostic-arm64-build-20261219.py`、
  `/tmp/sinxos-usb-hid-diagnostic-arm64-20261219/result.json`及五组构建证据。
- `/tmp/sinxos-usb-hid-diagnostic-manifest-20261219.json`、
  `/tmp/sinxos-rpi4b-driver-checkpoint-20261219-usb-hid-diagnostic.md`。

本轮仅以115200 baud被动读取 `/dev/ttyUSB0` 三秒，结果0字节，证据为
`/tmp/sinxos-usb-hid-diagnostic-passive-uart-20261219.bin`。没有发送串口、
TFTP/镜像加载、SD/U-Boot环境操作或新增真机验收。
原SD/CRC→WLAN两轮启停→只读pinctrl/core→指定USB RAM/独立CRC的恢复顺序
和必须看到 `SD: FAT root mounted read-write` 的恢复条件保持。项目目前
只有keyboard/mouse公共头，未找到对应输入上层实现；keyboard API要求
X11 keysym，不能直接传HID usage。下一步补输入上层/键码转换和常驻worker，
再做指定键鼠RAM实测。布局/控制台、IRQ/热插拔/非boot/USB3及全部20类硬件
剩余项仍未完成，诊断构建与模型通过不算键鼠或全硬件支持完成。

### 2026-12-19：OS 输入上层与 USB HID 键码/鼠标适配（未接 worker、未上板）

项目原有 `sinxos/libs/input/keyboard.h` / `mouse.h` 只有接口，现新增
`drivers/input/input_upper.c`，参考/移植Apache NuttX `nuttx-12.8.0`
的keyboard/mouse上层设计与legacy virtio转换函数。来源、SHA-256、完整
Apache-2.0文本及本地变化见 `drivers/input/README.md` / `LICENSE`。
`INPUT_EVENT_DEV` 与 `USB_HID_INPUT` 均默认关闭，限定当前single-core
ARM64 flat并要求可注销pseudofs；后者另需XHCI。尚无BSP注册或worker。

显式注册/dev下单层节点，每open容量1..255条完整事件，最多16设备、
每设备16打开句柄。read支持阻塞/非阻塞、完整记录与poll；鼠标padding
清零，wheel配置保持原生ABI。新增 `keyboard_event_try` / `mouse_event_try`
在所有读者均有空间时才广播，否则EAGAIN且所有队列不变；无读者视为成功
丢弃。生产者保留待投递CPU事件，只重试enqueue，不能重放USB报告或继续
读下一事件。legacy void投递仍保留签名但不能反馈背压，不供worker使用。

lifecycle lock保护inode private取出/清空、读者列表与队列。unlink先清
inode private，唤醒HUP；旧句柄排空后ENODEV，最后close才清lower->priv。
正在进入open、持有旧inode的路径同样受保护。lower回调在锁外调用，允许
事件重入；open中注销后配对close。发布失败、错误路径/重复注册、失败
close和没有确认unlink回调的namespace错误分别处理；故障保留对象，不重试
可能已属于别人的路径。解锁失败在解除单核调度锁前发布全局故障并通知
读者，等待者不能先进入队列；之后拒绝API，保留lower和队列。调用仅任务
上下文，拒绝IRQ/同锁重入。worker以后必须先释放USB owner再投递。

新增 `usb_hid_input_keysym/event`：明确选择US level-one未组合X11 keysym，
与modifier/lock原始事件分开；支持标准字母/数字/标点、控制/导航、F1..F24、
keypad、左右modifier及Menu/Power。0x32/0x64、international/language和
其他未映射usage返回ENOTSUP，不修改输出。HID value1/0转换为项目
PRESS0/RELEASE1，鼠标保留有符号相对位移和三按钮，wheel置0；HID ERROR
返回EPROTO、非法字段EINVAL。该层不碰USB/class/DMA。进一步核对上游后
明确：键盘原始code接口本身没有强制统一命名空间，本USB适配采用X11；
legacy virtio helper沿用kbd_codec枚举，不能把三种数值体系混用。

验证证据：

- `tests/input/run_tests.sh` 实际上层/转换配OS/VFS模型，两种wheel ABI
  各256个独立数值键码预期、100轮两个确实进入semaphore等待的pthread
  到达/断开竞态、1000轮环回绕、16读者/设备/255容量、全读者原子背压、
  完整记录/padding、poll关联/HUP/排空、旧inode/pending open、回调重入/
  open内注销、发布/注销/close失败及解锁前故障隔离通过ASan/UBSan。
- 17份行为错误实现全部编译后被拒绝：16断言、1 ASan；前后未修改基线
  退出0。覆盖覆盖式/部分广播、部分记录、旧inode/UAF、过早释放lower、
  IRQ、错误路径注销、清除quarantine、丢HUP、padding、按下/松开反转、
  HID usage误当keysym、鼠标符号错误、调度保护/全局故障和HID ERROR。
- 默认关闭及六种非法依赖拒绝、完整构建配置隔离脚本和完整USB suite
  通过，原202个HID编排及173个storage诊断均回归。
- base/wheel两种ARM64正常库、ELF和镜像构建通过，两个独立ELF保留全部
  12个上层/转换API并链接真实OS/VFS/同步实现，未定义符号为空。正常BSP
  仍未提取/调用输入API。既有RWX LOAD告警保留，镜像未加载板卡。

本机证据（`/tmp`不是永久发布物）：

- `/tmp/sinxos-input-upper-test-20261219.log`
- `/tmp/sinxos-input-mutations-20261219.py`、同名目录内结果/编译/运行日志。
- `/tmp/sinxos-input-build-config-20261219.log`
- `/tmp/sinxos-input-usb-regression-20261219.log`
- `/tmp/sinxos-input-arm64-build-20261219.py`、
  `/tmp/sinxos-input-arm64-20261219/result.json`及两组构建/API ELF证据。
- `/tmp/sinxos-input-manifest-20261219.json`、
  `/tmp/sinxos-rpi4b-driver-checkpoint-20261219-input-upper.md`。

仍无实际BSP输入调用/节点绑定、常驻HID worker、布局/控制台、QEMU内核运行
或新键鼠真机验收；主机OS/VFS模型不替代实际内核/真机运行。下一步接显式
板级start/poll/stop、待投递CPU事件与释放/节点注销顺序。原SD/CRC→WLAN
两轮→只读pinctrl/core→指定USB RAM/独立CRC恢复条件及全部20类硬件范围
继续保持，未把输入适配或部分诊断通过当成全硬件完成。

### 2026-12-19：HID 私有输入 worker 与实际 USB/OS 组合（未接板级启动、未上板）

新增 `drivers/input/usb_hid_inputdev.c/.h` 和默认关闭的 `USB_HID_INPUTDEV`，
依赖 `USB_HID_INPUT && SCHED_WORKQUEUE`。显式register只创建一个keyboard或
mouse节点和单任务私有队列，start/stop异步请求按代数处理旧会话；无自动
探测/端口选择。每轮最多32次动作，1..100ms间隔至少一个tick，NAK/空报告/
类ENOSPC均有预算。所有transport回调返回前释放共享owner，再checked
enqueue；EAGAIN保留同一CPU事件，不重放报告或读取下一条。

停止依次close硬件/恢复逻辑电源、排空旧输入、生成释放、排空释放、retire
并释放guard。open失败也必须配对一次close。callback内stop/start不递归
执行worker，结束交接原子核对请求，快速stop/start不会略过旧会话关闭。
cleanup不确定时保留对象与guard，停止worker/喂狗，不重试close/release/
retire；keepalive失败只调用一次，仍尝试一次硬件关闭。重排失败先尝试关闭，
仍有慢读者pending时报告cleanup_error并保留现场。
内部等待/停止用独立正状态，不与transport errno混淆；submit EAGAIN以及
submit/poll/read ECANCELED均按失败关闭，不自动重试。

新增在输入锁内查询的retained API。unlink后的旧文件仍持有lower时保留
待投递事件，确认无接收者才明确计数丢弃；不删除新注册的同名设备。关闭
后的unregister同步取消、注销节点、释放私有队列；cancel返回1为本树已等待
回调结束的成功语义。旧文件关闭前拒绝复用lower。控制mutex解锁故障在解除
调度锁前发布隔离，失败后不得继续请求。

指定端口引擎内部拆为open/close-hardware/finish，原storage/HID诊断保持
顺序和准入；没有新增runtime API。已完成以下非真机检查：

- 两种wheel ABI各200轮键鼠启停、42个隔离故障；还覆盖CPU背压、快速代数/
  callback请求、有界空报告/NAK/ENOSPC、guard失败期间慢读者、旧unlink
  文件/同名替换、取消/队列释放及pending任务取消。ASan/UBSan通过。
- 实际worker/input upper/adapter/BSP helper/共享owner/HID class/xHCI，
  每种ABI各18个LS/FS/HS root/最近或继承TT会话、4个wire失败、2个隔离
  close/Halt失败、1087次owner-free输入加锁检查；从真实字符设备read核对
  X11 Shift_L/a与press/release及鼠标-127/127位移。只有OS与硬件/USB设备侧
  和已寻址transport接入建模，不包含实际端口/电源/watchdog绑定。
- 实际组合补验了绑定前open失败：helper可保留DMA但尚无class，read的
  ENODEV转为空队列、release的ENODEV转为无输入可释放；最终retire仍要
  独立确认slot/endpoint DMA已停止，不能凭空队列释放DMA。
- 16种故意破坏行为的实现均在两种ABI编译后被断言拒绝，前后未修改基线
  通过。完整USB suite回归（含202 HID和173 storage实际诊断场景）及配置
  隔离通过；默认关闭保持，新增缺adapter/缺workqueue两种配置拒绝。
- 两种ARM64配置正常库/ELF/镜像与独立保留19个API的ELF链接通过，
  `nm -u`为空。三个指定端口storage/键盘/鼠标诊断正常ELF实际提取相应
  BSP/helper入口。既有RWX LOAD告警保留，正常BSP仍无输入worker调用。

| 构建 | 镜像 SHA-256 |
| --- | --- |
| 输入worker，无wheel | `3fcac15509bce1b15b2ad10c1d95f008f424884c3f375f93d6ed67e202d5ffdc` |
| 输入worker，有wheel | `91ecfea80c73606c01d5d61f801a8f78b8a501ca94645154fa6e6bd0109c7d7d` |
| 指定存储诊断 | `b226fa20dba3e6fa978a62f691ad10fe83307209d48fa749715e0af7d2def229` |
| 指定键盘诊断 | `631c56460135bed50942ab16b3a66e7e08f2bd235540551978e4ae6b0ccfc52b` |
| 指定鼠标诊断 | `3d5375105eff011edfa1ca31f3e983e7588154092fda03850c3f9bee083db4e4` |

选择器身份1234:5678仍只是构建夹具，未获得物理目标/供电授权。证据保存在：

- `/tmp/sinxos-hid-worker-input-tests-20261219.log`、
  `/tmp/sinxos-hid-worker-composition-20261219.log`、
  `/tmp/sinxos-hid-worker-usb-regression-20261219.log`。
- `/tmp/sinxos-hid-worker-config-20261219.log`、
  `/tmp/sinxos-hid-worker-mutations-20261219/`、
  `/tmp/sinxos-hid-worker-arm64-20261219/`、
  `/tmp/sinxos-hid-worker-target-arm64-20261219/`。
- `/tmp/sinxos-hid-worker-manifest-20261219.json`、
  `/tmp/sinxos-rpi4b-driver-checkpoint-20261219-hid-worker.md`。

本轮只以115200被动读取`/dev/ttyUSB0`三秒，0字节、0写入；原始文件为
`/tmp/sinxos-hid-worker-passive-uart-20261219.bin`。没有发送reset/load、
覆盖SD、修改U-Boot环境或进行真机验收，原SD启动恢复仍未确认。

**下一依赖是共享PM watchdog协调，而非直接启用常驻入口。** USB诊断
调用raw PM接口，WLAN runtime使用`/dev/watchdog0`；该设备现在仅全局mutex，
没有per-file lease，一个客户端STOP会停掉同一硬件guard。必须实现真实的
多客户端准入/期限/失败隔离，不能用布尔授权或is_running快照伪造独占。
随后接显式BSP端口/电源/guard回调与启动、物理恢复和指定键鼠验收。非boot
解析、完整USB3/USB-C、IRQ/热插拔及其他19类缺项仍在清单中；完整20类目标、
原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立CRC恢复顺序保持。


### 共享 PM watchdog 协调器：2026-12-19，模型与链接通过、未上板

已在原raw PM接口内接入默认关闭的 `BCM2835_PM_WDT_GUARD`，PCIe bringup
与PM字符设备显式依赖。一个PM窗口、最多16个稳定对象地址标识；管理器不
解引用保留调用者。每个raw调用者和每个open/dup有独立CNTVCT绝对期限，
物理重装始终取最早值；STOP只撤本调用者。健康驱动不能把另一个失败驱动
的期限延长。没有后台自动喂狗；IRQ/SMP/nonflat拒绝，锁等待有界。

active/uncertain close返回EBUSY并保留上下文；dup只继承超时，不复制所有权。
GETSTATUS继续报告物理ACTIVE/timeleft及本文件timeout；WLAN不再因已协调
peer的物理ACTIVE而直接拒绝，真正准入交给START。未知reset mode、活动
租约期间的raw timeout/restore拒绝。USB报告新增guard_released，保留
watchdog_stopped的物理含义；peer仍在时可PASS且后者为0。

计时源、期限、MMIO或同步错误锁定故障，正常调用者不再喂狗。STOP可能已
关闭/延长硬件但读回或解锁失败时，保留原租约并按原最早期限作一次保护性
重装，不给新完整interval。66个PM tick交接余量、读回和末次CNTVCT上界
核对用于拒绝丢写及异常慢交接。显式reset/poweroff/reboot在故障后仍可
请求并进入terminal，正常路径不能覆盖短复位。硬件损坏也可能使保护性写入
失败，此时仍保持fault，不能宣称保护已确认。

此次调用路径审计修复了故意超时诊断的active close：BSP保留同一个文件
直到复位；提前取消只停止该文件。模型下正常watchdog诊断、提前取消重装、
超期仍拒绝撤销保护均通过。历史2026-12-17真机watchdog结果属于旧实现，
不作为新协调器验收依据。

验证证据：

- 实际coordinator/raw/字符设备/reset/BSP watchdog诊断组合，1600租约周期、
  raw与两个文件同时存在及dup、19隔离故障、51逐寄存器边界；IRQ、重入、
  锁获取/解锁、未知reset mode和terminal准入通过。
- 14种故意破坏行为的实现均编译成功并被断言拒绝，前后未修改基线通过。
- 实际selected-port/owner/helper/Hub/HID/config/xHCI/PM组合24个成功会话，
  覆盖root/Hub、LS/FS/HS、初始供电和键鼠。失败Halt保留USB租约后，健康
  peer反复续期仍不能跨过USB原期限；USB成功释放后peer物理保护保持。
- 完整USB、WLAN两模式、两种输入ABI及配置隔离回归通过；四个shell变体
  验证物理watchdog_stopped与guard_released分开报告。WLAN transport中的
  GETSTATUS/文件API仍为桩，不能当作真实并发设备运行。
- 两种输入ABI、指定storage/键盘/鼠标和WLAN+HID同配置共六种ARM64正常库、
  ELF/镜像，以及两个独立保留33 API的ELF通过，无未定义符号；正常ELF
  实际提取协调器，组合ELF同时提取WLAN open/close与指定HID入口。
  既有RWX LOAD告警保留。常驻输入worker尚无BSP启动调用。

| 构建 | 镜像 SHA-256 |
| --- | --- |
| base | `d580030b25781ba5a670134e557b038803d1d77568aea654c0feea88b26effa8` |
| wheel | `4f292b2889cc365b26de7198344053bac4e04d5fe16679bdff63c5716715f9ac` |
| hid-mouse | `be97c7186fe8ed86bc8b6cd91b0c9b663963a873cb690a8aabbd71bca2e4ab93` |
| storage | `67ab12020b4b077a048d12423d8f84ffdd788a291751736d7d9bce12932fd225` |
| hid-key | `d2a94533c6217f392dc7b95d75bde7f1cb72f0d3793394efdc0fb369c470f3ea` |
| sinxos-pm-guard-combined-arm64-20261219 | `e5e30c37d3b3433730980f45eb1f919b4e6a7904a5a05aa1d97925185219f7ff` |

证据位于 `/tmp/sinxos-pm-guard-tests-20261219.log`、
`/tmp/sinxos-pm-guard-usb-combined-20261219.log`、
`/tmp/sinxos-pm-guard-usb-20261219.log`、
`/tmp/sinxos-pm-guard-wireless-20261219.log`、
`/tmp/sinxos-pm-guard-input-20261219.log`、
`/tmp/sinxos-pm-guard-config-20261219.log`、
`/tmp/sinxos-pm-guard-mutations-20261219/`、
`/tmp/sinxos-pm-guard-arm64-20261219/`、
`/tmp/sinxos-pm-guard-target-arm64-20261219/`、
`/tmp/sinxos-pm-guard-combined-arm64-20261219/`；索引为
`/tmp/sinxos-pm-guard-manifest-20261219.json`。

本阶段没有发送串口命令、加载镜像、覆盖SD或修改U-Boot环境，没有新增
真机证据。1234:5678仍为构建夹具。下一步接共享协调器之上的显式BSP
常驻端口/电源/guard回调与输入节点生命周期；原SD/CRC→WLAN两轮→只读
pinctrl/core→指定USB RAM/独立介质CRC恢复顺序及全部20类硬件范围保持。


### 常驻 USB HID 板级生命周期绑定（2026-12-19，未上板）

默认关闭的 `RASPI4B_USB_HID_RUNTIME` 现提供
`raspi4b_hid_inputdev_register/start/stop/statistics/unregister`。register要求
显式八字段selector、节点路径、队列长度和间隔，只创建CPU节点及私有队列，
不触USB/PM MMIO。start异步由单worker在共享owner内执行两个PCIe门禁，
打开唯一指定root/已识别Hub child，继承原目标/供电/私有DMA契约。供电额度
必须来自调用者，不能由描述符需求推导授权。无默认目标、节点或供电。

公共PCIe bringup/能力诊断已移到同一owner包装，实际硬件body要求已持owner；
其准入拒绝运行、保留或正在排空输入的控制器。停止先恢复端口逻辑电源并确认
Halt，再排空旧输入、生成并排空松键/松按钮、退役helper和释放本PM租约。
即使Halt已完成，CPU背压期间仍保留controller reservation。OS输入上层
始终在controller owner外调用；binding控制拒绝持owner、IRQ和重入。

打开失败也配对close/read/release/retire；未绑定的ENODEV仅作为空输入，
不能绕过DMA/slot退役。busy打开不得读/关/退役其他helper。guard启动写入
失败可能并未武装硬件，保留软件故障不等于已获得硬件保护；STOP/guard/
owner或清理不确定时不再自动重试和续期。健康peer不能覆盖失败USB租约的
原期限。旧输入文件可在注销后排空，之后非零空读按既有契约返回ENODEV，
最后reader关闭前拒绝复用lower。

本阶段主机组合链接真实binding/worker/input upper/adapter/VFS、PCIe owner
包装及准入、指定端口/Hub/helper/HID/config/xHCI与PM coordinator/raw。
**仅PCIe硬件body、内核、MMIO/DMA及USB设备侧建模；不能据此宣称真实PCIe
重建或键鼠已通过。** 两种wheel ABI各通过：

- 24个root/Hub、LS/FS/HS、初始供电/键鼠会话和4次同板重复启停；实际字符
  设备read核对Shift+a press/release、有符号鼠标位移及松按钮。
- 29个独立故障/准入场景，覆盖PCIe门禁、打开/control/command、rollover/
  STALL、Hub disable/power、失败Halt、到期peer、PM启动/STOP丢写、满16租约、
  owner/binding解锁、其他helper占用、旧reader与持owner控制。
- 成功会话874次owner-free输入加锁检查；Halt后CPU背压期间PCIe和USB公共
  诊断无MMIO/PM写入，释放本guard后peer仍受保护。
- 15种行为错误变体全部在两种ABI编译成功并被断言拒绝，前后未修改基线
  通过；涵盖跳过PCIe门禁、注册触硬件、早撤预约、窃取peer输入、跳过close/
  retire/guard及忽略owner/binding故障。完整input/USB、PCIe核心及配置隔离
  回归通过。

ARM64验证包含两种输入ABI的正常库/ELF/镜像及独立保留51 API的ELF，另有
仅PCIe、原root/Hub、storage、键盘和鼠标六种兼容镜像。全部链接无未定义
符号，既有RWX LOAD告警保留。runtime-only配置未启用HID_SELFTEST；正常ELF
随xHCI对象包含runtime transport，但没有BSP输入binding或启动调用。独立
API ELF才强制提取输入binding/worker，不能把这个链接证据写成正常启动
已经注册输入节点。

| 构建 | 镜像 SHA-256 |
| --- | --- |
| runtime-base（无启动调用） | `7176e53658c438a69be8814fc38ac944b335d7cd76130877e796c572327e2641` |
| runtime-wheel（无启动调用） | `5bb0931c1f71e7c09235d579456902abea9ef2051a16b41824fc775b25f560a8` |
| compat-pcie-only | `eb991c1daa1231ec31dc8c47fa5d18812a8b7cf27d920a0d5d86e61b095a9c0a` |
| compat-root | `6aeede7ed5d1fd290a0685a0c1cb1fcdd46847ea6fcbbd11b10a1b7016847498` |
| compat-hub | `6941d0a0e663a769ea81013d3c45b9788332185dcfb95f95be7dcd17f8273a5f` |
| compat-storage | `82d1d6c98dfd44560a5c819564456a2da1bc5cc7da1d99b2e8d689f6dd01e664` |
| compat-hid-key | `8cbd4c77b35c4d2bcd6848b2c93562f82bb7ea00d42a933d83999007d4d08d63` |
| compat-hid-mouse | `7b48676a1f6c56511956133edfe73abe377dc372b1873f4affdb59808612dd0f` |

证据位于 `/tmp/sinxos-hid-board-runtime-tests-20261219.log`、
`/tmp/sinxos-hid-board-runtime-input-regression-20261219.log`、
`/tmp/sinxos-hid-board-runtime-usb-20261219.log`、
`/tmp/sinxos-hid-board-runtime-pcie-20261219.log`、
`/tmp/sinxos-hid-board-runtime-config-20261219.log`、
`/tmp/sinxos-hid-board-runtime-mutations-20261219/`、
`/tmp/sinxos-hid-board-runtime-arm64-20261219/` 与
`/tmp/sinxos-hid-board-runtime-compat-arm64-20261219/`，统一索引为
`/tmp/sinxos-hid-board-runtime-manifest-20261219.json`。

本阶段没有发送串口命令、加载镜像、写SD或修改U-Boot环境，没有新增真机
证据。1234:5678仍只是构建/模型夹具。下一步接显式CLI/boot启动/控制入口
及端到端验收，然后依次完成原SD/CRC→WLAN两轮启停→只读pinctrl/core→
指定USB RAM/独立介质CRC，再验收指定键鼠；布局/控制台、非boot、IRQ、
热插拔、完整USB3和其余20类范围内缺项继续保留，不把API绑定当作全硬件完成。

### 2026-12-19：显式 usbhid shell 控制与读取入口（模型/正常镜像，未上板）

`scripts/build_rpi4b_cli.sh --usb-hid-runtime --evidence` 生成独立的
`raspi4b-cli-pcie-test-bringup-xhci-hid-runtime-evidence` 镜像，默认仍关闭。
实际shell通过通用扩展命令表提供 `help usbhid` / `usbhid --help`，
通用库不引用板级或USB代码。元数据在读取输入前验证，不能覆盖内建命令。
runtime跳过启动时的PCIe bringup和广泛xHCI硬件诊断，保留纯DTB资源报告；
只由显式start请求后的worker打开指定端口。Kconfig/CMake/CLI拒绝混用
Hub、存储或HID启动诊断。没有默认节点、物理目标或供电额度。

命令格式如下；大写字段是待填参数，不能原样作为真机命令执行：

```text
usbhid register PATH ROOT,HUB,VID,PID,CONFIG,INTERFACE,PROTOCOL,MA QUEUE INTERVAL_MS
usbhid start
usbhid status
usbhid watch PATH COUNT TIMEOUT_MS
usbhid stop
usbhid unregister
```

所有数值接受十进制或`0x`十六进制，拒绝符号、溢出和缺失/多余字段。
八字段沿用显式selector约束，HUB=0为root直连，CONFIG为配置描述符索引，
PROTOCOL=1为boot键盘、2为boot鼠标。MA是明确提供的供电额度，不从设备
声明反向生成授权；VID/PID必须来自指定外设。PATH为显式`/dev/`节点，
QUEUE=1..255，INTERVAL_MS=1..100。一次只注册一个键盘或鼠标。
register只创建CPU输入节点和worker，start/stop返回值只表示异步请求结果。
应查看status的state、requested、closed、hardware_closed及operation_error/
cleanup_error，不能把`error=0`当作硬件PASS。state数值为DOWN=0、
STARTING=1、UP=2、STOPPING=3、FAULT=4、RETIRED=5。
输入状态和transport状态是先后取得的独立快照，不是原子联合快照。

watch仅打开本命令成功注册的同一路径，非阻塞读取COUNT=1..32个完整事件，
TIMEOUT_MS=1..5000。看到WATCH后再产生输入；输出KEY的X11 code/type或
MOUSE的buttons/有符号x/y，不做布局或控制台注入。每次read前后检查同一个
绝对期限及时间倒退；仅EAGAIN才有界等待，冻结时钟也不能永久占住shell。
部分、零长及期限后的记录不发布，不自动重试读取/睡眠错误，不自动启停。
WATCH-END会分别报告已输出数量、读取错误和关闭错误；数量不足返回超时，
已输出的完整事件不因此撤销。stop后如仍有读者背压，须排空旧输入/松键，
等closed=1再unregister，不能仅凭hardware_closed=1提前归还资源。

watch的open返回EUCLEAN或close结果不确定时，静态file保留且不再覆写/重试，
binding被永久隔离；后续控制和statistics可能直接返回EUCLEAN。worker下一次
keepalive失败后尝试一次硬件关闭、旧输入读取和释放，不再续期或retire，
保留输入对象、controller reservation、DMA及原guard租约，供外部恢复。
不得用新register/start来掩盖此故障。若故障发生在尚未武装guard的DOWN状态，
看门狗不一定活动，不能承诺自动复位；已有guard的硬件故障也不能保证复位成功。

本阶段验证：

- 实际通用shell完整循环、parser、扩展发现/帮助/分发、非法元数据及内建
  冲突检查通过，坏表在读取输入前拒绝。
- 两种输入ABI的实际命令/VFS/时间模型通过严格解析、异步错误状态、键鼠
  完整记录、重入及14个隔离open/read/clock/sleep/close故障。
- 每种ABI新增24个实际命令→BSP→worker→input→owner→指定USB/PM组合
  会话，读取Shift+a按下/释放及有符号鼠标位移/松按钮；register/start请求
  本身不写USB/PM。既有24会话、4次同板启停和29故障保留，总1738次owner外
  输入加锁检查/ABI。另一个隔离子进程确认reader close失败后file保留、
  只做一次Halt、不再续期/退役、guard和controller reservation保留。
- 实际board shell的5个console/resource/exit模型确认命令可见且不调用
  自动PCIe/xHCI硬件诊断。20种错误变体全部编译并被拒绝，14种命令变体在
  两种ABI检查，另有3种通用shell和3种boot变体，各有前后通过基线。
- 完整input、shell、USB、配置隔离回归通过。六种正常ARM64库/ELF/镜像
  链接通过，runtime两种ABI实际提取命令、binding、quarantine、worker、
  input、HID/USB与PM协调器；boot反汇编未调用自动PCIe/xHCI硬件诊断，
  所有ELF的`nm -u`为空，既有RWX LOAD告警保留。QEMU普通shell输入通过，
  该测试不含USB硬件。

| 正常构建 | 镜像字节数 | 镜像 SHA-256 |
| --- | ---: | --- |
| runtime-base | 765952 | `549710b5a5a62117c96048b91f9b6e9ae6dab554ebc5abd2e2aaf9a0ed96fdb8` |
| runtime-wheel | 765952 | `1841efbdd3d2523d9fe82ee37cc246381dde674eb0b38801a0b055c764f65766` |
| QEMU普通shell | 409600 | `77b69e6b675b2d3c96231fa07bd79d66d5a7f926453e6c7927cf3d77a676ec7c` |
| storage构建夹具 | 1069056 | `79940d410d02b1f2249bd5a6f2ff4c1e2d95eae14fc2ebe8f50d6e70d61b25ca` |
| keyboard构建夹具 | 733184 | `8231bcc37d3380c862ba4a0755a009113fbe60c6aa50bb61132f3d286a925c26` |
| mouse构建夹具 | 733184 | `bf1797aac6e453b9bea94ebfb400a7a2bb92747d84c0c473e51a51b524a3c1ad` |

证据日志为`/tmp/sinxos-hid-command-{input,shell,usb,config,board}-20261219.log`、
`/tmp/sinxos-hid-command-qemu-input-20261219.log`；反向控制与正常构建分别在
`/tmp/sinxos-hid-command-mutations-20261219/`和
`/tmp/sinxos-hid-command-arm64-20261219/`。源码、脚本、日志和产物哈希索引为
`/tmp/sinxos-hid-command-manifest-20261219.json`，阶段交接为
`/tmp/sinxos-rpi4b-driver-checkpoint-20261219-hid-command.md`。

本阶段未发送串口命令、加载镜像、覆盖SD或修改U-Boot环境，没有新增物理恢复
及键鼠验收证据。1234:5678仍只是构建/模型夹具，不是物理目标或供电授权。
下一步先恢复原SD启动/CRC，必须看到`SD: FAT root mounted read-write`，
再按WLAN两轮启停→只读pinctrl/core→指定USB RAM/独立介质CRC→指定键鼠
顺序验收重复启停、输入及失败恢复。GENET千兆CRC、GPIO写入/IRQ、I²C实际
platform、SPI/PWM、WLAN关联、蓝牙、显示/音频/GPU、CSI/DSI、OTP/SMP等
全部20类范围的缺项继续保留；显式CLI或正常ELF通过不代表全硬件支持完成。

### 2026-12-19：normal SPI 公共轮询核心（未接BSP/OS、未上板）

`drivers/spi/bcm2711_spi.c/.h` 在默认关闭的 `BCM2711_SPI` 下提供真实控制器
核心，来源、固定上游版本/源码SHA-256、许可及接口契约见
[SPI README](../drivers/spi/README.md)。适配Apache NuttX的FIFO字节路径，
另按官方BCM2711手册第9章核对寄存器、64字节FIFO、TA、DONE和分频编码。
模型不沿用上游header的16字节常量，生产路径仅根据TXD/RXD推进。

覆盖normal SPI0/3/4/5/6的共同寄存器协议，不等于AUX SPI1/2或slave。
支持8位MSB first、mode0..3、native active-low CS0/1、一次1..65535字节的
连续片选；NULL tx发送0xff，NULL rx仍排空接收，可原地收发，拒绝部分重叠/
指针范围溢出。调用者必须保证控制器、映射、整组pin、外部接线及持续固定
父时钟归属，包括故障时；没有固定150 MHz或瞬时clock snapshot假设。

initialize和uninitialize只读CS/CLK/DLEN/LTOH/DC。初始DMA/IRQ/TA/LoSSI/
双向模式、极性或RX队列等未知状态拒绝，不清理其他owner。寄存器只表示
TX有空间，不能证明没有其他owner的待处理TX，BSP仍须确认静默/排他。
transfer先核对完整原配置，漂移则不写硬件并隔离；分频向上取偶数，65536
编码为0，记录向下计算的actual与向上计算的ceiling。板级还须保证APB和指定
外设的频率及电气条件。TA/配置核对后才写FIFO，收齐输入、没有多余RX且
DONE后才成功；中间TX耗尽的DONE不提前结束请求。

总期限1..1000000微秒，每次MMIO前后核对同一期限、时间倒退和有限操作预算，
冻结时钟有界，超过期限才读回的字节不发布。每次尝试改动后，用独立10 ms/
操作预算清理：先清TA并读回，才清FIFO/恢复其余寄存器，最后核对完整原状态。
丢失停止写入或读回失败时不继续改配置；不确定恢复返回EUCLEAN并保留FAULT/
board资源。显式recover只停机/恢复，不重放传输。传输错误与cleanup_error/
restored分开记录，FIFO计数和已发布RX前缀不证明外设状态或电气恢复。

本阶段ASan/UBSan的独立设备侧FIFO/移位模型共494场景：四模式/两片选，
长度1/2/15/16/63/64/65/129/65535，64字节TX/RX满载，原地/dummy/discard，
19个请求拒绝、25个只读准入拒绝，37处MMIO故障各覆盖失败写未生效/已生效，
5个初始化读失败，以及超时/时钟冻结/倒退/晚FIFO字节/额外RX/丢写。检查
重入拒绝、不重放、先停机再恢复、FAULT期间无新MMIO和显式恢复后的可解除。
16种错误变体全部编译并被断言拒绝，修改前后基线通过，冻结预算变体由独立
模型操作上限捕获。配置回归确认默认关闭，SMP/nonflat/非ARM64明确拒绝。

两个ARM64配置（QEMU普通shell、真实板runtime输入shell）均构建实际SPI
驱动库、正常ELF/镜像和独立强制四API ELF，全部`nm -u`为空。正常ELF没有
提取SPI对象或启动调用；四API只在独立ELF显式保留，不能当作板级接入完成。
既有RWX LOAD告警保留。

| 配置 | 正常镜像 SHA-256 | 独立四API ELF SHA-256 |
| --- | --- | --- |
| QEMU普通shell + SPI库 | `c18b416309af296812e0261286f30c2a710aaf9472de45e7d54949f9343928b9` | `d3b2c24b9824fc1afa9af5127a7ddf02b2d6ca431be20fa3eec303f8e761d1d6` |
| HID runtime + SPI库 | `1bdb10ae98717c1769a156ada810ea632b1c539085a383c14f3e59254e5046e2` | `8d39e56eb7c46f58e89157c492bdf0f9fed893bac2fbe44ae73a5e2e32e5b57e` |

日志为`/tmp/sinxos-spi-core-{tests,config,mutations,arm64}-20261219.log`，
源码参考、反向控制和构建产物分别在`/tmp/sinxos-spi-sources-20261219/`、
`/tmp/sinxos-spi-core-mutations-20261219/`和
`/tmp/sinxos-spi-core-arm64-20261219/`；统一哈希索引为
`/tmp/sinxos-spi-core-manifest-20261219.json`。

本阶段只对CP2102N串口做115200/8N1、5秒被动读取，0字节、0写入，未观察到
可靠prompt；原始结果为
`/tmp/sinxos-rpi4b-passive-uart-post-hid-command-20261219.bin/.json`。
没有加载镜像、SD写入或U-Boot环境修改。原SD恢复仍未确认；既定恢复顺序及
全部20类硬件缺项保持。SPI还缺BSP DTB资源/映射、稳定clock及实际pin
provider、OS master和设备入口、指定外设与逻辑分析仪验收；AUX、IRQ/DMA、
多段跨调用片选、GPIO/active-high片选、LSB first、非8位、3-wire、LoSSI和
slave仍待实现或验收。公共轮询核心通过不代表SPI或全硬件支持完成。


### 2026-12-19：normal SPI 板级 DTB 资源与共享冲突校验（未上板）

默认关闭 `RASPI4B_SPI_RESOURCES` 只依赖DEVICE_TREE/LIBC_FDT，验证Pi 4B
normal SPI0/3/4/5/6的固定MMIO、GIC150 level-high、唯一CPRMAN VPU clock20
及GPIO provider。支持两种绑定compatible、native active-low CS0/1、8位
mode0..3和单lane外设描述，拒绝AUX/slave、GPIO/active-high CS、LSB/3-wire/
dual/quad及未知SPI能力/时序。1..2个显式启用子节点各须有compatible、CS
编号及非零最大频率；未描述外设不推测目标，最大频率不授予稳定父时钟。
完整契约、固定来源/hash及接口见[SPI README](../drivers/spi/README.md)。

按官方手册表94校验35条信号路由，特别区分SPI3..6 CS1的ALT5与其余信号
ALT3；输出signals按信号、devices按CS索引，并给有效mask。GPIO原始范围
保留 `0xb4`，不改DTB、不扩映射、不取得clock/pin/controller，也不注册
总线或发送字节。非排针路线只是SoC描述，仍需实际资源归属与接线。

将I²C原provider、legacy/generic pin归一化、默认状态/未知电气拒绝、其他
启用节点的全部pinctrl状态、GPIO consumer/hog及直接/soc MMIO重叠逻辑提取
为 `raspi4b_bus_dtb`。任一resources启用时只编译一次；I²C公开结构/两pin
路由规则保持，并额外拒绝MMIO exclusive-end溢出。两个解析器均在所有
校验成功后才发布输出，没有运行时写入或资源租约行为。

ASan/UBSan直接链接真实SPI/BSP/shared/libfdt，通过105独立用例，含基础DTB
为130个。除五控制器/四mode、所有合法route、单双外设和native零占位，
还覆盖状态/祖先、provider/IRQ/clock/MMIO、未知能力、缺信号、错误CS1 ALT、
pin/GPIO/hog/MMIO冲突、高64位MMIO范围及DTB/失败输出不变。基础DTB真实
状态按下列顺序拒绝：SPI0禁用且有GPIO CS；SPI3..6禁用且无外设；所有
CS组为GPIO output；native/外设的内存变体仍拒绝未修补的UART pinctrl占位。
成功变体仅在主机内存临时禁UART/添加测试外设，绝不保存或部署到板卡。

17种错误源码全部编译成功并被断言拒绝，前后未修改基线通过：GPIO误作
native、CS1 ALT、IRQ/clock、mode丢失、重复CS、零频率、未知SPI能力、缺MISO、
跳过pin/GPIO/MMIO/祖先检查、失败结果发布、额外pinctrl状态、未知电气设置
及MMIO end wrap。所有拒绝均由断言确认，未把编译失败或工具超时计作通过。
SPI原494个FIFO/MMIO故障场景保持；共享提取后的I²C 691单消息/1556 Sr、
两ABI OS master、75 DTB及两ABI各676生命周期故障场景通过。配置回归检查
default-off及缺DEVICE_TREE/LIBC_FDT拒绝通过。

隔离环境unset CPATH/C_INCLUDE_PATH/CPLUS_INCLUDE_PATH/OBJC_INCLUDE_PATH，
构建SPI资源单独启用的QEMU配置和实际板输入runtime + I²C生命周期的两种
I2C_RESET ABI，共三种ARM64库/ELF/镜像。编译数据库确认shared只出现一次，
SPI资源不依赖MMIO核心；独立ELF显式保留SPI资源，以及组合配置的I²C资源/
initialize/close/recover_close五API，`nm -u`为空。正常ELF没有这些入口，
不能当作板级运行接入；既有RWX LOAD告警保留。

| 构建 | 普通镜像 SHA-256 | 独立资源/生命周期 ELF SHA-256 |
| --- | --- | --- |
| SPI资源单独 / QEMU普通shell | `b112e4ad1b904c2cfc3f544ce6cf55943cfe4abcea2158225e85f5f49419807f` | `a1c457ced64afe3a898c29374d6d217cf4c9cabc13d006f224f420200fd9cb70` |
| SPI+I²C生命周期 / RESET off | `5ad2fa5f3d2440d975a97b50e3c6843aca9cb26833e9686cb6edd84fc0c25755` | `bb515f958a33339c2a6d0838504854879c9ecd4fbd1617856fe4657e7b9314f8` |
| SPI+I²C生命周期 / RESET on | `2287d5eb241e6d5b983dce78e455dfeb4ac767e07a52ad52783d3a01a55fc787` | `782c29b00ad52214a1dae899239bc85a84b43c5e7ef83cacfe1d30ef3b5c2e8a` |

证据索引 `/tmp/sinxos-spi-dtb-manifest-20261219.json`；模型/配置日志为
`/tmp/sinxos-spi-dtb-tests-20261219.log`、`/tmp/sinxos-spi-dtb-i2c-20261219.log`、
`/tmp/sinxos-spi-dtb-config-20261219.log`，反向控制归档为
`/tmp/sinxos-spi-dtb-mutations-20261219/`，三种ARM64归档为
`/tmp/sinxos-spi-dtb-arm64-20261219/`。本阶段无串口写入、镜像加载、SD写入或
U-Boot环境改动，也没有新真机证据。

接下来完成OS SPI接口、实际稳定clock/pin/controller生命周期及指定外设
收发/波形/失败恢复。实际pin provider仍固定拒绝写入，firmware max/瞬时
core观测仍不是持续频率契约。物理恢复保持原SD/CRC→WLAN两轮启停→只读
pinctrl/core→指定USB RAM及独立介质CRC→指定键鼠；GENET千兆CRC、GPIO IRQ、
I²C实际platform、AUX SPI、PWM/蓝牙/显示音频/GPU/CSI/DSI/OTP/SMP等全部
20类缺项继续保留，不把资源解析完成当作SPI或全硬件支持完成。


### 2026-12-19：SPI 有错误返回的任务序列接口（未接BSP生命周期、未上板）

新增默认关闭 `BCM2711_SPI_MASTER`，依赖公共core、SPI_EXCHANGE、单核ARM64
flat。`bcm2711_spi_master_*` 使用仓库现有OS `spi_sequence_s/spi_trans_s`
描述而直接返回errno；没有发布通用spi_dev_s，其void select/exchange接口
及跨调用CS语义尚未实现。没有字符节点、BSP启动调用或默认设备。
契约、配置、接口和限制见[SPI README](../drivers/spi/README.md)。

初始化必须显式提供1..2个完整设备ID/独立native CS/固定mode/最高频率，
BSP另行提供controller/clock/pin归属与固定父频率。最多16片段、总65535
字节；按deselect划分连续CS组，最后一段必须deselect，不跨调用持CS。
全请求在MMIO和分配前检查所有描述符/组、模式/限速、地址及接收别名；
不支持的非8位、delay、hwfeat和command GPIO请求拒绝。两个最多65535字节
CPU缓冲在任何MMIO前取得，所有TX先快照；同组片段只产生一个CS区间，
跨片段TX/RX/原地别名有确定语义，接收只回填完整已收到字节，失败后缀不改。

一次请求共用绝对wire期限，含计划/分配/前组清理；每组停机有独立恢复
预算。完整请求的时钟包装在所有core和组间读取检查倒退，发现后不再
MMIO，必要时保留core故障等owner显式恢复。真实OS timed mutex串行化，
IRQ/同任务重入拒绝；在sched_lock内unlock并先隔离不确定结果，已等待任务
取锁后再次核对。mutex故障不软件重试解锁/清零，外部OS恢复仍是独立条件。
部分初始化/关闭/destroy失败保留对象，PIO临时缓冲不承担controller/pin/
clock归属；CPU缓冲可释放不代表物理资源可归还。失败不重放外部事务。

ASan/UBSan直接链接真实描述符/master/core及原独立设备侧FIFO模型，最小ABI
485场景，可选DELAY_CONTROL/HWFEATURES/CMDDATA字段ABI489场景。包含192个
模式/CS/分组/FIFO长度组合、65535总字节/16片段、跨组发送快照/重叠RX、
26/30预检拒绝、两次内存分配失败、37处单组与74处双组MMIO边界的两种写入
效果、后续组失败停止、组间deadline/时间倒退、外部配置漂移和关闭/恢复。
每ABI四个mutex不确定场景只证明隔离，随后丢弃该独立模拟OS/设备，不能
记录为实际恢复完成。原SPI核心494场景及板级130 DTB场景继续通过。

20种错误源码各在两ABI编译成功并被断言拒绝，前后两ABI未修改基线通过，
不把编译失败或工具超时当通过：设备ID截短/限速/模式、强制尾部deselect、
提前松CS、成功片段计数、失败后缀/错误组回填、dummy字节、描述符RX别名、
CPU缓冲泄漏、mutex隔离/等待者复核/调度排他、请求期限刷新、时间倒退、
非8位、跳过全请求预检、部分RX计数与片段delay均有反向控制。配置suite
验证默认关闭与缺core/exchange/ARM64/flat及SMP共五种拒绝。

环境unset CPATH/C_INCLUDE_PATH/CPLUS_INCLUDE_PATH/OBJC_INCLUDE_PATH，三种
ARM64配置（QEMU普通shell、实际板输入runtime、后者加可选SPI描述字段）
均构建实际SPI master/core库、普通ELF/镜像及独立五API ELF，显式保留四个
master API和BSP resources，`nm -u`为空。普通ELF没有SPI master或资源入口，
不能当作板级接入完成；既有RWX LOAD告警保留。

| 构建 | 普通镜像 SHA-256 | 独立 master/resources ELF SHA-256 |
| --- | --- | --- |
| QEMU普通shell + SPI库 | `ee395c10d004708a2432e689cceceaa21a274c728a1b8298f447efe49aec808d` | `ca5b48833a113d6a6f7083c18631cc12b305ebe5a6ca158285a080266d51eab8` |
| 实际板runtime + SPI库 | `e0f440d42673f270a724f1fdffa94e9d8b8f98f4e0825f92254f638a974f85b3` | `dc31cea108a59f4a735923799c1e2d80e258c0289745d9e9d5daf1196ab438d3` |
| 实际板runtime + SPI可选ABI | `3eb6bec654f0b4f6d8bc74929aea31809b75cb201be477e3e77c5b42107f2004` | `b40715f56dae4b4d3c860012d2611c01043090444c2d2290ef9cb7c9cf1b2709` |

证据索引 `/tmp/sinxos-spi-master-manifest-20261219.json`；模型/配置日志为
`/tmp/sinxos-spi-master-tests-20261219.log`、`/tmp/sinxos-spi-master-config-20261219.log`，
反向控制与ARM64归档为 `/tmp/sinxos-spi-master-mutations-20261219/`、
`/tmp/sinxos-spi-master-arm64-20261219/`。CP2102N串口另做5秒只读采样，
0字节读取/0字节写入，termios未改，仍无可靠prompt；没有盲发reset/load。
记录 `/tmp/sinxos-rpi4b-passive-uart-post-spi-master-20261219.json/.bin`。
本阶段无镜像加载、SD写入、U-Boot环境修改或新真机验收证据。

后续组合BSP资源解析/master/pinctrl的运行生命周期，取得实际可验证的稳定
clock/controller/pin保证，再接显式设备节点和指定外设/逻辑分析仪验收；
通用SPI外设驱动语义、AUX、IRQ/DMA、其他片选/位宽仍是缺项。物理恢复顺序
仍为原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立介质CRC→指定
键鼠。GENET千兆CRC、GPIO写/IRQ、I²C实际platform、WLAN关联、蓝牙/PWM/
显示音频/GPU/CSI/DSI/OTP/SMP等全部20类硬件范围保持。


### 2026-12-19：SPI 板级资源生命周期（未取得实际provider、未上板）

新增默认关闭的 `RASPI4B_SPI_BUS`，组合真实SPI资源校验、任务序列master及
共享pinctrl，要求单核ARM64 flat、实际硬件配置。接口和契约见
[SPI README](../drivers/spi/README.md)。配置必须显式提供完整CS设备mask/OS ID、
精确MMIO和按MISO/MOSI/SCLK/CS0/CS1索引的原pin状态；mode和最高频率来自
DTB。未声明pull保留已知原值，原OUTPUT要求明确隐藏latch；仅CS1时不读取
未使用项。外层API在进入master前拒绝描述符或TX/RX覆盖整个bus资源。

初始化顺序为纯DTB/映射/设备/原pin校验→platform acquire→只读SPI静默快照/
分频预检→整组pin claim/apply→发布；不发送探测。platform必须保证已核对
接线/固件归属、排他静默controller、回调绑定以及覆盖会话和所有失败恢复的
持续固定parent时钟。部分acquire失败也release，release失败保留剩余保证；
瞬时core/min/max观测不能当该保证。实际provider尚未实现，原board只读写入
拒绝保持，选项不启用DTB或注册节点。

关闭先停止发布、master/core确认原状态并完整detach，再检查当前pin、恢复/
释放lease，最后release platform；停机/mutex/pin不确定则保留必要归属和
identity/fault，禁止重新初始化绕过。owner修复原因并确认持续归属后显式
recover_close，只恢复关闭，不重放事务或恢复client。mutex不确定要求外部OS
恢复，不用软件unlock或清零。生命周期操作由owner在全部client静止时串行化。

两ABI的ASan/UBSan模型各244个正常边界、四种故障效果，共976次跨资源注入；
每ABI906个fixture完成原寄存器/latch、锁/内存、pin/platform归还检查，113个
mutex不确定模拟OS仅隔离后丢弃，**不是真实或软件恢复**。直接链接真实DTB/
resources/master/core/GPIO/pinctrl，独立SPI FIFO及GPIO模型要求整组lease、
停机及master detach后才进行运行后的pin恢复、最后release platform。覆盖五
normal控制器native路由、稀疏CS1、完整ID/模式/限速、部分acquire、零/不可
表示parent、正provider错误、外部mux变化、只读拒绝/零写接纳、未知pull、
已知OUTPUT latch及外层bus别名。原494核心、485/489任务、130 DTB场景继续
通过，GPIO全套与I²C全套（含两ABI各676次生命周期故障）回归通过。

17种错误源码各两ABI编译成功并被断言拒绝，前后未修改基线通过：外层别名、
外部pin核对、pin恢复/释放、platform释放/部分acquire、master解绑、精确映射/
设备mask、完整ID、DTB模式/最高频率、固定parent、初始化清理、未指定pull、
正provider和稀疏信号索引。配置suite验证默认关闭和缺resources/master/board
pinctrl/common pinctrl/flat、SMP及QEMU共七种非法配置拒绝。

unset CPATH/C_INCLUDE_PATH/CPLUS_INCLUDE_PATH/OBJC_INCLUDE_PATH后构建两种
ARM64真实库、普通ELF/镜像，以及强制保留四个bus API的独立ELF；编译数据库
核对shared只编译一次，独立ELF包含实际resource/master/core/pinctrl依赖，
`nm -u`为空。普通ELF没有SPI bus运行入口，不能当作板级可用；既有RWX LOAD
告警保留。

| 构建 | 普通镜像 SHA-256 | 独立bus生命周期 ELF SHA-256 |
| --- | --- | --- |
| 实际板runtime + SPI生命周期 | `059b10c93e65acdcda1fa446bb527a125080b1bc5e5c13a917f184f608a27dd1` | `00c39ee2b4b5cd849267ffac7059aa10012cc9006970890c77d0d823fe74b1fb` |
| 实际板runtime + SPI可选描述ABI | `a86dce0439078127b60fb0fc691297a4a1fa25f3f341cc427bb5d4751884f7f0` | `ffebb4164bb9261b1b5426ddf6ee3d5302ef51e0dc571fbefd803e77294741f1` |

证据索引 `/tmp/sinxos-spi-bus-manifest-20261219.json`；测试/配置/反向控制日志
`/tmp/sinxos-spi-bus-{tests,config,mutations}-20261219.log`，归档
`/tmp/sinxos-spi-bus-arm64-20261219/`、`/tmp/sinxos-spi-bus-mutations-20261219/`。
本阶段没有串口操作、镜像加载、SD写入、U-Boot环境改动或新增真机证据。

下一步取得可验证的持续clock/controller/pin保证、显式客户端和指定外设/
逻辑分析仪验收；通用spi_dev_s、AUX、IRQ/DMA及其他片选/位宽继续推进。
物理恢复仍须原SD/CRC→WLAN两轮启停→只读pinctrl/core→指定USB RAM及独立
介质CRC→指定键鼠。GENET千兆CRC、GPIO写/IRQ、I²C实际platform、WLAN关联、
Bluetooth、PWM/显示音频/GPU/CSI/DSI/OTP/SMP等全部20类硬件范围和缺项保持。


### 2026-12-19：SPI 条件性父频率上界（无实际provider/新增真机）

新增core/master/BSP三层显式initialize_ceiling，保留原固定父频率入口。只有
显式上界入口才将parent_hz（或platform.acquire输出）解释为整个会话和保留
失败/恢复期间的持续上界；BSP必须证明 `0 < parent <= upper`、无毛刺/短脉冲，
并核对指定外设容忍SCLK变化、间隙及整个实际范围的APB/CS/setup/hold时序。
固件max/min广告、一次观察或set/get比较都不能自动授予该契约；需要最低
速率、固定周期或其他时序的设备也不能仅凭spi-max-frequency被接纳。

分频按持续上界向上取偶数，planned frequency_ceiling向上取整，保证计算
上界不超过请求值；上界模式actual_frequency=0、frequency_is_ceiling=true。
固定模式保留计算值和false标记。合法请求在首个MMIO前记录计划分频信息，
包括初始配置核对失败，字段不证明实际发出时钟。较低父频率可能使请求超时；
同一个绝对wire期限、冻结操作预算和独立清理预算不因慢时钟延长。原owner/
pin/controller故障隔离、显式恢复关闭和不重放语义保持。

核心ASan/UBSan共1032场景：原494个场景经fixed/ceiling分别执行，加44个
专用场景。独立设备侧模型在每个SCLK半周期轮换五个父频率，检查四mode、
两CS、1/63/64/129字节的分频/半周期界限和完整收发；另验极端divider/零编码、
低频超时、冻结、初始漂移、零上界。极低频算术夹具不用于证明物理吞吐。
master最小/可选字段ABI分别972/980场景（原485/489分别走两路径，另加2个
跨CS组动态父频率/绝对期限用例）。BSP两ABI各1952次跨资源故障、1814个
完整关闭fixture和226个仅隔离后丢弃的模拟OS，不计软件/物理恢复；五normal
控制器的上界传递、速率变化、超时后资源保持与关闭均通过。DTB130场景保持。

11种错误实现各两ABI编译并被断言拒绝：core fixed/ceiling混淆、伪报actual、
丢失上界标记、错误向下取整/减半parent、master丢失ceiling或误选固定路径、
BSP遗漏ceiling传递/状态或误选固定路径。core/master/BSP在两ABI各有前后
基线，共22次变体断言拒绝和12次基线运行。配置源/依赖保持上一生命周期
提交，未新增选项或启动调用。

两种ARM64配置实际重建SPI core/master/BSP库、普通ELF/镜像，以及强制三层
ceiling入口和四bus API的独立七API ELF，实际引用resource/core/master/
pinctrl依赖且nm -u为空。普通ELF仍没有SPI运行入口，既有RWX LOAD告警保留。
构建前unset CPATH/C_INCLUDE_PATH/CPLUS_INCLUDE_PATH/OBJC_INCLUDE_PATH。

| 构建 | 普通镜像 SHA-256 | 独立七API ELF SHA-256 |
| --- | --- | --- |
| 实际板runtime + SPI库 | `4f2dabc0e9dd81d7b3df7a8740b545fa2ee06987140326dba97ccbfc88963788` | `6ef8496e4ce4c7fe96d0eef30347eb465d3117e64b64612e59d069c87f7b8197` |
| 实际板runtime + 可选SPI描述ABI | `d5058b5f5f7c8b7726b20bf04a3cd17e3b947b65c7ac79c994768b2ad1347e9f` | `edb1b0724ea5b002b5d99141080e93c1da49aaa31071fb5dd23d51da7c70ca2d` |

证据 `/tmp/sinxos-spi-ceiling-manifest-20261219.json`，测试/反向控制日志
`/tmp/sinxos-spi-ceiling-{tests,mutations}-20261219.log`，归档
`/tmp/sinxos-spi-ceiling-arm64-20261219/`、`/tmp/sinxos-spi-ceiling-mutations-20261219/`。
[时钟README](../drivers/clock/README.md)记录固件configured/measured区别及
固定v6.12参考，不由这些观测或条件性API声明取得实际持续上界。

本阶段没有串口操作、镜像加载、SD写入或U-Boot环境修改。真实时钟范围/
无毛刺、controller/pin provider、显式设备入口和指定外设/逻辑分析仪验收仍需
继续；通用spi_dev_s、AUX、IRQ/DMA和其他片选/位宽仍未完成。物理恢复顺序
仍为原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立介质CRC→指定
键鼠。GENET千兆CRC、GPIO写/IRQ、I²C实际platform、WLAN关联、Bluetooth、
PWM/显示音频/GPU/CSI/DSI/OTP/SMP等全部20类硬件范围与缺项保持。


### 2026-12-19：AUX SPI1/2 公共核心（未接板级、无新增真机）

默认关闭的 `CONFIG_BCM2711_AUX_SPI` 提供独立于normal SPI的
`bcm2711_aux_spi.c/.h`，按官方BCM2711手册§2.3实现并以Linux v6.12驱动
核对能力和原生CS限制，不复制GPL源码。核心只访问单个AUX SPI块的
CNTL0/CNTL1/STAT/IO，映射窗口 `0x40`；共享AUX ENABLES、IRQ、mini UART和
另一控制器由BSP拥有，核心不触碰。接口为initialize/uninitialize/transfer/
recover，不注册总线、节点或启动调用。

支持mode0/2、MSB-first、1..65535字节、1..3字节可变宽度FIFO包（最多24位）、
四个在途包和显式GPIO CS索引0..31。tx=NULL发送`0xff`，rx=NULL仍排空，
允许tx==rx；部分重叠、别名、地址溢出、CPHA1及未知参数拒绝。固定父频率
和显式持续上界两条路径使用向上取整的 `2*(speed+1)` 分频；过低不可表示
请求拒绝。请求共用一个包含CS断言/setup的绝对期限，清理有独立10 ms/操作
预算。BSP仍须证明AUX单独使能、映射/寄存器/引脚/接线排他、整个失败及显式
恢复期间的父频率契约以及外设实际容忍范围；核心不授予这些条件。

GPIO CS跨FIFO包保持有效。短尾包只有在所有完整包的接收均确认后才入队，
防止完整项静默丢失时把后续短包误计为三个已收字节。完成后先保持当前极性、
关闭并使FIFO保持清零，读回证明空闲/空/BITCOUNT=0才撤销CS，随后恢复并
只读核对完整原CNTL1/CNTL0。失败调用可能已有写或片选效果；清理不确定时
保留fault、cs_pending和资源，后续传输/关闭拒绝，recover只停机/撤销/恢复，
不重放。返回的tx_bytes是已确认FIFO写，rx_bytes是完整发布前缀，寄存器恢复
不证明电气或外设内部状态恢复。

`bash tests/spi/run_tests.sh` 新增独立四槽FIFO/移位器/CS尾部模型，1047个
场景含720个正常组合、24准入、26预检、52个MMIO/CS边界乘五种故障效果260
场景及17个时限/分频/动态父频率场景。健康完成时模型禁止在移位器或CS尾部
结束前停机；静默丢写、部分RX、额外RX、重入和显式恢复均核对。22个错误
源码均编译成功并被断言拒绝，修改前后基线通过；错误覆盖尾包屏障、字节序、
宽度、四包上限、BUSY、停机读回/空闲证明、撤销/停机顺序、极性、cs_pending、
回调错误、丢弃RX排空、分频/片选/CNTL1、速率标记、漂移及故障保留。配置
回归确认默认关闭，非ARM64、非flat和SMP拒绝。

QEMU普通shell、实际板HID runtime及组合配置均构建真实AUX库、正常ELF/
镜像和强制保留四个AUX API的独立ELF；普通ELF无AUX调用，独立ELF `nm -u`
为空，模板对正常ELF的映射检查也确认没有AUX/normal SPI运行入口。既有RWX
LOAD告警保留。

| 构建 | 普通镜像 SHA-256 | 独立AUX四API ELF SHA-256 | 强制组合十一API ELF SHA-256 |
| --- | --- | --- | --- |
| QEMU普通shell + AUX库 | `3c06dc5ab44f4741df48b2b3d93d6d61517a08903b9e1aca090c92e756b6df79` | `e96936b1c3e06ba1bbda2d079cc1bbff375addb402509bb096950246d20788e2` | 不适用 |
| 实际板HID runtime + AUX库 | `d5a65458e62583447798a91a6220a63803d5b33753e6a4ce455a002d0ff527ab` | `1a177aba72cda042b068edd00f23b521f8a40d6b136152cfc5f21b5544d0f2fc` | 不适用 |
| 实际板runtime + AUX及normal SPI库 | `15a9fd5c0f5f4bfd5d4e47e4670ad385b09c43b2b61b3daffc4a22aff08f1724` | `1cbd88d08a46f206f24afe23e19a99a02fefef14308de26bb75426a033708e8e` | `ee63ba257a4a346ce5aa4af59463995cae49aa8eb0ecc0969dfdc5e7833e908d` |

证据索引 `/tmp/sinxos-aux-spi-manifest-20261219.json`；测试、配置、反向
控制和ARM64日志分别为 `/tmp/sinxos-aux-spi-{tests,config,mutations,arm64}-20261219.log`，
产物与源码快照归档在 `/tmp/sinxos-aux-spi-arm64-20261219/` 与
`/tmp/sinxos-aux-spi-mutations-20261219/`。本阶段没有串口操作、镜像加载、
SD写入、U-Boot修改或新增真机证据；CPHA1、native CS、实际AUX资源/共享
gate/clock/pin/GPIO provider、OS入口及指定外设/逻辑分析仪验收仍是缺项。
原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立介质CRC→指定键鼠
的物理恢复顺序及全部20类硬件范围保持。


### 2026-12-21：AUX SPI 板级 DTB 资源只读校验（未接provider/OS、无新增真机）

默认关闭的 `RASPI4B_AUX_SPI_RESOURCES` 在
`bsp/arm64/raspi4b/src/raspi4b_aux_spi_resources.c/.h` 发布唯一的只读资源
验证接口。它要求Pi 4B根、已启用 `/soc/spi@7e215080`、
`brcm,bcm2835-aux-spi`、精确 `0x40`映射、共享GIC input93/中断ID125
level-high、CPRMAN clock20、唯一 `/soc/aux@7e215000` 的8字节门控块及
`#clock-cells=1`、目标引用AUX clock1和GPIO provider。mini UART/SPI1/SPI2
对应AUX_ENABLES位0/1/2；校验得到的SPI1门控掩码2只是待BSP取得的门控
说明，解析器不写gate、不登记共享IRQ。

`cs-gpios`必须显式列出1..32项，每项是GPIO provider、唯一GPIO0..57及
`GPIO_ACTIVE_LOW` raw flag1；拒绝空/错误provider、重复/重叠引脚、其他
极性、损坏长度、`num-cs`不一致。1..32个已启用子设备须有完整compatible、
reg、非零最高频率，只接纳MSB-first单lane mode0/2；CPHA1、CS-high、LSB、
3-wire、非1 bus width和未知能力拒绝。

Pi 4B只准入SPI1的GPIO19 MISO、GPIO20 MOSI、GPIO21 SCLK ALT4路由，目标
只能有一个default pinctrl状态且恰好三根信号；native CE0/1/2不得作为SPI
功能路由。SPI2没有已核实的Pi 4B可用外部路由，资源API明确返回ENOTSUP，
保留公共核心供以后有证据的板型使用。共享总线校验将CS GPIO也纳入占用mask，
检查其他启用节点的pinctrl、GPIO consumer/hog和MMIO重叠；任何失败不发布
输出、不修改DTB，且没有MMIO、gate写、IRQ/clock/pin/GPIO申请或节点注册。

`bash tests/spi/run_tests.sh [真实基础DTB]` 新增86个只读场景。合成夹具
验证单/双CS、mode0/2、可选controller/width及AUX/clock/GPIO/IRQ链、69类
畸形字段/能力拒绝和pinctrl/GPIO/MMIO/重复provider冲突。真实基础DTB中
SPI1禁用返回ENODEV；只在内存启用后仍缺显式CS/pinctrl而返回EINVAL，SPI2
返回ENOTSUP。20个错误源码全部编译成功并被断言拒绝，前后基线通过；错误
覆盖CS极性/重复/provider、num-cs、零频率、CPHA1、设备映射、引脚功能/
额外引脚、CS与信号重叠、漏冲突/消费者、IRQ/时钟链、gate位、slave和失败
输出发布。配置测试确认默认关闭并拒绝缺DEVICE_TREE或LIBC_FDT。

QEMU普通shell和实际板HID runtime配置均实际编译AUX核心与资源模块，生成
正常库/ELF/镜像及强制保留五个API的独立ELF；普通ELF没有AUX核心或资源
调用，独立ELF包含实际资源与核心代码且 `nm -u`为空。既有RWX LOAD告警保留。

| 构建 | 普通镜像 SHA-256 | 独立五API ELF SHA-256 |
| --- | --- | --- |
| QEMU普通shell + AUX资源/核心 | `3c47352d2e5b201f75ea2e245b14e92fbd6c4f4c302e0e3d097d0de053c67aab` | `67a7f197c000634f100c9209835626e7692139e2464623e36aa0072a50caa26c` |
| 实际板HID runtime + AUX资源/核心 | `268955cce85ba7372b01b0a601618557ecb2334007f9b89bdc73806ab7cce317` | `01aa9abb5af555c48d162a57bc19a0d2043890bcd0f9880ce52ad4de163b0473` |

证据索引 `/tmp/sinxos-aux-spi-board-manifest-20261221.json`，日志为
`/tmp/sinxos-aux-spi-board-{tests,config,mutations,arm64}-20261221.log`，反向
控制和产物归档在 `/tmp/sinxos-aux-spi-board-mutations-20261221/` 与
`/tmp/sinxos-aux-spi-board-arm64-20261221/`。仍缺实际AUX gate/clock/pin/
GPIO provider及失败保留/恢复生命周期、OS入口/节点、Pi 4B SPI2路由、
CPHA1/native CS和指定外设/逻辑分析仪验收。没有串口命令、镜像加载、SD写入、
U-Boot修改或新增真机证据；原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB
RAM/独立介质CRC→指定键鼠的恢复顺序及全部20类范围保持。


### 2026-12-21：共享 pinctrl 租约内输出控制（未接外设、无新增真机）

`bcm2711_pinctrl_output(lease,pin,value)` 允许owner只修改本lease当前已应用为
OUTPUT且latch已知的引脚。API先在共用GPIO锁下核对完整记录状态，然后按
GPIO bank写单个bit到原子SET/CLR寄存器，无条件barrier并再次核对function/
pull/level。写回调错误可能已经生效，因此返回EUCLEAN并保留FAULT；静默丢写
由level/state核对发现。请求值等于记录值时仍执行只读核对但不写寄存器。
它不允许操作INPUT/ALT、未知/未申请/复制lease或已FAULT lease，也不改变
mux/pull。共享字段、相邻位和其他lease完全不触碰。

此API只保证单pin的位操作语义，不提供多pin同步、无瞬态或电气链路保证。
调用者必须先满足外设静止，并在需要时满足setup/hold/inactive时序；将来AUX
GPIO CS适配可在此基础上组合租约与迟延/验证，不能把写回调成功当作外设
已接受片选。显式restore仍恢复整组原mux/pull/已知latch，只有在FAULT清除
且硬件核对通过后才可release。

完整GPIO回归覆盖383个原有组操作故障及28个新leased-output故障：每次
输出的写前/写/后读操作、无故障/失败写未生效/失败写已生效/静默丢写/持续
失败，另含相邻bit、GPIO31/32 bank边界、SET/CLR方向、无操作零写、外部
mux/level漂移、复制/未申请/非OUTPUT pin和FAULT隔离。12份错误源码全部编译
成功并被断言拒绝，修改前后基线通过；错误包括允许非OUTPUT或FAULT lease、
跳过前后核对、漏屏障、错bank、反SET/CLR、清除不确定故障及不发布新记录。
`./tests/gpio/run_tests.sh` 全部通过；ARM64实际配置编译pinctrl库、普通
ELF和强制保留 `bcm2711_pinctrl_output` 的独立ELF，普通镜像没有该API调用，
独立ELF无未解析符号。证据索引
`/tmp/sinxos-pinctrl-output-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 强制输出API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + pinctrl输出API | `16fd73742341a7de6393f40ddd8c0f2c1b95d029d7ec08556882fd5a6167f5f4` | `312774ba2ae22478a83617249cedc9c7e35ae5d27dcbd88b1e416da1ff8e3f52` |

该阶段没有外设使用此API，也没有新增AUX/GPIO CS、PWM输出、电气测量或真机
证据；实际AUX gate/clock/GPIO lifecycle及全部20类剩余缺口继续保持。


### 2026-12-21：AUX SPI 板级生命周期组合（无实际provider/OS、无新增真机）

默认关闭的 `RASPI4B_AUX_SPI_BUS` 在
`bsp/arm64/raspi4b/src/raspi4b_aux_spi_bus.c/.h` 组合已实现资源解析、AUX
核心、GPIO/pinctrl租约和显式平台接口。配置包含精确MMIO、共享pinctrl、
三信号与全部CS引脚原state、cs_mask、平台acquire/release/select_timing及
独立poll预算。初始化先纯校验，再由平台取得控制器、整个会话和失败期间的
固定或持续上界父时钟并原子置位共享AUX门控掩码2（保留mini UART位0）；
取得门控后才初始化已停机的AUX核心，随后申请全部信号/CS pins并应用ALT4
信号及物理高、latch已知的active-low输出CS。初始化不产生CS边沿或探测。

核心片选经租约pinctrl的原子输出修改并核对电平，再由平台select_timing
完成指定外设setup/hold/inactive时序；失败可能在CS改变后发生，核心保留
cs_pending并停机/撤销/恢复，不重放。transfer在核心前强制DTB设备mask、
mode和最高频率，并检查描述符/结果/缓冲对整bus的别名；固定和显式ceiling
两条路径沿用核心计算/期限契约。BSP owner串行化接口，本阶段尚无OS mutex或
设备节点。

关闭先调用显式core recover（仅recover_close）并核对原配置/解绑，随后
pinctrl核对、恢复、释放，最后平台归还门控/时钟/控制器。核心FAULT、外部
pin变化、pinctrl恢复/平台release失败都保留必要资源并阻止普通close继续；
owner修复后recover_close只关闭不重放。若pinctrl lease自身FAULT导致CS不能
撤销，bus保留core fault/cs_pending、pins与platform，要求外部确认核心已
停止并显式修复pinctrl，再完成core recover/关闭；不会提前释放平台。

完整SPI入口直接组合真实bus/resources/core/GPIO/pinctrl/libfdt与设备/引脚
模型，覆盖双设备mode0/2固定频率收发、显式ceiling、设备mask/模式/最高
频率、22种非法配置、指针/中断上下文、共享位保留、初始化各阶段故障、正
返回值、pinctrl/平台释放失败、CS时序不确定及pinctrl租约故障外部修复。
15份错误源码全部编译成功并被断言拒绝，前后基线通过；配置测试确认默认
关闭并拒绝缺少resources/core/pinctrl/平台或SMP/QEMU七种组合。

实际硬件ARM64配置实际构建AUX bus/resources/core/GPIO/pinctrl库、正常ELF/
镜像和强制保留五bus API的独立ELF；独立ELF还证明引用 `pinctrl_output` 与
资源解析器，`nm -u`为空，普通镜像无AUX bus/core入口。既有RWX LOAD告警
保留。证据 `/tmp/sinxos-aux-spi-bus-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立五API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + AUX SPI生命周期 | `6579c2606fdc2bae4d885f4d8db4a3716e2ea14bb1a21900f9f03d0d0b4d93b2` | `f8a2e94d6dd66a3b45a976f087befbde1213d2fc34079dc2fd608ad1ddc40999` |

仍缺实际共享AUX门控/时钟platform provider、可写板级pinctrl policy、任务
串行化和OS入口、Pi 4B SPI2路由、CPHA1/native CS及指定外设/逻辑分析仪/
真机验收。没有串口命令、镜像加载、SD写入或U-Boot修改；全部20类范围和
原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立介质CRC→指定键鼠
恢复顺序保持。


### 2026-12-21：BCM2711 PWM 直接数据双通道核心（未接BSP、无新增真机）

默认关闭的 `CONFIG_BCM2711_PWM` 新增独立Apache-2.0
`drivers/pwm/bcm2711_pwm.c/.h`，按官方BCM2711手册第8章实现，Linux v6.12
驱动只用于能力核对，未复制GPL实现。核心覆盖PWM0/PWM1任一实例的两个通道，
映射跨度 `0x28`，使用CTL/STA/DMAC/RNG1/DAT1/RNG2/DAT2；不解析DTB、占用
MMIO映射、使能时钟、申请GPIO/pinctrl、注册节点或启动输出。

初始化只读接受两个通道禁用、DMA关闭、FIFO空且非满、无BERR/WERR/RERR/
GAPO、保留位和CLRF读回异常、range至少2的停机状态，保存完整原控制、DMA、
range和data。固定initialize要求持续固定父时钟；显式initialize_ceiling把
父频率解释为整个输出/失败恢复期间的持续无毛刺上界，不把固件最大值或采样
当作lease。调用者负责range/duty到纳秒/Hz的换算、外设实际范围和输出引脚。

apply同时预检两个通道的range(2..UINT32_MAX)/duty(0..range)/enable/极性/
idle。先核对完整上次状态和STA错误/FIFO状态；若已有通道运行，先清除并验证
两个PWEN，才允许改RNG/DAT；每次写入均barrier/读回，最后写POLA/SBIT/enable
并检查STA。任何失败、静默丢写、读回不一致或外部漂移都尝试恢复原停机快照；
恢复不确定保留对象和FAULT，仅owner修复原因后可显式recover，恢复原状态且
不重放输出。restore也服务正常停止；未恢复到原快照前uninitialize拒绝。

当前只实现直接DAT PWM算法模式；serialiser、M/S、repeat-last、共享FIFO/
DMA、IRQ、双实例协调、PWM0/1 DTB资源/时钟/引脚生命周期和GPIO输出路由
尚未实现。DTB中的PWM0/1仍禁用，不把内部寄存器编程当作实际波形可用。

`bash tests/pwm/run_tests.sh` 用真实核心和独立双通道寄存器模型运行23组
场景及100个MMIO故障边界（初始化、apply、restore的失败未生效/已生效/
静默丢写/持续失败），覆盖双通道共同配置、运行中停机后改写、极性/SBIT、
固定与ceiling、重入、原静态配置、外部漂移和显式恢复。18份错误源码全部
编译成功并被断言拒绝，前后基线通过；配置隔离确认默认关闭并拒绝缺ARM64/
FLAT/SMP。

QEMU和实际板ARM64配置均实际编译PWM库、普通ELF/镜像及强制保留六API的
独立ELF；普通ELF没有 `bcm2711_pwm_*` 入口，独立ELF `nm -u`为空，既有
RWX LOAD告警保留。

| 构建 | 普通镜像 SHA-256 | 独立六API ELF SHA-256 |
| --- | --- | --- |
| QEMU普通shell + PWM库 | `952130fba89608d489d83c37d1db380e4925746488f84021933b1399f63e0d92` | `fe768c9cddb8c11158a90ff9b853180b9bd58a3fc5280eefea0121750fcf34a4` |
| 实际板HID runtime + PWM库 | `bdd10a8e793d9b4e57dfcdc745cc246fe4b62a765b9035658c675d4cfcc5fba6` | `e549c62689580c05e061f4c5710d6cd98d41d7adffd9d53d32467e3839bde9be` |

证据索引 `/tmp/sinxos-pwm-manifest-20261221.json`。这没有实际PWM DTB资源/
clock/pin/provider/OS节点、GPIO复用输出、FIFO/DMA/serialiser/M-S、I²S/
HDMI音频、逻辑分析仪波形或真机证据；PWM/音频真机验收仍缺。本轮无串口
命令、镜像加载、SD写入或U-Boot修改，全部20类范围和原物理恢复顺序保持。


### 2026-12-21：PWM 板级 DTB 资源只读校验（未接provider/OS、无新增真机）

默认关闭的 `RASPI4B_PWM_RESOURCES` 在
`bsp/arm64/raspi4b/src/raspi4b_pwm_resources.c/.h` 只读验证Pi 4B的PWM0
`0x7e20c000` 或PWM1 `0x7e20c800`。要求已启用 `brcm,bcm2835-pwm`、精确
`0x28`映射、父/soc/simple-bus、`#pwm-cells=3`、唯一CPRMAN clock30及
可选成对的assigned-clocks/rate；禁止DMA属性。50MHz assigned-rate仅作为
DTB广告记录，不能授予控制器所需的持续固定父频率或持续上界。

default pinctrl须为一个或两个不同通道选择合法外部路由。按官方手册只接受
GPIO12/18→PWM0_0、GPIO13/19/45→PWM0_1和GPIO40/41→PWM1_0/1的对应
ALT函数；GPIO52/53虽然出现在部分绑定别名中，手册标为内部引脚，本校验
不把它们作为可外部输出。共享总线逻辑归一化mux/pull并核对其他启用节点的
pinctrl、GPIO consumer/hog、直接/soc MMIO冲突。任何失败不发布输出且不改
DTB；解析器不访问MMIO、不取得时钟/pin/GPIO、不启用节点或输出PWM。

`bash tests/pwm/run_tests.sh [真实基础DTB]` 新增68个只读场景，覆盖两个
实例、合法外部路由、单/双通道、assigned提示成对、clock30/映射/无DMA及
56类非法输入，GPIO/MMIO/pinctrl/consumer冲突。真实基础DTB的两个节点均
禁用；仅在内存启用PWM1会先因未解决拓扑返回EINVAL，继续禁用PL011后仍有
其他声明pin/GPIO/MMIO冲突而返回EBUSY，模型不覆盖原DTB以制造成功。16份
错误源码全部编译成功并被断言拒绝，前后基线通过；配置隔离确认默认关闭，
缺DEVICE_TREE/LIBC_FDT拒绝。

实际ARM64硬件配置实际构建PWM核心与资源解析器库、普通ELF/镜像及
强制保留六核心API和资源API的独立七API ELF；普通镜像没有PWM核心/资源
入口，独立ELF实际引用两模块且`nm -u`为空。证据
`/tmp/sinxos-pwm-board-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立七API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + PWM核心/资源 | `d5fe8b00679eea9fda3a4232000cd7f9e1f2f58f8dc0274b41b5ee30a722d354` | `d7bb0c10b6e98ce1741b5ca51f0a889b7e9f17ced5b0d05911da30ec947337e0` |

尚无可写PWM平台生命周期、真实连续时钟/pin/GPIO provider、OS节点、
FIFO/DMA/serialiser/M-S、PWM音频/I²S/HDMI音频或真机示波器/逻辑分析仪
波形验收。本轮无串口命令、镜像加载、SD写入或U-Boot修改；全部20类范围
和原恢复顺序保持。


### 2026-12-21：PWM 板级生命周期组合（无实际provider/OS、无新增真机）

默认关闭的 `RASPI4B_PWM_BUS` 在
`bsp/arm64/raspi4b/src/raspi4b_pwm_bus.c/.h` 组合已验证PWM资源、双通道核心、
共享GPIO/pinctrl和平台契约。平台在完整输出会话及保留失败/恢复期间持有
控制器、映射和CPRMAN PWM clock30，并保证持续固定父时钟或显式持续无毛刺
上界；assigned速率只是提示。初始化先纯检查，平台acquire后才只读初始化
停止核心，再按DTB路由申请pin并设置PWM ALT/pull；不启用输出通道。

apply在进入核心前拒绝未路由的启用通道和bus别名，并只读核对完整pinctrl
租约；外部mux/pull变化会使pin/bus FAULT且禁止输出。核心随后完成两通道
range/duty/极性/idle、停机后写读回及失败原快照恢复；核心FAULT保留bus
FAULT。restore安全停止输出但不归还路由/平台，允许会话内再次apply。关闭
先停输出、恢复/核对并解绑PWM核心，再核对/恢复/释放pin，最后release
平台；任何不确定状态保留资源，owner修复后recover_close只关闭不重放。

完整PWM入口直接组合真实bus/resources/core/GPIO/pinctrl/libfdt与设备模型，
覆盖固定/ceiling、双通道apply/restore/重应用、单路由mask、配置/指针别名、
中断上下文、平台/核心/pin初始化故障、正返回、pinctrl外部漂移、核心MMIO
失败保留/恢复、平台和pin释放失败及显式关闭。14份错误源码全部编译成功并
被断言拒绝，前后基线通过；配置测试确认默认关闭并拒绝缺resources/core/
pinctrl/平台或SMP/QEMU七种组合。

实际ARM64硬件配置编译真实库、普通ELF/镜像和强制保留13个API（六核心、
一资源、六bus）的独立ELF；独立ELF实际带入 `bcm2711_pinctrl_output` 且
`nm -u`为空，普通镜像无PWM入口。既有RWX LOAD告警保留。证据
`/tmp/sinxos-pwm-bus-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立十三API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + PWM生命周期 | `94042c5c7d6dfdd35f77609c9325ee3e00bba16d74f7b4c86ae6c74e827bc661` | `02f8cdafe8ada9e91977cdc8c3978ed5fc44334695d6bf22a36c7494dc4e393c` |

仍缺实际固定/持续上界PWM clock platform provider、可写板级pinctrl policy、
OS/PWM框架节点、FIFO/DMA/serialiser/M-S、PWM/I²S/HDMI音频及真机波形
验收。本轮无串口命令、镜像加载、SD写入或U-Boot修改；全部20类范围及原
物理恢复顺序保持。


### 2026-12-21：mailbox 多 tag 事务与固件 framebuffer 核心（未接显示映射/真机）

`bcm2835_mailbox_properties` 在共享128字节buffer内提交最多10个唯一tag的
单个property消息，支持零长度请求/响应，完整验证响应码、终止字、tag编号/
容量/success位/响应边界后统一发布，解锁失败不发布；超时继续隔离buffer。
原单tag API改为包装该实现。原13种模式保持，新增13种多tag模式及11种编译
成功反向控制。

默认关闭的 `BCM2835_FRAMEBUFFER` 在 `drivers/video/` 中先用一个6-tag原子
消息设置物理/虚拟800x480等尺寸、32位深度、RGB/BGR、alpha并请求分配，再用
2-tag消息取得pitch和虚拟偏移。配置/结果要求精确回显、16..65536二次幂对齐、
非0基址、32位DMA不回绕、size<=maximum_bytes且覆盖pitch*virtual_height、
offset=0；任何失败不发布info。配置可能隐式释放旧firmware缓冲，release为
显式操作且不恢复旧像素。核心不映射CPU地址、不做cache/DMA、不配置HDMI模式/
EDID/blank、不访问像素或注册OS节点。

`bash tests/video/run_tests.sh` 以真实mailbox/framebuffer代码和双事务firmware
模型运行16种模式，覆盖成功分配、全局/单tag失败、修改分辨率、未对齐/
过小/超上限分配、pitch不足、非零offset、二次超时、显式release成功/失败、
预检拒绝和首次超时隔离。11种framebuffer错误源码全部编译并断言拒绝；配置
隔离增加BCM2835_MAILBOX/ARCH_DCACHE缺失拒绝，默认仍关闭。

实际ARM64硬件配置实际构建mailbox/framebuffer库、普通ELF/镜像和强制保留
多tag/configure/release的独立ELF；普通镜像没有framebuffer入口，独立ELF
`nm -u`为空，既有RWX LOAD告警保留。

| 构建 | 普通镜像 SHA-256 | 独立三API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + mailbox/framebuffer | `b52891245fe68ea5edf266970cf7b0b7497428ea01795655d4a11bb630520329` | `cd77f76e32262bd73b5ada4e35bef78ceae1df460cb10fc269001876e898fe93` |

证据索引 `/tmp/sinxos-framebuffer-manifest-20261221.json`。尚无真实Board RAM/
页面映射、cache策略、HDMI模式/EDID/HPD、物理显示验证、空白/电源管理、页翻转、
OS framebuffer设备、PWM/I²S/HDMI音频或GPU/CSI/DSI验收。本轮无串口命令、
镜像加载、SD写入或U-Boot修改；全部20类范围和原恢复顺序保持。


### 2026-12-21：framebuffer CPU表面与脏矩形刷新（未接真实映射/显示）

默认关闭的 `BCM2835_FRAMEBUFFER_SURFACE` 只绑定owner提供的CPU映射与已校验
geometry；owner须证明memory对应info.bus_address且映射cache属性匹配flush。
初始化拒绝非32位、非零offset、非法RGB/BGR/alpha、未对齐CPU指针、pitch或
size不足、32位DMA回绕、mapping<size及对象/内存重叠，失败不发布表面。

API以native-endian32位原始字读写/填充，绝不偷换RGB/BGR/alpha字节。所有
行地址使用firmware pitch；填充后flush首个至末个目标像素的完整范围，包含
其间行padding，flush_all覆盖完整buffer，uninitialize先flush_all再清对象。
read拒绝输出指针覆盖surface。核心不分配/映射/改页表、不操作cache指令、
不释放firmware缓冲，也不保证多个写者或并发显示翻转。

`bash tests/video/run_tests.sh` 新增5x3/pitch28模型，验证填充只改变目标矩形、
单像素读写、脏范围/全范围flush、全部几何/重叠/回绕拒绝、无效矩形零改动及
卸载flush。15份错误源码全部编译成功并被断言拒绝，前后基线通过；配置隔离
确认默认关闭且缺framebuffer依赖拒绝。

实际ARM64硬件配置构建mailbox/framebuffer/surface库、普通ELF/镜像和强制
framebuffer两API加surface七API的独立九API ELF；普通镜像无framebuffer入口，
独立ELF无未解析符号。

| 构建 | 普通镜像 SHA-256 | 独立九API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + framebuffer/surface | `1c6f7115da712a4d542d5e470ee2a52d8ab511f6fb949b4186d10f086746dbed` | `8d510f3892e47ab5d81064f33c5ac08e9358609b59c85cc55f65b84f2fc91906` |

仍缺真实板级页面/DMA分配映射与cache provider、真实flush延迟/同步验证、
HDMI模式/EDID/HPD、blank/电源管理、色彩空间/字节序转换、OS framebuffer
节点/页翻转及指定显示器像素验收；全部20类范围和原恢复顺序保持。本轮无
串口命令、镜像加载、SD写入或U-Boot修改。


### 2026-12-21：framebuffer 板级生命周期组合（无实际provider/OS、无新增真机）

默认关闭的 `RASPI4B_FRAMEBUFFER_BUS` 在
`bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.c/.h` 组合纯几何预检、
mailbox/framebuffer原子配置、平台保留内存/CPU映射/cache flush和CPU surface。
配置依赖 `BCM2835_FRAMEBUFFER_SURFACE`，仅允许flat单核真实板配置，拒绝QEMU
未验证内存。核心只做纯预检，不访问mailbox；acquire取得独占后立即保留释放
责任，配置失败按可能已撤销旧缓冲保守释放。只有configure成功才调用map，
map必须预留并映射DMA返回的完整范围，不能用DMA值冒充CPU指针。绑定失败或
map异常返回但留下非空地址时也防御性unmap，不发布surface。

get_surface只在ready且surface active时发布，get_info复制完整metadata；fault
返回EUCLEAN，并拒绝输出指针覆盖bus。close依次刷新/卸载surface、显式释放
firmware缓冲、unmap、释放显示/mailbox独占；某步失败立即保留其余资源并置
FAULT，修复后recover_close仅继续未完成的前向清理，不重分配、重映射或恢复
像素。核心不配置HDMI模式/EDID/HPD、不注册OS节点、不转换颜色字节。

`bash tests/video/run_tests.sh` 直接组合真实bus/mailbox/framebuffer/surface与
模型：5x3/pitch28像素和脏flush后按flush→Release→unmap→release切回；覆盖
重复open、空/非法配置、中断上下文、acquire部分成功/正返回、configure/
geometry/map/缺flush/未对齐surface绑定失败、firmware/unmap/display释放失败、
getter别名、FAULT保留及显式恢复。17份错误bus源码全部编译成功并被断言
拒绝；重构后的framebuffer 11份和surface 15份旧反向控制全部复验，前后
基线通过。配置隔离确认默认关闭，缺surface、非flat、SMP和QEMU均拒绝。

实际ARM64硬件配置构建真实库、普通ELF/镜像和强制保留16个相关API的独立
ELF；普通镜像没有framebuffer或bus入口，独立ELF实际带入bus并`nm -u`为空。
既有RWX LOAD告警保留。证据
`/tmp/sinxos-framebuffer-bus-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立十六API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + framebuffer生命周期 | `39f58d90f2bf254c6562380cb69b3c6b3f7dc26c3a9645dcf15ed7c7c21187e3` | `b6e9a7b73521676ab41df5b0e44d77b96a4efa1da1cf1c7b6c67d758a8e4a167` |

仍缺真实Board保留内存/页表映射与cache flush provider、实际持续显示/电源
状态、HDMI模式/EDID/HPD、blank/电源管理、RGB/BGR字节重排、OS framebuffer
节点/页翻转及指定显示器像素验收。本轮无串口命令、镜像加载、SD写入或
U-Boot修改；全部20类范围和原物理恢复顺序保持。


### 2026-12-21：framebuffer 固定保留区与恒等映射 provider（当前DTB未提供保留区）

默认关闭的 `RASPI4B_FRAMEBUFFER_PLATFORM` 在framebuffer bus上新增DTB资源和
Pi 4B identity映射provider。它不尝试从已初始化堆中事后挖出firmware可能
写入的缓冲，只接受有明确证据已排除在堆外的范围：活动`/soc/fb`必须兼容
`brcm,bcm2708-fb`、由唯一`firmware` phandle绑定已验证mailbox且没有直接
reg/中断/DMA/IOMMU；`/reserved-memory`中必须有显式
`compatible = "framebuffer"`的固定reg条目，位于编译期映射RAM内、地址严格
高于初始堆起点，并且不含reusable或no-map。动态size、可复用、不可映射、
堆内或跨出RAM的范围均不接纳，最多保存16段。

测试直接调用内核真实`raspi4b_heap_limit`，确认固定保留区让初始堆终点截断
到该区起点，因此接纳的完整范围不会由堆复用。板上入口使用活动运行DTB、
真实mailbox缓冲、`g_idle_topstack`和编译期RAM边界，避免在硬件上传入任意
堆/RAM参数。map只接受唯一拥有者租约，把DMA alias `0xc0000000 + physical`
还原为physical；完整返回范围必须在同一固定保留区且满足alignment，CPU指针
是identity映射的physical地址，绝不是DMA值。flush绑定`up_clean_dcache`，
拒绝空白或越出映射区间的范围。unmap撤销firmware缓冲映射租约但不修改DTB
保留区；release在仍mapped时拒绝，失败竞争者的release不会撤销已有owner。

`bash tests/video/run_tests.sh` 新增真实DTB fixture、heap limiter、provider和
mailbox/framebuffer/bus/surface组合：fixture物理页在主机显式映射，完成5x3/
pitch28填充，核对脏范围与全buffer回写以及clean→firmware release→unmap→
display release。负例覆盖fb禁用/错误compatible/错误phandle/直接reg、错误
framebuffer保留区compatible、reusable/no-map、动态/堆内/越RAM/溢出条目、
mailbox dma-range篡改、owner竞争、无租约/越界/未对齐/零尺寸map、错误cache
行长、越界flush和错误unmap。21份错误resources/provider源码全部编译成功并
被断言拒绝，前后基线通过；配置隔离确认默认关闭且缺bus、DTB、LIBC_FDT、
flat、SMP或QEMU均拒绝。

实际ARM64硬件配置干净构建真实resources/provider/board/bus/framebuffer/
surface/mailbox库、普通ELF/镜像和强制保留21个相关API的独立ELF；普通镜像
无framebuffer入口，独立ELF `nm -u`为空，既有RWX LOAD告警保留。证据索引
`/tmp/sinxos-framebuffer-platform-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立二十一API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + framebuffer固定保留区provider | `3570bd6c8e1a176e5304093024490b70b996101eb3648ac84f771af869d38e84` | `6f4adc4fe4a186c22b34ac2be6312c4dae09fee761b4f85cd4be9b9b5d6d1a9a` |

当前真实运行时DTB没有显式`compatible = "framebuffer"`的固定保留区，因此
provider会在真实板上返回ENODEV；不能把主机组合或ARM64链接当作显示输出。
下一步需要启动/DTB策略提供并验证该保留区，再进行真实mailbox分配、cache
刷新延迟、指定屏幕像素/模式、blank/电源状态及HDMI/EDID/HPD验收。
本轮无串口命令、镜像加载、SD写入或U-Boot修改；全部20类范围和原物理恢复
顺序保持。


### 2026-12-21：framebuffer 启动前分配、截断堆与一次性接管（默认关闭）

默认关闭的 `RASPI4B_FRAMEBUFFER_EARLY` 在`up_allocate_heap`计算完DTB堆上界
之后、`kumm_initialize`发布堆之前申请真实firmware framebuffer。此时idle TCB
和semaphore已经存在，mailbox互斥可用；调用仅在该事务期间保存关闭中断。
请求固定为640x480 RGB32、alignment4096，firmware返回的完整DMA范围必须
还原到映射RAM和候选堆内，且physical起点严格高于heap_start。成功时保留
这次分配并把heap终点截到physical起点，使通用堆不会覆盖VideoCore缓冲。

范围位于堆外、跨堆末端、跨映射RAM或configure失败时都会保守release；
release失败返回EUCLEAN，启用该选项的启动路径PANIC，不在未知firmware内存
状态上继续发布堆。该路径不猜测地址、不在已初始化堆中事后挖洞、不动态
建立MMU映射、不配置HDMI模式，也不提供任意分辨率或EDID/HPD。

early记录只能交付并claim一次。provider以该记录中的原始范围/info初始化，
普通`prepare_bus`会被拒绝；`prepare_existing_bus`生成`adopt_existing=true`的
bus配置。`raspi4b_framebuffer_adopt`只验证完整geometry/pitch/alignment/DMA
metadata并接管已有分配，绝不再次调用configure/allocate；平台acquire同时
核对normal/adopt模式，避免normal open意外重新分配。关闭仍按surface
clean/卸载→firmware release→unmap→display release，只释放启动时那一次
firmware分配。

`bash tests/video/run_tests.sh` 新增heap起点/终点/跨末端边界、configure与
release失败、单次get/claim、provider错误info、flag改写、拒绝二次allocate、
640x480末像素flush和全buffer clean等组合。18份错误core/bus/provider/early
源码全部编译成功并被断言拒绝，前后基线通过；配置隔离确认默认关闭，缺
framebuffer、DTB、LIBC_FDT、flat、SMP或QEMU均拒绝。

实际ARM64 early配置干净构建真实early/resources/provider/board/bus/core/
surface/mailbox库和镜像。普通启动ELF因堆初始化引用而实际包含
early_reserve/configure/release，但不包含provider、bus open或surface；独立
ELF强制保留29个相关API且`nm -u`为空，既有RWX LOAD告警保留。证据索引
`/tmp/sinxos-framebuffer-early-manifest-20261221.json`。

| 构建 | 启动镜像 SHA-256 | 独立二十九API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + early保留（专用分支） | `813cc4a3e212728313b999a84495d5b1e451bf72a6cdfd479ab9ada3acb1ce30` | `e764aa84c14f6f39927218c7d63b14e534ba9c7bdfb90ece7f72f2fbd415405c` |

该选项改变启动堆位置且默认关闭。尚无真实板启动证明firmware分配落在当前
768 MiB编译映射和候选堆内；失败会停止启动而不是继续使用未知布局。仍无
显示器像素/刷新延迟、HDMI模式/EDID/HPD、blank/电源状态、颜色转换、OS
framebuffer节点或页翻转验收。本轮无串口命令、镜像加载、SD写入或U-Boot
修改；全部20类范围和原物理恢复顺序保持。


### 2026-12-21：framebuffer 会话与启动彩色条诊断（仅软件、无物理画面证据）

默认关闭的 RASPI4B_FRAMEBUFFER_SELFTEST 依赖early与platform选项。会话层
raspi4b_framebuffer_session.c/.h组合当前DTB provider与bus：early模式只执行
prepare_existing_bus与adopt，不再次allocate；固定保留区模式执行正常
prepare_bus/open。会话提供surface/info getter、顺序close和recover_close，
失败时保留故障bus，正常关闭后注销provider。

board_late_initialize在控制台注册后运行专用诊断：接管640x480 early缓冲，
绘制八个不同RGB32条块，逐块fill/flush，再全buffer flush_all，并从CPU映射
读回八个中心像素。软件成功时保留会话使图样留在firmware缓冲中，串口打印
FRAMEBUFFERTEST DRAWN visual=unverified；失败走recover_close。字符串和清单
均明确不表示物理显示器已接收、连接或正确显示。

bash tests/video/run_tests.sh 以独立进程分别运行平台、session与selftest路径。
session模式核对一次allocate、surface/info、flush、clean/release和对象注销；
selftest模式核对八条颜色、9次fill/flush/全量clean、样本checksum及停止后的
全量clean/单次release。新增7个session/selftest错误实现，与early阶段合计25个
编译成功并被断言拒绝，前后基线通过；配置隔离确认selftest默认关闭并拒绝缺
early/platform。

实际ARM64 early+selftest配置清洁构建真实库、启动ELF/镜像和强制保留36个
相关API的独立ELF；启动镜像实际包含early_reserve、adopt、selftest和
FRAMEBUFFERTEST DRAWN visual=unverified字符串，独立ELF nm -u为空，既有
RWX LOAD告警保留。证据
/tmp/sinxos-framebuffer-session-manifest-20261221.json。

| 构建 | 启动诊断镜像 SHA-256 | 独立三十六API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + early验证 + selftest | 835c4e8bb424b2e0d9cb13502a86690dcbc7d00bb8d8bcce1211cc2a03e40193 | 2a8a1c61673b6326c1541b9e55ede68e1a4593706263625f0b76ae9c0e869d4b |

本阶段没有真机输出、物理图样或画面验收；不能宣称显示器、HDMI模式/EDID/HPD、
blank/电源管理、颜色字节序转换、OS framebuffer节点或页翻转已完成。本轮无
串口命令、镜像加载、SD写入或U-Boot修改；全部20类范围和原物理恢复顺序保持。


### 2026-12-21：framebuffer /dev/fb0 字符设备（无真机VFS/物理显示验收）

默认关闭的 BCM2835_FRAMEBUFFER_DEV/RASPI4B_FRAMEBUFFER_DEV 将resident CPU surface
注册为0666字符节点。设备不分配/映射内存、不改分辨率、不释放firmware缓冲；
owner必须保持mapping/session存活直到注销。注销拒绝仍有打开描述的节点，失败
时保留设备。BSP glue只在DMA alias还原的physical等于surface CPU identity指针
时注册；session初始化/注册失败保留可恢复状态，注销先撤node再关闭session。

每个file描述符有独立f_pos，原始native-endian字节read/write完整预检NULL、方向、
负位置/越界/回绕，失败不改变内存、位置或flush；成功write只flush实际写入区间。
lseek支持SET/CUR/END并拒绝负数、溢出和超出size的位置。open校验access，拒绝
O_TRUNC/O_APPEND并计数；操作互斥，中断上下文和关闭不匹配明确拒绝。

ioctl返回VIDEOINFO、PLANEINFO、VSCREENINFO和FSCREENINFO：packed RGB32、一plane、
真实尺寸/pitch/映射长度/identity physical、RGB或BGR位域偏移。第四字节不作alpha
解释；mmap、模式设置、pan、blank、电源、vsync、cursor、overlay和颜色转换没有
实现，未知命令返回not supported。board_late_initialize成功注册后打印
FRAMEBUFFERDEV REGISTERED /dev/fb0 visual=unverified。

bash tests/video/run_tests.sh 新增通用设备fops与BSP组合夹具，覆盖权限/方向/标志、
原始读写与f_pos、边界、精确flush、seek、四种metadata ioctl、RGB/BGR、锁失败、
打开计数、注销busy和session恢复重试。19份错误device/BSP源码全部编译并被断言
拒绝，前后基线通过；配置隔离验证generic默认关闭、缺surface拒绝，以及板级
选项缺early/platform/generic或与selftest冲突拒绝。实际ARM64 early+device配置
清洁构建真实库、启动ELF/镜像和强制保留38个相关API的独立ELF；启动镜像包含
设备注册入口/visual=unverified标记，独立ELF nm -u为空，既有RWX LOAD告警保留。
证据 /tmp/sinxos-framebuffer-dev-manifest-20261221.json。

| 构建 | 启动设备镜像 SHA-256 | 独立三十八API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + early + /dev/fb0 | ff3a2c8c7089670e42100bb427725ffcc2c4ced5f0eac4d62b003ef53e3dbc68 | 939d3165cb96f3e24e55af44c038c49422fb4093fea400e18b692e30b9994dba |

没有真实板启动、实际VFS open/read/write/seek/ioctl、物理屏幕像素或失败恢复
证据；不能据此宣称显示器、模式/EDID/HPD、blank/电源、mmap/页翻转、颜色转换、
cursor/overlay或全部20类完成。本轮无串口命令、镜像加载、SD写入或U-Boot修改；
原物理恢复顺序和全部20类范围保持。


### 2026-12-21：BCM2835 I2S 主模式轮询核心（无BSP/音频栈/真机波形）

默认关闭的 BCM2835_I2S 依据固定Linux v6.12源码
sound/soc/bcm/bcm2835-i2s.c 与 brcm,bcm2835-i2s 绑定（本地引用HEAD
adc218676eef25575469234709c2d87185ca223a）独立实现。支持主模式两声道Philips
I2S、16/24/32位样本、8k..384k采样率与单方向FIFO TX/RX；纯公式计算
sample_rate*2*data_bits，平台必须提供精确持续独占的PCM时钟，瞬时读数不是
lease。核心不写CPRMAN、pinctrl、DMA或中断。

initialize只读并保存七组可写寄存器，要求模块EN/RX/TX/DMA/error与INTEN均停止。
apply重查整组快照，编码RXC/TXC/MODE/DREQ/INTEN并回读验证，在10 ms有界SYNC
翻转中清所选FIFO，再仅启用请求方向。write/RX逐FIFO等待使用绝对期限和操作
预算，冻结/倒退时钟、FIFO error、MMIO及静默丢enable均FAULT并尝试停止方向；
RX失败不发布已读前缀。stop只关方向，recover只重试停止，restore核对外部漂移
后恢复全部原寄存器；FIFO内容明确丢失。尚无slave、TDM、左/右justified、DSP、
多方向并发、DMA/IRQ或音频设备。

bash tests/i2s/run_tests.sh 使用真实核心与ASan/UBSan寄存器/FIFO模型，覆盖BCLK、
初始化繁忙、三种位宽编码、TX/RX方向、FIFO数据、时钟冻结/超时、TX/RX error、
静默丢写、部分apply失败后的恢复、未编程recover不写CS、停止清DMA/CLR、
停止/恢复/漂移及卸载。21份错误核心源码全部编译并断言拒绝，前后
基线通过；配置隔离验证默认关闭和缺ARM64/flat/SMP拒绝。

实际ARM64硬件配置构建真实I2S核心库、普通ELF/镜像和强制保留9个API的独立
ELF；普通镜像无bcm2835_i2s入口，独立ELF nm -u为空，既有RWX LOAD告警保留。
证据 /tmp/sinxos-i2s-manifest-20261221.json。

| 构建 | 普通镜像 SHA-256 | 独立九API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + I2S核心库 | 50da3fc78947c47dd4d8797a01181ae1322bafb1f4551a515adcebcf473b22c4 | 8d39ac9a4f460b2d9a5bae0d8c1f0585d056622407983432a382a22c30a3ceed |

没有DTB资源/冲突校验、真实CPRMAN持续时钟、可写pinctrl/GPIO provider、
DMA/IRQ/FIFO门限、slave/TDM/其他格式、ALSA/音频节点、I²S/PWM/HDMI音频路由
或真机逻辑分析仪/接收设备验收；不能据此宣称I²S或音频类别完成。本轮无串口
命令、镜像加载、SD写入或U-Boot修改；全部20类范围和原物理恢复顺序保持。


### 2026-12-21：I²S板级DTB资源只读准入（无provider/OS、无新增真机）

默认关闭的`RASPI4B_I2S_RESOURCES`在
`bsp/arm64/raspi4b/src/raspi4b_i2s_resources.c/.h`只读验证Pi 4B唯一启用的
`brcm,bcm2835-i2s`节点：精确CPU映射`0xfe203000/0x24`、唯一CPRMAN
`brcm,bcm2711-cprman` clock31、存在时`#sound-dai-cells=0`、默认pinctrl
信号子集及声明型pin/GPIO/MMIO冲突。CLK/FS必选，DIN启用RX、DOUT启用TX，
至少一个数据方向；支持GPIO18..21 ALT0与GPIO28..31 ALT2，镜像中出现的
内部GPIO50..53路由保守拒绝。资源输出按CLK/FS/DIN/DOUT归一化，并明确记录
TX/RX是否具备引脚路由。

节点可选携带标准`dmas=<&dma 2>,<&dma 3>`与`dma-names="tx","rx"`，
校验唯一`brcm,bcm2835-dma` provider、#dma-cells=1和通道顺序；该字段只作
DTB描述记录，本阶段不取得、初始化或写入DMA。DTB中的clock31和引脚路由
不提供核心所需的持续精确PCM时钟或运行时独占归属；解析器不访问MMIO，
不取得clock/pin/GPIO/DMA，不修改DTB或启用禁用节点。

`bash tests/i2s/run_tests.sh [基础DTB]`通过真实resources/shared bus校验运行
59个只读场景，覆盖GPIO18/28两条完整路由、TX-only/RX-only子集、无DMA与
标准DMA描述，以及错误映射/clock/provider/单元格/DMA名字/通道、内部或
混合路由、重复pin、pinctrl状态和pin/GPIO/MMIO冲突。真实基础DTB中I²S
保持禁用；仅在主机内存启用后首次因未解决PL011 pinctrl返回EINVAL，继续
禁用PL011后资源校验通过；该内存修改不保存、不部署到SD或U-Boot。18份
错误资源源码全部编译并被断言拒绝，前后基线通过；配置隔离确认默认关闭，
缺DEVICE_TREE或LIBC_FDT拒绝，无关闭项被无关配置启用。

实际ARM64硬件配置编译真实I²S核心与资源库、普通ELF/镜像和强制保留九个
核心API加资源API的独立十API ELF；普通镜像无`bcm2835_i2s_*`或
`raspi4b_i2s_resources`入口，独立ELF无未解析符号，既有RWX LOAD告警保留。
证据 `/tmp/sinxos-i2s-resources-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立十API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + I2S核心/资源库 | `20529c852d45d93f1432b5c1f59fee33c958d52ce5833253407e0cc0fe2a3665` | `124aca2f108a4f7f69cdd191c98fe84628c7919d8c79af192d78e4a4c57925d4` |

仍无真实持续CPRMAN时钟/platform provider、可写pinctrl/GPIO生命周期、DMA
通道租约/IRQ/FIFO门限、BSP生命周期、slave/TDM/其他格式、ALSA/音频节点、
I²S/HDMI/PWM音频路由或指定接收设备/逻辑分析仪真机波形验收；不能据此
宣称I²S或音频类别完成。本轮无串口命令、镜像加载、SD写入或U-Boot修改；
全部20类范围和原物理恢复顺序保持。


### 2026-12-21：I²S BSP资源生命周期组合（无实际provider/OS、无新增真机）

默认关闭的`RASPI4B_I2S_BUS`在
`bsp/arm64/raspi4b/src/raspi4b_i2s_bus.c/.h`组合已验证I²S资源、主模式核心、
共享GPIO/pinctrl和平台契约。初始化先核对DTB映射与每个实际信号的原始
mux/pull/latch，再由平台独占控制器、映射和CPRMAN PCM clock31；取得核心
只读停止快照后，整组申请并设置CLK/FS/DIN/DOUT中DTB声明的路由。初始化
不选择PCM速率，也不启用TX/RX。

apply只接受资源具备DOUT的TX或具备DIN的RX，并要求核心已停止且未编程。
它先重新核对pin租约，再调用平台set_rate取得`sample_rate*2*data_bits`的
请求和实际回读，两者不相等即停止且保留故障；速率未变化时复用当前独占
租约。平台成功后才写核心方向寄存器；write/read每次传递前重新核对pin。
任何平台、核心MMIO/FIFO或pin不确定性都置bus FAULT并保留所需资源。
restore先停方向，再恢复并验证全部原控制器寄存器；pins与时钟仍然独占，
因此同一时钟可直接再次apply，不同速率必须在restore后的停止态重新取得。

close依次为停方向/recover核心→restore原寄存器→uninitialize→核对/恢复/
释放pins→平台release。若pin恢复、平台release或任何阶段不确定，保留尚未
确认释放的资源；owner修复原因并证明仍独占后，recover_close只完成关闭，
不重开发送/接收方向或重放FIFO数据。平台回调是明确契约：持续精确BCLK、
独占控制器/时钟以及失败后的保留均由真实provider负责；本阶段不含实际
provider、DMA通道取得、IRQ或OS音频节点。

`bash tests/i2s/run_tests.sh [基础DTB]`在原有核心与59个只读DTB场景之外，真实
链接I²S bus/resources/core、GPIO/pinctrl和libfdt运行生命周期模型，覆盖固定
BCLK、同BCLK复用、换速率、TX-only拒绝RX、FIFO收发、中断/参数/缓冲区
重叠、18类非法配置、平台acquire/set_rate/release正返回与失败、核心初始化/
apply/write/restore故障、外部pin漂移以及部分关闭后的显式恢复。20份错误
总线源码全部编译成功并被断言拒绝，前后基线通过；完整配置隔离确认默认
关闭，缺resources/core/pinctrl/flat/SMP/QEMU拒绝且无关配置不会启用。

实际ARM64硬件配置编译真实I²S核心/资源/BSP库、普通ELF/镜像及强制保留九
核心API、资源API和七BSP API的独立十七API ELF；普通镜像无三模块入口，
独立ELF无未解析符号，既有RWX LOAD告警保留。证据
`/tmp/sinxos-i2s-bus-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立十七API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + I2S核心/资源/BSP库 | `aa557a4855b880476441687df9fbee2222c612e464e4b92602a6a68fd689c85a` | `88f7d979db5cb1ca349456aa30d98e13f7ce778bf0f6eeb09a0d6a29a4acdd08` |

尚缺真实CPRMAN精确持续时钟、独占controller/mapping/pin provider、DMA通道
租约/IRQ/FIFO门限、可写板级pinctrl策略、OS音频服务/格式协商、I²S/HDMI/PWM
音频路由和指定接收设备/逻辑分析仪真机波形验收；不能把组合模型或ARM64
链接记为I²S/音频类别完成。本轮无串口命令、镜像加载、SD写入或U-Boot修改；
全部20类范围与原物理恢复顺序保持。


### 2026-12-21：BCM2711 PCM clock31精确分频事务核心（未接真实provider/波形）

`drivers/clock/bcm2711_cprman.c/.h`在现有CPRMAN观测/通用门控之上增加PCM
clock31对象。只读`get_clock`现在支持id31；通用`enable_clock`对PCM明确
返回`-ENOTSUP`，防止只规划最大频率的旧路径冒充精确定频。PCM对象只接受
Linux PCM父源集合中的xosc(source1)或PLLD_PER(source6)，调用者必须独占
clock31/consumer并保证传入`parent_hz`持续稳定；对象不取得或修改父PLL。

纯分频求解要求`parent_hz*4096/requested_hz`为整数且在MASH 12.12范围
`8192..0xfff000`；不能精确平均表达的目标直接`-ERANGE`，不做近似截断。
54MHz下1.536MHz、2.304MHz和27MHz可精确求解；750MHz下1.536MHz可精确，
2.304MHz拒绝。分数分频使用MASH order one，单周期存在抖动；本阶段只验证
寄存器方程和长期平均频率，不宣称无抖动、不替代真实模拟波形测量。

初始化只读CTL `0x098`/DIV `0x09c`，要求ENABLE/BUSY/KILL为零且原分频
非零。set_rate只允许停止态并先核对外部漂移；写入顺序为无ENABLE目标CTL、
有界等待BUSY清除、写DIV、读回、写MASH/ENABLE、有界等待BUSY置位和读回。
所有写携带CPRMAN密码并执行屏障；失败只尝试一次原配置恢复，恢复不确定
保留FAULT。stop清ENABLE并确认BUSY；restore核对当前配置后恢复原GATE/源/
分频；recover供owner修复原因后显式恢复；uninitialize要求健康停止且原值
未漂移。成功stop后保留所编分频，允许再次set_rate，不自动归还时钟。

`bash tests/clock/run_tests.sh`新增真实PCM clock模型，覆盖精确/不可表达/边界
分频、错误父源/初始状态、正常set_rate→stop→换速率→restore→uninitialize、
三次写入的前置/生效后/静默丢写/部分损坏12组故障、持久失败FAULT、BUSY
卡死、set_rate/stop/restore外部漂移、显式恢复及get_clock id31/旧enable拒绝。
22份错误源码全部编译成功并被断言拒绝，前后基线通过；原先30个VPU/PLL、
124个gate、固件limits、板级观测和配置隔离全部回归。

实际ARM64硬件配置编译真实driver库、普通ELF/镜像及强制保留七API的独立
ELF；普通镜像无`bcm2711_pcm_clock_*`入口，独立ELF无未解析符号，既有
RWX LOAD告警保留。证据 `/tmp/sinxos-pcm-clock-manifest-20261221.json`。

| 构建 | 普通镜像 SHA-256 | 独立七API ELF SHA-256 |
| --- | --- | --- |
| 实际板配置 + CPRMAN/PCM时钟核心 | `e99fbeb07c803e5dd7f498f525c840d5e53fbe6b1201971f543cf533f1fe70f5` | `36a6aaf77afd28f750515d9569ac3b059031348cbd1938f2fd9215f46f8ae05f` |

仍缺真实父PLL独占/稳定保证、板级clock31 provider、逐周期MASH抖动容忍与
波形验收，也尚未把该对象接入`raspi4b_i2s_bus`的platform回调；不能据此
宣称I²S时钟、音频或时钟类别完成。本轮无串口命令、镜像加载、SD写入或
U-Boot修改；全部20类和原物理恢复顺序保持。


### 2026-12-21：板级 pinctrl 受限写升级（默认只读，未接 I²S provider）

`bsp/arm64/raspi4b/src/raspi4b_pinctrl.c/.h`保留默认只读绑定，并增加显式
`raspi4b_pinctrl_enable_writes`与`raspi4b_pinctrl_controller`。升级前要求
`raspi4b_pinctrl_initialize`已完成、唯一GPIO控制器匹配、GPIO窗口覆盖完整
`0xf4`（沿用原寄存器长度与`0xb4→0xf4`显式策略），且无活动lease、claim
或reservation。条件不满足返回`-EBUSY/-ENODEV`，不改变回调；成功仅安装
受限写回调，当前对象生命周期内单向、幂等，重新注册仍从只读开始。

允许写入的只有32位对齐FSEL `0x00..0x14`、SET/CLR `0x1c/0x20/0x28/0x2c`
和PUP_PDN `0xe4..0xf0`。未对齐、GPIO level/pm/event等只读或未验证偏移、
映射不足、错误上下文均返回`-EINVAL`且不写。升级本身不取得引脚；调用者
必须先通过公共pinctrl申请lease，写入后仍按原有恢复/FAULT规则处理。

`tests/gpio/run_tests.sh`在真实GPIO/pinctrl上覆盖默认写拒绝、活动lease拒绝
升级、显式升级、无效/非对齐地址、映射不足、controller getter、经lease
写FSEL与pull并精确restore及幂等升级。6份隔离源码全部编译成功并被断言
拒绝，原383组/28输出故障和窗口/板级回归、配置隔离通过。实际ARM64配置
构建真实库、普通镜像和强制三API独立ELF，普通镜像无板级pinctrl入口，
独立ELF无未解析符号。证据`/tmp/sinxos-pinctrl-write-manifest-20261221.json`。

这仍不是I²S实际platform provider，也没有改变任何启动配置或引脚接线；
最终运行时DTB、peripheral归属、物理电气验证、GPIO IRQ及完整音频仍待完成。
本轮无串口命令、镜像加载、SD写入或U-Boot修改；全部20类范围保持。

### 2026-12-21：PCM clock31→I²S platform 桥（无真实父 PLL/波形）

默认关闭的`RASPI4B_I2S_CLOCK_ADAPTER`在`raspi4b_i2s_clock.c/.h`把
`bcm2711_pcm_clock_s`绑定为I²S platform acquire/set_rate/release。configure只存已验证
ops/parent/source；acquire仅准入clock31并取得停止快照；set_rate委托精确
12.12事务；release在故障时先显式recover，再stop/restore/uninitialize，全部
确认后才清held，任何失败保留供owner重试。适配器不取得父PLL、控制器或引脚。

测试覆盖错误参数/未绑定调用、clock30拒绝、54MHz/750MHz精确速率、两轮
对象复用、一次写故障完整恢复、持久FAULT下release保留、清除原因后重试，
配置隔离通过。实际ARM64配置真实库、普通镜像和强制四API ELF（文件名
`i2s-resources-api.elf`）无未解析符号，普通镜像无适配器入口。证据
`/tmp/sinxos-i2s-clock-adapter-manifest-20261221.json`。仍缺真实父PLL/provider、
GPIO写生命周期组合、MASH波形、DMA/IRQ/OS音频及真机验收。


### 2026-12-21：I²S 端到端设备组合（无启动入口/父 PLL 租约/波形）

默认关闭的`RASPI4B_I2S_DEVICE`组合真实DTB资源、原始引脚快照、受限板级
pinctrl写入口、CPRMAN父源观察、PCM clock31、identity I²S映射与ARM generic
timer。配置可用完整注入回调做主机模型；真实构建默认走identity映射与CPRMAN
CTL/DIV回调。初始化先拒绝空/部分参数，再只读资源/原始pin、配置observed
clock并调用bus；失败不改调用者对象。

端到端模型发现并修复了发布局部组合对象时的自引用/链表问题：成功前把
bus/core/PCM identity、platform context以及pinctrl controller的lease链表
全部重绑到调用者持有的持久设备，同时保留其他已有lease。包装apply/write/
read/restore/close/recover_close；父源不匹配时在写I²S前以EAGAIN拒绝。

完整I²S/配置隔离回归通过；ARM64真实库/普通镜像/强制七API ELF通过，普通
镜像无device入口，独立ELF无未解析符号。证据
`/tmp/sinxos-i2s-device-manifest-20261221.json`。仍缺启动入口、持续父PLL租约、
真实板级时钟稳定性、MASH波形、DMA/IRQ、OS音频及真机验收。


板级发现入口补充：`raspi4b_i2s_device_initialize_board(source)`使用当前运行时
FDT、已初始化的全局CPRMAN、`bcm2711_cprman_pcm_parent_hz`观测值、唯一pinctrl、
identity I²S映射和ARM generic timer，调用同一设备组合初始化。仅接受source1/6，
空设备/非法源EINVAL，时钟未初始化ENODEV且不发布device。默认构建不调用它，
仍需调用者证明父PLL持续稳定。实际ARM64普通镜像SHA-256
`a9f0623707b75ec988df491b3ab3a442dee71289b12eebef25fcf010603c8d11`，
强制八API ELF `75da683ee9e26f95c194ee2eceb24c7633022481aa509ca0d947a52d336b0c47`。


设备组合补充：`raspi4b_i2s_device_initialize`增加进程内唯一owner占用，第二
实例在建立任何时钟/引脚租约前返回EBUSY；成功close或完全失败初始化才释放，
清理不确定时保留claim。若bus已部分建立且清理失败，初始化返回EUCLEAN但把
faulted对象发布给调用者以支持recover_close。发布只重绑仍活跃的core/PCM
identity，避免为已卸载core创建虚假对象。对应恢复与并发模型通过。


### 2026-12-21：I²S 无输出探针入口（已构建，未真机运行）

默认关闭的`RASPI4B_I2S_PROBE`在板级时钟发现之后调用
`raspi4b_i2s_device_initialize_board(&g_i2s_probe,1)`，成功后立即
`raspi4b_i2s_device_close`。它不调用apply、不设速率、不启用TX/RX，只验证真实
FDT/CPRMAN父源/pinctrl快照与恢复关闭路径；引脚会短暂切到已准入I²S复用，
所以只能用于显式选择的专用硬件窗口。

仅初始化与close都成功才打印
`I2SDEV PROBE PASS mode=restore-only visual=unverified`。失败打印
`I2SDEV PROBE FAIL state=unknown_or_retained recovery=reboot-required`并保存
全局故障对象直到复位；不得作为音频、DMA/IRQ或全硬件PASS。实际ARM64专用
镜像已构建，并核对initialize_board符号、PASS/FAIL标记和无未解析符号；尚未
在Pi 4B运行，也未验证物理总线空闲/电气恢复。


### 2026-12-21：I²S 字符 FIFO 设备核心（未注册 BSP 节点/无真机）

默认关闭的`BCM2835_I2S_DEV`以调用者提供的configure/write/read/restore/
recover回调注册0666独占字符流。ioctl设置/读取格式、显式restore和状态；
raw读写严格为32位FIFO字倍数、每调用最多4096字节、使用配置方向与绝对超时。
重配前恢复旧流；硬件错误锁FAULT，显式recover成功前拒绝继续数据/配置。
RX任一后段失败清零整段调用者缓冲，TX已提交数据不重放。close失败保留open
与故障；unregister拒绝open/configured/fault。seek为ESPIPE。

真实fops模型覆盖独占open、格式/参数/方向、分块20字TX/RX、RX失败清零、
写失败不置成功、恢复与关闭重试、注销保护及锁/中断；12份错误源码均编译
并被断言拒绝。完整I²S/配置隔离和ARM64真实库、普通镜像/强制2 API通过。
普通镜像无设备入口；证据`/tmp/sinxos-i2s-dev-manifest-20261221.json`。尚无
板级节点、ALSA/mixing/DMA/异步缓冲/mmap或真机read/write验收。


### 2026-12-21：I²S /dev/i2s0 BSP 包装（未启动注册，无真机读写）

默认关闭的`RASPI4B_I2S_AUDIO_DEV`把已发现的唯一board device注册为
`/dev/i2s0`。字符流的configure/write/read/restore转发真实设备；字符层
FAULT恢复先执行device recover_close，再从保存的source调用initialize_board
重建，重建成功前不重新接受配置/数据。close先注销字符节点再关闭平台，
任何open忙都会保持两层不变；平台关闭失败保留设备供recover_close。

真实FIFO核心与board-device桩联合测试通过，覆盖注册/独占open/TX-RX转发、
apply失败重建、close恢复失败后字符层recover、注册失败清理和平台关闭失败。
配置隔离、完整I²S回归和ARM64真实库、普通镜像与强制3 API通过；普通镜像
无节点入口。尚无启动注册、真机节点read/write、ALSA/DMA/异步或物理音频
验收，不能由此记为I²S/音频类完成。


### 2026-12-21：/dev/i2s0 启动注册入口（已构建，未上板）

默认关闭且与恢复探针互斥的`RASPI4B_I2S_AUDIO_BOOT`在板级时钟发现后
调用`raspi4b_i2s_audio_initialize(&g_i2s_audio,1)`，建立唯一设备并注册
`/dev/i2s0`。不设置格式、不apply、不启用PCM时钟或方向。成功仅打印
`I2SDEV REGISTERED /dev/i2s0 visual=unverified`；失败保留静态故障对象并输出
`I2SDEV REGISTER FAIL state=unknown_or_retained recovery=reboot-required
visual=unverified`。

配置隔离与专用ARM64镜像通过，镜像实际包含audio_initialize符号和两标记，
强制三API ELF无未解析符号。未加载到真机，因此尚无节点打开、格式配置、
真机read/write、物理时钟/引脚或音频接收器证据；不得把REGISTERED标记存在
当作硬件支持通过。


### 2026-12-21：I²S 有限 TX 方波诊断（已构建，未上板）

默认关闭且与恢复探针、`/dev/i2s0`启动注册互斥的`RASPI4B_I2S_TONE`在
板级时钟发现后初始化xosc设备，apply 48 kHz/16-bit TX，以32字块向FIFO写
4800个frame-packed方波帧（每100帧翻转0x7fff7fff/0x80008000），再restore/close。
这一步会实际启用PCM时钟与I²S输出，只能用于经过接线/电气审核的专用镜像。

只有4800帧/150次写、restore和close均成功才打印
`I2STEST DONE frames=4800 writes=150 restored=1 visual=unverified`；模块失败
会执行recover_close并保留静态设备，板级只打印FAIL/reboot-required。没有
逻辑分析仪、DAC/接收器或波形证据，不能把DONE字符串存在当作物理输出通过。
专用ARM64镜像已核对tone_run调用与两标记，强制1 API ELF无未解析符号；仍未
在真机加载。


### 2026-12-21：蓝牙 AUX UART1 只读资源准入（无驱动/HCI/真机）

第14类从“未开始”进入默认关闭的`RASPI4B_BT_RESOURCES`只读校验。选择
`/soc/serial@7e215040/bluetooth`备选路径以避开PL011驱动限制，精确校验
AUX UART `0x7e215040/0x40`、AUX `0x7e215000/0x8`、CPRMAN VPU id20、AUX
clock0、IRQ93、`brcm,bcm43438-bt`、230400 max-speed、固件GPIO0 shutdown及
GPIO30..33 ALT5(fsel2)路由，并检查声明型pin/GPIO/MMIO冲突。

合成夹具28类拒绝/正常路径和真实基础DTB共36场景通过。真实DTB中蓝牙
child保持disabled；仅主机内存启用后因当前PL011控制台占用GPIO32/33返回EBUSY，继续仅在内存把PL011的pinctrl迁到GPIO14/15并保持节点启用后通过。未保存/部署DTB修改。ARM64硬件配置构建真实库、普通
镜像和强制1 API ELF，普通镜像无入口、独立ELF无未解析符号。证据
`/tmp/sinxos-bt-resources-manifest-20261221.json`。尚无mini UART、固件BT_ON、
HCI固件加载、Bluetooth栈、配对/数据传输或真机验收；不能据此说蓝牙完成。

### 2026-12-21：BCM2835 AUX mini UART 轮询核心（未上板）

默认关闭的`CONFIG_BCM2835_AUX_UART`现已提供独立的8N1轮询核心。调用者
必须独占AUX clock0、MMIO窗口和GPIO路由；初始化只读保存原IER/MCR/LCR/
CNTL/BAUD，配置要求控制器已停止且实际baud误差不超过2%，逐项写读回并
在失败时恢复原配置。TX检查THRE/TEMT并在启用自动流控时检查CTS；RX只
检查DR，不受CTS或残留接收错误位影响。TX不会被RX错误位阻断，RX遇到
OE/PE/FE/BI拒绝并清零整段调用者缓冲；传输失败会停止RX/TX并保留故障，
外部寄存器漂移在恢复/注销前拒绝，显式恢复后才能重新配置。

流控修正前后的模型及12份编译成功反向控制均验证了上述正反路径，原有
36个蓝牙资源场景和完整配置隔离保持通过。实际ARM64硬件配置同时链接
蓝牙资源和UART核心，真实库、普通镜像和强制九API独立ELF通过；普通镜像
无`bcm2835_aux_uart_*`入口，独立ELF无未解析符号。普通ELF SHA-256为
`d06d8477d759fe0fe9e415ab23af5e07f56d7e18f3e1641489082cdfccfdaa0d`，
镜像为`43c2caebca78192bd47dfbcefb304426402850b2ec1c7a2d880fa00f09c0e00b`，
强制九API ELF为`1c3d1b4169f83bd8285421f432dd58fd4249258c4d28f299b8a0596044c1872b`。
证据见`/tmp/sinxos-bt-uart-arm64-20261221`及归档
`/tmp/sinxos-bt-uart-archive-20261221`。本阶段未改动SD/DTB或向板卡加载
镜像；尚无真实AUX clock/GPIO/`BT_ON`生命周期、HCI固件下载、Bluetooth
协议、配对/数据或真机收发验收，蓝牙及全硬件目标仍未完成。

恢复补充：显式恢复现在会先关闭RX/TX和中断，并把LCR/BAUD/MCR写回可核对
的原值，形成确定的停止态；原始IER/CNTL只在`restore`时恢复。这样固件
交接时原本启用的miniuart不会被软件记录错误地“变成关闭”，也能从配置
失败后不确定的多寄存器状态中恢复。模型新增原CNTL=3、外部分频漂移后的
recover→restore→uninitialize路径；13份反向控制重新通过，仍为未上板验证。
恢复版普通ELF SHA-256为
`2f7fd278c498fb83c3ce1b5190015b2e4385a57d60409712256a37aaba63ae6f`，镜像为
`4bda284e60f77dcb09e232a4dc494b87aa67ed818b1d430bf384bfd144b9b76b`，强制九API
ELF为`6aa294f16dda9d01e8564a7e074284a2d7e6e42c81dd3401144625070965eb8a`；
证据`/tmp/sinxos-bt-uart-recovery-arm64-20261221`。

### 2026-12-21：蓝牙 UART 板级生命周期组合（平台回调模型，未上板）

默认关闭的`RASPI4B_BT_BUS`把真实DTB资源、mini UART核心和共享pinctrl组合
为常驻对象。配置要求调用者保存GPIO14/15及GPIO30..33的准确原状态；六脚
租约要求GPIO14/15保持ALT0且初始化不写这两脚，GPIO30..33由原状态切为
ALT5并采用DTB声明的上拉/下拉。平台契约必须独占AUX UART、AUX clock0、
持续稳定父时钟及`BT_ON`，并在返回时保证无线模块断电；总线在mapping与引脚
准备完成后才配置230400 8N1/自动RTS-CTS，最后调用`power_on`。

关闭顺序为停止/核对/恢复/注销UART、`power_off`、核对/恢复/释放六脚、最后
`platform.release`归还AUX门控与控制器。部分acquire、时钟为0或正值回调、
配置/引脚写失败、上下电在生效前后返回错、外部分频或引脚漂移以及release
失败都会保留尚未证明安全归还的资源；显式`recover_close`从UART已知停止态
继续并重试，不重放任何数据。实际pinctrl/GPIO、资源与UART参与主机模型，
平台上的AUX门控、父时钟、`BT_ON`及故障为模型注入。

ASAN/UBSAN夹具覆盖保留AUX其他门控位、UART原IER/CNTL非零、控制台零写入、
UART通道/CTS/RX错误、引脚与时钟漂移、上下电及释放故障；13份错误总线源码
均编译成功并被断言拒绝，前后基线、原36个资源场景及完整配置隔离通过。
实际ARM64硬件配置同时链接资源、UART、pinctrl和总线，普通镜像无相关入口，
强制五API ELF无未解析符号。普通ELF SHA-256为
`4d86c2a74ade9e93be835407de23fce71c055d02d34d469d7104900426c010b7`，镜像为
`bf1e090e054d40c67126c204089086c3f029258dd69c6d19abc1913108b0ce1c`，强制五API
ELF为`e349068862a0c02648e9f7556b0838b90e52e21a167b34ccf84b17862f3c2dce`。
证据见`/tmp/sinxos-bt-bus-arm64-20261221`及`/tmp/sinxos-bt-bus-archive-20261221`。
尚无真实AUX门控/CPRMAN父时钟/固件GPIO0平台适配器、HCI固件、Bluetooth
协议或真机收发，不能记为蓝牙或UART硬件完成。

### 2026-12-21：共享 AUX_ENABLES 门控驱动（未接真实外设）

默认关闭的`CONFIG_BCM2835_AUX_GATE`新增公共共享门控核心。控制器初始化时
读取完整`AUX_ENABLES`并保存原值，三个独立租约分别对应 mini UART、SPI1、
SPI2；取得时先登记再核对完整寄存器，因此失败也可由显式恢复关闭。使能、
停用和恢复只读改写拥有位，完整保留其他位与未知高位，写后执行屏障和读回。

写前读、写调用或写后回读失败会锁存控制器及故障租约，不盲目写回旧整词；
恢复只允许故障租约，先确认所有非拥有位仍与跟踪值一致，再单独归还原位。
未故障租约不能替故障租约清除状态；健康释放要求先恢复原位且寄存器未漂移，
注销还要求无租约/故障并核对完整原值。此驱动只访问偏移4，不取得父时钟、
引脚或映射；父时钟稳定契约与真实外设会话仍由上层提供。

ASAN/UBSAN模型覆盖三租约交错、未知高位保留、原位启用、写前/写后/读回错误、
外部位与拥有位漂移、错误租约恢复拒绝、恢复重试、先恢复后释放和注销保护。
9份错误源码全部编译成功并被断言拒绝，前后基线、完整原时钟回归及配置隔离
通过。ARM64真实库/普通镜像和强制八API ELF链接通过，普通镜像无门控入口，
普通ELF SHA-256为`5c2e5392f7bf3c57bc3fca836d7f7af006c08ace6e9600343090460b6c7b48b5`，
镜像为`13858344c3a205512da0139daea791386732859e3716d733f40d104ad6c4de67`，
强制八API ELF为`4cecd3e78b099fd544c5f2d95187fa3ec60602cb737e78b3c2f0041b5e018004`。
证据见`/tmp/sinxos-aux-gate-arm64-20261221`及`/tmp/sinxos-aux-gate-archive-20261221`。
尚无真实AUX外设、父时钟稳定契约或硬件门控验收。

### 2026-12-21：蓝牙 AUX 门控与 BT_ON 平台适配器（未接启动入口）

默认关闭的`RASPI4B_BT_PLATFORM`把蓝牙总线契约接到共享`AUX_ENABLES`
门控bit0、CPRMAN VPU 父频率观测和固件expgpio 0（`BT_ON`）。初始化只
验证并保存调用者对象，不访问硬件；实际取得时先读取父频率，确认与调用
者声明的稳定值一致，随后读取完整门控寄存器、强制无线模块处于关断态，
通过公共门控驱动取得UART bit0并启用，最后再次核对父频率。原本已上电
的模块会在取得门控前被关闭，正常关断后也不恢复成上电状态。

上电回调写入`BT_ON`并读回为高，等待120000µs后再次核对父频率；任何
设置、读回或核对失败都尝试重新关断。关闭先写低并读回，之后才恢复并
释放门控。门控保持其他SPI位/未知高位，外部漂移或持久I/O故障会保留
租约和无线电源状态，显式重试不会覆盖其他位。CPRMAN观测用于确认会话
两端值一致，不能证明整个UART传输期间频率连续稳定；该稳定保证仍由
调用者提供。

模型覆盖正常取得/上电/下电/释放及复用、初始已上电、父频前后漂移、AUX
读写与门控写前/写后错误、UART门控被停用时拒绝上电、`BT_ON`设置/读回/
关闭失败、外部 SPI2门控位漂移及持久失败重试。12份错误源码全部编译成功
并被断言拒绝，前后基线、完整蓝牙/时钟回归及配置隔离通过。ARM64真实
库/普通镜像/强制三API ELF链接通过，普通镜像无蓝牙、AUX门控或平台入口。
普通ELF SHA-256为
`c13d1569e79ddebff4b62a69cb7138503394421c103c01bd85c291f442ff3a0c`，镜像为
`887f6e4a7d0ed1581a7952d9e7f6d7efb1563c7556177fb758d53898cab38b5e`，强制三API
ELF为`a47bd174ebfd46f6479e22e2eaaa4f9fe3ab4fb9cae1ece291f328a62d0bda97`。
证据见`/tmp/sinxos-bt-platform-arm64-20261221`及
`/tmp/sinxos-bt-platform-archive-20261221`。尚无使用该适配器建立总线实例的
启动绑定/原引脚快照入口、HCI固件下载、Bluetooth协议、配对或真机证据；
蓝牙与全硬件目标仍未完成。

### 2026-12-21：蓝牙端到端 UART 设备组合（未注册启动调用）

默认关闭的`RASPI4B_BT_DEVICE`把进程内唯一蓝牙owner、平台provider和
BT bus组成一个设备。注入式入口供主机模型串接完整组件；板级入口从当前
运行时FDT重新校验蓝牙资源，要求全局CPRMAN已经初始化，通过mailbox初始化
固件expgpio 0，并在pinctrl无租约/占用时显式开放受限写权限。随后读取
GPIO14/15与GPIO30..33的准确原状态，绑定identity AUX UART映射与ARM
generic timer，再进入真实bus初始化。父频率仍是显式48MHz类调用者契约，
不能由一次CPRMAN观测推导出持续稳定保证。

初始化成功才发布ready设备；bus完整清理失败不保留owner，清理不确定或
bus仍有身份时保留故障设备供`recover_close`继续。普通close遇到bus故障
不能清除owner；数据路径把bus硬件故障传播到设备并拒绝后续操作，恢复
关闭成功后才清空地址与owner。板级入口启用pinctrl写入是不可逆的板级
适配器状态，但本身不改pin；只有之后真实bus取得六脚租约才写BT四脚。

模型以真实provider/共享AUX门控连接独立bus模型，覆盖唯一owner、TX/RX、
关闭后复用、完整失败清理、保留故障/恢复、release失败保留、父频拒绝、
中断拒绝和板级入口参数边界。11份错误源码全部编译成功并被断言拒绝，前后
基线、完整蓝牙/时钟回归及配置隔离通过。ARM64真实库、普通镜像和强制六API
ELF链接通过，普通镜像无蓝牙/平台/总线/门控入口。普通ELF SHA-256为
`69d69a0f8b5e76694af0caf43e64bb9219a60a64c947a56f135dedcc23a0295d`，镜像为
`957fb7212e74e76f405537d66464633f708b01cf3a056f6c1c197a4c84e69b33`，强制六API
ELF为`cd524b25a1d56b3b8129da7014337ecd33200506ea90f97e5f4aa94c7d0ce0fe`。
证据见`/tmp/sinxos-bt-device-arm64-20261221`及
`/tmp/sinxos-bt-device-archive-20261221`。尚无boot调用该设备、HCI命令/
固件下载、Bluetooth协议、配对或真机证据；蓝牙和全硬件目标未完成。

### 2026-12-21：HCI H4 编解码核心（无传输事务/控制器）

默认关闭的公共`HCI_H4`实现Bluetooth Core H4命令与三类事件处理。
Command编码严格生成`0x01|opcode_le16|plen|parameters`，参数上限255，
输出容量、指针回绕及长度信息别名在写前验证，重叠输入经有界临时区处理，
任何失败不修改调用者输出。Event解析器只接受`0x04`，保存event/plen后
逐字节收齐payload；未知指示符清状态并报错，零长度可立即完成，完成后
必须重新开始，不静默跳过或拼接部分包。

Command Complete只接受event0x0e、至少4字节和精确opcode，按HCI布局读取
num packets/opcode/status并返回剩余参数；Command Status只接受event0x0f的
固定4字节布局及精确opcode。非零协议状态原样返回给上层策略，event或
opcode不匹配、畸形长度和空参数均拒绝且不发布结果。

主机模型覆盖Command全部边界与失败不变、Event所有分割位置/零与最大
负载/错误指示符，以及Complete/Status的event、字段、长度、opcode和状态。
12份错误源码全部编译成功并被断言拒绝，前后基线、完整蓝牙回归及配置隔离
通过。ARM64真实库/普通镜像/强制五API ELF链接通过，普通镜像无HCI入口，
普通ELF SHA-256为
`da86e37a3afc150427476ff5225894996a9fae763cffe9475fb38cce656a1098`，镜像为
`7827b28f179f7de65493b338693940fcb11a95622d019d48563fd3698079c448`，强制五API
ELF为`c9268e46cc3663ac85fd435da2a19ee31ec568872194a9a609f34272e1a1d161`。
证据见`/tmp/sinxos-hci-h4-arm64-20261221`及`/tmp/sinxos-hci-h4-archive-20261221`。
尚无UART命令/事件事务、ACL解析、异步事件策略、BCM固件下载、控制器初始化
或真机数据，不能据此记为蓝牙支持完成。

### 2026-12-21：HCI 有界命令/事件事务（尚未绑定蓝牙 UART）

默认关闭的`HCI_TRANSPORT`在`HCI_H4`之上增加回调式命令事务。初始化不
访问硬件；`exchange`先编码并写入一条Command，再在同一1..1000000µs绝对
期限内逐字节读取Event。写入耗时及最后到达的字节也受期限约束，最后字节
恰在边界仍按超时拒绝。

Complete/Status只有在event类型、长度及opcode精确匹配后才作为结果发布；
非零HCI status仍属于成功收到的协议响应，由上层决定策略。其他完整事件
必须由显式回调处理，没有回调即拒绝，不能静默丢掉异步状态。返回参数
指针只在transport下一次交换或重置前有效。

写/读/编码错误、畸形包、超时、未匹配事件或回调失败会锁存FAULT；后续
交换直接返回`EUCLEAN`，避免在部分响应残留串口时重发命令或错配后续
响应。只有owner确认底层已停稳并排空后才能`clear_fault`，含解析器部分
状态的重置；带FAULT对象不能注销。该层不实现自动重试、命令重放、ACL
接收、异步事件队列或真实UART适配。

模型覆盖Complete/Status及其非零状态、异步回调/回调失败、无回调拒绝、
写耗时期限、最后字节边界、部分事件超时、写读/非法指示符失败、FAULT持续
隔离、排空后清除和注销。10份错误源码全部编译成功并被断言拒绝，前后基线、
完整蓝牙回归及配置隔离通过。ARM64真实库/普通镜像/强制四API ELF通过，
普通镜像无HCI入口，普通ELF SHA-256为
`dfb2e6e078cd82a515a198b26f56e178980658e95889583a11199f3d81202753`，镜像为
`7c1ea094ec5d2a7c234d23cf6d167738ec9e4e9fadf578acc77f57ffb507c3a9`，强制四API
ELF为`f34e981440703a6606d33ec5670c5672c9cd1a38fb05aa1252050dc22c3debd4`。
证据见`/tmp/sinxos-hci-transport-arm64-20261221`及
`/tmp/sinxos-hci-transport-archive-20261221`。尚无真实设备UART事务绑定、
ACL、BCM固件下载、控制器初始化、Bluetooth协议或真机证据，不能记为蓝牙
支持完成。

### 2026-12-21：HCI Reset 与只读身份发现（未运行真实控制器）

默认关闭的`HCI_CONTROLLER`在HCI事务层上实现三个标准命令：Reset
`0x0c03`、Read Local Version `0x1001`和Read BD_ADDR `0x1009`。每个命令
必须收到匹配opcode的Command Complete、状态0和严格规定的返回长度；
Command Status不算完成，非零状态返回`-EIO`，截短/超长等畸形响应返回
`-EPROTO`，失败不修改调用者输出。

Read Local Version严格解析每项8字节：HCI version、小端HCI revision、
LMP version、小端manufacturer和LMP subversion；Read BD_ADDR严格复制6字节
线序。无关异步事件仅经显式回调，不能自动丢弃。传输超时或底层I/O失败
继续沿用HCI transport的FAULT隔离，不重试命令。

模型覆盖三个正常命令、错误返回长度、Command Status拒绝、非零状态、
opcode不匹配、大小端字段、输出不变和异步回调。9份错误源码全部编译成功
并被断言拒绝，前后基线、完整蓝牙回归和配置隔离通过。ARM64真实库、普通
镜像及强制三API ELF通过，普通镜像无HCI入口。普通ELF SHA-256为
`15d9cad8befe3adffbf930b6264dcd9066bc319b6cfefa9a631b6773c1a7cbc1`，镜像为
`57168a60f83c150758697932a3fd7b9881160aaf4e94480992171ac7642eb266`，强制三API
ELF为`bfd891f3c12a8146e1dbf3e9e4ee743c730cb3210cf7917ec8c9e66139602824`。
证据见`/tmp/sinxos-hci-controller-arm64-20261221`及
`/tmp/sinxos-hci-controller-archive-20261221`。尚无真实设备UART事务绑定、
Supported Commands/Features/Buffer查询、BCM固件与厂商命令、完整控制器
初始化、Bluetooth协议或真机证据，不能记为蓝牙支持完成。

### 2026-12-21：蓝牙设备到 HCI 的事务绑定（未发真实命令）

默认关闭的`RASPI4B_BT_HCI`只接受已初始化、ready且HCI/设备总线均无故障
的蓝牙设备对象，把其有界写、单字节读和同一微秒时基绑定到HCI transport。
绑定提供原始exchange以及Reset、Read Local Version、Read BD_ADDR包装；
初始化本身不写串口、不改变`BT_ON`或门控。

正常关闭要求transport和设备均无故障，先关闭完整蓝牙设备（停UART、断电、
恢复六脚、归还门控），成功后才注销health transport并清空绑定。任何故障
均拒绝普通关闭；owner调用`recover_close`时先让设备停止、断电、恢复和释放
资源，成功后才能清除HCI解析器/FAULT并解绑，失败则两个对象都保留。该路径
不重发命令、不重放接收字节，避免部分HCI事件残留后错配下一次响应。

模型覆盖初始化设备/总线状态、Reset/Version/BD_ADDR真实回调、正常关闭顺序、
transport/设备故障阻断普通关闭、恢复失败保留、恢复成功清空与中断拒绝。
8份错误源码全部编译成功并被断言拒绝，前后基线、完整蓝牙回归和配置隔离
通过。ARM64真实库、普通镜像和强制七API ELF通过，普通镜像无蓝牙/HCI入口。
普通ELF SHA-256为
`785beb528d5d50c2cf72e47f350f602f1a306f24693bf09726f638edccad3491`，镜像为
`9f8b4e978eec19b5c0c097a09fcbe97d8931509e1bc812953db30401fb289890`，强制七API
ELF为`c87d6a15801bf56b2b05589e21396e80ed651d1446c202ca2c3a96dd6b941877`。
证据见`/tmp/sinxos-bt-hci-arm64-20261221`及`/tmp/sinxos-bt-hci-archive-20261221`。
尚无boot驱动调用、真实串口HCI命令、Supported Commands/Features/Buffer查询、
BCM厂商固件下载、完整控制器初始化、ACL/Bluetooth协议或真机证据；不能据此
说蓝牙支持完成。

### 2026-12-21：HCI 只读能力与缓冲参数查询（未运行真实控制器）

HCI_CONTROLLER现增加Read Local Commands `0x1002`、Read Local Features
`0x1003`与Read Buffer Size `0x1005`。命令和特征响应分别严格校验64与8
字节并原样保存位图；Buffer Size校验7字节，小端解析ACL MTU、SCO MTU、
ACL最大包数与SCO最大包数。同HCI事务与控制器发现规则一致：必须同opcode
Command Complete且status为零，任何截短、超长、错误状态或传输故障都不
修改调用者输出。RASPI4B_BT_HCI同步增加三项真实设备包装。

模型覆盖三个正常响应、短/长响应、字段大小端与偏移、不一致opcode、
Command Status、非零状态、空输出、传输FAULT与适配器转发。14份错误源码
全部编译成功并被断言拒绝，完整蓝牙回归和ARM64真实库/普通镜像/强制十API
ELF通过，普通镜像无相关入口。普通ELF SHA-256为
`08bf3419b8ab60d84deaacbb1e9c552cbfbf84cb7c6a959dffe50c3bedaba363`，镜像为
`a11a6287436ebcee626e8497aa3cee8751a7e5b7c29739e99983a4723ea400ef`，强制十API
ELF为`d37e987a662ab2b8947d918697882b99cdd4b398d2adb1ccaa2a7b310c4ab6c8`。
证据见`/tmp/sinxos-bt-hci-caps-arm64-20261221`及
`/tmp/sinxos-bt-hci-caps-archive-20261221`。尚无能力位策略、厂商命令/固件、
ACL/LE连接或真机发现，不能记为蓝牙支持完成。

### 2026-12-21：Broadcom HCD/minidriver 下载核心（无固件文件）

默认关闭的`HCI_BCM_PATCH`接受调用者提供的外部许可Broadcom minidriver。
记录为小端opcode、u8 plen与参数，不带H4指示符；本机未发现可用的
BCM43455 HCD，因此项目没有新增或下载固件，也不把BLUETOOTH许可要求隐藏。

发送硬件前先遍历完整blob，拒绝空、回绕、截短、尾记录参数不足及1..4096
以外数量，确保末尾损坏不会先发Start。随后发Download Minidriver
`0xfc2e`，只有匹配Command Complete/status0后才等待50ms；逐条补丁命令各用
1..1000000µs绝对期限并同样要求完成/status0，全部成功后才等待250ms。
任何错误立即停止，不重试、不重放，transport FAULT保持锁存。

模型覆盖多命令blob、逐截断/合法边界、数量界、Start或后续status错误、
Command Status拒绝、参数/H4序列、50/250ms延时和校验失败零硬件动作。
9份错误源码全部编译成功并被断言拒绝，完整蓝牙回归、配置隔离及ARM64真实
库/普通镜像/强制两API ELF通过。普通ELF SHA-256为
`d378d4f75a0bbb4c137bc23fa0a6634ce547dbb077b6ab6a840c82fa1d3492fa`，镜像为
`622e5a4ad3d94db0f0998a3a5af132354e0566278442cdf1d253812df54b085f`，强制两API
ELF为`9cc8757f519d2bffda64a4f0c8e07cdaceb9fa0f21614510260aea0c89735c05`。
证据见`/tmp/sinxos-hci-bcm-patch-arm64-20261221`及
`/tmp/sinxos-hci-bcm-patch-archive-20261221`。尚无许可HCD输入、BCM型号/版本
匹配策略、下载后Reset/版本复核、厂商配置或真机下载验收。

### 2026-12-21：BCM4345 固件初始化顺序（外部文件未嵌入/未下载到板卡）

默认关闭的`HCI_BCM_BRINGUP`把外部许可patch、HCI控制器发现和BCM补丁下载
串为一个序列。先验证完整patch，随后Reset并等待100ms、读取Local Version；
仅接受Broadcom manufacturer15及C0 `0x6119`/C5 `0x6606`，并要求调用者给出的
patch型号精确匹配。型号不符在发送Download前拒绝，不自动跨型号回退。

匹配后运行50/250ms补丁流程，再Reset/等待100ms并核对补丁后型号不变，最后
读BD_ADDR。只有全部成功才发布型号、前后版本、地址和命令数；任何错误停止，
不重试/重放。模型覆盖两条型号、损坏blob、不匹配/未知型号、补丁失败、后置
型号变化和延时/写序列。6份错误源码全部编译成功并被断言拒绝，配置隔离及
ARM64真实库/普通镜像/强制一API通过，普通ELF SHA-256为
`fe6605cdbdfe171da190cf64948580bbbc5a751584369e700d3855243add9e13`，镜像为
`85e51610d0a30982a5629af1be146d0af4a7fa5204ba19028062a98fabe08e77`，强制一API
ELF为`52a8bf37b27754743a652d3c7937fd67dfaeb80d9a2c5b3e568e9b2d5783d64e`。
证据见`/tmp/sinxos-hci-bcm-bringup-arm64-20261221`及归档。

离线下载Ubuntu `bluez-firmware 1.2-7`到`/tmp/sinxos-bluez-firmware-20261221`
并只解包检查：C0 `BCM4345C0.hcd`为57622字节、291条命令、SHA-256
`c723c903655086c9f3a1de94a291f495a0f087f1ee6d3ee7bc4c558497aae7bc`，校验器
接受。Debian copyright要求随固件附带BlueZ/Broadcom及Cypress许可声明；文件
未安装、未加入仓库、未配置进构建、未发送到控制器。尚无资源输入/启动调用、
真机下载、补丁后厂商配置、ACL或Bluetooth协议验收。

### 2026-12-21：BCM4345 外部固件资源生成与 ARM64 编译（未启动消费）

新增prepare_bcm_hcd_resources.py，只接受明确的BCM4345C0.hcd或C5文件名。
它遍历完整的opcode/plen/参数结构，要求1..4096条且不超过1MiB；许可文本须
UTF-8、非空并包含BlueZ/Broadcom、Cypress及BCM固件声明。校验失败不创建
输出；成功保存未经修改的hcd.bin/firmware-license.txt、来源哈希manifest与
只读resources.c，资源对象携带型号/subversion、命令数、HCD哈希和内嵌许可。

默认关闭的RASPI4B_BT_FIRMWARE_RESOURCE只在显式CMake生成源存在时编译，
缺源被拒绝。该配置只嵌入数据，不建立设备、不选文件、不上电、不发命令。
4个Python单测和完整蓝牙回归通过。使用Ubuntu bluez-firmware 1.2-7 C0与
Debian copyright实际生成：HCD 57622字节/291命令，许可23043字节；生成清单
`/tmp/sinxos-bt-firmware-resource-20261221/manifest.json`。ARM64实际配置编译
内嵌资源，普通库/镜像与强制hci_bcm_bringup和资源符号的ELF通过，无未解析。
镜像SHA-256 `1ebb945e61b4eea6f63f1704714537a0389fdcfc8f6e1d66940eb8a3c5d77d28`，
强制ELF `81bf3a475a752fd2b1ac76e8d9a91576a26fefc1ac1a7fbb76d8d38f21c36e34`；
证据`/tmp/sinxos-bt-firmware-resource-arm64-20261221`及归档。默认构建仍无
固件。尚未提供CLI/启动消费者，未向硬件发送HCD，也未完成真实补丁下载。

### 2026-12-21：BCM4345 固件 RAM 诊断入口（已构建，未加载真机）

默认关闭的RASPI4B_BT_FIRMWARE_TEST在固件/CPRMAN初始化后读取VPU当前
观测值作为显式父频契约，初始化真实蓝牙设备与HCI，调用带外部许可HCD的
BCM4345 bring-up。成功路径核对型号、版本和BD_ADDR后先尝试健康close；
close失败再recover_close。bring-up/初始化失败同样进入recover_close且不
重放命令；清理失败或对象仍在时报告unknown_or_retained/reboot-required。
只有完整bring-up成功且restored才输出
`BTTEST PASS model=BCM4345C0 commands=291 restored=1 visual=unverified`
（C5模型输出对应名称）；失败可区分`restored=1`和保留状态。

build脚本增加`--bt-firmware-test --bt-hcd FILE --bt-license FILE`，只接受
真实硬件且拒绝缺输入/QEMU；生成并传入显式资源源，只有专用配置启用默认
关闭的TEST/RESOURCE。主机orchestration模型覆盖观测/设备/HCI失败、正常
bring-up关闭、close失败恢复、清理失败保留和参数边界；完整蓝牙回归与配置
隔离通过。实际使用Ubuntu bluez-firmware 1.2-7 C0生成291命令/57622字节与
Debian许可23043字节，ARM64专用镜像SHA-256
`60dc14b35bdfc80cffaf6b8fb6e40aca88e63cfd9cd7b2a52f638a7932c5cef9`，ELF SHA-256
`a57d4db337475de3cebf09f9921d11d698846d39eb74dd02d5205e21afbc0a98`，
确认包含诊断入口、嵌入资源和三组PASS/FAIL标记、无未解析符号。归档与清单见
`/tmp/sinxos-bt-firmware-cli-archive-20261221`及
`/tmp/sinxos-bt-firmware-cli-manifest-20261221.json`。

本阶段没有加载镜像、操作串口/SD或发送HCI；VPU观测仍不是持续频率lease，
`visual=unverified`明确表示无真机证据。尚待按原SD/CRC→WLAN两轮→只读
pinctrl/core恢复顺序后，在单独授权的硬件窗口加载RAM镜像，验收Reset、
补丁下载、后置版本/BD_ADDR、关闭/恢复和物理信号；之后才可推进ACL及协议栈。

### 2026-12-21：HCI ACL H4 编解码（无连接/分片重组）

HCI H4新增ACL编码0x02指示符、12位handle、PB/BC与16位小端数据长度，
支持0..1021字节；handle/PB/BC/长度/容量/输出别名在写前检查，重叠输入
使用memmove且失败不改输出。ACL流解析逐字节验证头与长度，声明超过1021
返回ENOSPC，未知指示符重置报错，完成后需begin。

模型覆盖空/最大/超限包、所有分割点、handle/PB位、长度字节序、错误指示符、
容量不足、重叠/别名输入和错误后状态。19份错误源码全部编译成功并被断言
拒绝，完整蓝牙回归通过。ARM64真实库/普通镜像/强制八API ELF通过，普通
镜像无H4入口。普通ELF SHA-256为
`1725690243e9fbcb55c2f3e99aff197206100a6a364664423977495181e1296a`，镜像为
`530e8cfe660091d73b9b93b18b550b2746c497f965143e2ba805f4696b46613f`，强制八API
ELF为`f45ecb9db87784c0ba547d9f50a522993ecd4ae5b4fa9626b2806e7424de4bb8`。
证据见`/tmp/sinxos-hci-h4-acl-arm64-20261221`及归档。仍无ACL分片重组/调度、
L2CAP/连接、真实数据包或蓝牙协议验收。

### 2026-12-21：HCI Event/ACL 接收多路复用（无持续 worker/连接）

HCI transport按H4指示符分流Event与ACL。`exchange_mux`在等待Command
Complete/Status期间可把完整ACL交回调而保持原命令期限；旧exchange仍立即
拒绝ACL。新增poll在1..1000000µs绝对期限内接收一个完整Event或ACL，
没有首指示符的空闲超时返回ETIMEDOUT但不锁FAULT；读取部分包后超时、I/O、
协议、未允许包型或回调错误均锁存FAULT。成功回调后解析器复位，回调中
包指针只在本次调用内有效。

模型覆盖Command中ACL交错、旧接口拒绝、Event后ACL、空闲后再接收、部分
ACL超时、错误回调/类型、最后字节边界及参数。16份错误源码全部编译成功并
被断言拒绝，完整蓝牙回归通过。ARM64真实库/普通镜像/强制六API ELF通过。
普通ELF SHA-256 `33dd8eb195d21e9f8e0e13fe28a1521223fa2f54e8d00a29d8824823f90c2d01`，
镜像`a120bf4eec3169bec6e5b9026b162642ae8e3790346cb6bccd98f2ca6b339a5a`，强制六API
ELF `7766c4661c5ab047ebb803ab5384702b0309d32dc20aa3b671032edc231833ce`。
证据`/tmp/sinxos-hci-transport-mux-arm64-20261221`及归档。仍无持续接收worker、
ACL流控与分片重组、L2CAP、连接/配对或真实数据包。

### 2026-12-21：HCI ACL 到 L2CAP 分片重组（无 L2CAP/连接）

默认关闭的HCI_ACL_REASSEMBLY维护4个handle槽，接收PB0/PB2起始、PB1续片
和PB3完整 ACL包；首片可为1字节，L2CAP length字段收齐后计算含4字节头的
总长，最大2048字节。不同handle可交错，同handle新start清旧片，只在长度
恰好收齐时发布handle/CID/负载/总长。错序、零长度续片、坏PB、声明超限、
续片溢出、错误完整及槽饱和均拒绝，受影响槽清除而不污染其他连接。结果
负载指向常驻槽直到该槽复用；不解析L2CAP信令/CID路由/连接表/流控。

模型覆盖单/多片、全部合法PB、1字节首片、交错、替换、槽饱和及全部失败
边界。8份错误源码全部编译成功并被断言拒绝，完整蓝牙回归和配置隔离通过。
ARM64真实库/普通镜像/强制两API ELF通过；普通ELF SHA-256
`f3262a1e171dc00611a33d37d49e015a6dd4e87b2cc9206377b2976564327cfa`，镜像
`b5d0d4f68685bc0c9ffc9a8073afe17f9dd98972b8f104c75f596eed8bbb3d06`，强制两API
ELF `ddf2f5dce93ed45e86374c3af5d8bd6200e5116b1a1c53b35725652e33389213`。
证据`/tmp/sinxos-hci-acl-reassembly-arm64-20261221`及归档。尚无L2CAP信令/
CID路由、连接表、流控、真实ACL数据或真机验收。

### 2026-12-21：L2CAP 基础帧与信令解析（无编码/信道状态）

默认关闭的L2CAP_BASIC校验ACL重组结果为L2CAP基本帧，要求总长等于4字节
头加payload；信令解析只接受CID0x0001，并从同一帧中顺序遍历多个
Code/Identifier/Length命令，精确边界返回结束，截短头或Length越界报错。
类型化解码Connection Request的PSM/SCID、Connection Response的DCID/SCID/
result/status、Configure Request/Response的CID/flags/result及可变选项、
Disconnection的CID对，均为小端读取。错误code返回ENOMSG，畸形返回EPROTO，
失败不修改输出；选项指针别名原帧。

模型覆盖基本帧、混合命令、未知/零长命令、全部类型字段和选项、错误code、
截短/超长、非信令CID及边界。9份错误源码全部编译成功并被断言拒绝，完整
蓝牙回归与配置隔离通过。ARM64真实库/普通镜像/强制八API ELF通过；普通
ELF SHA-256 `3ef6c4f7b0d44c225a308af0acd65d701a2e9ef2830308b145b9eac29f3ba4d9`，
镜像`6be0fb17756e10b656ff8bf88b71d1dad4d45a061c75d05534bd093c4e7cdcf8`，强制八API
ELF `128e9cf89aa173ed0c520cdfe6d6886fea482b4019a48d17913927d60755ae49`。
证据`/tmp/sinxos-l2cap-basic-arm64-20261221`及归档。尚无信令编码、CID/通道
管理、选项协商、ERTM/LE credit流控、连接状态机或真实连接。

### 2026-12-21：L2CAP 基础信令编码（无信道状态机）

L2CAP_BASIC新增基本帧、通用信令及Connection Request/Response、Configure
Request/Response、Disconnection编码。长度严格为16位，输出容量、指针回绕、
输出长度别名和选项长度先于写入检查，重叠输入经memmove保留，失败不修改
输出。类型化编码产生与现有解码器一致的小端字段和可变选项。

模型覆盖全部命令原始字节、信令长度、容量不足、指针/长度别名、错误断连
code、异常选项和失败输出，并与真实解码往返。累计17份错误源码均编译成功
并被断言拒绝，完整蓝牙回归通过。ARM64真实库/普通镜像/强制15 API ELF通过；
普通ELF SHA-256 `5c2a82906c4e9ed7c48d6ae9d08984ee880f743796fd12d161c3f97f2230e53a`，
镜像`83db8352960f9ba24b1b42881d776c947a373279d74447c53776e5f3198479f8`，强制15 API
ELF `f9947fc47de6067fe079549b533221e290776bd77b2287515f36d1a95661757b`。
证据`/tmp/sinxos-l2cap-encode-arm64-20261221`及归档。仍无L2CAP通道状态机、
配置选项协商策略、ERTM/LE credit流控、连接/配对或真实传输。

### 2026-12-21：HCI ACL 完成包额度流控（无发送调度/真机事件）

默认关闭的`HCI_FLOW_CONTROL`严格解析Number Of Completed Packets事件，核验
1..63条目、精确1+4*N长度、12位handle和小端完成数；容量不足或任何畸形
都不写出。8个handle槽按1..65535的packet-based额度记账：reserve检查可用
额度和单handle累计，complete先在pending快照上验证完整事件后一次提交，
未知handle、重复累计超量或先合法后非法均不留下部分更新；pending只读查询，
forget仅在pending为零时释放槽。block-based流控未被当作兼容。

模型覆盖1/63条目、12位上下界、事件/长度/容量/高位handle错误、额度不足、
槽满、16位溢出、重新初始化、未知/重复handle、整包回滚、pending和busy
forget。14份错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置隔离通过。
ARM64实际库/普通ELF与镜像/强制六API ELF通过，强制ELF无未解析符号，普通
镜像无流控入口。普通ELF SHA-256为
`12e65343732a4c9ef804e581225c816400c2c29ba9d114184390688e93648262`，镜像为
`aba973933180dfdeca87e5466e3763f573c8c5d73ffc4e0fb139ae899cdda90c`，强制六API
ELF为`68db9b586d8f5769d8957c6f60799ac1b7460d09e2a2ae785f2dbd5fd16a4906`。
证据见`/tmp/sinxos-hci-flow-control-arm64-20261221`及归档。尚无异步事件
回调接线、ACL发送调度、完成包关联、block-based流控、连接或真机证据，不能
据此把蓝牙或板卡支持记为完成。

### 2026-12-21：受额度约束的 HCI ACL 发送调度（无真机包）

HCI transport新增`hci_transport_send_acl`，在有界绝对期限内编码并写出一个
H4 ACL包，不读也不等待完成事件。默认关闭的`HCI_ACL_TX`组合transport、H4
和完成包流控，拥有4个handle常驻PDU槽；每handle暂留一个1..2048字节PDU，
按MTU 1..1021轮转分片，发送前预留一包额度，未分片使用PB3、分片使用PB2/
PB1且BC为0。

`complete_event`先整条事件核验调度槽已发/已确认计数，再原子更新调度槽与
流控额度；未知/未活动handle、重复累计超量、超过已发数和畸形事件都不产生
部分更新。仅全部字节写出且所有分片确认后才归还PDU槽和对应流控槽。
`receive`把Number Of Completed Packets直接消费并归还额度，其他Event/ACL
分别交显式回调；空闲超时保持健康，部分超时、协议、回调或写失败锁存FAULT
并禁止重放。

模型覆盖三片分装、PB/BC、MTU、额度耗尽与归还、句柄复用、4槽、轮转、未知/
重复完成、整事件回滚、未尽确认不退役、Event/ACL分流、空闲/部分超时、写失败
和参数边界。17份错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置隔离
通过。ARM64真实库/普通ELF与镜像/强制七API ELF通过，强制ELF无未解析符号，
普通镜像无发送调度入口。普通ELF SHA-256为
`d44e8a2ea670313a2da9490abe79845736f0b055b422ed4fd4dc1f2a752f0f82`，镜像为
`e902814532ea06a42cfb65cdf58d4c4b1d0bc12835a88522f72d1de4cdbf83bf`，强制七API
ELF为`ee958869f5a01e5ba2ada7d556000465a06c1323ceee8659999a3ae190960919`。
证据见`/tmp/sinxos-acl-tx-arm64-20261221`及归档。尚无每个handle多PDU队列、
持续接收worker、故障重建、L2CAP通道调度、boot绑定或真机ACL包证据，蓝牙
和板卡支持仍未完成。

### 2026-12-21：蓝牙设备适配器的 ACL 绑定与恢复（未上板）

`RASPI4B_BT_HCI`现在依赖并可选绑定`HCI_ACL_TX`，调用者用Read Buffer Size的
ACL MTU与最大包数初始化。新增队列、单包发送和接收包装，全部复核同一真实
设备对象健康状态；ACL未初始化或设备故障时拒绝，不改变硬件。普通close要求
调度器健康且没有任何在途PDU，否则返回EBUSY且不关闭设备；空健康时设备关闭
成功后才释放调度器和transport。

新增`hci_acl_tx_reset`只供owner在控制器已停止并排空后显式调用，丢弃排队/
在途PDU并重建完成额度；`hci_acl_tx_recover`只接受已锁存FAULT。适配器
`recover_close`只有设备完整停止、断电、恢复及释放成功后才reset调度器、清
transport FAULT并解绑；设备恢复失败时保留原绑定，任何路径都不重放旧PDU。

模型新增ACL绑定、参数/中断/设备故障拒绝、空闲接收、实际H4 ACL写入、未确认
PDU阻止close、确认后完整释放、写失败双重锁存、设备恢复失败保留和成功恢复
丢弃在途PDU。10份错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置隔离
通过。真实BSP ARM64库/普通ELF与镜像/强制六API ELF通过，强制ELF无未解析
符号，普通镜像无适配器ACL入口。普通ELF SHA-256为
`d4909a6cf06335c53640c0da65da4bd54bd7e0d883c143e755e15a280586ed8c`，镜像为
`1c09c82513264bdafedb180b4a37803cb39c85f6d3679f17b1b92e9bb40eb8c5`，强制六API
ELF为`533e22592a6baf7ee58d57f2502282eb39c5a794e7dc41e371e1e9012d5a623e`。
证据见`/tmp/sinxos-bt-hci-acl-arm64-20261221`及归档。尚无boot常驻worker、
L2CAP通道、真实ACL包或真机验收，蓝牙与全部20类硬件目标仍未完成。

### 2026-12-21：HCI 事件掩码与 LE 扫描配置命令（未上板）

`HCI_CONTROLLER`增加六个标准配置命令：Set Event Mask `0x0c01`和LE Set Event
Mask `0x2001`写8字节掩码，Write Scan Enable `0x0c1a`只接受Inquiry/Page，
Write LE Host Support `0x0c6d`校验LE与simultaneous关系，LE Set Scan
Parameters `0x200b`写小端interval/window/type/address/filter，LE Set Scan
Enable `0x200c`写enable/filter-duplicate。扫描参数限制interval/window为
`0x0004..0x4000`、window不大于interval，拒绝未知type/address/filter。

六命令必须得到同opcode Command Complete、status0和空返回参数；Command
Status、非零状态、额外字段、超时和传输故障不伪装成功，也不自动重试。真实
`RASPI4B_BT_HCI`提供设备健康门控转发，但尚无默认事件掩码选择、能力驱动的
组合初始化或扫描状态机。

模型覆盖六个真实H4请求、小端字段、合法/非法范围、状态与返回长度、适配器
转发及设备故障拒绝。14份错误源码均编译成功并被断言拒绝，完整蓝牙回归通过。
真实BSP ARM64库/普通ELF与镜像/强制十二API ELF通过，强制ELF无未解析符号，
普通镜像无配置命令入口。普通ELF SHA-256为
`e711b20f5f75a49fc629fa2841c0c86aea8d0b5d1914da52fda2460e78cb6b05`，镜像为
`9e47385e369116b67751f67abf506bd0e5114918b76f5aef0e575039c4dccee2`，强制十二API
ELF为`64150bb17aaff1c8bae4a69415185c58cb9241c70834394c6d55fe0e9c822bb8`。
证据见`/tmp/sinxos-hci-config-arm64-20261221`及归档。尚无真实配置、扫描事件、
连接或真机证据，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：HCI 连接与 LE 广播事件解码（无运行队列）

默认关闭的`HCI_EVENTS`严格解析经典Connection Complete、Disconnection
Complete、Hardware Error，以及LE Meta中的Connection Complete和Advertising
Report。校验固定布局、12位handle、link/role/address边界、小端字段、每条
0..31字节广播数据与1..25条报告，并要求事件恰好在最后一条后结束。非零协议
status保留给上层策略，不转为传输错误；错误码或格式失败不修改调用者输出。
广播数据指针仅别名当前event载荷直到解析器复用。

模型覆盖五种事件、非零status、小端字段、边界/非法字段、空/3/31字节数据、
25条报告、截短/尾随、容量不足、输出不变和空指针。16份错误源码均编译成功
并被断言拒绝，完整蓝牙回归和配置隔离通过。ARM64真实库/普通ELF与镜像/
强制五API ELF通过，强制ELF无未解析符号，普通镜像无事件解码入口。普通ELF
SHA-256为`9bb002ff9c559a3f9eed01db17b270f637a9b34c9321182e4984f51de4dcf0d5`，
镜像为`1450fd3a10d25a78d9701541f9d71896092598f11826c1628ae4b9119c9975b1`，
强制五API ELF为`7e1018dc82d266d5077041f72e3896e7f35cb4df72f31905660d8072cbb81205`。
证据见`/tmp/sinxos-hci-events-arm64-20261221`及归档。尚无持续事件队列、连接
状态机、广播筛选或真机扫描结果，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：控制器能力驱动的组合初始化（显式策略、未上板）

`hci_controller_initialize`把Reset、Local Version、Supported Commands、
Local Features、Buffer Size和BD_ADDR读取串为基础发现，要求ACL MTU为
1..1021、最大ACL包数非零，并从Local Features byte4判断LE与BR/EDR能力。
调用者显式提供Event Mask、可选LE Event Mask及disabled/enabled/simultaneous
LE Host Mode；能力不匹配在发送任何配置命令前拒绝。

匹配后依次写Event/LE Event Mask与LE Host Support，所有命令必须零状态、同
opcode Complete且无返回参数；版本、位图、缓冲、地址和能力布尔值只在全序列
成功后一次发布。失败不重试/不伪装回滚，协议命令失败可能留下已写掩码，需走
完整设备停机复位。真实BSP适配器提供设备健康门控转发。

模型按9条真实H4事件验证完整顺序、LE/BR-EDR组合、host模式、能力/MTU/包数
拒绝、命令错误、写失败FAULT和输出不发布。14份错误源码均编译成功并被断言
拒绝，完整蓝牙回归通过。真实BSP ARM64库/普通ELF与镜像/强制两API ELF通过，
强制ELF无未解析符号，普通镜像无组合初始化入口。普通ELF SHA-256为
`1c268317f511e8c84bd80013d9877d8137eb17130eda4c598af90b5e91cff604`，镜像为
`69f480b39701b42337b2366b49fa56e2a125d0ff83b2846c7061dc0e359cf3d7`，强制两API
ELF为`2a047843429ee4581a3e8bddbeb2dd3a4269dbba11098b2fd9ee943c2ff7bf06`。
证据见`/tmp/sinxos-hci-init-arm64-20261221`及归档。尚无默认策略、配置持久化、
boot调用或真机证据，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：LE 扫描会话与类型化广播报告（未上板）

默认关闭的`HCI_LE_SCANNER`要求调用者LE事件掩码包含Advertising Report位，
再运行能力驱动控制器初始化。start按序写扫描参数和enable，仅两条都成功才
进入scanning；receive只在扫描态运行，将每条完整Advertising Report事件原子
解码为1..25条报告并整组交回调，其他Event仍走显式回调。空闲超时保持扫描
和健康；空/畸形LE Meta、回调或传输错误锁存transport FAULT。stop已停止时
无I/O返回0，停扫失败保留扫描态；卸载优先拒绝FAULT且禁止扫描中静默销毁。

模型组合真实controller/events/transport/H4，覆盖9条初始化、扫描参数/
enable顺序、双start、广播与错误事件、超时、失败start/stop、幂等stop、
fault及回调错误。11份错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置
隔离通过。真实BSP ARM64库/普通ELF与镜像/强制五API ELF通过，强制ELF无未
解析符号，普通镜像无扫描入口。普通ELF SHA-256为
`4cf67056ddf8a98496a142ab34aab96c184198a873cdab56f49d8f05b8e6e471`，镜像为
`dd4498e12428dc55cf4fdc566bd279bf200e778d794e2514374d9fa96e07ede7`，强制五API
ELF为`bcaea2dcba9ec54cbbe2dd0c4061b3f3afd44ff54879089c4661983d73f1d37d`。
证据见`/tmp/sinxos-le-scanner-arm64-20261221`及归档。尚无持续worker、连接
发起、报告存储/筛选、boot调用或真机扫描结果，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：LE 连接发起与取消状态机（未上板）

HCI_CONTROLLER新增LE Create Connection `0x200d`与Cancel `0x200e`。Create写
25字节参数并在写前校验扫描窗口、地址/filter、连接interval、latency、
supervision timeout范围及严格关系、CE长度顺序；只接受Command Status零状态，
Command Complete或非零状态拒绝。Cancel要求同opcode Command Complete、零状态
与空返回参数。

默认关闭的`HCI_LE_INITIATOR`一次跟踪一个连接尝试：start成功进入PENDING并
清旧结果；cancel只有命令成功才进入CANCELLING，失败保持PENDING，空闲或已在
取消时幂等无I/O。receive仅在pending消费LE Connection Complete，完整解码后
返回IDLE并保留结果，只有status0置connected；其他事件走显式回调。空闲超时
健康，协议/回调/I/O失败锁存FAULT并保留pending，卸载要求空闲且健康。

模型覆盖25字节布局、所有范围/关系和标志、命令响应类型、成功/失败/cancel
terminal、重复start、失败/幂等cancel、超时、畸形事件、回调与FAULT。23份
错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置隔离通过。真实BSP ARM64
库/普通ELF与镜像/强制七API ELF通过，强制ELF无未解析符号，普通镜像无发起
入口。普通ELF SHA-256为
`d40488920d37d65e82d04afee5a153cf803cad1a071300890d2637691c426bd0`，镜像为
`29d395f5f728a5339e31656514da5b6b133be533cfa8c6498c1e0c02e7257a70`，强制七API
ELF为`5bb5d973c2cc8d6d75075553f3ae2523925f7cc4a4c4c9f1d9b3b3b739c7b682`。
证据见`/tmp/sinxos-le-initiator-arm64-20261221`及归档。尚无持续worker、通用
多连接管理、GATT/配对、boot调用或真机连接，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：LE 连接槽与断连生命周期（未上板）

HCI_CONTROLLER新增Link Control Disconnect `0x0406`，写小端handle和非零reason，
只接受Command Status零状态；Command Complete、错误状态、非法handle/零reason
拒绝。默认关闭的`HCI_LE_CONNECTIONS`维护4个成功LE连接槽，拒绝非零status/
重复/非法handle和满槽；本地disconnect仅成功后标记disconnecting，重复请求与
命令失败保持原状态。

Disconnection Complete对追踪handle解码并消费：status0释放槽，非零状态保留
连接并清disconnecting，其他事件和未追踪事件走显式回调。空闲超时健康，畸形/
回调/I/O错误锁存FAULT；卸载优先报告FAULT并拒绝仍有活动槽。模型覆盖本地/
远端/失败断连、4槽、重复/缺失handle、命令响应、超时、回调、畸形事件和
FAULT。16份错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置隔离通过。
真实BSP ARM64库/普通ELF与镜像/强制六API ELF通过，强制ELF无未解析符号，
普通镜像无连接管理入口。普通ELF SHA-256为
`9f35b2aa206a2d85e8b4b1a850deb1d11a1e8c31ade56d54e0b753aa0707378c`，镜像为
`2069755744ca26e3a2b3d4c62e51a3cffa896735d5e5663b06dfc729949bea67`，强制六API
ELF为`212cbad29287a20af0455b694d0f384e9b4761d31207fc47fa14c9db1c585e81`。
证据见`/tmp/sinxos-le-connections-arm64-20261221`及归档。尚无worker、L2CAP/
GATT状态清理、配对/boot调用或真机断连，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：ATT 固定信道基础 PDU 编解码（无 GATT 事务）

默认关闭的`ATT_BASIC`面向LE固定CID `0x0004`，解析1..517字节PDU并为
Error Response、MTU Exchange、Read/Read Blob、Write Request/Command、
Notification/Indication提供类型化解码；编码器覆盖请求、响应、写、通知/
指示和Confirmation。Exchange MTU要求至少23，类型化解码校验精确/最小长度，
未知opcode返回ENOMSG、畸形返回EPROTO且不改输出。

编码校验ID长度上限、容量、指针回绕、长度别名、空非零负载、最大517字节PDU，
重叠数据先移动后写头。模型覆盖全部opcode、小端字段、最小/最大边界、别名、
容量和失败输出。16份错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置
隔离通过。真实BSP ARM64库/普通ELF与镜像/强制十七API ELF通过，强制ELF无未
解析符号，普通镜像无ATT入口。普通ELF SHA-256为
`fb2334ee95feb1f66c1f6406ffde7bc20666a04628bdb09fec18431b6ef6c05e`，镜像为
`03808e04dee061d93a787d2e851e58812b1ccfc067ffe43248280d3fded1f741`，强制十七API
ELF为`e957dcdfa4bfce920c3f085bafa850549a598a00401fe7c474ca742571f67adb`。
证据见`/tmp/sinxos-att-basic-arm64-20261221`及归档。尚无GATT服务发现、属性
数据库、长写/订阅/事务队列、配对或真机ATT包，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：ATT GATT 发现类 PDU 编解码（无发现事务）

`ATT_BASIC`扩展现有CID4编解码，加入Find Information Request/Response、
Find By Type Value Request/Response和Read By Type Request/Response。请求
校验有效start/end handle范围、UUID16/128和value上限；响应校验Find Info
格式1/2的4/18字节记录整除、Find By Type Value的4字节handle对整除及Read By
Type的非零entry length与表项整除。所有指针别名输入，错误不修改输出；编码
复用安全前缀/负载移动并检查517字节PDU上限。

模型覆盖全部新增opcode、范围/格式/表项错误、UUID16/128、零/非零value、
重叠输入、容量和最大表长。累计27份错误源码均编译成功并被断言拒绝，完整
蓝牙回归通过。真实BSP ARM64库/普通ELF与镜像/强制二十八API ELF通过，强制
ELF无未解析符号，普通镜像无ATT入口。普通ELF SHA-256为
`e16340e010d9a8b186ceadf2891f29389fba57d3f0d25ee0e71660856b33ef54`，镜像为
`a7709e4d05cc939f3a8075c9cfef53a62ec4c0404097f62c730c08e5e5173f1e`，强制二十八API
ELF为`875eaa31e3a15e4c1b560b574c31ce5c7cb41384eda4a45506650ac2a3c650ba`。
证据见`/tmp/sinxos-att-basic-arm64-20261221`及归档。尚无GATT特征声明解析、
属性数据库、发现事务、配对或真机ATT包，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT MTU 端到端事务（模型，无真机）

新增`hci_acl_tx_sent`查询与默认关闭的`GATT_CLIENT`。客户端绑定独占ACL调度器
和专用LE handle，把ATT Exchange MTU Request构造成L2CAP CID4帧排入调度器；
pump每轮至多发送一个分片，全部字节写出后转WAITING，不等待完成额度归还。
receive组合真实transport、完成包消费、ACL重组、L2CAP与ATT：只有完整CID4
帧匹配Exchange MTU Response或对应Error Response时才收敛，成功MTU取local/
peer较小值；意外opcode/CID、低MTU、畸形帧/续片或回调错误进入FAULT且不重试。

模型覆盖两片请求、1额度暂停与补充后继续、两片响应重组、成功/错误响应与
重新发起、其他Event、超时、协议/CID/续片故障、无回调、队列冲突和参数校验。
15份错误源码均编译成功并被断言拒绝，完整蓝牙回归和配置隔离通过。真实BSP
ARM64库/普通ELF与镜像/强制五API ELF通过，强制ELF无未解析符号，普通镜像无
GATT客户端入口。普通ELF SHA-256为
`ef63bfcfc80a69206cb610445894c7a5e02245cc1e5a6b24177e9c16d50131f0`，镜像为
`4a8249b6afbcfe74d3bca1aa6009a0e769e823401b614aba82094ecad120585c`，强制五API
ELF为`9e405ba237ac49f2fa66439876d3a65ffc5ea82c293caa8505a8224fff4e10ce`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无持续worker、多事务
队列、服务发现/订阅状态、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT 主服务发现（模型，无特征/描述符发现）

`GATT_CLIENT`增加Primary Service Discovery，经真实端到端路径发送ATT Read By
Type Request查询`0x2800`，在单次响应中接受1..8条UUID16(4字节)或UUID128
(18字节)服务声明。校验声明handle在请求范围内且严格递增，end handle由下一条
start-1或请求end推导；匹配opcode的Error Response作为合法结果。非法entry
length、越界/乱序、超容量或错误opcode进入FAULT，不发布部分service数组。

模型覆盖UUID16双服务、UUID128单服务、Attribute Not Found、错误长度/opcode/
error匹配、越界/乱序、超容量和参数，同时保留MTU/额度/重组路径。GATT客户端
累计23份错误源码均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64
库/普通ELF与镜像/强制六API ELF通过，强制ELF无未解析符号，普通镜像无GATT
入口。普通ELF SHA-256为
`4aaaec472fd1c743fa1e26a5690b974ec4efb768ea7b9141baff3f8d56f0b6c3`，镜像为
`0dab8d2d6486c01514c8a5e4c20f10bb56bb6f4a8969c806f0f96fcfe8f4b79e`，强制六API
ELF为`a8d353816a9a3d8691315247009c6fbc1449fd424c573dac902cb232c606c4cf`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无特征/描述符发现、
属性数据库、订阅、worker、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT 特征声明发现（模型，无描述符/读写）

`GATT_CLIENT`增加Characteristic Declaration Read By Type `0x2803`，在服务
handle范围内一次接受1..16个UUID16(7字节)或UUID128(21字节)特征声明。解析
declaration handle、properties、value handle与UUID，校验声明范围/严格递增、
value handle恰为declaration+1且不超过请求end。匹配Error Response合法终止，
非法entry length/value handle/范围/顺序/超容量/opcode进入FAULT且不发布部分
characteristic数组。

模型覆盖UUID16双特征、UUID128单特征、not-found及全部拒绝边界，同时保留
MTU/主服务/额度/重组路径。GATT客户端累计32份错误源码均编译成功并被断言
拒绝，完整蓝牙回归通过。真实BSP ARM64库/普通ELF与镜像/强制七API ELF通过，
强制ELF无未解析符号，普通镜像无GATT入口。普通ELF SHA-256为
`63c22e393ae7c576725a5426d45281eb4a2478229b5b4da52006d93f2c7635e1`，镜像为
`b3e43c15184a2d51c94993883f9a67498f5e394ce7b0d6778d992768ec6c50ad`，强制七API
ELF为`40c197330bf889be7a081daaed4d6346eed060a537fe59143a49039310d28c14`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无描述符发现、属性
读写、订阅、worker、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT 描述符发现（模型，无属性读写）

`GATT_CLIENT`增加Find Information请求，接受Format 1 UUID16与Format 2
UUID128，一次响应最多16个描述符。校验descriptor handle非零、位于请求范围且
严格递增；Attribute Not Found等匹配Error Response合法终止，错误格式/越界/
乱序/超容量/opcode进入FAULT，不发布部分descriptor数组。

模型覆盖Format 1双描述符、Format 2、not-found、错误格式/范围/顺序/17项容量/
opcode/error匹配和范围参数，同时保留MTU/服务/特征与ACL额度/重组路径。GATT
客户端累计39份错误源码均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP
ARM64库/普通ELF与镜像/强制八API ELF通过，强制ELF无未解析符号，普通镜像无
GATT入口。普通ELF SHA-256为
`1ff236ecfe19bbc8dc3ec2e5f66b4d72bf4e62f3a304c811e0499e6283b0a7c2`，镜像为
`cbb3c0d97e76eaec1e145bffc52d19c5306173f8d32c0f4fe78d4e9b4251ad6e`，强制八API
ELF为`ad47f8fa6e99e9a70d20e1c0ecf4e4122e32a709d2d4455a62824ab38353f3ec`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无属性读取/写入、订阅、
worker、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT 属性读取与有效 MTU（模型，无写入）

修正有效ATT MTU初始为规范默认23，只有成功Exchange MTU才提高到local/peer
较小值，后续事务保持该值。`GATT_CLIENT`新增Read Request/Response事务：经
真实CID4/ACL路径发送handle，只接受Read Response或匹配Error Response；成功
值长度受516字节缓冲与`mtu-1`双重限制，完整验证后原子发布value/handle，否则
进入FAULT且不发布部分value。

模型覆盖未协商默认23下小值读取、真实协商48后读取47字节、48 MTU下48字节
响应拒绝、Error Response、错误opcode、零handle、BUSY和队列碰撞，同时保留
MTU/服务/特征/描述符/额度/重组路径。GATT客户端累计47份错误源码均编译成功
并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库/普通ELF与镜像/强制九API
ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。普通ELF SHA-256为
`437ca46e2c01d6ae889d705c9737130899d4d76a0d84550028081e33cc2831b4`，镜像为
`8a67c0e15a8157d71e9e8770a7c93c0248b78017c40b4cbf7543ab1e01156746`，强制九API
ELF为`8e005e9296d2d846d97cb788dbbc94f2771904ccdeeecbe37ae6e2cc5646442f`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无写入、长读/Read Blob
流程、通知订阅、worker、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT 属性写入（模型，无长写/订阅）

ATT层新增Write Response与Confirmation严格空参数解码。`GATT_CLIENT`新增Write
Request事务：写入值受516缓冲与当前`MTU-3`限制，编码及值复制进入CID4/ACL
队列；等待期间不提前发布写入handle/length，只有精确空Write Response才原子
发布WRITE_COMPLETE及字段，匹配Error Response保留码但不发布字段，错误opcode、
带尾随参数响应、超长请求或回调/IO进入FAULT。

模型覆盖默认MTU下20字节成功/21字节拒绝、协商48后45/46边界、请求字节、BUSY、
错误响应、错误/畸形响应和字段原子性。GATT客户端累计54份、ATT累计29份错误
源码均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库/普通ELF与
镜像/强制十API GATT ELF、强制三十API ATT ELF通过，强制ELF无未解析符号，
普通镜像无相应入口。GATT普通ELF SHA-256为
`407f5e8331471254a3014d12c62461e4fb1febf7ab9bae2127aacd738b3c7f91`，镜像为
`17f17870c973d2433329bb19b74f852a5e3d5e7a1647ebf30a13298b294822de`，强制十API
ELF为`1b13c6f9185b5710f3d573b901fbe35a20d4caac3c34d605ae02e660d351dab8`。
ATT普通ELF SHA-256为
`e2581e60a972728a477f0c80c427347c8f5b8e019e0e5bac706250b0fc01acd9`，镜像为
`401519071a3c878431e1d8db7cd4b70926793b395c6ed98b0bb7a30a26becad6`，强制三十API
ELF为`5cb6f5b26008cf6f847871f757f2db8a1d4863b7222c6c9e863068734ec55`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`、`/tmp/sinxos-att-basic-arm64-20261221`
及归档。尚无长写/Read Blob、通知订阅、worker、配对或真机。

### 2026-12-21：GATT Read Blob 单事务（无自动长读循环）

`GATT_CLIENT`新增`read_blob(handle, offset)`，经真实CID4/ACL路径发送ATT Read
Blob Request，只接受Read Blob Response或匹配Error Response。响应受516与当前
`mtu-1`双重限制，成功后原子发布handle/offset/value；错误opcode、超长响应、
回调或IO故障进入FAULT，不发布部分值。API只执行一段，长值由调用者按offset
推进，不自动循环。

模型覆盖小端offset、成功结果、Error Response、错误Read Response opcode、默认
MTU下23字节响应拒绝和BUSY/参数。GATT客户端累计58份错误源码均编译成功并被
断言拒绝，完整蓝牙回归通过。真实BSP ARM64库/普通ELF与镜像/强制十一API ELF
通过，强制ELF无未解析符号，普通镜像无GATT入口。普通ELF SHA-256为
`74b39d4c63187fa3bc8012a9d98c49cbda363d5cd62400951883f696edad6e4e`，镜像为
`64a9b2c0cbe7ea404cc266f0c7917f8a710133a8acca7da47f677ebfa6e521e5`，强制十一API
ELF为`554b4a72d89b3c5f2b822eb144e1c04223af51c77f241fa58640776af48c69b1`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无自动长读循环、长写、
通知订阅、worker、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT 通知与指示确认（模型，无订阅策略）

`GATT_CLIENT`增加单槽常驻通知缓冲，在空闲或请求SENDING/WAITING期间消费
ATT Notification/Indication而不干扰当前事务。校验handle非零、有效MTU与516
容量；未清槽前再收到通知返回EBUSY并进入FAULT，不能覆盖未消费数据。
clear_notification仅释放槽；confirm_indication仅在IDLE且待处理为指示时排队
CID4 ATT Confirmation，队列成功后才清槽，pump将字节写出后发布
CONFIRMATION_SENT并回IDLE。

模型覆盖IDLE通知/指示、重复通知背压、clear、Read等待期间插入指示、忙时拒绝
确认、Confirmation字节/pump结果、超MTU/零handle拒绝。GATT客户端累计65份错误
源码均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库/普通ELF与
镜像/强制十三API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。普通ELF
SHA-256为`ab855b58afd6cb5c9c1f074ff42bb64caf40fbf0e22a41209229672635ad9696`，
镜像为`1a160858691021c10256fca8f16277c6997f36333c692c589a467d801688a29c`，
强制十三API ELF为`c873a0d44f63271cb2f0e1fc3f6d5fefb01b443c162a03ed3c39ed5137c58145`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无自动订阅策略、持久
队列、worker、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT CCCD 订阅控制（模型，无自动订阅发现）

`GATT_CLIENT`新增CCCD `0x2902`订阅接口，把Notification bit0/Indication bit1
组合为1/2/3或0，经ATT Write Request发送。等待期间不改变已发布状态，只允许
精确空Write Response一次提交handle/mask/active；Error Response保留之前已确认
订阅，不把失败写入当成生效。

模型覆盖mask1/2/3/0、发布原子性、错误保留与真实CID4/ACL请求。GATT客户端
累计69份错误源码均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64
库/普通ELF与镜像/强制十四API ELF通过，强制ELF无未解析符号，普通镜像无GATT
入口。普通ELF SHA-256为
`92c38b9f6e041596613871b410d998927f4682d4091f574ada42ec9560c89755`，镜像为
`5a7bded48c073e510aceb433f0f1db47223177fa96736983d720cb604ecb0797`，强制十四API
ELF为`fd584b0c66f1dcb06a71ea7b2fdb3426f0c9376f9cb19455375fb245999a073e`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无CCCD自动发现、订阅
持久化、通知队列、worker、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：GATT 显式长读状态机（模型，无自动 worker）

`GATT_CLIENT`新增read_long_start/read_long_continue：首段Read Response恰为
`MTU-1`且缓冲区未满时保留累计值并发布LONG_READ_CONTINUE，调用者在请求结束
后按累计长度继续Read Blob；短块、0字节块或达到516上限才把完整长值原子复制
到value并发布LONG_READ_COMPLETE。回调内不嵌套队列入包，避免与旧ACL槽或完成
包竞争；错误/意外响应清除active且不发布部分逻辑值。

模型覆盖22字节满块→offset22续读3字节短块、短首块直接完成、非活跃continue/
idle边界和原子值发布。GATT客户端累计76份错误源码均编译成功并被断言拒绝，
完整蓝牙回归通过。真实BSP ARM64库/普通ELF与镜像/强制十六API ELF通过，强制
ELF无未解析符号，普通镜像无GATT入口。普通ELF SHA-256为
`19a13208206ab03b03a2a83cf4c8fc680b01d7504502e73c716040921282ce40`，镜像为
`c87c422ab4748051f23e49ceec467abd160db7caeb8ceeb7d02b158399be0c0d`，强制十六API
ELF为`50ff0c7c14c6e7b543341399013e7950db4561395671fd3fce878ad663928233`。
证据见`/tmp/sinxos-gatt-client-arm64-20261221`及归档。尚无自动读取worker、
并发多长读、长写、配对或真机，蓝牙与全部20类硬件支持仍未完成。

### 2026-12-21：ATT Prepare Write 与 Execute Write 原语（无客户端长写）

ATT层新增Prepare Write Request/Response `0x16/0x17`与Execute Write
Request/Response `0x18/0x19`。Prepare严格解析/编码小端handle、offset与0..512
字节分段值，整PDU最多517字节，支持重叠输入和失败输出不变；Execute Request
只接受flags 0/1，Response只接受对应opcode的空参数。

模型覆盖Prepare请求/响应字节、handle/offset、零与512值、短头、错误opcode/
expected及Execute flags/空响应/错误长度。ATT累计36份错误源码均编译成功并被
断言拒绝，完整蓝牙回归通过。真实BSP ARM64库更新后的普通ELF/镜像、强制
三十六API ATT ELF和强制十六API GATT ELF通过，强制ELF无未解析符号，普通镜像
无相应入口。ATT普通ELF SHA-256为
`95214287a21e4c25a9da3e75d1319232e98cd8d36de918d8270c9ffd8a9d7ad7`，镜像为
`33275c9deae026bf32f7a1561311fe32ece2b0e19e138eae5009640d2443c6d2`，强制三十六
API ELF为`a49a2f937883c698251d2f02a4abf8bf5b24595371dba1724c6f3c8b39a9968b`。
GATT刷新ELF `46040866e7409cde6e4c78548adc2ab550982182ae0abde4f9e9a7617d23e0e6`，
镜像`4d3378a983db3fcda98c895f6d19fdd8cb28635f0f2603cc9c5e1c6aa1bd5b74`，强制十六API
ELF `e913b07c5e0951e62d308c78bcaa8444b9571ed53f533a14784e8cb3e204853a`。
证据见`/tmp/sinxos-att-basic-arm64-20261221`、`/tmp/sinxos-gatt-client-arm64-20261221`
及归档。尚无客户端长写状态机、提交/取消策略、worker、配对或真机。

### 2026-12-21：GATT 可靠长写状态机（模型，无真机提交）

`GATT_CLIENT`新增`write_long_start/write_long_continue/write_long_cancel`。
默认MTU下每段最多18字节，并按小端offset连续发送ATT Prepare Write；每个响应
必须精确回显handle、offset、长度和值，确认后只发布CONTINUE或
READY_EXECUTE，调用者再显式继续或发Execute Write flags1。取消发flags0；只有
精确空Execute Write Response才发布COMPLETE/CANCELLED并清除常驻值，匹配Error
Response保留错误码但不报完成。活跃期间所有常规GATT事务返回EBUSY；通知槽
仍可消费。错误回显、畸形响应、意外opcode或IO故障进入FAULT并清active。

模型覆盖25字节18+7提交、单段路径、取消、全部常规事务互斥、516字节与517
MTU下512+4分段、短/长/改字节/错handle/错offset/错opcode回显、Prepare/
Execute Error Response和畸形Execute Response。105份反向控制全部编译成功并
被断言拒绝（新增29份），完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和
强制十九API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。普通ELF
SHA-256为`6ea0ff6229c77670b95464bd4b5a8b1b16373b4531c27bd9b2800254de429138`，
镜像为`b2221b15cef234db271c2d53c566da04bf09c445dacbb9a910f8acf54d8337a1`，强制十九API
ELF为`33d5e9fe9db674c3d18be462f00435d9635ea17558c853c2a6a6b8047f5796b4`。
证据见`/tmp/sinxos-gatt-long-write-arm64-20261221`及归档
`/tmp/sinxos-gatt-long-write-final-archive-20261221`。尚无持续worker/事件循环、
配对/加密、LE流控/ERTM、完整GATT属性数据库/自动策略、boot调用或真机提交；
原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立介质CRC→指定键鼠恢复
顺序及蓝牙与全部20类硬件缺项保持，不能把模型或链接当作真机支持完成。

### 2026-12-21：GATT 协作式操作 Worker（模型，无真机会话）

默认关闭的`GATT_WORKER`独占绑定一个健康、空闲GATT客户端，提供8深有界队列和
10类操作。每次step最多写一个ACL分片或接收一个包；长读/长写按CONTINUE或
READY_EXECUTE结果自动推进，完成回调返回前不启动下一项，不重放。通知成功后
释放槽位，Indication自动通过CID4 Confirmation确认并在3字节MTU/1额度下保持
在途分片状态；其他HCI Event显式透传。回调错误不重放、重入step返回EBUSY，
协议/传输FAULT传播到后续入队与卸载。

模型验证全部10类操作的顺序与真实请求字节、队列满/序列回绕、长事务、通知与
指示、额度耗尽、回调重入和故障传播。45份错误源码全部编译成功并被断言拒绝，
完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和强制三十二API ELF通过，
强制ELF无未解析符号，普通镜像无Worker入口。普通ELF SHA-256为
`37ec2aa5f6f27f648e4ebf96df2a12a727bc1349e14bd5d28c994c830cf46e98`，镜像为
`6785d431f19c393e76c7704e597e5234d9f69c9b5feba99881bbd5a7a823787b`，强制三十二API
ELF为`bb1adea32457794dbdf3843d1a0fec54d316c2b36b2b1947678bdfc1a622867b`。
证据见`/tmp/sinxos-gatt-worker-arm64-20261221`及归档
`/tmp/sinxos-gatt-worker-final-archive-20261221`。尚无OS线程、扫描/连接状态
联合调度、配对/加密、LE流控/ERTM、完整属性库、boot调用或真机会话；全部20类
硬件范围和原物理恢复顺序保持。

### 2026-12-21：LE 扫描到 GATT 的协作会话（模型，无真机连接）

默认关闭的`HCI_LE_GATT_SESSION`组合显式控制器初始化、扫描、连接发起、连接
跟踪、ACL调度、GATT客户端和操作Worker。请求在首条扫描命令前校验连接范围、
public/random目标及23..517本地ATT MTU。旁路报告交观察回调，目标按地址类型与
6字节地址精确匹配后停止扫描，再经CONNECTION_START/CONNECTING推进；非零连接
结果回到IDLE，成功后使用真实Read Buffer Size建立ACL和GATT。

连接态以纯事件入口把断连交回连接跟踪器；空闲且ACL槽全部确认后完整卸载并回
IDLE，可再次扫描。活动GATT事务中远端断连返回ECONNRESET并进入FAULT，保留
不确定状态而不误清理。显式断连只有在队列、Confirmation和ACL槽静默时允许。
模型覆盖错误地址类型/地址不误匹配、观察/停扫失败、连接失败、真实MTU事务、
空闲断连清理和活动事务断连隔离。30份错误实现全部编译成功并被断言拒绝，
完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和强制四十九API ELF通过，
强制ELF无未解析符号，普通镜像无会话入口。普通ELF SHA-256为
`e072100ae8cbf1f7d546caf35ddd418dca7ec7133e42ae7c777a85b477f3a71a`，镜像为
`7a7dc15f0675f70866f0d9df188ce9d22da7ea4b3a01f47ba82982254ed1728e`，强制四十九API
ELF为`381be5cce0e2c9cce113eef4f6a55d2b2fb42ffb79070c8c156af22465ae1989`。
证据见`/tmp/sinxos-le-gatt-session-arm64-20261221`及归档
`/tmp/sinxos-le-gatt-session-final-archive-20261221`。尚无OS线程、配对加密、
LE Credit/ERTM、多连接调度、完整GATT属性库、boot调用或真机连接；全部20类硬件
范围和原物理恢复顺序保持。

### 2026-12-21：SMP AES-CMAC 与安全工具箱原语（无配对状态机）

默认关闭的`HCI_SMP_CRYPTO`提供AES-128、little-endian AES、RFC 4493 AES-CMAC
和Bluetooth Core `f4/f5/f6/g2/h6/h7/h8`。f4/f5/f6/g2严格转换SMP 128位数值、
256位坐标及wire-order地址，g2输出0..999999 passkey；空CMAC消息合法，输入
输出别名先经局部缓冲，失败不写输出，AES/CMAC临时key schedule明文清零。

公式及测试向量来自Zephyr v3.7.0 Apache-2.0，AES/CMAC底层来自其锁定TinyCrypt
BSD-3提交并命名空间化、改用SinxOS标准头。模型覆盖FIPS-197、RFC 4493空/16/
40/64字节、全部Core官方向量、别名、空指针及输出失败不变。38份错误实现均编译
成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和强制
十API ELF通过，强制ELF无未解析符号，普通镜像无密码入口。普通ELF SHA-256为
`c2b34e6eb0bdf3ab586e2de1061c50379433b46d2b6bf27052ff68b9a4765efe`，镜像为
`3a48a01e0d11f7be78f5cefb0c2c531cf831cc602bdd7a3327326cd2892ce7c5`，强制十API
ELF为`1f430cce694aef07a479ae28a14cdbc77cf0acc960ffd3b25189c7fdc442ea87`。
证据见`/tmp/sinxos-smp-crypto-arm64-20261221`及归档
`/tmp/sinxos-smp-crypto-final-archive-20261221`。两次失败构建已保留：缺ACL配置
依赖的16文件配置失败归档，以及宿主stdint/stddef冲突的1031文件编译失败归档；
补齐依赖并改用SinxOS头后重跑成功。尚无P-256 ECDH、密钥生成、LE Rand绑定、
SMP PDU/状态机、Confirm/DHKeyCheck、密钥分发/持久化或真机配对；全部20类硬件
范围和原物理恢复顺序保持。

### 2026-12-21：SMP P-256 ECDH（无配对状态机）

默认关闭的`HCI_SMP_ECC`在`HCI_SMP_CRYPTO`之上提供NIST P-256密钥生成、公钥
推导/验证和ECDH。标准公钥为64字节大端X||Y，私钥和共享秘密为32字节大端；
私钥限1..n-1，公钥拒绝无穷点/超域/非曲线点并允许基点G。d=1退化标量由封装
按数学定义处理，其余路径采用固定TinyCrypt BSD-2/3-Clause代码。

POSIX默认RNG已关闭，调用者必须传入密码学安全回调。每次调用临时绑定，成功或
RNG/算法失败后都清除内部绑定，重入返回EBUSY；失败不修改输出，临时RNG、私钥、
点乘和秘密缓冲均清零。模型通过RFC6979固定公钥、两方ECDH交叉一致、G、d=1和
高位边界、非法标量/点、别名、RNG失败/重入及失败原子性。25份错误实现均编译
成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和强制
十四API ELF通过，强制ELF无未解析符号，普通镜像无密码入口。普通ELF SHA-256为
`32a81d0a9533785ecf0eb65cd46c300a497517718908f3546b2ef23bf3e93030`，镜像为
`bdb64e2d6915fbe8fe3bd6ed39da40854eb29ad85be06d6325560ac0701a3ab1`，强制十四API
ELF为`2de6fabadcc3ef6293105526057d829ac42715b82aab7fc9f54c3f3e119735b1`。
证据见`/tmp/sinxos-smp-ecc-arm64-20261221`及归档
`/tmp/sinxos-smp-ecc-hardened-final-archive-20261221`。尚无LE Rand绑定、SMP PDU/状态机、
Confirm/DHKeyCheck、密钥分发/安全存储、控制器Generate DHKey调用或真机配对；
全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：SMP 固定信道 PDU 编解码（无事务状态机）

默认关闭的`HCI_SMP_BASIC`覆盖LE固定CID `0x0006`的13种SMP命令，严格校验1..65
总长、精确opcode/长度、IO/OOB/AuthReq/Bonding/密钥长度/分布/错误码/地址类型/
Keypress字段及保留位；Master EDIV按小端，密钥/摘要/nonce保持wire字节。类型化
解码失败不改输出，编码器检查容量、回绕、输出长度别名并允许输入重叠输出。
首轮ASan捕获Identity Address总长应为8却只分配7字节的问题，修复后全命令往返
与边界通过。36份错误实现均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP
ARM64库、普通ELF/镜像和强制二十七API ELF通过，强制ELF无未解析符号，普通镜像
无SMP入口。普通ELF SHA-256为
`3ba6a0657062f1fd8b5164ec949b07ea5eb7dbc9c0ca87665d862c9e5f94e3e3`，镜像为
`725cd20730763744e41983ff2e80389c4c3df5c1904fc72b088160ba1403fbe6`，强制二十七API
ELF为`0f8624866ab5878918a5e09ceb0f8de2c03e5a6ad2ed9a6918ed3c9c053593f2`。
证据见`/tmp/sinxos-smp-basic-arm64-20261221`及归档
`/tmp/sinxos-smp-basic-final-archive-20261221`。尚无SMP事务状态机、L2CAP CID6
绑定、控制器LE Rand/Encrypt/Generate DHKey、密钥分发/安全存储、配对重试/降级
策略或真机配对；全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：HCI LE 安全命令与事件（无配对协调器）

`HCI_CONTROLLER`新增LE Encrypt、Rand、LTK Request Reply/Negative、Start Encryption
与Generate DHKey。Encrypt/Rand严格要求匹配Command Complete、零状态及16/8字节
返回；LTK应答核验状态零和12位handle回显；Start Encryption按handle、raw Random8、
小端EDIV、LTK16发送并接受零状态Command Status；Generate DHKey发送64字节对端
公钥并接受零状态Command Status。失败不修改输出，所有多字节字段保持HCI wire。

`HCI_EVENTS`新增Encryption Change、LE LTK Request和LE Generate DHKey Complete
解码，校验事件/子事件、精确长度、12位handle及enabled范围，非零协议status保留。
模型验证六命令完整H4字节、返回长度、handle回显、异步状态语义和三事件解码。
29份错误实现均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库、普通
ELF/镜像和强制九API ELF通过，强制ELF无未解析符号。普通ELF SHA-256为
`b395a5dd0860f156d144b45acc5016c256bc2aca2c20bfc3db8402a2bb733f80`，镜像为
`aae3effa180d778330f27672942a93f16c78a7fe5eeea835e15db9b8418dd53b`，强制九API
ELF为`3dd475d29f8f740998fbe3c7b862bc4f1c6d486c99ae619370768960d6c22975`。
证据见`/tmp/sinxos-le-security-arm64-20261221`及归档
`/tmp/sinxos-le-security-final-archive-20261221`。首次证据脚本漏开HCI_EVENTS的
1048文件不完整构建已先归档校验；补齐后1049文件构建通过。尚无SMP状态协调器、
LE Rand熵策略、密钥请求/持久化、加密建立后续或真机配对；全部20类硬件范围和
原物理恢复顺序保持。

### 2026-12-21：LE Secure Connections Initiator 状态机（模型，无 CID6 传输）

默认关闭的`HCI_SMP_INITIATOR`以submit/step动作接口实现central侧配对。`start`生成
P-256密钥和本地nonce并产生Pairing Request；`submit`只在ACL回调中复制/校验一个
PDU；`step`在transport外推进公钥、Confirm、Random和双向DHKey Check，支持Just
Works与双方支持数字确认的Numeric Comparison，使用真实P-256、f4/f5/f6/g2并输出
LTK、协商密钥长度与START_ENCRYPTION动作。Passkey Entry/OOB、非零密钥分发、
无SC或不受支持的MITM方法明确返回Pairing Failed；成功或失败后擦除临时私钥、
nonce、DHKey、MacKey和确认值。

模型用独立对端计算验证双方LTK一致、消息/Nonce/Check字节、6位passkey、方法表、
篡改、拒绝、peer Failed、两轮RNG失败、容量不消费输入、终态和秘密擦除。32份错误
实现均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和
强制六API ELF通过，强制ELF无未解析符号，普通镜像无Initiator入口。普通ELF SHA-256为
`0e835b4d54eb3518601bf5455e65e1a8ae54f12896cb2595817552df2bc36b87`，镜像为
`6a59dbb7ad724b15cdb602b863f09f4994819c13f6684a3b0e7215513947db0f`，强制六API
ELF为`83fcb4a06891074d8880ecde05b96a640aa7eed08ff45021d1a510bd30cca2c0`。
证据见`/tmp/sinxos-smp-initiator-arm64-20261221`及归档
`/tmp/sinxos-smp-initiator-final-archive-20261221`。尚无CID6 L2CAP传输适配、LE Rand/
Start Encryption控制器接线、Passkey Entry/OOB、密钥分发/持久化、Responder、
并发连接或真机配对；全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：SMP Client CID6 传输与加密闭环（模型，无长期会话）

默认关闭的`HCI_SMP_CLIENT`独占一个ACL handle，将Initiator动作编码为CID6 L2CAP
帧，使用HCI LE Rand分块获取P-256/nonce/侧信道熵，独立重组响应并在transport
轮询外推进密码运算。本地协议错误发送Pairing Failed，待ACL槽退役后以全零
Random/EDIV和派生LTK发Start Encryption，仅matching handle的status0/enabled1
Encryption Change完成配对；其他handle事件原样透传，错误CID/畸形PDU/IO锁存
FAULT且不重放，重入step返回EBUSY。

模型覆盖Just Works完整真实H4/ACL/CID6链路、10次启动Rand+4次侧信道Rand、独立
对端LTK一致、Numeric拒绝回包、加密命令延迟、Encryption Change成功/失败、
其他handle事件、地址/参数/槽满/故障和终态。27份错误实现均编译成功并被断言
拒绝，完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和强制五API ELF通过，
强制ELF无未解析符号，普通镜像无SMP Client入口。普通ELF SHA-256为
`85706a4d32340e9e649489cce1aaecbfa6a048cf5f9c4698a8e50577c7f40b85`，镜像为
`c9bf8e26324941c4d08ef7e9e7fe1cf420877fb532a646014a9cd8ba56c835e8`，强制五API
ELF为`e0c5f0f676003f98d258c2e82790116339c4d155921115d626bf20cb66de9ecd`。
证据见`/tmp/sinxos-smp-client-arm64-20261221`及归档
`/tmp/sinxos-smp-client-final-archive-20261221`。尚无与GATT Worker长期共享/切换的
会话协调器、Passkey/OOB、密钥分发/持久化、Responder、并发连接或真机配对；
全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：安全 GATT 会话阶段协调（模型，无 Passkey/OOB）

默认关闭的`HCI_LE_SECURE_GATT_SESSION`组合基础扫描/连接/GATT会话与SMP Client。
连接后先初始化SMP，以HCI Rand、CID6和Start Encryption完成Just Works或Numeric
Comparison并等待Encryption Change；PAIRED前不开放GATT。成功后释放SMP绑定并进入
GATT，Numeric提示由外层确认；配对失败、加密失败或配对中断连保持FAILED隔离。
GATT远端断连经基础会话清理worker/client/ACL后回到可复用IDLE，基础GATT fault
映射为外层FAILED。

模型验证真实控制器初始化、connected状态、10+4次Rand、完整CID6配对、延迟加密、
GATT MTU、断连清理、Pairing Failed/Numeric拒绝隔离和阶段/参数故障。18份错误实现
均编译成功并被断言拒绝，完整蓝牙回归通过。真实BSP ARM64库、普通ELF/镜像和强制
五API ELF通过，强制ELF无未解析符号，普通镜像无安全会话入口。普通ELF SHA-256为
`9eefd119caee481a897bea19b462c61aeaaf87209d652d13969a431735c16068`，镜像为
`da16404289fca7103ad6b3b005c5c36fec064b65821d4ba27792092f3365acd0`，强制五API
ELF为`031d1eaaf3dae40a43b843993998bad79ac4e215fd968c38415d7ba97022c973`。
证据见`/tmp/sinxos-secure-gatt-arm64-20261221`及归档
`/tmp/sinxos-secure-gatt-final-archive-20261221`。尚无Passkey/OOB、密钥分发/持久化、
Responder、多连接、boot调用或真机配对；全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：SMP 绑定密钥分发（模型，仅 RAM）

`HCI_SMP_INITIATOR`新增`responder_key_distribution`配置，Pairing Request可请求
Identity/Signing密钥，Pairing Response只接受本地请求子集且拒绝Encryption/Link
Key或本地未请求位。`HCI_SMP_CLIENT`在协商到responder密钥且Encryption Change成功
后进入DISTRIBUTING，按Identity Information→Identity Address Information→Signing
Information接收Identity-only、Signing-only或两者，`received_key_mask`只给已完成
的SMP协议位。错序/畸形/未请求PDU发送Pairing Failed；任何分发失败、传输故障或
远端Pairing Failed都会擦除部分IRK、身份地址、CSRK和分发缓冲，未全部收齐不会
返回ENCRYPTED。

`HCI_LE_SECURE_GATT_SESSION`在协商到responder密钥时等待全部分发完成才释放SMP
绑定并返回PAIRED/开放GATT。成功后RAM保留pairing_method、encryption_key_size、
received_key_mask、peer身份地址、LTK、IRK、CSRK与keys_captured；新一次成功的
session start或uninitialize清除这些字段。密钥不写入非易失存储，不提供重连安全
数据库、Encryption/Link Key或本地分发、Passkey/OOB、Responder、多连接或boot常驻
入口。

Initiator 33份、Client 38份、安全GATT 29份错误实现全部编译成功并被断言拒绝；
完整蓝牙回归、Pi 4B配置隔离和真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，
强制ELF无未解析符号，普通镜像无安全会话入口。普通ELF SHA-256为
`549dcebce89b8ef6d5ad326c9577244df2d5ac5f4b7c894fa2100e4705c6c1f4`，镜像为
`5b96f878de806f3c39c1b10b81412290e4d2c54d4cb7c540520b27fa6ab16932`，强制五API
ELF为`2657e239c50d76f2d1c83e2ffbcb173ceb38e8f426e2059c076d50aa4a3b620d`。
证据见`/tmp/sinxos-secure-bond-gatt-arm64-20261221`及归档
`/tmp/sinxos-secure-bond-gatt-final-archive-20261221`；完整构建目录1068个文件已
逐文件核对SHA-256后清理。此次没有访问或复位真实板卡，`hardware_verified=false`；
蓝牙真机初始化、真实对端配对/重连与故障恢复仍未验收，全部20类硬件范围和原物理
恢复顺序保持。

### 2026-12-21：LE 绑定记录存储与规范镜像（仅 RAM/序列化）

默认关闭的`HCI_LE_BOND_STORE`提供4槽固定RAM记录，每槽保存peer连接地址/类型、
身份地址/类型、配对方法、加密密钥长度、Identity/Signing协议位、LTK、IRK和CSRK。
记录校验限制peer类型0/1、方法Just Works/Numeric、密钥7..16、分布位仅
Identity/Signing，并要求未收到Identity时身份地址与IRK全零、未收到Signing时CSRK
全零。put按peer类型与6字节地址原位更新，满槽返回ENOMEM且不改旧记录；find原子
复制并保持缺失输出不变；remove、clear及uninitialize擦除驻留密钥。

serialize生成固定284字节规范镜像：`SXBT`头、版本1、4槽、68字节记录及末尾
CRC-32。restore先核对精确长度、头、每条记录、空槽/保留字节和CRC，再一次性替换
RAM；任何错误都保持旧记录。模型覆盖全部280字节数据与32位校验逐位翻转、损坏
空槽/记录/头、容量和输出别名、失败原子性与密钥擦除。CRC只检测意外损坏，不是
带密钥真实性校验；镜像内LTK/IRK/CSRK为明文，落盘后端必须另行提供原子写入、
机密性和认证存储。

48份错误实现全部编译成功并被断言拒绝，完整蓝牙回归、Pi 4B配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制八API ELF通过；强制ELF无未解析符号，普通镜像无bond
store入口。普通ELF SHA-256为
`ec499c1aba9310f1de9f7e530da1250ccc98a0f80beeb8d040f242893b112712`，镜像为
`ee1f1154e640f12de48ead202a6bdefdd4181b056769b053f211abaac086d200`，强制八API
ELF为`0d14d5591720d11225f60d3724e26f3063666455b46db271498ae735f7690744`。
证据见`/tmp/sinxos-bond-store-arm64-20261221`及归档
`/tmp/sinxos-bond-store-final-archive-20261221`；完整构建1069个普通文件与3个符号
链接已逐项校验后清理。没有访问或复位真实板卡，`hardware_verified=false`；模块
尚未接入平台持久化、可信密钥封装、自动配对保存、旧LTK重连或boot运行，全部20类
硬件范围和原物理恢复顺序保持。

### 2026-12-21：绑定保存与旧 LTK 重连（模型，无持久化后端）

默认关闭的`HCI_LE_RECONNECT_CLIENT`按peer类型/地址查找已初始化RAM绑定，校验
密钥长度与MITM策略后以LTK、全零Random/EDIV发LE Start Encryption；匹配handle的
Encryption Change成功后返回ENCRYPTED，失败、断连和协议/IO错误擦除副本。匹配LE
LTK Request先在事件回调暂存，在transport轮询外仅对zero Random/EDIV正回复存储
LTK，否则Negative Reply；其他事件透传。此阶段独占transport，不接受ACL流量，
成功绑定保留到uninitialize。

`HCI_LE_SECURE_GATT_SESSION`现接受可选`bond_store`：配对成功保存绑定；连接后先
查找并用旧LTK重加密，成功返回新`REENCRYPTED`并回填RAM输出后开放GATT，不运行
SMP或HCI Rand。缺失绑定或MITM配置不能接受的Just Works绑定回退正常配对，无store
保持原流程；存储失败在开放GATT前进入FAILED。GATT阶段断连仍清理回IDLE，下一
会话可复用RAM记录。模型覆盖配对保存、Just Works/Numeric重连、LTK正负应答、
其他handle事件、缺失/无store回退、断连、失败擦除与重入。

Reconnect 36份、安全GATT累计50份错误实现全部编译成功并被断言拒绝；完整蓝牙回归、
Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过，强制ELF无未
解析符号，普通镜像无bond/reconnect/secure session入口。普通ELF SHA-256为
`329ae3827640653a89a3d1f9bb8f189efae74eb43d8aedb1c3d6b8ec5e6277ba`，镜像为
`bf93b286af3d9f650d9febbbef92117d9bee7d19a94d632522cd458684c957d2`，强制九API
ELF为`908f3fc2e0e616693bd02124957b2c8f054cb3125dc0d763fdd41ea25dfeac1c`。
证据见`/tmp/sinxos-bond-reconnect-arm64-20261221`及归档
`/tmp/sinxos-bond-reconnect-final-archive-20261221`；完整构建1070个普通文件与3个
符号链接已逐项校验后清理。此次没有访问或复位板卡，`hardware_verified=false`；
尚无平台持久化后端/自动加载、可信封装、Passkey/OOB、Responder、Legacy LTK随机
EDIV、多连接并发、boot常驻或真机配对/重连，全部20类硬件范围和原物理恢复顺序
保持。

### 2026-12-21：LE SC Passkey Entry（模型，无 OOB）

`HCI_SMP_INITIATOR`按双方IO/MITM要求选择Passkey display或entry；OOB、无合法
方法、要求MITM但任一方No I/O明确失败。display端以32位拒绝采样无偏生成
0..999999并公开；entry端需`passkey_available/passkey`。20轮每轮生成新Random，
`f4(localX,peerX,r,0x80|bit)`产生/验证Confirm；第20轮末轮双方Random参与f5
MacKey/LTK派生，f6的R使用4字节小端passkey加12字节零，完成双向DHKey Check后
擦除passkey和临时秘密。Client及安全会话传播配置，绑定存储/重连支持Passkey
display/entry并视作MITM合格；Just Works仍不能满足MITM要求。

模型用独立对端验证5组IO方向、20轮双方Confirm/随机更新、拒绝采样、边界passkey、
缺失输入、MITM降级拒绝、Confirm篡改及四类Bond方法保存/重连。Initiator累计51份、
Client 39份、安全GATT 56份、Bond Store 48份、Reconnect 38份错误实现全部编译成功
并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制
九API ELF通过，强制ELF无未解析符号，普通镜像无相关入口。普通ELF SHA-256为
`e2bc2c59183cd67cb5454393a5940b13b70cbdc17ab482fd12d8c4b806762c44`，镜像为
`3409d6e8617d1aadbdfecf0969ded751f642b11157eb6d805eb4ebb7f923610e`，强制九API
ELF为`de632a089172c91f52bbb7827e1dd9b6a9037b1873badce10e1d991116939af9`。
证据见`/tmp/sinxos-passkey-arm64-20261221`及归档
`/tmp/sinxos-passkey-final-archive-20261221`；完整构建1070个普通文件与3个符号链接
已逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；尚无OOB、平台
持久化后端/自动加载、可信封装、Responder、Legacy LTK、多连接/ACL并发、boot常驻
或真机Passkey配对/重连，全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：板级 Bluetooth 运行时组合（模型，未上板）

默认关闭的`RASPI4B_BT_RUNTIME`把真实BCM4345固件bring-up、设备/HCI ACL、runtime
自有4槽RAM绑定、安全配对/Passkey/重连与GATT会话组合为一个显式状态机。initialize
只在调用者请求时读取稳定VPU父频、初始化六脚/UART/电源、处理许可HCD、运行控制器
初始化并建立安全会话；start/step/numeric_confirm推进扫描、连接、SMP/GATT；公开
`secure`保留既有GATT操作入口。正常close要求READY/IDLE并按安全会话→HCI/设备→
RAM绑定顺序清理；HCI关闭失败进入FAILED。恢复只允许FAILED，先恢复设备/电源/UART/
pins并丢弃在途ACL，成功后才擦除会话与密钥，恢复失败保留且不重放HCI。

组合模型覆盖父频、设备、HCI、bring-up、会话初始化失败及清理失败保留，成功配置/
回调/超时转发、Numeric/GATT/断连、关闭顺序、关闭失败保留、重复FAILED step无重放
和中断环境拒绝。33份反向控制、完整蓝牙回归及Pi 4B配置隔离通过；真实BSP ARM64
库/普通ELF/镜像/强制六API ELF通过，强制ELF无未解析符号，普通镜像无runtime入口。
普通ELF SHA-256为
`c58f82d97e1134a2ef7f52fc3b6f5895ef76a4a21b4a6d58dc78b11465b2929c`，镜像为
`5db2a1c4d3142e590bda8a6a91e0ae3413a4631dc4300ebb64b5c69523f123ba`，强制六API
ELF为`a93336afb9bbc4530aa8146379d3a2d0a0b2b89f2523d4fa7624ed76cc967c29`。
成功证据见`/tmp/sinxos-bt-runtime-arm64-20261221`及归档
`/tmp/sinxos-bt-runtime-final-archive-20261221`，1074个普通文件与3个符号链接已校验
后清理。首次漏开HCD资源/Bring-up/Patch的配置失败构建保存于
`/tmp/sinxos-bt-runtime-config-fail-archive-20261221`及
`/tmp/sinxos-bt-runtime-arm64-config-fail-20261221`（16个普通文件与3个符号链接）。
此次未访问或复位板卡，`hardware_verified=false`；尚无OS worker线程、boot/CLI入口、
默认目标/策略、平台持久化和真机固件/配对/GATT/重连验收，全部20类硬件范围和原
物理恢复顺序保持。

### 2026-12-21：Bluetooth 协作式 OS worker（模型，无 CLI/boot）

Runtime新增显式`abort`用于取消READY/ACTIVE，先由BSP恢复设备/电源/UART/pins并
丢弃在途ACL，成功后擦除会话与密钥；恢复失败进入FAILED。默认关闭的
`RASPI4B_BT_WORKER`用单个16 KiB栈work queue执行初始化、重新start和有界step，
Numeric决定排到下一worker周期。pending stop同步取消后关闭/中止，worker回调内
执行stop时转STOPPING并由当前step返回后收尾；FAILED必须显式recover_close，操作
错误与清理错误分别保留。

模型覆盖队列创建/入队/取消/释放故障、首次与重连周期、Numeric、状态快照、pending
与running异步停止、READY正常close、ACTIVE abort、FAILED恢复、重复操作和中断
上下文拒绝。Runtime 37份、Worker 34份反向控制、完整蓝牙回归及Pi 4B配置隔离通过；
真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过，强制ELF无未解析符号，普通镜像
无worker入口。普通ELF SHA-256为
`4c982aa08df5eeffc3ac107aa55bb0f2a1d9cf5dc52c536b99a69d111289edf7`，镜像为
`0ab3612bda4c094ec81aeefc0aa88e34c2923188fce397ff6ea71b2c66b25e1d`，强制七API
ELF为`3539bf6af6d733892d1e4db48caae4737578aeba257497112cb2e6592ecdf2e5`。
证据见`/tmp/sinxos-bt-worker-arm64-20261221`及归档
`/tmp/sinxos-bt-worker-final-archive-20261221`，1075个普通文件与3个符号链接已逐项
校验后清理。此次未访问或复位板卡，`hardware_verified=false`；worker尚无GATT命令
注入队列，没有CLI/boot启动入口、默认扫描目标/安全策略、平台持久化或真机BCM4345
固件/配对/GATT/重连验收，全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：Bluetooth Worker GATT 有界命令队列（模型，无 CLI）

Worker增加8槽命令队列，其他任务只在临界区复制MTU、服务/特征/描述符发现、
读/Read Blob/写、订阅、长读/长写与disconnect。worker用独立64位order保持FIFO，
每轮最多向cooperative GATT Worker提交一条；底层sequence仅在工作任务绑定，完成
回调原子保存status/result/error/client并调用配置的观察回调，调用者按job领取并
释放槽。32位job回绕跳过0，跨槽顺序不依赖回绕后的数值；discard只取消尚未提交
命令。底层EBUSY等错误形成完成结果，停止、断连、失败或回到IDLE将未完成命令
收敛为-ECONNRESET/实际错误；未领取DONE槽阻止worker卸载。

模型覆盖8槽满/拒绝、跨槽FIFO、job回绕、全部10类操作参数、disconnect、延迟到
worker上下文提交、完成观察回调、completion/discard边界、断连和停止失败收敛、
未领取完成阻止卸载及队列结构故障。Runtime 37份、Worker 73份反向控制、完整蓝牙
回归及Pi 4B配置隔离通过；真实BSP ARM64库/普通ELF/镜像/强制二十API ELF通过，
强制ELF无未解析符号，普通镜像无worker入口。普通ELF SHA-256为
`1f9c11790a68e35ee5f3831935c5a3fa15b10a4144b3ba9887cfcc3a65279a47`，镜像为
`0cf5ae201065dc543cfc0e86b65a2d17dd6e3830dc51fe9d248abf74e91b948c`，强制二十
API ELF为`b6ace2887bef0ae77a2f225f0086ba348c2dd2b79234991e647ce65bcccffb49`。
证据见`/tmp/sinxos-bt-gatt-worker-arm64-20261221`及归档
`/tmp/sinxos-bt-gatt-worker-final-archive-20261221`，1075个普通文件与3个符号链接
已逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；仍无CLI/boot
启动入口、默认目标/安全策略、平台持久化或真机BCM4345固件/配对/GATT/重连验收，
全部20类硬件范围和原物理恢复顺序保持。

### 2026-12-21：Bluetooth 显式 runtime shell（模型，无真机验收）

默认关闭的`RASPI4B_BT_CLI`依赖`RASPI4B_BT_WORKER`，在Pi 4B命令表注册`bt`。
`bt open`以九个必填字段解析peer/local地址、地址类型、IO、AuthReq、responder
distribution、可选`none`或0..999999 passkey及1..1000000 us超时，只创建worker
队列，不开机、不写控制器。MAC按12位十六进制输入并保持HCI wire字节序；AuthReq
在open时即要求LE SC、合法bonding、无Keypress/CT2/保留位，MITM时拒绝
NoInputOutput；distribution只允许Identity/Signing。扫描固定0x60/0x30主动扫描并
过滤重复，连接固定interval 0x18..0x28、supervision 0xfa、CE 0x10..0x20并接受
全部报告，本地ATT MTU 64、worker step timeout 1000 us、延迟1 tick，无默认目标。

`bt start`才显式上电并调度runtime；stop/recover/uninit/status/numeric透传worker。
MTU、服务/特征/描述符发现、读/Blob/写、订阅、长读/长写及disconnect仅入队并打印
job，调用者以`bt completion JOB`领取status/result/error并释放槽，`bt discard JOB`
只取消未提交项。命令拒绝重入，不创建额外线程、不由boot自动运行。Worker公开
统计只在Passkey display方向返回生成码，entry方向不暴露调用者输入；入口参数
修复同时增加对应回归断言。

Shell 56份、Worker 74份反向控制均编译成功并被断言拒绝；完整蓝牙回归、Pi 4B
构建配置隔离通过。真实BSP ARM64库、普通`sinxos-init`/镜像和强制二十API ELF
链接通过且无未解析符号；普通ELF现在含`g_raspi4b_bt_command`及全部worker API，
这是显式CLI入口的预期链接证据，不代表boot会自动运行。普通ELF SHA-256为
`8ab4ce621b5b21f933677bd4f7d9c513c610a0149de9a30c18339ee86451088f`，镜像为
`05d5780d71009bd2c1a3eeddfd51f932d4e6238519a45ca5586306353c1feca1`，强制二十
API ELF为`853d527b30a6c80675f010bfd2069ce13ba5af29f12c76ccb3970918e278d57a`。
证据见`/tmp/sinxos-bt-cli-arm64-20261221`及归档
`/tmp/sinxos-bt-cli-final-archive-20261221`，1076个普通文件与3个符号链接已逐项
校验后清理；加强open参数校验前的成功构建保存在
`/tmp/sinxos-bt-cli-prevalidation-final-archive-20261221`。

此次没有访问或复位板卡，`hardware_verified=false`。仍无真实BCM4345固件下载、
扫描、配对、GATT、重连或恢复验收，也无boot常驻入口；OOB、平台持久化安全后端
与可信密钥封装/自动加载、Responder/peripheral、Legacy LTK及多连接/ACL并发尚未
实现。全部20类硬件目标与原物理恢复顺序保持，不把模型或链接通过写成全硬件完成。

### 2026-12-21：LE 传统广播控制器与状态机（模型，无 Responder/真机）

`HCI_CONTROLLER`新增传统LE Set Advertising Parameters/Data、Set Scan Response
Data和Set Advertising Enable。参数校验interval 0x0020..0x4000及min≤max、四种
legacy广告类型、own/peer地址类型、非零37/38/39通道子集和filter policy；两份payload
限0..31字节并补齐未用字节。四个命令均要求匹配Command Complete、status零和空返回。

默认关闭的`HCI_LE_ADVERTISER`要求LE事件掩码包含Connection Complete；initialize
绑定已配置控制器但不开始广播。start依次写参数、广播数据、扫描响应和enable，
仅四步全成功才发布状态/payload。失败保持未广播且不重放，前序payload可能已写入
控制器。receive解码LE Connection Complete，成功结果必须是peripheral角色；任一
合法完成事件在回调前清本地advertising标记，因为控制器已终止legacy广告。非零
status保留为事件数据；其他事件显式转交，空闲超时保留广播，协议/回调/传输失败
锁存FAULT。stop在disable失败时保留状态；uninitialize仍拒绝广播中或FAULT对象。

测试覆盖四项命令的编码/边界/状态/故障、四步各自失败、零payload与尾部清零、
非广播态拒绝、peripheral角色门控、自动停广播、非零status交付、其他事件路由、
停止失败保留和卸载约束。控制器与状态机共51份错误实现全部编译成功并被断言拒绝；
完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过。
强制ELF无未解析符号，普通镜像无广告入口。普通ELF SHA-256为
`003d30bec1f648c7a69ce372f5b19bf22c44076dd83bd54c75103059be8c20eb`，镜像为
`07243dc1785133ed373a38b1eee01519baae47f027cdd523d37f9bf906c9eb11`，强制九API
ELF为`1e4c405e7affbeddb86a12f0a084817170487a2b5341401fd2e232b0367c4172`。
证据见`/tmp/sinxos-le-advertiser-arm64-20261221`及归档
`/tmp/sinxos-le-advertiser-final-archive-20261221`，1049个普通文件与3个符号链接
逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；尚无Responder
配对、GATT服务端、广告到连接的组合生命周期、worker/boot入口或真实广播/连接验收，
外设角色与全部20类硬件目标仍未完成。

### 2026-12-21：修正 SMP Initiator Confirm 顺序（互操作修正，无真机）

核对Core的LE Secure Connections流程时确认，Initiator在收到对端公钥并生成DHKey
后应先发送本端Pairing Confirm，收到对端Confirm后才发送Random。此前仅Passkey
Entry在公钥后发送Confirm，Just Works与Numeric Comparison等待对端先发Confirm，
模型自洽但不能与标准Responder正确互通。

现三种方法统一在公钥处理后以本地公钥、对端公钥和本地Random计算并发送Confirm
（Passkey继续设置0x80与当前密钥位）；收到对端Confirm后发送本端Random，Passkey
后续每轮仍生成新Random/Confirm。Initiator单元测试核对Confirm内容，Client和
安全GATT组合模型改为Initiator Confirm→Responder Confirm→Initiator Random→
Responder Random的标准顺序；秘密擦除、Numeric拒绝、Passkey 20轮和DHKey Check
边界保持。

Initiator 54份、Client 39份、安全GATT 56份反向控制全部编译成功并被断言拒绝；
完整蓝牙回归、Pi 4B配置隔离和真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，
强制ELF无未解析符号，普通镜像无Initiator入口。普通ELF SHA-256为
`8ba48adb9906b32eb8c68f3a969cce6e39aa8f0097545704e927c73810e46d20`，镜像为
`61965b48485e51d7ebe7be2db10c1d80d6848684844ff2494e8d0a93e9ad38dd`，强制六API
ELF为`d5e2617167e8ad78b02285ccf66bc74594e7c9a145832a034cc7681cc35b1738`。
证据见`/tmp/sinxos-smp-initiator-confirm-arm64-20261221`及归档
`/tmp/sinxos-smp-initiator-confirm-final-archive-20261221`，1056个普通文件与3个
符号链接已逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；仍
无Responder或真机配对证据，蓝牙与全部20类硬件目标未完成。

### 2026-12-21：SMP Responder 状态机（模型双端互通，无 ACL/真机）

新增默认关闭的`HCI_SMP_RESPONDER`，显式绑定地址、IO/Auth策略、要请求的对端
Identity/Signing密钥及RNG。start、submit、step与Initiator采用相同边定义：先
生成P-256密钥对和nonce等待Pairing Request，再按Request→Response→Public Key→
Confirm→Random→DHKey Check推进。收到Initiator Confirm才发Responder Confirm，
收到并验证Initiator Random才发Responder Random；支持Just Works、Numeric
Comparison和20轮Passkey display/entry，Passkey每轮生成新nonce。Numeric在随机数
发出后显式返回CONFIRM_NUMERIC，等待本端决定后才消费DHKey Check。

Pairing Response的Initiator密钥位只取本地请求与对端提供的Identity/Signing
交集，Responder密钥位保持零，不虚假声明本地分发。f4/f5/g2/f6按双方角色、
Random和地址顺序计算；Initiator DHKey Check验证通过后才计算并发送Responder
DHKey Check，进入COMPLETE并保留MacKey/LTK。调用者负责发送末个PDU并等待
Initiator启动链路加密。成功、拒绝、篡改、协议错和对端Pairing Failed都清临时
秘密，失败/卸载清LTK；start失败保持IDLE。

测试使用真实Initiator与Responder双端完成Just Works、Numeric接受/拒绝及Passkey
两个方向，验证双方Numeric/Passkey、每轮新Random、相同LTK和最终DHKey Check；
另覆盖密钥交集、OOB/缺SC/MITM NoIO/缺Passkey、非法公钥、Confirm与DHKey篡改、
共享秘密RNG失败、Peer Failed、容量、重入、错误命令和卸载清零。59份错误实现
全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/
普通ELF/镜像/强制六API ELF通过。强制ELF无未解析符号，普通镜像无Responder入口。
普通ELF SHA-256为
`7da2b0e36a43a5410a482491f92c5430959ea80c193bdd17913a441b9942f54b`，镜像为
`e6640b43abdda2805f5f65b39fa6112316708ff9a42a93238b31ceb6c37cbae3`，强制六API
ELF为`f1ed8150718d640a19abc403b46dc0feafc67e9c8495d8f8e5f7401f94863855`。
证据见`/tmp/sinxos-smp-responder-arm64-20261221`及归档
`/tmp/sinxos-smp-responder-final-archive-20261221`，1056个普通文件与3个符号链接
逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；尚无Responder
到CID6 ACL传输、peripheral生命周期绑定、本地密钥分发、平台持久化、GATT服务端
或真机配对验收，外设角色与全部20类硬件目标仍未完成。

### 2026-12-21：Responder CID6/ACL 适配与绑定密钥接收（模型，无外设会话）

默认关闭的`HCI_SMP_RESPONDER_CLIENT`独占一个健康LE handle，将Responder动作经
L2CAP CID6和HCI ACL调度器收发。initialize拒绝占用handle或故障调度器；start通过
HCI LE Rand补齐P-256/nonce后等待Pairing Request，不主动排队PDU。每轮step至多
写一个分片或收一包，完整重组后只在transport外推进Responder。最终DHKey Check
发送完最后分片才进入WAIT_ENCRYPTION，本地Pairing Failed则发送后收敛FAILED。
如果对端ACL早于本端HCI完成包到达，已重组输入保持待处理直到自身槽退休，防止
输出槽满时丢帧或丢动作。

外设客户端不调用Start Encryption，只消费matching Encryption Change；成功时若无
请求密钥直接ENCRYPTED_ACTION，否则进入DISTRIBUTING并按Identity Information→
Identity Address→Signing Information接收Initiator密钥。部分密钥、错序、畸形或
远端Pairing Failed会擦除已收字段并发送失败。非SMP CID、错误事件回调、匹配失败
Encryption Change、调度器/transport故障锁存FAULT；Reentrant step返回EBUSY，卸载
清Responder秘密和密钥但不重置ACL调度器。当前不实现本地Responder密钥分发、
重连、广告/连接生命周期绑定或GATT服务端。

模型让真实Initiator经HCI ACL/L2CAP与Responder Client完成Just Works并核对LTK，
覆盖HCI Rand跨8字节拼接、ACL先到背压、Numeric槽退休后提示、最终DHKey Check与
发起方加密、Encryption Change分发选择、Identity/地址/CSRK接收、部分密钥失败
擦除、非SMP CID、非匹配事件路由、Peer Failed、槽占用、重入与故障。41份错误
实现全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/
普通ELF/镜像/强制五API ELF通过，强制ELF无未解析符号，普通镜像无Responder客户端
入口。普通ELF SHA-256为
`451c5038ba722c7aba453d5fb004865af575cd9635598328dc19f619dea4e9ff`，镜像为
`931e47d6327521bd87b0083c01bc04ecaddc74e9bbf97c300743327d3d144208`，强制五API
ELF为`946765c440da9dce6111afd53e03114cf0e16dfacd33c40fbc386a0e0c004499`。
证据见`/tmp/sinxos-smp-responder-client-arm64-20261221`及归档
`/tmp/sinxos-smp-responder-client-final-archive-20261221`，1060个普通文件与3个
符号链接逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；仍无
广告→连接→配对→服务端组合、本地密钥分发/重连/平台持久化、GATT服务端或真机
配对验收，外设角色与全部20类硬件目标未完成。

### 2026-12-21：LE peripheral 会话组合（模型，无 GATT 服务端/真机）

默认关闭的`HCI_LE_PERIPHERAL_SESSION`串起传统广播、peripheral Connection Complete、
连接跟踪、控制器缓冲区驱动的ACL TX和Responder Client。initialize通过广告器配置
控制器并绑定连接跟踪器；start要求public own address后启用广告。ADVERTISING step
接收一个事件，成功后按控制器ACL MTU/包数建立调度器、登记连接、使用控制器public
地址与对端连接地址初始化Responder Client，随后通过HCI LE Rand生成密钥并进入
PAIRING。非零连接状态清广播后回IDLE并返回CONNECTION_FAILED_ACTION。

PAIRING将SMP发送、Numeric确认、加密完成与失败映射为会话动作。匹配Disconnection
Complete先由连接跟踪器原子消费，再清除Responder秘密；仅当ACL调度器健康且无活动
槽时卸载并回到可复用IDLE，否则保留FAILED。ENCRYPTED只轮询控制器事件和完成包，
因尚无GATT服务端，意外ACL数据进入故障而不被丢弃。显式disconnect仅允许加密连接，
发送HCI Disconnect后由step收敛；stop只在ADVERTISING禁用广播且失败保留原态，
uninitialize只接受干净IDLE。

模型用真实Initiator与完整HCI模拟器走通广告四命令→Connection Complete→10次HCI
Rand→CID6配对/公钥/Confirm/Random/DHKey Check→Encryption Change→加密态，核对
双方LTK，再执行HCI Disconnect→资源清理→重新广告→stop失败保留→正常stop→卸载。
另验证非零连接失败、错误own address与配置、空广播超时、IDLE step、配对失败映射、
停止失败和清理门禁。27份错误实现全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B
配置隔离及真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过。强制ELF无未解析
符号，普通镜像无会话入口。普通ELF SHA-256为
`c3509d7d9722261633141b36f1a2172e0719f365e631a2f3f2889b6844a9e306`，镜像为
`074c457ac52ae9c19145a5d865b2e22be46a8f533303ab07dcc620108d2b50eb`，强制七API
ELF为`3bfbf022d82bb77fc14d3dd3f063694e72975f2185ebd6081ef61791afdabf4f`。
证据见`/tmp/sinxos-le-peripheral-session-arm64-20261221`及归档
`/tmp/sinxos-le-peripheral-session-final-archive-20261221`，1063个普通文件与3个
符号链接逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；仍无
GATT服务端、加密态应用数据、本地Responder密钥分发、重连/平台持久化、worker或
真机广播/连接/配对验收，外设角色与全部20类硬件目标未完成。

### 2026-12-21：ATT 发现扩展、GATT 服务端与加密 CID4 路径（模型，无真机）

`ATT_BASIC`增加Find Information Request解码、Read By Group Type Request/Response
编解码及完整ATT错误码，严格校验范围、UUID宽度、条目长度与整除。

默认关闭的`GATT_SERVER`绑定独占健康LE handle和最多24项递增属性，支持UUID16/
UUID128、Read/Write权限、调用者持有的有界值存储及可变CCCD。处理Exchange MTU、
Find Information、Find By Type Value、Read By Type、Primary Service Read By Group
Type、Read/Read Blob、Write Request/Command及Confirmation；Prepare/Execute明确
返回Request Not Supported。发现条目受ATT_MTU截断，Read截断MTU-1，Blob校验长度/
偏移，Write校验权限、容量和CCCD 0..3；Notification/Indication受MTU限制，未确认
Indication禁止再次指示和卸载。响应槽占用期间到达的完整ATT PDU先暂存，槽退休后
推进，不丢帧；协议/传输错误锁存FAULT。

`HCI_LE_PERIPHERAL_SESSION`在PAIRED后允许挂载GATT_SERVER；ENCRYPTED step每次只
执行一次服务端pump/receive并返回GATT_ACTION，通知API透传至服务端，断开时清除
未确认指示/暂存输入并先关闭服务端再释放空调度器。真实Initiator全链模型在加密
连接上完成CID4 Read并发送Notification。ATT 46份、GATT服务端43份、外设会话28份
反向控制全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64
库/普通ELF/镜像/强制二十一API ELF通过。强制ELF无未解析符号，普通镜像无服务端/
会话入口。普通ELF SHA-256为
`18a91c1e8528d61832dd6f2bb44fdbf6498e8728fd14ea021b86acd91be5e9f8`，镜像为
`6fbda4f3a730614d1e6ba7d045ef27c7994eecae106229e7707e8d78bda0284a`，强制二十一
API ELF为`ac53cf78414558cefeed819f0c9ad8e2b682cc0be0d76803cf9e3fd5e1fc61dd`。
证据见`/tmp/sinxos-gatt-server-arm64-20261221`及归档
`/tmp/sinxos-gatt-server-final-archive-20261221`，1065个普通文件与3个符号链接
逐项校验后清理。首次漏开GATT_SERVER依赖的证据构建保留在
`/tmp/sinxos-gatt-server-config-fail-archive-20261221`及
`/tmp/sinxos-gatt-server-config-fail-arm64-20261221`（1064个普通文件与3个符号链接）。
此次未访问或复位板卡，`hardware_verified=false`；仍无可靠服务端长写、安全分级
权限、本地Responder密钥分发、重连/平台持久化、worker或真机GATT验收，外设与全部
20类硬件目标未完成。

### 2026-12-21：GATT 服务端可靠长写（模型，无真机）

GATT_SERVER新增有界可靠长写队列：Prepare Write只接受同一目标的1..8个顺序分片，
首片offset必须0，后续分片从累计长度继续；每片校验handle、写权限与最大容量并
回显handle/offset/value，间隙offset、不同目标并发、队列满、空分片和越界返回
对应ATT错误。未完成Prepare期间，对同一目标的普通Write Request/Command被拒绝。
Execute flags1仅在完整暂存值通过最终权限、属性和CCCD复核后一次性替换值并更新
长度；flags0取消，不存在活动事务时Execute返回Invalid PDU。成功、取消、错误和
卸载全部擦除暂存值及状态，不产生部分属性写入。

模型覆盖两段Prepare原子提交、取消保留旧值、间隙与不同handle队列错误、空Prepare、
无活动Execute、响应完整回显和缓冲清零。GATT服务端反向控制由43增至51，ATT 46份、
外设会话28份保持不变；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/
镜像/强制二十一API ELF通过，强制ELF无未解析符号，普通镜像无服务端/会话入口。
普通ELF SHA-256为
`c5b62a4d7a17eca0d42381aeac0f3a90c254110bd5fe61c8465d1ad6fa1b6a02`，镜像为
`477ab62ddf9ff864eaae4724ad17ca7c13d5f6693b51e88fbff3fefc828f9acd`，强制二十一
API ELF为`4930498aa07ef819ed152865a5065eddc3a94235ae24660e4b72d43b53d20023`。
证据见`/tmp/sinxos-gatt-server-arm64-20261221`及归档
`/tmp/sinxos-gatt-server-final-archive-20261221`，1065个普通文件与3个符号链接
逐项校验后清理。此次未访问或复位板卡，`hardware_verified=false`；仍无安全分级
权限、本地Responder密钥分发、重连/平台持久化、worker或真机GATT验收，外设与全部
20类硬件目标未完成。

### 2026-12-22：SMP 本地 Identity/Signing 密钥分发（模型，无持久化/真机）

SMP Initiator/Responder 配置新增 `initiator_key_distribution`、
`responder_key_distribution`、`local_irk` 和 `local_csrk`。本端分发只允许
Identity(0x02)/Signing(0x04) 位；声明 Identity 时必须提供 IRK 且本地地址为
public/random，声明 Signing 时必须提供 CSRK。Initiator 在 Pairing Request 声明
可提供密钥，并只接受本地声明集合内的 Pairing Response 交集；Responder 按请求与
本地配置取交集写入 Pairing Response。OOB、Encryption/Link Key 和本地 Encryption
密钥分发仍明确拒绝。

按 LE Secure Connections 顺序，外设 Responder 在 Encryption Change 成功后先发送
本端 Identity Information→Identity Address Information→Signing Information，
再接收 Central 的密钥；Central 先接收并校验 Responder 密钥，协商要求时再按相同
顺序发送本端密钥。每段等待 ACL 完成额度，最后一个分片写完后才进入
`ENCRYPTED_ACTION`；错序、畸形、部分密钥、远端 Pairing Failed、编码或传输故障
清除分发状态，不发布部分成功。`HCI_LE_SECURE_GATT_SESSION` 与
`HCI_LE_PERIPHERAL_SESSION` 透传本端分发配置并拒绝缺密钥/非法地址类型/非法位。

模型新增引擎密钥交集与配置拒绝、Central 三段发送、Responder 两段发送后接收
Central 身份密钥及仅本地分发路径，组合会话新增配置校验。Initiator 58份、
Responder 62份、Central Client 44份、Responder Client 48份、安全 GATT 56份、
外设会话 28份反向控制均编译成功并被断言拒绝；完整蓝牙回归、Pi 4B 配置隔离及
真实 BSP ARM64 库/普通 ELF/镜像/强制三十一 API ELF 通过，强制 ELF 无未解析符号，
普通镜像无新增直连入口。普通 ELF SHA-256 为
`e26cfcdf78021e84229cfc9132741c2a1f9fd9ab74a1ba821e0b0a2dddfdda97`，镜像为
`6b3a3468691a0dbb688592ff65ea944f1a2ed8babf08ba3ee7212c403e2a0278`，强制三十一
API ELF 为`1935f4297fc321d771c768103d6819fec5a9e3a027877d428cc0465fe5903a69`。
证据见
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-local-key-distribution-4df5b8d9-arm64-20261221`
及归档
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-local-key-distribution-4df5b8d9-final-archive-20261221`；
归档含 1075 个普通文件、清单文件和 3 个符号链接，逐项校验后清理构建目录。
此次未访问或复位板卡，`hardware_verified=false`；仍无平台安全持久化/自动加载、
可信密钥封装、密钥生成 UI、Encryption/Link Key 分发、OOB、Responder 重连、
多连接/ACL 并发或真机配对验收，蓝牙及全部 20 类硬件目标未完成。

### 2026-12-22：认证双槽绑定日志（模型，无平台存储/真机）

默认关闭的 `HCI_LE_BOND_JOURNAL` 依赖 `HCI_LE_BOND_STORE` 与 `HCI_SMP_CRYPTO`，
以平台注入的完整槽读写回调和 96 位 RNG 封装四槽绑定镜像。初始化从调用者持有的
16 字节根封装密钥用不同标签分别派生 Encryption/Authentication 密钥，随后不保留
根密钥；全零根密钥、缺失回调、重复初始化及回调重入被拒绝。每个 512 字节槽含
`SXBJ` v1 头、64 位代次、96 位 nonce、284 字节规范绑定镜像、180 字节零填充及
16 字节 CMAC；负载用 AES-128-CTR 加密，CMAC 覆盖标签前全部 496 字节，认证成功
后才解密，并由绑定存储校验内部版本、记录和 CRC。

`load` 忽略较新槽的部分写损坏并回退较旧完整槽，选择最高有效代次后原子替换 RAM
绑定；读 I/O 错误、重复有效代次或两槽均损坏返回错误且不改 RAM。两槽均为空时
返回 `-ENOENT` 并标记空日志以允许首次 `save`。`save` 要求先加载，取新 nonce 后
交替写入非活动槽的下一 64 位代次，只有持久写成功才更新内存代次；失败后可在同槽
重试且不影响旧代。`clear` 先提交认证空镜像并清 RAM，再用下一代覆盖另一槽，只有
两槽均空才返回成功；第二步失败时仍保留较高空代并允许重试。卸载擦除派生密钥、
临时明文和状态。

测试用独立向量锁定派生密钥、nonce、密文和标签，遍历整个槽的 4096 个位翻转，
并构造带有效 CMAC 的零代次、保留位、零 nonce 和非零填充镜像；覆盖错误根密钥、
部分写/回退、RNG 错误/零 nonce、重复加载、代次递增/冲突/溢出、重入与两步清除
故障。36 份错误实现全部编译成功并被测试拒绝；完整蓝牙回归、Pi 4B 配置隔离及
开启该模块的真实 BSP ARM64 库/普通 ELF/镜像/强制五 API ELF 通过，强制 ELF 无
未解析符号，普通镜像无日志入口。普通 ELF SHA-256 为
`3330a98b448b1242ce23c63d732fc9711a70a236b46fe3fbccec195930be52e7`，镜像为
`50d77152ff3a469cc2a56d0a2fbf147dbd29b9a546e46921399d0cb066b88e07`，强制五 API
ELF 为`3130f847338a426263e09ab049c8cf320c79308800fdbe72bec9850362eaead1`。
证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-journal-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-journal-20261222-final-archive`，
含 1076 个普通构建文件、清单文件和 3 个符号链接，逐项校验后清理 `_build`。
尚未实现真实块/VFS 适配、平台根密钥托管与供给、运行时自动加载/保存或真机验证，
`hardware_verified=false`；代次不能抵御整体回滚两个槽的外部攻击，平台清除也不
控制底层闪存/FTL 的旧物理页。蓝牙及全部 20 类硬件目标仍未完成。

### 2026-12-22：绑定日志 VFS 双文件适配（模型，无真实介质/真机）

默认关闭的 `HCI_LE_BOND_VFS` 将日志两槽绑定到调用者指定的既有绝对 VFS 目录，
固定使用 `btbond0.bin` 与 `btbond1.bin`。初始化拒绝相对路径、尾斜线、空段、`.`
或 `..` 段和超过 128 字节路径缓冲的目录；不挂载、不创建目录、不打开文件。读槽
使用 `O_RDONLY|O_NOFOLLOW`，缺失返回 `-ENOENT`，短文件在完整 512 字节缓冲中补零
后返回 0，使日志按认证失败回退；文件超过 512 字节时清空整个输出槽并同样视为
损坏。写槽使用 `O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW` 和 0600，循环写完 512 字节
后调用 `file_fsync`，并传播 open/read/write/fsync/close 的首个错误；除 `save`/
`clear` 的写回调外没有写操作。

模型覆盖路径拒绝、固定文件名/标志、分段读写、短槽/超长槽、零进度、写前/写中/
同步/关闭/读取故障、非持久文件系统同步失败，以及适配器与真实日志、绑定存储组合
后的保存、较新槽回退和双槽清除。23 份错误实现全部编译成功并被测试拒绝；完整
蓝牙回归、Pi 4B 配置隔离及开启适配层的真实 BSP ARM64 库/普通 ELF/镜像/强制
八 API 组合 ELF 通过，强制 ELF 无未解析符号，普通镜像无日志或 VFS 入口。普通
ELF SHA-256 为
`5eedb2f31e72e64fce8d3be330bf98c53398d875edc5b52fa359d360e08d776d`，镜像为
`788b59fbe6e0ad09f38a67d214266e24dbb9f376d074a1b884c481659bff02b0`，强制八 API
ELF 为`163b801c8d774a277e25647b53f2270f9d7823995180e8a13fae128a087f09d9`。
证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-vfs-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-vfs-20261222-final-archive`，
含 1077 个普通构建文件、清单文件和 3 个符号链接，逐项校验后清理 `_build`。
尚未选择板级持久目录、供给/托管根密钥、接入运行时上电加载/保存，未执行真实 FAT
断电、介质故障或板卡验收；`file_fsync` 不支持的文件系统会按设计拒绝提交，
`hardware_verified=false`，蓝牙及全部 20 类硬件目标未完成。

### 2026-12-22：Bluetooth 运行时绑定持久化接入（模型，无真实目录/真机）

`RASPI4B_BT_RUNTIME`在启用 `HCI_LE_BOND_VFS` 时接受可选持久目录、16 字节根封装
密钥和 RNG 回调；目录存在时密钥/RNG 必须存在，目录为空时其余字段必须为空。
initialize 在 VPU 父频观测和蓝牙上电前按 VFS→日志初始化并加载 RAM 绑定，
`-ENOENT` 视为首次空库，其他 I/O、认证或格式错误直接清空 runtime 且不操作硬件。
step 仅在安全会话返回 `HCI_LE_SECURE_GATT_PAIRED` 且已启用持久化时调用日志保存；
只有持久写成功后仍返回 PAIRED，失败会返回底层错误并将 runtime 置为 FAILED。
`REENCRYPTED` 重连不重复写。正常 close 在安全会话卸载及 HCI 关闭成功后卸载日志/
VFS 并清除派生密钥与 RAM，持久记录仍留在调用者目录；abort/recover 最终擦除整个
runtime。未启用持久化、未配置目录或失败恢复路径保持原有行为。

主机模型分别以不启用和启用 `CONFIG_HCI_LE_BOND_VFS` 编译，覆盖配置互斥、VFS/
日志失败、空库与已有库加载、配对提交、重连不写、提交失败隔离、无持久化不写、
close 卸载和恢复；25 份错误实现全部编译成功并被测试拒绝。使用 Ubuntu
bluez-firmware 1.2-7 的显式 BCM4345C0 HCD/许可生成资源后，真实 BSP ARM64 库/
普通 ELF/镜像/强制十五 API 组合 ELF 通过，强制 ELF 无未解析符号，普通镜像无
runtime 或持久化入口。HCD SHA-256 为
`c723c903655086c9f3a1de94a291f495a0f087f1ee6d3ee7bc4c558497aae7bc`，普通 ELF 为
`51a60c37afba6a5df27e82654428a6aa290c565bc596ef7f4fc9b08ca9746e43`，镜像为
`368666d2d84d32c009876d367d02d1267513a839665861ea3fb2abf289877a43`，强制十五
API ELF 为
`d343e02dbd21bdee4876137b7a53956debf5857e49f684cfe80a07770ac2d0f9`。证据、
外部资源与归档位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-arm64`、
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-resource`
和`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-final-archive`，
归档含 1081 个普通构建文件、清单文件和
3 个符号链接，逐项校验后清理 `_build`。
尚未提供实际板级持久目录与根密钥安全供给/托管、平台 RNG 接线、boot/worker/CLI
配置字段，也未进行真实 FAT 断电、介质故障、BCM4345 或板卡验收，
`hardware_verified=false`；蓝牙及全部 20 类硬件目标未完成。

### 2026-12-22：GATT 服务端链路安全授权（模型，无真机）

`GATT_SERVER` 属性新增最低链路安全级 NONE/ENCRYPTED/AUTHENTICATED 和可选 7..16
字节最小加密密钥长度。Read、Read Blob、Write Request/Command、Prepare Write 和
Execute Write 在基础权限之后检查链路状态：未加密返回 Insufficient Encryption，
仅加密但属性要求认证返回 Insufficient Authentication，密钥长度不足返回
Insufficient Encryption Key Size。Write Command 保持无响应语义并报告
COMMAND_REJECTED；Prepare 不缓存越权值，Execute 再次检查安全状态，失败清队列且
不修改属性。发现操作仍返回服务/特征/描述符结构。

新服务默认无安全；`hci_gatt_server_set_security` 校验级别与密钥长度，并在输出槽、
延迟输入、未确认指示或 Prepare 活动时拒绝修改；getter 返回当前快照。
`HCI_LE_PERIPHERAL_SESSION` 在挂载 GATT 时把 Just Works 映射为 ENCRYPTED，把
Numeric/Passkey 映射为 AUTHENTICATED，并复制协商加密密钥长度；未知方法或非法长度
清除已初始化服务端并返回错误。

模型覆盖无安全、15 字节不足、16 字节加密、认证升级、读/Blob/写/命令/Prepare 拒绝、
Execute 状态降级重检、权限优先顺序及全部配对方法投影。GATT 服务端反向控制累计
71 份、外设会话累计 34 份，新增 26 份全部编译成功并被测试拒绝；完整蓝牙回归及
真实 BSP ARM64 库/普通 ELF/镜像/强制七 API 组合 ELF 通过，强制 ELF 无未解析符号，
普通镜像无 GATT 服务端或外设会话入口。普通 ELF SHA-256 为
`429af744a6086b1ca1db19f77bca11cd1e03c5a87818319016a8b686c862a2e5`，镜像为
`5191451495791e1493b97a957fb92f04e2ef885ab1b1e9294fd50571dcd39cff`，强制七 API
ELF 为`ae141150e01042e000849fda016e50ea43e3a051548888571f1ddcffa66e2807`。
证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-security-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-security-20261222-final-archive`，
含 1077 个普通构建文件、清单文件和 3 个符号链接，逐项校验后清理 `_build`。
尚无应用授权回调、多连接策略、签名写、真实 BCM4345 或板卡 GATT 验收，
`hardware_verified=false`；蓝牙及全部 20 类硬件目标未完成。

### 2026-12-22：GATT 应用授权回调与传输后执行（模型，无真机）

GATT 服务端新增可选应用授权回调，`hci_gatt_server_set_authorize` 只在服务静默时
安装或移除。回调获得 opcode、handle、当前链路安全级和加密密钥长度；返回 0 允许，
负值拒绝并返回 ATT `Insufficient Authorization`，正值作为内部故障锁存 FAULT。
Read/Blob/Write/Command/Prepare/Execute 在基础权限、链路安全和协议长度校验后执行
回调；拒绝不改值，Prepare/Execute 拒绝清理事务，Write Command 保持无响应语义。
ACL 输入现在一律先暂存，由 `hci_gatt_server_receive` 在 transport 轮询返回后统一
解析，因此回调不在传输读回调栈内执行。

回调活动时，notify、安全/授权设置、pump/receive、clear indication 与卸载等写入口
返回 `-EBUSY`；getter 和只读订阅查询仍可读取。模型覆盖允许、拒绝、正返回故障、
读/Blob/写/命令/Prepare/Execute 全路径、忙时安装、清除/参数传递、重入拒绝及
transport 读取期间不调用回调。GATT 服务端累计反向控制由 71 增至 86，新增 15 份
全部编译成功并被测试拒绝；完整蓝牙回归及真实 BSP ARM64 库/普通 ELF/镜像/强制
八 API 组合 ELF 通过，强制 ELF 无未解析符号，普通镜像无服务端入口。普通 ELF
SHA-256 为`83710e038014da9aca6dec923744b3be15a82facba2515d9f82e5fead381ae1d`，
镜像为`190c851ac0642f4a4bb10f067099699aa040d2d837bd0c9ccecfb8a4da70b397`，强制八 API
ELF 为`a7bc1ca303242ea8263c176f69cae4e5d060c135a7afb1c8bbbdb5c5ad1989a9`。
证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-authorization-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-authorization-20261222-final-archive`，
含 1077 个普通构建文件、清单文件和 3 个符号链接，逐项校验后清理 `_build`。
尚无内置用户同意 UI、多连接授权隔离、签名写、真实 BCM4345 或板卡 GATT 安全验收，
`hardware_verified=false`；蓝牙及全部 20 类硬件目标未完成。

### 2026-12-22：BCM2711 持续热监控状态机（模型，无板级冷却/真机）

默认关闭的 `BCM2711_THERMAL_MONITOR` 在调用者驱动的单调时间上执行单次到期采样，
不创建线程、不自动调用也不访问其他硬件。初始化复制已验证 AVS 传感器和警告/严重
进入阈值、清除阈值、采样周期与 1..16 次连续故障上限；阈值要求
`warning_clear < warning < critical` 且 `critical_clear < critical`。警告与严重级
均有独立迟滞出口，严重级解除后可落至警告或正常；只有成功采样才发布温度/级别。
读取失败保留原输出、记录 errno 并清除 `sample_valid`，瞬时成功会清零不健康计数；
连续失败达到上限锁存 FAULT，后续 poll 不再访问传感器。

`recover` 只接受 FAULT，清除旧温度、故障计数和错误并安排一次立即健康采样；下一
成功采样从 STARTING 重新按阈值判定。周期调度支持 uint64 单调计数器回绕，长时间
未轮询后只采样一次并从当前时刻重排，不追赶突发采样。模型覆盖全部配置/参数拒绝、
初始化零访问、到期节流、迟滞进出口、跨级跳转、瞬时/连续故障、FAULT 短接、显式
恢复、状态快照、失败不发布和时钟回绕。31 份错误实现全部编译成功并被测试拒绝；
完整 thermal 回归、Pi 4B 配置隔离及真实 BSP ARM64 库/普通 ELF/镜像/强制五 API
ELF 通过，强制 ELF 无未解析符号，普通镜像无监控入口。普通 ELF SHA-256 为
`94b390c52e629b0e86d5a53ae231552cf85f84c591b5de70d5dd022192e41c95`，镜像为
`85b47088605c0fa259ec262acb21b8f70512928bece4a568ad78f74ff27eab23`，强制五 API
ELF 为`77bdc9b4e2de48dc8313e8f2a3ec07c63f37c895a73247f8b976798b72124d27`。
证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-monitor-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-monitor-20261222-final-archive`，
含 1080 个普通构建文件、清单文件和 3 个符号链接，逐项校验后清理 `_build`。
尚无板级持续 worker、告警/日志通道、CPU 降频或外部冷却执行器，也未进行长期真机
温度与恢复验收，`hardware_verified=false`；全部 20 类硬件目标仍未完成。

### 2026-12-22：Pi 4B 热监控 work queue worker（模型，无冷却/真机）

默认关闭的 `RASPI4B_THERMAL_WORKER` 组合已验证 AVS 传感器、监控状态机与独立
`thermal` work queue。板级 `raspi4b_thermal_get_sensor` 只复制已经通过 DTB 与注册
校验的传感器描述，worker 不重新解析设备树或读取硬件。initialize 将 tick 周期换算
为微秒并创建队列，不采样；start 调度延迟 0 的首次工作，每轮只 poll 一次并按配置
tick 重排。报告回调在 poll 返回后的 worker 上下文获得状态快照和动作，WAIT 不报告；
回调可查询状态或请求停止，当前轮收尾后进入 CLOSED 且不再重排。

外部 stop 同步取消待执行 work，重复/重入 stop 幂等；取消失败保留 FAILED 和错误，
待误执行的工作在下次调度时安全收敛为 CLOSED。调度失败、监控 FAULT 与队列 free
失败均保留可观察状态，不报告已停止；监控 FAULT 只允许显式 recover 后从 CLOSED
重新启动。模型覆盖初始化/中断/队列创建与重排失败、周期采样、回调状态查询、WAIT
不通知、回调内停止、同步取消、cancel 失败、监控恢复及 free 失败；26 份反向控制
全部编译成功并被测试拒绝。完整 thermal 回归、Pi 4B 配置隔离及真实 BSP ARM64
库/普通 ELF/镜像/强制六 API ELF 通过，强制 ELF 无未解析符号，普通镜像无 worker/
监控入口。普通 ELF SHA-256 为
`568a0476f0e7f6c1f7db0150d9c0b5168f29c54a723ae86778b9e80ce413c8d9`，镜像为
`b3e4473d00b23fbe30101b639dfc404eae3a536d4e3084b0dc33acba1c53e4a3`，强制六 API
ELF 为`d3e1c241fa2fa01c2d5a203d7a99e3063ecdc6ec4d1f723f1e5d60f6a719a976`。
证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-worker-20261222c-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-worker-20261222c-final-archive`，
含 1082 个普通构建文件、清单文件和 3 个符号链接，逐项校验后清理 `_build`。
尚无 boot 自动启动、告警传输、CPU 降频或外部冷却执行器，也未在真实 Pi 4B 连续
运行并验收温升/恢复，`hardware_verified=false`；全部 20 类硬件目标仍未完成。

### 2026-12-22：I²C 通用字符设备上层（模型与 ARM64 链接，无板级调用/真机）

默认关闭的 `CONFIG_I2C_DRIVER` 新增 `drivers/i2c/i2c_dev.c` 与公开
`i2c_register`/`i2c_unregister`，把已有 `i2c_master_s` 发布为 0666 的
`/dev/i2c0`..`/dev/i2c99`。注册拒绝空对象、缺 transfer 回调和非法总线；
同一 master 返回 `-EBUSY`，路径冲突返回 `-EEXIST`，分配、mutex 初始化或
VFS 注册失败均回收临时对象与路径占位。

字符 `I2CIOC_TRANSFER` 接受 1..16 条消息，逐条拒绝负长度、超过 65535、
非零长度空 buffer 和未知 flags，预检全部通过后才持每节点 mutex 调用下层；
下层正返回归一为 0，负数原样传播。`CONFIG_I2C_RESET` 打开时，参数为 0
的 `I2CIOC_RESET` 走同一 mutex，无回调返回 `-ENOTSUP`、正返回归一为
`-EIO`；关闭该配置时命令为 `-ENOTTY`。BSC master 的 reset 仍不冒充物理
bus-clear。

全局 spinlock 只保护节点列表、引用、打开计数及发布/注销状态，不在临界区
调用分配器、VFS 或下层。open 持有文件引用，ioctl 再取临时引用，close
清理 `f_priv`；有打开句柄、发布中或注销中时 `i2c_unregister` 返回
`-EBUSY`，无句柄时先标记 retiring、排空节点 mutex 再注销 VFS，并通过
unlink 回调清空 inode 私有指针。VFS 返回不确定移除错误时，对象和路径进入
quarantine，拒绝打开/传输且不再安全复用同名节点；lock/unlock 故障使节点
进入 fault，后续操作返回 `-EUCLEAN`，close 只释放句柄，不确定的 OS
mutex 仍需外部恢复。

`test_i2c_dev.c` 在 `I2C_RESET` 开/关两种 ABI 下直接链接真实上层，覆盖
路径 0/9/99、重复 master/路径、失败的 init/分配/VFS 注册、打开引用与忙
注销、全部描述符拒绝条件、正返回归一、reset 开关、两线程真实串行化、
lock/unlock 故障、迟到 open 及 VFS 失败 quarantine。八份错误实现均编译
成功并被测试拒绝；完整 `tests/i2c/run_tests.sh` 和 Pi 4B 构建配置隔离
回归通过。

两份真实 BSP ARM64 配置各使 `i2c_dev.c` 只编译一次，普通 ELF 不含
`i2c_register`、`i2c_unregister` 或 BSC master 初始化入口；强制保留
`i2c_register`、`i2c_unregister`、`bcm2711_bsc_master_initialize` 和
`bcm2711_bsc_master_uninitialize` 的独立 ELF 链接成功，`nm -u` 为空。

| 配置 | 普通 ELF SHA-256 | 镜像 SHA-256 | 强制四 API ELF SHA-256 |
| --- | --- | --- | --- |
| `I2C_RESET` 关闭 | `cf06e03b72db2d7461875f8564bd36490ba6058ce79cdb7a55b844973efb7aba` | `087e77535bb9b4978345d91fbcaf32d08ca312fc946f83c06a81330e454426f6` | `29c983b7c3595d76a6b72adebc22932c1af083378c80319521debac0ed23bfba` |
| `I2C_RESET` 开启 | `99b180c894921776a6009234a5a32311aba8ca2eddc2d4741b3b50ac5aef7c11` | `0a8fe94ca0f5769e40762cb576dfe074e6741851495204b83b90e789a22212aa` | `34590df0efe9a14d697e9ec541bfb170b17d686c60a66b193040e585b21a2009` |

证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-upper-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-upper-20261222-final-archive`，
含两个构建目录、反向控制、2,188 个普通文件、6 个符号链接和逐文件清单，
校验后清理 `_build`。尚无 BSP 启动调用、实际可写 pinctrl/持续时钟
provider、运行时 DTB 接纳、共享 IRQ/DMA 或指定外设的线电平、Sr/STOP
波形、clock-stretch、收发与恢复验收；普通配置不会出现 `/dev/i2cN`，
`hardware_verified=false`，I²C 及全部 20 类硬件目标仍未完成。

### 2026-12-22：I²C 板级设备组合层（模型与 ARM64 链接，无真实 provider/真机）

实际 Pi 4B 硬件配置现在可编译默认关闭的 `CONFIG_RASPI4B_I2C_DEVICE`，对应
`bsp/arm64/raspi4b/src/raspi4b_i2c_device.c/.h`。该层拥有完整
`raspi4b_i2c_bus_s`，initialize 先执行真实 DTB resources、platform lease、
原地 pin 快照、BSC master 与 pinctrl 生命周期，只有整个总线 ready 后才调用
`i2c_register` 发布 `/dev/i2cN`。字符注册失败立即执行完整 bus close；若清理
本身失败，对象保留 `ready=true` 供 owner 显式 recover_close，原注册错误仅
在清理确已成功时返回。

close 严格先 `i2c_unregister`。打开句柄使注销返回 `-EBUSY` 时，字符节点、
bus、pins 与 platform lease 都保持不变；`-ENOENT` 表明前一次上层故障已使
注册消失，组合层继续关闭 bus。上层成功移除后若 BSC/pin/platform 关闭失败，
组合对象保留 `registered=false`、`ready=true`，recover_close 不重发上层注册，
只恢复并关闭原总线资源。整个组合层没有 boot 调用、地址扫描或实际 platform
provider，不把资源模型当作真机接纳。

`test_bsp_device.c` 用可控 bus 模型与真实 `i2c_dev.c`、
`raspi4b_i2c_device.c` 验证非法参数、正常先初始化后注册、重复初始化、
真实字符 transfer、忙打开关闭、初始化失败、字符注册回滚、回滚二次清理
失败、bus close 失败后的 recover_close，以及上层 unlock 故障返回后下次
`-ENOENT` 收敛并完成关闭。五份错误实现均编译成功并被测试拒绝；完整
`tests/i2c/run_tests.sh` 与 Pi 4B 配置依赖隔离同时覆盖该层。

实际 BSP ARM64 配置使组合层、bus、resources、BSC master、pinctrl 与字符
上层各编译一次。普通 ELF/镜像不含 `raspi4b_i2c_device_initialize`、
`raspi4b_i2c_bus_initialize`、`i2c_register` 或 `bcm2711_bsc_master_initialize`。
强制保留三个 device API 的 ELF 同时带入真实 bus/resources/BSC/upper，
`nm -u` 为空；普通 ELF SHA-256 为
`95dbbf79da9f011dcd353713433fdda7ae00b0567c5914c167b043c30faacf64`，镜像为
`21616dc5f3274b68353bf3f49cf381ebf163be986d1eac448a3f5dde607f81b0`，强制三 API
ELF 为`62b7903f2bbacb672d70da831e55df586197e782ef1f94cecdd72940a05f2bae`。

证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-device-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-device-20261222-final-archive`，
含 1,098 个普通文件、3 个符号链接和逐文件清单，校验后清理 `_build`。
仍需实际 platform 提供连续 VPU 父时钟与控制器/接线所有权、可写 BSP pin
policy、运行时 DTB 节点接纳、共享 IRQ/DMA，以及指定外设的线电平、Sr/STOP
波形、clock-stretch、收发和失败恢复真机验收；`hardware_verified=false`，
I²C 及全部 20 类硬件目标仍未完成。

### 2026-12-22：Pi 4B ACT/PWR 状态灯显式控制（模型与 ARM64 链接，无真机写入）

默认关闭的 `CONFIG_RASPI4B_LED_CONTROL` 在真实 DTB 发现基础上新增任务上下文
控制会话。它只认可 Pi 4B 的 ACT（BCM GPIO42、高有效）和 PWR（firmware
expgpio 2、低有效）两项，不修改 GPIO mux、方向或固件极性；启动发现仍只读。
ACT 必须是公共 GPIO 控制器中未被占用且当前为 OUTPUT 的 GPIO42，PWR 必须先
通过 firmware GET_GPIO_CONFIG 确认为输出。任一条件不满足，open 返回错误且
不改写任何 LED。

会话打开时保存两灯原始逻辑状态；set 经 `gpio_led_set` 写原始电平并通过
`gpio_led_get` 回读核对，低有效 PWR 的 raw 1 判为逻辑熄灭。活动会话拒绝
第二会话及 firmware 重新发现，避免发现对象在控制期间被重建。close 总是尝试
恢复两灯，即使 ACT 恢复失败也继续尝试 PWR；只有两灯均恢复并回读成功才释放
会话。恢复失败保留原快照和所有权，owner 可在修复原因后重试 close，不自动重放
其他操作。

模型覆盖初始化前拒绝、ACT 输入/PWR 输入门禁、逻辑状态快照、低有效 PWR 写入、
回读不符、活动时重新发现、重复/复制会话、单灯恢复失败仍尝试另一灯以及重试
恢复；6 份错误实现均编译成功并被测试拒绝。完整 firmware/GPIO 回归、Pi 4B
配置依赖隔离及真实 BSP ARM64 库/普通 ELF/镜像/强制四 API ELF 通过。普通镜像
不含 `raspi4b_led_get`、`raspi4b_leds_open/set/close` 入口或调用；强制 ELF
显式保留四个 API 且 `nm -u` 为空。普通 ELF SHA-256 为
`8f8d18e6326ca7da344980206d04ecc43b7801e8f3e08432ed8e495f0ae7235f`，镜像为
`8f1fc053bf59d18807c42a3499ac41eb5acc66c3723affebef7cee600c92edd9`，强制四 API
ELF 为`e43edb0387a7a291b0d63ec6ab183f7995bbf0cffd0dbedb3cfe9958dd97493b`。

证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-control-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-control-20261222-final-archive`，
含 1,101 个普通文件、3 个符号链接和逐文件清单，校验后清理 `_build`。
尚无真机点亮/熄灭、闪烁触发器、亮度、boot 调用、EEPROM/OTP、USB-C/PoE
验收；LED 及全部 20 类硬件目标仍未完成，`hardware_verified=false`。

### 2026-12-22：Pi 4B `leds` 显式命令（模型与 ARM64 镜像，无真机执行）

默认关闭的 `CONFIG_RASPI4B_LED_CLI` 依赖 LED 控制会话并注册 `leds` shell
命令：`leds status` 只读显示 ACT/PWR 逻辑状态和会话标记；`leds open`
显式快照两灯；`leds act on|off`、`leds pwr on|off` 只在会话打开后写入并
回读；`leds restore` 关闭并恢复原状态，下层恢复失败保留会话供重试。未知
命令、大小写错误、参数缺失、无效 on/off、无会话写入及下层错误均原样或
以 `-EINVAL` 返回，不会打印成功。启动阶段只把命令描述符加入 shell 表，
不调用 LED API。

`test_led_shell.c` 用模型验证命令元数据、空参数、只读 status、open/重复
open、act/pwr 解析和选择、会话标记、写入错误、restore 失败保留会话及
重试、未打开和下层发现失败；6 份命令错误实现均编译成功并被测试拒绝。
完整 firmware 回归、Pi 4B 配置依赖拒绝及真实 BSP ARM64 镜像构建通过；
符号确认 `g_raspi4b_led_command`、`raspi4b_leds_open/set/close` 已链接，
`sinxos_shell_main` 反汇编无直接 LED API 调用。普通 ELF SHA-256 为
`f4aff07461f4d83791d4b2be8b38aff00d476b7979e8f6dfc6df913e45521486`，镜像为
`a9057a0d4f02bcea054ee81c35ad6845f88ddaf2bb69c5ace1c80b791a189148`。

证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-cli-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-cli-20261222-final-archive`，
含 1,098 个普通文件、3 个符号链接和逐文件清单，校验后清理 `_build`。
尚未在真实 Pi 4B 上人工执行 `leds` 并观察到物理灯变化，也未验证闪烁/
亮度、EEPROM/OTP、USB-C/PoE；`hardware_verified=false`，全部 20 类硬件
目标仍未完成。

### 2026-12-22：Pi 4B 固件 OTP 只读接入（模型与 ARM64 链接，无真机读取/写路径）

实际 Pi 4B 运行时 DTB 的 `/soc/nvmem` 暴露 `nvmem_otp`（block 0，166 字）、
`nvmem_cust`（block 1，8 字）与 `nvmem_priv`（block 3，8 字）三个
`raspberrypi,rpi-otp` 节点。新增默认关闭的 `RPI_OTP` 公共只读驱动，
协议参考 Raspberry Pi Linux `rpi-6.6.y` `drivers/nvmem/raspberrypi-otp.c`
（提交 `bba53a117a4a5c29da892962332ff1605990e17a`，SHA-256
`984cca94c0e3be0aff3ebb3395e17a2f41791b47cc279c58f458b837f08f3922`）；
本树为独立 Apache-2.0 实现，没有复制 GPL/BSD 下游代码，也没有实现
`SET_USER_OTP`/任何 OTP 写入口。

`rpi_otp_read` 只接受 4 字节对齐 offset/length 和每块 1..192 字范围，
使用 `GET_USER_OTP` `0x00030024`。现有 128 字节 mailbox property 最多有
26 个值字，其中前三字是 `block/index/words`，因此每次 post 最多读取
23 个 OTP 字；跨块请求按 23 字分次读取。驱动先把全部块暂存到独立缓冲，
每块必须返回足够值字且 mailbox 调用成功，完成全部块后才复制给调用者；
短响应、超时、错误或分配失败均不修改输出缓冲。

默认关闭的 `RASPI4B_OTP_RESOURCES` 只读校验活动 `/soc/nvmem`、三个固定
子节点、`simple-bus` 单元格、活动 firmware phandle、唯一 block 与 192 字
上限，并拒绝未知活动 OTP 节点；即使 DTB 声明 `rw` 也只记录为元数据，
不授予写权限。默认关闭的 `RASPI4B_OTP` 在初始化时把当前运行时 DTB
资源绑定到已拥有的 mailbox，只安装三个只读描述符，不访问 mailbox、
不发 OTP 请求、不创建 boot 调用或设备节点。

主机模型覆盖参数/对齐/块边界、23 字分块、GET_USER_OTP 请求内容、单/多块、
短响应、第二块超时、分配失败、所有失败不发布、DTB 固定三块、错误
firmware phandle、重复 block、越界字数、未知活动 OTP、`rw` 不授权以及
board runtime 三 region 选择。7 份错误实现均编译成功并被测试拒绝；
完整 `tests/nvmem/run_tests.sh` 与配置依赖隔离通过。真实 BSP ARM64 配置
编译 `rpi_otp.c`、资源解析和 BSP 组合层一次；普通 ELF 不含 OTP API 或
调用，强制保留 `rpi_otp_read`、`raspi4b_otp_initialize/uninitialize/read`
四 API 的 ELF 链接成功、`nm -u` 为空。普通 ELF SHA-256 为
`d7151037f9f8a82796ebe7c16efbdc26b065c8e73fc2ba52edbca8e530441b55`，镜像为
`36270655b5788ad4073edd8e85594bdbbdb9721b36931b7e70e120544570961f`，强制四 API
ELF 为`4a731e55ff39c0534bb089b58f43ab8ff39abfc1650b39c30ef221cfd939228e`。

证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-20261222-final-archive`，
含 1,105 个普通文件、3 个符号链接和逐文件清单，校验后清理 `_build`。
尚未在真实 Pi 4B 发起 mailbox OTP 读取，未核对实际串号/客户区/私有区
内容，未实现 `/dev/otp*`、EEPROM/bootloader 更新、写保护策略或恢复
流程；`hardware_verified=false`，全部 20 类硬件目标仍未完成。

### 2026-12-22：Pi 4B `otp` 只读探针命令（模型与 ARM64 镜像，无真机执行）

默认关闭的 `CONFIG_RASPI4B_OTP_CLI` 依赖板级只读 OTP 组合层并注册 `otp`
命令：`otp open` 只解析当前运行时 DTB 与 mailbox 描述，不读取 OTP；
`otp status` 输出三个 region 的 block/字长元数据，不访问 mailbox；
`otp probe otp|cust|priv` 读取所选完整块，退出前清零暂存缓冲，然后只输出
字节数与非零字节计数，绝不把 OTP 内容打印到串口；`otp close` 清理描述。
命令没有写操作，启动阶段只注册描述符，不调用 OTP API。

`test_otp_shell.c` 用模型验证命令元数据、空参数、未打开/重复 open、只读
status、三 region 完整长度 probe、非零计数、错误传播、分配失败、缓冲
擦除、无关 region 拒绝及 close；6 份命令错误实现均编译成功并被测试
拒绝。完整 nvmem 回归、Pi 4B 配置依赖隔离及真实 BSP ARM64 镜像构建
通过；镜像符号包含 `g_raspi4b_otp_command` 与只读 OTP API，
`sinxos_shell_main` 反汇编无直接 OTP API 调用。普通 ELF SHA-256 为
`ab770966f59f5b97c9bef2994335f863e5b93e7b78fa20c68e96cc25b395e83e`，镜像为
`64788f16d6ed8516fd0169768823d576f8535ade87d38682a73bcc233f7add8d`。

证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-cli-20261222-arm64`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-cli-20261222-final-archive`，
含 1,100 个普通文件、3 个符号链接和逐文件清单，校验后清理 `_build`。
尚未在真实 Pi 4B 执行 `otp probe`，也未验证实际 OTP 区域内容、写保护、
EEPROM/bootloader 更新或恢复；`hardware_verified=false`，全部 20 类硬件
目标仍未完成。

### 2026-12-22：BCM2711 GPIO 边沿中断核心（模型与 ARM64 链接，无 GIC 路由/真机事件）

默认关闭的 `CONFIG_BCM2711_GPIO_IRQ` 为 bank0/1 提供公共 GPIO 边沿中断
核心。初始化只读取并保存每 bank 的 GPREN、GPFEN、GPHEN、GPLEN、GPAREN
和 GPAFEN，共六组触发寄存器；它不写寄存器，也不注册 GIC IRQ。只有公共
GPIO 对象中已声明 `claimed|reserved` 的引脚可以挂接同步或异步上升沿、
下降沿、双边沿回调，水平触发不在此核心范围内。

attach 只修改目标引脚对应触发位并保留其他位，写入后读回核对；若写入、
读回或清除 GPEDS 失败，核心尝试恢复全部原始触发快照，恢复不一致则锁存
FAULT 并返回 `-EUCLEAN`。detach 恢复目标引脚的原始触发状态并只清除该
引脚的 GPEDS，不把未挂接或未拥有引脚的配置清零。dispatch 只处理当前已
挂接引脚的状态位，不清除其余 GPEDS，读取当前 bank 电平后在释放公共锁
之后逐个通知回调；寄存器故障同样锁存 FAULT。uninitialize 要求没有活动
挂接，再恢复完整原始快照；recover 只接纳 FAULT，恢复原快照并关闭对象，
不重放事件或业务。

`test_irq.c` 直接链接真实核心与公共 GPIO 所有权模型，验证 bank0/1 配置、
未拥有引脚拒绝、原触发位保留、精确 detach、GPEDS 精确清除、释放锁后
回调、全部写/读回/恢复失败以及 FAULT 和显式 recover。6 份错误实现均
编译成功并被测试拒绝；完整 GPIO 回归、Pi 4B 配置依赖隔离及真实 BSP
ARM64 库/普通 ELF/镜像/强制六 API ELF 通过。普通 ELF 不含这些入口，
强制 ELF 的 `nm -u` 为空。普通 ELF SHA-256 为
`0209d098667ea0322473c348c821628ef1ccc893fe11a5f8722cd03832387530`，镜像为
`2e44173b76d9e4ec0baa06cb0a853d3cd1e24b50b34b3240a94f1f5a3fbaafd7`，
强制六 API ELF 为
`c6fe8719856be6a499d7686682b36ab2ce09fe939d8f01c22dcb962670c6f9ea`。

证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-20261222-arm64`，
反向控制在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-20261222-reverse`，
归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-20261222-final-archive`，
含 1,100 个普通文件、3 个符号链接和逐文件清单，校验后清理 `_build`。
仍需将经过运行时 DTB 校验的 GPIO provider 映射到 SPI 113/114（GIC IRQ
145/146），实现板级 IRQ 所有权、屏蔽与生命周期、水平触发以及真机边沿
验收；`hardware_verified=false`，GPIO 及全部 20 类硬件目标仍未完成。

### 2026-12-22：GPIO 边沿中断板级 GIC 路由（模型与 ARM64 链接，无真机事件）

为安全接入共享 GPIO bank，内核 IRQ 层新增
`irq_attach_exclusive`/`irq_detach_exclusive`，同时覆盖 legacy 与 SinxOS
两张分发表。exclusive attach 只接纳无已有处理器的向量，安装后保持
屏蔽；错误数值或空处理器返回 `-EINVAL`，已有其他处理器返回 `-EBUSY`。
exclusive detach 仅在 handler 和 argument 都与安装值一致时屏蔽并移除，
否则保持原处理器不变并返回 `-ENOENT`。这样板级路由不会静默覆盖其他
驱动，也不会在共享冲突时改写已有所有权。两种分发表的主机回归均已通过。

默认关闭的 `CONFIG_RASPI4B_GPIO_IRQ_RESOURCES` 只校验 Pi 4B 运行时 DTB：
唯一活动 `/soc/gpio@7e200000` provider 必须满足完整的 BCM2711 GPIO 窗口
策略、空的 `interrupt-controller` 属性、`#interrupt-cells = <2>`，且
`interrupts` 恰好是 level-high 的 SPI 113/114，经公共 GIC 绑定辅助器
规范化为 GIC IRQ145/146。错误顺序、flags、额外中断、禁用 GIC、节点
禁用、错误属性及窗口冲突都会拒绝；输出只在全部成功后发布，DTB 不变。
`test_irq_resources.c` 覆盖 21 个成功/拒绝场景，不访问 MMIO 或注册 IRQ。

GPIO 核心新增只读 `bcm2711_gpio_irq_unhandled`，在公共 GPIO 锁内读取
GPEDS 与六组实时触发寄存器，报告是否存在当前未挂接引脚的状态或触发位，
不修改硬件。板级层在启用共享 bank 前调用它；若其他 GPIO 源会持续拉高
GIC level-high 输入，新挂接被回滚并返回 `-EBUSY`，避免保留原状态导致
中断风暴。detach 在仍有同 bank 回调时同样检查原触发恢复结果，无法安全
保持启用时先保持 bank 屏蔽并拒绝该 detach。

默认关闭的 `CONFIG_RASPI4B_GPIO_IRQ` 提供显式、不可启动自动调用的单核
板级生命周期。initialize 绑定已存在的 GPIO 映射与 IO，快照核心触发寄存器，
通过 exclusive 接口安装 GIC 145/146 的 bank ISR，但两条线保持屏蔽；没有
attach 前不会产生启用计数。attach 在屏蔽状态下修改并核对触发配置，查询
未处理状态后仅安全启用对应 bank。dispatch 返回故障时，ISR 立即再次屏蔽
该 bank并保留 FAULT 供 owner 处理。close 要求已无挂接回调且无故障，顺序
严格为屏蔽两条 GIC 线、卸载两个精确处理器、恢复全部原触发寄存器并释放
对象；任一步 detach 或恢复失败都保留带 fault 的对象，由 recover_close
继续完成而不重放回调。板级层不改变公共 GPIO 的 `claimed|reserved`，调用
者仍须先声明引脚所有权，也没有构建客户端设备节点或调用 boot 入口。

`test_irq_board.c` 直接组合真实资源、GPIO 核心与可控独占 IRQ/MMIO 桩，
覆盖初始化零启用、引脚所有权、bank0/1 回调与 GIC 屏蔽、未处理 GPEDS/
触发位回滚、共享 IRQ 冲突、部分初始化回滚、ISR 故障屏蔽、关闭顺序、
detach 失败保留、恢复关闭以及真实 volatile MMIO 回调边界。新增 12 份
错误实现均编译成功并被对应测试拒绝，包括接受错误中断/额外中断、忽略
未处理状态、初始化即启用、跳过共享 bank 门禁、故障不屏蔽、关闭先卸
后屏蔽、detach 失败仍清对象、跳过 detach 安全门禁，以及 legacy/SinxOS
exclusive attach 覆盖已有处理器。完整 GPIO/IRQ 回归、Pi 4B 配置隔离及
真实 BSP ARM64 库/普通 ELF/镜像/强制板级六 API ELF 通过；普通镜像不含
板级 GPIO 中断入口或调用，`sinxos_shell_main` 也没有直接调用，强制 ELF
同时带入资源解析、核心和两套独占接口且 `nm -u` 为空。

普通 ELF SHA-256 为
`4ad33601cee42a9207d7734b390809b2958a5fe197c33ada18ab65f7ce80cfcc`，镜像为
`5e1ddd8b57f6102eccddb9ceb2a1201dde54552cc94173701dbb2a0b4f208c79`，
强制板级六 API ELF 为
`0ecce381381eaa9bb7dd76b0562e3bc574dea3099ac7a4b563d2d8c65cded8df`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-20261222-reverse`。
仍无 boot 调用、客户端级边沿消费、水平 GPIO 触发、具体外设接线和真机
边沿/电平测量验收；`hardware_verified=false`，GPIO 及全部 20 类硬件目标
仍未完成。

### 2026-12-22：RNG200 受控会话与健康筛选（模型与 ARM64 链接，无真机/熵池）

原始 `/dev/hwrng0` 路径继续保持既有语义：每次字读取检查 RNG200 硬件健康
位、最多 10 ms 有界轮询，并在首次读取时为全零 CONTROL 写入使能位。它
不保存原状态，也不进行软件连续健康测试。新增的
`bcm_rng200_session_initialize/read/close/recover_close` 用于需要明确生命
周期的调用者，并与原始读取共用同一把 RNG200 mutex；活动会话存在时，原始
读取返回 `-EBUSY`，防止两条路径交叉改变控制寄存器。

session initialize 只读取 STATUS/CONTROL 并快照原值，不写 MMIO；硬件
健康失败返回 `-EIO`，已有非零掩码但未使能的控制态返回 `-EBUSY`，第二个
活动会话返回 `-EBUSY`。read 在锁内核对控制值未被外部改写；原全零掩码
只会在首次读取时置使能位并立即读回，后续保持同一控制配置。成功读取后
连续拒绝全零、全一以及连续四个相同字；硬件失败、超时、控制漂移、写读回
不符、软件健康失败或 mutex unlock 失败都会锁存 FAULT 且不发布输出值。
该筛选仅降低明显故障输出风险，不构成熵质量评估或密码学认证。

健康 close 要求无 FAULT；close 与 recover_close 都只恢复原始 CONTROL 的
低位掩码并保留未知高位，写后读回核对，若外部已把控制改成既非本会话期望
又非原值则拒绝覆盖并保留异常。复核对齐后清除会话；故障恢复不重放任何
读取或输出。新增 `RASPI4B_RNG200_SESSION` 默认关闭，板级封装从运行时 DTB
严格校验 Pi 4B 根板型、唯一 `brcm,bcm2711-rng200`、`/soc` 父子关系、
精确 `0xfe104000/0x28` 和唯一 reg，再启动核心会话；不创建设备节点，也不
接入 boot 或 shell。

`test_session.c` 覆盖初始化零写入、双会话/原始读取互斥、首次使能和后续
无额外写、未知高位保留、全零/全一/重复字、硬件健康与超时、控制漂移、
使能和恢复读回失败、锁/解锁故障及显式恢复。扩展的 `test_board.c` 使用
Pi 4B RNG200 夹具验证根板型、禁用父节点、错地址/长度及重复状态变化。
新增 10 份反向控制均编译成功并被测试拒绝，覆盖未恢复控制、忽略重复上限、
接受零字、解锁失败仍发布、允许第二会话、活动会话期间允许原始读取、恢复
覆盖高位、关闭覆盖外部控制、忽略板型及跳过恢复读回。完整 RNG200 回归、
Pi 4B 配置隔离及真实 BSP ARM64 库/普通 ELF/镜像/强制板级一会话四核心
API ELF 通过；普通镜像不含会话入口，强制 ELF 的 `nm -u` 为空。

普通 ELF SHA-256 为
`553d6b427c2ff3d4d555aa36a524b34c007b0b01fcd15f52c9f38ada6c3e9e4f`，镜像为
`5dc9214a01aee318c992cb9a0764ceaad40e7746228651775ca5f0fbc8a8840a`，
强制 API ELF 为
`534b458bf0e1d43e06a6b402507acafef5e4a7e23f95d377bc16670764eb51d3`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-session-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-session-20261222-reverse`。
仍需将健康筛选输出接入明确设计、评估和测试的熵池/CSPRNG 与随机设备接口，
并在真机验证控制状态恢复、持续健康和并发失败路径；`hardware_verified=false`，
RNG 及全部 20 类硬件目标仍未完成。

### 2026-12-22：RNG200 播种 ChaCha20 随机设备（官方向量、ARM64 与显式 boot，无真机）

新增默认关闭的公共 `CONFIG_CHACHA20_RNG`，在 `drivers/random/chacha20_rng.c`
中按 RFC 8439 洁净实现 ChaCha20 block、按 draft-irtf-cfrg-xchacha 实现
HChaCha20，以及 32 字节输出组的快速密钥擦除生成器。初始化要求调用者提供
64 字节非全零种子，用两次 HChaCha20 派生初始 256 位密钥；每次生成 64
字节 ChaCha20 块后，前 32 字节替换状态密钥，后 32 字节才向调用者发布，
栈上块、初始状态和临时密钥立即擦除。非 32 字节倍数请求丢弃本轮剩余字节，
不保留旧密钥或输出缓冲。核心不读取硬件、不用时钟补熵、不声明 fork 语义；
密钥状态由调用者独占和串行化。

`test_chacha20_rng.c` 对照 RFC 8439 的 ChaCha20 block 官方向量和 HChaCha20
官方子密钥向量，验证两块种子派生、三组 96 字节确定性输出、32 字节分块
与 15 字节部分请求、全零种子拒绝、非法参数不改输出和 clear 后零化且不可
生成。另用独立的 Python RFC 参考实现计算项目定义的 96 字节快速密钥擦除
序列并固化到测试，防止仅验证底层原语而漏掉密钥/输出半块错误。

默认关闭的 `CONFIG_RASPI4B_RNG200_RANDOM` 组合真实 RNG200 受控会话与上述
生成器。initialize 采集 16 个通过硬件健康、全零/全一和重复筛选的字，构成
64 字节种子；派生完成后立即擦除原始种子、关闭会话并读回确认 RNG200 原始
控制状态，任何一步失败都不把生成器标为 ready。设备显式注册只读 `/dev/random`
和 `/dev/urandom`，两者共享已播种生成器；open 支持 `O_NONBLOCK`，每次最多
交付 4096 字节并允许短读。注册第二条路径失败会回滚第一条，忙打开时拒绝
关闭，unregister、mutex lock/unlock/destroy 故障保留状态供 recover_close，
失败不会重放或重新采集后冒充成功。启用 `RASPI4B_RNG200_RANDOM` 时，
`arc4random_buf` 编译路径会增加 getrandom 尝试，设备不可用仍回退原逻辑；
原始 `/dev/hwrng0` 行为不变。

`RASPI4B_RNG200_RANDOM_BOOT` 默认关闭，只在显式启用时于
`board_late_initialize` 执行 initialize → register，任一失败尝试
recover_close 并仅记录错误，不注册未播种节点。boot 镜像反汇编确认
`board_late_initialize` 直接调用这三个函数；启动路径不读取随机节点、不把
RNG200 原始字打印或保留为设备数据。

`test_random_device.c` 覆盖确定性 96 字节输出、RNG200 控制恢复与原始会话
关闭、节点顺序和回滚、只读/open 计数/4096 上限、忙关闭、初始化读失败后
硬件恢复、二次启动/注册拒绝、init/destroy/lock/unlock/unregister 故障、
recover_close 以及中断上下文拒绝。新增 11 份反向控制均编译成功并被测试
拒绝：错误轮转、密钥误取输出半块、跳过第二 HChaCha、接受全零种子、clear
保留密钥、跳过 RNG200 恢复、忽略解锁失败、忽略打开计数、注册不回滚、
忽略卸载失败和初始化失败不恢复硬件。完整 RNG200 回归与 Pi 4B 配置隔离
通过。

未启用 boot 的 ARM64 配置只编译组件，普通 ELF 不含 CSPRNG 或随机设备
入口，强制十 API ELF 同时带入 ChaCha20、受控 RNG200 会话和随机设备完整
调用链，`nm -u` 为空。其普通 ELF SHA-256 为
`b245ee1024b2aaf7d44cf85872e9ab7312d73400f804c6d12e43c46c90ff78f7`，镜像为
`d2079ff15cf560ff2c45477cc5c2ecb347f7b4d8158ff4a18879e1dd016b40d7`，
强制十 API ELF 为
`2994bd7a1ba17102befebf1723f9b215f253ec5c9e646279e2133aa37edba8f0`。
显式 boot 配置普通 ELF SHA-256 为
`e962ec5ce7afb93327651f9dc40191cd29f98e4015fadb161298e09f002ab671`，镜像为
`44243a4e1ada7afa704318ff856e772fecbd711fb0cbce2b28d75b21da871108`；
`arc4random_buf` 目标文件含 `R_AARCH64_CALL26 getrandom` 重定位。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-random-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-random-20261222-reverse`。

这是可验证的软件随机接口，不是熵质量或密码学认证。仍需在真机确认 RNG200
播种成功、控制恢复、`/dev/random`/`/dev/urandom` 与 `getrandom`/`arc4random`
读取、启动/重启/掉电及长期健康，并执行独立熵评估、侧信道测量和密码实现
审查；`hardware_verified=false`，RNG 及全部 20 类硬件目标仍未完成。

### 2026-12-22：固件电源域显式会话（模型与 ARM64 链接，无真机切换）

新增 raspi_firmware_power_session_* 单域受控会话与默认关闭的
RASPI4B_PM_POWER_SESSION 板级包装。初始化接受域 0..22、调用者显式允许域
掩码和已初始化的 firmware power provider，只执行 GET 并保存 original_on，
不写固件；不存在域返回 -ENODEV。set 在写入前再 GET，发现外部状态漂移即
锁存 FAULT 并拒绝覆盖；SET 后 provider 重新 GET，必须存在且等于请求状态，
否则锁存 FAULT。restore 与健康 close 仅在无故障、无外部漂移时还原并核对
原状态；close 失败保留会话，recover_close 显式还原原状态并重新读取核对，
不重放曾被拒绝的 set。板级包装与 raspi4b_pm.c 分离，普通 PM 镜像不会因
初始化对象而带入会话入口；没有 boot 调用或默认域切换。

test_session.c 用真实 firmware power provider 与 mailbox fixture 验证允许
域/缺域、只读快照、重复及复制会话、同态无写、SET 后 GET 核对、静默丢写、
GET/SET 错误、外部漂移、restore/close/recover_close 和中断拒绝。9 份反向
控制全部编译并被测试拒绝。完整 power 回归、Pi 4B 配置隔离和真实 BSP
ARM64 库/普通镜像/强制板级加核心 API ELF 通过，普通镜像无会话入口，强制
ELF nm -u 为空。普通 ELF SHA-256 为
9e8c30b3cd33ff8ccf683998114fb85a7383bc5ab06f352fd5450ca56ece24e5，镜像为
1782a2390894899084c9c0afcfb82f7231aacf921e31937566bbb5fb5bead2ad，
强制 API ELF 为
663e99bdea1698248d413715f4080038e2b7db243245d8df1b62e830c3ef26b7。
证据位于 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-power-session-20261222-arm64，
反向控制位于 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-power-session-20261222-reverse。
仍需按具体外设确认域身份、关键域保护、消费者静默、真机开关/功耗/恢复与
长期稳定性；hardware_verified=false，全部 20 类硬件目标仍未完成。
### 2026-12-22：CPRMAN 固定父时钟租约（模型与 ARM64 链接，无 PWM 适配器/真机）

CPRMAN 新增 acquire_fixed_clock/release_clock：只接受 ENABLE=0、BUSY/KILL=0
且非 VPU/PCM 的外设时钟，显式选择常驻 54 MHz 振荡器 source 1，按 12.12
分频计算不超过 max_rate_hz 的最快可表示速率；完整保存 CTL/DIV，写后屏障/
读回/有界 BUSY，任何失败立即尝试恢复，成功保留原值。租约期间拒绝第二
租约、通用 enable 与 gate 回调替换；release 健康恢复或 recover 均核对完整
原字段并清除租约，未文档化漂移/MMIO 故障保留 FAULT 和租约，不改 PLL 或
其他时钟。没有消费者、GPIO、电源或真实连续频率保证之外的所有权，也未接
PWM 平台适配器。

test_cprman_lease.c 覆盖参数/VPU/PCM、已使能/忙拒绝、source 1 速率/分频、
第二租约/通用 enable/回调拒绝、成功 release 恢复、写故障回滚和漂移保留；
5 份反向控制全部编译并被测试拒绝，完整 clock 回归、ARM64 普通 ELF/镜像和
强制二 API ELF 通过。普通 ELF SHA-256
4d23956813ca1b339c6ab21b274ddfdda68ccb2b9d6b4def63fe9a2613bbc2b6，镜像
309e912afb5d6f40d1660fdc01a5ca5591c57482da8c0e448f8001b56e4274df，强制 ELF
8def924336886c6b290c1457ded52b67ecba447d1f93e440f6b29473060ec020。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-cprman-lease-20261222-arm64，
反向 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-cprman-lease-20261222-reverse。
仍需 PWM/I2C 等平台适配器、GPIO/电源所有权、真实父源稳定性与频率/波形验收；
hardware_verified=false，全部 20 类硬件目标仍未完成。
### 2026-12-22：PWM CPRMAN 固定父时钟适配器（模型与 ARM64 链接，无真机输出）

新增默认关闭的 RASPI4B_PWM_CLOCK，raspi4b_pwm_clock 将 PWM bus 的 platform
acquire/release 绑定到 CPRMAN clock30 固定振荡器租约。initialize 只校验
CPRMAN 已初始化与速率上界并安装回调，不获取时钟；acquire 只接受
resources.clock_id=30，调用 acquire_fixed_clock 得到实际 parent_hz 并记录
acquired；第二 acquire 返回 EBUSY。release 调用 lease 释放并恢复原 CTL/DIV，
失败保留 acquired、CPRMAN lease 与 FAULT 供修复后重试。适配器不拥有 PWM
控制器、GPIO/pin、电源或消费者，无 boot 调用或波形输出。

test_clock.c 与真实 CPRMAN/mock gate 验证非法参数、重复初始化、错误
clock_id、27 MHz 固定源、第二获取拒绝、成功释放及失败保留；5份反向控制全部
编译并被测试拒绝。完整 PWM 回归、Pi 4B 配置隔离和真实 BSP ARM64 库/普通
ELF/镜像/强制一 API ELF 通过，普通镜像无适配器入口，强制 ELF nm -u 为空。
普通 ELF SHA-256 03bfabe2eb5885bb6f164aa8409d15089a8011a641c32dfeebdeec7e82711c03，
镜像 dc5e0a7b2aabce4875052a0f08da6f6f9b0e1cbf4094d97fdad727c455286929，强制 ELF
f3d2eb62ef15986af847fee8c12b0830f1d458fe3998cc967adf09af91e1d136。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-clock-20261222-arm64，
反向 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-clock-20261222-reverse。
仍需完整 PWM 控制器与 pin/power provider、OS/音频节点、真实占空比/频率、
负载和逻辑分析仪/示波器验收；hardware_verified=false，全部20类硬件目标仍未完成。
### 2026-12-22：Pi 4B 热保护转换 guard（模型与 ARM64 显式 boot 镜像，无执行器/真机）

默认关闭的 RASPI4B_THERMAL_GUARD 在已注册 AVS 传感器与协作 worker 之上
补充统一报告层：记录 sample_attempts、最后温度/级别/动作及 warning、
critical、fault 转换计数，snapshot 在临界区内复制计数并委托 worker 状态。
initialize 只绑定，不读硬件；start/stop/recover/uninitialize 继续遵守
worker 的显式生命周期和故障保留。它不写温控寄存器、不降频、不驱动冷却器。

RASPI4B_THERMAL_GUARD_BOOT 默认关闭；显式镜像在 late board init 使用
80/75/85/80 °C 阈值、1 s 周期、3 次最大失败初始化并 start，错误记录到
console，不报告虚假成功。test_guard.c 覆盖参数、重复初始化、传感器/worker
初始化失败、配置映射、委托、转换计数和无效对象；完整 thermal 回归与 Pi 4B
配置隔离通过，ARM64 guard-boot 镜像包含 initialize/start 调用且 nm -u 为空。
普通 ELF SHA-256 42144c4ff65d06ea2de50ef5bf4eece74f00c06f57f9f32f50f3a557a9c3d4d8，
镜像 a57b52f889a8000e5bfa956909602177940d4dee927790f42ba95998122e66ec。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-guard-20261222-arm64。
仍需告警传输、外部冷却/风扇控制、CPU降频或电源动作、默认boot策略、长期
温升与重复故障真机验收；hardware_verified=false，全部20类硬件目标仍未完成。

### 2026-12-22：只读 thermal 状态命令（模型与 ARM64 镜像，无真机执行）

新增 raspi4b_thermal_service 与默认关闭的 RASPI4B_THERMAL_CLI。命令只接受
thermal status：guard 未启动时执行一次只读 AVS 读取，输出温度与 raw 值；
guard 启动后读取内存快照，不访问硬件，输出 guard 标记、级别、温度、采样数、
warning/critical/fault 转换计数、最后动作与错误。错误原样返回，不接受任何
写温度、降频或冷却命令。

test_service.c 与 test_shell.c 使用可控 guard/sensor 模型验证直接/guard 两种
模式、计数、格式、错误和参数拒绝。完整 thermal 回归、Pi 4B 配置隔离和启用
GUARD_BOOT+CLI 的 ARM64 镜像通过；镜像包含 g_raspi4b_thermal_command 与
raspi4b_thermal_service_start，nm -u 为空。普通 ELF SHA-256
17e6a2200e1b228476bfdc549de98147660a209121ec61c918b548e3b201fe72，镜像
f378b6bd9f2a7c95a1fbb7729c18803099b1a25b902077795a209cb7715efc8a。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-cli-20261222-arm64。
仍需真机执行thermal status、告警传输、CPU降频/冷却执行器与长期温升恢复验收；
hardware_verified=false，全部20类硬件目标仍未完成。

### 2026-12-22：PWM 板级设备组合（模型与 ARM64 强制链接，无真机输出）

默认关闭的 RASPI4B_PWM_DEVICE 统一组合 runtime DTB PWM resources、板级可写
pinctrl、逐通道原 pin 状态、调用者绑定 PWM IO、CPRMAN 固定振荡器 clock30
适配器和 PWM bus 生命周期。initialize 先升级 pinctrl 写能力并取得唯一
controller，再验证精确 MMIO/GPIO 映射、读取所有路由 pin 原状态、初始化
clock 适配器与 bus；没有寄存器输出边沿或 boot 调用。若 bus 初始化失败但
自身资源无法清理，设备保留 fault 供 recover_close；成功后才 ready，apply/
restore/close 委托 bus，fault 后拒绝 apply/restore，close 失败保留对象并显式
恢复关闭。

test_device.c 用可控 BSP/bus/clock 桩覆盖参数、写升级失败、controller/
resource/原pin读取失败、clock失败、bus保留与恢复、完整配置传递和委托状态。
完整 PWM 回归、Pi 4B 配置隔离和真实 BSP ARM64 普通 ELF/镜像/强制五 API
ELF 通过；普通镜像无组合入口，强制 ELF nm -u 为空。普通 ELF SHA-256
b9647475fb1fd0b5318f84527dd4f4f7897424172c99a5eef070155e642b1029，镜像
90db39335a965f6d2bc5f268e933a87f6810c53b947da50dcac9192be6a4043c，强制 ELF
2b133bf075e3eb745ce7de47ffcbbd94cf3fe0609e8f226682016f564691668d。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-device-20261222-arm64。
仍需真实GPIO/power provider、kernel boot/OS节点、指定接线与真机频率/占空比/
逻辑分析仪/示波器验收；hardware_verified=false，全部20类硬件目标仍未完成。

2026-12-22：PWM板级provider绑定。追加RASPI4B_PWM_BOARD显式helper，
raspi4b_pwm_device_initialize_board从已初始化raspi4b_clock取得CPRMAN provider，
提供精确实例MMIO窗口和有界getreg32/putreg32/DSB回调再进入设备组合；没有
boot输出、OS节点或GPIO/power ownership。主机device回归、Pi 4B配置隔离及含
firmware+CPRMAN的ARM64普通ELF/镜像/强制board API ELF通过，强制ELF nm -u
为空。普通ELF SHA-256 d9865a176a01835010adac40e1fe2b46d7337b0b0f01563f68d3529114bd6d19，
镜像 6a1a6fb8f67f5a3f529ce4bcd9e9b7e0767f3f13f7813fa5dbd684d45ff651c1，
强制ELF 90ee2ad8fdaf53af609b159a1baf684c956d52042da565d553d88ffe9ebf2d9f。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-board-20261222-arm64。
仍无真实GPIO/power provider、boot输出策略、OS/PWM框架、接线与真机频率/占空比/
示波器波形；hardware_verified=false，全部20类硬件目标仍未完成。

2026-12-22：GPIO事件队列。默认关闭的RASPI4B_GPIO_EVENT在已初始化板级
GIC路由上提供32项有界队列，watch/unwatch委托核心、ISR只记录pin/level/
sequence，满队列丢弃新事件并计数，drain/status按公共GPIO锁读取，close逐
pin撤销并保留失败位。event模块不拥有路由、无OS节点或阻塞消费者。GPIO完整
回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，普通
镜像无事件入口且强制ELF nm -u为空。普通ELF SHA-256
8685542372a7bc555c5f775fa8e784aaef55a485e17ce5760364143a6b591e05，镜像
cce5aaaa6be17912b5b2cc45ea9f5309bc2eead4d3bf104455ffd51266b5e564，强制 ELF
250c47f622daebba29b274de654805bb9f5a298a6c339efe0581ca7f4efc2584。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-event-20261222-arm64。
仍无OS事件节点、阻塞消费者、水平触发或真机边沿验收；hardware_verified=false，
GPIO及全部20类硬件目标仍未完成。

2026-12-22：PWM显式会话与shell。新增默认关闭的`RASPI4B_PWM_SESSION`和
`RASPI4B_PWM_CLI`。会话在被调用时打开实例0/1、取得CPRMAN固定振荡器clock30、
保存原pin/PWM停止快照，初始两通道均禁用；每轮`set`只改一个通道并保留另一
通道上次接受配置，严格要求channel为0/1、range为2..UINT32_MAX、duty不超过
range，非法参数不访问硬件。apply失败若核心已完成停机恢复则清除会话的
configured标记，若设备/总线进入fault则拒绝继续apply/restore/close，仅允许
显式recover_close；正常restore停输出但保留会话、pin和clock以便再次apply，
正常close按设备安全顺序释放。状态读取不访问硬件，fault时不能把最后配置
当作当前寄存器状态。CLI的`pwm status|open|set|restore|close|recover`严格解析
十进制UINT32、范围、实例、极性和idle/enable并核对活动实例，启动时只注册
命令，不会打开DTB中禁用的节点或主动产生输出。

主机`test_session.c`和`test_shell.c`覆盖第二owner、中断上下文、初始化瞬态
与保留故障、单/双通道更新、非法range/duty、失败隔离、恢复关闭、状态不变性、
UINT32溢出与错误传播；6份会话和4份shell反向控制均编译成功并被断言拒绝。
完整PWM回归和Pi 4B配置隔离通过。启用真实firmware/CPRMAN/PWM组合及CLI的
ARM64构建生成真实库、普通ELF、raw镜像及强制六会话API ELF，强制ELF
`nm -u`为空；启动只注册命令，没有boot open/apply。普通ELF SHA-256
`51e7832703b6c52d92d83e84ba27a67de1b668cfa5d2809561c584c9288cce6b`，raw镜像
`6f184270cf03f18eab9ae544439e5e391c1bf0f5f55192f27cc56a6c757bc439`，强制ELF
`a4f882755020a7bd81df812e336c15c52066e62740af6680b2bb0c7469feed1a`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-session-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-session-20261222-reverse`。
仍需真实GPIO/power所有权、经确认的DTB/接线、示波器频率与占空比、重复启停/
故障恢复、FIFO/DMA/serialiser等模式及真机会话验收；`hardware_verified=false`，
PWM及全部20类硬件目标仍未完成。

2026-12-22：I²C只读VPU范围适配器与板级组合。新增默认关闭的
`RASPI4B_I2C_BOARD`及`raspi4b_i2c_vpu_clock`。适配器安装I²C platform
acquire/release回调，要求调用者显式提供覆盖整个会话及失败恢复的连续VPU
`minimum_hz..maximum_hz`；acquire只接受资源clock_id20，读取已初始化CPRMAN的
VPU状态、source、parent和rate并拒绝CPRMAN fault、未启用/无效源、零/超界或
范围外观测，随后把调用者范围交给BSC选择固定或持续上界模式。release再次
观测并在漂移/读取失败时保留acquired和fault；它不写VPU、PLL、gate或任何
外设时钟，单次观测和固件limits都不是连续lease。

板级组合校验FDT/bus 1..6、CPRMAN和唯一可写板级pinctrl，读取SDA/SCL精确
原状态，绑定0x20 BSC窗口的有界MMIO/DSB、ARM generic timer绝对时间、1us
relax和IRQ save/restore transition，再调用真实resources/BSC/pinctrl/platform
bus生命周期。初始化不产生总线事务、不注册`/dev/i2cN`、不启用DTB禁用节点；
bus清理失败保留board供显式recover_close，正常close不重放事务。
`raspi4b_i2c_board_initialize_board`从当前FDT/已初始化全局CPRMAN取默认限额
（poll 100000、timeout 100ms、mutex 100ms），但连续VPU范围仍必须由调用者
明确给出。

`test_vpu_clock.c`与`test_bsp_board.c`覆盖范围/故障/保留/状态/MMIO边界；
11份反向控制均编译成功并被断言拒绝，完整I²C回归和Pi 4B配置隔离通过。
启用I2C_BOARD及真实firmware/CPRMAN/PWM配置的ARM64构建生成真实库、普通
ELF、raw镜像及强制六I²C board/VPU API ELF，强制ELF `nm -u`为空；普通镜像
不链接未使用的board入口。普通ELF SHA-256
`d1a5a164cd4cdac9c8bfaa9221a1c4a0018db6f25f83f2d6b7a04be3d37bfa05`，raw镜像
`4229b2a026943da6c439c1158ec9cc58f3905525fef5d0c8095d004fcd376c69`，强制ELF
`09b7f1bf3af6dbde594d629ec65f742de8afbcebc098cd92e705ae971fb90900`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-board-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-board-20261222-reverse`。
仍需外部证明连续VPU范围、真实DTB/接线/外设、电气与DEL时序、实际Sr波形及
真机节点收发验收；`hardware_verified=false`，I²C及全部20类硬件目标仍未完成。

2026-12-22：normal SPI只读VPU范围适配器与板级组合。新增默认关闭的
`RASPI4B_SPI_BOARD`及`raspi4b_spi_vpu_clock`。适配器要求调用者显式提供覆盖
会话和故障恢复的连续VPU范围，acquire只接受clock20并读取CPRMAN状态/源/
父频/速率，拒绝fault、无效源、零/超界或范围外rate；release重观测并保留
acquired/fault于漂移或读取失败。等范围走fixed入口，宽范围只走显式ceiling
入口；不写VPU/PLL/gate，单次观测或固件limits不是lease。

板级组合校验FDT/bus、CPRMAN与全局可写板级pinctrl，按资源signal_mask读取
MISO/MOSI/SCLK/CS0/CS1的精确原状态，绑定0x18 SPI窗口的有界MMIO/DSB、ARM
generic timer与1us relax，并由调用者显式提供两个native-CS OS设备ID，再将
完整配置交给既有resources/master/bus生命周期。初始化不发事务、不探测未知
地址、不注册`spi_dev_s`、不启用禁用DTB；bus清理失败保留board供
recover_close。helper从FDT/全局CPRMAN取poll 100000、timeout 100ms、mutex
100ms默认值，但设备ID和连续VPU范围仍为调用者显式输入。

`test_vpu_clock.c`与`test_bsp_board.c`覆盖范围/故障/模式选择/保留/状态/
MMIO边界；12份反向控制均编译成功并被断言拒绝，完整SPI回归和Pi 4B配置
隔离通过。启用SPI_BOARD及真实firmware/CPRMAN/PWM/I²C配置的ARM64构建生成
真实库、普通ELF、raw镜像及强制六SPI board/VPU API ELF，强制ELF `nm -u`
为空，普通镜像未链接board入口。普通ELF SHA-256
`a49268396b944d53e467a06ae7533fd9c7a093a27ead2a7bdcd2309aa10606bb`，raw镜像
`30f85efd2175b92f6791985326299b36be1a7a378bbb9bddc1427b1752961e0e`，强制ELF
`7f23d316bc0d07e1241e00930b17903f8a7c001fa12a08176ae8aa823ae917fd`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-board-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-board-20261222-reverse`。
仍需外部证明连续VPU范围，真实DTB/受控接线、外设电气/SCLK波形、IRQ/DMA及
真机收发验收；`hardware_verified=false`，SPI及全部20类硬件目标仍未完成。

2026-12-22：AUX SPI1共享门控与显式时序/隐藏latch板级组合。新增共享只读
`raspi4b_vpu_range_observe`和默认关闭的`RASPI4B_AUX_SPI_BOARD`。共享观测统一
检查CPRMAN clock20身份、未fault、启用/source/parent/rate及调用者显式范围，
只成功发布observed，不写寄存器、不提供lease。板级配置必须显式给出连续VPU
范围、每个GPIO CS的隐藏原始输出latch断言及具体外设`select_timing`回调；
接口不从输入电平或DTB频率提示推断这些值。

AUX SPI board初始化真实`bcm2835_aux_gate_controller`读取AUX_ENABLES，校验
Pi4B AUX SPI1、clock/gate index1、bit1 mask、资源与可写pinctrl，读取三信号
及CS当前mux/pull并叠加调用者latch断言，绑定direct AUX/SPI MMIO、DSB、ARM
generic timer和1us relax。acquire只读VPU后取得gate lease、启用bit1并保持
mini UART/SPI2位；release先恢复释放gate、再重观测释放VPU，顺序失败或漂移
都保留对象供recover_close。等范围调用fixed，宽范围调用ceiling；初始化不发
事务、不产生CS边沿、不探测未知地址、不注册OS节点、不启用禁用DTB。

`test_aux_bsp_board.c`覆盖参数/资源错配、真实AUX位保持、fixed/ceiling、MMIO
边界、latch/timing传播、bus保留、AUX漂移/修复及恢复关闭；2份共享VPU观测
和10份board反向控制编译后被拒绝，完整I²C/SPI回归和Pi 4B配置隔离通过。
启用AUX_SPI_BOARD与共享gate/firmware/CPRMAN的真实ARM64构建生成库、普通
ELF、raw镜像及强制六AUX board/VPU API ELF，强制ELF `nm -u`为空；普通镜像
不链接未使用的board入口。普通ELF SHA-256
`98c464f9f778a0b9456b47865dba406e01587fd0abc2a6df4dc08b561bdc1f97`，raw镜像
`a75757f616df1ebec71e7ab2090c25c27ba0a9eb89a71d61fcc8e6a032bd413a`，强制ELF
`ae430514837d97ea45b4bc4f0ece901789ddef8c4c62c9a87fbdc454834e9c5a`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-board-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-board-20261222-reverse`。
仍需外部证明连续VPU、真实受控接线、GPIO CS隐藏latch、具体外设setup/hold/
inactive时序及真机接收器/逻辑分析仪验收；`hardware_verified=false`，AUX SPI
及全部20类硬件目标仍未完成。

2026-12-22：HDMI EDID只读发现。新增默认关闭的`RASPBERRYPI_EDID`及
`RASPI4B_EDID`，通过官方mailbox property tag `0x00030020`读取已连接显示器
EDID。请求为4字节块号，响应136字节（块号、status、128字节块）；核心要求
34字响应、块号回显、status=0有效且首个非零终止，校验EDID固定头、非零
manufacturer ID、major=1、块0及每个扩展块checksum，并额外请求下一块确认
终止。最多保留8块1024字节，未知扩展tag只复制，任何失败不改输出对象。

由于152字节消息超过原128字节共享mailbox缓冲，将持久缓冲扩为256字节
（58值字）并保持资源对齐与超时隔离；单/多tag、OTP、firmware、power和
video回归全部通过。`test_edid.c`覆盖1/3块、终止status、扩展缺失/额外、
坏header/checksum/manufacturer、版本、短响应、错误回显、mailbox错误和失败
不发布；9份反向控制均编译成功并被断言拒绝。Pi 4B配置隔离、真实BSP ARM64
库、普通ELF/raw镜像及强制两EDID API ELF通过，强制ELF `nm -u`为空，普通
镜像未链接未使用的EDID入口。普通ELF SHA-256
`6f3303a5dfbba0a23cdecc9c4af15be5bf2c5652862be1f40fbdeeb235de8011`，raw镜像
`fd04f0dd62b3f45f4eb2334072f8e76c99952b34c678702cd9aa279a6de90cc4`，强制ELF
`0ad019dd64d7e6d33997f9a28bb3d57ff8f82ac1598ecaf99a308e0bdb3a78fc`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-20261222-reverse`。
仍需真实显示器EDID、HPD、HDMI模式/blank、颜色/像素和真机显示验收；
`hardware_verified=false`，HDMI及全部20类硬件目标仍未完成。

2026-12-22：EDID只读shell命令。新增默认关闭的`RASPI4B_EDID_CLI`，注册
`edid status|read`。status只报告上次成功读取的内存快照和last_error，不访问
硬件；read显式调用一次`raspi4b_edid_read`，成功后输出manufacturer、product、
serial、版本、数字/模拟输入、厘米尺寸和块数；失败保留旧快照、记录
last_error并返回原错误。命令不打印原始字节，不改变HDMI模式、HPD、
framebuffer、像素或设备节点。

`test_edid_shell.c`覆盖参数、status无硬件访问、read成功/失败、旧快照保留、
输出字段和错误传播；7份反向控制均编译成功并被断言拒绝，完整video回归、
Pi 4B配置隔离通过。启用EDID_CLI的真实BSP ARM64构建生成库、普通ELF、raw
镜像及强制三符号ELF，普通镜像含命令与完整mailbox读取链，强制ELF `nm -u`
为空。普通ELF SHA-256
`17f71b25e25836bd7a8bbdbd169866db04c1075a75d06640494e175631d37da3`，raw镜像
`a7105a0837957c9242ef5856b1979eb5dbeb909a00e3d06029f0193bfb928ef8`，强制ELF
`ac1b5d1c5038f4c3a9db06ac5dbb0b9c21979660f1e2bf9fa4c04037ffcc5373`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-cli-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-cli-20261222-reverse`。
仍需真机执行EDID命令、真实显示器/HPD、HDMI模式和物理像素验收；
`hardware_verified=false`，HDMI及全部20类硬件目标仍未完成。

2026-12-22：PL011 UART2..5只读资源校验。新增默认关闭的
`RASPI4B_UART_RESOURCES`，只接受启用的`/soc/serial@7e201400/1600/1800/1a00`
四个PL011，校验精确0x200窗口、共享level-high GIC153（DTB SPI121+32）、
CPRMAN clock19/20及clock-names顺序、PrimeCell ID0x241011、GPIO provider和
ALT4 TX/RX或TX/RX/CTS/RTS四针集合。引脚按号排序并校验pull约束，支持
legacy/generic pinctrl；disabled/未知索引、DMA属性、错误时钟/中断/MMIO/ID/
名字/三针/引脚及pinctrl/GPIO/MMIO冲突均拒绝，失败不发布输出。

`test_uart_board.c`覆盖四实例、流控四针、反序引脚、全部错误门禁及真实
基础DTB禁用拒绝；11份反向控制均编译成功并被断言拒绝。完整serial回归、
Pi 4B配置隔离、真实BSP ARM64库、普通ELF/raw镜像及强制一API ELF通过，
强制ELF `nm -u`为空，普通镜像未链接未使用的资源入口。普通ELF SHA-256
`a433102b033a7fc62b7f57127c299818d118b65e4ada2e98d179de3d22ef2c1a`，raw镜像
`7302992a3f02f68f7f996311c385bddfb6df312af4dda63a8713f8a434585dee`，强制ELF
`d0b907a2c8fef02e2bea11975d1c903ee50eff160859791b5cca8c458fed7f4f`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-resources-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-resources-20261222-reverse`。
尚无实际clock/IRQ/pin provider、通用PL011寄存器/波特率/TX/IRQ会话、流控
电气或真机收发验收；`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：通用PL011有界轮询核心。新增默认关闭的`CONFIG_PL011_UART`，
只接受单核ARM64 flat构建。initialize只读保存IBRD/FBRD/LCR_H/CR/IFLS/IMSC/
DMACR/RSR，要求控制器停止、FIFO/BUSY为空、接收状态清零、中断/DMA关闭及
保留位为零；configure从已核对停止态编程8N1/FIFO和可选自动RTS/CTS，要求
整数分频误差不超过2%。write等待FIFO空间并在流控时核对CTS，最终等待TXFE
且BUSY=0；read拒绝overrun/break/parity/framing并清零整段调用者缓冲。

每轮轮询先核对绝对期限，已过期时即使FIFO恰好就绪也失败；非就绪轮询另有
`timeout_us*2+1024`预算，覆盖冻结/倒退时间源。停止和传输故障写CR=0后通过
FEN边沿清空收发FIFO、等待BUSY清零并锁存FAULT；恢复在owner修复后显式执行，
禁止重放数据。restore先核对全部寄存器漂移，再按CR=0→清FIFO→IMSC/DMACR/
RSR→IBRD/FBRD→IFLS→LCR→原CR顺序恢复完整快照并核对FIFO/BUSY为空。

独立ASAN/UBSAN测试`test_pl011_uart.c`覆盖分频与16位边界、初始化拒绝、
配置/写读回、TX/RX/flush、CTS只约束发送、绝对期限/冻结/倒退时源、四类RX
错误、MMIO和清理失败、FIFO清空、漂移、恢复顺序、生命周期和中断上下文。
14份反向控制均编译成功并被断言拒绝；完整serial回归及Pi 4B配置隔离通过。
启用`CONFIG_PL011_UART`的真实BSP ARM64配置生成真实库、普通ELF/raw镜像及
强制十API ELF，强制ELF `nm -u`为空，普通镜像无未使用PL011入口。普通ELF
SHA-256 `8b466b3c08238af5b73983df1a270c65a7f3a0e431c9567dd6cf5bebd39e3058`，
raw镜像 `e21e1b5c4aeecf187c05175800f7490ecffee1fc8ac86749678c780a78e2afa4`，
强制ELF `c3e9d6d6f8aa7fd8cbda906c4746598150bfa2f64dcd048489407425f07c039f`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pl011-uart-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pl011-uart-20261222-reverse`。
核心尚未接入UART2..5的clock19/clock20、GIC153、GPIO ALT4租约和板级会话，
也不含DMA、IRQ、termios或OS字符设备；无实际CTS/RTS电气或真机收发验收，
`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：UART2..5板级总线与CPRMAN时钟组合。新增默认关闭的
`RASPI4B_UART_BUS`，它把已校验的DTB资源接到共享pinctrl和轮询PL011核心。
初始化依次核对资源/原引脚、取得平台时钟、读取停止态PL011快照，再整组租约
并写入ALT4/pull；两针TX/RX路线拒绝硬件流控，四针TX/RX/CTS/RTS路线允许
自动流控。每次configure/write/read/flush前都核对完整pin租约。仅核心故障可
在pin/clock仍健康时显式recover；pin漂移和任何清理失败保留总线并只允许
recover_close，按核心→pin→平台的顺序恢复和释放，不重放数据。

新增默认关闭的`RASPI4B_UART_CLOCK`把平台回调接到CPRMAN：调用者声明连续
APB范围，acquire在取得前和取得后只读核对clock20，并从常驻振荡器取得
不超过显式上限的固定clock19租约，返回实际UARTCLK；失败时回滚时钟或保留
可重试的acquired/FAULT。release在恢复clock19前后复核clock20，任何范围
偏离、预存租约冒用或释放失败均不静默清理。连续APB范围仍由调用者负责，
单次观测不构成持续保证。

`test_uart_bus.c`和`test_uart_clock.c`以独立PL011/pinctrl/平台/CPRMAN模型
覆盖初始化顺序、两/四针与pull、CTS、MMIO、核心可恢复故障、pin漂移、各阶段
关闭失败、clock19租约回滚/释放和clock20观测。14份总线/时钟反向
控制均编译成功并被断言拒绝；完整serial回归及Pi 4B配置隔离通过。真实BSP
ARM64配置完成真实库、普通ELF/raw镜像和强制十一API ELF链接，普通镜像无
总线/时钟入口，强制ELF `nm -u`为空。普通ELF SHA-256
`5c6d199cbc2e2f9012b6fb45749cd0ad0ca3552b0103f9f149c35f1927ff858a`，raw镜像
`75a276bcdebd1772e9d6562a0c7789782ca301e92c91d60183a123bca7426d44`，强制ELF
`09913465079b383a2b001e0709152ac702cf573daf513f8cf3fb9af97b59c5df`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-bus-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-bus-20261222-reverse`。
仍无全局板级实例/启动调用、共享GIC153中断消费、OS/termios、真实CTS/RTS
接线电气或真机收发验收；`hardware_verified=false`，UART及全部20类硬件目标
仍未完成。

2026-12-22：UART2..5真实provider板级对象。新增默认关闭的
`RASPI4B_UART_BOARD`，要求当前FDT中的UART2..5已启用且通过资源/冲突校验，
从全局CPRMAN与受限可写pinctrl读取原引脚，绑定direct 0x200 MMIO、ARM
Generic Timer和`up_udelay(1)`，再进入资源→clock19/20→PL011快照→ALT4租约
的bus初始化。对象显式提供configure/write/read/flush/stop/restore/recover/
close/recover_close/status与`initialize_board`，不自动启动或创建节点。

板级对象保留provider失败和last_error；只有驱动核心故障可在pin/clock租约
仍健康时在线recover，任何时钟或pin不确定状态必须recover_close。正常关闭
清空对象；注入的provider/MMIO模型覆盖clock19部分取得回滚、pin apply失败、
CTS超时恢复、pin漂移、clock释放失败和中断上下文。7份板级反向控制均编译
成功并被断言拒绝，完整serial回归及Pi 4B配置隔离通过。真实BSP ARM64配置
生成库、普通ELF/raw镜像及强制十二板级API ELF，普通镜像无板级入口、强制
ELF `nm -u`为空。普通ELF SHA-256
`61f9c9fcd6884c80eb4dd38f36587a85d620c9d2a0690e172f6a2c2948e48a9d`，raw镜像
`922312455eef11bc85c37fc0bd0a4136aeb1c1507ad0658dc7f191f93d08d084`，强制ELF
`4aab5436cd3ca5ef8d48e72f6449478a3f05d22cdf48b13fd07c339f1fd09468`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-board-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-board-20261222-reverse`。
尚无自动boot实例、共享GIC153中断消费、OS/termios、真实CTS/RTS接线电气或
真机收发验收；`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：UART2..5共享GIC153分发。新增默认关闭的`RASPI4B_UART_IRQ`，
只校验DTB已启用UART并保存其MMIO基址，初始化不读MMIO、不安装handler或不
使能中断。首次attach安装唯一独占level-high GIC153 handler，各UART登记
pending/handle/quiesce；GIC保持屏蔽直到显式enable，且所有已启用UART都须
已由owner覆盖。ISR按UART2..5顺序分派，pending/handle失败立即屏蔽共享线并
锁存FAULT；detach先屏蔽GIC、quiesce源、再次核验pending为零，最后槽位才
解除handler。recover_close只做屏蔽、静默核验和解除，不重新使能或重放回调。

独立GIC/资源模型`test_uart_irq.c`覆盖DTB子集/disabled、attach失败、未覆盖
UART拒绝enable、多源分派、pending/handle故障、quiesce失败/未清pending、
最后handler解除失败、close/recover_close和中断上下文。8份反向控制均编译
成功并被断言拒绝，完整serial回归及Pi 4B配置隔离通过。真实BSP ARM64配置
生成库、普通ELF/raw镜像及强制七API ELF，普通镜像无入口、强制ELF `nm -u`
为空。普通ELF SHA-256
`c9bd368dcf82bde535578ba32c78dea24c2ef54a4fad920e3b3727bc6b35eb26`，raw镜像
`ac4bb20285515040abdd81835763061922f6704e8b4b76e977ca6f704ade57cb`，强制ELF
`42ce5dfa50fa5fef3930a22e4a50a5014e8c667490c22af83029405cf048f235`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-irq-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-irq-20261222-reverse`。
分发器本身不读PL011 MMIO、不编程IMSC、不建RX队列或板级handler，也无boot
使能及真实GIC153中断验收；`hardware_verified=false`，UART及全部20类硬件
目标仍未完成。

2026-12-22：UART2..5共享RX IRQ适配。新增默认关闭的
`RASPI4B_UART_RX_IRQ`，把已配置且活动的板级PL011、PL011_RX的255字节有界
环和GIC153分发器连接。start只在该板级会话下准备环、清RTIM、登记pending/
handle/quiesce，核对IMSC精确为RX/RT两位后启用；共享GIC已启用时热挂接会
短暂屏蔽注册窗口并在成功后恢复。handle排空FIFO，错误/溢出一次上报；
quiesce要求IMSC全零、清ICR RTIM并确认MIS归零。stop摘除该UART槽位，读接口
以单绝对期限和轮询预算从ISR环取数，错误或超时清零整段调用者缓冲。

独立MMIO/GIC模型`test_uart_rx_irq.c`覆盖双UART覆盖顺序与热挂接、通知、
坏字节/溢出、通知失败屏蔽、部分取得与静默回滚、额外IMSC位、RTIM清理、
冻结/倒退时源和owner先恢复后释放receiver。9份RX和1份热挂接反向控制均
编译成功并被断言拒绝；完整serial回归及Pi 4B配置隔离通过。真实BSP ARM64
配置生成库、普通ELF/raw镜像及强制六RX API ELF，普通镜像无入口、强制ELF
`nm -u`为空。普通ELF SHA-256
`33ec3620daca234b38d46fb898b64cec00163658fff59742609309e9e8013d5d`，raw镜像
`17699edc154f4a751d361c60f9a67d5ff2eec7b5f402cb87d2a2776bfd51bffa`，强制ELF
`01c155ec3a7879a294a152e544fed22eaa576b9f8c566e75f9a46869070a8ad1`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-rx-irq-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-rx-irq-20261222-reverse`。
仍无自动boot实例、OS阻塞唤醒/节点、termios、TX IRQ/DMA、真实CTS/RTS接线
电气或真机GIC153中断/串口对端验收；`hardware_verified=false`，UART及全部
20类硬件目标仍未完成。

2026-12-22：PL011独占raw字符设备上层。新增默认关闭的`PL011_UART_DEV`，
通过完整lower回调注册0666独占`/dev/...`设备。open拒绝TRUNC/APPEND和重复
打开；SET_CONFIG要求完整非零baud、1..1,000,000us timeout、flow 0/1及零
reserved，已有配置先restore；GET_CONFIG/STATUS只读、RESTORE执行恢复或故障
recover、FLUSH转发lower。读写上限4096字节且seek固定ESPIPE。

写、flush、配置和恢复错误锁存FAULT，读错误清零完整调用者缓冲但只有
`-EUCLEAN`锁存，超时/行错误可重试。注销要求无open/配置/故障；注册/注销/
锁故障不报告成功。独立VFS/互斥模型`test_pl011_uart_dev.c`覆盖路径、独占、
配置、收发/flush、边界、故障恢复和中断上下文。11份反向控制均编译成功并被
断言拒绝，完整serial回归及Pi 4B配置隔离通过。真实BSP ARM64配置生成库、
普通ELF/raw镜像及强制两设备API ELF，普通镜像无入口、强制ELF `nm -u`为空。
普通ELF SHA-256
`156f08474d3496645158cf71e9ffa0bfb71e763ece3749781a02baa62b27db88`，raw镜像
`eec17f6e53acf8d80084ee915b8c9ad06b26c4b39bbf2008980c585757b8005e`，强制ELF
`5725c96fb7602718620904ca595976ce590b2c12c942e379399d8a40f5e06b81`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-dev-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-dev-20261222-reverse`。
尚无板级lower适配、自动boot节点、termios、阻塞唤醒/poll/行编辑、DMA或TX
IRQ、真实接线及真机节点收发验收；`hardware_verified=false`，UART及全部20类
硬件目标仍未完成。

2026-12-22：UART2..5共享UARTCLK租约。将`raspi4b_uart_clock`从单消费者
独占改为按UART2..5位共享CPRMAN clock19：首个acquire取得唯一固定振荡器
租约并保存实际频率，后续消费者复用且执行APB前后观测；release只移除自身，
最后一个消费者释放才恢复clock19。最后释放后的APB失败保留reconcile UART/FAULT
并可只重试范围核对；板级provider可通过config注入相同shared_clock并保持
每实例bus/resources/status。双消费者和共享指针测试覆盖重复取得、首个/最后
释放、APB故障和恢复；10份反向控制编译后被拒绝，完整serial回归及Pi 4B配置
隔离通过。真实BSP ARM64生成库、普通ELF/raw镜像和强制十三板级/时钟API ELF，
普通镜像无入口、强制ELF `nm -u`为空。普通ELF SHA-256
`78bce5339014b5d5e24aaec6a5cc3b29b3a5648a2dd5ecb3dc58d46fcb023a64`，raw镜像
`991fb960f8b74d7e614e77c0a96e841a1e7019cde8e633212d30b5779bea6916`，强制ELF
`62fdcf8098b8b55dd3fc380703718b61ce5241d02da358ed048e06b8a1e58226`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-clock-shared-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-clock-shared-20261222-reverse`。
尚无真正多UART并发运行/共享GIC整体恢复编排、自动boot、termios或真机时钟/
串口验收；`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：UART2..5多实例管理组合。新增默认关闭的
`RASPI4B_UART_MANAGER`，把共享clock19/20适配器、共享GIC153 owner、各UART
独立board/RX槽和字符设备组合为一个显式生命周期对象。初始化按FDT启用集合
逐项建立board、直接确认`IMSC==0`并记录静默覆盖，再建立RX receiver与
`/dev/ttyS2..5`；不配置传输或创建boot入口。configure先停旧RX，失败恢复
board，清理也失败则锁存FAULT；write/flush走board，read只读RX环。局部
board故障可单独恢复，共享clock/IRQ或RX故障重建整个下层并保持节点注册，
把现有流标记FAULT且不重放数据。

正常close先整体检查open/configured/fault/RX started再先注销节点并逆序回收；
`recover_close`允许upper/lower故障但仍拒绝任何open文件，并先检查全部实例。
新增`raspi4b_uart_irq_cover_quiet`供管理器在核实IMSC后登记覆盖，新增
`pl011_uart_dev_recover_close`只移除节点而不调用lower。管理器、RX IRQ和设备
层新增测试共22份反向控制编译成功后被拒绝；完整serial回归、Pi 4B配置隔离
及UART QEMU回归通过。真实BSP ARM64启用完整UART栈后生成库、普通ELF/raw
镜像及强制六管理器API ELF，普通镜像无管理入口、强制ELF `nm -u`为空。普通
ELF SHA-256
`2c42c678abe836957406858915ce96b5a7e0655219c41c4c24dd270a96dac163`，raw镜像
`404fc635401ae0a859a9cba4ccbcbeeb2db2444358fc0e8ced8090dc2f8e7ad9`，强制ELF
`cdec308c3e63f6655f5991581e409085d73bec2e843b91643dba8165a99f9c49`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-20261222-reverse`。
仍无自动boot、termios、阻塞唤醒/poll/行规则、TX IRQ/DMA、UART PWM或调制、
实际启用UART2..5的DTB，以及真实GIC153、CTS/RTS电气或串口对端验收；
`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：UART2..5 late-init注册。新增默认关闭的
`RASPI4B_UART_MANAGER_BOOT`，在固件/CPRMAN初始化后以48 MHz上限和
250..500 MHz APB范围建立唯一UART管理器并注册FDT已启用的原始独占
`/dev/ttyS2..5`。不配置流、不发送数据、不打开boot命令；默认镜像不启用。
启动拒绝重复初始化，保留部分失败会自动`recover_close`，清理失败以`-EUCLEAN`
保留并提供显式重试、完整关闭和状态接口。

`test_uart_manager_boot.c`覆盖固定参数、通知身份、重复启动、干净/保留初始化
失败、自动清理、清理失败与重试、关闭和状态传播；7份boot反向控制编译成功后
被断言拒绝。完整serial回归和Pi 4B配置隔离通过。真实BSP ARM64启用boot
配置后普通ELF包含实际board init调用链，强制四boot API ELF `nm -u`为空。
普通ELF SHA-256
`349a2ca50335d2b88bbded295a30676976ce15cd7b1c6f70beb458774e3d9990`，raw镜像
`42989f0e6df75449d640f249a58b6a7a2aeaaba3a27202fe51da5d079b465583`，强制ELF
`a9a43f8e53c0630fd4eb24eaffa37f91c23685ab95af8bbdb70d91314ea5faf1`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-boot-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-boot-20261222-reverse`。
默认配置、实际运行DTB和真机仍未验证节点；没有termios、阻塞唤醒/poll/行
规则、TX IRQ/DMA、UART PWM/调制、真实GIC153或接线验收，
`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：PL011独占设备poll就绪通知。`pl011_uart_dev`新增`poll`回调与
IRQ安全`pl011_uart_dev_signal`：已配置会话按读写权限报告`POLLOUT`/软件环
`POLLIN`，未配置或FAULT报告`POLLERR`，lower就绪失败锁存FAULT；每个独占设备
只接受一个waiter，等待中close/unregister拒绝，错误teardown保持原状态。
管理器RX通知在用户钩子后发送`POLLIN`或`POLLERR`，健康就绪查询只读RX环，
拒绝共享、board、RX故障和未启动RX。

独立设备与管理器模型新增10份poll/ready反向控制，均编译成功并被断言拒绝；
完整serial和video回归通过。真实BSP ARM64完整UART栈构建普通ELF/raw镜像和
强制poll API ELF，普通ELF实际包含`interface_poll`、
`pl011_uart_dev_signal`与`poll_notify`，强制ELF `nm -u`为空。普通ELF SHA-256
`85aef7a846e00d6f1e1a24c9ffc5b8a07d7f1c6daff8331631de4ca07be1814f`，raw镜像
`7670de34de724a7147c534005fe6b40e7387fd62eb8a5087975de5991b4efeb8`，强制ELF
`12fce1517c037e5b1370e9f2b9e991c1eec7a3bf8020e348daeb9348be485d43`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-poll-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-poll-20261222-reverse`。
仍未实现termios、阻塞read/write唤醒、行规则、TX IRQ/DMA、UART PWM/调制；
默认DTB未启用UART2..5，也无真实poll/串口节点验收，`hardware_verified=false`，
UART及全部20类硬件目标仍未完成。

2026-12-22：PL011独占设备有界阻塞读。设备注册时初始化read等待信号量；空读
在阻塞模式下释放互斥锁并按configured timeout睡眠，RX通知以单token提交唤醒，
唤醒后重新核对configured、fault与ready；`O_NONBLOCK`空读立即返回`EAGAIN`，
ready故障锁存FAULT，超时/中断/错误清零整段缓冲。仍有阻塞waiter时close、
unregister和recover_close拒绝拆除；信号量初始化失败不发布节点。
`pl011_uart_dev_signal`改为返回唤醒提交错误，管理器将失败传回RX IRQ owner。

设备和管理器新增12份阻塞读反向控制，均编译成功并被断言拒绝；完整serial
回归和真实BSP ARM64完整UART栈构建通过，普通ELF实际包含`wait_readable`与
`nxsem_tickwait`，强制API ELF `nm -u`为空。普通ELF SHA-256
`cbb5b4a3f5a0e103b3f8dfb96fc18cf72787cc3a989981bd2fa7fd06bef1f531`，raw镜像
`587ba564afc2d806f57f5a549a811dbd0dc7cbbc97c958fcce80448970c2f14f`，强制ELF
`1aae498951039de1a0e4a118b1cfe352e27f9f6ce7d074300d1ff097a0e0db82`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-20261222-reverse`。
本次只实现空读到有数据的有界阻塞；非空O_NONBLOCK、部分raw读、termios/VMIN/
VTIME、行规则、阻塞写、TX IRQ/DMA、UART PWM/调制和真机节点验收仍未完成，
`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：PL011原始模式termios与RX flush。设备支持TCGETS/TCSETS/
TCSETSW/TCSETSF/TCFLSH/TCDRN，默认termios为115200 8N1、CREAD|CLOCAL、
VMIN=1/VTIME=0、无行规则与流控；open不自动改硬件。仅接受可执行的原始配置，
支持对称CRTSCTS或零流控、数值速率Bxxx/BOTHER映射，保留配置timeout；
TCSETSW先drain，TCSETSF先discard再drain，flush/discard/配置失败锁存FAULT并
经显式恢复。PL011_RX新增临界区有界FIFO/软件环flush，失败保留软件环；RX与
管理器discard路径检查启动、IRQ和故障状态。

设备、RX、管理器及flush共15份反向控制编译后均被断言拒绝；完整serial回归
和真实BSP ARM64完整UART栈构建通过。普通ELF含实际ioctl/flush路径，强制ELF
链接tcgetattr/tcsetattr/tcdrain/tcflush且nm -u为空。普通ELF SHA-256
`246ac20b776f4603f0ba306d18849a6d0d78e664105d61f061d869220d2ff637`，raw镜像
`955d652db0d371e341d80d8c75371af88e0edca9d51a1ddf1c3e28e602b56fda`，强制ELF
`668a131400ab6734af36af78715b2e61648a591a7926ce0848be9a42ef6b3e1c`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-termios-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-termios-20261222-reverse`。
仍无行规则/信号/回显、可变VMIN/VTIME、5..7位/校验/停止位、独立输入输出速率、
软件流控、阻塞写、TX IRQ/DMA、UART PWM/调制或真机termios/收发验收，
`hardware_verified=false`，UART及全部20类硬件目标仍未完成。

2026-12-22：PL011 raw部分读取与VMIN/VTIME。读取改为逐字节lower读取和短读
返回：VMIN>0等待到阈值后尽量读取当前就绪字节；VMIN=0/VTIME=0无数据立即
返回0；VMIN=0/VTIME>0按deciseconds等待首字节；VMIN>0/VTIME>0在首字节后按
每个新字节重置字节间定时器；O_NONBLOCK返回当前可用字节或EAGAIN。配置timeout
保持为外层安全上限；无字节超时返回ETIMEDOUT，已读部分在超时/EINTR时返回计数。

短读、阈值、定时器tick、O_NONBLOCK、EINTR、外层安全边界、VMIN>length和termios
VMIN/VTIME回读均经模型断言；10份反向控制编译后被断言拒绝。完整serial回归和
真实BSP ARM64完整UART栈构建通过，普通ELF含实际read_raw_locked/定时路径，
强制API ELF无未解析符号。普通ELF SHA-256
`5633e6bb287b41a2907653a8a7f6a4bda76717168281e82bd702b11f8f488d36`，raw镜像
`1b6b5b86b6d86cb1de4072374d4037442116e85d12edbc2a3960529a09c239e3`，强制ELF
`0ee01be3f708b910ff88bbd29366328656548dd76fe49e050ae460a05e127be2`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-raw-read-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-raw-read-20261222-reverse`。
仍无阻塞写、行规则/信号/回显、5..7位/校验/停止位、独立速率、软件流控、TX IRQ/
DMA、UART PWM/调制或真机termios收发验收，`hardware_verified=false`，UART及
全部20类硬件目标仍未完成。

2026-12-22：PL011有界阻塞写与TX就绪。PL011核心新增只读TX/CTS就绪查询和
单字节非阻塞FIFO入口，背压返回EAGAIN且不锁存；完整polling write仍保留。
总线/板级每次查询或写字节都核对pin租约并传播core fault。字符设备逐字节写：
O_NONBLOCK返回部分计数或EAGAIN；阻塞模式释放互斥锁，在write等待信号量上
执行1-tick睡眠重试直到FIFO/CTS可写、外层timeout或EINTR；成功表示字节进入
FIFO，tcdrain/flush负责发送完成。当前没有TX IRQ事件源，不声称中断驱动发送。

核心、总线、管理器和设备共13份反向控制编译后被断言拒绝；完整serial/video
回归和真实BSP ARM64完整UART栈构建通过。普通ELF含实际write_raw_locked和TX
就绪/单字节路径，强制API ELF `nm -u`为空。普通ELF SHA-256
`29fa8d10ebafce737ee5415973c66e0f3395ca98f468943a2ce4fd56d4c067cb`，raw镜像
`498c1c9d710dd08d24e16914bc5a6403dba3c57811de73d397ed694e31c9dbc4`，强制ELF
`24bf9c5a3679f6159f50d69a24d6360b77f1ae48094bfe561738fc03e6335874`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-write-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-write-20261222-reverse`。
`poll` POLLOUT现查询真实TX/CTS就绪，但尚无TX IRQ唤醒，需依赖poll timeout重查。
仍无TX IRQ事件、DMA、行规则/信号/回显、5..7位/校验/停止位、软件流控、UART PWM/
调制或真机termios/收发验收，`hardware_verified=false`，全部20类目标仍未完成。

2026-12-22：PL011 TX IRQ事件唤醒。PL011_RX新增保持RX/RT位不变的TXIM掩码；
板级RX/共享GIC153 handler现同时接纳RX/RT和按需TXIM。tx_arm只在FIFO满时
启用TXIM并登记等待，FIFO未满或仅CTS阻塞时返回0交给上层有界重试；未授权
TX位视为故障。事件handler先关闭TXIM、清等待位，再调用IRQ安全TX通知；
quiesce/detach/recover_close同时清除RX/RT和TXIM并核对IMSC为零。

管理器复核pin/TX就绪后arm并幂等cancel；设备`pl011_uart_dev_tx_signal`唤醒
POLLOUT与write信号量。阻塞写FIFO满时改用事件唤醒，等待剩余配置期限；CTS
阻塞或无法形成TXIM事件时保留1-tick有界sleep-retry，唤醒后先cancel再重查。
14份反向控制编译后均被断言拒绝；完整serial/video回归和真实BSP ARM64栈
构建通过。普通ELF含TX mask/arm/handler/信号路径，强制API ELF `nm -u`为空。
普通ELF SHA-256
`0fd6a4481bf82d5c816b9f1ca4db346126e1ab80149d63e8ff3a8eed7ad11863`，raw镜像
`d810970cc7729dbae38be0c871b550a5b606b3359331172d77cefabcd72f3533`，强制ELF
`f8ee9d23cf838300c3a99911debbffad9b31e71b06bb61a984a66d6b6477812c`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-tx-irq-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-tx-irq-20261222-reverse`。
TX事件尚未在真实GIC153/FIFO上验收；CTS低仍用有界重试而非modem event；DMA、
行规则/信号/回显、5..7位/校验/停止位、软件流控、UART PWM/调制和真机收发仍
未完成，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：PL011 CTS modem-status事件唤醒。PL011_RX新增保持RX/TX/RT位的
CTSMIM掩码；共享GIC153 handler按需接纳TXIM|CTSMIM，事件先同时关闭两掩码、
写ICR清源并确认MIS无残留，再清等待位并调用IRQ安全TX通知；quiesce/cancel清理
两源。RX adapter在FIFO满时优先arm TXIM，在流控开启且FR.CTS为低时先清旧
CTSMIC再arm CTSMIM，其他不可形成事件的背压返回0交给上层有界重试。

CTS位保留、旧状态清除、流控分流、事件唤醒/关掩码、立即cancel和中断上下文
共7份反向控制编译后被断言拒绝；完整serial/video回归和真实BSP ARM64栈构建
通过。普通ELF含CTS mask/arm/handler路径，强制API ELF `nm -u`为空。普通ELF
SHA-256 `47269266b176f09bf44a560f0824bf45949fd5e62057d0f0cb863f8d375d1e09`，
raw镜像 `591a1633c729e4e03974f85628b8c65e8d2c8e9315c5ca4d6a5aa9813c6aa104`，
强制ELF `3eb334a9fc4dd936a27bd44e4d68fd3a428555e21f5de562f5b9d7fb50a1ed1b`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cts-irq-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cts-irq-20261222-reverse`。
尚未在真实CTS/RTS接线和GIC153上验收模数状态中断；DMA、行规则/信号/回显、
5..7位/校验/停止位、软件流控、UART PWM/调制及真机termios/收发仍未完成，
`hardware_verified=false`，全部20类硬件目标仍未完成。

DMA scatter-gather实现阶段（2026-12-25）：新增`bcm2835_dma_memcpy_sg()`，使用调用者连续32字节控制块建立内存到内存链表，第一块写入`DMA_ADDR`，末块设置完成中断；完整验证普通/Lite单块上限、DMA地址范围与回绕、源/目的段覆盖、目的段互斥、描述符与控制块重叠、通道忙状态，并处理所有源、目的及整组控制块缓存。轮询和已启用完成事件两条路径均受支持，成功失效全部目的段，错误或超时复位通道。DMA主机回归和9份反向控制通过；`--dma-test`新增三段80字节真机校验，ARM64镜像链接零未解析符号，SHA-256为`f48c8b7f4644c63f525f86347a3492770d12d9d219fba6e339d3fb80f71d7069`（`sinxos-init`）和`4d12b960bcafa997af902f445e3344b2860030d53a4ad2c8dcfafa59c0e3ef92`（`sinxos-rpi4b.img`）。本轮串口无输出、板卡网络不可达，尚未上板，真机多段传输、外设DREQ/SG、压力和在途停机仍为`hardware_verified=false`。



2026-12-22：PL011帧格式与termios映射。核心新增显式格式配置，支持5..8数据位、
无/偶/奇/stick校验、1/2停止位并精确映射WLEN/PEN/EPS/SPS/STP2；校验关闭时
拒绝odd/stick，原8N1 configure保留为包装。总线、板级和管理器透传格式配置，
自定义SET_CONFIG仍重置8N1。设备termios接受CS5..CS8、PARENB/PARODD/CSTOPB，
拒绝独立PARODD、缺失CREAD/CLOCAL及未知标志，保留零iflag/oflag/lflag和零/
对称CRTSCTS约束，TCGETS保留完整帧格式。

核心与设备新增10份反向控制，均编译后被断言拒绝；完整serial/video回归和真实
BSP ARM64栈构建通过，普通ELF含格式配置与termios解析路径，强制API ELF
`nm -u`为空。普通ELF SHA-256
`9aa3beaa7aacbfcd435c46faccafcc2ee7cd99eb528b976c108f52a5be077a7a`，raw镜像
`41392eb3b7c23f80d0e1d4e3a8b6a5399e4b3299d32d3dfc5e8ab96759e87775`，强制ELF
`73b660d3514c3cb65b64a1a26295a6c322993dd67ed027962118cdc0808e4147`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-framing-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-framing-20261222-reverse`。
尚未在真实PL011/接线对端验收5..7位、校验与停止位；SinxOS termios无CMSPAR，
break/软件流控/输入错误策略、DMA、canonical行规则、UART PWM/调制仍未完成，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：PL011 break发送与恢复。核心新增set_break，在当前LCR上设置/清除
BRK并检查漂移/读回；break期间TX单字节返回EAGAIN、完整write/flush返回EBUSY，
stop/restore/recover和失败路径先清BRK再停控制器。BSP与管理器透传并保持pin/
fault语义。字符设备支持TIOCSBRK/TIOCCBRK以及TCSBRK/TCSBRKP定时：0→400ms，
正值ms且≤60s；先drain，再释放互斥锁等待，write_waiter阻止close/重配，完成
后必须清break；超时正常完成，信号中断清break后返回错误，清break或硬件失败
锁存FAULT。

核心、设备和管理器新增11份反向控制，均编译后被断言拒绝；完整serial/video
回归和真实BSP ARM64栈构建通过，普通ELF含break路径，强制ELF链接`tcsendbreak`
且`nm -u`为空。普通ELF SHA-256
`bba162068a1b6d701b7ec8f57053becd5de3fd38913dfa0112a19c5ca501a42e`，raw镜像
`040bd1da82f9b64b6460d352d0cc4c5161336d812d98128a07b0941cece86735`，强制ELF
`e3801f568bb8728c2725cc68c9b9aed4a0186a69004200ba828e19f9f32db615`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-break-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-break-20261222-reverse`。
尚无真实线缆/对端break时长或接收端验收；收到的break仍按PL011错误位作为行错误，
IGNBRK/BRKINT等策略未实现；DMA、软件流控、canonical行规则、UART PWM/调制等
仍未完成，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：I²C字符节点与late-init注册组合。新增默认关闭的
`RASPI4B_I2C_NODE`和`RASPI4B_I2C_BOOT`，把已完成的单项BSC board
生命周期接到通用`I2C_DRIVER`并显式加入板级启动路径。node仅在board
完整ready后发布`/dev/i2cN`；注册失败立即回滚board，二次清理失败保留
node/board并返回`-EUCLEAN`。健康close先注销字符节点再释放MMIO/pin；
存在打开句柄或注销失败时保留全部资源。底层已故障但节点仍注册时，
recover_close也先注销再调用board恢复关闭，不重发事务。boot以调用者
显式给出的250..500MHz连续VPU父源契约为前提，按BSC0..6逐个尝试，
disabled节点跳过，其余错误逆序回滚；清理失败保留`mask`、`fault`与静态
组合。恢复清理逐个读取node/board状态，健康节点走close，仅实际故障
节点走recover_close。late-init位于firmware/CPRMAN和UART之后，不传输、
不扫描、不打开客户端、不启用DTB。

扩展`test_bsp_device.c`并新增`test_i2c_boot.c`，覆盖注册回滚、忙打开、
先注销后关闭、外部board故障恢复、disabled跳过、父源范围契约、部分失败
回滚、混合健康/故障清理、清理失败保留、正返回归一和状态错误传播。
7份node与12份boot反向源码全部编译成功并被断言拒绝；完整I²C回归与Pi 4B
配置依赖/隔离通过。启用`I2C_DRIVER`、`RASPI4B_I2C_NODE`、
`RASPI4B_I2C_BOOT`的真实BSP ARM64构建生成库、普通ELF、raw镜像及强制
十API ELF；map和反汇编确认`board_late_initialize`实际调用
`raspi4b_i2c_boot_start`并拉到node/board，普通与强制ELF的`nm -u`均为空。
关闭node/boot的基线镜像未编译或包含新入口。普通ELF SHA-256
`8fff029eacddc432e7803f444a1fb8a754d28e3194d30eec02bd428dd0360d2a`，raw镜像
`754b5c2aab93944a450ff0cd1d6c52a4a2c33c5acef404d9785ef306790e9b20`，强制ELF
`5f954b1830b3c5b7eaf3a41de84937a680fcc0c5bd57f51a749ee1279ecc936d`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-node-boot-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-node-boot-20261222-reverse`。
参考SD-root DTB（SHA-256
`d3b18f9dee8b220255203ad1b1ac52e73d6cfec261f80bfab8eb1cf6ed4b74d3`）中
`i2c0mux`及全部BSC节点为disabled，故启动组合在该DTB不会发布节点。
持续时钟保证、受控overlay/接线、DEL/电气、指定外设收发及失败恢复尚未
真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：SPI错误返回型字符上层。新增默认关闭的`SPI_DRIVER`，通过
`spi_master_s`的`transfer(master, spi_sequence_s)`回调注册
`/dev/spi0..99`，不桥接会丢失错误的void `spi_dev_s` exchange接口。
`SPIIOC_TRANSFER`在mutex和下层前校验1..16段、累计1..65535字节、
8位、mode0..3、非零频率、末尾deselect、delay/cmd/hwfeature、指针回绕
及TX/RX覆盖sequence/transfer描述符；下层负错误原样传播，违反契约的
正值归一为`-EIO`。打开引用、忙注销、mutex结果不确定后的FAULT隔离、
迟到open拒绝及VFS失败后的master/path quarantine沿用I²C字符层生命周期
但不共享对象状态。

`test_spi_dev.c`在可选字段ABI关闭/开启两种配置下直接链接真实
`drivers/spi/spi_dev.c`，覆盖路径、重复master/path、分配/mutex/VFS
注册失败、全部描述符边界、打开/关闭/unlock故障、两线程串行化、负错误
传播和正返回归一。18份反向实现都编译成功并被断言拒绝；完整SPI回归和
Pi 4B配置隔离通过，后者拒绝未启`SPI_EXCHANGE`的`SPI_DRIVER`。启用
`SPI_DRIVER`的真实BSP ARM64构建把`spi_dev.c`编译进驱动库一次；普通ELF
不链接字符入口且`nm -u`为空，强制保留`spi_register`/`spi_unregister`
的API ELF也无未解析符号。普通ELF SHA-256
`e52dcf9be49f937570f54b539c6502e574a43f7969935eb23eddf09b384ea815`，raw镜像
`56143d761947b70b088d50f73798b3e1be7c0fdd07f3c6d76636fb225deafd36`，强制ELF
`56e610a71c81da0e87073291b7e5f38505ddbc12aee951d16f5ea7cc1742314d`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-driver-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-driver-20261222-reverse`。
仍无BSP节点、boot调用、外设枚举或真实SPI传输，`hardware_verified=false`，
全部20类硬件目标仍未完成。

2026-12-22：SPI节点与late-init注册组合。新增默认关闭的
`RASPI4B_SPI_NODE`和`RASPI4B_SPI_BOOT`，把normal SPI board接到错误
返回型字符层。node只接受SPI0/3/4/5/6，使用显式250..500MHz父源契约，
并以`SPIDEV_USER((bus << 1) | cs)`为native CS分配稳定OS设备ID；
board ready后才发布`/dev/spiN`。字符传输直接委托`raspi4b_spi_bus_transfer`
并传播错误。注册失败关闭board，二次清理失败保留对象；忙打开或注销失败
不释放板级，健康close及外部故障recover_close都先注销字符节点。boot
逐个尝试FDT启用normal总线，明确跳过独立AUX SPI2；disabled节点跳过，
其他错误逆序回滚，清理失败保留`mask`/`fault`。恢复按每个node/board真实
fault分别选择close或recover_close。late-init位于firmware/CPRMAN、UART
和I²C之后，不传输、不探测、不扫描或修改DTB。

`test_spi_node.c`直接链接真实`spi_dev.c`、`raspi4b_spi_node.c`与可控
board/bus桩，覆盖总线/范围/设备ID、board ready门槛、字符注册、忙打开、
先注销后关闭、回滚、二次清理保留、外部故障恢复和传输委托；
`test_spi_boot.c`覆盖六条normal总线枚举、跳过SPI2、部分失败回滚、混合
健康/故障清理、关闭错误保留、正返回归一及状态错误传播。10份node与13份
boot反向控制全部编译成功并被断言拒绝；完整SPI回归与Pi 4B配置依赖/隔离
通过。启用`SPI_DRIVER`、`RASPI4B_SPI_NODE`、`RASPI4B_SPI_BOOT`的真实
BSP ARM64构建生成普通ELF/raw镜像及强制十API ELF；反汇编和map确认
`board_late_initialize → raspi4b_spi_boot_start → node → board → spi_register`，
普通与强制ELF的`nm -u`均为空；关闭node/boot的基线不编译或包含入口。
普通ELF SHA-256
`e946ecadced2a53086fee25fb6780478b54d25f10ce84983bc2d4cbeac6897e2`，raw镜像
`bf2ba8d75f3dd1ffcc6c98b698b27f3c2f318f853e742721f08a528dfda9b59b`，强制ELF
`76ca1a40e80333e640c3b322a960a4469ca1aed827cfd2ee4db45aa521f78b2f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-node-boot-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-node-boot-20261222-reverse`。
参考SD-root DTB的normal SPI0/3/4/5/6以及AUX SPI1/2节点均为disabled，
所以启动组合在该DTB不会发布节点。受控overlay、native-CS外设、持续时钟、
真实片选/时序/收发/恢复尚待验收，`hardware_verified=false`，全部20类硬件
目标仍未完成。

2026-12-22：AUX SPI1字符节点与序列适配器。新增默认关闭的
`RASPI4B_AUX_SPI_NODE`，把真实AUX board接到错误返回型`SPI_DRIVER`并
发布`/dev/spi1`。连续VPU范围、隐藏GPIO-CS输出latch的known/value掩码及
`select_timing`回调必须由调用者提供，节点不从频率或输入电平猜值，也不
创建自动boot；设备ID为与normal SPI不冲突的
`SPIDEV_USER(0x100 | (bus << 5) | cs)`，只匹配资源device_mask中实际启用项。

节点在首个MMIO前校验1..16段、累计65535字节、8位、mode0/2、设备模式/
频率和末尾deselect，拒绝覆盖节点/sequence/transfer描述符的缓冲区。它为
请求分配有界TX/RX暂存，先快照全部TX，再按deselect拆成连续GPIO-CS组
调用`raspi4b_aux_spi_bus_transfer`；总期限100ms，时钟倒退立即失败。
失败只回填已经完整收到的RX前缀，不执行后续组，也不重试或重放。bus/
timing/CS故障和恢复资源由AUX board/bus保留；字符close先注销，外部故障
recover_close也先注销，再恢复关闭board。

`test_aux_spi_node.c`在可选SPI字段ABI关闭/开启两套配置下直接链接真实
`spi_dev.c`、`raspi4b_aux_spi_node.c`及可控AUX board/bus桩，覆盖显式
VPU/latch/timing、设备ID/mode/frequency、双组拆分、全量TX快照、成功RX、
部分接收错误前缀、总期限、时钟倒退、分配失败、忙打开、回滚、清理保留、
外部故障恢复和状态。20份反向实现全部编译成功并被断言拒绝；完整SPI回归
和Pi 4B配置隔离通过。启用该节点的BSP ARM64构建把`raspi4b_aux_spi_node.c`
编译进库一次；普通镜像因无自动boot或调用者而不链接节点入口且`nm -u`
为空，强制保留节点四API的ELF纳入节点、AUX bus transfer和`spi_register`，
`nm -u`也为空。普通ELF SHA-256
`5f2aa7d52303209b5ae76a8d9c932bf0180aab2b1c881d8bd535efea8d14ca0d`，raw镜像
`1a3d556fe988280da6cefeed1cbede2c0da0aa1ffdff5b4d20b86e3cb8a8d975`，强制ELF
`a16200602a112648bcc14010850e2019df06e3d07fd51c736f36efb6be175b7f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-node-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-node-20261222-reverse`。
参考DTB的AUX SPI1/2仍disabled，且尚无真实latch/timing授权、GPIO-CS外设、
片选波形或收发恢复验收，`hardware_verified=false`，全部20类硬件目标仍未
完成。

2026-12-22：I²C0 mux显式通道支持。新增`raspi4b_i2c0mux_resources`，只
接受Pi 4B `/soc/i2c0mux`、启用的直接BSC0父节点、两个唯一子reg0/1及
精确`i2c0\0i2c_csi_dsi`状态名。mux必须为`i2c-mux-pinctrl`，1个
address-cell/0个size-cell，`i2c-parent`必须指回直接BSC0；两套named
pinctrl状态都验证pin group结构，仅对显式选择通道做冲突检查，并排除
同一物理BSC0和mux包装节点，避免互斥状态自我冲突。channel0为GPIO0/1
ALT4，channel1为GPIO44/45 ALT5。

`raspi4b_i2c_board_initialize_mux`和`raspi4b_i2c_node_initialize_mux`
要求显式channel0/1；物理bus仍为BSC0并发布`/dev/i2c0`，不按Linux别名、
当前引脚电平或两状态并存猜选路，也不自动boot。board状态报告`muxed`，
node保留mux/channel状态并在注册失败、忙打开、关闭及恢复时遵循既有
先注销后释放顺序。直接BSC0节点与已启用mux并存会被冲突检查拒绝。

扩展I2C fixture和测试后资源用例由57增至79；board测试覆盖muxed配置、
两通道资源/pin/状态，node测试覆盖显式通道与回滚恢复。10份mux资源、
4份board和4份node等共18份反向控制全部编译成功并被断言拒绝；完整
I²C回归与配置隔离通过。启用现有I²C节点/启动组合的BSP ARM64构建包含
三个mux入口，普通镜像与强制保留三个API的ELF均`nm -u`为空。普通ELF
SHA-256
`e4274dc49efa490509c93c98d32998142d9339cabf302d414a020ccad393fa4f`，raw镜像
`4627b5d04c49b751cff89e191c8dddc4444d7e8ddd213ef12a1c97af642caf18`，强制ELF
`9422d9dacb2c9a90c1756d6d74f95285b6b947a2d47aa165a48c420e5494004b`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c0mux-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c0mux-20261222-reverse`。
参考SD-root DTB的mux仍为disabled，尚无受控overlay、真实通道切换上电
时序、GPIO44/45外部接线、DEL/波形或指定外设收发验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：GPIO字符上层`DEV_GPIO`。该默认关闭模块将既有`gpio_dev_s`
与`GPIOC_*`接口发布为`/dev/gpio0..99`或合法`/dev/NAME`，支持输入浮空/
上拉/下拉、普通输出和开漏输出的`GPIOC_READ`、`GPIOC_WRITE`、
`GPIOC_PINTYPE`、`GPIOC_SETPINTYPE`。当前没有启用signal/poll宿，
`GPIOC_REGISTER/UNREGISTER`明确返回ENOTSUP，中断/wakeup pin类型也拒绝，
不会把无投递路径伪装成GPIO中断支持。

下层回调返回错误，正返回归一为`-EIO`；输入写、空指针、非法写值、缺失
write回调、未知命令被拒绝。每个节点有mutex串行化ioctl/打开/注销，忙
打开不注销；mutex错误锁存FAULT并阻止后续业务，VFS失败保留并quarantine
旧设备与路径。此层不申领pin、不修改复用/方向/上下拉，也不自动选择Pi 4B
排针；后续BSP节点必须显式取得pinctrl lease并保存已知原输出latch。

`test_gpio_dev.c`覆盖路径、重复设备/路径、分配与VFS失败、读写/pin type、
参数边界、下层正负返回、mutex故障、打开引用、unregister重试和VFS
quarantine。17份反向控制全部编译成功并被断言拒绝；完整GPIO回归、Pi 4B
配置隔离及启用`DEV_GPIO`的真实BSP ARM64构建通过，普通镜像无GPIO字符
入口且`nm -u`为空，强制四注册/注销API ELF也无未解析符号。普通ELF
SHA-256
`94285264f0b285af01e13e80c2bba3ac5ff8074d6e92e6040de4574616da4c19`，raw镜像
`1b0b5afee95c310d457e1228932aaf93815922e80e28678de7eacf3654665dd8`，强制ELF
`f6ae8f1407a59bd1c0fb1028b043f5e7ac9a646e8e6e26d3f5122817ebabf855`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dev-gpio-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dev-gpio-20261222-reverse`。
尚无Pi 4B pin节点、pinctrl申领/方向/上下拉/原latch恢复、真实GPIO读写、
中断信号或应用验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：Pi 4B显式单pin GPIO节点。新增默认关闭的
`RASPI4B_GPIO_NODE`，把调用者选择的GPIO2..27通过`DEV_GPIO`发布为
`/dev/gpioN`（N为pin号）。初始化启用受限板级pinctrl写入，读取原
mux/pull后仅接纳INPUT或OUTPUT；调用者必须给出隐藏输出latch的known/value
断言，原pin为OUTPUT却无法确认latch时直接拒绝。ALT外设pin、范围外pin、
开漏和中断/wakeup类型均不接受。

节点用`bcm2711_pinctrl_acquire`保存原始状态，支持输入浮空/上拉/下拉、
推挽输出、GPIOC读写及输入输出切换。每次读取先做完整lease check，输出
通过原子`pinctrl_output`写后核对并记住值供下次切回输出；切类型重新
apply同一lease。关闭先注销字符节点，忙打开或注销失败不触碰pin；之后
恢复原mux/pull/latch并release。初始化apply/register失败、关闭restore/
release失败均按既有规则保留对象，recover_close只重试恢复关闭，不重放
用户操作。API不自动boot、不选择pin、不探测电气条件。

`test_gpio_node.c`直接链接真实`gpio_dev.c`与节点，结合可控pinctrl/lease
模型覆盖输入上下拉、输出读写、类型切换、未知原latch/ALT/开漏/中断/
越界拒绝、每访问lease复核、外部漂移FAULT、先注销后restore/release和
初始化/恢复失败。18份反向控制全部编译成功并被断言拒绝；完整GPIO回归、
Pi 4B配置隔离及启用节点配置的BSP ARM64构建通过。普通镜像不自动导出
pin且`nm -u`为空，强制四节点API ELF同时纳入真实`gpio_dev`、GPIO node
与pinctrl acquire/release且无未解析符号。普通ELF SHA-256
`5f94195d1dbd15ee3fa146c31cd2275f1c33ab428bb8b9c191b0fb9690a21605`，raw镜像
`f0eef624a9b7cca36aef4aa9778cb635c4359aeae7447399d08d485ebafa21e3`，强制ELF
`7a7f242fabcee0347f12241a444545ea529573cbbb8e13a5dce91f23b603cfca`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-raspi4b-gpio-node-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-raspi4b-gpio-node-20261222-reverse`。
尚无真实排针接线、逻辑分析仪/电平、GPIO中断事件、开漏实现或长期并发
验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：PL011 modem状态与手动RTS。核心新增`pl011_uart_modem_status`
与`pl011_uart_set_rts`：每次操作核对完整寄存器快照，查询从`FR.CTS`读取真实
输入并报告手动RTS；自动`RTSEn`接管输出时`rts_known=false`且隐藏缓存RTS。
手动写入只改变`UARTCR.RTS`（bit 11；1使拉低有效的nUART RTS生效），核对
漂移、写后读回并更新缓存；自动硬件流控运行时返回EBUSY。读故障、写入失败
或读回失败按既有传输失败策略停机清FIFO并锁存FAULT，漂移锁存FAULT等待
显式恢复，不重放数据。

总线只在DTB启用的四针TX/RX/CTS/RTS路线提供状态与手动RTS，并先检查完整
pin租约；两针路线对查询和写入都返回ENOTSUP。板级与UART管理器桥接保留
故障并将正返回归一为EIO。字符设备新增`TIOCMGET`、`TIOCMSET`、`TIOCMBIC`
和`TIOCMBIS`：只报告/控制CTS与手动RTS，自动流控下TIOCMGET只报告CTS，
TIOCMSET/BIC/BIS拒绝除TIOCM_RTS外的位。未配置返回EAGAIN，FAULT返回
EUCLEAN；缺回调、ENOTSUP和EBUSY不锁存设备故障，其余下层错误锁存。

`tests/serial/test_pl011_uart.c`、`test_uart_bus.c`、
`test_uart_board_device.c`、`test_pl011_uart_dev.c`和`test_uart_manager.c`
覆盖CTS高低、自动RTS隐藏、手动RTS置位/清除/幂等、寄存器漂移、pin租约、
读写/读回/清理失败、两针拒绝、非法modem位、回绕/重叠指针、未配置/FAULT、
EBUSY/ENOTSUP/硬件错误分类及manager桥接。30份反向控制全部编译成功并被断言
拒绝；完整`tests/serial/run_tests.sh`、`tests/video/run_tests.sh`和Pi 4B
配置隔离通过。启用manager boot的真实BSP ARM64普通ELF包含核心、总线、
板级与manager桥接链，`g_bridge_ops`偏移0x48/0x50分别解析为
`bridge_modem_status`/`bridge_set_rts`；普通与强制modem API ELF的`nm -u`
均为空，`compile_commands.json`的892条记录对应892个唯一源文件。普通ELF
SHA-256 `34f120cff74d1abb131f998722db33e56e4cf8d31cf43d46b5eb68a22df312e6`，
raw镜像
`44307ed6e0e0a03098eff65d23d8b57b47a915598e48b94778f3eb6d14e577f3`，强制ELF
`0d720d7959fabb2b5013a455650820e25dab3a9bd0f05a3c7f27b1e806207551`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-20261222-reverse`。
尚无真实四针接线、CTS/RTS电平/波形、自动流控对端或掉线恢复验收；Pi 4B
UART没有DTR/DSR/DCD/RI，软件流控、canonical/回显/信号、DMA、UART PWM/
调制及真实启用UART2..5的DTB仍未完成，`hardware_verified=false`，全部20类
硬件目标仍未完成。

2026-12-22：GPIO中断信号与节点IRQ组合。`DEV_GPIO_NSIGNALS`默认4槽、可配
0..8；`GPIOC_REGISTER`只接纳当前中断pin类型、下层attach/enable回调及1..63
信号，按调用PID保存槽，同PID更新信号号、槽满返回ENOSPC。首槽先attach再
enable，末槽先disable再清回调，最后一个打开句柄关闭时清除全部槽；有活动
注册时拒绝改动pin type。ISR回调只递增`int_count`并用`SI_QUEUE`向各PID
发送带pin号的信号，不在IRQ内执行用户代码；下层失败传播，清理不确定保留
FAULT，0槽编译保持REGISTER/UNREGISTER返回ENOTSUP。

默认关闭的`RASPI4B_GPIO_NODE_IRQ`允许显式GPIO节点绑定到同一GPIO控制器、
已初始化且健康、调用者拥有的`raspi4b_gpio_irq_s`。节点新增上升/下降/双边沿
输入类型，拒绝水平、wakeup、通用不确定触发、开漏和ALT。每次使能先复核
pinctrl lease，再经板级路由attach并启用共享bank；关闭、注销和失败路径
按disable→detach→restore→release撤销本pin回调，不关闭调用者IRQ路由。

`test_gpio_dev.c`以0槽/4槽两种编译，`test_gpio_node.c`以无路由/IRQ路由两种
编译，覆盖信号范围、PID隔离、容量、attach/enable顺序、关闭清理、
SI_QUEUE/pin值、owner健康与控制器匹配、触发映射、lease漂移、错误锁存和
真实信号上层经节点到IRQ路由的桥接。39份反向控制全部编译成功并被断言
拒绝；完整`tests/gpio/run_tests.sh`和Pi 4B配置隔离通过。启用IRQ链路与
信号配置的真实BSP ARM64构建编入895个唯一源文件；普通镜像无自动入口，
强制23符号API ELF保留真实`gpio_dev`、GPIO节点、板级IRQ owner、BCM2711
IRQ核心及`nxsig_notification`调用链，两ELF的`nm -u`均为空。普通ELF
SHA-256 `3571c837dfb423cca0d87133668c4ceb656f9470f1e2b017c5f0eb9f2824ce6c`，
raw镜像
`3f9d3522a40adb90500e753b527f1857713c577f8684e6195c66404790403ef0`，强制ELF
`370bbfdd94d9691da7a81450dcf1c5a694a47e64b8b173faec495da25ef199d2`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-signal-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-signal-20261222-reverse`。
尚无真实排针接线/电平、GIC145/146边沿中断、任务信号实机投递或长期并发
验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：GPIO IRQ运行时板级绑定。新增
`raspi4b_gpio_irq_initialize_board`，从当前运行时FDT和唯一BSP GPIO provider
取得映射：若全局provider尚未建立，调用`raspi4b_gpio_initialize`；已有
provider时直接复用，绝不重新初始化已有owner。随后用
`raspi4b_gpio_irq_mmio_io`安装有界直接MMIO，将FDT、GPIO指针、基址、原始
映射长度和IO传给既有`raspi4b_gpio_irq_initialize`，由其继续核对资源/窗口、
保存触发快照并安装独占GIC145/146 handler。入口不选择或claim pin、不启用
borrowed GIC线，也不关闭或恢复调用者拥有的路由。

`test_gpio_irq_board_bind.c`用可控FDT、GPIO provider和MMIO桩覆盖空/重复
owner、首次初始化及错误、已有provider复用、缺失provider、MMIO失败、完整
config字段透传与初始化错误传播。13份反向控制全部编译成功并被断言拒绝；
完整`tests/gpio/run_tests.sh`与配置隔离通过。启用GPIO IRQ链路的真实BSP
ARM64构建编入896个唯一源文件；普通镜像无新增入口，强制16符号API ELF保留
当前FDT→GPIO provider→有界MMIO→IRQ owner→显式GPIO节点的调用链，两ELF的
`nm -u`均为空。普通ELF SHA-256
`e80aca7ad1a72b69298ec6025f0327518d8178800a224d36ff872ac1cfd230ea`，raw镜像
`cadfc5506198b412fdef375c74b5f24ca74ef04983a9e2ff341cf7d3ed4bf276`，强制ELF
`4455bc2c19cce7dafb063e85f3b079ada58a843d8366ec60975d206830f2860f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-bind-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-bind-20261222-reverse`。
尚无真实排针接线、GIC145/146边沿中断、任务信号实机投递或长期并发验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 固件时钟实测与受控改频：`firmware_clock_get_measured_rate`增加
`GET_CLOCK_MEASURED`（0x30047）查询，严格核对ID回显、两字响应和非零结果；
它提供钳制/限速后的瞬时观测，不承诺未来稳定。`firmware_clock_set_rate`先用
原有五次limits查询核对目标位于广告范围，再向`SET_CLOCK_RATE`（0x38002）
提交ID与频率，并要求非零SET回显、后续`GET_CLOCK_RATE`一致及最终范围有效。
固件合法钳制时返回实际配置值；SET响应畸形/ID错误/零值或写后读回失败
返回`-EUCLEAN`、回显不一致
返回`-EAGAIN`、越界返回`-ERANGE`，失败不发布输出。该入口无自动回滚、无
持续时钟租约，也不保护共享时钟并发；调用者必须独占、串行化目标ID并保存
原频率与恢复策略。

板级`raspi4b_clock_firmware_measured`/`_set_rate`只使用运行时DTB已验证的
mailbox，未初始化返回`-ENODEV`，CPRMAN共享状态FAULT时返回`-EUCLEAN`。
`test_firmware_clock`新增34组模型，`test_board`覆盖未初始化、FAULT、实测和
SET确认；16份反向控制全部编译成功并被断言拒绝，完整clock回归和Pi 4B配置
隔离通过。ARM64普通ELF在boot/selftest/observe路径没有改频调用；强制四个
新API的ELF保留实测、setter和板级包装器调用链，普通与强制ELF的`nm -u`
均为空。尚无真实固件改频、钳制/热保护、CPU或GPU频率切换及共享时钟并发
验收；固件频率接口仍未接入DVFS、GPU/V3D或视频编解码策略，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 PL011 modem变化等待与计数：`pl011_rx`新增临界区计数的
`pl011_rx_counters`，分别捕获正常接收字节、DR帧/校验/break/过收错误和软件
环溢出；`TIOCGICOUNT`以Linux兼容布局返回，发送计数统计字符层成功写入FIFO
的字节，32位值在ioctl边界饱和INT_MAX。板级RX把TX背压和modem等待拆成独立
所有者：modem arm在临界区清旧pending、取CTS基线、开CTSMIM并复读FR，窗口
内翻转返回立即重试；两者共享CTSMIM时事件分别通知，任一方disarm不破坏
另一方掩码，quiesce统一撤销。CTS状态采样与ISR计数串行化，接收计数跨停止/
重启累计，整组关闭才释放。

字符设备新增独立modem信号量，`TIOCMIWAIT`只接受CTS，按configured timeout
有界等待，覆盖即时快照变化、超时边界复核、EINTR、取消失败和另一等待者
隔离；`TIOCGICOUNT`校验输出边界、未配置/FAULT/缺回调和饱和。Pi 4B四针
路线只有CTS，dsr/rng/dcd保持0；软件流控、DTR/DSR/DCD/RI、canonical/信号、
DMA及UART PWM/调制仍未完成。

`tests/serial/run_tests.sh`覆盖PL011核心、共享GIC153、设备字符层、管理器
及boot回归；`tests/video/run_tests.sh`和Pi 4B配置隔离通过。34份反向控制
均编译成功并被断言拒绝。启用UART管理器boot的真实BSP ARM64配置编入897个
唯一源文件；普通ELF实际保留`g_bridge_ops`、`bridge_modem_wait/cancel/
counters`、`raspi4b_uart_rx_modem_arm/disarm`、`pl011_rx_counters`、
`TIOCMIWAIT`与`TIOCGICOUNT`路径，`nm -u`为空；强制6个新API的独立ELF
也无未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-wait-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-wait-20261222-reverse`。
尚未执行真实四针握手、GIC153 CTS边沿、快速连续翻转或长时间并发等待验收；
两次采样之间可能合并快速翻转，不能把模型/链接结果当作真机完成，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22：GPIO显式shell会话。新增默认关闭的`RASPI4B_GPIO_CLI`并注册
`gpio status|open|close|recover`。open显式接受GPIO2..27、模式及可选原隐藏
latch断言，支持float/up/down、output-low/output-high及rising/falling/both；
输出模式必须给出latch断言，输入或边沿模式在原pin为OUTPUT时也须给出。
启用`RASPI4B_GPIO_NODE_IRQ`时边沿模式先创建并绑定板级IRQ owner，再创建
节点；节点初始化失败且未保留对象时立即关闭新路由，清理失败保留供recover。
close按节点→IRQ路由关闭，recover按同序显式恢复；任一步失败保留剩余状态
供重试。命令不在boot阶段选pin、claim pin或创建节点，用户仍需打开
`/dev/gpioN`执行读写、poll和GPIOC_REGISTER信号注册。

`test_gpio_shell.c`以启用/关闭IRQ路由两种编译覆盖命令参数、pin边界、全部
模式与latch映射、重复打开、只读状态、IRQ先建后节点、失败回滚/保留、close/
recover顺序及错误传播。23份反向控制全部编译成功并被断言拒绝；完整
`tests/gpio/run_tests.sh`与Pi 4B配置隔离通过。真实BSP ARM64启用CLI后编入
897个唯一源文件；普通镜像实际链接并注册`g_raspi4b_gpio_command`，保留
命令→节点→IRQ provider→信号分发调用链；强制19符号API ELF与普通ELF的
`nm -u`均为空。普通ELF SHA-256
`c5bfde66915b4a57eea5d0d60a5fbab83f12becd026253817b5d697001faa814`，raw镜像
`1d88b392097b1ae0b7745149683d70f12e2671aad61eeb449f433a385871518d`，强制ELF
`f1452d57e08819e8db10b705840fd13ddbddce9fff0d2f9582ec4cf5f3137b85`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-20261222-reverse`。
尚无真实排针接线、GIC145/146边沿中断、任务信号实机投递或长期并发验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 热保护到CPU频率适配：`raspi4b_thermal_guard`增加可选action
回调。回调只在entered normal/warning/critical/fault转换时于临界区外执行，
等待、采样与采样失败不触发；每次执行结果写入last_action_error，负值累计
action_failures，guard继续采样而不会吞掉下级硬件故障。默认关闭的
`RASPI4B_THERMAL_FREQUENCY`把normal、warning分别映射到CPU同档，把critical和
传感器持续FAULT映射到CPU critical；其余动作不改频。CPU执行器返回错误时
原样传播，guard保留失败计数，CPU控制器/会话保留FAULT，恢复仍需显式
recover_close并核对原频率。

`test_guard`覆盖动作触发边界、错误记录与继续采样，`test_thermal_frequency`
覆盖四档映射、非转换动作忽略和EUCLEAN传播；9份反向控制全部编译成功并被
断言拒绝，完整thermal回归、Pi 4B配置隔离及启用composite Kconfig的ARM64
构建通过，编入909个唯一源文件，普通ELF无自动guard/CPU改频调用，普通与
强制API ELF均无未解析符号。尚无真实升温降频、电压/功耗、
冷却器或长期稳定性验收；该适配器不由boot自动安装，也没有自动启动CPU
频率会话的策略，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 热频率组合策略：`raspi4b_thermal_frequency_s`将CPU频率控制器与热
guard组合为一个生命周期。initialize只绑定；start先取得并保存原CPU频率再
启动worker，确保首次动作前执行器就绪；guard启动失败时先恢复worker状态并
回滚CPU，任何回滚失败保留FAULT。stop先停止guard再恢复CPU；recover先处理
worker故障或正常停止，再按CPU状态选择健康恢复或FAULT恢复，全部成功才清除
组合状态，避免监控回调与时钟释放竞态。

默认关闭的`RASPI4B_THERMAL_FREQUENCY_BOOT`在late init以固定1.5GHz/
1GHz/600MHz和80/75/85/80°C阈值启动该组合；原频率不在600..1500MHz、CPU
取得失败或guard启动失败均返回错误而不伪造降频成功。该选项与guard-only
boot互斥，不包含电压、风扇或冷却器控制。新增11份反向控制全部编译成功
并被断言拒绝；完整thermal回归、配置隔离及启用BOOT的ARM64镜像通过，普通
ELF实际保留boardinit→组合策略→guard/CPU调用链，编入909个唯一源文件，
普通与强制API ELF均无未解析符号。尚无真实升温降频、电压/功耗、冷却器或
长期验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 固件时钟会话与CPU频率执行器：`firmware_clock_session`为每个
固件clock ID登记互斥所有权。initialize不访问硬件；acquire只读核对固件
limits，要求调用者范围和当前频率都合法后保存原频率；set只提交范围内目标，
确认实际值仍在会话范围，所有写入/确认错误锁存FAULT且不发布新值；release
恢复精确原值，recover_close只在FAULT下重试恢复，成功才释放所有权，失败
保留会话且不重放旧请求。

默认关闭的`RASPI4B_CPU_FREQUENCY`在该会话上独占ARM clock，配置
original/normal/warning/critical档位。start只保存原频率不改频；warning或
critical的实际确认频率若高于目标即锁存FAULT，original要求精确原值；
stop/recover必须恢复原频率。控制器与底层会话各自保留FAULT，因此“写入失败”
与“固件已写入但安全边界不满足”分别走正确的recover_close路径。没有boot
调用、自动温度策略、电压调节或功耗预算。

`test_firmware_clock_session`与`test_cpu_frequency`覆盖上述成功、钳制、危险
钳制、范围、所有权、并发状态、恢复失败和重新acquire；18份反向控制全部
编译成功并被断言拒绝。完整clock回归、Pi 4B配置隔离及启用新Kconfig的
ARM64构建通过，编入898个唯一源文件；普通ELF没有自动CPU改频调用，强制
15个新API ELF与普通ELF的`nm -u`均为空。尚无真实CPU频率切换、电压/功耗、
热保护联调或长期稳定性验收，固件时钟会话也尚未接入GPU/V3D、视频时钟或
自动热控策略，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-22 四核 spin-table 启动与 SMP 自检（QEMU 验证，真机尚未验收）：
默认 CLI 仍保持单核，新增 `--smp` 四核构建和 `--smp-test` 自检入口。
Pi 4B 运行时 DTB 的 `cpu@0..cpu@3` 释放地址为 `0xd8/e0/e8/f0`；次级 CPU1..3
在进入 C 代码前读取自己的 spin-table 槽位，只有值与 `__start` 一致才继续。
这既兼容真机固件先停放、后按槽位跳转的流程，也覆盖 QEMU 把四个 CPU 同时
放到内核入口的行为。释放路径在写入目标地址后执行缓存清理和内存屏障，再
发出 `SEV`；ARM64 公共启动代码还修正了 SMP 空闲栈初始化把栈底当栈顶的问题，
避免 CPU0..3 的栈向下增长时相互覆盖，并让 CPU 启动错误向调用者传播。

Pi 4B 构建门禁要求 `ARCH_HAVE_MULTICPU`、`ARCH_HAVE_TESTSET`、`SPINLOCK`、
`IRQCOUNT`、调度默认值和 2..4 个 CPU，明确拒绝 PSCI。槽位计算单测覆盖
CPU1..3 精确地址、CPU0/越界、输出指针、配置上限、对齐和地址溢出；
两份源码突变反向控制都编译成功并被断言拒绝。

`--qemu --smp-test` 链接真实 ARM64 启动、调度器、GICv2、Generic Timer 和
互斥锁实现。四核任务按 CPU0..3 绑核，全部同时到达屏障后才进入定时休眠，
每核在 20 ms 休眠后返回并共同完成 80,000 次 `spin_lock_irqsave` 计数；
随后显式向 CPU0..3 发送四次 `nxsched_smp_call`，GIC SGI 回调实际在四核各
执行一次。QEMU 输出
`SMPTEST PASS cpus=0x0000000f arrived=4 counter=80000 iterations=20000 ipi_calls=4 ipi_mask=0x0000000f error=0`，
`tests/test_rpi4b_smp.sh` 再执行软件重启并核对第二轮相同输出、两次 shell
就绪和两次 `uptime`。`--smp` 正常镜像在 QEMU 完成完整 shell 冒烟；真机
配置（非 QEMU heap）也已构建并链接，两个 ARM64 ELF 均无未解析符号。

证据构建编入 847 个唯一源文件，普通 ELF SHA-256 为
`578ba31a56e2531cdb269f8ec6bddaf5ee15394f6f50a3d022f48a23a82e2da4`，
raw 镜像 SHA-256 为
`98c4dcf49a8d3da1b76b5acec46cddbb1bef7c6440442f197b0ef7f162ef595b`。
完整配置、对象、ELF、镜像、map、`compile_commands.json` 和运行日志归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-qemu-smp-20261222-arm64`。
这些结果证明当前软件路径和 QEMU 四核行为，不证明树莓派 4B 真机多核启动、
真实固件交接、真实缓存/MMU 并发、GIC/定时器压力、CPU 热插拔或保护模式；
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 ARM PMUv3 周期与单事件计数（主机与 QEMU 验证，真机尚未验收）：
新增默认关闭的 `ARM64_PMU`，提供按 CPU 绑定的显式周期计数或单事件计数
会话。probe 读取 `ID_AA64DFR0_EL1.PMUVer`、`PMCR_EL0`、`PMCEID0_EL0` 和
`PMCEID1_EL0`。周期 start 先保存 `PMCR_EL0`、`PMCNTENSET_EL0`、
`PMCCFILTR_EL0` 和 `PMCCNTR_EL0`，再禁用、归零并启用周期计数器；读返回
原始 64 位计数。事件 start 先用 `PMCEID0/1` 校验公共事件号，再保存
`PMSELR_EL0`、所选槽位的 `PMXEVTYPER_EL0`/`PMXEVCNTR_EL0`、计数使能、
`PMCR_EL0` 和该槽位的 `PMOVSCLR_EL0` 溢出位，随后清除旧溢出并写入事件、
初值、运行位与该槽位使能。事件 read 先读取计数再读取 `PMOVSCLR`，同时
返回原始计数和该槽位的轮询溢出标志，避免在两次读取之间跨越溢出而漏报；
stop 通过 `PMOVSCLR`/`PMOVSSET` 恢复原溢出状态及全部原寄存器值。
周期与事件会话互斥，每个 CPU 对象只能在其所属 CPU 上使用。

start/stop/read 的任一写入或读取失败保留原始错误并尝试回滚，回滚失败则
锁存 FAULT，拒绝继续操作或伪造成功，由 `armv8_pmu_recover_close` 在同一
CPU 上显式恢复。对象拒绝跨 CPU 使用，因此四核各自拥有独立上下文。

Pi 4B 新增默认关闭的 `RASPI4B_PMU` 只读 DTB 校验，要求精确的
`/arm-pmu`、Cortex-A72 PMUv3 compatible、四个 `48..51` GIC 中断描述、
四个按顺序对应的 CPU affinity 和无 MMIO `reg`；校验失败不修改输出。
`RASPI4B_PMU_SELFTEST`/`--pmu-test` 在运行时 DTB 上验证后在每个已配置 CPU
执行探测、短循环周期计数和恢复，再测量 CPU cycles 公共事件并把一个事件
槽位推到接近溢出，确认 `PMOVSCLR` 报告溢出后恢复原状态。单核 QEMU 输出
`PMUTEST PASS cpus=0x00000001 configured=1 version=1 counters=7 implementer=0x41 ... min_events=536497 max_events=536497 overflows=1 error=0`；
四核 QEMU 输出对应 `cpus=0x0000000f configured=4` 且四核各观察到一次溢出。
QEMU 当前报告 PMUv1 和 7 个事件计数器；驱动接受 1..3 版并记录实际字段，
不把 QEMU 数值冒充 Cortex-A72 真机 PMUv3 几何。

主机测试以可控寄存器后端覆盖参数/状态错误、跨 CPU 拒绝、周期与事件
寄存器保留和恢复、事件能力准入、单事件读写、溢出读取与恢复、启动单次写
失败后回滚、回滚持续失败、停止写/读失败后显式恢复、失败不发布输出和版本
拒绝；DTB 测试以夹具及当前 Pi 4B DTB 核对资源并拒绝错误
compatible、disabled、`reg`、中断数量/标志/编号和 affinity 长度/重复/错误
节点。六份源码突变（丢失 PMCR 原值、不恢复周期计数、不恢复事件类型、
丢失溢出状态、错误映射 `PMCEID1`、放宽中断检查）均编译成功并由断言拒绝。

证据构建编入 850 个唯一源文件，QEMU 普通 ELF SHA-256 为
`ee8028076a2d6ce84dcd4e5320f042ece7859cc8956ff9c4f9be0dfee084d2df`，
raw 镜像为
`e3b73a387766ae0411a375f7129c0b99a163c88a8df7a705a4590dcc75b82bb6`；
真机配置 `--pmu-test` ELF SHA-256 为
`638042c6650714722a700790e5822830efec38facfc5dc7380883ec1f2ac95fa`，
raw 镜像为
`f30c8710d0cf5e37c58a10e41ed362c5f8d4c581ddeedf03f9cb0407707cf322`，
两个 ELF 的 `nm -u` 均为空。完整配置、对象、ELF、镜像、map、编译数据库与
运行日志归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-20261222-arm64`。
本阶段支持一个已实现公共事件槽位和轮询溢出，不启用溢出中断、同时多事件、
事件过滤器、EL0 用户访问或 OS perf 事件接口。真机周期/事件计数频率、原
寄存器影响、溢出与中断投递、事件过滤和长期精度尚待验收，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 ARM PMUv3 多槽位分组与溢出中断（主机与 QEMU 验证，真机尚未验收）：
在周期和单事件会话之上，`ARM64_PMU` 新增最多 31 个槽位的分组会话。
`armv8_pmu_group_start` 以 `PMCEID0/1` 验证每个公共事件，拒绝重复槽位、
越界槽位、未选中槽位的中断位和重复/缺失能力；它保存 `PMCR`、
`PMCNTENSET`、`PMINTENSET`、`PMSELR`、每个槽位的事件类型和计数及原溢出
位图，再统一配置、清旧溢出并武装所选计数和中断。

`armv8_pmu_group_read/stop` 按硬件槽位索引返回全部计数和溢出位图，读取顺
序仍为先取计数再取 `PMOVSCLR`。`armv8_pmu_group_interrupt` 可在同核中断中
调用：它先向 `PMINTENCLR` 写入整组中断位，随后只清除本次命中位的
`PMOVSCLR`，并把结果累积到会话，供稍后的 read/stop 合并；其他槽位或非本组
溢出位保持不变。start/read/interrupt/stop 均用后端提供的本地 IRQ 保存/恢复
回调与同核中断串行化，失败按原语义回滚、锁存 FAULT 并由 recover_close
恢复。周期、单事件与分组会话互斥。

Pi 4B 新增默认关闭的 `RASPI4B_PMU_IRQ`。它要求 PMU 对象与当前 CPU 一致、
中断号精确等于对应的 SPI `48..51`，以 exclusive 方式安装处理器；SMP 下用
GICv2 `up_affinity_irq` 把各 SPI 路由到 CPU0..3。start 先武装分组再打开 GIC
线，stop 先屏蔽 GIC 再恢复 PMU；非法 IRQ、虚假唤醒、核心读取/恢复失败均
屏蔽线路并保留 FAULT，关断与非默认路由恢复只由健康 close 或显式
recover_close 完成。该阶段是一次性整组确认：中断到达后关闭整组中断源，
不在 ISR 内自动重装，也不启用事件过滤器、EL0、OS perf 接口或持续采样。

自检改为在单核或每个已配置 CPU 的可调度任务上下文执行，以信号量等待各
任务完成并由父任务统一删除。每核依次验证周期、单事件轮询、双槽位事件
分组（QEMU 使用两路 CPU cycles；实现 `INSTRUCTIONS` 时第二路改用它）和
一次 GIC 中断处理，确认 `dispatches/handled`、计数、溢出位与完整恢复。

QEMU 的 BCM2838 模型把各核 PMU 输出接到 GIC PPI7，而 Pi 4B DTB 描述 SPI
48–51，QEMU 因此不会从该 SPI 收到真实 PMU 线。仅 QEMU 构建在确认分组
计数器确实溢出后，对该核 SPI 调用 GIC pending 注入；输出中的
`gic_injected` 记录注入次数。这验证了真实 GICv2 路由/处理/确认与 PMU 溢出
状态，但不能替代真机 PMU 到 SPI 的物理接线验证。真机配置不编译注入分支，
必须等待真实溢出中断；QEMU 单核输出对应 `started=0x00000001 configured=1`
和 `group_cpus=1 interrupt_overflows=1 interrupt_dispatches=1 gic_injected=1`，
四核输出对应 `0x0000000f`、`configured=4` 及相同的每核完成计数。

主机测试新增分组状态机、IRQ 适配器单核/SMP 两个编译模式及十三份源码/DTB
反向控制，覆盖丢失分组计数/PMINTEN/溢出恢复、过宽清溢出、漏记中断观察、
故障时漏屏蔽 GIC、过晚武装 owner、遗漏 SMP 路由恢复等。真实 Pi 4B 配置
`--pmu-test` ARM64 构建和链接通过。证据构建编入 851 个唯一源文件，
QEMU evidence ELF SHA-256 为
`51cf2bddceac32dec128f29cc53a1fafee1b69283da3929cd957e8b8e3c3a68b`，
raw 镜像为
`0ba86fcafb2ef37407f74422d20a4ecb1d6c27d9fdd37f7daef8269bf2d79629`；
真机配置 ELF 为
`f1d5bd349c35370cfe6e1cc321b622eaaa1eb319163155c4a47538ed81b5444c`，
raw 镜像为
`ed75c97659601d0209563db70a902cc6dd8481b8cc4ac21817786d4b47517af6`，
两个 ELF 的 `nm -u` 均为空；反汇编确认 QEMU evidence 含 SPI pending 注入
调用，真机配置不含该调用。完整配置、对象、ELF、镜像、map、编译数据库与
日志归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-group-irq-20261222-arm64`。
真机仍须在已有恢复方案下验收多核真实
PMU 线与 SPI48–51、溢出时序、中断风暴/屏蔽、长期计数、频率和原状态影响；
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 ARM PMUv3 有限重装与重复溢出（主机与 QEMU 验证，真机尚未验收）：
新增 `armv8_pmu_group_start_reload`，在原有整组会话上允许指定中断槽位子集
提供下一计数初值和有限重装次数。`armv8_pmu_group_interrupt` 确认命中后先
关闭整组请求、只清命中溢出位，再把已请求重装且仍有剩余次数的槽位写回
`PMXEVCNTR`，恢复所选中断；次数耗尽后仍保留最后一次未重装计数并关闭源。
重装写入或重新武装失败立即锁存 FAULT，recover_close 恢复启动前完整的计数、
类型、使能、选择和溢出状态。

`armv8_pmu_group_values_s` 新增 `pending_mask` 与 `interrupts`：前者是当前
`PMOVSCLR` 挂起位，后者是已确认中断总数；`overflow_mask` 继续合并挂起和
历史观察位。`raspi4b_pmu_irq_start_reload` 把同一参数传到板级适配器，ISR
无需离开中断上下文即可完成有限重装。自检每核先测一个单事件轮询，再启动
双槽位分组、设置一次自动重装并等待两次独立计数溢出；每次注入前都先读到
新的 `PMOVSCLR` 挂起位，因此 QEMU 单核为
`interrupt_dispatches=2 gic_injected=2`、四核为 `8/8`，同时核对中断次数、
最终计数、溢出及原寄存器恢复。真机配置仍不编译 SPI 注入，直接等待真实
PMU 溢出线。

主机测试新增有限重装、挂起/观察/中断次数和适配器透传路径，反向控制累计
十八份源码/DTB突变，覆盖丢失重装值、丢失重新武装、无限重装和漏计中断。
单核/四核 QEMU、完整配置隔离与 Pi 4B 真机配置 ARM64 构建通过；该能力仍
是有界会话，不提供无限采样、周期广播、事件过滤器、EL0 或 OS perf 接口。
证据构建编入 851 个唯一源文件，QEMU evidence ELF SHA-256 为
`890672ac4c58c8c4f0b609e0e5856aecabb88ccd5d472ea540b7e38e2832c05b`，
raw 镜像为
`a3d3593d11543dbd9845f23592bbb0728dc15e031928eaf73bce474d22814e32`；
真机配置 ELF 为
`6ccd609e9621c17bc33508a866825edce37a98884637d40a6caa02e010da96bd`，
raw 镜像为
`ab83ce791fb513efc70377e54387a728ecfe1c9fd0fccb86602b9ef1d76236df`，
两个 ELF 的 `nm -u` 均为空；反汇编确认 QEMU evidence 含 2 个 SPI 注入
调用点，真机配置为 0。完整配置、对象、ELF、镜像、map、编译数据库与运行
日志归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-rearm-20261222-arm64`。
真机仍需验证真实 PMU 到 SPI48–51 的连续两次溢出、中断延迟、重装精度与
长期行为；`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 4.2 只读识别（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_V3D`，通过可注入只读 `read32` 后端读取 hub
`IDENT0..3` 与 core0 `IDENT0..2` 共七个字，解析技术版本、修订、core/host
数和 MSO/TSY/TFU/L3C/MMU 能力，仅接受 BCM2711 的技术版本 42、单 core 与
MMU，并拒绝全 1 的 core 身份。读取失败、参数错误或能力不符时不发布结果。
该层不执行 reset、MMU 页表、IRQ、调度、命令提交或渲染。

新增默认关闭的 `RASPI4B_V3D_RESOURCES` 与 `RASPI4B_V3D`。资源层只接受
活动的 `/v3dbus/v3d@7ec04000`，要求父 `simple-bus`、经 ranges 转换后的
hub `0xfec00000/0x4000` 与 core0 `0xfec04000/0x4000`、`reg-names`
`hub/core0`、GIC SPI 74（IRQ106 高电平）、CPRMAN clock5、PM power domain1
和 reset0，并使用 phandle 解析目标节点。原厂 Pi 4B DTB 中该节点为
`disabled`，资源校验返回 `-ENODEV`，不会为进度修改 DTB。硬件探测在
late-init 确认 firmware power domain1 和 clock5 已开启，读取七字后再次
核对电源/时钟；状态漂移返回 `-EUCLEAN`，关闭状态返回 `-EAGAIN`，均不写
电源、时钟或复位。`RASPI4B_V3D_SELFTEST`/`--v3d-test` 在控制台注册后报告
缓存结果：有效节点为 `V3DTEST PASS`，原厂 disabled 节点为
`V3DTEST SKIP error=-19`，其他探测错误为 `FAIL`。

主机 ASan/UBSan 测试覆盖七次读取逐项故障、空参数、对齐/重复窗口、错误
版本/核数/MMU、全 1 身份、power/clock 错误/关闭/读取后漂移、失败不发布、
DTB 精确资源字段、当前 Pi 4B DTB 的 disabled 节点及六份源码反向控制。
完整构建配置隔离套件验证 V3D 资源/探测依赖拒绝、默认与 QEMU 配置不启用、
`--v3d`/`--v3d-test` 只在真机配置启用且 `--qemu` 被拒绝。
`--v3d-test --evidence` 编入 854 个唯一源文件，ELF SHA-256 为
`c0b698b3ad60f948c0a118aeb6fa1f467b0275774957a51afe97b729832077d6`，
raw 镜像为
`697b687e51aad99afbf6fd6f8b093354be9fee454e767cfc6b75c397cf3efffc`；
默认真机/QEMU ELF SHA-256 分别为
`84cb0c92f3b60b89cf0b7acdab5ae4a249b91ed955bd039ba097c849a36d7922` 与
`b9b261c762566f076fe7856f278561ba27baedbd6f52314198552ff11282dea8`。
三个 ELF 的 `nm -u` 均为空，默认真机/QEMU 镜像不含任何 V3D 符号或
`V3DTEST` 字符串；evidence 镜像的实际读取路径只调用 `getreg32`，未链接
MMIO 写路径。完整配置、对象、ELF、镜像、map、编译数据库、主机/配置回归
日志和验证摘要归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-probe-20261222-arm64`。
真机仍需在显式 overlay 与恢复方案下核对实际 ID、电源/时钟/复位所有权；
V3D reset/ASB 控制器随后单独实现，MMU、IRQ、作业调度、图形 ABI、渲染与
视频编解码尚未实现，`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 复位与 ASB 所有权（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_V3D_RESET`，以注入 MMIO/delay/power/clock 回调
快照 `PM_GRAFX`（`0xfe10010c`）、ASB bridge ID（`0xfe00a020`）与 RPiVid
ASB master/slave（`0xfec11008/0xfec1100c`）。初始化要求 firmware power
domain1 与 clock5 已开启；power/clock 在读取前后核对，bridge ID 必须为
`0x62726467`，任何失败不发布会话且不写硬件。

`execute` 依次请求 slave 停止、master 停止、断言 reset、释放 reset、启用
master、启用 slave。ASB 写入带 `0x5a000000` password，每次写入回读并将
ACK 轮询限制为 1000 次，序列前后检查 power/clock。桥 ID、回读、ACK、
电源或时钟任何失败均锁存 FAULT。健康 `restore/close` 先核对预期寄存器
没有外部漂移，再按安全顺序恢复初始化快照；`recover_close` 只在电源和
时钟健康时恢复原快照，不重放 reset。`RASPI4B_V3D_RESET` 的原生写回调仅
允许 GRAFX、master 与 slave 三个精确地址，读回调另含 ASB bridge ID。

`RASPI4B_V3D_RESET_SELFTEST`/`--v3d-reset-test` 在控制台注册后读取 V3D
身份、执行一次 reset、重读身份并逐字段比较、恢复原快照，输出
`V3DRESETTEST PASS/SKIP/FAIL`。原厂 disabled DTB 节点在读取前返回
`-ENODEV`，输出 SKIP 且无 MMIO 访问。主机 ASan/UBSan 覆盖错误参数/窗口、
桥 ID、power/clock 不存在、关闭、错误及读写前后漂移、六次写入逐个失败、
静默写、ACK 超时、健康漂移、FAULT 恢复、中断上下文拒绝和原状态恢复顺序；
六份源码反向控制全部编译成功并由断言拒绝。完整配置隔离和默认 QEMU 冒烟
通过；`--v3d-reset-test --evidence` 编入 856 个唯一源文件，ELF SHA-256 为
`a420cfd3bfb53d7d6c5745cb40f52d6b7ff123af6b268b96f1262d060802b4d2`，
raw 镜像为
`857c05d3ef26c9f4b223e51404def71b313a87d37c32eaa73bcafddc88c47f0e`；
默认真机/QEMU ELF SHA-256 分别为
`58dd94eab691e910db4bed428fe0a9af36fa2bdaf55a0400e18c8b086c1adcbd` 与
`f75b7e4427ff4978f6825d1b681693e6f88bf50701d3849fbe796ac030a26a08`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无任何 V3D 符号或
`V3DRESETTEST` 字符串；evidence 反汇编确认写入口仅允许三个目标地址。
完整配置、对象、ELF、镜像、map、编译数据库、主机/配置回归日志和验证摘要
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-reset-20261222-arm64`。
真机仍需在显式 overlay 与恢复方案下验收 ASB 收发、reset 时序、电源/时钟
漂移和异常恢复；MMU、IRQ、作业调度、图形 ABI、渲染与视频编解码仍待完成，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 显式设备事务（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_V3D_DEVICE`，组合注入的 firmware power、clock、
GRAFX/ASB reset 和 V3D 身份读取。初始化只读快照：记录 power domain1 原始
状态，并要求 clock5 已启用；不写时钟。start 只在原始域关闭时请求 firmware
开启，之后复查 power/clock，打开并执行 reset/ASB，读取七字身份，再核对
power/clock 与身份输出。原域已经开启时不执行额外电源写入。

restore/close 先把 GRAFX/ASB 恢复到初始化快照，再恢复原始 power domain1
状态；健康路径在关闭前检查电源、时钟及 reset 状态，发现外部漂移就进入
FAULT。start/restore 的错误均保留会话，`recover_close` 在 reset 仍占用时
先恢复 reset/ASB，必要时重新请求 domain1 上电，完成后再恢复原始域状态；
clock5 不会被写入，因此时钟关闭或漂移仍需外部时钟所有权恢复。

Pi 4B 的 `RASPI4B_V3D_DEVICE` 连接实际 firmware provider、reset 控制器和
身份探测；`RASPI4B_V3D_DEVICE_SELFTEST`/`--v3d-session-test` 仅作为显式真机
事务诊断，输出 `V3DSESSIONTEST PASS/SKIP/FAIL`。原厂 disabled DTB 节点在
firmware 或 MMIO 访问前返回 `-ENODEV` 并输出 SKIP。主机 ASan/UBSan 覆盖
无效回调、power/clock 状态与错误、原域开关两条路径、按需上电、六阶段写/读
故障、静默无效果、reset/身份失败、电源/时钟漂移、FAULT 恢复、中断上下文
拒绝和恢复顺序；六份设备事务源码反向控制全部编译成功并由断言拒绝。完整
配置隔离和默认 QEMU 冒烟通过；`--v3d-session-test --evidence` 编入 858 个
唯一源文件，ELF SHA-256 为
`18db25a057eb81f9ced2c34083fb9320c531d5108aea3f5c383ec9c6d6fee4ca`，
raw 镜像为
`811deef8a73a3eaa13a7afabba9c4acd11a5e8a94c402e14a5657fec2523b1e5`；
默认真机/QEMU ELF SHA-256 分别为
`c05a116ec7653eb5164268e17d709fce59b2075968e088cefefe5b5004912d53` 与
`1cfeb07f4463df9959bfd3a422f01f98967cbf81c07db38f97e26340a4584ad6`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像不含 V3D 符号或
`V3DSESSIONTEST` 字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-session-20261222-arm64`。
真机仍需在受控 overlay 下验证 domain1 上电、clock 稳定性、reset 时序和
失败恢复；MMU、IRQ、调度、命令提交、渲染与视频编解码仍未实现，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 固件时钟状态与 V3D clock5 所有权（主机与 ARM64 构建验证，真机尚未验收）：
`FIRMWARE_CLOCK` 的 `GET_CLOCK_STATE` 现按固件协议识别 bit1 不存在并返回
`-ENODEV`，保留位非零返回 `-EIO`。新增 `SET_CLOCK_STATE` 0x00038001 两字
请求：要求响应长度、时钟 ID、状态回显一致，并在写入后执行紧邻 GET 确认；
不存在、畸形响应、保留位、未生效写、确认超时或状态不符均不发布结果。

新增 `firmware_clock_state_session_s`，与改频会话共享每个 clock ID 的全局
所有权。`acquire` 只读保存原始开关状态；`set` 在写前检查漂移，写入后核对
回显和 GET，失败锁存 FAULT；`restore` 仅恢复原状态并释放，`recover_close`
不重放请求。测试覆盖 stateless 参数/不存在/畸形响应/静默写/确认失败，以及
state session 获取、漂移、写入故障、恢复、rate/state 互斥、busy 和中断拒绝；
六份源码反向控制均编译成功并由断言拒绝。

V3D 显式设备事务扩展为四种原始 power domain1/clock5 组合：start 按
电源→clock5 顺序按需开启，执行 reset/ASB 并读取身份；restore/close 按
reset/ASB→clock5→原始电源顺序恢复；recover_close 可重新上电或开钟以完成
reset 恢复，再归还原始状态。`--v3d-session-test` 输出新增 `clocked` 字段；
原厂 disabled DTB 节点仍在 firmware/MMIO 前返回 SKIP。设备模型新增静默关钟、
时钟打开/恢复与复位恢复反向控制，累计九份设备事务突变全部被断言拒绝。

完整 clock/GPU 主机回归、配置隔离、默认 QEMU 冒烟、默认真机/QEMU 与
`--v3d-session-test --evidence` ARM64 构建通过。证据镜像编入 858 个唯一
源文件，ELF SHA-256 为
`693ea530e48f5159f9d9229a3fef2f33b35507a6003b47e630fed6b32b67c6df`，
raw 镜像为
`83747489c9bdf357a4c0fd1be558eacb129dfe13f8de1219af6e968080841102`；
默认真机/QEMU ELF SHA-256 分别为
`700ab38b86599787a5cde18e96f90d3e7d4d5733f05ecb44b90b9da7db4e28c6` 与
`5b744c2292e2583bda6e74f677ded393687ef75dc89c070236878e53c0e5735e`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DSESSIONTEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-clock-20261222-arm64`。
真机仍需验证 clock5 真实 SET/GET 时序、父源稳定性、电源/时钟并发以及 reset
恢复；MMU、IRQ、作业调度、命令提交、渲染与视频编解码仍未实现，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 共享 IRQ106（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_V3D_IRQ` 与 Pi 4B 原生适配。V3D 4.2 的 hub/core
共享一条电平中断；控制器拥有 core `0xA7` 与 hub `0x3A` 状态位，start 先
独占 attach IRQ106，再向两窗口 `MSK_SET` 全 1、`INT_CLR` 只清拥有挂起位、
`MSK_CLR` 拥有位，最后启用 GIC。任一步失败或 ISR 发现无拥有状态位都会冻结
会话、关闭 GIC 并保留显式恢复路径。

ISR 同时读取 core/hub `INT_STS`，只清除观察到的拥有位，绝不修改其他位，
并累计 `dispatches`、`core_seen` 和 `hub_seen`。stop/restore 按关闭 GIC、
全屏蔽并清拥有挂起位、独占 detach 的顺序清理，全部掩码保留；
`recover_close` 只重试清理，不重新启用中断。诊断接口只允许通过 `INT_SET`
写入拥有位子集。

`RASPI4B_V3D_IRQ` 限定精确 hub/core 寄存器地址与 GIC IRQ106，并校验
firmware domain1/clock5 已激活。`RASPI4B_V3D_IRQ_SELFTEST`/`--v3d-irq-test`
启动 V3D 设备事务与 IRQ，通过 `INT_SET` 软件触发 core FRDONE 与 hub TFUC，
等待一次 ISR 并确认两位都被观察，再按 IRQ→设备顺序恢复；原厂 disabled
DTB 节点在 firmware/MMIO 前返回 SKIP。主机模型覆盖独占 attach、掩码/清位
顺序、只清拥有位、虚假中断、读写故障、GIC 启用/关闭/detach 失败、软件
触发边界、中断上下文拒绝与恢复；六份 IRQ 源码反向控制均被拒绝。

完整配置隔离、默认 QEMU 冒烟、默认真机/QEMU 与 `--v3d-irq-test --evidence`
ARM64 构建通过。Evidence 镜像编入 860 个唯一源文件，ELF SHA-256 为
`09672b7f1836d4bb9aa560b7f8033c198c920dceb19e6340e7e0f63c8f9574df`，
raw 镜像为
`e6e1715e479f4b457a6083100902cb062f0738c25555060cce54c79847b2fe92`；
默认真机/QEMU ELF SHA-256 分别为
`51a61ccdc040b5e44846af28c6562cc6c188ad43bd9549ccaf2d5857fbe23e95` 与
`7f42b853340e0f0887dfd3518be3b2a7f2f6e8514f9fafb6e3a82a8516323c67`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DIRQTEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-irq-20261222-arm64`。
真机仍需验证 IRQ106 实际路由、水平线清除、中断压力、失败恢复；当前没有
作业调度器，不能把软件触发或完成位清除视为渲染作业支持。MMU、命令提交、
渲染和视频编解码仍未实现，`hardware_verified=false`，全部 20 类硬件目标
仍未完成。

2026-12-22 BCM2711 V3D 单级页表 MMU（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_V3D_MMU`。V3D 4.2 使用单一 4 MiB 页表（2^20 个
4 KiB PTE），PTE 使用 bit28 valid、bit29 writeable 和物理页号；当前不支持
superpage。控制器从 `MMU_DEBUG_INFO` 解析 VA/PA 宽度，校验调用者提供的
连续页表和 scratch 物理地址范围，初始化只快照 `MMU_CTL`、`PT_PA_BASE`、
`ILLEGAL_ADDR` 与 `MMUC_CONTROL`，不写硬件。

`start` 写入页表基址、错误处理/使能控制与 scratch，再执行 `MMU_FLUSH` 和
`TLB_CLEAR`，两处轮询上界为 1000 次并核对状态位。`map/unmap` 以 4 KiB
为单位校验 VA/PA 范围、页 0 保留、重叠与缺失映射；写入后读回 PTE，调用
缓存同步，活动状态下再 flush/TLB 清除。任何表读写、同步或轮询失败都会
尝试回滚并锁存 FAULT；健康 restore 拒绝外部寄存器漂移，恢复原基址、
非法地址和控制寄存器，`recover_close` 是 FAULT 的显式恢复出口。本层不分配
DMA 内存，也不实现 superpage 或作业地址空间策略。

Pi 4B 的 `RASPI4B_V3D_MMU` 使用精确 hub MMU 寄存器、调用者 4 MiB 页表和
4 KiB scratch；诊断镜像 `--v3d-mmu-test` 在 IRQ106 所有权下使用静态页表，
清表、映射/刷新/解除两页、核对无异常中断并恢复。原厂 disabled DTB 在
firmware、MMIO 或清表前返回 SKIP。主机模型覆盖宽度/物理范围、PTE 编码、
重叠/缺失、表故障回滚、缓存同步、flush/TLB 超时、活动刷新、漂移和恢复；
六份 MMU 源码反向控制均被拒绝。

完整配置隔离、默认 QEMU 冒烟、默认真机/QEMU 与 `--v3d-mmu-test --evidence`
ARM64 构建通过。Evidence 镜像编入 862 个唯一源文件，ELF SHA-256 为
`68e229ccd096b72e34fe12c1a35e35fbf4a08f1b9d8957c7a8d36851ee6a7d0d`，
raw 镜像为
`6df2c5917d8027e72c9aae6f6b7af9b251ee7bb7cd87f9c0d630036b32d571fe`；
默认真机/QEMU ELF SHA-256 分别为
`ca4424b80a31e1ae35c373fa8a1f3a60ad385dd7b334c2ed987ac160a45fc0be` 与
`88a5de7c52ba36c8d345a34ee48bea73350d4b75094881163eaeb81019d052fc`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DMMUTEST`
字符串。诊断镜像含 4 MiB 静态页表，raw 镜像约 4.5 MiB；默认镜像不包含。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-mmu-20261222-arm64`。
真机仍需验证 MMU 寄存器行为、DMA 内存物理地址与缓存一致性、TLB 失效和
异常恢复；作业调度、命令提交、渲染与视频编解码尚未实现，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 有界控制列表队列（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_V3D_QUEUE`。提交要求 MMU/IRQ 活动健康、无未消费
拥有中断、4 字节对齐且不超过 16 MiB 的控制列表；除列表外还验证 CLE 256 字节
readahead 尾页完整映射。BIN 要求可写且完整映射的 `QMA/QMS` 和可选
`qts/qts_bytes`，RENDER 拒绝 binner 参数。通过检查后按公开寄存器顺序写入
`CT0QMA→CT0QMS→CT0QTS(enable)→CT0QBA→CT0QEA` 或 `CT1QBA→CT1QEA`。

等待消费拥有事件并只接受对应 `FLDONE`/`FRDONE`；OUTOMEM 返回 `-ENOSPC`，
GMPV、MMU 错误、意外拥有事件和 IRQ 故障返回错误。超时、等待故障及每个队列
寄存器写入失败均锁存 FAULT，且保守保留 busy，直到外部验证 V3D reset 后显式
确认；健康关闭和恢复关闭都不会越过未确认作业。队列层通过必须注入的回调在
写寄存器前失效 GPU 缓存，自身不编码图形命令或分配通用 DMA。

Pi 4B 的 `RASPI4B_V3D_QUEUE` 只允许精确 core0 的 `0x15c/0x160/0x164/0x168/`
`0x16c/0x170/0x174` 寄存器写入。`RASPI4B_V3D_QUEUE_SELFTEST`/`--v3d-queue-test`
启动设备、IRQ106 和 MMU，映射一页只读控制列表，前四字节为 MESA 公开 V3D
4.2 规范确认的 `01 01 01 0d`（三个 NOP 加 End of Rendering），页内其余字节
填 NOP，清理缓存后提交并最多等待一秒。失败时先停 IRQ，执行 GRAFX/ASB
reset，确认队列 reset，再走 MMU/IRQ/设备恢复；disabled DTB 在硬件访问前 SKIP。

主机 ASan/UBSan 组合真实 queue/IRQ/MMU，覆盖参数、readahead、写权限、旧中断、
写序、逐写失败、完成位、GMPV/OUTOMEM/MMU/虚假 IRQ、超时、reset 确认及恢复；
八份 queue 源码突变均被断言拒绝。完整配置隔离、默认真机/QEMU 和专用 ARM64
evidence 构建通过；evidence 编入 864 个唯一源文件，ELF/raw SHA-256 为
`a012645a7148330354445529a75644147e78a55358763381c8e616908bfc2fa2` 与
`496d7f018c13a3eb292169753b401e9de0eefa9d1797fc9e76349bd5d33ec303`；
默认真机/QEMU ELF SHA-256 为
`6bc0637c68d1d5f1c90aef702e9a082502b784264ebc447d3981912881757417` 与
`f33ffaab88d94306ebf1603911f910d4b3fb38971c03f688c971f5d0d5ec65ab`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-queue-20261222-arm64`。
尚无真机队列、GPU 缓存、真实 FRDONE、渲染或视频编解码验收，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D 4.2 GPU 缓存失效（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_V3D_CACHE`。初始化只读 core0 `CTL_L2TCACTL` 并要求
`L2TFLS`/`TMUWCF` 空闲；`invalidate` 以最多 1000 次读取等待旧活动结束，写
`L2TFLS|FLM_FLUSH`，随后写 slice 全失效值 `0x0f0f0f0f`。V3D 4.2 不使用旧代
L3/L2C 动作；L2T flush 异步阻塞后续访问。缓存失效不改变持久配置，close 和
recover_close 以有界轮询排空活动后释放所有权。任意读取、等待或写入错误锁存
FAULT，中断上下文拒绝操作。

Pi 4B 的 `RASPI4B_V3D_CACHE` 仅允许 core0 `0xfec04024`/`0xfec04030`，写入后
DSB，并核验 firmware domain1 与 clock5。队列提交接口现要求注入 cache 回调，
在队列寄存器写入前调用；回调失败锁存队列 FAULT 且不发起作业。
`--v3d-queue-test` 同时触发 L2T/slice 失效并在结果中输出 `cache=1`，缓存出现
故障时先停 IRQ、执行 V3D reset，再确认队列并恢复 MMU/cache/设备快照。

主机 ASan/UBSan 模型覆盖初始化忙状态、地址/回调边界、L2T→slice 顺序、旧
flush 排空、异步关闭排空、逐写失败、读取错误、1000 次超时、恢复和中断上下文；
六份 cache 源码突变及新增的第九份 queue 缓存失败反向控制均被断言拒绝。完整
配置隔离、默认真机/QEMU 和专用 ARM64 evidence 构建通过；evidence 编入 866 个
唯一源文件，ELF/raw SHA-256 为
`594bdf3fe5bda9b6f5a925d5040187f71cfb537ab28e3982c20c6aebf3fbc04d` 与
`46afe128b3b4f705f1ae19580f3d5ce199850fca5ae5757e63da217a0673930f`；
默认真机/QEMU ELF SHA-256 为
`9e59b1c1d3a0119ece05fff1d82b6dfb14fcdd0f678e036d30a019ffd14854f6` 与
`e8d42d74b5ae866ae55efc70c4bfaddf6397e044c6b9b6cf97b452a9295c51a9`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-cache-20261222-arm64`。
尚无真机缓存动作、异步阻塞、真实 FRDONE、渲染或视频编解码验收，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D TFU/CSD 队列与缓存写回（主机与 ARM64 构建验证，真机尚未验收）：
队列扩展为 BIN、RENDER、TFU、CSD 四类单作业。TFU 要求无控制列表参数，校验
`IIA`、可选 `ICA/IUA` 和 `IOA` 的 MMU 完整范围、宽高上界、V3D 4.2 输入/输出
图块格式及 coefficient，按 `IIA→IIS→ICA→IUA→IOA→IOS→COEF0→可选COEF1..3→ICFG`
写寄存器并以 hub `TFUC` 完成。CSD 校验三个维度工作组、低 29 位 shader 地址和
4 字节对齐 uniform 地址范围，按 `CFG1..6→CFG0` 启动并以 core `CSDDONE` 完成。

缓存控制器新增有界 clean：写 `TMUWCF` 等待清零，再写 `L2TFLS|FLM_CLEAN` 等待
回写完成。CSD 只有在 `CSDDONE` 后的 clean 成功才发布完成；clean 失败保留
`busy+FAULT`，与作业超时一样必须外部 reset 后显式确认。Pi 4B 原生队列写白名单
加入 core0 TFU `0x408..0x430` 与 CSD `0x904..0x91c`，并使用同一 cache clean
回调。

主机 ASan/UBSan 覆盖 TFU/CSD 参数/MMU/写序/完成位/异常事件和 CSD clean 失败；
cache 新增 clean 写序、写失败和恢复。累计九份 cache、十三份 queue 反向控制均
被断言拒绝。完整配置隔离、默认真机/QEMU 和专用 ARM64 evidence 构建通过；
evidence 编入 866 个唯一源文件，ELF/raw SHA-256 为
`4fafe14200522cb04901875a7ccc3fea4c549320612ecf683924fa8248051ad0` 与
`8879cf09eb8a327e3cd152e388b8bd657dcc89b66fb423bbf4fc5047541a8a91`；
默认真机/QEMU ELF SHA-256 为
`7e6edeff8ceb4f24c526f4dcfdaa3bffde5fa041a6b4888d181687d1c3ed2b08` 与
`5527492c58bd92d65c1ff42edb6ead006d1120a9a1ee55021605060b4aca4297`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-20261222-arm64`。
尚无真机 TFU 拷贝、CSD shader、缓存回写、TFUC/CSDDONE、渲染或媒体验收，
`hardware_verified=false`，全部 20 类硬件目标仍未完成。

2026-12-22 BCM2711 V3D TFU/CSD 可执行诊断（主机与 ARM64 构建验证，真机尚未验收）：
`--v3d-queue-test` 在 render NOP 列表后增加两个真实引擎作业。TFU 将静态
4×4 R32F raster 输入经 `TFUC` 写入另一页的 lineartile 输出；空闲页提交前
clean、完成后 invalidate CPU 缓存并逐字核对 16 个有限浮点位型。CSD 则用
单条 V3D 4.2 QPU `NOP ; NOP ; THRSW` 指令、1×1×1 工作组、单线程/单 segment
和 propagate-NaN 启动，`CSDDONE` 后由队列完成 cache clean；QPU 编码与
`CFG5` 低三位标志布局已按 Mesa 公开 qpu_pack/csd header 核对。

`V3DQUEUETEST` 输出新增 `cache=<invalidate>/<clean> tfu=<verified>/<words>
csd=<verified>`。任何作业失败保留原有停 IRQ→reset→确认→恢复路径；TFU 输出
不匹配返回 `-EUCLEAN`，不重放作业。完整 GPU ASan/UBSan、55 份 V3D 相关反向
控制、配置隔离、默认真机/QEMU 和专用 ARM64 evidence 构建通过；evidence 编入
866 个唯一源文件，ELF/raw SHA-256 为
`c18cc1e48762507790e85cb36bfe90acf8ff8faea946e0c2c2552acd3b068d6c` 与
`13f3be6ce83e9ba3ccf2e8b511d8ee4115bceecaa167fe828c64a1bbfad8ceef`；
默认真机/QEMU ELF SHA-256 为
`746d3eb9b4a3b4e07dbc6191282cadb7f423055434d05f9e6c14627376cefc2e` 与
`4e2e5981677e2edd6770198b7cbb545e2c916a8009c01ce55d6d387c9dc37d70`。
三个 ELF 均无未解析符号，默认/QEMU 无 V3D 符号或诊断字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-diag-20261222-arm64`。
真机结果仍待受控 overlay 验收，图形 shader 编译器、图形 ABI、rpivid 解码和
真实显示均未完成，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 只读探测（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_RPIVID`、`RASPI4B_RPIVID_RESOURCES` 和
`RASPI4B_RPIVID`。资源校验只接受启用的 `/scb/codec@7eb10000`，验证经
`ranges` 转换的 `intc=0xfeb10000/0x1000` 与 `hevc=0xfeb00000/0x10000`、
GIC IRQ130 level-high，以及 firmware HEVC clock11 provider。探测要求 clock11
在读取前后保持启用，不修改时钟、电源或复位；只读 `ARG_IC_ICTRL` 与
`RPI_VERSION`，拒绝全 1 version 且失败时不发布部分结果。

`--rpivid-test` 输出 `RPIVIDTEST PASS/SKIP/FAIL error=... version=... ictrl=...
active1=... active2=... clock=.../...`。主机 ASan/UBSan 覆盖读写窗口、两次
独立读取故障、全 1 version、active 位、clock 关闭/错误/读取后漂移及 DTB 夹具
和当前 Pi 4B DTB；五份源码突变均被断言拒绝。完整配置隔离、默认真机/QEMU 和
专用 ARM64 evidence 构建通过；evidence 编入 854 个唯一源文件，ELF/raw SHA-256
为 `7140dd9bbb1d2e8dbbc7d45b5bc7a57b2c267eeed64f74275746ecd12081dab5` 与
`f676ead7e22a9ec81cf242b3975df92f6ed84801ec226fc17bb9fab5b6f226ba`；
三个 ELF 均无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDTEST` 字符串。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-probe-20261222-arm64`。
尚无真机寄存器读取、clock/IRQ 所有权或 HEVC 解码验收，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC clock 显式事务（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_RPIVID_DEVICE`、`RASPI4B_RPIVID_DEVICE` 和
`--rpivid-session-test`。初始化只读 clock11 状态；start claim 通用 firmware
clock-state owner，若原状态关闭则按需开启，再读身份并复核仍开启；任何失败
保留所有权并锁存 FAULT。健康 restore 复核当前状态后恢复精确原状态，
recover_close 不重放开启请求。会话持有后显式关闭并重新开启 clock11，重读
只读身份并检测周期中的漂移。整个事务仍无 RPiVid MMIO 写路径。

主机模型覆盖原开启/关闭两种路径、初始化后漂移、acquire/set/identity/后读
失败、显式关闭再开启、周期后漂移、restore 漂移、FAULT 恢复和中断上下文
拒绝；累计 9 份 device 反向控制。完整配置隔离、默认真机/QEMU 和专用 ARM64 evidence 构建
通过；evidence 编入 856 个唯一源文件，ELF/raw SHA-256 为
`77bcd274312cc0d25ea371144c4bd9ed38c64595ecbd5ff1a23f4f873d2161fd` 与
`bdce541229927e99c8175e56b5c6f3eae7e57f410d240636731c7e44df8ad8cc`；
三个 ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDSESSIONTEST`。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-clock-20261222-arm64`。
后续真机已验收 clock11 显式关闭/开启与恢复；IRQ/缓冲或 HEVC 解码仍未验收，
`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid 独占 IRQ130（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_RPIVID_IRQ`、`RASPI4B_RPIVID_IRQ` 和
`--rpivid-irq-test`。控制器初始化只读 ICTRL；start 先独占绑定 IRQ130，关闭
active1/active2 输出、以 W1C 清 active1/active2/H264/VP9 owned latch 并回读，
然后只启用 active1/active2 并复核，最后启用 GIC。ISR 只接受属于当前会话的
调用，观察到 owned latch 后按全字写 W1C、保留非 owned 配置和保留零位，读回
确认清理；无 owned 位或任何 MMIO/回读失败均置 FAULT、关 GIC 并保留 attach
供显式恢复。健康关闭及恢复先关 GIC，再屏蔽输出、清 latch 和 detach；
recover_close 不重新启用 GIC。原生适配只接受精确 intc `0xfeb10000/0x1000`、
firmware HEVC clock11 前置启用和 IRQ130。

`RPIVIDIRQTEST` 完成时钟/身份事务、IRQ130 控制、回读检查和设备恢复，不伪造
中断或提交解码。主机 ASan/UBSan 新增六份 IRQ 源码突变并全部拒绝，RPiVid
累计 16 份反向控制；完整媒体/GPU 回归、配置隔离、默认真机/QEMU 和专用 ARM64
evidence 构建通过。evidence 编入 858 个唯一源文件，ELF/raw SHA-256 为
`29c0ca36fdb9ac4fd3246adf06fc4cc9c7690469fa5ea2fd50d7fc044ddbc1d6` 与
`b630957f6fd992e28b4cc0f2e59074d25356e197455ad8420aa064768956c2cd`；
三个 ELF 均无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDIRQTEST`。证据归档
于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-irq-20261222-arm64`。
尚无真机中断交付、W1C 行为、时钟切换或 HEVC 解码验收，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid phase-1 命令与启动控制（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_RPIVID_COMMAND`、`BCM2711_RPIVID_PHASE1`、
`RASPI4B_RPIVID_COMMAND`、`RASPI4B_RPIVID_PHASE1` 和
`--rpivid-command-test`。命令构建器只接受公开 phase-1 生成器使用的 17 个
标量寄存器以及 probability/scaling/slice-message 三个有界窗口，拒绝
`CFBASE`、`CFNUM`、phase-2 与只读版本地址。每条命令为小端 8 字节
`(offset,value)`；封存时补零至 64 字节缓存行并由 Pi 4B 适配执行
`up_clean_dcache`/DSB。

phase-1 控制器先验证封存元数据、命令/PU/系数 DMA 区间互不重叠、64 字节
对齐、38 位地址上界、CTB 高度与编码步长，并要求活动且无故障的独占 IRQ130
会话。start 记录当前 active1 代次，依次写 `PUWBASE`、`PUWSTRIDE`、
`COEFFWBASE`、`COEFFWSTRIDE`、`CFNUM`，最后写 `CFBASE`。poll 只有看到新的
active1 分发才读取 `CFSTATUS`/`CFNUM`/`STATUS`；命令计数匹配且
`CFSTATUS==CFNUM` 才完成，PU/系数耗尽返回 `-ENOSPC`。`CFBASE` 以前的失败
可通过 `recover_close` 安全清除；`CFBASE` 尝试后、超时或异常完成都保留
busy/FAULT，没有外部停止证据时拒绝恢复。BSP 直接写仅白名单六个启动寄存器，
直接读仅白名单三个状态寄存器。

主机 ASan/UBSan 新增七份 command 与七份 phase-1 源码突变并全部拒绝，RPiVid
累计 30 份反向控制；完整媒体/GPU 回归、配置隔离、默认真机/QEMU 和专用
ARM64 evidence 构建通过。evidence 编入 858 个唯一源文件，ELF/raw SHA-256 为
`aa83d4eac5132d1e2143ad60906f56e8715158878d24bd9be8883a7303d0256b` 与
`579501cab89e0415b109fd19b4f5ebfbcb7eabfe517df4886887be429edc3224`；三个
ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。`RPIVIDCMDTEST`
只验证内存命令、缓存清理、编码规划和 DTB 绑定，不执行 phase-1 start，也不
访问 HEVC MMIO。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-phase1-20261222-arm64`。
尚无真机命令执行、完成中断、缓冲耗尽或 HEVC 像素输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC CABAC 概率初始化（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_RPIVID_HEVC_PROB`。按 ITU-T H.265 9.3.2.2 对
154 个 CABAC 上下文概率执行初始化，支持 I/P/B 三种 slice 和
`cabac_init_flag` 对应的三张规范表；QP 限定 0..51，非法类型/QP 不发布输出。
概率补零到 156 字节并打包为 39 个小端字，追加到 `0x1000..0x1264`，最后写
`TRANSFER = PROB_BACKUP (0x14500)`。命令模块新增批量原子追加：先校验全部
地址和剩余容量，再写入；不足或非法项不会改变命令计数/快照。

主机 ASan/UBSan 对 I QP26、P QP22、P CABAC-init QP37、B QP0、
B CABAC-init QP51 的 39 字结果逐字核对，并验证容量不足时无部分命令/输出。
七份 probability 源码突变被拒绝，RPiVid 累计 37 份反向控制；`--rpivid-command-test`
也在 ARM64 镜像内计算 I/QP26 向量但不加载硬件概率表。完整媒体/GPU 回归、
配置隔离、默认真机/QEMU 与专用 evidence 构建通过；evidence 编入 859 个唯一
源文件，ELF/raw SHA-256 为
`71f86762d7c16cbb94b33f7e206b39feaa8f3f8cb3795cea4de99889eaecc967` 与
`7e5022277e66dd0251336dd077c3a0ad3fe1f1cf4356346735810adfcfefce94`；三个
ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-hevc-prob-20261222-arm64`。
尚无真机概率表装载、phase-1 执行或 HEVC 解码输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 位流 FIFO 命令编码（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_RPIVID_HEVC_BITSTREAM`。将 slice 可见字节范围转换为
四条命令：`BFBASE=address>>6`、`BFNUM=bytes`、`BFCONTROL=offset|0x80`、
`BFCONTROL=offset|0x40*use_emu`，其中 `offset=(源DMA地址+byte_offset)&63`。
直接 DMA 源限定 38 位地址范围并与 CPU 数据长度交叉校验；bounce 模式要求
64 字节对齐区域，逐片按 64 字节缓存行递增，补齐位流尾部为零并通过命令会话的
原生 `up_clean_dcache`/DSB 清理。所有容量、状态、范围和溢出检查均先于复制/清理；
四条命令原子追加，flush 失败锁存 bounce FAULT。

主机 ASan/UBSan 覆盖直接非对齐源、emulation-prevention 开关、偏移与 bit_size
向上取整、bounce 内容/零尾、连续片地址、命令容量不足不复制、flush 失败及
reset/close。七份源码突变均被拒绝，RPiVid 累计 44 份反向控制。
`--rpivid-command-test` 在 23 条样本后追加一片 4 字节直接位流，验证 27 条命令
（216 字节补零到 256）及 BFBASE/BFNUM/两条 BFCONTROL，随后封存但不执行
phase-1 或 MMIO。完整媒体/GPU 回归、配置隔离、默认真机/QEMU 与专用 ARM64
evidence 构建通过；evidence 编入 860 个唯一源文件，ELF/raw SHA-256 为
`fe067d1f52a6cad0b3267369b7e4ad403b0d96c98073c68f88fea08e8a2e7bc8` 与
`d3d313313d4630f83bb6dfabdee9e9d092b914b12e4004a71226d4ce56697dfb`；三个
ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-bitstream-20261222-arm64`。
尚无真机位流取指、完成中断或 HEVC 像素输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 基线 SPS 解析（主机与 ARM64 构建验证，真机尚未验收）：
新增默认关闭的 `BCM2711_RPIVID_HEVC_SPS`。解析器不复制 RBSP，以流式读取移除
`00 00 03` 防竞争字节并执行有界位/Exp-Golomb 读取，要求精确 RBSP trailing
bits 且无尾随字节。校验两字节 NAL 头、VPS/子层数、完整 general/子层
profile-tier-level 与 profile 相关保留位、SPS id、色度、尺寸/裁剪、位深、POC、
逐层 DPB/重排/延迟、编码与变换块尺寸、变换层次及 AMP/SAO/tMVP/平滑标志。

缩放表数据、PCM、短/长期参考集、VUI 和扩展在当前基线返回 `-ENOTSUP`，不做
启发式跳过；截断、非法 NAL/保留位/trailing、裁剪或块几何不一致均不发布输出。
主机 ASan/UBSan 解析含实际防竞争字节的固定 27 字节 SPS，以及 profile5/子层/
10位/1920x1080/裁剪向量，并覆盖非法输入和原子拒绝。七份 SPS 源码突变被拒绝，
RPiVid 累计 51 份反向控制；完整媒体/GPU 回归、配置隔离、默认真机/QEMU 与
专用 evidence 构建通过。evidence 编入 861 个唯一源文件，ELF/raw SHA-256 为
`45105ee2c79b36422eea1e4a09b281691a8924d266d5e5a3f8c224134c2671bd` 与
`875954bf4f04bd226c2dc5a17358a8044ece696346273a6a4a339035cb899d15`；三个
ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-sps-20261222-arm64`。
尚无真机 SPS/Slice 流、位流取指或 HEVC 像素输出验收，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC 基线 PPS 解析（主机与 ARM64 构建验证，真机尚未验收）：
新增 `BCM2711_RPIVID_HEVC_PPS`，以已解析 SPS 校验 PPS/SPS 关联、slice flags、
默认参考索引、signed QP 偏移、CU QP 差分、加权/无损、tile/WPP、去块及并行
合并参数；均匀/显式 tile 网格展开为 CTB 列宽行高（每轴最多16）。缩放表或
PPS 扩展返回 ENOTSUP，非法范围/关联/零尾 tile/trailing 不发布输出。主机新增
7份反向控制，RPiVid累计58份；完整媒体/GPU、配置隔离、默认/QEMU及ARM64
evidence通过，evidence 862个唯一源文件，ELF/raw SHA-256为
`b88b945b2439dcdba95823a64b08722909bc35dcd67e8f5eb289c0d28297ccfc` 与
`315aaabae21b0ad51fa46d73491061946efbc8bb214ceb2b93775c56f37412bc`。
尚无真机码流/HEVC输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid 基线 IDR I-slice 解析（主机与 ARM64 构建验证，真机尚未验收）：
新增 `BCM2711_RPIVID_HEVC_SLICE`，解析首个 IDR_W_RADL/IDR_N_LP I 片，核对
SPS/PPS 关联、SAO、slice QP、去块、entry point、字节对齐并输出 slice data
字节偏移与 bit_size。非首片/非 IDR/非 I/扩展头部明确拒绝，失败不发布。7份反向
控制使 RPiVid 累计65份，完整回归/配置隔离/三组ARM64构建通过；evidence 863
个唯一源文件，ELF/raw SHA-256为
`5ed1c84362a7db0f35ab9bd82050400c768cef4498b5bd167c11b2dd55bddb24` 与
`563a85b1590edb6cab5b7e4fb27b511b7551e1ed349eaf5ed2637abcfc7701b3`。尚无真机
码流/HEVC输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid 可执行基线 IDR phase-1 作业（主机与 ARM64 构建验证，真机尚未验收）：
新增 `BCM2711_RPIVID_HEVC_IDR_JOB`，将解析后的 SPS/PPS/slice、概率表、位流
FIFO 和切片控制编码为固定60条有序命令（4位流+40概率+4 slice-message+4
SPS/PPS/start+7 tile/entry+1 status）。支持8/10位4:2:0、单片、单tile、关闭
WPP/缩放/PCM；QP包含位深偏移，tile/status按完整CTB尺寸。不支持模式在写命令
前拒绝，bounce flush失败保持0命令。7份反向控制使RPiVid累计72份；完整回归、
配置隔离与三组ARM64构建通过；evidence 864个唯一源文件，ELF/raw SHA-256为
`eeacf1462bf706126ff8ec153aad08ab0fa1f79e5e0fdbb296ffc93facb1cf99` 与
`47e0ade2fe1af491c2cdc5a23b66486d1e1dfb50a00d42e071fa247b801c7387`。尚无真机
提交或HEVC输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid phase-2输出控制（主机与ARM64构建验证，真机尚未验收）：
新增 `BCM2711_RPIVID_PHASE2`/`RASPI4B_RPIVID_PHASE2`。校验NV12_COL128/
NV12_10_COL128输出尺寸、列步长、32MiB上界、C偏移及temporal-MVP辅助区，
生成80条Linux兼容写序列（PU/系数回读、Y/C、16参考槽、CONFIG2/FRAMESIZE/
CURRPOC、COL/MV、最后NUMROWS）。要求新的active2 IRQ代次；NUMROWS前失败可安全
恢复，启动后/超时保留busy/FAULT。7份反向控制使RPiVid累计79份；完整回归、
配置隔离与三组ARM64构建通过；evidence 866个唯一源文件，ELF/raw SHA-256为
`93e32ff86dbbbd44adbaff6643873737f6380c2c672ec73832062de639c3417a` 与
`07069817ec1319709b68ce31989ef6cd6a5427950a79d550894ddb6c89784b67`。尚无真机
phase-2写入或画面输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid DMA工作区（主机与ARM64构建验证，真机尚未验收）：
新增 `BCM2711_RPIVID_BUFFERS`/`RASPI4B_RPIVID_BUFFERS`，用64字节对齐连续内核
堆持有命令、PU、系数、位流、输出及可选辅助区；分配前校验尺寸，分配后验证38位
设备地址、清零并丢弃脏缓存，任何分配/地址/清理失败均回滚，释放清理全部块，
设备写后可分别invalidate输出/辅助区。7份反向控制使RPiVid累计86份；完整回归、
配置隔离与三组ARM64构建通过；evidence 868个唯一源文件，ELF/raw SHA-256为
`03106d742287d48b65ca95322a736f41b019a84504284e3665d27ab078eb8a69` 与
`dca97fa33739a86e33c030ab80d55865769252bb3ec72052ed2f6d05811cb750`。尚无真机
缓冲区提交或画面输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid完整作业状态机（主机与ARM64构建验证，真机尚未验收）：
新增 `BCM2711_RPIVID_HEVC_JOB_RUNNER`，将真实工作区绑定phase1/phase2：prepare
初始化并封存60条命令、准备PU/系数和输出计划；submit启动phase1；新active1
完成才启动phase2，新active2完成才invalidate输出并置DONE。不支持和提交失败可
回收，异常/超时/溢出保留busy/FAULT。7份反向控制使RPiVid累计93份；完整回归、
配置隔离与ARM64构建通过；evidence 869个唯一源文件，ELF/raw SHA-256为
`48637ca293cbe96823b506f51c80e5a75c8cc5c04339ef625a1b4ae594e2b0f4` 与
`13b396fccd45e9b18e6b447b382306d9b8e93d9615e2e11105ffc99fef38b341`。尚无真机
作业提交或HEVC输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid真实x265 IDR码流夹具（主机与ARM64构建验证，真机尚未验收）：
固定105字节64x64 8位4:2:0单IDR夹具，SHA-256为
`0ce12ee7c78c838b4d695c55ea5e01e6b98c2fee69d226a8a4b456df7e57b84a`。
SPS补全VUI/HRD语法解析，slice修正PPS去块覆盖语义；真实VPS/SPS/PPS/IDR
现已贯通解析、slice offset、60条phase-1命令及80写phase-2计划。3份VUI
反向控制使RPiVid累计96份；完整回归、配置隔离与ARM64构建通过；evidence
869个唯一源文件，ELF/raw SHA-256为
`b6c82bc8c2e5a9c43b7ccc78d263f4c7e7b8110b16e07017b55b6493eb36f089` 与
`4debc3ab5bd89a214bd3bdb6fa2a326c855d3da57caeca033f7fc2e5872a9c95`。尚无真机
提交或HEVC像素输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid受控真机解码诊断（ARM64构建与主机模型通过，真机尚未执行）：
新增 `--rpivid-decode-test`，内嵌105字节x265 64×64 IDR，组合clock11、独占
IRQ130、真实kmm六区DMA工作区、60条phase-1命令与80写phase-2计划。提交前启动
15秒PM看门狗，最多2秒轮询新active1/active2，完成后核对NV12_COL128中4096个
Y=16与2048个C=128；正常路径恢复时钟/IRQ/工作区并停表，无法确认停机时保留
工作区和看门狗等待复位。QEMU被配置拒绝，默认/QEMU无RPiVid符号或诊断字符串。
decode evidence 874个唯一源文件，ELF/raw SHA-256为
`d7aa3615677cc8999cf559736b1d702598a5ac0bb0c455829bda9090e3059adb` 与
`6e8c5730919535796317d8d9349d27ffb9e077c8fb039c7f59c254a202aeea44`；
默认真机/QEMU各834个源文件且无RPiVid符号。尚无真机运行结果，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC WPP行级作业（主机与ARM64构建验证，真机尚未验收）：
`BCM2711_RPIVID_HEVC_IDR_JOB`新增精确命令计数和最多17个CTB行的WPP序列；
无WPP仍为60条基线，WPP每增加一行按Linux顺序写入暂停
`STATUS/PROB_BACKUP/MODE/CONTROL`、`PROB_RELOAD`、带`row<<16`的`TILEEND`、
逐行`SLICE/QP/MODE/CONTROL`，宽度大于2 CTB时在末行暂停后写最终status。
256x256、CTB64、4列4行真实x265 WPP夹具生成100条命令；非对齐200像素高画面的
末行高度8、17行上限、缺少entry-point offsets拒绝均经ASan/UBSan验证。
phase-2因WPP不引入独立寄存器而继续以`NUMROWS`描述行数，runner按动态计数
校验命令区容量并在准备失败时清理构建器。139字节夹具SHA-256为
`f961c51a118837ae4e81f4690e1368ac69156c93be9812a83a6387c6a6a3c888`。
7份WPP源码突变被拒绝，使RPiVid累计103份反向控制；完整媒体/GPU/配置隔离/
QEMU冒烟回归与命令、解码、默认真机、QEMU四组ARM64构建通过。命令image
869个唯一源文件，ELF/raw SHA-256为
`4b8a7bab3c1cadbea59cbb603cb8f4f117578854a9d9156fa1849c646893cb0d` 与
`e666e38874763ab87367a68db3389d43668f554ff812e6be6504dd2fe92bb686`；解码
image 874个唯一源文件，ELF/raw SHA-256为
`f40e8eeb318a5f7c02f35d4b072031f017eba974a4cfcd5749e88800147b8af8` 与
`49fd2258e0d520dae6bc6ee11c9534c9c9976bcfaf1c39ff1e83e979fdaf7dd4`；
默认真机/QEMU各834个唯一源文件且无RPiVid符号，四个ELF的`nm -u`均为空。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-wpp-20261222-arm64`。
原60条真机诊断镜像未改变，WPP路径尚无真机执行或以硬件产生的帧证据，
`hardware_verified=false`；二十类硬件目标仍未全部完成。

2026-12-22 BCM2711 RPiVid HEVC平面tile网格作业（主机与ARM64构建验证，真机尚未验收）：
`BCM2711_RPIVID_HEVC_IDR_JOB`接受PPS解析后的tile列/行网格并校验求和与每项
非零；整幅单slice按raster顺序生成命令，1个tile为60条，每多一个tile追加
上一tile的STATUS、PROB_RELOAD及下一tile的TILESTART/TILEEND/SLICE/QP/MODE/
CONTROL共8条，2×2网格生成84条。坐标始终使用inclusive CTB，MODE以`0xffff`
为tile暂停值并只在该tile抵达图像右/下边界时置位；SLICE只在最右/最下tile
使用非对齐余宽/余高。同时开启tiles与WPP、错误网格求和、缺失entry-point
offsets均原子拒绝；phase-2不新增tile寄存器，继续由`NUMROWS`描述CTB行数。
Kvazaar 2.3.2（commit `e5f407fb94639e54ad9be62013d692dd0445fbbf`）生成的
351字节、512×256、CTB64、8位4:2:0、2×2均匀tile IDR夹具SHA-256为
`c1dd21728792db406158bf860c3711b78b39c068f74655b8410e1d6712878386`；
测试核对84条序列、3个entry points、500×200非均匀网格末tile宽度52/高度8、
错误求和与tile/WPP互斥。8份tile源码突变被拒绝，使RPiVid累计111份反向控制；
完整媒体/GPU/配置隔离/QEMU冒烟回归及命令、解码、默认真机、QEMU四组ARM64
构建通过。命令image 869个唯一源文件，ELF/raw SHA-256为
`bbc05f3cff328f2e28457ce4ed18321f9684f4c24af0e339fbbe77eea02f2567` 与
`324794e0ff57847ab356c6d047bb7fc5a99bed6daa6e586a1ae88c05241d7121`；解码
image 874个唯一源文件，ELF/raw SHA-256为
`4d7435307a5905517af2af1a5a3798034572b31d77e631fcbed7ef3e8ba4a1c8` 与
`ae667721d5b519844455bbd94d521c646875896f0d64800d588a6a2b7773b101`；
默认真机/QEMU各834个唯一源文件且无RPiVid符号，四个ELF的`nm -u`均为空。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-20261222-arm64`。
现有60条真机诊断序列未改，tile路径尚无真机执行或硬件帧证据，
`hardware_verified=false`；二十类硬件目标仍未全部完成。

2026-12-22 BCM2711 RPiVid HEVC多slice WPP作业（主机与ARM64构建验证，真机尚未验收）：
slice解析现支持非首独立IDR I-slice，严格读取IRAP no-output、可选dependent
flag和固定宽度`slice_segment_address`，dependent、零地址和越界地址不发布。
新增picture API接受1..17个按CTB行对齐、地址递增的独立slice，验证每片entry
points等于本片行数减一，并在写入任何命令或移动bounce游标前预检全部NAL、
直接DMA/bounce范围和容量。命令按Linux WPP多slice顺序补齐前片余行、最终
pause及前片STATUS，再为每片写位流、概率初始化、带`slice-id<<8`的消息块、
SPS/PPS/行起始与初始WPP项，最后补齐图像并写末状态；晚期flush/append失败回滚
命令数和bounce游标。runner的`prepare_picture`复用phase1→phase2完整状态机。
x265 WPP+`slices=2`的159字节256×256夹具两个IDR_N_LP地址为0和8、各1个entry
point，SHA-256为
`dde8af419b3aaa7709753647070ba89de6202aa9dbc1638044934c77ece4c538`，精确规划
152条phase-1命令；测试覆盖非首解析、正确边界顺序、slice-id、直接/bounce
预检、晚期flush回滚以及runner两级完成。13份新增反向控制使RPiVid累计124份；
完整媒体/GPU/配置隔离/QEMU冒烟回归与四组ARM64构建通过。命令image 869个唯一
源文件，ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码
image 874个唯一源文件，ELF/raw SHA-256为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；
默认真机/QEMU各834个唯一源文件且无RPiVid符号，四个ELF的`nm -u`均为空。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-multislice-20261222-arm64`。
多slice路径尚无真机执行或硬件帧证据，`hardware_verified=false`；tile多slice、
任意CTB起点与非IDR参考帧仍待完成。

2026-12-22 BCM2711 RPiVid HEVC tile多slice作业（主机与ARM64构建验证，真机尚未验收）：
picture API在tiles启用、WPP关闭时把固定宽度`slice_segment_address`映射到PPS
tile网格，要求slice从有序tile原点开始并覆盖一个或多个完整tile，最多17片且每片
entry points等于tile数减一；tile内部非原点地址不发布。S片T tile生成
`60*S+8*(T-S)`条命令，片内额外tile追加STATUS(2)/PROB_RELOAD及下一tile坐标/
QP/MODE/CONTROL，跨片边界写前tile末STATUS(1)，末片写图像末状态。Kvazaar
2.3.2生成的372字节512×256、CTB64、2×2均匀tile `--slices tiles` IDR夹具四个
slice地址0/4/16/20、各0个entry offset，SHA-256为
`7c00b35eca4bcdfc0d52919ef131b0ec9e6fd77c9c808bb8c04ee9b3d6b8694d`，规划
240条命令；每片2 tile的136条向量核对片内步进和边界状态。9份tile-picture
反向控制使RPiVid累计133份；完整媒体/GPU/配置隔离/QEMU冒烟回归及四组ARM64
构建通过。命令image 869个唯一源文件，ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码
image 874个唯一源文件，ELF/raw SHA-256为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；
默认真机/QEMU各834个唯一源文件且无RPiVid符号，四个ELF的`nm -u`均为空。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-multislice-20261222-arm64`。
tile多slice尚无真机执行或硬件帧证据，`hardware_verified=false`；tile内部起点、
任意CTB起点与非IDR参考帧仍待完成。

2026-12-22 BCM2711 RPiVid HEVC dependent WPP（主机与ARM64构建验证，真机未验收）：
slice解析记录并消费dependent flag，dependent段保留固定segment地址、entry
points与字节对齐；picture API允许PPS启用dependent、首片独立后的单行dependent
链，继承QP/SAO/去块/消息及SLICESTART。宽度>1的dependent行只写一条PROB_RELOAD，
初始entry省略BEGINTILEEND并使用本行TILEEND/CONTROL，每片19条命令。Kvazaar
2.3.2 `--slices wpp`的332字节256×256夹具首片独立地址0/3个entry offsets，后三
dependent地址4/8/12/0 entry offsets，SHA-256为
`302d36d8e3e5fe85ee75d094218caf7cdaa6951431b3c055b81bc9fe467bd7c3`，生成
136条命令。8份dependent反向控制使RPiVid累计141份；完整媒体/GPU/配置/冒烟
回归和四组ARM64构建通过；命令/解码image各869/874源文件，ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` /
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131` 与
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` /
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`。
默认真机/QEMU各834源文件且无RPiVid符号，四ELF `nm -u`为空。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-wpp-20261222-arm64`。
尚无真机执行或硬件帧证据，`hardware_verified=false`；dependent tile与非IDR仍待完成。

2026-12-22 BCM2711 RPiVid dependent-WPP受控真机诊断（ARM64构建通过，真机未执行）：
新增`--rpivid-dependent-decode-test`而保留原60条诊断；专用镜像使用2048字节
命令区、332字节夹具和136条多slice作业，沿用15秒PM看门狗、2秒轮询及完整恢复
路径，并核对首个64×256 COL128列的16384个Y=16与8192个C=128。dependent/command/
默认真机/QEMU镜像分别874/869/834/834个唯一源文件，四个ELF无未解析符号；默认/
QEMU无RPiVid符号或`RPIVIDDEPDECODETEST`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-decode-20261222-arm64`。
尚未真机执行，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC I/P slice解析（主机与ARM64构建验证，真机未验收）：
定义的VCL NAL现可解析IDR I-slice以及带POC、显式RPS和temporal MVP的非IDR
I/P-slice；P-slice进一步解析活动L0参考数、列表修改位、CABAC init、collocated
索引、完整加权预测表和merge候选数。B-slice、预测RPS、long-term、实际列表
修改、保留NAL及不支持的扩展原子返回错误；命令作业仍拒绝非IDR，避免把头部
解析误报为参考帧解码。用SHA-256
`1f0e90e3d7ca04b585b1e37834a7a700cb7a3180495995be39e55ba26be116d3`的
116字节x265双帧夹具验证真实TRAIL_R P片：POC=1、切片内显式RPS -1、used=1、
temporal MVP、collocated L0、权重分母7/−1和merge语法。新增10份反向控制使
RPiVid累计161份，完整媒体/GPU/配置/冒烟回归及四组ARM64 evidence通过；
命令/解码各869/874源文件，ELF/raw SHA-256为
`4534601f21bc562a7f2de0def423acad98459131e4b947f7dcfe81252ce06815` /
`6e33de416577a89a922f1d40e0150d3c9b73341e718812825ff78ce0021b53ba` 与
`a0ebd1a57f3146675595f58f27fc4836ef910df40607329113ed11e572911ae5` /
`d577512d40897a680ac851d003d3e283296300748b1572461972a7f174a66297`。
命令/解码RPiVid符号189/236；默认真机/QEMU各834源文件、零RPiVid符号，四ELF
无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-slice-20261222-arm64`。
尚无真机P帧像素或参考面输出，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC tile内独立起点：独立slice可在已有tile内按递增
CTB地址起点，完整重载概率和寄存器，SLICESTART/CONTROL用实际CTB，边界STATUS指
向前一CTB；同tile后一独立片按单tile段验证entry points，剩余步进按去重起始tile
计数，两独立片同tile向量为144条。完整媒体回归与四组ARM64构建通过，命令/解码
符号181/228，默认无符号；证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-inner-start-20261222-arm64`。
尚无真机结果，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC SPS显式RPS：解析最多16套显式short-term RPS，
保存负/正POC派生列表和used flags；预测型RPS、long-term及超限保持ENOTSUP且
失败不发布。3份RPS反向控制使RPiVid累计151份，完整媒体回归与四组ARM64构建
通过，命令/解码符号181/228，默认零符号。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-sps-rps-20261222-arm64`；
真机未验收，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid HEVC dependent tile（主机与ARM64构建验证，真机未验收）：
dependent slice可继续同一tile内的CTB，继承QP/SAO/消息/SLICESTART，不写概率、
QP或BEGINTILEEND，CONTROL使用实际CTB坐标，边界STATUS指向前一CTB。单独立tile片
后接一个dependent片、余三tile经历步进和最终状态的向量为102条命令；7份反向
控制使RPiVid累计148份。命令/解码镜像各869/874源文件，ELF符号181/228，默认
镜像无RPiVid符号，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-tile-20261222-arm64`。
尚未真机执行，`hardware_verified=false`。

2026-12-22 BCM2711 RPiVid tile多slice受控真机诊断（ARM64构建通过，真机未执行）：
新增`--rpivid-tile-decode-test`，以2048字节命令区提交372字节四slice tile夹具的
240条作业；保留15秒PM看门狗、2秒轮询、完整恢复与首个64×256 COL128列的
16384个Y=16/8192个C=128校验，输出`RPIVIDTILEDECODETEST`。tile/command/默认真机/
QEMU分别874/869/834/834源文件，四ELF无未解析符号，QEMU拒绝。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-decode-20261222-arm64`；
尚未真机执行，`hardware_verified=false`。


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
`RASPI4B_RPIVID_B_DECODE_SELFTEST`，仅在真机专用ARM64镜像启用，QEMU和普通镜像
拒绝。内嵌133字节x265三帧夹具（SHA-256
`860762283ef88284d018900b7cef84bed313cbeb9efadca17eb9a81d4e0bc795`），通过同一
DPB依次提交IDR槽0（POC0、60条）、P槽1（POC2、68条）和非参考B槽2（POC1、
76条），每个作业80写phase-2；核对三块黑帧、两个参考面保留，以及IDR后不输出、
P后输出IDR、B后输出B、flush输出P的显示顺序0→2→1。15秒PM看门狗覆盖三个2秒
有界轮询作业，正常恢复runner/phase/三表面/IRQ/clock/看门狗，不确定busy状态保留
DMA和看门狗。配置隔离及六组ARM64 evidence通过：B专用875源文件/277 RPiVid符号
（ELF/raw `26aba8fbea363ed6e2e2ed379341a4ac9263c65f756c75e1f4807a15d4d27db9` /
`8380ace5d64a53186c75282f40af1848121a54c789f6e908fdf2f505b6513a6f`），P专用
875/276（`7a482fc80e493ef69108c6b458ccfe7a1afd67dc985008e83b4b195e63ed2499` /
`f411f0bb397f5e5c76d4fd982d19046275b03fc76b26db1b365238e7c598c05f`），命令
870/228（`19184c4ba5f5b969861d6703a55add42871e127d1fa61fde9095df7b32e747fc` /
`0a712206f543998645ee9b0ee541233abb7e2adf7c7fa08a7a2cabbb9cef4664`），IDR
诊断875/275（`4dbcb13c5b18600fff340f3f607b6e44fb5430f845403c4c169e7a02d30e19cc` /
`c63fd4d330341485a6f450795c44565781d648a1e49cd8886f7eb430137f96db`），默认
真机/QEMU各834源文件且无RPiVid符号（ELF/raw分别为
`8f6b7ffdb1a3fcbf52c9b250d52decac07538a8962d1d1822e63ef24ec186816` /
`ba47c8f6dc722100fad2de6477e0621ab327313ec2f852589cc5cdcf6a3a5596` 与
`f80b4311e5cef2c00766103278d89583482014b73c91140bb79042bfcbf1668c` /
`8ef8d3cdfb6a790bee5d2c1b08b82e01c167b74f77d7874ecca3e20882a1d4f2`）。
六ELF均无未解析符号，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-decode-20261222-arm64`。
尚未上板运行该诊断，真实P/B硬件输出仍未验收，`hardware_verified=false`；下一步在
受控Pi 4B/overlay运行并保存串口、看门狗与三表面输出证据。

2026-12-22 BCM2711 RPiVid HEVC参考列表重排：P/B slice解析新增固定宽度
`list_entry_l0`/`list_entry_l1`、独立修改标志及已使用RPS图数上界检查；DPB把
负向/正向临时列表映射为最终L0/L1槽列表，并基于最终顺序计算
`no_backward_prediction`与collocated槽。P/B作业的槽号、完整POC、权重和偏移
随重排位置一致编码。9份新反向控制替换2份过期拒绝控制，使RPiVid累计212份；
完整媒体/GPU/配置/冒烟回归通过。六组ARM64 evidence无未解析符号：B诊断875文件/
279 RPiVid符号（ELF/raw `f0c456d262e79c850f7bc2eefa3d2273c8c442e41b9c0c3ce4014c1742baa2ba` /
`7ed1c81f78b0d4c3b4365dd6ee4867878f57bcd28b9be24bf91849f31240426f`），P诊断
875/278（`a94f9ac12cd19e0778d63223e37a2b566e9a47d6b9ea82b23781c3f657bc759a` /
`269b0b8f36a7635da48550e608e4483f985f152ce48b394191311df0795074f5`），命令
870/230（`1590b1dd9db80feb910f81df1033d5f2ef1a316f6d2eca8cf229948ff34622d8` /
`e88eddfdc01e85bea249151528bd3ce282b7ea6d3099395acbea2075825e3243`），IDR
诊断875/277（`688995960c6b0a9ab76af8e166abebc997dff3ab4e1b3828b1cce443dcf69b02` /
`4d24f1691b922cb43387364e81bb392901be921dc9c099facbb37bc077e93c5d`），默认
真机/QEMU各834文件、零RPiVid符号（ELF/raw分别为
`3b9842320abfeef8d92490999c6ddd178ca4fbae74152c06dbb7d2e135c204aa` /
`d3681255ea6554c4da37ebad47978cd97e54938f13bbcbcba87d6e723afe70dc` 与
`46225fe848e8d2f2af9ad689214b2bbe4d7113db36a07406622f770e991b00fb` /
`3775e14fa11c822345fd9384de5a5a70a20c18c1900fb0969d63318952797888`）。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-list-modification-20261222-arm64`。
这些仍是主机模型和ARM64构建结果，真实P/B输出尚未验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid HEVC预测型短参考集：SPS支持从前一集合预测的
short-term RPS，slice-local支持以`delta_idx_minus1`选择SPS源集合预测；两路均
解析有符号delta、used/use-delta位，派生S0/S1并校验有符号范围与16图上限。
8份新增反向控制使RPiVid累计220份，完整媒体/GPU/配置/冒烟回归通过。六组ARM64
evidence无未解析符号：B/P/命令/IDR诊断分别875/875/870/875源文件、284/283/235/
282个RPiVid符号；默认真机/QEMU各834文件且无RPiVid符号。B诊断ELF/raw为
`f8a03239ead0e0d7739868174584fa64c02d632f89a8332611b926c7afd335d2` /
`96a1c43676c4e630147ac9d355d96f869698713c8d3e7d8412aa8bc32475f7a4`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-predicted-rps-20261223-arm64`。
尚无真机该语法路径或真实HEVC输出验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid HEVC长期参考：SPS保存32项候选表，slice解析SPS/显式
条目及累计MSB cycle；DPB按当前MSB与cycle计算完整POC，保留全部当前LT条目并更新
long-term标记，将LtCurr追加在short-term之后构造最终L0/L1，最终顺序继续驱动列表
修改、no_backward、collocated与作业消息。8份新反向控制使RPiVid累计228份，完整
媒体/GPU/配置/冒烟回归通过。六组ARM64 evidence无未解析符号：B/P/命令/IDR诊断
分别875/875/870/875源文件、287/286/238/285个RPiVid符号，默认硬件/QEMU各834
文件且无RPiVid符号。B诊断ELF/raw为
`bcdf7d84fa0bb01d1131b60b6b45391b017478605b2880667573e477d26da0c0` /
`7754ab2c3c49f002814328a7de50b0692fb744497c020f1e1b12226ed8dec63d`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-long-term-refs-20261223-arm64`。
真机长期参考流和输出尚未验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid长期参考硬件标志：按Pi Linux RPiVid参考描述符定义，现把
当前LT used槽映射到bit4，并保持weighted位与槽号/POC组合。新增1份反向控制使
RPiVid累计229份，完整媒体/GPU/配置/冒烟回归通过。六组ARM64 evidence无未解析
符号，B诊断ELF/raw为
`8e69fabcd4cd2d8cfbcbb39e6c8294e205a4c357ce04ffa5f013b4f34f9aeb14` /
`b472f04c3281a1f93c10db60a86b2d4f92c29988da7bb2ad2c181b133ff31267`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-lt-descriptor-20261223-arm64`。
真机长期参考输出仍未验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid HEVC缩放矩阵解析基础：SPS解析默认/显式矩阵和DC，PPS
解析继承或覆盖矩阵；1份新反向控制使RPiVid累计230份，完整媒体回归与六组ARM64
evidence通过，六ELF无未解析符号。B诊断ELF/raw为
`701438946e85dec28141d43fe4b8aa51e81e22a0d5612caf5cf044db8f2988e1` /
`399d5a5b2e17fa8d79077ec4eac76b24dd1dedad32d5e2b9b1c2509836daf9c2`。
硬件1016条缩放寄存器写尚未接入，作业仍显式拒绝；证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-scaling-parse-20261223-arm64`，
`hardware_verified=false`。

2026-12-23 持续流接入Pi 4B摄像头服务：capture拆出receiver start与sensor start
两段，服务在frame_count用户帧后追加1帧dummy工作区，并调用持续绑定。首次
read在Unicam上电后先建立IRQ134/135和双缓冲队列，再打开传感器流；等待循环
服务FS/FE事件并从READY FIFO交付USER帧，后续read复用仍在运行的流水线。
release释放USER但保持stream active；close停止IRQ后停止sensor/Unicam、abort
队列并排空READY；故障恢复重建IRQ/Unicam/模式/capture并清空未交付帧。主机
新增2场景/5份反向控制，总回归313场景/76份；完整ARM64配置881对象，强制
服务/流/字符节点API ELF零未解析，ELF/raw SHA-256为
`a43c3747b685d26bb8f82321137a628fc8f7b0ea7406c3850639f6aa87fdabf2` /
`f02e8827fdc8213664442c97e0adf4d1244bf8eb66b5b833ca4b2e0cc3d28c55`。默认
`raspi4b-cli`无新增符号，`--camera-boot`镜像包含IRQ/stream链且启动仍不stream。
尚无真机连续帧、DMA换页、GIC事件、dummy真实路径或像素验收，
`hardware_verified=false`。

2026-12-23 摄像头工作区与完整服务：新增默认关闭
`RASPI4B_CAMERA_CAPTURE_SERVICE`。显式start先解析camera overlay和Unicam，
要求所选csi_index等于camera资源记录；在probe供电/I²C前分配32字节对齐、
32位DMA范围且CPU/DMA恒等的连续1..8帧工作区，然后初始化固定池、识别/配置
传感器、建立绑定并注册`/dev/camera0`，不自动启动流。正常关闭依次注销节点、
关闭capture/binding、池、Unicam、摄像头probe并释放工作区；故障/部分关闭
保留对象并可显式重试，打开描述符阻止恢复和释放。公共字符层新增不依赖文件
描述符的`bcm2835_camera_capture_dev_recover`。主机新增5个ASan/UBSan场景和
6份源码反向控制，总回归291场景/46份反向控制；完整ARM64配置877对象，强制
服务/设备/绑定ELF保持完整依赖链且零未解析，ELF/raw SHA-256为
`6529d6367854f3ac6255f86721218ab25320d7247168cffc151fd25942bbdad0` /
`bc84e1d8c5e243401dbd124f3935f1e85051a119bdedb54343c0f05afb7182f4`。默认
`raspi4b-cli`库/镜像无新增符号。尚无boot入口、真实heap/DMA工作区运行、实际
节点/DMA/GIC帧队列、完整V4L2、连续帧或真机摄像头ID/模式/像素验收，
`hardware_verified=false`。

2026-12-23 摄像头联合采集事务：`RASPI4B_CAMERA_CAPTURE`将固定sensor mode转为
Unicam捕获配置（IMX219 1640×1232/3296或OV5647 640×480/1280，2-lane RAW10、
unpack10→pack16、非连续clock），先启动receiver再启用传感器stream；传感器流
启动失败立即停receiver并保留FAULT。wait委托Unicam有界轮询并传播底层fault；
stop先写并回读sensor standby，再停receiver；recover先确保standby，再recover/
close Unicam。主机9场景与3份源码反向控制通过；完整ARM64联合配置873对象，
强制probe/capture ELF带入45个相关API且零未解析，ELF/raw SHA-256为
`3df8cc3240067e85ad82139c3d411925401f3861c1524b5c3095d20213afa758` /
`7a748cce0896b69bb31a227468b6be3a232b579d8a02fb572b5cfd69c6bc1190`。
尚无帧缓冲/节点/DMA队列或真机stream/像素验收，`hardware_verified=false`。

2026-12-23 摄像头固定工作区缓冲池：新增默认关闭
`BCM2835_CAMERA_BUFFER_POOL`，无动态分配地把调用者32字节对齐CPU/DMA区间分成
1..8帧，核对官方模式、每帧大小、总范围和32位DMA上界。状态仅允许一个CAPTURE；
complete进入FIFO READY，take进入USER，release归还FREE；generation递增并跳过0
回绕，健康close拒绝任何仍占用帧。联合capture通过start_pool自动预留/提交帧，
停止或恢复在硬件确定关闭后才abort，故障期间保持DMA归属。主机271场景/30份
反向控制通过；完整ARM64配置874对象，强制ELF带入53个probe/capture/缓冲/
传感器/Unicam API且零未解析，ELF/raw SHA-256为
`5466e633bafa8701abd13fb795caa1829b6135cd16dbb317d5d811568157b160` /
`ef9380d052702fad8b90778bcdf26575bfd51131c880fc08322354e39344e179`。尚无
实际物理内存分配/映射、字符节点、DMA中断或真机连续帧验收，
`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid HEVC PCM配置：SPS解析PCM位深/块尺寸/滤波标志，作业
按实际字段编码SPS1并解除PCM拒绝；定向主机用例通过，真机未验收。

2026-12-23 BCM2711 RPiVid单-slice P/B缩放因子命令：接入0x2000起1016条写，
P双参考作业命令数76→1092；WPP/tile及多slice仍拒绝缩放，真机未验收。

2026-12-23 BCM2711 RPiVid单-slice IDR缩放因子命令：实现对角线扫描还原与
16×16/32×32/DC展开，输出0x2000起1016条寄存器写并把IDR计数增至1076；P/B与
WPP/tile仍拒绝缩放，真机未验收，`hardware_verified=false`。

2026-12-23 BCM2711 EDID只读命令镜像：新增`--edid-cli`真机flat专用构建，启用
`RASPBERRYPI_EDID`、firmware mailbox与BSP firmware/GPIO/regulator/clock/reset、
CPRMAN和`RASPI4B_EDID`/`RASPI4B_EDID_CLI`，在late init注册
`edid status|read`。启动阶段不读取EDID、不改变HDMI模式或像素；`status`只返回
上次成功读取的内存快照，`read`执行一次有界mailbox读取并输出解析摘要。
ARM64构建包含`raspi4b_edid_read`与`g_raspi4b_edid_command`，`nm -u`为空，
ELF/raw SHA-256为
`0580e8e8c0d0ae7d6c492cc235fbf2fd1c044660fd0b4396c2dd9d73c113861a` /
`26d71301b64bf42b2c3d8181d75aae4f601e33431eae89d59b31a3a4c3f6c277`；
QEMU拒绝该选项，普通/QEMU镜像不启用命令。尚无真机命令执行、真实显示器EDID、
HPD、HDMI模式/像素或画面验收，`hardware_verified=false`。

2026-12-23 BCM2711 firmware framebuffer设备镜像：新增`--framebuffer-dev`，
组合mailbox framebuffer、surface、字符设备与`RASPI4B_FRAMEBUFFER_EARLY`/
`PLATFORM`/`BUS`/`DEV`。arm64堆发布前申请640×480 RGB32缓冲并按返回物理起点
截断堆；late init接管该缓冲，注册`/dev/fb0`并保留有界原始读写、seek、flush与
只读元数据ioctl。修正early/platform配置未链接`raspi4b_mailbox.c`的问题，
ARM64镜像含`raspi4b_framebuffer_early_reserve`、`raspi4b_mailbox_resources`、
`raspi4b_framebuffer_dev_register`和`/dev/fb0`，`nm -u`为空；ELF/raw SHA-256为
`31fc65599a1c7664d3e9a7be80a5f9ca353385b312f71b70f3b0e3f3e6dd6384` /
`132b0c5690fb749018f3bcf2f7852c5ee280e199a3694d6265287857d52df19e`。
QEMU拒绝该选项，普通/QEMU镜像不启用节点；镜像不绘制图样、不改HDMI模式、
HPD、blank或时序。尚无真机堆截断、VFS、物理画面、模式切换、mmap/pan/blank/
vsync、overlay、rotation、硬件光标或故障恢复验收，`hardware_verified=false`。

2026-12-23 BCM2711 I2S有限TX诊断镜像：新增`--i2s-tone`，启用真实I2S设备组合、
xosc、48 kHz/16-位立体声TX、150次共4800帧frame-packed方波及restore/close。
镜像只在整个过程成功后输出
`I2STEST DONE frames=4800 writes=150 restored=1 visual=unverified`；失败执行
recover_close并报告`I2STEST FAIL ... recovery=reboot-required`。该镜像不注册
`/dev/i2s0`，与`--i2s-boot`互斥，QEMU和普通镜像无入口。7组I2S主机模型测试
通过；ARM64构建854个编译单元且`nm -u`为空，ELF/raw SHA-256为
`2724a0f742691f785b3960a4b66f398ad78650cc1a1c81699d59e192fe2c9681` /
`3c13d6891d81a232b9d27a81b67a19dab4d33aca69963cee16395b8053f30a26`。
尚无真机PCM时钟、引脚、DMA、接线电气、示波器波形或接收器验收，
`hardware_verified=false`。

2026-12-23 BCM2711 GPIO会话镜像：新增`--gpio-cli`，组合DEV_GPIO、BCM2711
GPIO/GPIO IRQ/pinctrl、RASPI4B pinctrl、GPIO node/node-IRQ及shell会话，并在
late init仅注册`gpio status|open|close|recover`。GPIO2..27可显式选择float、
up、down、输出拉低/拉高，或rising/falling/both边沿；输出要求调用者提供原始
latch断言，边沿先安装GIC145/146路由再发布`/dev/gpioN`，close/recover先关闭
节点再关闭路由并保留失败重试。启动不占用或驱动引脚。QEMU、SMP及`--gpio-test`
组合被拒绝。完整GPIO/pinctrl/IRQ主机回归通过；ARM64镜像844个编译单元、
`nm -u`为空，ELF/raw SHA-256为
`e1b70b75f21190dceeeb1c467693e15153549fc25abaa94ad9ed191d49616b27` /
`fd644aadae20896340f7d386a4647e0fc768479f72c960cae4c0799cd7937f3d`。尚无
真实排针接线/电平、电气串联/上下拉、GIC边沿、任务信号实机投递或长期并发与
故障恢复验收，`hardware_verified=false`。

2026-12-23 BCM2711 LED管理镜像：新增`--led-cli`，组合firmware mailbox/GPIO/
LED/regulator/clock/reset/CPRMAN与LED控制会话。late init仅注册
`leds status|open|restore|act/pwr on|off`，启动不写LED；显式open后改变ACT/PWR，
写回读核对，restore/close按会话恢复原始状态，恢复失败保留会话重试。QEMU/SMP
拒绝该组合。固件与LED shell主机回归通过；ARM64镜像846个编译单元、`nm -u`
为空，ELF/raw SHA-256为
`831003c686ee0b89848c599afae1687b652b25007e4d8b12e9f21a06d8ef968d` /
`3c9325a7be36e02253d02bdf646bad7fa902e451c4aee1f2992ccb280bde46b2`。尚无
真机LED电平、外壳命令与恢复验收，`hardware_verified=false`。

2026-12-23 BCM2711 OTP只读镜像：新增`--otp-cli`，只读验证当前DTB的
otp/customer/private三块并通过mailbox分块读取；`probe`仅输出字节与非零计数并
擦除内部缓冲，不提供写入。启动不访问OTP，QEMU/SMP拒绝。OTP core/resources/
shell主机回归通过；ARM64镜像841个编译单元、`nm -u`为空，ELF/raw SHA-256为
`06e5425d76ffd82a4758898befb1c5e6104ec4948a05f8fdc458debc35751330` /
`6b09bc6f1c19f3db9c9f45dfbbad3de030b6d803845ecbca3e8d95589f39a437`。尚无
真机OTP读取、mailbox恢复或熔丝布局验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid多slice P/B WPP与tile：新增
`bcm2711_rpivid_hevc_dpb_prepare_slice()`、prediction-picture计数/追加API和
runner `prepare_prediction_frame()`。1..17个同类型独立P/B切片可使用WPP或
平面tile；每片都经DPB解析并生成自己的参考列表、权重与过滤消息，首片后写入
一次缩放寄存器，行/ tile边界沿用Linux命令序列。追加前验证所有切片属于同一
DPB generation/current slot/POC/RPS/长期状态/输出与参考面；当时仅
支持独立预测切片，dependent由后续阶段扩展。真实x265 WPP双slice P作业168条（缩放1184条）、B作业164条和2×2
tile双slice P作业152条通过；runner prepare核对168命令/phase1及80写phase2，
完整媒体ASan/UBSan和反向控制通过。ARM64 B诊断镜像875编译单元、321个RPiVid
符号，`nm -u`为空；ELF/raw SHA-256为
`7f603faaddd3be2e0ec32c6cf5707c6ec11764754301c72a891c812364835bd9` /
`5f4ee8c1494df1ffb8d6b2864bf4963d282efb2b0c5206e925f96a1b7a6ec5ad`。尚无
真机多slice预测、延迟或HEVC像素验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid单slice P/B tile与WPP：预测作业在首个独立P/B slice
上支持平面tile或无冲突WPP；当时仅支持单slice独立预测并拒绝tile+WPP同时启用，后续阶段已扩展多slice与dependent。
消息header采用DPB解析得到的L0/L1、长期参考、权重和过滤字段，缩放寄存器写在
header之后、几何命令之前。tile路径为后续tile重算局部宽度/高度并写
STATUS/RELOAD/TILESTART/TILEEND/SLICE/QP/MODE/CONTROL；WPP路径执行与IDR相同
的宽度暂停、概率备份/重载和逐行边界。计数和追加都要求精确entry-point数量，
所有几何/容量检查在写命令前完成。主机覆盖P 2×2 tile+缩放1102条、B 2×2
tile 100条及P 4×2 CTB WPP 78条，完整媒体回归和新增反向控制通过。ARM64
B诊断镜像875个编译单元、304个RPiVid符号，`nm -u`为空；ELF/raw SHA-256为
`c916bffb16e40e62fbec225b2b9b2e06df319a68ccd1b5d88ac08debfb82b268` /
`4ecc7bc0397daff12b7106425873d0eb128a97fccbc3aae34d20b095b529e4d4`。尚无
真机P/B tiled/WPP码流、延迟或HEVC像素验收，`hardware_verified=false`。

2026-12-23 BCM2711 RPiVid dependent P/B切片：在WPP和平面tile预测picture中
支持首片独立后的dependent段。dependent必须由PPS启用，WPP仅允许单CTB行依赖，
tile仅允许同一tile内依赖；几何、slice_base/QP与预测消息继承最近独立片，DPB
只对独立片准备并核对整帧一致性。WPP在宽画面发PROB_RELOAD、省略BEGINTILEEND
但保留QP；tile依赖省略概率/QP/BEGINTILEEND。slice header继续写切片号和继承
消息。四切片WPP链168条、tile依赖/独立混合178条通过，runner核对168命令与
80写phase2；新增3项dependent反向控制与完整媒体回归通过。ARM64 B诊断镜像
875编译单元、321个RPiVid符号，`nm -u`为空；ELF/raw SHA-256为
`1874fbea1ef977d826bdafa3ac3f81e18396b5ebacb20ddfd2e63cfb85022ac1` /
`e9a5269158b05c88eb2ae133e2ca8cebd332ce369ed94a152fe57e9540b6ffc7`。尚无
真机dependent预测、并行依赖链或HEVC像素验收，`hardware_verified=false`。

2026-12-23 BCM2711 CSI/DSI运行时DTB资源：新增默认关闭的
`RASPI4B_CSI_DSI_RESOURCES`及只读解析器，不接入boot、shell、设备节点或硬件
访问。解析器验证Pi 4B board和活动`/soc`，识别UNICAM CSI0/1与DSI0/1；禁用
节点只标present/active，不要求其资源完整。活动CSI核对主/控制MMIO、GIC
IRQ134/135、CPRMAN LP clock46/47、固件VPU clock4、PM domain12/13和CSI1
双lane上限；活动DSI核对窗口、GIC IRQ132/140、三路CPRMAN clock及PM
domain17/18。CPRMAN、firmware clock和PM provider必须精确唯一且cell合法，
所有phandle经唯一解析。

endpoint本端须为唯一`port/endpoint`或`ports/port/endpoint`，远端必须活动、
形状合法且双方remote-endpoint互指；桥接设备拥有其它端口仍可接受，本端多
端口、自环、断链、指向控制器或禁用节点则拒绝。data-lanes实值必须为1..4中
严格递增且不重复；CSI本端必须声明并与可选远端一致，DSI允许无lane桥接，
两端均声明时必须一致；clock-lanes若存在只允许0，clock-noncontinuous必须
为空布尔属性。任何失败保持调用者输出不变，成功结果中保留节点、endpoint、
窗口、IRQ、clock、domain、lane与时钟连续性供后续lifecycle层使用。

主机以`./tests/csi/run_tests.sh`编译真实解析器和libfdt，50个ASan/UBSan
场景覆盖四控制器同时活动、DSI bridge多端口、CSI `ports`远端、基础DTB禁用
状态和各类格式/关系故障。专用ARM64配置含835个编译单元；普通/默认镜像零
CSI/DSI资源符号，单独强制保留解析API的`sinxos-init-csi-dsi-resources.elf`
（0个未解析符号）和raw SHA-256为
`45f4e4844494dc6812214714b45180e24052371294df2c9bd062dcae65eab377` /
`0b9168dd6cb8baca5eea8b29c6e40b93f2f57f6735233927db2984a88aab91d9`。
没有MMIO映射、clock/power/GPIO/IRQ获取、控制器/DMA/CSI接收、DSI时序、
KMS或真实overlay/摄像头/显示器验收，`hardware_verified=false`。

2026-12-23 BCM2835/BCM2711 Unicam捕获核心：新增默认关闭的`BCM2835_UNICAM`
公共驱动，接收已成功解析的CSI0/1主窗口和独立密码gate地址。initialize读取并
保存21项受管配置及gate原值，不写寄存器，只接受未启动的控制器。start在调用
方确认VPU/CSI持续时钟、PM、pin、cache和传感器已就绪后，验证32位32字节对齐
DMA区间、stride、data-lanes、data type、unpack/pack、地址及总长度；只开启
本事务lane gate，依次配置lane/模拟/接收/pack/image ID/DMA/stride并逐字段
回读。DRM/媒体栈、传感器I2C、pinctrl、电源和时钟频率不由该核心改变。

`wait_frame`以调用方轮询上界读取STA，overflow返回ENOSPC，其它packet/line
错误返回EIO；PI0或BUF0_RDY完成后读取IBWP并验证落在目标缓冲内，再写回观察
到的W1C状态，成功前不发布frame。正常stop先验证配置未漂移，再开启/核对
transaction gate并关闭lane/output，随后恢复原配置及原gate并逐项核对；
recover_close不信任漂移但先确认gate可用，失败保留FAULT与所有权。主机97个
ASan/UBSan场景覆盖1..4 lane、连续/非连续clock、CSI1上限、模式/窗口边界、
超时/状态/IBWP错误、启动漂移、MMIO读写错误以及start/stop每个写位置在写入
生效前后故障，5份错误源码突变均编译成功后被拒绝。专用ARM64配置835对象，
默认libdrivers/镜像无Unicam符号，强制七API ELF零未解析；ELF/raw SHA-256为
`1543032486c04052a4d226a51352e5e5e888d2275a3662d20c4f624c57304f74` /
`9c0cf43773a5915b55ea354314af57df0cd73c0dfece1a4c39f582fbf3565058`。
尚无实际Unicam MMIO读写、VPU/CSI频率、电源/引脚、缓存维护、传感器CSI-2流、
中断或真实像素/帧验收，`hardware_verified=false`。

2026-12-23 Unicam平台事务封装：新增默认关闭的`BCM2835_UNICAM_DEVICE`，初始
化仅保存core回调、平台prepare/release、DMA前后缓存回调及CPU/DMA描述，不访问
硬件。start先校验CPU地址和完整32位DMA窗口再prepare，随后before_dma、core
initialize和start；任何一步失败均按core→platform逆序清理，清理失败保留FAULT
与已取得资源。wait只在core成功完成且after_dma成功后原子发布frame；stop按
core stop→健康platform release→uninit顺序，外部漂移或平台失败保留归
recover_close显式处理。主机18个ASan/UBSan场景覆盖两轮复用、部分失败、写入
生效/未生效、缓存及清理失败、IRQ拒绝和恢复重试，3份源码突变被拒绝。专用
ARM64配置编入836对象；默认libdrivers/镜像零Unicam符号，强制14API ELF零未解析
符号，ELF/raw SHA-256为
`e04b4652040d57982aa1427f74a1034dfdd9e7d402d825f7e1270348243c4fd4` /
`2e4d41364beb5a5d32545f6bb71cc0ef4821015f27a2ff30f7ca557f5c6c288c`。
尚无Pi 4B具体power/clock/pin/cache provider绑定、实际cache线宽处理、传感器
流、节点或真机帧验收，`hardware_verified=false`。

2026-12-23 Pi 4B Unicam原生MMIO与控制器：`RASPI4B_UNICAM_NATIVE`依据已验证的
活动CSI0/1资源限制直接MMIO，只允许Unicam核心窗口白名单偏移及独立密码lane
gate，IBWP不可写，全1读报EIO，写后执行DSB；DMA前后检查完整CPU和32位物理
区间并失效身份映射缓存。25个主机场景覆盖资源拒绝、每个白名单偏移、非法写、
gate及cache边界，3份源码突变被拒绝。

`RASPI4B_UNICAM`为显式Pi 4B组合，不在boot自动运行。initialize只解析并绑定
一个选定活动CSI；start创建单域固件power session、取得VPU clock4所有权并
按需启用，要求实测VPU不低于250MHz（连续稳定仍由调用者承诺），再从振荡器
独占CAM0/1且不超过100MHz，之后才访问Unicam。release按CAM→VPU→电源逆序；
CPRMAN自动恢复失败而保留的lease会被追踪并在显式recover中再次归还。15个
控制器模型场景、3份源码突变拒绝，完整ARM64配置855对象；默认库/镜像无
Unicam符号，强制ELF保留25个core/device/native/controller API且零未解析，
ELF/raw SHA-256为
`c58477752be14ad3f40f15e63184c6f73719c3c83160372d18454eaa362934af` /
`09e65c8cc5f17d5d02ba3de5632e660321312f95c3bd45c775175b6f8049521e`。
尚无真实电源/VPU/CAM寄存器操作、传感器I2C与stream控制、pin/regulator、GIC/
DMA队列、节点、overlay启动或实际帧验收，`hardware_verified=false`。

2026-12-23 IMX219/OV5647传感器transport：新增默认关闭
`BCM2835_CAMERA_SENSOR`，复用OS `i2c_master_s`。固定IMX219地址0x10、OV5647
地址0x36及16位大端寄存器地址，限制频率100..400kHz；identify分别只读
0x0000=0x0219与0x300a/0x300b=0x56/0x47，不隐式soft reset。stream控制只操作
0x0100，采用读→必要写→回读，已有目标状态幂等，任何I2C/回读不确定保留FAULT；
recover_stream_off显式写standby并验证。主机10个分组ASan/UBSan场景、2份源码
反向控制及专用ARM64 835对象/强制5API零未解析通过，默认库/镜像无sensor符号，
ELF/raw SHA-256为
`719ba448d108457c349ff14f6af8717c58cad682f9134ae34e07e4d9aa33fecf` /
`c94c6abc668d9a92de0a4b3c602ade7609233e65e83d086e5828dfea1251474b`。
尚无具体上电/复位时序、完整模式表、外部GPIO/时钟/regulator所有权、实际I2C
bus绑定或真机芯片/stream/帧验收，`hardware_verified=false`。

2026-12-23 Pi 4B摄像头overlay资源：新增默认关闭
`RASPI4B_CAMERA_SENSOR_RESOURCES`，只读解析当前运行时DTB。支持唯一活动
IMX219(0x10)/OV5647(0x36)位于i2c0mux通道0/1，核对24/25MHz唯一fixed XCLK、
三项活动fixed supply，以及主supply指向firmware expgpio line0..7的active-high/
enable-active-high电源控制。结合活动CSI0/1资源沿remote endpoint祖先链核对
传感器真实连接，禁用/缺失节点只保留present/inactive。18个ASan/UBSan场景及
3份错误源码突变拒绝通过；专用ARM64配置编入837对象，强制解析API ELF零未
解析，默认库/镜像无资源符号。尚无GPIO上电、真实I2C总线、完整模式表、CSI
DMA/节点或真机摄像头验收，`hardware_verified=false`。

2026-12-23 Pi 4B摄像头真实探测事务：新增默认关闭`RASPI4B_CAMERA_PROBE`，
把overlay资源、firmware expgpio和真实I²C board串成显式识别流程。initialize只
读取描述/坐标，不触I²C或GPIO；identify核对GPIO原状态和output/active-high配置，
按需上电并读回，使用调用者连续VPU范围初始化I²C0mux/BSC/引脚/时钟，再通过
传感器transport只读IMX219/OV5647芯片ID。close先关闭传感器和健康I²C board，
核对无外部供电变化后恢复原GPIO；任意部分/不确定失败保留资源，recover先使
已识别传感器进入standby，再恢复I²C/引脚/时钟并写回验证原供电状态。主机16个
ASan/UBSan场景和3份源码反向控制通过；完整ARM64配置862对象，强制4API探针
ELF实际带入解析器与5传感器API且零未解析，默认库/镜像无探针符号。尚无完整
模式表、stream/pixel、CSI DMA/节点或真机摄像头ID验收，`hardware_verified=false`。

2026-12-23 摄像头固定2-lane RAW10模式：IMX219配置1640×1232（Unicam输出
stride3296），OV5647配置640×480（stride1280）。模式写入前保存所有目标原值，
应用common/lane/window/format/binning序列；OV5647 reset后注入5ms delay。完成
时回读mode/lane/尺寸/格式关键值，任一读/写/校验失败逆序回滚并复读；回滚失败
锁存FAULT并清除configured。Pi 4B probe暴露configure、绑定up_udelay；sensor
13分组/4突变、probe 19场景/3突变通过。完整ARM64配置862对象、强制ELF包含
解析器与8传感器API且零未解析，ELF/raw SHA-256为
`a16873f27ac00d5aac35cb567faa5f98dd0e3fdc01b1b29457b92a334452cbb3` /
`a55891b7a3e62bf27cab4d330714c97f208e7813985b0d7ab6c580cc1d57469e`。尚无
联合Unicam/传感器stream、真实像素、CSI DMA/节点或真机模式验收，
`hardware_verified=false`。

2026-12-23 摄像头同步捕获字符设备及Pi 4B绑定：新增默认关闭
`BCM2835_CAMERA_CAPTURE_DEV`，注册0444只读单打开节点；以IDLE/READING/
DRAINED/FAULT状态区分首读取帧、短读保持同一USER帧、读尽待释放和锁存故障。
每次取帧使用100000次有限轮询，下一次read/close才释放USER帧；STATUS和显式
RECOVER ioctl报告状态/清除可恢复故障，普通失败读取保留最后错误并返回
`-EUCLEAN`。注销拒绝打开、未释放或故障对象，VFS注销错误保留对象。新增默认
关闭`RASPI4B_CAMERA_CAPTURE_DEV`，逐帧按start_pool→wait→take_ready→stop
执行，确认硬件停止后才发布帧；恢复先关闭sensor/Unicam，再释放USER帧，然后
按Unicam initialize→probe configure→capture initialize重建，并可从Unicam
已关闭但abort失败的部分状态重试。主机新增10个ASan/UBSan场景和10份编译
成功反向控制，总回归281场景/40份反向控制；完整ARM64配置876对象，强制5个
新增API ELF带入完整绑定与依赖链且零未解析符号，ELF/raw SHA-256为
`496e18bc2f6f6b2633aaf779ec282a1cd9e785d1f21201e082367636486073ad` /
`057022683b35d7b28772222f0ed8d9611804362939d08fec2b493d9a99ec4204`。默认
`raspi4b-cli`库/镜像不包含新增符号。尚无boot节点、实际静态工作区映射、DMA/
IRQ帧队列、完整V4L2、连续帧或真机摄像头ID/模式/像素验收，
`hardware_verified=false`。

2026-12-23 摄像头显式启动镜像：服务增加`CSI_AUTO`并拒绝overlay之外的CSI，
新增默认关闭`RASPI4B_CAMERA_CAPTURE_BOOT`及`--camera-boot`。专用镜像在late init
的PM/固件初始化完成后启动两帧工作区服务，识别/配置传感器并注册
`/dev/camera0`，启动时不stream或采集；成功/失败均标记`visual=unverified`，
脚本拒绝QEMU。主机新增自动CSI正反用例后为291场景/47份反向控制；专用ARM64
flat镜像875个唯一编译单元、零未解析符号，反汇编确认
`board_late_initialize`调用`raspi4b_camera_capture_service_start`，ELF/raw
SHA-256为
`a55fe200438f5384e2f4ebd115aec8ba5bc11ef59539c94f74a198552f3aed4e` /
`5b3406e5816c5092662ec3f895c7d0749e47e8d678baa993edf8034fb706f27e`。默认
`raspi4b-cli`镜像无摄像头服务符号、CAMERA0字符串或未解析符号。专用镜像尚未
在真机运行，heap工作区、供电与I²C、IMX219/OV5647 ID/模式、VFS首帧/连续帧、
DMA/GIC队列、完整V4L2和物理像素均未验收，`hardware_verified=false`。

2026-12-23 Unicam独占GIC中断层：新增默认关闭`BCM2835_UNICAM_IRQ`和
`RASPI4B_UNICAM_IRQ`。start在capture核心active后独占GIC，先屏蔽控制器已知
事件并仅清除本事务拥有的陈旧状态，验证ICTL/ISTA后配置FS/FE/IBOB/LIP事件
并最后启用GIC；ISR只核销实际观察到的enabled位，保留无关pending并支持
peek/take。运行期arm可重配事件集；正常stop先关GIC、清mask/status并恢复
core编程的ICTL，再由core执行健康漂移检查和stop；故障恢复不恢复不确定mask，
只在成功quiesce后detach。Pi 4B绑定校验CSI0/1与GIC134/135并接真实native
MMIO和GIC注册接口。主机新增6个ASan/UBSan场景及9份反向控制，总回归297
场景/56份反向控制；完整ARM64配置879对象，强制14个IRQ API ELF零未解析，
ELF/raw SHA-256为
`e0146a4c5c05479fa0ae801abdeb8adcfb60aadafd093b169b9cf2aaec11a7e9` /
`306b6d1fdc897ecb2dc3e0f3ca41b0b1dc87fc02edf9fe195053091ede2959f3`。默认
`raspi4b-cli`镜像无Unicam IRQ符号或未解析符号。中断层尚未组成DMA帧队列、
接入捕获字符路径或产生/消费真实硬件事件，真实GIC134/135、连续帧和像素仍
未验收，`hardware_verified=false`。

2026-12-23 Unicam非轮询完成与IRQ帧桥：核心新增`complete_frame`，单次读取
STA/IBWP验证PI0或BUF0_RDY、错误状态与活动DMA范围，未就绪返回EAGAIN，
MMIO/指针歧义保留FAULT；平台封装在帧发布前执行after-DMA缓存维护。新增
`bcm2835_unicam_irq_wait_frame`桥，只有观察FE/IBOB才触发完成，EAGAIN消耗
当前事件并在有限期限内继续，故障/超时保留既有stop/recover路径。主机核心
100、设备20、IRQ/桥5场景，新增5份反向控制，总回归303场景/61份；完整
ARM64配置880对象，强制完成/设备/控制器/IRQ桥ELF零未解析，ELF/raw
SHA-256为
`852e7047be818200e1612cdbadbb8ce4cf32c08e9fb02d630e73eb2fc85af820` /
`3b47eab7aeee25b9897797d18cc0b73e4b31591d237e0511f53a98108e6d5306`。默认
`raspi4b-cli`镜像无新增符号。该桥尚未接入生产字符服务或多缓冲持续stream，
真实GIC触发、寄存器重装、连续帧和像素仍待验收，`hardware_verified=false`。

2026-12-23 Unicam双缓冲持续流：新增默认关闭`BCM2835_UNICAM_STREAM`。池状态
增加当前CAPTURE与下一QUEUED；FS预约下一FREE并预装IBSA0/IBEA0，FE验证并
退休当前帧后晋升队列帧，无FREE时使用调用者dummy DMA。合并FE+FS按FE先处理；
重复FS、IBOB、程序/完成/缓存/IRQ停止失败保留当前与队列内存，必须先恢复
IRQ、停止硬件再显式abort。核心102、设备22、缓冲池4、流队列3场景，新增
10份反向控制，总回归311场景/71份；完整ARM64配置881对象，强制流/池/完成
ELF零未解析，ELF/raw SHA-256为
`78c94080ae6f9cef81de0ec9402b3848b0b93a4a7af72af455cb1095e036c4ed` /
`3a7ac538c8378ba90ca5d21e7022be9f504b8d9b116ab22099a8b7a10245231a`。默认
`raspi4b-cli`镜像无新流队列符号。该队列尚未接入Pi 4B单帧字符服务或唤醒
读取，生产路径仍为有限轮询，真实GIC连续帧和像素未验收，
`hardware_verified=false`。

2026-12-23 摄像头HPWORK下半部与原生帧映射：Unicam ISR现只核销owned状态并
排队HPWORK；Pi 4B worker在任务上下文服务双缓冲队列、发布READY并唤醒按原
100ms预算换算tick的阻塞读，未做ISR内帧完成或缓存维护。关停/恢复先解绑通知
再同步取消，工作标志在中断临界区排空，避免重入和丢事件；`--camera-boot`
显式组合`SCHED_WORKQUEUE`，修复ARM64链接遗漏队列实现的问题。字符设备新增
`poll`以及仅支持`PROT_READ|MAP_SHARED`整帧的`mmap`，映射期间固定USER帧，
fd关闭不释放映射，显式`munmap`才调用后端release；flat空间没有逐页只读保护，
该接口仍非完整V4L2。当前17组主机测试输出311场景、92份编译成功反向控制；
专用ARM64镜像、HPWORK/poll强制ELF及帧映射强制ELF零未解析，默认镜像隔离。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-camera-mmap-20261223-arm64`，
强制ELF/raw SHA-256为
`8d598ee12291a2539ff9e085138a38eec82b739de09d8a467db28981160ee87e` /
`b926e995085d684293c1e2e04aee8522b2b98471036ffdc3bc0dc92b12c6596d`；板卡当前串口
无输出且网段无在线设备，尚缺真实heap/DMA、GIC、poll和mmap读回验收。`hardware_verified=false`，全部20类
硬件目标和其余USB3、Wi-Fi、音频、DSI/KMS/HDMI缺项继续保持。

2026-12-23 帧缓冲映射：`/dev/fb0`现支持与surface同尺寸的`MAP_SHARED`整缓冲
映射，并按open权限校验PROT_READ/PROT_WRITE；关闭描述符不释放映射，独立映射
计数阻止注销。`msync`只刷新已验证的映射子范围，`munmap`移除记录、全缓冲flush
并释放计数；登记失败回滚。flat空间同样不提供强制逐页写保护。`tests/video`
新增5份编译成功反向控制，完整视频回归通过；`--framebuffer-dev` ARM64 raw镜像
和强制mmap/msync/munmap及framebuffer API ELF零未解析，默认镜像隔离。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-framebuffer-mmap-20261223-arm64`，
强制ELF/raw SHA-256为
`d28bbbbd2e68b62d6ac52ac54f5a98416b2b26a6b652926cb972709959b57007` /
`5c76328fed577f7ea69e537b403a8659ea9b5f9e26d2446023394a7bb30926fd`。
`hardware_verified=false`；物理显示器、模式/EDID/HPD、page flip、vsync、blank
和完整HDMI/DSI/KMS尚未完成，全部20类板载硬件目标保持未完成。

2026-12-23 帧缓冲Blank控制：firmware framebuffer核心新增`Blank Screen`
mailbox tag 0x00040002，要求单字响应精确回显0/1；`/dev/fb0`经可选backend
回调提供FBIOSET_BLANK，支持标准UNBLANK/NORMAL/VSYNC_SUSPEND/HSYNC_SUSPEND/
POWERDOWN等级，无回调返回ENOTSUP。公共fb.h不再把FBIOSET_BLANK误放在overlay
专属配置内。协议没有get tag，所以不保存/恢复未知原blank状态，关闭也不猜测
unblank。新增5份反向控制，视频回归与`--framebuffer-dev` ARM64镜像通过，
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-framebuffer-blank-20261223-arm64`，
强制ELF/raw SHA-256为
`b63062ceaee3d56519c52db874c8a5e49ec2981c8391464b2aa48e8eda8285ce` /
`a1256668803a70a667045a7bfcc7ce50f36095cb32b192b005d269e847f4717b`。
`hardware_verified=false`；真实显示器blank/unblank、HPD、模式/时序、page flip、
vsync和HDMI/DSI/KMS仍缺，全部20类硬件目标保持未完成。

2026-12-23 CPRMAN多路时钟组：新增1..4路互异固定父源lease组，初始化无MMIO，
acquire在同一controller reservation下逐路配置，失败逆序回滚并将输出速率延迟
到整组成功；释放/回滚不可确认时保留剩余lease、reservation和FAULT供显式
重试。单lease、enable及provider替换拒绝组占用期间夹入。三路PWM/GP0/GP1
主机模型、4份反向控制、完整clock回归和强制五API ARM64 ELF通过；没有真实
外设、板级DSI时钟provider或示波器验收，证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-cprman-group-20261223-arm64`，
强制ELF/raw SHA-256为
`26a29a2aa6f105d56942894d56f93b7ab05aff4419c719de38b17cc18320452c` /
`828515a5f3bb1dcace9cfb82135946f8af01f501edf2aa48629e795c35cf6458`。
`hardware_verified=false`。

2026-12-23 DSI控制器核心：新增默认关闭的BCM2711_DSI视频模式核心，参考固定
Linux v6.6 vc4寄存器定义独立实现DSI0/DSI1映射、ID、格式/lane divider、完整
D-PHY CLT/DLT计算、AFE/PHY/DISP1/DISP0编程、逐写回读和故障后只进不退的
display→port→lane清理。主机覆盖两种variant、连续/非连续时钟、坏ID、写失败、
读回腐蚀与恢复，新增4份反向控制；ARM64专用配置和强制七API ELF零未解析，
默认镜像无DSI入口。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-core-20261223-arm64`，
强制ELF/raw SHA-256为
`80f7074fa81376c104c20603333ac6db601b28bd43bf461ea39a53a6faf4bc39` /
`f4006d1e7c401e4945b65d990d848a2102af34d38b454e6af91c54b1d7e9a1cd`。
尚无板级clock/power/GPIO/panel provider、命令包、TE、背光、HVS/KMS或真实显示器
验收，全部20类硬件目标未完成，`hardware_verified=false`。

2026-12-23 DSI DCS传输：新增DCS short write0/1、long write及1/2字节read，支持虚拟channel和low-power，长payload按命令/pixel FIFO宽度拆分并限制1024字节。完成/错误位按DSI0/DSI1 variant扫描，响应核对ECC/CRC/DET/截断及VD/DT，失败清理TX/FIFO并恢复中断掩码；主模型覆盖短/长包、双variant、坏响应、HSTX超时和FIFO清理，8份反向控制及强制九API ARM64 ELF通过。尚无真实面板命令/读回、板级provider或显示验收，`hardware_verified=false`。

DCS阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-dcs-20261223-arm64`，强制ELF/raw SHA-256为
`2c114d442f92aa0acd6afe3e9774b8dd4389702d2566f7a03ac718d0ebbcf403` /
`d012c720f5e402c9788ddfacfe51b2fc50b632ea920bf9e61afcfabc1d08f40a`，`hardware_verified=false`。

2026-12-23 PLLD DSI通道时钟：新增PLLD_DSI0/1受控整数分频事务，不修改共享PLLD速率；要求通道原本关闭，保存CM/通道状态，选择1..256分频、脉冲LOAD并回读输出，release前检查PLLD父速率漂移，按disable→恢复divider/CM顺序归还，失败保留lease/FAULT。主机模型与4份反向控制、完整clock回归及强制五API ARM64 ELF通过；没有DSI escape/pixel CM组合、真实面板时钟或示波器验收，`hardware_verified=false`。

PLLD DSI阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-plld-dsi-clock-20261223-arm64`，强制ELF/raw SHA-256为
`8d40fd73d28aede9cee31e3a6289109363f3e6772dd3511bce0677cb97fed7a6` /
`7eca4d846ecf784785d2640e3f15a28d6b82544c4702c5e2c2eec6f27a4fdb06`，`hardware_verified=false`。

2026-12-23 Pi 4B DSI原生适配：`RASPI4B_DSI_NATIVE`验证活动DSI0/1精确IRQ、MMIO、三路时钟ID、PM域、lane/clock连续性并绑定通用DSI核心。初始化和资源拒绝路径无MMIO；白名单拒绝任意非拥有寄存器/ID写/全1总线，DSI1只读ID的0x8c一后字特例显式限定。主机模型和4反向控制、完整video回归、ARM64专用配置/强制API ELF通过；没有真实clock/power/GPIO/panel事务、面板命令或显示验收，`hardware_verified=false`。

DSI原生适配阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-native-20261223-arm64`，强制ELF/raw SHA-256为
`c5c77b487a7128e64649bc956ffb336e84eafc2190f30288fee2122a8ceaeb5d` /
`ab79573207ecbd8a353d77bc8db5738d14433fe5fdc2a816b6de09c689ddf5e6`，`hardware_verified=false`。

2026-12-23 DSI三路时钟会话：CPRMAN现可在同一lease内取得PLLD_DSI通道、PLLD_PER派生的escape分数时钟及DSI byte派生的pixel mux。原有运行的CM时钟拒绝改配，三路失败逆序回滚，释放先验漂移并恢复CM再恢复PLLD通道。双variant、父源/CM故障、范围拒绝及重试模型、8份PLLD反向控制与强制四API ARM64 ELF通过；尚无真实power/GPIO/panel provider或面板/像素验收，`hardware_verified=false`。

DSI三钟阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-clocks-20261223-arm64`，强制ELF/raw SHA-256为
`bf01baa1fe0a159b586a9d643d01b3a1fc6544f948ac9e5b4c0c15c7f408018e` /
`eeb69e74ca331d629c21bd4bbbec9ddfc60bd6f65b40b747140d0c2dba0fb8a8`，`hardware_verified=false`。

2026-12-23 DSI板级会话：新增默认关闭的`RASPI4B_DSI`，将活动DSI0/1资源、
固件电源域17/18、PLLD-DSI/escape/pixel三路CPRMAN、原生MMIO白名单和通用
DSI/DCS核心接入同一个显式事务。初始化和绑定不访问硬件；start先核对时钟
范围，再快照/开启电源、初始化并取得三钟、识别控制器，只有调用者请求时才用
实测PHY频率开启视频端口。任一阶段失败都保留已取得的资源与FAULT；stop严格
执行停视频→释放三钟→恢复电源，recover_close只继续清理，不重放启动动作。
模型覆盖DSI0/1、可选视频、DCS收发封装、中断上下文拒绝、电源/时钟/ID/视频
阶段故障、失败后保留的时钟租约、三阶段停止失败及重试重启；7份源码反向
控制全部拒绝。完整video回归、`--dsi` 864对象ARM64镜像和强制28 API ELF
零未解析通过，默认镜像无DSI provider/native/core入口。当前仍缺面板GPIO
复位/供电/背光、真实初始化序列与响应、TE、DSI IRQ消费、HVS/KMS及真机
显示验收，`hardware_verified=false`，全部20类硬件目标保持未完成。

DSI板级会话阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-session-20261223-arm64`，强制ELF/raw SHA-256为
`838a7fca0151d177c2709adefddc5ef4f6ec8dca9d047048b49aa9083726eb5f` /
`eb23e91054c39a0cf2ddc08a81e7d3b6c4ba3de232ff5565abcdda1b2aea7c4d`；
证据含完整video/clock回归、7份provider反向控制、864对象ARM64构建、28 API强制ELF及
默认/普通镜像符号隔离，`hardware_verified=false`。

2026-12-23 DSI面板时序层：新增默认关闭的`BCM2711_DSI_PANEL`，不猜测板外
接线或厂商命令，仅执行调用者提供的DCS init/off表和注入的reset/supply/
backlight/delay操作。初始化无硬件访问，验证每表最多128条、DCS参数最多1023
字节、单条延迟、复位/供电延迟及整个启停组合最多10秒。start按供电稳定→
断言/释放reset→init表→open背光；stop先关背光，再执行off表、断言reset、
断电。部分失败保留FAULT和已触及侧带状态；recover_close只关闭可能开启的
背光、断言reset并断电，不重发面板命令或重新上电。7份源码反向控制被拒绝，
完整video回归、`--dsi` 865对象ARM64镜像及强制33 API ELF通过，默认镜像
无面板入口。尚无具体panel表、DTB GPIO/regulator/backlight绑定、TE或真实
时序验收，`hardware_verified=false`，全部20类硬件目标保持未完成。

DSI面板时序阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-20261223-arm64`，强制ELF/raw SHA-256为
`af847e6e9a72d11ec2c0e9dbcf2f19f9128c7e52e194fa830c338fda11a6ecf0` /
`8cb059b7e6888aec87aa0a49688488e756a04696f246db32ed55ec947bc9cd0d`；
证据含完整video回归、7份panel反向控制、865构建步骤、33 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI错误中断层：新增默认关闭的`BCM2711_DSI_IRQ`及
`RASPI4B_DSI_IRQ`。固定上游DSI0/DSI1 `INTERRUPTS_ALWAYS_ENABLED | FIFO_ERR`
掩码和超时子集，板级wrapper严格绑定DSI0 IRQ132/DSI1 IRQ140与对应控制器。
初始化不接触硬件；arm要求视频active，先独占所有者、attach、屏蔽并保存
INT_EN、清自有陈旧错误、安装精确错误掩码并读回，最后开放GIC。armed期间拒绝
DCS、核心stop/uninitialize/recover，避免轮询DCS与ISR争用INT_STAT/INT_EN。
ISR只确认实际出现且被拥有的位并复查，随后禁用GIC、记录pending/observed；
协议错误区分ETIMEDOUT/EIO，读/写/核对失败隔离控制器。健康stop只恢复验证
无漂移的INT_EN，未处理的拥有错误或GIC/MMIO失败保留所有权；recover_close
仅屏蔽并清除自有状态、解绑和释放owner，显示/时钟/电源仍由DSI provider的
显式恢复链清理。11份源码反向控制被拒绝，完整video回归、`--dsi` 867对象
ARM64镜像及强制49 API ELF通过，默认镜像无IRQ入口。尚无真实GIC132/140、
MIPI错误、具体面板接线或像素验收，`hardware_verified=false`，20类目标保持。

DSI错误中断阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-irq-20261223-arm64`，强制ELF/raw SHA-256为
`68f1ab2f6c79ae78f8da3375111ccb1bc4c76c4f39a2d9ccda94a6e32725e3c6` /
`13c7bb305d6cce6583d104f9dbad06633761733dfb8b537ee167fc611c371e6c`；
证据含完整video回归、11份新反向控制、867构建步骤、49 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI板级面板生命周期：新增默认关闭的`RASPI4B_DSI_PANEL`，将
DSI session、IRQ binding和调用者侧带回调组合为一个显式事务，仍不接受未知
GPIO或面板型号。初始化只验证controller/IRQ一致性和延迟/命令表边界，不触
硬件。start先启动DSI视频，再执行面板供电、复位、DCS初始化与背光，最后
可选arm IRQ；stop先disarm IRQ，再用活动DCS发送off表并关闭侧带，最后停
视频/时钟/电源。失败保留阶段，recover先解除IRQ，再做不发送DCS的面板侧带
清理，最后走DSI恢复；下游失败后可以在IRQ对象已清空的状态下继续重试。
8份源码反向控制被拒绝，完整video回归、`--dsi` 868对象ARM64镜像及强制54
API ELF通过，默认镜像无lifecycle入口。尚无真实DTB GPIO/regulator/backlight
绑定、具体panel命令/响应、TE、HVS/KMS或像素验收，`hardware_verified=false`，
20类目标保持未完成。

DSI面板生命周期阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-lifecycle-20261223-arm64`，强制ELF/raw SHA-256为
`d5d0a2f04dd9df60de30cdec2b849d5c213fbd89f66006276ad82ed1d6391096` /
`f0d68769669e7a8f81077cd3e93db2eae149a512f650078200ee6a50ddcc1588`；
证据含完整video回归、8份新反向控制、868构建步骤、54 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI面板DTB资源：新增默认关闭的`RASPI4B_DSI_PANEL_RESOURCES`，
只读查找与调用者compatible匹配的活动面板并验证其与活动DSI0/1 endpoint的
直接或ports-container链路。匹配但禁用/未连接为present/inactive；多活动匹配
或非互惠图原子拒绝。可选reset-gpios/enable-gpios各要求唯一活动BCM2711
header GPIO控制器、2-cells、pin2..27、active-high/low与完整12字节spec，
并拒绝同一pin复用；可选backlight phandle只验证活动节点，不绑定驱动。
21个真实libfdt场景和7份源码反向控制通过，完整video回归、`--dsi` 869对象
ARM64镜像及强制55 API ELF零未解析，默认镜像无入口。尚无pinctrl租约、GPIO
输出、PWM/regulator背光操作、具体panel表或真机验收，`hardware_verified=false`，
全部20类目标保持未完成。

DSI面板资源阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-resources-20261223-arm64`，强制ELF/raw SHA-256为
`ce37cd972f9ed40db6ab03afbb5c7bb70288e3fe322e930c8ef3ed1f73e6a30f` /
`442b09b7adf6c66d15c36375c270427d28c2f2891fdff7c3241a0cd7988bad3a`；
证据含完整video回归、7份新反向控制、869构建步骤、55 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI面板GPIO租约：新增默认关闭的`RASPI4B_DSI_PANEL_GPIO`，将
DTB reset/enable引脚作为一个BCM2711 pinctrl租约管理。初始化不访问硬件，要求
调用者明确断言每个present引脚的原始隐藏latch；acquire阶段拒绝ALT、其他占用和
IRQ上下文，并在取得整组lease后先预装reset asserted与enable off（按DT
active-high/low），再允许sideband回调逐脚写输出并核对。restore先恢复原
mux/pull和已知latch，再释放lease；输出、apply、restore或release不确定失败
保留FAULT与所有权供显式recover_close重试。真实pinctrl模型覆盖两极性、单脚、
占用/ALT、逐写失败、反复恢复与状态回归；7份源码反向控制被拒绝，完整video
回归、`--dsi` 873对象ARM64镜像及强制63 API ELF通过，默认镜像无入口。尚无
PWM/regulator背光驱动绑定、真实GPIO电气波形或面板验收，`hardware_verified=false`，
20类目标保持未完成。

DSI面板GPIO阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-panel-gpio-20261223-arm64`，强制ELF/raw SHA-256为
`bbcb94e8ee7d42a4feebc6e57d7b4c985aaea7e8744dcf7ed084aa2eeb8ae35a` /
`075456de24225255c9fe3801e8ecd9124df32e163af1645d0bec0252f459c2eb`；
证据含完整video回归、7份新反向控制、873构建步骤、63 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI显示组合：新增默认关闭的`RASPI4B_DSI_DISPLAY`，把运行DTB
面板资源、DSI session、独占IRQ、面板DCS/lifecycle与pinctrl GPIO组合为一个
显式事务。初始化只构造软件对象，无GPIO/MMIO/GIC/时钟/电源操作；start先
取得reset/enable的完整lease并预装安全输出，再按视频→面板→IRQ顺序启动；
stop按相反顺序排空，最后恢复引脚；recover按面板/视频→GPIO前进，并可在
panel recovery或GPIO recovery失败后仅重试剩余阶段。健康close逐层关闭
panel/GPIO/IRQ/DSI对象。7份源码反向控制被拒绝，完整video回归、`--dsi` 874
对象ARM64镜像及强制68 API ELF零未解析，默认镜像无入口。尚无实际命令表装配、
PWM/regulator背光、TE、HVS/KMS/像素管线或真机显示验收，`hardware_verified=false`，
20类目标保持未完成。

DSI显示组合阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-display-20261223-arm64`，强制ELF/raw SHA-256为
`cff5094990682f0e7020a64b983503318a6219fe65f0d8bb80932138eef608f1` /
`9389211088070a9e46d797768d65141e9447378ece12950ee0313de39f5e9cfc`；
证据含完整video回归、7份新反向控制、874构建步骤、68 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 DSI面板PWM背光：面板资源现将可选backlight phandle升级为严格
`pwm-backlight`描述，验证精确PWM0/1 phandle、16字节pwms、channel0/1、非零
纳秒周期与normal/inverted极性。新增默认关闭的`RASPI4B_DSI_PANEL_BACKLIGHT`，
用显式max-clock契约打开已有独占PWM session，在实测parent_hz上把周期圆整为
2..UINT32_MAX cycle range；on写满占空、off写0且保持同一极性与通道启用，
不猜亮度百分比。restore保留session并恢复原始PWM快照，close健康清理，fault
session走PWM recover_close。资源模型28场景及7份背光反向控制通过，完整video
回归、`--dsi` 882对象ARM64镜像及强制75 API ELF零未解析，默认镜像无入口。
该适配器尚未合成到DSI显示生命周期，无真实PWM周期、亮度或面板验收，
`hardware_verified=false`，20类目标保持未完成。

2026-12-23 DSI背光生命周期接入：`RASPI4B_DSI_DISPLAY`现组合GPIO与PWM两个
独立上下文，通过display包装后的reset/enable/backlight回调传给面板层。start
先GPIO acquire，再PWM session acquire，然后面板/视频/可选IRQ；stop先由面板
关闭背光与视频，再release PWM，最后restore GPIO。recover按面板侧带、PWM、
GPIO顺序前进。PWM适配器新增release，可在恢复原快照并关闭会话后保留已验证
描述符以支持再次start；close才清空。display反向控制增至11份且全部拒绝，
完整video回归、`--dsi` 882对象ARM64镜像及强制76 API ELF零未解析，默认镜像
无入口。仍无真实PWM周期/背光亮度、自动panel命令表、TE、HVS/KMS/像素管线或
真机显示验收，`hardware_verified=false`，20类目标保持未完成。

DSI背光组合阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-backlight-lifecycle-20261223-arm64`，强制ELF/raw SHA-256为
`77508867d84521421f6e00023144b6330c537efbe0cf736fd8ed6ae2aa35ea84` /
`fb6c943848d3ae639ead30d78934e3937ab18ab6448261c554862321c34de7b3`；
证据含完整video回归、11份display反向控制、882构建步骤、76 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

DSI背光阶段证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-backlight-20261223-arm64`，强制ELF/raw SHA-256为
`41a167d94ffe62b54f63888ddd562dc4291fd69fda71d14f4ce7a01d179f5c40` /
`996f1a51a0d59e409768d48c99569c6e0bf9d58cfec468938b7445b7518999d3`；
证据含完整video回归、28资源场景、7份背光反向控制、882构建步骤、75 API强制ELF及默认/普通镜像隔离，
`hardware_verified=false`。

2026-12-23 BCM2711 HVS5扫描核心：新增默认关闭的`BCM2711_HVS`，以固定
Linux v6.6 `vc4_regs.h`/`vc4_hvs.c`/`vc4_plane.c`/`vc4_crtc.c`的SHA-256为
契约，独立实现HVS5通道0..2的单平面全屏线性XRGB8888/ARGB8888扫描输出。
核心在首次写前核对三个通道均禁用并保存全局mux/控制、COB与通道快照，
按HVS5布局写COB、8字平面DList与END，使用ARGB alpha/黑色填充或XRGB固定
不透明alpha，逐写barrier/回读并把通道ENABLE放在最后。健康停止确认FIFO空
后还原；写、回读、预检或停止故障保留ACTIVE/FAULT，recover只禁用并按快照
清理。10份源码反向控制被拒绝；完整video回归、Clean `--hvs` 845步ARM64
镜像、强制6 API ELF零未解析和默认/普通镜像隔离通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hvs-core-20261223-arm64`，
强制ELF/raw SHA-256为
`2e5ce46bec5a8770a1613f2b8d776fdaede6b66a0457bae77b1658e108bf6db1` /
`795c6ede913540d958bc583733bbcce175092527b798a7218c0f6bcf01e6fc98`。
尚无板级HVS资源、clock/power/IRQ、PixelValve时序、实际缓冲所有者、真机
执行或物理像素，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 Pi 4B HVS板级资源：新增默认关闭的`RASPI4B_HVS_RESOURCES`，
只读匹配当前DTB唯一的`/soc/hvs@7e400000`。当前基础运行时DTB中节点disabled，
解析结果present/inactive且不验证其余属性；active要求`/soc ranges`翻译后的
`0xfe400000/0x8000`、GIC SPI 97高电平IRQ129和唯一firmware clocks id4，
无`clock-names`，并拒绝当前层不拥有的`power-domains`。29个libfdt场景
（含实际基础DTB）、9份源码反向控制、完整video回归、Clean `--hvs` 846步、
强制7 API ELF零未解析及默认/普通镜像隔离通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hvs-resources-20261223-arm64`，
强制ELF/raw SHA-256为
`c579d2942a0972a43de04a19b420688f92eea7fc0c20a2064db432e03dfa5e94` /
`45871ba91ae4251634cf7497a23a818ed60b48cc6fb14e661ca7ca37ea51a067`。
尚无HVS MMIO/core clock会话、PixelValve时序、HVS IRQ或真机像素，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 Pi 4B HVS显式时钟/MMIO会话：新增默认关闭的`RASPI4B_HVS`。
初始化只绑定active资源、firmware core clock与HVS5核心；直接MMIO严格放行
HVS控制寄存器和`0x4000..0x7fff` DList区。start先在取得时钟前验证
framebuffer，再初始化并独占core clock 4、保留原状态、按需开启，随后才向
HVS写入；stop先禁用/还原HVS再恢复clock，失败保留各层供正向恢复。9份源码
反向控制、完整video回归、Clean `--hvs` 857步、强制14 API ELF零未解析和
默认/普通镜像隔离通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hvs-session-20261223-arm64`，
强制ELF/raw SHA-256为
`57b6f6c299bd043a2cb8281c9dfda424af2d9025b9e52db6e8905c7dec8a1e2c` /
`e2a92d9f2d311940472fee977c981efcab9ff857c57323b5536b3860295660d5`。
core clock为独占租约，当前不能与Unicam并发持有；尚无HVS IRQ、PixelValve、
帧缓冲分配或真机像素，`hardware_verified=false`，全部20类硬件仍缺。

2026-12-23 BCM2711 PixelValve DSI时序核心：新增默认关闭的`BCM2711_PIXELVALVE`，
以固定Linux v6.6 `vc4_regs.h`/`vc4_crtc.c`为契约实现PV0/DSI0和PV1/DSI1
非隔行扫描。PV0和PV1均为1 pixel/clock、64字节FIFO；核心核对24bpp或
DSIV_24格式、FIFO满阈值46、DSI时钟选择、BCM2711 no-swap mux、精确水平和
垂直消隐、HACT_ACT以及可选双时钟倍率。start快照全部写寄存器，逐写回读，
最终依次启用CONTROL.EN和V_CONTROL.VIDEN；stop先清VIDEN、等待20ms、复位
FIFO/EN并还原快照，失败保留ACTIVE/FAULT供正向恢复。9份源码反向控制、完整
video回归、Clean `--hvs` 858步ARM64镜像及强制21 API ELF零未解析通过。证据
位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-20261223-arm64`，
强制ELF/raw SHA-256为
`10502324d9a22cb8e6829c6d0ebe8f201e4c0eb3b1daf26e9c5ba917b5435663` /
`a7587e3c656dde4fbe40018a6be633a3fc353a62aba5b30ec81146b236e31d03`。
尚无板级窗口/clock所有权、IRQ/vsync、page flip、HVS/DSI联合输出或真机像素，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 Pi 4B PixelValve资源：新增默认关闭的
`RASPI4B_PIXELVALVE_RESOURCES`，只读核对PV0..PV4精确翻译窗口和GIC IRQ，
拒绝当前层不拥有的clock/reset/power属性。PV1与PV4共享IRQ142；固定v6.6
表记录各自HVS输出、可用通道掩码、FIFO深度和每时钟像素数，包含PV2/HDMI0、
PV3/VEC、PV4/HDMI1，避免只实现DSI特例。25个libfdt场景（含当前基础DTB）、
7份反向控制、完整video回归、Clean `--hvs` 859步及强制22 API ELF通过。证据
位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-resources-20261223-arm64`，
强制ELF/raw SHA-256为
`057cce5e97d6d55704fa3aa37c028944f05e1e567adf52f85d3b37695da952e1` /
`d04a4da4484661e9455080c572292e4c681a8f96886a6d881f1e3b16935e115a`。
尚无板级PixelValve MMIO/通道组合、IRQ/vsync、HDMI/VEC控制器或真机像素，
`hardware_verified=false`。

2026-12-23 端到端DSI显示管线组合：HVS输出路由补齐output0/1固定路径与
output3/4/5的DSP3/4/5 mux；PV0/DSI0和PV1/DSI1现可经白名单直接MMIO运行，
并新增`RASPI4B_DSI_PIPELINE`组合HVS、PixelValve及既有DSI/面板/GPIO/背光
生命周期。start按HVS→DSI/面板→背光灭→PV→背光亮，stop按背光灭→PV（含
20ms）→HVS→DSI/面板；失败保留已触及阶段并仅向前恢复，背光直控仅在已取得
所有权且几何层健康时执行。framebuffer尺寸必须等于PV活动时序，DSI时钟limits
仍由调用者给出并须与面板时序一致。HVS累计14份、PV会话7份、管线8份反向
控制全部拒绝；完整video回归、`--dsi-pipeline` Clean ARM64 889步及强制33 API
ELF零未解析通过。综合证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-pipeline-20261223-arm64`，
强制ELF/raw SHA-256为
`46fc6276602ebbdcd34422e27bb17ccc0c059f44b586d4bdbd9fa592292d834f` /
`2df18ff08a3635ac6d13d871954ed6be14eec9010cd2a073674c248d0bcba677`。
仍无帧缓冲DMA/映射所有者、自动像素时钟推导、HVS/PV IRQ、vsync/page flip、
TE、KMS、HDMI/VEC控制器或真机像素，`hardware_verified=false`，全部20类硬件
目标仍未完成。

2026-12-23 显示管线DMA表面适配：`RASPI4B_DSI_PIPELINE`新增
`raspi4b_dsi_pipeline_start_surface`，从既有映射帧缓冲表面读取DMA bus地址、
宽高、pitch、pixel order和alpha，不改变分配所有权。当前仅接纳BGR顺序：
ignored alpha映射HVS XRGB8888，enabled alpha映射ARGB8888；RGB顺序与
reversed alpha明确拒绝，尺寸必须等于PV时序。整表面在HVS启动前执行cache
flush，flush失败不触显示硬件。强制链接暴露并修复framebuffer/surface依赖，
Clean `--dsi-pipeline`现为891步；管线反向控制累计12份，完整video回归和强制
34 API ELF零未解析通过。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-pipeline-surface-20261223-arm64`，
强制ELF/raw SHA-256为
`e86a44525b927cb6b1b4672cac03593e8294fafb3c09b2b69074daf641f49ff2` /
`e92dcc3896c002550d84487d2f1568416deba87cc1678df7f75e29e6fb8421e5`。
仍无自动像素时钟推导、HVS/PV IRQ、vsync/page flip/TE、RGB/reversed alpha、
KMS、HDMI/VEC控制器或真机像素，`hardware_verified=false`，全部20类硬件目标
仍未完成。

2026-12-23 PixelValve事件与VSync中断：PixelValve事件核心现按位独占INTEN、
保存旧掩码、只清实际挂起的自有W1C事件，并把ISR观察事件交给任务上下文
take。共享路由将PV0/2/3分别接GIC IRQ141/133/138，PV1/PV4共用IRQ142；
142仅当两个端口都active或有显式quiet证明时开放，虚假中断/MMIO故障会屏蔽
该线并置FAULT。Pi 4B绑定只接受同控制器的PV0/PV1会话；DSI管线可arm VSync，
DSI0直接使用141，DSI1需调用者确认PV4静默。停止依次关GIC、恢复INTEN、
解绑事件后再停PV和背光；存在未取事件时stop返回EBUSY。事件、路由、绑定和
VSync共23份反向控制、完整video回归、Clean `--dsi-pipeline` 894步及强制
65 API ELF零未解析通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-irq-20261223-arm64`，
强制ELF/raw SHA-256为
`7341b53ad6f6a1e416bbc812751085fd2672aed9dce283173f10eff25978ffc7` /
`18bf390cff893ac779a3eb3fb26f2cba5eb3f52a25acfb3ffdb7b073f34fed9b`。
尚无真实GIC/时序波形、PV2..4板级时序会话、page flip/KMS/TE或物理像素，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 BCM2711 PixelValve全五路：PixelValve核心和Pi 4B板级包装现在
覆盖PV0/DSI0、PV1/DSI1、PV2/HDMI0、PV3/VEC、PV4/HDMI1。固定上游参数
分别采用1/1/2/1/2 pixels-per-clock、FIFO 64/64/256/64/64、时钟选择
0/0/1/2/1；FIFO满阈值得到46/46/238/46/32。HDMI不接受显式双时钟，DSI与
VEC按上游规则编码pixel repetition。
隔行时序现写偶/奇场寄存器，场延迟按上游公式并由17位字段约束；VEC在
htotal=858时采用odd-field-first，其他隔行模式先偶场。板级MMIO白名单补入
even场与INTEN/INTSTAT，IRQ绑定可接纳五端口。HDMI0/HDMI1/VEC普通、双时钟
和隔行精确值、快照恢复及拒绝路径通过；PixelValve反向控制累计12份全部拒绝，
完整video回归、Clean `--dsi-pipeline` 894步及强制65 API ELF零未解析通过。证据
位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-all-ports-20261223-arm64`，
强制ELF/raw SHA-256为
`ca9624734662cfe39ae64fda24d5bb99471291d17eea49c64052ae83835b12be` /
`21d30f728e4d2ebfd0cded91ef0530d8cd28610cc0f132724dd64a6ce6ff1356`。
尚无HDMI/VEC encoder、HPD/EDID模式策略、音频、page flip/KMS或物理像素，
`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 BCM2711 VEC复合视频编码核心：新增默认关闭的`BCM2711_VEC`，
按Linux v6.6固定寄存器契约覆盖NTSC、NTSC-443、NTSC-J、PAL、PAL-60、
PAL-M、PAL-N和SECAM，并校验对应858/864行、4像素倍数和垂直边界。start
保存十四个将修改寄存器，依次执行WSE/soft reset、公共配置、模式配置、
BCM2711 DAC配置、可选定制子载波和DAC上电，最后写`VEC_CFG.VEC_EN`；全部
持久写执行barrier和回读。健康stop关闭CFG、将DAC四路下电并恢复快照；编程、
停止或恢复失败均保留active/FAULT，只允许安全下电和向前清理。9份源码反向
控制全部拒绝，完整video回归、Clean `--vec` ARM64 845步及强制7 API ELF零
未解析通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bcm2711-vec-core-20261223-arm64`。
当前仍缺VEC运行时DTB资源、firmware clock 15与power domain 7的显式事务、
PV3/HVS组合、模式策略和复合输出电气/波形验证，`hardware_verified=false`，
全部20类硬件目标仍未完成。

2026-12-23 Pi 4B VEC运行时接入：`RASPI4B_VEC_RESOURCES`只读验证唯一
`/soc/vec@7ec13000`的CPU窗口`0xfec13000/0x1000`、GIC SPI123/IRQ155、
firmware clock15及`/soc/power` domain7；原厂disabled节点保持present/
inactive。`RASPI4B_VEC`先验证八模式时序，再快照clock15启停状态和电源域原
状态；没有根据未经验证的固件范围直接改频，而是读取advertised limits，以当时
configured rate与108MHz目标建立有界范围并取得独占所有权。写入顺序为开启
power domain7、设置并确认108MHz、开启clock15、最后启动VEC；停止先关闭并
还原VEC，再恢复clock原频率/启停状态和power原状态。任一步失败保留FAULT与
所有权，recover_close只向前清理并可重试clock或power恢复。

主机模型覆盖34个资源场景、16偏移原生MMIO白名单、9类start失败、stop故障/
漂移和recover重试；9份资源及12份会话反向控制全部拒绝。完整video回归、
Clean `--vec` ARM64 863步、强制14 API ELF零未解析及默认镜像隔离通过；证据
位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bcm2711-vec-session-20261223-arm64`。
尚无VEC IRQ155、PV3/HVS链路组合、模式策略、真实复合电气/时序波形或真机
验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HVS5/PV3/VEC复合输出组合：VEC运行时现拆分准备、使能、健康输出
关闭和资源归还；`RASPI4B_VEC_PIPELINE`固定使用HVS output1/channel1、PV3/
VEC、firmware clock15和power domain7。start先完整验证HVS framebuffer、八种
VEC模式之一及其转换后PV3时序，然后按HVS扫描→仅上电/定频的VEC准备→PV3
时序→最后开启VEC encoder/DAC执行，避免DAC早于有效时序输出。stop按VEC→
PV3→HVS顺序关闭，最后恢复VEC时钟/电源；故障恢复同一依赖顺序分段清理，
并允许后续调用重试未完成阶段。surface适配只在BGR且alpha非reversed时启动，
把ignored/enabled alpha映射为XRGB/ARGB，并在任何显示写入前flush整个DMA映射。

11份组合源码反向控制、完整video回归、Clean `--vec-pipeline` ARM64 872步、
强制25 API ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-20261223-arm64`。
当前仍无PV3 IRQ138/VSync、HPD/EDID模式策略、HDMI0/1、KMS、真实复合电气/
时序波形或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 VEC管线PV3 VSync/IRQ138：`RASPI4B_VEC_PIPELINE`现在仅在HVS、
PV3和VEC整条复合输出活动后可显式取得PV3 `VFP_START`事件并开放独占GIC
IRQ138。事件owner保存INTEN并只启用/清除自有位，Pi 4B独占GIC绑定先attach
handler再enable，任务上下文通过take读取并清除pending。存在未取事件时
disarm返回EBUSY；健康停止先禁GIC、恢复INTEN并detach，再关闭VEC/PV3/HVS。
故障恢复先屏蔽并解除VSync所有权，再按VEC输出→PV3→HVS→VEC时钟/电源的
依赖顺序清理，后续调用可重试未完成阶段。

组合源码反向控制累计18份全部拒绝，完整video回归、Clean `--vec-pipeline`
ARM64 875步及强制28 API ELF零未解析通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-irq-20261223-arm64`。
当前仍无真实GIC138/时序波形、page flip、HPD/EDID模式策略、HDMI0/1、KMS或
真机复合输出验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HDMI运行时资源：新增只读`RASPI4B_HDMI_RESOURCES`，对HDMI0/HDMI1
校验十个精确MMIO窗口、六条L2中断及L2/GIC父链、DVP reset与108MHz父时钟、
firmware clock 13/14、27MHz固定时钟、每路DDC BSC/auto-i2c窗口与频率以及
音频DMA描述符；原厂disabled节点保持present/inactive。24个libfdt场景、6份
反向控制、完整video回归、Clean ARM64 845步及默认镜像零未解析通过。当前仍缺
HDMI核心/PHY/L2 IRQ、HPD/EDID/DDC事务、音频、PixelValve/HVS组合、KMS或
物理显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

2026-12-23 HDMI只读观察核心：新增默认关闭的`BCM2711_HDMI`，在调用者提供的
HDMI0/1十组窗口上读取`HDMI_CORE_REV`(+0x000)和`HDMI_HOTPLUG`(+0x1a8)。任一
读失败、正错误返回或全1总线值均不发布结果；成功时记录原始修订/热插拔值，并按
v6.6契约只用bit0给出连接状态。核心不写寄存器，不执行DVP reset、时钟使能、
PHY初始化、中断、DDC、EDID或音频。4份反向控制、完整video回归、Clean
`--hdmi-core` ARM64 845步及强制3 API ELF零未解析通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-core-20261223-arm64`。
尚无真机HDMI读取、显示时序或物理像素，`hardware_verified=false`，全部20类硬件
目标仍未完成。

2026-12-23 Pi 4B HDMI显式观察会话：新增`RASPI4B_HDMI_OBSERVE`，只开放
HDMI_CORE_REV(+0x000)和HDMI_HOTPLUG(+0x1a8)读取。observe使用firmware
clock13状态会话，独立快照/开启/恢复原状态；只有时钟已开启且配置频率非零
才允许MMIO。任一时钟或读取失败都会恢复时钟，不把未完成所有权留在栈上；
恢复失败进入FAULT并由recover_close重试。6份源码反向控制、完整video回归、
Clean `--hdmi-observe` ARM64 857步及强制9 API ELF零未解析通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-observe-20261223-arm64`。
尚无DVP reset/clock14/PHY/L2 IRQ/DDC/音频或真机验收，`hardware_verified=false`。

2026-12-23 BCM2711 HDMI安全停流：`BCM2711_HDMI`与`RASPI4B_HDMI_OBSERVE`新增
reset，按v6.6顺序清`HD`窗口`HDMI_DVP_CTL`并置`DVP`窗口
`HDMI_CLOCK_STOP.PIXEL`。每次持久写执行barrier和读回；核心失败锁存FAULT，板级
保留clock13所有权，recover先幂等完成安全停流再恢复原时钟状态。只读核心缺少写
回调时reset返回ENOTSUP而不锁存。7份核心与7份板级反向控制全部拒绝，完整video
回归、Clean ARM64 857步及强制12 API ELF通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-dvp-stop-20261223-arm64`。
尚无外部reset provider、clock14/27所有权、PHY、L2 IRQ、DDC、音频或真机显示，
`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI HSM/BVB时钟规划与会话：新增`bcm2711_hdmi_clock_plan`，按
HDMI0/1的600/340MHz上限、120MHz HSM下限和148.5/297MHz BVB阈值计算目标；
新增默认关闭的`RASPI4B_HDMI_CLOCKS`，在固件时钟13/14已声明上限内取得双
session，保存原启停状态和频率，设置精确目标后开启。stop校验外部漂移并按
BVB→HSM逆序关闭、恢复原频率/状态与release；失败保留所有权，recover_close
忽略漂移并支持清理重试。6份源码反向控制、完整video回归、Clean
`--hdmi-clocks` ARM64 856步、强制11 API ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-clocks-20261223-arm64`。
尚无DVP shared clock gate/reset所有权、clock27、PHY、L2 IRQ、HPD/DDC/EDID、
音频、PixelValve/HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部
20类硬件目标仍未完成。

2026-12-23 HDMI HSM/BVB时钟阶段证据：代码提交`28839cdd`，完整video回归、
Clean `--hdmi-clocks` ARM64 856步、强制11 API ELF零未解析及默认镜像隔离通过。
证据目录`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-clocks-20261223-arm64`
含构建日志、测试日志、强制ELF、符号/未解析列表、原始镜像和`SHA256SUMS`。
尚未完成shared DVP clock gate/reset、clock27、PHY、L2 IRQ、HPD/DDC/EDID、
音频、组合或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI DVP共享门控：`BCM2711_DVP`以0xfef00000/0x10的MISC_CONFIG
建立共享控制器，为HDMI0/1分别使用bit3/4的active-low gate租约；每次改变都做
RMW、barrier和回读，保留无关位，不确定写入保留租约，recover只恢复当前租约并
拒绝其他位漂移；`RASPI4B_HDMI_DVP`将固定基址与独立端口会话接入同一控制器。
固定v6.6 reset-simple无reset_us，reset显式返回ENOTSUP而不伪造成功。12份核心/
BSP测试、6份反向控制、完整video回归、Clean `--hdmi-dvp` ARM64 846步、强制
17 API ELF零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-dvp-20261223-arm64`。
尚无真实DVP reset脉冲、clock27、PHY、L2 IRQ、HPD/DDC/EDID、音频、
PixelValve/HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件
目标仍未完成。
2026-12-23 HDMI L2边界：新增默认关闭的`BCM2711_HDMI_L2`和`RASPI4B_HDMI_L2`。
核心在共享0xfef00100/0x30 edge-L2窗口中为HDMI0的0..5线或HDMI1的8,7,6,9,
10,11线建立独立租约；acquire要求目标六线已屏蔽，mask/clear只写本端口位并
做barrier/回读，未屏蔽清线、其他端口mask漂移或读写错误均锁存FAULT并保留
所有权。板级层从已验证的HDMI资源读取共享窗口和线表。6份反向控制、完整video
回归、Clean `--hdmi-l2` ARM64 847步、强制20 API ELF零未解析和默认镜像隔离
通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-20261223-arm64`。
尚无GIC父中断attach/enable、HPD事件策略、PHY、DDC/EDID、音频、PixelValve/
HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI L2 GIC父中断：`BCM2711_HDMI_L2`可在全32条L2线屏蔽时attach
唯一GIC128 handler；父源开启需要至少一个已注册分发器的已解屏蔽HDMI租约，
ISR只清除并分发拥有线，mask漂移或分发失败锁存controller级故障并保留状态。
`parent_recover_close`按关闭父源、恢复mask/clear并释放租约、detach的顺序清理；
父中断开启时拒绝子mask/clear修改。6份父中断反向控制、完整video回归、Clean
`--hdmi-l2` ARM64 847步、强制32符号ELF零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-parent-20261223-arm64`。
尚无HPD GPIO/DDC事务、EDID模式策略、PHY、音频、PixelValve/HVS组合、KMS或
真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI HPD事件：新增默认关闭的`BCM2711_HDMI_HPD`和
`RASPI4B_HDMI_HPD`，在已拥有的L2租约上只解屏蔽HPD connected/removed两条线。
中断上下文仅锁存事件，线程上下文通过clock13保护的HDMI观测完成hotplug读取和
连接状态发布；失败保留pending和旧状态并锁存fault，恢复和close拒绝未清pending。
6份反向控制、完整video回归、Clean `--hdmi-hpd` ARM64 861步、强制14符号ELF
零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-hpd-20261223-arm64`。
尚无真实HPD GPIO/DDC事务、EDID模式策略、PHY、音频、PixelValve/HVS组合、KMS
或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI VC5时序规划：新增默认关闭的`BCM2711_HDMI_TIMING`，按
Linux v6.6 `vc5_hdmi_set_timings`计算HORZA/HORZB、VERTA0/1、VERTB0/1、
MISC_CONTROL、VID_CTL和调度器位。校验覆盖时序顺序、每个VC5字段位宽、双像素
重复、隔行奇偶场VBP和同步极性；越界不发布输出。6份源码反向控制、完整video
回归、Clean `--hdmi-timing` ARM64 845步、强制1 API ELF零未解析和默认镜像
隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-timing-20261223-arm64`。
尚无HDMI寄存器写入、PHY、调度器激活、PixelValve/HVS组合、DDC/EDID模式选择、
音频、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI时序写入会话：`BCM2711_HDMI_TIMING`新增快照/写入/恢复会话，
在clock13所有权下操作HD窗口scheduler/HORZ/VERT/MISC八个寄存器；每次持久写做
barrier和回读，stop恢复快照，快照不完整的recover只清理状态而不重放坏值。板级
`raspi4b_hdmi_apply_timing`与`raspi4b_hdmi_restore_timing`复用clock13与DVP
安全停流。4份会话反向控制、完整video回归、Clean `--hdmi-observe` ARM64 858步、
强制7符号ELF零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-timing-session-20261223-arm64`。
尚无调度器激活、PHY、PixelValve/HVS组合、DDC/EDID模式选择、音频、KMS或真机
显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI PHY规划：新增默认关闭的`BCM2711_HDMI_PHY`，按Linux v6.6 VC5
频段表计算VCO/分频、RM offset、word select、VCO增益/电流和四路lane振幅参数；
HDMI0/HDMI1分别采用原厂lane映射，并拒绝端口频率超过上限。6份反向控制、完整
video回归、Clean `--hdmi-phy` ARM64 845步、强制1 API ELF零未解析和默认镜像
隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-phy-plan-20261223-arm64`。
尚无PHY寄存器写入、复位序列、调度器激活、DDC/EDID、音频、KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI PHY寄存器会话：`BCM2711_HDMI_PHY`新增快照/写入/恢复会话，
在clock13所有权下操作18个PHY/RM寄存器，按Linux v6.6 VC5顺序完成reset/
powerdown、PLL/RM/lane编程并逐写回读；stop先隔离TX/PLL再恢复快照，快照不完整
时recover只清理状态。板级`raspi4b_hdmi_apply_phy`与`raspi4b_hdmi_restore_phy`
复用clock13与PHY白名单。6份会话反向控制、完整video回归、Clean
`--hdmi-observe` ARM64 859步、强制7符号ELF零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-phy-session-20261223-arm64`。
尚无调度器激活、PixelValve/HVS组合、DDC/EDID模式选择、音频、KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI调度器阶段：时序会话只写格式准备位，新增调度器启停状态机在
clock13所有权下写VID_CTL、清除BLANKPIX、设置MODE_HDMI、轮询HDMI_ACTIVE，
停止时等待非活动并恢复快照；不完整快照不重放，活动期间保护timing/PHY恢复和
close。完整video回归、5份调度器反向控制、11份板级反向控制、Clean
`--hdmi-observe` ARM64 859步、强制2 API ELF零未解析及默认镜像符号隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-scheduler-20261223-arm64`。
尚无PixelValve/HVS像素通路、DDC/EDID、音频、KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。
2026-12-23 HDMI输出组合阶段：新增HVS output4/5、PV2/PV4与HDMI
clock/timing/PHY/scheduler的板级pipeline，按HDMI0/HVS0/PV2与HDMI1/HVS1/PV4
映射；完整framebuffer和映射surface入口、顺序启动/停止及失败恢复均已覆盖。
完整video回归、11份pipeline反向控制、Clean `--hdmi-pipeline` ARM64 869步、
强制6 API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-pipeline-20261223-arm64`。
尚无DDC/EDID、音频、KMS、boot集成或真机显示验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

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

USB存储显式恢复后续：`raspi4b_usb_storage_reset`在共享owner下调用真实BOT reset recovery，要求两条bulk pipe先停止，再按class reset、IN/OUT clear-halt/status和重加端点顺序恢复；成功只恢复传输对象，不代替显式SCSI reprobe。失败保留端点、DMA、Slot和watchdog。模型验证和ARM64链接通过不等同于真实USB介质故障或物理重插验收，块节点持久服务仍未接入。

PCIe只读能力发现后续：新增标准配置空间 capability list、MSI、MSI-X和INTx字段解析及BCM2711 16位只读适配器，现有 `PCIEBRINGUP CAP` 输出VL805发现结果。解析器校验链表范围/对齐/环路，不做command、BAR或MSI使能写入；INTx/MSI投递、ISR、通用PCI生命周期和真机能力字段仍待实现与验收。

PCIe MSI接收器后续：`pcie_brcmstb_msi_initialize`按BCM2711修订3.x寄存器合同选择MSI目标地址，配置内部MSI接收器和32路MSI状态，先屏蔽并清除旧pending，再回读确认；`msi_mask`支持显式向量屏蔽和残余pending隔离。失败时撤销目标地址和数据并保留不可用状态；该层没有端点MSI分配、GIC路由或ISR，尚无真机中断投递验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI接收器接入后续：板级DTB必须声明`msi-controller`、指回PCIe自身的`msi-parent`和`pcie\0msi`中断名；`PCIEBRINGUP`在VL805能力查询后初始化BCM2711 MSI接收器并执行全32路屏蔽，输出`PCIEBRINGUP MSI`状态。失败保留诊断错误且不启用端点MSI，当前仍没有GIC路由、ISR或真实中断投递验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI端点与GIC层后续：新增端点capability事务配置和BCM2711父GIC向量分发。端点层支持单向量32位MSI地址，保存原状态、逐DWORD回读并回滚失败；GIC层覆盖32路槽位、显式arm、mask/clear/status验证、ISR分发和故障隔离。尚未把VL805或其他设备接入真实MSI启用，也未验证GIC真机投递，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI组合会话后续：新增`pcie_msi_session_*`把控制器内部接收器、端点capability、GIC父中断和单路向量串接，start在端点启用前完成GIC注册与arm，stop先关端点源再释放路由，失败保留资源并需要显式recover。端点Message Data按PCI规范以16位写，保留相邻配置字段；组合主机测试通过，但没有选择VL805/其他真实设备、GIC真机投递或长期恢复证据，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI端口变更监测后续：`xhci_port_change_read/clear`只处理指定根端口的CSC/PEC等PORTSC W1C变更，活动设备或过流状态会拒绝，清除写后回读验证并保留未确认变化。尚无真实USB拔插、重枚举、xHC IRQ或设备类热插拔恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO功能中断主机层后续：SDHCI新增CCCR功能中断使能、INTx pending读取和CARD_INT主机信号管理，要求活动IRQ通道，最终功能关闭时恢复主机状态；尚无真实SDIO function/无线设备中断或卡侧ACK验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011接收行错误分类后续：`pl011_rx`按硬件字的FE/PE/BE/OE保留待消费错误分类，提供不消费查询和仅报告软件空/无错误的确认查询；一次错误读取或成功flush清除。尚未实现完整termios输入策略或验证真实误码/break、硬件按类清除，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI主中断器后续：新增主中断器IMAN.IE启停和IMAN.IP确认，确认只在IP已置位时写1并保留IE；不修改事件环寄存器或事件分发。尚无VL805 PCIe中断路由、GIC投递和真实xHC IRQ/热插拔处理，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCI INTx命令状态后续：能力枚举保留command快照，INTx状态机只管理COMMAND.INTx Disable并要求写后精确读回；保留已启用状态的无写路径和不确定写后的恢复重试。尚未配置桥窗口/INTx路由、连接GIC或验证VL805请求，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO中断恢复关闭后续：新增有错误返回的IRQ恢复关闭，只有CCCR功能中断和CARD_INT主机mask都读回关闭才释放会话；失败保留回调上下文供显式重试。尚无真实SDIO功能设备中断、板级IRQ清理或无线验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO板级中断路由关闭后续：新增host关闭与共享路由注销的有序组合；只有CCCR与CARD_INT mask确认关闭才解绑SDIO回调，关闭失败保留路由，注销失败不重放硬件关闭。Pi 4B释放和自检清理已统一使用，尚无真实共享GIC路径或SDIO功能中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011接收错误上层查询后续：新增只读`PL011_UARTIOC_RX_ERRORS`桥接和`uart errors`命令，返回FE/PE/BE/OE待消费分类；查询不消费数据、不改termios。尚无行策略、硬件ECR清除或真机误码/break验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011 IGNBRK后续：字符层接受并保存`IGNBRK`与`ISTRIP`，错误取走要求分类完全匹配允许掩码，纯break可被忽略而组合错误保留，正常数据可剥离最高位；BRKINT信号、PARMRK转义、完整行规则、硬件ECR分类清除及真实break仍待实现验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011输入映射后续：字符层接受并保存`IGNBRK`、`ISTRIP`、`ICRNL`、`INLCR`、`IGNCR`，纯break可被忽略、正常字节可剥离并按CR/NL映射，组合错误仍保留；BRKINT信号、PARMRK转义、完整行规则、硬件ECR分类清除及真实break仍待实现验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

BCM43455 SDIO Function 2中断后续：新增显式核心status地址的pending/ACK主机层，联合检查CCCR Function 2与实际I_RI并按观察位W1C；尚未解析真实SDIO core地址、唤醒WLAN worker或验证真机无线中断，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCI INTx会话后续：新增设备命令位与调用方显式GIC路由的有序会话，启动先接GIC、停止先关设备，失败保留可恢复状态。尚无Pi 4B桥级INTx接线、VL805实际中断请求或真机投递，`hardware_verified=false`，全部20类硬件目标仍未完成。

BCM43455 Function 2默认掩码与伪中断重武装后续：Pi 4B runtime现在按Linux v6.12启用`I_HMB_SW_MASK|I_CHIPACTIVE`；SDHCI新增幂等CARD_INT重武装API，WLAN worker仅在真实IRQ唤醒并确认无Function 2 pending时重武装宿主信号，普通轮询或仍有pending时不触碰该状态，重武装失败进入故障关闭。完整MMC/无线回归及2条worker反向控制通过；真实GIC158投递、硬件HOSTINTMASK/INTSTATUS值、伪中断时限和长期并发仍待验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO DMA能力核对：Linux v6.12对`brcm,bcm2835-sdhci`使用`missing_caps`，其能力集合仅声明3.3 V、高速和1024字节最大块，没有ADMA2；Pi 4B eMMC2的ADMA2不能外推给SDIO，因此SDIO数据路径保持PIO，等待控制器能力实机证据。

BCM43455 Function 2启动失败清理后续：当CCCR使能失败而设备HOSTINTMASK回滚后仍处于enabled/armed不一致状态时，stop按实际状态清理已设置的设备mask，且不会在未armed时重写CCCR。无线回归和2条新增反向控制通过，尚无真机失败注入验收。

BCM43455 Function 2板级中断诊断后续：新增默认关闭的`--wifi-control-irq-test`镜像，在真实固件身份查询前启用Function 2默认HOSTINTMASK，查询后等待GIC CARD_INT并联合读取CCCR/INTSTATUS/实际mask，形成精确快照后ACK；结束时停止CCCR、清设备mask、释放共享IRQ并验证detach。配置隔离、MMC/无线回归及ARM64清洁构建通过；尚无真机GIC 158投递、寄存器读取或ACK验收，不能算中断支持完成，`hardware_verified=false`，全部20类硬件目标仍未完成。

蓝牙专用CLI构建后续：新增默认关闭的`--bt-cli --bt-hcd FILE --bt-license FILE`独立镜像，启动只向shell注册`bt`命令，不调用runtime、worker或蓝牙硬件；`bt open`创建worker，`bt start`才上电和下载HCD。默认镜像无BT符号，原`--bt-firmware-test`镜像仍只运行其诊断；完整蓝牙回归、配置隔离及三种ARM64清洁构建通过。测试HCD只用于编译链接，真实HCD/许可证、PL011控制台占用GPIO32/33时返回EBUSY、下载、HCI/配对/GATT/重连和失败恢复仍待真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

真实蓝牙 HCD 资源阶段（2026-12-24）：从 Ubuntu 官方 `bluez-firmware`
1.2-7 包取得 `BCM4345C0.hcd`（57622 字节、291 条命令，SHA-256
`c723c903655086c9f3a1de94a291f495a0f087f1ee6d3ee7bc4c558497aae7bc`）
与包内 `copyright` 许可文本（含 BlueZ/Broadcom/Cypress 关键声明，SHA-256
`fdcc58b07083565687505fd9429bf47f60da96ea4e4b687c6f721c313d6b193c`），
经 `prepare_bcm_hcd_resources.py` 校验通过，并构建了含真实固件的
`--bt-cli` ARM64 镜像。`_build/raspi4b-cli-bt-cli/sinxos-rpi4b.img` 仅证明
资源配置、符号隔离与构建通过；树莓派 PL011 控制台占用 GPIO32/33 时 AUX
UART 资源返回 `-EBUSY` 的问题未解决，蓝牙下载、HCI 事务、配对、GATT、
重连与失败恢复仍无真机验收，`hardware_verified=false`，全部 20 类硬件目标
仍未完成。

基础外设真机复验（2026-12-24）：在修正版共享 DMA 诊断前，使用已有 RAM
诊断入口在 Pi 4B Rev 1.4 上复验并记录了 `PINCTRLTEST PASS
mode=hardware-readonly pins=26 error=0`、`THERMALTEST PASS error=0
temp_mC=52582 raw=0x000106de`、`RNG200TEST PASS error=0`、`GPIOTEST PASS
mode=hardware-readonly error=0`、`FWFIRMTEST PASS`、`CLOCKTEST PASS` 与
`CORECLOCKINFO error=0`；每次均检查诊断标记、恢复原 SD 启动，MBR/系统分区
CRC32 前后保持 `2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-base-drivers-20261224-arm64`。
这些结果仍是窄范围只读诊断，不代表持续 GPIO 输出、设备节点、熵质或热保护
执行，全部 20 类硬件保持 `hardware_verified=false`。

AUX mini UART中断接收核心（2026-12-24）：`drivers/serial/bcm2835_aux_uart.c`
新增IIR/IER驱动的RX中断核心，保存原寄存器、只启用IER bit0、按8字节预算
排空硬件FIFO到64字节软件环，分离接收错误与软件溢出，通知合并并提供计数器、
读失败关闭RX及原有恢复/还原语义。新增`tests/bluetooth/test_aux_uart_irq.c`，
完整蓝牙回归通过，真实`--bt-cli` ARM64镜像重建通过。尚无板级GIC 125
共享分发装配、真实AUX中断收发或蓝牙真机验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

Pi 4B共享AUX中断分发器（2026-12-24）：新增默认关闭的`RASPI4B_AUX_IRQ`，
在GIC 125（DT SPI93）上分发AUX顶层bit0/1/2（mini UART/SPI1/SPI2），
父节点无独立mask/ack，来源须自行quiesce；未挂接源或回调失败会屏蔽GIC并
锁存FAULT，`enable`显式开放，`recover_close`逐槽quiesce。模型测试、蓝牙
全套回归、配置隔离和启用该选项的903步`--bt-cli` ARM64构建通过。尚无
板级槽位装配、真实GIC 125中断投递或蓝牙数据交互验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

共享 DMA IRQ 真机验收（2026-12-24）：`--dma-shared-irq-test` 在 Pi 4B
Rev 1.4 上通过，输出 `DMASHAREDIRQTEST PASS error=0 irq=119 irq_count=2
irq_waits=1 en=0x00007fff en_after=0x00007fff restored=1 detached=1`。
两通道（0/1）通过同一 GIC IRQ119 各获得一次完成中断；第 7 阶段原断言要求
每个通道的 `irq_waits>0`，但 ISR 可能在 `wait()` 进入前已记录完成，故改为
逐通道核对 `irq_count==1`、字节比较和总等待数，真机以 `irq_waits=1` 通过。
每次运行前后 MBR/系统分区 CRC32 保持 `2d26bb8d`/`bff4c85f`，原 SD 启动
恢复。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dma-shared-irq-20261224-arm64`。
仍未覆盖分散聚集、持续调度、外设请求 IRQ、在途停机和故障恢复。

Wi-Fi Function 2中断诊断负结果（2026-12-24）：在Pi 4B上两次XMODEM RAM运行
`--wifi-control-irq-test`，均在固件查询阶段失败：`WIFICTRLTEST FAIL error=-117
stage=8`（CDC `ver` 无有效响应）、`WIFIBUSTEST DETAIL error=-110`（超时），
随后`WIFICTRLIRQTEST stage=1 card_irq=0 polls=0 pending=0 acks=0`，原SD启动和
CRC恢复。中断诊断没有进入武装后查询状态，不能声明GIC 158投递、CCCR/
INTSTATUS/HOSTINTMASK寄存器值或ACK验收；12-18的CDC通过日志需要与当前回归
对照。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-wifi-control-irq-20261224-arm64/hardware`。
`hardware_verified=false`，全部20类硬件目标仍未完成。

Wi-Fi Function 2对照实验与构建隔离修复（2026-12-24）：`raspi4b_sdio.c`的
`struct bcmf_sdio_interrupt_s interrupt`与`card_irq_before`原先在未启用
`CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST`时仍被声明/引用，导致
`--wifi-control-test`无法编译；现按该选项隔离。用同一份固件资源重建两个
镜像（配置仅差该选项）：不带中断的`--wifi-control-test`真机通过
`WIFICTRLTEST PASS ... ver=1 mac=1 addr=dc:a6:32:e2:a4:96 len=32`，
`WIFIBUSTEST DETAIL error=0`；带中断的`--wifi-control-irq-test`仍在
CDC查询阶段失败（`WIFICTRLTEST FAIL error=-117 stage=8`、
`reply raw=00000100 payload=256`）且`WIFICTRLIRQTEST stage=1 card_irq=0`。
结论收敛到“查询前武装Function 2中断”路径，寄存器级原因待查；两次均恢复
原SD启动。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-wifi-control-irq-20261224-arm64/hardware`。
`hardware_verified=false`。

Wi-Fi Function 2中断真机验收（2026-12-24）：修正两处后`--wifi-control-irq-test`
在Pi 4B通过：`WIFICTRLTEST PASS error=0`、`WIFICTRLIRQTEST stage=4 start_error=0
card_irq=5 polls=2 pending=2 acks=2 reads=2 clears=2 cccr=02 status=00000040
mask=200000f0 stopped=1 detached=1`。根因是BCM43455经SDIO Function 1上报中断
（Linux同时claim Function 1真实ISR与Function 2空handler），以及设备已有挂起
中断时SIGNAL_ENABLE写后ISR立即屏蔽CARD_INT造成读回误判（`start_error=-5`）；
现同时启用两个function并在host事件锁内完成使能读回。两次CDC查询的GIC 158
CARD_INT均投递、轮询、ACK，原SD/CRC恢复。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-wifi-function2-irq-pass-20261224-arm64`。
仍未覆盖worker驱动RX、netdev吞吐、长期并发和真实无线联网，`hardware_verified=false`，
全部20类硬件目标仍未完成。

Watchdog CLI真机验收（2026-12-24）：`--watchdog-cli`在Pi 4B完成串口会话，
`wdt status/open/timeout 10000/start/feed 3/stop/close`全部`error=0`，活动时
`timeout=10000 timeleft=9992`，停止后`active=0 timeleft=0`，关闭后`open=0`；
原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。真机暴露出`wdt timeout`把指针传入
按值接收毫秒的`WDIOC_SETTIMEOUT`而恒返回`-EINVAL`，且上限60000ms超过驱动的
15秒上限，均已修正。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-cli-hw-20261224-arm64`。
仍需故意超时复位、长期guard共存与断电恢复验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

RNG随机节点CLI真机验收（2026-12-24）：`--rng-cli`在Pi 4B完成
`rng status→open urandom→read 64→read 512→close`会话，输出
`RNG read bytes=64 crc=eb352e65`与`bytes=512 crc=2b3d6566`（只显示长度与
CRC32，不打印随机字节），全部`error=0`；原SD恢复且CRC32保持`2d26bb8d`/
`bff4c85f`。这只验证已播种随机节点在真机上的消费路径，不证明熵质量、
再播种、长期健康、端口复用或并发读取；`hardware_verified=false`，全部20类
硬件目标仍未完成。

OTP只读CLI真机验收（2026-12-24）：`--otp-cli`在Pi 4B完成
`otp open→status→probe otp|cust|priv→close`会话：`otp`区664字节中60个非零，
`cust`/`priv`各32字节全零，只报告字节与非零计数、不打印内容且无写命令；
open/close前后未打开时`otp status`按设计返回`-ENODEV`。原SD恢复且CRC32保持
`2d26bb8d`/`bff4c85f`。仅验收单次只读探测，OTP位布局、ECC、熔丝写入、
EEPROM更新与断电行为仍未验收；`hardware_verified=false`，全部20类硬件目标
仍未完成。

LED控制CLI真机验收（2026-12-24）：`--led-cli`在Pi 4B执行`leds status→open→act off/on→pwr off/on→restore`：`leds act`写入与回读均`error=0`（BCM GPIO42）；`leds pwr`对固件expgpio line 2（`PWR_LED_OFF`）写入后读回不变，稳定返回`-EIO`。真机暴露`leds restore`会重写PWR而失败并卡住会话，已改为先读后写、目标状态已满足则跳过，修复后`restore error=0`、`session=0`、ACT恢复`off`。原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-cli-hw-20261224-arm64`。PWR灯由固件持有、LED触发器、断电状态与启动写仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Watchdog故意超时复位真机验收（2026-12-24）：`--watchdog-reset-test`在Pi 4B
完成`WATCHDOGTEST PASS error=0 timeout_ms=3000 before=1949 after=2998
restart=2998`（含超时编程、剩余时间递减、keepalive刷新、STOP与重启），
随后`WATCHDOGRESET ARMED timeout_ms=3000`、停止喂狗并触发硬件复位，
runner观测到`Watchdog reset confirmed after 10.273s`，原SD启动恢复且
CRC32保持`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-reset-hw-20261224-arm64`。
尚未验收长期多客户端截止期仲裁、真实寄存器故障保留与断电恢复，
`hardware_verified=false`，全部20类硬件目标仍未完成。

Wi-Fi运行时启停真机验收（2026-12-24）：`--wifi-runtime-test`在Pi 4B通过
`WIFIRUNTIMETEST PASS error=0 stage=7 rounds=2 uploaded=645379 verified=645379
irq=23246 waits=23246 closed=1 cleanup=0 conflicts=2 sd_reads=0 init=8
status=00000002 response=00001000`：两轮真实WLAN固件上传/校验、CLM、版本与MAC
查询、Function 2中断投递（23246次）、第二次所有权冲突拒绝和干净关闭均通过；
未做UP/join/scan，未声明RF关联。原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-wifi-runtime-hw-20261224-arm64`。
仍缺关联/WPA2、ARP/UDP/TCP、错误凭据、在途断链、吞吐与长期并发验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

PMU真机验收（2026-12-24）：`--pmu-test`在Pi 4B通过
`PMUTEST PASS cpus=0x00000001 started=0x00000001 configured=1 version=1
counters=7 implementer=0x41 min_cycles=21900 max_cycles=21900 min_events=23046
max_events=23046 min_group_events=39716 max_group_events=39716 overflows=1
group_cpus=1 interrupt_overflows=1 interrupt_dispatches=2 gic_injected=0
error=0`：Cortex-A72 PMUv3（版本字段1、实现者0x41、7个事件计数器）完成周期、
公共事件、事件组与近溢出计数，溢出中断经真实GIC SPI路径送达（未人工注入）并
恢复原PMU状态。原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-hw-20261224-arm64`。
本次为单核构建，四核每CPU路由、长期计数、用户互斥与电源状态联动仍未验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

四核SMP真机验收（2026-12-24）：`--smp-test`在Pi 4B通过
`SMPTEST PASS cpus=0x0000000f arrived=4 counter=80000 iterations=20000
ipi_calls=4 ipi_mask=0x0000000f error=0`：四个Cortex-A72核心经真实spin-table
槽位释放，各完成20ms休眠与20,000次`spin_lock_irqsave`计数（共80,000），
`nxsched_smp_call`发出的SGI在四核各执行一次。原SD恢复且CRC32保持
`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-smp-hw-20261224-arm64`。
长期多核压力、缓存/MMU一致性、CPU热插拔、保护模式与PMU每CPU路由仍未验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

四核PMU真机验收（2026-12-24）：`--smp --pmu-test`在Pi 4B通过
`PMUTEST PASS cpus=0x0000000f started=0x0000000f configured=4 version=1
counters=7 implementer=0x41 min_cycles=21763 max_cycles=21909 min_events=22823
max_events=23020 min_group_events=40246 max_group_events=40376 overflows=4
group_cpus=4 interrupt_overflows=4 interrupt_dispatches=8 gic_injected=0
error=0`：四核各自完成PMUv3探测、周期/事件/事件组与近溢出计数，四个CPU的
溢出中断都经各自GIC SPI真实送达并恢复原PMU状态，原SD/CRC恢复。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-smp-pmu-hw-20261224-arm64`。
长期计数、与其他用户互斥、温控/时钟联动与溢出风暴仍未验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

SD只读块设备CLI真机验收（2026-12-24）：`--sd-cli`在Pi 4B执行
`sd open ro→status→read 0/1/2048→close`，报告`open=1 write=0
sectors=62333952 size=512 available=1`，扇区0/1/2048 CRC分别为
`2d26bb8d`/`b2aa7578`/`dcdbe134`；扇区0与U-Boot独立计算的MBR CRC一致
（原实现输出未做初值/终值互补的原始CRC，已改为标准CRC32）。原SD恢复且
CRC32保持`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-sd-cli-hw-20261224-arm64`。
写模式、介质错误、热插拔、FAT写边界与长期恢复仍未验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

只读thermal状态CLI真机验收（2026-12-24）：新增`--thermal-cli`镜像开关（编译
guard但不启动，避免自动采样），在Pi 4B执行`thermal status`两次均输出
`THERMAL mode=direct guard=0 temp_mC=55017 raw=0x000106d9 error=0`，读数处于
合理范围；原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。guard启动后的快照模式、
告警传输、CPU降频/冷却执行器与长期温升仍未验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

GPIO显式CLI真机验收（2026-12-24）：`--gpio-cli`在Pi 4B完成两条路径：
`gpio open 17 float→gpio read(1)→gpio close`与
`gpio open 17 output-high latch-low→write 0→read 0→write 1→read 1→close`。
显示`ready=1 registered=1 acquired=1`，GPIOC_READ/WRITE与pinctrl租约保存/恢复
生效，关闭后原引脚状态恢复，原SD/CRC恢复。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-hw-20261224-arm64`。
仅单引脚逻辑读写，无外部负载/电气测量；GIC145/146边沿中断、任务信号投递、
其他引脚与高频并发仍未验收，`hardware_verified=false`，全部20类硬件目标
仍未完成。

可恢复BRK异常真机验收（2026-12-24）：`--exception-test`在Pi 4B输出
`BRKTEST PASS error=0`：临时BRK调试钩子捕获两次`brk #0x5a5a`，核对精确
ELR/ESR、推进ELR并确认`tpidrro_el0`未变后注销钩子。原SD恢复且CRC32保持
`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-exception-hw-20261224-arm64`。
只覆盖BRK调试异常路径；其他异常类、嵌套异常、异常风暴与EL2/EL3交互仍未
验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

V3D节点准入门禁真机核对（2026-12-24）：`--v3d-test`在Pi 4B原厂DTB下按设计
输出`V3DTEST SKIP error=-19`（V3D节点为disabled），未读取任何寄存器/电源/
时钟值（全零），原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。这只是负向准入
证据：真实V3D hub/core识别需显式overlay或DTB修改及恢复方案，仍未验收；
reset/MMU/IRQ/队列/作业执行与渲染同样未验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

SD只读自检真机验收（2026-12-24）：`--sd-read-test`在Pi 4B输出
`SDREADTEST PASS stage=ready sectors=62333952 first=2d26bb8d second=b2aa7578
last=b2aa7578 error=0`：验证只读打开（写打开返回`-EACCES`）、512字节几何、
扇区0/1/末扇区读取、扇区0重复读一致以及越界请求拒绝；扇区0与U-Boot MBR CRC
一致，末扇区与扇区1同为全零（CRC32 `b2aa7578`，用U-Boot独立核对）。原SD
恢复且CRC32保持`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-sd-read-hw-20261224-arm64`。
仅只读PIO路径；写路径、介质错误、热插拔、其他卡与长期恢复仍未验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid只读探测真机验收（2026-12-24）：`--rpivid-test`在Pi 4B输出
`RPIVIDTEST PASS error=0 version=0x00000202 ictrl=0x88800044 active1=0
active2=0 clock=1/1`：经准入的DTB资源读到RPiVid版本2.2、ICTRL值，确认两个
控制端口均未激活且驱动时钟已开启；未做复位、作业提交、时钟或电源写操作。
原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-probe-hw-20261224-arm64`。
仅接受只读识别；复位、时钟/电源所有权、IRQ、作业调度、HEVC解码输出与渲染
仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid时钟会话真机验收（2026-12-24）：`--rpivid-session-test`在Pi 4B输出
`RPIVIDSESSIONTEST PASS error=0 clocked=0 version=0x00000202
ictrl=0x88800044 restored=1 recovery_error=0`：claim firmware clock-state
owner后读身份，clock11原本已开启（clocked=0无需开启），健康关闭精确恢复原
状态；未写RPiVid MMIO、复位、IRQ或作业。原SD恢复且CRC32保持
`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-session-hw-20261224-arm64`。
当时尚未覆盖clock11关闭再开启路径、IRQ130投递、复位、phase-1/2作业与
HEVC输出；后续显式clock11 cycle已真机验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid clock11 显式关闭再开启真机验收（2026-12-25）：在已有会话事务中增加
受所有权、漂移和 FAULT 保护的 cycle 步骤，“--rpivid-session-test”在 Pi 4B
RAM 通过 `RPIVIDSESSIONTEST PASS error=0 clocked=0 cycled=1 version=0x00000202
ictrl=0x88800044 restored=1 recovery_error=0`。测试先取得 firmware clock11
所有权，实际关闭并重新开启时钟，重读 RPiVid 身份，最后精确恢复原状态；
未写 RPiVid 寄存器、未请求 IRQ、未提交 DMA/HEVC 作业。原 SD 启动恢复且
MBR/system CRC32 保持 `2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-clockcycle-hw-20261225-arm64`。
真实 RPiVid IRQ/缓冲、HEVC 输出和渲染仍未验收，`hardware_verified=false`，
全部 20 类硬件目标仍未完成。

RPiVid IRQ130真机验收（2026-12-24）：`--rpivid-irq-test`在Pi 4B输出
`RPIVIDIRQTEST PASS error=0 restored=1 recovery_error=0`：启动RPiVid设备/
时钟会话，独占安装GIC IRQ130处理，屏蔽active1/active2输出并以W1C清owned
latch及回读，再使能输出与GIC线，最后按屏蔽GIC→屏蔽输出→清latch→卸载→恢复
设备/时钟顺序关闭。原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-irq-hw-20261224-arm64`。
接受IRQ130生命周期与MMIO读写恢复序列；真实owned源中断交付、HEVC作业提交/
解码输出与渲染仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RPiVid命令自检真机失败与修复（2026-12-24）：`--rpivid-command-test`首次真机
输出`RPIVIDCMDTEST FAIL error=-117 ... plan=0 ... recovery_error=-16`。根因一：
自检把`session.command`复制到局部`plan_command`，而`phase1_prepare`要求
`command->identity == command`，复制品仍指向原结构必然失败，已改为
`plan_command.identity = &plan_command`。根因二：修复后objdump显示该自检栈帧
16432字节（仅`job_runner`就6848字节），超过8192字节的init栈，导致板卡无响应；
已将大结构改为静态存储，栈帧降到32字节。板卡需物理断电恢复，原SD未改动。
媒体主机回归通过；修正后的镜像仍待上板复验，`hardware_verified=false`，
全部20类硬件目标仍未完成。

RPiVid栈帧溢出修复与静态检查（2026-12-24）：`--rpivid-command-test`栈溢出修复
后新增`tests/test_arm64_stack_frame.sh`，用objdump拒绝任何超过阈值的栈帧；
它发现`rpivid_job_initialize_internal`（6912字节）与`rpivid_job_begin_build`
（6944字节）同样在栈上复制6828字节的runner。二者改为原地更新后，
`--rpivid-command-test`镜像全部函数栈帧≤6144字节，媒体主机回归通过。
板卡因先前栈溢出需物理断电，修正镜像仍待上板复验，`hardware_verified=false`。

栈帧门禁接入构建（2026-12-24）：`scripts/build_rpi4b_cli.sh`在objcopy生成镜像后
调用`tests/test_arm64_stack_frame.sh`，任何函数栈帧超过6144字节即构建失败；
已用临时注入6848字节栈副本的反向控制确认能拦住并报
`stack frame too large: rpivid_job_begin_build: 6944 bytes`。默认镜像和12个
代表性真机镜像（PMU、SMP+PMU、Wi-Fi runtime/IRQ、BT、SD、GPIO、watchdog、
thermal、DMA）均通过该检查。

AUX共享中断板级适配（2026-12-24）：新增`raspi4b_aux_irq_board.c/.h`，校验
`/soc/aux@7e215000`（8字节窗口、`brcm,bcm2835-aux`）并绑定独占GIC 125、
`up_enable_irq`/`up_disable_irq`与直接`AUX_IRQ`读取；初始化不访问MMIO或GIC。
新增`tests/bluetooth/test_aux_irq_board.c`验证绑定与重复初始化拒绝，完整蓝牙
回归和含该适配的`--bt-cli` ARM64构建通过。尚无板级槽位接入、真实GIC 125
投递或AUX中断收发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

AUX UART共享中断槽位适配（2026-12-24）：新增`raspi4b_aux_uart_irq.c/.h`与
只读`bcm2835_aux_uart_rx_pending`，把已配置的AUX UART挂到共享AUX分发器
bit0：pending读IIR、handle走既有8字节FIFO中断路径、quiesce关IER bit0，
不重复寄存器逻辑、不做GIC/MMIO访问；attach拒绝RX已启用的UART。主机测试
与完整蓝牙回归通过，含该适配的`--bt-cli` ARM64构建通过。尚无板级槽位装配
或真实GIC 125中断收发验收，`hardware_verified=false`，全部20类硬件目标
仍未完成。

AUX中断配置隔离与门禁兼容（2026-12-24）：`tests/test_rpi4b_build_config.sh`新增
`RASPI4B_AUX_IRQ`缺少`BCM2835_AUX_UART`/`ARCH_ARM64`/`BUILD_FLAT`或开启`SMP`时
必须被拒绝的用例；同时让构建脚本仅在真实ELF存在时运行栈帧门禁，避免伪工具链
配置测试误报。PR配置文件隔离测试与真实默认ARM64构建均通过。

RPiVid命令/phase-1自检真机验收（2026-12-25）：修复identity复制与栈溢出后
`--rpivid-command-test`在Pi 4B通过`RPIVIDCMDTEST PASS error=0 commands=27
bytes=216 padded=256 sealed=1 rejected=1/1/1 plan=1 prob=1 packet=1 sps=1
pps=1 slice=1 job=1 phase2=1 buffers=1 runner=1 native=1 reset=1
recovery_error=0`：命令封印与拒绝、phase1 plan、概率表、位流包、SPS/PPS/slice
解析、IDR job、phase2、缓冲、runner、原生HEVC基址绑定与命令复位全部通过，
未提交真实RPiVid作业。原SD恢复且CRC32保持`2d26bb8d`/`bff4c85f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-command-hw-20261225-arm64`。
真实HEVC解码输出、面向硬件缓冲/IRQ的作业执行与渲染仍未验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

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

RPiVid P/B解码作业真机验收（2026-12-25）：使用当前提交重新构建的
`--rpivid-p-decode-test`和`--rpivid-b-decode-test`镜像，通过 U-Boot
XMODEM-1K 加载到 RAM，未覆盖 SD 启动文件。两轮均在原 MBR/system CRC32
`2d26bb8d`/`bff4c85f` 检查后运行并恢复原 SD 启动。P 帧输出
`RPIVIDPDECODETEST PASS error=0 idr=1 p=1 ref=1 restored=1 watchdog=1/0
idr_luma=4096/4096 p_luma=4096/4096 ref_luma=4096/4096
idr_chroma=2048/2048 p_chroma=2048/2048 ref_chroma=2048/2048
commands=60/68 phase2=80 dpb=2 irq=2/2 recovery_error=0`；B 帧输出
`RPIVIDBDECODETEST PASS error=0 idr=1 p=1 b=1 order=1 restored=1 watchdog=1/0
luma=4096/4096/4096 chroma=2048/2048/2048 commands=60/68/76 phase2=80
dpb=4 irq=3/3 recovery_error=0`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-pb-hw-20261225-arm64`。
这次只验收指定的 64×64 x265 P/B 作业及参考保留；任意HEVC码流、多slice/tile
组合、渲染、V3D输出和长期稳定性仍未验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

RPiVid dependent WPP与tile解码真机验收（2026-12-25）：用当前提交重建的
`--rpivid-dependent-decode-test`和`--rpivid-tile-decode-test`镜像，经
U-Boot XMODEM-1K 加载到 Pi 4B RAM，未覆盖SD启动文件；两轮均在启动前
检查原 MBR/system CRC32 `2d26bb8d`/`bff4c85f`，结束后恢复原SD启动。
Dependent WPP输出`RPIVIDDEPDECODETEST PASS error=0 decoded=1 verified=1
restored=1 watchdog=1/0 luma=16384/16384 chroma=8192/8192
commands=136/136 irq=1/1 recovery_error=0`；tile输出
`RPIVIDTILEDECODETEST PASS error=0 decoded=1 verified=1 restored=1
watchdog=1/0 luma=16384/16384 chroma=8192/8192 commands=240/240
irq=1/1 recovery_error=0`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-tile-hw-20261225-arm64`。
本轮只验收这两个指定x265夹具及真实完成路径；任意HEVC码流、混合多slice/tile组合、
渲染、V3D输出和长期稳定性仍未验收，`hardware_verified=false`，全部20类硬件目标
仍未完成。

Pi 4B framebuffer firmware地址与实际早期预留调查（2026-12-25）：`--framebuffer-cli`
RAM镜像首次启动在`up_allocate_heap`中打印
`heap: dynamic DTB reservations are not allocated` 和
`heap: early framebuffer reservation failed` 后PANIC，未进入shell；原SD启动文件
没有被写入。核对Raspberry Pi firmware wiki、Raspberry Pi Linux 6.6/6.12
`bcm2708_fb`实现和裸机实现后，确认property mailbox可能返回物理地址
`0x00000000 + physical`、VideoCore alias `0x40000000 + physical` 或
`0xc0000000 + physical`，不能把返回值直接当作已是`0xc0000000` DMA别名。
`bcm2835_framebuffer_configure()`现统一规范化为Pi 4外设DMA alias，并拒绝
`0x80000000`高位混淆和零物理地址；固件的`0x40000000`/`0xc0000000`
地址形式均被测试覆盖。早期预留失败时：已确认release成功则输出具体负errno并
继续启动（无framebuffer），release结果不确定才PANIC；成功截断堆仍需完整范围、
对齐和RAM校验。完整`tests/video/run_tests.sh`、Pi 4B构建配置隔离测试和
`--framebuffer-cli` ARM64专用镜像构建通过，镜像SHA-256为
`641a5986826fedc6ef61994e0d99d259c83b45d5681f0551b686ab72fa27df66`
（最终重建`sinxos-init`）和
`3fa72f888f222014127d03552389bd85b477e22695721711c3aa99fabc444a20`
（`sinxos-rpi4b.img`）。上述首次失败日志已归档到
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-framebuffer-early-fail-20261225-arm64`。
当前板卡仍因旧镜像PANIC需要物理断电，修复镜像尚未上板；真实早期堆截断、
`/dev/fb0` VFS、fb shell、HDMI/DSI物理像素、HPD/DDC/VSync/page flip仍未
验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Pi 4B framebuffer真实DTB绑定与release响应修正（2026-12-25）：修正后的
`--framebuffer-cli`镜像经U-Boot XMODEM-1K加载到RAM（SD启动文件未写）：
首轮真实DTB校验返回`-19`并进入无framebuffer shell。核对板卡加载的
`bcm2711-rpi-4-b.dtb`确认`/soc/fb`的`firmware` phandle指向
`/soc/firmware`，后者才通过`mboxes`指向mailbox；旧校验错误要求前一级
直接指向mailbox。修正为两级拓扑校验并新增“直连mailbox、错误mboxes、
firmware禁用”反向控制。修复后再次上板，configure成功但随后
`heap: early framebuffer release is uncertain`并PANIC；对照Raspberry Pi
Linux `bcm2708_fb`实现和property协议，确认部分固件会将零长度的
`0x00048001` release响应大小写成0且不带通常的0x80000000成功位。现只对
“单tag、零请求/零响应长度”精确放宽这一成功位，仍要求tag回显、长度、
完整消息大小、终止符和事务状态全部正确，其他错误保持拒绝。完整
`tests/video/run_tests.sh`、mailbox回归、`tests/test_rpi4b_build_config.sh`
与`--framebuffer-cli` ARM64构建通过；修复镜像SHA-256为
`6d2848527422c2afe8ad63908a6b377a9d7df03134cffb50a07df4209374ccf5`
（`sinxos-init`）和
`957accfe9e6c4fc8a0688cd734f1a067edb85f18a74ad1c8aa65bb111c977036`
（`sinxos-rpi4b.img`）。两轮日志归档到
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-framebuffer-dtb-release-20261225-arm64`。
第三轮因旧安全PANIC停留在无shell状态，未加载修复镜像，不能宣称已真机
验收；下次开始前需对GLOBAL_EN做一次完整物理断电。真实早期堆截断、
`/dev/fb0`、fb shell命令、HDMI/DSI像素、HPD/DDC/VSYNC/page flip仍为
`hardware_verified=false`，全部20类硬件目标仍未完成。

Pi 4B framebuffer原始响应诊断阶段（2026-12-25）：上一提交的镜像再次经
U-Boot XMODEM-1K加载，仍输出`heap: dynamic DTB reservations are not allocated`
和`heap: early framebuffer release is uncertain`。本轮不再放宽协议，也不在
失败后追加新的mailbox事务。`bcm2835_mailbox_properties_detailed()`现保存
原始外层状态、消息大小、终止符和每个tag的tag/请求长度/响应状态/响应长度；
`bcm2835_framebuffer_configure_detailed()`分别保存configure和几何查询事务，
以及firmware返回的原始地址、大小、候选几何/pitch/偏移和最后失败阶段；
`raspi4b_framebuffer_early_*`保存最后一次早期预留或探针的release原始响应。
普通configure/release接口的验证规则和返回语义保持不变。下一次启动在原文
错误之后输出`diag_*`字段，且不再发送额外mailbox请求。mailbox成功/异常响应
与超时、framebuffer配置/几何失败、release正常和异常、平台快照回归、完整
video回归、Pi 4B构建配置隔离和`--framebuffer-cli` ARM64构建通过；镜像未
解析符号为0，SHA-256为
`5ef7774e2b23d5e2ecd9bb9f464c1f921a7b8bd3f73ba4ea11f80e5a2204d36c`
（`sinxos-init`）和
`ac1ace928e36ce9af7f42032b3f5fea4850bea64eedf7a7fb4b676ac2a0d800e`
（`sinxos-rpi4b.img`）。本轮板卡停在旧安全PANIC且串口无shell，未加载
诊断镜像；原始失败日志和主机验证结果归档到
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-framebuffer-release-diagnostic-20261225-arm64`。
需通过GLOBAL_EN完整断电后复验；真实早期堆截断、`/dev/fb0`、fb shell、
HDMI/DSI物理像素、HPD/DDC/VSYNC/page flip仍未验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI板级适配器阶段（2026-12-25）：新增`raspi4b_pcie_msi_board_initialize/start/stop/recover/close`，从活动Pi 4B DTB读取第二路`msi`中断并绑定真实GIC attach/enable/disable/detach回调。初始化只验证资源；start/stop按MSI会话顺序处理，失败保留fault并显式recover，close拒绝活动对象。PCIe主机组合回归、3份反向控制、配置隔离和`--pcie-msi-test` ARM64构建通过；启用镜像包含5个板级MSI符号及`PCIEBRINGUP MSIBOARD`诊断，未解析符号为0。该诊断只构造并立即关闭适配器，不启动MSI、不写端点Enable；当前板卡不可达，尚无VL805 MSI请求或GIC真机投递，`hardware_verified=false`。

Pi 4B 启动失败边界观测（2026-12-28）：现场对照时，板卡不经过 USB
继电器，只连接串口并手动上电，串口仍没有输出，板卡未进入启动流程。
这与继电器脉冲后的观测结果相同，因此当前启动失败不能归因于继电器。
该观测只说明手动上电和继电器上电两条路径都未观察到启动，不能据此
定位故障在 SD 卡、供电或板卡。此前记录的同日继电器冷启动进入 shell
是该板在另一时刻成功启动的一次观测；当前失败状态不能沿用那次结果作为
已通过验收，framebuffer、DMA 和 PCIe MSI 等真机项目仍保持
`hardware_verified=false`。
