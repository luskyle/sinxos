# BCM2835/BCM2711 I2S/PCM

`bcm2835_i2s.c/.h` 是SinxOS自有Apache-2.0实现。寄存器偏移、位定义、I2S通道
位置和主时钟公式参考固定Linux v6.12源码
`sound/soc/bcm/bcm2835-i2s.c`（GPL-2.0-only）与同一固定树的
`Documentation/devicetree/bindings/sound/brcm,bcm2835-i2s.txt`；本地引用树HEAD为
`adc218676eef25575469234709c2d87185ca223a`。SinxOS重新实现状态机、错误处理
和测试，没有复制Linux函数或注释。调用方和再分发者仍应自行核对上游许可证
及硬件手册。

默认关闭的`CONFIG_BCM2835_I2S`只支持BCM2835兼容I2S/PCM控制器的主模式、
两通道Philips I2S格式、每路16/24/32位样本、8 kHz..384 kHz采样率及单方向
轮询FIFO TX或RX。`bcm2835_i2s_bit_clock`纯计算
`sample_rate * 2 * data_bits`；平台必须提供这个精确、持续、独占的PCM时钟，
并在apply到restore期间保持它。瞬时mailbox clock快照不能作为该保证。

initialize只读CS_A/FIFO之外七个可写寄存器并保存原状态。它要求CS_A的
EN/RX/TX/DMA/error全关且INTEN_A为零；其他已运行owner不清理、不接管。
apply先核对整组原状态，再写RXC/TXC/MODE/DREQ/INTEN，经回读确认；它以SYNC
可见翻转完成所选FIFO清除，在固定10 ms期限内启用且只启用请求方向。MODE使用
FTXP/FRXP（16位）、CHWEX/CHWID（24/32位）、FLEN/FSLEN、CLKI及FSI；不支持
slave、左/右justified、DSP/TDM、frame-packed 32位槽、被反转时钟或帧沿。

write每个TXE向FIFO写一个32位字，最后再次确认TXE；read每个RXD取一个字，
等待超过绝对期限、时间倒退/冻结、TX/RX error或MMIO失败都会置FAULT并尝试
停止方向。RX失败不发布已读前缀。stop只撤销方向并回读确认；recover允许在
FAULT后重试相同停止，不重放数据；restore要求已健康停止，核对外部配置漂移
后恢复全部可写寄存器原值，FIFO内容明确丢失。失败保留FAULT和已持有状态，
由owner修复后显式恢复。核心不取得或改写CPRMAN时钟、pinctrl、DMA或中断。

`bash tests/i2s/run_tests.sh`以ASan/UBSan寄存器/FIFO模型覆盖BCLK拒绝与公式、
初始化繁忙状态、16/24/32位寄存器编码、TX/RX方向限制、FIFO数据、绝对超时/
冻结时钟、TX/RX错误、静默丢enable、部分apply失败后的recover/restore、
未编程recover不写CS、停止清DMA/CLR、外部寄存器漂移不覆盖和卸载状态。
21份错误核心源码全部编译并被断言拒绝，前后基线通过。配置隔离
验证默认关闭及缺ARM64、flat或SMP拒绝。

实际ARM64硬件配置构建真实I2S核心库、普通ELF/镜像和强制保留九个API的独立
ELF；普通镜像没有`bcm2835_i2s_*`入口，独立ELF `nm -u`为空，既有RWX LOAD
告警保留。证据 `/tmp/sinxos-i2s-manifest-20261221.json`。

板级只读DTB校验位于
`bsp/arm64/raspi4b/src/raspi4b_i2s_resources.c/.h`，默认关闭的
`CONFIG_RASPI4B_I2S_RESOURCES`校验唯一已启用节点、精确0x24映射、CPRMAN
clock31、`#sound-dai-cells=0`（存在时）、默认pinctrl信号子集、可选标准
DMA描述及声明型pin/GPIO/MMIO冲突。支持GPIO18..21 ALT0与GPIO28..31 ALT2；
CLK/FS必选，DIN/RX和/或DOUT/TX中至少一项必选，内部路由GPIO50..53拒绝。
标准`dmas=<&dma 2>,<&dma 3>`与`dma-names="tx","rx"`只作为描述记录，
本阶段不取得或编程DMA。DTB不提供核心所需的持续精确PCM时钟，也不授予
控制器、时钟、引脚或GPIO的运行时归属。`tests/i2s/run_tests.sh [基础DTB]`
覆盖59个只读场景；真实基础DTB的节点保持禁用，仅在主机内存启用，先因
未解决PL011 pinctrl返回EINVAL，再禁用PL011后通过，不保存或部署该修改。
18份错误资源源码全部编译并被断言拒绝；实际ARM64硬件配置构建核心/资源
真实库、普通镜像和强制十API ELF，普通镜像无两模块入口，独立ELF无未解析
符号。证据 `/tmp/sinxos-i2s-resources-manifest-20261221.json`。

