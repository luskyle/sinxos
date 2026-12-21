# BCM2711 引脚控制

新增 `bcm2711_pinctrl_check(lease)`，在共用 GPIO 锁下只读核对整组
当前 mux/pull 和已知输出电平；外部变化保留占用并标记 FAULT，普通
读错不推断状态或清除故障。它不能替代持续排他归属。I²C 生命周期
在停止/解除 BSC 后、正常恢复 pin 之前使用该检查，避免关闭时静默
覆盖未知外部改动。模型验证 11 处读取失败、复制 lease、外部 mux/
已知输出状态的电平变化、零写入核对及显式恢复；原 383 个故障用例仍通过。
该检查不读取或推断隐藏 latch，INPUT/ALT 的 latch 不可由电平证明。

新增 `bcm2711_pinctrl_output(lease,pin,value)`，只允许修改本 lease 已应用为
OUTPUT 且已知 latch 的单个引脚。它先核对完整记录状态，再通过原子 SET/CLR
位写切换一个引脚，barrier 后核对 function/pull/level；写失败即使可能已生效
也保留 FAULT，静默丢写由读回发现。设置已记录值时仍做只读核对且不写寄存器。
覆盖相邻位、31/32 bank 边界、外部 function/level 漂移、无操作及四类写失败
共 28 个操作边界，12 种编译成功错误实现均被断言拒绝。此接口不保证多 pin
同步或无瞬态，也不拥有外设 stop/setup/hold 时机；GPIO CS 等调用者必须保证
外设静止及电气时序。

