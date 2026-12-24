# BCM2711 BSC / I²C

`bcm2711_bsc.c` 是从 Apache NuttX FIFO 读写辅助逻辑适配的有界轮询核心，
保留原 ASF Apache-2.0 许可声明。固定参考版本：
[`6aa0d42834fc9ef61278eb396ad535ab3d4a67ea`](https://github.com/apache/nuttx/commit/6aa0d42834fc9ef61278eb396ad535ab3d4a67ea)，
来源文件：

- [`arch/arm64/src/bcm2711/bcm2711_i2c.c`](https://github.com/apache/nuttx/blob/6aa0d42834fc9ef61278eb396ad535ab3d4a67ea/arch/arm64/src/bcm2711/bcm2711_i2c.c)，
  SHA-256 `dc16dfa51ac31f24a2af446797b8d15d07d80148853373e4a343f5468d35f6ab`。
- [`hardware/bcm2711_bsc.h`](https://github.com/apache/nuttx/blob/6aa0d42834fc9ef61278eb396ad535ab3d4a67ea/arch/arm64/src/bcm2711/hardware/bcm2711_bsc.h)，
  SHA-256 `46c81d51651eb8a6c0f5681693b699cdf6ade00e7c1e3f0d8b254b820e038e33`。

寄存器、偶数时钟分频、DEL 约束及读传输 abort 行为还核对
[Linux v6.12 `i2c-bcm2835.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/i2c/busses/i2c-bcm2835.c)
（GPL v2），仅作协议参考，未复制 Linux 实现。

适配范围与契约：

- `CONFIG_BCM2711_BSC` 默认关闭，目前限制 ARM64、flat、单核。
  只编译公共核心；`CONFIG_BCM2711_BSC_MASTER` 可另选 OS master 适配。
  两者自身均不注册 `/dev/i2c*`，不启用节点、不改 mux/时钟或扫描地址；
  只有调用者显式使用下述通用 `I2C_DRIVER` 才创建字符节点。
  **尚无板级可写总线适配或真机验收**。
- 零初始化、常驻且不能复制控制器对象。所有调用由 owner 串行化，MMIO/
  时钟/relax callbacks 须有界且不重入。BSP 先核对活动 DTB、唯一至少
  `0x20` 字节的映射、引脚归属与接线、固定父时钟或持续有效的频率上界
  契约及外设停机条件。
  即使 FAULT 也必须保留映射、时钟、对象和 pin lease。
- `initialize` 只读：仅接纳 C=0、TA=0、FIFO 空且没有 DONE/ERR/CLKT
  的已停控制器。不会清掉其他 owner 的待处理状态，也不固定假设 150 MHz。
- `transfer` 接受 1–16 条 7 位、非保留地址、每条长度 1–65535、同一
  频率且最高 400 kHz 的消息，最后一条可读或写，之前必须全为写。
  多条间使用 repeated START，最后发 STOP；单条仍为 STOP 读写。
  请求的总 deadline 为 1–1000000 微秒，
  同时有有限轮询预算，时钟停滞也不会无界等待。长请求必须能在 deadline
  内完成，否则按超时处理。分频向上取偶数，范围 4–65534，实际频率
  不超过请求值；非零 DEL 严格小于 DIV/2，因此拒绝 DIV=2。
- 重复起始必须提供成对 `enter_transition/leave_transition`，只在最后
  最多 16 字节 FIFO 及下一阶段寄存器入队时屏蔽本地 IRQ/抢占，期间
  回调不能阻塞，也不调用 relax。其余长消息的 FIFO 处理保留中断。
  每个写阶段先等待 TA+TXW；不能用仅表示 FIFO 空间的 TXD 判断进入
  下一阶段。活动 DLEN 读值是剩余字节数，不按固定配置比较。
  前后检查 TA/DONE；错过 Sr 或无法区分的过快完成按错误处理，
  不把实际 STOP 分割后的事务报告为 Sr 成功。
- 16 字节 FIFO 助手有界，检查 NACK、CLKT、DONE/TA 不一致、短读及超额
  数据，DONE 后仍读取有效尾部。`result.bytes` 是 FIFO 拷贝量，**不是
  从设备 ACK 或事务原子性的证明**；错误前可能已经发出 START 或数据。
  `prefix_bytes` 是所有非最终写消息的 FIFO 拷贝量，`bytes` 只计最后消息。
- 成功或失败都尝试恢复原 C/DLEN/A/DIV/DEL/CLKT。对活动读，先在 ENABLE
  保持时 CLEAR 并等待 TA 清零，再停控制器、精确 W1C 和恢复配置；
  不在无法确认停机时重写活动配置。恢复另有 deadline 和轮询预算。
  `result.status/error` 保留清理前证据，`cleanup_error/restored` 单独记录。
- 恢复不确定返回 `-EUCLEAN` 并保留 FAULT，拒绝继续传输和解除对象。
  owner 核实排他条件后才能显式 `recover`，不自动重试外部事务，也不
  通过未知 GPIO 产生 bus-clear 脉冲。寄存器恢复不证明实际线电平、
  STOP 波形或从设备内部状态已经恢复。

读消息后接 Sr、组内频率变化、10 位地址、零长度探测明确拒绝；不能用
两条带 STOP 的操作替代 repeated START。BSC 不等于 HDMI DDC 控制器；
不能据此访问 firmware、显示或 camera 私有总线。

`bcm2711_bsc_master.c` 使用本树 `sinxos/libs/i2c/i2c_master.h`，提供
transfer/setup/shutdown 和显式控制器恢复。默认两个消息间有 STOP；
`I2C_M_NOSTOP` 才请求 Sr，下一条的 `I2C_M_NOSTART` 隐含上一条不发
STOP，并合并同地址/方向/频率片段。最后一条 NOSTOP 拒绝，不跨 API
调用保留活动总线。一次最多 16 个输入描述符；长度为有符号 `ssize_t`，
负值、空 buffer、合并后超过 65535 字节及未知 flags 均预先拒绝。

全部 STOP 分组、核心时钟/协议预检及合并片段的内存申请在首次 MMIO
之前完成；中途申请失败会释放已申请内存。只为合并片段申请暂存，写
gather、读 scatter，出错只回填实际收到的字节。普通单片段直接使用
调用者 buffer。全部分组在同一 mutex 内，传输共用一次总 deadline，
清理仍有独立有限预算；mutex 等待另设 1–1000 ms 限额。
`completed_messages` 只统计完整成功的组，`last` 保留最后核心结果。
这些诊断字段仅在 clients 静默后读取。

对象须常驻且零初始化，BSP 在 clients 全部静默后注册/解除，并持续
持有映射、时钟、pin lease。mutex 初始化失败不发布对象；destroy
失败保留对象，初始化失败但 identity 非空时也须显式解除后才可复用。
unlock 失败将整个对象隔离，拒绝继续传输、恢复或解除，需外部 OS
恢复，不能让另一 task 重试不确定的 unlock。控制器 FAULT 则保留
mutex 可用，owner 核实资源后才能显式 `bcm2711_bsc_master_recover`。
通用 `I2C_RESET` 返回 `-ENOTSUP`：寄存器恢复尚不能实现其物理总线
复位契约。该适配尚无 BSP 调用，也不自动创建设备节点或实际客户端。

板级已增加默认关闭的 `CONFIG_RASPI4B_I2C_RESOURCES`，对应
`bsp/arm64/raspi4b/src/raspi4b_i2c_resources.c`。纯函数
`raspi4b_i2c_resources(fdt, size, bus, result)` 在不访问 MMIO 的前提下
校验直接 BSC0/1/3/4/5/6 的 DTB 描述：板型、全部祖先状态、固定地址/
有限范围和直接 `/soc` 同级窗口冲突、GIC IRQ149/level-high、
唯一 CPRMAN VPU clock20、GPIO provider、默认 pinctrl、合法 SDA/SCL
组合及已启用节点的各 pinctrl 状态、GPIO consumer 和 hog 冲突。
归一化旧式 `brcm,pull` 与 generic bias 编码，保留未指定 pull；
未知电气配置不静默丢弃。输出仅在全部成功后发布，DTB 始终不修改。
DTB aliases/symbols/overlay 元数据不会当作 GPIO consumer。

资源结果只是描述，**不是 MMIO/clock/pin lease**，不注册总线、不发
IRQ、不启用节点或扫描地址；GPIO0/1 及非排针 pin 的描述也不授予
firmware/camera 总线归属。`frequency` 是请求总线速率，未由 DTB
推导或声称稳定父时钟。muxed i2c0mux 和 HDMI DDC 仍需各自接入。
GPIO 的 DTB 原始范围单独保留：当前基础 DTB 仅给出 `0xb4`。BSP
只读 pinctrl 已增加独立窗口策略，在固定板型/地址、完整范围和冲突
检查后显式允许 BCM2711 pull 跨度到 `0xf4`，同时保留原始长度并报告
来源；详见 [pinctrl README](../pinctrl/README.md)。该策略不在 I²C
资源解析时自动执行，也不授予 I²C pin lease，真机仍待核对。
基础串口还有待固件修补的 pinctrl
占位值，启用 I²C 前必须检查固件最终的运行时 DTB。

后续须补实际稳定时钟占用和 pin lease、启动时的 BSP 客户端/节点注册、
共享 IRQ/DMA，以及指定外设的线电平、Sr/STOP 波形、clock-stretch、
收发及错误恢复验收。

## 板级资源生命周期

默认关闭的 `CONFIG_RASPI4B_I2C_BUS` 组合实际 DTB resources、BSC OS
master 和公共 pinctrl，源码位于
`bsp/arm64/raspi4b/src/raspi4b_i2c_bus.c/.h`。这是资源接入与关闭路径，
**尚没有能提供连续时钟保证的实际 platform provider 或启动调用**，
因此仍不代表真实板级总线已接纳。

调用方提供唯一共享的 pinctrl、明确的原始 pin 状态、与 DTB 精确
匹配的 MMIO/ops，以及常驻 platform acquire/release。platform 必须
保证控制器/firmware 排他归属、接线与整个 clock range 内的电气/
DEL 时序，并在整个使用和恢复期间持续提供非零频率范围；固件范围
采样不能替代它。acquire 部分失败也调用 release；release 返回失败
必须继续保留 lease 和保证，不能边失败边撤销仍在使用的父时钟。

顺序为纯校验 → platform lease → 只读确认 BSC 已停并保存状态 →
整组 pin claim → 按 DTB apply mux/pull → 发布 master facade。
未指定 pull 时保留显式原状态。固定范围选择 fixed constructor，
可变范围选择 ceiling constructor。初始化不发外部事务，设备请求
不得超过 DTB 频率。BSP 现有只读 pin writer 没有改变：需要改 mux
时仍返回 EPERM；已被固件正确配置的引脚可在明确归属后零写入接纳。

客户端全部静默后，由 BSP close：先确认 BSC 停机并解除 master，
再只读核对当前 pin 组、恢复/释放 pin，最后释放 platform。检测到
外部 mux/pull/已知输出电平不一致、恢复失败或 mutex 释放不确定时保留必要
资源和故障状态。普通 close 不清故障；owner 核实排他归属和原因后
才可 recover_close，只恢复并关闭、不重发事务或恢复客户端。
mutex unlock 故障仍需外部 OS 恢复。facade 的 I2C_SHUTDOWN 返回
EPERM，避免客户端越过 BSP 的完整资源关闭；通用 I2C_RESET 仍不
冒充物理 bus-clear。BSP 不自动注册 `/dev/i2c*` 或启用任何节点。

## 通用字符设备上层

默认关闭的 `CONFIG_I2C_DRIVER` 编译 `drivers/i2c/i2c_dev.c`，通过
`i2c_register(master, bus)` 把已有 `i2c_master_s` 注册为
`/dev/i2c0`..`/dev/i2c99` 的 0666 字符节点，并以
`i2c_unregister(master)` 显式撤销。总线号非法、master 空、缺少 transfer
回调、同一 master 重复注册或同一路径已被占用均拒绝；底层注册失败时回滚
临时对象并释放路径占位。

`I2CIOC_TRANSFER` 只接受 1..16 条消息；每条长度为 0..65535，非零长度
必须有 buffer，只允许 `I2C_M_READ`、`I2C_M_TEN`、`I2C_M_NOSTOP` 和
`I2C_M_NOSTART`。描述符全部预检通过后才进入每节点 mutex，再调用
`I2C_TRANSFER`；下层返回负数原样传播，正数按成功归一为 0。上层不把
10 位地址或零长度探测冒充 BSC 核心能力，仍需下层按自身约束拒绝。

`CONFIG_I2C_RESET` 打开时，`I2CIOC_RESET` 要求参数为 0 并按同一 mutex
串行化；master 无 reset 回调返回 `-ENOTSUP`，下层正返回值视为协议错误
并归一为 `-EIO`。未启用配置时该命令返回 `-ENOTTY`，BSC master 的 reset
仍按前文固定返回 `-ENOTSUP`，不冒充物理 bus-clear。

全局短 spinlock 只保护节点列表、引用、打开计数和发布/注销状态；每节点
mutex 负责 open/close/transfer/reset 与注销排空，不能在临界区内调用
分配器、VFS 或下层回调。open 取得文件持有引用，ioctl 另取临时引用，
因此注销后迟到的回调不会解引用已释放对象；`f_priv` 在 close 成功清理。
有打开句柄、仍在发布或正在注销时，`i2c_unregister` 返回 `-EBUSY`；没有
打开句柄时先标记 retiring、排空节点 mutex，再调用 VFS 注销。

文件系统注销出不确定错误时，路径和 master 进入 quarantined 状态，保留
原对象和占位，不再允许打开/传输，也不安全地重新发布同名节点；调用者
不得把失败当作路径已空闲。正常注销会清空 inode 私有指针并使迟到 open
返回 `-ENODEV`。mutex lock/unlock 失败使节点进入 fault，后续操作返回
`-EUCLEAN`，close 只释放句柄，owner 注销后不得继续使用 master；若 OS
mutex 本身不确定，仍须外部 OS 恢复，不能视为自动复位完成。外部 unlink
同样会隔离节点，避免绕过 owner 的生命周期。

该上层目前没有 BSP 启动调用，默认配置不会出现 `/dev/i2c*`，也没有
信号线、波形、从设备或热插拔真机证据。它只是供后续实际 platform
provider/bus 接入调用的通用字符接口，不改变板级 DTB 启用状态。

默认关闭的 `CONFIG_RASPI4B_I2C_DEVICE` 在
`bsp/arm64/raspi4b/src/raspi4b_i2c_device.c` 中组合上述字符上层与真实
板级 bus 生命周期。initialize 先调用 `raspi4b_i2c_bus_initialize`，只有
完整 resources/BSC/pinctrl/platform 总线 ready 后才调用 `i2c_register`
发布 `/dev/i2cN`；字符注册失败会立即关闭完整 bus，若此次清理也失败，
对象保留 `ready=true` 供 owner 调用 recover_close。初始化过程不执行任何
transfer、reset 或地址扫描。

close 先注销字符节点；仍有打开句柄或注销失败时 bus 和节点保持原状。
若注销返回 `-ENOENT`，说明前一次故障已移除上层节点，组合层继续关闭
bus。字符节点成功注销后，bus 关闭失败会保留 BSC/pin/platform 资源，
只能按前文生命周期执行 recover_close；成功后清零整个组合对象。此层
仍要求调用者提供实际 platform 的排他控制器、接线和持续父时钟保证，
没有 boot 入口、可写板级 pin policy 或真机外设验收。

## 可变父频率的上界模式

固定父频率入口保留，新增 `bcm2711_bsc_initialize_ceiling` 及
`bcm2711_bsc_master_initialize_ceiling`。后者将已有 config 的
`parent_hz` 解释为调用方保证的上界。调用方必须保证整个对象使用、
失败和恢复期间始终满足 `0 < parent <= ceiling`；单次 CPRMAN
采样或固件 max 查询不能替代此保证。这些入口不写父时钟，也不取得
clock/pin lease，当前没有 BSP 运行调用。

分频按上界向上取偶数，`frequency_ceiling` 向上取整报告频率上界；
`frequency_is_ceiling=true` 时 `actual_frequency=0`，避免把上界
报告为实际频率。固定模式保留旧 `actual_frequency` 语义，同时填写
向上取整的上界。父频率下降可能使操作变慢，独立时源的总 deadline
仍生效；DEL 和完整频率范围内的电气时序仍须单独论证和真机验收。

协议参考固定 Raspberry Pi 下游提交
[`fefecb86ee4660ce19924b2d36c61c8e5a9e883e`](https://github.com/raspberrypi/linux/commit/fefecb86ee4660ce19924b2d36c61c8e5a9e883e)：
[`clk-bcm2835.c`](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/clk/bcm/clk-bcm2835.c)
的 VPU 路径读取 firmware CORE 最大频率；
[`i2c-bcm2835.c`](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/i2c/busses/i2c-bcm2835.c)
核对偶数分频及向上报告频率。两份文件 SHA-256 分别为
`7d2b27217d095ce025af4313213423706c30ab847e58fa6f573baecdafa27fa9`、
`c3c075971d3a12407ff1a69cc6b4ec66772c4141f482f1661f8753673a2907a3`。
仅核对协议/布局，未复制 GPL 实现，也未把该下游策略当成本板固件
已提供连续上界保证的证明。

验证：

```sh
./tests/i2c/run_tests.sh
```

ASAN/UBSAN 模型直接链接实际核心，覆盖 691 个单消息和 1556 个 Sr
MMIO 故障用例，含部分生效/持续错误/静默丢写、FIFO 边界、16 消息链、
再次调用、地址/实际阶段/数据/guard 核对、两处 STOP 竞态、NACK/CLKT、
短读/超额数据、活动读 abort、deadline、停滞时钟预算及恢复隔离。
Sr 模型按每 4 次 status read 推进一步字节，还可强制 STOP 竞态；
**该模型假设不能证明真机可满足时序**，不模拟真实电气或从设备。
上界模式另覆盖 30 组 parent/request（含 `UINT32_MAX`）、不可表示时
无 MMIO、以乘积不等式检查向上报告、三消息 Sr 及恢复。两种 OS ABI
也覆盖上界 constructor、两消息 Sr 和失败清理。三份隔离源码把上界
当固定频率、声称非零 actual 或向下报告上界，均编译成功且被断言拒绝。

OS adapter 测试复用同一 MMIO 模型和真实 core，分别编译 I2C_RESET
开/关两种 ABI，检查 STOP/NOSTOP/NOSTART、跨组全部预检、共用 deadline、
部分读回填、两处申请失败、mutex init/lock/unlock/destroy 失败及控制器
FAULT/显式恢复。原两份清理/abort 反向控制仍保留历史证据；新增四份
隔离源码分别误用 TXD、延迟分组预检、为每组刷新 deadline、错误时回填
全部数据，均编译成功并被断言拒绝。ARM64 驱动库编译及 `nm` 核对通过
（`_build/raspi4b-i2c-core/drivers/libdrivers.a`）；配置拒绝缺依赖/SMP。
另以链接参数 `--undefined=bcm2711_bsc_master_initialize` 及
`--undefined=bcm2711_bsc_master_initialize_ceiling` 强制纳入两种 adapter 入口，
完整 ARM64 ELF 链接通过，`nm -u` 无未解析符号；该 CLI 基线 ELF 仅作
链接证据，不用于真机加载。
尚无 BSP 运行调用和真实总线验收，不能称为 I²C 硬件支持完成。

字符上层模型由 `test_i2c_dev.c` 在 `I2C_RESET` 开/关两种 ABI 下直接
链接真实 `i2c_dev.c`，覆盖路径 0/9/99、重复 master/路径、初始化/分配/
VFS 注册失败回滚、打开引用与忙注销、描述符全部拒绝条件、正返回归一、
reset 开关、lock/unlock 故障隔离、并发 transfer 串行化、注销期间迟到
open 和 VFS 失败后永久隔离。八份错误实现均编译成功并被同一测试拒绝；
两份真实 ARM64 配置均编译 `i2c_dev.c` 一次，普通镜像没有上层或 master
入口，强制四 API ELF 使用 `--undefined` 保留 `i2c_register`、
`i2c_unregister` 及 BSC master initialize/uninitialize，链接后无未解析
符号。该证据仍不表示板级注册或真机总线已验收。

板级组合测试由 `test_bsp_device.c` 使用真实 `i2c_dev.c` 和
`raspi4b_i2c_device.c`，以可控 bus 生命周期模型覆盖初始化失败、字符注册
失败回滚及二次清理失败、打开句柄忙关闭、先注销后关 bus、上层 unlock
故障后第二次 `-ENOENT` 恢复、bus close 失败后的 recover_close。五份错误
实现均编译成功并被测试拒绝。真实 ARM64 配置编译该组合层一次，普通镜像
无组合/bus/上层/master 入口，强制保留三个 device API 的 ELF 实际带入
resources、bus、BSC master 与字符上层且 `nm -u` 为空；仍无板级调用或
真实外设波形验收。

板级资源测试也由 `run_tests.sh` 运行：57 个独立 fixture 用例；可选
传入当前基准板的基础 DTB 路径后为 75 个用例，额外核对 15 个真实
pin group 描述。传入基础 DTB 时先确认禁用总线被拒绝，再验证启用
总线但保留未修补串口占位值仍被拒绝；其余合法绑定测试只在内存副本
中排除该串口 owner、选择 bus/pin group，**从未保存或应用到测试板**，
不能据此声称真实运行时 DTB 已接纳。三种移除 pull 转换、引脚冲突
检查和 MMIO 冲突检查的隔离源码均编译成功并被断言拒绝。
默认关闭/缺 DTB 依赖拒绝及强制链接板级解析器的完整 ARM64 ELF 均通过；
该 ELF 仍只作链接证据。

生命周期测试由同一脚本运行，两种 I2C_RESET ABI 各有 676 个跨资源
故障用例，直接链接实际 DTB/core/master/pinctrl，含 MMIO 部分写、
丢写、持续错误、mutex 和 provider 失败、初始化反向清理、关闭顺序、
原寄存器/相邻 pin 恢复及重新初始化拒绝。每种 ABI 有 106 个注入
落入不可软件解除的 mutex 状态，先断言 recover_close 拒绝且未释放
资源，再丢弃整个独立的模拟 OS/设备；这不是自动复位的实现或验收。
另覆盖 disabled DTB、错误映射/原状态、未知输出 latch、初始 ENABLE/
TA、fixed/ceiling、未指定 pull、只读 provider 的拒绝/零写接纳、
外部 mux 变化和非规范 provider 正返回值。五份隔离源码提前释放
platform、忽略 pin 变化/MMIO 绑定/BSC 关闭失败、强制 fixed 模式，
均编译成功且被断言拒绝。新 adapter 已强制纳入完整 ARM64 ELF，
`nm -u` 无未解析符号；没有生成或加载实际 I²C 真机诊断镜像。


2026-12-19，纯DTB的provider、pin归一化、pinctrl/GPIO/hog与直接/soc
MMIO冲突逻辑提取为BSP内部 `raspi4b_bus_dtb`，供I²C和normal SPI共用。
I²C公开结构和两pin/合法SDA-SCL规则保持，继续保留原始GPIO范围、仅成功
发布输出；额外拒绝MMIO exclusive-end溢出。75个实际基础DTB用例、两种ABI
的实际core/master及各676个生命周期故障场景回归通过。该重用没有增加
实际clock/pin provider、写入授权或运行调用，I²C真机缺项保持。

2026-12-22，新增默认关闭的 `RASPI4B_I2C_BOARD` 组合及只读
`raspi4b_i2c_vpu_clock` 范围适配器。`raspi4b_i2c_vpu_clock_initialize` 只
安装I²C platform acquire/release回调，不访问MMIO；调用者必须显式提供经过
论证、覆盖整个会话及失败恢复期间的连续VPU范围`minimum_hz..maximum_hz`。
acquire只接受DTB资源中的CPRMAN clock20，读取已初始化CPRMAN的VPU状态/父源/
速率，拒绝CPRMAN fault、未启用/无效源、零速率或范围外观测，并把调用者范围
交给BSC master选择固定(范围相等)或持续上界(范围不同)模式。release再次读取
并核对观测，范围外/读取/CPRMAN fault返回错误且保留`acquired`和`fault`供修复
后重试；它不写VPU、PLL、gate或任何外设时钟，也不把单次观测或固件limits
当作连续lease。

`raspi4b_i2c_board_initialize` 把同一配置组合到真实BSC资源：校验fDT/bus和
从1..6、CPRMAN/引脚provider后启用受限板级pinctrl写入口，读取SDA/SCL精确
原状态；绑定0x20 BSC窗口的有界getreg32/putreg32+DSB、ARM generic timer
`now_us`、1µs relax及`up_irq_save/restore` transition回调，再把实际资源、
原始pin、poll/timeout/mutex限额和VPU platform交给`raspi4b_i2c_bus_initialize`。
初始化不发送总线事务、不注册`/dev/i2cN`、不启用禁用DTB；bus部分清理失败会
保留board身份和fault，`close`要求健康或清除后成功，`recover_close`只清理
不重放事务。`raspi4b_i2c_board_initialize_board`显式使用当前FDT和全局
CPRMAN，并采用100000 poll、100ms timeout及100ms mutex限额；连续VPU范围
仍必须由调用者给出。11份反向控制覆盖错误clock20、范围漂移、重复acquire、
错误关闭/恢复、保留初始化状态丢失、状态隐藏、MMIO越界和helper忽略契约。
真实I²C收发、电气/DEL范围、Sr波形及引脚接线验收仍未完成。

2026-12-22，新增默认关闭的 `RASPI4B_I2C_NODE` 与
`RASPI4B_I2C_BOOT`，补上单板级BSC到字符节点及late-init显式注册组合。
`raspi4b_i2c_node_initialize` 先完成带显式VPU父源范围的board生命周期，
只有ready后才把其`i2c_master_s`注册为`/dev/i2cN`；注册失败时关闭board，
若二次清理也失败则保留node/board并返回`-EUCLEAN`，只能经
`recover_close`释放。健康`close`先注销节点再关闭board；存在打开句柄或
注销失败时保留两者，不绕过上层引用直接释放MMIO/pin。对底层已经故障但
节点仍注册的对象，`recover_close`也先注销节点，再调用board的故障恢复
关闭，既不重发I²C事务，也不把健康节点误送到仅接受故障状态的恢复接口。

`raspi4b_i2c_boot_initialize` 以固定的250..500MHz连续VPU父源契约逐个
尝试BSC0..6：`-ENODEV`表示当前FDT禁用该节点并跳过，任一其他错误回滚
此前成功节点；若回滚清理失败，则保留`mask`、`fault`与静态组合并报告
`-EUCLEAN`，供`boot_recover_close`重试。shutdown按逆序处理节点；恢复时
依据节点状态读取board的`fault`，对健康节点调用健康关闭，仅对实际故障
节点调用恢复关闭。设备状态查询只发布软件计数与错误，不触碰硬件。
late-init在firmware/CPRMAN和UART注册之后调用`raspi4b_i2c_boot_start`，
不在中断上下文操作，也不扫描从设备、打开客户端或改变DTB。

`test_bsp_device.c` 覆盖node的注册后发布、忙打开、先后顺序、注册回滚、
二次清理保留、外部board故障恢复；`test_i2c_boot.c` 覆盖BSC0..6枚举、
disabled跳过、父源范围契约、部分失败回滚、清理顺序、混合健康/故障关闭、
清理失败恢复、状态与正返回/状态查询错误传播。7份node和12份boot反向
实现均编译成功并被断言拒绝；完整I²C回归与Pi 4B配置隔离通过。启用
`I2C_DRIVER`、`RASPI4B_I2C_NODE`、`RASPI4B_I2C_BOOT` 的ARM64构建生成
真实库、普通ELF、raw镜像和强制十API ELF；普通镜像的late-init确实调用
`raspi4b_i2c_boot_start`并拉起node/board链路，两个ELF均无未解析符号，
关闭节点配置的基线镜像不编译或包含入口。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-node-boot-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-node-boot-20261222-reverse`。
参考SD-root DTB中`i2c0mux`及全部BSC节点仍为disabled，因此启动组合在该
DTB上不会发布任何节点；持续父源契约、受控DTB/overlay、接线、DEL/电气、
指定外设收发/恢复和真机节点仍未验收，`hardware_verified=false`。

2026-12-22，新增显式`i2c0mux`通道支持。`raspi4b_i2c0mux_resources`只
接受Pi 4B `/soc/i2c0mux`、启用的直接BSC0父节点和对应子通道，要求
`i2c-mux-pinctrl`、精确`i2c0\0i2c_csi_dsi`状态名、两个唯一子reg0/1、
正确`i2c-parent`及两套合法pin group；通道0选择`pinctrl-0`的GPIO0/1
ALT4，通道1选择`pinctrl-1`的GPIO44/45 ALT5。两套状态都做结构/电气
校验，但冲突扫描只针对所选通道，并同时排除同一物理控制器BSC0与mux
包装节点，避免把互斥状态自身判为冲突。

`raspi4b_i2c_board_initialize_mux`与`raspi4b_i2c_node_initialize_mux`
要求调用者显式给channel0/1，物理bus仍为BSC0并发布`/dev/i2c0`；不按
Linux别名、两状态同时存在或当前pin电平猜通道，也不提供自动boot，
因为两个路由共享同一控制器和字符路径。直接节点若与已启用mux并存会被
pinctrl冲突检查拒绝。board状态报告`muxed`，node关闭/恢复仍先注销再释放。
79个DTB资源用例及board/node显式通道生命周期用例通过；18份反向控制
（mux资源、board、node）
全部编译成功并被断言拒绝；完整I²C回归、配置隔离及启用BSP ARM64普通ELF/
raw镜像/强制三mux API ELF通过，普通镜像含三个实际入口且`nm -u`为空，
强制ELF无未解析符号。参考SD-root DTB的i2c0mux为disabled，尚无受控
overlay、通道切换上电时序或真实i2c0/i2c_csi_dsi收发验收，
`hardware_verified=false`。

I²C显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_I2C_CLI`与`--i2c-cli`专用构建。`i2c status|open|read|write|close`复用已注册的`/dev/i2c0..6`和`I2CIOC_TRANSFER`，显式选择7位地址与100..400kHz频率；读写各执行一次有界1..32字节传输，所有参数在ioctl前验证，不扫描、不reset、不自动重试，不在启动时访问总线。完整I²C回归（新增shell单元及5项反向控制、原有资源81场景、总线676故障、BSC 1556 MMIO场景）、配置隔离、清洁`--i2c-cli`869步和默认844步ARM64构建、启用镜像包含i2c命令与boot状态入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-cli-20261224-arm64`。尚无真实排针接线/电平、外设ACK/寄存器读写、i2c0mux物理通道、时钟漂移、热插拔或长期压力验收，`hardware_verified=false`，全部20类硬件目标仍未完成。


I²C组合传输阶段（2026-12-24）：`i2c xfer TXHEX RXCOUNT`在已打开会话上发起一次二消息事务，第一段写带`I2C_M_NOSTOP`，第二段带`I2C_M_READ`，由底层BSC master保持片选并执行repeated START；写/读长度均限制1..32字节，全部参数在ioctl前校验。命令不扫描、不拆为独立STOP事务、不自动重试，错误和既有失败恢复语义原样传播。完整I²C回归（新增xfer单元及8项shell反向控制、BSC 691/1556 MMIO场景、master STOP/NOSTOP/NOSTART、总线676故障与资源81场景）通过；尚无真实目标ACK、排针电平、repeated START波形或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。