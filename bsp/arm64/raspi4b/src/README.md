# Pi 4B 板级适配与驱动

本目录包含设备树资源检查、板级初始化及 Pi 4B 特定适配；可复用的
公共驱动位于 [drivers](../../../../drivers/README.md)。不要仅凭设备树
节点存在就访问寄存器，也不要在未确认接线时改变引脚。

| 组件 | 当前范围 |
| --- | --- |
| `raspi4b_console` | PL011 控制台，真机可选 RX IRQ/缓冲/阻塞读取，TX 轮询 |
| `raspi4b_smp_test` | 默认关闭的四核自检：任务逐一绑到 CPU0..3 并在屏障会合，验证每核 20 ms 定时唤醒、共享自旋锁 80,000 次计数和四个 GIC SGI；仅由 `RASPI4B_SMP_SELFTEST`/`--smp-test` 启动 |
| `raspi4b_pmu` | 默认关闭的只读 `arm-pmu` DTB 校验：要求 Cortex-A72 PMUv3 compatible、四个精确中断及 CPU affinity、无 MMIO `reg`；不访问 PMU 寄存器或自动启动会话 |
| `raspi4b_pmu_irq` | 默认关闭的 PMU SPI 适配：独占绑定 GIC `48..51`，SMP 下把各 SPI 路由到对应 CPU；先武装 PMU 再启用 GIC，确认溢出后有限重装并重新武装，失败屏蔽中断并保留 FAULT 供显式恢复 |
| `raspi4b_pmu_test` | 默认关闭的 PMU 自检：在任务上下文逐核探测 PMUv3，测量周期、单事件、双槽位分组、有限重装与两次溢出中断，清理后恢复原状态；QEMU 因 PMU 线接 PPI7 而在每次确认挂起位后注入 SPI 并报告 `gic_injected` |
| `raspi4b_v3d_resources` | 默认关闭的只读 V3D DTB 校验：仅接受 `/v3dbus/v3d@7ec04000`、hub/core0 的精确转换窗口、GIC IRQ106、CPRMAN clock5 与 PM domain1/reset0；原厂 disabled 节点返回 `-ENODEV`，不改 DTB 或访问硬件 |
| `raspi4b_csi_dsi_resources` | 默认关闭的只读 CSI/DSI 运行时 DTB 校验：识别 UNICAM CSI0/1 与 DSI0/1，禁用节点只报告 present/active；活动节点须通过精确窗口、GIC IRQ、CPRMAN/固件时钟、PM 电源域、互指的一跳 endpoint graph 及 data-lanes 校验。仅在全部通过后发布结果，不映射 MMIO、不申请时钟/电源/IRQ/引脚、不启用节点 |
| `raspi4b_dsi_native` | 默认关闭的 DSI0/1 原生适配：验证活动资源的精确 MMIO/IRQ/PLLD-DSI及escape/pixel时钟ID/电源域，向通用DSI控制器提供严格白名单直接MMIO与注入延迟；DSI1只读ID位于reg窗口末后的`0x8c`单独放行且禁止写。初始化不触碰硬件，仍由后续provider持有power/clock/panel |
| `raspi4b_camera_sensor_resources` | 默认关闭的只读摄像头 overlay 校验：接纳 I²C0mux 两个通道下唯一的活动 IMX219(0x10) 或 OV5647(0x36)，核对 24/25MHz fixed XCLK、三项 fixed supply、firmware expgpio 主电源线及活动 CSI0/1 反向 endpoint；禁用节点只报 present/inactive，不访问 I²C/GPIO/CSI |
| `raspi4b_camera_probe` | 默认关闭的摄像头真实探测事务：快照并核对 expgpio 主供电为 active-high 输出、按需上电与回读，使用调用者连续 VPU 范围初始化 I²C0mux channel，再读取 IMX219/OV5647 ID；close/recover 按传感器 standby→I²C/pin/clock→原供电电平逆序恢复，部分失败保留对象 |
| `raspi4b_camera_capture` | 默认关闭的联合采集事务：只绑定已识别/已配置摄像头与空闲 Unicam，按固定模式生成精确窗口/stride/lane/RAW10/非连续时钟配置；先 start receiver 再 sensor stream on，stop 先 stream off 再停 receiver，失败先关闭传感器流并保留 FAULT 供显式恢复 |
| `raspi4b_camera_capture`缓冲池集成 | 联合事务可从未分配、32字节对齐的1..8帧 `BCM2835_CAMERA_BUFFER_POOL` 预留下一帧；wait成功自动进入READY FIFO，硬件停止/恢复后才abort CAPTURE，USER/READY所有权不丢失 |
| `raspi4b_camera_capture_shell` | 默认关闭的`camera status\|open\|capture\|close\|recover`显式命令：`open`建立当前overlay的供电、I²C识别、模式与固定帧池但不采集，`capture`按256字节分块读完一帧并输出CRC32/非零字节数，`close`逆序停stream/释放硬件，`recover`只处理保留故障，无扫描、自动重试或启动访问 |
| `raspi4b_v3d` / `raspi4b_v3d_native` | 默认关闭的 late-init 只读识别：确认 firmware power domain1 与 clock5 已开，读取七个 V3D ID 字后重查状态并缓存结果；失败不发布，不写电源/时钟/复位；`RASPI4B_V3D_SELFTEST` 输出 `V3DTEST PASS/SKIP/FAIL` |
| `raspi4b_v3d_reset` | 默认关闭的 V3D 复位/ASB 原生适配：限定 PM/GRAFX、ASB bridge ID 与 RPiVid ASB 三个精确 MMIO 地址，构造默认关闭的复位会话；`RASPI4B_V3D_RESET_SELFTEST` 以 `V3DRESETTEST` 验证复位前后身份并恢复快照 |
| `raspi4b_v3d_device` | 默认关闭的 V3D 事务：初始化只快照 power/clock，start 按需开 firmware domain1 和 clock5、执行 reset、读身份并复核，stop 按 reset/ASB→clock→电源顺序恢复；`RASPI4B_V3D_DEVICE_SELFTEST` 输出 `V3DSESSIONTEST` |
| `raspi4b_v3d_irq` | 默认关闭的 V3D 共享 IRQ106 适配：独占 GIC 绑定、精确 hub/core 中断寄存器读写、先关 GIC 再屏蔽/清除/卸载的清理顺序；`RASPI4B_V3D_IRQ_SELFTEST` 软件触发拥有位并输出 `V3DIRQTEST` |
| `raspi4b_v3d_mmu` | 默认关闭的 V3D 单级 MMU 适配：精确 hub MMU 寄存器、调用者 4 MiB 页表/scratch、缓存同步和边界轮询；`RASPI4B_V3D_MMU_SELFTEST` 使用静态表在 IRQ106 下映射/刷新并输出 `V3DMMUTEST` |
| `raspi4b_v3d_cache` | 默认关闭的 V3D 4.2 缓存动作适配：限定 core0 `L2TCACTL`/`SLCACTL`，支持失效与 TFU/CSD 可见性所需的有界回写，核对 firmware domain1/clock5，写后 DSB |
| `raspi4b_v3d_queue` | 默认关闭的 V3D 队列适配：允许 core0 CLE/TFU/CSD 精确寄存器窗口，绑定活动 MMU/IRQ/cache；`RASPI4B_V3D_QUEUE_SELFTEST` 依次执行 render NOP、4×4 R32F TFU 拷贝逐字校验、单条 QPU no-op CSD 与 cache clean，失败时停 IRQ→reset→确认→恢复，输出 `V3DQUEUETEST` |
| `raspi4b_rpivid_resources` / `raspi4b_rpivid` | 默认关闭的 RPiVid 资源与只读探测：验证 `/scb/codec@7eb10000`、intc/hevc、IRQ130、clock11，在 clock 保持开启时读取 ICTRL/RPI_VERSION；`RASPI4B_RPIVID_SELFTEST` 输出 `RPIVIDTEST`，无写路径 |
| `raspi4b_rpivid_device` | 默认关闭的 RPiVid 时钟事务：绑定 firmware clock11 state owner，按需开启、显式关闭再开启、读身份并恢复原状态；`RASPI4B_RPIVID_DEVICE_SELFTEST` 输出 `RPIVIDSESSIONTEST`，无 RPiVid MMIO 写 |
| `raspi4b_rpivid_irq` | 默认关闭的 RPiVid 独占 IRQ130 适配：只接受精确 intc `0xfeb10000/0x1000`、clock11 前置启用和独占 GIC 绑定；先屏蔽并 W1C 清 owned latch，再启用 active1/active2，最后开 GIC，关闭时先关 GIC；`RASPI4B_RPIVID_IRQ_SELFTEST` 输出 `RPIVIDIRQTEST`，不伪造中断或提交解码 |
| `raspi4b_rpivid_command` | 默认关闭的 RPiVid phase-1 命令缓冲适配：需要 64 字节对齐 DMA 内存，退栈前补零并 `up_clean_dcache`/DSB；自检还计算 I/QP26 概率向量、追加直接 DMA 位流四条命令并解析固定 SPS/PPS/slice 并生成60条IDR作业命令并准备80写phase-2输出计划并持有六区内核堆DMA工作区并预备phase1→phase2完整作业；核心作业构造器与runner同时支持最多17行的WPP、多slice行对齐/dependent WPP、PPS平面tile及tile多slice网格，主机WPP/多slice/dependent WPP/tile/tile多slice夹具分别规划100/152/136/84/240条，本适配自检仍固定60条；`RASPI4B_RPIVID_COMMAND_SELFTEST` 输出 `RPIVIDCMDTEST`，不访问 MMIO |
| `raspi4b_rpivid_decode_test` | 默认关闭的真机专用解码诊断：启动clock11/IRQ130、分配真实工作区、提交内嵌x265 IDR的60+80阶段作业，2秒轮询、核对COL128黑帧Y16/C128，正常时完整恢复并停15秒PM看门狗；无法确认停机时保留工作区和看门狗等待复位，输出`RPIVIDDECODETEST`；尚未在真机执行 |
| `raspi4b_rpivid_dependent_decode_test` | 默认关闭的真机专用dependent-WPP诊断：2048字节命令区、332字节夹具和136条多slice作业，同样由15秒PM看门狗与2秒轮询保护，核对首个64×256 COL128列，正常恢复并停表，输出`RPIVIDDEPDECODETEST`；尚未在真机执行 |
| `raspi4b_rpivid_tile_decode_test` | 默认关闭的真机专用四slice tile诊断：372字节夹具、2048字节命令区和240条作业，保持看门狗、恢复及COL128校验，输出`RPIVIDTILEDECODETEST`；尚未在真机执行 |
| `raspi4b_rpivid_p_decode_test` | 默认关闭的真机专用双表面IDR→P诊断：116字节两帧夹具、两套真实Y/aux表面和DPB绑定runner，先提交槽0首个IDR，再引用槽0提交槽1 P帧；核对两次COL128黑帧、参考输出保留、完整POC及generation，15秒看门狗与2秒有界轮询下恢复，输出`RPIVIDPDECODETEST`；尚未在真机执行 |
| `raspi4b_rpivid_b_decode_test` | 默认关闭的真机专用三表面IDR→P→B诊断：133字节三帧夹具、三套真实Y/aux表面，依次提交POC0/2/1并从重排API取得IDR/B/P显示顺序；核对三黑帧、引用保留、60/68/76命令和POC/generation，15秒看门狗保护三作业，输出`RPIVIDBDECODETEST`；尚未在真机执行 |
| `raspi4b_rpivid_phase1` | 默认关闭的 RPiVid phase-1 启动适配：初始化只校验 DTB HEVC 窗口，不读寄存器；直接写仅限 PU/系数基址与步长、`CFNUM`、最后 `CFBASE`，直接读仅限 `CFSTATUS`/`CFNUM`/`STATUS`，硬件访问前必须通过命令、DMA 区间、步长与 IRQ 代次预检 |
| `raspi4b_uart_irq_test` | 看门狗保护下接收 32×128 字节串口挑战，验证 RX IRQ 后进入交互 shell |
| `raspi4b_gpio` | 检查 GPIO 设备树及排针范围，调用公共 GPIO 驱动 |
| `raspi4b_gpio_node` | 默认关闭的显式单pin `/dev/gpioN` 组合：接受GPIO2..27输入浮空/上拉/下拉与推挽输出，强制调用者断言原输出latch；通过pinctrl lease保存原mux/pull，每次读写前复核，类型切换重应用lease，关闭先注销再restore/release。默认拒绝ALT、开漏和中断pin；启用`RASPI4B_GPIO_NODE_IRQ`后可绑定同控制器已初始化IRQ owner，仅接纳上升/下降/双边沿，使能前复核lease并在关闭时先detach；无自动boot、GIC路由创建或pin选择 |
| `raspi4b_gpio_shell` | 默认关闭的`gpio`显式会话：open创建并注册节点后打开`/dev/gpioN`，read/write经真实`GPIOC_READ/WRITE`，close/recover先关闭文件再恢复节点与IRQ路由；输入引脚写由字符设备拒绝，参数/未打开/文件故障保留状态 |
| `raspi4b_gpio_irq_board` | 默认关闭GPIO IRQ链路的运行时板级绑定：从当前FDT和唯一BSP GPIO provider构造有界MMIO，复用已有映射或首次初始化GPIO，再交给完整IRQ资源/窗口/独占GIC145/146生命周期；不选择/claim pin、不启用borrowed GIC线 |
| `raspi4b_gpio_shell` | 默认关闭的`gpio`显式会话：只接受GPIO2..27与明确模式/latch断言，管理单个节点及可选IRQ路由；status只读，close先节点后路由，recover重试保留失败；不在boot阶段选pin或claim pin |
| `raspi4b_firmware` | 校验带子节点的 firmware mailbox，发现 expgpio、ACT/PWR LED、SD/camera regulators、clock 和 reset；只读诊断覆盖 8 线状态/配置、5 个 regulator 和固件时钟；默认不写灯、改向、调压或切时钟 |
| `raspi4b_otp_resources` | 默认关闭的纯 DTB OTP 校验：活动 `/soc/nvmem`、otp/customer/private 三个 `raspberrypi,rpi-otp` 子节点、firmware phandle、唯一 block 与 192 字上限；不接受未知活动 OTP 节点，不访问 mailbox/OTP，`rw` 不授予写权限 |
| `raspi4b_otp` | 默认关闭的只读 OTP 组合：用当前运行时 DTB 资源和已拥有 mailbox 创建三个 `rpi_otp_s`，提供按 region 的有界读取；初始化不访问硬件，无 boot 调用、节点或 OTP 写入口 |
| `raspi4b_otp_shell` | 默认关闭的 `otp` 命令：`open/status/close/probe otp|cust|priv`；probe 读完整块后擦除缓冲，只输出了字节数与非零计数，不打印 OTP 值，无写命令或 boot 调用 |
| `raspi4b_led` | 默认关闭的显式 LED 控制会话：要求 ACT 已是 GPIO42 输出、PWR 已是 expgpio 输出，记录原始逻辑状态，写入后回读核对；close 恢复两灯，失败保留会话；禁止活动时重新发现，不创建 boot 调用或改引脚方向 |
| `raspi4b_led_shell` | 默认关闭的 `leds` shell 命令：`status` 只读，`open` 显式开会话，`act/pwr on|off` 写入，`restore` 恢复；错误参数/失败返回不伪装成功，未执行命令时不触碰 LED |
| `raspi4b_clock` | CPRMAN/firmware 时钟发现、只读诊断、实测查询与受确认改频；为会话层提供mailbox副本，VPU/core前后采样仍不授予BSC lease；保留失败gate事务/映射，重新发现不清故障 |
| `raspi4b_cpu_frequency` | 默认关闭的显式CPU频率执行器：通过固件时钟会话独占ARM clock，start只保存原值，original/normal/warning/critical遵守调用者范围，warning与critical确认值不得高于目标；写入或安全边界失败进入FAULT，stop/recover精确恢复原频率；无boot调用、电压或自动热策略 |
| `raspi4b_gpio_window` | 只读 pinctrl 的纯窗口策略，保留原始长度；仅对精确 `0xb4` legacy 长度按已核对 BCM2711 布局、完整 ranges/映射和冲突检查允许访问到 `0xf4` |
| `raspi4b_bus_dtb` | I²C/SPI共享的只读provider/pin归一化、全部pinctrl状态、GPIO consumer/hog及直接/soc MMIO冲突校验；不授予运行时资源，任一resources启用时只编译一次 |
| `raspi4b_spi_resources` | 默认关闭的纯DTB校验：normal SPI0/3/4/5/6、唯一clock/GPIO、IRQ/MMIO、native-CS信号路由和显式外设mode/频率；不接受GPIO CS或未知SPI能力，无MMIO/总线注册 |
| `raspi4b_aux_spi_resources` | 默认关闭的纯DTB校验：已启用AUX SPI1、共享AUX门控/时钟链、level-high IRQ、显式active-low GPIO CS、mode0/2外设、GPIO19..21 ALT4及pin/GPIO/MMIO冲突；SPI2无Pi 4B可用路由证据而拒绝，无MMIO/gate写/租约或节点 |
| `raspi4b_aux_spi_bus` | 默认关闭的AUX SPI1生命周期：实际resources/core/共享pinctrl组合，平台取得共享门控位2和固定/上界时钟，由租约pinctrl驱动CS并调用外部时序确认；按DTB设备mask/mode/最高频率准入，停机后才恢复pin并最后释放平台，故障保留供显式恢复关闭；无实际provider或OS入口 |
| `raspi4b_pwm_resources` | 默认关闭的纯DTB校验：启用PWM0/PWM1精确映射、CPRMAN clock30、可选assigned提示、无DMA、每通道一个合法外部PWM pin route及共享pin/GPIO/MMIO冲突；不含MMIO/clock/pin租约或输出 |
| `raspi4b_i2s_resources` | 默认关闭的纯DTB校验：唯一启用I²S、精确0x24映射、CPRMAN clock31、GPIO18..21 ALT0或GPIO28..31 ALT2的CLK/FS加TX/RX数据子集、可选标准DMA 2/3描述及共享pin/GPIO/MMIO冲突；内部路由拒绝，不含MMIO/clock/pin/DMA租约或音频输出 |
| `raspi4b_bt_resources` | 默认关闭的纯DTB蓝牙准入：AUX UART1精确映射、AUX clock0/CPRMAN VPU、共享IRQ93、BCM43438 230400、固件GPIO0 shutdown、GPIO30..33 ALT5及pin/GPIO/MMIO冲突；标准PL011控制台占用GPIO32/33时明确EBUSY，无MMIO/固件/租约或蓝牙协议 |
| `raspi4b_bt_bus` | 默认关闭的蓝牙UART生命周期：真实resources/AUX UART/pinctrl组合，六脚租约同时核对GPIO14/15控制台ALT0并配置GPIO30..33 ALT5；平台契约取得AUX clock0/稳定父时钟与BT_ON控制，先配置后上电，关闭按UART→下电→恢复释放pin→归还平台执行，失败全部保留供显式恢复；无实际gate/CPRMAN/固件GPIO provider、HCI或真机 |
| `raspi4b_bt_platform` | 默认关闭的蓝牙平台适配器：把BT bus契约接到共享AUX门控bit0、CPRMAN VPU父频率观测和固件expgpio `BT_ON`；取得前后核对父频、先关断再开门控，上电后读回并等待120ms、关闭先断电，失败保留门控/电源供重试；父频持续稳定仍为调用者契约，尚无启动接线、HCI或真机 |
| `raspi4b_bt_device` | 默认关闭的端到端蓝牙UART组合：进程内唯一owner，串接真实provider/bus；板级入口从当前FDT校验资源、已初始化CPRMAN/固件GPIO、六脚原始快照与受限pinctrl写入，组成identity UART和ARM timer。保留初始化/数据故障供recover_close，不注册boot/HCI；无真机 |
| `raspi4b_bt_hci` | 默认关闭的设备到HCI绑定：确认蓝牙设备健康并接上有界transport，提供Reset、Local Version/Commands/Features、Buffer Size、BD_ADDR及原始exchange；正常关闭先停设备再注销transport，故障恢复先完整关闭设备、再清解析器/FAULT，绝不重发命令；无boot调用、ACL/固件或真机 |
| `raspi4b_bt_firmware_test` | 默认关闭的专用RAM诊断：读取VPU观测作为显式父频契约，建立真实设备/HCI，下载显式嵌入的C0/C5许可HCD，校验版本/BD_ADDR并恢复关闭；失败走recover_close且不重放，仅专用镜像调用，未上板 |
| `raspi4b_i2s_bus` | 默认关闭的I²S生命周期：真实resources/core/共享pinctrl组合，平台独占控制器/clock31并保证精确连续BCLK，按DOUT/DIN准入方向；收发前核对pin，停止后才可换速率；关闭先停/恢复核心，再恢复释放pin，最后平台release，故障保留供显式恢复；无实际provider/OS/DMA |
| `raspi4b_i2s_clock` | 默认关闭的I²S时钟桥：把已验证PCM clock31对象绑定为platform acquire/set_rate/release回调；仅接受clock31、精确平均速率，先恢复/停止/卸载后再释放held，失败保留供重试；不含真实父PLL/provider或GPIO |
| `raspi4b_i2s_device` | 默认关闭的端到端组合：DTB资源、原始pin快照、受限板级pinctrl、真实CPRMAN父源观察、PCM clock31、identity I²S映射与ARM timer；包装apply/write/read/restore/close/recover，发布时重绑all自引用与lease链，支持initialize_board从运行时FDT/全局CPRMAN发现父源，无启动调用/父PLL持续租约 |
| `raspi4b_i2s_audio` | 默认关闭的`/dev/i2s0`包装：字符FIFO ops接board device，故障recover执行设备recover_close并从source重建；close先注销再关闭，忙open不改状态；无启动调用/真机验收 |
| `raspi4b_i2s_shell` | 默认关闭的`i2s status\|open\|format\|restore\|write\|read\|close\|recover`显式命令：选择source 1/6并打开`/dev/i2s0`，显式设置8..384kHz、16/24/32位、TX/RX及有界超时，4字节对齐最多256字节的单次FIFO传输；失败保留错误且不重放，启动不配置或访问流 |
| `raspi4b_pwm_bus` | 默认关闭的PWM生命周期：实际resources/core/共享pinctrl组合，平台取得控制器与固定/上界PWM clock，输出前核对全部pin，apply管理双通道并保留失败；关闭先停输出恢复PWM再归还pin与平台，故障显式恢复关闭；无实际provider/OS |
| `raspi4b_pwm_device` | 默认关闭的PWM设备组合：组合实际resources、可写板级pinctrl、原pin、实例IO、CPRMAN固定时钟和PWM bus；`initialize_board`从已初始化`raspi4b_clock`取得provider并绑定0xfe20c000/0xfe20c800的0x28窗口。初始化不输出，失败保留bus供恢复，apply/restore/close委托并保留fault；无boot调用或OS节点 |
| `raspi4b_pwm_session` | 默认关闭的单owner PWM会话：`open`显式打开一个实例、取得固定PWM clock并让两通道保持禁用；`apply`按channel严格校验2..UINT32_MAX周期及0..range占空比，保留另一通道上次配置并经设备组合写入；`restore`停输出但保留session，`close`/`recover_close`按安全顺序释放。故障保留待显式恢复，不重放请求 |
| `raspi4b_pwm_shell` | 默认关闭的`pwm`命令：`status`只读且不访问硬件，`open`显式开会话，`set`要求完整range/duty/polarity/idle/enable参数，`restore/close/recover`要求匹配实例。启动只注册命令，不调用open；错误原样返回，不提供跳过range/duty边界的快捷入口 |
| `raspi4b_spi_bus` | 默认关闭的normal SPI板级生命周期：实际resources/master/共享pinctrl组合，完整设备ID与DTB模式/限速、默认fixed-clock/controller契约，显式initialize_ceiling可接持续父频率上界；先停机解绑再恢复pin并最终归还platform；保留失败供owner显式恢复关闭。无实际provider/节点/启动调用 |
| `raspi4b_spi_vpu_clock` | 默认关闭且随normal SPI board编译的只读CPRMAN VPU clock20范围适配器：调用者显式给出连续min..max，acquire/release只读核对源/父频/观测范围/漂移，返回fixed值或持续上界；不写VPU/PLL，不把单次观测或固件limits当作lease，release失败保留acquired/fault |
| `raspi4b_spi_board` | 默认关闭的normal SPI板级组合：校验实际控制器/五信号掩码与可写pinctrl、读取已路由信号的精确原状态，绑定direct MMIO/ARM generic timer与VPU范围适配器，保留两个native-CS显式设备ID；等范围走fixed入口、宽范围走ceiling入口。保留bus清理失败供recover_close，不探测、不注册、不启用禁用DTB |
| `raspi4b_spi_node` | 默认关闭的单总线`/dev/spiN`组合：仅在normal SPI board ready后以`SPIDEV_USER((bus<<1)|cs)`设备ID调用`spi_register`；注册失败回滚board并保留二次清理失败，健康/外部故障恢复均先注销字符节点，再关闭或恢复board。无传输、探测、扫描、DTB启用 |
| `raspi4b_spi_boot` | 默认关闭的late-init注册组合：以显式250..500MHz VPU父源范围逐个尝试FDT启用的normal SPI0/3/4/5/6，明确跳过独立AUX总线2；disabled跳过，其他失败逆序回滚，清理失败保留mask/fault。恢复按每个节点真实fault选择close或recover_close；无传输/探测/DTB变更 |
| `raspi4b_spi_shell` | 默认关闭的`spi status\|open\|read\|write\|exchange\|close`显式命令：仅打开已注册normal SPI0/3/4/5/6字符节点，固定8位、native CS0/1与MODE0..3，1 kHz..125 MHz；每次为1..32字节单次`SPIIOC_TRANSFER`且末尾取消片选，无扫描、reset、重试或启动访问 |
| `raspi4b_vpu_range` | 共享只读边界观测：验证调用者显式VPU min..max、CPRMAN身份/未fault、clock20启用/source/parent/rate及范围后仅发布observed；不写寄存器、不取得lease，单次观测不能证明连续性 |
| `raspi4b_aux_spi_board` | 默认关闭的AUX SPI1板级组合：校验共享AUX gate bit1和VPU范围，组合真实AUX gate控制器、direct AUX/SPI MMIO、timer、pinctrl、三信号及GPIO CS原状态，并要求调用者显式提供select_timing与隐藏CS latch断言。等范围走fixed、宽范围走ceiling，保留故障供recover_close；无boot/probe/DTB启用 |
| `raspi4b_aux_spi_node` | 默认关闭的AUX SPI1字符节点与序列适配器：保留调用者显式latch/timing/VPU契约，发布`/dev/spi1`；把1..16段标准sequence按deselect拆成连续GPIO-CS组，MMIO前快照全部TX，失败只回填已收前缀且不重放，总期限100ms。无自动boot、探测或扫描 |
| `raspi4b_i2c_resources` | 默认关闭的纯 DTB 校验：直接 BSC0/1/3/4/5/6及显式i2c0mux通道0/1、MMIO/IRQ/CPRMAN、合法 pin 对及 pinctrl/GPIO/hog 冲突；无 MMIO、无总线注册，不授予时钟/引脚归属 |
| `raspi4b_i2c_bus` | 默认关闭的资源生命周期：要求实际 platform clock/controller lease 和明确 pin 原状态，组合 resources/BSC master/pinctrl；按 BSC 停机→pin 核对/恢复/释放→platform 释放关闭，失败保留资源供显式恢复；尚无实际 platform provider 或启动调用，字符节点由单独 device 组合层注册 |
| `raspi4b_i2c_device` | 默认关闭的组合层：先完成真实 resources/pinctrl/BSC/platform 生命周期，再经通用 `I2C_DRIVER` 发布 `/dev/i2cN`；关闭先注销节点，忙打开或注销失败不改状态，`-ENOENT` 证明上层已移除后继续关闭，bus 关闭失败保留供显式 recover_close；不创建 boot 调用或实际平台 provider |
| `raspi4b_i2c_vpu_clock` | 默认关闭且随I²C board编译的只读VPU范围适配器：要求调用者显式提供持续`minimum..maximum`契约，acquire/release只调用CPRMAN observation核对clock20、source、parent和range并记录observed；不写VPU/PLL、不只凭固件max或单次采样建立保证，范围漂移于release返回EUCLEAN并保留acquired |
| `raspi4b_i2c_board` | 默认关闭的I²C板级组合：校验实际资源/唯一可写pinctrl、读取两脚原状态，绑定direct MMIO、ARM generic timer绝对时间、IRQ save/restore transition和VPU范围适配器后进入真实bus生命周期；支持显式范围配置、i2c0mux通道及从已初始化全局CPRMAN/FDT取默认限额的helper。保留bus清理失败供recover_close，不注册节点、不启用DTB或boot调用 |
| `raspi4b_i2c_node` | 默认关闭的单总线`/dev/i2cN`组合：在BSC board完整ready后才调用`i2c_register`，注册失败回滚底层并保留二次清理失败供恢复；健康关闭先注销节点再释放board，忙打开或注销失败不触碰板级；外部/底层故障的`recover_close`同样先注销，再恢复关闭board。支持显式i2c0mux通道0/i2c0与通道1/i2c_csi_dsi，物理总线仍为/dev/i2c0，不按别名或引脚状态猜通道。不扫描、不传输、不启用DTB |
| `raspi4b_i2c_boot` | 默认关闭的late-init注册组合：以显式250..500MHz VPU父源契约逐个尝试FDT启用的BSC0..6，disabled节点跳过，其他失败回滚已注册节点；清理失败保留mask/fault与静态组合供恢复。恢复按每个节点真实故障分别选择close或recover_close，不把健康节点送入恢复路径。无传输、扫描、客户端或DTB变更 |
| `raspi4b_pinctrl` | 共用已验证 GPIO 映射，默认只读 GPIO2–27 raw mux/pull；仅在显式`raspi4b_pinctrl_enable_writes`、无租约/占用且完整`0xb4→0xf4`窗口成立时安装受限FSEL/SET/CLR/PUP_PDN写回调；绑定后禁止GPIO重初始化清除映射；`--pinctrl-test`真机快照待验收 |
| `raspi4b_reset` | 检查 PM 设备树资源，调用公共复位驱动 |
| `raspi4b_emmc2`、`raspi4b_sd` | eMMC2 资源诊断和实验性 SD PIO 块设备 |
| `raspi4b_sd_shell` | 默认关闭的`sd status\|open\|read\|write\|close`显式命令：通过真实块驱动打开`/dev/mmcsd0`，校验geometry和512字节扇区范围；只读会话始终可用，写入仅在`RASPI4B_SD_WRITE`下开放并受FAT数据分区边界约束，启动不访问介质 |
| `raspi4b_mmc_irq` | 单核 eMMC2/mmcnr 共用 IRQ158 的注册/分发/解除；一方移除后保留另一方 |
| `raspi4b_sdio` | 校验 mmcnr 资源；诊断 CMD52/CMD53、错误恢复、1/4 位总线及可选 IRQ158/阻塞完成；可选 `--wifi-bus-test` 验证 BCM43455 背板 RAM 写读与核心/卡端状态恢复 |
| `raspi4b_wifi_resources` | 外部固件/NVRAM/CLM 的构建输入接口；`--wifi-firmware-test` 验证下载/启动，`--wifi-control-test` 增加 SDPCM/CDC 身份查询，`--wifi-clm-test` 加载 CLM，`--wifi-caps-test` 验证能力及掩码恢复，`--wifi-scan-test` 执行被动扫描/事件/结果/清理验收；均由 `raspi4b_sdio` 负责 watchdog 和清理 |
| `raspi4b_wifi` | 可选 WLAN 网卡注册入口，显式 SSID/认证/地区核对；常驻 SDIO 资源由 `raspi4b_wifi_transport` 与共享 HAL 独占维护，`--wifi-runtime-test` 执行无关联启停，二次枚举超时的修正待真机重验 |
| `raspi4b_wifi_transport` / `raspi4b_sdio_hal` | 常驻 WLAN host/bus/chip/session 与诊断共享的资源/IRQ HAL；直接故障模型覆盖首次/复用初始化、关闭隔离及看门狗重启；真机复验仍待重新上电 |
| `raspi4b_genet*` | GENET 资源、MDIO/PHY/MAC/RGMII 适配、DMA 与 IRQ 诊断；`bcmgenet_netdev` 接入单核 IPv4/ARP 网络栈 |
| `raspi4b_genet_net_test` | 标准 UDP socket 的 529 次往返、两轮启停及可选 PHY 限速恢复；100 Mbps 已真机通过，千兆 CRC/丢包未解决 |
| `raspi4b_cache_test` | PHY 诊断镜像中检查 CPU 数据缓存维护；不验证设备 DMA |
| `raspi4b_rng200` | 验证 Pi 4B RNG200 资源，按配置注册原始随机字设备、提供显式受控会话，或用 64 字节健康输出播种 ChaCha20 后恢复原控制并显式发布 `/dev/random`、`/dev/urandom`（无熵质量估计/认证） |
| `raspi4b_rng200_shell` | 默认关闭的`rng status\|open\|read\|close`显式命令：只打开已播种`/dev/random`或`/dev/urandom`，读取1..4096字节并只给出CRC32/长度，不打印随机字节、不访问原始RNG200寄存器，启动不采样 |
| raspi4b_pm_power | 只在显式启用时把已初始化的固件 power provider 交给允许域掩码控制的单域会话；快照、漂移检查、写后重查与原状态恢复，不自动切换域 |
| `raspi4b_thermal` | 验证 AVS monitor/thermal zone DTB 资源并按配置注册只读 `/dev/thermal0` |
| `raspi4b_thermal_worker` | 默认关闭的独立 work queue：只使用已注册 AVS 传感器快照，周期节流采样、迟滞动作回调、同步停止、FAULT/显式恢复和队列故障保留；不自动 boot 启动、不接冷却执行器 |
| `raspi4b_thermal_guard` | 在已注册AVS传感器与worker上保存正常/警告/严重/故障转换计数；可选action回调只在级别转换时在临界区外运行，记录action_failures/last_action_error。自身不直接改频或控制冷却器 |
| `raspi4b_thermal_frequency` | 默认关闭的guard动作适配器及组合策略：normal/warning映射同档、critical/sensor fault映射critical，其余不改频；组合start先取得CPU原值再启动guard，stop/recover先停监控再恢复CPU原值，部分失败保留状态。`RASPI4B_THERMAL_FREQUENCY_BOOT`显式late-init启动固定1.5GHz/1GHz/600MHz策略，不含电压/功耗/冷却器控制 |
| `raspi4b_edid` | 默认关闭的只读显示EDID读取：通过当前Pi 4B FDT校验的mailbox映射和256字节持久缓冲调用Raspberry Pi firmware EDID tag，最多读取并保留8块1024字节，失败不发布；不改变HDMI模式、HPD、framebuffer或OS节点 |
| `raspi4b_edid_shell` | 默认关闭的`edid status|read`命令：status仅报告上次成功读取的内存快照，read显式执行一次有界EDID mailbox读取并输出manufacturer/product/serial/version/input/尺寸/块数；失败保留旧快照与last_error，不改HDMI/framebuffer |
| `raspi4b_fb_shell` | 默认关闭的`fb status\|open\|fill\|blank\|close`显式命令：读取已注册`/dev/fb0`的真实几何，按1024字节块沿write路径填充原生RGB32颜色并逐次flush，blank仅调用设备公开ioctl，启动不访问显示 |
| `raspi4b_uart_resources` | 默认关闭的PL011 UART2..5只读DTB校验：精确0x200映射、共享GIC153、CPRMAN clock19/clock20及名字、PrimeCell ID、ALT4 TX/RX或TX/RX/CTS/RTS引脚、pinctrl/GPIO/MMIO冲突；DMA拒绝、禁用节点拒绝，不访问MMIO/console或取得资源。公共`PL011_UART`轮询核心已有主机/ARM64链接证据，但尚未接入本BSP |
| `raspi4b_uart_bus` | 默认关闭的UART2..5生命周期：组合真实资源、共享pinctrl、原pin/ALT4租约、轮询PL011核心和显式时钟平台；每次数据操作前核对pin，故障按核心→pin→平台顺序保留，只允许健康核心故障在线recover，其它状态走recover_close；四针路线提供modem CTS/手动RTS查询与写入，两针ENOTSUP；无全局实例、IRQ/DMA/OS节点或boot调用 |
| `raspi4b_uart_clock` | 默认关闭的共享UART平台时钟适配器：按UART2..5消费者位共享唯一clock19固定振荡器租约，每消费者取得/释放前后只读核对clock20，最后一个释放才恢复CPRMAN；失败保留位/对账状态和FAULT供重试，不提供持续APB证明、GPIO/power所有权或真机验收 |
| `raspi4b_uart_board` | 默认关闭的UART2..5板级provider：绑定当前FDT、全局CPRMAN/受限pinctrl、direct MMIO、ARM timer与clock19/20适配器；可注入共享clock适配器，构造resident对象并提供configure/收发/stop/restore/recover/close/status及modem/manual RTS透传，保留各阶段故障。没有自动boot实例、共享GIC153、OS节点或真实接线验收 |
| `raspi4b_uart_irq` | 默认关闭的UART2..5共享GIC153分发：独占一个level-high handler，以pending/handle/quiesce登记各启用实例；RX/RT与按需TXIM均在静默时摘除，未覆盖UART禁止enable，异常屏蔽并锁存FAULT；不含PL011 MMIO/RX/TX队列编程或真机中断验收 |
| `raspi4b_uart_rx` | 默认关闭的RX/TX/CTS共享GIC153绑定：安装PL011_RX环、核对RX/RT位，FIFO满时临时启用TXIM，四针流控CTS低时清旧状态并临时启用CTSMIM；事件先关闭对应源再唤醒写者；含flush、通知故障保留和owner恢复关闭；不含bootline、termios或真机中断验收 |
| `raspi4b_uart_manager` | 默认关闭的UART2..5全局组合：共享一个clock19适配器和GIC153 owner，每个已启用UART建立独立board/RX/字符设备并核对静默后注册`/dev/ttyS2..5`；RX通知转发`POLLIN/POLLERR`、查询软件环就绪并提交有界read等待唤醒；write桥接逐字节TX/CTS就绪与FIFO入队，上层提供raw termios和有界阻塞/轮询写；支持局部或整组故障恢复、已打开流FAULT隔离、整组预检关闭及失败重试；四针modem状态/手动RTS桥接到字符设备，自动流控拒绝改写；无TX IRQ/DMA或真机验收 |
| `raspi4b_uart_manager_boot` | 默认关闭的late-init注册：固件/CPRMAN就绪后以固定48 MHz上限和250..500 MHz APB范围启动唯一UART2..5管理器，注册原始独占`/dev/ttyS2..5`；拒绝重复启动并自动清理保留失败，不配置流、不发数据、无termios或真机验收 |
| `raspi4b_uart_shell` | 默认关闭的`uart status\|open\|config\|write\|read\|flush\|break\|rts\|modem\|close\|recover`显式命令：只选择已注册的`/dev/ttyS2..5`，通过termios配置5..8位/校验/停止位/流控和超时，每次最多128字节收发，失败不重放，启动不打开或配置端口 |
| `raspi4b_mailbox` | 校验固定 DMA 地址窗口，供独占 mailbox 的固件版本、温度和 UART 时钟诊断使用 |
| `raspi4b_pcie` | 解析 PCIe 资源；独立诊断在看门狗保护下初始化桥、窗口、VL805 BAR 与固件复位 |
| `raspi4b_xhci` | 板载 Hub 已真机枚举；多根端口独立 EP0 与显式 slot 关闭已有模型/构建；新增独立 `--xhci-hub-test` 验证下游上电/复位/混合速度身份及关闭/逻辑电源恢复，23 个 BSP 模型和 ARM64 构建通过，真机待验收；停 DMA 失败保留资源及 watchdog，端口清理错误独立报告 |
| `raspi4b_xhci_owner` | 根/Hub/存储诊断共用的常驻 task mutex；有界等待、拒绝 IRQ/重入，unlock 不确定在唤醒等待者前隔离整个 controller；无软件清零/销毁恢复 API，仅当前单核配置；270 个锁模型及实际 owner/block/SCSI 组合通过，未新增真机验收 |
| `raspi4b_pcie_owner` | 公共PCIe bringup/能力诊断取得同一controller owner并检查运行/retained/输入排空状态；内部prepare在持owner时顺序执行两门禁，不允许PCIe重建破坏常驻会话 |
| `raspi4b_hid_inputdev` | 默认关闭的显式CPU节点/私有worker绑定；selector/路径/容量/间隔无默认，异步打开指定root/Hub child；Halt后保留控制器直到输入/松键/helper/本guard退役，已接显式usbhid命令，未上板 |
| `raspi4b_xhci_dma` | 共用纯 DTB DMA 窗口换算，拒绝零长度、窗口/CPU 溢出、负 offset 和越界；4242 个边界模型通过，不授予映射或 DMA 所有权 |
| `raspi4b_usb_storage` | 默认关闭的显式只读会话 helper：匹配端口/VID/PID/config index/interface/LUN 与供电额度，组合实际配置解析/BOT/MSC/SCSI；首末块各读两次、逐字节比较及可选独立 CRC；现由独立 `--usb-storage-test` 启动入口编排，173 个实际 BSP/wire 场景和 ARM64 专用镜像通过；无块节点，未上板 |
| `raspi4b_watchdog_test` | 通过 `/dev/watchdog0` 验证喂狗/停止/重启，可选故意超时复位 |
| `raspi4b_watchdog_shell` | 默认关闭的`wdt status\|open\|timeout\|start\|feed\|stop\|close`显式命令：只操作`/dev/watchdog0`，timeout为1000..60000ms，feed最多16次，stop/close总是尝试关狗，启动不启动硬件看门狗 |
| `raspi4b_exception_test` | 专用镜像中执行可恢复 BRK，检查异常返回和深度 |

