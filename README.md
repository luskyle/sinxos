# SinxOS

SinxOS 是基于 NuttX 演进的实时操作系统项目，目前正以 Raspberry Pi 4B
为目标重构内核和板级支持。当前以串口 CLI 为验收入口，采用真机优先
迭代，QEMU 保留用于一次性镜像和故障注入；项目仍处于实验阶段。

## 当前状态

- QEMU 和一块真实 Pi 4B 已能进入串口 shell。默认根文件系统为易失性
  TMPFS，重启后文件不会保留。
- QEMU 已覆盖设备树、定时器调度、GPIO、SD 块设备和 FAT 的部分场景。
  真机已验证部分串口、GPIO 只读访问及 SD 扇区读取。
- 公共 GPIO/pinctrl 已增加引脚组占用、mux/pull 和失败恢复，BSP
  只读快照已补完整寄存器窗口校验并重建镜像，真机快照及写入未验收；I²C BSC 已有默认关闭的
  轮询核心、重复起始与 OS master 适配，主机故障模型和 ARM64 编译
  已通过，板级总线和真实收发/波形仍待接入与验收。
  分项状态见[驱动清单](docs/rpi4b-driver-checklist.md)。
- SDHCI/SDIO 真机已验证 CMD52、CMD53 字节/块读取、错误恢复、主机 IRQ
  和与 eMMC2 共用 IRQ158；包括额外 192 次 SDIO 读取、交替 SD DMA 读取
  及 SDIO 解绑后 SD 中断继续工作。BCM43455 背板驱动已在真机核对
  800 KiB RAM，并通过 1/4 位总线下 4096 字节块写读、跨窗口传输及
  原 RAM/停止核心状态恢复。支持切换 1/4 位
  总线；PCIe 已初始化并发现 VL805，xHCI 已枚举板载 USB Hub 并通过
  128 次状态读取与停止 DMA。BCM43455 固件与 NVRAM 共 645379 字节已在
  真机逐段上传/读回，CR4/HT/Function 2/SDPCM v4 就绪并恢复控制状态。
  SDPCM/CDC 已在真机查询版本 7.45.234 和有效 MAC 并恢复。外部 CLM
  4733 字节七段下载、零状态和版本查询也已真机通过。原始 CDC 能力查询
  已核对 ioctl v2、合法信道、双频和当前 country，并验证事件掩码恢复，
  被动扫描也已真机收到成功事件并解析 16 条 2.4 GHz BSS，DOWN/掩码/
  核心/SD 恢复通过。5 GHz 实际发现和关联/数据联网仍待验收；显式开放/
  WPA2 控制、独立 worker WLAN 网卡和常驻 BSP 已有主机模型与 ARM64
  链接。无关联 runtime 真机二次枚举超时，修正与原 SD 恢复待重验。
  记录见硬件指南。
  尚未接入 USB 设备类、Wi-Fi 联网或蓝牙协议栈。
- PM 看门狗通过设备 ioctl 的启动、喂狗、停止、重启及故意超时复位
  真机验收；诊断后恢复原 SD 启动。
- GENET 已接入 IPv4/ARP/UDP 栈，100 Mbps 下 529 次实际载荷回显和
  两次接口启停通过；千兆仍有 CRC 丢包待隔离。PL011 中断接收已真机
  校验 4096 字节突发，TX 仍轮询。两者均为可选配置，默认关闭。
- 重新分区后的原固件/U-Boot 启动及 SinxOS FAT 用户区写入、复制覆盖、
  点路径保护和正常重启持久性已在一块 Pi 4B 上通过；完整 MBR 和
  48 MiB 启动分区 CRC32 保持一致。真机 fsck、介质故障和突然断电
  尚未验证，不能据此宣称全部 SD 能力或持久性安全。
- CLI 支持系统信息、设备树查看和基础文件操作；它不是完整的 POSIX
  shell。具体功能与限制见 [QEMU CLI 指南](docs/rpi4b-qemu-cli.md)，
  硬件验证范围见 [硬件指南](docs/rpi4b-hardware.md)。

## 快速开始：QEMU

在 Linux 主机上准备 CMake、Ninja、`aarch64-none-elf` GCC 工具链和
支持 `raspi4b` 的 `qemu-system-aarch64`。首次构建可能需要下载 libfdt。

```sh
./scripts/build_rpi4b_cli.sh --qemu
./scripts/run_rpi4b_cli.sh
```

串口中出现 `sinxos-rpi4b>` 即可使用 CLI，例如 `help`、`version`、
`meminfo`、`dtinfo --summary` 和 `ls`。非交互冒烟测试：

```sh
./scripts/run_rpi4b_cli.sh --smoke
```

