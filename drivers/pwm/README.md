# BCM2711 PWM

`bcm2711_pwm.c/.h` 是独立 Apache-2.0 实现，按官方
[`BCM2711 ARM Peripherals`](https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf)
第8章实现。固定手册SHA-256为
`d6e16ea089a1716e80621f99a26e130a2379f0a81d945dc22e4f80dc49dcdc78`。
Linux v6.12的[`pwm-bcm2835.yaml`](https://github.com/torvalds/linux/blob/v6.12/Documentation/devicetree/bindings/pwm/pwm-bcm2835.yaml)
（SHA-256 `eb4b81fbb872c2b6e5ea37f904c4dcad63d23e8003e996870c21e42bf83fcdeb`）
和[`pwm-bcm2835.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/pwm/pwm-bcm2835.c)
（SHA-256 `c9c7dd496c06eb9a1b76d99aef8305de2993608cfc175e65d78df52aaf0ecc74`）
仅用于核对绑定和能力，未复制GPL实现。

`CONFIG_BCM2711_PWM` 默认关闭，要求单核ARM64 flat，只编译公共控制器。
BCM2711 PWM0/PWM1 各含两个通道；本核心覆盖任一实例的直接数据PWM模式，
映射跨度 `0x28`：CTL `0x00`、STA `0x04`、DMAC `0x08`、RNG1/DAT1
`0x10/0x14`、RNG2/DAT2 `0x20/0x24`。核心不解析DTB、占用映射、使能时钟、
申请GPIO/pinctrl、配置输出引脚、注册PWM框架节点或启动任何通道。

接口：

- `initialize` 要求整个会话中持续固定 `parent_hz`；
  `initialize_ceiling` 显式把 `parent_hz` 解释为持续无毛刺上界，要求外设
  容忍输出频率/占空比时序随实际父频率变化。固件广告的最大值、一次采样或
  设定/读回相等都不是clock lease。两个入口均只读核对原状态。
- 初始化只接受两个通道均禁用、DMA关闭、FIFO为空且非满、无BERR/WERR/
  RERR/GAPO、通道未运行、保留位为零、range都至少2，CLRF读回0。保存完整
  原CTL/DMAC/RNG/DAT；已有其他owner静态配置在通道禁用时保留，不清理。
- `apply` 同时给出两个通道的range/duty/enabled/inverted/idle_high。
  range为2..UINT32_MAX，duty为0..range；硬件周期为父时钟/range，输出
  频率上限为向上取整的父上界/range。核心不自行换算纳秒/Hz，不保证固定
  phase、电气精确占空比、setup/hold或外部负载下的频率。
- 每次改写先核对完整上次状态和STA错误/FIFO状态。已有通道运行时先写CTL
  清除两个PWEN并读回，才允许改DMAC/RNG/DAT；每个写入都barrier并读回，
  最后写极性、idle和enable并核对STA无错误。任何写失败、静默丢写、读回
  不一致或外部漂移均尝试一次恢复原停机快照。恢复不确定保留FAULT和对象，
  不接受新apply/uninitialize；owner修复原因并确认独占后显式recover，
  只恢复原状态，不重放或恢复输出。
- `restore` 停止两个通道并恢复/核对原DMAC/RNG/DAT/CTL；它是正常停止输出
  的操作，也是故障修复后的显式恢复。未恢复到原快照时 `uninitialize` 拒绝；
  成功时也为只读核对，失败保留identity/fault。

当前只实现直接DAT驱动的PWM算法模式。串行器、M/S模式、SBIT输出序列、
repeat-last、FIFO共享、DMA、IRQ和双实例协调未实现；应用不能把range和
duty写入理解为FIFO/DMA传输。GPIO12/13/18/19/40/41/45/52/53的PWM路由、
实际CPRMAN PWM clock30(50MHz默认广告但不等于持续准入)、共享复位和板级
生命周期仍由BSP负责。DTB中PWM0/1当前均禁用，本驱动不启用节点。

`bash tests/pwm/run_tests.sh` 直接链接真实核心和独立双通道寄存器模型，
ASan/UBSan覆盖两个通道同时配置、启停改写顺序、极性/SBIT、固定/上界、
重入、原静态配置保留、外部漂移、100个MMIO故障边界（初始化、apply和
restore的失败未生效/已生效/静默丢写/持续失败）以及恢复后清除FAULT。
18种错误实现全部编译成功并被断言拒绝，修改前后基线通过：错误接受保留位/
CLRF/DMA/错误状态/range、错误duty/range边界、跳过预检、运行中先改RNG/
DAT、错通道enable、错range偏移、错极性/idle位、跳过写回读/失败恢复、
隐藏FAULT及错ceiling标记。配置回归确认默认关闭并拒绝缺ARM64/FLAT/SMP。

仍无实际PWM资源/provider/生命周期、GPIO引脚输出、DMA/FIFO/串行模式、
音频I²S/HDMI、逻辑分析仪波形或真机验收。模型、故障注入和ARM64库链接
不能当作PWM引脚可用；全部20类硬件目标和原SD恢复顺序保持。


## PWM 板级 DTB 资源（2026-12-21，只读校验）

默认关闭的 `RASPI4B_PWM_RESOURCES` 位于
`bsp/arm64/raspi4b/src/raspi4b_pwm_resources.c/.h`，只依赖
DEVICE_TREE/LIBC_FDT。`raspi4b_pwm_resources(fdt,size,instance,out)` 支持
instance 0/1，分别校验已启用的PWM0 `/soc/pwm@7e20c000` 与PWM1
`/soc/pwm@7e20c800`：唯一 `brcm,bcm2835-pwm`、精确 `0x28` 映射、父
/soc/simple-bus、`#pwm-cells=3`、CPRMAN clock30、可选但必须成对的
assigned-clocks/assigned-clock-rates，以及无 `dmas` 属性。assigned速率只
记录为50MHz等DTB广告，不是固定/上界父时钟lease。

控制器 default pinctrl必须恰好包含一个或两个不同通道的PWM路由。按官方
手册§5.3表94/§8.5，仅接受：PWM0_0为GPIO12 ALT0或GPIO18 ALT5；PWM0_1为
GPIO13 ALT0、GPIO19 ALT5或GPIO45 ALT0；PWM1_0为GPIO40 ALT0；PWM1_1为
GPIO41 ALT0。DTB别名中出现的GPIO52/53内部引脚不当作外部可输出路由而拒绝。
共享 `raspi4b_bus_dtb` 归一化legacy/generic pinctrl和pull，并检查其他启用
节点的pinctrl、GPIO consumer/hog及直接/soc MMIO冲突。失败不发布输出、
不改DTB；成功也不申请clock/pin/GPIO、不写MMIO、不改变mux或输出。

`bash tests/pwm/run_tests.sh [真实基础DTB]` 新增68个只读场景：合成夹具
覆盖PWM0/1、两个实例基址、GPIO12/13/18/19/40/41/45合法路由、单/双通道、
可选assigned提示、时钟拓扑、GPIO/MMIO/pinctrl/GPIO consumer冲突，以及
56类非法字段/能力/内部路由拒绝。真实基础DTB的两个节点仍禁用；只在内存
启用PWM1会因未解决冲突保守拒绝，继续禁用PL011后仍因其他声明pin/GPIO/
MMIO冲突返回EBUSY，测试不为此破坏原DTB。16份错误源码均编译成功并被断言
拒绝，修改前后基线通过；覆盖board/status/映射/#pwm-cells/clock30/
assigned配对/零速率/DMA/路由功能/重复通道/内部GPIO52/冲突/GPIO provider/
实例基址和失败输出发布。配置隔离确认默认关闭并拒绝缺DEVICE_TREE/LIBC_FDT。

实际ARM64硬件配置实际编译PWM核心与资源解析器，普通镜像没有PWM核心或
资源入口，独立七API ELF（六核心API加资源API）实际引用两模块且
`nm -u`为空。证据索引 `/tmp/sinxos-pwm-board-manifest-20261221.json`。
仍没有可写PWM平台生命周期、真实连续父时钟/pin/GPIO provider、OS节点、
FIFO/DMA/serialiser/M-S、音频或真机波形验收；不能把资源描述当作输出完成。


## PWM 板级生命周期（2026-12-21，未接实际provider/OS）

默认关闭的 `RASPI4B_PWM_BUS` 位于
`bsp/arm64/raspi4b/src/raspi4b_pwm_bus.c/.h`，组合真实PWM资源、公共核心、
共享pinctrl/GPIO和显式平台契约。接口为initialize、initialize_ceiling、
apply、restore、close、recover_close；BSP owner串行化任务调用，不注册OS节点。

配置提供精确映射、IO回调、共享pinctrl、按通道索引且与原DTB路由一致的原
mux/pull/latch，以及平台的控制器/CPWM clock30 acquire/release。平台须在整个
输出会话和失败恢复期间保证固定父时钟或显式持续无毛刺上界，并启用/持有
PWM clock；assigned 50MHz只是DTB提示。初始化先纯检查，再acquire平台，取得
时钟后才只读初始化已停止的PWM核心，然后申请全部已路由输出pin并应用PWM
ALT功能与DTB pull。初始化不启用通道、不产生PWM输出。

apply先验证配置不与bus别名，且启用的通道必须有DTB输出路由；在任何核心
写操作和输出前，只读核对完整pinctrl租约。外部mux/pull变化使pins FAULT、
bus FAULT并拒绝输出，只能显式恢复关闭。核心再执行双通道range/duty/极性/
idle完整预检、停机后改写、写读回和原快照失败恢复；核心FAULT同步保留bus
FAULT。restore仅停止输出并恢复PWM寄存器，pin路由和平台契约仍由打开会话
保留，可再次apply。

close顺序为先由核心停止并恢复/核对原PWM寄存器及uninitialize，再核对、
恢复、释放pinctrl，最后release平台。pin恢复/平台释放/核心停机不确定性均
阻止继续释放；owner修复原因并确认独占后调用recover_close，只关闭不重新
启用输出或重放apply。

`bash tests/pwm/run_tests.sh` 新增真实bus/resources/core/GPIO/pinctrl/libfdt
与独立双通道/PWM寄存器模型组合：固定/ceiling、双通道apply/restore/重应用、
单路由mask、配置/缓冲别名、中断上下文、平台/核心/pin初始化故障、正返回、
pinctrl外部漂移与apply前拒绝、核心MMIO失败后的保留/恢复、平台和pin释放
失败及显式关闭。14种错误源码全部编译成功并被断言拒绝，前后基线通过。
配置测试确认默认关闭并拒绝缺resources/core/pinctrl/平台或SMP/QEMU七种配置。

实际ARM64硬件配置编译真实PWM bus/resources/core/GPIO/pinctrl库、普通ELF/
镜像和强制保留六核心+资源+bus六API的独立十三API ELF；强制ELF实际带入
`bcm2711_pinctrl_output`，`nm -u`为空，普通镜像无PWM入口。证据索引
`/tmp/sinxos-pwm-bus-manifest-20261221.json`。仍没有实际固定/上界时钟及
平台provider、可写板级pinctrl policy、OS/PWM框架节点、FIFO/DMA/serialiser/
M-S、音频或真机示波器/逻辑分析仪波形验收。

raspi4b_pwm_clock 把 PWM0/PWM1 的 platform acquire/release 绑定到 CPRMAN
clock30 的固定 54 MHz 振荡器租约：只接受 resources.clock_id=30，取得到实际
parent_hz并记录 acquired，失败保持原状态；释放调用 CPRMAN 租约恢复，失败保留
acquired 供重试。适配器只提供时钟平台契约，不拥有 PWM 控制器、GPIO、pin、
电源或消费者，不创建 boot 路径。

raspi4b_pwm_device 组合纯 DTB resources、板级可写 pinctrl、精确原 pin 状态、
caller 绑定 IO、CPRMAN clock30 固定父源适配器和 PWM bus 生命周期；初始化不
产生输出，失败若 bus 仍保留则对象保留供 recover_close。apply/restore/close
委托真实 bus，关闭失败保留 fault。无 boot 调用、OS 节点、GPIO/电源所有权或
物理波形验收。

RASPI4B_PWM_BOARD 暴露显式 raspi4b_pwm_device_initialize_board：从已初始化
raspi4b_clock 取得 CPRMAN provider，提供精确Pi4B PWM MMIO窗口和有界
getreg32/putreg32+DSB回调，再进入设备组合。它不产生输出、不启动boot、不
创建OS节点，仍需GPIO/power provider与真实接线验收。

默认关闭的 `RASPI4B_PWM_SESSION` 在同一板级设备上提供单owner、任务上下文的
显式控制会话。`raspi4b_pwm_session_open`只允许实例0/1和非零时钟上界，在
取得固定振荡器clock30、校验原pin并建立已停止PWM快照后成功；两通道在软件
模型里保持禁用。`apply`一次更新一个通道并保留另一通道上次接受的配置，
严格拒绝channel>1、range<2或duty>range，再把完整双通道配置交给设备组合。
无效参数不访问硬件；已完成但失败的下一次写入由核心恢复原停机快照，失败若
保留设备/总线fault则阻止后续apply/restore/close并需要显式recover_close。
`restore`停两个通道和恢复原PWM寄存器但保留session、pin和clock租约以便再次
apply；正常`close`按设备安全顺序释放。状态接口只返回内存快照，fault时公开的
最后配置不可当作当前硬件状态；它不打印寄存器、不使能DTB中禁用的节点、不在
boot产生输出。

默认关闭的 `RASPI4B_PWM_CLI` 在Pi 4B shell注册 `pwm`：
`pwm status`、`pwm open 0|1 max_hz`、
`pwm set 0|1 0|1 range duty normal|inverted idle-low|idle-high on|off`、
`pwm restore 0|1`、`pwm close 0|1` 与 `pwm recover 0|1`。十进制解析拒绝符号、
空串、非数字与UINT32回绕；实例/通道/周期/占空比和文本枚举先全部检查，
`set` 还核对当前session实例，避免误操作另一控制器。所有错误保留负errno并
在输出中明确标记；启动时只注册命令。
