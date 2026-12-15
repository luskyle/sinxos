# 树莓派 4B 硬件支持

## 目标范围与验证依据

长期目标是在真实 Raspberry Pi 4 Model B 上支持全部板载硬件和接口。外部接口使用明确指定的代表性外设进行验证，不承诺兼容所有 USB 设备、HAT、摄像头、显示器或协议。设备出现在 DTB 中，或 QEMU 提供了对应模型，并不等于 SinxOS 已支持该设备。允许使用合法可获得的专有固件，但使用前必须记录其许可证、版本、再分发条件和依赖关系。

当前 CLI 为单核 flat 配置，已在 QEMU 和真实 Pi 4B 上进入串口 shell；真机根据 DTB 检查内存及保留区，不使用 QEMU 的未验证 RAM 回退。这不代表全部 RAM、保护模式或其他硬件已经支持。`libs/fs/fat` 已参与实验性 `--sd-fat` 真机测试；当前顶层库配置仍未添加 `libs/net`，网络代码的存在不代表已经工作，驱动复用、构建集成和许可证仍需审查。

状态定义：

- **QEMU 已测试**：所引用的测试在当前 QEMU 环境中验证了所述功能，不代表真实硬件已通过验证。
- **真机部分验证**：只验证了记录中列出的具体操作，不代表整个设备或领域已完成支持。
- **尚未验证**：尚无对应的树莓派 4B 端到端测试记录。
- **受阻**：明确的依赖或测试条件阻碍了验证。

真机记录应包含板卡修订版本、内存容量、固件和 DTB、内核版本与配置、连接的外设、测试方法、实际输出和剩余限制；缺失的信息必须明确标注。只有下列约定范围内的每个项目和功能都在目标板上通过验证，才能宣称全部完成；将未解决项目标记为受阻不等于通过。

## 当前基础与能力矩阵

下表只是初始清单，并非所有控制器和功能的完整列表。后续应根据目标板的实际修订版本、经固件修改的 DTB、硬件文档及测试外设扩充。

| 领域                         | 当前 SinxOS 依据                                                                                                                                             | 依赖及真机验收要求                                                                                                                    |
| ---------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------- |
| CPU 和内存                   | **真机部分验证**：单核 CLI 从 SD 装载成功，检查了 U-Boot RAM/保留区和基本堆统计；未验证全部 8 GiB、SMP、内存压力和保护模式。 | 固件启动交接、DTB 内存与保留区域、MMU。在不访问保留内存的前提下，启动并压力测试所有可用核心和可用内存。 |
| GIC 和定时器                 | **真机部分验证**：CLI 交互和 `uptime` 递增通过；不等同于完整 GIC、中断时序或实时性测量。 | GIC 配置、定时器中断及异常处理。在真机上测量周期中断和运行时间，测试中断屏蔽及错误处理。 |
| 启动固件和 mailbox           | **真机部分验证**：固件经 U-Boot 启动内存中的 SinxOS 镜像并传递 DTB。SinxOS 的 mailbox 功能尚未验证。                                                   | 兼容的启动文件、时钟、电源和 mailbox 协议。记录固件版本，验证实际启动交接和所需服务。                                                 |
| 启动 EEPROM 和板级控制       | 尚未验证。                                                                                                                                                   | 首先确认固件接口和安全的只读诊断方式；任何固件更新都需要单独的恢复方案和授权。                                                        |
| PL011 控制台                 | **真机部分验证**：轮询串口双向交互、DTB 地址转换和 `/dev/console` 列表可用。节点选择目前固定，时钟和引脚由固件配置；无效配置拒绝情况仅在 QEMU 测试。 | 进一步验证实际引脚复用、串口路由和时钟。中断和缓冲模式需另行实现与验证。                                                              |
| GPIO 和引脚控制              | **部分验证**：BCM2711 GPIO 的 DTB 发现、引脚功能和电平只读访问已在真机验证；输入/输出和复用保护只在 QEMU 测试。                                           | 引脚归属、复用和电气限制。在确认外部接线安全后，通过外部测量验证真机输入和输出；中断和上下拉尚未实现。                              |
| 时钟、复位和电源             | BCM2711 看门狗整机复位已在真机部分验证；尚未实现通用的设备树时钟、复位和电源服务。                                                                        | 确认固件和硬件提供者、依赖顺序及失败处理；冷启动后验证依赖这些资源的外设。                                                            |
| SD/MMC、分区和 FAT           | **真机部分验证**：用户分区 FAT 创建、写入、复制覆盖、路径保护及正常重启读回通过；完整 MBR/48 MiB 启动分区 CRC32 不变。默认 CLI 仍为 TMPFS，持久性须显式启用 `--sd-fat`。 | 真机 fsck、介质错误、断电恢复、中断、DMA、热插拔和其他卡型号尚未验证。 |
| PCIe                         | 尚未验证。当前提供的 DTB 描述了树莓派 4B PCIe 主控制器。                                                                                                     | PCI 地址转换、地址窗口、配置空间、INTx/MSI 和 DMA。枚举并测试真实板载拓扑。                                                           |
| USB 2/3                      | 尚未验证。QEMU 模型和真实树莓派拓扑必须分别核实。                                                                                                            | 主控制器、适用时的 PCIe、中断、DMA 和 USB 协议栈。枚举并使用指定型号的键盘与存储设备，包括拔除和错误场景。                            |
| 有线以太网                   | 尚未验证。当前提供的 DTB 描述了 BCM2711 GENET。                                                                                                              | MAC/PHY、时钟、中断、DMA 和集成后的网络协议栈。在真实链路上验证连接、地址配置及双向流量。                                             |
| Wi-Fi                        | 尚未验证。                                                                                                                                                   | 确认实际模块、SDIO 路径、固件及许可证、无线与网络协议栈。在指定网络中验证扫描、连接、地址配置和数据传输。                             |
| 蓝牙                         | 尚未验证。                                                                                                                                                   | 确认控制器、UART 路由、固件及许可证、蓝牙协议栈；结合 UART 配置验证发现、配对和代表性数据传输。                                       |
| SPI 和 I2C                   | 尚未验证；当前提供的 DTB 中相关节点可能处于禁用状态。                                                                                                        | 引脚复用、时钟、中断和总线驱动。使用指定的兼容外设测试每个开放接口。                                                                  |
| PWM 和音频                   | 尚未验证。                                                                                                                                                   | 引脚复用、时钟和适用的音频路径。通过电气测量验证 PWM 输出，并使用指定接收设备验证每种声明支持的音频输出。                             |
| HDMI 和显示                  | 尚未验证。                                                                                                                                                   | 固件、显示控制器、显示链路及指定显示器。验证图像输出和声明支持的显示模式；仅在声明支持热插拔时测试该功能。                            |
| GPU 和视频编解码             | 尚未验证。                                                                                                                                                   | 调研固件、公开接口、兼容驱动和许可证，分别定义图形 API 与编解码能力；能够输出帧缓冲画面不等于支持 GPU 或视频编解码。                  |
| CSI 摄像头和 DSI 显示        | 尚未验证。                                                                                                                                                   | 确认物理接口、指定的兼容外设、固件、驱动及媒体或显示链路；对每个声明支持的组合测试采集或显示。                                        |
| 温度传感器、RNG 和看门狗     | **真机部分验证**：看门狗用于 `reboot` 后重新进入 U-Boot 和网络启动；温度传感器与 RNG 尚未验证。                                                          | 相应的时钟、寄存器及中断或固件接口。检查合理的温度读数、随机数生成器运行及看门狗复位后的恢复。                                        |
| 状态指示灯、USB-C 和可选 PoE | 尚未验证。实际存在的功能取决于具体板卡和连接的配件。                                                                                                         | 在制定并执行安全测试前，先确认指示灯和电源控制器归属、USB-C 数据与角色能力，以及可选 PoE 硬件。                                       |

