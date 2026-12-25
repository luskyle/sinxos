# 树莓派 4B 驱动集成清单

以本项目使用的 Pi 4B 为目标，优先移植许可证兼容的现有驱动，公共部分
放在顶层 `drivers/`。状态区分“未开始”“进行中”“真机部分验证”和
“完成”；资源发现、构建通过或 QEMU 通过均不等于真机完成。详细依据、
固件依赖及实测记录见[硬件指南](rpi4b-hardware.md)；按当前 DTB 活动
节点拆分的阶段计划和验收顺序见[DTB 驱动接入计划](rpi4b-driver-integration-plan.md)。

按顺序推进；遇到不可安全操作的硬件或缺少外设时，保留明确的阻碍和
证据，转向不依赖该条件的后续项目。每项完成须经过对应真机验收，
更新本清单；不得仅为进度启用禁用节点、改变未知接线或覆盖启动卡。
每个驱动所在目录都须维护 README，记录来源、配置、接口、测试和限制。
上板执行顺序、命令、外部测量、证据和失败恢复要求见
[真机验收矩阵](rpi4b-hardware-acceptance-matrix.md)。

| 顺序 | 驱动 / 支持项 | 状态与验收范围 | 前置依赖 |
| --- | --- | --- | --- |
| 1 | GENET MDIO、PHY 和 MAC | 真机部分验证：MDIO、PHY/MAC/RGMII 配置恢复、内部环回、物理 ARP、513 次 IRQ 收发及 IPv4/ARP/UDP 网卡适配已通过。100 Mbps 下 529 次 UDP 往返、两轮启停和恢复原千兆广告通过；千兆持续测试仍有丢包及对端 CRC 错误未定位。仍需千兆修复、持续压力/背压、在途停机、独立冷启动和链路变化监测。 | DTB、中断、DMA 地址与缓存、网络栈 |
| 2 | DMA 缓冲区与同步 | 真机部分验证：BCM2835/BCM2711 通道空闲/复位与轮询内存拷贝通过 `--dma-test`；eMMC2 ADMA2+IRQ 扇区读取通过 `--sd-dma-test` 并与 PIO 一致。`--dma-irq-test` 已在真机通过：独占 GIC IRQ112、1024 字节完成传输、IRQ 计数/等待、`DMA_ENABLE=0x7fff` 保存恢复、控制器中断状态清零、IRQ 解绑和 15 秒 PM 看门狗保护，原 SD 启动和 CRC 恢复。`--dma-shared-irq-test` 已在真机通过：双通道共享 GIC IRQ119、两通道各一次完成中断（`irq_count=2`）、`DMA_ENABLE=0x7fff` 保存恢复、IRQ 解绑和原 SD/CRC 恢复。新增`bcm2835_dma_memcpy_sg()`连续控制块链表及`--dma-test`三段诊断，主机回归和9份反向控制通过；真机多段、持续压力、外设请求 IRQ 和在途停机恢复仍待验收。新增板级PCIe MSI适配器和`--pcie-msi-test`仅构造/关闭MSI capability诊断，主机与配置回归通过，真机中断投递仍待验收。 | 内存布局、MMU、设备树 |
| 3 | PCIe 主控制器 | 真机部分验证：在 15 秒 PM 看门狗保护下初始化桥/窗口/链路，通过配置空间发现 VL805，设置 BAR 并读取 xHCI 能力。早期 SError 阻塞已由当前初始化路径通过；MSI端点/向量/GIC会话及板级适配器已实现并通过主机、配置和ARM64构建验证，但尚无VL805真机MSI请求、GIC投递或运行中恢复。 | 时钟、复位、DMA、异常恢复 |
| 4 | USB 主机和设备类 | 真机部分验证：板载 VIA Hub 枚举、128 次状态读取/命令及 DMA 停机已有证据。多根 EP0、Hub route/TT、FS/HS bulk、显式恢复、BOT/MSC/SCSI、只读 block/VFS、共享 owner 与指定存储 RAM 入口已有模型和 ARM64 链接。USB2 interrupt submit/poll、健康取消及匹配 STALL 恢复已实现。boot HID 键盘/鼠标公共类与32项原子输入队列已有222组合会话/1579报告及49份反向控制。新增默认关闭的 BSP 常驻 HID 会话，显式目标/供电、私有DMA、共享owner及排空/松键/退役：132组合会话、71故障、25预检、18份反向控制及ARM64链接通过。新增默认关闭的显式HID启动/指定端口/watchdog验收入口，202个BSP/wire场景、54个实际启动场景和五种ARM64镜像通过；独立事件数量/CRC/绝对期限与关闭后松键分别核对。OS输入上层和HID→X11/相对鼠标适配已补齐默认关闭的两种ABI模型/链接，256键码、100轮阻塞竞态及17份反向控制通过；默认关闭的私有输入worker已实现，两种ABI各200轮启停、42个隔离故障和实际helper/owner/class/xHCI组合通过；USB/WLAN共享PM watchdog协调已通过模型与ARM64链接。默认关闭的实际BSP输入绑定现已连接指定端口/电源/guard和真实worker/input节点API，两种ABI各24组合会话、4次同板启停及29个隔离故障通过；PCIe公共诊断也受共享owner及控制器保留准入保护。显式usbhid注册/启停/状态/有界读取/注销已接入实际shell，runtime模式不在启动时操作USB；仍无键鼠真机验收。仍需物理恢复、指定介质 bulk/CRC、块节点绑定、HID输入/布局集成、非boot解析、isochronous、IRQ/热插拔、USB-C和完整USB3。阶段证据见表后。 | PCIe、DMA、中断、USB 栈 |
| 5 | GPIO 和引脚控制 | 真机部分验证：BCM GPIO 只读及 firmware expgpio 8 线状态/配置读取已通过 `--firmware-test`；LED 与固定/GPIO 稳压器只读描述通过真机检查。公共 pinctrl 引脚组占用、mux/pull 与恢复的 383 个 MMIO 故障模型、只读 BSP/DTB 模型、配置隔离与 ARM64 编译通过。已实现保留原始 `0xb4` 长度、完整范围/冲突校验后显式允许 BCM2711 pull 跨度至 `0xf4` 的 BSP 策略；带基础 DTB 的 48 个窗口/准备用例及三种反向控制通过，`--pinctrl-test` 已重建但快照尚待真机验收。新增公共pinctrl租约内 `bcm2711_pinctrl_output`，通过原子SET/CLR单bit写及写前后完整状态核对修改已申请OUTPUT引脚，失败/静默丢写保留FAULT并可显式restore；28个输出操作故障、12种编译成功反向控制、完整GPIO回归和ARM64实际库/强制独立API ELF通过。新增默认只读的板级pinctrl显式写升级：仅完整`0xb4→0xf4`映射、无租约/占用且唯一控制器匹配时安装受限FSEL/SET/CLR/PUP_PDN回调，调用者仍须lease；6份反向控制、GPIO全套回归和ARM64真实库/普通镜像/强制三API ELF通过。新增默认关闭 BCM2711_GPIO_IRQ 边沿中断核心及未挂接状态只读查询；21个运行时DTB资源用例将精确SPI 113/114规范化到GIC IRQ145/146，显式板级生命周期以独占接口安装bank处理器、启用前拒绝未处理GPEDS/触发位、dispatch故障自动屏蔽、close按屏蔽→卸载→恢复原触发顺序并保留失败供recover_close；12份反向控制、完整GPIO/IRQ回归及ARM64强制板级六API ELF通过，普通镜像无板级入口。实际I²S平台尚未调用，仍需客户端级中断消费、水平触发、peripheral归属/接线、输出/复用电气验证和真机GPIO IRQ；租约输出尚未接入外设。 新增默认关闭RASPI4B_GPIO_EVENT，在板级路由上提供32项有界事件队列、watch/unwatch/drain/status/close、满队列丢弃计数与逐pin撤销；完整GPIO/配置隔离及ARM64强制六API ELF通过，普通镜像无入口。新增默认关闭DEV_GPIO字符上层，支持/dev/gpioN或by-name的输入输出读取、写入和pin type转换，拒绝输入写/中断pin类型/缺回调，保留打开引用、mutex隔离、忙注销与VFS quarantine；17份反向控制、完整GPIO回归、配置隔离及ARM64普通ELF/强制四API ELF通过，普通镜像无入口且nm -u为空。新增默认关闭RASPI4B_GPIO_NODE，仅接纳GPIO2..27的输入浮空/上下拉或推挽输出并强制原输出latch断言；通过pinctrl lease保存原状态，每访问check、输出原子写、先注销后restore/release，拒绝ALT/开漏/中断类型和范围外pin，18份反向控制被拒绝，完整GPIO回归、配置隔离及ARM64库/普通ELF/强制四API ELF通过，普通镜像不导出pin且nm -u为空。新增DEV_GPIO_NSIGNALS（默认4槽、0..8）及GPIOC_REGISTER/UNREGISTER信号投递，按PID登记1..63信号、SI_QUEUE携带pin值、首槽attach/enable、末槽disable/detach、末句柄关闭清槽，清理故障保留FAULT；新增RASPI4B_GPIO_NODE_IRQ绑定同控制器健康IRQ owner，仅接纳上升/下降/双边沿，lease复核后attach并在restore前detach。39份反向控制、完整GPIO回归、配置隔离及ARM64库/强制23符号API ELF通过，普通镜像无入口且两ELF nm -u为空。新增raspi4b_gpio_irq_initialize_board从当前FDT/唯一BSP GPIO provider按需建立映射与有界MMIO并交给IRQ owner，复用既有provider不重建、不选择/claim pin；13份反向控制、完整GPIO回归/配置隔离及ARM64普通ELF/强制16符号API ELF通过，普通镜像无新增入口且两ELF nm -u为空。新增默认关闭RASPI4B_GPIO_CLI，注册gpio status|open|close|recover，显式选择GPIO2..27、模式与latch断言；边沿先建IRQ路由再建节点，close/recover按节点→路由顺序，失败保留可重试状态；23份反向控制、完整GPIO回归、配置隔离及ARM64普通ELF真实命令注册/强制19符号API ELF通过，两ELF nm -u为空。新增`--gpio-cli`真机flat镜像，组合DEV_GPIO、4槽信号、BCM2711 GPIO/pinctrl/IRQ及RASPI4B GPIO node/node-IRQ，启动仅注册显式`gpio status|open|close|recover`而不占用引脚；完整GPIO回归通过，ARM64镜像844编译单元且零未解析符号，QEMU/SMP/GPIO诊断组合拒绝。尚无真实排针接线/电平、GIC145/146边沿、任务信号实机投递或长期并发验收，hardware_verified=false。 | 明确接线及电气条件 |
| 6 | I²C | 进行中：BSC 轮询/重复起始核心及 OS master 已实现；691 个单消息、1556 个 Sr MMIO 故障模型及 OS 适配测试通过。直接 BSC0/1/3/4/5/6 的纯 DTB 资源/clock/pin/GPIO/hog 冲突校验，57 个独立用例、含基准基础 DTB 的 75 个用例及完整 ARM64 链接通过。只读 pinctrl 的 GPIO pull 窗口策略已实现，I²C 结果仍保留原始描述。条件性父频率上界 API 的 30 组模型、两种 ABI 的 Sr 及三种反向控制通过，actual=0；持续上界保证仍未取得。新增默认关闭的 resources/master/pinctrl 生命周期组合，两种 ABI 各 676 个跨资源故障用例、五种反向控制及 ARM64 链接通过，按 BSC→pin→platform 关闭并保留未恢复故障。新增默认关闭的 I2C_DRIVER 通用字符上层，支持 `/dev/i2c0..99`、1..16 消息 transfer、reset 开关、打开引用/忙注销、并发串行化、mutex 故障隔离与 VFS 失败 quarantine；两种 ABI、8 份反向控制及两套 ARM64 库/普通镜像/强制四 API ELF 通过，普通镜像无上层入口。新增默认关闭的 RASPI4B_I2C_DEVICE 组合层，先完成总线生命周期再发布字符节点，关闭先注销并保留忙打开/关闭失败供显式恢复；5 份反向控制、完整 I²C 回归及真实 BSP ARM64 库/普通镜像/强制三 API ELF 通过，普通镜像无组合入口。新增默认关闭RASPI4B_I2C_BOARD与只读VPU范围适配器：调用者显式给出连续min..max，acquire/release只读CPRMAN clock20核对源/父频/观测范围/漂移，不写VPU/PLL；board组合实际BSC资源、可写受限板级pinctrl、两脚原状态、direct MMIO/ARM timer/IRQ transition并保留清理失败。4份适配器+7份board反向控制被拒绝，完整I²C回归、配置隔离及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，普通镜像无board入口。新增默认关闭的 RASPI4B_I2C_NODE 与 RASPI4B_I2C_BOOT，在显式250..500MHz父源契约下把FDT启用BSC0..6在late-init发布为字符节点；注册失败回滚，二次清理失败保留供恢复，close及recover_close均先注销再关闭board，混合健康/故障节点按真实fault分别清理。7份node与12份boot反向控制被拒绝；完整I²C回归、配置隔离及启用组合ARM64普通ELF/raw镜像/强制十API ELF通过，普通镜像实际含boot_start→node→board链路且nm -u为空，关闭组合基线无入口。参考SD-root DTB中全部I²C节点仍disabled，故尚无真实节点、持续时钟、受控DTB接线或收发。新增显式i2c0mux通道0/1资源、board与node入口，校验精确两状态、唯一子通道、启用父BSC0及所选路冲突，物理bus仍为/dev/i2c0且不猜选路；79个DTB资源用例及18份反向控制通过，完整I²C回归、配置隔离和ARM64库/普通ELF/强制三mux API ELF通过，nm -u为空。IRQ/DMA、指定外设Sr波形/恢复与真机验收仍待完成。 | 时钟、引脚控制、外设 |
| 7 | SPI | 进行中：默认关闭的 normal SPI0/3/4/5/6 公共轮询核心已实现，支持8位mode0..3、active-low CS0/1、连续片选、dummy/discard/原地收发、有界期限及停机/配置恢复。494个独立FIFO/移位模型场景、37处MMIO两种写入故障、16份编译成功反向控制、配置拒绝和ARM64库/独立四API ELF链接通过；正常ELF没有SPI调用。新增默认关闭的BSP纯DTB资源校验：五normal控制器、35路由、显式外设、native CS及共享pin/GPIO/MMIO冲突；105独立/含基础DTB共130用例、17份编译成功反向控制和三种ARM64资源/生命周期ELF通过，I²C共享提取回归通过。新增默认关闭的任务序列接口，使用OS描述并返回errno，连续CS组/全TX快照/部分RX与故障保留已实现；两ABI各485/489用例、20种双ABI反向控制和三种ARM64五API ELF通过。新增默认关闭的BSP资源/master/pinctrl生命周期，严格按master解绑→pin核对/恢复/释放→platform关闭，保留失败供owner显式恢复；两ABI各976次跨资源故障、17种双ABI反向控制、七种非法配置拒绝和两种ARM64四API ELF通过。新增三层显式父频率上界API，保留固定路径并在上界模式报告actual=0/ceiling标记；1032 core、972/980 master、两ABI各1952次生命周期故障、11种双ABI反向控制和两种ARM64七API ELF通过。另新增默认关闭的AUX SPI1/2公共核心，支持mode0/2、MSB-first、1..65535字节、四包有界FIFO、GPIO CS、固定/显式上界父频率、绝对期限及先停机后撤销/恢复/保留故障；1047个独立FIFO/移位/CS尾部场景、22种编译成功反向控制、配置拒绝和三个ARM64配置的库/正常镜像/独立四API ELF通过，普通镜像无AUX调用。新增默认关闭的AUX SPI板级DTB只读资源校验：Pi 4B SPI1精确MMIO/共享IRQ、CPRMAN→AUX clock1、GPIO provider、显式active-low CS、mode0/2单lane外设、GPIO19..21 ALT4及pin/GPIO/MMIO冲突；86场景、20种编译成功反向控制、缺依赖拒绝和两个ARM64实际库/普通镜像/独立五API ELF通过。新增默认关闭的AUX SPI1板级生命周期，组合实际resources/core/共享pinctrl/GPIO，平台取得共享门控掩码和固定/上界时钟，租约pinctrl驱动active-low CS并由平台时序确认；先停机解绑再恢复pin并最后释放平台，故障保留供显式恢复关闭；15种编译成功反向控制、完整SPI/配置拒绝和ARM64实际库/普通镜像/独立五API ELF通过。新增默认关闭RASPI4B_SPI_BOARD与只读VPU范围适配器：调用者显式给连续min..max及两个native-CS设备ID，acquire/release只读CPRMAN clock20核对源/父频/观测范围/漂移，不写VPU/PLL；board读取资源signal_mask对应五路原pin、绑定direct MMIO/ARM timer，等范围走fixed、宽范围走ceiling进入真实SPI bus并保留清理失败。4份适配器+8份board反向控制被拒绝，完整SPI回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，普通镜像无board入口。持续VPU范围仍为调用者契约；新增共享只读raspi4b_vpu_range_observe与默认关闭RASPI4B_AUX_SPI_BOARD：I²C/normal/AUX共用CPRMAN clock20只读范围校验，不写寄存器；AUX board组合真实bcm2835_aux_gate控制器、bit1保留其它AUX位、direct AUX/SPI MMIO/ARM timer、三信号/CS原状态，并要求调用者显式提供连续VPU范围、select_timing及隐藏CS latch断言。等范围fixed/宽范围ceiling，release先恢复gate再复核VPU，清理/漂移保留供recover_close。2份共享观测+10份board反向控制被拒绝，完整I²C/SPI回归、配置隔离及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，普通镜像无board入口。连续VPU范围、外设timing/隐藏latch仍为调用者契约；尚无实际持续clock/controller/pin provider、旧void spi_dev_s接入或真机收发；AUX的CPHA1/native CS、实际gate/clock/pin/GPIO provider、可写pinctrl policy、真实外设时序授权、Pi 4B SPI2路由、IRQ/DMA及其他位宽仍待实现。新增默认关闭 SPI_DRIVER，以错误返回型 spi_master_s 注册/dev/spi0..99 和执行SPIIOC_TRANSFER，预检16段/65535字节、模式/位宽/频率、末尾CS、可选字段、回绕与描述符重叠；保留忙注销、mutex故障隔离、迟到open拒绝和VFS quarantine。可选字段两ABI、18份反向控制、完整SPI回归、配置隔离及ARM64库/普通ELF/raw镜像/强制二API ELF通过，普通镜像无入口且nm -u为空；新增默认关闭RASPI4B_SPI_NODE与RASPI4B_SPI_BOOT，normal SPI0/3/4/5/6在显式250..500MHz父源下映射为稳定SPIDEV_USER设备ID并发布/dev/spiN，SPI2(AUX)明确跳过；注册回滚、忙打开、先注销后关闭、混合健康/故障恢复及清理失败保留均覆盖。10份node与13份boot反向控制被拒绝，完整SPI回归、配置隔离及ARM64普通ELF/raw镜像/强制十API ELF通过，普通镜像含实际启动链且nm -u为空，关闭组合基线无入口。新增RASPI4B_AUX_SPI_NODE，以显式VPU/latch/timing契约发布/dev/spi1，将标准sequence按CS组拆到AUX bus并保留全量TX快照、部分RX、100ms期限与不重放语义。20份反向控制被拒绝，完整SPI回归、配置隔离及ARM64库/普通镜像/强制四API ELF通过，普通镜像无自动节点入口且nm -u为空。参考DTB全部SPI节点disabled，尚无真实节点或外设传输。 | 时钟、引脚控制、外设 |
| 8 | SD/MMC 和存储 | 真机部分验证：指定 SD 卡的 PIO 读写及 FAT 正常重启；eMMC2 ADMA2+IRQ 读取已切换为块读取路径并通过真机诊断。仍需介质故障、热插拔、其他卡和写路径 DMA 验证。 | DMA、介质与恢复方案 |
| 9 | 固件 mailbox | 真机部分验证：通用 property 接口、固件版本/温度/时钟、firmware GPIO/LED/regulator、固件时钟与 CPRMAN 只读诊断通过；共享缓冲串行化并保持超时隔离。新增原子多tag property接口（最多10 tag、零长度tag、完整响应校验、不发布/超时隔离），13种多tag场景和11种反向控制通过。仍需多通道及超时后完整恢复。 | DMA 地址与缓存、固件协议 |
| 10 | 时钟、电源及温度 | 真机部分验证：CPRMAN 只读时钟计算与固件 UART/EMMC2 时钟交叉验证、AVS thermal `/dev/thermal0`、固件复位提供者、PM watchdog 寄存器读写恢复及固件 power-domain 状态读取已通过。VPU ungated/通用写入拒绝及 PLL channel 零分频修正，30 组模型、边界、三种反向控制和 ARM64 链接通过，尚待 VPU 真机核对。gate 密码/读回/有界 BUSY/失败恢复，124 个故障/时钟用例及四种反向控制通过，WLAN 74 个冷时钟故障边界及沿用 250 MHz 模型通过。新增五查询固件范围与前后 VPU 只读观测，29+24 个模型及两种反向控制通过，`CORECLOCKINFO ... lease=none` 已构建；未取得 BSC 持续固定频率或上界保证。新增PCM clock31事务核心：只接受xosc/PLLD_PER下12.12精确平均分频，先停后改、密码/屏障/读回、有界BUSY、原配置恢复、漂移与FAULT隔离；通用enable拒绝PCM，get_clock可观察id31。22反向控制、原时钟全套回归和ARM64真实库/普通镜像/独立七API ELF通过；未接真实父PLL/provider或波形验收。新增默认关闭的共享AUX_ENABLES门控驱动，三租约只管理各自位、保留未知高位，写读回失败后核对其他位再恢复故障位；9份反向控制、配置隔离和ARM64强制八API ELF通过；尚未接入真实父时钟/外设或真机。实际 ARM64 镜像已重建但未上板。新增默认关闭BCM2711_THERMAL_MONITOR持续热监控状态机，支持周期单次采样、警告/严重迟滞、连续故障FAULT、显式恢复与31份反向控制，完整thermal回归/配置隔离及ARM64强制五API ELF通过。新增默认关闭RASPI4B_THERMAL_WORKER独立work queue周期采样、回调内/外部停止、取消/重排/free故障保留与监控恢复，27份反向控制及ARM64强制六API ELF通过。仍需实际电源域切换、aux UART稳定父时钟与真机会话、告警/冷却或降频执行器及真机连续验收。 新增默认关闭 RASPI4B_PM_POWER_SESSION，允许域掩码、只读快照、写前漂移核对、SET 后重查、错误/静默丢写 FAULT、健康 close 拒绝覆盖及显式原状态恢复；9 份反向控制、完整 power/配置隔离和 ARM64 强制 API ELF 通过，无 boot 自动切换。仍需实际电源域切换、消费者静默、功耗验收、aux UART 稳定父时钟与真机会话、告警/冷却或降频执行器及真机连续验收。 新增CPRMAN acquire_fixed_clock/release_clock：禁用非VPU/PCM时钟从常驻振荡器配置固定父源，保存CTL/DIV、失败回滚、租约期间拒绝第二租约/通用enable/回调替换、释放核对及漂移保留；5份反向控制、完整clock回归及ARM64真实库/普通ELF/镜像/强制二API ELF通过，普通镜像无入口。仍需PWM等板级适配器、GPIO/消费者/电源所有权和真机频率/波形验收。 新增默认关闭的RASPI4B_THERMAL_GUARD/GUARD_BOOT：绑定已注册AVS传感器与协作worker，记录warning/critical/fault转换计数并显式启动周期监控；主机guard回归、配置隔离及ARM64 boot镜像通过。仍无告警传输、CPU降频、冷却执行器或真机长期温度验收。 新增只读thermal status命令：guard未启动时单次AVS读取，guard运行时读取无硬件访问的快照并显示计数/阈值；service/shell主机回归、配置隔离及ARM64镜像通过。仍无冷却/降频执行器或真机长期验收。新增固件时钟实测与受控改频：`GET_CLOCK_MEASURED`（0x30047）核对ID/长度/非零，`SET_CLOCK_RATE`（0x38002）先检limits再要求SET回显与GET一致且仍处范围内，合法钳制返回实际配置值；SET响应畸形/ID错误/零值或写后读回失败EUCLEAN、回显不一致EAGAIN、越界ERANGE且失败不改输出，无自动回滚/lease，调用者独占串行化。板级入口验证mailbox已发现且CPRMAN无FAULT，boot/selftest/observe不改频；34组时钟模型、板级模型、16份反向控制、完整clock/配置隔离和ARM64普通/强制四API ELF通过。尚无真实改频、热保护钳制、共享并发或DVFS验收，`hardware_verified=false`。新增固件时钟会话与CPU频率执行器：`firmware_clock_session`按clock ID独占，acquire只读核对范围并保存原频率，set确认实际值在范围内，写入/确认错误锁存FAULT；健康release与FAULT recover_close都必须恢复精确原值，失败保留所有权。默认关闭`RASPI4B_CPU_FREQUENCY`映射original/normal/warning/critical，start不改频，warning/critical确认值不得高于目标，原档必须精确，stop/recover恢复原值，无boot/电压/自动热策略。18份反向控制编译成功且被断言拒绝，完整clock/配置隔离和启用新Kconfig的ARM64构建通过，编入898个唯一源文件；普通ELF无自动CPU改频调用，普通与强制15新API ELF无未解析符号。尚无真实改频/电压/功耗/热保护联调，`hardware_verified=false`。新增热保护到CPU频率适配：guard的action回调只在entered normal/warning/critical/fault时于临界区外执行，记录action_failures/last_action_error且不停止采样；默认关闭的`RASPI4B_THERMAL_FREQUENCY`映射normal/warning同档、critical或sensor fault到CPU critical，非转换不改频，CPU错误原样保留两级FAULT。9份反向控制编译后由断言拒绝，完整thermal回归、配置隔离和启用组合的ARM64构建通过，编入909个唯一源文件；普通ELF无自动guard/CPU改频调用，普通/强制API ELF无未解析符号。尚无真实升温降频/电压/功耗/冷却器/长期验收，`hardware_verified=false`。新增热频率组合策略：CPU频率控制器与热guard按“先取得CPU原值→后启动worker”启动，guard失败时恢复worker并回滚CPU；stop先停guard再恢复CPU，recover按worker/CPU真实故障选择恢复路径，回滚不确定保留FAULT。`RASPI4B_THERMAL_FREQUENCY_BOOT`默认关闭并显式late-init启用1.5GHz/1GHz/600MHz与80/75/85/80°C策略，原频率越界拒绝且与guard-only boot互斥，无电压/风扇/冷却器控制。11份反向控制编译后由断言拒绝，完整thermal回归、配置隔离及启用BOOT的ARM64普通ELF/强制API ELF通过，普通ELF包含真实boardinit→策略→guard/CPU调用链，编入909个唯一源文件，两ELF无未解析符号；尚无真机升温降频、电压/功耗或长期验收，`hardware_verified=false`。CPRMAN新增1..4路固定父源时钟组，初始化无MMIO，独占reservation，逐路配置、失败逆序回滚，漂移/写失败保留剩余lease和FAULT供显式重试；三路模型、4份反向控制、完整clock回归及强制五API ARM64 ELF通过，尚无具体DSI provider或真机时钟验收。 | 固件接口及板级资源 |
| 11 | RNG 和看门狗 | 真机部分验证：RNG200 原始字读取、看门狗复位路径、PM 看门狗超时读写恢复及 `/dev/watchdog0` 注册；`/dev/watchdog0` 的启动、完整超时喂狗、停止后等待、重启和故意超时复位已真机通过。新增raw/file/dup独立期限协调、失败STOP回滚和故意超时诊断句柄保留，模型与六种ARM64镜像通过；新协调器尚未真机验收。新增默认关闭 RNG200 受控会话：原控制快照、全零禁用态准入/读回、硬件健康及零/全一/重复字筛选、锁失败不发布、关闭/恢复原始控制并保留未知高位，10份反向控制、完整RNG200/配置隔离及ARM64强制API ELF通过。新增默认关闭 ChaCha20快速密钥擦除核心与RNG200播种随机设备：RFC 8439/HChaCha20官方向量、16字种子采集/清零/原控制恢复、只读`/dev/random`与`/dev/urandom`、4096字节上限、注册回滚、忙关闭、锁/卸载故障和显式boot调用链；11份反向控制、完整RNG200/配置隔离、非boot ARM64普通ELF/镜像/强制十API ELF及boot镜像通过，非boot镜像无入口。仍无真机随机设备/长期/掉电验收、独立熵质量估计、密码学认证或侧信道测量。 | 健康监测、真机熵评估 |
| 12 | UART | 真机部分验证：PL011 轮询控制台与可选 RX IRQ/有界缓冲/阻塞读取；4096 字节中断接收、后续 shell 交互和重启恢复通过。TX 仍轮询，通用 termios、流控、其他 UART 和 SMP 待验证。新增默认关闭RASPI4B_UART_RESOURCES只读校验UART2..5：精确0x200映射、共享GIC153、CPRMAN clock19/20及名称顺序、PrimeCell ID、ALT4 TX/RX或四针流控引脚、pull和pinctrl/GPIO/MMIO冲突，拒绝disabled/DMA/错误拓扑。11份反向控制被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制一API ELF通过，普通镜像无入口。新增默认关闭的PL011_UART轮询核心：停止态快照、8N1/FIFO与可选RTS/CTS、2%波特率误差、绝对期限/冻结倒退时源预算、RX错误整段清零、FEN清FIFO、漂移检查、恢复顺序和显式FAULT恢复；14份反向控制被拒绝，完整serial回归/配置隔离及ARM64库/普通ELF/raw镜像/强制十API ELF通过。新增RASPI4B_UART_BUS/UART_CLOCK：组合真实资源、共享pinctrl ALT4租约、轮询核心和显式时钟平台，数据前核对pin，按核心→pin→平台保留失败并提供recover/recover_close；clock19采用固定振荡器租约，clock20按调用者连续范围前后只读核对。14份总/板级组合反向控制被拒绝，完整serial/配置隔离及ARM64库/普通ELF/raw镜像/强制十一API ELF通过。新增RASPI4B_UART_BOARD，绑定当前FDT/全局CPRMAN/受限pinctrl/direct MMIO/Generic Timer并提供显式实例status与完整操作；7份反向控制被拒绝，完整serial/配置隔离及ARM64库/普通ELF/raw镜像/强制十二板级API ELF通过。新增RASPI4B_UART_IRQ，独占共享GIC153并以pending/handle/quiesce分发UART2..5，未覆盖实例禁止enable，异常屏蔽并保留FAULT，detach经静默与pending核验；8份反向控制被拒绝，完整serial/配置隔离及ARM64库/普通ELF/raw镜像/强制七API ELF通过。新增RASPI4B_UART_RX_IRQ，把活动板级PL011接入有界RX环和共享GIC153，支持热挂接、精确IMSC/RTIM静默、通知/溢出/错误、绝对期限及整段清缓冲；10份反向控制被拒绝，完整serial/配置隔离及ARM64库/普通ELF/raw镜像/强制六RX API ELF通过。新增默认关闭的PL011_UART_DEV独占raw字符上层，提供显式配置/状态/读写/flush/restore、4096字节边界、读超时可重试/EUCLEAN故障锁存及注册/锁失败隔离；11份反向控制被拒绝，完整serial/配置隔离及ARM64库/普通ELF/raw镜像/强制两设备API ELF通过。UART2..5现共用按消费者位计数的CPRMAN clock19租约，后续UART复用同一频率，最后释放才恢复时钟；10份共享时钟反向控制被拒绝，完整serial/配置隔离及ARM64强制十三板级/时钟API ELF通过。新增默认关闭的RASPI4B_UART_MANAGER，把共享clock19适配器、共享GIC153、UART2..5独立board/RX与`/dev/ttyS2..5`组合；逐实例确认IMSC静默、初始化/关闭预检、局部与整组恢复、已打开流FAULT隔离及失败重试均有覆盖。22份管理器/静默覆盖/设备恢复反向控制编译后被拒绝，完整serial、Pi 4B配置隔离、UART QEMU回归及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，普通镜像无管理入口、强制ELF `nm -u`为空。新增默认关闭的RASPI4B_UART_MANAGER_BOOT在固件/CPRMAN初始化后以48 MHz上限及250..500 MHz APB范围注册FDT已启用设备的原始独占节点，重复启动、保留失败自动recover_close及清理失败`-EUCLEAN`重试均有覆盖；7份boot反向控制被拒绝，真实BSP ARM64普通ELF含board-init调用链、强制四boot API ELF通过。新增PL011独占设备有界阻塞read：空读释放互斥锁按超时等待RX信号量，单token唤醒、超时/EINTR/ready故障、O_NONBLOCK空读EAGAIN、等待中关闭拒绝及信号量失败均有覆盖；12份反向控制被拒绝，真实BSP ARM64普通ELF含wait_readable/nxsem_tickwait。新增PL011独占设备`poll`就绪回调及IRQ安全`POLLIN/POLLERR`通知，管理器接入RX环就绪查询和用户通知失败传播；10份poll/ready反向控制被拒绝，完整serial/video及真实BSP ARM64普通ELF poll路径/强制API ELF通过。新增PL011原始模式termios（TCGETS/TCSETS/TCSETSW/TCSETSF/TCFLSH/TCDRN）及临界区RX FIFO/软件环flush，校验原始8N1、对称CRTSCTS、VMIN=1/VTIME=0、速率/BOTHER、默认值与故障恢复；15份反向控制被拒绝，真实BSP ARM64普通ELF含实际ioctl/flush路径、强制ELF链接tcgetattr/tcsetattr/tcdrain/tcflush。新增PL011 raw短读与可变VMIN/VTIME：VMIN阈值、VMIN0/VTIME0立即返回、VMIN0/VTIME>0计时、字节间计时/O_NONBLOCK短读/EINTR部分返回及外层timeout安全边界均有覆盖；10份反向控制被拒绝，真实BSP ARM64普通ELF含read_raw_locked/定时路径。新增PL011有界阻塞写与TX/CTS就绪查询：逐字节FIFO入口、背压EAGAIN、释放锁1-tick睡眠重试、超时/EINTR/错误部分返回、非阻塞短写、等待中关闭/配置拒绝和真实POLLOUT查询均有覆盖；13份反向控制被拒绝，真实BSP ARM64普通ELF含write_raw_locked/TX就绪路径。新增PL011 TXIM事件唤醒：共享GIC153同时处理RX/RT与按需TX，仅FIFO满时arm，事件关闭TXIM后唤醒POLLOUT/write waiter，静默清理两源，CTS/非满保留有界重试；14份反向控制被拒绝，真实BSP ARM64普通ELF含实际TX mask/arm/handler/信号路径。新增PL011 CTS modem-status中断路径：FIFO满优先TXIM，四针流控CTS低时清旧状态后arm CTSMIM，共享handler统一清两掩码/ICR并核验MIS，cancel/quiesce清理两源；7份反向控制被拒绝，真实BSP ARM64普通ELF含实际CTS mask/arm/handler路径。新增PL011帧格式与termios映射：核心支持5..8位、无/偶/奇/stick校验和1/2停止位，BSP/管理器透传，TCSETS解析并TCGETS回读CS5..8/PARENB/PARODD/CSTOPB，自定义配置重置8N1；10份反向控制被拒绝，真实BSP ARM64普通ELF含实际格式路径。新增PL011 break控制：核心LCR.BRK启停/漂移读回/stop清除，设备与管理器透传TIOCSBRK/TIOCCBRK及0→400ms、正值≤60s的TCSBRK/TCSBRKP，定时释放锁并阻止关闭/重配；11份反向控制被拒绝，真实BSP ARM64普通ELF break路径与强制tcsendbreak ELF通过。新增PL011 modem状态/手动RTS：四针路线TIOCMGET报告CTS/手动RTS、自动流控隐藏RTS，TIOCMSET/BIC/BIS只控RTS，两针统一ENOTSUP；核心核对快照/读回并保留故障，总线复核pin，板级/manager桥接，30份反向控制、完整serial/video、配置隔离与ARM64普通/强制API ELF通过。默认镜像仍未启用boot入口，实际DTB仍未启用UART2..5，尚无真实GIC153 TX/CTS中断、帧格式/break/CTS-RTS接线或对端握手验收、行规则/信号/回显、TX IRQ/DMA、UART PWM/调制、实际启用UART2..5的DTB或串口对端验收。新增PL011 modem变化等待与计数：`pl011_rx_counters`分别统计正常接收/帧/校验/break/过收/环溢出，`TIOCGICOUNT`以Linux兼容布局输出并把TX计数饱和到INT_MAX；板级RX将TX背压与modem等待拆成独立所有者，共享CTSMIM时分别通知，arm覆盖采样到开中断窗口竞态，CTS计数与ISR串行并跨启停累计；字符设备`TIOCMIWAIT`只接受CTS并按configured timeout有界等待，独立信号量、瞬时变化/超时复核/EINTR/取消/关闭隔离完整。34份反向控制编译成功且被断言拒绝，完整serial/video与配置隔离通过；真实BSP ARM64普通ELF保留CTS共享处理、设备ioctl和manager桥接，普通与强制6个新API ELF均无未解析符号，编译897个唯一源文件。尚无真实四针握手、快速CTS脉冲或长期并发等待验收，`hardware_verified=false`。 | 时钟、中断、引脚 |
| 13 | Wi-Fi 和 SDIO | 真机部分验证：识别、CMD52/CMD53、拒绝写恢复、1/4 位切换、共享 IRQ158 和 BCM43455 800 KiB RAM/4096 字节跨窗口写读恢复通过。`--wifi-firmware-test --sd-dma-test` 已真机逐段上传/读回固件与 NVRAM 共 645379 字节，验证 token、CR4/HT/Function 2/SDPCM v4 就绪并恢复 inactive 核心和控制资源；192 次 SDIO 读取及 10 次 SD DMA/PIO 比较仍通过。SDPCM/CDC 已真机查询版本 7.45.234 与有效 MAC 并恢复；CLM 4733 字节七段下载、零状态和版本查询也已真机通过，详细记录见硬件指南。原始 CDC ioctl 能力查询和事件掩码写入/读回/恢复已真机通过；BDC v2/事件处理、数据 FIFO TX 和被动扫描故障模型通过主机测试；被动扫描已真机收到成功事件26并解析16条2.4 GHz BSS，DOWN/掩码/核心/SD 恢复通过。5 GHz 实际发现仍待已知 AP 验收；开放/WPA2 控制、独立 worker WLAN 网卡及常驻 BSP 入口的主机模型和 ARM64 链接通过；无关联 runtime 真机首轮完成关闭，第二轮 SDIO 初始枚举超时且旧诊断退出 shell。已准备枚举前 I/O reset 与保留安全 shell 的修正；直接常驻 BSP 模型通过首次/复用初始化及关闭故障注入，并修复看门狗文件关闭失败后缺少重启保护的问题。重复启停及原 SD 启动恢复待重新验收，不能算网络设备真机完成。仍需指定 AP 的关联/联网、5 GHz 实测、无线配置 ioctl、SDIO DMA/function IRQ、并发压力及蓝牙。WL_ON 输出控制仍未验收。 | SDIO、固件许可、网络栈 |
| 14 | 蓝牙 | 进行中（模型与ARM64链接，真机未验收）：默认关闭的RASPI4B_BT_RESOURCES只读校验备选AUX UART1路径、精确UART/AUX/CPRMAN映射、IRQ93、AUX clock0、BCM43438 230400、固件GPIO0 shutdown及GPIO30..33 ALT5；36场景和ARM64强制1 API通过。标准DTB的PL011控制台占用GPIO32/33，启用蓝牙会返回EBUSY，仅在主机内存把PL011控制台pinctrl迁到GPIO14/15并保持节点启用后校验通过。新增默认关闭的BCM2835_AUX_UART轮询核心，支持有界8N1收发、2%分频误差、自动RTS/CTS只约束TX、RX错误整段清零、写读回、绝对期限及失败恢复/外部漂移隔离；恢复重新建立已核对停止态并支持原CNTL非零路径，13份反向控制、配置隔离和ARM64真实库/普通镜像/强制9 API ELF通过。新增默认关闭的RASPI4B_BT_BUS组合真实资源/UART/pinctrl：六脚租约核对控制台GPIO14/15 ALT0且不改写、配置BT GPIO30..33 ALT5，按AUX clock0/父时钟与BT_ON平台契约先配置后上电，关闭按UART→下电→pin→平台归还并保留每个失败；13份反向控制、配置隔离和ARM64普通镜像/强制5 API通过。新增RASPI4B_BT_PLATFORM，把平台契约接到共享AUX门控bit0、CPRMAN VPU观测与固件GPIO0；上电后读回/等待120ms/复检父频，关闭先断电再恢复门控，12份反向控制及ARM64普通镜像/强制3 API通过。新增RASPI4B_BT_DEVICE串接唯一owner、provider、bus及板级发现，从当前FDT取得六脚原始状态并在无租约/占用时开放受限pinctrl写入，保留故障供recover_close；11份反向控制及ARM64普通镜像/强制6 API通过。新增默认关闭的公共HCI_H4编解码：有界Command、ACL编码与Event/ACL逐字节解析、精确opcode的Command Complete/Status，19份反向控制与ARM64强制8 API通过。新增HCI_ACL_REASSEMBLY用4个handle槽有界重组最多2048字节L2CAP PDU，支持短首片/交错/替换并拒绝错序/超限/槽满，8份反向控制及ARM64强制2 API通过；新增L2CAP_BASIC校验基本帧并解码CID1连接/配置/断连命令，9份解码反向控制与新增7项编码/别名/容量反向控制共17份通过，ARM64强制15 API通过；仍无信道管理/流控/连接。新增公共HCI_TRANSPORT，以单绝对期限串接Command写入/Event响应并支持ACL交错回调与Event/ACL poll；空闲超时不锁故障、部分包/回调/协议错误锁存FAULT，16份反向控制及ARM64强制6 API通过。新增公共HCI_CONTROLLER的Reset、Local Version/Commands/Features、Buffer Size、BD_ADDR，严格Complete/零状态/固定长度并解析小端版本、64/8字节位图、ACL/SCO缓冲字段和6字节地址；14份反向控制及ARM64强制10 API通过。新增RASPI4B_BT_HCI把真实设备对象接到事务层，正常关闭先停设备后注销transport，故障恢复先停稳/恢复设备再清解析器，8份反向控制及ARM64适配器强制7 API阶段通过；能力查询加入后最终强制10 API通过。新增公共HCI_BCM_PATCH，先完整校验外部许可HCD记录，再发Download Minidriver/补丁命令并执行50/250ms等待，9份反向控制及ARM64强制2 API通过。新增HCI_BCM_BRINGUP，预验并匹配C0/C5型号、执行Reset/100ms/Version→补丁→Reset/100ms/Version→BD_ADDR，6份反向控制及ARM64强制1 API通过；离线校验Ubuntu bluez-firmware 1.2-7 C0为57622字节/291命令。新增外部HCD资源生成器与默认关闭的RASPI4B_BT_FIRMWARE_RESOURCE，严格校验型号文件名/记录/许可并要求显式生成源；4个Python单测和ARM64嵌入编译通过，未自动选文件或启动。父频持续稳定仍是调用者契约；新增RASPI4B_BT_FIRMWARE_TEST/--bt-firmware-test，要求显式HCD/license与真实硬件，以VPU观测构造设备/HCI并执行嵌入C0/C5 bring-up/关闭或恢复；主机orchestration、配置隔离和实际ARM64诊断镜像通过，未加载板卡。新增HCI_FLOW_CONTROL严格解析Number Of Completed Packets事件，校验1..63条目/精确长度/12位handle/小端完成数，按8个handle槽和packet-based总包额度记账；reserve检查额度与16位累计，complete在整事件快照验证后一次提交，未知/重复超量/畸形不留部分更新，pending非零禁止forget；14份反向控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF/镜像/强制六API ELF通过。新增HCI_ACL_TX组合真实transport/H4/流控，拥有4个handle常驻PDU槽，按MTU 1..1021轮转分片并以PB3/PB2/PB1发送、发送前预留完成额度；complete_event先核验调度槽再原子提交额度和槽，仅全部字节写出且全部分片确认后退役，receive把0x13直接归还额度而其他Event/ACL交显式回调，空闲超时健康、部分超时/协议/回调/写失败锁存FAULT且不重放；17份反向控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF/镜像/强制七API ELF通过。新增RASPI4B_BT_HCI可选ACL绑定，以Read Buffer Size初始化队列/发送/接收并统一检查设备健康；未确认PDU阻止普通close，停机后owner显式reset可丢弃在途PDU重建额度，recover_close只在设备完整恢复后清空调度器/transport并解绑，故障保留且不重放；10份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过。新增HCI控制器Set/LE Event Mask、Write Scan Enable、Write LE Host Support、LE Set Scan Parameters/Enable六命令，校验标志/小端扫描范围与窗口/type/address/filter并要求零状态、同opcode Complete和空返回；BSP六包装检查真实设备健康；14份反向控制及真实BSP ARM64库/普通ELF/镜像/强制十二API ELF通过。新增默认关闭HCI_EVENTS，严格解码经典连接/断连/硬件错误及LE连接完成/1..25条广播报告，校验长度/尾部、12位handle、link/role/address、0..31字节数据，非零status保留且失败不发布部分输出；16份反向控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF/镜像/强制五API ELF通过。新增HCI_CONTROLLER组合初始化：Reset+五项能力发现，校验ACL MTU1..1021/包数非零和LE/BR-EDR能力，再按显式策略写Event/LE Event Mask与LE Host Support，能力不匹配先拒绝，仅全成功发布结果且不重试；14份反向控制及真实BSP ARM64库/普通ELF/镜像/强制两API ELF通过。新增HCI_LE_SCANNER：要求LE事件掩码含广播报告位，组合初始化后按序写扫描参数/enable，成功才进入扫描；receive整组交付1..25条类型化报告，空闲超时健康，协议/回调/IO失败锁存，失败stop保留状态且停止幂等；11份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过。新增LE Create Connection/Cancel与默认关闭HCI_LE_INITIATOR：校验25字节参数/全部连接关系，Create只接受Command Status零状态，单次pending尝试由terminal Connection Complete收敛，取消失败保pending且幂等；23份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过。新增Disconnect与默认关闭HCI_LE_CONNECTIONS，维护4个LE连接槽；disconnect命令成功才标pending，Disconnection Complete零状态释放/非零保留，未追踪与其他事件显式回调，超时健康、错误锁存且禁止带活动槽卸载；16份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过。新增默认关闭ATT_BASIC，面向LE固定CID4编解码Error/MTU Exchange/Read/Write/Notification/Indication/Confirm，校验1..517字节、最小MTU23、长度/容量/别名/重叠与失败输出；16份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制十七API ELF通过。ATT_BASIC现覆盖基础与Find Information/Find By Type Value/Read By Type发现PDU，校验handle范围、UUID16/128、响应记录整除和517字节边界；累计27份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十八API ELF通过。新增hci_acl_tx_sent与默认关闭GATT_CLIENT，把ATT MTU Exchange经CID4、ACL额度分片、完成包、重组与ATT响应串成端到端事务，成功取最小MTU，错误响应收敛，意外帧/低MTU/坏续片/回调错误进入FAULT不重试；15份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过。GATT_CLIENT增加Read By Type 0x2800主服务发现，经真实CID4/ACL事务发布最多8个UUID16/UUID128服务并校验范围、递增、表项和end-handle推导，错误不合规进入FAULT且不发布部分结果；GATT累计23份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过。GATT_CLIENT增加Read By Type 0x2803特征声明发现，解析UUID16/128、properties/value handle并校验范围/递增/value=declaration+1/end及容量，匹配错误响应收敛且失败不发布部分结果；GATT累计32份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过。GATT_CLIENT增加Find Information描述符发现，解析Format1 UUID16/Format2 UUID128并校验范围、严格递增、容量，匹配错误响应收敛且失败不发布部分结果；GATT累计39份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制八API ELF通过。修正GATT有效MTU初始23并仅在成功Exchange后提升；新增Read Request属性读取，响应受516与mtu-1约束并原子发布value/handle，错误opcode/过大/错误响应正确收敛；GATT累计47份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过。ATT新增Write Response/Confirmation空参数解码；GATT_CLIENT新增受516与MTU-3约束的Write Request，仅空Write Response发布handle/length，错误响应不发布字段且错误/超长/畸形进入FAULT；ATT累计29、GATT累计54份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十API GATT与三十API ATT ELF通过。GATT_CLIENT新增Read Blob单事务，校验小端offset并仅接受Read Blob Response/匹配Error，响应受516与mtu-1限制且原子发布handle/offset/value；GATT累计58份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十一API ELF通过。GATT_CLIENT新增单槽通知缓冲，可并发消费Notification/Indication且不破坏事务，未清槽重复通知背压隔离，指示在IDLE通过CID4 Confirmation确认并在发送后发布CONFIRMATION_SENT；GATT累计65份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十三API ELF通过。GATT_CLIENT新增CCCD 0x2902 subscribe，将mask1/2/3/0写入并仅在空Write Response后发布handle/mask/active，错误响应保留旧订阅；GATT累计69份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十四API ELF通过。GATT_CLIENT新增两阶段显式长读，首段满MTU-1块进入CONTINUE，下一请求按累计offset发Read Blob，短块/零块/516满才发布完整LONG_READ_COMPLETE；GATT累计76份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十六API ELF通过。ATT新增Prepare Write Request/Response与Execute Write Request/Response，覆盖小端handle/offset、0..512分段值、517边界、重叠/短头及flags0/1/空响应；ATT累计36份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制三十六API ATT与十六API GATT ELF通过。GATT_CLIENT新增可靠长写，按MTU-5分段发送Prepare Write并逐段校验handle/offset/长度/字节回显，全部确认后由调用者显式发Execute flags1，取消flags0，只有空Execute Response才发布COMPLETE/CANCELLED；活跃期间常规事务BUSY，错误/畸形回显或Response进入FAULT且不误报完成；反向控制累计105份（新增29份）、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十九API ELF通过。新增默认关闭GATT_WORKER协作式队列，以8深队列串行MTU/发现/读写/订阅/长读/可靠长写10类操作，每次step最多写一片或收一包，不嵌套回调/不重放，完成回调前不启下项；普通通知释放槽，Indication自动CID4确认并保留分片在途，回调重入拒绝而可继续入队；45份反向控制、完整蓝牙回归和真实BSP ARM64库/普通ELF/镜像/强制三十二API ELF通过。新增默认关闭HCI_LE_GATT_SESSION，在扫描前校验scan/connection范围/public-random目标与ATT MTU，精确匹配报告后停扫、连接并用真实Read Buffer Size建立ACL/GATT Worker；空闲断连完整卸载回IDLE，活动GATT事务中断连进入FAULT且不误清理，30份反向控制及真实BSP ARM64库/普通ELF/镜像/强制四十九API ELF通过。新增默认关闭HCI_SMP_CRYPTO，实现AES-128/AES-CMAC及Core f4/f5/f6/g2/h6/h7/h8，严格处理SMP字节序、地址和失败输出，38份反向控制、官方NIST/RFC/Bluetooth向量、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十API ELF通过。新增默认关闭HCI_SMP_ECC，提供P-256密钥生成、公钥推导/验证与显式RNG ECDH，拒绝非法标量/曲线点，原子失败、重入拒绝、绑定清理和秘密擦除；25份反向控制、NIST/RFC6979向量、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十四API ELF通过。新增默认关闭HCI_SMP_BASIC，覆盖CID6上13种SMP命令与1..65边界、严格字段/保留位/wire字节序、别名和失败原子性，36份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制二十七API ELF通过。HCI_CONTROLLER新增LE Encrypt/Rand/LTK Reply与Negative/Start Encryption/Generate DHKey，HCI_EVENTS新增Encryption Change/LTK Request/Generate DHKey Complete解码；29份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过。新增默认关闭HCI_SMP_INITIATOR，以submit/step动作模型实现LE Secure Connections Just Works/Numeric Comparison、P-256/f4/f5/f6/g2及LTK与Start Encryption动作，显式拒绝Passkey/OOB/密钥分发并擦除临时秘密；32份反向控制、真实对端LTK一致、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过。新增默认关闭HCI_SMP_CLIENT，独占ACL handle经CID6发送/重组SMP，以HCI LE Rand供熵、在poll外推进Initiator，槽退役后发Start Encryption并消费matching Encryption Change；27份反向控制、完整真实链路、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过。新增默认关闭HCI_LE_SECURE_GATT_SESSION，完成SMP配对/responder密钥分发或旧LTK重加密与Encryption Change后才开放GATT；可选bond_store保存RAM绑定并优先重连，失败隔离、GATT断连回IDLE。HCI_SMP_INITIATOR支持Just Works、Numeric、Passkeydisplay/entry。新增4槽HCI_LE_BOND_STORE、HCI_LE_RECONNECT_CLIENT及会话集成。RASPI4B_BT_RUNTIME显式组合许可HCD bring-up、设备/HCI ACL、自有绑定与安全会话，支持close、READY/ACTIVE abort和FAILED恢复。RASPI4B_BT_WORKER单work item协作执行初始化/重start/有界step/Numeric，stop分同步与STOPPING收尾；新增8槽GATT命令队列，按64位order FIFO在worker上下文提交10类操作与disconnect，job回绕跳0，completion/discard边界和失败收敛明确，未领取完成阻止卸载。新增默认关闭的HCI_LE_ADVERTISER及四项传统LE广播命令，四步全成功才发布广播状态，peripheral角色门控、自动停广播和故障保留通过51份反向控制与ARM64强制九API ELF。新增默认关闭HCI_SMP_RESPONDER，与真实Initiator双端完成Just Works/Numeric/Passkey并核对相同LTK，标准Confirm/Random、逐轮新Random、密钥交集、篡改和失败擦除通过59份反向控制与ARM64强制六API ELF。新增默认关闭HCI_SMP_RESPONDER_CLIENT，将Responder接到CID6/ACL，支持完成包前输入背压、等待发起方Encryption Change、Identity/地址/CSRK分发接收和失败擦除，41份反向控制与ARM64强制五API ELF通过。新增默认关闭HCI_LE_PERIPHERAL_SESSION，组合广播→连接→ACL→Responder→加密/断开清理与重新广播，真实Initiator全链和28份反向控制、ARM64强制七API ELF通过。新增GATT_SERVER，以24项属性表处理MTU/服务特征发现/读写Blob/CCCD/通知确认和输入背压；ATT补Find Information与Read By Group Type后累计46份、GATT服务端43份反向控制，并接入外设加密态真实完成CID4读写通知与断开清理，ARM64强制二十一API ELF通过。GATT服务端再补1..8片顺序Prepare、原子Execute/取消与错误清队列，反向控制增至51份并保持ATT46/外设28及强制二十一API ELF通过。新增默认关闭的RASPI4B_BT_CLI，在Pi 4B shell注册显式bt，open校验完整目标/本地地址、IO/AuthReq/分布/passkey/超时且不触硬件，start才上电；GATT命令入队并由completion领取，无boot调用。Worker状态只在Passkey display方向公开生成码，entry输入不泄露。SMP Initiator/Responder及Central/Peripheral Client支持本端Identity/Signing密钥分发，按外设先分发、Central后分发顺序交换IRK/身份地址/CSRK；安全GATT与外设会话透传并校验配置。新增默认关闭HCI_LE_BOND_JOURNAL，以注入双512字节槽读写、96位RNG和16字节平台根封装密钥实现AES-128-CTR/AES-CMAC认证、64位代次、部分写回退和双槽清除，36份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过。新增默认关闭HCI_LE_BOND_VFS，把日志绑定到既有绝对目录下btbond0/1.bin，路径/短槽/超长槽/分段读写/同步与关闭故障及与真实日志组合通过，23份反向控制、完整回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制八API组合ELF通过。RASPI4B_BT_RUNTIME在启用HCI_LE_BOND_VFS时可在上电前加载绑定，仅对PAIRED结果持久提交，失败置FAILED并可恢复，25份反向控制及使用显式许可BCM4345C0资源的真实BSP ARM64库/普通ELF/镜像/强制十五API组合ELF通过。GATT服务端新增属性最低安全级与密钥下限，读/Blob/写/命令/Prepare/Execute按链路返回Encryption/Authentication/KeySize错误，外设会话从真实配对方法投影加密/认证状态，新增20份GATT+6份外设会话反向控制并累计71/34份，ARM64强制七API组合ELF通过。GATT再增可选应用授权回调并改为transport轮询返回后解析输入，新增15份GATT控制并累计86份，ARM64强制八API组合ELF通过。LE广告控制器/状态机51份、Initiator58份、Responder62份、Responder客户端48份、外设会话34份、ATT46份、GATT服务端86份、Client44份、安全GATT56份、Bond Store48份、Bond Journal36份、Bond VFS23份、Reconnect38份、Runtime37份、Runtime持久化25份、Worker74份、Shell56份反向控制；完整回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制三十一API ELF通过。仍无boot入口与默认目标、OOB、板级持久目录/根密钥安全供给托管、平台RNG、worker/CLI持久化配置、可信密钥封装/密钥生成UI、Encryption/Link Key分发、内置GATT授权策略/多连接授权隔离、Responder重连、Legacy LTK、多连接/ACL并发、block-based流控、持续worker/每handle多PDU队列/事件队列、默认策略/配置持久化/自动长读worker/CCCD自动发现与订阅持久化/通知队列/报告缓存筛选或真机。尚无已验收的许可HCD实机下载、boot常驻命令流、ACL、完整控制器初始化、关联或真机证据。 | UART、固件许可、蓝牙栈 |
| 15 | PWM 和音频 | 进行中：默认关闭的BCM2711 PWM公共核心已实现双通道直接数据PWM、range/duty、极性/idle、固定/显式ceiling、先停后改写、写读回及失败恢复；23组/100故障边界、18种反向控制、配置拒绝和QEMU/实际板ARM64库/普通镜像/独立六API ELF通过。PWM DTB资源校验覆盖PWM0/1精确映射、clock30、assigned提示、DMA拒绝、合法外部路由/内部拒绝及共享冲突，68场景/16反向控制/ARM64独立七API ELF通过。新增默认关闭的PWM板级生命周期，组合resources/core/shared pinctrl/平台固定或上界时钟，apply前核对pin、关闭先停输出恢复PWM再释放pin/platform，14反向控制、配置七拒绝和ARM64库/普通镜像/独立十三API ELF通过。新增默认关闭的BCM2835 I2S核心，支持主模式两声道16/24/32位Philips I2S、精确连续BCLK契约、停止态预检、轮询FIFO TX/RX、绝对期限、控制位安全停止及部分apply失败后的完整恢复；21反向控制、配置拒绝和ARM64真实库/普通镜像/独立九API ELF通过。新增默认关闭的RASPI4B_I2S_RESOURCES，校验唯一启用节点、0x24映射、CPRMAN clock31、GPIO18..21 ALT0/28..31 ALT2的CLK/FS加TX/RX子集、可选DMA 2/3描述及共享pin/GPIO/MMIO冲突；59只读场景、18反向控制、配置拒绝及ARM64核心/资源库、普通镜像和独立十API ELF通过。新增RASPI4B_I2S_BUS，组合真实resources/core/共享pinctrl和平台精确连续BCLK契约，方向按DOUT/DIN准入，收发前核对pin，restore后才可换速率，关闭依次停/恢复核心、恢复释放pin、平台release并保留故障供恢复；20反向控制、完整配置隔离及ARM64核心/资源/BSP库、普通镜像、独立十七API ELF通过。新增默认关闭的`RASPI4B_I2S_DEVICE`端到端组合：真实资源/原始pin快照/受限pinctrl/CPRMAN父源/PCM clock31/I²S映射与timer，7 API及自引用/lease链修复，initialize_board从运行时FDT/全局CPRMAN取父源并通过；新增默认关闭的`RASPI4B_I2S_CLOCK_ADAPTER`，把PCM clock31事务对象绑定为platform acquire/set_rate/release，精确速率与故障保留经4 API ARM64链接验证；仍新增默认关闭的RASPI4B_I2S_PROBE专用启动诊断，仅初始化/恢复关闭并区分PASS/FAIL/visual=unverified；新增默认关闭的BCM2835_I2S_DEV独占字符FIFO流，支持格式/状态/restore ioctl、有界32位raw读写和FAULT恢复，12反向控制及ARM64强制2 API通过；新增默认关闭的RASPI4B_I2S_AUDIO_DEV注册/dev/i2s0并桥接字符FIFO与设备生命周期，故障时先recover_close再重建，忙open/关闭失败安全保留；联合模型、配置隔离与ARM64强制3 API通过；新增默认关闭且与探针互斥的RASPI4B_I2S_AUDIO_BOOT，从xosc建立设备并注册/dev/i2s0但不设格式/不启用方向，成功/失败标记与ARM64专用镜像通过；新增默认关闭且互斥的RASPI4B_I2S_TONE专用4800帧48kHz/16位TX诊断，成功恢复关闭才输出DONE/visual=unverified，失败保留并要求重启；模型/配置/ARM64专用镜像通过；尚无真实clock/pin/DMA provider、OS节点、FIFO门限、DMA/IRQ、I²S/HDMI音频和真机波形验收。新增`--i2s-tone`真机flat一次性诊断镜像，启用真实I2S/CPRMAN/pinctrl/firmware组合，以xosc执行48kHz/16-bit stereo TX共4800帧并在成功后restore/close，失败走recover_close；与`--i2s-boot`互斥，7组I2S主机模型及854单元ARM64镜像通过且零未解析符号，QEMU拒绝，尚无真机电气/波形/接收器验收，`hardware_verified=false`。 新增默认关闭的RASPI4B_PWM_CLOCK：将PWM bus平台回调绑定到CPRMAN clock30固定振荡器租约，仅接受clock_id30，返回实际父频，获取/释放故障保留可重试状态；5份反向控制、完整PWM/配置隔离及ARM64强制API ELF通过，普通镜像无入口。仍未接入完整PWM控制器/pin/电源provider、OS/音频节点或真机波形。 新增默认关闭RASPI4B_PWM_DEVICE组合resources/可写pinctrl/原pin/IO/CPRMAN固定时钟/PWM bus，初始化不输出、失败可恢复、apply/restore/close委托并保留fault；完整PWM/配置隔离及ARM64强制五API ELF通过，普通镜像无入口。仍无boot/OS节点、完整GPIO/power provider或真机频率/占空比/波形。 新增RASPI4B_PWM_BOARD显式provider绑定：从raspi4b_clock取得CPRMAN，绑定0xfe20c000/0xfe20c800 PWM窗口与有界MMIO回调；完整PWM/配置隔离及含firmware/CPRMAN ARM64强制链接通过，无boot输出/OS节点或真机波形。新增默认关闭的RASPI4B_PWM_SESSION与RASPI4B_PWM_CLI：单owner会话显式open一个实例并取得固定clock30，严格校验单通道range/duty/polarity/idle/enable、保留另一通道配置，restore停输出保留session，close/recover按安全顺序释放；shell明确解析UINT32/实例/枚举，启动只注册命令。10份反向控制编译后被拒绝，完整PWM回归、Pi 4B配置隔离及含firmware/CPRMAN的ARM64库/普通ELF/raw镜像/强制六API ELF通过，强制ELF `nm -u`为空；DTB禁用节点、真实GPIO/power所有权、示波器频率/占空比及FIFO/DMA模式仍未验证，`hardware_verified=false`。 | 时钟、引脚控制、外设 |
| 16 | HDMI 和帧缓冲 | 进行中：默认关闭的BCM2835 firmware framebuffer核心通过原子6-tag配置+分配和2-tag几何校验，支持32位RGB/BGR、alpha、对齐/尺寸/DMA范围/失败不发布及显式release；16种事务模式、11种反向控制、配置拒绝和ARM64真实库/普通镜像/独立三API ELF通过。新增默认关闭的framebuffer CPU surface，按实际pitch提供原始32位像素读写/矩形填充/脏区间与全buffer flush，拒绝未对齐/短pitch/短映射/DMA回绕/对象重叠/越界；15反向控制、配置依赖拒绝和ARM64真实库/普通镜像/独立九API ELF通过。新增默认关闭的RASPI4B_FRAMEBUFFER_BUS，先纯预检，再取得显示/firmware/mailbox独占、原子配置、平台映射并绑定surface；关闭按flush/卸载→firmware release→unmap→display release，失败保留资源供显式恢复，17反向控制、四类配置拒绝和ARM64真实库/普通镜像/独立16 API ELF通过。新增默认关闭的RASPI4B_FRAMEBUFFER_PLATFORM，要求/soc/fb经mailbox且无直接MMIO/DMA，只接纳显式compatible=framebuffer、固定reg、非reusable/no-map、严格高于初始堆且在RAM内的DTB保留区；真实heap limiter确认堆截断，DMA alias映射到identity CPU指针并走up_clean_dcache，21反向控制、六类配置拒绝和ARM64清洁库/普通镜像/独立21 API ELF通过。新增默认关闭的RASPI4B_FRAMEBUFFER_EARLY，在堆发布前申请并保留640x480 RGB32 firmware缓冲，只接受完整位于候选堆与768 MiB映射RAM内且起点高于heap_start的范围，以physical起点截断heap；失败保守release、清理不确定则PANIC。记录单次claim，bus adopt核对完整metadata且不再次allocate，平台acquire拒绝normal/adopt模式错配；18反向控制、六类配置拒绝和ARM64 early镜像/真实库/强制29 API ELF通过。新增默认关闭的RASPI4B_FRAMEBUFFER_SELFTEST，通过session一次性adopt缓冲、绘制八条RGB32图样、逐块/全量clean并读回样本，保留图样且只打印FRAMEBUFFERTEST DRAWN visual=unverified；新增7反向控制、配置拒绝和ARM64启动诊断镜像/真实库/强制36 API ELF通过。新增默认关闭的BCM2835/RASPI4B_FRAMEBUFFER_DEV，在identity映射经核对后注册/dev/fb0，提供有界原始字节读写、逐fd seek、精确脏范围flush和VIDEO/PLANE/VSCREEN/FSCREEN只读ioctl；19反向控制、配置/互斥拒绝和ARM64启动设备镜像/真实库/强制38 API ELF通过。early分支默认关闭，实际DTB缺固定保留区时固定provider会安全拒绝；默认配置普通镜像无framebuffer/bus入口。新增默认关闭RASPBERRYPI_EDID/RASPI4B_EDID：用mailbox tag0x30020读取最多8块/1024字节，严格核对34字响应、block回显、status、EDID头/manufacturer/version/checksum及额外终止块，失败不发布；mailbox共享缓冲扩为256字节并保持所有既有客户端回归。9份反向控制被拒绝，完整mailbox/video、OTP/firmware/power回归、配置隔离及真实BSP ARM64普通ELF/raw镜像/强制两API ELF通过，普通镜像无EDID入口。新增默认关闭RASPI4B_EDID_CLI：`edid status|read`，status只读上次成功内存快照且不访问硬件，read显式一次mailbox读取并输出parsed身份/版本/输入/尺寸/块数，失败保留旧快照与last_error、返回原错误；不打印原始字节或修改HDMI/framebuffer。7份shell反向控制被拒绝，完整video回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制三符号ELF通过，普通镜像含命令与完整读链，强制ELF nm -u为空。尚无真实板启动、VFS或物理画面证据；HDMI模式/EDID/HPD、blank/电源管理、颜色字节序转换、页翻转和节点真机验收仍待完成；配置可能隐式释放旧firmware缓冲。新增默认关闭的`--framebuffer-dev`真机flat镜像，在堆发布前预留640×480 RGB32 firmware缓冲并由late init接管注册`/dev/fb0`，提供有界原始读写、flush与只读元数据ioctl；修正early/platform组合的mailbox资源源链接，ARM64镜像含完整early→platform→device路径且零未解析符号，QEMU拒绝且普通/QEMU无入口。尚无真机堆截断、VFS或物理画面验收，`hardware_verified=false`。新增默认关闭的`--edid-cli`真机flat镜像，组合EDID只读核心、firmware mailbox/CPRMAN与`RASPI4B_EDID_CLI`，在late init注册`edid status|read`且启动不读EDID、不改HDMI模式或像素；ARM64构建含完整读链且`nm -u`为空，QEMU与普通镜像无入口、QEMU协议拒绝，尚未真机执行命令，`hardware_verified=false`。新增整surface共享mmap：按open权限检查PROT_READ/PROT_WRITE，仅允许MAP_SHARED、offset0、空提示和精确长度；独立mappings计数使关闭fd不释放映射，存在映射时拒绝注销，msync精确flush子范围，munmap移除记录并全量flush，登记失败回滚。5份反向控制和完整video回归通过，`--framebuffer-dev`专用ARM64镜像及强制映射API ELF零未解析；flat空间仍无逐页写保护，物理显示与HDMI/DSI/KMS未完成。固件blank新增0x00040002单tag及严格0/1回显，`/dev/fb0`可选回调支持FBIOSET_BLANK五级，错误与无回调分别传播；协议无get，不猜恢复原状态。新增5份反向控制、视频回归和专用ARM64镜像通过；真机blank/unblank、HPD/模式/时序/page flip/vsync仍未验证。 | 固件接口、显示控制器、启动内存保留策略 |
| 17 | GPU 和视频编解码 | 进行中：V3D身份、复位、电源/时钟、共享IRQ106、单级4MiB页表MMU、L2T/slice失效与回写、BIN/RENDER/TFU/CSD队列及可执行诊断均已实现；RPiVid已加入资源校验、只读ICTRL/VERSION探测、显式HEVC clock11 claim/开启/漂移/恢复事务、独占IRQ130（先屏蔽/W1C清owned，再启用active输出和GIC；ISR回读清除，stop先关GIC）、白名单命令FIFO（64字节补零/clean）、phase-1启动控制（DMA预检→PU/系数/CFNUM→最后CFBASE，按新active1代次轮询；CFBASE后故障保留busy）、I/P/B CABAC概率初始化（39字+PROB_BACKUP，批量原子追加）、位流FIFO（直接/bounce、BFBASE/BFNUM/STOP/start四条原子命令）、严格基线SPS/显式、预测型与长期参考解析及描述符bit4、关联SPS的PPS/tile网格解析及I/P/B-slice头部解析（B含L1/双向权重/collocated列表；P/B固定宽度参考列表重排）、DPB槽位/POC/RPS/L0/L1/collocated管理及P/B参考列表临时列表到最终槽列表映射、epoch/POC显示重排与流末flush及P-slice 68条/B-slice 76条phase-1规划、16槽参考phase-2映射、1..16表面DMA池及DPB绑定runner的IDR→P/B门控提交与槽级失效、双表面IDR→P及三表面IDR→P→B专用诊断镜像（已构建未运行）、60条基线/最多17行WPP/多slice行对齐/dependent WPP/平面tile及tile多slice/dependent tile网格动态命令的可执行phase-1 IDR作业、80写phase-2输出控制、六区DMA工作区、phase1→phase2完整作业状态机、真实x265 IDR/P切片码流夹具及看门狗保护的专用真机解码诊断镜像（尚未运行）。主机ASan/UBSan、55份V3D及230份RPiVid反向控制、完整媒体/GPU回归、配置隔离、默认真机/QEMU与专用ARM64镜像通过；WPP/多slice/dependent WPP/tile/tile多slice夹具规划100/152/136/84/240条，真实x265双帧流解析POC、切片内RPS、temporal MVP、collocated及加权预测头；预测作业现已支持首个独立P/B slice的平面tile或无冲突WPP：在动态DPB参考/权重消息header之后插入缩放写，再按tile边界或WPP行暂停执行几何命令；计数与追加要求精确entry_points；当时仅支持单slice，后续阶段已扩展独立多slice，dependent仍拒绝。P 2×2 partial-width tile+缩放1102条、B 2×2 tile 100条、P 4×2 CTB WPP 78条布局通过，完整媒体ASan/UBSan回归、新反向控制及875源/304符号ARM64 B诊断镜像通过且零未解析符号；尚无真机P/B tiled/WPP码流或像素验收，`hardware_verified=false`。新增多slice预测picture API及`dpb_prepare_slice`/runner prepare：1..17个同类型独立P/B切片支持WPP或平面tile，每片独立生成参考/权重/过滤消息，首片写一次缩放，后续执行既有行暂停/tile步进；追加前要求整帧DPB槽/POC/RPS/参考面一致，当时仅支持独立预测切片，dependent由后续阶段扩展。真实x265 WPP双slice P168/缩放1184、B164及2×2 tile P152条通过，runner核对168命令与80写phase2；完整媒体回归、5项反向控制及875源/321符号ARM64 B诊断镜像通过且零未解析符号；尚无真机多slice预测输出验收，`hardware_verified=false`。新增P/B dependent预测支持：PPS启用的dependent段继承最近独立片的几何、参考消息和QP，WPP限定单CTB行并仅发PROB_RELOAD，tile限定同tile且省略概率/QP/BEGINTILEEND；DPB仍只为独立片解析并核对整帧一致性。四切片WPP链168条、tile依赖/独立混合178条及runner 168/80写通过，新增3项dependent反向控制，完整媒体回归及875源/321符号ARM64 B诊断镜像通过且零未解析符号；尚无真机dependent预测/像素验收，`hardware_verified=false`。真机部分验证：`--rpivid-decode-test`在Pi 4B通过`RPIVIDDECODETEST PASS error=0 decoded=1 verified=1 restored=1 watchdog=1/0 luma=4096/4096 chroma=2048/2048 commands=60/60 irq=1/1 recovery_error=0`，确认64×64 x265 IDR真实作业、两路完成中断、全部Y/C样本、看门狗停止与原SD/CRC恢复；dependent/tile/P/B真机执行、任意HEVC码流、参考帧像素与渲染仍待验收。尚无真机V3D/RPiVid帧输出、P/B硬件输出、图形ABI/调度，`hardware_verified=false`。 | 受控overlay、真实V3D/RPiVid、参考帧管理、图形ABI与媒体解码栈 |
| 18 | CSI、DSI | 进行中：运行时 DTB 可校验 CSI/摄像头 overlay，Unicam 轮询核心/平台事务/原生 controller 已组合配置恢复、缓存、电源域、VPU/CAM clock 与 MMIO。真实摄像头 probe 可核验 expgpio 主供电、初始化 I²C0mux+BSC/pin/clock、读取 ID 并配置固定 2-lane RAW10 模式，配置前快照/失败逆序回滚、OV复位延迟。联合 capture 按模式生成 Unicam 参数并连接1..8帧固定工作区缓冲池，接收器/传感器流按序启停，成功帧进入 READY FIFO，失败帧保留到硬件恢复。新增同步捕获字符设备、Pi 4B绑定和完整服务：单打开O_RDONLY、IDLE/READING/DRAINED/FAULT、短读保持USER帧、有限轮询、逐帧停止后发布及可重试恢复；服务在供电前校验CSI索引/对齐并分配32位恒等DMA工作区，随后注册/dev/camera0，关闭/恢复仅在硬件清理后释放。新增默认关闭`--camera-boot`专用flat镜像，在PM/固件初始化后自动匹配CSI并注册节点但不自动stream，脚本拒绝QEMU；875单元镜像零未解析、board调用链和默认隔离通过。新增默认关闭的通用与Pi 4B Unicam独占GIC IRQ层：校验IRQ134/135、保留ICTL行计数、先掩码清owned状态再开GIC、ISR只核销观察位，健康停用恢复core编程值、故障恢复只quiesce/detach。新增非轮询complete_frame及IRQ帧桥：单次STA/IBWP验证、after-DMA后发布、仅在FE/IBOB事件后取帧，支持EAGAIN/超时/故障传播。新增双缓冲持续流队列：固定池区分当前CAPTURE与下一QUEUED，FS预装下一DMA目标、FE完成并晋升，无FREE用dummy，合并事件FE优先并支持完整故障/abort。持续流已接入Pi 4B绑定和服务：工作区追加dummy，首次read启动receiver→IRQ/双缓冲→sensor，后续read复用运行中队列，release保持active，close先IRQ后硬件并排空READY，恢复重建完整链。17个CSI/DSI专项测试输出310场景、86份反向控制通过；持续绑定现由ISR核销后仅排队HPWORK，下半部在任务上下文服务FS/FE并发布READY，字符设备提供VFS poll和按原100ms预算换算tick的有界信号量读取唤醒；工作执行期间保留排队标志并以中断临界区原子排空，关闭/恢复先解绑通知再同步取消，保留真实故障。`BCM2835_UNICAM_STREAM`选择`SCHED_HPWORK`，`--camera-boot`显式组合`SCHED_WORKQUEUE`，修复实际ARM64链接遗漏工作队列的问题；专用镜像和强制12 API ELF零未解析，默认镜像无摄像头服务或Unicam流符号。字符层另支持只读`PROT_READ|MAP_SHARED`整帧`mmap`：映射固定同一USER帧，描述符可先关闭而帧保留到`munmap`，映射期间拒绝读/重开/注销，登记失败回滚、释放失败保留FAULT；flat空间不提供真实只读页保护。17组主机测试输出311场景、92份反向控制。仍无完整V4L2，真机运行、真实heap/DMA换页、GIC连续帧、物理显示与摄像头像素验收仍待完成，`hardware_verified=false`。新增默认关闭的BCM2711_DSI核心：DSI0/DSI1映射、ID、格式/lane divider、完整D-PHY CLT/DLT预检、AFE/PHY/DISP0/1逐写回读和故障清理，4份反向控制与强制7 API ARM64 ELF通过；DCS现支持short write0/1、long write与1/2字节短读，按命令/pixel FIFO拆分长payload，核对variant完成/错误位和响应VD/DT/ECC；失败清理TX/FIFO，8份反向控制及强制9 API ARM64 ELF通过。PLLD_DSI0/1通道时钟现可保存/恢复1..256整数分频、要求通道关闭并核对共享PLLD漂移，父PLL不调频；新增4反向控制、完整clock回归及ARM64强制5 API ELF通过。新增RASPI4B_DSI_NATIVE精确绑定活动DSI0/1资源、白名单MMIO、只读ID和注入延迟，DSI1的0x8c一后置ID只读特例显式限定；4反向控制、完整video回归及ARM64专用配置通过。CPRMAN三钟事务将PLLD DSI通道与escape(PLLD_PER分频)/pixel(DSI byte mux)组合，要求CM原本关闭，失败逆序回滚，释放先验漂移并恢复CM；8份PLLD反向控制、完整clock回归及强制四API ARM64 ELF通过。新增默认关闭的`RASPI4B_DSI`把电源域17/18、三钟、native MMIO和通用DSI/DCS组成显式会话：start按电源→三钟→ID→可选视频顺序，失败保留所有权，stop逆序恢复，recover仅向前清理；7份provider反向控制、完整video回归、864对象ARM64镜像及强制28 API ELF通过。新增默认关闭的`BCM2711_DSI_PANEL`执行调用者DCS表与注入供电/复位/背光回调：启动按供稳→reset→init→背光，停止发off表后reset/断电，recover仅向前清侧带而不重放；7份panel反向控制、完整video回归、865对象ARM64镜像及强制33 API ELF通过。新增`BCM2711_DSI_IRQ`/`RASPI4B_DSI_IRQ`独占错误中断：固定DSI0/1错误与FIFO掩码，arm按屏蔽/clear/INT_EN读回/开放GIC，armed拒绝DCS和核心停机恢复，ISR只清拥有位并关闭GIC，recover仅解除owner；11份反向控制、867对象ARM64镜像及强制49 API ELF通过。新增`RASPI4B_DSI_PANEL`组合视频、面板侧带/DCS表与可选IRQ：start视频→面板→IRQ，stop逆序，recover按IRQ→无命令侧带→DSI前进且支持下游失败重试；8份反向控制、868对象ARM64及强制54 API ELF通过。新增`RASPI4B_DSI_PANEL_RESOURCES`只读匹配活动面板compatible、DSI endpoint与可选backlight节点，严格解析reset/enable-gpios的唯一BCM GPIO、2..27 pin、极性和冲突；21场景、7反向控制、869对象ARM64及强制55 API ELF通过。新增`RASPI4B_DSI_PANEL_GPIO`以单pinctrl lease管理reset/enable，要求调用者断言原始latch，按极性预装安全电平、逐脚输出并先restore后release；7反向控制、873对象ARM64及强制63 API ELF通过。新增`RASPI4B_DSI_DISPLAY`从DTB组合DSI/IRQ/lifecycle/pinctrl：init无硬件，start先GPIO再video/panel/IRQ，stop逆向并最后restore，recover只续未完成层；7反向控制、874对象ARM64及强制68 API ELF通过。backlight phandle现严格解析pwm-backlight/PWM实例/channel/纳秒周期/极性，新增适配器以显式PWM session实现满亮/零占空、原快照恢复和fault恢复；28场景、7反向控制、882对象ARM64及强制75 API ELF通过；背光已接入RASPI4B_DSI_DISPLAY，start按GPIO→PWM→panel/IRQ，stop按panel→PWM release→GPIO，recover分段继续，display反向控制增至11份，强制76 API ELF通过。尚无真实PWM波形/亮度、自动命令表、真实GPIO电气/panel表/响应、TE或HVS/KMS。 | 固件、媒体与显示管线、外设 |
| 19 | 状态灯、EEPROM、USB-C 电源与可选 PoE | 进行中：ACT/PWR LED 和 SD 稳压器的只读 DTB 描述与真机状态检查通过；新增默认关闭的 RASPI4B_LED_CONTROL 显式控制会话，要求两灯已处于安全输出状态，快照原逻辑状态、写入回读核对、关闭恢复并在失败时保留会话，6 份反向控制与 ARM64 强制四 API ELF 通过，普通镜像无 LED 控制入口/调用。新增默认关闭的 RASPI4B_LED_CLI 提供 `leds status|open|restore|act/pwr on|off`，6 份命令反向控制及 ARM64 实际镜像通过；仅调用命令时写灯。新增默认关闭 RPI_OTP/RASPI4B_OTP_RESOURCES/RASPI4B_OTP，只读解析运行时 DTB 的 otp/customer/private 三块并经 mailbox 分块读取，7 份反向控制与 ARM64 强制四 API ELF 通过，普通镜像无 OTP 入口；未开放 OTP 写。新增 RASPI4B_OTP_CLI 的 `otp open|status|close|probe`，只报告字节/非零计数并擦除缓冲，6 份反向控制及 ARM64 实际镜像通过。新增`--led-cli`真机flat镜像，组合firmware与LED控制会话，只注册显式`leds`命令且启动不写灯，固件/LED shell回归通过；新增`--otp-cli`真机flat镜像，组合mailbox/OTP runtime与只读探测，启动不访问OTP且不开放写入，OTP core/resources/shell回归通过；两ARM64镜像分别846/841编译单元且零未解析符号，QEMU/SMP拒绝，尚无真机LED电平/恢复或OTP读取/熔丝布局验收，`hardware_verified=false`。LED/OTP 真机写入与读取、EEPROM 更新、电源和 PoE 尚未验收。 | 板卡修订、配件、固件接口 |
| 20 | 多核、MMU、GIC、PMU 和定时器 | 真机部分验证：默认仍为单核 CLI；可选四核 spin-table 构建、QEMU `--smp-test` 四核调度/20 ms 定时唤醒/80,000 次自旋锁/四个 GIC SGI 与重启复验通过。新增 `ARM64_PMU` 周期、单事件和最多31槽位分组会话，保存/恢复 PMCR、计数/中断使能、槽位类型/计数、选择与溢出；整组可有限重装并重复确认溢出，ISR 关闭整组请求、只清命中位并区分挂起/观察/中断次数。新增 `RASPI4B_PMU_IRQ` 独占绑定/路由 GIC SPI48–51，错误屏蔽并保留FAULT。主机和单核/SMP适配器故障模型、十八份反向控制及ARM64构建通过；QEMU单核/四核取得周期、单事件、双槽位计数并完成两次有限重装中断处理，但QEMU把PMU线接PPI7，故明确报告`gic_injected=2/8`，不验证DTB SPI直连。尚无真机四核/周期精度/真实PMU溢出线/长期行为、无限采样、过滤器、EL0、GIC压力、内存压力或保护模式验收。 | 启动协议、内存布局 |

