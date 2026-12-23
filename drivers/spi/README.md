# BCM2711 normal SPI

`bcm2711_spi.c` 适配 Apache NuttX 的字节 FIFO 收发路径，保留 ASF
Apache-2.0 声明。固定参考版本为
[`6aa0d42834fc9ef61278eb396ad535ab3d4a67ea`](https://github.com/apache/nuttx/commit/6aa0d42834fc9ef61278eb396ad535ab3d4a67ea)：

- [`arch/arm64/src/bcm2711/bcm2711_spi.c`](https://github.com/apache/nuttx/blob/6aa0d42834fc9ef61278eb396ad535ab3d4a67ea/arch/arm64/src/bcm2711/bcm2711_spi.c)，
  SHA-256 `f8550378af1fcd8271416e015ba13eaee9f4f23763027cdb3cde31bd5aa905bf`。
- [`hardware/bcm2711_spi.h`](https://github.com/apache/nuttx/blob/6aa0d42834fc9ef61278eb396ad535ab3d4a67ea/arch/arm64/src/bcm2711/hardware/bcm2711_spi.h)，
  SHA-256 `341d59d8d87fcecf129a9e1c55d2bce4806af13b0b0165c30a189eaac333bf59`。

寄存器与轮询协议另核对官方
[`BCM2711 ARM Peripherals`](https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf)
第9章、表159–165、§9.6.1；本阶段全文SHA-256为
`d6e16ea089a1716e80621f99a26e130a2379f0a81d945dc22e4f80dc49dcdc78`。
模型按官方描述使用64字节FIFO，不沿用上游header中的16字节常量；
生产核心只按TXD/RXD访问，不依赖固定FIFO深度。

`CONFIG_BCM2711_SPI` 默认关闭，限制单核ARM64 flat，仅编译公共控制器
核心。正常SPI0/3/4/5/6与AUX SPI1/2、SPI slave不是同一控制器；
本模块不支持后两类。BSP现有独立的纯DTB资源校验，仍没有实际映射、时钟或pin provider、
OS `spi_dev_s` 适配、设备节点、启动/CLI调用、外设绑定或新增真机证据。
不能由核心编译/模型通过宣称SPI排针可用。

接口和资源契约：

- 对象零初始化、常驻且不能复制，所有API由拥有者串行化。MMIO、barrier、
  now_us和relax回调必须有界且不重入；写失败仍可能已经作用于硬件。
  BSP先校验活动DTB、唯一至少`0x18`映射、排他且静默的控制器、外部接线、
  整组pin lease和持续固定父时钟。瞬时观测或firmware max值不是clock
  lease。FAULT期间仍保留全部资源；不会默认使用150 MHz。
- initialize只读CS/CLK/DLEN/LTOH/DC，仅接受停机、active-low普通SPI、
  没有DMA/IRQ/LoSSI/双向模式、RX为空及TX有空间的状态。只读寄存器不能
  证明TX完全为空；BSP必须确认没有其他owner或待处理事务。未知状态不清理，
  不改变节点、时钟、mux或GPIO。uninitialize同样只读核对完整原配置。
- transfer为单个连续片选区间，native active-low CS0/1，8位MSB first，
  mode0..3，长度1..65535。tx=NULL发送`0xff`，rx=NULL仍排空RX而不存储；
  两者均NULL可显式产生指定长度时钟。支持tx==rx原地交换，拒绝部分重叠、
  地址范围溢出和非法参数。调用者不得并发修改描述符/tx内容，允许核心在
  原地交换时通过rx写回；rx/result不得与控制器、回调表或其他输出重叠。
- 分频向上取偶数，DIV=2..65536，65536编码为0；实际SCLK不超过请求值。
  actual_frequency是固定父频率计算值向下取整，frequency_ceiling向上取整，
  都不是电气测量。BSP还须满足APB及指定外设的频率、电气和CS时序要求。
- 先只读核对全部原配置，未知漂移只隔离、不写硬件。随后写并读回CLK，
  同时CLEAR/TA后，核对TA/模式/片选才写FIFO；不会在TA=0向FIFO写字节，
  避免误写打包的DLEN/CS。用TXD/RXD推进且始终排空接收，收齐完整请求、
  无额外RX字节且DONE后才成功。中间FIFO耗尽的DONE不代表整个请求完成。
- 总期限1..1000000微秒；每次MMIO前后检查同一个绝对期限、时间倒退和有限
  操作预算。冻结时钟不会无限阻塞，超过期限才取回的字节不发布。
  长请求必须落在期限/预算内，否则失败。
- 每次尝试改动后都用独立10 ms/操作预算清理：清TA并读回确认模式停机，
  才清FIFO、恢复CLK/DLEN/LTOH/DC，再精确核对完整原配置及空RX。停止写入
  丢失/读回错误时不继续改配置。恢复不确定返回EUCLEAN并保留FAULT；
  后续transfer/uninitialize拒绝，只有owner确认归属并修复故障后才能显式
  recover。recover仅停机/恢复，不重放传输或自动重试外部事务。
- result分别保留传输错误、清理错误和restored；tx_bytes只计已确认接受的
  FIFO写，不能证明从设备收到了这些字节，失败写也可能实际多发。
  rx_bytes及rx前缀是已发布完整字节，失败不撤销已产生的外部时钟/CS边沿/
  读写副作用。寄存器恢复不证明外设内部状态、实际线电平或电气时序已恢复。

`bash tests/spi/run_tests.sh` 运行真实核心和独立设备侧FIFO/移位模型，
ASan/UBSan覆盖494场景：四模式/两片选、1..65535长度、64字节TX/RX满载、
原地/dummy/discard、分频边界、19个请求拒绝、25个只读准入拒绝、
37处MMIO故障的两种写入结果、五个初始化读失败，以及超时/时钟冻结/
倒退/晚字节/额外RX/丢写和显式恢复。测试不使用真实MMIO或外设。
16种错误变体有独立前后基线，具体结果及ARM64库/ELF边界见硬件指南。

后续按实际DTB补normal SPI运行时资源归属、稳定时钟和pin生命周期、OS master/
设备入口，再用指定外设及逻辑分析仪验收片选连续性、模式/速率、收发及
失败恢复。IRQ/DMA、多段跨调用片选、active-high/GPIO片选、LSB first、
非8位、3-wire、LoSSI、AUX和slave仍是独立缺项。


`CONFIG_RASPI4B_SPI_RESOURCES` 默认关闭，独立于公共MMIO核心，只依赖
DEVICE_TREE/LIBC_FDT。`raspi4b_spi_resources` 验证Pi 4B的启用normal
SPI0/3/4/5/6，接受 `brcm,bcm2835-spi` 或 `brcm,bcm2711-spi`，拒绝
AUX及其他控制器；核对唯一CPRMAN VPU clock20、GPIO provider、GIC150
level-high、精确地址及 `0x18..0x200` 范围。输出保留原始GPIO长度，
不扩映射、不触发pinctrl的独立窗口策略。

外设必须显式有1..2个启用子节点，每个有compatible、CS编号和非零
spi-max-frequency；只描述8位、MSB-first、mode0..3和单lane能力，未知
`spi-*`能力/时序拒绝。devices[]按CS索引，device_mask表示有效项；缺失
node为-1，最大频率只是外设限制，不证明可达到或已取得稳定父频率。
只接受native active-low CS0/1，cs-gpios可缺失或含零占位；非零GPIO
specifier、slave、active-high/LSB/3-wire/dual/quad均拒绝。

按官方手册表94校验35条normal SPI信号路由。SPI3..6的data/CS0为ALT3，
CS1为ALT5，不能把整组误设为ALT3。signals[]按MISO/MOSI/SCLK/CS0/CS1
排序，signal_mask指示存在项；必须有三根数据/时钟和所有启用外设的CS。
非排针路线仅是SoC描述，不授予固件/SD/RGMII等引脚的占用权。旧brcm和
通用pin组、pull归一化、所有其他启用节点的全部pinctrl状态、GPIO consumer/
hog、直接/soc MMIO重叠由 `raspi4b_bus_dtb` 与I²C共享；未知电气设置、
祖先禁用、歧义provider和exclusive-end溢出均保守拒绝。失败不发布结果，
始终不改DTB；静态声明无冲突仍不构成运行时controller/clock/pin lease。

绑定定义参考Linux v6.12的
[`brcm,bcm2835-spi.yaml`](https://github.com/torvalds/linux/blob/v6.12/Documentation/devicetree/bindings/spi/brcm%2Cbcm2835-spi.yaml)
（SHA-256 `736f822f51f19cc4dc98d6beaaed7e6cd81b76772ccdb0121d1f6f66b0b2b940`）及
[`spi-controller.yaml`](https://github.com/torvalds/linux/blob/v6.12/Documentation/devicetree/bindings/spi/spi-controller.yaml)
（SHA-256 `08a781edd890e63a7cfca753d156a81e7862739cc03dc4d9daf3451eec220551`）；
只参考协议与绑定，未复制GPL实现。BSP校验是SinxOS自有Apache-2.0代码。

同一SPI测试脚本另运行105个独立只读DTB用例，传入基础DTB可扩展为130个。
真实基础SPI0禁用且使用GPIO CS，SPI3..6禁用且没有外设子节点，CS pin均
为GPIO output；只在主机内存构造native-CS/测试外设变体，继续拒绝未修补的
UART pinctrl占位。成功变体临时在内存禁UART，绝不作为部署DTB或接管许可。
构建/反向控制证据见硬件指南。没有实际SPI调用、OS节点或新真机验收。


`CONFIG_BCM2711_SPI_MASTER` 默认关闭，要求 `BCM2711_SPI` 和
`SPI_EXCHANGE`、单核ARM64 flat。`bcm2711_spi_master_*` 是SinxOS自有的
Apache-2.0任务序列接口，使用本仓库现有 `spi_sequence_s`/`spi_trans_s`
描述符，直接返回负errno。未发布 `spi_dev_s` 或实现通用 `spi_transfer`：
现有vtable的select/exchange没有传输错误返回值，不能用本核心的一次CS
事务冒充跨调用select/send/exchange的完整语义。此接口也不注册字符节点。

初始化须显式给1..2个设备：完整OS ID、native CS、固定mode和最大频率。
ID按32位精确匹配，不从低位推测CS；ID和CS各自唯一。BSP仍须取得实际
controller/clock/pin资源并确认接线，设备表不能替代DTB资源或外设授权。
请求须匹配配置mode、8位、非零且不超过设备限制的频率；最多16个非空
片段、总计65535字节。每个deselect=true结束一个连续CS组，最后一段必须
显式deselect，不跨API调用保持CS。组末片段可设置`spi_trans_s.delay`，在
该CS组成功结束后使用同一个绝对期限和单调时钟有界等待；等待期间时钟
冻结、倒退或剩余期限不足均失败，不追加CS边沿或重放数据。组内delay、
控制器delay参数、hwfeat以及cmd=true拒绝；cmd=false仅用于普通SPI数据，
不操作额外command/data GPIO。
SPI_DRIVER、通用外设类驱动和非8位/其他时序仍未由本模块实现。

所有描述符、模式/速率、分组、地址溢出及接收目标别名在MMIO和申请内存前
完整预检。调用者须保持描述符和有效数据缓冲不被并发修改；接收不能覆盖
master/序列/描述符。最多申请两个各65535字节的CPU缓冲，任一失败均无MMIO。
所有TX在首个CS前快照，NULL填ff，支持原地、部分和跨片段TX/RX重叠；按组
合并发送，同组不提前松CS。仅完整已接收字节按描述符顺序回填，重叠RX以
后续已收到的数据为准，失败后缀保持原值。PIO返回后没有DMA引用临时缓冲，
即使core FAULT也可释放CPU内存，实际controller/pin/clock资源继续保留。

整个请求共用从计划/分配前开始的绝对wire期限，每组停机恢复有独立有界
预算；前组清理耗时不会给后组重新提供整份期限。包装后的每次时钟读取都
检查倒退，发现后不再进行新的MMIO；若影响core清理，保持FAULT直到owner
修复原因并显式recover。失败不重放，tx/rx计数和完整成功组/片段分别报告。
`last/error`属于最近取得锁且进入处理的请求，锁前拒绝/隔离可能保留旧结果；
并发客户端应以每次返回值为准，BSP只在客户端静止时读这些诊断字段。

所有任务操作用真实OS timed mutex串行化，IRQ及同任务重入拒绝。unlock在
调度锁内执行，不确定时先隔离再让等待者运行；等待者取锁后再次检查隔离。
包括正返回值在内的OS回调错误均拒绝。不确定mutex不提供软件重试解锁/
清零恢复；core关闭或mutex destroy失败保留对象，直到受支持的显式关闭
成功或外部OS恢复。recover只恢复当前FAULT控制器，不重放、不改pin/clock，
健康core的recover无MMIO。

同一SPI脚本的任务接口模型复用原独立FIFO/移位设备侧，直接链接真实master/
core，最小ABI485、开启DELAY_CONTROL/HWFEATURES/CMDDATA的ABI489用例。
包含192组四模式/两CS/分组/FIFO长度组合、65535总字节/16片段、跨组TX快照、
重叠RX、完整预检/分配故障、部分回填、37处单组及74处双组MMIO边界的两种
失败写入效果、跨组期限/倒退、关闭恢复及每ABI四个需丢弃模拟OS的mutex隔离。
20种错误源码各在两ABI编译成功并被断言拒绝，前后基线均通过。三种ARM64
库/普通镜像与独立四master API + BSP resources的五API ELF链接通过、无
未解析符号；正常ELF没有SPI master/资源入口。证据见硬件指南及
`/tmp/sinxos-spi-master-manifest-20261219.json`。BSP资源生命周期组合见下节，实际稳定
clock/pin provider、节点/调用和指定外设真机验收继续推进，20类范围保持。


## 板级资源生命周期（2026-12-19，未真机接入）

默认关闭的 `CONFIG_RASPI4B_SPI_BUS` 要求resources、SPI master、共享板级
pinctrl、单核ARM64 flat及实际硬件配置。板级实现位于
`bsp/arm64/raspi4b/src/raspi4b_spi_bus.c/.h`，仅发布initialize/transfer/close/
recover_close。master属于该bus，客户端不可单独调用/关闭底层对象；BSP owner
在所有client静止时串行化初始化/关闭/恢复，传输由真实master的mutex串行化。

初始化先纯校验DTB、精确SPI/GPIO映射、显式CS设备mask/完整OS ID、按信号
索引的已知原pin状态；随后取得platform，再只读确认静默SPI及分频可表示性，
最后整组claim/apply DTB mux/pull并发布。DTB未指定pull时保留明确原值，原
OUTPUT必须明确知道隐藏latch。设备mode/最高频率来自DTB，不接受caller覆盖；
仅CS1的稀疏设备/信号表按原索引处理，未使用项不读。初始化不发送探测事务。

platform回调必须证明接线/固件/控制器排他、MMIO回调绑定以及覆盖会话和全部
故障/恢复期间的持续固定parent频率；瞬时观测或固件max/min广告不构成保证。
每次acquire尝试即便部分失败也要release，release失败保留剩余保证。实际
provider仍待实现；现有板级pinctrl仍拒绝写入，不能由这个选项放开。

关闭先停止发布、确认master/core原状态并完全detach，再核对当前pin，恢复/
释放整组pin，最后release platform。未知停机、mutex或pin状态保留必要资源、
identity和fault，初始化不能绕过；owner确认持续归属并修复原因后显式
recover_close，仅恢复关闭，不重放传输或恢复client。mutex不确定要求外部OS
恢复，不用软件重试unlock。外层API还在任何master操作前拒绝序列/描述符及
TX/RX覆盖整个bus（含platform/resources/pin lease），防止外层资源被回填破坏。

主机模型直接组合真实DTB/resources/master/core/GPIO/pinctrl，独立SPI FIFO
模型检查收发，独立GPIO寄存器模型检查共享RMW、已知latch和完整pin归属。
两种ABI各覆盖244个正常边界的四种故障效果，共976次跨资源故障注入；每ABI
906个fixture完整关闭，另113个mutex不确定模拟OS仅验证隔离后丢弃，**不计
软件或真机恢复**。另验五normal控制器的native路由、稀疏CS1、完整ID/模式/
限速、部分acquire、零/不可表示时钟、正provider错误、外部mux变化、只读接纳/
拒绝、未指定pull和外层别名。17种错误源码各两ABI编译并被断言拒绝，前后
基线通过；配置默认关闭及七种非法依赖/平台拒绝通过。

两种ARM64配置的实际库/普通镜像及强制保留四bus API的独立ELF链接通过，
独立ELF包含真实resource/master/core/pinctrl依赖且无未解析符号。普通ELF
仍无SPI运行入口。证据 `/tmp/sinxos-spi-bus-manifest-20261219.json`；尚无
实际clock/controller/pin provider、启动/字符节点或新真机收发验收。指定外设
和波形/失败恢复、通用spi_dev_s、AUX、IRQ/DMA及其他片选/位宽继续推进。


## 条件性父频率上界（2026-12-19，未取得实际时钟契约）

新增显式 `bcm2711_spi_initialize_ceiling`、
`bcm2711_spi_master_initialize_ceiling` 和 `raspi4b_spi_bus_initialize_ceiling`。
原initialize仍要求持续固定父频率；只有显式选择上界入口时，parent_hz（或
BSP platform.acquire输出）才表示持续上界。该模式支持在已保证范围内变化的
父频率，不由一次core观测、固件max/min广告或set/get比较自动准入。

拥有者必须保证整个会话和保留故障/恢复期间 `0 < parent <= upper`，父时钟
无毛刺、没有短于上界所允许的脉冲，并核对外设容忍SCLK变化/间隙以及实际
范围内的APB、CS、setup/hold时序。驱动不证明这些物理条件，也不配置父时钟。
分频继续按上界向上取偶数，planned SCLK上界不超过请求值。上界模式统一
报告 `actual_frequency=0`、`frequency_is_ceiling=true`，frequency_ceiling向上
取整；固定模式仍报告原计算值并标false。结果在合法请求的首个MMIO前记录，
包括初始配置核对失败，仅表示计划分频，**不证明实际发出了时钟**。配置漂移
和mutex/core/pin/platform故障仍按原规则保留，不切换模式或重放事务。

父频率下降可能使事务超时；同一请求的绝对wire期限、冻结操作预算和独立
清理期限均不按父频率延长。没有最小吞吐量或恒定SCLK保证；需要最低速率、
固定周期或额外时序的外设不能仅凭spi-max-frequency被接纳为可变父时钟设备。
显式调用上界API的BSP owner必须另行完成外设准入。

主机回归现有1032个core场景：原494场景分别经固定/上界API执行，加44个
专用场景。独立设备侧模型在每个SCLK半周期轮换五个父频率，检查四mode、
两CS及1/63/64/129字节的分频/半周期界限、完整收发；另测极端分频/零编码、
低频导致超时、冻结、初始漂移及零上界。低频分频算术夹具不冒充物理吞吐。
两个master描述ABI各972/980场景（原485/489分别走两路径，另加2个跨组动态
时钟/期限用例）。两ABI的BSP各1952次跨资源故障、1814个完整关闭fixture，
另226个仅隔离后丢弃的模拟OS；五normal控制器的上界传递和速率变化、BSP
超时后的资源保持/关闭均有检查。这些都不是物理时钟或真机验收。

11种错误实现各两ABI编译并被断言拒绝，core/master/BSP在两ABI分别有前后
基线。两种ARM64库/普通镜像及强制保留三层新增API和四bus API的独立七API
ELF链接通过，无未解析符号；普通ELF仍没有SPI运行入口。证据见
`/tmp/sinxos-spi-ceiling-manifest-20261219.json`。下一步仍须取得实际可验证的
连续上界/控制器/pin保证、明确设备入口和指定外设真机验收；全部20类硬件
目标和原SD恢复顺序保持。


## AUX SPI1/2 公共核心（2026-12-19，未接板级）

`CONFIG_BCM2711_AUX_SPI` 默认关闭，限制单核ARM64 flat，只编译
`drivers/spi/bcm2711_aux_spi.c/.h`，不依赖normal SPI核心。实现按官方
[`BCM2711 ARM Peripherals`](https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf)
§2.3独立编写；固定手册SHA-256为
`d6e16ea089a1716e80621f99a26e130a2379f0a81d945dc22e4f80dc49dcdc78`。
Linux v6.12的[`spi-bcm2835aux.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/spi/spi-bcm2835aux.c)
（SHA-256 `79816d7dc93d84570acc14b443559a169b4dd3cdb0cb5300d171b5e8d043e4a2`）
只用于核对寄存器能力、可变宽度数据布局和原生CS限制，未复制GPL实现。
SinxOS公共核心使用Apache-2.0，接口只有initialize/uninitialize/transfer/
recover，不注册OS总线、设备节点或启动入口。

控制器映射按单个AUX SPI块解释：CNTL0 `0x00`、CNTL1 `0x04`、STAT
`0x08`、IO `0x20`，窗口 `0x40`。核心从不访问共享AUX ENABLES、IRQ、mini
UART或另一控制器。BSP必须先证明AUX SPI1/2已单独使能、映射和寄存器排他、
整组引脚与接线归属，并保证父时钟在会话、失败和显式恢复期间满足固定值或
明确上界。初始化只读取已禁用、空闲、FIFO空且中断关闭的控制器；未知原
配置拒绝，不探测外设、不拉片选、不改时钟或引脚。uninitialize同样只读
核对原配置，不替外面owner清理。

支持MSB-first、mode0/2、1..65535字节、单次外部GPIO片选区间和可变宽度
FIFO包：每包1..3字节，最多24位，最多允许四个在途包。CPHA=1（mode1/3）
明确返回ENOTSUP。chip_select_mask显式列出0..31外部CS索引；select回调必须
验证物理状态并满足指定外设的setup/hold/inactive时序，失败调用也可能已经
改变片选。CNTL0固定把三个native CS字段保持为高，BSP必须确认它们均未路由
到任何外设；核心没有实现native CS选择或可变CS字段。

tx=NULL发送`0xff`，rx=NULL仍排空全部接收FIFO，tx==rx可原地交换；拒绝
部分重叠、地址溢出、控制器/描述符/结果别名和未知参数。分频编码为
`2*(speed+1)`并向上取整，超出可表示范围的过低请求返回ERANGE，不截断成
更快时钟。固定父频率路径报告向下计算的actual；显式
`parent_is_ceiling=true`路径要求持续无毛刺上界、外设容忍实际SCLK变化并
报告actual=0和上界标记。一次请求的绝对期限覆盖配置、CS断言/setup、FIFO
交换及完成检查；独立的10 ms清理期限和有限操作预算不会因父频率减慢而延长。

外部GPIO CS在全部FIFO包之间保持有效，允许SCLK间隙。完整包接收后才发布
已收字节；当末尾短于24位时，只有此前全部在途包的接收都已确认才入队，避免
静默丢失的完整包被后续短包误认为已收到三个字节。任何读写、片选或时间源
的正返回值都按失败处理。传输后先保持模式极性、禁用控制器并拉高CLEAR以
重置FIFO，读回确认停机、FIFO为空且BITCOUNT清零后才撤销GPIO CS；随后恢复
原CNTL1/CNTL0并只读比较原快照。停机或片选状态不确定时保留必要性状态、
FAULT和资源；后续transfer/uninitialize拒绝，显式recover只停机/撤销/恢复，
不自动重试或重放请求。tx_bytes只代表已确认的FIFO写，rx_bytes是完整发布
前缀；恢复寄存器也不证明外设内部状态或电气时序已经恢复。

`bash tests/spi/run_tests.sh` 以ASan/UBSan运行独立四槽FIFO、移位器和尾部
CS-high模型，共1047个AUX场景：720个mode0/2、固定/上界父频率、CS0/2/31、
长度1..65535及TX/RX组合，24个准入拒绝，26个请求预检拒绝，52个MMIO/CS
边界乘五种故障效果共260个场景，以及17个时限、分频和动态父频率场景。
模型只能在FIFO真正装满、移位器完成且CS尾部结束后健康传输才允许停机，
并检查静默丢写、额外RX、GPIO顺序、部分接收前缀和保留故障恢复。22个错误
实现均编译成功并被断言拒绝，包括删除尾包屏障、反向RX字节序、错误24位
宽度、去掉四包上限、忽略BUSY、跳过停机读回/空闲证明、停止前撤销GPIO、
提前恢复极性、丢失片选状态、忽略片选错误、漏排丢弃RX、截断分频/片选、
错误native CS/CNTL1、伪报固定速率、初始漂移覆盖、清理失败清FAULT等；
修改前后基线均通过。配置测试确认默认关闭并拒绝非ARM64、非flat和SMP。

QEMU普通shell、实际板HID runtime及两者组合配置均构建真实AUX库、普通
ELF/镜像和独立强制四API ELF；正常ELF没有AUX调用，独立ELF的`nm -u`为空，
普通SPI与AUX可共同编译但互不依赖。这些是主机模型和链接证据，不能视为
AUX引脚可用。实际AUX DTB资源/映射/共享gate、可写时钟和GPIO provider、
OS适配/设备入口、CPHA1、native CS、其他位宽/模式、IRQ/DMA、指定外设
接线和逻辑分析仪/失败恢复验收仍待完成；原SD恢复顺序和其余20类硬件缺项
保持。证据索引为 `/tmp/sinxos-aux-spi-manifest-20261219.json`。


## AUX SPI 板级 DTB 资源（2026-12-21，只读校验）

默认关闭的 `RASPI4B_AUX_SPI_RESOURCES` 位于
`bsp/arm64/raspi4b/src/raspi4b_aux_spi_resources.c/.h`，只依赖
DEVICE_TREE/LIBC_FDT。`raspi4b_aux_spi_resources(fdt,size,bus,out)` 校验
Pi 4B 上已启用的AUX控制器并发布描述，不进行MMIO、不写AUX_ENABLES、不登记
IRQ、不申请clock/pin/GPIO或写DTB。它记录共享AUX块地址、门控位、CPRMAN
父时钟、显式GPIO CS和每台设备的模式/最高频率，供将来实际provider使用。

资源链必须精确对应 `/soc/spi@7e215080`（SPI1）的
`brcm,bcm2835-aux-spi`、`0x7e215080/0x40`映射、父节点、cell布局和唯一
reg项；DTB共享IRQ输入93经公共解析器映射为中断ID125且为level-high，核心
轮询不注册该共享IRQ。`/soc/aux@7e215000` 必须是唯一已启用的
`brcm,bcm2835-aux`，范围 `8`、`#clock-cells=1`，其父时钟为唯一CPRMAN
clock20；目标 `clocks` 必须引用该AUX provider的索引1。时钟门控语义参考
Linux v6.12 `clk-bcm2835-aux.c`：mini UART、SPI1、SPI2分别对应共享
AUX_ENABLES的位0、1、2。provider必须原子保留其他位，当前解析器只输出本次
校验的SPI1门控掩码2（`aux_enable_mask`），不能把它当作已经取得的gate
lease。

Linux v6.12 [`brcm,bcm2835-aux-spi.txt`](https://github.com/torvalds/linux/blob/v6.12/Documentation/devicetree/bindings/spi/brcm,bcm2835-aux-spi.txt)
规定原生CS不受支持，故 `cs-gpios` 是必要属性。每项必须是唯一GPIO provider
的三cell描述：已启用GPIO provider、GPIO0..57内唯一引脚、Linux
`GPIO_ACTIVE_LOW`（raw flags 1）；拒绝空phandle、重复/重叠引脚、其他
provider/flag和损坏长度。`num-cs`可省略，存在时必须等于列表项数；列表
1..32项，`chip_select_mask`给出全部外部CS索引，`device_mask`只包含已启用
子设备的子集。1..32个已启用子设备各须有完整非空compatible、reg、非零
spi-max-frequency；只接受MSB-first、单lane、mode0/2，拒绝CPHA1、
spi-cs-high、LSB、3-wire、其他rx/tx宽度、未知spi-*属性及缺失外设。

Pi 4B只接纳已核实的SPI1外部信号路由：GPIO19 MISO、GPIO20 MOSI、GPIO21
SCLK，均为ALT4（raw FSEL3），对应官方手册§5.3表94。目标只能有一个default
pinctrl状态且恰好路由这三根信号；native CE0/1/2（GPIO18/17/16）或额外
引脚出现在SPI功能组中会拒绝。官方Raspberry Pi SPI文档也说明SPI2只用于
部分Compute Module、CM4例外；Pi 4B没有已核实的可用SPI2外部路由，所以
bus=2明确返回ENOTSUP，公共寄存器核心仍可供其他有路由证据的板型复用。

共享 `raspi4b_bus_dtb` 先归一化legacy/generic pin组及pull，再检查其他已
启用节点的pinctrl、GPIO consumer/hog和直接/soc MMIO范围；CS GPIO引脚也
并入已占用mask，防止其他owner抢占。任何失败都不发布输出且不改DTB。

`bash tests/spi/run_tests.sh [真实基础DTB]` 新增86个只读场景：合成夹具覆盖
单/双CS、mode0/2、可选controller/width属性、完整AUX/CPRMAN/GPIO/IRQ/clock
拓扑、69类畸形字段和外设能力拒绝，以及pinctrl/GPIO/MMIO/重复provider冲突；
真实基础DTB保持SPI1禁用时返回ENODEV，内存中仅启用后仍因没有显式GPIO CS/
安全pinctrl返回EINVAL，SPI2返回ENOTSUP。20个错误实现均编译成功并被断言
拒绝，前后基线通过，涵盖错误CS极性/重复/关系、num-cs、零频率、CPHA1、
设备GPIO映射、信号功能/额外引脚、CS与信号重叠、漏冲突/CS消费者、IRQ/
时钟链、gate位、controller能力和失败输出发布。配置隔离确认默认关闭，
缺DEVICE_TREE/LIBC_FDT拒绝。

QEMU普通shell和实际板HID runtime配置都实际编译AUX核心与资源模块，构建
普通库/ELF/镜像及强制保留资源API加四核心API的独立五API ELF；普通镜像
没有`bcm2711_aux_spi_*`或`raspi4b_aux_spi_*`调用，独立ELF `nm -u`为空。
证据索引 `/tmp/sinxos-aux-spi-board-manifest-20261221.json`。这仍未实现
实际AUX gate/clock/pin/GPIO provider、失败保留/恢复生命周期、OS适配/节点/
启动入口、SPI2 Pi 4B路由、CPHA1/native CS或指定外设/逻辑分析仪/真机验收；
不启用真实基础DTB中的禁用节点，不把资源描述当作硬件支持完成。


## AUX SPI 板级生命周期（2026-12-21，未接实际provider/OS）

默认关闭的 `RASPI4B_AUX_SPI_BUS` 位于
`bsp/arm64/raspi4b/src/raspi4b_aux_spi_bus.c/.h`，组合资源校验、AUX公共
核心、共享pinctrl租约和显式平台契约。接口为initialize、显式
initialize_ceiling、transfer、close、recover_close；BSP owner串行化全部
task-context调用。对象常驻、零初始化且不可复制，初始化失败若清理不确定
会保留identity/FAULT直到owner显式恢复关闭。

配置必须给出精确MMIO映射、唯一共享pinctrl/GPIO对象、三根信号的完整原
state及每个 `cs_mask` 项的原GPIO state。初始化先完成纯DTB/映射/原pin检查，
再调用platform.acquire取得整个会话和失败恢复期间的控制器、固定父频率或
显式持续上界保证，并原子取得/置位共享AUX门控掩码2；acquire负责保留mini
UART位0和其他AUX位。取得门控后才只读初始化已停机的AUX核心，再一次性申请
三根信号和全部GPIO CS，应用ALT4信号及物理高电平（active-low inactive）、
已知latch的输出CS。初始化不发CS边沿、不探测外设，也不登记OS节点。

核心的片选由bus私有回调驱动：pinctrl在该lease内以原子SET/CLR修改一个CS，
核对电平后才调用平台 `select_timing`；后者必须完成指定外设的setup/hold/
inactive时序并证明外部安全。时序失败可能在CS已变化后返回错误，核心以
cs_pending保留不确定性并尝试仅停机/撤销/恢复，绝不重放数据。transfer在
进入核心前按DTB `device_mask`、精确mode和最高频率拒绝未知设备、错误模式
或超限请求，并拒绝描述符/结果/缓冲覆盖整个bus状态；核心仍执行完整参数/
FIFO/期限预检。固定父频率与显式上界分别报告计算actual或ceiling标记。

关闭顺序固定为核心恢复（仅显式recover_close）/核对原配置并解绑→pinctrl
核对/恢复/释放→platform.release归还门控/时钟/控制器。写入或不恢复平台会
保留仍有效的pin与门控保证，不因部分清理成功降级释放。核心出现FAULT、
pinctrl原状态变化或platform释放失败时，普通close拒绝继续；owner修复原因
并确认持续独占后调用recover_close，只关闭会话、不重放或恢复client。
pinctrl自身lease FAULT使CS无法撤销时，bus必须保留核心/core fault、pins和
platform，不能被自动绕过；测试要求外部先证实核心已停机并显式修复pinctrl，
随后bus才可完成core recover与关闭。这一外部修复步骤仍是实际的provider
集成约束。

`bash tests/spi/run_tests.sh` 新增实际bus/resources/core/GPIO/pinctrl/libfdt
组合模型：双设备固定时钟mode0/2收发、287字节跨设备累计、显式ceiling、
DTB设备mask/mode/最大频率、22种非法配置、指针/缓冲别名、中断上下文、
共享门控位保留、初始化各阶段失败、正返回值、pinctrl/平台释放失败、CS时序
不确定、pinctrl lease故障及外部修复后的显式关闭均检查。15份错误源码全部
编译成功并被断言拒绝，前后基线通过；覆盖零上界忽略、映射/CS mask漏检、
CS极性反转、漏时序/引脚检查/恢复、错误释放平台、漏核心恢复、清故障、正
返回当成功、漏设备限速/模式/mask等。配置隔离确认默认关闭并拒绝缺少
resources/core/pinctrl/平台或SMP/QEMU的七种配置。

实际硬件ARM64配置编译真实库、普通ELF/镜像及强制保留五个bus API的独立
ELF；独立ELF实际带入AUX资源、核心、GPIO、pinctrl及 `pinctrl_output`，
`nm -u`为空。普通镜像没有AUX bus或核心调用，既有RWX LOAD告警保留。证据
索引 `/tmp/sinxos-aux-spi-bus-manifest-20261221.json`。这仍没有实际共享
AUX门控/时钟platform provider或可写板级pinctrl policy、task mutex、OS适配/
节点/启动入口、Pi 4B SPI2路由、CPHA1/native CS或指定外设/逻辑分析仪/真机
验收；模型与链接结果不表示物理SPI可用。

2026-12-22，normal SPI新增默认关闭的 `RASPI4B_SPI_BOARD` 与只读
`raspi4b_spi_vpu_clock`。适配器要求调用者显式提供覆盖整个会话及失败恢复的
连续VPU范围`minimum_hz..maximum_hz`；initialize不访问MMIO，acquire只接受
resources.clock_id=20，读取已初始化CPRMAN的VPU状态/父源/速率并拒绝fault、
未启用/无效源、零/超界或范围外观测，然后返回`maximum_hz`。等范围由board
调用`raspi4b_spi_bus_initialize`并按固定父频解释；宽范围调用显式
`raspi4b_spi_bus_initialize_ceiling`并只把它当成持续上界。release再次读取
核对，漂移返回`-EUCLEAN`并保留acquired/fault供修复后重试；适配器不写VPU、
PLL或gate，观测本身不是连续lease。

`raspi4b_spi_board_initialize`校验FDT/bus 0..6、CPRMAN、全局可写板级
pinctrl、资源clock20与实际映射，按资源`signal_mask`读取MISO/MOSI/SCLK/
CS0/CS1的精确原状态；绑定0x18 normal SPI窗口的有界getreg32/putreg32+DSB、
ARM generic timer `now_us`、1us relax和调用者提供的两个native-CS OS设备ID，
再将完整配置交给fixed或ceiling bus入口。初始化不发事务、不探测未知地址、
不注册spi_dev_s、不启用禁用DTB；bus清理失败保留board供显式recover_close。
helper从当前FDT和已初始化全局CPRMAN取poll 100000、timeout 100ms、mutex
100ms，但设备ID和连续VPU范围仍由调用者显式给出。

`tests/spi/run_tests.sh` 新增`test_vpu_clock.c`与`test_bsp_board.c`：覆盖范围/
故障/重复获取/漂移释放、五信号原状态、显式ID、fixed与ceiling路径选择、
MMIO越界、timer/relax、保留初始化、状态只读和外部fault/恢复关闭。12份
反向控制均编译成功并被断言拒绝；完整SPI回归、配置隔离及真实BSP ARM64普通
ELF/raw镜像/强制六API ELF通过，强制ELF无未解析符号，普通镜像无board入口。
连续VPU范围、真实DTB/接线、外设/电气时序、Sr/SCLK波形与真机收发仍未验收。

2026-12-22，AUX SPI1新增默认关闭的`RASPI4B_AUX_SPI_BOARD`板级组合及共享
只读`raspi4b_vpu_range_observe`。调用者必须显式提供连续VPU范围、每个GPIO
CS的原始隐藏输出latch断言（known_mask必须等于资源chip_select_mask，value
只能在mask内），以及具体外设的`select_timing(context, cs, asserted)`回调；
接口不从输入电平或DTB频率提示猜这些值。板级层初始化真实
`bcm2835_aux_gate_controller`读取AUX_ENABLES，校验资源是Pi4B AUX SPI1、
clock/gate index1和mask=bit1；校验FDT资源后可写板级pinctrl，读取三路信号
原状态和CS当前mux/pull，再叠加调用者latch断言。它绑定direct AUX/SPI MMIO、
DSB、ARM generic timer和1us relax，把platform acquire/release/select_timing
交给既有AUX SPI bus；等范围走fixed，宽范围走ceiling。

acquire先只读VPU范围，再取得gate lease、启用仅bit1并保留mini UART/SPI2；
release先恢复并释放gate、再重观测/释放VPU。门控或VPU漂移返回EUCLEAN并
保留对象供recover_close；初始化不发送事务、不CS边沿、不探测未知地址、不
注册OS节点/不启用禁用DTB，bus/core/pin/gate清理失败均保留state。helper从
FDT/全局CPRMAN取poll 100000默认，但范围、latch和timing仍必须显式传入。

`tests/spi/run_tests.sh`新增`test_aux_bsp_board.c`并链接真实VPU观测、AUX
board和`bcm2835_aux_gate.c`：覆盖参数/资源gate掩码、真实AUX寄存器bit保持、
fixed/ceiling、MMIO边界、GPIO CS latch传递、timing成功/负值/正返回归一、
bus保留、AUX位漂移/外部修复、close失败与显式recover。12份反向控制（2份
共享VPU观测、10份board）编译后被拒绝；完整SPI回归、配置隔离及真实BSP
ARM64普通ELF/raw镜像/强制六API ELF通过，强制ELF无未解析符号，普通镜像
无board入口。连续VPU范围、真实外设timing/电气、GPIO CS隐藏latch及真机
接收器/逻辑分析仪验收仍未完成。

2026-12-22，新增默认关闭的 `SPI_DRIVER` 通用字符上层。它只接受
`spi_master_s` 的错误返回型 `transfer(master, spi_sequence_s)` 回调，
不把 BCM2711 的错误直接塞入返回void的旧`spi_dev_s` exchange接口。
`spi_register(master, bus)`发布`/dev/spi0..99`，`spi_unregister`显式
撤销；注册前后用短spinlock保护master/path、引用、发布与注销状态。
每个节点有独立mutex，串行化`SPIIOC_TRANSFER`、打开和注销抽空。
打开句柄存在时注销返回`-EBUSY`，不会释放调用者的控制器、时钟或pin；
mutex锁定或解锁结果不确定时锁存FAULT并隔离后续操作；VFS返回不确定
移除错误时保留并quarantine旧master/path，防止迟到open或路径复用。

ioctl在进入mutex和下层前校验完整描述符结构：1..16段、每段非零、
累计1..65535字节、nbits=8、mode0..3、非零频率、末尾必须deselect，
拒绝零长度、超限总量、指针回绕、TX/RX覆盖sequence或transfer描述符，
并拒绝当前ABI下的组内delay/cmd/hwfeature/控制器delay字段。组末delay
原样交给下层，由master接口按上述有界期限语义处理和等待；字符层不写入
delay、不拆组、不等待也不重放。下层返回
负errno原样传播；违反错误返回契约的正值统一为`-EIO`。字符层不修改
sequence、不自动拆组、不重放传输，也不提供未经验证的外设枚举。

`test_spi_dev.c` 在可选SPI字段ABI关闭/开启两种配置下直接链接真实
`spi_dev.c`，覆盖路径、重复master/path、分配/mutex/VFS注册失败、
打开计数与忙注销、全部描述符边界、指针回绕与描述符重叠、正/负返回、
下限错误传播、两线程真实串行化、打开/关闭及unlock故障隔离、迟到open
和VFS失败后的quarantine。18份反向实现均编译成功并被断言拒绝；完整
`tests/spi/run_tests.sh` 与Pi 4B配置隔离通过，后者拒绝未启
`SPI_EXCHANGE`的`SPI_DRIVER`并确认无关构建不启用它。启用
`SPI_DRIVER`的真实BSP ARM64构建把`spi_dev.c`编译进驱动库一次，普通镜像
不链接字符入口且`nm -u`为空；强制保留`spi_register`/`spi_unregister`
的API ELF也`nm -u`为空。该层尚无BSP节点或启动调用，未执行真实SPI
传输，`hardware_verified=false`。

2026-12-22，新增默认关闭的 `RASPI4B_SPI_NODE` 与
`RASPI4B_SPI_BOOT`，把normal SPI board生命周期接入上述错误返回型字符层。
node保留显式250..500MHz VPU父源契约，normal总线仅接受0/3/4/5/6；
每条总线以`SPIDEV_USER((bus << 1) | cs)`给native CS0/1分配稳定OS设备ID，
不根据CS编号猜测外设类型。只有board的pins、controller和clock观测ready后
才对嵌入的`spi_master_s`调用`spi_register`；回调直接委托
`raspi4b_spi_bus_transfer`并传播错误，不重放。注册失败关闭board；若二次
清理失败则保留node/board并返回`-EUCLEAN`。健康close先注销节点再释放
controller/pin/platform；打开句柄或注销失败不触碰board，底层已故障时
recover_close也先注销，再调用board恢复关闭。初始化不发事务、不reset、
不probe或扫描。

`RASPI4B_SPI_CLI`默认关闭，注册`spi status|open|read|write|exchange|close`。
它只打开已由启动路径发布的normal `/dev/spi0/3/4/5/6`，显式给出native
CS0/1、MODE0..3和1 kHz..125 MHz；固定8位，每种数据命令在参数验证后只发
一次1..32字节的`SPIIOC_TRANSFER`，最后一段必须取消片选。读只给接收缓冲，
写只给发送缓冲，exchange两者都提供；失败保留`last_error`且不自动重试。
它不扫描设备、不访问AUX SPI2、不reset控制器，启动时不打开节点。

`raspi4b_spi_boot_initialize` 逐个尝试normal SPI0/3/4/5/6，明确不触碰
独立AUX控制器SPI2；`-ENODEV`的FDT禁用节点跳过，其他错误逆序回滚此前
节点，清理失败保留`mask`、`fault`与静态组合供恢复。shutdown逆序处理；
恢复读取每个node/board状态，对健康节点调用close，对实际故障节点调用
recover_close，不能把健康总线送入仅接受故障状态的恢复接口。late-init在
firmware/CPRMAN、UART和I²C之后调用，不改变DTB或读取外设。状态只发布
实际总线位图和软件错误。

`test_spi_node.c`直接链接真实`spi_dev.c`、`raspi4b_spi_node.c`和可控
board/bus桩，覆盖总线与范围校验、设备ID映射、board ready门槛、字符
注册、忙打开、注销/关闭顺序、注册回滚、二次清理保留、外部board故障
恢复和传输委托。`test_spi_boot.c`覆盖normal总线枚举、跳过SPI2、disabled
跳过、部分失败回滚、清理失败保留、混合健康/故障恢复、状态及错误传播。
10份node与13份boot反向实现均编译成功并被断言拒绝；完整SPI回归和Pi 4B
配置隔离通过。启用`SPI_DRIVER`、`RASPI4B_SPI_NODE`、
`RASPI4B_SPI_BOOT`的真实BSP ARM64构建生成普通ELF/raw镜像和强制十API
ELF；反汇编和map确认`board_late_initialize → raspi4b_spi_boot_start →
node → board → spi_register`，普通及强制ELF的`nm -u`均为空；关闭
node/boot的基线不编译或包含入口。参考SD-root DTB的七个SPI节点仍全部
disabled，所以该启动组合不会发布节点；尚无指定overlay、native-CS外设、
真实片选/时序/收发或恢复验收，`hardware_verified=false`。

2026-12-22，新增默认关闭的 `RASPI4B_AUX_SPI_NODE`，把AUX SPI1板级生命周期
接到`SPI_DRIVER`并发布`/dev/spi1`。调用者必须显式提供连续VPU范围、
隐藏CS输出锁存`known/value`掩码和`select_timing`回调；节点不从频率提示、
CS输入电平或固件状态猜值，也不提供自动boot。设备ID使用与normal SPI
不冲突的`SPIDEV_USER(0x100 | (bus << 5) | cs)`，只有资源`device_mask`
中真实启用的GPIO-CS设备可被访问。

字符层把一个`spi_sequence_s`交给节点；节点在MMIO前校验1..16段、
累计1..65535字节、8位、mode0/2、设备/模式/频率以及末尾deselect，拒绝
缓冲区覆盖节点、sequence或transfer描述符。它分配有界TX/RX暂存，在首个
片选边沿前快照所有TX，按deselect拆分连续CS组并依次调用
`raspi4b_aux_spi_bus_transfer`；总期限100ms，时钟倒退立即失败。每组失败
只把已经完整收到的RX前缀按描述符顺序写回，后续组不再执行、任何组均
不重放。资源bus fault、GPIO CS时序失败和控制器恢复仍由AUX board/bus
保留，节点close先注销字符设备，故障时先注销再调用board recover_close。

`test_aux_spi_node.c` 在可选SPI字段关闭/开启两个ABI下直接链接真实
`spi_dev.c`、`raspi4b_aux_spi_node.c`和可控AUX board/bus桩，覆盖显式
bus/latch/timing契约、设备ID/mode/frequency、单段与多组拆分、全量TX
快照、生成RX、部分接收错误前缀、总期限、时钟倒退、分配失败、忙打开、
回滚、清理保留和外部故障恢复。20份反向控制全部编译成功并被断言拒绝；
完整SPI套件和Pi 4B配置隔离通过。启用`RASPI4B_AUX_SPI_NODE`的真实BSP
ARM64构建把节点编译进库一次，普通镜像因无boot/调用者而不链接该入口且
`nm -u`为空；强制四API ELF同时纳入AUX节点、bus transfer与`spi_register`，
`nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-node-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-aux-spi-node-20261222-reverse`。
尚无真实latch/timing授权、GPIO-CS外设、片选波形或真机收发验收，
`hardware_verified=false`。

SPI显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_SPI_CLI`与`--spi-cli`专用构建。`spi status|open|read|write|exchange|close`复用已注册的normal `/dev/spi0/3/4/5/6`和`SPIIOC_TRANSFER`，显式选择原生CS0/1、MODE0..3与1 kHz..125 MHz；每种数据操作只发起一次1..32字节、8位、末尾取消片选的传输，所有参数在ioctl前验证，不扫描、不reset、不自动重试，不在启动时访问总线。完整SPI回归（新增shell单元及8项反向控制、normal/AUX核心与故障注入、字符层、节点与启动恢复、DTB资源及总线生命周期）、配置隔离、清洁`--spi-cli`869步和默认844步ARM64构建、启用镜像包含SPI命令与启动状态入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-cli-20261224-arm64`。尚无真实排针接线/电平、外设命令与寄存器读写、片选/SCLK时序、模式/频率精度、热插拔或长期压力验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