### QEMU 覆盖范围

[QEMU 树莓派文档](https://www.qemu.org/docs/master/system/arm/raspi.html)列出了多个设备模型，包括 GPIO、串口、SD/MMC、SPI、I2C、PCIe 和 GENET；文档指出 PWM 和树莓派 4B PCIe MSI/MSI-X 中断投递尚未实现。

这份文档针对 QEMU 当前开发版本，并不保证每个已安装版本、板卡模型或连接方式都具有相同行为。本机 `qemu-system-aarch64 --version` 显示版本为 11.1.4，`-machine help` 列出了 `raspi4b`；现有启动日志显示，QEMU 禁用了所提供 DTB 中的部分节点。使用某个模型或中断方式前，应先实际探测并记录。没有可用模型的功能需要进行真机测试。

### GPIO 与 eMMC2 初步验证

- 真机 DTB 的 `/soc/gpio@7e200000` 为 `brcm,bcm2711-gpio`，经 `ranges` 转换到 CPU 地址 `0xfe200000`。GPIO 寄存器依据 [BCM2711 ARM Peripherals 手册](https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf)第 5 章。板级 GPIO 接口目前只接受 40 针排针中的 BCM 编号 2–27，检查节点状态、兼容字符串、GPIO 单元数和映射范围；不自动更改任何引脚。调用者必须自行确认引脚归属和外部接线，即使引脚当前是输入，也不一定可以安全驱动。已有复用功能不会被该接口覆盖；该接口尚未注册为用户可用的 GPIO 设备，也没有实现中断、上下拉或引脚所有权管理。
- 使用 `./scripts/build_rpi4b_cli.sh --qemu --gpio-test` 和 `./tests/test_rpi4b_gpio.sh` 验证模拟 GPIO17 的输入、输出高低、复用保护和无效 DTB 拒绝。QEMU GPIO 模型不能代替实际电平或电气连接测试。
- 真机启动 DTB 启用 `/emmc2bus/mmc@7e340000`，兼容串为 `brcm,bcm2711-emmc2`；CPU 地址 `0xfe340000`，GIC ID 158，标志 `0x00000004`。`/soc/mmc@7e300000` 在该 DTB 中被禁用。`emmc2bus` 的 `dma-ranges` 与 CPU 地址转换不同，尚不能用于 DMA。
- `./scripts/build_rpi4b_cli.sh --qemu --storage-test` 和 `./tests/test_rpi4b_emmc2.sh` 验证 eMMC2 的只读寄存器探测、模拟 SD 卡有无和无效资源拒绝；可丢弃的虚拟 SD 镜像在测试前后 SHA-256 一致。QEMU 11.1.4 的 eMMC2 模型可通过 `bus=/generic-sdhci/sd-bus` 单独连接测试镜像；此连接方式依赖当前模型，不能代替真机验证。
- 真机组合诊断镜像通过 `./scripts/build_rpi4b_cli.sh --gpio-test --storage-test` 构建，SHA-256 `d6a96d2bf73b6e2ea12a5a205867a6a2d786f745ced37ac55713d6d8592de284`，CRC32 `57236f4a`；只加载到 RAM，GPIO 只读检查通过，eMMC2 状态为 `0x1fff0000`、能力为 `0x45ee6432`。状态寄存器报告 `present=1`，但 DTB 标注 `broken-cd`，不能据此认定插拔检测可靠。测试没有配置 GPIO 输出或向 SD 卡发送命令，之后已恢复正常网络镜像。
- 上述探测自身不发送 SD 命令。下述独立驱动支持只读扇区访问，写入和 FAT 模式另行显式启用；本轮 FAT 真机写入记录见下文，不代表 GPIO 或其他 SD 模式完成验收。

### 实验性 SD 只读块设备

- 默认构建不启用该驱动。使用 `./scripts/build_rpi4b_cli.sh --sd-readonly` 构建单独的真机镜像，启动后尝试注册只读块设备 `/dev/mmcsd0`，失败会报告阶段和错误，shell 仍可使用；`--qemu --sd-readonly` 是不能用于真机的模拟镜像。设备是块设备，不是 shell 可直接 `cat` 的字符设备；只读模式的根文件系统仍为易失性 TMPFS。
- 驱动针对 3.3 V SD v2 SDSC/SDHC/SDXC 卡提供 512 字节块读取，容量必须可由当前配置的 `blkcnt_t` 表示；不保证兼容所有卡。它使用 1 位、约 400 kHz 的 PIO 轮询和单块读取，按 CSD 检查容量，串行化访问，并拒绝写入、越界和无效资源。它不支持 SD v1、MMC/eMMC、SDIO、UHS、DMA、中断或热插拔；读取失败后设备标记不可用，当前需要重启重新初始化。`broken-cd` 表示不能依赖插拔检测，使用期间不得更换卡。实际时钟、电源和引脚依赖固件配置及控制器能力寄存器，尚无通用时钟/电源驱动。
- BCM2711 控制器使用 32 位寄存器访问，低速时写入之间需留出时钟同步间隔；参考 [Linux BCM2711 iProc SDHCI 驱动](https://github.com/torvalds/linux/blob/master/drivers/mmc/host/sdhci-iproc.c)中针对该兼容串的访问约束和最低时钟限制。此实现不使用 `dma-ranges` 或将 CPU 地址当作 DMA 地址。
- QEMU 测试使用 64 MiB SDSC 和 4 GiB SDHC 可丢弃镜像，比较首、次和末扇区内容，检查连续多扇区读取、越界、无卡超时、禁用节点、只读设备注册和镜像前后完整 SHA-256。QEMU 模型的通过不代表所有实际卡或异常均通过验证。
- 真机使用上述 Rev 1.4、8 GiB 板卡及其启动卡，仅以独立 RAM 诊断镜像执行初始化与读取，不发送写入命令。镜像 SHA-256 `1f2fd692c4f0be0cdefced47e084579e9eaba221919688c757fa0db1e5f024e2`，长度 1458176 字节、CRC32 `d14b758a`；卡报告 62333952 个扇区。SinxOS 读出的首、次和末扇区 CRC32 分别为 `fd5e6b4c`、`b2aa7578`、`b2aa7578`，均与 U-Boot 的只读结果一致。之后已软件复位并确认恢复原自动网络主镜像。此测试未验证写入、断电恢复、拔插、速度或其他型号的卡。
- 单独构建的 `--sd-readonly` 真机镜像也已通过 RAM 启动，SHA-256 `8ffde026cb9a3da0c09e379ba9a34a1b077207577a2b244c3ac34924d46bdc96`、长度 1454080 字节、CRC32 `2768f52e`；启动时成功注册只读块设备，`ls /dev` 可见 `mmcsd0`，测试后已恢复原自动网络主镜像。

### 实验性 FAT 用户分区

- 可使用 [磁盘镜像 CLI](./rpi4b-qemu-cli.md#creating-a-partitioned-disk-image) 生成包含两个 FAT32 分区的新镜像；它不会直接修改实体卡。生成的镜像尚未经过真机启动验证。
- `--sd-fat` 将经过检查的第二个 MBR 主分区 `/dev/mmcsd0p2` 挂载为可写根文件系统；系统启动分区不是根文件系统。卡必须有有效 MBR、第一和第二 FAT32 主分区（类型 `0x0b` 或 `0x0c`），第一分区位于第二分区之前；所有非空主分区范围必须在卡内且两两不重叠。不支持 GPT 和扩展分区。第二分区须是卷标 `SINXOSDATA` 的 FAT32，BPB 的隐藏扇区数必须等于其起始扇区；起始和长度目前均不超过 `INT32_MAX` 扇区。
- FAT 模式下，即使通过整卡设备 `/dev/mmcsd0` 写入，也只允许访问已验证的第二分区。校验或挂载失败时报告错误，不回退到可写 TMPFS。仅 `--sd-write` 而未启用 `--sd-fat` 时，整卡写入**不受此分区限制**，只能用于可丢弃的测试介质，不能用于启动卡。
- QEMU 的双分区镜像测试覆盖文件创建、覆盖、追加、复制、正常重启后读取、越界写入拒绝、错误布局拒绝和只读介质；同时验证 MBR 与整个系统分区不变，并对两个分区运行 `fsck.fat -n`。`writefile [--append] FILE TEXT...` 在写入后调用 `fsync` 并报告错误；`reboot` 不执行全局文件系统同步，正常重启通过不代表突然断电安全。QEMU 的结果也不能证明真实介质故障处理正确。
- 启动卡共 62333952 个 512 字节扇区。原来只有一个几乎占满卡的 FAT32 分区；离线修改前已保存完整扇区镜像，并逐字节比对原卡和备份。当前第一分区起始 2048、长度 98304 扇区（48 MiB，约 50.33 MB），第二分区起始 100352、长度 62232576 扇区（约 29.67 GiB），均为类型 `0x0c`；第二分区的 FAT32 卷标为 `SINXOSDATA`。调整到当前大小前还备份了原系统分区和分区表，重建了小容量 FAT32 启动分区并恢复文件。启动文件与备份归档逐项比较一致，两个文件系统检查通过；主机向用户分区写入测试文件、卸载、重新挂载并读取成功，随后删除测试文件。该写入测试前后 MBR 和整个系统分区内容不变。
- 上述分区操作当时只完成读卡器上的主机验证；本轮已验证重新分区后的原固件/U-Boot 启动及下文列出的 SinxOS 用户区操作。保留修改前的完整备份。准备其他卡时，也必须先离线备份并验证，再缩小 FAT 文件系统及分区；不能只改分区表或格式化现有启动分区。
- 分区前使用仅加载到 RAM 的 `--sd-fat` 真机诊断镜像（SHA-256 `0e5b6e4f36686b9097e4934676869960684bf30be43d86ecc29d716ff2c892ce`，长度 1490944，CRC32 `8ab98d43`），确认当时的单分区卡被拒绝、文件写入失败；U-Boot 对扇区 0、1、2048 和 2080 的测试前后 CRC32 一致，之后已恢复原自动网络主镜像。此结果只验证拒绝路径，不能说明真机写入已经可用。

## 真机优先迭代与 SD 镜像更新

当前迭代以真实 Pi 4B 为主要验证环境：先运行相关主机测试和真机配置
构建，再部署、启动并记录实际结果，不要求每轮先运行 QEMU。现有
QEMU 脚本仍用于一次性镜像和故障注入，不能向其传入实体卡。

本轮 VFS 点路径修改已经通过主机测试和两种真机构建。读卡器上的启动
分区已备份，并更新以下文件；卸载后以只读方式重新挂载、逐字节比较
成功，随后正常卸载两个分区。未重分区、未格式化、未向用户区写入
测试数据；固件、DTB、`config.txt` 和 `uboot.env` 保持原内容。

| SD 启动分区文件 | 配置与用途 | 本轮字节数 |
| --- | --- | --- |
| `sinxos-rpi4b.img` | 真机 `--sd-fat`，只允许向已验证的第二用户分区写入 | 446464 |
| `sinxos-cli.img` | 真机默认 TMPFS 诊断入口；不是持久文件系统 | 405504 |

本轮 FAT 镜像 SHA-256 为
`84a9b16ec0865f66f6b756e5cc8551812d3dbf9a783c12c529c15014d6942935`，
长度 `0x6d000`，CRC32 为 `ffa01231`。每次重新构建必须重新计算，
不能沿用旧值。原启动文件备份保存在项目外，不是用户区的完整备份。
读卡器更新本身不代表真机通过；本轮另行执行的真机结果如下。

这张卡的固件仍加载 `u-boot.bin`，既有自动网络启动及回退环境没有
修改，因此不会自动选中上述 SD 新镜像。将卡插回已断电的 Pi、连接
串口并上电后，中断 U-Boot 倒计时；确认板卡、启动路径、分区和设备树，
再从 SD 加载本地镜像：

```text
mmc dev 0
mmc part
fatload mmc 0:1 0x00080000 sinxos-rpi4b.img
crc32 0x00080000 ${filesize}
printenv fdt_addr fdt_addr_r
fdt move ${fdt_addr} 0x02600000 0x20000
fdt header
booti 0x00080000 - 0x02600000
```

以上是逐条检查的命令，不是失败后仍继续执行的批处理。核对读取长度、
CRC、DTB 地址和复制结果后才能 `booti`；地址约束见下文。诊断时可以
明确改用 `sinxos-cli.img`，并核对它自己的长度和 CRC，不得把 TMPFS
结果当作 FAT 持久性通过。测试期间不执行 `saveenv`，不覆盖既有 TFTP
镜像，不修改 EEPROM、GPIO 输出或共享服务。

首次验收先确认 CLI、设备树与内存、定时器和 SD 根挂载，再在确认
不存在的新测试目录内验证点路径、修改保护及写后读回。正常软件重启
后重新从 SD 加载同一镜像，核对内容及系统分区保护；突然断电另行
授权和设计，不能由正常重启结果推断。

### 本轮真机 VFS 记录

- 板卡：Pi 4 Model B Rev 1.4，8 GiB，原 32 GB SD32G 卡；串口
  115200/8N1。U-Boot 为 `2025.01-rc3-00063-g5d2c997b22ec`；
  原自动网络启动 CLI、软件复位及上述双分区布局已核对。
- 使用上表 446464 字节 FAT 镜像，实际 SD 读取长度和 RAM CRC32
  `ffa01231` 与主机一致，传入复制到 `0x02600000` 的固件 DTB。
  每次均输出 `SD: FAT root mounted read-write` 并进入 CLI。
- [真机回归入口](../tests/test_rpi4b_hardware_vfs.py)完成两轮功能
  回归，分别仅使用新目录 `/SX1215A`、`/SX1215B`。点路径、
  `/dev/..`、无效前缀拒绝、末尾点目录保护、复制覆盖后目录分配、
  大小写同文件拒绝、不同空文件复制及相对路径读取均通过。
- 正常软件重启并从 SD 装载同一镜像后，源及重命名后的副本内容
  精确保持；测试目录已删除。最终一轮另在清理后重启，确认目录
  不存在，并再次检查系统分区。新 FAT CLI 保持运行。
- 完整 MBR CRC32 为 `2d26bb8d`，完整 48 MiB 系统分区 CRC32 为
  `89e03a8d`，各检查阶段均保持一致。该 U-Boot 不支持 `hash`
  命令，首次 SHA-256 尝试在数据写入前明确失败；上述 CRC32
  不属于密码学认证，也不是 SHA-256 校验。
- 真机堆统计总量为 804335616 字节，`uptime` 递增；没有验证
  全部 8 GiB、动态 DTB 保留区分配、SMP、实时性压力或硬件故障。
  U-Boot 交接仍报告两个 FDT 保留区登记失败，SinxOS 也提示动态
  DTB 保留区未分配；这些限制未在本轮修复，不能宣称完整内存支持。
- 本轮未运行真机 fsck、突然断电、GPIO 输出、EEPROM 更新或
  介质故障测试；没有保存 U-Boot 环境或更改用户管理的共享服务。

## 安全建立真机基线

1. 准备专用测试 microSD 卡，保持原启动介质及已知可用的备份不变。未经确认具体设备并取得所有者授权，不要格式化、烧录、覆盖或以可写方式挂载主机块设备。不要使用构建脚本的 `--clean` 选项：现有构建目录包含提供的 DTB 和启动文件。
2. 记录板卡修订版本及内存容量、电源、启动固件版本与文件、启动配置、内核版本和交叉编译器版本。修改测试卡前，先备份卡上现有内容。构建生成 `_build/raspi4b-cli/sinxos-rpi4b.img`，不要假设其他目录中的副本是最新版本。当前检查过的工作区中，`sinxos-sd` 内的副本与构建输出的哈希不同；部署前应比较哈希。
3. 在专用卡上使用兼容树莓派 4 的启动固件和 FAT32 启动分区。启动配置必须选择预期镜像，并启用 64 位模式、GIC 和 UART。检查固件的实际配置和覆盖层：修改 `disable-bt` 或 `stdout-path` 可能改变路由到引脚的 UART。保留之前的配置副本和恢复卡；QEMU 中可用的固件和覆盖层设置不能证明真机行为正确。
4. 断电后连接 **3.3 V 逻辑电平**的 USB-UART 转接器：树莓派引脚 8 GPIO14/TXD 接转接器 RX，引脚 10 GPIO15/RXD 接转接器 TX，地线接地线。不要连接转接器的 5 V 引脚。串口使用 115200 波特率、8 位数据位、无校验、1 位停止位、无流控。给板卡上电前先连接串口终端。
5. 先运行 [CLI 指南](./rpi4b-qemu-cli.md)中的 QEMU 检查，再从专用卡启动。保存包含错误信息的完整启动日志。检查 PL011 的 DTB 地址或明确的回退提示、shell 提示符、`echo` 双向交互、递增的 `uptime`、`dtinfo --summary`，以及 `ls /dev` 中的 `console`。保存 `dtinfo` 输出，并将其中的型号、所选控制台、内存及相关节点与输入 DTB 比较；固件在传递设备树前可能对其修改，仅凭摘要无法确定两者逐字节一致。测试一次受控重启。
6. 如果没有输出或结果不符，应断电、保留日志和测试卡、恢复已知可用的启动介质，并在进一步修改前排查固件、引脚复用、UART 选择、DTB 和地址映射。如果 DTB 或串口路由不符合预期，不能仅凭出现提示符就宣称成功。

### 已记录的真机测试

- 板卡：Raspberry Pi 4 Model B Rev 1.4，板卡修订号 `0xd03114`，按[官方修订号表](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#raspberry-pi-revision-codes)是 8 GiB 型号。固件启动日志显示 `MEM GPU: 76 ARM: 948 TOTAL: 1024`；这里的 1024 MiB 不是整板 RAM 容量。
- 启动链：SD 卡上的 `start4x.elf`、`fixup4x.dat`、`bcm2711-rpi-4-b.dtb` 和 `disable-bt` 覆盖层，经 U-Boot `2025.01-rc3-00063-g5d2c997b22ec` 通过有线 TFTP 载入。此次固件版本和最终 DTB 的哈希未记录；后续资产标识见下文。
- 镜像：`raspi4b-cli` 配置，SHA-256 `5e2e932d9672d173c1e3429875a7b6e0f3c15df9d568d91c87b2aff772e39a9a`；具体源码提交和编译器版本未记录。
- 外设：以太网连接主机，CP2102N USB-UART 转接器，115200 8N1；电源型号未记录。
- 结果：TFTP 传输 1441792 字节，内存中 CRC32 为 `c5776241`，与主机镜像一致。独立 DTB 副本交接后，控制台报告 PL011 地址 `0xfe201000`、DTB 已注册并进入 shell；`help`、`version`、`uptime`、`dtinfo --summary` 和 `ls /dev` 有响应，后者列出 `console`。
- 限制：U-Boot 输出了两条 FDT 内存区域保留失败消息，但本次仍启动成功，原因尚未确认。DTB 的内存描述不等同于内核已经安全管理的内存；此次没有验证内存压力、完整计时精度、SinxOS 网络或受控重启。U-Boot 中网络可用不代表 SinxOS 的网卡驱动可用。

### 内存信息排查

固件的 `ARM: 948` 与 DTB 第一个内存区间 `0x00000000..0x3b3fffff` 一致。DTB 另外描述了 `0x40000000..0xfbffffff`、`0x100000000..0x17fffffff` 和 `0x180000000..0x1ffffffff`；四段合计 8052 MiB，与修订号对应的 8 GiB 板卡相符，不是 1 GiB 板卡虚报为 8 GiB。启动日志中的 76 MiB 和低地址的 64 MiB 外设窗口分别解释了与 8192 MiB 之间的差额。这些信息不能替代物理内存检测，也不能直接用于分配。

上述旧镜像只静态映射低 768 MiB，堆从镜像末尾的 `0x001e0000` 延伸到 `0x30000000`；当时 `meminfo` 报告堆大小 803340288 字节。该记录不是新镜像的真机验证结果。

新实现仍只使用静态映射的低 768 MiB：堆起点必须落在 DTB 描述的有效 RAM 内，堆末端不能超过该 RAM 区间或静态映射的上限，也不能越过 FDT 保留映射或 `/reserved-memory` 中的固定保留区。保留区覆盖堆起点、设备树无效、缺少可用内存信息或堆小于 64 KiB 时，真机镜像拒绝启动。内核启动时会复制 DTB，因此 U-Boot 的 DTB 临时副本不需要一直留在堆外。

此实现**不分配动态保留区**；例如真机 DTB 中 `linux,cma` 只有动态分配约束而没有固定 `reg`，启动时会警告，不能将其视为已支持 CMA 或完整保留内存管理。当前也不扩展到高地址内存，不验证内核自身是否与所有保留区冲突。

QEMU 使用独立构建的模拟器专用镜像：因 QEMU 不通过 `x0` 传递 DTB，且部分测试 DTB 的内存范围是占位值，该镜像允许固定地址取 DTB 及未验证 RAM 的回退，并输出警告。**不得将该镜像用于真机**；默认构建的真机镜像不启用此回退。

#### DTB 堆边界真机验证

- 板卡及启动链同上；固件版本和最终 DTB 哈希仍未记录。使用真机配置镜像，SHA-256 为 `a189449f1dc5dd1d1d321aae43807815511b6fe5c5726a6e04a66f0a3dbed83c`，编译器为 xPack AArch64 GCC `15.2.1 20251203`。本次测试的源码包含未提交修改。
- 通过 TFTP 加载 1445888 字节到 `0x80000`，U-Boot CRC32 `bafaf2ed` 与主机一致；复制固件 DTB 到 `0x02600000` 后使用 `booti` 启动，未写入 SD 卡。
- 内核报告动态 DTB 保留区未分配，并进入 shell。`meminfo` 报告堆大小 803336192 字节，等于本镜像的堆起点 `0x001e1000` 到静态映射上界 `0x30000000` 的距离。`dtinfo --summary` 显示低地址 RAM 覆盖此范围；`dtinfo /reserved-memory` 显示 `linux,cma` 为动态请求、固定 `nvram@0` 位于堆外。
- `uptime` 从 22139 ms 增至 24145 ms，`echo` 与 `ls /dev` 正常。固定保留区截断和错误布局拒绝启动已在 QEMU 测试，但未在真机制造此类布局；尚未进行内存压力测试。
- U-Boot 再次报告两条 FDT 内存区域保留失败消息，原因尚未确认。启动成功不能消除此风险；动态保留区分配、内核自身与保留区的冲突检查及高地址内存支持仍待完成。

#### 启动资产与重复复位记录

- 在同一块板上通过 U-Boot 读取 SD 卡启动文件，计算 CRC32：`start4x.elf` 为 `5cb4262d`，`fixup4x.dat` 为 `8bf557aa`，`bcm2711-rpi-4-b.dtb` 为 `6fea1247`，`disable-bt.dtbo` 为 `0cf82752`，`u-boot.bin` 为 `95c867ac`。这些值与工作区提供的对应副本一致；CRC32 不提供加密级身份验证。
- 固件实际交给 U-Boot 的 DTB 长度为 57355 字节，串口导出后 CRC32 `8b21b124` 与板上计算一致，SHA-256 为 `2b7b85b0fb98368a10381885f9d31c3be28aef8424e7a8d37a079871b3890c0d`。该值指本次启动的内存副本，不等同于 SD 卡原始 DTB。
- 既有 TFTP 镜像 CRC32 `cb4ca903` 连续三次执行 `reboot`，每次均重新载入保存的 U-Boot 环境、校验镜像、进入 shell 并完成 `echo`。这只验证短时间重复复位，不等于长期稳定性测试。
- 新增 TFTP 镜像 `sinxos-rpi4b-8634c5919e79.img`，SHA-256 `8634c5919e7925630915e37b203c7f256931d9e3171834e719c5efa25b2ed49d`，长度 1449984 字节，CRC32 `26226c66`；原 `sinxos-rpi4b.img` 保留不变。
- U-Boot 已保存新镜像自动启动及旧 TFTP 镜像回退配置。故意令主镜像文件不存在时，已验证加载旧镜像并进入 shell；随后连续三次通过 `reboot` 加载保存的环境、新镜像并校验长度及 CRC，均进入 shell 且 `echo` 正常。新镜像的 `dtinfo --summary` 显示定时器 GIC ID 27、标志 `0x00000f08`，`uptime` 递增。倒计时中断后也已恢复自动启动。这是短时间验证，不代表长期稳定。

后续真机测试按以下模板记录：

```text
板卡型号 / 修订版本 / 内存容量：
固件 / 启动配置 / DTB 标识：
内核版本 / 配置 / 镜像哈希：
电源和串口转接器：
QEMU 版本及测试结果：
真机启动日志和 shell 命令：
观察到的结果 / 失败信息：
已知限制 / 下一步：
```

## U-Boot 网络加载

以下手动流程对应上述已验证的测试环境，镜像只加载到内存，不覆盖 SD 卡。先保留可恢复的 SD 卡启动配置；不要在未备份和确认恢复方法的情况下使用 `saveenv` 覆盖已有环境。

新版 shell 提供 `reboot` 命令，通过 DTB 中的 BCM2711 电源管理/看门狗节点请求复位；复位后由现有启动链再次进入 U-Boot。该命令不会同步文件系统，未保存数据会丢失；当前使用 TMPFS，不应将它视为持久化存储安全重启方案。若 DTB 缺少该节点、节点禁用或地址不匹配，命令会报告错误而不会写入看门狗寄存器。

当前真机启动 DTB 未声明 PSCI；这不足以证明固件内部完全没有 PSCI 实现，但不能据此安全使用 PSCI 复位。本实现没有尝试未声明的 SMC/HVC 调用。首次部署带 `reboot` 的镜像时，旧内核没有该命令，仍需先进入 U-Boot；若复位未成功，也需要人工恢复。

已在上述 Raspberry Pi 4B 真机验证：镜像 SHA-256 为 `ef53941f56fd41f0da7a696ed7693d82343775e619a43bf2e62ab50a591e7419`，TFTP 传输 1445888 字节，CRC32 为 `cb4ca903`。`reboot extra` 被拒绝；执行 `reboot` 后，无需断电即可重新经过固件并通过 TFTP 再次启动同一镜像。该测试卡现已配置下述自动网络启动；复位不会将新镜像写入 SD 卡。

主机网卡示例为 `eno1`、地址 `192.168.1.2/24`，板卡使用 `192.168.1.3/24`；根据实际网络修改，避免与其他设备冲突。构建后在主机上准备当前镜像并启动只读 TFTP 服务，服务绑定指定接口，仅允许该客户端地址访问对应目录：

```sh
./scripts/build_rpi4b_cli.sh
tftp_root=$(mktemp -d)
install -d "$tftp_root/192.168.1.3"
install -m 644 _build/raspi4b-cli/sinxos-rpi4b.img \
  "$tftp_root/192.168.1.3/sinxos-rpi4b.img"
sudo dnsmasq --no-daemon --conf-file=/dev/null --port=0 --no-resolv --no-hosts \
  --interface=eno1 --listen-address=192.168.1.2 --bind-interfaces \
  --enable-tftp=eno1 --tftp-root="$tftp_root" --tftp-unique-root=ip \
  --tftp-secure --user="$(id -un)" --group="$(id -gn)" --log-facility=-
```

上面需要已安装的 `dnsmasq` 和系统授权；该服务不启用 DNS 或 DHCP。另开主机终端计算镜像 CRC32：

```sh
python3 -c 'import sys,zlib; print("%08x" % zlib.crc32(open(sys.argv[1],"rb").read()))' \
  _build/raspi4b-cli/sinxos-rpi4b.img
```

在串口 U-Boot 提示符依次输入：

```text
setenv ipaddr 192.168.1.3
setenv serverip 192.168.1.2
setenv netmask 255.255.255.0
ping 192.168.1.2
tftpboot 0x00080000 sinxos-rpi4b.img
crc32 0x00080000 ${filesize}
```

确认传输字节数和 CRC32 与主机镜像一致，再使用固件提供的设备树创建独立副本并启动：

```text
printenv fdt_addr fdt_addr_r
fdt move ${fdt_addr} ${fdt_addr_r} 0x20000
fdt header
booti 0x00080000 - ${fdt_addr_r}
```

确认 `fdt_addr` 和 `fdt_addr_r` 存在，且副本地址和容量不与镜像、U-Boot 或其他保留区重叠；测试环境的 `fdt_addr_r` 为 `0x02600000`。`fdt move` 或校验失败时不要执行 `booti`。不要直接将 `${fdtcontroladdr}` 作为待修改的启动设备树：在本次 U-Boot 配置中它会被原地修改，曾导致启动停在内核交接之前。此镜像链接在 `0x80000`，不要假设从任意地址执行均可。

新构建后需重新复制镜像到 TFTP 目录。停止测试时在运行 `dnsmasq` 的终端按 Ctrl+C，并删除刚创建的临时目录；不要删除或覆盖 SD 卡上的原始启动文件。

### 可恢复的自动网络启动

以下首次安装示例只适用于上面的已验证板卡、U-Boot 和网络地址；它只回退到原 `bootcmd`，不包含本测试卡后来新增的旧 TFTP 镜像回退。它把预期镜像长度和 CRC32 固定在 U-Boot 环境中；每次更换镜像必须同步更新这两个值。TFTP 和 CRC32 **不提供认证**，只能在可信的隔离网络使用。U-Boot 的 `tftpboot` 在接收时没有强制长度上限，后续检查不能防止不可信服务器发送过大文件覆盖内存。

首次安装前确认 `fatls mmc 0:1` 没有 `uboot.env`，保存完整的 `printenv` 输出并备份测试卡。若已有环境文件或 `sx_*` 变量，先评估并备份，不要覆盖。确认既有 TFTP 目录中的镜像是预期版本；不要修改他人的服务或目录。确保串口可用、已知原启动配置和恢复卡可用。以下命令修改临时环境；应先运行 `run sx_boot` 测试，成功后重启并重新输入配置，再运行 `saveenv` 将环境写入 FAT 分区。

```text
setenv sx_original "${bootcmd}"
setenv sx_ip 192.168.1.3
setenv sx_server 192.168.1.2
setenv sx_netmask 255.255.255.0
setenv sx_file sinxos-rpi4b.img
setenv sx_size 0x161000
setenv sx_crc 0xcb4ca903
setenv sx_check 'if itest ${sx_size} -gt 0 && itest ${sx_size} -le 0x2580000; then if tftpboot 0x80000 ${sx_file}; then if itest ${filesize} == ${sx_size}; then crc32 0x80000 ${filesize} 0x3000000; if itest.l *0x3000000 == ${sx_crc}; then true; else echo SINXOS_CRC_ERROR; false; fi; else echo SINXOS_SIZE_ERROR; false; fi; else echo SINXOS_TFTP_ERROR; false; fi; else echo SINXOS_IMAGE_BOUND_ERROR; false; fi'
setenv sx_boot 'setenv ipaddr ${sx_ip}; setenv serverip ${sx_server}; setenv netmask ${sx_netmask}; setenv netretry no; setenv tftptimeout 1000; setenv tftptimeoutcountmax 3; if run sx_check; then if fdt move ${fdt_addr} 0x02600000 0x20000; then if fdt header; then booti 0x80000 - 0x02600000; fi; fi; fi; echo SINXOS_BOOT_FAILED; false'
setenv bootcmd 'run sx_boot; echo SINXOS_FALLBACK; run sx_original'
setenv bootdelay 5
```

不要在已安装自动启动后再次执行 `setenv sx_original "${bootcmd}"`，否则会丢失原启动命令并产生循环。上述 `sx_size` 和 `sx_crc` 只适用于记录中的镜像。更新镜像前，对**即将提供给 TFTP 的同一文件**计算值：

```sh
image=_build/raspi4b-cli/sinxos-rpi4b.img
printf 'setenv sx_size 0x%x\n' "$(stat -c %s "$image")"
printf 'setenv sx_crc 0x%s\n' "$(python3 -c 'import sys,zlib; print("%08x" % zlib.crc32(open(sys.argv[1],"rb").read()))' "$image")"
```

检查镜像和目标 TFTP 文件的哈希一致后，在倒计时按键进入 U-Boot；使用新文件名时还需更新 `sx_file`。输入生成的两条命令，运行 `run sx_check` 验证；通过后执行 `saveenv`，再执行 `run bootcmd`。检查失败时不要保存，也不要启动；恢复原镜像或重新核对配置。新镜像大小不能超过 `0x2580000` 字节，以免与 `0x02600000` 的 DTB 副本重叠。此检查不保护传输过程。

倒计时五秒内按任意键可中断自动启动。首次安装示例在网络或校验失败时运行保存的原 `bootcmd`；本测试卡原命令尝试不存在的 `mmc 0:2`，最终停在 `U-Boot>`。要恢复原启动行为，在 U-Boot 输入 `setenv bootcmd "${sx_original}"`、`setenv bootdelay 2`，核对 `printenv bootcmd bootdelay` 后运行 `saveenv`；这不会删除 `uboot.env` 或其他变量。需要完整恢复原卡状态时使用事先备份或恢复卡。

本次安装前确认环境文件不存在并保存了原环境；安装后 `uboot.env` 为 16384 字节。首次配置验证了重置后自动进入 shell、倒计时中断，以及文件不存在、网络不可达、长度和 CRC 错误时拒绝启动。

本测试卡目前保存的 `bootcmd` 是 `run sx_boot; echo SINXOS_PRIMARY_FAILED; run sinxos_recovery_boot; echo SINXOS_FALLBACK; run sx_original`。主镜像使用上述新文件；`sinxos_recovery_*` 保留旧文件名、长度和 CRC，主镜像加载或校验失败时先尝试旧 TFTP 镜像，再尝试原启动命令。旧镜像仍依赖同一 TFTP 服务和网络，不能在服务或网络整体不可用时保证恢复。既有服务未停止，旧文件未覆盖；新文件位于现有服务目录的客户端子目录中。该目录位于 `/tmp`，主机重启或清理后可能丢失，需重新提供并核对这两个文件，否则板卡可能停在 U-Boot。新构建不会自动发布或更新 U-Boot 参数。

已将两个文件另存到主机持久目录 `$HOME/.local/share/sinxos/tftp/192.168.1.3/`，并核对 SHA-256 分别为上述 `8634c591...` 和 `ef53941f...`。当前运行的服务仍使用 `/tmp`，持久副本不会自动使服务在主机重启后恢复。服务停止后，在相同网络接口和地址可用的情况下，可以从该目录手动启动等价的只读服务：

```sh
sudo dnsmasq --no-daemon --conf-file=/dev/null --port=0 --no-resolv --no-hosts \
  --interface=eno1 --listen-address=192.168.1.2 --bind-interfaces \
  --enable-tftp=eno1 --tftp-root="$HOME/.local/share/sinxos/tftp" \
  --tftp-unique-root=ip --tftp-secure --user="$(id -un)" \
  --group="$(id -gn)" --log-facility=-
```

不要与现有监听相同地址和端口的服务同时启动。该命令需要主机管理员权限；仅在可信隔离网络使用，并在重新部署后再次验证实际 TFTP 启动。当前没有安装主机自启动服务。

### U-Boot FDT 保留区告警排查

执行 `booti` 前的 `bdinfo` 已显示 `0x0..0xfff` 为 `no-overwrite`，`0x3f13a260..0x3f13a341` 为 `no-map`；固件 FDT 的 reservation map 和 `/reserved-memory/nvram@0` 分别描述了相同区域。启动时两条错误的地址、长度和标志与之相符。

对板上 U-Boot 副本（SHA-256 `aefdcb10b0246409cc02e13d305b5f7f97d04baf523b1dbc5afe1379dd510ac1`）反汇编后，FDT 保留错误打印路径调用的 LMB 保留函数先检查已有区域；重复范围发生重叠且请求标志非零时直接返回失败，未进入后续 EFI 通知路径。结合 `booti` 前 `bdinfo` 中上述区域已按相同范围和标志保留，可以将这两条日志定位为重复保留报告，而非这些区域未被 LMB 保留。

这一行为与上游记录的问题一致：[LMB 重复保留处理](https://github.com/u-boot/u-boot/commit/8b8b35a4f5edc8c3579ff82500b32655f94ec4c8)和 [FDT 启动处理](https://github.com/u-boot/u-boot/commit/5a6aa7d59133)共同区分已保留区域并避免误报。当前板卡的准确源码和配置仍未找到，尚未编译或部署修复版 U-Boot；升级或回移补丁前应核对具体版本，并测试真正冲突的保留区仍被拒绝。不要删除 DTB 保留项或仅隐藏告警。上述诊断只针对这两条日志，并不证明其他保留区处理完全安全；SinxOS 自身的动态保留区和内核与保留区冲突检查也仍未完成。

## 实施顺序

1. 完成真机启动基线，并根据实际板卡、DTB 和可用外设完善本清单。
2. 围绕真实驱动扩展设备发现和资源处理：兼容字符串匹配、中断、时钟、复位、引脚和安全映射；区分 CPU 地址与 DMA 地址，并保留早期诊断能力。
3. 验证 CPU、中断与定时器、GPIO 和串口功能，再实现 SD/MMC 和持久化存储。
4. 添加 PCIe/USB 和网络协议栈，再推进 Wi-Fi、蓝牙和多媒体。承诺功能覆盖范围前，先调研固件、文档、模型和许可证；能使用 QEMU 的部分先做模拟测试，所有声明支持的硬件功能都需要真机测试。

当前设备树访问层提供节点及所有祖先的状态检查，PL011 控制台和看门狗复位共用该检查；任一节点禁用或状态无效时拒绝使用。还支持通过继承的 `interrupt-parent` 解析直接连接 GICv2 的 `interrupts`：`dtinfo --summary` 可显示 ARM 虚拟定时器的 GIC ID 和原始标志。实际启动 DTB 的虚拟定时器为 PPI 11，即 GIC ID 27；现有定时器驱动仍使用固定配置，解析结果目前只用于诊断，不代表定时器已由 DTB 配置。`interrupts-extended`、中断桥接和其他控制器尚不支持，不能将 GIC ID 等同于所有平台的软件 IRQ。现有 `ranges` 转换得到的是 CPU 物理地址，不处理 `dma-ranges`，不能作为 DMA 地址。通用时钟、复位和引脚资源仍待实现。

包含该诊断的最终测试镜像 SHA-256 `8634c5919e7925630915e37b203c7f256931d9e3171834e719c5efa25b2ed49d`，长度 1449984 字节、CRC32 `26226c66`。该镜像先通过串口加载到真机 RAM 验证，随后通过上述持久化网络启动配置重复验证；`dtinfo --summary` 报告 GIC ID 27、标志 `0x00000f08`，`uptime` 递增。这不证明中断屏蔽、频率精度或 SMP 正确。

#### 定时器中断与调度验证

当前单核 CLI 使用非 tickless 周期定时器：驱动将 ARM 虚拟定时器固定为 PPI 11，即 GIC ID 27，与实际启动 DTB 的 ID 一致；中断处理函数调用 `nxsched_process_timer()`，后者更新系统 tick 并处理任务调度与看门狗。驱动尚未使用 DTB 配置中断或校验触发标志。

通过 `./scripts/build_rpi4b_cli.sh --qemu --timer-test` 和 `./tests/test_rpi4b_timer.sh` 构建并验证了独立 QEMU 诊断镜像。该测试让高优先级任务睡眠 300 ms，同时低优先级任务忙循环；只有睡眠任务被定时器唤醒并抢占忙任务后才会通过，并以 ARM 虚拟计数器检查耗时为 250–1500 ms。QEMU 的一次结果为 301061 微秒。

真机诊断镜像通过 `./scripts/build_rpi4b_cli.sh --timer-test` 单独构建，SHA-256 `7b328de0da9d03046374da7aa4e3a2c1ef37e9434669121f74637dd3b1cf37ec`，长度 1454080 字节，CRC32 `3aa593c8`。临时经 TFTP 加载到 RAM 并核对长度和 CRC 后，测试结果为 `TIMERTEST PASS elapsed_us=300343 error=0`，`dtinfo --summary` 显示 GIC ID 27、标志 `0x00000f08`。随后 `reboot` 已恢复保存的正常网络镜像；没有将诊断镜像设置为自动启动镜像。

这验证了当前单核配置下的周期 tick、阻塞唤醒及对忙任务的抢占；未验证 SMP、中断屏蔽与嵌套、长时间精度或独立时钟源。计数器与定时器共享架构时钟，因此耗时检查不构成对绝对频率精度的证明。

SinxOS 基于 NuttX 的抢占式实时内核，可归类为 RTOS；这不等于已证明硬实时性能。当前尚未测量最坏中断响应、调度延迟和抖动，也未对任何截止时间作保证。

此修改的真机镜像 SHA-256 为 `e136d8ead8fc9cf49aa82bccd12c99d445b444b1bf70c906f29b28893b2c3468`。通过 YMODEM 仅加载到 RAM，长度 1445888 字节、CRC32 `47f20491` 均已核对；真机进入 shell，`echo` 和 `reboot` 可用，随后自动网络启动回到原固定哈希的镜像。父节点禁用和无效状态通过主机 DTB 测试，未在真机修改设备树制造这两种情况。