显示补充（2026-12-23）：已新增默认关闭的`BCM2711_HVS`单通道HVS5扫描
核心，支持线性全屏XRGB8888/ARGB8888、COB分区、8字平面DList、写后回读、
enable-last、健康快照还原和失败恢复；完整video回归、10份反向控制、Clean
ARM64 845步构建及强制6 API ELF通过。它尚未绑定板级HVS资源、clock/power、
HVS IRQ或PixelValve，也没有真机像素验收；第18项、HDMI/显示和全部20类硬件
仍保持`hardware_verified=false`，不得把模型或链接通过写成物理显示完成。

HVS资源补充（2026-12-23）：新增默认关闭的`RASPI4B_HVS_RESOURCES`，对当前
Pi 4B DTB的HVS节点只读核对翻译后窗口`0xfe400000/0x8000`、IRQ129、
firmware core clock 4及无电源域所有权，基础DTB disabled节点报告
present/inactive。29场景、9份反向控制、完整video回归、846步ARM64与强制
7 API ELF通过；尚无板级MMIO/core clock事务、PixelValve、HVS IRQ或真机
像素，第18项与全部20类硬件仍未完成。

HVS时钟/MMIO补充（2026-12-23）：`RASPI4B_HVS`已把active资源、独占firmware
core clock状态会话和HVS5核心连接为显式事务；start在claim前验证framebuffer，
clock启用先于所有HVS写，stop按HVS→clock还原，直接MMIO只有控制寄存器与
DList白名单。9份反向控制、完整video回归、Clean ARM64 857步及强制14 API
ELF通过。core clock暂不能与Unicam共享持有；尚无HVS IRQ、PixelValve、KMS、
帧缓冲分配或真机像素，全部20类硬件仍未完成。

