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