默认关闭的`CONFIG_RASPI4B_I2S_BUS`在
`bsp/arm64/raspi4b/src/raspi4b_i2s_bus.c/.h`组合已验证resources、I2S核心、
共享pinctrl和平台契约。初始化只做DTB/映射/原pin核对，随后平台独占控制器/
映射/CPRMAN PCM clock31，只读取得核心停止快照，再整组申请并设置路由引脚；
此时不选择时钟速率也不启用方向。每次apply先核对pin并向平台取得
`sample_rate*2*data_bits`的精确BCLK回读确认，只有核心已停止/未编程才允许
改速率；TX/RX还必须分别有DOUT/DIN准入。write/read每次重新核对pin租约；
任何时钟失配、MMIO、FIFO、方向或pin故障都保留平台/pin/必要核心资源并锁
FAULT。restore顺序为停方向→恢复并验证核心原寄存器，保留引脚和时钟租约
供同一BCLK再次apply；改变采样率/位宽必须先restore。close顺序为核心
stop/recover/restore→uninitialize→pin核对/恢复/释放→平台release；部分失败
或不安全释放可由owner修复后recover_close，且不重放音频数据。

`tests/i2s/run_tests.sh`新增真实bus/resources/core/GPIO/pinctrl/libfdt
组合测试，覆盖固定BCLK及速率切换、同BCLK复用、TX-only方向拒绝、FIFO
收发、有效参数/缓冲区重叠/中断隔离、18类非法配置、平台acquire/set_rate/
release正返回与失败、核心初始化/apply/写/restore故障、外部pin漂移及
部分关闭恢复。20份错误总线源码全部编译并被断言拒绝，前后基线通过；
完整配置隔离拒绝缺resources、core、pinctrl、flat、SMP或QEMU配置。实际
ARM64硬件配置编译核心/资源/BSP真实库、普通镜像与强制十七API独立ELF，
普通镜像无三模块入口，独立ELF无未解析符号。证据
`/tmp/sinxos-i2s-bus-manifest-20261221.json`。

默认关闭的`RASPI4B_I2S_DEVICE`在`bsp/arm64/raspi4b/src/raspi4b_i2s_device.c/.h`组合真实resources、原始引脚快照、受限板级pinctrl写入口、PCM clock31父源观察适配器和I2S bus。默认直接使用identity I²S映射、ARM generic timer与已验证CPRMAN CTL/DIV回调；测试可注入完整I/O/PCM回调。初始化失败不改调用者对象；成功发布时重绑bus/core/pcm身份、platform context和pinctrl lease链，避免局部对象地址泄漏。提供apply/write/read/restore/close/recover_close包装；`initialize_board(source)`进一步直接使用当前FDT、已初始化全局CPRMAN、真实父源观察、唯一pinctrl、identity映射和ARM timer，仍不自动调用；父源持续稳定仍由调用者证明。默认关闭的`RASPI4B_I2S_PROBE`只在专用镜像启动时调用initialize_board(1)并立即close，不启用PCM时钟或方向；只有初始化与完整恢复均成功才打印`I2SDEV PROBE PASS mode=restore-only visual=unverified`，失败打印retained/unknown和reboot recovery且不得记为音频验收。

设备级Claim阻止第二实例在时钟/引脚租约建立前并发取得同一控制器；清理失败的初始化会把faulted且已知自引用的对象发布给调用者，返回EUCLEAN供recover_close。证据`/tmp/sinxos-i2s-device-manifest-20261221.json`。