相关诊断、构建选项、许可来源、主机测试和真机验收限制见
[硬件指南](../../../../docs/rpi4b-hardware.md)及
[驱动集成清单](../../../../docs/rpi4b-driver-checklist.md)。

基础 DTB 的 GPIO `reg` 只有 `0xb4` 字节，pull 访问需要 `0xf4`。
只读 pinctrl 先验证完整窗口，再由唯一 GPIO 对象显式发布 access
跨度；原始长度保留，`PINCTRLWINDOW` 诊断报告来源和 gpiomem 别名。
其他短范围、尾部歧义和未知重叠拒绝，不改 DTB、不开放板级写入。
带基础 DTB 的 48 个窗口/准备模型通过，真机快照待验收。
I²C 资源结果仍仅保留原始 GPIO 描述，不执行该策略或取得资源；
真实固件最终 DTB、稳定时钟和后续 pin lease 仍需核对。

`--usb-storage-test --usb-storage-target ROOT,HUB,VID,PID,CONFIG,INTERFACE,LUN,MA`
构建独立 RAM 诊断；八个字段全部显式，支持十进制和 `0x` 十六进制。
HUB=0 是根设备，1..4 是已识别板载 VIA `2109:3431` 的直接子端口。
目前限定 FS/HS 存储及 HS single-TT 板载 Hub 的25字节标准配置；
该配置尚待真实完整描述符核对，其他布局保守拒绝。需要改变下游电源时
只接受独立端口供电；成组供电/无切换能力只有在端口已经供电、无需
电源请求时可测，保留编码拒绝。MA 是调用者已确认
的上游额度，描述符需求不构成供电授权。可选
`--usb-storage-crc32 FIRST,LAST` 必须同时提供独立期望 CRC；
`repeat_equal` 与 `expected_match` 分开报告。