USB 后续依赖补充：已实现仅针对匹配事件的 EP0 STALL 显式恢复，
Reset/Stopped→最近 HS TT 双向清理→Set TR Dequeue→完整地址/DCS/
Stopped 校验后才重建 ring 和归还失败 span；119 次成功会话、
15470 次恢复后 control/10010 个 bulk TD、336 个阶段故障、27 个
拒绝及 26 份反向控制通过，两种 ARM64 镜像链接通过。没有新增
BSP 调用、类驱动或真机证据。BOT reset recovery 所需的 host
停止阶段现已增加 `xhci_bulk_quiesce`：只确认停止、保留原 ring/
失败 span，禁止新 transfer。289 个配对会话、37570 个恢复后 TD、
467 个阶段故障、19 个拒绝、19 份反向控制与两种 ARM64 链接通过；
延迟 DMA 及两管停止→class reset→IN clear→OUT clear 组合模型
通过。此后增加生产 BOT 传输类，直接使用实际 xHCI 和配置解析：
GET_MAX_LUN/匹配 EP0 恢复后回退、CBW/data/CSW、data STALL 清管、
一次 CSW 重取和显式双管停止→class reset→IN/OUT 恢复。1035 个
正常/十三种关系场景、532 个故障、61 个拒绝及 29 份反向控制通过；
两种 ARM64 库/正常镜像与独立保留 BOT API 的 ELF 链接通过。未知
IN STALL 前缀返回 ENODATA，不暴露未知数据、不重放 CBW/data。
后续增加公共只读 SCSI 及实际 MSC/BOT 适配：INQUIRY/TUR/
CAPACITY10/16、READ10/16、有界 CPU staging、一次 REQUEST SENSE，
整请求预检、完整 chunk 发布、ready/generation 与显式 reprobe。
通用模型 1426 个场景、实际 SCSI/MSC/BOT/xHCI 的 117 个场景和
719 条命令链、24 份编译成功的反向控制通过。完整 USB suite、
两种 ARM64 库/镜像及独立 API ELF 链接通过。正常 BSP 仍未提取
SCSI/MSC/BOT 对象。随后增加默认关闭的只读 block/VFS 适配，
四组 ABI/pseudofs 各 83 个场景、两个 ABI 各 30 个实际 USB 组合
会话（145/185 条 wire 命令）、19 份双 ABI 反向控制和四种配置
拒绝通过；两个隔离 ARM64 ABI 构建及独立保留 11 API 的 ELF
链接通过。实际 BSP 常驻 controller owner 已接入根/Hub 诊断，
270 个锁场景、两个 ABI 的实际 owner/block/SCSI 组合和 12 份编译
成功的反向控制通过；两种正常 ARM64 ELF 实际链接 owner。存储
诊断入口及节点绑定尚未实现；
offline、EBUSY 已 unlink 和旧 inode tombstone 已建模，不代表
热插拔可用。BSP/新增真机验收仍未完成，USB 存储可用性未宣称通过，
完整 20 类范围保持。随后增加默认关闭的 BSP 只读存储会话 helper，
显式目标及供电额度、私有 RAM 首末块重复比较/独立 CRC 和 slot/Halt
后退役；144个实际组合会话/750命令、4242个 DMA 边界、18份编译成功
反向控制及六种非法配置拒绝通过。ARM64 库/正常 ELF 和独立保留 helper
API 的 ELF 链接通过；正常 ELF 未提取 helper，未生成专用镜像、未上板。
该 helper 阶段尚无诊断入口、端口/watchdog 编排、节点和真机验收。

