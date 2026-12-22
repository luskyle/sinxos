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
- `firmware_clock.c`：通过 mailbox 查询固件时钟 ID 的配置/实测频率、状态、
  最大/最小频率，并提供显式受确认的改频/开关入口及 rate/state 独占会话；
  自动恢复由显式会话完成，不创建启动策略。
  协议参考 Linux v6.12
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
后续仍需按实际固件/启动策略核对连续范围保证、共享所有者和失败恢复，
再接入真实fixed/ceiling provider；普通查询、实测查询和改频回显都不构成
持续时钟租约。

## 固件时钟实测查询与受控改频（2026-12-22）

`firmware_clock_get_measured_rate`读取`GET_CLOCK_MEASURED`（0x30047），可观察
固件经过钳制、限速和分频后的实际频率；仍要求精确两字响应、时钟ID回显和
非零结果，失败不改输出。它只是瞬时观测，不能证明未来范围或无毛刺。

`firmware_clock_set_rate`先用原五查询limits确认请求位于软件广告范围内，再向
`SET_CLOCK_RATE`（0x38002）发送ID与目标频率。固件可以钳制请求：SET回显的
实际配置值必须非零，随后`GET_CLOCK_RATE`必须与回显相同且仍位于先前范围内，
全部成立后才发布`actual_hz`。写入后的SET响应畸形/ID错误/零值或GET失败，
统一报告`-EUCLEAN`；回显与GET不一致报告`-EAGAIN`，越界报告`-ERANGE`，均不
发布输出。此API无自动回滚、无持续租约、无并发所有权，调用者必须独占并
串行化目标时钟ID，保存自己的原频率与恢复策略。mailbox超时可能发生在固件
已接受写操作后，不能盲目重试或假定旧频率仍在运行。

板级`raspi4b_clock_firmware_measured`/`_set_rate`复用已由运行时DTB验证的
mailbox，未初始化返回`-ENODEV`，共享CPRMAN状态已FAULT时返回`-EUCLEAN`，
不会绕过时钟控制器故障继续改频。这两个入口不在board init或shell自动调用。

`test_firmware_clock`覆盖实测标签/零值/长度/超时及34组改频场景：参数、上下
范围、钳制、SET/GET七步各自超时/短响应/错ID/零值、回显不一致、GET越界和
失败输出不变；板级模型核对正常测量、确认改频、未初始化和CPRMAN FAULT拒绝。
16份反向控制全部编译成功并被断言拒绝；完整clock回归与ARM64构建通过，
普通ELF虽因同对象保留函数符号但只有板级包装器自身调用底层setter，boot/
selftest/observe路径没有改频调用，强制四新API ELF与普通ELF的`nm -u`均为空。
尚无真实固件改频、热保护钳制、CPU/GPU频率切换、共享时钟并发或失败恢复
真机验收；GPU、V3D、视频编解码和DVFS策略仍未接入，`hardware_verified=false`。

## 固件时钟会话与恢复所有权（2026-12-22）

`firmware_clock_session_s`把底层改频封装为单时钟会话。`initialize`只复制已
验证的mailbox坐标和调用者`minimum..maximum`，不访问硬件也不占用时钟。
`acquire`在临界区登记全局clock ID所有权，读取固件limits，要求调用者范围
完全位于广告范围且当前配置频率也落在调用者范围内，然后只读保存
`original_hz`；读取失败或范围不符立即释放所有权，不锁存硬件FAULT。

`set_rate`只接受会话范围，调用底层受确认改频，并再次检查最终实际值在该
会话范围内；任何底层写入/确认错误或结果越界都会锁存会话FAULT，保留最后
一次已确认频率且不向调用者发布新`actual_hz`。同对象操作、第二会话或
未初始化对象分别返回BUSY/NODEV；取得后直到健康release或显式recover_close
成功，其他会话不能取得同一clock ID。

`release`只允许健康会话并恢复精确原频率；固件钳制到不同值会锁存FAULT而
不伪称恢复成功。`recover_close`只接受FAULT会话，在owner修复原因后再次
恢复原频率；成功才清除acquired/fault和全局所有权，失败保留两者供重试。
该层不重放旧业务请求，不改变热保护或电压策略，也不把恢复成功解释为持续
频率/电压保证。