入口先检查 PCIe bring-up 和 VL805 能力检查均成功，跳过原广泛根端口
自测，只操作指定根端口及指定 child。同一 owner 下使用15秒 PM watchdog，
按 child close→选定 Hub 端口 disable/原逻辑电源核对→root slot close→
原 root PP 核对→Halt→helper retire→停 watchdog 清理。关闭失败时不
在活跃 DMA 下关闭端口；清理不确定保留 watchdog 和常驻故障，两个 BSP
诊断均拒绝重入直到外部复位。不恢复先前的端口 enabled 状态，不证明
VBUS 电气隔离，不注册或挂载块设备。

实际 BSP/Hub/helper/SCSI/MSC/BOT/xHCI 的173场景/280条命令、实际
启动入口54场景、单根电源87场景、18份编译成功反向控制均通过。
CRC 与仅重复比较两种 ARM64 专用镜像、原 root/Hub 镜像均链接成功；
存储专用 ELF 已实际提取 helper/SCSI/MSC/BOT。仍有既有 RWX LOAD
告警。以上都是模型或构建证据；真机必须先完成原 SD/CRC、WLAN 两轮
启停及只读 pinctrl/core 恢复验收，再测指定介质。


`RASPI4B_USB_HID_RUNTIME` 在既有HID session之上要求input worker和共享PM
协调器。公开 `raspi4b_hid_inputdev_register/start/stop/statistics/unregister`
供任务调用；注册CPU-only，start异步。内部 `raspi4b_usb_hid_runtime_*` 只供
该单worker配对使用，不应绕过binding并发操纵。每个transport回调返回前释放
owner；binding控制禁止持owner调用，OS输入上层从不在owner内执行。