最新阶段（2026-12-18）：显式存储启动入口和端口/watchdog 编排已实现，
不再先跑广泛端口枚举。八字段选择器无默认目标/供电授权，两个 PCIe
检查成功才调用真实 BSP。只操作指定 root 和已识别板载 single-TT Hub
的指定 child，按 child close→选定端口 disable/逻辑电源核对→root
close/PP核对→Halt→helper retire→停 watchdog 清理；失败保留故障
直到外部复位。173个实际全链组合场景/280命令、54个实际启动入口
场景、87个单根电源场景、18份编译成功反向控制和非法配置拒绝通过。
完整 USB suite 通过，CRC/仅重复读取两种专用 ARM64 ELF 实际提取
helper/SCSI/MSC/BOT，原 root/Hub 镜像重建通过，既有 RWX 告警仍在。
**未上板、未注册块节点，重复一致不能充当独立介质 CRC 验收。**
物理恢复仍须原 SD/CRC→WLAN 两轮启停→只读 pinctrl/core→USB RAM；
其余19类及上表中的 USB 缺项全部保留，不把该诊断当成全硬件支持完成。

后续阶段（2026-12-18）：公共 xHCI 新增 USB2 LS/FS/HS interrupt
IN/OUT 的异步 submit/poll，NAK 不超时、不归还 DMA；每 endpoint
一个 TD、跨 endpoint/slot 同时 pending。同步 command/control/bulk
分发完成到原对象，cached 完成到 poll 才归还；有界 poll/等待、
坏事件隔离及失败 close/Halt 保留。85会话、132个context、5135次
TD提交/5116份报告、52故障、38预检拒绝和26份编译成功反向控制、
完整USB/storage/GENET模型及四种ARM64镜像重建通过，两个独立ELF
显式保留全部三个API。仍无periodic的BSP调用、独立取消/恢复、
HID协议/报告/输入节点或指定键盘真机证据；xHC IRQ也未由此接入。
原物理恢复顺序及全部20类硬件范围保持，不能将这次记为键盘或
USB全硬件支持完成。

