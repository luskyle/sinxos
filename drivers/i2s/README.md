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

仍缺真实CPRMAN/clock/pinctrl/GPIO provider、DMA通道取得/IRQ/FIFO门限、
slave/TDM/多格式、ALSA或音频设备、I²S/HDMI/PWM音频路由及真机逻辑分析仪/
接收设备验收。公共核心和ARM64链接不代表I²S或音频硬件已经支持。
