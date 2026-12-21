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
