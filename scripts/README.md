# 构建、运行与镜像工具

本目录存放 SinxOS 树莓派 4B 的主机端工具；测试脚本和运行方法见
[tests/README.md](../tests/README.md)。以下命令均从仓库根目录执行。
这些工具目前面向 Linux 主机，QEMU 构建和真机构建使用不同配置。

## 工具一览

| 工具 | 用途 |
| --- | --- |
| `build_rpi4b_cli.sh` | 构建树莓派 4B CLI 的内核 ELF 和裸内核镜像 |
| `run_rpi4b_cli.sh` | 在 QEMU 中交互启动 CLI，或使用 `--smoke` 验证基本交互 |
| `create_rpi4b_sd_image.py` | 将已有启动文件制作成包含系统区和数据区的 SD 卡整盘镜像 |
| `rpi4b_relay_reset.py` | 通过 CH340 USB 串口继电器给 Pi 4B 发一次有界断电脉冲 |

## 构建 CLI

依赖 CMake、Ninja、`flock` 和 ARM64 裸机交叉编译工具
`aarch64-none-elf-gcc`、`aarch64-none-elf-g++`、
`aarch64-none-elf-objcopy`。首次构建时，libfdt 集成可能需要下载依赖。

```sh
./scripts/build_rpi4b_cli.sh          # 真机配置
./scripts/build_rpi4b_cli.sh --qemu   # QEMU 专用配置
```

默认输出分别位于 `_build/raspi4b-cli/` 和
`_build/raspi4b-qemu-cli/`；`sinxos-init` 是 ELF，
`sinxos-rpi4b.img` 是裸内核镜像，**不是**分好区的 SD 整盘镜像。
不同诊断配置使用带对应后缀的独立构建目录。脚本将配置写入对应目录的
`sinxos.config`，不修改仓库根目录的 `.config`；不同目录可以并发构建。
配置先写入临时文件再原子替换，写入失败不会留下半份正式配置。
配置解析会忽略注释和 `CONFIG_选项=n`，重复赋值会报错；
它不是完整的 Kconfig 解析器，不会自动展开 choice 默认值。
同一输出目录由 `flock` 互斥，冲突时立即报错。直接调用 CMake 不参与
该锁，不能与同目录的脚本构建并发。构建失败或被终止后不可假定目录中
已有产物是新产物，应重新构建并检查退出状态。
不同选项的独立构建目录会累积大量重复中间文件。日常迭代应复用已有
配置，只有需要对照或链接证据时才创建额外配置；清理前须确认没有
并发构建，并保留需要的 ELF、镜像、map、对象文件和回退材料。
尤其不能把默认构建目录中的 `sd-root` 和 `sinxos-sd` 当作可丢弃缓存。
如果源码树中已有完整的 DTC 源码则继续复用；否则 FDT 构建在各自
构建目录下载依赖，避免首次并发构建争用同一个源码目录。下载时
`CONFIG_LIBC_FDT_DTC_SHA256` 必须是选定版本归档的 64 个十六进制字符的
SHA-256；版本变更须同时核实并更新摘要，不匹配时构建失败。现存源码
树及已填充的 FetchContent 源码不由此摘要验证，须另行核验来源。

常用选项（完整列表可用 `--help` 查看）：