QEMU 构建输出位于 `_build/raspi4b-qemu-cli/`，采用模拟器专用配置，
**不得用于真机**。不带 `--qemu` 的构建使用真机配置，启动路径及固件
要求请先阅读 [硬件指南](docs/rpi4b-hardware.md)。

可选的精简构建使用独立目录，不覆盖默认调试镜像：

```sh
./scripts/build_rpi4b_cli.sh --qemu --release
./tests/test_rpi4b_release.sh
```

`--release` 使用 CMake `MinSizeRel`，目前 QEMU 裸镜像约为 308 KiB；
默认调试裸镜像约为 396 KiB，大小随配置和工具链变化。未启用代码堆时
不再固定预留 1 MiB；启用后仍保留原空间。具体优化、测试及限制见
[脚本说明](scripts/README.md#精简构建)。

## SD 镜像

构建产生的 `sinxos-rpi4b.img` 是裸内核，不是可直接作为完整 SD 卡使用的
分区镜像。可用主机端工具将自行准备的 Pi 启动文件制作成新磁盘镜像：

```sh
./scripts/build_rpi4b_cli.sh --sd-fat
# 自行准备 boot-files/，包含固件、DTB、config.txt 和构建出的内核。
./scripts/create_rpi4b_sd_image.py \
  --boot-dir boot-files --output sinxos-disk.img --size 256MiB
```

该工具生成 MBR、FAT32 系统区和 `SINXOSDATA` 用户区，支持自动估算系统区
或通过 `--boot-size` 手动指定。它不会直接写入实体卡，也不会验证启动
文件是否能在真机启动。镜像写入工具会覆盖目标设备的数据；先备份并确认
设备及容量。数据区不会自动扩展至比镜像更大的卡。依赖、分区规则和安全
限制详见 [脚本说明](scripts/README.md#生成分区镜像)。

## 测试

```sh
python3 -m unittest discover -s tests -p test_rpi4b_sd_image.py -v
./scripts/build_rpi4b_cli.sh --qemu --sd-fat
./tests/test_rpi4b_sd_fat.sh
```

各测试脚本所需的构建配置、主机依赖、验证内容和限制见
[测试说明](tests/README.md)，各功能的测试步骤和预期见
[回归测试用例清单](tests/regression-test-cases.md)。
测试使用临时镜像，不需要实体 SD 卡。

## 代码结构与启动

| 路径                | 用途                                       |
| ------------------- | ------------------------------------------ |
| [kernel/](kernel/)   | 内核、架构支持、调度、内存、中断和时间管理 |
| [libs/](libs/)       | C 库、文件系统、驱动接口及 shell 等组件    |
| [bsp/](bsp/)         | 板级配置和树莓派 4B 板级实现               |
| [drivers/](drivers/) | 可复用的设备驱动；板级资源发现和接线仍由 BSP 负责 |
| [sinxos/](sinxos/)   | 项目头文件和公共接口                       |
| [scripts/](scripts/) | 构建、QEMU 运行和镜像生成工具              |
| [tests/](tests/)     | 主机端与 QEMU 测试、设备树测试样本         |
| [docs/](docs/)       | 使用指南和硬件验证记录                     |

内核从架构和板级早期初始化进入 [sinxos_start.c](kernel/init/sinxos_start.c)，
初始化内存、调度、文件系统、中断和其他已配置子系统；随后由
[sinxos_bringup.c](kernel/init/sinxos_bringup.c) 启动已配置的工作线程、
板级后期初始化和 init 入口。实际启动组件取决于构建配置。

# 与 NuttX 比较

**结论：相似程度很高，尤其是内核核心；现阶段更准确地说，SinxOS 是在 NuttX 基础上裁剪和重构的系统，而不是完全独立的新内核。**

上游当前源码与本仓库：

| 部分             | 相似程度 | 依据                                                                                                                            |
| ---------------- | -------- | ------------------------------------------------------------------------------------------------------------------------------- |
| 启动与调度       | 高       | `启动代码`和`调度器`保留大量相同结构和接口；但并非完全一致，例如当前上游 `sched_lock` 返回 `void`，本项目返回 `int`。 |
| 内存与文件系统   | 高       | `堆分配器`与 `VFS 挂载代码`仍可看到明显的上游实现及 `nx_*` 接口。                                                         |
| 板级、CLI 和工具 | 差异较大 | 我们围绕 Pi 4B 实现了`板级支持`和`独立 shell`，并新增镜像与测试工具。                                                       |
| 功能与成熟度     | 不能等同 | 当前 `Pi 4B 配置`只启用部分功能；源码存在不代表已构建或验证。                                                                 |

SinxOS 将逐步替换继承实现并建立独立架构；阶段、验收标准和当前状态见
[NuttX 解耦路线](docs/nuttx-independence-roadmap.md)。

当前实现、机制与验证不足的分析见[项目现状与问题分析](docs/project-assessment.md)。