`test_firmware_clock_session`覆盖参数、范围内外、正常/钳制、重复所有权、
写入错误、写后确认超时、实际值越过会话范围、恢复钳制、FAULT恢复、中断
与并发状态拒绝、注销保护及恢复后重新acquire。板级`raspi4b_cpu_frequency`
在该会话上实现original/normal/warning/critical显式执行器：start不改频，
warning/critical仅接受不高于目标的确认频率，original要求精确原值，
stop/recover必须恢复原值；独立模型覆盖安全/危险钳制、会话FAULT与控制器
FAULT的不同恢复路径、无效档位和busy状态。尚无真实CPU频率切换、电压/功耗、
热保护联调或长期测试，`hardware_verified=false`。

## PCM clock31 的精确速率事务

`bcm2711_cprman.c/.h`新增`bcm2711_pcm_clock_*`对象，只操作BCM2711 PCM
clock31的CTL `0x098`/DIV `0x09c`；只读`get_clock`现可观察id31，但通用
`enable_clock`明确以`-ENOTSUP`拒绝PCM，避免把“只规划上界”的旧入口当作
精确定频。调用者必须独占控制器/clock31、保持consumer停止并保证传入
`parent_hz`在整个会话持续稳定；本对象只接受Linux PCM父源集合中的xosc
(source1)或PLLD_PER(source6)，不修改PLL，不授予父时钟所有权。可选`ops.parent_hz`在初始化、改频、停机和恢复事务前后复核实际父频率；与租约值不符返回`-EAGAIN`并保留FAULT，仍不把它称为持续PLL锁。

分频求解要求`parent_hz*4096/requested_hz`为整数且位于MASH可表达的
`8192..0xfff000`范围，返回12.12编码和精确平均速率；不能精确表达的范围
直接`-ERANGE`，不截断成近似值。例如54MHz父源可精确产生1.536MHz、
2.304MHz和27MHz BCLK，750MHz父源可精确产生1.536MHz但不能精确产生
2.304MHz。非整数分频使用MASH order one，单周期存在抖动；本驱动只保证
配置寄存器所定义的长期平均频率，不把静态模型或寄存器读回当成已测模拟
时钟/波形。

set_rate只允许停止态；它先核对完整原CTL/DIV并保存外部漂移判断，随后
写无ENABLE的目标CTL、有界等待BUSY清除、写DIV并读回、写MASH/ENABLE目标
并等待BUSY置位，每一步都携带密码、屏障和读回。任一步失败只尝试一次原
配置恢复；恢复不确定时保留FAULT和映射。stop只清ENABLE并等待BUSY清除；
restore先确保停止、核对当前CTL/DIV，再恢复原GATE/源/分频；recover仅供
owner修复原因后显式恢复关闭，uninitialize要求健康、停止且原寄存器仍
一致。成功stop后保留已编程分频，可再次set_rate；不自动恢复或归还时钟。

`tests/clock/run_tests.sh`新增真实PCM clock模型：精确分频边界和内外部
不可表达速率、初始化REQ/BUSY/KILL/零分频/非法源拒绝、正常set_rate→stop→
另一速率→restore→uninitialize、三次CTL/DIV写入的前置/生效后/静默丢写/
部分损坏12组故障、持久写失败FAULT、BUSY卡死、set_rate/stop/restore漂移、
重启恢复及通用get_clock id31/旧enable ENOTSUP。22份错误源码全部编译成功
并被断言拒绝，前后基线通过；原CPRMAN分频、124个gate、固件limits和板级
观测全部回归。实际ARM64硬件配置构建真实driver库、普通ELF/镜像和强制
保留七API的独立ELF，普通镜像无PCM clock入口，独立ELF无未解析符号。
证据 `/tmp/sinxos-pcm-clock-manifest-20261221.json`。

仍缺真实父PLL独占/持续稳定provider、MASH逐周期抖动容忍和逻辑分析仪/
接收设备验收，也尚未把该clock对象接入`raspi4b_i2s_bus`的实际平台回调；
因此不能宣称I²S时钟或音频硬件完成。

只读参考快照位于 `/tmp/sinxos-spi-clock-contract-20261219/`：固件wiki
SHA-256 `1197d7f52ae2ce6b731bb1ea8e1fce93df4395983629994069e71d498160dd8b`，
Linux v6.12源 `299c8335d84cefbd1f02a6ef3cfbeb9d1f80593cdb894d69a456627d2ea48ac1`。