随后新增显式 `xhci_interrupt_cancel`：健康 TD、缓存成功完成和空队列
经 Stop/FSE/Stopped→Set Dequeue/64位指针与DCS读回后才退役数据，
不发布部分报告、不重放、不Drop/Add或改USB2 DATA toggle；硬件保持
Stopped 等待新提交。394成功会话/25090个取消后的TD、312阶段故障、
29份编译成功反向控制、完整USB suite及四种ARM64镜像重建通过，
两个独立ELF显式保留四个API。输出EP State滞后、正常完成/FSE竞态、
Link/cycle和失败关闭/Halt均有模型。仍无periodic的错误恢复、BSP/
HID调用或新真机证据，全部20类硬件范围及恢复顺序不变。

该清单覆盖板载功能及接口类别，不承诺兼容所有外接 USB 设备、HAT、
摄像头或显示器。每个新驱动必须记录上游版本和许可、默认配置、
资源边界、错误处理、真机环境和验收结果。

最新公共核心阶段（2026-12-18）：`xhci_interrupt_clear_stall` 仅接受
当前TD的匹配STALL，可从cached或已poll的错误显式恢复。先Reset(TSP0)
并核对Stopped，再USB CLEAR_HALT/两零字节GET_STATUS，最后Set Dequeue
及完整64位输出指针/DCS/保留位/Stopped核对后才清ring、invalidate IN
并退役数据。硬件保持Stopped等待显式新submit，USB2 DATA0同步，周期
带宽与配置保持；不TT clear、不Drop/Add、不发布失败前缀或重放。
84会话及84次同对象再次恢复、5544个新TD、576阶段故障、26预检拒绝、
36份编译成功反向控制、完整USB suite、四种ARM64镜像和两个独立五API
ELF链接通过。没有BSP/HID调用、设备节点或新增真机证据。下一步接HID
配置/boot协议/报告/输入队列和BSP生命周期；原物理恢复顺序及全部20类
硬件范围继续保留，不把公共恢复API通过当成键盘或全硬件支持完成。

后续公共类阶段（2026-12-18）：配置选择器增加USB2 LS/FS/HS、显式接口/
协议、boot keyboard/mouse alt0、IN及可选OUT，完整walk/HID元数据/周期
约束验证和两次准确GET_DESCRIPTOR；7727有效、219拒绝、372读取故障及
40000畸形输入通过。`usb_hid_boot` 显式SET/GET_PROTOCOL，键盘SET/GET_IDLE，
独立DMA/CPU staging、32事件原子队列、rollover保持、鼠标相对位移和LED
控制；健康取消/匹配STALL恢复后排入松键，slot/Halt后读完释放事件才退役。
222实际类/config/xHCI组合会话、1579报告、3116已读事件、150控制故障、
32传输/取消恢复故障、28预检和72关闭/移除场景通过。49份错误实现全部
编译后被拒绝，完整USB suite、四种ARM64镜像和两个独立保留9类/2配置/
5 interrupt API的ELF链接通过。没有BSP调用、OS输入节点/布局/控制台、
键鼠真机或IRQ/热插拔证据；原SD/CRC→WLAN两轮→只读pinctrl/core→
指定USB RAM/独立CRC恢复顺序及全部20类硬件范围继续保留。

最新板级阶段（2026-12-18）：默认关闭的 `RASPI4B_USB_HID_SESSION` 构建
常驻helper，要求共享owner已持有和显式八字段目标/供电额度。全DMA窗口
预检、身份/配置读取、先open IN后配置/boot bind；显式submit/poll/read、
LED、取消/STALL恢复和关闭后排空/松键/退役接到公共类。132组合会话、
71启动/选择/传输故障、25预检、180已读事件、18份编译成功反向控制、
六种非法配置拒绝和完整USB suite通过。两个ARM64配置的独立ELF显式
保留11板级API并链接真实类/xHCI，未定义符号为空；正常ELF仍未提取helper，
既有RWX告警保留。无启动/端口/watchdog入口、worker、OS输入节点或真机
键鼠证据；串口仅被动读取、0字节，未发送/加载镜像/操作SD或U-Boot环境。
全硬件目标及原物理恢复顺序继续保持，下一步是显式板级入口与输入适配。

最新板级阶段（2026-12-19）：`--usb-hid-test` 要求八字段显式目标/供电和
`--usb-hid-expect COUNT,CRC,TIMEOUT_MS`，默认关闭；两项PCIe检查成功才
操作指定root或板载2109:3431 single-TT Hub的指定child，不先广泛枚举。
从实际boot报告得到1..32个事件，以固定八字节编码计算独立CRC32，在
1..5000ms同一绝对期限内验证；NAK/空报告/错误事件不能PASS，末份报告
超量拒绝。复用存储的共享owner、端口/watchdog及close→逻辑电源核对→
Halt→排空旧输入→合成并排空松键→retire生命周期，清理不确定时保留故障
和看门狗。合成释放单列released，不计入期望输入CRC。
202个实际BSP/helper/Hub/class/xHCI组合场景、54个实际shell入口场景、
25份编译成功反向控制（24份断言拒绝、1份超时拒绝）、完整USB suite、
配置隔离以及root/Hub/storage/键盘/鼠标五种ARM64正常库、ELF和镜像通过。
HID正常ELF已提取实际入口和helper/class/interrupt；1234:5678仅为构建
夹具，不是物理目标授权。仍无OS输入节点、常驻worker、布局/控制台或
键鼠真机证据，未上板。全部20类硬件范围和原物理恢复次序继续保持。

后续输入依赖阶段（2026-12-19）：补齐项目缺失的keyboard/mouse字符上层，
参考Apache NuttX固定版本接口并重做引用/注销与队列生命周期。默认关闭的
`INPUT_EVENT_DEV` / `USB_HID_INPUT` 支持每open完整事件队列、阻塞/非阻塞/
poll、全读者原子背压、HUP后排空和旧inode安全退役；新增可返回错误的投递/
鼠标注销API，失败close/namespace/解锁保留故障。转换明确采用US level-one
X11 keysym及有符号相对鼠标，HID与旧kbd_codec数值不混用。两种wheel ABI
各256键码预期、100轮双阻塞读者竞态、1000轮回绕/16读者/255容量通过；
17份编译成功反向控制、完整USB/config suite和两个ARM64正常库/ELF/镜像、
两个独立保留12 API的ELF通过。正常BSP仍未调用输入API，无节点绑定/worker、
布局/控制台、QEMU内核运行或新真机证据。下一步接板级常驻worker及待投递/
释放/节点注销顺序。完整20类目标和物理恢复次序保持，未把这一步标作完成。


最新输入worker阶段（2026-12-19）：默认关闭的 `USB_HID_INPUTDEV` 已补显式
键盘或鼠标节点/私有worker、待投递CPU事件、快速启停代数、关闭后旧输入/
合成释放排空及安全注销。两种ABI各200轮启停、42个隔离故障、16种双ABI
编译成功反向控制通过；实际worker/input/helper/owner/class/xHCI组合各18个
LS/FS/HS root/TT会话、4个wire失败、2个close/Halt隔离失败和1087次
owner-free输入加锁检查通过。内部控制状态与负errno分离，submit EAGAIN
及transport ECANCELED不会自动重试。完整USB/config、两种ARM64配置的
19 API独立ELF和五种相关正常镜像通过。尚无实际BSP常驻启动/端口/电源/
guard绑定；下一步先补USB raw PM watchdog与WLAN `/dev/watchdog0`的
多客户端协调，避免互相停保护。本轮被动串口3秒0字节、0写入，未上板。
完整20类硬件范围和原物理恢复顺序保持，未把这一步标作全硬件支持完成。

最新共享保护阶段（2026-12-19）：默认关闭的 `BCM2835_PM_WDT_GUARD`
已接入实际raw start/keepalive/stop，Pi 4B PCIe bringup和字符设备显式依赖；
16个独立绝对期限取最早值，STOP只撤本调用者，健康驱动不能覆盖故障驱动的
期限。设备每open/dup独立，active close拒绝并保留；raw timeout/restore
不得写入活动或未知reset mode。计时源/MMIO/同步故障锁定，失败STOP按原
最早期限作一次保护性重装；显式reset不被正常调用者延长。故意超时诊断改为
保留原文件到复位发生。USB报告区分guard_released和物理watchdog_stopped。
1600租约周期、raw/file/dup同时存在、19隔离故障、51逐寄存器边界、真实BSP
watchdog诊断、14份编译成功反向控制通过。实际selected-port/owner/helper/
Hub/HID/xHCI/PM组合的24成功会话及失败Halt保留通过；WLAN新旧模式回归、
USB/input/config回归通过。两种ABI、指定storage/键盘/鼠标和WLAN+HID组合
共六种ARM64镜像、两个33 API独立ELF通过，无未定义符号，既有RWX告警保留。
**没有新增真机证据，尚无实际BSP常驻HID worker绑定**；下一步接显式常驻
端口/电源/guard回调及节点生命周期。共享PM硬件损坏时不能保证保护性写入
成功，模型与链接不能代替物理故障恢复。完整20类范围及原SD/CRC→WLAN两轮→
只读pinctrl/core→指定USB RAM/独立介质CRC恢复顺序保持。