打开失败也必须close→旧输入排空→release→释放排空→retire。PCIe门禁失败
没有证明硬件可恢复，保留故障并拒绝自动reset重试。guard启动写入失败可能
未成功武装硬件，状态保留不能被描述为保护已生效；清理/guard/owner故障
不再续期或重试，仍须实际恢复。正常停止只释放自己的PM租约。

两种输入ABI的实际板级组合各24会话、4次同板启停、29隔离故障与874次
owner-free检查通过。模型只替换内核、PCIe硬件body和USB/MMIO/DMA设备侧，
实际PCIe owner包装及准入参与组合。当前无CLI/boot注册/启动调用、默认
物理目标或节点，不代表键鼠真机支持完成。配置隔离与ARM64构建证据见
硬件指南；完整20类目标和原SD恢复顺序保持。


后续 `raspi4b_hid_inputdev_shell` 通过可选shell命令表实际调用binding，
`--usb-hid-runtime` 构建可用入口。register需要路径、全部八个选择/供电字段、
队列长度和间隔；start/stop异步，status显示状态/错误/计数和单独transport
快照，watch显式数量/期限，不自动启停。该模式跳过boot PCIe/xHCI硬件自测，
纯DTB资源输出仍保留。与Hub/storage/HID boot诊断的混用由CLI/CMake拒绝。