## BCM2835/BCM2711 AUX_ENABLES 共享门控

`bcm2835_aux_gate.c/.h` 为本项目 Apache-2.0 实现，通过默认关闭的
`CONFIG_BCM2835_AUX_GATE` 构建。三个门控位和寄存器偏移对照本地固定 Linux
6.6.0 参考树 `drivers/clk/bcm/clk-bcm2835-aux.c`（GPL-2.0+），本实现独立
编写，未复制或链接上游源码。调用者负责验证 8 字节 AUX 映射、独占寄存器并
串行化所有访问；此驱动只访问 `AUX_ENABLES` 偏移 4，不取得父时钟或引脚。

一个常驻控制器保存初始化时完整原值，每个租约只拥有 UART/SPI1/SPI2 之一。
取得租约先链接该位再核对整寄存器，因此读失败也会留下可恢复租约；使能、
停用和恢复均以完整当前值为基础做读改写，写后执行屏障和读回，其他位及
未知高位始终保留。失败不盲目回滚整寄存器，而锁存控制器/故障租约；只有
owner 修复原因后调用 `recover_release`，先确认所有非拥有位仍与跟踪值一致，
才单独归还原位并释放。另一个未故障租约不能替故障租约清除状态；健康释放
必须先恢复原位并确认寄存器未漂移，注销还要求无租约、无故障且完整回到原值。

`tests/clock/run_tests.sh` 以 ASAN/UBSAN 覆盖三租约交错读写、保留未知高位、
原位已启用、写前/写后/读回失败、外部位漂移拒绝覆盖、错误租约不能恢复、
恢复重试和注销保护。9 份错误源码均编译成功并被断言拒绝；配置隔离和
ARM64 真实库/普通镜像/强制八 API ELF 通过。尚无真实 AUX 外设、父时钟稳定
契约或真机门控验收。

bcm2711_cprman_acquire_fixed_clock / release_clock 提供禁用外设时钟的独占
固定父源租约：只接受未使能且非 VPU/PCM 的时钟，强制从常驻振荡器(source 1)
配置最快不超过上界的可表示速率，保存 CTL/DIV 并在失败时恢复；租约期间
拒绝第二租约、通用 enable 和回调替换。健康释放或显式恢复还原并核对完整
原状态，未文档化控制漂移、BUSY/MMIO 错误会保留 FAULT 与租约，不修改 PLL
或其他时钟。没有 GPIO、消费者、电源或真机波形/连续父源所有权。
主机测试增加于 tests/clock/test_cprman_lease.c；仍需板级适配器与真机验收。

2026-12-22，新增板级共享只读`raspi4b_vpu_range_observe`：I²C、normal SPI和
AUX SPI的显式范围适配器共用同一CPRMAN clock20观测，验证cprman身份、
base/oscillator、未fault、VPU启用/source/parent/rate及调用者min..max后才
发布observed。它不写VPU/PLL/gate、不取得时钟而不建立持续保证；firmware
limits、单次观测和固定/上界适配器都不能替代调用者对连续范围的证明。

## 固件时钟开关与恢复会话（2026-12-22）

`firmware_clock_get_state` 读取 `GET_CLOCK_STATE` 0x00030001，现按固件协议
解释 bit0 为启用、bit1 为时钟不存在并返回 `-ENODEV`，保留位非零返回
`-EIO`。`firmware_clock_set_state` 使用 `SET_CLOCK_STATE` 0x00038001 的两字
`clock_id,state` 请求，要求长度、ID、状态回显全部一致，并在写入后紧邻执行
GET 确认；不存在、保留位、状态不符、超时和确认失败均拒绝发布结果。

`firmware_clock_state_session_s` 为 rate/state 两种会话共享的全局 clock ID
所有权提供显式事务。`initialize` 无硬件访问；`acquire` 只读保存原始状态，
占用目标 ID 并阻止同时存在 rate 会话或其他 state 会话；`set` 写入前查
漂移、写入后核对响应和 GET，错误锁存 FAULT；`restore` 仅在无漂移时恢复
原状态并释放，`recover_close` 忽略当前漂移但只恢复原状态，不重放请求。
所有写操作拒绝中断上下文并保留 busy/owner 状态，防止失败后误释放。