最新常驻输入绑定阶段（2026-12-19）：默认关闭的 `RASPI4B_USB_HID_RUNTIME`
提供显式selector、节点路径、队列长度和轮询间隔的CPU-only注册，以及异步
start/stop/statistics/unregister。worker在共享owner内执行两个PCIe门禁，
只打开指定root/Hub child，保留端口/电源/DMA和本调用者guard，直到Halt、
旧输入/合成松键排空和helper退役完成。PCIe公共诊断同样取得owner并检查
准入，避免输入仍在排空时重新初始化控制器。所有OS输入调用都在owner外。
两种ABI各24个root/Hub、LS/FS/HS、初始供电/键鼠会话、4次同板重复启停、
29个隔离故障及874次owner-free加锁检查通过；15种错误变体在两种ABI编译后
均被拒绝，两个51 API ELF及八种ARM64镜像链接通过。覆盖guard启动/停止写入丢失、
全部租约占用、到期peer、失败Halt不能被健康peer掩盖，以及busy打开不能
读取/关闭/退役其他helper的输入。旧reader注销后按原契约ENODEV，关闭前
不能复用lower。证据和构建结果见硬件指南本阶段。
**尚无CLI/boot入口、默认物理目标/节点/供电或新增真机证据。** 下一步接
显式启动/控制入口与端到端验收，再执行原SD/CRC→WLAN两轮→只读pinctrl/
core→指定USB RAM/独立介质CRC恢复顺序。完整20类目标全部保留。


后续显式控制阶段（2026-12-19）：`--usb-hid-runtime` 构建正常shell镜像并实际
提取命令/输入worker/驱动；不带默认目标/节点/供电，不自动执行PCIe bringup
或广泛xHCI诊断。`usbhid register/start/stop/status/watch/unregister` 已接入，
register及start请求本身不触USB，硬件由异步worker操作；watch有独立数量/
绝对期限，不自动启停。消费者open为EUCLEAN或close不确定时保留文件并隔离
binding：worker关闭一次，不再续期/退役。两种ABI各24命令全链会话、14个
独立读取故障、真实组合的关闭失败保留、5个boot门禁场景、通用shell完整
循环/扩展帮助/命名冲突测试通过。20种编译成功反向控制、input/USB/config/
shell回归及六种ARM64正常镜像通过，QEMU仅验证普通shell输入。最新模型
两种ABI各1738次owner-free输入加锁检查；没有新增真机证据。下一步恢复原
SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立介质CRC，再验收指定
键鼠与重复启停/失败恢复。全部20类硬件缺项仍保留。

随后推进SPI公共核心（2026-12-19）：从固定Apache NuttX来源适配字节FIFO，
以官方第9章校验模式、TA、64字节FIFO、DONE及分频编码，去掉固定150 MHz和
无界等待。只读接纳静默控制器，显式传输前核对原配置，先确认TA清零才清理/
恢复；失败保留资源，不重试事务。16种错误变体均编译后被断言拒绝，494模型
场景和两个正常ARM64库/ELF/镜像、两个强制四API ELF通过，既有RWX告警保留。
这只是公共核心，没有BSP或真机入口；不启用当前禁用节点或改变排针。5秒被动
串口仍0字节/0写入，物理恢复未确认。下一依赖是normal/AUX资源归属、稳定
时钟和实际pin生命周期、OS master，以及指定外设电气/波形/收发/失败恢复。
原SD/CRC→WLAN两轮→只读pinctrl/core→指定USB RAM/独立CRC→指定键鼠的
验收顺序，以及全部20类范围内缺项继续保持。


SPI生命周期阶段（2026-12-19）：实际resources/master/pinctrl已组合，platform
必须持续持有排他控制器和固定父时钟，部分acquire也必须释放，未知停机/mutex/
pin故障保留必要资源。关闭按master完整detach→当前pin核对/恢复/释放→platform
处理；恢复关闭不重放事务。外层bus及其资源不允许被TX/RX/描述符覆盖。两ABI
各976次跨资源故障注入、906个完整关闭fixture和113个仅隔离后丢弃的模拟OS
场景；17种各双ABI反向控制、完整SPI/I²C/GPIO回归、配置和两种ARM64链接通过。
无实际provider、节点或新真机；普通镜像无SPI入口。下一步推进可验证的持续
clock/controller/pin保证、显式客户端和指定外设波形/恢复。原SD恢复顺序及
全部20类硬件范围和缺项保持，不把模型/构建当真机支持完成。


SPI父频率范围阶段（2026-12-19）：core/master/BSP新增显式initialize_ceiling，
持续上界与固定父频率分开准入和报告，actual=0、frequency_is_ceiling=true，
请求期限不随慢时钟延长。独立模型每SCLK半周期改变父频率，并检查跨组期限、
恢复关闭和三层契约传递。1032 core、972/980 master、两ABI各1952次生命周期
故障、11种各双ABI反向控制和两种ARM64七API ELF通过。每ABI226个模拟OS仅
隔离后丢弃，未计恢复。实际provider必须另行证明持续上界、无毛刺及指定外设
时序容忍；固件观测不授予契约，没有新增真机/节点，全部20类缺项继续推进。

CSI/DSI只读资源阶段（2026-12-23）：新增默认关闭的
`RASPI4B_CSI_DSI_RESOURCES`。解析器只读取当前运行时 DTB，要求 Pi 4B board、
活动 simple-bus `/soc` 和四控制器精确路径；CSI 共用 compatible 时只接受两个
登记路径，重复/错位拒绝。活动节点逐项核对 MMIO、GIC IRQ、CPRMAN/固件
时钟、PM power domain、时钟名称与 provider cell；endpoint 必须走允许的
一跳 graph 且双方 remote-endpoint 互指，data-lanes 为 1..4 的唯一递增列表，
CSI1 保持双 lane 上限。基础 DTB 四节点仍为 present/inactive；50 个
ASan/UBSan 场景、真实基础 DTB、专用 ARM64 835 单元构建及强制解析 API ELF
零未解析符号通过，普通镜像不含该符号。没有 MMIO/IRQ/clock/power lease、
控制器寄存器、DMA、摄像头或显示协议、node、boot/shell 入口或真机视频验收，
`hardware_verified=false`；第 18 项仍不视为完成。

Unicam捕获核心阶段（2026-12-23）：新增默认关闭的`BCM2835_UNICAM`。该核心
以注入MMIO回调初始化时只快照21项配置寄存器与独立密码lane gate，要求控制器
空闲；start核对32字节对齐的32位DMA窗口、stride、1..控制器lane上限、CSI-2
data type、unpack/pack和地址/长度溢出，只开启事务lane gate，配置lane、模拟、
接收、打包、ID、DMA、stride/状态后逐项回读。wait有界轮询，区分溢出和线路/
包错误，验证IBWP落在缓冲内，只清观察到的状态，失败不发布结果。stop先核对
漂移，再确保gate可用、停lane/output，保持gate写回原配置并最后恢复原gate；
任何写入前/后不确定都保留FAULT和所有权，recover_close可显式重试。

主机97个ASan/UBSan场景覆盖1..4 lane、非连续/连续clock、CSI0/CSI1 lane上限、
模式/窗口边界、超时/状态错误、IBWP越界、起点漂移、MMIO读错，以及30次start
和stop每个写位置的应用/未应用两种失败，5份错误源码突变均编译成功后拒绝。
专用ARM64配置835个对象，普通`libdrivers.a`/镜像无Unicam符号，强制七API ELF
零未解析符号；ELF/raw SHA-256为
`1543032486c04052a4d226a51352e5e5e888d2275a3662d20c4f624c57304f74` /
`9c0cf43773a5915b55ea354314af57df0cd73c0dfece1a4c39f582fbf3565058`。
尚无实际VPU/CSI连续频率和PM provider、pinctrl、DMA缓冲/cache失效、传感器
寄存器、GIC、V4L2/节点或真机帧验收，`hardware_verified=false`。

Unicam平台事务层阶段（2026-12-23）：新增默认关闭的`BCM2835_UNICAM_DEVICE`。
初始化只保存经校验的坐标/回调和CPU/DMA描述，不触平台或MMIO；start先完成
config/CPU/32位DMA窗口准入，再调用prepare、before_dma、core initialize/start。
任何失败均按core→platform逆序尝试恢复，若prepare或清理失败则保留所有权和
FAULT供recover_close；wait仅在core完成后调用after_dma成功才发布frame。stop
先健康停止core，再用非恢复模式释放平台，最后清空core对象；故障/漂移保留，
恢复路径显式使用core recover和平台recover release。主机18个ASan/UBSan场景、
3份错误源码突变拒绝、专用ARM64 836对象及强制14API ELF零未解析通过，普通
库/镜像零Unicam符号；ELF/raw SHA-256为
`e04b4652040d57982aa1427f74a1034dfdd9e7d402d825f7e1270348243c4fd4` /
`2e4d41364beb5a5d32545f6bb71cc0ef4821015f27a2ff30f7ca557f5c6c288c`。
该层不带默认provider，尚无实际PM/固件VPU/CPRMAN时钟/缓存/传感器/节点/真机
帧验收，`hardware_verified=false`。

Pi 4B Unicam原生与控制器阶段（2026-12-23）：`RASPI4B_UNICAM_NATIVE`只接纳
运行时活动CSI0/1资源，向核心提供精确白名单getreg32/putreg32与密码gate访问，
IBWP只读，全1读拒绝，每次写有DSB；DMA前后核对CPU/32位窗口并失效缓存。25个
主机场景、3份错误源码突变拒绝。`RASPI4B_UNICAM`按显式CSI索引绑定，不等价
于boot启动：start先初始化单域固件power session、持有VPU clock4、按需开启、
核对实测不低于250MHz，再从振荡器独占CAM0/1且不超过100MHz；stop按CAM→VPU→
电源逆序恢复。CPRMAN自动恢复失败后仍retained的lease会由控制器追踪并在显式
recover中归还。15个控制器场景覆盖顺序、部分失败和恢复，3份源码突变拒绝。
完整ARM64配置855对象，强制ELF保留25个Unicam符号且零未解析，默认库/镜像零
Unicam符号；ELF/raw SHA-256为
`c58477752be14ad3f40f15e63184c6f73719c3c83160372d18454eaa362934af` /
`09e65c8cc5f17d5d02ba3de5632e660321312f95c3bd45c775175b6f8049521e`。
尚无真实overlay/传感器寄存器流、GIC/DMA队列、节点、DSI/KMS或物理帧验收，
`hardware_verified=false`。

摄像头联合采集阶段（2026-12-23）：新增默认关闭`RASPI4B_CAMERA_CAPTURE`，只绑定
已识别/已配置/standby的camera probe与空闲Unicam。start从固定模式生成精确窗口、
stride、2-lane RAW10、unpack/pack与非连续时钟配置，先启动Unicam再stream on；
sensor启动失败立即停接收器并保留FAULT。wait委托有界轮询并传播底层fault；stop
严格先sensor standby再停receiver；recover先确保传感器standby，再recover/close
Unicam。主机9场景和3份源码突变拒绝通过；完整ARM64联合配置873对象，强制
probe/capture ELF带入45个probe/capture/sensor/Unicam符号且零未解析，ELF/raw
SHA-256为`3df8cc3240067e85ad82139c3d411925401f3861c1524b5c3095d20213afa758` /
`7a748cce0896b69bb31a227468b6be3a232b579d8a02fb572b5cfd69c6bc1190`。尚无
字符节点、CSI DMA队列或真机stream/像素验收，`hardware_verified=false`。

摄像头缓冲池阶段（2026-12-23）：新增默认关闭`BCM2835_CAMERA_BUFFER_POOL`，
不动态分配地分段1..8个32字节对齐CPU/DMA工作区帧，校验官方模式、范围/对齐/
溢出，维护单CAPTURE、READY FIFO、USER释放、generation回绕跳过0及健康close
所有权门禁。联合capture新增start_pool：wait成功自动将CAPTURE转为READY并清
wrapper归属；start失败保留CAPTURE供恢复，stop/恢复仅在接收器关闭后abort。
主机271个CSI/DSI场景、30份反向控制通过；完整ARM64配置874对象，强制ELF带入
53个probe/capture/缓冲/传感器/Unicam符号且零未解析，ELF/raw SHA-256为
`5466e633bafa8701abd13fb795caa1829b6135cd16dbb317d5d811568157b160` /
`ef9380d052702fad8b90778bcdf26575bfd51131c880fc08322354e39344e179`。尚无
字符节点、DMA池/中断队列或真机stream/像素验收，`hardware_verified=false`。

摄像头传感器transport阶段（2026-12-23）：新增默认关闭
`BCM2835_CAMERA_SENSOR`，使用已有`i2c_master_s`接口固定IMX219为0x10、OV5647
为0x36及16位大端寄存器地址，校验100..400kHz频率。identify只读IMX219
0x0000=0x0219或OV5647 0x300a/0x300b=0x56/0x47，不写复位；匹配后才发布ready。
set_stream对0x0100执行读→必要写→回读，重复状态幂等，任何传输或回读歧义保留
FAULT；recover_stream_off显式写standby并回读。主机10个分组场景和2份源码突变
拒绝通过；ARM64专用配置835对象，强制5API ELF零未解析，普通库/镜像零符号，
ELF/raw SHA-256为
`719ba448d108457c349ff14f6af8717c58cad682f9134ae34e07e4d9aa33fecf` /
`c94c6abc668d9a92de0a4b3c602ade7609233e65e83d086e5828dfea1251474b`。
仍未实现具体regulator/XCLK/reset GPIO归属、完整IMX219/OV5647模式表、实际I2C
总线绑定或真机芯片/stream/像素验收，`hardware_verified=false`。

摄像头运行时overlay资源阶段（2026-12-23）：`RASPI4B_CAMERA_SENSOR_RESOURCES`
在不访问硬件的前提下优先识别唯一活动IMX219/OV5647；全部禁用或缺失时仅报告
present/inactive，不要求provider完整。活动节点须位于i2c0mux通道0/1，0x10/
0x36地址、24/25MHz唯一fixed-clock与可选xclk名一致；三项supply提供者均为活动
fixed regulator，主供电机电GPIO必须指向唯一firmware expgpio、line<8、active-
high和enable-active-high。再结合活动CSI0/1资源沿endpoint祖先链确认连接关系，
多活动摄像头、断链、错时钟/电源/GPIO/provider均原子拒绝。18个ASan/UBSan场景
和3份错误源码突变通过，专用ARM64配置837对象、强制解析API ELF零未解析，
默认库/镜像无资源符号。仍未执行GPIO上电、实际I²C绑定、模式表、CSI DMA/节点
或真机摄像头验收，`hardware_verified=false`。

摄像头真实探测阶段（2026-12-23）：新增默认关闭`RASPI4B_CAMERA_PROBE`。探针先从
已验证overlay描述和mailbox取得firmware expgpio坐标，identify核对原电平/配置，
要求output与active-high，按需设置主供电并读回；随后在调用者显式连续VPU范围
下初始化真实I²C0mux通道/BSC/pin/clock，建立传感器transport并只读芯片ID。
close依次关闭传感器、健康关闭I²C board、核对无gpio漂移并恢复原电平；任一部分
或不确定失败保留FAULT/资源，recover先确保已识别传感器standby，再恢复I²C/
引脚/时钟，最后写回并验证原gpio电平。16个ASan/UBSan场景和3份源码突变拒绝
通过；完整ARM64配置862对象，强制4API探针ELF带入解析器和5传感器API且零未
解析，默认库/镜像无探针符号。尚无模式寄存器编程/stream/pixel、CSI DMA/节点
或真机摄像头ID验收，`hardware_verified=false`。

摄像头固定模式阶段（2026-12-23）：传感器transport新增两个明确2-lane RAW10模式，
IMX219 1640×1232/stride3296与OV5647 640×480/stride1280。configure先读取所有
目标寄存器原值，再写common/lane/window/format/binning表，要求OV5647注入5ms
reset delay，最后回读mode-select/lane/尺寸/格式关键寄存器。任意读/写/校验失败
按逆序恢复原值并验证，回滚不确定保留FAULT并清configured；Pi 4B probe暴露
configure并绑定板级up_udelay。sensor 13个分组场景/4份突变拒绝、probe 19个
场景/3份突变拒绝通过；完整ARM64配置862对象，强制探针ELF带入解析器和8传感器
API且零未解析，ELF/raw SHA-256为
`a16873f27ac00d5aac35cb567faa5f98dd0e3fdc01b1b29457b92a334452cbb3` /
`a55891b7a3e62bf27cab4d330714c97f208e7813985b0d7ab6c580cc1d57469e`。
尚无联合Unicam/传感器stream事务、真实像素、CSI DMA/节点或真机模式验收，
`hardware_verified=false`。

DSI板级会话阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI`，绑定活动
DSI0/1资源后由显式start快照并开启电源域17/18，取得PLLD-DSI、escape和pixel
三钟，读取控制器ID，并只在调用者请求时以实测PHY频率启动视频。失败保留
仍持有的资源与FAULT；stop按视频→三钟→电源恢复，recover_close只继续清理
而不重放启动。7份源码反向控制被拒绝，完整video回归、`--dsi` 864对象
ARM64镜像及强制28 API ELF零未解析，默认镜像无provider/native/core DSI
入口。面板复位/供电/背光、真实序列与响应、TE、DSI IRQ、HVS/KMS及真机
显示尚未完成，全部20类硬件目标保持未完成，`hardware_verified=false`。

DSI面板时序阶段（2026-12-23）：新增默认关闭的`BCM2711_DSI_PANEL`，只接受
调用者提供的DCS init/off表和注入reset/supply/backlight/delay回调，不猜面板
型号或接线。initialize无硬件访问并施加命令数、payload与10秒延迟预算；
start按供稳→reset→init→背光，stop先关背光再执行off表、reset、断电；
故障保留FAULT和侧带状态，recover_close仅向前清理而不重放命令。7份反向
控制被拒绝，完整video回归、`--dsi` 865对象ARM64镜像及强制33 API ELF零
未解析，默认镜像无面板入口。尚无具体panel/DTB GPIO绑定、TE、真实响应及
像素验收，全部20类硬件目标保持未完成，`hardware_verified=false`。

DSI错误中断阶段（2026-12-23）：新增默认关闭的`BCM2711_DSI_IRQ`与
`RASPI4B_DSI_IRQ`，按上游固定错误/FIFO掩码和超时子集独占GIC132/140。
arm保存并验证INT_EN、清自有陈旧状态后最后开放GIC；armed期间DCS和核心
stop/recover互斥。ISR只W1C观察到的拥有位、关闭GIC并置错误，recover_close
只释放owner而不重放显示命令。11份反向控制被拒绝，完整video回归、`--dsi`
867对象ARM64镜像及强制49 API ELF零未解析，默认镜像无IRQ入口。尚未取得
真实GIC132/140、MIPI错误、具体面板接线或像素验收，全部20类目标仍未完成，
`hardware_verified=false`。

DSI面板生命周期阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_PANEL`，把
视频、调用者提供的面板侧带/DCS表与可选IRQ组成显式事务。start按视频→面板
初始化→IRQ，stop按IRQ→面板off/侧带→视频，失败保留阶段，recover按IRQ→
不发送DCS的侧带清理→DSI继续，并允许IRQ对象已清空后重试下游。8份反向
控制被拒绝，完整video回归、`--dsi` 868对象ARM64镜像及强制54 API ELF零
未解析，默认镜像无入口。尚无DTB GPIO/regulator解析、具体panel表/响应、
TE、HVS/KMS或像素验收，全部20类目标保持未完成，`hardware_verified=false`。

DSI面板资源阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_PANEL_RESOURCES`，
只读匹配活动DSI endpoint上的指定compatible面板，解析可选12字节
reset/enable-gpios并验证唯一活动BCM2711 header GPIO、pin2..27、0/1极性和
同pin冲突；可选backlight phandle仅验证活动节点。禁用/未连接报
present/inactive，多活动匹配和坏图原子拒绝。21场景、7份反向控制、完整
video回归、`--dsi` 869对象ARM64镜像及强制55 API ELF零未解析，默认镜像无
入口。尚无pinctrl/GPIO/背光实际事务、具体panel表/响应、TE、HVS/KMS或像素
验收，全部20类目标保持未完成，`hardware_verified=false`。

DSI面板GPIO阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_PANEL_GPIO`，把
reset/enable作为单个pinctrl租约，要求调用者明确断言原始隐藏latch，拒绝ALT/
占用，按DT极性预装reset asserted和enable off，sideband回调逐脚校验输出，
restore先还原mux/pull/latch再release，失败保留FAULT供重试。真实pinctrl模型
和7份反向控制通过，完整video回归、`--dsi` 873对象ARM64镜像及强制63 API
ELF零未解析，默认镜像无入口。尚无PWM/regulator背光绑定、真实GPIO波形、
panel表/响应、TE、HVS/KMS或像素验收，全部20类目标保持未完成，
`hardware_verified=false`。

