# BCM2711 GPIO

`bcm2711_gpio.c` 将项目原有板级寄存器操作提取为公共接口，不是
完整的上游 GPIO 驱动。Pi 4B 构建包含该驱动；板级代码负责设备树、
地址映射及限定排针 BCM 2–27。公共寄存器接口支持 BCM 0–57，
不会覆盖已有 ALT 复用；配置输出前先设置输出锁存值。

使用者必须确认引脚归属和电气连接。与
[BCM2711 pinctrl](../pinctrl/README.md) 共用唯一控制器对象与锁；
已被 pinctrl 占用或 BSP 保留的 pin，方向/输出写入返回 `-EBUSY`，
读取仍允许。对象首次须零初始化，保留位图在接纳客户端前设置；
不得创建多个对象映射同一物理控制器。板级重新初始化在已绑定 pinctrl、
有占用或保留 pin 时会拒绝，避免清除活动映射。pinctrl 已有公共上下拉/
复用及恢复代码，当前 BSP 只读，GPIO 中断及用户 GPIO 设备仍未实现。
真机只验证过配置和电平只读，不代表实际输出验证。
主机测试：`./tests/gpio/run_tests.sh [基础.dtb]`。

板级专用的 `raspi4b_gpio_line_function`/`write_line` 可读取和控制
已知固定用途的板载线（当前用于 ACT LED 的 GPIO42），不算是开放排针
控制权限。`write_line` 仍经公共 GPIO 写路径，要求该线未被 pinctrl/保留
位占用且已经是 GPIO 输出，不会自行改变复用或方向；通用 2–27 排针接口
保持原边界。

默认关闭的 `CONFIG_BCM2711_GPIO_IRQ` 提供 GPIO bank0/1 的边沿中断核心。
初始化只读取并保存 GPREN/GPFEN/GPHEN/GPLEN/GPAREN/GPAFEN 原值，不写
寄存器；只有 `claimed|reserved` 中的引脚可挂接同步或异步上升/下降/双边沿
回调。配置写入后读回核对，失败尝试恢复六组原触发位，恢复不确定则锁存
FAULT；dispatch 只清除本轮已挂接引脚对应的 GPEDS 位，释放锁后通知回调。
水平中断、GIC 注册/路由、板级准入和启动调用不在此核心中。

同一核心提供只读的 `bcm2711_gpio_irq_unhandled`，在公共 GPIO 锁内同时
读取 bank 的 GPEDS 与六组触发寄存器，仅报告当前未挂接引脚是否仍有
状态或触发位；它不清除、不改写硬件，读取失败仍锁存 FAULT。板级 GIC
路由在启用共享 bank 前使用该查询，避免其他 GPIO 源持续拉高 level-high
中断线。

只读 pinctrl 的 BSP 窗口策略单独保留 DTB 原始长度。对于精确 `0xb4`
的 BCM2711 legacy GPIO 描述，在确认 Pi 4B 板型、唯一 provider、
固定地址、完整 `/soc/ranges`、已有设备映射及同级冲突后，允许共同
GPIO 对象访问到 `0xf4`。仅接受同一 block 的精确 gpiomem 页别名，
其他短长度、尾部冲突和歧义范围拒绝。该过程不改 DTB、不读写 MMIO，
不申请 pin 或开放写权限；后续 prepare 必须保持相同来源。48 个带
基础 DTB 的窗口/绑定模型通过，真机 pull 快照仍待验收。

## 固件 expgpio