watch的时间单调/前后deadline、完整事件和有限空读均校验；open为EUCLEAN或
close不确定保留静态文件并隔离binding，不再续期，worker只关闭一次后保留
原guard/输入/DMA。两种ABI各24个命令全链会话、14读取故障、真实关闭失败
保留、5个boot场景和20份反向控制通过。正常ARM64镜像已提取命令、binding、
worker、输入上层和实际驱动；默认配置无此功能，且没有默认目标/供电、boot
自动打开或新增真机。完整20类目标和原SD恢复顺序继续保持。

`RASPI4B_BT_RUNTIME` 把真实 BCM4345 固件 bring-up、板级 UART/HCI、HCI ACL、
RAM Bond Store 与安全扫描/连接/配对/GATT 会话组合成显式运行时。initialize只在
调用者请求时观测稳定VPU父频、上电初始化六脚/UART/HCI、加载外部许可HCD并初始化
完整LE控制器与GATT会话；本端绑定存储由runtime持有，调用者的session.bond_store
必须为空。start只从READY发起扫描；step按有界阶段推进并通过公开secure对象使用
GATT enqueue/通知；numeric_confirm转发配对确认，Passkey display/entry走已实现
20轮流程。

正常close只允许READY/IDLE，顺序为安全会话卸载→HCI/设备正常关闭→清除RAM绑定；
HCI关闭失败进入FAILED并保留资源。恢复只允许FAILED，先由BSP恢复电源/UART/引脚
并丢弃在途ACL（不重放HCI），成功后才擦除安全会话、绑定与runtime内存；恢复失败
继续保留，禁止自动重试。实现不创建OS线程、不注册CLI、不由boot自动调用，当前
只是可组合、可失败恢复的驱动生命周期层。33份反向控制和完整蓝牙回归通过；真实
BSP ARM64库/普通ELF/镜像/强制六API ELF通过，证据和首次配置失败归档见硬件指南。

启用`HCI_LE_BOND_VFS`后，`RASPI4B_BT_RUNTIME`配置还可显式提供已存在的绝对持久
目录、16字节根封装密钥和平台RNG。initialize在观测父频或上电蓝牙之前绑定VFS/
日志并加载持久绑定；空库`-ENOENT`允许首次启动，其余加载/认证错误在触硬件前返回。
step仅在`HCI_LE_SECURE_GATT_PAIRED`后同步提交新绑定，写入未持久成功会返回底层
错误并把runtime置为FAILED，重连`REENCRYPTED`不重复写。正常close在HCI关闭成功后
卸载日志/VFS并清除派生密钥与RAM，持久记录仍留在目录；abort/recover擦除整个
runtime。25份持久化反向控制及启用/不启用两种主机变体通过；使用显式外部许可
BCM4345C0资源构建的真实BSP ARM64库、普通ELF/镜像与强制十五API ELF通过，普通镜像
无runtime或持久化入口。尚无实际挂载目录、根密钥供给托管、平台RNG接线、worker/
CLI字段、boot调用或真机FAT/BCM4345验收，`hardware_verified=false`。

runtime另提供显式`abort`：对READY/ACTIVE会话立即走同一BSP恢复序列，先恢复硬件
并丢弃在途ACL，成功后才擦除会话与密钥；失败进入FAILED并交给recover_close。
它用于停止正在扫描、配对或连接的任务，不把异常中止记作正常close。

`RASPI4B_BT_WORKER`把runtime放入单个16 KiB栈的协作work queue。initialize只创建
队列；start首次调度runtime初始化/启动，每次work至多推进一个step，并在stop时
由当前任务完成收尾。pending work的stop同步取消后关闭/中止，运行回调内stop标记
STOPPING并等当前step返回后收尾；FAILED必须显式recover_close，成功或失败都保留
独立operation/cleanup状态。Numeric决定由worker下一轮在任务上下文应用；公开状态
可读当前phase、方法、display passkey与RAM绑定数。

worker提供8槽GATT命令注入队列。其他任务只在临界区复制MTU、服务/特征/描述符
发现、读/读Blob/写、订阅、长读/长写或disconnect命令；worker按全局order先进先出，
每轮最多向cooperative GATT Worker提交一条，绝不在调用任务中直接操作GATT。
`job`标识命令；底层sequence只在worker上下文绑定，完成回调原子记录完整结果后
再调用配置的观察回调，调用者通过completion领取并释放槽。排队命令可discard；
work stop、断连、协议失败或会话回到IDLE时未完成命令按-ECONNRESET/错误收敛，
不可丢失。32位job回绕跳过0，队列顺序不依赖回绕后的数值。

公开状态只在Passkey display方向返回所生成的配对码；entry方向由调用者提供的
passkey绝不复制到可读统计中，成功、停止、恢复或清理后仍归零。

默认关闭的`RASPI4B_BT_CLI`依赖WORKER，并在既有shell命令表旁注册显式`bt`命令。
`bt open`只解析并校验9个必填字段后创建worker队列，不访问蓝牙硬件；字段依次为
peer MAC、peer type、local MAC、local type、IO、AuthReq、responder distribution、
passkey或`none`、超时。MAC是12位十六进制并按HCI wire字节序直接复制；AuthReq
必须在`open`时满足LE SC、合法bonding、无Keypress/CT2/保留位，并要求MITM时
IO不是NoInputOutput；distribution只允许Identity/Signing，passkey限0..999999，
超时限1..1000000 us。扫描固定0x60/0x30主动扫描，过滤重复；连接固定
interval 0x18..0x28、supervision 0xfa、CE 0x10..0x20、均接受全部报告，本地
ATT MTU为64，worker step timeout为1000 us、延迟1 tick。没有默认peer、身份或
安全策略。

`bt start`才显式上电并调度runtime；`stop`、`recover`、`uninit`、`status`及
`numeric`透传worker控制。MTU、服务/特征/描述符发现、读/Blob/写、订阅、长读/
长写与disconnect只入队并返回job，必须用`bt completion JOB`领取status/result/
error后释放槽；`bt discard JOB`只取消未提交项。CLI不创建额外线程、不由boot调用，
当前没有真机BCM4345固件、配对、GATT或重连验收。Runtime 37份、Worker 74份、
Shell 56份反向控制、完整蓝牙回归和配置隔离通过；真实BSP ARM64库/普通ELF/
镜像/强制二十API ELF通过，普通镜像包含`g_raspi4b_bt_command`和全部worker调用链。

PL011 modem等待与计数桥接（2026-12-22）：`raspi4b_uart_rx`在RX/RT/TX共享
GIC153处理上增加独立modem等待状态，不与TX背压争用单一等待位。
`raspi4b_uart_rx_modem_arm`先经板级modem路径确认四针路线和CTS，再在临界区
清旧pending、读取基线、打开CTSMIM并复读FR；窗口内翻转返回0供上层立即
重读。`raspi4b_uart_rx_modem_disarm`仅在TX未共享CTSMIM时关闭掩码；
`raspi4b_uart_rx_modem_status`在同一临界区采样并累计CTS翻转，
`raspi4b_uart_rx_counters`汇总跨启停的PL011接收/错误/环溢出和CTS计数。
停止、失败quiesce和recover_close先撤销两路等待；TX与modem并发时handler
分别唤醒，modem-only CTS不会清除TXIM，通知失败仍使共享owner进入FAULT。

UART管理器的bridge ops新增`modem_wait`/`modem_cancel`/`modem_counters`，
modem通知直接投递到字符设备独立信号量，正返回的armed状态不按旧健康API
规则误归一为`-EIO`。`test_uart_rx_irq`覆盖四针拒绝、尚未启动/中断上下文、
重复arm、CTS采样/开中断竞态、TX与modem双向共享、分路通知、各自disarm
不破坏另一所有者、停止清理、错误分类、跨启停累计和通知失败恢复；
`test_uart_manager`覆盖三个桥接回调、正返回透传与故障归一。启用管理器boot
的真实BSP ARM64镜像保留完整调用链，强制API ELF无未解析符号。尚无真实
四针接线/GIC153 CTS边沿或控制器侧软件流控验收，`hardware_verified=false`。

固件时钟实测与显式改频（2026-12-22）：`raspi4b_clock_firmware_measured`和
`raspi4b_clock_firmware_set_rate`复用运行时DTB已验证的mailbox对象。未完成
时钟发现返回`-ENODEV`，CPRMAN存在未恢复FAULT时返回`-EUCLEAN`，防止在共享
时钟状态不确定时继续访问固件clock。set入口仍要求调用者独占并串行化目标
clock ID，保存原频率和恢复策略；board init/selftest/observe均不调用这两个
API。`test_board`核对未初始化拒绝、实测查询、SET->GET确认及CPRMAN fault隔离。
普通ARM64 ELF没有从boot/selftest/observe指向改频包装器的调用，强制四新API
ELF保留两处显式调用链；真实固件改频与热保护行为尚未上板验收。

CSI/DSI只读资源阶段（2026-12-23）：`RASPI4B_CSI_DSI_RESOURCES` 编译
`raspi4b_csi_dsi_resources.c`，不接入boot、shell或设备节点。解析器先核对
Pi 4B board compatible、活动 `/soc` simple-bus 和四节点精确路径；CSI0/1
共享 `brcm,bcm2835-unicam` 时允许这两个已登记路径，但任何额外匹配、缺失
compatible或错误路径均拒绝。活动 CSI 校验两条 MMIO 窗口、GIC IRQ134/135、
CPRMAN LP clock46/47、固件 VPU clock4、PM domain12/13、CSI1最多双 lane及
声明 lane 上限；活动 DSI 校验窗口、GIC IRQ132/140、三路 CPRMAN clock及
PM domain17/18。统一图校验只接受本端 `port/endpoint` 或
`ports/port/endpoint`，远端必须反向指向本端、处于活动设备且 lane 为正序
唯一 1..4；桥接设备可有其它端口，但本端多端口、断链、自环、禁用端点和
非零/错型属性均拒绝。CSI 要求本端声明 data-lanes，DSI 允许桥接端省略以
兼容无 lane 属性的 DSI bridge；两端同时声明时必须完全一致。

基础 Pi 4B DTB 的四节点均识别为 present、active=false，不选择性地检查
被禁用的资源；测试夹具中四节点同时激活并验证 DSI bridge 多端口和 CSI
`ports` 远端。`tests/csi/run_tests.sh` 的 50 个 ASan/UBSan 场景覆盖成功变体、
真实基础 DTB、缺失节点、错误 provider/phandle/窗口/IRQ/lane、断链、自环、
反向不匹配、禁用 endpoint 和多余本端端口，失败保持调用者输出不变。专用
ARM64 构建含 835 个编译单元，强制保留解析 API 的 ELF 无未解析符号；普通
默认镜像不含该符号。尚无 MMIO、时钟/电源/IRQ 获取、寄存器、DMA、KMS/
摄像头控制、overlay 真机启动或物理视频流验收，`hardware_verified=false`。

摄像头 overlay资源阶段（2026-12-23）：`RASPI4B_CAMERA_SENSOR_RESOURCES` 只读
解析运行时 FDT。先扫描唯一活动IMX219/OV5647；全部禁用/缺失只报告present/
inactive，不要求有效provider。活动节点必须位于已启用`i2c0mux`的`i2c@0/1`，
固定地址0x10/0x36、24/25MHz唯一fixed-clock、`clock-names`若存在只允许xclk，
三项supply均为活动fixed regulator；主供电源必须引用唯一firmware expgpio并
使用8以内、active-high、enable-active-high的GPIO线。最后复核CSI0/1活动资源，
沿remote endpoint祖先链确认确实连到该传感器（深度有界），CSI1仍限双lane。
多活动传感器、断链、错误时钟/regulator/GPIO/provider、图形篡改均在写输出前
拒绝。`tests/csi/camera_fixture.dts` 和真实解析器经18个ASan/UBSan场景及3份
源码突变验证；专用ARM64配置837对象、强制解析API ELF零未解析，默认库/镜像
无资源符号。尚无GPIO上电、真实I²C绑定、模式表、CSI DMA或真机摄像头验收，
`hardware_verified=false`。