DSI显示组合阶段（2026-12-23）：新增默认关闭的`RASPI4B_DSI_DISPLAY`，把
活动DTB面板/DSI图、IRQ、面板lifecycle和pinctrl GPIO组合为显式事务。初始化
无硬件；start先取得GPIO租约，再按视频→面板→IRQ启动；stop逆向排空并最后
恢复引脚；recover仅续未完成层，支持panel/GPIO恢复分段失败。7份反向控制
被拒绝，完整video回归、`--dsi` 874对象ARM64镜像及强制68 API ELF零未解析，
默认镜像无入口。尚无自动命令表装配、背光驱动、TE、HVS/KMS/像素管线或真机
显示验收，全部20类目标保持未完成，`hardware_verified=false`。

DSI面板背光阶段（2026-12-23）：backlight phandle现要求活动pwm-backlight与
精确PWM0/1节点，并验证16字节pwms、channel0/1、非零纳秒周期和0/1极性。
新增默认关闭的`RASPI4B_DSI_PANEL_BACKLIGHT`，用显式max-clock打开既有PWM
session，将周期换算为有界range，on/off仅用满占空/零占空并保持极性，restore
还原原PWM快照，close/recover复用PWM层清理。28资源场景、7份反向控制、完整
video回归、`--dsi` 882对象ARM64镜像及强制75 API ELF零未解析，默认镜像无
入口。背光尚未合入display组合，尚无真实PWM波形、亮度/背光、TE或像素验收，
全部20类目标保持未完成，`hardware_verified=false`。

DSI背光组合阶段（2026-12-23）：`RASPI4B_DSI_DISPLAY`现用自身context组合
reset/enable/backlight回调，持有独立PWM背光对象。start按GPIO acquire→PWM
acquire→面板/视频/IRQ；stop按面板关闭背光与视频→PWM release→GPIO restore；
recover支持面板/PWM/GPIO分段重试。PWM release恢复原快照并释放会话但保留
描述符供重启，close才清空。display反向控制增至11份全部拒绝，完整video回归、
`--dsi` 882对象ARM64镜像及强制76 API ELF零未解析，默认镜像无入口。尚无
真实PWM波形/亮度、自动命令表、TE、HVS/KMS或像素验收，20类目标保持未完成，
`hardware_verified=false`。

PixelValve时序补充（2026-12-23）：新增默认关闭的`BCM2711_PIXELVALVE`，实现
PV0/DSI0和PV1/DSI1非隔行24bpp时序、FIFO阈值46、no-swap、双时钟倍率、
enable-last和20ms安全停止；9份反向控制、完整video回归、Clean ARM64 858步
及强制21 API ELF通过。尚无板级MMIO/IRQ/HVS组装或真机像素，全部20类硬件
仍未完成。

PixelValve资源补充（2026-12-23）：新增`RASPI4B_PIXELVALVE_RESOURCES`，只读
验证PV0..PV4窗口、IRQ、所有权拒绝及固定上游HVS输出/通道/FIFO/PPC表，
覆盖HDMI0/VEC/HDMI1资源。25场景、7反向控制、完整video回归、Clean ARM64
859步及强制22 API ELF通过；尚无板级MMIO/通道组装或真机像素，全部20类
硬件仍未完成。

端到端DSI管线补充（2026-12-23）：HVS输出路由、PV0/PV1直接MMIO和
`RASPI4B_DSI_PIPELINE`已组合HVS→DSI/面板→背光灭→PV→背光亮与安全清理，
综合证据包含完整video回归、Clean ARM64 889步及强制33 API ELF。仍未接入
帧缓冲DMA/映射所有者、自动像素时钟推导、HVS/PV IRQ、vsync/page flip/TE、
KMS或真机像素；全部20类硬件保持`hardware_verified=false`。

显示管线DMA表面补充（2026-12-23）：管线现可直接读取映射framebuffer表面的DMA
几何并整表面flush，仅支持BGR、ignored/enabled alpha映射XRGB/ARGB，明确
拒绝RGB/reversed alpha；强制链接依赖已补入framebuffer/surface。管线反向
控制累计12份，完整video回归、Clean ARM64 891步及强制34 API ELF通过。仍无
时钟推导、IRQ/vsync/TE/KMS或真机像素，全部20类硬件仍未完成。

PixelValve事件/VSync补充（2026-12-23）：已实现INTEN/W1C事件owner、PV0..PV4
共享GIC路由、Pi 4B原生绑定和DSI管线VSync；PV1/PV4共享142需完整覆盖，
DSI1还需显式quiet证明。23份反向控制、完整video回归、Clean ARM64 894步及
强制65 API ELF通过。仍无真实GIC/波形、page flip/KMS/TE或真机像素，全部
20类硬件仍未完成。

PixelValve全端口补充（2026-12-23）：核心和板级包装已覆盖PV0..PV4及
HDMI0/VEC/HDMI1参数，支持2ppc、不同FIFO/clock-select、双时钟与隔行场，
并补齐even寄存器及INTEN/INTSTAT白名单。12份PV反向控制、完整video回归、
Clean ARM64 894步及强制65 API ELF通过。尚无HDMI/VEC encoder、音频、
KMS/真机像素，全部20类硬件仍未完成。

BCM2711 VEC核心补充（2026-12-23）：新增默认关闭的`BCM2711_VEC`和`--vec`
入口，覆盖八种TV模式、858/864行、普通/隔行、BCM2711 DAC、可选子载波、
enable-last、持久写回读、健康快照还原与故障正向恢复；9份反向控制、完整
video回归、Clean ARM64 845步及强制7 API ELF通过。尚无VEC资源/clock15/
power7、PV3/HVS、复合波形或真机验收，全部20类硬件保持
`hardware_verified=false`。

Pi 4B VEC运行时补充（2026-12-23）：新增`RASPI4B_VEC_RESOURCES`与
`RASPI4B_VEC`，验证活动VEC窗口/IRQ155/clock15/domain7，建立clock15有界
rate与state所有权、power domain7快照和方向明确的启停/故障恢复；34个资源
场景、9份资源及12份会话反向控制、完整video回归、Clean ARM64 863步和强制
14 API ELF通过。尚无VEC IRQ、PV3/HVS、复合波形或真机验收，全部20类硬件
保持`hardware_verified=false`。

HVS/PV3/VEC组合管线补充（2026-12-23）：新增`RASPI4B_VEC_PIPELINE`，固定
HVS output1/channel1→PV3→VEC，拆分VEC准备/使能/输出恢复，按HVS→准备→
PV3→VEC/DAC顺序启动并逆序停止；映射surface接入整表面flush和BGR alpha规则。
11份反向控制、完整video回归、Clean ARM64 872步及强制25 API ELF通过。尚无
PV3 IRQ/VSync、HPD/模式策略、复合波形或真机验收，全部20类硬件保持
`hardware_verified=false`。

VEC管线VSync补充（2026-12-23）：PV3 VFP_START和独占GIC IRQ138现可显式
arm/take/disarm，完整性、pending、关闭和故障清理顺序均在主机模型验证；组合
反向控制累计18份、完整video回归、Clean ARM64 875步及强制28 API ELF通过。
尚无真实GIC/波形、page flip或真机复合输出验收，全部20类硬件保持
`hardware_verified=false`。

HDMI资源补充（2026-12-23）：新增`RASPI4B_HDMI_RESOURCES`，校验双HDMI十窗口、
L2中断、时钟/reset、DDC和音频DMA；24场景、6反向控制、Clean ARM64 845步。
尚无HDMI控制器/PHY/HPD或真机显示，全部20类硬件保持`hardware_verified=false`。

HDMI观察核心补充（2026-12-23）：新增`BCM2711_HDMI`只读修订/HPD核心，4份
反向控制、完整video回归、Clean ARM64 845步及强制3 API ELF通过。尚无
DVP/时钟/复位/PHY/L2 IRQ或真机HPD读取，全部20类硬件保持`hardware_verified=false`。

HDMI显式时钟观察补充（2026-12-23）：`RASPI4B_HDMI_OBSERVE`以独占clock13
保护两偏移只读，零频率不触MMIO并可恢复；6份反向控制、完整video回归、Clean
ARM64 857步及强制9 API ELF通过。尚无DVP/PHY/IRQ/DDC或真机验收，全部20类
硬件保持`hardware_verified=false`。

HDMI安全停流补充（2026-12-23）：新增HD DVP_CTL清零与DVP clock-stop写/回读、
clock13保护及恢复顺序；7+7份反向控制、完整video回归、Clean ARM64 857步和
强制12 API ELF通过。尚无PHY/IRQ/DDC或真机输出，全部20类硬件保持
`hardware_verified=false`。

HDMI HSM/BVB时钟补充（2026-12-23）：新增`RASPI4B_HDMI_CLOCKS`及上游阈值时钟
规划，双firmware session有界设置HSM/BVB并保存原频率/启停状态；失败保留所有权，
stop按BVB→HSM恢复并release，recover可重试。6份反向控制、完整video回归、
Clean `--hdmi-clocks` ARM64 856步、强制11 API ELF和默认镜像隔离通过。尚无
DVP共享clock gate/reset、PHY、L2 IRQ、HPD/DDC/音频或真机验收，全部20类硬件
保持`hardware_verified=false`。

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

HDMI调度器阶段（2026-12-23）：新增VID_CTL/调度器生命周期，时序会话只准备
格式与极性，启动在clock13所有权下写VID_CTL、清除BLANKPIX、设置HDMI模式并
轮询HDMI_ACTIVE；stop撤模式、等待非活动并恢复快照，启动前拒绝已有模式/活动位，
不完整快照不重放。板级要求timing和PHY已应用，活动期间禁止恢复下游，recover
按控制器、时序、PHY、调度器、时钟顺序清理。完整video回归、5+11项反向控制、
Clean `--hdmi-observe` ARM64 859步、强制2 API ELF零未解析及默认镜像隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-scheduler-20261223-arm64`。
还需PixelValve/HVS像素源、DDC/EDID、音频、KMS和真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI输出组合阶段（2026-12-23）：新增HVS output4/5、PV2/PV4及
clock/timing/PHY/scheduler统一pipeline，支持完整framebuffer与映射surface；
启动、停止、故障恢复均按依赖顺序执行，活动时拒绝重复启动，非法配置在
MMIO前拒绝。完整video回归、11份pipeline反向控制、Clean
`--hdmi-pipeline` ARM64 869步、强制6 API ELF零未解析及默认镜像隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-pipeline-20261223-arm64`。
仍需DDC/EDID模式选择、音频、KMS、板级boot集成和真机显示验收，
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

Framebuffer显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_FRAMEBUFFER_CLI`与`--framebuffer-cli`专用构建。`fb status|open|fill RGB32HEX|color R,G,B[,A]|blank mode|close`只打开已注册的`/dev/fb0`，通过真实framebuffer ioctl读取宽高、pitch、bpp、长度及`FBIOGET_VSCREENINFO`位域；`fill`以1024字节分块沿真实write路径填满帧缓冲，由设备层逐次flush，`color`只按设备报告的RGB/RGBA位域转换8位分量，alpha字段存在时必须显式给出alpha，拒绝未知格式、越界分量和偏移；`blank`只调用设备公开的`FBIOSET_BLANK`路径，不猜颜色偏移、不修改显示模式。完整video回归（新增framebuffer shell单元、12项shell反向控制和既有HVS/HDMI/DSI/frame设备测试）、配置隔离、清洁`--framebuffer-cli`857步和默认844步ARM64构建、启用镜像含fb命令与framebuffer入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-fb-color-cli-20261224-arm64`。尚无真实HDMI/DSI显示、HPD/DDC、物理像素、颜色布局、刷新/VSync或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。 2026-12-25 新增 firmware DMA 地址归一化（physical、0x40000000、0xc0000000 三种返回形式）并让早期预留安全 release 后记录错误继续启动；首次真机 early 预留 PANIC 日志已归档，修复镜像尚未上板，仍需重新构建后的真机 fb 命令序列与显示器验收。


GPIO显式字符读写阶段（2026-12-24）：`RASPI4B_GPIO_CLI`的`gpio open`在节点注册后打开对应`/dev/gpioN`，新增`gpio read`与`gpio write 0|1`经真实`GPIOC_READ/WRITE`执行；输入引脚写由字符设备返回`EPERM`，未打开、非法值、ioctl错误和文件关闭失败均显式返回并保留会话。`close`与`recover`改为先关闭文件，再关闭节点和IRQ路由，避免字符设备打开引用阻止节点注销。完整GPIO回归（新增5项shell反向控制及文件故障、关闭顺序和输入写拒绝测试）、配置隔离、清洁`--gpio-cli`854步和默认844步ARM64构建、启用镜像含GPIO命令/节点/字符设备注册入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-io-cli-20261224-arm64`。尚无真实GPIO2..27排针电平、逻辑分析仪、GIC145/146边沿、任务信号或高负载并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI bulk端点关闭阶段（2026-12-24）：公共xHCI新增`xhci_bulk_close`，只退役一个已归属的bulk endpoint；Running先Stop、Halted先Reset、Stopped直接继续，核对Stopped后用Drop-only Configure Endpoint并确认Disabled，成功才清空端点对象、保留的ring和数据映射。该路径不重加端点、不发USB控制请求、不改Slot/配置/其他端点；任何阶段失败保留对象/ring/数据并隔离设备，重复关闭拒绝，直至显式Slot close或确认Halted。完整USB回归新增关闭单元（4个成功退役、7阶段故障、12预检/状态拒绝、5项源码反向控制）及既有HID/存储启动测试、配置隔离、清洁`--xhci-test`862步和默认844步ARM64构建、启用镜像含`xhci_bulk_close`符号、默认镜像无该符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-xhci-close-20261224-arm64`。尚无真实USB bulk端点关闭、设备类生命周期、物理热插拔或恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI主控制器组末延迟阶段（2026-12-24）：`BCM2711_SPI_MASTER`现在只在CS组最后一段（`deselect=true`）接受`spi_trans_s.delay`；组内delay、控制器delay、hwfeat和cmd仍明确拒绝。组末delay在整组数据成功结束后使用同一绝对期限、单调时钟和relax回调有界等待，拒绝时钟冻结/倒退和剩余期限不足，失败不产生额外CS边沿、不重放数据且保留已完成组计数；所有组末delay总和在MMIO/分配前预检，超过本次期限直接`-ETIMEDOUT`。完整SPI回归（master固定/上限时钟各996用例、5项新源码反向控制、SPI设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SCLK/CS波形或逻辑分析仪验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI字符层组末延迟传递阶段（2026-12-24）：`SPI_DRIVER`的`SPIIOC_TRANSFER`预检现在只放行CS组末的`spi_trans_s.delay`并要求原样传给下层，组内delay继续返回`-ENOTSUP`。字符层不复制、不等待、不拆组、不重放，继续检查长度、地址、指针别名和可选字段；合法组末delay可以由`BCM2711_SPI_MASTER`的有界期限路径执行。完整SPI回归（新增3项字符层源码反向控制，原有SPI master 992用例、设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SPI排针、CS/SCLK时延或外设接收验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

GPIO显式信号注册阶段（2026-12-24）：`gpio open`后的`gpio signal SIG`和`gpio unsignal`通过真实`/dev/gpioN`调用`GPIOC_REGISTER/UNREGISTER`，只接受1..63信号号并把任务信号槽、中断类型和回调可用性检查留给字符设备。未打开、空/越界信号号、下层错误均显式返回；`close`先关闭文件再撤销节点/IRQ路由。完整GPIO回归（新增4项信号反向控制，原有9项shell反向控制及GPIO核心/设备/节点/IRQ测试）通过；尚无真实GIC145/146边沿、任务信号投递或排针接线验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²C组合传输阶段（2026-12-24）：`i2c xfer TXHEX RXCOUNT`在已打开会话上发起一次二消息事务，第一段写带`I2C_M_NOSTOP`，第二段带`I2C_M_READ`，由底层BSC master保持片选并执行repeated START；写/读长度均限制1..32字节，全部参数在ioctl前校验。命令不扫描、不拆为独立STOP事务、不自动重试，错误和既有失败恢复语义原样传播。完整I²C回归（新增xfer单元及8项shell反向控制、BSC 691/1556 MMIO场景、master STOP/NOSTOP/NOSTART、总线676故障与资源81场景）通过；尚无真实目标ACK、排针电平、repeated START波形或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

UART modem等待与中断计数阶段（2026-12-24）：`uart wait cts`在已打开会话上调用真实`TIOCMIWAIT`，只接受`cts`并使用配置的timeout作有界等待；`uart counters`调用`TIOCGICOUNT`，只输出真实CTS、收发、帧错误、溢出、校验、break和缓冲溢出计数，不制造未接线的DTR/DSR/DCD/RI数据。两者未打开、参数错误和下层错误均显式返回，`uart open`后的config/session恢复语义不变。完整serial回归（新增2项shell反向控制，原有UART核心/IRQ/RX/设备/manager和shell回归）通过；尚无真实CTS边沿、GIC153 modem等待、计数准确性或排针电平验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

USB存储显式BOT reset recovery阶段（2026-12-24）：`raspi4b_usb_storage_reset`只恢复已保留且绑定的存储会话。它要求调用者已持有共享BSP owner，按IN/OUT双管quiesce、一次BOT Bulk-Only Mass Storage Reset、两管CLEAR_FEATURE(ENDPOINT_HALT)/GET_STATUS和端点重建顺序执行；恢复成功会使SCSI对象保持在未就绪状态，必须由调用者显式重新probe，不重放失败的CBW/data/CSW，不改变Slot、端口、电源、watchdog或DMA所有权。完整USB回归新增失败注入后的恢复与显式reprobe成功会话、无会话/未持owner/未绑定三类反向控制及原有173个BSP/wire诊断场景通过；启用`--usb-storage-test`的清洁ARM64构建863步、默认844步构建、配置隔离和新API符号隔离通过。尚无真实USB介质故障、BOT reset、端点恢复或物理重插验收，`hardware_verified=false`，全部20类硬件目标仍未完成。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-usb-storage-reset-20261224-arm64`。

PCIe只读能力发现阶段（2026-12-24）：新增公共`pcie_capability_enumerate/read_msi/read_msix`与BCM2711只读16位配置空间适配器，沿标准 capability list 校验范围、对齐、空类型、环路过长，并读取 vendor/device、INTx line/pin、MSI 32/64位 address/data、MSI-X table/PBA 与 PCI Express/PM/Slot ID 标志。实现不写 command、BAR、MSI/MSI-X enable/mask，也不安装中断处理。现有 `PCIEBRINGUP` 在BAR分配前读取VL805只读能力并输出 `PCIEBRINGUP CAP`；读取/解析错误只进入诊断字段，不改变原bring-up流程。PCIe回归新增能力链表/MSI/MSI-X/异常反向控制及实际配置适配器用例，完整USB回归、配置隔离和ARM64清洁构建通过。尚无真实VL805能力字段、INTx/MSI中断投递、通用PCI框架或运行中恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pcie-capabilities-20261224-arm64`。