`bcm2835_firmware_gpio.c` 通过 mailbox property tag 访问 VideoCore
expgpio 的 8 条线（固件 GPIO 128–135）。协议和 GPIO 编号偏移参考
[Linux v6.12 `gpio-raspberrypi-exp.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/gpio/gpio-raspberrypi-exp.c)
（GPL-2.0+），本目录为独立 Apache-2.0 实现，支持读取/配置方向与电平。
`CONFIG_BCM2835_FIRMWARE_GPIO` 要求 `CONFIG_BCM2835_MAILBOX`；板级代码
必须先验证 `/soc/firmware/gpio`、父 firmware/mailbox 关系及允许引用的
线号。主机测试：`./tests/firmware/run_tests.sh`。当前板级诊断只读取，
不改变 GPIO 方向或输出；真机 `--firmware-test` 已验证 8 条线的状态/
配置读取。

raspi4b_gpio_event 在已初始化板级GPIO中断路由之上提供32项有界事件队列：
watch/unwatch委托核心挂接/撤销，ISR只记录pin/level/sequence并入队，满队列
丢弃新事件并计数；drain/status在公共GPIO锁下读取，close逐引脚撤销并保留
失败位供重试。不拥有board route本身，无OS节点、阻塞回调或水平触发。

2026-12-22，新增默认关闭的 `DEV_GPIO` 通用字符上层。它把已有的
`gpio_dev_s`/`GPIOC_*`接口发布为`/dev/gpio0..99`或合法`/dev/NAME`，
提供`GPIOC_READ`、`GPIOC_WRITE`、`GPIOC_PINTYPE`和`GPIOC_SETPINTYPE`。
本阶段只接纳输入浮空/上拉/下拉、普通输出和开漏输出，拒绝中断/wakeup
pin类型；没有启用的signal/poll宿时`GPIOC_REGISTER`/`GPIOC_UNREGISTER`
明确返回`-ENOTSUP`，不会伪装有事件投递。

下层`gpio_operations_s`回调直接返回errno；上层拒绝空读指针、非法write
参数、输入pin写入、缺失write回调的输出类型和未知命令，正返回归一为
`-EIO`。每个设备有mutex串行化ioctl/打开/注销，打开句柄存在时拒绝注销；
mutex结果不确定时保留FAULT供错误可见，VFS移除不确定时隔离旧设备/路径，
防止迟到open或重复注册。上层不申领pin、不选择方向或电气参数，也不
猜测Pi 4B pin归属；后续BSP节点必须显式取得pinctrl lease和原输出latch。

`test_gpio_dev.c`直接链接真实`drivers/gpio/gpio_dev.c`及可控
`gpio_dev_s`回调，覆盖路径/重复设备/分配与VFS失败、忙打开、读写和pin
type转换、非法参数、下层正负返回、mutex故障、unregister重试和VFS
quarantine。17份反向控制全部编译成功并被断言拒绝；完整GPIO回归、Pi 4B
配置隔离及启用`DEV_GPIO`的ARM64构建通过。普通镜像不自动导出GPIO且
`nm -u`为空，强制四注册/注销API ELF无未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dev-gpio-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dev-gpio-20261222-reverse`。
尚无Pi 4B pin节点、pinctrl申领/恢复、真实GPIO读写或中断信号验收，
`hardware_verified=false`。

2026-12-22，新增默认关闭的`RASPI4B_GPIO_NODE`，把`DEV_GPIO`绑定到
一个显式选择的Pi 4B GPIO2..27引脚并发布`/dev/gpioN`。节点先启用受限
板级pinctrl写入、读取当前mux/pull，只接受INPUT或OUTPUT原状态；调用者
必须显式提供原隐藏输出latch的known/value断言，若原pin为OUTPUT则未知
latch直接拒绝。节点以`bcm2711_pinctrl_acquire`保存原始pin状态，再以
`apply`配置输入浮空/上拉/下拉或推挽输出。开漏、中断/wakeup类型、ALT
外设pin和范围外pin均拒绝。

每次`GPIOC_READ`先以`bcm2711_pinctrl_check`复核完整mux/pull/输出
lease，再读取线路电平；输出写走`bcm2711_pinctrl_output`的原子SET/CLR
与写后复核，并记住上次输出值供输入/输出类型切换使用。类型切换通过
已有lease重新apply，任何外部漂移、输出故障或内核pinctrl fault都会
保留并可观察。关闭先注销字符节点；忙打开或注销失败不触碰pin。随后
restore原mux/pull/latch，再release申领；任一步失败保留节点/lease供
显式recover_close重试。初始化全程不probe、不改变未请求pin、不自动boot。

`test_gpio_node.c`直接链接真实`gpio_dev.c`与`raspi4b_gpio_node.c`，
使用可控pinctrl/lease模型验证输入上下拉、输出读写、类型切换、原输出
latch未知拒绝、ALT/开漏/中断/越界拒绝、lease每访问复核、关闭顺序和
初始化/恢复故障。18份反向控制全部编译成功并被断言拒绝；完整GPIO回归、
Pi 4B配置隔离及启用节点配置的ARM64构建通过。普通镜像不自动导出pin且
`nm -u`为空，强制四节点API ELF同时纳入真实gpio_dev、GPIO node与
pinctrl acquire/release且无未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-raspi4b-gpio-node-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-raspi4b-gpio-node-20261222-reverse`。
尚无真实pin接线/逻辑分析仪、GPIO中断事件投递或高负载并发验收，
`hardware_verified=false`。

2026-12-22，`DEV_GPIO_NSIGNALS`（默认4，范围0..8）启用任务信号投递。
`GPIOC_REGISTER`只接受当前中断pin类型、下层`go_attach`/`go_enable`回调和
1..63号信号，按调用PID保存独立槽；同一PID重复注册只更新信号号，槽满
返回`-ENOSPC`。首个注册先attach再enable，末个注销先disable再清回调，
最后一个打开句柄关闭时清理全部槽；注册期间拒绝`GPIOC_SETPINTYPE`。
ISR回调只递增`int_count`并以`SI_QUEUE`向各PID发送携带pin号的信号，不在
中断内执行用户代码。attach/enable/disable/detach失败按原错误或`EUCLEAN`
传播，清理不确定时锁存驱动FAULT；`DEV_GPIO_NSIGNALS=0`仍编译为零信号
支持并保持REGISTER/UNREGISTER返回`-ENOTSUP`。

默认关闭的`RASPI4B_GPIO_NODE_IRQ`为显式节点提供边沿中断组合。
`raspi4b_gpio_node_initialize_irq`要求调用者传入同GPIO控制器、已初始化且
无FAULT的`raspi4b_gpio_irq_s`；节点新增上升、下降、双边沿输入类型，拒绝
水平、wakeup、通用不确定触发、开漏和ALT。每次使能先复核pinctrl租约，再
经板级路由attach并启用共享bank；关闭、取消或错误路径按disable→detach→
restore→release顺序撤销本pin回调，不关闭也不恢复调用者拥有的IRQ路由。

`test_gpio_dev.c`以0槽与4槽两种编译验证槽容量、PID隔离、重新注册、
attach/enable顺序、关闭清理、正负返回值与FAILED保留；`test_gpio_node.c`
同时以无路由与`CONFIG_RASPI4B_GPIO_NODE_IRQ`编译，覆盖路由健康、控制器
匹配、三种边沿映射、lease漂移、注册到真实`gpio_dev`信号桥接及关闭撤销。
39份反向控制全部编译成功并被断言拒绝；完整GPIO回归、配置隔离及启用
IRQ链路与信号配置的ARM64库/强制23符号API ELF通过，普通镜像无自动入口，
两ELF的`nm -u`为空，`compile_commands.json`为895个唯一源文件。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-signal-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-signal-20261222-reverse`。
尚无真实排针接线、GIC145/146边沿中断、任务信号实机投递或长期并发验收，
`hardware_verified=false`。

2026-12-22，`raspi4b_gpio_irq_initialize_board`补齐GPIO IRQ owner的运行时
板级绑定。它使用当前`fdt_get()`/`fdt_get_size()`和唯一BSP GPIO provider；
仅在provider尚未映射时调用`raspi4b_gpio_initialize`，已存在provider时绝不
重新初始化，以免破坏其他owner。随后通过`raspi4b_gpio_irq_mmio_io`安装
有界直接MMIO回调，并把完整FDT、GPIO指针、基址、原始映射长度和IO传给
既有`raspi4b_gpio_irq_initialize`，由其继续核对IRQ资源、窗口、触发快照和
独占GIC145/146 handler。该入口不选择pin、不claim/reserve pin、不启用borrowed
GIC线，也不改变调用者拥有的路由生命周期。

`test_gpio_irq_board_bind.c`以可控FDT/GPIO provider/IO校验空owner、重复
owner、首次GPIO初始化与错误、既有provider复用、缺失provider、IO错误、
完整config字段透传及初始化错误传播。13份反向控制全部编译成功并被断言
拒绝；完整GPIO回归及启用GPIO IRQ链路的真实BSP ARM64构建通过，普通镜像
无新增入口，强制16符号API ELF包含当前FDT、BSP GPIO provider、有界MMIO、
IRQ路由和GPIO节点调用链，两ELF的`nm -u`为空，`compile_commands.json`为
896个唯一源文件。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-bind-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-bind-20261222-reverse`。
尚无真实排针接线、GIC145/146边沿、任务信号实机投递或长期并发验收，
`hardware_verified=false`。

2026-12-22，默认关闭的`RASPI4B_GPIO_CLI`注册`gpio` shell命令，为显式节点
和边沿IRQ路由提供受控实例入口。`gpio open PIN MODE [latch-low|latch-high]`
仅接纳GPIO2..27，`MODE`为`float/up/down/output-low/output-high/rising/falling/both`；
输出模式必须提供原隐藏latch断言，输入/边沿模式可在原pin为OUTPUT时提供
该断言。上升/下降/双边沿先在`RASPI4B_GPIO_NODE_IRQ`配置下调用
`raspi4b_gpio_irq_initialize_board`，再创建节点；节点初始化失败且未保留
对象时立即关闭刚建立的IRQ路由，清理失败则保留为可恢复状态。

`gpio status`只读报告当前pin模式、ready/registered/acquired/output/fault及
IRQ路由状态；`gpio read`、`gpio write 0|1`、`gpio signal SIG`和
`gpio unsignal`通过刚打开的`/dev/gpioN`调用`GPIOC_READ/WRITE`和
`GPIOC_REGISTER/UNREGISTER`，字符设备继续负责输入引脚写拒绝、任务信号
槽和运行时状态。`close`与`recover`先关闭文件，再关闭节点并恢复IRQ路由，
任一步失败保留后续可重试状态。命令不自动选pin、不自动claim pin，也不在
boot阶段实例化节点。

`test_gpio_shell.c`以有/无`CONFIG_RASPI4B_GPIO_NODE_IRQ`两种编译覆盖参数、
模式与latch映射、重复打开、文件读写、信号注册/注销、输入写拒绝、状态
输出、先文件后节点/路由关闭、文件或节点失败后的保留与恢复、路由创建/
清理失败及节点初始化恢复重试。新增9份shell反向控制，连同既有GPIO
反向控制均被拒绝；
完整GPIO回归、Pi 4B配置隔离和真实BSP ARM64构建通过，启用镜像实际包含
`g_raspi4b_gpio_command`、节点初始化和`gpio_pin_register`，默认镜像无相关
符号；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-20261222-reverse`。
尚无真实排针接线、GIC145/146边沿、任务信号实机投递或长期并发验收，
`hardware_verified=false`。