`tests/clock/test_firmware_clock_state.c` 覆盖 stateless 参数/不存在/畸形响应/
未生效写入/确认失败及 state session 获取、漂移、写入故障、恢复、rate/state
互斥和中断拒绝。六份源码反向控制均编译成功并由断言拒绝；完整 clock 回归
已通过。真实时钟门控切换、并发使用者、父源稳定性和失败恢复仍需真机验收，
`hardware_verified=false`。

上述 clock-state 阶段的最终 ARM64 evidence ELF SHA-256 为
`693ea530e48f5159f9d9229a3fef2f33b35507a6003b47e630fed6b32b67c6df`，raw 镜像为
`83747489c9bdf357a4c0fd1be558eacb129dfe13f8de1219af6e968080841102`；
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-clock-20261222-arm64`。

## CPRMAN多路固定父源时钟组

`bcm2711_cprman_clock_group_s`在同一个已验证CPRMAN映射上预留控制器，并可
依次取得1..4路互不重复的非VPU/PCM外设lease；初始化只验证描述、范围和重复
项，不访问MMIO。每一路仍复制原CTL/DIV、从振荡器配置不超过各自上界的速率并
保持独立恢复状态，controller的reservation阻止普通单lease、enable和回调替换
夹入同一组事务。任意一路失败按逆序释放先前lease，输出速率仅在整组成功后
发布；回滚或健康释放遇到漂移/写故障时保留剩余lease、controller reservation
和组FAULT，显式重试继续清理而不重新配置已释放项。

`tests/clock/test_cprman_group.c`覆盖三路PWM/GP0/GP1取得与逆序释放、占用排斥、
中途写失败回滚、释放漂移保留与恢复重试、输出原子性及无MMIO初始化；4份源码
反向控制均编译成功并被断言拒绝，完整clock回归和真实ARM64链接通过。该层仍
要求调用者提供连续父源、consumer/GPIO/电源和板级串行化，不等于任一具体DSI
时钟已配置或显示硬件完成。

## PLLD DSI专用整数分频通道

`bcm2711_cprman_dsi_clock_s`为PLLD_DSI0/1（DT clock34/35）提供不修改共享
PLLD父速率的受控事务。initialize无MMIO；acquire要求PLLD启用且通道原本
DISABLE，读取PLLD当前速率，选择1..256最小整数divider使输出落在调用者给定
闭区间，保存CM_PLLD与通道原值，独占reservation，写divider、脉冲LOAD、核对
CM及通道回读后清除DISABLE，并再次核对PLLD未变化。输出仅在整次成功后发布。

release先核对共享PLLD速率与acquire时一致，漂移时不覆盖证据而保留FAULT和
lease；健康路径先置DISABLE，恢复原divider、脉冲LOAD并精确恢复CM后释放
reservation。写/回读/恢复失败保留可重试状态。该层是PLLD分频通道而非PLLD
根速率调谐器：若现有PLLD不能通过整数divider落入所需范围会返回ERANGE，绝不
暗中改坏使用PLLD_CORE/PER的其他消费者。测试覆盖精确与区间速率、启用通道
拒绝、单控制器占用、LOAD脉冲、写失败回滚、父PLL漂移和释放失败重试；4份反向
控制均被拒绝。仍缺DSI escape/pixel CM父源/consumer组合与真机时钟验收。

`bcm2711_cprman_acquire_dsi_clocks`在同一事务中继续取得 DSI escape/pixel：两路
CM 时钟必须原本关闭；escape 从已启用且稳定的 PLLD_PER 选 4.8 分数分频并核对
调用者区间，pixel 选择 DSI byte mux 并精确报告 PLLD-DSI/8。三路均保存 CTL/DIV，
成功才发布；PLLD_PER、CM 写失败或父速率变化时按 pixel→escape→PLLD通道逆序
回滚。健康释放先验证两路 CM 无漂移并恢复，再恢复 PLLD DSI 通道；失败保留整个
lease/reservation供显式重试。测试覆盖双variant、范围拒绝、运行中CM拒绝、三钟
回滚、CM漂移与释放重试；PLLD DSI累计8份反向控制。尚无电源域、GPIO、面板或
真实时钟验收。

Pi 4B板的默认关闭`RASPI4B_DSI`现在按电源会话→三钟取得→控制器识别→可选
视频的顺序管理该事务，并在停止时逆序归还。板级组合通过模型与ARM64链接；
真实电源域、PLLD/escape/pixel频率和面板时序仍未在硬件上验收。