`bcm2711_pinctrl.c` 为独立 Apache-2.0 实现。寄存器布局与 raw function、
BCM2711 pull 编码核对
[Linux v6.12 `pinctrl-bcm2835.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/pinctrl/bcm/pinctrl-bcm2835.c)
（GPL-2.0-only）；未复制其实现。固定参考源 SHA-256：
`9906531a8efcc036b3cdee48a4bbdaecd9aa25f7c74269168e9c1f090002667b`。

板级`raspi4b_pinctrl`默认仍以只读回调绑定。独立入口
`raspi4b_pinctrl_enable_writes()`仅在已验证`0xb4→0xf4` GPIO窗口、当前无
lease/claim/reservation且唯一控制器匹配时，将回调升级为受限写入；它不
授予任何引脚，调用者仍必须先取得lease。写回调只接受32位对齐的FSEL
(`0x00..0x14`)、SET/CLR(`0x1c/0x20/0x28/0x2c`)和PUP_PDN(`0xe4..0xf0`)
地址，其他只读/未验证偏移返回`-EINVAL`。升级对当前对象生命周期单向且
幂等，重新注册仍从只读开始；物理电气安全仍由板级显式配置和lease负责。

`CONFIG_BCM2711_PINCTRL` 默认关闭，目前构建限制为 ARM64 Pi 4B、flat、
单核，复用同一 `bcm2711_gpio_s` 和 GPIO 自旋锁。公共驱动支持 GPIO0–57；
板级必须验证唯一控制器映射（至少 `0xf4` 字节、32 位对齐）、DTB、
外设停机、归属和电气连接。控制器、GPIO、lease 须首次零初始化并在
成功释放前常驻；注册和解除注册由调用者串行化。MMIO callbacks 必须
有界、不阻塞、不重入，返回零或负 errno；写失败也可能已经改变硬件，
barrier 必须提供实际设备访问屏障。

接口：

- `initialize/uninitialize` 绑定/解绑唯一 GPIO 对象，无活动 lease 才可解绑。
- `read` 读取 raw FSEL 和 pull，永不由 GPLEV 推断隐藏的输出 latch。
- `acquire` 整组核对调用者给出的原 mux/pull，拒绝重复 pin、保留或已占用
  pin；成功才发布占用，不写寄存器。lease 指针须为实际注册对象，不能复制。
- `apply` 按原 pin 顺序先完整校验当前状态，再变更。切换现有复用/上下拉时
  先转 INPUT，已知 latch 的输出先预载再启用；共享字段以加锁 RMW 修改并
  核对完整寄存器读回。失败时尝试一次恢复整个原 pin 组；如果发现
  相邻、不归本 lease 所有的字段在 RMW 期间变化，不改回该邻字段，
  并在本组自动恢复成功后仍保留 FAULT，要求 owner 核实外部状态。
- `output` 仅更新本 lease 中当前为 OUTPUT、latch 已知的一个引脚；修改前先
  核对完整记录状态，使用 bank 对应的原子 SET/CLR 写一个 bit，并在屏障后
  核对 function/pull/level。写入可能已发生时即使回调失败也标记 FAULT；
  已记录值本身必须通过只读核对且不产生写。它不改变 mux/pull、不做
  多 pin 同步，调用者负责外设静止和 setup/hold 时序。
- `restore` 显式恢复原 mux/pull 和已知 latch，包括 INPUT/ALT 下隐藏的 latch。
  恢复不确定保留 FAULT 和占用，普通 GPIO 写入被拒绝；确认没有其他 owner
  干预后才能显式恢复。不得把再次调用恢复当作已确认的电气安全。
- `release` 不代替恢复；仅当已记录状态回到原值且硬件检查通过时释放。

任何输出切换都要求**调用者明确知道原 latch**；输出原状态还会核对实际
电平。未知 latch 从不写入，非 OUTPUT 目标的 latch 字段不作新的预载要求。
电平可能受外部负载影响；对隐藏 latch 的恢复依赖可靠写回调，无法对
INPUT/ALT 的 latch 做硬件读回证明。组操作为顺序执行，不能保证多个 pin
同时变化，也不能保证故障期间无瞬态。公共占用只约束使用同一对象的
SinxOS 驱动，不能阻止固件或其他直接 MMIO 的 owner。

BSP `raspi4b_pinctrl` 当前仅提供 GPIO2–27 **只读快照**，其写回调固定返回
`-EPERM`。`--pinctrl` 启用读取入口，`--pinctrl-test` 启动时输出快照；
两者拒绝 QEMU。未开放板级申请/复用/输出，也未解析 peripheral 的
`brcm,pull` DTB 属性；legacy DTB DOWN=1/UP=2 与 BCM2711 硬件 UP=1/DOWN=2
不可直接混用。

BSP `raspi4b_gpio_window` 对精确 `0xb4` 的 legacy GPIO `reg` 提供显式
BCM2711 布局策略：保留 `declared_size=0xb4`，只在板型/唯一 provider/
固定地址、整个 `0xf4` 跨度的无歧义 `/soc/ranges`、已有设备映射和
同级重叠检查都通过后发布 `access_size=0xf4`。其他短长度拒绝；
只允许精确同基址 `0x1000` 的已知 gpiomem 别名，当前 SinxOS 无独立
gpiomem 驱动。后续注册核对窗口来源，所有 clients 仍共用唯一 GPIO
对象。此步骤不访问 MMIO、不改 DTB、不授予 lease。
`--pinctrl-test` 增加 `PINCTRLWINDOW` 行，分别报告 DTB/access 长度、
`source=bcm2711|dtb` 与别名；成功 marker 仍仅表示只读快照。

验证：`./tests/gpio/run_tests.sh [基础.dtb]` 以 ASAN/UBSAN 运行实际 GPIO/pinctrl、
BSP 快照及 DTB 资源代码。模型覆盖 383 个组操作及 28 个 leased-output MMIO
故障用例、相邻共享字段、
9/10、31/32、57 边界、组占用、复制 lease、外部状态改变、一次性/持续/
部分生效写失败、自动回滚、FAULT 保留与显式恢复，以及 latent latch 恢复。
另三份隔离反向源码分别去掉自动回滚、latent latch 恢复和不确定状态的
FAULT 保留，均编译成功
并被断言拒绝。新增 12 份错误源码使非法 pin/故障 lease 写入、跳过写前后
核对、漏屏障、错 bank、反向 SET/CLR、清除不确定 FAULT、漏更新记录等均编译
成功并被断言拒绝，前后基线通过。窗口模型带基准基础 DTB 共 48 个用例，覆盖完整尾部范围、
别名/未知冲突、DTB/失败输出不变、来源变更和共同绑定；另三份移除尾部
范围、冲突及来源一致性检查的隔离源码均编译成功并被断言拒绝。
主机模型与 ARM64 构建不能代替真机 mux/pull 只读核对、
指定接线下的输出/复用电气测量和故障恢复验收；GPIO IRQ 仍未实现。

默认关闭的 `RASPI4B_AUX_SPI_BUS` 现已把 `bcm2711_pinctrl_output` 用于
租约内active-low GPIO CS：物理电平核对后才调用平台的setup/hold/inactive
时序回调，失败由AUX核心和bus保留，停机后才恢复整组pin并最后释放平台。
这仍只有主机模型和ARM64链接证据；BSP `raspi4b_pinctrl` 写回调固定拒绝，
实际可写板级policy、接线和电气验收尚未实现。
