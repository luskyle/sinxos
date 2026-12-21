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