摄像头联合采集阶段（2026-12-23）：`RASPI4B_CAMERA_CAPTURE` 显式绑定一个已识别、
已配置、未stream的camera probe与空闲Unicam controller，不自动初始化任何一方。
start由传感器固定模式生成Unicam窗口/stride/data-lanes/RAW10/unpack-pack及非连续
时钟标志，先启动receiver，再读-写-回读传感器stream；传感器stream失败立即停
receiver并保留FAULT。wait委托有界轮询并传播底层故障，stop严格先sensor standby
再停receiver；recover先等待传感器standby，再recover/close Unicam。主机9个场景
和3份源码反向控制通过；完整ARM64联合配置873对象，强制probe/capture API ELF
带入45个probe/capture/sensor/Unicam符号且零未解析，ELF/raw SHA-256为
`3df8cc3240067e85ad82139c3d411925401f3861c1524b5c3095d20213afa758` /
`7a748cce0896b69bb31a227468b6be3a232b579d8a02fb572b5cfd69c6bc1190`。
随后集成`BCM2835_CAMERA_BUFFER_POOL`：1..8个32字节对齐帧固定分段，单活动
CAPTURE、FIFO READY、显式USER释放及generation跳过0回绕；capture start_pool
预留帧，wait成功转入READY，stop/恢复在硬件关闭后才abort CAPTURE。主机增至
271个CSI/DSI场景、30份反向控制；完整ARM64配置874对象，强制ELF带入53个
probe/capture/缓冲/传感器/Unicam符号且零未解析，ELF/raw SHA-256为
`5466e633bafa8701abd13fb795caa1829b6135cd16dbb317d5d811568157b160` /
`ef9380d052702fad8b90778bcdf26575bfd51131c880fc08322354e39344e179`。尚未连接
字符节点、DMA池/中断或真机stream/像素验收，`hardware_verified=false`。

摄像头真实探测阶段（2026-12-23）：`RASPI4B_CAMERA_PROBE` 将已验证overlay资源接到
真实firmware expgpio与I²C board。initialize只保存解析结果、mailbox/expgpio坐标
和调用者连续VPU范围，不写GPIO或I²C。identify先读原GPIO电平/配置，要求output
且active-high，按需拉高并回读；随后初始化已验收i2c0mux通道与BSC/pin/clock，
建立传感器transport并只读芯片ID；configure在保持上电/I²C会话时配置固定2-lane
RAW10模式，OV5647复位延迟经板级回调注入，传感器回滚失败会传播为probe FAULT。
close严格按传感器关闭→I²C board close→核对
无外部供电漂移并恢复原电平；任何部分/不确定失败保留FAULT与已取得资源，
recover先确保已识别传感器standby，再recover I²C/引脚/时钟，最后写回并验证
原GPIO电平。主机19个ASan/UBSan场景和3份源码反向控制通过；完整ARM64配置
862对象，强制探针ELF实际带入解析器与8传感器API且零未解析，默认库/镜像无
探针符号；ELF/raw SHA-256为
`a16873f27ac00d5aac35cb567faa5f98dd0e3fdc01b1b29457b92a334452cbb3` /
`a55891b7a3e62bf27cab4d330714c97f208e7813985b0d7ab6c580cc1d57469e`。
尚无联合stream/pixel、CSI DMA/节点或真机摄像头ID/模式验收，
`hardware_verified=false`。

摄像头字符设备绑定阶段（2026-12-23）：新增默认关闭的
`RASPI4B_CAMERA_CAPTURE_DEV`，把一个已配置camera、匹配模式的固定帧池和
空闲Unicam控制器适配为公共`BCM2835_CAMERA_CAPTURE_DEV`回调，不注册路径、不
在初始化时访问硬件。每次frame依次执行start_pool、有界wait、take_ready、
stop，只有传感器stream已经关闭且接收器已停止后才发布USER帧；release才归还
固定池。wait/stop或池归属失败锁存绑定FAULT。显式recover先执行
capture_recover_close，使传感器standby并关闭Unicam；确认硬件关闭后才释放
残留USER帧，然后按Unicam initialize、传感器probe configure、capture
initialize重建。若上次恢复已关闭Unicam但在abort阶段失败，重试可从未就绪的
Unicam阶段继续，避免对已清空会话调用recover_close。主机5个场景覆盖正常循环、
start/wait/stop故障、部分恢复重试、Unicam/模式恢复失败和后续重试；5份源码
反向控制均被拒绝。完整ARM64配置876对象，强制5个新增API ELF保留完整绑定与
依赖链且零未解析，默认库/镜像无新增符号。尚未把节点接入boot或shell，没有
真实工作区映射、DMA/中断队列、连续帧或像素/真机验收，`hardware_verified=false`。

摄像头工作区与服务阶段（2026-12-23）：新增默认关闭的
`RASPI4B_CAMERA_CAPTURE_SERVICE`，显式启动时先解析并绑定所选CSI/摄像头，校验
其必须与overlay资源记录的`csi_index`一致，再分配一个32字节对齐、位于32位
DMA范围且CPU/DMA恒等的1..8帧连续工作区。所有解析、范围和对齐检查均先于
probe供电/I²C访问；随后初始化固定池、识别并配置传感器、建立联合capture/
字符绑定并注册`/dev/camera0`，不会在start返回前启动stream或采集帧。正常关闭
按注销节点→关闭capture/binding→关闭池→Unicam→摄像头probe→释放工作区的
顺序执行；任一步失败保留剩余对象。显式恢复可连续重试，打开的描述符会阻止
恢复与释放；公共字符层新增无fd `bcm2835_camera_capture_dev_recover`以在注销
前清除保留设备故障。主机新增5场景/6份源码反向控制，总回归291场景/46份
反向控制；完整ARM64配置877对象，强制服务/设备/绑定ELF零未解析符号，默认
镜像无新增符号。尚无boot自动入口、真实节点运行、实际摄像头DMA/中断队列、
连续帧或真机ID/模式/像素验收，`hardware_verified=false`。

摄像头显式启动镜像阶段（2026-12-23）：新增默认关闭的
`RASPI4B_CAMERA_CAPTURE_BOOT` 与构建入口`--camera-boot`。服务配置支持
`CSI_AUTO`，首次启动后只接受overlay给出的CSI0/1；专用镜像的late init在PM/
固件设备初始化之后调用服务，使用250..500MHz连续VPU契约和2帧工作区，识别/
配置传感器后注册`/dev/camera0`，不启动stream或采集。成功/失败输出明确标记
`visual=unverified`，失败不掩盖可能保留的硬件/工作区。构建脚本补齐PM watchdog、
固件、I²C、pinctrl、Unicam与摄像头全部依赖，并明确拒绝QEMU。主机回归通过，
专用镜像875个编译单元、零未解析符号，默认镜像无摄像头服务符号或CAMERA0
字符串；已验证board late init确实调用服务。尚无真机上电、ID/模式、VFS读帧、
连续帧或像素验收，`hardware_verified=false`。

Unicam中断绑定阶段（2026-12-23）：新增默认关闭的`RASPI4B_UNICAM_IRQ`，将
已初始化Unicam的资源IRQ134/135与原生白名单MMIO回调绑定到公共独占中断层，
不自动attach或启动采集。绑定拒绝错误CSI/IRQ、未就绪native或空事件集合；
start在core已上电并active后接管GIC，保留ICTL行计数配置、清owned陈旧状态、
只启用FS/FE/IBOB/LIP中请求的事件并最后开放GIC；ISR只核销实际观察到的位，
arm可带GIC禁用重装事件，stop恢复core编程值后再让core做漂移检查，恢复路径
只做quiesce/detach而不恢复不确定的mask。主机2个绑定场景、3份源码反向控制
通过；通用层6场景/6反向控制，总计297场景/56份反向控制。完整ARM64配置879
对象，强制14个IRQ API ELF零未解析，默认镜像无IRQ符号。当前仅提供所有权与
事件积累，尚未接入capture轮询替换、DMA帧队列或真实GIC134/135触发，
`hardware_verified=false`。

非轮询帧完成阶段（2026-12-23）：Unicam核心新增`complete_frame`，单次读取
STA/IBWP验证PI0或BUF0_RDY及完整DMA范围，不轮询，未就绪返回EAGAIN，错误保留
活动事务，MMIO/指针歧义保留FAULT。平台封装在发布前执行after-DMA缓存维护，
Pi 4B控制器暴露`raspi4b_unicam_complete`。新增
`bcm2835_unicam_irq_wait_frame`桥：仅FE/IBOB事件触发非轮询完成，EAGAIN消耗
事件继续到调用者期限，故障/超时保留现有安全停用与恢复。核心场景增至100、
设备20、IRQ/桥5；总回归303场景/61份反向控制。完整ARM64配置880对象，强制
新完成/设备/控制器/IRQ桥API ELF零未解析，默认镜像无新符号。生产字符服务仍
使用原轮询事务，尚未组成连续多缓冲帧队列或进行真机中断/像素验收，
`hardware_verified=false`。

持续双缓冲队列阶段（2026-12-23）：新增默认关闭的`BCM2835_UNICAM_STREAM`。
缓冲池增加当前CAPTURE+下一QUEUED角色；核心与设备增加`program_next`在FS时
预装下一IBSA0/IBEA0，FE完成当前帧后`promote_next`切到已排队配置，无空闲帧时
使用调用者dummy工作区。流服务统一处理FE先于FS，完成当前帧→READY、队列
缓冲→CAPTURE和dummy丢弃；重复FS、IBOB、完成/缓存/IRQ故障保留当前与队列
归属，要求先恢复IRQ、停止Unicam后再abort。核心增至102、设备22、缓冲池4、
流队列3场景；总回归311场景/71份反向控制。完整ARM64配置881对象，强制流/
完成/池API ELF零未解析，默认镜像无新增符号。队列尚未接入Pi 4B既有单帧
字符服务，生产路径仍为有限轮询，未真机验收连续帧、GIC或像素，
`hardware_verified=false`。

持续流服务集成阶段（2026-12-23）：联合capture拆分为start_receiver与
start_sensor，使流可在Unicam上电后先建立IRQ/双缓冲再打开sensor stream。Pi 4B
字符绑定新增持续模式：服务工作区分配frame_count+1帧（末帧为dummy），首次
read按acquire→receiver start→IRQ init/start→sensor stream on启动持续采集，
读取循环服务FE/FS事件并从READY FIFO交付USER帧；后续read复用仍在运行的流。
release只归还USER帧，不再要求capture停止；close先停IRQ、再停sensor/Unicam、
abort队列并排空READY；故障恢复恢复IRQ、关闭并重建Unicam/模式/capture，再
释放USER和READY。新增2个持续绑定场景/5份反向控制，总回归313场景/76份
反向控制；完整ARM64配置881对象，强制服务/流/字符节点API ELF零未解析。
`--camera-boot`专用镜像已包含IRQ/stream配置但仍只在显式read后开始采集。
尚无真机持续帧、GIC/DMA时序或像素验收，`hardware_verified=false`。

DSI板级会话阶段（2026-12-23）：新增默认关闭的`raspi4b_dsi`。
`raspi4b_dsi_bind/initialize`只校验活动DSI0/1、格式/lane、电源域及三路时钟
坐标，不访问硬件。显式start先验证范围并快照电源，随后开启域、取得三路
CPRMAN时钟、读ID；视频端口仅在`enable_video`为真时使用刚取得的PHY频率
启动。任何失败保留已取得资源与FAULT；stop按视频→时钟→电源恢复，
`recover_close`只清理已失败层而不重放。模型覆盖两variant、DCS封装、可选
视频、各阶段失败、retained clock lease、停止失败和重启；新增7份反向控制
全部拒绝。完整video回归、`--dsi` 864对象ARM64镜像及强制28 API ELF零未
解析；当前没有面板GPIO/背光/TE/DSI IRQ/HVS/KMS或真机显示验收。

