# BCM2711 CPRMAN 与固件时钟

- `bcm2711_cprman.c`：只读读取 BCM2711 CPRMAN 的 PLL/分频寄存器和
  时钟控制寄存器，按 DTB 固定振荡器频率计算时钟源与输出频率。寄存器
  布局和 12.12 定点分频公式参考
  [Linux v6.12 `clk-bcm2835.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/clk/bcm/clk-bcm2835.c)
  （GPL-2.0+），本目录为独立 Apache-2.0 实现；`CONFIG_BCM2711_CPRMAN`
  要求调用者先验证映射窗口和振荡器频率。
  固定 v6.12 参考源 SHA-256：
  `d184f016cfc3b0416bb8b8cd752d4225f8d2e6635062c01d296a63ab7b853747`。
  VPU/core 没有普通 ENABLE 位，读取时按 ungated 报告，仍须验证 source/
  rate；通用 `enable_clock` 对 VPU 返回 `-EPERM`，不访问其寄存器。
  8 位 PLL channel divider 的零编码按 256 换算；CM 固定点 divider
  的零编码仍返回未知频率。观察结果不证明传输期间频率稳定，不授予
  firmware 时钟 lease；BSC 接纳仍需解决这一依赖。已有 SDIO 使用的
  `enable_clock` 路径也不是通用时钟归属/改频/恢复框架。
- `firmware_clock.c`：通过 mailbox 查询固件时钟 ID 的配置频率、状态、
  最大/最小频率，不提供改频或门控写入。协议参考 Linux v6.12
  `clk-raspberrypi.c`/`raspberrypi-firmware.h`（GPL-2.0+）。
  `CONFIG_FIRMWARE_CLOCK` 要求 `CONFIG_BCM2835_MAILBOX`。
  新增 `firmware_clock_get_limits` 顺序查询 max/min/current/min/max，
  范围变化返回 `-EAGAIN`，范围倒置或配置值越界返回 `-ERANGE`，
  零值/错误 ID/响应长度及任一步查询失败均拒绝，失败不改输出。
  五次查询分别有界，但仍不能检测 ABA 或取得 firmware lease。

主机测试：`./tests/clock/run_tests.sh` 覆盖 PLL/分频换算、源选择、
错误参数和固件属性响应校验；新增 30 个 VPU mux/channel/gate 组合及
oscillator/未知源/CM 零分频边界，核对无 ENABLE 位时状态及 VPU 写入
拒绝。三份隔离源码恢复旧使能判断、放开 VPU 写入和恢复错误 PLL 零分频
处理，均编译成功并被断言拒绝。板级测试验证 `/soc/cprman@7e101000`、
`/soc/firmware/clocks` 及父时钟引用。Pi 4B `--firmware-test` 输出
`CLOCKTEST PASS`，UART/10M EMMC2 相关只读验证结果见硬件指南。当前
尚未让控制台、SD 或 aux UART 实际使用这些时钟。
本次 VPU/PLL 修正已通过模型及 ARM64 链接，真机尚待核对；过去的
UART/EMMC2 只读验收不代替 VPU/core 动态频率与 BSC 波形验收。

板级 `raspi4b_clock_bsc_observe` 在上述五查询前后读取 VPU/core，
要求源/频率有效、两次采样都在固件广告范围内，并拒绝已有或迟到的
CPRMAN fault。范围内动态变化允许作为观测结果，不声称固定频率；
只在全部成功后发布输出。`--firmware-test` 增加
`CORECLOCKINFO ... lease=none` 信息行，保留原 `CLOCKTEST` 的定义，
没有新增硬件支持 PASS。它尚未接入 I²C 总线准入。

新增模型包含固件 limits 的 29 个用例和板级观测的 24 个用例，
核对五步每处失败、变化/不一致范围、端点、两次动态采样、64 位越界、
早/迟 fault 及失败输出不变。两份忽略范围变化/不一致范围的隔离源码
均编译成功且被断言拒绝。BSC 已增加条件性 parent-ceiling API，
详见 [I²C README](../i2c/README.md) 的固定下游来源和契约；固件范围
观测本身仍不提供该 API 要求的持续上界保证。

## 外设 gate 的启用和失败恢复

`enable_clock` 已改为有界事务。对象首次零初始化并常驻、禁止复制，
由 BSP 串行化，调用者须独占映射/gate、停止 consumer 并确保父源
可用；它不申请 parent/firmware lease。已运行时钟只核对状态/频率，
不改频，超过请求上限返回 `-ERANGE`。BSP 的 SDIO/WLAN 先读取现有
时钟，已启用时沿用实测基频；只对已停止 gate 调用启用接口。

关闭且非 BUSY/KILL 的 gate 才可配置，分频超出能力直接拒绝；
正确设置 fraction/MASH（适用项最小分频二）和 GATE，写入携带
`0x5a` 密码及实际 `dsb sy`，核对读回并等待 BUSY。相邻步骤复核
CTL/DIV，源频率前后变化返回失败；这不保证两次采样之间或未来
频率稳定。可选 gate ops 提供有界读写/屏障/relax；PLL 观测仍直接
读取已验证映射，模型的 I/O 故障覆盖仅针对 gate CTL/DIV。

写前保存原关闭状态，失败尝试一次恢复。先清 ENABLE 等待 BUSY
消失，再恢复 DIV/CTL；不使用 KILL、不修改 PLL。恢复不确定保留
`fault`、映射和快照，拒绝继续启用/替换 ops/重新初始化，BSP DTB
重新发现也不能清除该状态。未知或未管理字段发生变化时拒绝覆盖；
owner 核实独占及异常原因后才可调用 `bcm2711_cprman_recover`。
成功启用的 gate 保持开启，没有新增成功会话的自动归还或通用
时钟 lease。

ASAN/UBSAN 的新 gate 设备模型覆盖 124 个 MMIO 故障/时钟用例
（含 19 种描述），以及迟到 BUSY、BUSY 不起/不落、跨寄存器
外部修改、上下限、MASH、已启用时钟及显式恢复。原来的普通内存
数组只用于只读换算，不再冒充带密码/BUSY 的硬件。四种隔离源码
去掉密码、把超范围分频截断、去掉停钟等待或错误清故障，均编译
成功且被断言拒绝。真实 ARM64 固件诊断和 WLAN runtime 镜像已
重建；本次 gate 写入及恢复尚无真机验收。默认时钟、禁用节点和
未知接线未因模型通过而自动改变。


## SPI 时钟准入的后续依赖（2026-12-19）

SPI core/master/BSP现有与BSC类似的显式父频率上界入口，详见
[SPI README](../spi/README.md)。它要求另行证明持续上界、无毛刺及指定外设
时序容忍；这些接口没有取得真实clock lease，也不将已有只读观测用于准入。

核对[固件属性协议](https://github.com/raspberrypi/firmware/wiki/Mailbox-property-interface)
时应区分：Get clock rate（0x30002）返回最近请求配置；Get clock rate measured
（0x30047）是考虑clamp/throttle/divider后的实际观测；Set clock rate本身允许
clamp。Linux v6.12的
[clk-raspberrypi.c](https://github.com/torvalds/linux/blob/v6.12/drivers/clk/bcm/clk-raspberrypi.c)
说明保留固件的过温/欠压保护。这些已核对接口没有给出持续固定频率锁定契约，
不能以set/get相等直接实现fixed provider；测量也不能证明未来范围或无毛刺。
本次没有增加measured查询或任何固件时钟写入，后续需按实际固件/启动策略
核对连续范围保证、共享所有者和失败恢复，再接入真实provider。

只读参考快照位于 `/tmp/sinxos-spi-clock-contract-20261219/`：固件wiki
SHA-256 `1197d7f52ae2ce6b731bb1ea8e1fce93df4395983629994069e71d498160dd8b`，
Linux v6.12源 `299c8335d84cefbd1f02a6ef3cfbeb9d1f80593cdb894d69a456627d2ea48ac1`。