| 选项 | 说明 |
| --- | --- |
| `--qemu` | 启用 QEMU 专用配置；生成物不能用于真机 |
| `--smp` | 启用四核 Pi 4B spin-table 配置；默认仍为单核，输出目录加 `-smp` 后缀 |
| `--smp-test` | 隐含 `--smp`，在启动 shell 前运行四核调度、定时、自旋锁与 GIC SGI 自检；输出目录再加 `-test` |
| `--pmu-test` | 启用 ARM64 PMUv3 周期/单事件/分组计数、有限重装、Pi 4B `/arm-pmu` 与 SPI IRQ 适配及逐核两次溢出中断自检；QEMU 明确标记 SPI 注入 |
| `--v3d` | 真机专用，启用 BCM2711 V3D 资源校验与只读身份探测；只有显式 overlay 启用 DTB 节点后才访问硬件 |
| `--v3d-test` | 隐含 `--v3d`，在控制台注册后输出缓存的 `V3DTEST PASS/SKIP/FAIL`；不再次读取 MMIO |
| `--v3d-reset-test` | 真机专用，隐含 `--v3d`，启用 V3D GRAFX/ASB 复位控制器并执行一次身份前后比对与快照恢复诊断 |
| `--v3d-session-test` | 真机专用，隐含 `--v3d`，按需开 firmware domain1/clock5、reset、读取身份并恢复原始 reset/clock/power 状态，输出 `V3DSESSIONTEST` |
| `--v3d-irq-test` | 真机专用，隐含 `--v3d`，启动设备事务并绑定 IRQ106，软件触发 core/hub 拥有位后恢复 IRQ 与设备状态，输出 `V3DIRQTEST` |
| `--v3d-mmu-test` | 真机专用，隐含 `--v3d`，占用 IRQ106，使用静态 4 MiB 页表/scratch 验证 MMU 映射、flush/TLB 和恢复，输出 `V3DMMUTEST` |
| `--v3d-queue-test` | 真机专用，隐含 `--v3d`，依次执行 NOP render、4×4 R32F TFU 拷贝逐字校验和单条 QPU no-op CSD（含 cache clean），验证 FRDONE/TFUC/CSDDONE 和失败恢复，输出 `V3DQUEUETEST` |
| `--rpivid-test` | 真机专用，只读校验 RPiVid DTB 资源、HEVC clock11 和 ICTRL/RPI_VERSION，不写硬件，输出 `RPIVIDTEST` |
| `--rpivid-session-test` | 真机专用，显式 claim HEVC clock11、按需开启后关闭再开启、读身份并恢复原状态，输出 `RPIVIDSESSIONTEST`；不写 RPiVid 寄存器 |
| `--rpivid-irq-test` | 真机专用，在 clock11/身份事务内独占 GIC IRQ130，校验 ICTRL mask/clear/enable 回读并恢复设备状态，输出 `RPIVIDIRQTEST`；不产生中断或提交解码 |
| `--rpivid-command-test` | 真机专用构建，验证 RPiVid 命令 FIFO 的白名单、封存/缓存清理、phase-1 DMA 规划和原生 DTB 绑定，输出 `RPIVIDCMDTEST`；不访问 MMIO 或启动解码 |
| `--rpivid-decode-test` | 真机专用，内嵌105字节x265 64×64 IDR，启用完整clock/IRQ/DMA/phase-1/phase-2与15秒PM看门狗，2秒有界轮询并核对COL128黑帧，输出`RPIVIDDECODETEST`；不能用于QEMU，尚未真机验收 |
| `--rpivid-dependent-decode-test` | 真机专用，内嵌332字节dependent-WPP流，用2048字节命令区提交136条多slice作业，同样由15秒PM看门狗和2秒轮询保护，核对首个64×256 COL128列，输出`RPIVIDDEPDECODETEST`；不能用于QEMU，尚未真机验收 |
| `--rpivid-tile-decode-test` | 真机专用，内嵌372字节四slice tile流，用2048字节命令区提交240条作业，保留看门狗、恢复与COL128校验，输出`RPIVIDTILEDECODETEST`；不能用于QEMU，尚未真机验收 |
| `--rpivid-p-decode-test` | 真机专用，分配两套Y/aux表面并提交内嵌116字节x265 IDR→P双帧；槽0完成60条phase-1后提交DPB，P引用槽0占用槽1完成68条phase-1，核对两个黑帧与参考输出保留，输出`RPIVIDPDECODETEST`；不能用于QEMU，尚未真机验收 |
| `--rpivid-b-decode-test` | 真机专用，分配三套Y/aux表面并提交内嵌133字节x265 IDR→P→B；按解码POC 0/2/1提交，核对三黑帧、参考保留及显示顺序IDR/B/P，输出`RPIVIDBDECODETEST`；不能用于QEMU，尚未真机验收 |
| `--rpivid-dev` | 真机专用只读设备镜像，注册`/dev/rpivid0`返回二进制身份与时钟探测记录；不claim时钟/IRQ/DMA，QEMU拒绝，尚未真机验收 |
| `--i2c-boot` | 真机flat专用镜像，在late init注册FDT已启用的BSC0..6为`/dev/i2cN`；未启用节点跳过，QEMU拒绝，尚未真机验收 |
| `--spi-boot` | 真机flat专用镜像，在late init注册FDT已启用的normal SPI0/3/4/5/6；未启用节点跳过，QEMU拒绝，尚未真机验收 |
| `--i2s-boot` | 真机flat专用镜像，初始化I2S并注册`/dev/i2s0`；不配置流、不启用PCM时钟/方向，QEMU拒绝，尚未真机验收 |
| `--camera-boot` | 真机flat专用镜像，自动匹配overlay CSI并分配两帧+dummy恒等DMA工作区，注册`/dev/camera0`；启动不采集，首次read启动持续IRQ双缓冲流，后续read消费READY队列；QEMU拒绝，尚未真机验收 |
| `--i2s-tone` | 真机flat专用一次性诊断镜像，以xosc建立48 kHz/16-bit stereo TX，写入4800帧方波后restore/close；仅在完整恢复后报告DONE，不能与`--i2s-boot`同用，QEMU拒绝，尚未真机验收 |
| `--rng-boot` | 真机flat专用镜像，从RNG200健康筛选字节播种ChaCha20并注册`/dev/random`、`/dev/urandom`；QEMU拒绝，尚未真机验收 |
| `--thermal-boot` | 真机flat专用镜像，启动thermal guard并按1.5/1.0/0.6 GHz档位控制CPU频率；QEMU拒绝，尚未真机验收 |
| `--thermal-cli` | 真机flat专用镜像，注册只读`thermal status`；编译guard但不自动启动，每次命令做一次只读AVS采样；已在Pi 4B通过`THERMAL mode=direct temp_mC=55017` |
| `--uart-manager-boot` | 真机flat专用镜像，注册FDT已启用的UART2..5为`/dev/ttyS2..5`原始独占字符设备；不配置流/不传输，QEMU拒绝，尚未真机验收 |
| `--pwm-cli` | 真机flat专用镜像，注册显式`pwm status|open|set|restore|close|recover`控制命令；不自动输出，QEMU拒绝，尚未真机验收 |
| `--edid-cli` | 真机flat专用镜像，经firmware mailbox注册只读`edid status|read`命令；启动时不访问EDID或修改HDMI/framebuffer，QEMU拒绝，尚未真机验收 |
| `--framebuffer-dev` | 真机flat专用镜像，在堆发布前预留640×480 RGB32 firmware framebuffer并注册`/dev/fb0`；支持有界原始读写与只读元数据ioctl，不改HDMI模式或绘制测试图，QEMU拒绝，尚未真机验收 |
| `--gpio-cli` | 真机flat专用镜像，注册显式`gpio status|open|close|recover`会话，支持GPIO2..27输入/上下拉/推挽输出及上升/下降/双边沿IRQ；启动不占用或驱动任何引脚，QEMU/SMP/GPIO诊断镜像拒绝，尚未真机验收 |
| `--led-cli` | 真机flat专用镜像，注册显式`leds status|open|restore|act/pwr on|off`会话；启动不写LED，命令需先打开会话并在关闭时恢复原状态，QEMU/SMP拒绝，尚未真机验收 |
| `--otp-cli` | 真机flat专用镜像，注册只读`otp open|status|close|probe otp|cust|priv`命令；仅在命令执行时经mailbox读取并只报告字节/非零计数，不开放写入，QEMU/SMP拒绝，尚未真机验收 |
| `--release` | 使用独立的 `-release` 后缀目录，以 MinSizeRel 编译；不覆盖默认调试镜像 |
| `--legacy-ticks` | 使用独立的 `-legacy-ticks` 目录，逐 tick 调用继承调度器，供对照 |
| `--sinxos-irq` | 使用独立的 `-sinxos-irq` 目录，试验 ARM64 本地 IRQ 状态原语，默认关闭 |
| `--sinxos-dispatch` | 使用独立的 `-sinxos-dispatch` 目录，试验单核 IRQ 分发器，默认关闭 |
| `--evidence` | 使用独立的 `-evidence` 目录，输出编译数据库和链接 map |
| `--uart-irq` | 真机选择 PL011 RX IRQ/有界缓冲/阻塞读取；带 `--qemu` 保留原实验路径，默认关闭 |
| `--uart-irq-test` | 真机专用，隐含 PM 看门狗；接收 runner 的 4096 字节挑战并验证 RX IRQ，失败保留复位保护 |
| `--uart-test` | 在 QEMU 中运行低优先级串口等待诊断，覆盖默认的负载统计关闭选项并启用系统时钟采样 |
| `--uart-overrun-test` | 配合 `--qemu --uart-irq` 验证接收缓冲溢出，不能与 `--uart-test` 同用 |
| `--timer-test` | 启用定时器及调度自检 |
| `--gpio-test` | 启用 GPIO 自检 |
| `--pinctrl` | 真机只读 GPIO2–27 mux/pull 入口，写回调固定拒绝；输出目录 `raspi4b-cli-pinctrl` |
| `--pinctrl-test` | 另外启动时输出 26 个 pin 的 raw function/pull 及 `PINCTRLTEST`；独立目录 `raspi4b-cli-pinctrl-test`，拒绝 QEMU，待真机验收 |
| `--storage-test` | 启用 eMMC2 只读探测自检 |
| `--mailbox-test` | 在独立真机镜像查询固件版本、SoC 温度及 UART 配置时钟；超时后不能热重启，须完整断电 |
| `--pcie-test` | 校验 PCIe 设备树资源及窗口转换，不访问控制器或枚举设备 |
| `--pcie-bringup-test` | 独立真机镜像，在 15 秒 PM 看门狗保护下初始化桥/窗口/链路、发现 VL805 并设置 BAR |
| `--xhci-test` | 进一步枚举并配置板载 Hub，验证 128 次状态读取/128 条命令与 DMA 停机；尚无设备类 |
| `--watchdog-test` | 通过 `/dev/watchdog0` 验证超时取整、启动、完整超时喂狗、停止及重启 |
| `--watchdog-reset-test` | 进一步故意不喂狗复位；测试工具须使用 `--expect-reset-after` 自动拦截并恢复 SD |
| `--sdio-irq-test` | 看门狗保护下使用 IRQ158 和有界 semaphore 等待命令/PIO/传输完成；额外 192 次 1/4 位 CMD53 读取并解除自己的 IRQ 回调；可加 `--sd-dma-test` 验证 IRQ158 共用 |
| `--wifi-runtime-test` | 独立真机镜像，编译并链接 WLAN 网卡/BSP，执行两轮无关联的常驻固件/CLM open/close、所有权拒绝和共享 SD 读取；重复启停修正仍待真机重验 |
| `--el2-test` | 单核真机只读记录启动时的 EL2 控制寄存器及异常向量地址，不访问 PCIe |
| `--el2-amo-test` | 单核真机诊断中清除 HCR_EL2.AMO 并比较读回值；改变异常路由，不验证异常处理，默认关闭 |
| `--exception-test` | 单核真机诊断中触发两次可恢复 BRK，检查异常返回及深度；断点钩子在该镜像中保持注册 |
| `--genet-test` | 解析 GENET、MDIO、PHY 和示例 DMA 地址窗口，不访问硬件寄存器或启动 DMA |
| `--genet-phy-test` | 额外映射 GENET，读取 MAC/DMA 控制状态、PHY 标识并推算自协商速率；仅供 flat 真机诊断，依赖固件配置，不提供网络收发 |
| `--genet-phy-restart-test` | 在独立真机诊断镜像中重启 PHY 自协商并等待恢复；会短暂中断以太网链路，不启用 MAC/DMA |
| `--genet-phy-init-test` | 独立真机诊断：软复位 PHY、配置 Clause 22 能力并重启自协商，验证链路后恢复原寄存器；会短暂中断链路，不启用 MAC/DMA |
| `--genet-mac-write-test` | 在停止的 GENET 上暂时写入并恢复 MAC 地址及速率/双工；恢复失败可能留下更改，不初始化 RGMII 或启用 DMA |
| `--genet-rgmii-test` | 独立真机诊断：在停止状态临时配置并恢复 RGMII-RXID 的 port/OOB，不初始化 PHY 或启用收发 |
| `--genet-dma-stop-test` | 仅在 MAC 和 DMA 已禁用时运行停止流程；不启用 DMA 或测试在途传输 |
| `--genet-dma-loopback-test` | 独立真机诊断：准备 UMAC 数据通路和 256 描述符 DMA 环，经内部 MAC 环回发送并校验 60 字节帧，然后恢复 MAC/链路/RGMII 快照；不恢复 RBUF/UMAC 数据通路，不接入网络栈 |
| `--genet-irq-test` | 513 次物理 ARP 请求/回复，验证 IRQ189、描述符回绕和停止；不接网络栈 |
| `--genet-net-test` | 接入单核 IPv4/ARP 网络栈，以 UDP socket 做 529 次往返、两轮启停；千兆持续测试仍有 CRC/丢包未解决 |
| `--genet-net-100m-test` | 上述网络诊断前临时将既有 PHY 广告限制到 100 Mbps，测试后恢复；100 Mbps 已真机通过 |
| `--rng200` | 在真机启用只读原始数据设备 `/dev/hwrng0`；不接入密码学熵池 |
| `--rng200-test` | 在 `--rng200` 基础上测试通过设备读取原始数据 |
| `--thermal` | 在真机启用只读 AVS 温度设备 `/dev/thermal0` |
| `--thermal-test` | 在 `--thermal` 基础上直接和通过设备读取并核对温度 |
| `--firmware` | 真机启用 firmware GPIO/LED/regulator、CPRMAN、固件时钟/复位 DTB 发现与只读描述 |
| `--firmware-test` | 在 `--firmware` 基础上运行 `FWFIRMTEST`（8 线 expgpio、LED、SD 稳压器）与 `CLOCKTEST`（CPRMAN/固件 UART、EMMC2 频率）真机诊断 |
| `--net-test` | 显式启用 IPv4 UDP 套接字创建、绑定冲突和端口复用自检；不注册网卡或收发数据，默认构建仍关闭网络 |
| `--loopback-test` | 启用 `--net-test` 和独立软件回环驱动，验证有界 UDP 载荷收发；不验证物理网卡 |
| `--sd-readonly` | 启用实验性 SD 只读块设备 |
| `--sd-read-test` | 启用单独的 SD 读取自检，不可与写入配置组合 |
| `--sd-write` | 启用实验性整卡写入，只用于专用测试卡 |
| `--sd-fat` | 启用写入并限制在有效的 `SINXOSDATA` 第二分区，挂载 FAT |
| `--sd-write-test` | 启用破坏性写入自检，必须与 `--qemu` 使用，不可与 `--sd-fat` 组合 |
| `--clean` | 配置前清理本次选项对应的构建目录 |