仍缺真实CPRMAN/clock/pinctrl/GPIO provider、DMA通道取得/IRQ/FIFO门限、
slave/TDM/多格式、ALSA或音频设备、I²S/HDMI/PWM音频路由及真机逻辑分析仪/
接收设备验收。公共核心和ARM64链接不代表I²S或音频硬件已经支持。

默认关闭的`BCM2835_I2S_DEV`提供通用0666字符FIFO设备核心：独占open、
`BCM2835_I2SIOC_SET/GET_FORMAT`、`RESTORE`和`STATUS`，原生32位FIFO字
read/write每次有界4096字节，严格匹配配置方向与采样率/16..32位/绝对超时。
重配先停旧流；任何硬件错误锁FAULT并拒绝继续数据，直到显式recover/restore。
RX后段失败会清零整段调用者缓冲，TX不重放；seek始终ESPIPE。注销要求无open/
configured/fault。它不注册板级节点、不实现ALSA/mixing/DMA/异步缓冲/mmap，
也不证明实际音频设备。12份反向控制、主机fops模型及ARM64真实库/普通镜像/
强制二API ELF通过；证据`/tmp/sinxos-i2s-dev-manifest-20261221.json`。

`RASPI4B_I2S_CLI`默认关闭，注册`i2s
status|open|format|restore|write|read|close|recover`。`open`只选择source
1/6并打开`/dev/i2s0`；`format`显式设置8..384kHz、16/24/32位、TX/RX和
1..1000000us超时。原始读写必须为4字节FIFO字对齐且不超过256字节，每次只发起
一次传输；失败不重放，只允许通过`restore`或`recover`恢复。启动时不配置或
访问流。

板级默认关闭的`RASPI4B_I2S_AUDIO_DEV`把唯一发现的I²S device注册为
`/dev/i2s0`字符流。configure/write/read/restore转发真实设备；字符层fault的
recover先执行设备recover_close，再从保存的source重新initialize_board，只有
重建成功才允许重新配置。close先注销字符节点再关闭设备，open忙碌不改任何
层；平台关闭失败保留对象供recover_close。无启动调用或父PLL租约；主机
wrapper/fops组合、配置隔离和ARM64真实库/普通镜像/强制3 API通过。证据
`/tmp/sinxos-i2s-audio-manifest-20261221.json`。尚无真机节点read/write。

默认关闭且与无输出探针互斥的`RASPI4B_I2S_AUDIO_BOOT`在时钟发现后调用
audio_initialize(source=xosc)，建立唯一设备并注册`/dev/i2s0`；不设置格式、
不apply、不启用PCM时钟或方向。成功输出`I2SDEV REGISTERED /dev/i2s0
visual=unverified`；失败保留静态故障对象并输出retained/reboot-required，不
产生REGISTERED标记。专用ARM64镜像已验证调用符号与两标记，尚未真机启动
或节点read/write验收。

默认关闭且与恢复探针、节点启动注册互斥的`RASPI4B_I2S_TONE`只在专用
硬件镜像中执行有限TX诊断：initialize_board(xosc)、48kHz/16-bit TX、以
frame-packed FIFO字写入4800帧方波（100帧半周期）、restore并close。
成功打印`I2STEST DONE frames=4800 writes=150 restored=1 visual=unverified`；
任一步失败尝试recover_close，保留静态设备并打印FAIL/reboot-required。它实际
启用PCM时钟和I²S输出，必须经过接线/电气审核，且没有接收器验证。

I²S显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_I2S_CLI`与`--i2s-cli`专用构建。`i2s status|open|format|restore|write|read|close|recover`显式选择xosc/DSI时钟源并打开`/dev/i2s0`，`format`校验采样率8000..384000Hz、16/24/32位、TX/RX方向及1..1000000us超时；读写各执行一次4字节FIFO字对齐、最多256字节的原始传输，失败不重放并通过`restore`/`recover`显式恢复，启动不配置或访问流。完整I²S回归（新增shell单元及7项反向控制，原有核心、时钟适配、资源、总线、字符层、音频包装及tone测试）、配置隔离、清洁`--i2s-cli`866步和默认844步ARM64构建、启用镜像含i2s命令与音频入口、默认镜像无相关符号且不启用启动注册通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2s-cli-20261224-arm64`。尚无真实BCM/I²S排针电平、PCM时钟精度、FIFO欠载/溢出、DMA音频、外接编解码器/接收端、热插拔或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