DSI中断绑定阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_IRQ`，校验已就绪
DSI0/1 session、controller窗口与GIC IRQ132/140一致，再绑定公共独占GIC
attach/detach/enable/disable和通用错误owner。初始化无MMIO/GIC；显式start只在
video active后执行，armed期间拒绝DCS、stop、close和核心恢复。ISR核销拥有
的状态、关闭GIC并保留错误，recover_close先解除owner，再由DSI provider继续
停视频和恢复电源。11份源码反向控制、完整video回归、`--dsi` 867对象镜像及
强制49 API ELF通过；尚无真实IRQ132/140、面板响应或像素验收。

DSI面板生命周期组合阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_PANEL`，
把DSI session、已初始化IRQ binding与调用者提供的reset/supply/backlight回调
组成一个显式事务，不解析GPIO或硬编码接线。bind只验证对象与controller相同，
无MMIO/GIC；start按视频→面板序列表/侧带→可选IRQ启动，停止按IRQ→面板off/
侧带→DSI逆序，recover按IRQ→面板无命令侧带清理→DSI前进。任一步失败保留
后续层所有权；即便IRQ对象已成功清空，只要下游恢复仍失败，binding仍可继续
重试而不会丢失阶段状态。新增8份源码反向控制、完整video回归、`--dsi` 868
对象ARM64镜像及强制54 API ELF通过；尚无真实DTB GPIO/regulator绑定、具体
面板命令/响应、TE、HVS/KMS或真机像素验收。

DSI面板资源阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_PANEL_RESOURCES`，
只读解析活动DSI0/1 endpoint直接或经ports容器连接的面板和调用者指定
compatible。可选`reset-gpios`/`enable-gpios`各须为唯一活动BCM2711 header
GPIO控制器上的2..27单引脚、12字节gpio spec及0/1极性，禁止两种功能复用
同一引脚；可选`backlight` phandle只登记活动节点，不选择驱动。匹配但禁用/
未连活动DSI的面板报告present/inactive，多活动匹配或图不一致原子拒绝，
不保留部分结果且不访问硬件。新增7份源码反向控制、完整video回归、`--dsi`
869对象ARM64镜像及强制55 API ELF通过；尚无实际pinctrl/GPIO/PWM操作或真机
面板验收。

DSI面板GPIO阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_PANEL_GPIO`，把
已验证reset/enable引脚绑定成一个pinctrl租约。initialize只保存资源与调用者
明确断言的原始隐藏latch，且每个present引脚都要求known，不根据输入电平猜测。
acquire显式启用板级写、核对当前非ALT mux/pull、取得整组lease，再按DT极性
预装安全输出：reset处于asserted、enable处于off；回调只在该active状态改变
对应引脚。restore/recover先恢复原mux/pull/latch再释放，失败保留lease/FAULT。
sideband回调自动映射reset/supply，backlight仍为NULL以免选错驱动。模型使用
真实BCM2711 pinctrl核心覆盖两极性、单pin、ALT/占用拒绝、输出/恢复/清理失败、
原latch恢复和IRQ拒绝；7份反向控制、完整video回归、`--dsi` 873对象ARM64
镜像及强制63 API ELF通过。尚无PWM/regulator背光或真机引脚验收。

DSI显示组合阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_DISPLAY`，从当前
DTB匹配指定compatible的活动面板，建立DSI session、IRQ binding、GPIO latch/
sideband及面板lifecycle。initialize不触硬件；start先acquire完整pin lease，
再执行视频→面板命令/侧带→可选IRQ；stop先逆序排空这些层，最后restore引脚；
recover先恢复面板/视频链，再恢复pinctrl，并能在任一后续失败后只重试剩余层。
close仅在健康stop后依次关闭panel/GPIO/IRQ/DSI对象。模型覆盖初始化每层失败、
启动/停止顺序、面板/引脚失败与分段恢复；7份反向控制、完整video回归、
`--dsi` 874对象ARM64镜像及强制68 API ELF通过。仍无自动命令表、背光驱动、
TE、显示管线或真机像素，不设boot调用。

DSI面板背光阶段（2026-12-23）：资源解析现将`backlight` phandle限定为活动
`pwm-backlight`及精确PWM0/1节点，解析16字节`pwms`中的通道、纳秒周期与
normal/inverted极性；新增默认关闭的`RASPI4B_DSI_PANEL_BACKLIGHT`，用调用者
显式max-clock契约打开既有独占PWM session，按实测parent_hz将周期换算为有界
cycle range。on只请求满占空、off请求0占空并保持同一极性，不发明亮度百分比；
restore保留session并还原原始PWM快照，close/recover仅使用PWM层既有清理路径。
28个资源场景、7份背光反向控制、完整video回归、`--dsi` 882对象ARM64镜像及
强制75 API ELF通过；背光尚未合成到`RASPI4B_DSI_DISPLAY`，无真机背光验收。

DSI背光组合阶段（2026-12-23）：`RASPI4B_DSI_DISPLAY`现在按当前DTB中的
backlight资源初始化PWM适配器，并用自身context组合reset/enable/backlight
三个回调，不再丢失各自上下文。start在GPIO租约后打开PWM会话，再启动面板；
stop先让面板熄灭背光，再restore/release PWM与GPIO；recover在面板侧带后
恢复背光、再恢复GPIO。PWM适配器新增release保留描述符但关闭会话，使display
stop后可重新start；close才清空对象。完整video回归、11份display反向控制、
882对象ARM64镜像及强制76 API ELF通过；尚无真实PWM/背光或像素验收。

HVS5核心准备阶段（2026-12-23）：公共`BCM2711_HVS`现可从显式MMIO扫描一个
全屏线性XRGB8888/ARGB8888帧缓冲，含三通道空闲准入、HVS5 COB/DList、逐写
回读、enable-last、快照还原与故障清理。该层尚未被Pi 4B板级组合调用，
没有HVS资源/clock/power/IRQ包装，也没有PixelValve时序或DSI像素路由；现有
`RASPI4B_DSI_DISPLAY`仍只管理面板、背光、DSI和中断，不自动改变显示管线。
完整video回归、10份反向控制、Clean ARM64 845步和强制6 API ELF通过，
真机像素仍未验收，`hardware_verified=false`。

HVS资源阶段（2026-12-23）：新增默认关闭的`RASPI4B_HVS_RESOURCES`，只读
校验当前Pi 4B DTB中唯一的`/soc/hvs@7e400000`。基础运行时DTB中该节点为
disabled，解析器报告present/inactive且不验证、启用或修改其余属性；active
节点则要求经`/soc ranges`翻译后的`0xfe400000/0x8000`窗口、GIC SPI 97高电平
（IRQ129）以及唯一firmware clock provider的core clock 4。无`clock-names`，
且出现`power-domains`会被拒绝，因为当前层不拥有电源域。解析不访问MMIO、
clock、IRQ或固件，只在完整通过后原子发布。29个DTB场景（含当前基础DTB）、
9份反向控制、Clean `--hvs` 846步ARM64镜像及强制7 API ELF通过；尚无HVS
直接MMIO、core clock会话、PixelValve、HVS IRQ或真机显示，
`hardware_verified=false`。

HVS显式会话阶段（2026-12-23）：新增默认关闭的`RASPI4B_HVS`，只在已验证
HVS资源active时绑定firmware core clock和HVS5核心，初始化不访问MMIO、时钟
或IRQ。直接MMIO仅放行HVS控制寄存器白名单及`0x4000..0x7fff` DList窗口。
start先在取得时钟前复用核心framebuffer预检，再初始化/取得firmware clock
状态会话、保留原状态并按需开启，最后启动扫描；任何HVS写入都发生在clock
enable之后。stop先禁用和还原HVS，再恢复原clock状态；recover按HVS→clock
正向清理。模型覆盖窗口拒绝、绑定/参数拒绝、clock init/acquire/set故障、
HVS写腐蚀、clock restore故障、分段恢复和中断上下文拒绝；9份反向控制、
完整video回归、Clean `--hvs` 857步ARM64镜像及强制14 API ELF通过。firmware
core clock为独占会话，当前与Unicam共用clock4时不能并发持有；尚无PixelValve、
HVS IRQ、帧缓冲分配或真机像素，`hardware_verified=false`。

PixelValve资源阶段（2026-12-23）：新增默认关闭的`RASPI4B_PIXELVALVE_RESOURCES`，
只读校验Pi 4B的PV0..PV4唯一节点。disabled节点保持present/inactive且不验证
其余字段；active要求精确翻译后窗口、GIC高电平IRQ，并拒绝当前层不拥有的
clock/reset/power属性。固定v6.6表给出PV0输出0/通道1/FIFO64/PPC1，PV1
输出3/通道7/FIFO64/PPC1，PV2输出4/通道7/FIFO256/PPC2，PV3输出1/通道2/
FIFO64/PPC1，PV4输出5/通道7/FIFO64/PPC2。25个DTB场景（含当前基础DTB）、
7份反向控制、完整video回归、Clean `--hvs` 859步及强制22 API ELF通过；尚无
板级PixelValve直接MMIO/通道组合、IRQ或真机像素，`hardware_verified=false`。

HVS输出路由阶段（2026-12-23）：HVS配置新增固定输出类型和DSP3/4/5 mux，
使DSI1/PV1 output3、HDMI0/PV2 output4、HDMI1/PV4 output5能选择真实0..2
FIFO，并保留output0/1固定通道约束、启动写回和停止快照恢复。14份HVS反向
控制被拒绝，Clean ARM64构建通过；仍无真机输出。

PixelValve直接MMIO阶段（2026-12-23）：新增默认关闭的`RASPI4B_PIXELVALVE`，
仅接受活动PV0/DSI0或PV1/DSI1及对应固定HVS profile，直接MMIO只允许九个已用
寄存器，延迟使用ARM64 `up_udelay`，start/stop/recover/close拒绝中断上下文。
7份会话反向控制、完整video回归及Clean ARM64构建通过；尚无IRQ或真机像素。

HVS/PV/DSI管线阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_PIPELINE`，
初始化组合HVS会话、DSI PixelValve会话和既有DSI/面板/GPIO/背光生命周期。
start按HVS→DSI/面板→关闭刚开启的背光→PixelValve→背光开启执行，确保PV
最后产生时序；framebuffer尺寸必须等于活动时序且调用者须提供一致的DSI clock
limits。stop按背光灭→PV含20ms停止→HVS→DSI/面板清理，recover只续未完成
阶段，且背光直控要求已经取得所有权并健康。组合的8份反向控制、完整video
回归和`--dsi-pipeline` Clean ARM64 889步镜像通过。端到端证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dsi-pipeline-20261223-arm64`，
强制33 API ELF零未解析，默认/普通镜像无管线自动入口。仍无帧缓冲分配/CPU
映射、自动像素时钟推导、HVS/PV IRQ、vsync/page flip、TE、KMS、HDMI/VEC或
真机像素；firmware core clock为独占租约，`hardware_verified=false`。

DMA表面接入阶段（2026-12-23）：`RASPI4B_DSI_PIPELINE`新增`start_surface`，
直接消费已映射framebuffer表面的bus_address、宽高、pitch、pixel order和alpha
模式，不取得或释放分配所有权。当前HVS核心只接纳BGR字节序：ignored alpha
映射XRGB8888，enabled alpha映射ARGB8888；RGB顺序和reversed alpha明确返回
ENOTSUP。管线在HVS启动前调用整表面flush_all，flush失败不触碰硬件。构建入口
显式编入`BCM2835_FRAMEBUFFER`和`BCM2835_FRAMEBUFFER_SURFACE`，修复普通镜像
因无调用者而掩盖的强制链接依赖。管线反向控制增至12份并全部被拒绝；完整
video回归、Clean `--dsi-pipeline` 891步及强制34 API ELF零未解析通过。尚无
RGB顺序、自动DSI时钟推导、IRQ/vsync/TE或真机像素，`hardware_verified=false`。

PixelValve事件/中断阶段（2026-12-23）：新增`BCM2711_PIXELVALVE_EVENTS`保存/
核对INTEN、精确保留自有VFPSTART等事件、W1C service以及故障隔离；通用
`BCM2711_PIXELVALVE_IRQ`将PV0/2/3映射141/133/138，将PV1/PV4共享142并
要求完整端口集合active或显式quiet后才能enable。`RASPI4B_PIXELVALVE_IRQ`
提供真实独占GIC attach/detach/enable/disable，并验证事件与板级PV会话属于
同一控制器。`RASPI4B_DSI_PIPELINE`现可显式arm VSync：DSI0直接使用IRQ141；
DSI1必须由调用者确认PV4 companion静默后才使用共享142。停止先关GIC、恢复
INTEN并解绑，再关闭PV/背光；未取事件返回EBUSY，中断故障可分段恢复。
完整video回归、7+6+6+4份相关反向控制、Clean `--dsi-pipeline` 894步及强制
65 API ELF通过；尚无真实GIC/时序波形、page flip/KMS或真机像素，
`hardware_verified=false`。

PixelValve全端口阶段（2026-12-23）：`RASPI4B_PIXELVALVE`不再只接纳PV0/PV1，
现按固定五组profile绑定PV0/DSI0、PV1/DSI1、PV2/HDMI0、PV3/VEC、PV4/HDMI1；
验证地址、IRQ、HVS输出/通道、FIFO和PPC，并映射到对应核心variant。直接
MMIO白名单补入隔行`VERTA_EVEN/VERTB_EVEN`及事件所需`INTEN/INTSTAT`。原生
IRQ绑定也允许PV0..PV4会话。核心精确覆盖HDMI 2ppc/FIFO阈值238/32、VEC
clock2/双时钟、隔行延迟和NTSC htotal858 odd-field-first。完整video回归、
12份PixelValve反向控制、Clean `--dsi-pipeline` 894步及强制65 API ELF通过；
尚无HDMI/VEC encoder、HPD/EDID模式选择、音频或真机像素，
`hardware_verified=false`。

VEC运行时阶段（2026-12-23）：新增默认关闭的`RASPI4B_VEC_RESOURCES`和
`RASPI4B_VEC`。资源层只读校验唯一`/soc/vec@7ec13000`：活动节点必须是
`0xfec13000/0x1000`、GIC SPI123高电平IRQ155、firmware clock 15和
`/soc/power`的power domain 7；原厂disabled节点只报告present/inactive且
不验证资源。34个libfdt场景含真实基础DTB，9份资源源码反向控制全部拒绝。

板级会话先无硬件访问完成绑定，只允许16个VEC寄存器偏移并拒绝`DAC_TEST`。
start先验证TV时序，再快照power domain 7；只读取得clock 15 advertised
limits后，以“当前configured rate与108MHz目标”为两端建立显式范围并取得
独占rate session，快照clock启停状态。随后按power on→设置并核对108MHz→
开启clock→program VEC的顺序执行，使最后硬件写入仍是VEC enable。stop按
VEC下电还原→clock安全禁用并恢复原频率/启停状态→恢复power顺序完成。
start/stop任一阶段失败保留FAULT和已取得所有权；recover_close只向前清理，
并可在clock或power恢复自身失败后重试。12份会话源码反向控制全部拒绝。

完整video回归、Clean `--vec` ARM64 863步、强制14 API ELF零未解析、普通
显式镜像无自动入口和默认镜像隔离均通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bcm2711-vec-session-20261223-arm64`。
当前仍无VEC IRQ155、PV3/HVS组合、模式策略、复合电气/时序波形或真机验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