真机写入、热插拔和断电恢复不能仅凭 QEMU 测试视为可靠，参见
[硬件指南](../docs/rpi4b-hardware.md)。

### 周期 tick 对照与构建证据

```sh
./scripts/build_rpi4b_cli.sh --sd-fat --timer-test --evidence
./scripts/build_rpi4b_cli.sh --sd-fat --timer-test --legacy-ticks --evidence
```

默认 `SINXOS_PERIODIC_TICKS=batched` 保持既有批处理行为；
`--legacy-ticks` 选择 `legacy` 逐 tick 处理。两者均使用继承调度器，
不是新旧内核切换。CMake 拒绝其他取值；legacy 选择仅支持 Pi 4B
配置。选项按 `-legacy-ticks-evidence` 的顺序追加目录后缀。
`--evidence` 输出 `compile_commands.json` 和 `sinxos-init.map`；
两者帮助审查编译和实际链接，但不能单独证明源码来源或内核独立。

### 本地 IRQ 状态对照

```sh
./scripts/build_rpi4b_cli.sh --sd-fat --timer-test --evidence
./scripts/build_rpi4b_cli.sh --sd-fat --timer-test --sinxos-irq --evidence
./tests/test_arm64_irq_boundary.sh _build/raspi4b-cli-timer-test-sd-write-fat-evidence legacy
./tests/test_arm64_irq_boundary.sh _build/raspi4b-cli-timer-test-sd-write-fat-sinxos-irq-evidence sinxos
```

