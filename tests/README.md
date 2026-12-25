# 测试说明

本目录包含 SinxOS 自有的树莓派 4B 主机、QEMU 及显式启用的真机测试；构建和镜像工具见
[scripts/README.md](../scripts/README.md)。以下命令在仓库根目录运行。
除下述真机入口外，脚本使用临时文件和一次性镜像，不应传入实体 SD 卡。
QEMU 测试通过不代表真机行为、实际电气连接或断电恢复已经验证。

当前项目采用真机优先的迭代流程：先做相关主机测试和真机配置构建，
再在已确认且有备份的 Pi 4B 上验证，不要求每轮先运行 QEMU。
下列 QEMU 脚本仍可用于可丢弃镜像及故障注入，不能改为操作实体卡。
真机准备、串口和从 SD 加载镜像见[硬件指南](../docs/rpi4b-hardware.md)。

按功能分类的用例、人工/自动化状态和验收要求见
[功能回归测试用例清单](./regression-test-cases.md)。

## 依赖和约定

构建依赖 CMake、Ninja 和 `aarch64-none-elf` 交叉工具链，选项和输出目录见
[构建说明](../scripts/README.md#构建-cli)。测试还需要 Bash、Python 3、
支持 `raspi4b` 的 `qemu-system-aarch64`、`dtc`、`fdtget`、`fdtput` 和常用 GNU
命令行工具。`dtinfo` 测试需要主机 GCC 的地址及未定义行为 sanitizer，
以及 `aarch64-none-elf-nm`。镜像和 FAT 测试需要 `dosfstools`、
`mtools`；Python 测试还使用 `mdir`。

QEMU 脚本默认从 `PATH` 查找 `qemu-system-aarch64`，可设置
`QEMU_BIN=/path/to/qemu-system-aarch64`。先运行对应的构建命令；
不同测试使用不同的 QEMU 内核，不能相互替代。测试会输出通过信息或
具体错误，非零退出码表示失败；部分用例使用 `timeout` 正常结束 QEMU。
构建脚本隔离不同目录的配置；相同目录的脚本构建会互斥，直接调用
CMake 不参与该锁。

`./tests/gpio/run_tests.sh` 直接链接实际 GPIO、公共 pinctrl、BSP 只读快照及
GPIO DTB 校验代码，使用 ASAN/UBSAN。pinctrl 包含 383 个 MMIO 故障用例、
跨寄存器/bank 边界、共享字段、已占用/保留 pin、复制 lease 拒绝、未知
latch 禁写、已知 latent latch 恢复、自动回滚和恢复失败后的占用保留；
BSP 模型还核对最小映射、pull 保留编码、部分快照及固定拒绝写回调。
GPIO DTB 模型验证绑定 pinctrl/存在占用时重新初始化不清掉活动映射。
同一脚本可传基础 DTB，窗口/prepare 部分共 48 个用例，核对精确
`0xb4` legacy 策略与完整 `0xf4` 尾部范围、gpiomem 别名、未知冲突、
来源一致性、DTB/失败输出不变和真实 BSP 共享绑定；不访问物理 MMIO。
`./scripts/build_rpi4b_cli.sh --pinctrl-test` 编译独立真机只读镜像；
先输出 `PINCTRLWINDOW` 的原始/访问长度和来源，
`PINCTRLTEST PASS mode=hardware-readonly pins=26 error=0` 只证明该次
快照读取成功，不验证复用/上下拉/输出写入或实际电气行为。

`bash tests/spi/run_tests.sh` 直接链接真实normal SPI公共核心和独立设备侧
FIFO/移位模型，ASan/UBSan共494场景：四模式/两片选、1..65535长度、64字节
TX/RX满载、原地/dummy/discard、分频及65536零编码、非法参数/只读准入、
37处MMIO两种写入故障、初始化读失败、有限冻结时钟/倒退/超时/晚字节、
额外RX/丢写、失败资源保留与显式恢复。测试不使用真实MMIO或外部接线。
16种错误变体全部编译并被断言拒绝，整体前后未修改基线通过；操作预算故障由
独立模型的有限操作上限捕获。配置回归检查默认关闭和3种非法平台拒绝。
两个ARM64配置的实际SPI库/正常镜像和独立四API ELF链接通过、无未定义符号；
正常ELF没有SPI对象/调用，既有RWX告警保留。证据索引为
`/tmp/sinxos-spi-core-manifest-20261219.json`。已有独立BSP纯DTB资源校验；尚无实际clock/pin provider、
OS master或真机收发，模型不等于SPI接口验收。

同一SPI脚本还编译真实BSP/shared DTB/libfdt，默认105个只读用例；可选传入
`_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb` 扩展为130个。覆盖五控制器/
四mode、35条信号路由、原生CS零占位、显式单双外设、IRQ/clock/MMIO、祖先
状态、未知能力/电气设置、全部pinctrl状态及GPIO consumer/hog冲突、64位
exclusive-end溢出、DTB及失败输出不变。基础DTB的禁用节点、GPIO CS/CS输出
复用、缺外设以及未修补UART占位依次拒绝；成功变体仅在内存禁UART/添加测试
外设，绝不部署。17种错误源码编译后被断言拒绝，前后基线通过；三种ARM64库/普通镜像与独立
资源/生命周期API ELF链接通过，shared只编译一次。shared helper同时由原I²C
完整回归验证，证据见
`/tmp/sinxos-spi-dtb-manifest-20261219.json`；无新增真机支持声明。

SPI任务序列接口另在最小和全部可选描述字段两种ABI各运行485/489用例，
直接链接真实master/core和同一独立FIFO模型：连续CS组、全请求TX快照、重叠
缓冲、部分RX、设备完整ID/模式/频率、16片段/65535总字节、全组预检/分配
失败、37/74处单/双组MMIO边界的两种写入效果、总期限和时钟倒退、关闭/
恢复与mutex隔离。每ABI四个mutex不确定场景只断言隔离并丢弃独立模拟OS，
不宣称软件恢复。20种错误源码各在两ABI编译且被断言拒绝，前后基线通过。
配置default-off/五种非法依赖或平台拒绝、三种ARM64库/普通镜像和独立五API
ELF通过。`bcm2711_spi_master_transfer`使用现有OS序列描述并返回错误，
不发布通用spi_dev_s或字符节点；正常ELF没有SPI调用。证据
`/tmp/sinxos-spi-master-manifest-20261219.json`，未新增真机支持声明。

`./tests/i2c/run_tests.sh` 直接链接实际 BCM2711 BSC 核心，运行 691 个
单消息及 1556 个 Sr ASAN/UBSAN MMIO 故障用例，以及 FIFO/地址/频率
边界、16 消息链、deadline、停滞时钟预算、STOP 竞态、NACK/CLKT、
短读/超额数据、读 abort 和恢复失败隔离。OS master 测试复用真实
core/MMIO，覆盖本树 STOP/NOSTOP/NOSTART 语义、跨组全部预检、共用
deadline、部分接收回填、申请失败及 mutex/硬件隔离恢复；
I2C_RESET 开/关 ABI 均运行，通用 reset 不冒充物理 bus-clear。
另覆盖条件性父频率上界模式的 30 组 parent/request、向上报告及
不可表示时无 MMIO；core 三消息和 OS 两消息 Sr 都检查
`frequency_is_ceiling=true`、`actual_frequency=0`。三份误用固定
频率/非零 actual/向下报告的隔离源码均编译成功且被断言拒绝。
同一脚本还运行 `raspi4b_i2c_resources` 纯 DTB 的 57 个用例；可选参数
`_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb` 扩展为 75 个，核对
六个直接 BSC 控制器、15 组真实 pin 描述、CPRMAN/IRQ/MMIO、状态、
旧/新 pin 编码、GPIO/hog/pinctrl 冲突及错误时输出不变。基础 DTB
中的禁用总线和未解决串口占位值必须拒绝；正向变体只修改内存副本，
不会保存/应用到测试板。I²C 结果保留原始 GPIO `0xb4` 范围；
只读 pinctrl 的独立窗口策略已实现并通过上述模型，真机仍待核对。
该结果不授予实际资源归属或证明父时钟稳定。
当前公共核心、OS adapter 与字符上层均默认关闭且 ARM64 链接通过；板级没有
启动调用，未注册实际总线，无从设备/波形验收；详细限制见
[I²C README](../drivers/i2c/README.md)。

同一 I²C 脚本还直接链接实际 resources/core/master/pinctrl 测试板级
生命周期，两种 ABI 各运行 676 个跨资源故障用例，核对 platform
部分获取失败、固定/上界时钟模式、pin claim/apply、初始化回滚、
先停 BSC 后恢复 pin 再释放 platform、故障保留及显式 recover_close。
初始 ENABLE/TA、DTB/映射/原状态、未指定 pull、只读 pin provider
拒绝和零写接纳、外部 mux 变化及 provider 正返回值也有覆盖。
每种 ABI 的 106 个 mutex 隔离场景只在断言无法软件解除后丢弃独立
模拟 OS/设备，不是自动恢复实现。五种破坏资源顺序/核对/时钟模式的
隔离源码均编译成功并被断言拒绝；实际 ARM64 ELF 无未解析符号。
该 adapter 没有实际时钟提供者、板级启动调用或真机总线验收。

同一脚本在 `I2C_RESET` 开/关两种 ABI 下编译真实 `i2c_dev.c`，检查
`/dev/i2c0/9/99`、重复 master/路径、分配/mutex/VFS 注册失败回滚、
打开引用与 `-EBUSY` 注销、1..16 消息及长度/buffer/未知 flags 预检、
下层正返回归一、reset 开关、lock/unlock 故障隔离、16 消息上限、
两线程 transfer 的真实串行化、注销期间迟到 open 以及 VFS 失败后的
永久 quarantine。八份隔离错误源码均编译成功并被断言拒绝。两份实际
ARM64 配置各编译一次上层，普通镜像没有 `i2c_register` 或 master 启动
入口；强制保留注册/注销与 BSC master 初始化的独立 ELF `nm -u` 为空。
该模型不注册板级节点，也不代替指定 I²C 外设的波形/收发验收。

同一脚本另编译真实 `raspi4b_i2c_device.c` 与 `i2c_dev.c`，以可控 BSP
总线桩检查先初始化完整 resources/BSC/pinctrl/platform 再发布
`/dev/i2cN`、字符注册失败后的回滚与保留清理故障、忙打开不改状态、
先注销再关 bus、上层 unlock 故障后第二次 `-ENOENT` 恢复以及 bus 关闭
失败后的显式 recover_close。五份错误实现均编译成功并被测试拒绝。

测试数据位于 `dtinfo/`：`fixture.dts` 是设备树样本，
`test_dt_access.c` 和 `test_raspi4b_memory.c` 由 `test_rpi4b_dtinfo.sh`
编译并运行。`./tests/dtinfo/run_genet_tests.sh [实际启动.dtb]` 单独运行
GENET 设备树资源、DMA 地址窗口及错误路径主机测试；可选 DTB 须与
本板记录一致。DMA 测试只解析地址窗口，不验证缓冲区或实际 DMA。
`./tests/genet/run_mdio_tests.sh` 使用寄存器和锁桩验证 MDIO 读写、
错误处理、MAC/DMA 状态快照及 PHY 自协商速率解析；不模拟实际 PHY、
链路或 DMA。它也覆盖 PHY 自协商重启、软复位初始化、能力广告、
回滚、恢复、读回校验及链路等待的成功、失败与超时路径。DMA 环
测试覆盖 UMAC 准备、256 描述符配置、索引对齐、缓存维护、启动、
发送/接收/消费以及超时和错误路径；MAC 环回测试覆盖快照、保护、
读回失败回滚和 DMA 未停止时的拒绝。
它同时验证 `drivers/net/mdio` 中的公共驱动与板级资源
校验，以及 `drivers/net/phy` 中的通用 PHY 标识和只读链路解析与板级适配。
真机诊断和安全边界见
[硬件指南](../docs/rpi4b-hardware.md#genet-phy-诊断)。
`./tests/test_rpi4b_build_config.sh` 同时检查网络自检配置隔离；
`./scripts/build_rpi4b_cli.sh --net-test` 编译独立诊断镜像，启动后
`NETTEST PASS error=0` 验证 UDP 套接字创建、绑定冲突及关闭后的
端口复用，不证明收发。
`./scripts/build_rpi4b_cli.sh --loopback-test` 在独立配置中启用软件
回环，启动时验证 UDP 载荷并输出 `LOOPBACKTEST PASS error=0`；不测试
GENET 或物理网络。
`./tests/loopback/run_tests.sh` 用桩覆盖注册失败与重试、重复注册、
工作队列及网络锁失败、接口关闭和待处理数据轮询；不模拟真实调度。
`./tests/rng200/run_tests.sh` 覆盖 RNG200 寄存器、超时、健康失败、
锁错误、设备读写限制、短读及板级设备树拒绝路径；`--rng200-test` 真机启动输出
`RNG200TEST PASS error=0`，不构成熵质量认证。
`./tests/thermal/run_tests.sh` 检查 BCM2711 AVS 有效位、采样换算、
溢出、只读设备文本/短读和 DTB 节点/thermal zone 系数拒绝路径；
`--thermal` 注册 `/dev/thermal0`，`--thermal-test` 真机要求
`THERMALTEST PASS error=0`，只验证单次只读采样，不验证持续监控或
热管理策略。
`./tests/firmware/run_tests.sh` 检查 firmware expgpio property 请求、
响应长度/状态校验，GPIO LED 与 fixed/GPIO regulator 极性及状态映射，以及
firmware/LED/regulator DTB 发现、重复节点和非法属性拒绝；`--firmware-test`
真机要求 `FWFIRMTEST PASS`，只读检查 8 线 expgpio、ACT/PWR LED、SD IO
1.8/3.3 V 选择、SD VCC 3.3 V 和 5 个调节器节点。
该脚本同时以 `CONFIG_RASPI4B_LED_CONTROL` 编译真实 `raspi4b_firmware.c`、
`raspi4b_led.c` 和 GPIO LED 核心，验证安全输出门禁、PWR 低有效与原始
状态快照、写入回读、活动时禁止重新发现、恢复失败保留会话和释放后可
重新打开；6 份反向控制全部被拒绝。
`test_led_shell.c` 另以模型验证 `leds status|open|restore` 和 act/pwr
解析、活动会话显示、错误传播、恢复失败保留会话与重开；6 份命令反向
控制全部被拒绝。
`./tests/nvmem/run_tests.sh` 校验只读 OTP 核心参数、4 字节对齐、块/长度
边界、23 字 mailbox 分块、单/多块请求内容、短响应、超时、分配失败和
失败不发布；板级测试验证真实运行时 OTP DTB 的 otp/customer/private 三块、
firmware phandle、重复 block、未知活动 OTP 节点、rw 不授权和 read-only
组合。
`test_otp_shell.c` 验证只读 `otp open|status|close|probe` 的会话、错误传播、
固定三 region、完整读取长度、缓冲擦除和不泄露 OTP 内容的计数输出；6 份
命令反向控制均被拒绝。
`./tests/clock/run_tests.sh` 检查 CPRMAN PLL/定点分频与源选择、固件时钟/
复位 property 响应，以及 CPRMAN/firmware-clock/reset DTB 发现拒绝路径；
固件时钟现额外包含 `SET_CLOCK_STATE`/GET 确认、bit1 不存在判断、rate/state
共享 owner 和 state session 恢复模型；
另含 30 个 VPU mux/PLL channel/gate 组合及零分频/未知源边界，VPU
无 ENABLE 位时按 ungated 报告且通用写入拒绝；结果不授予稳定时钟。
gate 设备模型另有 124 个 MMIO 故障/时钟用例（含 19 种描述），核对
密码、BUSY、分频上限、写入屏障/读回、回滚隔离及显式恢复；BSP 重新
发现不得清掉 fault。WLAN 模型另验冷时钟故障和沿用 250 MHz 时钟，
不重新配置已启用时钟。它们均不替代真机 gate 或 BSC 波形验收。
`--firmware-test` 还要求 `CLOCKTEST PASS`，只读比较 CPRMAN 与固件 UART/
EMMC2 频率，不切换时钟或触发 USB 复位。
固件范围新增 29 个模型用例，按 max/min/current/min/max 五查询，
拒绝变化、倒置、越界、零值和逐步协议错误；板级观测另有 24 个用例，
核对前后 VPU 动态采样、范围、64 位越界、早/迟 fault 及失败输出不变。
两份忽略变化/范围的反向控制均编译成功且被拒绝。
`--firmware-test` 新增 `CORECLOCKINFO ... lease=none` 只读信息行，
没有新增 PASS；范围观测不能授予 I²C 实际 clock lease。

AUX_ENABLES共享门控回归（2026-12-21）：`tests/clock/run_tests.sh`直接编译
`bcm2835_aux_gate.c`，验证三租约交错读写、未知高位与其他门控位保留、原位
已启用、写前/写后/读回失败、外部位漂移拒绝覆盖、故障租约隔离、恢复重试、
先恢复后释放及注销保护。9份错误源码编译成功并被断言拒绝，前后基线、完整
原时钟回归及配置隔离通过；ARM64真实库/普通镜像/强制八API ELF通过，普通
镜像无AUX门控入口。证据`/tmp/sinxos-aux-gate-arm64-20261221`；尚无真实AUX
外设、父时钟稳定契约或硬件门控验收。

蓝牙真实平台适配器回归（2026-12-21）：`tests/bluetooth/run_tests.sh`直接编译
`raspi4b_bt_platform.c`与真实共享AUX门控，注入AUX寄存器、父时钟观测、
固件BT_ON和120ms等待模型。覆盖正常取得→上电→断电→释放及复用、初始已
上电时强制关闭、父频取得前后不符、AUX读写/门控写前写后错误、UART租约
已停用仍尝试上电、BT_ON设置/读回/关闭失败、上电后父频漂移、释放时门控
漂移和持久失败后的重试。12份错误源码编译成功并被断言拒绝，前后基线、
完整蓝牙/时钟回归及配置隔离通过；ARM64真实库/普通镜像/强制3 API ELF通过，
普通镜像无蓝牙/平台入口。证据`/tmp/sinxos-bt-platform-arm64-20261221`；父频
持续稳定仍为调用者契约，无boot绑定、HCI或真机。

蓝牙端到端设备组合回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译
真实`raspi4b_bt_device.c`、平台provider和共享AUX门控，以独立bus模型验证
进程内唯一owner、正常TX/RX、关闭后复用、完整失败清理、保留故障与
`recover_close`、release失败保留owner、父频取得拒绝、中断拒绝及板级入口
参数边界。11份错误源码全部编译成功并被断言拒绝，前后基线、完整蓝牙/时钟
回归及配置隔离通过；ARM64真实库/普通镜像/强制六API ELF通过，普通镜像无
蓝牙设备/平台/总线/门控入口。证据`/tmp/sinxos-bt-device-arm64-20261221`；
boot启动调用、HCI固件/协议和真机验收仍未完成。

HCI H4编解码回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`hci_h4.c`，验证Command指示符/小端opcode/长度/0..255参数、容量不足、回绕、
输出别名和重叠参数编码；事件逐字节覆盖所有分割位置、零与255字节负载、
未知指示符、未完成重置、完成后拒绝续接；Complete/Status验证event、长度、
精确opcode、状态字段和失败不修改结果。12份错误源码编译成功并被断言拒绝，
配置隔离及ARM64真实库/普通镜像/强制五API ELF通过。证据
`/tmp/sinxos-hci-h4-arm64-20261221`；尚无UART命令/事件事务、ACL、异步事件、
BCM固件或真机。

HCI有界传输事务回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`hci_transport.c`，模型验证Command/Complete/Status/非零状态、无关事件回调、
无回调拒绝、写耗时/最后字节到达期限边界、部分包超时、写读失败、错误指示符、
回调失败、FAULT阻止重试、排空后清除与注销。10份错误源码编译成功并被断言
拒绝，配置隔离及ARM64真实库/普通镜像/强制四API ELF通过。证据
`/tmp/sinxos-hci-transport-arm64-20261221`；尚无真实设备UART绑定、ACL、固件
下载、控制器或真机。

HCI控制器发现回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`hci_controller.c`，覆盖Reset、Read Local Version、Read BD_ADDR正确请求与
响应、小端版本/manufacturer/subversion和6字节地址；Command Status、非零
状态、错误opcode、过短/过长响应均不发布输出，超时/I/O沿用传输FAULT，异步
事件透传回调。9份错误源码编译成功并被断言拒绝，配置隔离及ARM64真实库/
普通镜像/强制三API ELF通过。证据`/tmp/sinxos-hci-controller-arm64-20261221`；
尚未完成设备UART绑定、完整控制器初始化、厂商固件或真机。

蓝牙设备HCI绑定回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`raspi4b_bt_hci.c`与HCI事务/控制器，用健康/故障设备模型验证初始化边界、
Reset/Version/BD_ADDR真实回调、正常关闭先设备后transport、transport或设备
故障拒绝普通关闭、recover先完整恢复设备再清HCI解析器、恢复失败保留绑定和
中断拒绝。8份错误源码编译成功并被断言拒绝，配置隔离及ARM64真实库/普通
镜像/强制七API ELF通过。证据`/tmp/sinxos-bt-hci-arm64-20261221`；尚无boot
命令流、ACL、厂商固件、完整控制器初始化或真机。
`test_irq.c` 直接链接真实 `bcm2711_gpio_irq.c` 与公共 GPIO 所有权模型，
覆盖 bank0/1 同步/异步边沿配置、未占用拒绝、原触发位保留、detach 精确
恢复、只清已挂接 GPEDS、回调前清状态、配置写/回读/恢复故障、FAULT 和
显式 recover，并读取核对未挂接 GPEDS/六组触发状态；6份反向源码均编译
成功并被拒绝。`test_irq_resources.c` 校验Pi 4B GPIO中断控制器属性、精确
SPI 113/114到GIC 145/146规范化及level-high标志；`test_irq_board.c` 组合
真实核心/资源与独占IRQ桩，覆盖显式初始化挂接但不启用、共享bank门禁、
屏蔽/卸载/恢复顺序、共享向量拒绝、故障自动屏蔽和recover_close。
`./tests/gpio/run_tests.sh` 使用寄存器和锁桩检查公共 BCM2711 GPIO
两组寄存器、映射边界及复用保护，并以设备树夹具检查板级资源验证和
BCM 2–27 接口边界；不验证真实电平或电气安全。
板级 pinctrl 现默认保持只读；显式 `raspi4b_pinctrl_enable_writes` 只在映射
完整、无 lease/claim/reservation 且控制器唯一时安装受限写回调，仅允许对齐的
FSEL/SET/CLR/PUP_PDN 地址。板级模型在真实 GPIO/pinctrl 上验证活动 lease
拒绝升级、错误/只读偏移拒绝、显式升级后的 mux/pull 写入与精确恢复、幂等
升级和 controller getter；6 份错误源码全部编译并被断言拒绝。仍不代表任何
引脚接线或外设电气条件已被授权。
`./tests/watchdog/run_tests.sh` 用桩检查 BCM PM 复位操作的寄存器、
屏障顺序和未复位时的错误路径，不模拟真实重启。
`./tests/genet/run_mdio_tests.sh` 还用桩检查缓存诊断的操作顺序、
异常缓存行大小、数据损坏和缓存几何错误；真机缓存诊断不验证 DMA。
同一测试检查 GENET 地址寄存器写入、停用条件、失败回滚和恢复失败；
`--genet-mac-write-test` 才会在真机临时写入 MAC 地址及速率/双工并尝试恢复。
同一主机测试验证各支持速率/双工、保留其他 command 位、拒绝软件复位、
运行状态及无效参数，并注入配置与恢复写入失败。真机要求
`GENETMACLINKTEST PASS`，只证明停止状态下的配置和恢复，不证明报文收发。
`--genet-rgmii-test` 单独启用 RGMII-RXID 的 port/OOB 配置、读回和恢复，
要求 `GENETRGMIITEST PASS mode=rgmii-rxid error=0` 并恢复 SD 启动。
同一主机测试覆盖该模式清除延迟禁用位、保留链路状态位、
停止与复位保护、部分写入后的回滚和恢复失败。不验证电气时序或报文。
`--genet-phy-init-test` 是独立真机诊断：软复位 PHY、按 BMSR/扩展
状态配置 10/100/1000BASE-T 广告、重启自协商、验证链路，再恢复原
BMCR/ANAR/1000BASE-T 控制寄存器并再次验证链路；要求
`GENETPHYINITTEST PASS`，会短暂中断链路。它不初始化时钟/引脚、
不恢复快照外的 PHY 专属配置，也不启用 MAC/DMA 或测试报文收发。
同一测试还覆盖 DMA 停止顺序、状态轮询边界及超时；真机
`--genet-dma-stop-test` 仅验证控制器已禁用时的路径。
`--genet-dma-loopback-test` 是独立真机诊断：分配对齐缓冲区并转换
DMA 地址，配置 UMAC/ring-16/MAC/链路/RGMII，经内部 MAC 环回发送
并逐字节校验 60 字节帧，然后停止 DMA 并恢复 MAC 地址、command 和
RGMII 快照；要求 `GENETLOOPBACKTEST PASS tx=60 rx=60 speed=1000 full=1 error=0`
并恢复 SD 启动。它不恢复 RBUF/UMAC 数据通路，不测试物理线缆报文、
中断、在途停机或网络栈。
`./tests/mailbox/run_tests.sh [实际启动.dtb]` 测试固件版本、温度及时钟 mailbox 请求、
设备树资源、缓存操作、故障及超时后的缓冲区隔离。真机诊断必须使用
`test_rpi4b_hardware_ram.py --restore-only-after 'MAILBOXTEST PASS error=0'`；
没有成功标记时不得热重启，应完整断电后再恢复，避免固件继续访问
已复用的内存。
`./tests/dtinfo/run_pcie_tests.sh [实际启动.dtb]` 测试 PCIe
资源、两级窗口转换、溢出和重叠拒绝；`--pcie-test` 的真机输出只
表示设备树解析成功，不代表控制器、PCIe 链路或 USB 设备可用。
`--el2-test` 在单核真机构建中采集 EL2 启动状态并输出 `EL2TEST`；
不改变异常路由或访问 PCIe，缺少 EL2 启动时输出 `UNAVAILABLE`。
`--el2-amo-test` 是单独构建，只在该诊断中清除 `HCR_EL2.AMO`，
检查该位已清除且其他控制位不变；不会触发 SError 或证明路由和
故障恢复，不能用作 PCIe 寄存器访问安全性的依据。
`--exception-test` 注册仅识别测试指令地址和立即数的断点钩子，执行
两次 BRK 并检查返回前后异常深度为零；该钩子在诊断镜像中保持注册，
其他断点仍按失败处理。它不注入 SError 或证明 PCIe 访问安全。
单核 flat `--timer-test` 的 `SIGNALTEST` 向休眠中的新任务发送信号，
检查相对及绝对休眠的中断返回、剩余时间、被忽略信号不唤醒、
正常超时和被屏蔽信号的同步等待；还覆盖信号处理器内嵌套休眠，
并检查处理期间及恢复后异常深度为零。不覆盖取消、SMP 或受保护构建。
构建过程中获取的第三方 DTC 有自己的测试和相对路径依赖，
保留在其依赖树中，不属于本目录维护的 SinxOS 测试入口。

## 显式启用的真机 RAM 诊断

`test_rpi4b_hardware_ram.py` 通过独占串口进入 U-Boot，从指定的
客户端 TFTP 目录加载临时镜像到 RAM，检查传输长度和 CRC、指定的
诊断输出以及测试前后的 MBR 和系统分区 CRC，然后恢复 SD 自动启动。
它只适用于已记录的测试卡布局和已配置的 TFTP 服务；运行时会重启板卡。
脚本本身只读 SD，但不能保证任意诊断镜像不会写卡，必须先审查镜像。
U-Boot ping 和 TFTP 各自使用有界重试（默认三次），每次失败会输出；
重试不代表已修复网络故障。
超时使串口状态未知时脚本不会盲目复位，需要人工检查并恢复。
诊断提示符出现前若检测到新的 U-Boot 启动横幅，脚本立即报错且不再
发送复位命令，避免将意外重启后的 SD 系统当成诊断镜像；此检测依赖
串口输出，不能阻止硬件自行复位，也不能替代诊断专用的安全标记。

```sh
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-genet-test-phy/sinxos-rpi4b.img \
  --tftp-dir /path/to/client-tftp-directory \
  --server 192.168.1.2 --client 192.168.1.3 \
  --log /path/to/new-hardware.log --allow-reboot \
  --expect 'GENETPHYTEST PASS' \
  --restored-expect 'SD: FAT root mounted read-write'
python3 -m unittest discover -s tests -p test_rpi4b_hardware_ram_unit.py
```

TFTP 失败但 U-Boot 提示符可用时默认最多尝试三次；可用
`--attempts` 限制为 1 至 5 次。日志必须是新文件；TFTP 临时文件由
脚本单独创建并清理，不改动服务器配置或保存 U-Boot 环境变量。

## 显式启用的真机 VFS 回归

`test_rpi4b_hardware_vfs.py` 使用 Python 标准库，通过独占串口控制
文档中已备份的 Pi 4B 测试卡，不需要 `pyserial`。先确认串口无人占用，
且为 115200、8N1、raw、无回显；卡须已插入板卡，不能同时由主机挂载。
它只支持已记录的第一分区 `2048+98304`、第二分区
`100352+62232576` 布局，不是任意实体卡测试或烧录工具。

```sh
python3 tests/test_rpi4b_hardware_vfs.py \
  --image _build/raspi4b-cli-sd-write-fat/sinxos-rpi4b.img \
  --log "$HOME/sinxos-hardware-vfs.log" \
  --scratch-dir /SXTEST01 --allow-write
```

SD 上须已有与 `--image` 同名、同内容的真机 FAT 镜像；日志文件必须
尚不存在。默认从已有 SinxOS CLI 软件重启、中断 U-Boot 后测试；若已在
U-Boot 提示符，加 `--at-uboot`。`--allow-write` 必须显式提供，测试目录
须为不存在的大写 8.3 根目录名。发现已有目录时拒绝，不删除或复用。

测试核验 U-Boot RAM 与保留区、实际分区、镜像长度/CRC32，再从 SD
启动；验证时钟递增、点路径、错误前缀、末尾点目录保护、复制覆盖、
大小写同文件拒绝及正常重启持久性。前后读取完整 512 字节 MBR 和
48 MiB 系统分区计算 CRC32，清理后再重启检查系统区及目录删除。
CRC32 是非密码学校验，不能称为 SHA-256 验证。成功后新 FAT CLI
保持运行；失败保留日志和现场，不自动删目录、复位或修改 `saveenv`。
真机 `fsck`、介质故障、突然断电和实时性压力不在此入口范围内。

## 基础启动与设备树

```sh
./scripts/build_rpi4b_cli.sh
./scripts/build_rpi4b_cli.sh --qemu
./scripts/build_rpi4b_cli.sh --qemu --smp-test
./scripts/build_rpi4b_cli.sh --qemu --smp --pmu-test
./tests/test_rpi4b_build_config.sh
./tests/test_rpi4b_cmake_discovery.sh
./tests/test_rpi4b_boot_failure.sh
./tests/shell/run_input_tests.sh
./tests/fs/run_identity_tests.sh
./tests/fs/run_path_tests.sh
./tests/test_rpi4b_shell_input.sh
./tests/test_rpi4b_file_commands.sh
./tests/test_rpi4b_tree.sh
./tests/test_rpi4b_smoke_guard.sh
bash tests/test_rpi4b_g0_inputs.sh
bash tests/test_rpi4b_dtinfo_inputs.sh
./tests/test_rpi4b_dtinfo.sh
./tests/test_rpi4b_console_dtb.sh
./tests/test_rpi4b_reboot.sh
./tests/test_rpi4b_smp.sh
./tests/test_rpi4b_pmu.sh
```

| 脚本 | 检查内容 |
| --- | --- |
| `test_rpi4b_build_config.sh` | 在临时工作副本中验证不同配置并发、CPU 负载配置选择、根配置不变、同目录锁定及配置写入失败时保留旧配置；用主机编译器和空源码夹具检查缺少源码树 DTC 时的 FDT 路径，以及本地归档的正确、错误和无效 SHA-256；不编译真实内核。 |
| `test_rpi4b_cmake_discovery.sh` | 在临时源码布局中检查新增和删除 CMake 模块时 Ninja 自动重新配置，并验证默认配置和缺失配置报错；另用主机编译夹具检查配置解析和重复选项报错，不编译真实内核。 |
| `test_rpi4b_boot_failure.sh` | 在四个隔离目录构建关闭调试断言的镜像，运行八个 QEMU 场景：普通/包装健康对照、两种任务创建失败、周期 tick IRQ 注册失败、TMPFS 根挂载失败、`/dev` 创建失败、控制台注册失败。包装健康对照含前置非零初始化数据，覆盖早期 BSS 地址重定位。检查注入标记、错误原因及实际启动状态，退出清理夹具。不访问实体设备。 |
| `irq/run_gicv2_decode_tests.sh` | 主机模拟 GICv2 寄存器，验证 IRQ/FIQ 对特殊 ID 1020–1023 不分发、不写 EOI/停用；普通 SGI 保留完整确认值和两种 EOI 模式顺序。不是物理特殊中断注入。 |
| `irq/run_gicv2_dist_tests.sh` | 主机寄存器桩与 UBSan 测试真实 GICv2 分发器实现：检查优先级、SPI 亲和性及 SGI 边界，单核/SMP 与安全/非安全分支，最高位掩码及加锁；双线程模拟相邻优先级并发更新。 |
| `smp/run_tests.sh` | 主机 ASan/UBSan 测试 Pi 4B spin-table 槽位计算：CPU1..3 精确指向 `0xe0/0xe8/0xf0`，拒绝 CPU0/越界/配置外/空输出/未对齐/溢出且失败不改写入；两份错误源码突变都编译成功并被断言拒绝。 |
| `pmu/run_tests.sh` | 主机状态机测试 PMU 探测、周期/单事件/多槽位分组、有限重装与重复溢出、事件能力校验、PMCR/计数/类型/使能/溢出保存恢复、跨 CPU 拒绝和显式 FAULT 恢复；单独测试 Pi 4B IRQ 适配器的单核/SMP 路由、立即中断、重装、失败屏蔽与恢复；DTB 夹具及当前 Pi 4B DTB 测试 `/arm-pmu` 资源，十八份错误源码突变编译后被断言拒绝。 |
| `gpu/run_tests.sh` | 主机 ASan/UBSan 测试 BCM2711 V3D 七个只读身份字、版本/单核/MMU/全 1 拒绝、窗口边界及 Pi 4B 的电源/时钟稳定复核；DTB 夹具及当前 Pi 4B DTB 核对 `/v3dbus/v3d@7ec04000`、转换窗口、IRQ106、clock5、power-domain1/reset0 和 disabled 节点，六份错误源码突变编译后被断言拒绝。 |
| `csi/run_tests.sh` | 直接编译真实CSI/DSI与摄像头overlay资源、Unicam核心/平台/原生/controller、传感器模式transport、Pi 4B电源/I2C probe、联合capture及固定帧缓冲池：50个CSI/DSI资源、18个摄像头资源、97个核心、18个平台、25个native、15个controller、13个sensor、19个probe、13个capture和3个buffer池分组场景，30份源码突变拒绝。 |
| `gpu/run_tests.sh` 复位部分 | 以可控 MMIO 后端测试 GRAFX reset、ASB bridge ID、RSP password、master/slave ACK 轮询、电源/时钟前后检查、写回读与超时故障、健康漂移检测、FAULT 恢复和原状态恢复顺序；另含六份复位源码反向控制。 |
| `gpu/run_tests.sh` 设备事务部分 | 以可控 power、clock、reset 和身份后端组合显式 V3D 事务：验证电源/时钟四种原始组合、按需开域/开钟、reset→clock→电源恢复顺序、身份及状态漂移、FAULT 恢复与中断上下文拒绝；另含九份设备事务源码反向控制。 |
| `gpu/run_tests.sh` IRQ 部分 | 以可控 hub/core MMIO 与 GIC 路由后端测试共享 IRQ106：独占 attach、全掩盖/只清拥有位/解除拥有掩盖/最后启用顺序，ISR 只确认观察到的拥有位、虚假中断与读写故障进入 FAULT、stop 先关 GIC 再清位卸载、软件触发仅允许拥有子集；另含六份 IRQ 源码反向控制。 |
| `gpu/run_tests.sh` MMU 部分 | 以可控 MMU 寄存器、4 MiB 页表、缓存同步和轮询后端测试 PTE 编码/范围/重叠、同步与回滚、启用/flush/TLB 清除、活动映射刷新、漂移检测、部分失败恢复及中断上下文拒绝；另含六份 MMU 源码反向控制。 |
| `shell/run_input_tests.sh` | 主机端输入层测试，检查 CR/LF/CRLF、行长边界、超长后的编辑与历史记录；命令执行器使用测试桩。 |
| `fs/run_identity_tests.sh` | 使用真实 VFS 头和实现检查文件身份比较、无效描述符、后端错误透传、不支持时的 ENOSYS，以及失败/成功后的文件引用释放；覆盖有/无挂载点及有/无引用计数的构建。后端比较使用测试桩，真实 TMPFS/FAT 另由 QEMU 验证。 |
| `fs/run_path_tests.sh` | 使用真实路径规范化、`inode_find` 和 `lib_realpath`，在有/无符号链接配置中验证相对及点路径、根钳制、目录链接父级、末尾链接不跟随、缺失/非目录前缀、长度与分配失败；检查失败不进入搜索、分配释放、`errno` 保持及目录检查不在 inode 锁内。目录和链接查询使用测试桩。 |
| `test_rpi4b_shell_input.sh` | 在 QEMU 中检查 CRLF、127 字节命令、128 字节命令拒绝、文件副作用及后续输入恢复。 |
| `test_rpi4b_file_commands.sh` | 检查 `rm -f` 选项、TMPFS 连续斜杠及相对/点路径，含 `/dev/..` overlay 穿越、点父路径创建/删除/重命名和缺失/非目录前缀拒绝。末尾点目录不得被删除或移动；空文件复制验证不同目标成功、自身及别名拒绝。可用 `SINXOS_FILE_KERNEL` 指定其他 TMPFS 镜像；不覆盖任意挂载拓扑或完整符号链接语义。 |
| `test_rpi4b_tree.sh` | 在 QEMU 中逐条核对 `tree` 的当前目录、点路径、父目录及非目录路径输出；此测试不代表通用 VFS 点路径已修复。 |
| `test_rpi4b_smoke_guard.sh` | 运行一次真实冒烟，再重放并注入错误目录树和 QEMU 异常退出，验证冒烟脚本拒绝这两类失败。 |
| `test_rpi4b_g0_inputs.sh` | 检查四项 G0 测试及文件、定时器、GPIO、eMMC2 测试对空和不存在的显式镜像路径报错，不启动 QEMU。 |
| `test_rpi4b_dtinfo.sh` | 主机端 FDT 访问与内存布局测试；QEMU 中设备树解析、堆边界、错误输入和 `dtinfo` 输出与 `dtc` 的比较。需要真机及 QEMU 两种构建；默认实际 Pi DTB 不存在时跳过该文件的比较并提示。 |
| `test_rpi4b_dtinfo_inputs.sh` | 主机夹具分别检查显式 QEMU ELF、真机 ELF 和真实 DTB 缺失时打印所选路径并报错，不启动 QEMU。 |
| `test_rpi4b_console_dtb.sh` | UART 地址转换、串口交互、缺失或无效设备树等场景。 |
| `test_rpi4b_reboot.sh` | 无效看门狗配置的拒绝，以及 QEMU 重启后重新进入 shell。 |
| `test_rpi4b_smp.sh` | 以运行时 Pi 4B DTB 启动四核 QEMU 自检镜像，核对四核绑核屏障、逐核 20 ms 定时唤醒、共享自旋锁 80,000 次计数、四个 GIC SGI、正常重启和重启后再次全部自检；不访问实体卡。 |
| `test_rpi4b_pmu.sh` | 以运行时 Pi 4B DTB 启动单核或四核 QEMU PMU 镜像，核对探测字段、每核周期/单事件/分组计数、溢出中断处理、`gic_injected` 标记、shell 交互与失败拒绝；不访问实体卡。 |

日常 shell 功能也可通过 `./scripts/run_rpi4b_cli.sh --smoke` 检查；
这是运行工具的一个模式，不是单独的测试脚本。

`test_rpi4b_dtinfo.sh` 分别使用 `SINXOS_DTINFO_QEMU_KERNEL`、
`SINXOS_DTINFO_HARDWARE_KERNEL` 和 `SINXOS_DTINFO_REAL_DTB` 覆盖
QEMU ELF、真机 ELF 和真实 DTB 的默认路径。脚本打印三个实际路径；
显式指定的 DTB 不存在时失败，而默认 DTB 缺失仍报告跳过。
两个内核路径缺失均报错。测试在 QEMU 中运行，不能代替真机验证。
主机端 libfdt 源码默认优先使用源码树 `libs/libc/fdt/dtc/libfdt`，
缺失时使用所选 QEMU 内核所在构建目录的 `_deps/dtc-src/libfdt`，
也可通过 `SINXOS_DTINFO_LIBFDT_DIR` 显式指定；脚本打印选择并在
缺少 `fdt.c` 或 `libfdt.h` 时失败。构建之后变更源文件仍须重新构建，
该选择本身不证明依赖完整性或来源。
`test_rpi4b_tree.sh`、`test_rpi4b_shell_input.sh`、
`test_rpi4b_console_dtb.sh` 和 `test_rpi4b_reboot.sh` 可通过
`SINXOS_G0_KERNEL` 选择同一个 QEMU ELF 或镜像，均输出实际路径；
显式指定空值或不存在的文件会报错。未设置时保留原默认路径。
文件命令与定时器测试分别使用已有的 `SINXOS_FILE_KERNEL` 和
`SINXOS_TIMER_KERNEL`，同样打印所选路径并拒绝空值或缺失文件。
GPIO 和 eMMC2 测试可分别通过 `SINXOS_GPIO_KERNEL` 和
`SINXOS_EMMC2_KERNEL` 选择对应诊断镜像，规则相同。
SD 测试分别使用 `SINXOS_SD_READ_KERNEL`、
`SINXOS_SD_READ_AUTO_KERNEL`、`SINXOS_SD_WRITE_KERNEL` 和
`SINXOS_SD_FAT_KERNEL`；只读测试的两个镜像独立指定并输出。
`bash tests/test_rpi4b_storage_inputs.sh` 验证空值和缺失路径被拒绝。
这些参数只选择 QEMU 内核，SD 测试仍只操作脚本创建的临时磁盘镜像，
不能传入实体卡。
UART 测试可通过 `SINXOS_UART_POLL_KERNEL`、`SINXOS_UART_IRQ_KERNEL`
和 `SINXOS_UART_OVERRUN_KERNEL` 独立指定三种诊断镜像；
`bash tests/test_rpi4b_uart_inputs.sh` 验证输入错误处理。

`cp` 不再把挂载文件系统的零值 `st_dev/st_ino` 当作同文件证据：
TMPFS 比较仍存活的文件对象，FAT 比较同一挂载内的目录扇区和目录项。
新目标以 `O_EXCL` 创建；已有目标打开后先确认身份，再截断同一打开句柄。
没有身份比较能力的其他挂载后端会明确报 ENOSYS，保留已有目标，而非
猜测路径相同或依赖截断后的编号/指针哈希；新目标创建不需要该能力。
这没有补全 POSIX `stat` 的 inode 标识，也不证明并发重命名、重复挂载、
符号链接、所有文件系统或保护模式的语义。

VFS 点路径在获取 inode 锁前，复用 `lib_realpath` 验证目录前缀：
不能直接删除 `missing/..` 或 `regular/..`，也不能跟随普通末尾名字，
因为该名字可能尚未创建或要求 nofollow。创建失败不再退回未验证路径；
删除、重命名另行保护末尾 `.`/`..`，避免误操作规范化后的真实目录。
不含点组件的路径保留快速路径。该方案仍有多次查询之间的竞争窗口，
不是原子 path walk、新 VFS 替换或完整 POSIX 认证；真机用例另行验收。

启动故障测试的两个健康对照要求进入 CLI 并处于 `OSINIT_IDLELOOP`，
两种任务创建故障要求输出 `bringup: STAGE failed: -22`。其他故障通过
临时 CMake 注入链接包装：虚拟定时器 IRQ、TMPFS 根挂载和控制台
注册返回 `-EIO`；创建 `/dev` 返回 `-1` 并设置 `errno=EIO`，分别
遵守内部接口与 POSIX 接口的错误约定。未命中的调用转发真实实现。
每种故障须出现对应的 `BOOTFAULT` 标记和失败原因，不能输出 shell
ready，且实际状态必须为 `OSINIT_PANIC`，不接受仅打印错误但继续启动。
包装只链接到临时测试镜像，不修改生产配置或增加内核测试开关。

故障组复用同一构建目录，仅修改临时夹具的选择值并增量编译、重链接；
每次重新读取 ELF 中的状态地址，避免假定不同镜像的符号位置不变。
包装健康对照包含非零初始化全局数据，使启动参数不再位于数据段首地址；
缺少 ARM64 地址低 12 位重定位的旧实现会在首条日志前异常。
可传入一个或多个构建组名运行子集，例如：

```sh
./tests/test_rpi4b_boot_failure.sh faults
./tests/test_rpi4b_boot_failure.sh healthy app-thread init-task
./tests/test_rpi4b_boot_failure.sh --release
```

这些测试限于单核 QEMU flat 配置，不覆盖真实内存耗尽、其他板级服务、
FAT 根挂载失败、异常时钟频率、tickless 定时器或其他外设的中断注册失败。
FAT 失败时保留诊断入口的现有策略不因本次 TMPFS 必需服务错误策略而改变。
故障输出使用低级 UART 接口，不依赖 SYSLOG 和 `/dev/console` 就绪；
UART 硬件自身失效时的诊断送达不在保证范围内。

## 精简镜像与代码堆布局

```sh
./scripts/build_rpi4b_cli.sh --qemu
./scripts/build_rpi4b_cli.sh --qemu --release
./tests/test_rpi4b_release.sh
./tests/test_rpi4b_textheap.sh
```

`test_rpi4b_release.sh` 检查实际缓存中的 MinSizeRel/调试选项关闭，
要求精简裸镜像大小大于零且严格小于同功能默认调试镜像；输出两者字节数
及差值。它分别启动精简 ELF 和裸镜像执行完整 CLI 冒烟，不只比较文件名。
两个入口都使用临时编译的有效测试 DTB，避免裸镜像启动时 QEMU 自动
生成的 DTB 不符合现有内存检查；不修改或绕过堆边界校验。

`test_rpi4b_textheap.sh` 在临时目录先禁用、再启用代码堆，实际编译并
重链接同一目标；从 ELF 读取边界，检查保留区分别为 0 和 1,048,576
字节、页对齐且不越入只读数据，每种配置均须进入 CLI。它验证的是
布局及基本启动，不是动态加载器、可执行内存分配或真机验收。

可构建 `--qemu --timer-test --release`，再设置
`SINXOS_TIMER_KERNEL=_build/raspi4b-qemu-cli-timer-test-release/sinxos-init`
运行定时器测试；中断接收组合对应
`_build/raspi4b-qemu-cli-uart-irq-timer-test-release/sinxos-init`。
`test_rpi4b_boot_failure.sh --release` 在相同优化配置中运行无断言的
八个启动场景；默认不带该参数时仍使用调试构建。

## 实验性串口接收

```sh
./scripts/build_rpi4b_cli.sh --qemu --uart-test
./scripts/build_rpi4b_cli.sh --qemu --uart-irq --uart-test
./scripts/build_rpi4b_cli.sh --qemu --uart-irq --uart-overrun-test
./tests/test_rpi4b_uart_irq.sh
```

此测试对比轮询与中断接收：验证 shell 等待输入时低优先级任务能否
运行，并在单独的诊断镜像中启用系统时钟 CPU 负载采样。高优先级任务
在约一秒内读取两次 idle 和总计数：总计数差至少 500，轮询的 idle
采样比例不超过 5%，中断接收不少于 80%。例如一次 QEMU 运行分别为
`0/910` 和 `910/910`；这是离散采样而非精确 CPU 占用、功耗或实时性
测量，结果受采样时钟、调度及宿主环境影响。诊断本身也会增加开销。

测试还检查启动前输入、交互、长输入、64 次间隔输入唤醒、DTB 中断
校验，以及缓冲区的 255/256 字节边界和 1024 字节溢出。测试只覆盖
单核 QEMU，不测相同优先级公平性、发送等待或真机硬件；默认和真机
构建不会因该诊断启用采样。

## 定时器、GPIO 和存储控制器

ARM64 周期计时器对象边界可独立于 QEMU 检查：

```sh
./scripts/build_rpi4b_cli.sh --sd-fat --timer-test
./tests/test_arm64_tick_boundary.sh _build/raspi4b-cli-timer-test-sd-write-fat
./scripts/build_rpi4b_cli.sh --sd-fat --timer-test --legacy-ticks --evidence
./tests/test_arm64_tick_boundary.sh _build/raspi4b-cli-timer-test-sd-write-fat-legacy-ticks-evidence legacy
```

边界脚本检查实际对象和链接产物：通用计时器不得直接引用继承
调度器，平台适配器必须按第二参数引用批处理或逐 tick 入口且进入最终
ELF；不传第二参数时检查默认 `batched`。构建配置测试还检查目录
隔离、证据选项和无效 tick 选择的拒绝。它不执行中断，无法
替代真机定时器诊断，也不验证 tickless 或所有工具链优化配置。
缺少构建产物和旧版直接耦合对象均应被拒绝。

```sh
./tests/sched/run_tick_tests.sh
```

该主机入口使用真实 `sched_processtimer.c`、时钟和 watchdog 头，
替换时钟步进、watchdog 执行及临界区为测试桩。验证普通单 tick、
空区间、精确到期边界、回调重注册、过期超时、32/64 位回绕和超过
32 位的补偿区间；逐 tick 钩子及启用 CPU 采样的配置不得走快路径。
在无事件快路径下 1000 tick 不调用完整单 tick 处理；两个到期事件
的 25 tick 区间只调用两次。它不替代真实中断和 watchdog 集成验证。

定时器诊断还要求 `IRQSTATETEST PASS error=0`：保存并屏蔽 IRQ，
再次保存、恢复内层状态后确认仍被屏蔽，两个各约三个 tick 的区间内
系统 tick 不推进；恢复外层后状态与原值一致、tick 重新推进。
初始 IRQ 被屏蔽、状态不符、tick 提前推进或恢复后不推进均失败。
此外在屏蔽和已启用两种状态下调用 `up_irq_enable`，检查其返回的
原状态、启用后状态及恢复后的 DAIF。
仅覆盖当前单核 ARM64 周期模式，不验证 FIQ 投递、异常嵌套、SMP
同步或中断延迟上界。该诊断可用于默认及实验性本地 IRQ 状态路径。

`IRQDISPATCHTEST` 在专用单核诊断镜像中注册 GIC 软件中断 7，检查
非法 IRQ 注册被拒绝、屏蔽时暂不投递、恢复后处理器收到正确 IRQ、
参数、中断上下文和异常深度 1，返回线程后深度为 0，并在收到后注销。
新建的生命周期测试任务也检查异常深度为 0。若等待超时则保留测试处理器，
避免迟到的中断落入未注册处理器。测试不触发注销后的中断，也不
覆盖外设 IRQ、共享 IRQ、异常嵌套或 SMP；使用的注册与分发仍为
旧实现或实验性 IRQ 核心。诊断配置启用 `CONFIG_ARCH_HAVE_IRQTRIGGER`。

`tests/test_arm64_stack_frame.sh [BUILD_DIR] [MAX_BYTES]` 用
`aarch64-none-elf-objdump` 反汇编 `sinxos-init`，拒绝任何 `sub sp, sp, ...`
栈帧超过阈值的函数（默认 6144 字节）。这个检查来自一次真机事故：
`raspi4b_rpivid_command_selftest` 曾在 8192 字节的 init 任务栈上分配
16432 字节局部结构而挂起整板。`scripts/build_rpi4b_cli.sh` 在每次 objcopy
后自动调用它；默认镜像与代表性真机镜像均通过，人为注入大栈副本会被拒绝。
它只做静态栈帧判断，不替代运行时栈水位观测。

`test_arm64_irq_boundary.sh BUILD_DIR legacy|sinxos` 检查调试构建中
调度对象的保存/恢复调用、对应的最终 ELF 符号以及不存在另一套桥接
包装函数；错误选择必须失败。它依赖未优化时的局部符号和直接调用，
不适用于可能内联它们的优化构建，也不能替代运行时诊断。
具体构建命令见[构建指南](../scripts/README.md#本地-irq-状态对照)。

`tests/irq/run_dispatch_tests.sh` 以地址和未定义行为消毒器运行新
核心：验证注册、注销、锁定和原屏蔽状态恢复，已注册及未注册
处理器、负数和越界 IRQ、参数及上下文。
`tests/test_irq_dispatch_boundary.sh BUILD_DIR legacy|sinxos` 检查
证据 map、对象及 ELF，确认 ARM64 异常入口引用的实际实现；新路径
不得链接旧 IRQ 表或旧注册初始化对象，错误路径必须失败。配置测试
拒绝不支持的 IRQ 扩展和 SMP。
这些检查不替代真机中断投递。

```sh
./scripts/build_rpi4b_cli.sh --qemu --timer-test
./tests/test_rpi4b_timer.sh
./scripts/build_rpi4b_cli.sh --qemu --gpio-test
./tests/test_rpi4b_gpio.sh
./scripts/build_rpi4b_cli.sh --qemu --storage-test
./tests/test_rpi4b_emmc2.sh
```

| 脚本 | 检查内容 |
| --- | --- |
| `test_rpi4b_timer.sh` | 定时器唤醒高优先级任务并抢占忙任务；屏蔽约 25 个 tick 后验证时间补偿、watchdog 到期顺序和一个睡眠任务的唤醒；验证真实任务及合成队列的 FIFO。FIFO 自检要求关闭时间片。QEMU flat 配置还检查 ARM64 栈尺寸溢出及 33 次超大栈分配失败的错误码和堆占用，预热后比较两组各 64 次任务创建退出的堆占用；这些短时检查不证明无泄漏或真机行为。输出 64 个同优先级节点加 idle 哨兵时 10 万次插入/移除的虚拟计数器增量；它不是实时性门限，也不代表真机性能。 |
| `test_rpi4b_gpio.sh` | 模拟 GPIO 的输入、输出、资源发现与异常设备树。 |
| `test_rpi4b_emmc2.sh` | eMMC2 只读探测、模拟卡有无及资源异常，并核对临时镜像未被修改；不执行扇区读写。 |

也可构建 `--qemu --uart-irq --timer-test`，然后用
`SINXOS_TIMER_KERNEL=_build/raspi4b-qemu-cli-uart-irq-timer-test/sinxos-init ./tests/test_rpi4b_timer.sh`
验证串口中断与定时器诊断的组合。该选项仍仅用于 QEMU。

`USERSTACKTEST` 验证当前 ARM64 非 TLS 对齐配置的外部栈边界：
空地址、零尺寸、对齐后空区间及地址加法溢出必须拒绝，已有栈保持
不变；合法区间按原有栈顶向下对齐语义处理，外部缓冲不标记为自有内存。
同时检查栈帧预留的对齐溢出和容量不足不会改变栈边界。

`TASKARGTEST` 交替制造任务名占满参数栈和单个参数超长的失败，共 33 次。
每次检查非活动队列头尾及 PID 表占用数保持不变，并创建正常任务验证
恢复；预热后堆占用不得增加。这里只验证单核 flat 配置，不证明全部
任务创建阶段、SMP、保护模式或长时间资源回收的正确性。
`TASKINPUTTEST` 检查负数、保留的 idle 优先级和超过 255 的优先级：
必须返回 `EINVAL`，不能将输入截断后创建成另一优先级的任务。
`HEAPALIGNTEST` 检查非法对齐返回 `EINVAL`，分配失败返回 `ENOMEM`，
两种失败均保留原输出指针和 `errno`；合法的 64 字节对齐、129 字节
分配应成功并可释放。底层默认堆还必须拒绝零对齐，而不是进入除零
断言或返回未对齐的分配。未验证其他堆管理器或保护模式。

## SD 块设备和 FAT

```sh
./scripts/build_rpi4b_cli.sh --qemu --sd-readonly
./scripts/build_rpi4b_cli.sh --qemu --sd-read-test
./tests/test_rpi4b_sd_read.sh

./scripts/build_rpi4b_cli.sh --qemu --sd-write-test
./tests/test_rpi4b_sd_write.sh

./scripts/build_rpi4b_cli.sh --qemu --sd-fat
./tests/test_rpi4b_sd_fat.sh
```

| 脚本 | 检查内容 |
| --- | --- |
| `test_rpi4b_sd_read.sh` | 用临时 SDSC/SDHC 镜像检查首尾扇区、边界、无卡和禁用控制器，并比较镜像哈希；也验证只读设备自动初始化。 |
| `test_rpi4b_sd_write.sh` | 在带测试标记的一次性镜像上检查块写入、无标记拒绝和写保护；逐字节比较预期结果。 |
| `test_rpi4b_sd_fat.sh` | 用临时分区镜像验证 FAT 挂载、`tree`、分区与写保护；检查覆盖内容、同文件及大小写别名拒绝、不同空文件不误判。增加点父路径写入/复制/重命名、末尾点目录保护、缺失/非目录前缀拒绝及 `/dev` overlay 穿越。正常重启后比较内容并执行 `fsck.fat -n`，同时验证系统区完整性。 |

读写测试包含逻辑大小为 4 GiB 的临时稀疏镜像，并执行完整比较或哈希；
请确保临时目录具备足够空间和文件系统支持。测试写入只针对临时镜像，
不要将写入自检镜像用于真机或现有数据。

## 回归脚本反向验证

```sh
./tests/test_rpi4b_output_guard.sh
```

先按上文构建默认 QEMU、定时器、eMMC2、SD 只读和写入诊断镜像。
此测试使用模拟 QEMU 输出，故意只回显 `echo` 命令而不输出结果，检查
控制台、重启、eMMC2、SD 读写和定时器测试均拒绝这种假阳性；另验证
定时器测试拒绝低于 20 tick 的唤醒数值。

## 分区镜像 CLI 单元测试

```sh
python3 -m unittest discover -s tests -p test_rpi4b_sd_image.py -v
```

`test_rpi4b_sd_image.py` 检查自动和手动分区大小、FAT 格式与文件复制、
输入校验以及失败时不发布不完整镜像。使用临时目录，不修改实体卡。
脚本与测试中出现的路径和依赖详见
[镜像工具说明](../scripts/README.md#生成分区镜像)。


## Phase 2 主机测试

```sh
./tests/dma/run_tests.sh
./tests/watchdog/run_tests.sh
./tests/power/run_tests.sh
./tests/mmc/run_tests.sh
./tests/sdio/run_tests.sh
```

`tests/dma` 覆盖 BCM2835 DMA 控制块布局、通道空闲/复位、缓存刷新、
范围/重叠拒绝和超时复位。`tests/watchdog` 覆盖 PM watchdog 的超时、
启停、喂狗、快照恢复和错误注入。`tests/power` 覆盖固件电源域新标签
请求、状态解码、响应校验和超时错误。真机诊断选项：
`--dma-test`、`--pm-test`、`--sd-dma-test`、`--sdio-test`、
`--sdio-cmd53-test` 均仅支持真机并输出
`DMATEST`/`PMTEST`/`SDDMATEST`/`SDIOTEST`/`SDIOCMD53TEST`。
`tests/mmc` 验证 SDHCI 状态机、两次 CMD5、CMD3/CMD7、CMD52 CCCR/CIS、
CMD53 字节/块模式编码与载荷、非 4 字节块、R5 错误、超时和复位恢复；
`tests/sdio` 验证 mmcnr 设备树、引脚、时钟和 DMA 资源校验。
`--sdio-cmd53-test` 真机通过 Function 1 的 ChipCommon 背板只读校验，
覆盖 SDIO I/O Reset 后重新识别、FBR/ALP/窗口控制与恢复，要求
`SDIOCMD53TEST PASS` 并恢复原 SD 启动。

`--sdio-data-test` 另要求 `SDIODATATEST PASS` 及
`block=1 rejected=1 recovery=1 wide=1 restored=1`，覆盖单/多块读取、
CMD53 对 CMD52-only 选择寄存器的范围错误及后续通信恢复、4 位读取与
恢复 1 位总线。后续主机完成 IRQ 与共享 IRQ 结果见下；成功数据写入、
SDIO DMA/function IRQ 和无线固件仍待验证。

`./tests/pcie/run_tests.sh` 检查控制器复位、窗口、链路、配置空间和错误
路径；`--pcie-bringup-test` 真机要求 `PCIEBRINGUP PASS`、`PCIEXHCI PASS`。
`./tests/usb/run_tests.sh` 独立模拟 consumer cycle，检查 command/EP0/
event 环回绕、短包 status、错误完成地址、停机超时、DMA 地址范围和
Hub 描述符/状态。真机 `--xhci-test` 要求 `XHCITEST PASS` 及
`reads=128 noop=128 stopped=1`，不验证下游 USB 设备类。
新增多根端口 EP0 模型：三设备 1920 次交替控制传输、关闭后 slot 复用、
20 种命令错误隔离及 Halted 后重新初始化、4 种单设备传输错误和 DMA
数据保留、72 种初始 workspace CPU/bus 别名拒绝。另直接编译 BSP
编排，以独立控制器 API 模型覆盖 16 个场景，包括五个根端口、全速
8 字节头→Evaluate Context→完整描述符、关闭顺序、停机失败保留
watchdog 和二次进入拒绝。十份错误实现反向控制均编译并被断言拒绝。
这些是主机模型，五个根端口同时连接不是已完成的真机拓扑验证。

新增 Hub 模型检查五级 route、最近/继承 TT、FS Hub MTT 位、父子关闭
顺序、8 种 Configure Hub/child Address 故障和故障祖先分支隔离。
`test_usb_hub_ports.c` 直接运行公共端口库，27 个状态/时间场景及
92 个写前/写后错误、正返回/长度故障；包括旧 C_RESET 清除丢写、
已经启用的端口复位丢写、单调时钟和超时。另直接编译真实 BSP 与
Hub 库，用独立控制器/端口模型执行 23 个场景：混合速度、0/3/4
子设备、protocol 2 默认 single-TT、上电写后失败、复位故障、短/
变化描述符、EP0 DMA 保留、关闭/停机失败、恢复读回及二次进入隔离。
13 份新增错误实现均编译成功并被断言拒绝；结果为模型证据。

`./scripts/build_rpi4b_cli.sh --xhci-hub-test` 单独启用 Hub 端口操作，
默认关闭，不能与 QEMU 组合。配置测试验证原根端口镜像隔离和真实
CMake 对缺依赖/SMP/QEMU/non-flat/无 cache 的拒绝。新增
`XHCITEST CHILD ...` 与 `CHILDREN ... cleanup=... cleanup_error=...`；
真机须核对指定外设的 port/route/TT/VID/PID、`identified=closed`、
`cleanup=1 cleanup_error=0`、`stopped=1` 及原 SD/CRC 恢复。
Hub reset 会改变连接设备状态，应只连接已确定的测试外设。尚未
执行本轮真机测试，也不代表键盘/存储类、USB 3 或热插拔可用。

bulk 核心模型：两台 FS/HS 根设备、四个独立 endpoint 共 1028 次
交替传输，另检查 HS Hub 后 FS child 的 route/TT 保留。覆盖
0/1/63/512/65536 字节、IN short、完整 ring flush、DCI 31 与低
DCI 混合、包长/地址/CPU 和 bus 别名/64 KiB 边界拒绝。10 类传输
错误、8 类 xHC Configure Endpoint 错误、4 类 SET_CONFIGURATION
错误均保持数据或 endpoint 归属，Disable Slot/Halt 失败不释放；
同设备其他 endpoint 可用独立 buffer 继续。未成功 USB 配置禁止
传输，复制 endpoint、bulk 活动时改配置/alternate/clear halt、
Hub 有子设备时改配置被拒绝。13 份 bulk 错误实现编译后被断言
拒绝。两种 ARM64 镜像已重建，无未定义符号；无 BSP bulk 调用或
真实 bulk 测试，不能算设备类支持。

`test_xhci_bulk_reset.c` 复用独立硬件模型，验证显式 pipe reset：
24 次成功恢复及 4680 次恢复后 TD；191 个转换阶段故障和 24 个
预检/状态/TT 拒绝。Running→Stop、Halted→Reset、Stopped→Drop，
读回 Disabled 后才可覆盖旧 ring；最近 HS TT 的实际 USB 地址、
single-TT index=1/multi-TT 真实端口、USB clear halt/两字节零状态、
Add 后 Running 及 host/device DATA0 均有独立断言。相邻 endpoint
和其他根设备不被改写；恢复故障隔离整个设备/后代，命令故障隔离
controller，每次故障再验证 Disable Slot/Halt 失败保留对象和 DMA。
22 份错误实现均先编译成功、再被断言拒绝。根/Hub ARM64 镜像
链接新 API 且无未定义符号；尚无 BSP reset 调用、BOT 协议恢复或
真机 bulk 证据。

`test_usb_config.c` 覆盖 FS/HS 完整配置读取和两 pipe 接口选择：
68 个有效配置、101 个结构/支持范围拒绝、57 个读取故障场景。
检验 header/full 精确长度和九字节头稳定性、无请求重试、输出只在
成功发布；稀疏 interface、交错 alternate、默认 0、重复/跨 interface
endpoint、control direction、包长、4 KiB 界限、畸形后缀和多个
候选拒绝均有断言。40000 份确定性畸形输入用实际长度的 ASan 分配
验证边界和输入不变。22 份错误实现编译后被断言拒绝。
`test_xhci_bulk_config.c` 组合实际解析器和 xHCI 核心：6 个拓扑/速度
会话，12 次真实 EP0 环读取、792 个 bulk TD，明确区分 descriptor
index=4、配置值=17、接口号=9。两种 ARM64 库编译和正常镜像构建
通过；正常 BSP 未引用新库对象，另有显式保留 API 的独立链接检查，
无未定义符号。无 BSP/设备类/真机接入。

`test_xhci_ep0_stall.c` 直接使用实际 xHCI 核心，独立模型保留 Reset
后的部分 control TD 状态，Set TR Dequeue 才能退役。119 次成功会话、
恢复后 15470 次 control/10010 个 bulk TD、336 个阶段故障、27 个
拒绝场景通过。覆盖 Setup/Data/Status STALL、31 个 Setup 起点、
零数据、各速度参数、single/multi-TT/继承 TT、两个 TT 方向、父子
隔离和未动其他 endpoint。Set Dequeue 的输出地址低/高位、DCS、
Stopped 读回独立注入错误；不提前覆写 ring、释放失败 DMA 或发送
新 Setup。错配/ED/超时不能变成可恢复 STALL，恢复失败不重试，
每次故障再验证 Disable Slot/Halt 失败不释放。26 份错误实现编译
后被断言拒绝，两种 ARM64 镜像链接新 API，无新增 BSP/类/真机证据。

`test_xhci_interrupt.c` 使用真实 xHCI 与独立 periodic context/
Normal TD 模型，85会话、132个context、5135次TD提交/5116份报告、
52故障、38预检拒绝通过。覆盖LS/FS/HS、IN/OUT、间隔向下取2幂、
HS两次/三次事务的最小包长、64KiB/long/short/ZLP、环回绕、
single/multi/继承TT、多slot同DCI、NAK期间无DMA写入与持续持有、
poll/command/control/bulk交错消费后的正确对象/缓冲区发布。
cached完成仍参与CPU/bus别名拒绝；复制对象、未配置、错误TRB、
slot/DCI、Event Data、完成码/残余、重复和Host Controller Event
均验证。连续事件证明poll每次最多一圈、同步等待仍累计超时。
失败Configure/Disable Slot/Halt保留整个对象/ring/data，成功
close/Halt清除整个interrupt对象；旧bulk transfer/reset/quiesce
拒绝内嵌ring state。26份错误实现编译后被断言拒绝，四种ARM64
镜像重建与两个独立三API ELF链接通过。该API仍无BSP/HID调用或
键盘真机证据，不代表xHC IRQ、热插拔或键盘已支持。

USB测试脚本清理主机SDK的include环境变量；共用主机头文件桩
`tests/genet/include/sinxos/stdbool.h` 统一使用系统`<stdbool.h>`，
避免VFS/IRQ桩先包含系统头后再遇到生产bool宏重定义。USB、
storage及GENET模型均用该一致定义回归。

`test_xhci_interrupt_cancel.c` 组合实际 `xhci_interrupt_cancel` 与
独立 Stop/FSE/Set Dequeue 模型：394成功会话、25090个取消后的新TD、
312个阶段故障通过ASan/UBSan。模型保留opaque部分TD，Set Dequeue
验证前任何ring覆写/lease释放都会失败；两个USB2 DATA toggle持续
配对，取消不Drop/Add/Reset/USB clear halt或重放。覆盖LS/FS/HS/
高带宽、根及三种TT拓扑、IN/OUT、两producer cycle、next/Link两侧、
NAK/部分/ZLP/短包、已缓存或抢先的正常完成、重复取消，以及输出
EP State全部八种滞后读值。其他端点事件仍缓存持有、接口配置保持。
停止事件ED/slot/DCI/指针/长度/重复/缺失/顺序、Stop/Set命令和完整
输出64位指针/DCS/保留位/状态逐项注错，失败close/Halt不归还DMA；
健康取消也不能清除已隔离endpoint。29份错误实现全部编译成功后
被断言拒绝；完整USB suite、四种ARM64镜像及两个独立保留四API的
ELF链接通过。仍无periodic的BSP/HID调用、错误恢复或新真机验收。

`test_xhci_interrupt_stall.c` 直接运行实际恢复API，以原始命令TRB、
USB Setup/IN数据、输出context和独立设备toggle验证
Reset(TSP0)→CLEAR_HALT→两零字节GET_STATUS→Set Dequeue。
84会话及84次同对象再次恢复、5544个新TD、576阶段故障和26预检拒绝
通过 ASan/UBSan。覆盖LS/FS/HS/HS高带宽、根及三种TT拓扑、IN/OUT、
部分/ZLP、两cycle和环边界、cached/已poll的STALL、同设备及其他slot
在途完成与各自lease。Set Dequeue/完整64位指针/DCS/保留位/Stopped
确认前任何ring覆写/lease归还都会失败；成功后DATA0配对、无旧报告
发布或自动重放，周期配置和带宽保持，未发TT clear或Drop/Add。
注入Reset/Set的命令错误、超时、指针/slot/输出状态和dequeue损坏，
两种USB请求的STALL/超时/错配/ED、0/1字节GET_STATUS、halt/保留位、
重复/Host Controller事件，逐项核对失败隔离和close/Halt失败保持。
scratch别名/边界、事件归属、健康/未知错误/重复失败恢复和重入均验证。
36份错误实现全部编译成功后被断言拒绝，前后未修改基线退出0；
完整USB suite、四种ARM64镜像及两个独立五API ELF链接通过。
尚无HID协议/报告解析/输入队列、BSP调用或新增真机验收。

`test_usb_hid_config.c` 使用独立描述符/读取模型，7727有效选择、219
结构/协议/归属拒绝、372读取故障及40000种畸形输入通过。覆盖LS/FS/HS、
键盘/鼠标、可选OUT、全部普通packet/interval范围及HS高带宽，完整集合
计数/alternate/跨接口端点冲突、HID位置/可选条目/版本、匹配中存在不支持
接口也不自动选另一接口的歧义拒绝；descriptor index和configuration value
区分、输出只在完整成功时发布、两次读取头一致/短读/失败均验证。

`test_usb_hid_boot.c` 把真实类/config/xHCI串成完整模型：先两次EP0读
配置、开interrupt IN、SET_CONFIGURATION，再SET/GET_PROTOCOL和键盘
SET/GET_IDLE。222会话、1579份报告、3116个已读事件、150控制故障、
32传输/取消恢复故障、28预检和72关闭/移除场景通过ASan/UBSan。
覆盖LS/FS/HS、根/三种TT、键码去重/换序/OEM字节、rollover三种错误、
先release再modifier/普通press、鼠标3..8字节/双向有符号/单字段空值、
LED等待期间IN完成、队列满整报告原子保留/再次poll、取消缓存报告、
取消/STALL恢复的队列空间预检和合成松键。绑定cookie防重复绑定，
scratch/report与类/设备/endpoint/controller别名、复制对象和重入拒绝；
关闭/Halt失败仍保留对象，成功后必须排空输入/释放状态才退役，已关闭
endpoint和NULL device DMA预检安全返回。故障包含类初始化/LED每阶段
STALL/超时/错指针/slot/ED/短长度/读回错误、坏报告、未知/重复事件、
取消/恢复失败；失败不发布新输入、不自动重放或重提TD。49份错误实现
全部编译后被拒绝（37类/生命周期、12配置；48个断言退出-6，移除NULL
保护的一份sanitizer退出1），三个未修改基线退出0。完整USB suite、
四种ARM64镜像和两个独立16 API ELF链接通过，正常BSP未调用HID类。
尚无OS输入节点/布局/控制台、指定键鼠真机、IRQ/热插拔证据。

`test_raspi4b_usb_hid.c` 组合实际BSP常驻会话、共享owner、配置/boot类/
xHCI，132会话、71启动/选择/传输故障、25预检和180已读事件通过
ASan/UBSan。覆盖LS/FS/HS、根/直接single-/multi-TT child、键鼠及可选OUT，
显式VID/PID/index/接口/协议/供电拒绝、先全DMA预检再USB、open IN先于配置、
绑定无自动submit；NAK期间释放owner后另一合法任务发command/poll，
IRQ/未持锁及类BUSY重入拒绝，独立report/control/scratch、LED期间
IN完成、取消/STALL恢复和关闭失败/Halt失败仍保留。成功close后未读按下/
仍保持/未读松键分别阻止retire。18份编译成功行为反向控制均拒绝，两个
未修改基线通过；完整USB suite、六种非法构建拒绝和两个独立11板级API
ARM64 ELF链接通过。`test_rpi4b_build_config.sh` 同时检查默认关闭和
硬件配置隔离。helper默认关闭、正常ELF不提取，尚无启动/端口/watchdog
入口、worker、输入节点/布局/控制台或键鼠真机证据。

`test_raspi4b_usb_hid_boot.c` 分别以键盘/鼠标配置编译实际shell入口，
各27个场景验证两项PCIe门禁、显式selector/供电、独立数量/CRC/期限、
报告/事件打印及继续shell，不以该API桩测试替代真实编排。
`test_raspi4b_usb_hid_diagnostic.c` 组合实际BSP指定端口编排、helper、共享
owner、Hub、HID/config及xHCI，仅建模OS/watchdog/寄存器及USB设备侧数据。
202个场景覆盖root/板载Hub、LS/FS/HS、键鼠、原先供电/未供电、32事件、
按下/松开和cleanup松键、每阶段control/command故障、NAK/立即空报告、
错误/额外输入/独立CRC错、恰好到期/poll内到期、时钟倒退/无效频率；关闭/
Halt/逻辑电源核对、旧输入排空、释放/退役、watchdog与sticky故障，以及
已Halt但仍retained的独立门禁均检查。输入CRC由Python zlib与显式
`struct.pack('<BBBBhh', ...)` 独立产生，逐字段核对捕获结果；合成释放
不进入期望CRC，poll过期后的旧事件也不计入released。
25份错误实现全部编译后被拒绝（24份断言退出、1份缺失poll前期限的
NAK循环被外部10秒期限终止），前后未修改基线退出0。包含忽略CRC/超量/
错误事件、捕获丢失/字节序错、期限/空报告节流/retained/Hub身份/供电/
close/Halt/恢复/松键/退役/watchdog/隔离检查。完整USB suite和配置隔离
通过，五种ARM64正常库/ELF/镜像通过；HID正常ELF实际提取入口/helper/
class/interrupt。专用镜像仍未上板，输入节点/worker与键鼠真机待完成。

`test_xhci_bulk_quiesce.c` 验证独立的 host 停止阶段：289 个配对会话、
37570 个恢复后 TD、467 个阶段故障、19 个拒绝及 19 份编译成功的
反向控制通过。FS/HS、四种 TT 拓扑、两管各四种状态的组合、两种
停止顺序、31 个 ring 起点及根/继承 multi-TT 各 33 轮连续恢复。
延迟 DMA 正向控制先证明超时并未停止 TD；随后验证两管 Stopped
期间的 class reset 不触发旧 DMA，ring/失败 span 至 Drop 后才
退役，类请求顺序为 class reset→IN clear→OUT clear。覆盖 Stop/
Reset 完成或读回失败、类请求失败和任一 pipe 恢复失败，以及失败
关闭/Halt 的持有语义。quiesce 不发 USB 请求，不初始化 ring、不
改 index/cycle 或允许 transfer；两种 ARM64 镜像链接通过。模型
中的明确类请求序列不代表生产 BOT 驱动已经实现，BSP/真机待接入。

`test_usb_bot.c` 此后直接组合生产 `usb_bot`、配置选择器和 xHCI，
独立 wire 模型核对真实 transfer ring 中的 CBW/data/CSW；不使用
假 quiesce/reset callback。1035 个正常/十三种关系场景、532 个
故障、61 个拒绝及 29 份编译成功的反向控制通过。840 条正常命令
含 FS/HS/最近或继承 TT、合法 LUN/CDB 长度、零数据/512/65536、
短包/填充/命令失败与一次 CSW STALL；195 个十三种关系/变体另列。
GET_MAX_LUN STALL 实际调用 EP0 恢复，data STALL 配对 pipe reset，
完整 reset 先停止两管再发 class reset、IN/OUT reset。对未知 IN
STALL 前缀返回 ENODATA 而不复制 CPU 数据；Phase Error 忽略 residue
但强制显式 reset。覆盖报文/超时/ED/错配/partial TD、类请求及
任一恢复阶段、重复调用和失败关闭/Halt 的持有语义，以及预检/
workspace CPU/bus 别名、对象复制、BUSY 重入与 tag 回绕。两种 ARM64
库和正常镜像构建、独立显式保留 BOT API 的 ELF 链接通过；正常
BSP 没有提取 BOT 对象；后续只读 SCSI/MSC 如下，块设备/真机仍待接入。

`./tests/storage/run_tests.sh` 的独立 CDB 脚本覆盖只读 SCSI 核心，
ASan/UBSan 下 1426 个场景通过：INQUIRY/TUR/CAPACITY10/16、
1/512/520/4096/65536 块长、uint64 容量、READ10 65535 限制和
32 位地址边界转 READ16、完整 chunk 才发布、准确 completed、
fixed/descriptor sense 声明长度/类型唯一性/错误映射、一次 sense
而不递归/重放、ready/generation/显式 reprobe、对象/别名/溢出/重入。
前置拒绝保持 `*completed`，通过预检后从零开始计数。
USB suite 中 `test_usb_msc.c` 实际连接 SCSI/MSC/BOT/xHCI，117 个
场景、719 条命令链，覆盖 FS/HS 根设备和四种 TT 拓扑，独立预先脚本
核对 DMA ring 上的 CDB，含 IN STALL/status1 的 sense、status0
ENODATA、短读及 CBW 超时后显式 reset/reprobe。24 份编译成功的反向
控制均被断言拒绝。两种 ARM64 库/正常镜像及独立保留新 API 的 ELF
链接通过；正常 ELF 没有提取这些对象，尚无 block/VFS/BSP 或真机调用。

随后新增默认关闭的 `CONFIG_SCSI_BLOCK`。storage runner 将
`test_scsi_block.c` 以 32/64 位 VFS ABI、有/无 pseudofs operations
运行四组各 83 场景：精确 geometry 表示、共享 owner、等待注册竞争、
短前缀读取、generation 失效、owner quarantine、offline/移除及旧
inode 回调。`unregister_blockdriver` 的 EBUSY 是先 unlink 后检查
引用，不能当作路径仍存在或直接重试；延迟回调与同路径新介质有断言。
USB runner 的 `test_usb_msc_block.c` 经真实 block/SCSI/MSC/BOT/xHCI，
两个 ABI 各 30 会话、145/185 条 wire 命令，CBW 内核对共享 owner
持有，模型调用生产 xhci_stop 后 poison transport 再调用旧 inode。19 份编译成功的
反向控制均被两个 ABI 断言拒绝（38 次），四种非法配置由生产 CMake
驱动 guard 拒绝。两个隔离 ABI 的 ARM64 库/ELF 和独立保留全部
11 个 API 的 ELF 实际链接通过；没有 BSP 调用、镜像生成或上板。

Pi 4B 实际 `raspi4b_xhci_owner` 现已包住根/Hub 自测整个生命周期，
控制回调也验证当前 task 持有同一 owner。新增 270 个锁场景、
两个 ABI 的实际 owner/block/SCSI 组合，以及公共 BSP 入口的
lock/IRQ/重入/unlock 故障验证；均通过 ASan/UBSan。12 份编译
成功的反向控制均被断言拒绝，包括隔离晚于唤醒等待者的错误顺序。
根/Hub 正常 ARM64 ELF 实际提取 owner API，无未定义符号，仍有
原 RWX LOAD 告警；未新增真机验收、存储 RAM 路径或块节点。

`test_raspi4b_usb_storage.c` 现组合生产 BSP 会话/owner 与配置/SCSI/
MSC/BOT/xHCI，144个会话、750条 wire 命令通过 ASan/UBSan；模型
独立检查明确目标、descriptor index/value/interface分离、供电额度、
每个真实payload的cache维护、首末块完整读取/重复比较/独立zlib CRC、
协议错误和失败close/Halt后的保留。共用 DMA 窗口4242个边界场景、
18份编译成功反向控制及六种非法配置拒绝通过。默认关闭的 helper
没有启动/shell/端口/watchdog编排或节点；ARM64库/正常ELF与独立
显式保留helper API的ELF链接通过，正常ELF未提取helper，无专用
镜像生成或上板。原root/Hub镜像重建通过，仍有RWX LOAD告警。

后续 `test_raspi4b_usb_storage_diagnostic.c` 组合实际 BSP 端口/watchdog
编排、Hub/helper/owner/SCSI/MSC/BOT/xHCI，173个场景、280条 SCSI
命令通过 ASan/UBSan。仅 OS、watchdog 和目标寄存器/DMA/events 为模型；
独立 CDB 脚本、精确 cache payload、FS/HS root/直接 single-TT child、
初始电源开/关、两种 CRC 模式、逐请求短读/超时和逐命令错误/超时、
成组/无切换能力/保留供电编码、清理错误/watchdog保持、原入口拒绝
及每次 TD 内真实共享 owner 重入
均检查；其他 root 和未选择的 Hub child 不能被访问或写入。
`test_raspi4b_usb_storage_boot.c` 直接编译实际 shell 启动入口，分别
有/无独立 CRC 各27场景，以诊断 API 桩只验证启动门禁和日志，不作为
wire 证据。`test_xhci_port_power.c` 的87场景检查单根 PP/PPC、读回、
活动 slot 拒绝、W1C 与其他根寄存器保持。

完整 USB suite 和配置隔离脚本通过；新增非法 CSV/算术注入/字段范围/
孤立参数/CRC成对/QEMU/Hub混用以及15种实际 CMake 配置拒绝。
18份有行为差异的错误实现均编译成功后被断言拒绝。CRC/仅重复比较
两种正常专用 ARM64 ELF 实际提取 BSP/helper/SCSI/MSC/BOT API，原
root/Hub 镜像重建通过，无未定义符号，既有 RWX LOAD 告警仍在。
新增镜像使用构建夹具身份，**不是已确认的真机目标，不能直接加载**。
无新增真机证据、块节点、写/挂载或全硬件完成结论。

新版 `--xhci-test` 增加 `XHCITEST ROOT port=...` 和
`XHCITEST SLOTS identified=N closed=N`，逐个识别其他已连接根端口的
设备并显式 Disable Slot。新增设备只读取描述符；原主设备若为 USB 2.0
Hub，仍执行原有配置和 128 次状态读取。真机除上述旧标志外还应核对
已知根端口设备的身份、`identified=closed`、`stopped=1` 及 SD/CRC
恢复；USB 2.0 Hub 下游设备、键盘/存储类和热插拔仍未实现。

`tests/watchdog` 还直接编译设备 ioctl，实现 mutex/设备注册桩，验证
标准状态结构、错误参数、超时取整、停止后保留设定和 keepalive 重装
完整超时。真机 `--watchdog-test` 要求 `WATCHDOGTEST PASS`。
故意超时复位的示例（路径和网络按现场配置）：

```sh
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-pm-test-watchdog-reset/sinxos-rpi4b.img \
  --tftp-dir /tmp/tmp.WZ5jq0JVyq/192.168.1.3 \
  --server 192.168.1.2 --client 192.168.1.3 \
  --log /tmp/sinxos-watchdog-reset.log \
  --expect 'WATCHDOGTEST PASS' \
  --expect-reset-after 'WATCHDOGRESET ARMED timeout_ms=3000' \
  --restored-expect 'SD: FAT root mounted read-write' --allow-reboot
```

`--recover-on-reset` 为其他诊断提供非预期复位后的恢复，仍判定诊断失败。
`python3 -m unittest discover -s tests -p test_rpi4b_hardware_ram_unit.py`
验证 runner 的复位、标志时序、CRC 和恢复失败分支；不模拟真实硬件。

GENET 物理链路诊断：`./scripts/build_rpi4b_cli.sh --genet-physical-test`，在 192.168.1.2/192.168.1.3 对端可达的物理链路上输出 `GENETPHYSICALTEST PASS`；不包含中断或网络协议栈。

GENET IRQ 诊断 `--genet-irq-test` 做 513 次物理 ARP 往返，要求
`tx=513 matched=513 irq_rx=513 irq_tx=513 stopped=1 error=0`。
首轮 226/225 超时的记录必须保留；后轮通过不能证明根因已解决。

GENET IPv4/ARP 网卡及标准 UDP socket 的 100 Mbps 真机验收：

```sh
./scripts/build_rpi4b_cli.sh --genet-net-100m-test
python3 tests/rpi4b_udp_echo.py --interface eno1 -- \
  python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-genet-test-phy-pm-net-test-genet-100m/sinxos-rpi4b.img \
  --tftp-dir /tmp/tmp.WZ5jq0JVyq/192.168.1.3 \
  --server 192.168.1.2 --client 192.168.1.3 \
  --log /tmp/sinxos-genet-net-100m.log \
  --expect 'GENETNETTEST PASS' --expect 'speed=100 restored=1000' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

使用唯一日志名保留每轮结果。对端 helper 只回复正确源地址、端口和
载荷格式，记录实际收包及网卡错误计数，分别报告整轮/首 UDP 前/UDP
区间增量。529 包/236464 字节无重传，两轮 ifup/down；任何超时均失败。
2026-12-17 最终 100 Mbps 测试全部匹配且对端错误无增量，原 PHY 广告和
1000 Mbps 恢复。`--genet-net-test` 使用原协商速率，四次千兆测试均有
丢包，且部分轮次对端记录 CRC 错误，根因未隔离；不得宣称千兆稳定。
公共网卡/PHY 模型测试由 `./tests/genet/run_mdio_tests.sh` 运行，
包括单 IRQ 积压 65 帧重排队、坏帧后恢复、TX 超时、队列/锁/IRQ 故障。

PL011 真机 RX IRQ、缓冲与阻塞接收验收：

```sh
./scripts/build_rpi4b_cli.sh --uart-irq-test
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-uart-irq-test-pm/sinxos-rpi4b.img \
  --tftp-dir /tmp/tmp.WZ5jq0JVyq/192.168.1.3 \
  --server 192.168.1.2 --client 192.168.1.3 \
  --log /tmp/sinxos-uart-irq.log --uart-irq-test \
  --expect 'UARTIRQTEST PASS bytes=4096' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

runner 在 READY 后逐块发送 32×128 字节并等待每块 ACK，之后验证 shell
交互和重启；每次等待 30 秒以容纳诊断失败时的 watchdog 复位和恢复。
不得与 `--expect-reset-after` 组合。2026-12-17 真机接收 4096 字节，
记录 256 次 IRQ，SD CRC 不变并恢复。TX 仍轮询，通用 UART/termios、
流控及其他 UART 未验收。`bash tests/serial/run_tests.sh` 运行公共接收
核心的 ASAN/UBSAN 测试；runner/helper 单元测试：

```sh
python3 -m unittest discover -s tests -p 'test_rpi4b_*unit.py'
```

SDIO 主机 command/PIO/transfer IRQ 验收可使用无网络依赖的串口 RAM
加载；要求主机安装 `sx`（lrzsz）、U-Boot 支持 `loadx`、串口已设置为
115200/raw，镜像长度为 1024 字节倍数：

```sh
./scripts/build_rpi4b_cli.sh --sdio-irq-test
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-pm-sdio-irq-test/sinxos-rpi4b.img \
  --serial-load --server 192.168.1.2 --client 192.168.1.3 \
  --log /tmp/sinxos-sdio-irq.log \
  --expect 'SDIOIRQTEST PASS' \
  --expect 'reads=192 detached=1' \
  --expect 'SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

`--serial-load` 跳过网络设置、ping 和 TFTP，仍检查 RAM 范围、加载长度、
镜像 CRC、SD CRC 及原启动恢复；`--server/--client` 保留为 runner 参数，
串口加载时不据此访问网络。未知 loader 状态不主动复位；XMODEM 超时先发
协议 CAN 取消，并要求看到 U-Boot 提示符后才允许恢复。该次真机输出
`count=680 waits=680 reads=192 detached=1`，启动区 CRC 不变。
可添加 `--sd-dma-test`，改用
`_build/raspi4b-cli-pm-sdio-irq-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img`，
并要求 `SDDMATEST PASS` 及 `sd_reads=10 sd_after=1`。两控制器通过 IRQ158
分发器同时注册；额外 10 次 SD DMA/PIO 比较分布在 SDIO 读取前、两种
总线宽度的测试期间及 SDIO 解绑后。此项验证交替读和回调生命周期，
不等同于同时在途 DMA/PIO 的压力验收。
公共寄存器模型由 `./tests/mmc/run_tests.sh` 测试，覆盖 2048 次快速命令、
合并/提前事件、虚假唤醒、超时/数据错误恢复及等待/通知失败。

网络 RAM 加载也可用 `--tftp-port` 指定临时目的端口（默认 69），但
需要 U-Boot 编译启用端口覆盖支持及主机网络放行；当前测试板的高端口
尝试失败，不能据脚本设置成功认定固件支持该功能。临时设置不保存环境。

BCM43455 背板 RAM 诊断：

```sh
./tests/wireless/run_tests.sh
./scripts/build_rpi4b_cli.sh --wifi-bus-test --sd-dma-test
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-pm-wifi-bus-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img \
  --serial-load --server 192.168.1.2 --client 192.168.1.3 \
  --log /tmp/sinxos-wifi-bus.log \
  --expect 'WIFIBUSTEST PASS' \
  --expect 'written=4096 checks=4 restored=1 held_reset=1 core_restored=1 power=1' \
  --expect 'reads=192 detached=1 sd_reads=10 sd_after=1' \
  --expect 'SDDMATEST PASS' \
  --expect 'SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

公共 ASAN/UBSAN 模型覆盖分段/地址回绕、FBR 块模式与字节尾段、
选择器失败/缓存失效、R5/传输错误、完成字节统计、清理重试、未知芯片、
CR4 控制读回、TCM 布局与 bank index 恢复错误。真机诊断保存 1024 字节
RAM，在 1/4 位模式分别写读两个模式，然后恢复原 RAM 和已停止的 CR4；
不允许运行中的无线固件或蓝牙客户端。该 RAM 诊断不包含无线扫描、关联或数据收发；后续独立扫描验收见下文。

BCM43455 外部固件启动与身份查询诊断：

```sh
python3 -m unittest discover -s tests -p 'test_bcm43455_resources_unit.py'
python3 -m unittest discover -s tests -p 'test_rpi4b_hardware_ram_unit.py'
./tests/wireless/run_tests.sh
./tests/test_rpi4b_build_config.sh
./scripts/build_rpi4b_cli.sh --wifi-control-test --sd-dma-test
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-pm-wifi-control-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img \
  --serial-load --server 192.168.1.2 --client 192.168.1.3 \
  --log /tmp/sinxos-wifi-control.log \
  --expect 'WIFICTRLTEST PASS' \
  --expect 'uploaded=645379 verified=645379' \
  --expect 'protocol=1 stopped=1' \
  --expect 'CDC stage=4 tx=2' --expect 'ver=1 mac=1' \
  --expect 'reads=192 detached=1 sd_reads=10 sd_after=1' \
  --expect 'SDDMATEST PASS' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

固件启动单项用 `--wifi-firmware-test` 和对应独立目录，期待
`WIFIFWTEST PASS`，不期待 CDC 行。上述字节计数对应硬件指南记录的外部
资源；改变输入时必须重新核对 manifest，不能沿用旧计数。输入用
`--wifi-fw/--wifi-nvram/--wifi-clm/--wifi-license` 指定，默认取主机
linux-firmware。CLM 仅保留，未应用。镜像不写 SD，只覆盖无线芯片 RAM；
诊断先验证原 RAM 恢复，再下载固件，结束恢复原 inactive CR4 和卡端控制
状态。串口加载按镜像大小设置 300–900 秒超时，长度和 CRC 匹配才启动。

主机模型另覆盖逐段补齐/读回、布局/token、HT/Function 2/mailbox 失败，
以及 FIFO fixed addressing、帧校验、序号/额度回绕、过期 CDC 回复、
事件穿插、超大/截断回复、喂狗失败、R5/传输错误和终止恢复。
真机通过的子项和未通过的项目以硬件指南为准，不能由构建或模型通过推断。

CLM 诊断使用 `--wifi-clm-test --sd-dma-test` 与独立目录
`_build/raspi4b-cli-pm-wifi-clm-test-sd-readonly-sd-dma-test/`；沿用 RAM
runner，改期待 `WIFICLMTEST PASS`、`CDC stage=4 tx=11`、
`size=4733 acknowledged=4733 chunks=7 status=00000000 complete=1 version=1`
以及前述 FW/SD/恢复标志。计数对应硬件指南的 4733 字节 CLM 输入。
模型另覆盖 SET ACK 回显、段确认/首尾标志、下载失败、状态错误和短回复。
CLM 诊断不设 country、不扫描、不关联或发无线数据帧。

能力诊断 `--wifi-caps-test --sd-dma-test` 独立构建，真机期待
`WIFICAPSTEST PASS`、`CDC stage=4 tx=20` 和
`ioctl=2 channels=20 2g=11 5g=9 bands=6 country=US/0 mask_verified=1 mask_restored=1`。
信道和 country 是本轮固件的观测值；测试不主动设置 country。
构建隔离测试覆盖 caps/scan 依赖缺失拒绝、QEMU 拒绝及默认关闭。

被动扫描诊断：

```sh
./scripts/build_rpi4b_cli.sh --wifi-scan-test --sd-dma-test
python3 tests/test_rpi4b_hardware_ram.py \
  --image _build/raspi4b-cli-pm-wifi-scan-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img \
  --serial-load --server 192.168.1.2 --client 192.168.1.3 \
  --log /tmp/sinxos-wifi-scan.log \
  --expect 'WIFISCANTEST PASS' \
  --expect 'uploaded=645379 verified=645379' \
  --expect 'protocol=1 stopped=1' \
  --expect 'event=1 late=0 status=0 reason=0 up=1 down=1 mask_restored=1 complete=1' \
  --expect 'reads=192 detached=1 sd_reads=10 sd_after=1' \
  --expect 'SDDMATEST PASS' \
  --restored-expect 'SD: FAT root mounted read-write' \
  --recover-on-reset --allow-reboot
```

WLAN 常驻会话使用独立的 `--wifi-runtime-test --sd-dma-test` 镜像：
`_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test/sinxos-rpi4b.img`。
编译/链接真实 `BCMF_NETDEV`、station 和 BSP 入口，不配置虚构 AP、不调用
ifup/UP/scan/join。两轮固件/CLM open/close 中检查排他所有权拒绝，
并在活跃会话及关闭后读取 SD，期望 `rounds=2 conflicts=2 sd_reads=4`、
非零 IRQ/waits、上传量等于读回量和 `closed=1 cleanup=0`。
runner 使用 `--restore-only-after 'closed=1 cleanup=0'`；PASS 与安全
关闭分别判断，失败但关闭成功也须恢复 SD，不能跳过失败判定。

2026-12-18 首轮 runtime 真机只完成第一轮关闭，第二轮在 stage2
超时，旧镜像退出 shell，runner 因缺少提示符而停止，未确认 SD 启动恢复。
已加入枚举前 I/O reset、init/status/response 输出和关闭成功后保留
shell 的修正，尚需断电重启真机后重新验收，不能把这次记作 PASS。
细节和日志见硬件指南。主机 ASAN/UBSAN 另覆盖 WLAN worker 的额度/
帧队列/取消/断链/关闭隔离，以及 BSP country 与部分所有权失败。
后续拆出真实 `raspi4b_wifi_transport.c`，直接模型覆盖 49 个首次 open、
50 个复用 host 的 open 和 24 个 close 边界。关闭失败保留原对象，
成功关闭后重建会话，诊断取得所有权后旧 host 失效；共享 SD 失败
不能记 PASS，失败但硬件关闭成功须保留安全恢复条件。看门狗文件
关闭失败后重新启动看门狗，重启失败仍隔离。ASAN/UBSAN 通过，
移除 I/O reset 或关闭后的看门狗重启，两种反向模型均失败；
这些是模型验证，真机二次枚举修正与 SD 恢复仍未验收。

扫描结果可为空，不以 AP 数量作为稳定的环境条件；必须收到事件26成功、
完整解析结果并确认清理。模型覆盖被动参数、D11AC 信道、整组 BSS/IE/SSID
边界、UP/SCAN/事件/结果/喂狗/timeout/FIFO 失败及 DOWN/掩码/回调恢复。
芯片清理失败不算通过，runner 仍要求原 SD CRC 和 FAT 启动恢复。
扫描结束后 DOWN 触发的迟到事件会标记 `late=1`，不能补算等待期完成；
第一次事件结果不会被清理期事件覆盖。失败时也在返回前输出完整 SCAN 行。
CDC 大回复模型同时要求 8192 字节回复和 1518 字节控制发送上限，
真实输入的 1502/1503 字节边界不允许静默截断。

2026-12-18 第三轮真机 `WIFISCANTEST PASS`，`CDC tx=29 rx=32 events=2`，
SCAN `stage=5 count=16 2g=16 5g=0 polls=112 event=1 late=0 status=0 reason=0
up=1 down=1 mask_restored=1 complete=1`；原 SD CRC 和 FAT 启动恢复。
数量和频段分布仅是本轮环境观测，不能写成固定环境断言。

`test_station.c` 测试开放/WPA2 显式关联控制：LINK 加 WPA2 状态6才进入
身份验证，SSID/BSSID 回复必须匹配，连接前数据不交付，断链后停止交付。
覆盖 ACK 后缺事件、只有 LINK 无握手、supplicant timeout、SSID 失败、
查询期间断链、错误身份、其他 BSSCFG、PMK 缓冲清除，以及配置/UP/join/
FIFO/掩码/DOWN 失败和回调重入。这个 API 尚无 BSP 真机关联测试；
必须先指定测试 AP、认证方式和部署地区，不能以扫描成功代替关联。
最终 `-d` 镜像 SHA-256
`42618460bf9225b702625eddf7f518a8ec276499ccd0873083f99175a1b250de`
再次通过同样的扫描/清理/SD 恢复断言，runner 正常退出。此镜像尚无
station join 调用，不能用于声称实际 WPA2 握手或联网已经通过。

## OS keyboard/mouse 输入上层与 HID 事件适配

运行 `bash tests/input/run_tests.sh`，实际编译 `drivers/input/input_upper.c`
和 `usb_hid_input.c`，仅OS同步/heap/poll/VFS建模；真实公共输入头、X11定义、
legacy kbd_codec枚举与USB事件结构参与编译。无wheel/有wheel两种ABI各覆盖
256个独立数值映射、100轮两个实际进入semaphore等待的pthread读者竞态、
1000轮广播回绕、16读者/16设备/255容量边界、全读者原子背压、完整记录、
鼠标padding、poll绑定/断开/排空、pending open旧inode指针、lower回调重入/
open内注销、发布/注销/close失败以及解锁失败在等待者运行前的隔离。17份
行为错误实现全部编译后被拒绝（16断言、1 ASan），前后未修改基线通过。
`tests/test_rpi4b_build_config.sh` 另检查默认关闭和六种非法依赖拒绝。
完整USB回归通过。两种ARM64配置正常库/ELF/镜像与两个独立保留12 API的
ELF无未定义符号，既有RWX告警保留。没有BSP实际输入调用、节点/worker、
QEMU内核运行或新真机证据。legacy void投递无法返回背压，未来HID worker
必须使用checked接口，并在队列满时只重试同一CPU事件的enqueue。

随后加入 `USB_HID_INPUTDEV` 私有worker和retained查询API。相同入口现在
另测两种ABI各200轮键鼠启停、42个隔离故障：快速stop/start代数、回调请求、
CPU pending背压、close→旧输入排空→release→释放排空→retire、失败open也
关闭、guard失败只调用一次、cleanup失败不重试/不喂狗、队列创建/重排/取消/
释放、旧unlink文件和同名替换。16种行为变体在两种ABI均编译后被断言拒绝，
前后基线通过；配置测试新增worker缺adapter/缺workqueue的两种拒绝。

`bash tests/input/run_usb_composition.sh` 也由总入口运行，跨TU保留不同OS
模型，组合实际worker/输入上层/转换/BSP helper/共享owner/HID class/xHCI，
每种ABI覆盖18个LS/FS/HS root/最近或继承TT会话、4个wire失败、2个隔离
close/Halt失败和1087次owner-free输入加锁检查；通过字符设备实际read
核对X11数值、press/release及有符号鼠标位移。只有OS和硬件/USB设备侧与
已寻址transport接入建模，不包含实际BSP端口/电源/watchdog启动绑定。
两种ARM64正常库/ELF/镜像与独立19 API ELF、storage/键盘/鼠标三个实际
指定端口诊断的ARM64库/ELF/镜像通过。主机模型和链接不替代实际内核/真机。
下一依赖是USB raw PM watchdog与WLAN `/dev/watchdog0`的多客户端协调，
再接实际常驻BSP入口；全部20类硬件及原SD恢复要求保持。


共享 PM watchdog 协调器回归（2026-12-19）：

`bash tests/watchdog/run_tests.sh` 新增编译实际coordinator/raw/字符设备/
整机复位/BSP watchdog诊断，只替代内核、CNTVCT、MMIO和VFS原语。覆盖
1600租约周期、raw与两个文件同时存在、dup独立配置/STOP、active close拒绝、
19隔离故障、51逐寄存器故障边界和IRQ/重入/锁/终止准入；首次武装、加客户端、
续期、last/nonlast STOP分别扫描。检查失败STOP已停止或延长硬件时仍恢复原
最早期限、解锁失败在唤醒前隔离，以及实际BSP普通诊断、提前取消和故意超期。
14份错误实现全部编译后被断言拒绝，前后未修改基线通过。

USB总入口新增 `test_raspi4b_usb_hid_guard.c`：实际指定端口引擎、owner、
helper、Hub/HID/config/xHCI、PM协调器和raw驱动，仅模型OS/CNTVCT/MMIO/
DMA/设备侧。24个root/Hub、LS/FS/HS、初始供电和键鼠组合中，USB释放自己的
租约后peer仍受保护；隔离Halt失败保留USB租约，peer频繁续期也不能超过USB
原期限。shell四变体核对 `watchdog_stopped=0 guard_released=1` 独立输出。
WLAN transport分别编译新旧模式，物理ACTIVE peer在新模式可共存、旧模式
保持拒绝；这些是transport设备桩，不能当成真实WLAN/USB并发运行。

配置测试补齐coordinator依赖的四种拒绝以及字符设备/PCIe缺guard拒绝，
脚本产物显式包含GUARD。两种输入ABI、指定storage/键盘/鼠标和WLAN+HID
共六种ARM64正常库/ELF/镜像、两个33 API独立ELF通过；`nm -u`为空，正常
ELF实际提取coordinator，既有RWX告警保留。没有加载或启动这些镜像；指定
身份1234:5678仍只是夹具。常驻HID worker未接BSP启动回调，新协调器的期限、
混合负载与失败恢复仍须真机验收。完整20类硬件与原SD恢复要求保持。


Pi 4B 实际常驻HID绑定回归（2026-12-19）：

`python3 tests/input/run_board_composition.py` 已由输入总入口调用。跨TU保留
不同kernel模型，链接真实binding/worker/input upper/adapter/VFS、PCIe owner
包装及准入、selected-port/Hub/helper/HID/config/xHCI、PM协调器/raw。只替代
内核、PCIe硬件body、MMIO/DMA和USB设备侧，不把PCIe body桩当作硬件验证。
两种wheel ABI各24个root/Hub、LS/FS/HS、初始供电/键鼠会话，以及同一模拟板
4次会话启停；通过实际字符设备read核对Shift+a press/release、鼠标有符号
位移和松按钮。每种ABI的成功流程共874次owner-free输入加锁检查。

29个独立子进程覆盖两个PCIe门禁、资源/身份/配置/control/command打开失败、
rollover/STALL、Hub disable/power读回、Halt、owner及binding解锁、到期peer、
启动/STOP丢写、满16租约、旧reader和嵌套owner准入。外部helper已有输入时
busy打开必须不读/不关闭/不退役它。正常停止在CPU背压期间保留controller
reservation和租约，公共PCIe/广泛/指定诊断均拒绝且不写MMIO；成功释放本
租约后peer仍受保护。失败Halt下peer反复续期也不能越过USB原期限。

配置测试增加runtime缺session/worker/guard拒绝，默认仍关闭。没有CLI/boot
调用、默认物理目标/节点/供电或新真机证据；旧inode断开后的非零空读按既有
ENODEV契约，零长读取仍为0。模型和ARM64链接不代替实际内核运行、按恢复
顺序验收的指定键鼠或其余硬件。

15种错误变体在两种ABI均编译成功并被断言拒绝，前后未修改基线通过。
完整input/USB、PCIe核心和配置隔离回归通过。ARM64有两种ABI正常库/ELF/
镜像、两个独立51 API ELF及仅PCIe/root/Hub/storage/键盘/鼠标六种兼容
镜像通过。正常ELF随xHCI对象包含runtime transport，没有BSP输入binding
或启动调用；输入binding/worker由独立API ELF强制提取。既有RWX告警保留。
镜像/库/compdb和证据哈希见 `/tmp/sinxos-hid-board-runtime-manifest-20261219.json`。


显式usbhid入口回归（2026-12-19）：

- `tests/shell/run_input_tests.sh` 现在另测实际shell循环、解析/分发、扩展
  元数据验证、帮助/发现、内建名称冲突、禁用表、引号/参数上限。扩展handler
  使用模型，既有行编辑/历史测试保留。
- `tests/input/run_tests.sh` 两种ABI另编译真实命令模块，API/VFS/时间为模型，
  覆盖严格字段/数值、异步错误状态、键鼠记录、14个隔离watch/open/read/
  clock/sleep/close故障、有限冻结时钟、晚事件拒绝及重入。空读取EAGAIN才
  等待，部分/零记录不发布，不自动启停。
- `run_board_composition.py` 每种ABI新增24个真实命令/binding/worker/input/
  PCIe owner包装/指定端口/helper/Hub/HID/xHCI/PM会话。VFS原语调用真实字符
  上层，OS、PCIe硬件body、MMIO/DMA/设备侧仍为模型。实际读取Shift+a按下/
  释放和有符号鼠标位移/松按钮；register/start请求无USB/PM写，停止后确认
  退役。每种ABI总1738次owner-free检查。另一个隔离子进程使reader close
  失败，确认file保留、一次Halt、停止续期且不retire/撤租约。
- USB总入口新增实际board shell的5个runtime启动/退出场景，硬件PCIe/xHCI
  诊断桩一旦调用立即失败；检查命令表可见，纯资源错误不阻断安全shell。
  CLI/CMake拒绝混用boot诊断，runtime选项没有默认目标/节点/供电。

20种行为变体全部编译并被拒绝：14种命令变体分别在两种ABI测试，另有3种
通用shell和3种boot变体；各自前后基线通过。完整input/USB/shell/config通过。
六种ARM64正常镜像（runtime两ABI、QEMU、原storage/键盘/鼠标）链接通过，
runtime实际提取完整输入路径，boot反汇编无自动PCIe/xHCI硬件诊断调用。
QEMU的`test_rpi4b_shell_input.sh` 仅验证普通shell输入，不代表USB或真机。
既有RWX告警保留。证据索引为 `/tmp/sinxos-hid-command-manifest-20261219.json`；
仍须先恢复原SD/CRC并完成WLAN两轮、只读pinctrl/core，再验证指定USB设备。


Pi 4B SPI板级生命周期回归（2026-12-19）：

`bash tests/spi/run_tests.sh [基础.dtb]` 新增两种SPI描述ABI的真实resources/
master/core/GPIO/pinctrl组合，ASan/UBSan下每ABI244个正常边界、四种故障
（无效失败写/已作用失败写/持续失败/静默丢写），共976次跨资源注入。
每ABI906个fixture完成原寄存器/latch、锁、内存及clock/pin全部归还检查；
113个mutex不确定模拟OS仅证明隔离，随后丢弃，不能作为软件/真机恢复。
五控制器路由与模式/速率、完整设备ID/稀疏CS1、原OUTPUT latch、未知DTB
pull保留、只读provider拒绝/零写接纳、正provider错误、外部pin变化普通close
拒绝/显式恢复、总线外层别名均有检查。模型要求先master detach再恢复pin，
最后release platform；发生未知停机或mutex/pin故障时保留必要归属。
17种错误源码各两ABI编译后被断言拒绝，前后基线均通过；默认关闭和七种
非法依赖/平台配置拒绝通过。GPIO和I²C相关完整回归继续通过。
两种ARM64真实库/正常镜像和强制四bus API ELF链接通过、无未解析符号，
正常镜像仍无SPI入口。索引 `/tmp/sinxos-spi-bus-manifest-20261219.json`。
仍无实际platform provider、可写board policy、节点或新增真机收发；不能把
模型或独立ELF当作SPI排针、AUX或全硬件支持完成。


SPI父频率上界路径回归（2026-12-19）：同一 `tests/spi/run_tests.sh` 现在将
原core/master/BSP场景分别通过fixed和显式ceiling入口运行。core共1032场景
（494×2+44），两种master描述ABI各972/980（485/489×2+2），两ABI的BSP各
1952次跨资源故障、1814个完整关闭fixture及226个只隔离后丢弃的模拟OS。
独立设备侧模型在每SCLK半周期轮换实际父频率，检查上界分频和半周期界限、
四mode/两CS/FIFO边界、完整收发、跨组请求期限以及慢时钟超时；分频极端
算术夹具不声明实际吞吐。失败仍保留必要clock/pin/controller，owner显式恢复
关闭不重放。11种错误源码各两ABI编译并断言拒绝，三层各两ABI前后基线通过。
两种ARM64实际库/普通镜像和独立七API ELF通过、无未解析符号，普通镜像仍无
SPI运行入口。索引 `/tmp/sinxos-spi-ceiling-manifest-20261219.json`。这些测试
不能提供真实连续上界、无毛刺、外设时序、实际provider或任何新增真机证据。


AUX SPI公共核心回归（2026-12-19）：`tests/spi/run_tests.sh` 另直接编译真实
`bcm2711_aux_spi.c` 与独立四槽FIFO/移位器/CS尾部模型。ASan/UBSan共1047个
场景：720个mode0/2、fixed/显式ceiling、GPIO CS0/2/31、1..65535长度和五种
TX/RX布局；24准入拒绝、26预检拒绝、52个MMIO/CS边界乘五种故障效果共260
场景，以及17个时限、分频和动态父频率场景。模型在移位器或CS尾部仍忙时
拒绝健康停机，并检查静默丢写后的部分接收、额外RX、CS顺序、重入和显式
恢复。22个错误源码全部编译成功并被断言拒绝，修改前后基线通过：尾包屏障、
RX字节序、24位宽度、四包上限、BUSY、停机读回/空闲证明、先撤销CS或先恢复
极性、cs_pending、片选错误、丢弃RX、分频/CS/CNTL1、伪报固定速率、初始
漂移覆盖和清理失败后清FAULT。配置测试确认默认关闭且拒绝非ARM64、非flat、
SMP。QEMU普通shell和实际板HID runtime配置均构建真实AUX库、正常ELF/镜像、
独立四AUX API ELF；组合配置另保留normal SPI七API共十一API ELF，全部
`nm -u`为空，普通ELF没有AUX或SPI调用。证据
`/tmp/sinxos-aux-spi-manifest-20261219.json`。这不是AUX引脚/Pi 4B真机验收，
实际资源/gate/provider/OS入口、CPHA1、native CS、指定外设波形和失败恢复
仍待完成，全部20类范围和原SD恢复顺序保持。


AUX SPI板级DTB资源回归（2026-12-21）：`tests/spi/run_tests.sh` 现编译真实
`raspi4b_aux_spi_resources.c` 和共享 `raspi4b_bus_dtb.c`，通过独立
`aux_fixture.dts` 执行86个只读场景。覆盖Pi 4B SPI1精确MMIO、共享IRQ拓扑
（DT input93→中断ID125）、CPRMAN→AUX clock1、8字节AUX gate provider、
GPIO provider、1..32显式active-low GPIO CS、mode0/2单lane子设备、GPIO19..21
ALT4以及pinctrl/GPIO/MMIO/重复provider冲突；69类畸形字段与能力拒绝，失败
不发布输出且不修改DTB。真实基础DTB保持禁用时返回ENODEV，仅在内存启用后
仍因缺CS/pinctrl拒绝，SPI2无Pi 4B可用路由证据返回ENOTSUP。20份错误源码均
编译成功并被断言拒绝，前后基线通过；配置隔离验证默认关闭和两种缺失依赖
拒绝。QEMU与硬件runtime配置实际构建库/普通ELF/镜像以及强制五API ELF，
普通ELF没有AUX核心/资源入口，独立ELF无未解析符号。证据
`/tmp/sinxos-aux-spi-board-manifest-20261221.json`。没有真实gate/clock/pin/
GPIO provider、失败恢复生命周期、OS入口、指定外设或新增真机验收。

共享pinctrl租约输出回归（2026-12-21）：`tests/gpio/run_tests.sh` 直接链接
真实 `bcm2711_pinctrl.c`/GPIO模型，新增28个输出操作故障边界，覆盖单bit
SET/CLR、GPIO31/32 bank、相邻位不变、无操作零写、外部mux/level变化、
复制/未申请/非OUTPUT/FAULT lease拒绝，以及写失败前漏发、写后错误、静默
丢写和持续失败。每次失败可能生效时保留FAULT和占用，清除故障后显式
restore恢复原状态。12份错误源码均编译成功并被断言拒绝，前后基线通过；
完整GPIO与窗口回归继续通过。ARM64真实pinctrl库、普通ELF和强制保留新API
的独立ELF链接通过，普通镜像无新API调用，独立ELF无未解析符号。证据
`/tmp/sinxos-pinctrl-output-manifest-20261221.json`。该API不保证多pin同步/
无瞬态，也未接入AUX CS或真机；全部20类和原SD恢复顺序保持。

AUX SPI板级生命周期回归（2026-12-21）：`tests/spi/run_tests.sh` 直接组合
真实AUX bus/resources/core/GPIO/pinctrl与独立设备/寄存器模型。覆盖固定
与ceiling模式、设备0 mode0和设备1 mode2双CS收发、287字节累计、DTB设备mask/mode/限速、
22种非法配置、描述符/结果/缓冲别名、中断上下文、共享门控位保留、初始化
各阶段失败、正返回值、pinctrl/平台释放失败、CS时序不确定、外部pin变化及
pinctrl lease故障后的外部修复/显式关闭。15份错误源码全部编译并被断言
拒绝，前后基线通过；配置隔离新增七种缺依赖/平台拒绝且默认关闭。实际
ARM64硬件配置编译真实库、普通ELF/镜像和强制五API独立ELF，独立ELF无未
解析符号并实际带入pinctrl输出，普通镜像无AUX bus/core调用。证据
`/tmp/sinxos-aux-spi-bus-manifest-20261221.json`。仍无实际gate/clock平台
provider、可写pinctrl policy、task mutex、OS节点、指定外设或真机证据。

BCM2711 PWM公共核心回归（2026-12-21）：新增 `tests/pwm/run_tests.sh`，直接
链接真实 `bcm2711_pwm.c` 与独立双通道寄存器模型，ASan/UBSan运行23组场景、
100个初始化/apply/restore MMIO故障边界。覆盖range/duty、极性/SBIT、双通道
启停改写顺序、运行中先停再改RNG/DAT、固定/显式ceiling、重入、保留原静态
配置、外部漂移、失败恢复和FAULT显式解除。18份错误源码全部编译成功并被
断言拒绝，前后基线通过；配置隔离验证默认关闭并拒绝缺ARM64/FLAT/SMP。
QEMU和实际板ARM64实际库、普通ELF/镜像、强制六API ELF通过，普通镜像无
PWM入口，独立ELF无未解析符号。证据
`/tmp/sinxos-pwm-manifest-20261221.json`。尚无PWM资源/时钟/引脚/provider/
OS入口、FIFO/DMA/serialiser/M-S、音频或真机波形验收。

PWM板级DTB资源回归（2026-12-21）：`tests/pwm/run_tests.sh` 现直接编译
真实 `raspi4b_pwm_resources.c` 和共享bus校验，通过合成夹具运行68个只读
场景，覆盖PWM0/1、精确地址、clock30、assigned提示、无DMA、GPIO12/13/
18/19/40/41/45合法路由、GPIO52/53内部拒绝、单/双通道及pinctrl/GPIO/
MMIO冲突。真实基础DTB仍保守拒绝，不保存/部署内存修改。16份错误源码全部
编译并断言拒绝，前后基线通过；配置隔离确认默认关闭及两种缺依赖拒绝。
实际ARM64配置真实库、普通镜像、强制七API独立ELF通过，普通镜像无PWM
入口，独立ELF无未解析符号。证据
`/tmp/sinxos-pwm-board-manifest-20261221.json`。没有真实provider/时钟/
引脚生命周期、OS节点、音频或波形验收。

PWM板级生命周期回归（2026-12-21）：`tests/pwm/run_tests.sh` 直接组合真实
PWM bus/resources/core/GPIO/pinctrl/libfdt与独立模型，覆盖固定/ceiling、
双通道apply/restore/重应用、单通道路由mask、配置/结果别名、中断上下文、
平台和核心初始化故障、正返回值、apply前pin漂移拒绝、核心MMIO故障保留、
pin恢复/平台释放失败及显式关闭。14份错误源码全部编译并断言拒绝，前后
基线通过；配置隔离验证默认关闭和七种非法依赖/平台拒绝。实际ARM64配置
真实库、普通镜像、强制13 API独立ELF通过，普通镜像无PWM入口，独立ELF
无未解析符号并带入pinctrl输出。证据
`/tmp/sinxos-pwm-bus-manifest-20261221.json`。仍无实际连续clock/provider、
可写pinctrl policy、OS/PWM节点、音频或真机波形验收。

mailbox/framebuffer公共回归（2026-12-21）：`tests/mailbox/run_tests.sh` 新增
多tag原子请求测试，覆盖6-tag 30字framebuffer式请求、双tag几何、零长度tag、
重复/重叠/容量、响应头/终止字/编号/success/长度、解锁失败不发布和超时隔离；
原13种模式保持，11种多tag反向控制通过。`tests/video/run_tests.sh` 直接链接
真实mailbox/framebuffer驱动与双事务模型，16种模式覆盖800x480 RGB32分配、
固件改值、对齐/size/pitch/offset、第一/第二事务失败、显式release和隔离；
11种反向控制通过。配置隔离验证framebuffer默认关闭及两种依赖拒绝。实际
ARM64硬件配置真实库、普通镜像和强制三API独立ELF通过，普通镜像无
framebuffer入口，独立ELF无未解析符号。证据
`/tmp/sinxos-framebuffer-manifest-20261221.json`。尚无CPU映射/cache、HDMI
模式/EDID、OS节点、像素输出或真机显示验收。

Framebuffer CPU surface回归（2026-12-21）：`tests/video/run_tests.sh` 新增
真实surface驱动测试，5x3/pitch28带padding内存验证原始32位像素、矩形填充、
脏范围精确flush、全范围flush和卸载顺序，并拒绝全部格式/对齐/pitch/size/
映射/DMA回绕/对象重叠/越界/零尺寸/溢出矩形。15份错误源码全部编译并被
断言拒绝，前后基线通过；配置隔离验证默认关闭及缺framebuffer依赖拒绝。
实际ARM64配置真实库、普通镜像、强制九API独立ELF通过，普通镜像无
framebuffer入口，独立ELF无未解析符号。证据
`/tmp/sinxos-framebuffer-surface-manifest-20261221.json`。尚无真实CPU映射/
cache/flush、HDMI、OS节点或物理显示验收。

Framebuffer板级生命周期回归（2026-12-21）：`tests/video/run_tests.sh` 直接
组合真实framebuffer bus、mailbox/framebuffer核心、surface与firmware模型，
覆盖纯预检先于acquire、显示独占后原子配置再映射、5x3/pitch28像素/脏范围
flush、surface卸载→firmware release→unmap→display release的关闭顺序、
重复open、空回调、部分/正返回acquire、配置/几何/map/缺flush/surface绑定
失败、firmware/unmap/display释放失败、getter对象别名、中断上下文和保留
FAULT/显式恢复。17份错误总线源码全部编译并被断言拒绝，前后基线通过；
framebuffer 11份及surface 15份反向控制复验通过。配置隔离确认默认关闭，
缺surface、非flat、SMP及QEMU配置均拒绝。实际ARM64配置构建真实库、
普通镜像和强制16 API独立ELF；普通镜像无framebuffer/bus入口，独立ELF
无未解析符号。证据 `/tmp/sinxos-framebuffer-bus-manifest-20261221.json`。
仍无真实Board映射/cache provider、HDMI模式/EDID、OS节点或真机显示验收。

Framebuffer固定保留区provider回归（2026-12-21）：`tests/video/run_tests.sh`
新增真实DTB fixture、heap limiter、provider与bus组合，要求`/soc/fb`经
mailbox phandle且无直接MMIO/DMA，只有显式`compatible="framebuffer"`、固定
reg、无reusable/no-map、严格高于堆起点且在编译期RAM内的保留区可用于映射。
真实heap limiter确认堆终点在固定保留区前截断；map核对DMA alias
`0xc0000000+physical`到identity CPU指针的翻译、完整范围与对齐，flush走
`up_clean_dcache`且拒绝空白/越界范围。主机映射fixture物理保留页完成5x3像素
填充和clean→firmware release→unmap→display release，并覆盖owner竞争、
错误path/compatible/属性、动态/堆内/越RAM/溢出条目和错误map/unmap。21份
错误源码全部编译并被断言拒绝，前后基线通过；配置隔离拒绝缺bus、DTB、
LIBC_FDT、flat、SMP和QEMU六类组合。实际ARM64清洁构建真实库、普通镜像和
强制21 API独立ELF，普通镜像无framebuffer入口，独立ELF无未解析符号。证据
`/tmp/sinxos-framebuffer-platform-manifest-20261221.json`。当前实际DTB没有
该固定保留区，provider会安全拒绝；仍无HDMI、OS节点或真机显示验收。

Framebuffer early启动保留回归（2026-12-21）：`tests/video/run_tests.sh` 覆盖
堆发布前640x480 RGB32分配、heap起点/终点/跨末端边界、configure/release失败、
堆终点截断、记录单次get/claim及provider保存完整info。bus仅以
`adopt_existing=true`接管原始分配，不再次调用configure/allocate；调用者改写
flag、normal provider尝试adopt或early provider尝试normal open均被拒绝。
主机identity映射640x480保留页，验证末像素脏flush、完整buffer clean、单次
firmware release及有序关闭。18份错误core/bus/provider/early源码全部编译并
被断言拒绝，前后基线通过；配置隔离拒绝缺framebuffer、DTB、LIBC_FDT、flat、
SMP和QEMU六类组合。实际ARM64 early配置清洁构建真实库及镜像，普通启动ELF
包含启动early_reserve/configure/release，不包含provider/bus open/surface；
强制29 API独立ELF无未解析符号。证据
`/tmp/sinxos-framebuffer-early-manifest-20261221.json`。默认关闭且没有真实板
启动、显示器输出或HDMI验收。

Framebuffer会话与启动图样回归（2026-12-21）：`tests/video/run_tests.sh` 现在分
独立进程运行平台、session和selftest三条路径。session在early模式下只接管
一次已有firmware分配，核对surface/info、像素flush、关闭时全量clean、单次
firmware release及对象注销；selftest绘制八条RGB32图样，完成9次脏/全范围clean
和样本checksum，停止后再次全量clean并释放一次。新增7份session/selftest
反向控制，与early阶段合计25份错误源码全部编译并断言拒绝；配置隔离确认
selftest默认关闭并拒绝缺early/platform。实际ARM64 early+selftest镜像及真实库
构建，普通启动镜像含early_reserve/adopt/selftest及visual=unverified标记，
强制36 API ELF无未解析符号。证据
`/tmp/sinxos-framebuffer-session-manifest-20261221.json`。尚无真实板启动或
物理显示器验收。

Framebuffer字符设备回归（2026-12-21）：`tests/video/run_tests.sh` 新增通用
`/dev/fb0` fops和BSP组合测试，覆盖open权限/拒绝标志、原始字节read/write、
逐file f_pos、NULL/越界/回绕、精确脏范围flush、锁失败、SET/CUR/END seek、
VIDEO/PLANE/VSCREEN/FSCREEN ioctl、RGB/BGR偏移、打开计数、注销busy、identity
physical核对及session恢复重试。19份错误device/BSP源码全部编译并断言拒绝，
前后基线通过；配置隔离确认generic默认关闭且缺surface拒绝，板级选项缺
early/platform/generic或与selftest冲突拒绝。实际ARM64 early+device配置清洁
构建真实库/启动镜像/强制38 API ELF，启动镜像包含设备注册入口及
visual=unverified标记，独立ELF无未解析符号。证据
`/tmp/sinxos-framebuffer-dev-manifest-20261221.json`。尚无真机VFS操作或显示验收。

I²S核心回归（2026-12-21）：`bash tests/i2s/run_tests.sh` 用真实核心和ASan/UBSan
寄存器/FIFO模型覆盖BCLK公式和非法格式、初始化繁忙、16/24/32位主模式I²S编码、
TX/RX方向、FIFO数据、绝对期限/冻结时钟、静默丢enable、写失败、部分apply
失败、未编程recover不写CS、停止清DMA/CLR、RX超时不发布前缀、recover/restore、
外部漂移不覆盖及卸载。21份错误核心源码全部编译并被
断言拒绝，前后基线通过；配置隔离确认默认关闭并拒绝缺ARM64/flat/SMP。实际
ARM64硬件配置真实库、普通镜像与强制九API独立ELF通过，普通镜像无I²S入口，
独立ELF无未解析符号。证据 `/tmp/sinxos-i2s-manifest-20261221.json`。尚无
实际provider、OS音频节点或真机波形验收。

I²S板级DTB资源回归（2026-12-21）：`tests/i2s/run_tests.sh [基础DTB]`现直接
编译真实resources/bus校验，通过合成夹具运行59个只读场景，覆盖唯一启用
节点、0x24映射、clock31、#sound-dai-cells、GPIO18..21 ALT0/28..31 ALT2
全量及单方向子集、GPIO50..53内部路由拒绝、标准DMA 2/3描述、错误路由/
函数/重复pin/pinctrl/GPIO/MMIO冲突。真实基础DTB的节点保持禁用，主机内存
首次启用因未解决PL011 pinctrl返回EINVAL，继续禁用PL011后通过，不保存或
部署修改。18份错误资源源码全部编译并断言拒绝，前后基线通过；配置隔离
确认默认关闭及缺DEVICE_TREE/LIBC_FDT拒绝。实际ARM64配置真实核心/资源库、
普通镜像与强制十API独立ELF通过，普通镜像无两模块入口，独立ELF无未解析
符号。证据 `/tmp/sinxos-i2s-resources-manifest-20261221.json`。DMA属性只作
描述，不取得DMA；DTB不授予持续PCM时钟或运行时控制器/pin/GPIO归属。

I²S板级生命周期回归（2026-12-21）：`tests/i2s/run_tests.sh` 现直接组合真实
bus/resources/core/GPIO/pinctrl/libfdt与独立I²S/pinctrl/platform模型，覆盖
固定BCLK与速率切换、同BCLK复用、TX-only方向拒绝、FIFO收发、中断、参数
边界与缓冲区重叠、18类非法配置、平台acquire/set_rate/release正返回与失败、
核心初始化/apply/写/restore故障、外部pin漂移及部分关闭恢复。20份错误
总线源码全部编译并断言拒绝，前后基线通过；配置隔离验证默认关闭并拒绝缺
资源、核心、pinctrl、flat、SMP或QEMU。实际ARM64配置真实核心/资源/BSP库、
普通镜像与强制十七API独立ELF通过，普通镜像无三模块入口，独立ELF无未解析
符号。证据 `/tmp/sinxos-i2s-bus-manifest-20261221.json`。平台回调仍为模型，
没有真实CPRMAN持续速率provider、DMA/IRQ、OS音频节点或真机波形验收。

PCM clock31事务回归（2026-12-21）：`tests/clock/run_tests.sh`直接编译真实
CPRMAN与PCM clock对象，覆盖xosc/PLLD_PER精确12.12平均分频、不可表达/最小/
最大边界、REQ/BUSY/KILL/零分频和非法源拒绝，以及正常停钟改频、换速率、
restore/recover/uninitialize。三次CTL/DIV写分别在前置失败、生效后返回错、
静默丢写和部分损坏下共12组均恢复原配置；持久失败保留FAULT，BUSY卡死和
set_rate/stop/restore外部漂移均隔离。通用get_clock可观察id31，通用enable
明确ENOTSUP。22份错误源码全部编译并断言拒绝，前后基线、完整时钟/配置
回归通过；实际ARM64配置真实库、普通镜像和强制七API独立ELF无未解析符号，
普通镜像无PCM clock入口。证据 `/tmp/sinxos-pcm-clock-manifest-20261221.json`。
父源稳定仍是调用方契约，MASH单周期抖动和真实模拟波形未验收。

PCM clock31→I²S平台桥回归（2026-12-21）：真实适配器把`raspi4b_i2s_clock_*`
绑定为I²S platform回调，覆盖配置拒绝、只接受clock31、acquire/set_rate/
release串行生命周期、54MHz/750MHz精确速率、对象复用、一次写故障恢复、
持久FAULT保留以及owner清理后重试；配置隔离和ARM64强制4 API链接通过。
仍无真实父PLL/GPIO provider。

I²S端到端设备组合回归（2026-12-21）：默认关闭RASPI4B_I2S_DEVICE真实链接
resources/core/bus/clock adapter/pinctrl/mapping模型，覆盖部分回调拒绝、真实
CPRMAN父源不匹配拒绝、完整初始化→apply→FIFO write→close、原引脚/时钟恢复
及发布后bus/core/PCM identity、platform context和pinctrl lease链有效性。
配置隔离、完整I²S回归和ARM64真实库/普通镜像/强制7 API通过。

I²S板级发现入口回归（2026-12-21）：initialize_board验证空/非法source拒绝，
时钟未初始化时返回ENODEV且不污染device；正确FDT/CPRMAN路径由真实模型与
配置依赖隔离覆盖。ARM64增加强制8 API ELF并通过。

I²S设备单所有权/保留故障回归：第二device并发初始化返回EBUSY；
持久pinctrl失败使初始化返回EUCLEAN但发布可恢复device，修复后recover_close
成功并释放claim。发布时只重绑仍存在的core/PCM身份，不再为已卸载core
伪造identity。

I²S恢复关闭探针验证（2026-12-21）：RASPI4B_I2S_PROBE默认关闭；专用ARM64
镜像包含实际initialize_board调用、PASS `mode=restore-only visual=unverified`
及FAIL retained/reboot-required字符串；没有真机运行，不把PASS字符串存在当作
硬件通过。

I²S字符FIFO设备回归（2026-12-21）：`tests/i2s/test_dev.c`以真实fops模型
覆盖独占open、格式/方向/超时/保留位拒绝、先restore再重配、分块TX/RX、RX
失败清零、FAULT后显式restore、TX失败不重放、关闭失败保留、注销保护及锁/
中断拒绝。12份错误源码全部编译并断言拒绝；ARM64真实库/普通镜像/强制2 API
ELF通过，普通镜像无设备入口。无BSP注册、ALSA、DMA或真机验收。

I²S字符节点BSP包装回归（2026-12-21）：真实FIFO核心与board device桩组合，
覆盖/dev/i2s0注册、独占open阻塞关闭、TX/RX配置与转发、apply失败后的
recover_close+重建、close恢复失败时字符层recover、open忙碌不改两层、
注册失败清理和平台关闭失败保留。配置隔离/ARM64强制3 API通过。

I²S节点启动注册验证（2026-12-21）：RASPI4B_I2S_AUDIO_BOOT与PROBE互斥，
默认关闭；专用ARM64镜像核对audio_initialize符号、REGISTERED与FAIL标记、
配置隔离和无未解析符号。本测试只证明启动入口/链接，不证明真机节点可用。

I²S有限TX诊断回归（2026-12-21）：真实tone模块与设备桩覆盖固定4800帧、
150次32字写入、首尾方波值、restore/close；第二块写失败时不restore/close
成功而执行recover_close并保留故障/部分计数。配置隔离与ARM64专用镜像
核对tone_run符号、DONE/FAIL标记和强制1 API无未解析符号。未上板。

蓝牙AUX UART只读资源回归（2026-12-21）：`tests/bluetooth/run_tests.sh`直接
编译真实bt/bus解析，覆盖AUX UART/aux/CPRMAN映射、IRQ93、clock0、固件
GPIO0 shutdown、BCM43438 230400、GPIO30..33 ALT5及pin/GPIO/MMIO冲突。
合成正常/31类非法路径及真实基础DTB的disabled、PL011引脚冲突、
主机内存迁PL011到GPIO14/15后通过共36场景。ARM64真实库/普通镜像/强制1 API通过，
普通镜像无蓝牙资源入口。所有DTB修改仅在内存，无驱动或真机。

蓝牙AUX mini UART核心回归（2026-12-21）：`tests/bluetooth/run_tests.sh`现以
ASAN/UBSAN直接编译真实`bcm2835_aux_uart.c`，覆盖48 MHz下115200/230400/1.25M
分频、2%误差拒绝、只读初始化/停止态配置、TX/RX、CTS 拉低时 RX 仍可读取且
TX 有界超时、残留 RX 错误位不阻断 TX、RX 错误清零整段缓冲、写失败停机、
绝对期限、外部漂移和恢复/注销。12份错误源码均编译成功并被断言拒绝，
13份错误源码（含恢复时跳过原分频协调）前后基线通过；原有36个蓝牙资源场景保持通过。实际ARM64配置同时启用蓝牙
资源与核心，真实库/普通镜像链接通过，普通镜像无`bcm2835_aux_uart_*`入口，
强制九API ELF无未解析符号。证据`/tmp/sinxos-bt-uart-arm64-20261221`，尚无
时钟/引脚/BT_ON/固件/HCI或真机收发证据。

AUX UART恢复协调补充（2026-12-21）：模型覆盖固件遗留CNTL=3、成功配置后
外部分频漂移、`stop`发现漂移并锁存FAULT，再经`recover`关闭RX/TX/IER、
恢复原LCR/BAUD/MCR形成停止态，最后`restore`恢复原CNTL并注销。恢复跳过
原分频协调的错误源码编译成功并被断言拒绝；完整蓝牙主机/资源回归、配置
隔离与ARM64真实库/普通镜像/强制9 API通过。

蓝牙板级UART总线回归（2026-12-21）：`tests/bluetooth/run_tests.sh`现编译真实
`raspi4b_bt_bus.c`、资源解析、mini UART与pinctrl/GPIO模型。夹具要求原AUX
门控保留SPI1/SPI2位、UART原CNTL=3/IER=2、控制台GPIO14/15为ALT0，BT四脚
初始none pull；验证初始化按平台取得→UART保存/配置→六脚租约/ALT5→BT_ON
上电，且控制台两脚零写入。覆盖CTS低RX仍可读、TX超时/IO故障、RX错误清零、
外部分频与引脚漂移、上电/下电前后失败、释放失败、部分acquire、时钟0、
pinctrl写入失败及全部保留故障的`recover_close`。13份错误源码编译成功并被
断言拒绝，前后基线与36个资源场景通过；完整配置隔离和ARM64真实库/普通镜像/
强制五API ELF通过，普通镜像无蓝牙/AUX UART入口。证据
`/tmp/sinxos-bt-bus-arm64-20261221`；平台回调与固件/门控仍为模型，无HCI或真机。

HCI控制器能力查询回归（2026-12-21）：`tests/bluetooth/run_tests.sh`在真实
`hci_controller.c`中追加Read Local Commands、Read Local Features和Read Buffer
Size，覆盖64字节命令位图、8字节feature位图、ACL/SCO MTU及最大包数的小端
解析、截短/超长响应不发布、清零/空参数拒绝和设备HCI适配器三项转发。14份
错误源码编译成功并被断言拒绝，完整蓝牙回归及ARM64真实库/普通镜像/强制十
API ELF通过。证据`/tmp/sinxos-bt-hci-caps-arm64-20261221`；尚无能力位策略、
厂商固件、ACL或真实控制器。

Broadcom HCD补丁下载回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译
真实`hci_bcm_patch.c`，覆盖3条外部minidriver记录验证、各截断位置、命令边界、
0/2/4097数量、空/回绕输入、完整校验前零硬件写、Start/补丁status错误、
Command Status、参数原样H4编码、50/250ms延时和失败无后续命令。9份错误源码
编译成功并被断言拒绝，配置隔离及ARM64真实库/普通镜像/强制两API ELF通过。
证据`/tmp/sinxos-hci-bcm-patch-arm64-20261221`；尚无许可HCD文件、型号策略、
下载后Reset/版本复核或真机。

BCM4345初始化序列回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`hci_bcm_bringup.c`并串接真实controller/transport/patch，覆盖C0/C5正常顺序、
损坏patch零硬件动作、型号不匹配、非Broadcom/未知subversion、补丁失败、补丁
后型号变化、100/50/250/100ms延时、写序列与结果不变。6份错误源码编译成功
并被断言拒绝，配置隔离及ARM64真实库/普通镜像/强制一API ELF通过。
外部Ubuntu bluez-firmware 1.2-7 C0文件离线验证为57622字节/291命令，未嵌入
或发送硬件。证据`/tmp/sinxos-hci-bcm-bringup-arm64-20261221`。

外部BCM HCD资源回归（2026-12-21）：`tests/test_bcm_hcd_resources_unit.py`覆盖
C0/C5正确生成、错误文件名、空/截断/4097命令、缺BlueZ/Broadcom/Cypress声明
及失败不创建输出。真实Ubuntu bluez-firmware 1.2-7 C0（57622字节、291命令）
和23043字节Debian copyright生成`/tmp/sinxos-bt-firmware-resource-20261221`；
ARM64显式资源镜像/库和强制hci_bcm_bringup+资源符号ELF无未解析。默认镜像
不嵌入固件。尚无CLI选文件/启动消费者/硬件发送。

蓝牙固件RAM诊断入口回归（2026-12-21）：新增默认关闭的
`RASPI4B_BT_FIRMWARE_TEST`及`--bt-firmware-test --bt-hcd --bt-license`。
主机模型验证VPU观测、设备/HCI/固件配置传递、成功关闭、bring-up失败恢复、
close失败再恢复、清理失败保留和空参数；配置隔离确认QEMU/缺输入拒绝及资源
嵌入。实际Ubuntu bluez-firmware 1.2-7 C0生成291命令资源并构建ARM64专用
镜像，含BTTEST PASS/FAIL标记与`raspi4b_bt_firmware_test_run`，普通默认镜像
不包含。证据`/tmp/sinxos-bt-firmware-cli-manifest-20261221.json`；未加载到
板卡，`visual=unverified`，不代表真机固件下载或Bluetooth可用。

HCI ACL H4编解码回归（2026-12-21）：`tests/bluetooth/run_tests.sh`扩展真实
H4核心，覆盖handle/PB/BC/小端长度、0..1021字节、最大/容量不足、别名与重叠
编码、逐分割接收、未知指示符、超长声明ENOSPC和完成边界。19份错误源码编译
成功并被断言拒绝，完整蓝牙回归及ARM64真实库/普通镜像/强制八API ELF通过。
证据`/tmp/sinxos-hci-h4-acl-arm64-20261221`；尚无分片重组、ACL调度、L2CAP
或真实数据包。

HCI传输多路复用回归（2026-12-21）：`tests/bluetooth/run_tests.sh`以真实
transport/H4验证Command期间交错ACL、旧接口拒绝、连续Event/ACL poll、空闲
超时健康重试、部分ACL超时隔离、回调/未允许类型/时序边界与失败后清除。
16份错误源码编译成功并被断言拒绝，完整蓝牙回归及ARM64真实库/普通镜像/
强制六API ELF通过。证据`/tmp/sinxos-hci-transport-mux-arm64-20261221`；尚无
持续worker、ACL流控/重组、L2CAP、连接或真机。

HCI ACL分片重组回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`hci_acl_reassembly.c`，覆盖完整PB0/2/3、多片续传、1字节首片、双handle交错、
新start替换、槽饱和、空/零续片、错序、声明/续片超限、坏PB、结果长度/CID和
失败输出。8份错误源码编译成功并被断言拒绝，完整蓝牙回归、配置隔离及ARM64
真实库/普通镜像/强制两API ELF通过。证据
`/tmp/sinxos-hci-acl-reassembly-arm64-20261221`；尚无L2CAP信令/流控或真机。

L2CAP基础信令回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`l2cap_basic.c`，覆盖基本帧长度、Signaling CID、帧内多命令/零长度/未知code、
连接请求/响应、配置请求/响应选项、断连小端字段、截短/超长/错code及失败
输出。9份错误源码编译成功并被断言拒绝，完整蓝牙回归、配置隔离及ARM64真实
库/普通镜像/强制八API ELF通过。证据`/tmp/sinxos-l2cap-basic-arm64-20261221`；
尚无命令编码、通道管理、选项协商、流控或连接。

L2CAP基础信令编码回归（2026-12-21）：扩展`test_l2cap_basic.c`验证基本帧、
通用信令、连接请求/响应、配置请求/响应和断连的字节序列、小端字段/选项、
16位长度/容量、重叠输入、输出长度别名、错误code与失败输出，并与真实解码
器往返。累计17份错误源码编译成功并被断言拒绝，完整蓝牙回归及ARM64真实
库/普通镜像/强制十五API ELF通过。证据`/tmp/sinxos-l2cap-encode-arm64-20261221`；
仍无通道管理、协商策略、流控或连接。

HCI ACL流控回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`hci_flow_control.c`，覆盖Number Of Completed Packets事件的1/63条目、
1+4*N长度、12位handle、小端完成数、错误事件/零条目/容量和高位handle，
以及8槽总额度、额度不足/槽满/16位溢出、未知与重复handle、先合法后非法
条目的整包回滚、pending查询和busy forget。14份错误源码编译成功并被断言
拒绝，完整蓝牙回归、配置隔离及ARM64真实库/普通ELF与镜像/强制六API ELF
通过，强制ELF无未解析符号，普通镜像无流控入口。证据
`/tmp/sinxos-hci-flow-control-arm64-20261221`；尚无异步事件接线、ACL发送
调度、真机完成事件或连接证据。

HCI ACL发送调度回归（2026-12-21）：`tests/bluetooth/run_tests.sh`直接组合
真实`hci_acl_tx.c`、`hci_flow_control.c`、`hci_transport.c`与`hci_h4.c`，
验证MTU 1..1021分片、PB3/PB2/PB1、BC0、4个常驻handle槽、同handle单PDU、
轮转、额度耗尽/归还、最后一包确认后退役与句柄复用、未知/重复完成、先合法
后非法整包回滚、未写完不退役、Event/ACL回调分流、空闲与部分超时、写失败
锁存且不重放。17份错误源码编译成功并被断言拒绝，完整蓝牙回归、配置隔离
及ARM64真实库/普通ELF与镜像/强制七API ELF通过，强制ELF无未解析符号，普通
镜像无发送调度入口。证据`/tmp/sinxos-acl-tx-arm64-20261221`；尚无持续接收
worker、多PDU每handle队列、故障重建、L2CAP通道或真机。

蓝牙设备绑定ACL回归（2026-12-21）：扩展`test_hci_adapter.c`直接链接真实
`raspi4b_bt_hci.c`、`hci_acl_tx.c`、流控、transport与controller，覆盖可选ACL
初始化、既有绑定、设备健康门禁、空闲接收、H4 ACL写入、未确认PDU阻止普通
close、完整确认后按设备→调度器→transport释放、写失败同时锁存设备适配器/
调度器、设备恢复失败保留，以及`recover_close`成功后丢弃在途PDU重新可用。
新增显式`hci_acl_tx_reset/recover`测试，验证正常状态禁止recover、故障恢复
保留transport清理边界、丢弃数计数和额度重建。10份错误实现编译成功并被
断言拒绝，完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF与镜像/强制六API
ELF通过，强制ELF无未解析符号，普通镜像无适配器ACL入口。证据
`/tmp/sinxos-bt-hci-acl-arm64-20261221`；无真机或boot运行证据。

HCI控制器配置命令回归（2026-12-21）：扩展`test_controller.c`与
`test_hci_adapter.c`，用真实transport/H4验证Set Event Mask、LE Set Event
Mask、Write Scan Enable、Write LE Host Support、LE Set Scan Parameters和LE
Set Scan Enable的opcode、参数长度、掩码/小端扫描窗口字节、合法边界、非法
type/address/filter/窗口、Command Status、非零状态及额外返回参数拒绝；适配器
同时验证六命令真实转发与设备故障门控。14份错误实现编译成功并被断言拒绝，
完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制十二API ELF通过，强制ELF
无未解析符号，普通镜像无配置命令入口。证据`/tmp/sinxos-hci-config-arm64-20261221`；
尚未上板配置、扫描、连接或配对。

HCI连接与LE事件解码回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译真实
`hci_events.c`，覆盖经典Connection Complete/Disconnection Complete/Hardware
Error、LE Connection Complete与Advertising Report的长度、小端字段、12位
handle、link/role/address边界、非零status、0/3/31字节数据、25条报告、截短/
尾随、容量不足和失败输出不变。16份错误实现编译成功并被断言拒绝，完整蓝牙
回归、配置隔离及ARM64真实库/普通ELF与镜像/强制五API ELF通过，强制ELF无
未解析符号，普通镜像无事件解码入口。证据`/tmp/sinxos-hci-events-arm64-20261221`；
尚无事件队列、连接状态机、报告筛选或真机扫描。

HCI控制器组合初始化回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译
真实controller/transport/H4，按9条事件顺序验证Reset、五项发现、ACL MTU/
包数与LE/BR-EDR能力校验、调用者Event Mask、可选LE Event Mask和LE Host
Mode写入。覆盖LE/BR-EDR组合、disabled/enabled/simultaneous、能力/MTU/包数
拒绝、掩码命令错误、写失败FAULT、输出仅全成功发布和参数边界。14份错误实现
编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制
两API ELF通过，强制ELF无未解析符号，普通镜像无初始化入口。证据
`/tmp/sinxos-hci-init-arm64-20261221`；无默认策略、boot调用或真机。

HCI LE扫描会话回归（2026-12-21）：`tests/bluetooth/run_tests.sh`组合真实
scanner/controller/events/transport/H4，验证必须包含Advertising Report位的
LE事件策略、9条组合初始化、参数/enable顺序、双start、整组2条广播报告、
其他Event回调、空闲超时、失败enable不进入扫描、失败stop保留扫描态、停止
幂等、卸载fault/扫描保护、空/畸形LE Meta及回调/协议故障。11份错误实现
编译成功并被断言拒绝，完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF与
镜像/强制五API ELF通过，强制ELF无未解析符号，普通镜像无扫描入口。证据
`/tmp/sinxos-le-scanner-arm64-20261221`；无worker、连接、缓存或真机扫描。

HCI LE连接发起回归（2026-12-21）：扩展`test_controller.c`并新增
`test_le_initiator.c`，用真实controller/events/transport/H4验证25字节LE
Create Connection参数、扫描/连接interval/latency/supervision关系、CE顺序、
Command Status/Complete、Cancel以及单次尝试状态机。覆盖成功/失败/cancel
terminal、重复start、幂等/失败cancel、空闲超时、其他Event回调、畸形terminal、
FAULT和输出/状态不变。23份错误实现编译成功并被断言拒绝，完整蓝牙回归、
配置隔离及真实BSP ARM64库/普通ELF与镜像/强制七API ELF通过，强制ELF无未
解析符号，普通镜像无发起入口。证据`/tmp/sinxos-le-initiator-arm64-20261221`；
无worker、通用连接管理、GATT/配对或真机。

HCI LE连接跟踪与断连回归（2026-12-21）：扩展`test_controller.c`并新增
`test_le_connections.c`，用真实controller/events/transport/H4验证Disconnect
handle/reason/Command Status与H4字节，以及4槽LE连接跟踪器的add、重复/满槽、
本地断连、重复请求、status0释放、非零状态保留、远端断连、未追踪事件、超时、
回调/畸形和FAULT。16份错误实现编译成功并被断言拒绝，完整蓝牙回归、配置
隔离及真实BSP ARM64库/普通ELF与镜像/强制六API ELF通过，强制ELF无未解析
符号，普通镜像无连接管理入口。证据`/tmp/sinxos-le-connections-arm64-20261221`；
无worker、L2CAP/GATT清理、配对或真机。

ATT基础与发现PDU回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译
`att_basic.c`，验证1..517字节解析、全部基础opcode、Find Information/Find By
Type Value/Read By Type请求与响应、handle范围、UUID16/128、响应格式1/2的
4/18字节表项、4字节handle对整除、entry-length整除、小端字段、MTU最小23、
最大517边界、重叠输入、输出长度别名、容量及失败输出不变。累计27份错误实现
编译成功并被断言拒绝，完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF与
镜像/强制二十八API ELF通过，强制ELF无未解析符号，普通镜像无ATT入口。证据
`/tmp/sinxos-att-basic-arm64-20261221`；无GATT事务/数据库/配对或真机。

GATT MTU端到端客户端回归（2026-12-21）：`tests/bluetooth/run_tests.sh`编译
真实gatt_client/att/l2cap/ACL重组/ACL调度/流控/transport/H4，验证ATT
Exchange MTU经CID4两片发送、1额度暂停与补额继续、完成包归还、两片响应重组、
MTU取小、Error Response与重启、其他Event/超时、错误/意外CID与opcode、低MTU、
畸形L2CAP/续片、无回调和队列冲突。15份错误实现编译成功并被断言拒绝，完整
蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF与镜像/强制五API ELF通过，
强制ELF无未解析符号，普通镜像无GATT客户端入口。证据
`/tmp/sinxos-gatt-client-arm64-20261221`；无worker/服务发现/订阅/配对或真机。

GATT主服务发现端到端回归（2026-12-21）：扩展`test_gatt_client.c`，经真实
ACL额度调度、完成包、重组、L2CAP和ATT发送Primary Service Read By Type请求，
验证UUID16双服务end-handle推导、UUID128单服务、Attribute Not Found、非法表项
长度、9项超容量、越界/乱序handle、错误opcode/error匹配和范围参数。累计23份
GATT客户端错误实现编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/
普通ELF与镜像/强制六API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。
证据`/tmp/sinxos-gatt-client-arm64-20261221`；无完整特征/描述符发现、订阅、
worker或真机。

GATT特征声明发现回归（2026-12-21）：扩展`test_gatt_client.c`，经真实端到端
CID4/ACL路径发送Characteristic Declaration Read By Type请求，验证UUID16双特征、
UUID128单特征、properties/value handle、not-found、错误entry length/value
handle/范围/顺序、17项超容量、错误opcode/error匹配与范围参数。GATT客户端累计
32份错误实现编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与
镜像/强制七API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。证据
`/tmp/sinxos-gatt-client-arm64-20261221`；无描述符/读写/订阅、worker或真机。

GATT描述符发现回归（2026-12-21）：扩展`test_gatt_client.c`，经真实CID4/ACL
路径发送Find Information请求，验证Format 1 UUID16双描述符、Format 2
UUID128、Attribute Not Found、非法格式/越界/乱序、17项超容量、错误opcode/
error匹配及范围参数。GATT客户端累计39份错误实现编译成功并被断言拒绝，完整
蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制八API ELF通过，强制ELF无未
解析符号，普通镜像无GATT入口。证据`/tmp/sinxos-gatt-client-arm64-20261221`；
无属性读写/订阅、worker或真机。

GATT属性读取回归（2026-12-21）：扩展`test_gatt_client.c`，验证默认有效ATT
MTU 23、成功Exchange MTU至48、后续事务保持有效MTU，以及Read Request经真实
CID4/ACL端到端路径读取小值与47字节值；错误Response、错误opcode、零handle、
BUSY和超过`mtu-1`响应进入预期失败且不发布部分value。GATT客户端累计47份错误
实现编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/
强制九API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。证据
`/tmp/sinxos-gatt-client-arm64-20261221`；无写入/长读/订阅、worker或真机。

GATT属性写入回归（2026-12-21）：ATT新增Write Response/Confirmation空参数解码；
扩展`test_gatt_client.c`验证默认MTU下20字节Write成功/21字节拒绝、协商MTU后
45/46字节边界、真实CID4/ACL请求字节、BUSY、空Write Response才发布
handle/length、Error Response不发布字段及错误/尾随响应FAULT。ATT累计29份、
GATT客户端累计54份错误实现编译成功并被断言拒绝，完整蓝牙回归及真实BSP
ARM64库/普通ELF与镜像/强制十API GATT ELF、强制三十API ATT ELF通过，强制ELF
无未解析符号，普通镜像无相应入口。证据`/tmp/sinxos-gatt-client-arm64-20261221`、
`/tmp/sinxos-att-basic-arm64-20261221`；无长写/Read Blob/订阅/worker或真机。

GATT Read Blob单事务回归（2026-12-21）：扩展`test_gatt_client.c`，经CID4/ACL
发送Read Blob Request，验证小端offset、成功Read Blob Response/handle/offset/
value、Error Response、错误opcode、默认MTU超长响应、BUSY和参数。GATT客户端
累计58份错误实现编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通
ELF与镜像/强制十一API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。
证据`/tmp/sinxos-gatt-client-arm64-20261221`；无自动长读循环/长写/订阅/worker
或真机。

GATT通知与指示确认回归（2026-12-21）：扩展`test_gatt_client.c`，验证IDLE
通知、未消费通知背压、显式clear、IDLE指示、事务等待中指示不破坏Read响应、
忙时禁止confirm、Confirmation H4/CID4字节及CONFIRMATION_SENT、超MTU和零handle
拒绝。GATT客户端累计65份错误实现编译成功并被断言拒绝，完整蓝牙回归及真实
BSP ARM64库/普通ELF与镜像/强制十三API ELF通过，强制ELF无未解析符号，普通
镜像无GATT入口。证据`/tmp/sinxos-gatt-client-arm64-20261221`；无自动订阅策略/
持久队列/worker或真机。

GATT CCCD订阅回归（2026-12-21）：扩展`test_gatt_client.c`，验证mask1/2/3
编码、mask0关闭、Write Response前后订阅状态发布/保留、Error Response保留
旧订阅及真实CID4/ACL请求。GATT客户端累计69份错误实现编译成功并被断言拒绝，
完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制十四API ELF通过，强制ELF
无未解析符号，普通镜像无GATT入口。证据`/tmp/sinxos-gatt-client-arm64-20261221`；
无CCCD自动发现/订阅持久化/通知队列/worker或真机。

GATT长读状态机回归（2026-12-21）：扩展`test_gatt_client.c`，验证默认MTU
22字节首块进入CONTINUE、offset22 Read Blob续读3字节短块并发布25字节完整值、
短首块直接COMPLETE、非活跃continue/idle边界、长块偏移和原子value复制。GATT
客户端累计76份错误实现编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64
库/普通ELF与镜像/强制十六API ELF通过，强制ELF无未解析符号，普通镜像无GATT
入口。证据`/tmp/sinxos-gatt-client-arm64-20261221`；无自动worker/并发多长读/
长写/配对或真机。

ATT可靠写原语回归（2026-12-21）：扩展`test_att_basic.c`，验证Prepare Write
Request/Response handle/offset/0..512值、517字节边界、重叠输入、短头和错误
opcode，以及Execute Write Request flags 0/1、空响应、错误长度/flags。ATT累计
36份错误实现编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与
镜像/强制三十六API ATT ELF、强制十六API GATT ELF通过，强制ELF无未解析符号，
普通镜像无相应入口。证据`/tmp/sinxos-att-basic-arm64-20261221`、
`/tmp/sinxos-gatt-client-arm64-20261221`；无客户端长写状态机或真机。

GATT可靠长写状态机回归（2026-12-21）：扩展`test_gatt_client.c`，经真实
CID4/ACL路径验证默认MTU下25字节拆为18+7、每段Prepare请求字节和完整回显、
CONTINUE→下一offset→READY_EXECUTE→flags1 Execute→COMPLETE的显式推进、
flags0取消、活跃IDLE时MTU/发现/读写/长读/订阅/确认事务全部BUSY且状态不变、
单段路径、516字节与517 MTU下512+4分段、参数和长度边界。短/长/改字节/错
handle/错offset/错opcode回显、畸形Execute响应、Error Response不发布完成及
失败后清理均被断言。反向控制累计105份全部编译成功并被断言拒绝（新增29份）；
完整蓝牙回归、真实BSP ARM64库/普通ELF与镜像以及强制十九API GATT ELF通过，
强制ELF无未解析符号，普通镜像无GATT入口。证据
`/tmp/sinxos-gatt-long-write-arm64-20261221`；无持续worker、配对、boot或真机。

GATT队列Worker回归（2026-12-21）：新增`test_gatt_worker.c`，经真实GATT/ATT/
L2CAP/ACL调度/重组/transport/H4链路验证8深队列和序列回绕、全部10类操作顺序
与CID4请求字节、本地参数失败、GATT Error Response、长读Read Blob与可靠长写
Prepare/Execute自动推进、普通通知清槽、Indication自动Confirmation、通知/其他
事件回调、回调重入拒绝与回调内入队、回调错误不重放、3字节MTU/1额度分片、
Confirmation在途状态及协议FAULT传播。45份Worker错误实现全部编译成功并被
断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制三十二API ELF
通过，强制ELF无未解析符号，普通镜像无Worker入口。证据
`/tmp/sinxos-gatt-worker-arm64-20261221`；无OS线程、连接协调、配对或真机。

LE GATT会话回归（2026-12-21）：新增`test_le_gatt_session.c`，经真实controller/
scanner/initiator/connections/GATT Worker/ATT/L2CAP/ACL/transport/H4链路验证
9条初始化命令、扫描、错误地址类型和地址不提前匹配、报告观察、目标停扫、
Create Connection Command Status/Connection Complete、失败连接回IDLE、成功后
采用控制器MTU/额度建立ACL及GATT、实际MTU CID4事务、仅静默时Disconnect以及
空闲断连卸载回IDLE。活动GATT事务中远端断连进入FAULT且不清理不确定状态；
还覆盖前置参数拒绝、观察者/停扫失败和传输故障。新增GATT客户端安全卸载及连接
跟踪器纯事件入口测试。30份错误实现全部编译成功并被断言拒绝，完整蓝牙回归及
真实BSP ARM64库/普通ELF与镜像/强制四十九API ELF通过，强制ELF无未解析符号，
普通镜像无会话入口。证据`/tmp/sinxos-le-gatt-session-arm64-20261221`；无OS线程、
配对、多连接调度、boot或真机。

SMP密码工具箱回归（2026-12-21）：新增`test_smp_crypto.c`，编译真实`SMP_CRYPTO`
与固定TinyCrypt AES/CMAC，验证FIPS-197 AES、little-endian AES、RFC 4493空/
16/40/64字节CMAC及Bluetooth Core f4/f5/f6/g2/h6/h7/h8全部官方向量；覆盖空
消息、输入输出别名、NULL参数、f5输出重叠拒绝及失败输出不变。38份错误实现全部
编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制十API
ELF通过，强制ELF无未解析符号，普通镜像无密码入口。证据
`/tmp/sinxos-smp-crypto-arm64-20261221`；尚无P-256、密钥生成、SMP状态机、
持久化或真机。

SMP P-256 ECDH回归（2026-12-21）：新增`test_smp_ecc.c`，编译真实`SMP_ECC`及
固定TinyCrypt曲线，验证RFC6979固定私钥公钥、两方交叉ECDH一致、基点G、
d=1与非退化高位1边界、零/阶值私钥、无穷/变形公钥、输入输出别名、RNG成功/
失败/重入、失败输出不变和内部RNG绑定清除。25份错误实现全部编译成功并被断言
拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制十四API ELF通过，强制
ELF无未解析符号，普通镜像无密码入口。证据`/tmp/sinxos-smp-ecc-arm64-20261221`；
无LE Rand、SMP状态机或真机。

SMP基础PDU回归（2026-12-21）：新增`test_smp_basic.c`，验证CID6上13种命令的
严格解析/编码、1..65总长、opcode/精确长度/尾随、IO/OOB/AuthReq/Bonding/密钥
长度/分布/错误码/地址类型/Keypress边界，Master EDIV、公钥X/Y、容量、输出长度
别名、输入别名及失败输出不变。首轮ASan捕获Identity Address总长7/8字节错误并
修复。36份错误实现全部编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64
库/普通ELF与镜像/强制二十七API ELF通过，强制ELF无未解析符号，普通镜像无SMP
入口。证据`/tmp/sinxos-smp-basic-arm64-20261221`；无事务状态机或真机。

HCI LE安全命令与事件回归（2026-12-21）：新增`test_le_security.c`并扩展
`test_hci_events.c`，验证LE Encrypt/Rand、LTK Request Reply/Negative、Start
Encryption、Generate DHKey的H4命令/返回、精确长度、零状态、handle回显与异步
Command Status；验证Encryption Change、LTK Request和Generate DHKey Complete
事件字段、保留位、状态透传和失败输出不变。29份错误实现全部编译成功并被断言
拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制九API ELF通过，强制
ELF无未解析符号。证据`/tmp/sinxos-le-security-arm64-20261221`；无SMP状态机或真机。

SMP Initiator状态机回归（2026-12-21）：新增`test_smp_initiator.c`，以真实P-256/
CMAC对端验证Just Works和Numeric Comparison的Pairing/Public Key/Confirm/Random/
DHKey Check顺序、双方P-256与f5 LTK/MacKey一致、f6双向校验、g2 passkey、MITM方法
表、协商密钥长度、peer Pairing Failed、Confirm/DHKey Check篡改、unsupported方法、
RNG两轮失败、容量不消费输入、状态边界和秘密擦除。32份错误实现全部编译成功并
被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制六API ELF通过，
强制ELF无未解析符号，普通镜像无Initiator入口。证据
`/tmp/sinxos-smp-initiator-arm64-20261221`；无CID6传输适配或真机。

SMP Client端到端回归（2026-12-21）：新增`test_smp_client.c`，经真实HCI Rand、
ACL调度/分片/额度、重组、L2CAP CID6、Controller Start Encryption与Events验证
Just Works全流程、10+4次Rand、CID6 PDU字节、独立对端LTK一致、Numeric拒绝
Pairing Failed、ACL槽延迟加密命令、Encryption Change成功/失败/其他handle透传、
参数/满槽/错误CID/重入和故障。27份错误实现全部编译成功并被断言拒绝，完整蓝牙
回归及真实BSP ARM64库/普通ELF与镜像/强制五API ELF通过，强制ELF无未解析符号，
普通镜像无SMP Client入口。证据`/tmp/sinxos-smp-client-arm64-20261221`；无长期
共享协调、密钥持久化或真机。

安全GATT会话协调回归（2026-12-21）：新增`test_le_secure_gatt_session.c`，验证
连接后先启动SMP、PAIRED前不开放GATT、HCI Rand/CID6/Start Encryption/Encryption
Change完整闭环、GATT MTU事务、GATT阶段远端断连卸载并回IDLE；覆盖Pairing Failed/
配对断连/GATT fault隔离、Numeric提示与拒绝、阶段门控、配置/参数和故障。18份错误
实现全部编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/
强制五API ELF通过，强制ELF无未解析符号，普通镜像无安全会话入口。证据
`/tmp/sinxos-secure-gatt-arm64-20261221`；无Passkey/OOB、持久化或真机。

SMP绑定密钥分发回归（2026-12-21）：扩展`test_smp_initiator.c`、`test_smp_client.c`
与`test_le_secure_gatt_session.c`。Initiator验证Pairing Request携带请求的
Identity/Signing位、Pairing Response只接受本地请求子集，并拒绝Encryption Key及
未请求Signing位。SMP Client经真实CID6/ACL链路验证Identity Information→Identity
Address Information→Signing Information顺序、Identity-only/Signing-only/both、
协议位received_key_mask，以及错序或远端Pairing Failed后IRK/身份地址/CSRK和分发
缓冲全部擦除并向对端发送Pairing Failed。安全GATT会话验证全部分发完成前不返回
PAIRED，成功后RAM保留LTK、IRK、CSRK、身份地址、方法、密钥长度和协议键位，
新一次start与新uninitialize清除旧绑定；明确不写入磁盘。Initiator 33份、Client
38份、安全GATT 29份错误实现全部编译成功并被断言拒绝；完整蓝牙回归、配置隔离及
真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，证据
`/tmp/sinxos-secure-bond-gatt-arm64-20261221`和归档
`/tmp/sinxos-secure-bond-gatt-final-archive-20261221`。尚不包含Passkey/OOB、
持久化安全数据库/重连、Encryption/Link Key或本地分发、Responder或真机配对。

LE绑定记录存储回归（2026-12-21）：新增`test_bond_store.c`，验证4槽固定RAM存储
的初始化/清除/卸载、peer地址/方法/密钥长度/分布位及未收到密钥时字段一致性校验，
按peer类型和地址查找/原位更新/删除/容量耗尽与大端序无关的规范镜像。镜像核对
`SXBT`头、版本、槽数、68字节记录、保留与空槽零、284字节总长及CRC-32；对全部
280字节数据与32位校验和逐位翻转均断言恢复失败，并验证错误头/记录/空槽/保留字节
及CRC在恢复失败时不改变旧存储。删除、清除和卸载后原始槽/对象密钥被擦除，输出
别名与容量不足均不写结果。48份错误实现全部编译成功并被断言拒绝，完整蓝牙回归
及真实BSP ARM64库/普通ELF/镜像/强制八API ELF通过。模块本身不提供平台持久化
后端或可信密钥封装，CRC不是消息认证码；自动保存和重连见下节集成回归。

LE绑定重连与安全GATT集成回归（2026-12-21）：新增`test_le_reconnect_client.c`，
经真实HCI命令/事件/transport验证按peer查绑定、LTK/零Random/零EDIV Start
Encryption字节、密钥长度与MITM策略、匹配Encryption Change成功/失败、匹配LTK
Request在轮询外正回复或对非零Random/EDIV负回复、其他handle事件透传、断连、
畸形/命令失败、回调重入和副本擦除。扩展`test_le_secure_gatt_session.c`验证配对
成功后写入RAM store、有绑定Just Works/Numeric重连直接返回REENCRYPTED并开放GATT、
无RNG/SMP重放、缺失绑定回退配对、无store仍配对及断连回IDLE。Reconnect 38份、
安全GATT累计56份错误实现全部编译成功并被断言拒绝；完整蓝牙回归、配置隔离及
真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过，证据
`/tmp/sinxos-bond-reconnect-arm64-20261221`和归档
`/tmp/sinxos-bond-reconnect-final-archive-20261221`。仍无平台持久化后端/自动
加载、OOB、Responder、Legacy LTK、多连接并发或真机重连。

LE SC Passkey Entry回归（2026-12-21）：扩展`test_smp_initiator.c`，用独立对端
验证display/entry两种方向、5组IO方法选择、20轮每轮新Random、
`f4(U,V,r,0x80|bit)`双方Confirm、末轮f5 MacKey/LTK与f6中4字节小端passkey、
首次随机数拒绝采样、输入范围999999/1000000、缺失passkey、No I/O MITM降级拒绝
和Confirm篡改擦除。Client与安全GATT测试验证passkey配置传播、四种方法Bond保存/
重连及恢复默认路径；Bond Store接受display/entry并拒绝未知方法。Initiator累计51份、
Client 39份、安全GATT 56份、Reconnect 38份错误实现全部编译成功并被断言拒绝；
完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过，证据
`/tmp/sinxos-passkey-arm64-20261221`和归档
`/tmp/sinxos-passkey-final-archive-20261221`。尚无OOB、平台持久化、Responder、
Legacy LTK、多连接并发或真机Passkey配对。

板级蓝牙运行时组合回归（2026-12-21）：新增`test_bt_runtime.c`，以可控板级/HCI/
bring-up/session替身验证父频失败、设备/HCI/bring-up/会话初始化失败清理、重试保留、
正常关闭顺序、关闭失败后恢复、FAILED重复step不重放、GATT断连回READY和中断上下文
拒绝。成功路径核对事件/LE掩码复制、runtime自有bond_store注入、bring-up结果、
回调/超时转发、Numeric确认、GATT阶段及close清空对象。33份反向控制全部编译成功
并被断言拒绝，完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制
六API ELF通过，证据`/tmp/sinxos-bt-runtime-arm64-20261221`和归档
`/tmp/sinxos-bt-runtime-final-archive-20261221`。首次漏开HCD资源/Bring-up/Patch
依赖的配置失败保留在`/tmp/sinxos-bt-runtime-arm64-config-fail-20261221`及校验归档；
当前无OS线程、boot/CLI入口、默认目标或真机BCM4345验收。

蓝牙协作worker与runtime abort回归（2026-12-21）：扩展`test_bt_runtime.c`验证
READY/ACTIVE强制abort先恢复硬件、失败保留FAILED及恢复重试；新增
`test_bt_runtime_worker.c`，以单核 work queue 模型验证initialize不触硬件、首次及
会话结束后的重新start、每轮有界step与重排、Numeric延迟确认、状态快照、pending
同步取消、running回调内异步STOPPING、READY正常close/ACTIVE abort、错误清理保留、
FAILED显式恢复、队列创建/入队/取消/释放故障和重复操作。GATT队列回归进一步
验证8槽满/拒绝、跨槽FIFO与job回绕跳0、全部10类操作参数复制、disconnect、任务
上下文提交/完成回调/结果领取、discard、底层EBUSY合成完成、断连/停止对未完成
命令的-ECONNRESET收敛和未领取完成阻止卸载。Runtime 37份、Worker 73份反向控制
全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通
ELF/镜像/强制二十API ELF通过，证据`/tmp/sinxos-bt-gatt-worker-arm64-20261221`和
归档`/tmp/sinxos-bt-gatt-worker-final-archive-20261221`。仍无CLI/boot入口、默认
目标或真机验收。

蓝牙显式shell命令回归（2026-12-21）：新增`test_bt_runtime_shell.c`，模型验证
`bt open`的9字段解析、wire地址复制、AuthReq/IO/分布/passkey/超时边界、固定
扫描连接参数与未初始化设备探测；open不触硬件，start/stop/status/recover/uninit/
numeric和全部10类GATT操作、disconnect、job结果、completion、discard、重入拒绝
及退出清理。Worker回归新增passkey entry状态必须为0的断言，防止调用者输入被公开
统计回显。Shell 56份、Worker 74份反向控制全部编译成功并被断言拒绝；完整蓝牙
回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十API ELF通过，普通
ELF确认含`g_raspi4b_bt_command`及全部worker API，强制ELF无未解析符号。证据
`/tmp/sinxos-bt-cli-arm64-20261221`与归档
`/tmp/sinxos-bt-cli-final-archive-20261221`；仍无boot调用或真机BCM4345验收。

LE传统广播回归（2026-12-21）：扩展`test_controller.c`检查四项广告命令的参数校验、
小端interval、类型/地址/通道/filter编码、0..31字节payload与零填充、空返回和错误
状态；新增`test_le_advertiser.c`验证Connection Complete事件掩码、四步开始及各自
失败、零数据、状态只在全成功发布、重复start拒绝、其他事件路由、peripheral角色
门控、非零status交付、连接完成自动清广播、空闲超时、回调和传输故障、stop失败
保留及卸载约束。控制器与状态机51份反向控制全部编译成功并被断言拒绝；完整蓝牙
回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过，强制ELF
无未解析符号，普通镜像无广告入口。证据`/tmp/sinxos-le-advertiser-arm64-20261221`
及归档`/tmp/sinxos-le-advertiser-final-archive-20261221`；尚无Responder或真机。

LE Secure Connections Confirm顺序回归（2026-12-21）：`test_smp_initiator.c`核对
Just Works/Numeric/Passkey在收到对端公钥后首先发送本端Confirm的字节与状态，收到
对端Confirm后才发送Random；`test_smp_client.c`与`test_le_secure_gatt_session.c`
按Initiator Confirm→Responder Confirm→Initiator Random→Responder Random模拟完整
链路并验证后续加密/密钥分发。Initiator 54份、Client 39份、安全GATT 56份反向
控制全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/
普通ELF/镜像/强制六API ELF通过。证据
`/tmp/sinxos-smp-initiator-confirm-arm64-20261221`及归档
`/tmp/sinxos-smp-initiator-confirm-final-archive-20261221`；仍无Responder或真机。

SMP Responder回归（2026-12-21）：新增`test_smp_responder.c`，让真实Initiator与
Responder双端完成Just Works、Numeric接受/拒绝及Passkey display/entry，验证
标准Confirm/Random顺序、双方Numeric值和Passkey、每轮新Random、相同LTK及最终
DHKey Check；覆盖密钥交集、OOB/缺SC/MITM NoIO/缺Passkey、非法公钥、共享秘密
RNG失败、Confirm/DHKey篡改、Peer Failed、容量、重入、错误命令和失败/卸载清零。
59份反向控制全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制六API ELF通过，强制ELF无未解析符号，普通镜像无
Responder入口。证据`/tmp/sinxos-smp-responder-arm64-20261221`及归档
`/tmp/sinxos-smp-responder-final-archive-20261221`；尚无ACL/外设会话或真机。

SMP Responder ACL适配回归（2026-12-21）：新增`test_smp_responder_client.c`，用
真实Initiator经HCI ACL/L2CAP CID6与Responder Client完成Just Works并核对LTK，
覆盖HCI Rand 8字节拼接、自身完成包前ACL输入暂存、Numeric确认与槽退休门控、
最终DHKey Check后等待发起方加密、Encryption Change到ENCRYPTED/DISTRIBUTING、
Identity/地址/CSRK接收与部分失败擦除、非SMP CID、非匹配事件、Peer Failed、
槽占用、重入、容量和故障。41份反向控制全部编译成功并被断言拒绝；完整蓝牙
回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过。证据
`/tmp/sinxos-smp-responder-client-arm64-20261221`及归档
`/tmp/sinxos-smp-responder-client-final-archive-20261221`；尚无广告/连接组合或真机。

LE peripheral会话回归（2026-12-21）：新增`test_le_peripheral_session.c`，用真实
Initiator和完整HCI模拟器走通广告四命令→Connection Complete→10次HCI Rand→CID6
配对/公钥/Confirm/Random/DHKey Check→Encryption Change→加密态，核对双方LTK，
再HCI Disconnect→清理→重新广告→stop失败保留→正常stop→卸载。另覆盖非零连接
失败、错误own address/配置、广播超时、IDLE step、配对失败动作和清理门禁。27份
反向控制全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64
库/普通ELF/镜像/强制七API ELF通过。证据
`/tmp/sinxos-le-peripheral-session-arm64-20261221`及归档
`/tmp/sinxos-le-peripheral-session-final-archive-20261221`；尚无GATT服务端或真机。

ATT/GATT服务端与外设加密数据回归（2026-12-21）：`test_att_basic.c`新增Find
Information Request和Read By Group Type请求/响应编解码/边界，反向控制累计46份。
新增`test_gatt_server.c`覆盖属性表校验、MTU协商、Primary Service/特征/描述符
发现、Read/Blob、Write Request/Command、CCCD订阅、权限与长度错误、Unknown/
Prepare错误、通知、需确认指示、重复指示拒绝、槽背压暂存、非法CID故障与清理。
43份反向控制全部被拒绝。`test_le_peripheral_session.c`在加密连接上挂载服务端，
经真实ACL/L2CAP完成CID4 Read与Notification，并验证断开服务端清理；外设会话
反向控制累计28份。完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/
强制二十一API ELF通过。证据`/tmp/sinxos-gatt-server-arm64-20261221`及归档
`/tmp/sinxos-gatt-server-final-archive-20261221`；首次漏开GATT_SERVER的构建已
归档于`/tmp/sinxos-gatt-server-config-fail-archive-20261221`，仍无真机验收。

GATT服务端可靠长写回归（2026-12-21）：扩展`test_gatt_server.c`，验证两段Prepare
同目标顺序累积及完整回显、Execute flags1原子替换、flags0保留旧值、offset间隙、
不同handle并发Prepare Queue Full、空Prepare、无活动Execute Invalid PDU、响应
错误、暂存值及状态清零。GATT服务端反向控制增至51份；ATT 46份、外设会话28份，
完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十一API ELF
通过。证据`/tmp/sinxos-gatt-server-arm64-20261221`与归档
`/tmp/sinxos-gatt-server-final-archive-20261221`；尚未进行真机GATT验收。

SMP本地密钥分发回归（2026-12-22）：扩展`test_smp_initiator.c`、
`test_smp_responder.c`校验本端Identity/Signing协商、Pairing Request/Response位、
密钥交集、缺IRK/CSRK与非法地址类型；`test_smp_client.c`验证Central接收Responder
密钥后按Identity Information→Identity Address Information→Signing Information
发送本端密钥；`test_smp_responder_client.c`验证Responder先发送本地两段身份信息与
可选CSRK，再接收Initiator身份密钥，以及只本地分发路径。安全GATT与外设会话测试
补配置接受/拒绝及真实初始化路径。Initiator 58份、Responder 62份、Central Client
44份、Responder Client 48份、安全GATT 56份、外设会话28份反向控制编译成功并被
断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制
三十一API ELF通过，普通镜像无新增直连入口。证据与归档位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-local-key-distribution-4df5b8d9-arm64-20261221`
和`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-local-key-distribution-4df5b8d9-final-archive-20261221`；
仍无平台安全持久化/自动加载、密钥生成UI、Encryption/Link Key分发或真机验收。

安全绑定日志回归（2026-12-22）：新增`test_le_bond_journal.c`，验证根密钥派生、
AES-128-CTR/CMAC独立向量、双512字节槽格式、代次递增/选新、部分写回退、读错误、
错误根密钥、重复/冲突代次、全部4096个槽位翻转、带有效CMAC的错误头部字段、
RNG错误/零nonce、重入拒绝、写失败状态保留与两步`clear`故障恢复。36份错误实现
全部编译成功并被测试拒绝；完整蓝牙回归、Pi 4B配置隔离及开启模块的真实BSP
ARM64库/普通ELF/镜像/强制五API ELF通过，普通镜像无日志入口。证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-journal-20261222-arm64`，
归档在`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-journal-20261222-final-archive`；
尚无具体块/VFS适配器、根密钥托管/自动加载或真机存储验收。

绑定日志VFS适配回归（2026-12-22）：新增`test_le_bond_vfs.c`，用VFS文件桩验证
绝对目录及点段/空段/长度拒绝、固定双文件路径、`O_NOFOLLOW/O_CREAT/O_TRUNC`、
0600和写后`file_fsync`；覆盖短文件补零、超长文件清空、分段读写、零进度及open/
read/write/fsync/close故障传播，并把适配器与真实日志/绑定存储组合完成保存、掉电
短槽回退和双槽清除。23份反向控制全部编译成功并被拒绝；完整蓝牙回归、Pi 4B配置
隔离及开启适配层的真实BSP ARM64库/普通ELF/镜像/强制八API组合ELF通过。证据在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-vfs-20261222-arm64`，归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-vfs-20261222-final-archive`；
尚无板级持久目录、根密钥托管/自动加载、真实FAT断电或介质故障验收。

运行时绑定持久化回归（2026-12-22）：`test_bt_runtime.c`以不定义/定义
`CONFIG_HCI_LE_BOND_VFS`两次编译运行，覆盖目录/密钥/RNG互斥、VFS/日志初始化与
加载失败不触硬件、`-ENOENT`首次空库、配对后提交、重连不重复写、不使用持久化时
不写、save失败返回原错误并进入FAILED、后续step短接、正常close卸载及失败恢复。
25份反向控制全部编译成功并被拒绝；完整蓝牙回归、Pi 4B配置隔离及使用显式许可
BCM4345C0资源构建的真实BSP ARM64库/普通ELF/镜像/强制十五API组合ELF通过。证据、
外部固件资源与归档位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-arm64`、
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-resource`
和`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-final-archive`；
尚无板级目录/根密钥供给、平台RNG、boot/worker/
CLI配置或真实FAT/BCM4345验收。

GATT服务端安全授权回归（2026-12-22）：扩展`test_gatt_server.c`验证属性安全级、
密钥长度、set/get忙状态，以及无安全/短密钥/仅加密/认证四级下的读、Blob、写、
命令、Prepare与Execute重检；未授权操作保持属性不变，命令无响应。
`test_le_peripheral_session.c`验证Just Works→ENCRYPTED、Numeric/Passkey→
AUTHENTICATED及协商密钥长度投影，未知方法或非法长度清理服务端。新增20份GATT+
6份外设会话反向控制后累计71/34份全部被测试拒绝；完整蓝牙回归及真实BSP ARM64
库/普通ELF/镜像/强制七API组合ELF通过。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-security-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-security-20261222-final-archive`；
尚无应用授权回调、多连接策略、签名写或真机GATT安全验收。

GATT应用授权回归（2026-12-22）：扩展`test_gatt_server.c`验证应用回调允许、负值拒绝
和正值故障，覆盖Read/Blob/Write/Command/Prepare/Execute、忙时安装/清除和参数传递；
回调内重入notify返回EBUSY，并断言回调只在transport读取返回后执行。新增15份反向
控制后GATT服务端累计86份全部被拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF/
镜像/强制八API组合ELF通过。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-authorization-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-authorization-20261222-final-archive`；
尚无内置用户同意策略、多连接隔离、签名写或真机GATT安全验收。

BCM2711热监控回归（2026-12-22）：新增`test_monitor.c`，用真实AVS转换核心验证
阈值/周期/故障数拒绝、初始化零读取、周期节流、uint64回绕、警告/严重级迟滞、
跨级跳转、瞬时故障清零、连续故障FAULT、FAULT不再读取、显式恢复立即采样、状态
快照及失败不发布输出。31份反向控制全部编译成功并被拒绝；完整thermal回归、Pi 4B
配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-monitor-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-monitor-20261222-final-archive`；
尚无板级worker、告警/冷却执行器、CPU降频或真机连续温度验收。

Pi 4B热监控worker回归（2026-12-22）：新增`test_worker.c`，用work queue/clock桩及
真实AVS/monitor验证中断与参数拒绝、初始化不采样、队列创建失败、首采样/周期重排、
回调状态查询、WAIT不通知、回调内stop、外部同步cancel、cancel/重排/free失败、
FAULT锁存与显式恢复。27份反向控制全部编译成功并被拒绝；完整thermal回归、Pi 4B
配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，并验证板级已注册传感器
只读快照接口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-worker-20261222c-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-worker-20261222c-final-archive`；
尚无boot自动启动、告警/冷却执行器、CPU降频或真机连续验收。

I²C字符上层回归（2026-12-22）：新增`test_i2c_dev.c`，直接链接真实
`i2c_dev.c`，覆盖0..99路径、重复master/path、分配/mutex/VFS注册失败、
打开计数与busy注销、全部I2CIOC_TRANSFER描述符边界、下层正返回归一、
reset开关、lock/unlock故障隔离、16消息、两线程真实串行化、迟到open
拒绝和VFS失败后的quarantine。I2C_RESET关/开两ABI均通过；8份反向控制
全部编译成功并被测试拒绝，完整I²C回归、Pi 4B配置隔离及两种真实BSP
ARM64库/普通ELF/镜像/强制四API ELF通过，普通镜像无上层或master入口。
证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-upper-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-upper-20261222-final-archive`；
尚无BSP启动注册、实际platform/clock/pin provider或真机I²C外设验收，
`hardware_verified=false`。

摄像头专用启动镜像回归（2026-12-23）：服务新增`CSI_AUTO`，验证从overlay资源
选择CSI0/1并拒绝非法索引；新增`RASPI4B_CAMERA_CAPTURE_BOOT`/
`--camera-boot`，在late init的PM/固件初始化之后启动服务、注册`/dev/camera0`
且不自动stream，QEMU组合被脚本拒绝。补充自动CSI和非法自动CSI两份源码反向
控制后，总回归仍为291个CSI/DSI场景、47份编译成功反向控制。真机flat专用镜像
含875个唯一编译单元、零未解析符号，反汇编确认`board_late_initialize`直接调用
`raspi4b_camera_capture_service_start`，ELF/raw SHA-256为
`a55fe200438f5384e2f4ebd115aec8ba5bc11ef59539c94f74a198552f3aed4e` /
`5b3406e5816c5092662ec3f895c7d0749e47e8d678baa993edf8034fb706f27e`。
默认`raspi4b-cli`镜像无摄像头服务符号、CAMERA0字符串或未解析符号。仍未在真机
执行该镜像，未验证heap工作区、摄像头ID/模式、VFS读帧或像素，
`hardware_verified=false`。

Pi 4B摄像头电源与I²C探测回归（2026-12-23）：`tests/csi/run_tests.sh`新增真实
`raspi4b_camera_probe.c`与传感器transport组合，注入expgpio、I²C board和I²C
寄存器模型，覆盖GPIO原值/配置校验、按需上电回读、I²C通道与连续VPU范围传递、
IMX219/OV5647 ID、部分失败、供电漂移、I²C/BSC清理失败和显式恢复重试。3份
源码突变被拒绝。完整ARM64配置862对象，强制探针ELF带入解析器与5传感器API
且零未解析，默认库/镜像无探针符号。尚无模式/stream/CSI DMA或真实摄像头ID
验收，`hardware_verified=false`。

摄像头固定模式与回滚回归（2026-12-23）：sensor场景扩展但保持分组计数13，覆盖
IMX219 1640×1232/OV5647 640×480模式描述、16位寄存器写入、OV 5ms复位延迟、
快照读失败不改硬件、中段写失败完整逆序恢复、持续I2C故障导致FAULT、显式standby
恢复和错误sensor/模式/stream中重配拒绝；4份错误源码突变被拒绝。Pi 4B probe
扩展19场景，验证真实up_udelay接线、IMX/OV configure、错误模式与mode读失败，
3份突变拒绝。完整ARM64探针配置862对象，ELF含解析器和8传感器API且零未解析。
尚无联合Unicam stream或真机像素验收，`hardware_verified=false`。

摄像头联合采集事务回归（2026-12-23）：新增真实`raspi4b_camera_capture.c`场景，
注入传感器和Unicam状态验证模式到捕获配置的精确派生、receiver→sensor stream
启动顺序、sensor失败→receiver stop清理、wait故障传播、sensor→receiver停止顺序、
重复/未配置门禁及recover先sensor standby后Unicam恢复。9场景、3份源码突变拒绝。
完整ARM64联合配置873对象，强制ELF带入45个相关API且零未解析。尚无帧队列/
CSI节点或真机stream/像素验收，`hardware_verified=false`。

摄像头固定帧缓冲池回归（2026-12-23）：新增真实`bcm2835_camera_buffers.c`
分组场景，覆盖对齐/范围/模式拒绝、双帧分段地址/大小、单CAPTURE互斥、FIFO
READY顺序、take/release、ENOSPC/ENODATA、abort、generation回绕及USER/READY关闭
门禁。联合capture扩展至13场景，验证start_pool成功入READY、停止前abort、失败
保留到recover后归还和模式不匹配无副作用。3份缓冲源码突变被拒绝；完整ARM64
配置874对象、强制ELF含53个相关API且零未解析。尚无实际分配/映射、字符节点或
真机连续帧验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC I/P slice解析回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_slice.c`扩展I/P-slice合成覆盖，验证非IDR POC、切片内
与SPS选择RPS、temporal MVP、L0活动数覆盖、CABAC init、collocated索引、完整
加权预测值、merge候选、SAO/QP/去块和精确对齐；B-slice、保留NAL、IRAP P、
零/透支参考、越界collocated/权重/merge及真实列表修改均原子拒绝。新增
`test_bcm2711_rpivid_hevc_p_stream.c`读取116字节、SHA-256
`1f0e90e3d7ca04b585b1e37834a7a700cb7a3180495995be39e55ba26be116d3`的
真实x265双帧流，核对TRAIL_R P片的POC 1、切片内RPS -1、temporal MVP、
collocated L0、权重分母7/−1、merge、QP及数据偏移8/bit_size 80。10份新增突变
使RPiVid累计161份反向控制；媒体/GPU/配置/冒烟回归及四组ARM64构建通过，命令/
解码869/874源文件且符号189/236，默认真机/QEMU各834文件且零符号，四ELF无
未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-slice-20261222-arm64`。
硬件作业仍未接收P/B帧，`hardware_verified=false`。

RPiVid 受控真机解码诊断构建隔离（2026-12-22）：
`--rpivid-decode-test` 完整链接874个唯一源文件，内嵌x265夹具与`RPIVIDDECODETEST`，
依赖WDT guard/clock/IRQ/DMA/完整runner；QEMU配置被拒绝，默认/QEMU无RPiVid符号
或decode字符串。decode ELF/raw SHA-256为
`d7aa3615677cc8999cf559736b1d702598a5ac0bb0c455829bda9090e3059adb` 与
`6e8c5730919535796317d8d9349d27ffb9e077c8fb039c7f59c254a202aeea44`；完整
配置隔离、媒体/GPU回归和QEMU smoke guard通过。该诊断尚未在真实Pi 4B运行，
`hardware_verified=false`。

真实 x265 HEVC IDR 夹具回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_stream.c` 读取
`fixtures/rpivid_x265_idr_64x64.h265`（105字节，SHA-256
`0ce12ee7c78c838b4d695c55ea5e01e6b98c2fee69d226a8a4b456df7e57b84a`），
完整切分VPS/SPS/PPS/IDR_N_LP，核对VUI aspect/timing、PPS去块覆盖关闭、
slice SAO/QP/byte alignment，并生成60条phase-1与80写phase-2计划。3份VUI
反向控制被拒绝，RPiVid累计96份；完整回归/配置隔离/默认真机/QEMU与ARM64
evidence通过。evidence 869个唯一源文件，ELF/raw SHA-256为
`b6c82bc8c2e5a9c43b7ccc78d263f4c7e7b8110b16e07017b55b6493eb36f089` 与
`4debc3ab5bd89a214bd3bdb6fa2a326c855d3da57caeca033f7fc2e5872a9c95`；三个ELF
无未解析符号，默认/QEMU无RPiVid符号或`RPIVIDCMDTEST`。尚无真机输出，
`hardware_verified=false`。

BCM2711 RPiVid作业状态机回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_job_runner.c` 验证真实工作区prepare、封存60条命令、
phase1六写→active1→phase2八十写→active2→输出invalidate、重复使用、不支持模式
清理、提交失败恢复和phase1溢出后拒绝恢复。7份反向控制使RPiVid累计93份；完整
回归/配置隔离/默认真机/QEMU与ARM64 evidence通过。evidence 869个唯一源文件，
ELF/raw SHA-256为
`48637ca293cbe96823b506f51c80e5a75c8cc5c04339ef625a1b4ae594e2b0f4` 与
`13b396fccd45e9b18e6b447b382306d9b8e93d9615e2e11105ffc99fef38b341`；三个ELF
无未解析符号，默认/QEMU无RPiVid符号或`RPIVIDCMDTEST`。尚无真机输出，
`hardware_verified=false`。

BCM2711 RPiVid DMA工作区回归（2026-12-22）：
`test_bcm2711_rpivid_buffers.c` 覆盖成功分配/清零/缓存丢弃、可选aux、输出和
aux invalidate、每个分配/地址/缓存失败点的完整回滚及尺寸拒绝。7份反向控制使
RPiVid累计86份；完整回归/配置隔离/默认真机/QEMU与ARM64 evidence通过。
evidence 868个唯一源文件，ELF/raw SHA-256为
`03106d742287d48b65ca95322a736f41b019a84504284e3665d27ab078eb8a69` 与
`dca97fa33739a86e33c030ab80d55865769252bb3ec72052ed2f6d05811cb750`；三个ELF
无未解析符号，默认/QEMU无RPiVid符号或`RPIVIDCMDTEST`。尚无真机提交/输出，
`hardware_verified=false`。

BCM2711 RPiVid phase-2输出回归（2026-12-22）：
`test_bcm2711_rpivid_phase2.c` 验证80条写入序列及值、8/10位CONFIG2、输出/aux
范围、2-CTB、`NUMROWS`最后写入、IRQ active2完成、首写失败安全恢复、末写失败和
超时保留busy/FAULT。7份反向控制使RPiVid累计79份；完整回归/配置隔离/默认
真机/QEMU与ARM64 evidence通过。evidence 866个唯一源文件，ELF/raw SHA-256为
`93e32ff86dbbbd44adbaff6643873737f6380c2c672ec73832062de639c3417a` 与
`07069817ec1319709b68ce31989ef6cd6a5427950a79d550894ddb6c89784b67`；三个ELF
无未解析符号，默认/QEMU无RPiVid符号或`RPIVIDCMDTEST`。尚无真机输出，
`hardware_verified=false`。

BCM2711 RPiVid HEVC IDR phase-1 作业回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_job.c` 核对60条命令全序列、8/10位QP偏移、2-CTB
tile/status、direct/bounce、56槽容量拒绝、flush失败零命令和所有不支持模式。
7份反向控制使RPiVid累计72份；完整回归/配置隔离/默认真机/QEMU 与 ARM64
evidence通过。evidence 864个唯一源文件，ELF/raw SHA-256为
`eeacf1462bf706126ff8ec153aad08ab0fa1f79e5e0fdbb296ffc93facb1cf99` 与
`47e0ade2fe1af491c2cdc5a23b66486d1e1dfb50a00d42e071fa247b801c7387`；三个ELF
无未解析符号，默认/QEMU无RPiVid符号或`RPIVIDCMDTEST`。尚无真机输出，
`hardware_verified=false`。

BCM2711 RPiVid HEVC WPP 行级作业回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_wpp_stream.c`读取139字节256x256、CTB64、4列4行、
3个entry-point offsets的x265 IDR夹具（SHA-256
`f961c51a118837ae4e81f4690e1368ac69156c93be9812a83a6387c6a6a3c888`），逐项
核对100条命令的顺序、行位移、SLICE高度、QP、暂停备份/恢复与最终状态，并
验证200像素高画面的末行高度8、17行上限、缺少entry point offsets拒绝以及phase-2
仍生成80写和4行`NUMROWS`。runner同步覆盖WPP准备成功、失败清理和动态容量；
phase-2仅移除过时的WPP拒绝而未增加专用寄存器。7份WPP源码突变全部被拒绝，
RPiVid累计103份反向控制；完整媒体/GPU/配置/冒烟回归及命令、解码、默认真机、
QEMU四组ARM64 evidence通过。命令869源文件ELF/raw SHA-256为
`4b8a7bab3c1cadbea59cbb603cb8f4f117578854a9d9156fa1849c646893cb0d` 与
`e666e38874763ab87367a68db3389d43668f554ff812e6be6504dd2fe92bb686`；解码874
源文件为
`f40e8eeb318a5f7c02f35d4b072031f017eba974a4cfcd5749e88800147b8af8` 与
`49fd2258e0d520dae6bc6ee11c9534c9c9976bcfaf1c39ff1e83e979fdaf7dd4`；
默认真机/QEMU各834源文件且无RPiVid符号，四个ELF均无未解析符号。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-wpp-20261222-arm64`；
WPP尚未在真机提交，`hardware_verified=false`。

BCM2711 RPiVid HEVC多slice WPP回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_slice.c`扩展验证非首独立IDR I-slice的IRAP
no-output、dependent flag、固定宽度CTB地址、零/越界地址拒绝和原子失败；
`test_bcm2711_rpivid_hevc_multislice_stream.c`读取159字节x265 WPP+
`slices=2`夹具（SHA-256
`dde8af419b3aaa7709753647070ba89de6202aa9dbc1638044934c77ece4c538`），确认两个
IDR_N_LP地址为0/8、各1个entry point，逐项核对152条命令的跨片收尾、最终pause、
前片STATUS、第二片概率重载、`slice-id=1`及runner两级完成。测试还覆盖非行对齐
地址、首片标志、entry points、QP、unsupported模式、命令/bounce预检、晚期flush
回滚和直接DMA越界。13份新增解析/构造反向控制使RPiVid累计124份；完整媒体/
GPU/配置/冒烟回归及命令、解码、默认真机、QEMU四组ARM64 evidence通过。
命令869源文件ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码874
源文件为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；
默认真机/QEMU各834源文件且无RPiVid符号，四个ELF均无未解析符号。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-multislice-20261222-arm64`；
多slice WPP尚未在真机提交，`hardware_verified=false`。

BCM2711 RPiVid HEVC平面tile网格回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_tile_stream.c`读取Kvazaar 2.3.2生成的351字节
512x256、CTB64、2x2均匀tile IDR夹具（SHA-256
`c1dd21728792db406158bf860c3711b78b39c068f74655b8410e1d6712878386`），核对
4+4列宽、2+2行高、3个entry points和84条phase-1命令的raster tile顺序；
逐项验证上一tile STATUS、PROB_RELOAD、TILESTART/TILEEND坐标、SLICE/QP、逐
tile MODE边界位、CONTROL起点及最终图像状态。另构造500x200非均匀网格验证
末tile宽度52/高度8，并拒绝网格和错误、entry points缺失与tiles/WPP同时启用；
phase-2复用80写`NUMROWS`。8份tile源码突变全部被拒绝，使RPiVid累计111份
反向控制；完整媒体/GPU/配置/冒烟回归及命令、解码、默认真机、QEMU四组ARM64
evidence通过。命令869源文件ELF/raw SHA-256为
`bbc05f3cff328f2e28457ce4ed18321f9684f4c24af0e339fbbe77eea02f2567` 与
`324794e0ff57847ab356c6d047bb7fc5a99bed6daa6e586a1ae88c05241d7121`；解码874
源文件为
`4d7435307a5905517af2af1a5a3798034572b31d77e631fcbed7ef3e8ba4a1c8` 与
`ae667721d5b519844455bbd94d521c646875896f0d64800d588a6a2b7773b101`；
默认真机/QEMU各834源文件且无RPiVid符号，四个ELF均无未解析符号。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-20261222-arm64`；
tile尚未在真机提交，`hardware_verified=false`。

BCM2711 RPiVid HEVC tile多slice回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_tile_multislice_stream.c`读取Kvazaar 2.3.2
`--tiles 2x2 --slices tiles`生成的372字节夹具（SHA-256
`7c00b35eca4bcdfc0d52919ef131b0ec9e6fd77c9c808bb8c04ee9b3d6b8694d`），
确认四个IDR_W_RADL地址0/4/16/20、各0个entry offset，核对240条命令的slice-id、
SPS/PPS/起始tile、TILESTART/TILEEND/BEGINTILEEND、逐tile MODE和三个slice边界
STATUS。另一个每片2 tile的136条向量验证片内STATUS(2)、PROB_RELOAD、tile坐标
与跨片STATUS(1)；负例覆盖tile内非原点地址、重复起点、首片标志、entry points
和命令容量。9份tile-picture源码突变全部被拒绝，使RPiVid累计133份反向控制；
完整媒体/GPU/配置/冒烟回归及命令、解码、默认真机、QEMU四组ARM64 evidence
通过。命令869源文件ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码874
源文件为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；
默认真机/QEMU各834源文件且无RPiVid符号，四个ELF均无未解析符号。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-multislice-20261222-arm64`；
tile多slice尚未在真机提交，`hardware_verified=false`。

BCM2711 RPiVid HEVC dependent WPP回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_dependent_wpp_stream.c`读取332字节Kvazaar 2.3.2
`--slices wpp`夹具（SHA-256
`302d36d8e3e5fe85ee75d094218caf7cdaa6951431b3c055b81bc9fe467bd7c3`），首片独立
地址0/3个entry offsets、后三片dependent地址4/8/12/0 entry offsets，核对136条
命令中的继承SLICESTART、单条PROB_RELOAD、无BEGINTILEEND、行TILEEND/CONTROL、
边界STATUS和最终状态。负例拒绝首片dependent、PPS未启用、entry points错误及
非法独立片计数。8份dependent反向控制使RPiVid累计141份；完整媒体/GPU/配置/
冒烟回归及命令/解码/默认真机/QEMU四组ARM64 evidence通过，命令869源文件
ELF/raw SHA-256为
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` 与
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`；解码874
源文件为
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` 与
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`；默认/QEMU
各834源文件且无RPiVid符号，四ELF无未解析符号。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-wpp-20261222-arm64`；
尚未在真机提交，`hardware_verified=false`。

BCM2711 RPiVid dependent-WPP真机诊断构建隔离（2026-12-22）：
新增`--rpivid-dependent-decode-test`，保留原60条诊断，以2048字节命令区提交
332字节夹具的136条多slice作业；15秒PM看门狗、2秒轮询、恢复路径和首个
64×256 COL128列的16384个Y16/8192个C128校验均编入专用镜像，输出
`RPIVIDDEPDECODETEST`。QEMU拒绝；ARM64 dependent/command/默认真机/QEMU分别编入
874/869/834/834个唯一源文件，ELF SHA-256为
`763e922690e38a37b2b94c7f7e068b61f19b99707177d0af8305a9a2821a4f16`、
`ad380b2f11292f668e114713aa4bfda0ae94f9a1fadcafc449b79c9c189e0719`、
`6ac8d15de0aabc38ea081b6452ec48d5387733433dac1451707ebac0dd7a4b2a`、
`6c7834978004461a3ebafbd7100fc12502bf1fb57ca9450c5134d8f754d66e07`；
四ELF均无未解析符号，默认/QEMU无RPiVid符号或诊断字符串。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-decode-20261222-arm64`；
尚未在真机运行，`hardware_verified=false`。

BCM2711 RPiVid tile多slice真机诊断构建隔离（2026-12-22）：
新增`--rpivid-tile-decode-test`，保留原60条和dependent-WPP诊断；专用镜像以
2048字节命令区提交372字节四slice tile夹具的240条作业，保留15秒PM看门狗、
2秒轮询、恢复和首个64×256 COL128列的16384个Y16/8192个C128校验，输出
`RPIVIDTILEDECODETEST`。QEMU拒绝；ARM64 tile/command/默认真机/QEMU分别874/
869/834/834源文件，四ELF无未解析符号，默认/QEMU无RPiVid符号或诊断字符串。
证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-decode-20261222-arm64`；
尚未真机运行，`hardware_verified=false`。

BCM2711 RPiVid HEVC dependent tile回归（2026-12-22）：扩展
`test_bcm2711_rpivid_hevc_tile_multislice_stream.c`，验证同tile dependent片继承
寄存器、单条位流、无概率/QP/BEGINTILEEND、CONTROL实际CTB、前一CTB边界状态与
剩余tile收尾；102条合成向量通过。7份dependent tile反向控制使RPiVid累计148份，
完整媒体回归和命令/解码/默认/QEMU四组ARM64构建通过，四ELF无未解析符号。证据
归档在`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-tile-20261222-arm64`；
无真机结果，`hardware_verified=false`。

BCM2711 RPiVid HEVC SPS显式RPS回归（2026-12-22）：扩展
`test_bcm2711_rpivid_hevc_sps.c`构造显式负/正POC RPS并核对derived delta、
used flags及原子拒绝；预测型RPS和多于16套仍返回ENOTSUP。3份RPS源码反向
控制使RPiVid累计151份，完整媒体回归与四组ARM64构建通过。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-sps-rps-20261222-arm64`；
真机仍未验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC缩放矩阵解析回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_sps.c`覆盖默认矩阵和显式delta/DC递推；
`test_bcm2711_rpivid_hevc_pps.c`覆盖SPS启用时的PPS矩阵覆盖及未启用时拒绝。新增
1份反向控制使RPiVid累计230份；完整媒体回归及六组ARM64构建通过，B诊断875文件/
291 RPiVid符号，默认/QEMU零符号，六ELF无未解析符号。作业寄存器写尚未接入，
真机仍未验收，`hardware_verified=false`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-scaling-parse-20261223-arm64`。

BCM2711 RPiVid IDR缩放因子命令回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_job.c`验证uniform矩阵、16×16/32×32 DC边界、0x2000起
1016条寄存器写以及60→1076命令计数；P/B和WPP/tile仍拒绝缩放，真机未验收。

BCM2711 RPiVid P/B缩放因子命令回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_b_dpb.c`验证P双参考作业76→1092条命令并注入相同缩放
寄存器序列；WPP/tile和多slice仍拒绝缩放，真机未验收。

BCM2711 RPiVid单-slice IDR tile/WPP缩放命令回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_job.c`验证tile与WPP路径均在PPS后注入缩放命令，单tile/
单行作业计数为1076；多slice图片及P/B WPP/tile仍拒绝缩放，真机未验收。

BCM2711 RPiVid IDR多slice缩放命令回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_multislice_stream.c`验证两片WPP缩放作业152→1168条，
仅首片写缩放寄存器；tile多slice复用同一路径。P/B的WPP/tile仍拒绝缩放，真机
未验收。

BCM2711 RPiVid HEVC PCM配置回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_sps.c`验证PCM位深、块尺寸与滤波解析；
`test_bcm2711_rpivid_hevc_job.c`验证SPS1低16位按实际PCM字段输出，真机未验收。

BCM2711 RPiVid 16位POC LSB回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_slice.c`验证`log2_max_pic_order_cnt_lsb=16`及POC LSB
60000解析；slice与DPB拒绝上限同步从12改为16，真机未验收。

BCM2711 RPiVid CRA/BLA随机接入回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_dpb.c`验证CRA作为重置入口清除旧DPB并提交参考图；
phase-2接受IRAP I-slice且不再二次拒绝PCM/缩放，RASL和真机未验收。

BCM2711 RPiVid runner IRAP回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_p_runner.c`以CRA首图运行IRAP作业并完成DPB提交，随后
P/B继续复用同一三表面池；RASL和真机未验收。

BCM2711 RPiVid RASL输出抑制回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_dpb.c`验证CRA后RASL_N虽提交参考状态但不置输出pending，
后续TRAIL清除抑制；作业与phase-2接受RASL_N/R，真机未验收。

BCM2711 RPiVid连续CRA回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_dpb.c`验证无`no_output_of_prior_pics`的CRA不重置且不
抑制RASL，带位CRA执行重置；真机未验收。

BCM2711 RPiVid非IDR I图片回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_job.c`验证TRAIL_R I-slice复用60条phase-1计划，runner
按I类型路由并由DPB决定重置；真机未验收。

BCM2711 RPiVid输出复制API回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_p_runner.c`验证完成态复制当前槽12288字节表面、错误槽
ENODATA和短缓冲ENOSPC，真机未验收。

BCM2711 RPiVid显示顺序复制回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_p_runner.c`在P完成后验证仍驻留的槽0参考面与槽1当前面
均可复制，未占用槽2返回ENODATA；真机未验收。

BCM2711 RPiVid显示取图复制回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_p_runner.c`验证短缓冲不消费输出，成功时原子取槽0并复制
12288字节，随后runner关闭且后续take保持reorder语义；真机未验收。

BCM2711 RPiVid非参考B显示复制回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_p_runner.c`验证B完成后copy_next_output复制槽2并在复制后
释放，P仍保留并在flush时输出；真机未验收。

BCM2711 RPiVid IDR/RASL状态回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_dpb.c`确认IDR重置不设置`suppress_rasl_output`，仅
BLA/重置CRA设置；真机未验收。

BCM2711 RPiVid PCM块下界回归（2026-12-23）：`test_bcm2711_rpivid_hevc_sps.c`
验证PCM最小块低于luma最小编码块时返回EINVAL。

BCM2711 RPiVid只读设备层回归（2026-12-23）：`test_bcm2711_rpivid_dev.c`通过注入
探测验证`/dev/rpivid0`只读门禁、二进制身份分次读取、失败不发布、打开期间注销
拒绝及关闭恢复；默认关闭配置，应用侧ARM64与真机未验收。

BCM2711 RPiVid tile内独立起点回归（2026-12-22）：扩展tile测试覆盖同tile第二个
独立slice，验证完整概率/寄存器重载、SLICESTART与CONTROL实际坐标、前一CTB边界
STATUS和144条命令；完整媒体回归及四组ARM64构建通过。证据归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-inner-start-20261222-arm64`；
非IDR与真机仍未完成，`hardware_verified=false`。

I²C板级设备组合回归（2026-12-22）：新增`test_bsp_device.c`，组合真实
`i2c_dev.c`与`raspi4b_i2c_device.c`并以可控BSP总线桩注入初始化/注册/
关闭故障，验证bus完全ready才注册、注册失败回滚、忙打开不关闭、先注销
后关bus、上层unlock故障后`-ENOENT`恢复和bus关闭失败的recover_close。
5份反向控制全部编译成功并被拒绝；完整I²C回归、Pi 4B配置依赖拒绝及
真实BSP ARM64库/普通ELF/镜像/强制三API ELF通过，普通镜像无组合入口。
证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-device-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-device-20261222-final-archive`；
尚无boot入口、实际platform/clock/pin provider或真机I²C外设验收，
`hardware_verified=false`。

Pi 4B状态灯控制回归（2026-12-22）：扩展`test_board.c`与
`raspi4b_firmware.c`/新增`raspi4b_led.c`模型，验证未初始化拒绝、ACT/PWR
安全输出门禁、逻辑状态快照、低有效PWR写入、回读确认、非法/复制会话、
活动时禁止重新发现、单灯恢复失败仍尝试另一灯、保留会话重试以及清理后
重开。6份反向控制全部编译成功并被拒绝；完整firmware/GPIO回归、Pi 4B
配置依赖拒绝及真实BSP ARM64库/普通ELF/镜像/强制四API ELF通过，普通
镜像无LED控制入口或调用。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-control-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-control-20261222-final-archive`；
尚无LED真机写入、亮度/触发器、boot调用或EEPROM/OTP验收，
`hardware_verified=false`。

Pi 4B LED命令回归（2026-12-22）：新增`test_led_shell.c`与
`raspi4b_led_shell.c`模型，验证命令元数据、空参数拒绝、只读status、
open/重复open、act/pwr on/off、错误状态/参数、写入错误传播、restore
失败保留会话与重试、未打开/下层发现失败及会话标记输出。6份反向控制
全部编译成功并被拒绝；完整firmware回归、Pi 4B配置依赖拒绝及ARM64
实际镜像通过。镜像包含`g_raspi4b_led_command`与四个LED API，但启动
主流程仅注册命令，不直接调用LED API。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-cli-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-led-cli-20261222-final-archive`；
尚未在真机执行`leds`命令，`hardware_verified=false`。

Pi 4B只读OTP回归（2026-12-22）：新增`tests/nvmem`，覆盖真实
`rpi_otp.c`的GET_USER_OTP分块读取、26值字mailbox份额、23 OTP字上限、
对齐/块边界、全部响应成功才发布、短响应/超时/分配失败不改输出，以及
真实`raspi4b_otp_resources.c`/`raspi4b_otp.c`的运行时DTB三项固定节点、
firmware phandle、唯一block、192字上限、未知活动OTP拒绝、`rw`不授权和
read-only组合。7份反向控制全部编译成功并被拒绝；完整nvmem回归、Pi 4B
配置依赖拒绝及真实BSP ARM64库/普通镜像/强制四API ELF通过，普通镜像
无OTP入口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-20261222-final-archive`；
尚无boot调用、OTP设备节点或真机OTP读取，OTP写入口始终未实现，
`hardware_verified=false`。

Pi 4B OTP命令回归（2026-12-22）：新增`test_otp_shell.c`与
`raspi4b_otp_shell.c`模型，覆盖未打开/重复open、只读status元数据、
otp/cust/priv完整长度probe、非零计数、缓冲擦除、读取/分配错误传播、
无效region、close和未初始化拒绝。6份反向控制全部编译成功并被拒绝；
完整nvmem回归、Pi 4B配置依赖拒绝及ARM64实际镜像通过。镜像包含
`g_raspi4b_otp_command`与OTP只读API，但启动主流程只注册命令，不直接
调用OTP API。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-cli-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-otp-cli-20261222-final-archive`；
尚未在真机执行`otp probe`，`hardware_verified=false`。

Pi 4B GPIO边沿中断核心回归（2026-12-22）：新增`test_irq.c`，直接链接真实
`bcm2711_gpio_irq.c`与公共GPIO所有权模型，验证初始化只读取bank0/1六组
触发寄存器、仅已声明所有权引脚可挂接、同步/异步上升/下降/双边沿配置、
保留其他引脚原触发位、detach后恢复该引脚原值、dispatch只清除已挂接
GPEDS并在释放公共锁后以当前电平回调、配置写/读回失败恢复原状态，以及
恢复不确定时锁存FAULT并经显式recover关闭。6份反向控制全部编译成功且
被测试拒绝；完整GPIO回归、Pi 4B配置依赖隔离及真实BSP ARM64库/普通ELF/
镜像/强制六API组合ELF通过，普通ELF与镜像不含IRQ核心入口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-20261222-arm64`、
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-20261222-reverse`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-20261222-final-archive`；
尚无GIC IRQ145/146注册与路由、板级准入、水平中断或真机边沿验收，
`hardware_verified=false`。

Pi 4B GPIO中断板级接入回归（2026-12-22）：新增`raspi4b_gpio_irq_resources.c`
与`test_irq_resources.c`，从活动Pi 4B运行时DTB校验唯一BCM2711 GPIO窗口、
空`interrupt-controller`、`#interrupt-cells=2`及恰好两组level-high
SPI 113/114，规范化为GIC IRQ145/146；错误顺序、权限属性、额外中断、
错误flags、禁用GIC和窗口冲突均拒绝，成功才发布输出且DTB不变。21个资源
用例通过。新增`raspi4b_gpio_irq.c`显式生命周期和`test_irq_board.c`，
初始化只以独占方式安装bank0/1处理器并保持两条GIC线屏蔽；attach前检查
未挂接GPEDS与六组实时触发位，存在共享源时回滚并返回`-EBUSY`；dispatch
失败立即屏蔽bank并保留FAULT；close按先屏蔽、再卸处理器、后恢复原触发
顺序执行，清理失败保留对象供`recover_close`处理。新增legacy与SinxOS两套
`irq_attach_exclusive`/`irq_detach_exclusive`并通过对应Host回归。12份反向
控制全部编译成功且被测试拒绝；完整GPIO/IRQ回归、Pi 4B配置隔离及真实
BSP ARM64库/普通ELF/镜像/强制板级六API ELF通过，普通镜像无板级GPIO中断
入口或调用，强制ELF同时带入资源、核心与独占IRQ接口且`nm -u`为空。证据与
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-20261222-arm64`、
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-20261222-reverse`；
尚无boot调用、客户端级边沿驱动、水平GPIO触发或真机边沿事件验收，
`hardware_verified=false`。

Pi 4B RNG200受控会话回归（2026-12-22）：新增`test_session.c`，直接链接真实
`bcm_rng200.c`，验证初始化不写硬件、仅接纳全零或已合法使能控制态、第二
会话和活动会话期间原始读取拒绝、首次读取使能及读回、未知高位保留、
全零/全一/连续重复字与硬件健康/超时故障不发布输出、控制漂移拒绝覆盖、
解锁失败不发布、关闭恢复控制及读回失败保留、显式recover_close不重放。
新增`RASPI4B_RNG200_SESSION`及`raspi4b_rng200_session_initialize`，扩展
`test_board.c`用Pi 4B夹具校验根板型、唯一节点和精确映射。10份反向控制
全部编译成功且被测试拒绝；完整RNG200回归、Pi 4B配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制板级一会话四核心API ELF通过，普通镜像无会话
入口，强制ELF带真实原始读取且`nm -u`为空。证据与反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-session-20261222-arm64`、
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-session-20261222-reverse`；
尚无boot调用、熵池记账、熵质量评估或密码学认证，原始`/dev/hwrng0`仍保持
既有读取后不自动关闭控制器的行为，`hardware_verified=false`。

Pi 4B RNG200播种随机设备回归（2026-12-22）：新增`test_chacha20_rng.c`，用
RFC 8439 ChaCha20 block官方向量与draft HChaCha20官方向量核对底层原语，
并验证全64字节两阶段种子派生、32字节组快速密钥擦除、分块/部分请求、
全零种子拒绝、清除后不可生成和非法参数不改输出。新增
`test_random_device.c`，用真实ChaCha20、受控RNG200会话和随机设备生命周期
组合VFS/锁桩，验证一次采集16字后RNG200控制恢复与原始会话关闭、确定性
96字节输出、`/dev/random`与`/dev/urandom`发布及回滚、只读/open计数/4096
字节上限、忙关闭、注册/卸载/初始化故障、mutex故障清密钥、初始化失败恢复
原控制以及recover_close不重放。11份反向控制全部编译成功并被测试拒绝；
完整RNG200回归、Pi 4B配置隔离、未启用boot的ARM64普通ELF/镜像/强制十API
ELF与显式boot ARM64镜像通过。普通非boot镜像无CSPRNG入口，强制ELF带完整
资源/会话/生成器/设备API且`nm -u`为空；boot镜像反汇编确认
`board_late_initialize`调用initialize→register→recover_close。启用
`RASPI4B_RNG200_RANDOM`时`arc4random_buf`对象含`getrandom`重定位。证据与
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-random-20261222-arm64`、
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng200-random-20261222-reverse`；
尚无真机播种/随机设备验收、熵质量估计、密码学认证、侧信道测量或长期
重复/掉电测试，`hardware_verified=false`。

Pi 4B 电源域显式会话回归（2026-12-22）：新增 test_session.c 并直接链接真实
fixture mailbox power provider 与 raspi_firmware_power_session.c，验证允许
域位图与不存在域拒绝、初始化只读快照、重复/复制会话拒绝、同态无写、SET
后 GET 严格核对、静默丢写/GET/SET 错误锁存 FAULT、外部状态漂移不被健康
set/close 覆盖、restore/close/recover_close 精确还原原状态及失败保留，以及
中断上下文拒绝。9 份反向控制全部编译成功并被测试拒绝；完整 power 回归、
Pi 4B 配置隔离及真实 BSP ARM64 库/普通 ELF/镜像/强制板级一加核心五 API
ELF 通过，普通镜像无电源域会话入口，强制 ELF nm -u 为空。证据位于
/media/luskyle/DATA/sinxos-evidence-archive/sinxos-power-session-20261222-arm64 和
/media/luskyle/DATA/sinxos-evidence-archive/sinxos-power-session-20261222-reverse；
尚无真机域切换、消费者静默、功耗测量、关键域保护或长期恢复验收，
hardware_verified=false。

UART2..5共享GIC153分发回归（2026-12-22）：新增`test_uart_irq.c`，直接
链接真实UART资源校验与共享分发器，以独占GIC模型验证DTB子集/disabled、
首次attach安装单handler、未覆盖实例禁止enable、按UART2..5顺序pending/
handle、多源分派、pending/handle异常屏蔽与恢复、quiesce和pending核验、
最后handler解除失败、close/recover_close以及中断上下文拒绝。8份反向控制均
编译成功并被断言拒绝；完整serial回归与Pi 4B配置隔离通过。真实BSP ARM64
配置启用`RASPI4B_UART_IRQ`后生成库、普通ELF/raw镜像及强制七API ELF，普通
镜像无入口、强制ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-irq-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-irq-20261222-reverse`。
分发器不含PL011 MMIO、IMSC编程、RX队列、板级handler或boot使能，尚无真实
GIC153中断和串口验收，hardware_verified=false。

CPRMAN固定父时钟租约回归（2026-12-22）：新增 test_cprman_lease.c，直接链接
真实 CPRMAN 核心，验证 VPU/PCM/错误参数、已使能/忙时钟拒绝、从常驻振荡器
配置固定父源、速率上界与12.12分频、第二租约/通用 enable/回调替换拒绝、
健康释放恢复完整 CTL/DIV、写入或启用故障即时回滚，以及未文档化控制漂移
保留租约与 FAULT。5份反向控制全部编译并被测试拒绝；完整 clock 回归、
ARM64 实际库/普通 ELF/镜像/强制二 API ELF通过，普通镜像无租约入口且强制
ELF nm -u 为空。证据与反向控制在
/media/luskyle/DATA/sinxos-evidence-archive/sinxos-cprman-lease-20261222-arm64 和
/media/luskyle/DATA/sinxos-evidence-archive/sinxos-cprman-lease-20261222-reverse；
尚无实际 PWM/外设平台适配器、接线或真机固定频率/波形验收，hardware_verified=false。

Pi 4B PWM CPRMAN 时钟适配器回归（2026-12-22）：新增 test_clock.c，用真实
CPRMAN 与 mock gate 验证参数/重复初始化、仅 PWM clock30、获取27MHz固定父源、
第二获取拒绝、平台释放恢复原CTL/DIV、释放失败保留 acquired/FAULT及修复后
重试。5份反向控制全部编译并被拒绝；完整 PWM 回归、Pi 4B配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制一API ELF通过，普通镜像无适配器入口且nm -u为空。
证据与反向控制位于
/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-clock-20261222-arm64 和
/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-clock-20261222-reverse；
尚无PWM控制器/pin/电源平台所有权、真实输出或示波器波形验收，hardware_verified=false。

Pi 4B 热保护状态记录回归（2026-12-22）：新增 test_guard.c，用worker/传感器桩
验证参数、重复初始化、传感器/worker初始化失败、配置映射、start/stop/recover/
uninitialize委托、告警/严重/故障转换计数、快照与无效对象拒绝。完整thermal
回归、Pi 4B配置隔离及真实BSP ARM64显式guard-boot镜像通过；未实现告警传输、
CPU降频、冷却执行器、boot默认开启或真机连续温升验收，hardware_verified=false。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-guard-20261222-arm64。

Pi 4B 热状态命令回归（2026-12-22）：新增 thermal_service 与 thermal_shell 的
主机模型，验证未启动guard时执行一次只读AVS采样、guard启动后只读快照且不再
访问硬件、warning/critical/fault计数与最后状态、模式输出、错误传播、参数拒绝。
完整thermal回归、Pi 4B配置隔离和含GUARD_BOOT+CLI的ARM64镜像通过，镜像含
thermal命令与service_start、nm -u为空；尚无真机thermal status、降温执行器、
长期温升验收，hardware_verified=false。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-cli-20261222-arm64。

Pi 4B PWM 板级设备组合回归（2026-12-22）：新增 test_device.c，用可控 BSP/
bus/clock 桩验证参数、写 pinctrl 升级、controller/资源/原 pin 读取顺序、完整
配置传递、clock 初始化失败、bus 失败保留与恢复、apply/restore/close 委托和
fault 后拒绝操作。完整 PWM 回归、Pi 4B 配置隔离及真实 BSP ARM64 普通 ELF/
镜像/强制五 API ELF通过，普通镜像无设备组合入口，强制 ELF nm -u 为空。证据
/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-device-20261222-arm64；
尚无真实 GPIO/power provider boot 路径或真机输出/波形验收，hardware_verified=false。

Pi 4B PWM board provider绑定回归（2026-12-22）：扩展test_device.c验证
initialize_board从raspi4b_clock取得CPRMAN、按实例绑定0xfe20c000/0xfe20c800
0x28窗口与有界MMIO回调，并进入真实设备组合；provider失败原样返回。完整PWM
回归、Pi 4B配置隔离及含Firmware+CPRMAN的ARM64普通ELF/镜像/强制board API
ELF通过，强制ELF含raspi4b_clock_cprman和device_initialize且nm -u为空；
尚无真实GPIO/power provider、boot/OS节点或真机波形，hardware_verified=false。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-board-20261222-arm64。

Pi 4B GPIO事件队列回归（2026-12-22）：扩展test_irq_board.c并链接真实
raspi4b_gpio_event.c，验证初始化/重复、watch权限与重复、bank0/1事件顺序、
pin/level/sequence、32项满队列丢弃计数、drain/status、逐pin unwatch/close、
路由保持和故障后关闭保留。完整GPIO回归、Pi 4B配置隔离及真实BSP ARM64库/
普通ELF/镜像/强制六API ELF通过，普通镜像无事件队列入口且强制ELF nm -u为空；
无OS事件节点、阻塞消费者或真机边沿验收，hardware_verified=false。
证据 /media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-event-20261222-arm64。

Pi 4B PWM控制会话与shell回归（2026-12-22）：新增 `test_session.c` 和
`test_shell.c`，分别链接真实`raspi4b_pwm_session.c`及可控设备桩、真实
`raspi4b_pwm_shell.c`及可控会话桩。覆盖参数/中断上下文、第二owner、初始
化瞬态与保留故障、单通道更新保留另一通道、周期/占空比/极性/idle/enable、
apply/restore/close故障隔离、显式recover_close、状态无硬件访问、严格十进制
与UINT32溢出、实例匹配、错误传播和正返回归一。10份反向控制均编译成功并被
断言拒绝；完整PWM回归与Pi 4B配置隔离通过。启用真实firmware+CPRMAN+PWM
设备链和CLI的ARM64构建生成真实库、普通ELF、raw镜像及保留六个session API
的强制ELF，强制ELF `nm -u`为空；启动只注册`pwm`命令，无自动open/apply。
证据 `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-session-20261222-arm64`，
反向控制 `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pwm-session-20261222-reverse`；
仍无DTB节点启用、GPIO/power provider真机核验、示波器/逻辑分析仪波形或
真机会话验收，hardware_verified=false。

Pi 4B I²C VPU范围与板级provider回归（2026-12-22）：新增
`test_vpu_clock.c`与`test_bsp_board.c`。前者直接链接真实只读VPU范围适配器，
覆盖初始化/重复、错误资源时钟、CPRMAN fault、未启用/空源/空父频、零/超界和
范围外rate、重复acquire、release重观测、漂移/读取故障保留、固定/上界范围传递。
后者连接真实VPU适配器并注入BSC资源、板级pinctrl、bus平台生命周期，覆盖
配置边界、资源/pinctrl/clock部分失败、bus保留后的recover、真实direct MMIO
边界、timer/relax/IRQ transition、状态只读、外部fault和正常/失败close。
11份反向控制均编译成功并被断言拒绝；完整I²C回归与Pi 4B配置隔离通过。
启用I2C_BOARD及真实firmware/CPRMAN/PWM配置的ARM64构建生成真实库、普通ELF、
raw镜像及保留六个I²C board/VPU API的强制ELF，强制ELF `nm -u`为空，普通
镜像不链接未使用的board入口。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-board-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-board-20261222-reverse`。
连续VPU范围仍为调用者契约，实际收发、电气/DEL、引脚接线/波形与真机SR均
未验收，hardware_verified=false。

Pi 4B SPI VPU范围与板级provider回归（2026-12-22）：新增`test_vpu_clock.c`与
`test_bsp_board.c`，直接链接真实只读SPI VPU适配器和板级组合。覆盖初始化/
重复、错误资源时钟、CPRMAN fault、无效源/父频、零/超界/范围外rate、重复
acquire、漂移/读取失败保留，五信号原状态、显式CS设备ID、fixed/ceiling选择、
MMIO边界、timer/relax、bus保留后的恢复、状态只读与外部fault关闭。12份反向
控制均编译成功并被断言拒绝；完整SPI回归和Pi 4B配置隔离通过。启用
SPI_BOARD及真实firmware/CPRMAN/PWM/I²C配置的ARM64构建生成真实库、普通ELF/
raw镜像及强制六SPI board/VPU API ELF，强制ELF `nm -u`为空，普通镜像无
未使用board入口。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-board-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-board-20261222-reverse`。
连续VPU范围仍由调用者负责，真实DTB/接线、外设时序、SCLK波形和真机收发
未验收，hardware_verified=false。

Pi 4B AUX SPI板级门控与显式时序契约回归（2026-12-22）：共享只读
`raspi4b_vpu_range_observe`现由I²C/normal SPI/AUX SPI使用，统一核对CPRMAN
clock20状态/源/父频/率与范围，不写寄存器也不建立lease。新增
`test_aux_bsp_board.c`直接链接真实VPU观测、AUX SPI board和AUX gate控制器，
覆盖资源gate/clock错配、真实AUX_ENABLES保留mini UART/SPI2位、fixed/ceiling、
MMIO边界、显式CS latch传递、timing负值/正值归一、bus保留、AUX位漂移与
外部修复、close失败和recover_close。2份共享VPU观测和10份board反向控制均
编译成功并被断言拒绝；完整I²C/SPI回归与Pi 4B配置隔离通过。启用
AUX_SPI_BOARD和共享gate/firmware/CPRMAN的真实ARM64构建生成库、普通ELF/
raw镜像及强制六AUX board/VPU API ELF，强制ELF `nm -u`为空，普通镜像无
board入口。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-board-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-board-20261222-reverse`。
连续VPU范围、真实外设select_timing电气时序、隐藏CS latch及真机接收器/
逻辑分析仪验收未完成，hardware_verified=false。

Pi 4B HDMI EDID只读回归（2026-12-22）：新增`test_edid.c`及真实
`raspberrypi_edid.c`/`raspi4b_edid.c`，使用可控firmware mailbox模型覆盖有效
1/3块、非零终止status、超长/缺失/额外扩展、坏header/checksum/manufacturer、
版本、短response、错误block回显、mailbox错误及失败不发布输出。mailbox
缓冲扩为256字节后，单/多tag、资源、OTP、firmware、power和video回归全部
通过。9份反向控制编译成功并被断言拒绝；Pi 4B配置隔离及真实BSP ARM64库/
普通ELF/raw镜像/强制两EDID API ELF通过，强制ELF `nm -u`为空，普通镜像无
未使用EDID入口。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-20261222-reverse`。
尚无真实显示器EDID/HPD/模式切换/物理像素验收，hardware_verified=false。

Pi 4B EDID shell回归（2026-12-22）：新增`test_edid_shell.c`与真实
`raspi4b_edid_shell.c`，验证status无硬件访问、read显式调用、成功摘要、
失败last_error传播和旧快照保留、无效参数/命令拒绝。7份反向控制均编译成功
并被断言拒绝；完整video回归与Pi 4B配置隔离通过。启用EDID_CLI的真实BSP
ARM64构建生成库、普通ELF/raw镜像和强制三符号ELF，普通镜像包含
`g_raspi4b_edid_command`及完整mailbox读链，强制ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-cli-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-edid-cli-20261222-reverse`。
尚无真机EDID命令执行、显示器检测或HDMI模式/像素验收，hardware_verified=false。

Pi 4B UART2..5资源校验回归（2026-12-22）：新增`test_uart_board.c`与
`uart-fixture.dts`，验证四个PL011实例精确MMIO、GIC153、CPRMAN clock19/20、
PrimeCell ID、legacy/generic ALT4引脚、反序排序、可选CTS/RTS、pull约束、
禁用节点、DMA属性、错误拓扑和pin/GPIO冲突。真实基础DTB四个UART仍因
disabled拒绝。11份反向控制均编译成功并被断言拒绝；完整serial回归与
Pi 4B配置隔离通过。真实BSP ARM64启用资源校验后生成库、普通ELF/raw镜像和
强制一API ELF，强制ELF `nm -u`为空，普通镜像无未使用资源入口。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-resources-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-resources-20261222-reverse`。
尚无实际clock/IRQ/pin provider、通用PL011收发、流控电气或真机验收，
hardware_verified=false。

PL011通用轮询核心回归（2026-12-22）：新增`test_pl011_uart.c`，以独立
PL011寄存器/FIFO/CTS/时间模型覆盖分频舍入及16位边界、初始化忙/中断/保留位
拒绝、8N1和流控配置、TX/RX/flush、CTS只约束发送、绝对期限以及已就绪但
过期、冻结/倒退时源读取预算、RX overrun/break/parity/framing整段清零、
MMIO和清理失败、停止时FIFO清空、外部漂移、恢复顺序、FAULT锁存/显式恢复、
注销及中断上下文拒绝。14份反向控制均编译成功并被断言拒绝；完整serial
回归和Pi 4B配置隔离通过。真实BSP ARM64配置启用`CONFIG_PL011_UART`后构建
真实库、普通ELF/raw镜像及保留十个API的强制ELF，普通镜像无PL011入口，
强制ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pl011-uart-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pl011-uart-20261222-reverse`。
核心尚未接入UART2..5的clock/IRQ/pin provider，无真实CTS/RTS电气、OS节点或
真机收发证据，hardware_verified=false。

UART2..5板级总线与时钟回归（2026-12-22）：新增`test_uart_bus.c`和
`test_uart_clock.c`，直接链接真实UART资源、PL011核心、总线组合和CPRMAN
时钟适配器。覆盖初始化顺序、两针/四针ALT4与pull、无CTS引脚拒绝流控、
数据前pin核对、核心MMIO/CTS故障、在线recover、pin漂移、pinctrl/platform
各阶段关闭失败及recover_close；时钟侧覆盖clock19固定租约、clock20前后
范围观测、预存租约拒绝、取得/释放回滚、漂移和失败状态保留。14份板级总线/
时钟反向控制均编译成功并被断言拒绝；完整serial回归与Pi 4B配置隔离通过。
真实BSP ARM64配置启用`RASPI4B_UART_BUS`与`RASPI4B_UART_CLOCK`后生成库、
普通ELF/raw镜像和强制十一API ELF，普通镜像无组合入口，强制ELF `nm -u`
为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-bus-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-bus-20261222-reverse`。
连续APB范围仍由调用者保证，尚无全局板级实例、共享GIC153 IRQ、OS节点、
真实CTS/RTS接线或真机收发，hardware_verified=false。

UART2..5真实provider板级回归（2026-12-22）：新增`test_uart_board_device.c`，
直接组合真实资源/总线/时钟/PL011核心，并以可控全局pinctrl、CPRMAN和MMIO
模型覆盖provider与映射拒绝、clock19部分取得回滚、pin apply/cleanup失败、
configure/收发/status、中断上下文、CTS超时后的核心recover、pin漂移、
clock释放失败和`initialize_board`。7份反向控制均编译成功并被断言拒绝；
完整serial回归与Pi 4B配置隔离通过。真实BSP ARM64配置启用
`RASPI4B_UART_BOARD`后生成库、普通ELF/raw镜像及强制十二板级API ELF，普通
镜像无入口，强制ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-board-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-board-20261222-reverse`。
仍无自动boot实例、共享GIC153消费、OS/termios、真实CTS/RTS电气或真机收发，
hardware_verified=false。

UART2..5共享RX IRQ回归（2026-12-22）：新增`test_uart_rx_irq.c`，以可控
PL011 RX FIFO/IMSC/MIS/ICR和GIC模型验证双UART覆盖顺序及已使能共享线上的
热挂接、255字节环、通知、坏字节/溢出、通知失败屏蔽、部分取得回滚、额外
IMSC位、IMSC全零和ICR RTIM静默、冻结/倒退时源以及错误/超时整段清缓冲。
9份RX IRQ与1份热挂接恢复反向控制均编译成功并被断言拒绝；完整serial回归
及Pi 4B配置隔离通过。真实BSP ARM64启用`RASPI4B_UART_RX_IRQ`后生成库、
普通ELF/raw镜像及强制六RX API ELF，普通镜像无入口、强制ELF `nm -u`为空。
证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-rx-irq-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-rx-irq-20261222-reverse`。
仍无自动boot实例、OS阻塞唤醒/节点、termios、TX IRQ/DMA、真实CTS/RTS接线
电气或真机GIC153中断/串口对端验收，hardware_verified=false。

PL011独占UART字符设备回归（2026-12-22）：新增`test_pl011_uart_dev.c`与
可控VFS/互斥/lower模型，覆盖路径与回调拒绝、独占open/access flags、显式
配置与状态、4096字节读写/flush、别名/回绕/位置边界、写/flush/配置故障
锁存、读超时和行错误可重试、EUCLEAN故障锁存、close重试恢复、注册/注销/
锁故障和中断上下文。11份反向控制均编译成功并被断言拒绝；完整serial回归
及Pi 4B配置隔离通过。真实BSP ARM64启用`PL011_UART_DEV`后生成库、普通ELF/
raw镜像及强制两设备API ELF，普通镜像无入口、强制ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-dev-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-dev-20261222-reverse`。
尚无板级lower适配、自动boot节点、termios/阻塞唤醒/poll/行编辑、DMA/TX IRQ
或真机节点收发验收，hardware_verified=false。

UART2..5共享UARTCLK租约回归（2026-12-22）：`test_uart_clock.c`新增双UART
消费者位、一次CPRMAN取得、重复取得拒绝、首个释放保留租约、附加消费者APB
失败、最后一个释放恢复及APB核对重试；`test_uart_board_device.c`验证板级
shared_clock指针、status和最后释放。10份反向控制均编译成功并被断言拒绝；
完整serial回归与Pi 4B配置隔离通过。真实BSP ARM64启用完整UART栈后生成库、
普通ELF/raw镜像及强制十三板级/时钟API ELF，普通镜像无入口、强制ELF
`nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-clock-shared-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-clock-shared-20261222-reverse`。
仍无多实例并发运行、共享IRQ整体故障恢复、自动boot或真机收发，
hardware_verified=false。

Pi 4B多实例UART管理回归（2026-12-22）：新增`test_uart_manager.c`，用可注入
board/RX/IRQ/VFS模型验证一个共享clock19与GIC153 owner、四槽部分可用、每个
启用UART的board→IMSC静默核对→覆盖→RX→字符节点顺序、configure/read/write/
flush/restore、启动失败回滚、共享与局部故障恢复、已打开流FAULT隔离、整组
关闭预检、清理失败重试和初始化失败回收。管理器、静默覆盖及设备恢复共22份
反向控制均编译成功并被断言拒绝；完整serial回归、Pi 4B配置隔离和UART QEMU
回归通过。真实BSP ARM64启用完整UART管理栈后生成库、普通ELF/raw镜像及强制
六API ELF，普通镜像无管理器入口，强制ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-20261222-reverse`。
尚无自动boot、termios、阻塞唤醒/poll/行规则、TX IRQ/DMA或真机GIC/串口
验收，hardware_verified=false。

Pi 4B UART启动注册回归（2026-12-22）：新增`test_uart_manager_boot.c`，以
管理器stub验证48 MHz/250..500 MHz固定启动契约、普通占用与重复启动、无保留
失败、保留失败自动recover_close、清理失败`-EUCLEAN`保留与显式重试、通知只
接受本owner、状态转发和关闭错误传播。7份boot反向控制编译成功并被断言拒绝。
完整serial回归与Pi 4B配置隔离通过；真实BSP ARM64启用boot后普通ELF包含
board init实际调用链，强制四boot API ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-boot-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-boot-20261222-reverse`。
boot默认关闭，当前真实DTB仍未启用UART2..5；无真实节点、GIC153或串口对端
验收，hardware_verified=false。

PL011独占设备poll就绪回归（2026-12-22）：扩展`test_pl011_uart_dev.c`和
`test_uart_manager.c`，验证已配置读写权限筛选、软件环就绪查询、立即通知、
IRQ安全`POLLIN/POLLERR`、未配置/FAULT错误、lower ready失败锁存、重复setup、
等待中close拒绝、teardown和必填回调；管理器验证共享故障拒绝、RX启动状态、
软件环就绪及通知回调失败传播。10份poll/ready反向控制编译后被断言拒绝；
完整serial和video回归通过。真实BSP ARM64完整UART栈生成库、普通ELF/raw镜像
及强制poll API ELF，普通ELF含`interface_poll`/`pl011_uart_dev_signal`/
`poll_notify`，强制ELF `nm -u`为空。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-poll-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-poll-20261222-reverse`。
仍无termios、阻塞read/write、行规则、TX IRQ/DMA或真机poll/串口验收，
hardware_verified=false。

PL011独占设备有界阻塞读回归（2026-12-22）：设备在空ready时释放互斥锁并使用
configured timeout等待信号量，RX信号仅提交一个唤醒；覆盖初始ready不等待、
`O_NONBLOCK`空读`EAGAIN`、真实等待唤醒、超时、EINTR、ready故障锁存、等待中
close拒绝、信号量初始化失败、错误通知、缓冲清零及管理器唤醒失败传播。12份
反向控制编译成功并被断言拒绝；完整serial回归通过，真实BSP ARM64完整UART栈
普通ELF包含`wait_readable`与`nxsem_tickwait`，强制API ELF `nm -u`为空。
证据`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-20261222-reverse`。
非空`O_NONBLOCK`、部分raw读、termios/VMIN/VTIME、阻塞写和真机验收仍未覆盖，
hardware_verified=false。

PL011 raw termios与RX flush回归（2026-12-22）：`pl011_uart_dev`增加
`TCGETS`/`TCSETS`/`TCSETSW`/`TCSETSF`/`TCFLSH`/`TCDRN`，仅接受8N1、CREAD/CLOCAL、
对称CRTSCTS或零流控、VMIN=1/VTIME=0和无行规则标志；默认termios为115200 8N1，
首次打开不触碰硬件，显式设置后才配置。自定义配置与termios共享恢复路径，
`TCSETSW`先drain、`TCSETSF`先discard/drain，`TCFLSH`按输入/输出/两者分发，
故障锁存及恢复、指针/重叠、非法格式、BOTHER映射和默认超时保留均有覆盖。

`PL011_RX`新增有界临界区flush，失败保留软件环；板级RX wrapper及管理器discard
路径检查启动、IRQ和故障状态。设备、RX、管理器和flush共15份反向控制编译后
被拒绝；完整serial回归和真实BSP ARM64完整UART栈通过，普通ELF含实际ioctl与
flush路径，强制ELF链接`tcgetattr`/`tcsetattr`/`tcdrain`/`tcflush`且`nm -u`为空。
证据`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-termios-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-termios-20261222-reverse`。
仍无行规则/信号/回显、可变VMIN/VTIME、5..7位/校验/停止位、独立输入输出速率、
软件流控、阻塞写或真机termios验收，hardware_verified=false。

PL011 raw部分读取与VMIN/VTIME回归（2026-12-22）：设备read改为逐字节消费和短读返回，覆盖VMIN阈值、VMIN=0/VTIME=0立即返回、VMIN=0/VTIME>0定时、首字节后字节间重新计时、O_NONBLOCK有数据短读、EINTR部分返回、外层timeout安全上限、VMIN>length、定时tick参数及termios回读。10份反向控制编译成功并被断言拒绝；完整serial回归和真实BSP ARM64普通ELF实际read_raw_locked/定时器路径、强制API ELF `nm -u`为空。证据`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-raw-read-20261222-arm64`，反向控制`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-raw-read-20261222-reverse`。阻塞写、行规则/信号/回显、校验/停止位、软件流控或真机验收仍未覆盖，hardware_verified=false。

PL011有界阻塞写与TX就绪回归（2026-12-22）：核心新增TX/CTS只读就绪和单字节
FIFO入口，保持背压`EAGAIN`不锁存；总线/板级包装核对pin并传播故障。独占设备
按字节写，忙时释放互斥锁作1-tick睡眠重试，配置timeout为外层边界；覆盖非阻塞
空写/短写、FIFO满与CTS、唤醒续写、超时部分返回、硬件错误FAULT、等待中关闭/
ioctl拒绝、TX背压poll及管理器故障传播。13份反向控制编译成功并被断言拒绝；
完整serial/video及真实BSP ARM64普通ELF实际实现路径/强制API ELF通过。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-write-20261222-arm64`，
反向控制`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-write-20261222-reverse`。
尚缺TX IRQ事件唤醒、DMA、行规则/信号/回显、校验/停止位、软件流控或真机验收，
hardware_verified=false。

PL011 TX IRQ事件唤醒回归（2026-12-22）：PL011_RX增加TXIM位掩码；BSP共享
GIC153同时处理RX/RT与按需TXIM，仅FIFO满时arm，事件先关闭TXIM再通知，CTS
或非满回退有界重试，quiesce清除两源。管理器桥接arm/cancel和TX通知，设备
`tx_signal`提交POLLOUT/write_wait，阻塞写从sleep-retry升级为FIFO事件唤醒。
14份反向控制编译成功并被断言拒绝；完整serial/video、真实BSP ARM64普通ELF
实际TX路径/强制API ELF通过。尚无真实GIC153 TX中断验收，CTS modem事件、
DMA、行规则/信号/回显、校验/停止位、软件流控仍未覆盖，hardware_verified=false。
证据`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-tx-irq-20261222-arm64`，
反向控制`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-tx-irq-20261222-reverse`。

PL011 CTS modem-status IRQ回归（2026-12-22）：PL011_RX新增仅切换CTSMIM的
掩码；共享handler接纳TXIM|CTSMIM并按需关闭两源、清ICR/核验MIS，quiesce与
cancel同样清理两源。RX adapter在FIFO满时优先TXIM，在流控开启且CTS低时清除
旧状态后arm CTSMIM；测试覆盖线程上下文、CTS边沿唤醒和mask保留。7份反向
控制编译成功并被断言拒绝；完整serial/video、真实BSP ARM64普通ELF实际CTS
路径/强制API ELF通过。尚无真实CTS/RTS接线电气或GIC153模数状态中断验收，
DMA、行规则/信号/回显、校验/停止位、软件流控仍未完成，hardware_verified=false。
证据`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cts-irq-20261222-arm64`，
反向控制`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cts-irq-20261222-reverse`。

PL011帧格式与termios映射回归（2026-12-22）：核心新增格式配置，覆盖5N1、
6E1、7O2、8E2+stick的精确LCR及非法宽度/odd/stick拒绝；总线/板级/管理器透传
格式，自定义配置保持8N1。设备termios接受CS5..CS8、PARENB/PARODD/CSTOPB，
拒绝独立PARODD/CREAD或CLOCAL缺失/未知标志，并验证TCGETS回读和自定义配置
重置。10份反向控制编译后被断言拒绝；完整serial/video、真实BSP ARM64普通ELF
实际格式路径/强制API ELF通过。尚无真机帧格式/break/CMSPAR termios或对端验收，
hardware_verified=false。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-framing-20261222-arm64`，
反向控制`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-framing-20261222-reverse`。

PL011 break控制回归（2026-12-22）：核心set_break写/读回LCR.BRK，break期间拒绝
TX写与flush，停止/恢复强制清BRK并验证MMIO失败恢复；设备实现TIOCSBRK/
TIOCCBRK和TCSBRK/TCSBRKP，0→400ms、正值ms、最大60s，先drain再释放锁定时，
write_waiter阻止close/重配，结束必清break。11份反向控制编译成功并被断言
拒绝；完整serial/video、真实BSP ARM64普通ELF break路径/强制tcsendbreak ELF
通过。尚无真实接线/对端break时长验收，远端break仍报行错误，hardware_verified=false。
证据`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-break-20261222-arm64`，
反向控制`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-break-20261222-reverse`。

PL011 modem状态与手动RTS回归（2026-12-22）：`test_pl011_uart.c`、
`test_uart_bus.c`、`test_uart_board_device.c`、`test_pl011_uart_dev.c`与
`test_uart_manager.c`新增CTS高低读取、自动流控隐藏RTS、手动RTS置位/清除/
幂等、寄存器漂移、写读回与清理失败、pin租约、两针ENOTSUP、TIOCMGET及
TIOCMSET/BIC/BIS、非法modem位、参数回绕/重叠、未配置/FAULT和错误锁存。
设备只在四针路线桥接，接受RTS以外的modem控制位返回ENOTSUP，ENOTSUP/
EBUSY不锁存而硬件错误锁存；管理器`g_bridge_ops`实际注册两个回调并传播
板级/IRQ故障。30份反向控制编译成功并被断言拒绝；完整serial/video、Pi 4B
配置隔离及真实BSP ARM64普通ELF调用链/强制modem API ELF（两者`nm -u`为空）
通过。尚无真实CTS/RTS接线电平/波形或对端握手验收，DTR/DSR/DCD/RI、软件
流控、canonical/DMA及实际启用UART2..5的DTB仍未完成，`hardware_verified=false`。
证据`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-20261222-arm64`，
反向控制`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-20261222-reverse`。

Pi 4B I²C节点与late-init注册回归（2026-12-22）：扩展
`test_bsp_device.c` 并新增 `test_i2c_boot.c`。node覆盖注册前board ready门槛、
注册失败回滚与二次清理保留、忙打开不触碰板级、健康close先注销后关board、
外部board故障下recover_close仍先注销、恢复失败保留以及状态/正返回归一；
boot以BSC0..6桩验证disabled跳过、固定250..500MHz父源契约、部分失败逆序
回滚、每节点按board状态选择close或recover_close、清理失败保留mask/fault、
正返回归一和状态失败时仍按节点fault选择恢复。7份node与12份boot反向实现
均编译成功并被断言拒绝；完整 `tests/i2c/run_tests.sh` 和
`tests/test_rpi4b_build_config.sh` 通过，后者拒绝node/boot缺依赖、缺固件、
非flat、QEMU与SMP组合，并确认无关构建不启用新项。启用
`CONFIG_I2C_DRIVER`、`CONFIG_RASPI4B_I2C_NODE`、`CONFIG_RASPI4B_I2C_BOOT`
的真实BSP ARM64构建生成库、普通ELF/raw镜像和强制十API ELF；
`board_late_initialize`反汇编及map确认实际调用`raspi4b_i2c_boot_start`并
链接node/board路径，普通及强制ELF `nm -u`均为空；关闭node/boot的基线
镜像未编译或包含入口。普通ELF SHA-256
`8fff029eacddc432e7803f444a1fb8a754d28e3194d30eec02bd428dd0360d2a`，raw镜像
`754b5c2aab93944a450ff0cd1d6c52a4a2c33c5acef404d9785ef306790e9b20`，强制ELF
`5f954b1830b3c5b7eaf3a41de84937a680fcc0c5bd57f51a749ee1279ecc936d`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-node-boot-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-node-boot-20261222-reverse`。
参考SD-root DTB的`i2c0mux`及BSC节点全为disabled，故尚无真实节点发布、
持续父源/接线/电气或指定外设收发验收；`hardware_verified=false`，全部20类
硬件目标仍未完成。

I²C `i2c0mux`显式通道回归（2026-12-22）：扩展`tests/i2c/fixture.dts`和
`test_board.c`，覆盖mux/父BSC0/子通道disabled、精确两状态名、唯一reg0/1、
正确i2c-parent与cells、两套pin group结构、GPIO44/45 ALT5路线、额外状态、
缺子节点、双通道选择、直接BSC0与mux并存冲突、仅检查所选通道冲突以及
输出不变；资源用例由57增至79。`test_bsp_board.c`验证muxed配置校验、两
通道资源传递、原pin读取和状态muxed；`test_bsp_device.c`验证mux channel0/1
发布`/dev/i2c0`、字段保持、回滚和恢复。18份反向控制（10 mux资源、4 board、
4 node/生命周期相关）全部编译成功并被断言拒绝；完整I²C回归和配置隔离
通过。启用现有I²C节点/启动组合的BSP ARM64构建包含
`raspi4b_i2c0mux_resources`、`raspi4b_i2c_board_initialize_mux`和
`raspi4b_i2c_node_initialize_mux`，普通及强制三mux API ELF的`nm -u`均为空。
普通ELF SHA-256
`e4274dc49efa490509c93c98d32998142d9339cabf302d414a020ccad393fa4f`，raw镜像
`4627b5d04c49b751cff89e191c8dddc4444d7e8ddd213ef12a1c97af642caf18`，强制ELF
`9422d9dacb2c9a90c1756d6d74f95285b6b947a2d47aa165a48c420e5494004b`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c0mux-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c0mux-20261222-reverse`。
参考DTB的mux仍disabled，且未按别名/电平猜通道，不自动boot；尚无真实
overlay、两路硬件切换或指定外设收发验收，`hardware_verified=false`。

SPI字符设备上层回归（2026-12-22）：新增`test_spi_dev.c`直接链接真实
`drivers/spi/spi_dev.c`和错误返回型`spi_master_s`桩，在
`SPI_DELAY_CONTROL/HWFEATURES/CMDDATA`关闭与开启两个ABI下覆盖
`/dev/spi0..99`路径、重复master/path、分配/mutex/VFS注册失败、打开
引用和忙注销、1..16段与65535字节累计边界、mode/nbits/频率、末尾CS、
delay/命令/硬件属性、指针回绕、TX/RX覆盖描述符、正返回归一、负错误
传播、两线程真实串行化、打开/关闭/unlock故障隔离、迟到open和VFS失败
quarantine。18份反向控制全部编译成功并被断言拒绝；完整SPI套件、Pi 4B
配置隔离及启用`SPI_DRIVER`的真实BSP ARM64构建通过。普通镜像不链接
`spi_register`/`spi_unregister`且`nm -u`为空，强制二API ELF两符号均存在
且`nm -u`为空；`compile_commands.json`确认`spi_dev.c`只编译一次。仍无
BSP节点/boot调用或真实SPI传输，`hardware_verified=false`，全部20类硬件
目标仍未完成。

GPIO字符上层回归（2026-12-22）：新增`test_gpio_dev.c`直接链接真实
`drivers/gpio/gpio_dev.c`和可控`gpio_dev_s`回调，覆盖数字/by-name路径、
重复设备/路径、分配/mutex/VFS注册失败、打开引用与忙注销、读写/pintype/
setpintype、输入写拒绝、参数与pin类型边界、下层正负返回、mutex故障、
迟到open、unregister重试与VFS quarantine。17份反向控制全部编译成功并被
断言拒绝；完整GPIO回归、Pi 4B配置隔离及启用`DEV_GPIO`的真实BSP ARM64
构建通过。普通镜像不链接GPIO字符入口且`nm -u`为空，强制四注册/注销API
ELF的`nm -u`为空；`compile_commands.json`确认`gpio_dev.c`只编译一次。
普通ELF SHA-256
`94285264f0b285af01e13e80c2bba3ac5ff8074d6e92e6040de4574616da4c19`，raw镜像
`1b0b5afee95c310d457e1228932aaf93815922e80e28678de7eacf3654665dd8`，强制ELF
`f6ae8f1407a59bd1c0fb1028b043f5e7ac9a646e8e6e26d3f5122817ebabf855`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dev-gpio-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-dev-gpio-20261222-reverse`。
尚无Pi 4B pin申领/恢复节点、真实GPIO输出或中断信号验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

Pi 4B HVS资源回归（2026-12-23）：`test_raspi4b_hvs_resources.c`用libfdt构造
29个场景，核对active HVS的翻译后`0xfe400000/0x8000`窗口、唯一firmware
clock provider与id4、IRQ129高电平、无`clock-names`/`power-domains`，并确认
disabled节点不被选择性验证或启用；当前基础运行时DTB也被实际解析并报告
present/inactive。9份源码反向控制全部被拒绝；完整video回归、`--hvs` Clean
ARM64 846步镜像和强制7 API ELF通过，默认/普通镜像无自动入口。尚无HVS
MMIO/clock会话、PixelValve、IRQ或真机像素，`hardware_verified=false`。



SPI显式shell测试：新增`test_spi_shell.c`直接链接真实`raspi4b_spi_shell.c`
和可控字符文件/状态桩，覆盖已注册normal总线选择、CS/模式/频率边界、
1..32字节帧、读/写/交换缓冲方向、单次ioctl、错误保留及关闭；8份编译成功的
反向实现均被断言拒绝。

Pi 4B SPI节点与late-init注册回归（2026-12-22）：新增`test_spi_node.c`，
直接链接真实`spi_dev.c`、`raspi4b_spi_node.c`与可控board/bus桩，覆盖
normal总线0/3/4/5/6及SPI2拒绝、250..500MHz范围、稳定设备ID
`SPIDEV_USER((bus<<1)|cs)`、board ready后才注册、忙打开、先注销后关闭、
注册回滚、二次清理保留、restore失败保留、外部board故障恢复和字符ioctl
向bus传输委托。新增`test_spi_boot.c`覆盖六条normal总线枚举、明确跳过
SPI2、disabled跳过、部分失败逆序回滚、混合健康/故障清理、关闭错误保留、
正返回归一和node_status失败时按node fault恢复。10份node与13份boot反向
实现均编译成功并被断言拒绝；完整SPI回归和Pi 4B配置隔离通过，配置测试
拒绝node缺board/driver及boot缺node/firmware/非flat/QEMU/SMP，且无关构建
不启用新项。启用`RASPI4B_SPI_NODE`与`RASPI4B_SPI_BOOT`的真实BSP ARM64
构建生成普通ELF/raw镜像和强制十API ELF；反汇编与map确认
`board_late_initialize → raspi4b_spi_boot_start → node → board → spi_register`，
普通及强制ELF的`nm -u`均为空；关闭node/boot的基线未编译或包含入口。
普通ELF SHA-256
`e946ecadced2a53086fee25fb6780478b54d25f10ce84983bc2d4cbeac6897e2`，raw镜像
`bf2ba8d75f3dd1ffcc6c98b698b27f3c2f318f853e742721f08a528dfda9b59b`，强制ELF
`76ca1a40e80333e640c3b322a960a4469ca1aed827cfd2ee4db45aa521f78b2f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-node-boot-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-node-boot-20261222-reverse`。
参考SD-root DTB的七个SPI节点全为disabled，故没有真实节点发布或指定外设
收发证据；`hardware_verified=false`，全部20类硬件目标仍未完成。

Pi 4B AUX SPI节点与序列适配回归（2026-12-22）：新增
`test_aux_spi_node.c`，直接链接真实`spi_dev.c`、`raspi4b_aux_spi_node.c`
和可控AUX board/bus桩，在可选SPI字段ABI关闭/开启两种配置下验证显式
VPU/latch/timing契约、仅bus1和已启用CS设备ID、mode0/2与频率限制、
1..16段拆分、首个MMIO前全量TX快照、按deselect拆连续GPIO-CS组、成功
生成RX、错误仅回填完整RX前缀、100ms总期限、时钟倒退、分配失败、忙打开、
注册回滚、二次清理保留、外部故障恢复和状态查询。20份反向控制全部编译
成功并被断言拒绝；完整SPI回归和Pi 4B配置隔离通过。启用AUX节点配置的
BSP ARM64构建把节点编译进库一次，普通镜像无自动boot/调用者所以不链接
节点入口且`nm -u`为空；强制保留节点四API的ELF包含节点、AUX bus transfer
和`spi_register`，且`nm -u`为空。普通ELF SHA-256
`5f2aa7d52303209b5ae76a8d9c932bf0180aab2b1c881d8bd535efea8d14ca0d`，raw镜像
`1a3d556fe988280da6cefeed1cbede2c0da0aa1ffdff5b4d20b86e3cb8a8d975`，强制ELF
`a16200602a112648bcc14010850e2019df06e3d07fd51c736f36efb6be175b7f`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-node-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-node-20261222-reverse`。
参考DTB的AUX SPI节点为disabled，且未提供实际latch/timing授权或GPIO-CS
外设，故没有真实节点/波形验收；`hardware_verified=false`，全部20类硬件
目标仍未完成。

Pi 4B GPIO pin节点回归（2026-12-22）：新增`test_gpio_node.c`，直接链接
真实`gpio_dev.c`、`raspi4b_gpio_node.c`及可控pinctrl/lease模型，覆盖
GPIO2..27、INPUT浮空/上拉/下拉、OUTPUT推挽读写、输入输出切换、原输出
latch未知拒绝、ALT/开漏/中断类型拒绝、每次读写前lease复核、外部漂移FAULT、
关闭先注销再restore/release，以及初始化apply/register失败、restore/release
失败保留和recover_close重试。18份反向控制全部编译成功并被断言拒绝；完整
GPIO回归与Pi 4B配置隔离通过。启用`RASPI4B_GPIO_NODE`的BSP ARM64构建
把节点编译进库一次，普通镜像不自动导出pin且`nm -u`为空；强制四节点API
ELF同时链接真实`gpio_dev`、GPIO node与pinctrl acquire/release，且`nm -u`
为空。普通ELF SHA-256
`5f94195d1dbd15ee3fa146c31cd2275f1c33ab428bb8b9c191b0fb9690a21605`，raw镜像
`f0eef624a9b7cca36aef4aa9778cb635c4359aeae7447399d08d485ebafa21e3`，强制ELF
`7a7f242fabcee0347f12241a444545ea529573cbbb8e13a5dce91f23b603cfca`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-raspi4b-gpio-node-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-raspi4b-gpio-node-20261222-reverse`。
尚无真实排针接线/电平测量、开漏/中断类型、信号投递或长期并发验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

GPIO中断信号与节点IRQ组合回归（2026-12-22）：`test_gpio_dev.c`分别以
`CONFIG_DEV_GPIO_NSIGNALS`未定义和4槽编译，覆盖1..63信号校验、PID独立槽、
同PID更新、满槽ENOSPC、首槽attach/enable、末槽disable/detach、最后句柄
关闭清理、注册期间拒绝改动pin type、`SI_QUEUE`与pin值、attach/enable/
disable/detach失败及FAULT保留；0槽配置继续验证REGISTER/UNREGISTER返回
ENOTSUP。`test_gpio_node.c`以无IRQ路由和`CONFIG_RASPI4B_GPIO_NODE_IRQ`
两种配置链接真实`gpio_dev.c`与节点，覆盖owner健康/控制器匹配、上升/
下降/双边沿映射、lease漂移、真实信号注册经节点到IRQ路由的完整桥接、
错误回调FAULT及关闭撤销。39份反向控制全部编译成功并被断言拒绝；完整
GPIO回归、Pi 4B配置隔离及启用IRQ链路的真实BSP ARM64构建通过，普通镜像
无自动入口，强制23符号API ELF包含真实信号与IRQ路由调用链，两ELF均
`nm -u`为空。尚无真实排针/GIC145/146边沿或任务信号实机投递，
`hardware_verified=false`。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-signal-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-signal-20261222-reverse`。

GPIO IRQ板级绑定回归（2026-12-22）：新增`test_gpio_irq_board_bind.c`，用可控
当前FDT、BSP GPIO provider和有界MMIO桩验证`raspi4b_gpio_irq_initialize_board`：
拒绝空/已有owner，首次按需调用GPIO初始化并核对错误传播，已有provider时
不重复初始化，拒绝缺失provider/MMIO错误，完整传递FDT/GPIO基址与长度/IO
回调并传播IRQ初始化错误。13份反向控制编译成功并被断言拒绝；完整GPIO
回归及启用GPIO IRQ链路的真实BSP ARM64构建通过，普通镜像无新增入口，
强制16符号API ELF保留FDT→GPIO provider→MMIO→IRQ owner→GPIO节点链路，
两ELF的`nm -u`为空，编译记录896个唯一源文件。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-bind-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-irq-board-bind-20261222-reverse`。

GPIO显式shell会话回归（2026-12-22）：新增`test_gpio_shell.c`及
`RASPI4B_GPIO_CLI`，以启用和关闭`RASPI4B_GPIO_NODE_IRQ`两种编译验证
`gpio status|open|close|recover`、GPIO2..27边界、float/up/down/output-low/
output-high/rising/falling/both模式映射、output必须latch断言、可选latch值、
重复打开、只读状态、IRQ路由先建后节点、节点失败时路由回滚/保留、cleanup
故障以及先节点后路由的close/recover重试。23份反向控制全部编译成功并被
断言拒绝；完整GPIO回归及Pi 4B配置隔离通过。真实BSP ARM64普通ELF实际
注册`g_raspi4b_gpio_command`并包含节点/IRQ链，强制19符号API ELF与普通
ELF的`nm -u`均为空，编译记录897个唯一源文件。尚无真实排针接线、GIC边沿
或任务信号实机投递，`hardware_verified=false`。证据
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-20261222-arm64`，
反向控制
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-cli-20261222-reverse`。

PL011 modem变化等待与计数回归（2026-12-22）：`test_pl011_rx.c`增加临界区
计数快照、四类DR错误、软件环溢出和flush不擦计数的模型断言；
`test_uart_rx_irq.c`覆盖四针路线校验、未启动/中断上下文、重复arm、CTS
采样到开CTSMIM窗口内翻转、TX与modem共享掩码、双向独立disarm、CTS事件
分别通知、停止清理、错误分类、跨启停累计及通知失败后的owner恢复；
`test_pl011_uart_dev.c`覆盖`TIOCMIWAIT`位掩码、配置超时、EINTR、arm即时
变化、超时瞬间变化、信号量无等待者不投递、TX与modem等待者关闭/ioctl隔离、
取消失败、计数饱和和`TIOCGICOUNT`的Linux兼容布局；`test_uart_manager.c`覆盖
四个新bridge回调及故障传播。34份反向控制全部编译成功并由断言拒绝；完整
serial/video回归和Pi 4B配置隔离通过。真实BSP ARM64普通镜像与强制6个新API
ELF均无未解析符号，普通镜像保留CTS共享处理、通知与设备ioctl路径。
尚无真实四针接线、GIC153 CTS边沿、快速多翻转或长时间并发等待验收，
`hardware_verified=false`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-wait-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-wait-20261222-reverse`。

固件时钟实测与改频回归（2026-12-22）：`test_firmware_clock.c`新增34组模型，
覆盖`GET_CLOCK_MEASURED`标签、ID/长度/零值/超时，以及`SET_CLOCK_RATE`前五查询
范围检查、钳制成功、上下界、七步各自超时/短响应/错ID/零值、SET回显与GET
不一致和GET越界，核对所有失败不改输出。`test_board.c`核对板级包装器的未
初始化、CPRMAN FAULT、实测查询及SET确认路径。16份反向控制全部编译成功并
由断言拒绝；完整clock回归、配置隔离和ARM64构建通过。普通ELF保留函数
符号但没有boot/selftest/observe改频调用，强制四个新API ELF与普通ELF的
`nm -u`均为空。尚无真实固件改频、热保护钳制或共享时钟并发验收，
`hardware_verified=false`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-firmware-clock-set-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-firmware-clock-set-20261222-reverse`。

固件时钟会话与CPU频率执行器回归（2026-12-22）：新增
`test_firmware_clock_session.c`，直接链接真实固件时钟驱动和受控mailbox模型，
覆盖单clock ID所有权、范围/当前频率准入、原频率保存、成功与固件钳制、
写入/确认/范围故障锁存、健康release、FAULT recover_close、恢复后重新取得、
中断与忙状态；`test_cpu_frequency.c`链接真实CPU频率模块，覆盖四档映射、
安全钳制、warning/critical不得高于目标、original必须精确、危险钳制FAULT、
stop恢复失败与会话/控制器不同恢复路径。18份反向控制全部编译成功并由断言
拒绝；完整clock回归、配置隔离及启用新Kconfig的ARM64构建通过，普通ELF无
自动CPU改频调用，强制15个新API ELF与普通ELF的`nm -u`均为空。尚无真实CPU
改频、电压/功耗、热保护联调或长期测试，`hardware_verified=false`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-cpu-frequency-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-cpu-frequency-20261222-reverse`。

热保护到CPU频率适配回归（2026-12-22）：`test_guard.c`新增可选action回调，
验证只在entered normal/warning/critical/fault触发、采样/等待不触发、动作错误
累计与last_action_error可见；`test_thermal_frequency.c`验证normal→normal、
warning→warning、critical/fault→critical、非转换动作不改频以及CPU执行错误
原样传播。9份反向控制全部编译成功并由断言拒绝；完整thermal回归、配置
隔离和启用组合的ARM64构建通过，编入909个唯一源文件，普通ELF无自动guard/
CPU改频调用，普通与强制API ELF均无未解析符号；尚无
真实升温降频、电压/功耗或长期稳定性验收，`hardware_verified=false`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-frequency-20261222-arm64`。

热频率组合策略回归：新增`test_thermal_frequency_policy.c`，用可控CPU/guard桩
核对initialize无硬件访问、start先CPU后guard、stop先guard后CPU、guard启动
失败回滚、回滚失败保留FAULT、CPU动作FAULT与worker FAILED两种恢复路径及
guard→CPU注销顺序。启用`RASPI4B_THERMAL_FREQUENCY_BOOT`的普通ARM64镜像
实际包含boardinit→组合策略→guard/CPU调用链，编入909个唯一源文件，普通与
强制API ELF无未解析符号；新增11份反向控制全部编译成功并由断言拒绝。
尚无真实升温降频、电压/功耗或长期验收，`hardware_verified=false`。

四核 spin-table 与 SMP 回归（2026-12-22）：`tests/smp/run_tests.sh`直接编译
真实`qemu_raspi4b_smp.c`，验证运行时 DTB 对应的 CPU1..3 槽位
`0xe0/0xe8/0xf0`，并覆盖 CPU0、CPU4、配置边界、空指针、未对齐和地址溢出；
错误调用不改槽位，零偏移/放宽配置边界的源码突变均编译成功后由断言拒绝。

启用 `RASPI4B_SMP_SELFTEST` 的 ARM64 QEMU 镜像让四个任务绑核并在屏障会合，
每核执行 20 ms 休眠后返回，在同一个 `spin_lock_irqsave` 上完成 80,000 次
增量，再由 `nxsched_smp_call` 向四核各投递一次 GIC SGI。输出
`SMPTEST PASS cpus=0x0000000f arrived=4 counter=80000 iterations=20000 ipi_calls=4 ipi_mask=0x0000000f error=0`；
`tests/test_rpi4b_smp.sh` 执行软件重启并再次核对同一输出、两次 shell 就绪
和两次 `uptime`。正常四核 QEMU shell 冒烟、真机配置 ARM64 链接和默认单核
QEMU 冒烟也通过；证据构建编入 847 个唯一源文件，QEMU/真机配置 ELF 均无
未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-qemu-smp-20261222-arm64`。
尚无树莓派 4B 真机四核启动、真实固件释放、缓存一致性/GIC/定时器压力或
保护模式验收，`hardware_verified=false`。

ARM PMUv3 计数回归（2026-12-22）：`tests/pmu/test_armv8_pmu.c`直接链接
真实`drivers/perf/armv8_pmu.c`，用可控寄存器模型覆盖未初始化/参数/状态错误、
跨 CPU 使用、探测版本和字段、启动前后寄存器保存、周期读取、停止恢复、
`PMCEID` 事件准入、单事件与最多31个槽位分组、`PMINTENSET/PMINTENCLR`
整组武装确认、有限重装及重复溢出、只清命中溢出位、硬件挂起/累计观察/中断
次数分离、`PMOVSCLR/PMOVSSET`恢复、启动写失败回滚、回滚持续失败、读取/
中断/停止故障后的 FAULT 与同核显式恢复、失败不发布输出以及边界版本。
`test_raspi4b_pmu_irq.c`测试 Pi 4B适配器的独占attach、GIC启用顺序、立即
到达的中断、有限重装、虚假/读写失败屏蔽、停止前掩码、SMP affinity、
detach和recover_close；单核与SMP两种编译均通过。
`test_raspi4b_pmu.c`以 DTB 夹具和实际 Pi 4B DTB 验证`/arm-pmu`节点、
Cortex-A72/PMUv3 compatible、四个中断、四 CPU affinity与禁止MMIO `reg`，
并拒绝对应字段的逐项破坏。丢失PMCR/周期/事件/分组计数、丢失PMINTEN或
溢出恢复、错误`PMCEID1`映射、过宽清除、漏记中断溢出、故障时漏屏蔽GIC、
过晚武装owner、遗漏SMP路由恢复、丢失重装值/重装使能/重装上限/中断计数、
适配器漏传重装参数及DTB中断检查共十八份源码突变均编译成功并由断言拒绝。

`--qemu --pmu-test`在单核QEMU输出`cpus=0x00000001 started=0x00000001
configured=1`和正周期/单事件/分组计数，每核完成两次溢出中断：
`overflows=1 group_cpus=1 interrupt_overflows=1 interrupt_dispatches=2
gic_injected=2 error=0`；`--qemu --smp --pmu-test`对应四核掩码
`0x0000000f`、`interrupt_dispatches=8 gic_injected=8`。
QEMU的BCM2838模型把PMU线接各核PPI7，而Pi 4B DTB是SPI48–51，所以
`gic_injected`明确表示：先确认PMU计数实际溢出，再由QEMU分支触发对应SPI
pending；这验证GIC路由、处理器、确认和恢复，不验证QEMU中不存在的直连
PMU线。真机配置不编译注入分支并等待真实溢出中断。重装次数由会话语义限定，
当前不提供无限采样、过滤器、EL0或OS perf接口；QEMU报告PMUv1，不能据此
断言A72真机几何和长期行为。真机配置`--pmu-test` ARM64构建/链接通过；
证据构建编入851个唯一源文件，两个ELF的`nm -u`均为空，归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pmu-rearm-20261222-arm64`；
真机验收仍待完成，`hardware_verified=false`。

BCM2711 V3D 只读识别回归（2026-12-22）：
`tests/gpu/test_bcm2711_v3d.c`直接链接实际身份驱动，以可控`read32`后端
覆盖空参数/未对齐/相同窗口、七次读取逐项故障、技术版本、单核、MMU、全1
身份及失败不发布；`test_raspi4b_v3d.c`覆盖电源域不存在/关闭/错误、时钟
关闭/错误、读取后状态漂移和输出不发布；`test_raspi4b_v3d_resources.c`
使用DTB夹具以及当前Pi 4B DTB，核对 `/v3dbus/v3d@7ec04000` 的父总线、
reg-names、ranges转换后的 `0xfec00000`/`0xfec04000` 窗口、GIC IRQ106、
CPRMAN clock5、PM domain1/reset0，并逐项破坏字段。原厂DTB的disabled节点
预期返回 `-ENODEV`。六份源码突变（接受错误版本、忽略核/MMU拒绝、跳过
电源复核、跳过时钟复核、接受disabled节点、忽略specifier cell）均编译
成功并由断言拒绝。

`--v3d` 只使用真机配置，`--qemu --v3d` 和 `--qemu --v3d-test` 被脚本拒绝；
默认/QEMU镜像不编入V3D对象或字符串。`--v3d-test --evidence`编入854个唯一
源文件，ELF/raw SHA-256分别为
`c0b698b3ad60f948c0a118aeb6fa1f467b0275774957a51afe97b729832077d6` 与
`697b687e51aad99afbf6fd6f8b093354be9fee454e767cfc6b75c397cf3efffc`，
ELF的 `nm -u` 为空；反汇编确认实际读取最终只调用 `getreg32`，不存在MMIO
写路径。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-probe-20261222-arm64`。
尚无真机V3D读取、reset/MMU/IRQ/作业提交或渲染验收，`hardware_verified=false`。

BCM2711 V3D 复位/ASB 回归（2026-12-22）：
`tests/gpu/test_bcm2711_v3d_reset.c`直接链接实际控制器，以可控 MMIO 和
power/clock 后端覆盖参数/窗口、ASB bridge ID、power/clock 不存在/关闭/错误、
初始化读取前后漂移、reset/restore 写入顺序、password、写入回读、延迟 ACK、
1000 次超时、六次写入逐项失败、静默写、健康寄存器漂移、中断上下文拒绝、
原状态安全恢复和 FAULT 的 recover_close；六份源码突变（跳过桥 ID、漏 ASB
password、忽略 ACK、跳过 reset 断言、漏最终电源复核、漏健康漂移检查）均
编译成功并由断言拒绝。`--v3d-reset-test`只接受真机配置，`--qemu`组合拒绝；
默认/QEMU镜像不含控制器符号或 `V3DRESETTEST` 字符串。evidence镜像编入856个
唯一源文件，ELF/raw SHA-256分别为
`a420cfd3bfb53d7d6c5745cb40f52d6b7ff123af6b268b96f1262d060802b4d2` 与
`857c05d3ef26c9f4b223e51404def71b313a87d37c32eaa73bcafddc88c47f0e`，
三个ELF的 `nm -u` 均为空；反汇编核对默认镜像无V3D写入口，显式镜像的写回调
仅允许 `0xfe10010c`、`0xfec11008` 与 `0xfec1100c`。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-reset-20261222-arm64`。
尚无显式overlay下的真机ASB/reset、时序、电源/时钟漂移或恢复验收，
`hardware_verified=false`。

BCM2711 V3D 显式设备事务回归（2026-12-22）：
`tests/gpu/test_bcm2711_v3d_device.c`以可控 power/clock/reset/identity 回调
组合真实设备状态机，覆盖空回调、busy、power不存在/错误、clock关闭/错误、
原始域关闭时按需上电和原域开启不额外写、reset/ASB失败、身份失败、电源或
时钟读写后漂移、静默无效果、健康恢复、FAULT恢复（包含掉电域重上电）、
中断上下文拒绝及 reset→电源恢复顺序。六份源码突变（跳过按需上电、跳过
电源恢复、漏最终状态复核、跳过 reset 恢复、忽略恢复时掉电、忽略身份错误）
均编译成功并由断言拒绝。`--v3d-session-test` 只接受真机配置，`--qemu` 组合
被拒绝；默认/QEMU镜像不含设备事务符号或 `V3DSESSIONTEST` 字符串。evidence
镜像编入858个唯一源文件，ELF/raw SHA-256分别为
`18db25a057eb81f9ced2c34083fb9320c531d5108aea3f5c383ec9c6d6fee4ca` 与
`811deef8a73a3eaa13a7afabba9c4acd11a5e8a94c402e14a5657fec2523b1e5`，
三个ELF的 `nm -u` 均为空。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-session-20261222-arm64`。
尚无显式overlay下的真机domain1上电、clock所有权、reset时序或恢复验收，
`hardware_verified=false`。

固件时钟状态与 V3D clock5 回归（2026-12-22）：
`tests/clock/test_firmware_clock_state.c`直接链接真实固件时钟驱动和受控
mailbox，核对 GET_CLOCK_STATE 不存在 bit1/保留位、SET_CLOCK_STATE 两字请求、
长度/ID/回显/状态不符、静默写、确认超时/失败和 state session 的 acquire/
set/restore/recover、rate/state 互斥、busy、中断拒绝；六份源码突变均编译
成功并由断言拒绝。`tests/gpu/test_bcm2711_v3d_device.c`新增原始 power/clock
四种组合、电源→时钟开启和 reset→clock→电源恢复路径，设备事务反向控制
累计九份。完整 clock/GPU 回归、配置隔离及默认 QEMU 冒烟通过；
`--v3d-session-test --evidence`编入858个唯一源文件，ELF/raw SHA-256为
`693ea530e48f5159f9d9229a3fef2f33b35507a6003b47e630fed6b32b67c6df` 与
`83747489c9bdf357a4c0fd1be558eacb129dfe13f8de1219af6e968080841102`，
三个 ELF 的 `nm -u` 均为空。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-clock-20261222-arm64`。
尚无真机 clock5 切换、父源稳定性、并发或恢复时序验收，`hardware_verified=false`。

BCM2711 V3D 共享 IRQ106 回归（2026-12-22）：
`tests/gpu/test_bcm2711_v3d_irq.c`以可控 hub/core MMIO 与 GIC 后端覆盖独占
attach、全掩码/清拥有挂起位/解除拥有掩码/启用顺序，ISR 只清除观察到的
core `0xA7` 与 hub `0x3A` 位、保留未拥有位，虚假中断与读写故障关闭 GIC 并
锁存 FAULT，stop 先关 GIC 再掩码/清位/detach，软件触发仅接受拥有位子集，
以及中断上下文拒绝和完整恢复。六份源码突变（清除未拥有位、忽略虚假中断、
跳过设备掩码/清位、跳过 core 解除掩码、漏 GIC disable、漏 detach）均编译
成功并由断言拒绝。完整 GPU/clock 回归、配置隔离及 `--v3d-irq-test --evidence`
ARM64 构建通过；evidence 镜像编入 860 个唯一源文件，ELF/raw SHA-256 为
`09672b7f1836d4bb9aa560b7f8033c198c920dceb19e6340e7e0f63c8f9574df` 与
`e6e1715e479f4b457a6083100902cb062f0738c25555060cce54c79847b2fe92`，
三个 ELF 的 `nm -u` 均为空。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-irq-20261222-arm64`。
尚无真机 IRQ106 路由、水平线清除、压力或作业调度验收，`hardware_verified=false`。

BCM2711 V3D 单级页表 MMU 回归（2026-12-22）：
`tests/gpu/test_bcm2711_v3d_mmu.c`直接链接真实 MMU 驱动和受控寄存器/4 MiB
页表模型，覆盖宽度与物理范围校验、PTE valid/writeable、页 0/越界/重叠/
缺失拒绝、表读写与缓存同步失败回滚、启用顺序、flush/TLB 清除与超时、活动
映射刷新、外部寄存器漂移、FAULT 恢复和中断上下文拒绝。六份源码突变（去掉
valid、忽略 writeable、允许重叠、漏缓存同步、漏 TLB 清除、漏恢复页表基址）
均编译成功并由断言拒绝。完整 GPU 回归、配置隔离及 `--v3d-mmu-test --evidence`
ARM64 构建通过；evidence 镜像编入 862 个唯一源文件，ELF/raw SHA-256 为
`68e229ccd096b72e34fe12c1a35e35fbf4a08f1b9d8957c7a8d36851ee6a7d0d` 与
`6df2c5917d8027e72c9aae6f6b7af9b251ee7bb7cd87f9c0d630036b32d571fe`，
三个 ELF 的 `nm -u` 均为空。诊断镜像包含 4 MiB 静态表，默认镜像不包含。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-mmu-20261222-arm64`。
尚无真机 MMU、DMA/缓存一致性、TLB/异常或作业访问验收，`hardware_verified=false`。

BCM2711 V3D 控制列表队列回归（2026-12-22）：
`tests/gpu/test_bcm2711_v3d_queue.c`直接链接真实 queue、IRQ106 和 MMU 驱动，
以 ASan/UBSan 覆盖参数与回调校验、MMU/IRQ 活动门禁、列表/CLE readahead/写权限、
BIN/RENDER 参数边界、旧拥有中断拒绝、寄存器精确写序、BIN/RENDER 完成位、
BIN 可选 QTS、未映射与只读错误、每个队列写入点故障、GMPV/OUTOMEM/MMU/意外
hub/错误完成/IRQ 故障、超时保留 busy、外部 reset 确认以及 close/recover 边界。
八份源码突变（接受未映射列表、忽略 readahead、接受未映射 QMA、忽略旧 IRQ、
错误 BIN 完成位、忽略 hub IRQ、超时清除 busy、写入失败丢失 busy）均编译成功
并由断言拒绝。完整 GPU ASan/UBSan 回归、配置隔离与默认 QEMU 冒烟通过；
`--v3d-queue-test --evidence` ARM64 构建编入 864 个唯一源文件，ELF/raw
SHA-256 为
`a012645a7148330354445529a75644147e78a55358763381c8e616908bfc2fa2` 与
`496d7f018c13a3eb292169753b401e9de0eefa9d1797fc9e76349bd5d33ec303`；
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。诊断镜像仅含 V3D 4.2 规范确认的三个单字节 NOP 与 End of Rendering；
原厂 disabled DTB 在固件、MMIO、清表或清 buffer 前返回 SKIP。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-queue-20261222-arm64`。
尚无真机队列、GPU cache、真实 FRDONE、图形命令编码或渲染验收，
`hardware_verified=false`。

BCM2711 V3D 4.2 缓存失效回归（2026-12-22）：
`tests/gpu/test_bcm2711_v3d_cache.c`直接链接实际缓存控制器，以 ASan/UBSan
覆盖回调/地址校验、初始化忙状态与读错误、所有权、中断上下文、L2T→slice 精确
顺序、第二次失效前有界排空、关闭排空、逐写失败、轮询读错误、1000 次超时、
故障保留与 recover_close。六份源码突变（漏 L2T、漏 slice、漏预排空、忽略读错、
接受初始化忙、漏关闭排空）和数据流均编译成功并由断言拒绝。
`test_bcm2711_v3d_queue.c`以第九份反向控制确认 cache 回调错误会使提交锁存
FAULT、保持非 busy 且不写队列。完整配置隔离、默认真机/QEMU 与
`--v3d-queue-test --evidence` ARM64 构建通过；evidence 编入 866 个唯一源文件，
ELF/raw SHA-256 为
`594bdf3fe5bda9b6f5a925d5040187f71cfb537ab28e3982c20c6aebf3fbc04d` 与
`46afe128b3b4f705f1ae19580f3d5ce199850fca5ae5757e63da217a0673930f`；
三个 ELF 的 `nm -u` 均为空，默认/QEMU 无 V3D 符号或 `V3DQUEUETEST` 字符串。
原厂 disabled DTB 在 firmware、MMIO、清表或清 buffer 前返回 SKIP。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-cache-20261222-arm64`。
尚无真机 L2T/slice 动作、异步阻塞、FRDONE、渲染或视频编解码验收，
`hardware_verified=false`。

BCM2711 V3D TFU/CSD 与缓存回写回归（2026-12-22）：
`test_bcm2711_v3d_queue.c`新增 TFU 控制描述校验、输入/输出平面 MMU 权限、
图块格式、coefficient、精确写序和 `TFUC` 完成；CSD 三维工作组、低 29 位 shader
与 uniform 映射、`CFG1..6→CFG0`、`CSDDONE`、完成后 clean、clean 失败保留
`busy+FAULT` 以及 reset 确认。`test_bcm2711_v3d_cache.c`新增 `TMUWCF` 清零、
`L2TFLS|FLM_CLEAN` 写回与等待、逐写失败、最终阈值和恢复。新增 cache clean
三份及 queue TFU/CSD/clean 四份反向控制，使 cache/queue 分别为九/十三份，
累计 55 份 V3D 相关反向控制；完整配置隔离、默认真机/QEMU 和
`--v3d-queue-test --evidence` ARM64 构建通过。evidence 编入 866 个唯一源文件，
ELF/raw SHA-256 为
`4fafe14200522cb04901875a7ccc3fea4c549320612ecf683924fa8248051ad0` 与
`8879cf09eb8a327e3cd152e388b8bd657dcc89b66fb423bbf4fc5047541a8a91`；
三个 ELF 均无未解析符号，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-20261222-arm64`。
尚无真机 TFU 拷贝、CSD shader、缓存回写或真实中断验收，`hardware_verified=false`。

BCM2711 V3D TFU/CSD 可执行诊断（2026-12-22）：
`--v3d-queue-test` 在 render 作业后执行 4×4 R32F raster→lineartile TFU；
静态输出页提交前 clean，`TFUC` 后 invalidate 并逐字校验 16 个有限浮点位型。
随后提交单条 QPU `NOP;NOP;THRSW` CSD，配置单工作组、单线程、单 segment 和
propagate-NaN，`CSDDONE` 后核对 cache clean。`V3DQUEUETEST` 输出增加
`cache=invalidations/cleans tfu=verified/words csd=verified`。CSD `CFG5` 模型按
Mesa 修正为高 29 位地址、低 3 位标志。完整 GPU ASan/UBSan、55 份 V3D 反向
控制、配置隔离、默认真机/QEMU 和 ARM64 evidence 构建通过；evidence 编入 866
个唯一源文件，ELF/raw SHA-256 为
`c18cc1e48762507790e85cb36bfe90acf8ff8faea946e0c2c2552acd3b068d6c` 与
`13f3be6ce83e9ba3ccf2e8b511d8ee4115bceecaa167fe828c64a1bbfad8ceef`；
三个 ELF 均无未解析符号，默认/QEMU 镜像无 V3D 符号或诊断字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-diag-20261222-arm64`。
尚无真机 TFU/CSD 结果，图形 shader 编译器、图形 ABI 与 rpivid 解码仍未实现，
`hardware_verified=false`。

BCM2711 RPiVid HEVC 只读探测回归（2026-12-22）：
`tests/media/test_bcm2711_rpivid.c`以 ASan/UBSan 覆盖窗口/回调校验、两次独立
读取故障、全 1 version、ICTRL active1/active2 解码与失败不发布；
`test_raspi4b_rpivid.c`覆盖 clock 关闭/错误/读取后漂移和结果不发布；
`test_raspi4b_rpivid_resources.c`使用夹具和当前 Pi 4B DTB 核对
`/scb/codec@7eb10000`、intc/hevc 窗口、IRQ130、clock11 provider 并逐项破坏。
五份源码突变均被断言拒绝。`--rpivid-test` ARM64 构建编入 854 个唯一源文件，
ELF/raw SHA-256 为
`7140dd9bbb1d2e8dbbc7d45b5bc7a57b2c267eeed64f74275746ecd12081dab5` 与
`f676ead7e22a9ec81cf242b3975df92f6ed84801ec226fc17bb9fab5b6f226ba`；
三个 ELF 的 `nm -u` 均为空，默认/QEMU 无 RPiVid 符号或 `RPIVIDTEST`。证据
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-probe-20261222-arm64`。
尚无真机读取、IRQ/clock 所有权或 HEVC 解码，`hardware_verified=false`。

BCM2711 RPiVid HEVC clock 显式事务（2026-12-22）：
`tests/media/test_bcm2711_rpivid_device.c`以 ASan/UBSan 覆盖初始化快照、原开启/
关闭启动、初始化后漂移、acquire/set/identity/后读失败、显式关闭再开启和周期
后漂移、restore 漂移、故障保留、recover 不重放和中断上下文。device 源码突变
均被拒绝。真实 BSP
`RASPI4B_RPIVID_DEVICE` 将状态机绑定 firmware clock11 state session 和原生只读
身份；`--rpivid-session-test` 执行真实 clock11 关闭/开启周期并输出 `RPIVIDSESSIONTEST`。完整配置隔离、默认真机/
QEMU 与 ARM64 evidence 构建通过；evidence 编入 856 个唯一源文件，ELF/raw
SHA-256 为
`77bcd274312cc0d25ea371144c4bd9ed38c64595ecbd5ff1a23f4f873d2161fd` 与
`bdce541229927e99c8175e56b5c6f3eae7e57f410d240636731c7e44df8ad8cc`；
三个 ELF 均无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDSESSIONTEST`。
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-clock-20261222-arm64`。
已有真机 clock11 关闭/开启周期与恢复验收，但仍无 RPiVid IRQ 或 HEVC 解码，
`hardware_verified=false`。

BCM2711 RPiVid 独占 IRQ130 回归（2026-12-22）：
`tests/media/test_bcm2711_rpivid_irq.c`以 ASan/UBSan 覆盖只读初始化、独占
attach 顺序、active 输出屏蔽/启用回读、owned active1/active2/H264/VP9 位集合、
保留配置与保留零位、ISR W1C 清理与虚假中断拒绝，以及 disable/enable/attach/
detach/读写各故障路径的 FAULT 保留和 recover_close。六份 IRQ 源码突变
（省略 GIC 前屏蔽、省略 ISR 清除、破坏保留配置、省略先关 GIC、忽略虚假中断、
跳过 GIC enable）均由断言拒绝，RPiVid 累计 16 份反向控制。完整媒体/GPU
回归、配置隔离、默认真机/QEMU 与 `--rpivid-irq-test` ARM64 evidence 构建通过。
evidence 编入 858 个唯一源文件，ELF/raw SHA-256 为
`29c0ca36fdb9ac4fd3246adf06fc4cc9c7690469fa5ea2fd50d7fc044ddbc1d6` 与
`b630957f6fd992e28b4cc0f2e59074d25356e197455ad8420aa064768956c2cd`；
三个 ELF 均无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDIRQTEST`。证据
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-irq-20261222-arm64`。
尚无真机 IRQ 交付、时钟切换或 HEVC 解码验收，`hardware_verified=false`。

BCM2711 RPiVid 命令 FIFO 与 phase-1 启动控制回归（2026-12-22）：
`tests/media/test_bcm2711_rpivid_command.c`以 ASan/UBSan 覆盖 64 字节对齐/
容量/38 位设备地址校验、全部 17 个 phase-1 标量与三个区域边界、拒绝启动/
phase-2/版本/非对齐地址、先校验后写入、容量耗尽、缓存行补零、中断上下文
拒绝、封存不可变和 clean 失败 FAULT/复位。七份源码突变（交换命令字、允许
CFBASE、重复计数、省尾部补零、跳过缓存清理、接受空封存、reset 保留封存）
均由断言拒绝。

`tests/media/test_bcm2711_rpivid_phase1.c`组合真实 command 会话，覆盖命令/
PU/系数区间重叠与溢出、编码步长、IRQ 活动/故障前置、六个寄存器的精确写入
顺序与值、新 active1 代次、三寄存器轮询、成功/计数不符/PU或系数耗尽/通用
错误、每个写失败时 `CFBASE` 前后恢复语义、超时和中断上下文。七份 phase-1
突变均由断言拒绝，RPiVid 累计 30 份反向控制。完整媒体/GPU 回归、配置隔离、
默认真机/QEMU 与 `--rpivid-command-test` ARM64 evidence 构建通过。evidence
编入 858 个唯一源文件，ELF/raw SHA-256 为
`aa83d4eac5132d1e2143ad60906f56e8715158878d24bd9be8883a7303d0256b` 与
`579501cab89e0415b109fd19b4f5ebfbcb7eabfe517df4886887be429edc3224`；
三个 ELF 均无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。该
诊断不执行 phase-1 start、不访问 HEVC MMIO，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-phase1-20261222-arm64`。
尚无真机命令执行、完成中断、缓冲耗尽或 HEVC 输出验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC CABAC 概率初始化回归（2026-12-22）：
`tests/media/test_bcm2711_rpivid_hevc_prob.c`以 ASan/UBSan 覆盖非法 slice、
QP52 拒绝且不改输出，I/P/B 与 `cabac_init_flag` 的三表映射，154 值补零、
39 字小端打包和 `TRANSFER=PROB_BACKUP`。I QP26、P QP22、P CABAC-init QP37、
B QP0、B CABAC-init QP51 五组共 195 个输出字逐一与独立向量比较。命令追加
还覆盖 40 条命令布局、封存拒绝，以及容量不足时命令数、原缓冲和输出快照
均不改变。七份 probability 源码突变全部被拒绝，RPiVid 累计 37 份反向控制。
完整媒体/GPU 回归、配置隔离、默认真机/QEMU 与 `--rpivid-command-test` ARM64
evidence 构建通过；evidence 编入 859 个唯一源文件，ELF/raw SHA-256 为
`71f86762d7c16cbb94b33f7e206b39feaa8f3f8cb3795cea4de99889eaecc967` 与
`7e5022277e66dd0251336dd077c3a0ad3fe1f1cf4356346735810adfcfefce94`；
三个 ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。证据
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-hevc-prob-20261222-arm64`。
概率值只写入内存命令规划，未加载到真机寄存器，`hardware_verified=false`。

BCM2711 RPiVid HEVC 位流 FIFO 命令回归（2026-12-22）：
`tests/media/test_bcm2711_rpivid_hevc_bitstream.c`以 ASan/UBSan 覆盖直接
非对齐 DMA、`byte_offset`/`bit_size` 向上取整、emulation-prevention 开/关、
BFBASE/BFNUM/STOP/start 四条命令值，以及 64 字节对齐 bounce 的复制、零尾、
连续片递增和原生 clean 调用。命令容量不足在复制前返回、flush 失败保留原
used/命令计数并锁存 FAULT，bounce 复位/关闭及封存后拒绝均被验证。七份源码
突变被拒绝，RPiVid 累计 44 份反向控制。完整媒体/GPU 回归、配置隔离、默认真机/
QEMU 与 `--rpivid-command-test` ARM64 evidence 构建通过；evidence 编入 860 个
唯一源文件，ELF/raw SHA-256 为
`fe067d1f52a6cad0b3267369b7e4ad403b0d96c98073c68f88fea08e8a2e7bc8` 与
`d3d313313d4630f83bb6dfabdee9e9d092b914b12e4004a71226d4ce56697dfb`；
三个 ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。证据
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-bitstream-20261222-arm64`。
尚无真机位流取指、phase-1 执行或 HEVC 输出验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC 基线 SPS 解析回归（2026-12-22）：
`tests/media/test_bcm2711_rpivid_hevc_sps.c`以 ASan/UBSan 解析固定 27 字节、
含 `00 00 03` 防竞争字节的 SPS，逐字段核对 NAL/PTL/尺寸/位深/POC/DPB/CTB/
变换块/标志；另生成 profile5、1 个子层、10 位、1920x1080、裁剪、3 平面、
Chroma 444 的完整 SPS 并核对子层继承值。非法 NAL、截断、保留位、trailing、
裁剪、尺寸/位深/POC/DPB/块大小错误，以及 scaling data、PCM、参考集、
long-term、VUI、扩展分别返回错误且不改输出。七份源码突变被拒绝，RPiVid
累计 51 份反向控制。完整媒体/GPU 回归、配置隔离、默认真机/QEMU 与
`--rpivid-command-test` ARM64 evidence 构建通过；evidence 编入 861 个唯一
源文件，ELF/raw SHA-256 为
`45105ee2c79b36422eea1e4a09b281691a8924d266d5e5a3f8c224134c2671bd` 与
`875954bf4f04bd226c2dc5a17358a8044ece696346273a6a4a339035cb899d15`；
三个 ELF 无未解析符号，默认/QEMU 无 RPiVid 符号或 `RPIVIDCMDTEST`。证据
归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-sps-20261222-arm64`。
尚无真机码流解析、phase-1 执行或 HEVC 输出验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC 基线 PPS 解析回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_pps.c` 验证完整无 tile PPS、显式2×2 tile、均匀2×3
tile 的 CTB 列宽/行高，及 SPS 关联、参考索引、QP、CU 差分、去块、并行合并、
scaling/extension 和 trailing 拒绝。7份反向控制使 RPiVid 累计58份；完整
回归、配置隔离、默认真机/QEMU 和 ARM64 evidence 通过。evidence 862个唯一
源文件，ELF/raw SHA-256为
`b88b945b2439dcdba95823a64b08722909bc35dcd67e8f5eb289c0d28297ccfc` 与
`315aaabae21b0ad51fa46d73491061946efbc8bb214ceb2b93775c56f37412bc`；三个
ELF无未解析符号，默认/QEMU无RPiVid符号或`RPIVIDCMDTEST`。尚无真机码流或
HEVC输出，`hardware_verified=false`。

BCM2711 RPiVid HEVC IDR slice header 回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_slice.c` 验证 IDR_W_RADL/IDR_N_LP、SAO、Chroma QP、
去块、entry point、输出/色面字段、精确字节对齐及 slice data 偏移，拒绝非首片、
P 片、PPS 不符、越界偏移、过多 entry point、空数据和扩展。7份反向控制使
RPiVid 累计65份；完整回归/配置隔离/默认真机/QEMU 与 ARM64 evidence 通过。
evidence 863个唯一源文件，ELF/raw SHA-256为
`5ed1c84362a7db0f35ab9bd82050400c768cef4498b5bd167c11b2dd55bddb24` 与
`563a85b1590edb6cab5b7e4fb27b511b7551e1ed349eaf5ed2637abcfc7701b3`；三个ELF
无未解析符号，默认/QEMU无RPiVid符号或`RPIVIDCMDTEST`。尚无真机/HEVC输出，
`hardware_verified=false`。


BCM2711 RPiVid HEVC DPB与P参考规划回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_dpb.c`以真实x265双帧流覆盖IDR到P、POC回绕、显式RPS匹配、
双参考L0顺序、collocated槽/aux、输出释放复用、IDR no-output清空、非参考图、缺参考、
表面重叠与旧generation拒绝。`test_bcm2711_rpivid_hevc_p_job.c`贯通DPB、P phase-1、
phase1 prepare及参考感知phase-2：真实P为11消息/68命令、80条phase-2写，槽0 Y/C、
CURRPOC=1、MVBASE/COLBASE准确；关闭加权为5消息/62命令。9份DPB、6份P-job及3份
phase-2参考反向控制使RPiVid累计179份；完整媒体/GPU/配置/冒烟回归及四组ARM64
构建通过，命令/解码870/875源文件、RPiVid符号210/257，默认真机/QEMU各834文件
且零符号，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dpb-p-20261222-arm64`。
job runner仍未接入多表面工作区，真机P帧/参考面未验收，`hardware_verified=false`。


BCM2711 RPiVid HEVC多表面runner回归（2026-12-22）：
`test_bcm2711_rpivid_buffers.c`扩展两槽分配/访问/失效/释放及额外分配、地址错误回滚；
`test_bcm2711_rpivid_hevc_p_runner.c`以真实x265双帧流贯通两表面DPB、runner、phase1、
phase2：IDR选择槽0并生成60/80写，P选择槽1并生成68/80写，核对槽0参考基址、POC1、
槽1 MVBASE及槽0 COLBASE；pending状态在下一次phase2完成前不提交DPB，完成后先失效
对应槽再提交，未提交prepare关闭不改DPB。4份buffer和4份P-runner反向控制使RPiVid
累计187份；完整媒体/GPU/配置/冒烟及四组ARM64构建通过，命令/解码870/875源文件、
RPiVid符号218/265，默认真机/QEMU各834文件且零符号，四ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-runner-20261222-arm64`。
尚未执行双表面Pi 4B诊断，显示重排/B-slice未实现，`hardware_verified=false`。


BCM2711 RPiVid双表面IDR→P诊断构建隔离（2026-12-22）：
`--rpivid-p-decode-test`仅启用`RASPI4B_RPIVID_P_DECODE_SELFTEST`及完整
clock/IRQ/phase1/phase2/多表面buffer/runner/WDT依赖，QEMU与普通配置拒绝。专用
镜像内嵌116字节x265双帧夹具，以两套真实Y/aux分配执行槽0 IDR→槽1 P的60/68条
phase-1及80/80写phase-2，核对两黑帧、参考输出保留与DPB generation，并保留
15秒看门狗、2秒有界轮询和完整恢复。ARM64专用镜像875源文件、266个RPiVid符号，
ELF/raw SHA-256为
`264f9122f9d95ea96806f37d785120c51067304004fcc8712732d42c6ca4a518` /
`957ea417a31a65a95d478dbe627f7b2fb15b7be1f06b3a38e53dd0538072bd30`；
配置隔离和P专用/命令/IDR/默认真机/QEMU五ELF无未解析符号通过。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-decode-20261222-arm64`。
尚未在真机执行，`hardware_verified=false`。


BCM2711 RPiVid HEVC B-slice头回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_slice.c`扩展B合成覆盖，验证L0/L1活动数、mvd_l1_zero、
双向权重/偏移、从L1选择collocated、合并和QP；L1参考透支、越界collocated/L1权重、
L1列表修改、IRAP B均原子拒绝。新增`test_bcm2711_rpivid_hevc_b_stream.c`读取133字节
x265三帧夹具（SHA-256
`860762283ef88284d018900b7cef84bed313cbeb9efadca17eb9a81d4e0bc795`），解析
IDR→POC2 P→POC1 B；核对B局部RPS -1/+1、L1 collocated、mvd_l1_zero=0、双向权重
分母7/−1、QP-1、数据偏移9/bit_size88。6份新增B反向控制使RPiVid累计193份；完整
媒体/GPU/配置/冒烟回归及五组ARM64构建通过，命令/解码870/875源文件、符号220/267，
P专用875文件/268符号，默认两镜像834文件零符号，五ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-slice-20261222-arm64`。
B硬件规划/DPB仍拒绝，显示重排未实现，`hardware_verified=false`。


BCM2711 RPiVid HEVC B DPB与硬件规划回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_b_dpb.c`以真实x265 IDR→P2→B1流验证L0过去优先、L1未来
优先、双列表no_backward、B collocated选择、非参考槽释放、phase-2地址/POC和
76条B作业。`test_bcm2711_rpivid_hevc_p_runner.c`扩为三表面并完成IDR/POC0、P/POC2、
B/POC1连续runner事务：B为19消息/76命令，phase-2引用槽0/1、输出槽2，提交后
generation 5且释放槽2清除非参考输出。3份B DPB、1份phase-2、4份B job及1份
B runner反向控制使RPiVid累计202份；完整媒体/GPU/配置/冒烟回归及五组ARM64构建
通过，命令/解码870/875源文件、符号225/272，P专用875文件/273符号，默认两镜像
834文件零符号，五ELF无未解析符号。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-job-20261222-arm64`。
显示重排、B专用真机诊断和真机输出未完成，`hardware_verified=false`。


BCM2711 RPiVid HEVC显示重排回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_b_dpb.c`验证SPS max reorder=1下的待输出阈值、epoch/POC
选择、引用表面保留、非参考槽清除和flush；真实三帧流显示输出严格为IDR0→B1→P2。
`test_bcm2711_rpivid_hevc_p_runner.c`在IDR/P/B runner完成后使用take/flush消费显示
序列并核对槽0/2/1及引用位置。阈值、POC顺序与flush三份反向控制使RPiVid累计205份；
完整媒体/GPU/配置/冒烟回归及五组ARM64构建通过，命令/解码870/875源文件、符号
228/275，P专用875文件/276符号，默认两镜像834文件零符号，五ELF无未解析符号。
证据归档于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-reorder-20261222-arm64`。
三表面B专用真机诊断与真实输出仍未完成，`hardware_verified=false`。

BCM2711 RPiVid三表面IDR→P→B诊断配置回归（2026-12-22）：
`test_rpi4b_build_config.sh`验证`--rpivid-b-decode-test`只启用
`RASPI4B_RPIVID_B_DECODE_SELFTEST`和完整真机硬件栈，QEMU拒绝该选项，普通镜像不含
该配置。B专用/命令/IDR/P专用/默认真机/QEMU六组ARM64 evidence构建通过：B专用
875源文件、277个RPiVid符号，P专用875/276，命令870/228，IDR诊断875/275，默认
真机与QEMU各834文件且均无RPiVid符号；六ELF均无未解析符号。B专用ELF/raw SHA-256
为`26aba8fbea363ed6e2e2ed379341a4ac9263c65f756c75e1f4807a15d4d27db9` /
`8380ace5d64a53186c75282f40af1848121a54c789f6e908fdf2f505b6513a6f`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-decode-20261222-arm64`。
该诊断尚未真机执行，真实B硬件输出仍待验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC参考列表重排回归（2026-12-22）：
`test_bcm2711_rpivid_hevc_slice.c`新增P/B固定宽度`list_entry_lx`、3参考越界条目、
独立L0/L1标志和B L1缺项覆盖；`test_bcm2711_rpivid_hevc_b_dpb.c`在真实x265三帧
夹具建立的IDR/P状态上验证P及双参考B重排、collocated最终列表选择、DPB越界条目
原子拒绝，并核对加权B的92条命令/35条消息中槽号、POC、权重与偏移位置。9份新反向
控制替换2份过期拒绝控制，使RPiVid累计212份；完整媒体/GPU/配置/冒烟回归通过。
六组ARM64 evidence无未解析符号：B/P/命令/IDR诊断分别875/875/870/875源文件、
279/278/230/277个RPiVid符号，默认真机与QEMU各834文件、零RPiVid符号。B诊断
ELF/raw SHA-256为
`f0c456d262e79c850f7bc2eefa3d2273c8c442e41b9c0c3ce4014c1742baa2ba` /
`7ed1c81f78b0d4c3b4365dd6ee4867878f57bcd28b9be24bf91849f31240426f`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-list-modification-20261222-arm64`。
真机P/B硬件输出仍待验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC预测型短参考集回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_sps.c`覆盖从前一集合预测的SPS RPS、正负delta、可选
use-delta跳过及32768越界；`test_bcm2711_rpivid_hevc_slice.c`覆盖slice-local选择
SPS源集合、正负/跳过delta及非法`delta_idx_minus1`。8份新增反向控制使RPiVid累计
220份；完整媒体/GPU/配置/冒烟回归通过。六组ARM64 evidence无未解析符号：B/P/
命令/IDR诊断875/875/870/875文件、284/283/235/282 RPiVid符号，默认硬件与QEMU均
834文件、零RPiVid符号。B诊断ELF/raw SHA-256为
`f8a03239ead0e0d7739868174584fa64c02d632f89a8332611b926c7afd335d2` /
`96a1c43676c4e630147ac9d355d96f869698713c8d3e7d8412aa8bc32475f7a4`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-predicted-rps-20261223-arm64`。
真机HEVC输出仍未验收，`hardware_verified=false`。

BCM2711 RPiVid HEVC长期参考回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_sps.c`覆盖32项候选表解析及33项拒绝；
`test_bcm2711_rpivid_hevc_slice.c`覆盖显式/SPS条目、累计MSB cycle、列表修改计入LT
used图及非法SPS索引；`test_bcm2711_rpivid_hevc_b_dpb.c`在真实x265解析结构上验证
跨POC回绕的cycle匹配、LSB省略MSB、long-term标记、LtCurr追加顺序及P作业76条
命令的槽3/POC17→槽0/POC0消息。8份新反向控制使RPiVid累计228份；完整媒体/GPU/
配置/冒烟回归通过。六组ARM64 evidence无未解析符号：B/P/命令/IDR诊断287/286/
238/285个RPiVid符号，默认硬件/QEMU零RPiVid符号。B诊断ELF/raw SHA-256为
`bcdf7d84fa0bb01d1131b60b6b45391b017478605b2880667573e477d26da0c0` /
`7754ab2c3c49f002814328a7de50b0692fb744497c020f1e1b12226ed8dec63d`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-long-term-refs-20261223-arm64`。
真机长期参考流仍未验收，`hardware_verified=false`。

BCM2711 RPiVid长期参考描述符兼容性回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_b_dpb.c`核对Pi Linux参考描述符bit4；双参考P作业对
weighted长期槽0期望0x0070，short-term槽3期望0x0063。遗漏bit4的1份反向控制使
RPiVid累计229份；完整媒体/GPU/配置/冒烟回归及六组ARM64 evidence通过。B诊断
ELF/raw SHA-256为
`8e69fabcd4cd2d8cfbcbb39e6c8294e205a4c357ce04ffa5f013b4f34f9aeb14` /
`b472f04c3281a1f93c10db60a86b2d4f92c29988da7bb2ad2c181b133ff31267`，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-lt-descriptor-20261223-arm64`。
真机仍未验收，`hardware_verified=false`。

RPiVid只读设备镜像构建隔离（2026-12-23）：`--rpivid-dev`镜像包含`bcm2711_rpivid_dev_register/unregister`、`/dev/rpivid0`和零未解析符号；QEMU拒绝该配置。真机未验收。

BCM2711 I2C启动镜像回归（2026-12-23）：`--i2c-boot`启用I2C master/node/boot、CPRMAN、firmware与pinctrl；ARM64镜像含`raspi4b_i2c_boot_start`和`i2c_register`且零未解析符号，QEMU拒绝。真机未验收。

BCM2711 EDID只读命令镜像回归（2026-12-23）：`--edid-cli`启用
`RASPI4B_EDID_CLI`、`RASPBERRYPI_EDID`及完整firmware mailbox/CPRMAN依赖，
ARM64 flat镜像含`raspi4b_edid_read`、`g_raspi4b_edid_command`与
`edid status|read`且`nm -u`为空；QEMU拒绝该选项，普通/QEMU镜像均无入口。
仅完成ARM64构建与配置隔离，尚无真机命令执行、真实显示器EDID、HPD或HDMI/
像素验收，`hardware_verified=false`。

BCM2711 firmware framebuffer设备镜像回归（2026-12-23）：`--framebuffer-dev`
启用mailbox framebuffer、surface、字符设备及`RASPI4B_FRAMEBUFFER_EARLY`/
`PLATFORM`/`BUS`/`DEV`；arm64镜像含early reserve、mailbox资源解析、设备注册和
`/dev/fb0`标记，`nm -u`为空。补充CMake在early/platform配置中编译
`raspi4b_mailbox.c`，消除`raspi4b_mailbox_resources`未解析链接错误。QEMU拒绝
该选项，普通/QEMU镜像均无节点；尚无真机堆截断、VFS或物理显示验收，
`hardware_verified=false`。

BCM2711 I2S有限TX诊断镜像回归（2026-12-23）：`--i2s-tone`启用真实I2S
resources/bus/clock/device和`RASPI4B_I2S_TONE`，不启用`/dev/i2s0`启动注册，
并与`--i2s-boot`互斥。启动执行150次32字、共4800帧的48 kHz/16-bit TX，精确
restore/close后输出DONE，失败走recover_close。7组I2S主机模型全部通过；ARM64
构建854个编译单元、零未解析符号，QEMU拒绝该选项。尚无真机时钟/引脚/DMA、
电气、示波器或接收器验收，`hardware_verified=false`。

BCM2711 GPIO会话镜像回归（2026-12-23）：`--gpio-cli`启用DEV_GPIO、4槽信号、
BCM2711 GPIO/pinctrl/IRQ、RASPI4B GPIO node/node-IRQ和shell命令，启动不选择或
驱动引脚。镜像含`g_raspi4b_gpio_command`、板级IRQ路由和node API，`nm -u`为空；
QEMU、SMP及`--gpio-test`组合均拒绝。完整GPIO、pinctrl、IRQ与窗口主机回归通过。
尚无真机排针电平、GIC145/146边沿、任务信号投递或并发恢复验收，
`hardware_verified=false`。

BCM2711 LED管理镜像回归（2026-12-23）：`--led-cli`启用firmware与LED控制
会话，镜像含`g_raspi4b_led_command`且`nm -u`为空，启动不写LED。固件/LED shell
主机回归通过，QEMU/SMP拒绝且普通/QEMU镜像无入口；尚无真机LED电平或恢复验收，
`hardware_verified=false`。

BCM2711 OTP只读镜像回归（2026-12-23）：`--otp-cli`启用mailbox/OTP runtime与
只读shell命令，镜像含`g_raspi4b_otp_command`及初始化/读取API且`nm -u`为空，
启动不访问OTP。OTP core/resources/shell主机回归通过，QEMU/SMP拒绝；尚无真机
OTP读取、mailbox恢复或熔丝布局验收，`hardware_verified=false`。

BCM2711 RPiVid多slice P/B WPP/tile回归（2026-12-23）：新增真实x265
256×256 WPP+`slices=2` P/B夹具，SHA-256分别为
`e4ea6ae5602bc64999b3468ede8751acfa4d1251e0103deff761b616e5143a27`和
`c7f7af17fcef0838c1a6707da689d907f430160485fbc0c68f9f54d161f9f104`。
`test_bcm2711_rpivid_hevc_pred_picture.c`验证P两片各11消息共168条、缩放
1184条、B两片各9消息共164条、2×2 tile双slice P共152条，以及entry-point、
NAL类型、dependent和整帧DPB一致性拒绝。
`test_bcm2711_rpivid_hevc_pred_picture_runner.c`验证runner prepare生成168命令、
phase1 168命令和phase2 80写，失败时不提交DPB。完整媒体ASan/UBSan回归通过，
5项新增反向控制通过。ARM64 B诊断镜像875编译单元、321个RPiVid符号、零未解析
符号。尚无真机多slice预测输出验收，`hardware_verified=false`。

BCM2711 RPiVid单slice P/B tile/WPP回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_p_job.c`新增带缩放矩阵的P 2×2 partial-width tile，
核对1102条命令、首尾缩放窗口、第二tile局部宽度和最终STATUS；新增4×2 CTB WPP
核对78条命令与边界。`test_bcm2711_rpivid_hevc_b_dpb.c`新增B 2×2 tile并核对
100条命令。计数/追加均验证entry-point精确数量，多slice/dependent P/B仍保持
`-ENOTSUP`。三份新反向控制通过，完整ASan/UBSan媒体回归通过，并修复过期的
PCM拒绝和源码匹配反向控制。ARM64 B诊断镜像875个编译单元、304个RPiVid符号、
零未解析符号。尚无真机预测tile/WPP输出验收，`hardware_verified=false`。

BCM2711 RPiVid dependent P/B切片回归（2026-12-23）：
`test_bcm2711_rpivid_hevc_pred_picture.c`以真实WPP P夹具构造独立行加三行
dependent链，核对继承11条预测消息、168命令、第二/第三切片号及无BEGINTILEEND
布局；tile向量验证同tile dependent的SLICE后直接MODE、无QP/BEGINTILEEND，并
核对178命令。`test_bcm2711_rpivid_hevc_pred_picture_runner.c`增加四切片dependent
runner prepare，核对168 phase-1与80写phase2。未启用PPS、非法依赖范围、继承
计数清空及错误BEGINTILEEND反向后被拒绝；完整ASan/UBSan媒体回归通过。ARM64
B诊断镜像875编译单元、321个RPiVid符号、零未解析符号。尚无真机dependent
预测或像素验收，`hardware_verified=false`。

CSI/DSI只读运行时DTB资源回归（2026-12-23）：新增`tests/csi/run_tests.sh`，直接
编译真实`raspi4b_csi_dsi_resources.c`、libfdt访问层和ASan/UBSan测试程序。
50个场景验证四控制器同时活动、CSI/DSI精确窗口/IRQ/clock/power域、DSI bridge
多端口、CSI `ports`远端、真实基础Pi 4B DTB四节点present且inactive，以及错误
board/provider/phandle/属性长度、断链、自环、错误反向、禁用endpoint、lane
零/重复/越界/逆序/超量、CSI1上限和多余本端端口的原子拒绝。专用ARM64配置
835个编译单元，强制保留解析API的ELF零未解析符号，默认镜像零该符号。尚无
MMIO、clock/power/IRQ获取、CSI/DSI控制器、媒体或真机视频验收，
`hardware_verified=false`。

BCM2835 Unicam单帧捕获核心回归（2026-12-23）：`tests/csi/run_tests.sh`新增真实
`bcm2835_unicam.c`的ASan/UBSan模型，97个场景覆盖1..4 lane、CSI1双lane、连续/
非连续clock、unpack/pack、DMA/stride/类型边界、超时、overflow/packet错误、
IBWP越界、启动漂移、MMIO读错，以及30个start写和stop每个写点在生效前后故障
保留；5份错误源码突变均编译成功后被拒绝。专用ARM64配置835对象，七API ELF
零未解析，默认库/镜像零Unicam符号。尚无实际VPU/CSI时钟、PM、pin、cache/DMA
provider、传感器或真机帧验收，`hardware_verified=false`。

IMX219/OV5647传感器transport回归（2026-12-23）：`tests/csi/run_tests.sh`新增
真实`bcm2835_camera_sensor.c`的ASan/UBSan假`i2c_master_s`场景，核对固定地址、
16位大端寄存器、频率、只读ID、错误ID、传输失败、0x0100幂等stream切换、
读写/回读故障保留、显式standby恢复与close门禁；2份编译成功错误实现均被拒绝。
专用ARM64配置835对象、强制5API ELF零未解析，默认库/镜像无sensor符号。尚无
具体上电/模式表、真实I2C/GPIO或摄像头流验收，`hardware_verified=false`。

Pi 4B摄像头overlay资源回归（2026-12-23）：`tests/csi/run_tests.sh`新增真实
`raspi4b_camera_sensor_resources.c`的libfdt场景，覆盖IMX219固定地址/CSI1关联、
24MHz XCLK、三项fixed supply、firmware expgpio line5、禁用/缺失present语义，
并篡改地址、时钟频率/cell、supply、GPIO长度/line/flag、enable-active-high、
provider状态/#gpio-cells、remote endpoint、CSI状态和重复活动摄像头；所有失败
保持输出不变。3份编译成功错误实现均被拒绝。专用ARM64配置837对象、强制解析
API ELF零未解析，默认库/镜像无资源符号。尚无GPIO上电/真实摄像头验收，
`hardware_verified=false`。

Unicam平台事务与缓存回滚回归（2026-12-23）：`tests/csi/run_tests.sh`再直接
链接真实`bcm2835_unicam_device.c`与核心，18个ASan/UBSan场景覆盖无硬件初始化、
非法捕获在prepare前拒绝、两轮捕获/stop/复用、prepare/before/core-init/core-start
故障、写入生效前后、清理失败、after_dma失败不发布frame、stop漂移、IRQ拒绝和
显式恢复重试。3份编译成功错误实现均被断言拒绝。专用ARM64配置836对象、强制
14API ELF零未解析，普通库/镜像零Unicam符号。尚无BSP具体provider、实际cache
维护、传感器或真机帧验收，`hardware_verified=false`。

Pi 4B Unicam原生与控制器回归（2026-12-23）：`tests/csi/run_tests.sh`新增25个
原生场景，检查活动资源绑定、每个白名单MMIO偏移、IBWP只读、密码gate、全1
读、DSB/延迟、CPU/32位DMA窗口和cache失效；新增15个控制器场景，以可注入的
power/VPU/CPRMAN模型检查精确启停顺序、>=250MHz VPU拒绝、<=100MHz CAM请求、
部分prepare失败、CPRMAN retained lease、释放失败和恢复重试。6份新增源码突变
编译成功后均被拒绝。完整ARM64配置855对象、强制25API ELF零未解析，默认库/
镜像零Unicam符号。尚无真实overlay/传感器流、GIC/DMA队列、节点或像素验收，
`hardware_verified=false`。

摄像头捕获字符设备与Pi 4B绑定回归（2026-12-23）：`tests/csi/run_tests.sh`新增
真实`bcm2835_camera_capture_dev.c`的VFS模型，验证0444只读单打开、IDLE/
READING/DRAINED/FAULT、有限轮询、短读保持同一USER帧、读尽后释放、健康close、
状态/recover ioctl、非法帧回滚、锁/中断拒绝、注销重试和5份源码反向控制。
新增真实`raspi4b_camera_capture_dev.c`与capture/buffer池组合模型，验证
start→wait→take→stop发布顺序、stop失败后先关硬件再释放USER、部分恢复续跑、
Unicam/模式重建失败重试及5份源码反向控制。总回归为281个CSI/DSI场景、40份
编译成功反向控制；完整ARM64配置876对象，强制5个新增API ELF保持完整依赖链
且零未解析符号，ELF/raw SHA-256为
`496e18bc2f6f6b2633aaf779ec282a1cd9e785d1f21201e082367636486073ad` /
`057022683b35d7b28772222f0ed8d9611804362939d08fec2b493d9a99ec4204`。默认
`raspi4b-cli`镜像不包含字符设备或绑定符号。仍未注册boot节点，未提供真实静态
工作区映射、DMA/中断帧队列、完整V4L2或真机流/像素验收，`hardware_verified=false`。

Pi 4B摄像头工作区与服务回归（2026-12-23）：`tests/csi/run_tests.sh`新增真实
`raspi4b_camera_capture_service.c`的ASan/UBSan模型，验证启动参数和CSI归属、
32字节对齐及32位恒等DMA窗口、分配失败/越界/未对齐回滚、解析→分配→probe
识别→配置→绑定→注册顺序，以及正常关闭、打开fd阻止恢复、部分失败续跑和
工作区仅在所有硬件对象关闭后释放；6份编译成功反向控制均被拒绝。公共字符
设备新增无文件描述符recover并在原有模型中加入直接恢复和健康recover保持
短读位置断言。总回归为291个CSI/DSI场景、46份编译成功反向控制；完整ARM64
配置877对象，强制服务/设备/绑定ELF保留完整依赖链且零未解析符号，ELF/raw
SHA-256为
`6529d6367854f3ac6255f86721218ab25320d7247168cffc151fd25942bbdad0` /
`bc84e1d8c5e243401dbd124f3935f1e85051a119bdedb54343c0f05afb7182f4`。默认
`raspi4b-cli`镜像无新增符号。仍未建立boot入口，未运行真实heap/DMA工作区、
节点、DMA/中断队列、完整V4L2或摄像头真机ID/模式/像素验收，
`hardware_verified=false`。

Unicam独占IRQ回归（2026-12-23）：`tests/csi/run_tests.sh`新增真实
`bcm2835_unicam_irq.c`模型，4个分组场景验证无硬件初始化、先清owned状态再
开GIC、保留行计数、ISR只W1C实际观察位、未拥有pending不动、运行期arm、
重复/错误IRQ、读回不确定和start/stop/recover各阶段失败；6份源码反向控制
被拒绝。新增`raspi4b_unicam_irq.c`绑定模型，2个场景验证CSI0/IRQ134、
CSI1/IRQ135、错误绑定拒绝、实际attach/detach、异常恢复和peek/take，3份
反向控制被拒绝。总回归为297个CSI/DSI场景、56份编译成功反向控制；完整
ARM64配置879对象，强制14个Unicam IRQ API ELF零未解析，ELF/raw SHA-256为
`e0146a4c5c05479fa0ae801abdeb8adcfb60aadafd093b169b9cf2aaec11a7e9` /
`306b6d1fdc897ecb2dc3e0f3ca41b0b1dc87fc02edf9fe195053091ede2959f3`。默认
`raspi4b-cli`镜像无Unicam IRQ符号或未解析符号。中断层尚未接入真实capture
DMA队列，生产读路径仍为有限轮询，未上板验证真实GIC134/135中断，
`hardware_verified=false`。

Unicam非轮询完成与IRQ帧桥回归（2026-12-23）：核心新增100场景覆盖直接
complete的未就绪EAGAIN、STA状态/IBWP有效完成、overflow错误、越界指针FAULT和
中断上下文拒绝；设备20场景覆盖after-DMA成功与缓存失败。IRQ模型增至5场景，
新增仅观察FE/IBOB才调用设备完成、EAGAIN继续、故障传播、超时与缓存/状态
发布验证；新增核心2、设备1、IRQ桥2共5份源码反向控制。总回归303场景/61份
反向控制；完整ARM64配置880对象，强制完成/平台/控制器/IRQ桥ELF零未解析，
ELF/raw SHA-256为
`852e7047be818200e1612cdbadbb8ce4cf32c08e9fb02d630e73eb2fc85af820` /
`3b47eab7aeee25b9897797d18cc0b73e4b31591d237e0511f53a98108e6d5306`。默认
`raspi4b-cli`镜像无新增符号。尚未接入多帧持续stream或字符路径，未真机验证
硬件完成中断和像素，`hardware_verified=false`。

Unicam双缓冲持续流队列回归（2026-12-23）：`tests/csi/run_tests.sh`新增真实
`bcm2835_unicam_stream.c`与固定池组合的3场景，覆盖FS预约下一FREE、FE完成
当前并晋升QUEUED、FE+FS按FE先处理、dummy回退与释放缓冲后恢复真实目标、
队列/当前abort及重复FS/程序/完成/IBOB/IRQ停止故障。缓冲池新增第4场景，
核心100→102、设备20→22场景；新增核心1、设备2、缓冲池2、流5共10份源码
反向控制。总回归311场景/71份反向控制；完整ARM64配置881对象，强制流/
完成/池API ELF零未解析，ELF/raw SHA-256为
`78c94080ae6f9cef81de0ec9402b3848b0b93a4a7af72af455cb1095e036c4ed` /
`3a7ac538c8378ba90ca5d21e7022be9f504b8d9b116ab22099a8b7a10245231a`。
默认镜像无新流队列符号。尚未接入Pi 4B单帧捕获字符服务、真实GIC/DMA暂存或
真机连续帧/像素验收，`hardware_verified=false`。

Pi 4B持续流绑定与服务回归（2026-12-23）：`tests/csi/run_tests.sh`新增真实
`raspi4b_camera_capture_dev.c`持续模式的2个场景，验证首次read的receiver→
IRQ→queue→sensor顺序、第二次read复用运行中的流、release允许硬件保持active、
超时恢复、sensor/stream启动失败、service失败和IRQ停止失败；5份源码反向控制
被拒绝。服务测试增加持续流初始化/关闭接口，验证frame_count+1工作区及dummy
边界仍通过。总回归313场景/76份反向控制；完整ARM64配置881对象，强制服务/
流/字符节点ELF零未解析，ELF/raw SHA-256为
`a43c3747b685d26bb8f82321137a628fc8f7b0ea7406c3850639f6aa87fdabf2` /
`f02e8827fdc8213664442c97e0adf4d1244bf8eb66b5b833ca4b2e0cc3d28c55`。默认
镜像无新增符号，`--camera-boot`已编入持续流链且启动仍不采集帧。尚未真机验证
GIC事件、DMA换页、持续帧或像素，`hardware_verified=false`。

摄像头HPWORK下半部与poll回归（2026-12-23）：字符设备新增单waiter poll模型，
验证ready查询、READY/FAULT通知、事件teardown和注销失败重绑；持续绑定测试
改为真实ISR通知队列mock，覆盖单work合并FE/FS、工作执行期间不重入、输入
服务失败、信号量初始化失败、队列失败、待办work取消和超时恢复。新增4份
字符设备、5份持续绑定、1份IRQ通知反向控制；脚本输出合计310场景/86份。
真实ARM64配置`--camera-boot`链接补齐`SCHED_WORKQUEUE`且强制HPWORK/poll ELF
零未解析，默认镜像无摄像头符号。

摄像头只读帧映射回归（2026-12-23）：字符设备模型增至7场景，检查严格
`PROT_READ|MAP_SHARED`、空提示、offset0和整帧长度；合法映射固定同一USER
帧，fd关闭后保持映射，重开/read/注销拒绝，映射期间READY通知不报告可读，
完整正确munmap才释放，映射记录失败回滚和release失败保留FAULT。新增5份
反向控制，总回归311场景/92份；完整ARM64镜像、mm-map和强制API链接零未解析，
默认镜像隔离。仍无真机映射读回或完整V4L2，`hardware_verified=false`。

帧缓冲共享映射回归（2026-12-23）：`tests/video/run_tests.sh`扩展真实
`bcm2835_framebuffer_dev.c`模型，检查open权限与PROT读写匹配、MAP_SHARED、
offset0、空提示和整surface长度；映射计数独立于open，关闭fd不丢失映射且存在
映射时unregister返回EBUSY；msync验证并刷新精确子范围，munmap拒绝部分范围后
整buffer flush并移除记录；映射登记失败回滚计数。新增5份编译成功反向控制，
完整video回归、`--framebuffer-dev` ARM64镜像及强制mmap/msync/munmap/设备
API ELF零未解析。flat空间仍不提供逐页权限强制，物理显示未验收。

帧缓冲显式blank回归（2026-12-23）：firmware核心mailbox模型新增模式16/17，
验证Blank Screen tag 0x00040002的请求/回显，拒绝wrong echo；设备模型新增控制
回调，验证FBIOSET_BLANK 0..4映射、越界EINVAL、backend错误传播和不完整回调
拒绝，Pi 4B组成模型验证session→controller回调链。新增5份反向控制全部被拒绝，
完整video回归与专用ARM64镜像通过；协议无get状态接口，不隐式恢复原状态，
`hardware_verified=false`。

CPRMAN多路时钟组回归（2026-12-23）：`tests/clock/run_tests.sh`新增三路
PWM/GP0/GP1 lease模型，验证初始化无MMIO、非法/重复/VPU/PCM拒绝、controller
reservation排斥单lease/enable/gate_ops、整组顺序取得和逆序恢复、中途写失败
回滚、释放漂移保留剩余lease及显式重试、成功前不修改actual输出。4份源码反向
控制均编译成功并被拒绝；完整clock回归、`--camera-boot` ARM64镜像及强制
五API ELF零未解析。尚无真实外设或DSI时钟provider验收。

DSI控制器核心回归（2026-12-23）：`tests/video/test_dsi.c`使用注入MMIO验证
DSI0/DSI1寄存器差异、格式/lane整数divider、ID全1/错值与正常识别、hs_clock=0
在首写前拒绝、CLT/DLT全部时序字段、AFE校准、连续/非连续PHY时钟、DISP1/DISP0、
逐写回读、写失败保留active/FAULT、读回腐蚀、健康stop及恢复清理。4份源码反向
控制均编译成功并拒绝；完整video回归、`--dsi` ARM64配置及强制七API ELF零未解析，
默认镜像无DSI入口。尚无power/clock/GPIO/panel provider、命令包或真机显示。

DSI DCS收发回归（2026-12-23）：`tests/video/test_dsi.c`扩展TX FIFO/INT/RX头模型，
验证DCS short write0/1、LP、长写命令/pixel FIFO拆分、1/2字节读、DSI0与DSI1不同
完成位/寄存器、long响应拒绝、HSTX超时和TX/FIFO清理后的always-error掩码。新增
4份反向控制，DSI累计8份全部被拒绝；完整video回归、`--dsi` ARM64配置及强制
九API ELF零未解析。尚无真实面板命令/响应或板级provider验收。

PLLD DSI通道时钟回归（2026-12-23）：`tests/clock/test_cprman_dsi_clock.c`构造1.08GHz稳定PLLD父源，验证DSI0/1关闭通道选择1..256整数分频、精确与区间速率、LOAD脉冲与CM回读、单controller reservation、启用通道拒绝、写失败回滚、共享PLLD漂移拒绝以及释放写失败后的显式重试。4份反向控制全部被拒绝，完整clock回归、`--camera-boot` ARM64镜像及强制五API ELF零未解析。尚无escape/pixel组合或真机时钟验收。

Pi 4B DSI原生适配回归（2026-12-23）：`tests/video/test_dsi_native.c`验证活动DSI0/1精确窗口、IRQ、三路时钟ID、PM域、lane/非连续时钟、错误资源拒绝与无MMIO初始化；白名单只允许核心使用的寄存器，ID只读、全1读拒绝，并显式允许DSI1的0x8c只读ID越出DT长度一字，其他越界拒绝。通用DSI start/stop通过真实原生ops，4份反向控制全部被拒绝；完整video回归、`--dsi` ARM64配置与强制API ELF零未解析。尚无真实clock/power/GPIO/panel provider验收。

DSI三路时钟回归（2026-12-23）：`test_cprman_dsi_clock.c`扩展双CM寄存器模型，构造540MHz PLLD_PER，验证escape 4.8分数分频、pixel DSI-byte mux、两路CM运行态拒绝、escape窄区间ERANGE、三钟成功/回滚、CM漂移保留及释放重试、DSI0/1寄存器镜像。PLLD DSI反向控制增至8份并全部拒绝，完整clock回归与ARM64强制四API ELF零未解析；尚无power/GPIO/panel provider或真实时钟验收。

DSI板级会话回归（2026-12-23）：新增`tests/video/test_raspi4b_dsi.c`，直接
链接真实板级provider、native和通用DSI核心，以电源/CPRMAN会话桩及双variant
MMIO模型验证：bind/initialize无硬件访问；start顺序为电源快照→时钟初始化→
上电→三钟→ID→可选视频；视频DCS短写及1/2字节读只在活动端口转发；电源、
时钟、ID和视频各阶段失败保留FAULT/租约；stop三阶段失败均可由只读恢复链
继续，保留的CPRMAN lease会先归还且不重放获取；停止后可重新开始，IRQ上下文
无副作用。新增7份编译成功反向控制全部被拒绝；完整video回归、`--dsi`
864对象ARM64镜像及强制28 API ELF零未解析，默认镜像无DSI provider/native/
core入口。尚无真实panel、GPIO背光或显示验收。

DSI面板时序回归（2026-12-23）：新增`tests/video/test_dsi_panel.c`，以注入的
DCS/reset/supply/backlight/delay模型验证初始化无硬件访问、负例配置拒绝、
启停完整顺序、可选侧带缺省、命令参数/低功耗转发、无重放恢复、停止失败后的
阶段续清、重启和IRQ拒绝。DCS/timing失败保留FAULT；recover_close先清背光、
再断言reset并断电，绝不重发off/init序列。新增7份编译成功反向控制全部被
拒绝；完整video回归、`--dsi` 865对象ARM64镜像及强制33 API ELF零未解析，
默认镜像无面板会话入口。尚无具体panel表、DTB GPIO/regulator绑定或真机时序。

DSI错误中断回归（2026-12-23）：`test_dsi_irq.c`直接链接真实控制器与错误
owner，验证DSI0/1固定错误/超时掩码、无硬件初始化、attach→屏蔽→clear→INT_EN→
GIC最后开放顺序、精确W1C、GIC关闭、超时/非超时错误区分、pending/take/peek、
notify和recover解除owner；同时验证armed期间DCS/stop/uninitialize/recover返回
EBUSY、INT_EN漂移、停机时未处理错误、spurious IRQ、attach/enable/GIC错误、
MMIO清理失败及IRQ上下文。`test_raspi4b_dsi_irq.c`验证板级IRQ132/140和MMIO
窗口绑定、显式占有时序与attach失败。共新增11份编译成功反向控制且全部拒绝；
完整video回归、`--dsi` 867对象ARM64镜像及强制49 API ELF零未解析，默认镜像
无DSI IRQ入口。尚无真实GIC132/140触发、实际MIPI错误或显示验收。

DSI面板生命周期回归（2026-12-23）：`test_raspi4b_dsi_panel.c`以真实板级
lifecycle和通用panel核心连接DSI/IRQ会话桩，验证无硬件bind、DSI/IRQ绑定
一致性、视频→面板供电/复位/DCS/背光→可选IRQ顺序、反向停止、无侧带配置、
重启和关闭；同时覆盖DSI启动、面板DCS、IRQ启动、IRQ停止、面板停止与DSI
停止各阶段故障，确认恢复先解除IRQ、再只做面板侧带清理、最后恢复DSI，且
IRQ对象已清空后仍可重试下游失败。新增8份编译成功反向控制全部被拒绝；完整
video回归、`--dsi` 868对象ARM64镜像及强制54 API ELF零未解析，默认镜像无
lifecycle入口。尚无真实GPIO/regulator解析、panel表或硬件像素验收。

DSI面板资源回归（2026-12-23）：新增`dsi_panel_fixture.dts`及
`test_dsi_panel_resources.c`，使用真实DTB解析器检查匹配且link到活动DSI0的
面板、reset GPIO4 active-low、enable GPIO17 active-high、可选backlight phandle；
拒绝错误phandle/极性/header范围/长度、两种功能复用、禁用GPIO、禁用背光、
多活动匹配和不互惠endpoint；禁用或未连接匹配面板报告present/inactive，
输出仅在成功后发布。21个ASan/UBSan场景及7份源码反向控制全部通过；完整
video回归、`--dsi` 869对象ARM64镜像及强制55 API ELF零未解析，默认镜像无
资源入口。尚无pinctrl/GPIO/backlight硬件操作或真机验收。

DSI面板GPIO回归（2026-12-23）：`test_raspi4b_dsi_panel_gpio.c`直接链接真实
BCM2711 pinctrl lease/apply/output/restore/release，以MMIO寄存器模型验证无
硬件初始化、调用者latch断言、两引脚同组占用、active-high/low转换、初始
reset asserted/enable off预装、sideband reset/supply回调、恢复输入mux与原始
latch、单pin缺省、ALT/其他占用拒绝、IRQ拒绝、输出失败隔离和apply/restore
失败后的显式恢复。7份编译成功反向控制全部被拒绝；完整video回归、`--dsi`
873对象ARM64镜像及强制63 API ELF零未解析，默认镜像无入口。尚未真实写引脚、
绑定背光驱动或验收面板。

DSI显示组合回归（2026-12-23）：`test_raspi4b_dsi_display.c`以板级组合层连接
资源解析、DSI/IRQ、面板lifecycle和GPIO绑定桩，验证无硬件initialize只按
DSI→IRQ→GPIO→sideband→panel顺序构造；start严格GPIO acquire在前，panel
video/命令/IRQ在后；stop先panel链再restore GPIO；close健康后按panel/GPIO/
IRQ/DSI关闭。覆盖每层初始化失败、GPIO acquire或panel start失败、panel stop/
GPIO restore失败及panel recovery、GPIO recovery的分段重试，已完成后阶段不
重放。7份编译成功反向控制全部被拒绝；完整video回归、`--dsi` 874对象ARM64
镜像及强制68 API ELF零未解析，默认镜像无入口。尚无实际DTB自动命令表、背光
驱动、TE、显示合成或真机验收。

DSI面板背光回归（2026-12-23）：资源模型增至28场景，验证pwm-backlight、
PWM0/1精确phandle、16字节pwms、channel0/1、非零period和0/1极性，并拒绝错误
长度/通道/周期/极性/控制器及禁用节点。`test_raspi4b_dsi_panel_backlight.c`
以PWM session模型验证无硬件初始化、显式max clock、实测parent周期舍入与范围、
全亮/零占空、反相、restore保留session、正常close、open/status/apply/restore
失败及fault session的recover_close。7份编译成功反向控制全部被拒绝；完整
video回归、`--dsi` 882对象ARM64镜像及强制75 API ELF零未解析，默认镜像无
入口。背光适配器尚未接入显示组合，也无真实PWM/背光测量。

DSI背光组合回归（2026-12-23）：`test_raspi4b_dsi_panel_backlight.c`新增
release保留描述符、关闭PWM会话并允许重新acquire；
`test_raspi4b_dsi_display.c`验证backlight存在时initialize顺序、start在GPIO
后acquire PWM、stop在panel后release PWM再restore GPIO、close清空backlight、
PWM acquire/release失败后的分段恢复和重试。display反向控制由7份增至11份，
全部被拒绝；完整video回归、`--dsi` 882对象ARM64镜像及强制76 API ELF零未
解析，默认镜像无入口。尚无真实PWM/背光、自动面板命令或像素验收。

BCM2711 HVS5扫描核心回归（2026-12-23）：新增默认关闭的BCM2711_HVS及
`test_hvs.c`。主机模型逐字核对XRGB8888/ARGB8888的HVS5控制字、8字平面
DList加END、POS/CTL/PITCH/指针编码、三份COB分区、三通道全禁用预检以及
reset→尺寸→背景→DList→enable-last写入顺序；覆盖尺寸/stride/对齐/32位
地址越界、两格式alpha/背景、健康stop快照还原、写失败、回读腐蚀、预检读
失败、停止失败和仅向前恢复。10份源码反向控制全部被拒绝；完整video回归、
`--hvs` Clean ARM64构建845步、普通/强制6 API ELF零未解析及默认/普通镜像
隔离通过。尚无HVS板级资源、clock/power/IRQ、PixelValve、KMS或真机像素，
`hardware_verified=false`，全部20类硬件目标仍未完成。

Pi 4B HVS时钟/MMIO会话回归（2026-12-23）：`test_raspi4b_hvs.c`验证active
资源绑定、HVS控制/DList白名单、错误framebuffer在claim前拒绝、clock
init/acquire/enable先于HVS写入、HVS disable/restore先于clock restore、
写腐蚀/clock失败/停止失败的分段恢复和中断上下文拒绝。9份源码反向控制
全部被拒绝；完整video回归、Clean `--hvs` 857步ARM64镜像及强制14 API ELF
通过，默认/普通镜像无HVS自动入口。显式镜像包含firmware discovery/clock
provider但不调用HVS会话；独占core clock共享限制、PixelValve/IRQ和真机像素
仍缺，`hardware_verified=false`。

BCM2711 PixelValve DSI时序回归（2026-12-23）：`test_pixelvalve.c`逐字核对PV0/
DSI0与PV1/DSI1的24bpp格式、FIFO阈值46、DSI时钟选择、no-swap mux、普通/
双时钟消隐与HACT_ACT，以及CONTROL.EN→V_CONTROL.VIDEN最后启用顺序。模型
还覆盖占用拒绝、字段/溢出校验、20ms停止等待、快照还原、读写/延迟失败和
仅向前恢复；9份源码反向控制全部被拒绝。完整video回归、Clean `--hvs`
ARM64 858步、强制21 API ELF通过，默认/普通镜像无PixelValve自动入口。尚无
板级资源/MMIO绑定、IRQ/vsync/page-flip、隔行、通道组合或真机像素，
`hardware_verified=false`。

Pi 4B PixelValve资源回归（2026-12-23）：`test_raspi4b_pixelvalve_resources.c`
以25个libfdt场景核对PV0..PV4窗口、共享IRQ140的PV1/PV4、当前DTB disabled
状态、静态HVS输出/通道掩码/FIFO/PPC以及clock/reset/power所有权拒绝；7份源码
反向控制全部被拒绝。完整video回归、Clean `--hvs` 859步ARM64及强制22 API
ELF通过，默认/普通镜像无PixelValve自动入口。尚无板级MMIO包装/通道组装、
IRQ/vsync、HDMI/VEC或真机像素，`hardware_verified=false`。

HVS输出路由后续回归（2026-12-23）：`test_hvs.c`新增output0/1/3/4/5五组mux、
固定通道约束和快照恢复检查；HVS反向控制由10份累计增至14份并全部被拒绝。

Pi 4B PixelValve直接MMIO回归（2026-12-23）：`test_raspi4b_pixelvalve.c`验证
PV0/PV1固定profile/variant、九寄存器白名单、全1读、ARM64 20ms delay、中断
上下文拒绝、写失败恢复和close停止顺序；7份会话反向控制全部被拒绝。

Pi 4B DSI管线组合回归（2026-12-23）：`test_raspi4b_dsi_pipeline.c`验证
HVS→DSI/面板→背光灭→PV→背光亮和逆序停止，framebuffer/时序一致、各阶段
失败保留、分段恢复、背光未取得所有权时恢复不触碰，以及close顺序；8份反向
控制全部被拒绝。完整video回归、`--dsi-pipeline` Clean ARM64 889步及强制
33 API ELF零未解析通过，默认/普通镜像无自动管线入口。尚无硬件真机像素、
自动时钟推导、IRQ/vsync/page flip、KMS或HDMI/VEC，`hardware_verified=false`。

Pi 4B DSI管线DMA表面回归（2026-12-23）：`test_raspi4b_dsi_pipeline.c`增加
映射表面适配场景，核对BGR ignored→XRGB、enabled→ARGB、bus地址/pitch传递、
RGB与reversed alpha拒绝、尺寸/非活动/flush失败处理及flush→HVS顺序；管线
反向控制累计12份均拒绝。显式构建现编入framebuffer与surface，Clean
`--dsi-pipeline` 891步、完整video回归及强制34 API ELF零未解析通过；默认/
普通镜像无自动管线入口。尚无IRQ/vsync/page flip/TE、KMS或真机像素，
`hardware_verified=false`。

PixelValve事件与共享中断回归（2026-12-23）：`test_pixelvalve_events.c`覆盖
INTEN快照/未拥有位拒绝/W1C精确清除/延迟pending/take/故障恢复；
`test_pixelvalve_irq.c`验证PV1/PV4只有一个GIC142 handler、共享enable覆盖
证明、双路ISR、虚假中断屏蔽和分段清理；`test_raspi4b_pixelvalve_irq.c`核对
真实GIC白名单与会话/事件绑定；管线测试新增DSI0 VSync、DSI1显式quiet、
未取事件阻止stop、中断故障恢复及停止前解绑顺序。7份事件、6份路由、6份
原生绑定和4份管线VSync反向控制全部拒绝；完整video回归、Clean
`--dsi-pipeline` 894步及强制65 API ELF零未解析通过。尚无真机GIC/时序波形、
page flip/KMS或物理像素，`hardware_verified=false`。

PixelValve全五路profile回归（2026-12-23）：扩展`test_pixelvalve.c`与板级测试，
逐字验证HDMI0/HDMI1的2ppc、FIFO238/32和clock-select 1，VEC的clock2和双时钟，
隔行偶数场延迟与NTSC htotal858 odd-field-first，以及even寄存器快照恢复；
同时拒绝HDMI双时钟、错误PPC和64-bit边界错误映射。板级包装覆盖五个
地址/IRQ/profile和隔行/INTEN寄存器白名单；PixelValve反向控制累计12份均
拒绝。完整video回归、Clean `--dsi-pipeline` 894步及强制65 API ELF通过；尚无
HDMI/VEC encoder或真机像素，`hardware_verified=false`。

BCM2711 VEC复合视频核心回归（2026-12-23）：新增默认关闭的`BCM2711_VEC`与
显式`--vec`构建入口。`test_vec.c`逐字覆盖NTSC、NTSC-443、NTSC-J、PAL、
PAL-60、PAL-M、PAL-N和SECAM的普通/隔行配置、858/864行约束、BCM2711 DAC
配置、可选定制子载波、reset→公共配置→模式→DAC上电→最后VEC_EN写序、健康
快照还原，以及忙碌、全1读、读写、回读腐蚀、停止失败和仅向前恢复。9份源码
反向控制全部拒绝；完整video回归、Clean `--vec` ARM64 845步、强制7 API ELF
零未解析及默认/普通镜像隔离通过。尚无板级VEC资源/时钟/电源、PV3/HVS组合、
复合显示波形或真机验收，`hardware_verified=false`，全部20类硬件仍未完成。

Pi 4B VEC运行时回归（2026-12-23）：`test_raspi4b_vec_resources.c`以34个
libfdt场景核对活动资源、窗口、IRQ155、clock15、power domain7、所有字段错误、
disabled/absent和真实原厂DTB；`test_raspi4b_vec.c`核对16偏移白名单、
power/clock/MMIO写入顺序、原频率与启停状态快照、108MHz精确确认、显式范围、
start九类失败、stop漂移与各类失败、recover失败重试及中断拒绝。9份资源和
12份会话源码反向控制全部拒绝；完整video回归、Clean `--vec` ARM64 863步、
强制14 API ELF零未解析及默认/普通镜像隔离通过。尚无VEC IRQ、PV3/HVS、
复合波形或真机验收，`hardware_verified=false`，全部20类硬件仍未完成。

HVS/PV3/VEC组合管线回归（2026-12-23）：`test_raspi4b_vec_pipeline.c`验证
固定HVS output1/channel1、PV3及VEC模式/时序/尺寸校验、HVS→VEC prepare→
PV3→VEC enable写序、反向stop、surface BGR/alpha映射与硬件前整表面flush、
start/stop故障矩阵、分段恢复和恢复失败重试。11份组合源码反向控制全部拒绝；
完整video回归、Clean `--vec-pipeline` ARM64 872步、强制25 API ELF零未解析
及默认/普通镜像隔离通过。尚无PV3 IRQ/VSync、HPD/模式策略、复合波形或真机
验收，`hardware_verified=false`，全部20类硬件仍未完成。

VEC管线VSync回归（2026-12-23）：`test_raspi4b_vec_pipeline.c`新增完整链路
活动后arm PV3 VFP_START、GIC IRQ138初始化/attach/enable顺序、事件take、
pending阻止disarm、反向清理、stop先disarm、enable失败后的router fault与
按VEC输出→PV3→HVS→VEC资源的前向恢复。组合反向控制累计18份均被拒绝；
完整video回归、Clean `--vec-pipeline` ARM64 875步及强制28 API ELF零未解析
通过。尚无真实GIC138/波形、page flip、HPD/模式策略、KMS或真机复合输出验收，
`hardware_verified=false`，全部20类硬件仍未完成。

Pi 4B HDMI资源回归（2026-12-23）：`test_raspi4b_hdmi_resources.c`以24个
libfdt场景验证HDMI0/HDMI1每路十个精确窗口、六条L2中断、L2/GIC parent、
DVP reset/时钟、firmware clock 13/14、27MHz固定时钟、DDC窗口/频率和音频
DMA描述符，并核对原厂disabled DTB。6份源码反向控制全部拒绝；完整video回归、
Clean ARM64 `--hdmi-resources` 845步及默认镜像零未解析通过。尚无HDMI控制器、
HPD/EDID/DDC、音频、KMS或真机显示验收，`hardware_verified=false`。

BCM2711 HDMI观察核心回归（2026-12-23）：`test_hdmi_core.c`验证十窗口绑定、
端口/空指针/未对齐/溢出拒绝、精确回读修订和hotplug、bit0语义、全1/负错误/正
错误原子失败，以及重复初始化与注销；4份源码反向控制全部拒绝。完整video
回归、Clean `--hdmi-core` ARM64 845步、强制3 API ELF零未解析和默认镜像隔离
通过；尚无真机HPD/修订读取或HDMI输出，`hardware_verified=false`。

Pi 4B HDMI显式时钟观察回归（2026-12-23）：`test_raspi4b_hdmi.c`验证十窗口
绑定、原生两偏移白名单、clock13 init/acquire/enable/get-rate/MMIO/restore顺序、
零频率不触MMIO、原启停状态恢复、读写/时钟失败及恢复重试；6份反向控制全部
拒绝。完整video回归、Clean `--hdmi-observe` ARM64 857步及强制9 API ELF通过；
尚无真机HDMI读取或显示输出，`hardware_verified=false`。

HDMI安全停流回归（2026-12-23）：`test_hdmi_core.c`与`test_raspi4b_hdmi.c`
新增HD DVP_CTL清零/DVP clock-stop置位写序、回读腐蚀、逐写失败和幂等恢复，
以及板级clock13所有权在core failure到recover期间的保留。核心与会话各7份
反向控制全部拒绝；完整video回归、Clean ARM64 857步及强制12 API ELF通过。
尚无PHY/外部reset登记/clock14/DDC或真机输出，`hardware_verified=false`。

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

HDMI调度器测试阶段（2026-12-23）：新增端口0/1 VID_CTL偏移、同步极性、已有
HDMI模式拒绝、HDMI_ACTIVE超时、调度器/VID_CTL写失败、部分快照恢复、中断
上下文拒绝、活动状态保护和板级时序/PHY前置条件测试。完整video套件在
ASan/UBSan下通过，5份调度器反向控制与11份板级反向控制全部被拒绝；
Clean `--hdmi-observe` ARM64 859步、强制2 API ELF零未解析及默认镜像
符号隔离通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-scheduler-20261223-arm64`。
尚无PixelValve/HVS组合、DDC/EDID、音频、KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI输出组合测试阶段（2026-12-23）：新增`test_raspi4b_hdmi_pipeline`，覆盖
HDMI0/HDMI1到HVS output4/5、PV2/PV4的映射，启动/停止依赖顺序，stage失败
恢复后重新启动，surface尺寸/色彩/Gamma拒绝、中断上下文和重复调用。完整
video套件在ASan/UBSan下通过，11份HDMI pipeline反向控制全部被拒绝；
Clean `--hdmi-pipeline` ARM64 869步、强制6 API ELF零未解析及默认镜像符号
隔离通过；证据位于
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

USB存储BOT恢复阶段（2026-12-24）：`test_raspi4b_usb_storage.c`新增CSW故障后的显式`raspi4b_usb_storage_reset`会话，核对一次class reset、两条clear-halt/status、无命令重放、SCSI未就绪、重新probe后读取成功；另有无会话、缺owner和未绑定setup三类拒绝控制。完整`tests/usb/run_tests.sh`、配置隔离、启用863步和默认844步ARM64构建通过，恢复符号仅进入启用镜像。

PCIe能力发现阶段（2026-12-24）：`tests/pcie/test_capabilities.c`覆盖 capability链、MSI 32/64 address/data、MSI-X table/PBA、INTx line/pin、坏指针/非对齐/环路/无终止和读错误；`test_brcmstb.c`覆盖真实16位配置适配器。USB存储启动测试核对 `PCIEBRINGUP CAP` 输出。完整PCIe/USB回归、配置隔离、启用864步和默认844步ARM64构建通过，没有中断启用或真机验收。

Watchdog显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_WATCHDOG_CLI`与`--watchdog-cli`专用构建。`wdt status|open|timeout|start|feed|stop|close`只操作已注册的`/dev/watchdog0`；timeout限制1000..60000ms，feed为1..16次有界keepalive，stop/close始终尝试关狗，失败保留错误供显式关闭，启动时不访问或启动看门狗。完整watchdog回归（新增shell单元及4项反向控制，原有PM、设备、guard、共享期限与故障测试）、配置隔离、清洁`--watchdog-cli`853步和默认844步ARM64构建、启用镜像含wdt命令与PM/设备入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-cli-20261224-arm64`。尚无真实看门狗超时复位、暂停/停止、硬件寄存器异常、长时间guard共存或复位后启动恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RNG显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_RNG200_CLI`与`--rng-cli`专用构建。`rng status|open random|urandom|read bytes|close`只打开已注册的已播种`/dev/random`或`/dev/urandom`；读取1..4096字节并只输出长度、CRC32，不打印随机字节；命令不访问原始RNG200寄存器、不重新播种、不自动恢复或启动时采样。完整RNG200回归（新增shell单元及反向控制，原有RNG200、会话、ChaCha20、随机设备、DTB与配置模型）、配置隔离、清洁`--rng-cli`850步和默认844步ARM64构建、启用镜像含rng命令与随机生成器入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng-cli-20261224-arm64`。尚无真实RNG200播种、熵质量/健康字统计、随机节点连续读取、端口复用、断电/低功耗或长期并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Framebuffer显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_FRAMEBUFFER_CLI`与`--framebuffer-cli`专用构建。`fb status|open|fill RGB32HEX|color R,G,B[,A]|blank mode|close`只打开已注册的`/dev/fb0`，通过真实framebuffer ioctl读取宽高、pitch、bpp、长度及`FBIOGET_VSCREENINFO`位域；`fill`以1024字节分块沿真实write路径填满帧缓冲，由设备层逐次flush，`color`只按设备报告的RGB/RGBA位域转换8位分量，alpha字段存在时必须显式给出alpha，拒绝未知格式、越界分量和偏移；`blank`只调用设备公开的`FBIOSET_BLANK`路径，不猜颜色偏移、不修改显示模式。完整video回归（新增framebuffer shell单元、12项shell反向控制和既有HVS/HDMI/DSI/frame设备测试）、配置隔离、清洁`--framebuffer-cli`857步和默认844步ARM64构建、启用镜像含fb命令与framebuffer入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-fb-color-cli-20261224-arm64`。尚无真实HDMI/DSI显示、HPD/DDC、物理像素、颜色布局、刷新/VSync或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。


GPIO显式字符读写阶段（2026-12-24）：`RASPI4B_GPIO_CLI`的`gpio open`在节点注册后打开对应`/dev/gpioN`，新增`gpio read`与`gpio write 0|1`经真实`GPIOC_READ/WRITE`执行；输入引脚写由字符设备返回`EPERM`，未打开、非法值、ioctl错误和文件关闭失败均显式返回并保留会话。`close`与`recover`改为先关闭文件，再关闭节点和IRQ路由，避免字符设备打开引用阻止节点注销。完整GPIO回归（新增5项shell反向控制及文件故障、关闭顺序和输入写拒绝测试）、配置隔离、清洁`--gpio-cli`854步和默认844步ARM64构建、启用镜像含GPIO命令/节点/字符设备注册入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-io-cli-20261224-arm64`。尚无真实GPIO2..27排针电平、逻辑分析仪、GIC145/146边沿、任务信号或高负载并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI bulk端点关闭阶段（2026-12-24）：公共xHCI新增`xhci_bulk_close`，只退役一个已归属的bulk endpoint；Running先Stop、Halted先Reset、Stopped直接继续，核对Stopped后用Drop-only Configure Endpoint并确认Disabled，成功才清空端点对象、保留的ring和数据映射。该路径不重加端点、不发USB控制请求、不改Slot/配置/其他端点；任何阶段失败保留对象/ring/数据并隔离设备，重复关闭拒绝，直至显式Slot close或确认Halted。完整USB回归新增关闭单元（4个成功退役、7阶段故障、12预检/状态拒绝、5项源码反向控制）及既有HID/存储启动测试、配置隔离、清洁`--xhci-test`862步和默认844步ARM64构建、启用镜像含`xhci_bulk_close`符号、默认镜像无该符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-xhci-close-20261224-arm64`。尚无真实USB bulk端点关闭、设备类生命周期、物理热插拔或恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI主控制器组末延迟阶段（2026-12-24）：`BCM2711_SPI_MASTER`现在只在CS组最后一段（`deselect=true`）接受`spi_trans_s.delay`；组内delay、控制器delay、hwfeat和cmd仍明确拒绝。组末delay在整组数据成功结束后使用同一绝对期限、单调时钟和relax回调有界等待，拒绝时钟冻结/倒退和剩余期限不足，失败不产生额外CS边沿、不重放数据且保留已完成组计数；所有组末delay总和在MMIO/分配前预检，超过本次期限直接`-ETIMEDOUT`。完整SPI回归（master固定/上限时钟各996用例、5项新源码反向控制、SPI设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SCLK/CS波形或逻辑分析仪验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI字符层组末延迟传递阶段（2026-12-24）：`SPI_DRIVER`的`SPIIOC_TRANSFER`预检现在只放行CS组末的`spi_trans_s.delay`并要求原样传给下层，组内delay继续返回`-ENOTSUP`。字符层不复制、不等待、不拆组、不重放，继续检查长度、地址、指针别名和可选字段；合法组末delay可以由`BCM2711_SPI_MASTER`的有界期限路径执行。完整SPI回归（新增3项字符层源码反向控制，原有SPI master 992用例、设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SPI排针、CS/SCLK时延或外设接收验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

GPIO显式信号注册阶段（2026-12-24）：`gpio open`后的`gpio signal SIG`和`gpio unsignal`通过真实`/dev/gpioN`调用`GPIOC_REGISTER/UNREGISTER`，只接受1..63信号号并把任务信号槽、中断类型和回调可用性检查留给字符设备。未打开、空/越界信号号、下层错误均显式返回；`close`先关闭文件再撤销节点/IRQ路由。完整GPIO回归（新增4项信号反向控制，原有9项shell反向控制及GPIO核心/设备/节点/IRQ测试）通过；尚无真实GIC145/146边沿、任务信号投递或排针接线验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²C组合传输阶段（2026-12-24）：`i2c xfer TXHEX RXCOUNT`在已打开会话上发起一次二消息事务，第一段写带`I2C_M_NOSTOP`，第二段带`I2C_M_READ`，由底层BSC master保持片选并执行repeated START；写/读长度均限制1..32字节，全部参数在ioctl前校验。命令不扫描、不拆为独立STOP事务、不自动重试，错误和既有失败恢复语义原样传播。完整I²C回归（新增xfer单元及8项shell反向控制、BSC 691/1556 MMIO场景、master STOP/NOSTOP/NOSTART、总线676故障与资源81场景）通过；尚无真实目标ACK、排针电平、repeated START波形或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

UART modem等待与中断计数阶段（2026-12-24）：`uart wait cts`在已打开会话上调用真实`TIOCMIWAIT`，只接受`cts`并使用配置的timeout作有界等待；`uart counters`调用`TIOCGICOUNT`，只输出真实CTS、收发、帧错误、溢出、校验、break和缓冲溢出计数，不制造未接线的DTR/DSR/DCD/RI数据。两者未打开、参数错误和下层错误均显式返回，`uart open`后的config/session恢复语义不变。完整serial回归（新增2项shell反向控制，原有UART核心/IRQ/RX/设备/manager和shell回归）通过；尚无真实CTS边沿、GIC153 modem等待、计数准确性或排针电平验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

`test_arm64_stack_frame_unit.sh` 用假 `objdump` 对栈帧门禁做正负向控制：
报告
`mov x12,#0x4030; sub sp,sp,x12` 的 16432 字节栈帧必须被拒并输出
`stack frame too large`，32 字节栈帧必须通过。它只验证门禁脚本自身，
不替代真实镜像检查。

Framebuffer早期预留失败诊断与地址归一化（2026-12-25）：
`test_framebuffer.c`新增physical、`0x40000000` alias和`0x80000000`
非法形式的回归，`test_platform.c`与`test_bus.c`改为让fixture返回firmware
物理地址并核对归一化后的DMA地址。`test_rpi4b_hardware_ram.py`新增可重复
`--shell-command`，在诊断shell出现后、恢复SD安全标记前执行显式命令；
`test_rpi4b_hardware_ram_unit.py`验证命令顺序与恢复屏障。完整video回归、
构建配置隔离和`--framebuffer-cli` ARM64镜像构建通过；真机首次运行PANIC
记录已归档，修复后的真机命令序列尚未执行，`hardware_verified=false`。

Framebuffer真实DTB拓扑与release响应回归（2026-12-25）：`fixture.dts`改为
真实Pi 4的`fb -> firmware -> mbox`两级链路，`test_platform.c`新增直连
mailbox、错误mboxes与禁用firmware三类拒绝；mailbox反向控制新增零长度
release响应不带成功位但仍有效的形态，并保留非零/异常响应拒绝。完整video、
mailbox与构建配置隔离测试通过；真机配置已执行但清理不确定，修复镜像
需物理断电后复验，尚不能标记全硬件完成。

Framebuffer原始响应诊断回归（2026-12-25）：`test_properties.c`验证详细接口在成功、外层失败、tag长度错误和超时下保留原始字段；`test_framebuffer.c`验证配置/几何失败与release详细快照；`test_platform.c`验证早期预留失败快照和清理结果。完整video、mailbox与构建配置隔离测试通过；该诊断只增加主机证据，不替代GLOBAL_EN物理断电后的真机验收。

DMA scatter-gather回归（2026-12-25）：`test_dma.c`验证三段控制块链、普通与Lite长度、控制块/源/目的重叠、轮询超时与寄存器错误复位、完成事件锁和目的缓存失效；`run_tests.sh`新增4份反向控制。`--dma-test`镜像包含同一段80字节真机校验，尚未获得真机证据。

PCIe MSI板级适配器回归（2026-12-25）：新增`test_raspi4b_pcie_msi_board.c`，验证DTB第二路MSI IRQ、GIC attach/enable/detach、真实向量分发、构造不访问硬件、attach/detach失败恢复及活动对象close拒绝；`tests/pcie/run_tests.sh`新增3份反向控制。`--pcie-msi-test` ARM64镜像包含板级适配器符号并输出`PCIEBRINGUP MSIBOARD`，尚无真机证据。