BCM2711 MSI接收器阶段（2026-12-24）：新增`pcie_brcmstb_msi_initialize`和`pcie_brcmstb_msi_mask`，按Linux v6.12寄存器合同配置BCM2711内部MSI接收器的目标地址、数据、32路屏蔽和pending状态；按入站窗口选择低于/高于4 GiB目标地址，仅接受修订3.x。初始化先禁用接收器、屏蔽全部向量、清除旧pending并回读，再写入目标地址；成功状态为接收器启用且所有向量屏蔽。读回或清理失败会撤销地址/数据并保留不可用状态；掩码接口只接受已初始化接收器和非零向量掩码，残留pending会使接收器隔离。`tests/pcie/run_tests.sh`、USB回归及配置隔离通过；尚未接入设备MSI分配、GIC路由或ISR，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI接收器接入阶段（2026-12-24）：`raspi4b_pcie_resources`现在要求板级DTB具备`msi-controller`、指回PCIe自身的`msi-parent`和精确`pcie\0msi`中断名，并在拒绝时保持输出不变；合成夹具和捕获的Pi 4B DTB均通过。`PCIEBRINGUP`在能力查询后初始化MSI接收器，再执行全32路显式屏蔽并输出目标、数据和状态，缺失拓扑时不写MSI寄存器；失败只记录MSI诊断状态，不启用任何端点向量。尚无设备MSI能力配置、向量分配、GIC路由、ISR、真实中断投递或运行中恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI端点与GIC层阶段（2026-12-24）：新增`pcie_msi_endpoint_*`保存并验证单向量32位MSI capability，要求Memory Space/Bus Master已启用、原capability禁用且不支持per-vector mask，按先禁用、写地址/数据、回读三个DWORD、最后Enable的顺序配置；失败回滚到禁用原状态，清理失败保留FAULT。新增`bcm2711_pcie_msi_irq_*`管理32路槽位、父GIC生命周期、显式arm、all-mask/clear/status验证和ISR分发；未知pending、回调失败或清理失败会禁用GIC并保留会话。PCIe控制器新增持久绑定回调，已有接收器和16位能力接口回归通过；端点、失败注入、GIC生命周期和捕获handler分发测试通过。尚无真实端点MSI写入、VL805/其他设备中断请求、GIC真机投递或硬件验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI组合会话阶段（2026-12-24）：新增`pcie_msi_session_*`，只在已初始化且启用的BCM2711内部接收器上绑定端点MSI capability；初始化只验证/预留，start按“屏蔽控制器→attach并enable父GIC→arm向量→最后使能端点”顺序执行，stop按相反顺序关闭，失败保留所属资源并禁止隐式重试。新增BCM2711 16位配置写辅助函数和端点Message Data半字写，组合主机测试验证GIC捕获handler、端点回读/Failure清理和可恢复关闭。该层仍不是实际设备接入，尚无VL805 MSI请求、真机GIC路由或中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI端口变更监测阶段（2026-12-24）：新增`xhci_port_change_read/clear`，读取单个根端口的PORTSC变更位；clear只写调用方明确确认的CSC/PEC等W1C位，拒绝活动slot、过流/过流变化，保留其他状态与未确认变化，写后回读确认。241个寄存器场景覆盖五端口隔离、写丢失/读回错误和拒绝路径；不自动枚举、复位或声称热插拔完成，无真实拔插或xHC IRQ验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO功能中断主机层阶段（2026-12-24）：`sdhci_sdio_enable_function_irq/disable_function_irq/pending/ack`在已启用的SDHCI event IRQ会话上管理CCCR.IENx（master与function位）、Status/Signal Enable和CARD_INT，命令等待保留卡端信号，最后一个function关闭才清master，清除失败保留sticky `irq_error`；测试覆盖多function保留、inhibit、CCCR写入/读回失败和ACK。尚未绑定真实SDIO功能/无线设备，无function级卡侧ISR或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011接收行错误分类阶段（2026-12-24）：`pl011_rx`在中断读取`UARTDR`时保留FE/PE/BE/OE分类位图，新增关中断一致快照查询与软件排空状态查询；消费一次错误或成功flush才清分类。模型覆盖组合错误、非消费查询、拒绝未排空确认、正常字节继续读取和flush清除。尚无termios输入策略、硬件分类清除或真机误码/break验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI主中断器阶段（2026-12-24）：新增`xhci_interrupter_enable/disable/acknowledge`，仅管理主中断器IMAN的IE/IP，确认只在IP置位时写1并保留IE，三者不改ERST/ERDP/IMOD或事件路由。模型覆盖启用/禁用、未pending拒绝、读错误、写丢失和读回；尚无VL805 INTx/MSI、PCIe路由、GIC投递、真实xHC IRQ或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCI INTx命令状态阶段（2026-12-24）：能力枚举保存command快照，新增`pcie_intx_state_initialize/enable/restore`只切换INTx Disable并在写后精确读回；支持已启用INTx零写入、原始command恢复、写失败/丢写/读回失败后的重试及第三状态漂移拒绝。5份反向控制与PCIe回归通过；尚无桥级路由、GIC接线、实际INTx请求或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO中断恢复关闭阶段（2026-12-24）：新增`sdhci_sdio_recover_close`，要求CCCR.IENx和CARD_INT主机mask均读回清除才释放IRQ会话，失败保留回调上下文供显式重试；覆盖CCCR写失败、主机mask残留和幂等关闭。尚无真实SDIO功能设备中断或板级IRQ清理验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO板级中断路由关闭阶段（2026-12-24）：新增`sdhci_sdio_irq_close`按可验证host关闭→板级路由注销顺序组合，关闭失败不解绑、路由失败不重放硬件关闭；Pi 4B SDIO释放路径和自检清理统一使用该入口，共享MMC IRQ的板级标记只在控制器关闭事实成立后清除。尚无真实GIC/共享IRQ清理或SDIO功能中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011接收错误上层查询阶段（2026-12-24）：新增`PL011_UARTIOC_RX_ERRORS`和可选`rx_errors`桥接，板级到字符设备只读返回FE/PE/BE/OE待消费分类；`uart errors`只在已打开会话上经真实`/dev/ttyS*`查询，不消费错误或改变termios。尚无输入行策略、硬件ECR清除或真实误码/break验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011 IGNBRK阶段（2026-12-24）：字符设备接受并保存回读`IGNBRK`与`ISTRIP`；`pl011_rx_error_take`仅取走完全匹配允许掩码的已锁存错误，读取仅在纯break被确认后继续，正常字节可按`ISTRIP`剥离最高位，组合帧/校验/overrun仍上报。尚无`BRKINT`信号、PARMRK转义、完整行规则、硬件ECR清除或真机break验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011输入映射阶段（2026-12-24）：字符设备接受并保存回读`IGNBRK`、`ISTRIP`、`ICRNL`、`INLCR`、`IGNCR`；纯break可按`IGNBRK`忽略，正常字节可剥离最高位并按CR/NL规则映射，错误分类和组合错误仍保留。尚无`BRKINT`信号、PARMRK转义、完整行规则、硬件ECR清除或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

BCM43455 SDIO Function 2中断阶段（2026-12-24）：新增显式核心status地址的poll/ACK层，联合检查CCCR Function 2 pending与设备Receive Interrupt，ACK精确W1C并读回；不猜测SDIO core地址，尚未接入真实worker唤醒或真机无线中断，`hardware_verified=false`，全部20类硬件目标仍未完成。

BCM43455 Function 2默认掩码与伪中断重武装阶段（2026-12-24）：默认`HOSTINTMASK`补齐上游要求的`I_CHIPACTIVE`；SDHCI新增幂等恢复API，WLAN worker只在真实IRQ唤醒且确认无Function 2 pending时重武装CARD_INT，重武装失败走故障关闭。完整MMC/无线回归与2条worker反向控制通过；真实GIC投递、硬件寄存器值、伪中断时限和长期并发仍未验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

BCM43455 Function 2失败清理阶段（2026-12-24）：`stop`按实际armed/enabled状态关闭设备HOSTINTMASK；CCCR失败回滚后保留的partial mask可被清理，未armed时不会重写CCCR。无线回归和2条新增反向控制通过；无真机失败注入，`hardware_verified=false`。

PCI INTx会话阶段（2026-12-24）：新增`pcie_intx_session_*`把设备INTx命令状态机与调用方提供的单路GIC路由组合，start先attach/enable GIC再使能设备并支持失败逆序回滚，stop先恢复设备位再拆路由，recover只续清理且close要求全关闭。尚无Pi 4B桥级INTx映射、VL805实际请求或真机投递，`hardware_verified=false`，全部20类硬件目标仍未完成。

BCM43455 Function 2板级中断诊断阶段（2026-12-24）：新增默认关闭的`--wifi-control-irq-test`，在真实CDC查询前启用Function 2默认HOSTINTMASK，等待GIC CARD_INT，验证CCCR/INTSTATUS/实际mask并精确ACK，最后恢复CCCR/mask、释放共享IRQ并输出停机与detach状态。配置隔离、MM C/无线回归和871步ARM64清洁构建通过；尚无真机中断投递和寄存器验收，`hardware_verified=false`。

蓝牙专用CLI构建阶段（2026-12-24）：新增默认关闭的`--bt-cli`镜像，复用真实AUX UART/pinctrl/电源、HCI ACL、secure GATT/SMP、RAM bond store、reconnect、cooperative worker与`bt` shell；启动不访问硬件，只有`bt open`/`bt start`才创建队列和上电下载。配置隔离、完整蓝牙回归及默认/原firmware-test/902步专用ARM64清洁构建通过；测试HCD仅用于链接验证，真实HCD/许可证、PL011 GPIO32/33冲突处理、下载、配对/GATT/重连和失败恢复仍待真机验收，`hardware_verified=false`。

真实蓝牙 HCD 资源阶段（2026-12-24）：从 Ubuntu 官方 `bluez-firmware` 1.2-7 取得 `BCM4345C0.hcd`（57622 字节、291 条命令）与包内 `copyright` 许可文本，经 `prepare_bcm_hcd_resources.py` 校验并构建真实 `--bt-cli` ARM64 镜像（`_build/raspi4b-cli-bt-cli`）。仅证明真实资源接入与构建通过；PL011 控制台占用 GPIO32/33 导致的 AUX UART `-EBUSY`、蓝牙下载/HCI/配对/GATT/重连与失败恢复仍待真机验收，`hardware_verified=false`。

AUX mini UART IRQ核心阶段（2026-12-24）：`bcm2835_aux_uart`新增中断接收路径（IIR/IER、8字节FIFO预算、64字节软件环、错误/溢出分离、合并通知与计数器），主机回归和真实`--bt-cli` ARM64构建通过；尚无板级GIC 125共享分发装配与真机中断验收，`hardware_verified=false`。

Pi 4B AUX IRQ分发器阶段（2026-12-24）：新增默认关闭的`RASPI4B_AUX_IRQ`，独占GIC 125并分发AUX顶层UART/SPI1/SPI2源，支持pending/handle/quiesce、未归属源报错屏蔽、失败FAULT和恢复关闭；模型、蓝牙回归、配置隔离与903步`--bt-cli` ARM64构建通过，无板级槽位装配或真机中断验收，`hardware_verified=false`。

共享DMA IRQ真机验收（2026-12-24）：`--dma-shared-irq-test`通过`DMASHAREDIRQTEST PASS error=0 irq=119 irq_count=2 irq_waits=1 ... restored=1 detached=1`，两通道共享GIC IRQ119各一次完成中断，原SD/CRC恢复；分散聚集、持续压力、外设请求IRQ与在途停机仍未验收。

Wi-Fi Function 2中断真机验收（2026-12-24）：`--wifi-control-irq-test`通过（`WIFICTRLIRQTEST stage=4 start_error=0 card_irq=5 polls=2 pending=2 acks=2 reads=2 clears=2 stopped=1 detached=1`）；修复Function 1/2双使能与SDHCI使能竞态，GIC 158中断已投递/ACK且原SD恢复；worker RX、netdev吞吐与长期并发仍未验收，`hardware_verified=false`。

Watchdog CLI真机验收（2026-12-24）：`--watchdog-cli`在Pi 4B通过（open/timeout 10000/start/feed/stop/close全部`error=0`，`timeleft=9992`、停止后`active=0`），并修复`WDIOC_SETTIMEOUT`传指针导致恒`-EINVAL`及60000ms越上限的缺陷；原SD/CRC恢复，故意超时复位和长期共存仍待验收，`hardware_verified=false`。

RNG随机节点CLI真机验收（2026-12-24）：`--rng-cli`在Pi 4B通过（open urandom、read 64/512、close全部`error=0`，仅输出长度与CRC32），原SD/CRC恢复；熵质量、再播种、长期健康与并发仍未验收，`hardware_verified=false`。

OTP只读CLI真机验收（2026-12-24）：`--otp-cli`在Pi 4B完成open/status/probe/close，`otp`区664字节60非零、`cust`/`priv`各32字节全零且不打印内容，原SD/CRC恢复；熔丝写入、ECC与断电行为仍未验收，`hardware_verified=false`。

LED控制CLI真机验收（2026-12-24）：`--led-cli`在Pi 4B通过ACT灯写入/回读`error=0`，`leds pwr`写firmware expgpio line 2稳定`-EIO`（固件持有）；修复`restore`对已满足状态跳过写后`restore error=0`、session关闭，原SD/CRC恢复。PWR灯控制、触发器与断电状态仍未验收，`hardware_verified=false`。

Watchdog故意超时复位真机验收（2026-12-24）：`--watchdog-reset-test`在Pi 4B通过`WATCHDOGTEST PASS error=0`并触发硬件复位（10.273s观测），原SD/CRC恢复；多客户端仲裁、寄存器故障与断电恢复仍未验收，`hardware_verified=false`。

Wi-Fi运行时启停真机验收（2026-12-24）：`--wifi-runtime-test`在Pi 4B通过（rounds=2、uploaded/verified=645379、irq=waits=23246、conflicts=2、closed=1 cleanup=0），未做关联/扫描，原SD/CRC恢复；WPA2、真实TCP/IP流量、在途断链与长期并发仍未验收，`hardware_verified=false`。

PMU真机验收（2026-12-24）：`--pmu-test`在Pi 4B通过（PMUv3、7计数器、周期/事件/事件组/近溢出计数、溢出中断经真实GIC送达`gic_injected=0`、原状态恢复），原SD/CRC恢复；四核路由、长期计数与电源联动仍未验收，`hardware_verified=false`。

四核SMP真机验收（2026-12-24）：`--smp-test`在Pi 4B通过（cpus=0xf、四核各20ms休眠与80,000次自旋锁计数、SGI在四核各执行一次），原SD/CRC恢复；长期压力、缓存一致性、热插拔与PMU每CPU路由仍未验收，`hardware_verified=false`。

四核PMU真机验收（2026-12-24）：`--smp --pmu-test`在Pi 4B通过（四核均PMUv3探测并观察溢出，`overflows=4 interrupt_overflows=4 interrupt_dispatches=8 gic_injected=0`），原SD/CRC恢复；长期计数、互斥与温控联动仍未验收，`hardware_verified=false`。

SD只读块设备CLI真机验收（2026-12-24）：`--sd-cli`在Pi 4B通过`open ro/status/read 0,1,2048/close`，扇区0 CRC `2d26bb8d`与U-Boot MBR CRC一致（已将报告CRC改为标准CRC32），原SD/CRC恢复；写模式、介质错误与热插拔仍未验收，`hardware_verified=false`。

仅读thermal状态CLI真机验收（2026-12-24）：新增`--thermal-cli`开关，Pi 4B上`thermal status`输出`THERMAL mode=direct guard=0 temp_mC=55017 raw=0x000106d9 error=0`，原SD/CRC恢复；guard采样、告警与冷却/降频执行器仍未验收，`hardware_verified=false`。

GPIO显式CLI真机验收（2026-12-24）：`--gpio-cli`在Pi 4B通过引脚17的`open float→read→close`与`open output-high→write 0/1→read→close`，GPIOC读写与pinctrl恢复生效，原SD/CRC恢复；边沿中断/任务信号、电气负载与并发仍未验收，`hardware_verified=false`。

可恢复BRK异常真机验收（2026-12-24）：`--exception-test`在Pi 4B输出`BRKTEST PASS error=0`（两次brk #0x5a5a精确ELR/ESR匹配并恢复），原SD/CRC恢复；其他异常类、嵌套与异常风暴仍未验收，`hardware_verified=false`。

SD只读自检真机验收（2026-12-24）：`--sd-read-test`在Pi 4B通过`SDREADTEST PASS`（只读几何/扇区0/1/末扇区/越界拒绝，扇区0 CRC与U-Boot MBR一致），原SD/CRC恢复；写路径、介质错误与热插拔仍未验收，`hardware_verified=false`。

RPiVid只读探测真机验收（2026-12-24）：`--rpivid-test`在Pi 4B通过`RPIVIDTEST PASS version=0x00000202 ictrl=0x88800044 active1=0 active2=0 clock=1/1`，只读识别后原SD/CRC恢复；复位、IRQ、作业调度与HEVC输出仍未验收，`hardware_verified=false`。

RPiVid时钟会话真机验收（2026-12-24）：`--rpivid-session-test`在Pi 4B通过（clocked=0、restored=1、identity version=0x202），firmware clock11所有权与恢复生效，原SD/CRC恢复；当时尚未覆盖clock关闭/开启路径、IRQ130、复位与HEVC输出，`hardware_verified=false`。后续新增的显式clock11 cycle已单独上板验收；IRQ130、复位与HEVC输出仍未验收。

RPiVid clock11 显式关闭再开启真机验收（2026-12-25）：`--rpivid-session-test`在Pi 4B通过`RPIVIDSESSIONTEST PASS error=0 clocked=0 cycled=1 version=0x00000202 ictrl=0x88800044 restored=1 recovery_error=0`，完成clock11真实关闭/开启、身份重读和原状态恢复；未写RPiVid寄存器、未提交IRQ/DMA/HEVC作业，原SD/CRC恢复。证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-clockcycle-hw-20261225-arm64`；IRQ/缓冲、HEVC输出和渲染仍未验收，`hardware_verified=false`。

RPiVid IRQ130真机验收（2026-12-24）：`--rpivid-irq-test`在Pi 4B通过（独占GIC IRQ130、W1C清latch回读、屏蔽/恢复顺序、restored=1），原SD/CRC恢复；真实owned源中断交付与HEVC解码输出仍未验收，`hardware_verified=false`。

RPiVid命令/phase-1自检真机验收（2026-12-25）：`--rpivid-command-test`在Pi 4B通过`RPIVIDCMDTEST PASS ... plan=1 ... reset=1 recovery_error=0`，确认identity复制与16KB栈溢出两处修复，原SD/CRC恢复；真实HEVC解码输出与作业执行仍未验收，`hardware_verified=false`。

Framebuffer真实DTB与release响应阶段（2026-12-25）：修正`/soc/fb -> /soc/firmware -> mailbox`两级绑定校验，并仅对精确零长度release响应放宽成功位；完整video/mailbox回归、配置隔离与`--framebuffer-cli` ARM64构建通过。真机configure已运行但修复镜像尚未物理断电后复验，`hardware_verified=false`，全硬件目标仍未完成。

Framebuffer原始响应诊断阶段（2026-12-25）：保持普通configure/release验证规则不变，新增逐tag原始响应、framebuffer各阶段和早期release快照；早期失败日志直接输出`diag_*`，不追加mailbox事务。完整video、mailbox、平台快照与配置隔离回归以及ARM64构建通过；板卡仍需GLOBAL_EN完整断电后加载诊断镜像，`hardware_verified=false`，全硬件目标仍未完成。

DMA scatter-gather阶段（2026-12-25）：新增`bcm2835_dma_memcpy_sg()`连续32字节控制块链表、三段校验，覆盖普通/Lite长度、源/目的别名、控制块重叠、缓存清理/目的失效、轮询与完成事件路径和失败复位；DMA主机回归及9份反向控制通过。`--dma-test`增加80字节三段真机诊断并成功构建ARM64镜像，板卡仍不可达，尚无真机证据；`hardware_verified=false`，全硬件目标仍未完成。

PCIe MSI板级适配器阶段（2026-12-25）：新增`raspi4b_pcie_msi_board_*`，从运行时DTB校验第二路PCIe MSI中断，把显式MSI会话接到真实`irq_attach_exclusive`、enable、disable和detach；构造不访问硬件，start/stop、失败recover和close均保留错误或资源。新增主机组合测试、3份反向控制及`--pcie-msi-test`显式诊断构建，`PCIEBRINGUP`在启用该配置时仅构造并立即关闭适配器，不启动MSI或启用端点；镜像含适配器符号和诊断字符串，未解析符号为0。板卡当前不可达，尚无真实VL805 MSI请求、GIC投递或硬件验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI初始化顺序与64位能力阶段（2026-12-25）：修正`PCIEBRINGUP`在MSI接收器尚未初始化前构造板级会话导致`-EINVAL`的顺序缺陷，改为先初始化并遮蔽控制器MSI接收器，再构造并立即关闭适配器；MSI端点新增64位capability布局支持，显式写Message Address Upper为0，回滚与关闭恢复原始Upper Address及全部字段，仍拒绝per-vector mask。新增`test_raspi4b_pcie_bringup_msi_order.c`直接运行真实bring-up并验证调用顺序，新增64位端点成功/恢复/失败/读回用例及5份反向控制。完整PCIe、USB回归通过；尚无真机VL805 MSI请求或GIC投递，`hardware_verified=false`，全部20类硬件目标仍未完成。