`SINXOS_IRQ_STATE` 默认 `legacy`；`--sinxos-irq` 选择 `sinxos`，
仅允许单核 Pi 4B 配置，可与 `--legacy-ticks` 组合。新原语保存
DAIF 后屏蔽 IRQ（配置 FIQ 解码时也屏蔽 FIQ），恢复完整 DAIF；
本地屏蔽不是跨核锁或抢占锁。兼容桥仍服务现有调用者，IRQ 注册、
分发及调度器均未替换。状态语义参见 [Arm DAIF 寄存器说明](https://df.lth.se/~getz/ARM/SysReg/AArch64-daif.html)；
锁的区别参见 [Linux 锁类型说明](https://www.kernel.org/doc/html/latest/locking/locktypes.html)。

`--sinxos-dispatch` 可独立使用或与 `--sinxos-irq` 组合，切换
`SINXOS_IRQ_DISPATCH=sinxos`。新路径拥有自己的 IRQ 表、初始化、
注册、注销和分发，兼容原有入口；异常入口、中断控制器、意外中断
处理和调度器仍是继承实现。默认仍用旧路径。
只支持单核 Pi 4B，最小向量表、IRQ 链、监控、处理器插桩、中断
随机数采集和 DEBUG_MM 配置被明确拒绝，避免丢失旧路径功能。
证据构建可用 `tests/test_irq_dispatch_boundary.sh BUILD_DIR sinxos`
检查实际链接；对应默认路径用 `legacy`。

### 四核 SMP 自检

```sh
./scripts/build_rpi4b_cli.sh --qemu --smp-test
./tests/test_rpi4b_smp.sh
```

`--smp` 生成 `_build/raspi4b-qemu-cli-smp/` 或真机配置
`_build/raspi4b-cli-smp/`，`--smp-test` 再追加 `-test` 后缀。Pi 4B 的四个
DTB CPU 节点使用 `0xd8/e0/e8/f0` spin-table 槽位；CPU1..3 会等待自己的
槽位被写入 `__start`。构建门禁拒绝 PSCI、CPU 数不在 2..4、缺少
`ARCH_HAVE_MULTICPU`/`ARCH_HAVE_TESTSET`/`SPINLOCK`/`IRQCOUNT` 或调度默认值。
默认单核配置保持不变，QEMU 专用镜像不能用于真机。

回归脚本加载运行时 Pi 4B DTB 启动四核镜像，检查四个任务按 CPU 绑核并
同时到达屏障、各自从 20 ms 定时休眠返回、共享自旋锁完成 80,000 次计数、
四个 GIC SGI 回调，以及软件重启后第二轮自检；脚本仍只证明 QEMU 路径，
真机四核启动和压力仍须单独验收。

### ARM PMUv3 计数自检

```sh
./scripts/build_rpi4b_cli.sh --qemu --smp --pmu-test
./tests/test_rpi4b_pmu.sh
```

`--pmu-test` 启用 `ARM64_PMU`、`RASPI4B_PMU`、`RASPI4B_PMU_IRQ` 和
`RASPI4B_PMU_SELFTEST`，与 `--qemu --smp` 组合时输出目录为
`_build/raspi4b-qemu-cli-smp-pmu-test/`。它校验运行时 DTB 的 Cortex-A72
`arm-pmu`、四个精确 GIC 中断和 CPU affinity，在每个已配置 CPU 上探测
PMU、执行短周期计数并恢复原 `PMCR/PMCCFILTR/PMCCNTR` 状态。恢复失败保留
FAULT 等待同核显式恢复。自检还测量 CPU cycles 公共事件、把单事件槽位推到
接近溢出并从 `PMOVSCLR` 观察溢出标志，再在每个 CPU 任务上运行两个事件的
分组，启用整组溢出中断、执行一次有限重装并核对第二次溢出、GIC 路由、
中断确认、计数与恢复。

QEMU 的 BCM2838 模型把 PMU 线接到各核 PPI7，而 Pi 4B DTB 描述的是
SPI `48..51`。因此 QEMU 镜像只在 PMU 计数器实际溢出后向对应 SPI 注入
GIC pending，每个核注入两次并输出 `gic_injected`；该字段明确区分模拟器
注入与真机 PMU 到 SPI 的直连验证。真机配置不编译注入分支，等待真实溢出线。
`tests/test_rpi4b_pmu.sh` 验证单核/四核 QEMU 输出，真机中断接线、周期频率
与长期行为仍需单独验收。

### BCM2711 V3D 只读识别

```sh
./scripts/build_rpi4b_cli.sh --v3d
./scripts/build_rpi4b_cli.sh --v3d-test
```

`--v3d` 输出到 `_build/raspi4b-cli-v3d/`，启用 `BCM2711_V3D`、
`RASPI4B_V3D_RESOURCES`、`RASPI4B_V3D` 及 firmware clock/PM 依赖；
`--v3d-test` 再追加 `-test` 并启用 `RASPI4B_V3D_SELFTEST`。两者只接受真机
配置，`--qemu` 组合会被拒绝。原厂 Pi 4B DTB 的 V3D 节点为 `disabled`，
所以 `--v3d-test` 在该 DTB 上输出 `V3DTEST SKIP error=-19` 且不访问 MMIO。显式 overlay 启用
节点后，探测要求 power domain 1 与 clock 5 已经开启，只读七个身份字并在
读取前后复核状态。当前不提供 reset、MMU、中断、作业提交、渲染或视频
编解码；`hardware_verified=false`。

`--v3d-reset-test` 输出到 `_build/raspi4b-cli-v3d-reset-test/`，额外启用
`BCM2711_V3D_RESET`、`RASPI4B_V3D_RESET` 和 `RASPI4B_V3D_RESET_SELFTEST`。
它只在显式 overlay 启用节点后验证 GRAFX reset 与 ASB master/slave 序列，
要求 firmware power domain1 和 clock5 已开；原厂 disabled 节点输出
`V3DRESETTEST SKIP error=-19` 且不访问 MMIO。错误会锁存 FAULT，恢复路径
不重放复位，真机写入时序仍待受控验收。

`--v3d-session-test` 输出到 `_build/raspi4b-cli-v3d-session-test/`，额外启用
`BCM2711_V3D_DEVICE`、`BCM2711_V3D_RESET`、`RASPI4B_V3D_RESET`、
`RASPI4B_V3D_DEVICE` 和 `RASPI4B_V3D_DEVICE_SELFTEST`。初始化只在 DTB 节点
有效后快照 power/clock；若 domain1 或 clock5 原本关闭，start 按电源→时钟
顺序通过 firmware 请求开启，执行 reset/ASB 和身份读取，close 依次恢复
reset 快照、clock 和原始 domain 状态。输出包含 `powered` 与 `clocked`。原厂 disabled 节点输出
`V3DSESSIONTEST SKIP error=-19`，不访问 firmware 或 MMIO。

`--v3d-irq-test` 输出到 `_build/raspi4b-cli-v3d-irq-test/`，启用 V3D 设备/复位/IRQ
控制器及 `RASPI4B_V3D_IRQ_SELFTEST`。只有 DTB 节点有效且设备事务已开启 power/clock
时才绑定独占 GIC IRQ106；start 先绑定，再屏蔽全部 V3D 中断源、只清除拥有挂起位、
解除拥有位屏蔽，最后启用 GIC。诊断通过 `INT_SET` 只触发 core bit0 与 hub bit1，
等待一次 ISR 确认；stop 先禁 GIC，再屏蔽/清位/卸载。原厂 disabled 节点输出
`V3DIRQTEST SKIP error=-19` 且不访问 firmware/MMIO。尚无真机中断验收。

`--v3d-mmu-test` 输出到 `_build/raspi4b-cli-v3d-mmu-test/`，启用 V3D 设备、复位、
IRQ 和 MMU 控制器。该诊断镜像包含 4 MiB 静态页表与 4 KiB scratch；仍先校验 DTB
节点，启动设备和 IRQ 所有权，清空页表，映射/刷新/解除两个页，核对无异常 IRQ，
再恢复 MMU/IRQ/设备。原厂 disabled 节点输出 `V3DMMUTEST SKIP error=-19`，不访问
firmware/MMIO 或清空页表。

`--v3d-queue-test` 输出到 `_build/raspi4b-cli-v3d-queue-test/`，在设备、IRQ106、
MMU、cache 和队列所有权下使用静态页表、scratch 与一页控制列表。提交先触发
L2T flush 与四类 slice 失效，再写队列寄存器。render 控制页前三字节为 NOP，
第四字节为 End of Rendering，其余字节也填 NOP 以满足 256 字节 CLE readahead；
页面以只读方式映射到 GPU，清理 CPU 数据缓存后提交，最多等待一秒 FRDONE。失败
时先停 IRQ，执行 GRAFX/ASB reset，确认队列 reset，再恢复 MMU/IRQ/设备。原厂
随后以静态页执行 4×4 R32F TFU 拷贝并核对 16 个输出字，再提交单条 QPU no-op
CSD 验证 `CSDDONE` 与 cache clean。disabled 节点输出
`V3DQUEUETEST SKIP error=-19`，且不访问 firmware、MMIO 或清静态 buffer；该诊断
不证明完整图形 shader 编译、命令编码或渲染支持。

`--rpivid-test` 输出到 `_build/raspi4b-cli-rpivid-test/`，启用 firmware clock
和 `RASPI4B_RPIVID` 只读探测。它要求 HEVC clock11 已启用，读取 ICTRL 与
RPI_VERSION 后复核 clock 状态并输出 `RPIVIDTEST PASS/SKIP/FAIL`；不修改
clock/power/reset，不请求 IRQ，不写寄存器。

`--rpivid-session-test` 输出到 `_build/raspi4b-cli-rpivid-session-test/`，
在只读探测资源上增加 firmware clock-state 所有权。若 clock11 原关闭，仅在
事务内开启；随后实际关闭并重新开启 clock11、重读身份，并在结束或失败恢复
时还原原状态；不提交解码作业、不请求或触发 IRQ、不写 RPiVid 寄存器，输出
`RPIVIDSESSIONTEST PASS/SKIP/FAIL`。

`--rpivid-irq-test` 输出到 `_build/raspi4b-cli-rpivid-irq-test/`，组合
clock11/身份事务和 `RASPI4B_RPIVID_IRQ`。仅在 clock11 已启用时读取并核对
ICTRL；先独占绑定 IRQ130，再关闭 active1/active2 输出、W1C 清活跃 latch 并
回读，随后只启用 active1/active2、复核无 owned latch，最后启用 GIC。清理先关
GIC，再屏蔽输出、清 owned latch 和卸载独占 handler；失败保留 FAULT 供恢复。
该诊断不生成中断、不提交解码作业，输出 `RPIVIDIRQTEST PASS/SKIP/FAIL`；
原厂禁用 DTB 在访问 firmware/MMIO 前安全返回，真机结果仍待验收。

`--rpivid-command-test` 输出到 `_build/raspi4b-cli-rpivid-command-test/`，
启用命令/phase-1/probability/bitstream 核心和两个 Pi 4B 原生适配及自检。
它在一个 256 字节静态对齐缓冲区中生成 23 条标量/区间命令，再追加 1 片 4 字节
直接 DMA 位流的 `BFBASE/BFNUM/STOP/start` 4 条命令。诊断验证 17 个 phase-1
标量寄存器及 probability/scaling/slice-message 窗口，拒绝 `CFBASE`、phase-2
与版本寄存器，检查 27 条命令（216 字节补零到 256）和位流偏移控制，计算 PU/
系数步长编码，计算 I/QP26 的 39 个 CABAC 概率字，并解析含防竞争字节的固定
SPS 验证宽度/CTB/变换块字段，再解析 PPS 验证 QP/参考/tile/并行合并字段，并解析固定 IDR I-slice 核对 slice data 偏移，再用独立512字节命令区生成并核对60条可执行 IDR phase-1 作业，再准备80写phase-2输出计划并绑定原生白名单（不写MMIO），最后验证真实kmm工作区分配/清理/回滚和phase1→phase2完整作业预备状态机（不提交）；主机测试另以固定x265真实码流贯通VUI/PPS/slice与60+80计划。最后只做 DTB 资源发现和原生适配器绑定；
不执行开启/访问 MMIO、不调用 phase-1 start、不生成中断或提交解码。
输出 `RPIVIDCMDTEST PASS/SKIP/FAIL`，用于证明缓冲与启动前规划已进入真实
ARM64 镜像，不能作为真机解码验收。
通用IDR作业构造器现支持无WPP的60条基线、最多17行的WPP序列、多slice行对齐
WPP、dependent WPP、PPS平面tile、tile多slice及dependent tile网格；主机夹具分别覆盖256×256单slice WPP的
100条、双slice WPP的152条、dependent WPP的136条、2×2 tile的84条和每tile一片的240条规划，runner也
支持多slice WPP/tile准备。命令/解码ARM64镜像编入这些构造器但不执行扩展夹具，
`--rpivid-command-test`自身仍只生成固定60条无WPP样本，不扩大原镜像的硬件写序列。

`--rpivid-decode-test` 输出到 `_build/raspi4b-cli-rpivid-decode-test/`。
该镜像内嵌同一份105字节x265 64×64 IDR码流，启动clock11事务和IRQ130，分配
真实六区DMA工作区，按照60条phase-1命令与80写phase-2计划提交。提交前启动
15秒PM看门狗；最多2秒轮询新active1/active2，完成后核对NV12_COL128布局中的
4096个Y=16和2048个C=128，正常路径关闭全部所有者并停止看门狗。无法确认硬件
停止时保留DMA内存和看门狗，让板卡复位，不发布PASS。镜像拒绝QEMU；当前只
完成ARM64构建和主机模型，真机输出仍为 `visual=unverified`/`hardware_verified=false`。

`--rpivid-dependent-decode-test` 输出到
`_build/raspi4b-cli-rpivid-dependent-decode-test/`，保留原60条诊断不变。
镜像内嵌332字节Kvazaar dependent-WPP夹具，命令区扩为2048字节，提交136条
多slice作业；提交前启动15秒PM看门狗，最多2秒轮询新active1/active2，完成后
核对首个64×256 COL128列的16384个Y=16和8192个C=128，再恢复所有所有者并停表。
无法确认停机时保留DMA工作区和看门狗。QEMU配置拒绝，真机仍待执行。

`--rpivid-tile-decode-test` 输出到
`_build/raspi4b-cli-rpivid-tile-decode-test/`。镜像内嵌372字节Kvazaar
四slice tile夹具，使用2048字节命令区提交240条作业，保持15秒PM看门狗、2秒
轮询、恢复路径和首个64×256 COL128列的16384个Y16/8192个C128校验，输出
`RPIVIDTILEDECODETEST`。QEMU配置拒绝，真机尚未执行。

`--rpivid-p-decode-test` 输出到
`_build/raspi4b-cli-rpivid-p-decode-test/`。镜像内嵌116字节x265 IDR/P双帧
夹具（SHA-256 `1f0e90e3d7ca04b585b1e37834a7a700cb7a3180495995be39e55ba26be116d3`），
按输出数2分配真实命令、PU、系数、位流、两套Y/aux内核堆DMA内存。runner先在
槽0提交IDR的60条phase-1/80写phase-2并提交DPB generation 1；关闭旧runner后
用同一DPB在槽1准备P，phase-2映射槽0参考地址与槽1 collocated auxiliary，完成后
提交generation 2。诊断核对IDR/P两个64×64黑帧（各4096个Y=16/2048个C=128）
以及槽0参考输出未被P覆盖。15秒PM看门狗覆盖两个作业，每个作业最多2秒有界
轮询；正常恢复全部owner并停表，不能确认停机时保留工作区和看门狗。QEMU拒绝
该构建，真机尚未执行。

`--rpivid-b-decode-test` 输出到
`_build/raspi4b-cli-rpivid-b-decode-test/`。它使用133字节三帧夹具
（SHA-256 `860762283ef88284d018900b7cef84bed313cbeb9efadca17eb9a81d4e0bc795`），
分配三套Y/aux表面，通过同一DPB依次提交POC0 IDR（60条）、POC2 P（68条）和
POC1 B（76条），每个作业80写phase-2。B完成后重新核对槽0/1参考输出与槽2 B输出，
再通过重排API验证显示槽顺序0→2→1及流末flush。15秒PM看门狗覆盖三个有界作业；
正常恢复全部owner，不确定停机时保留DMA与看门狗。QEMU拒绝，真机尚未执行。

### 精简构建

```sh
./scripts/build_rpi4b_cli.sh --qemu --release
./scripts/build_rpi4b_cli.sh --qemu --timer-test --release
./scripts/build_rpi4b_cli.sh --release  # 仅构建真机配置，不部署
```

`--release` 可与其他构建选项组合，最后追加 `-release` 目录后缀，例如
`_build/raspi4b-qemu-cli-release/` 和
`_build/raspi4b-qemu-cli-timer-test-release/`。
它使用 CMake `MinSizeRel`（`-Os -DNDEBUG`），关闭
`SINXOS_DEBUG_LIBS` 对库及入口文件追加的 `-O0 -g3`；默认构建仍启用
这些调试选项。源码级单步体验会受限，标准 `assert` 被禁用，但
`CONFIG_DEBUG_ASSERTIONS` 与显式 `PANIC` 不因 `NDEBUG` 自动关闭。
配置中的服务选择不变；这不是替换内核，也不代表所有优化构建已认证。

链接脚本由板级模板生成。`CONFIG_ARCH_USE_TEXT_HEAP` 未启用时，
不再预留原先固定的 1 MiB 动态代码堆；启用时仍预留原大小，不与
普通堆共享所有权。生成的链接脚本参与重链接依赖。
裁剪前裸镜像为 1,449,984 字节；补充 VFS 点路径处理后，当前真机默认
调试构建为 405,504 字节（396 KiB），`--sd-fat` 为 446,464 字节
（436 KiB）。最近一次已测 QEMU MinSizeRel 裸镜像为 315,392 字节
（308 KiB）；不同功能配置不能直接作为同功能的优化比较。
这些值包含具体链接布局、对齐和工具链影响，不是整盘镜像或真机性能指标。

验证方法见[精简镜像测试](../tests/README.md#精简镜像与代码堆布局)。
需要限制并行编译时可设置 `CMAKE_BUILD_PARALLEL_LEVEL=2`。

## 运行 QEMU

需要支持 `raspi4b` 机型的 `qemu-system-aarch64`：

```sh
./scripts/build_rpi4b_cli.sh --qemu
./scripts/run_rpi4b_cli.sh
./scripts/run_rpi4b_cli.sh --smoke
```

默认使用 `_build/raspi4b-qemu-cli/sinxos-init`；若
`_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb` 存在则自动加载。
可使用 `--kernel <ELF或裸镜像>`、`--dtb <文件>` 和 `--qemu <可执行文件>`
覆盖默认值，也可用环境变量 `QEMU_BIN` 指定 QEMU。
`--smoke` 自动发送命令并检查输出；`--timeout <秒>` 设置该模式的超时，
默认为 35 秒。交互模式需自行退出 QEMU。
QEMU 裸镜像启动应显式提供有效 DTB；其自动生成的设备树不一定满足
当前内存布局检查。精简镜像回归会使用临时测试 DTB，不放宽堆安全检查；
该 DTB 和 QEMU 专用镜像都不能作为真机配置使用。

实验性串口镜像可用 `./scripts/build_rpi4b_cli.sh --qemu --uart-irq`
构建，并通过 `--kernel _build/raspi4b-qemu-cli-uart-irq/sinxos-init`
运行。该实现仅针对单核 QEMU，发送仍为轮询；默认及真机配置不变。

## 生成分区镜像

依赖 Python 3、`dosfstools`（`mkfs.fat`、`fsck.fat`）和 `mtools`
（`mcopy`、`mmd`、`mtype`）。先准备包含适用于树莓派 4B 的固件、
DTB、`config.txt` 及内核等文件的启动目录：

```sh
./scripts/build_rpi4b_cli.sh --sd-fat
# 自行准备 boot-files/，并放入所需固件、配置、DTB 和构建出的内核。
./scripts/create_rpi4b_sd_image.py \
  --boot-dir boot-files --output sinxos-disk.img --size 256MiB
```

`--boot-dir` 指向完整启动文件目录；脚本原样复制文件，不负责取得固件
或验证配置能够启动。`--output` 必须是启动目录之外尚不存在的新文件，
不会直接分区或写入设备。`--size` 是整盘镜像总字节数，必须为 512
字节的倍数；接受 `B`、`KB`、`MB`、`GB`、`KiB`、`MiB`、`GiB`。

镜像使用 MBR 和两个 FAT32 分区：系统区卷标 `SINXOS`，数据区卷标
`SINXOSDATA`。默认系统区按文件大小加至少 32 MiB 或 25% 余量及目录开销估算，
最低 48 MiB；可用 `--boot-size 50MB` 指定大小，实际向上取整到 MiB，
且不能小于 48 MiB。第二分区使用剩余空间，至少 64 MiB。脚本检查格式并
校验复制的启动文件；FAT 不兼容名称、大小写冲突和符号链接会被拒绝。

**写卡工具将整盘镜像写入设备时会覆盖现有分区和数据。** 先备份并确认
设备身份和实际容量；镜像不能大于设备。数据区不会随更大的 SD 卡自动扩容。
镜像 CLI 的输出仍需真机启动验证；更多示例与限制见
[QEMU 和 SD 卡指南](../docs/rpi4b-qemu-cli.md)。

- `--sdio-test`：真机探测 `mmcnr` SDHCI/SDIO，启用 EMMC 时钟并临时控制 WL_ON，输出 `SDIOTEST`。
- `--sdio-cmd53-test`：真机完成 SDIO I/O Reset 与重新初始化，临时设置并恢复 Function 1 的 FBR/时钟/背板窗口，用 CMD53 只读 ChipCommon 核心 ID 并输出 `SDIOCMD53TEST`；不加载 Wi-Fi/蓝牙固件。
- `--sdio-data-test`：独立 `-sdio-data-test` 目录，验证单/多块读取、CMD53 拒绝写后的通信恢复、4 位读取及恢复 1 位；不将拒绝请求算作成功数据写入。
- `--wifi-bus-test`：独立 `-pm-wifi-bus-test` 目录，继承 SDIO IRQ/data
  诊断并运行 BCM43455 芯片/RAM 布局核对和跨背板窗口的 4096 字节写读；
  恢复 RAM、原 inactive CR4、FBR/窗口/总线宽度/IOEx，读回 WL_ON。
  要求蓝牙禁用、芯片已上电且无无线客户端，失败保留 watchdog。
  可与 `--sd-dma-test` 组合回归 IRQ158；不加载无线固件。

- `--wifi-firmware-test`：独立 `-pm-wifi-firmware-test` 目录，继承 RAM
  诊断，上传外部固件/NVRAM、逐段读回、写长度 token、启动 CR4/HT/
  Function 2 并协商 SDPCM v4，结束恢复原 inactive 核心与控制资源；
  固件内容留在芯片 RAM，不恢复整个旧 RAM。此子项已真机通过。
- `--wifi-control-test`：独立 `-pm-wifi-control-test` 目录，在固件启动
  后通过 SDPCM/CDC 查询 `ver` 与 `cur_etheraddr`；不扫描或关联。
  两者均通过 `--wifi-fw FILE --wifi-nvram FILE --wifi-clm FILE
  --wifi-license FILE` 指定输入，或使用 `SINXOS_WIFI_FW/NVRAM/CLM/LICENSE`。
  默认取主机 linux-firmware 文件；准备脚本保留原输入/许可并输出 manifest，
  资源不纳入源码。真机验收须使用 RAM runner 和恢复检查。
- `--wifi-clm-test`：独立 `-pm-wifi-clm-test` 目录，在身份查询后分段下载
  外部 CLM，要求全部确认、`clmload_status=0` 和有效 `clmver`；不扫描、
  关联或改变 country。其他诊断仅保留 CLM 输入。
- `--wifi-caps-test`：独立 `-pm-wifi-caps-test` 目录，继承 CLM，查询原始
  ioctl version、合法信道、双频和 country；验证事件掩码写入和恢复，
  安装 BDC/事件回调。已真机通过，没有 radio UP。
- `--wifi-scan-test`：独立 `-pm-wifi-scan-test` 目录，继承 caps，
  在固件合法信道执行被动扫描，要求事件、v109 结果解析、radio DOWN 和
  掩码恢复均成功。保持 country；不关联、不发送无线数据帧。

- `--genet-physical-test`：真机通过 GENET RGMII 发送 ARP 请求并验证单播回复，随后恢复 MAC/RGMII 快照。