VEC组合管线阶段（2026-12-23）：`RASPI4B_VEC`进一步拆出prepare/enable、
disable/release和output-only recovery，使复合输出可以先上电并准备108MHz，
但保持VEC encoder/DAC关闭。新增默认关闭的`RASPI4B_VEC_PIPELINE`，固定使用
HVS output1/channel1、PV3/VEC、VEC clock15/power7；start按HVS扫描→VEC
power/clock准备→PV3时序→最后开启VEC/DAC执行。stop按VEC、PV3、HVS逆序
关闭，再恢复VEC时钟/电源；故障恢复在释放时钟前先关闭可能已开启的VEC，
随后清理PV3、HVS和VEC资源，并支持恢复失败重试。

组合管线可将已映射framebuffer surface转成HVS输入并在任何显示写入前flush
整个DMA范围，当前只接受BGR、ignored/enabled alpha分别映射XRGB/ARGB；RGB、
reversed alpha及尺寸不符均拒绝。完整video回归、11份组合源码反向控制、Clean
`--vec-pipeline` ARM64 872步、强制25 API ELF零未解析及默认/普通镜像隔离
通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-20261223-arm64`。
仍无PV3 IRQ138/VSync、HPD/模式策略、复合波形或真机验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

VEC管线VSync阶段（2026-12-23）：`RASPI4B_VEC_PIPELINE`现可显式arm PV3
`VFP_START`事件与独占GIC IRQ138。arm要求整条HVS/PV3/VEC链路活动，先保存
INTEN并启用精确事件，再独占attach和开放GIC；存在未取事件时拒绝disarm。
健康停止先关GIC、恢复INTEN并detach，再关闭VEC/PV3/HVS，避免ISR访问正在
还原的PixelValve。故障恢复先屏蔽并解除VSync所有权，再按VEC输出→PV3→HVS→
VEC时钟/电源顺序清理。18份组合源码反向控制全部拒绝；完整video回归、Clean
`--vec-pipeline` ARM64 875步及强制28 API ELF零未解析通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-irq-20261223-arm64`。
尚未在真机验证GIC138、事件时序或page flip，`hardware_verified=false`，
全部20类硬件目标仍未完成。

HDMI资源阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_RESOURCES`，只读
验证HDMI0/HDMI1十组窗口、L2中断父链、DVP reset/时钟、firmware clocks13/14、
27MHz固定时钟、DDC窗口和音频DMA描述符；24场景含原厂disabled DTB，6份
反向控制、完整video回归与Clean ARM64 845步通过。尚无HDMI控制器或真机输出，
`hardware_verified=false`。

HDMI观察核心阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI`，绑定HDMI0/1
十组窗口并只读HDMI_CORE_REV、HDMI_HOTPLUG；正错误码、全1读或任一读失败均不
发布状态，connected仅取上游bit0。4份反向控制、完整video回归、Clean ARM64
845步、强制3 API ELF和默认镜像隔离通过。尚无DVP reset/时钟所有权、PHY、
L2 IRQ、HPD/DDC或真机读取，`hardware_verified=false`。

HDMI显式观察阶段（2026-12-23）：新增`RASPI4B_HDMI_OBSERVE`，只允许HDMI
窗口0x000/0x1a8两个读偏移。observe持有clock13状态会话，先开启并确认频率非零
再读修订/HPD，随后恢复原状态；失败不会留下静默栈会话，恢复失败可显式重试。
6份反向控制、完整video回归、Clean ARM64 857步及强制9 API ELF通过。尚无
DVP reset/PHY/L2 IRQ/DDC或真机读取，`hardware_verified=false`。

HDMI安全停流阶段（2026-12-23）：`RASPI4B_HDMI_OBSERVE`新增reset，只允许HD
窗口0x000和DVP窗口0x0bc读写。核心依次清HDMI_DVP_CTL、读并置位
HDMI_CLOCK_STOP.PIXEL，逐写回读；失败保留clock13并锁存FAULT，recover先完成
安全停流再归还时钟。7+7份反向控制、完整video回归、Clean ARM64 857步及
强制12 API ELF通过；尚无PHY/clock14/L2 IRQ/DDC或真机验收，`hardware_verified=false`。

HDMI HSM/BVB时钟阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_CLOCKS`及
`BCM2711_HDMI`时钟规划。规划按HDMI0/1最大像素时钟、120MHz HSM下限和
148.5/297MHz BVB阈值生成目标；双时钟会话先校验firmware clock 13/14上限，
以原配置频率和精确目标建立范围、取得并设置两个session，再开启时钟。stop与
recover_close按BVB、HSM逆序校验或忽略外部漂移、停止、恢复原频率和原启停状态
并release；任一失败保留所有权供恢复重试。6份源码反向控制、完整video回归、
Clean `--hdmi-clocks` ARM64 856步、强制11 API ELF零未解析和默认镜像隔离通过；
证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-clocks-20261223-arm64`。
尚无DVP shared clock gate/reset所有权、clock27、PHY、L2 IRQ、HPD/DDC/EDID、
音频、PixelValve/HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部
20类硬件目标仍未完成。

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

HDMI调度器阶段（2026-12-23）：板级HDMI会话新增`BCM2711_HDMI_TIMING`调度器
状态机与`raspi4b_hdmi_start_scheduler`/`stop_scheduler`，VID_CTL和调度器寄存器
纳入clock13独占白名单。启动要求timing与PHY均已应用，失败保留FAULT；
stop撤模式、等待HDMI_ACTIVE清零并恢复快照，recover按下游到时钟的顺序收尾。
活动状态下的timing/PHY恢复和close返回忙，不丢弃所有权状态。5份调度器反向
控制、11份板级反向控制、完整video回归、Clean `--hdmi-observe` ARM64 859步、
强制2 API ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-scheduler-20261223-arm64`。
尚无PixelValve/HVS像素通路、DDC/EDID、音频、KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI输出组合阶段（2026-12-23）：`RASPI4B_HDMI_PIPELINE`以HDMI0绑定HVS
output4/PV2，以HDMI1绑定HVS output5/PV4，并在同一session中协调HVS、
clock13/14、timing、PHY、PixelValve和scheduler。start要求framebuffer与timing
尺寸一致并按依赖顺序启动；stop/recover_close逆序清理由每个组件自己的故障
状态控制。完整video回归、11份pipeline反向控制、Clean `--hdmi-pipeline`
ARM64 869步、强制6 API ELF零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-pipeline-20261223-arm64`。
尚无DDC/EDID、音频、KMS或真机显示验收，`hardware_verified=false`，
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


## `--bt-cli` 专用构建（2026-12-24）

`scripts/build_rpi4b_cli.sh --bt-cli --bt-hcd FILE --bt-license FILE` 生成默认关闭的独立运行镜像，组合真实 AUX UART、GPIO/pinctrl、电源、BCM4345 HCD 资源、HCI ACL、LE secure GATT、SMP、RAM bond store、reconnect、cooperative worker 与 `bt` shell。启动路径不调用 runtime、worker 或蓝牙硬件；只有显式 `bt open` 后才创建 worker，`bt start` 才上电并下载 HCD。构建要求现有 HCD 与许可证文件，拒绝 QEMU、SMP 和缺失资源；PL011 控制台占用 GPIO32/33 时由蓝牙资源校验返回 `EBUSY`，不会静默移动控制台引脚。

测试 HCD 只用于 ARM64 编译链接验证，不能把测试 HCD 镜像作为可上板生产固件或真机验收证据。真实 BCM4345 HCD/许可证、控制台引脚迁移、上电时序、固件下载、HCI/配对/GATT/重连和失败恢复仍待真机验收。

SD只读块设备CLI（2026-12-24）：`--sd-cli`真机通过`sd open ro→status→read
0/1/2048→close`；`read`报告的CRC改为标准CRC32（初值0xffffffff、末尾取反），
使扇区0输出`crc=2d26bb8d`与U-Boot独立计算一致。原SD/CRC恢复；写模式、介质
错误、热插拔和长期恢复仍未验收。
