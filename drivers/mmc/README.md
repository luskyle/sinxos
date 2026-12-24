# SDHCI / SDIO 主机支持

`sdhci_sdio.c` / `sdhci_sdio.h` 是 Apache-2.0 的独立实现，寄存器布局、
复位、时钟分频、命令/响应及 CMD52/CMD53 格式对照 Linux v6.12
`drivers/mmc/host/sdhci.c`、`sdhci-iproc.c`（GPL-2.0+）及
`drivers/mmc/core/sdio_ops.c` 核对；不包含任何 Linux 源码。当前提供：

- 通过板级回调访问 SDHCI 寄存器（不直接绑定 MMIO 基址）。
- 有界等待的控制器复位、3.3 V 供电、初始化时钟（400 kHz）和命令发送。
- SDIO CMD0、两次 CMD5（OCR 探测后按协商电压完成 I/O 初始化）、
  CMD3（RCA）和 CMD7（选择卡）。
- CMD52 单字节读写，读取 CCCR、Common CIS 指针/开头及 Function 1
  基本寄存器。
- CMD53 字节模式（1–512 字节）和块模式（最多 511 块）读写，按主机
  能力限制块长；包含参数校验、PIO 缓冲端口传输、缓存地址/块计数编码、
  R5 错误映射及命令/数据通道复位恢复。
- `sdhci_sdio_set_bus_width()` 协调 CCCR 与主机的 1/4 位总线设置，
  检查低速卡能力、保留无关字段并读回验证，失败时恢复两端状态；
  恢复不完整返回 `-EUCLEAN`。
- 可选 `sdhci_sdio_enable_irq()` 在轮询识别后接入阻塞式主机中断。
  命令发出前先开启完成/错误信号，ISR 仅屏蔽信号并通知等待任务，
  保留 W1C 状态给任务逐阶段消费。CMD53 的 PIO 缓冲就绪和完成也使用
  有界事件等待；合并/提前完成的事件不会被 ISR 提前清除。
  通知合并为最多一个待消费 token，避免持续快速命令累积 semaphore；
  虚假唤醒共用绝对超时，通知失败保持故障直至 disable/enable。

新增 `sdhci_sdio_enable_function_irq/disable_function_irq/pending/ack`，
在已启用的主机 event IRQ 通道上管理 CCCR.IENx（master bit 0 与 function
bit 1..7）和 SDHCI CARD_INT 的 Status/Signal Enable。任何命令等待均保留
CARD_INT；最后一个 function 关闭时才清 master 和主机信号，读回失败会
保留 sticky `irq_error`。ACK 只确认本地 pending/重新武装主机位，具体
SDIO function 的卡侧清除仍由该 function 驱动负责。

CARD_INT 进入 ISR 时先屏蔽 host Signal Enable 并把通知合并为一个待消费
token；普通 command/PIO 等待只排出自身的 W1C 状态，不会提前重开卡中断。
`sdhci_sdio_wait_function_irq`在任务上下文等待并保留设备 pending源，
`sdhci_sdio_function_irq_ack`在读到主机 CARD_INT Status Enable 后重新
武装 Signal Enable并校验读回。超时/取消重新武装尚未关闭的主机条件，
通知失败和读回失败保留 sticky 状态，不能据此声明真实 SDIO IRQ 已验收。

`sdhci_sdio_event_ops_s.function_notify` 为 CARD_INT 提供独立的 IRQ 安全
唤醒，不与普通 command/PIO completion 的 `notify` 合并或误用；诊断和
WLAN 消费者可分别选择。该回调不访问 SDIO 寄存器，真实 GIC 与长期并发
仍未验收。

未实现：DMA、SDIO function/card IRQ 层以外的设备类 IRQ、高速/低速时序协商、读等待、热插拔和
卡移除恢复。CMD53 成功块写入后续通过 BCM43455 背板 RAM 真机诊断；
原 SDIO 诊断已验证
Function 1 的字节/块模式读取、拒绝写入后的恢复和 4 位总线读取。
该主机层尚未绑定真实 SDIO function 或启用 Wi-Fi；后续需由设备类驱动
在确认 function 能力后显式调用。`raspi4b_sdio.c` 负责验证 `mmcnr@7e300000` 的设备树资源、SDIO 引脚、
CPRMAN EMMC 时钟和 WL_ON 固件 GPIO。基础诊断使用轮询模式，不占用共享
的 GIC IRQ 158。

中断调用者提供 IRQ 安全的 lock/unlock/notify、保留先到通知的有界
wait 和单调微秒计数器；启用时事件通道必须新建或排空。调用者独占并
串行化主机操作，在销毁回调或重新初始化前调用
`sdhci_sdio_disable_irq()`，屏蔽、禁用并解绑实际 IRQ；主机/回调内存必须
保持有效直到解绑成功。该接口只使能 command/PIO/transfer/error，
不会使能 CCCR IENx 或主机 SDIO card interrupt。

主机测试：

```sh
./tests/mmc/run_tests.sh   # SDHCI/SDIO 命令状态机、CMD52、CMD53 与错误恢复
./tests/sdio/run_tests.sh  # 板级设备树发现与边界校验
```

真机选项：

- `./scripts/build_rpi4b_cli.sh --sdio-test`：CMD5/CMD3/CMD7、CCCR、
  Common CIS 与 Function 1 FBR 的只读识别，输出 `SDIOTEST PASS`；
  原有镜像 SHA-256 为
  `5725e9227f40cf0e5c4323b58b243841387acee98179439f79fdfe0f1572ee05`。
- `./scripts/build_rpi4b_cli.sh --sdio-cmd53-test`：在完整 SDIO 初始化后
  写 `CCCR.ABORT.RES` 并重新执行 CMD0/CMD5/CMD3/CMD7，清除上次中断可能
  遗留的卡端数据状态；随后设置并恢复 Function 1 的 64 字节 FBR block
  size、临时启用 Function 1、按 Broadcom 流程请求/强制 ALP 时钟、选择
  ChipCommon 背板窗口，用 CMD53 增量读和固定地址单字节读校验核心 ID，
  最后恢复 FBR、窗口、CHIPCLKCSR 和原 IOEx 位。

`--sdio-cmd53-test` 最终镜像 SHA-256 为
`bb0dbf68e6734293a60c9fec52458284e6cabcfc4289f0ff25a8b7916cda9f30`。
Rev 1.4 Pi 4B 真机 RAM 启动输出：

```text
SDIOCMD53TEST PASS error=0 stage=8 st=0x00000001 rsp=0x00001000 clk=1/0x00000296:0x00003000->250000007 ver=0x99020000 caps=0x01210000 wl=1/1/1 ocr=0xb0ffff00 funcs=3 rca=0001 cccr=3202000000000040 cis=0010ac/2004d00200000000 fbr=00000000 cmd53=1/1/00 stage=7 dstage=5 hs=0x00000022 hr=0x00001000 chipclk=40/61 val=15264345/45 f1before=0
```

其中 `val=15264345/45` 的前半部分是 4 字节 ChipCommon 核心 ID
`0x15264345`，后半部分是固定地址单字节 CMD53 读回的 `0x45`，与核心 ID
首字节一致。启动前后 MBR/系统分区 CRC32
保持 `2d26bb8d`/`bff4c85f`，测试后恢复原 SD 启动。诊断只读 ChipCommon
核心 ID，但会临时修改并恢复上述 SDIO/背板窗口控制状态；不加载 Wi-Fi
固件、不切换到 4-bit 总线，也不发送网络或蓝牙数据。

扩展 `--sdio-data-test` 使用独立目录，FBR block size 临时设为 4，
以增量单块读校验核心 ID，以固定地址两块读和字节模式读交叉验证。
BCM43455 对 Function 1 `0x1000a` 窗口寄存器的 CMD53 写返回 R5
OUT_OF_RANGE；诊断要求错误被报告，并验证 CMD52 及后续 CMD53
读取恢复。它不把这次拒绝算作成功数据写入。之后切换到 4 位模式重复
只读块测试，最后恢复 1 位总线及原窗口、时钟、FBR 和 IOEx。

2026-12-17 真机 RAM 镜像 SHA-256
`cf1005ddb480e15e8715dcd47ab87d9e248dbdbc3b940064bcc202fa42e887ac`
输出 `SDIODATATEST PASS` 和
`SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1`。
原 SD 启动恢复且 MBR/系统分区 CRC32 不变。无线固件、网络通信、
真实数据写入和持续吞吐仍需单独验收。

`--sdio-irq-test` 构建 `_build/raspi4b-cli-pm-sdio-irq-test/`，继承上述
data 诊断，并在 1/4 位总线分别重复 32 轮（每轮 3 次）只读 CMD53，
合计额外 192 次读取。PM watchdog 保护中断/等待故障，成功时恢复卡端
状态、屏蔽信号并解绑 IRQ158；任一失败保留 watchdog。mmcnr 与 eMMC2
共用 IRQ158，通过板级 `raspi4b_mmc_irq` 分发到各自回调；每个回调只确认
本控制器已使能的中断位，取消其中一方不会停用另一方。主机 ASAN/UBSAN 已覆盖合并/提前事件、2048 次快速命令、虚假
唤醒/计数器回绕、超时/数据错误恢复及等待/通知错误。

2026-12-17 经 U-Boot XMODEM-1K 载入 RAM 的真机镜像 SHA-256
`787715de954f71c30c4938b9b6905f0968b19600f1dbbb680c7c59d0e0661dac`，
日志 `/tmp/sinxos-rpi4b-sdio-irq-20261217-serial-c.log`：

```text
SDIOIRQTEST PASS error=0
SDIODATATEST DATA block=1 rejected=1 recovery=1 wide=1 restored=1
SDIOIRQTEST IRQ count=680 waits=680 reads=192 detached=1
```

完整 PASS 行的 `val=15264345/45` 与轮询结果一致；恢复原 SD 启动，
MBR/system CRC32 保持 `2d26bb8d` / `bff4c85f`。本次是主机完成中断，
不证明 BCM43455 的 function interrupt、DMA 或无线网络可用。

后续共享 IRQ 组合 `--sdio-irq-test --sd-dma-test` 真机镜像 SHA-256
`67212ff52bd059146fbd5936743406b39bf4fdbab793866923f4b2de7802d648`，
日志 `/tmp/sinxos-rpi4b-shared-mmc-irq-20261217-a.log` 通过同样的
192 次读取、680 次 IRQ/等待，并输出 `sd_reads=10 sd_after=1`：
SDIO 回调注册后、1/4 位读取期间以及回调移除后的 10 次 SD ADMA2 读取
均与 PIO 一致且每次观察到 SD IRQ。两方同时注册，分发器只在最后一方
退出时停用 GIC。SD CRC 不变并恢复启动；同时在途传输压力仍未验收。

2026-12-18 后续 `--wifi-bus-test --sd-dma-test` 验证真正成功的 CMD53
背板块写入：BCM43455 的 800 KiB TCM 核对后，在 1/4 位模式完成 4096
字节跨窗口写读、四次比较及原 RAM/停止核心恢复。共享 IRQ 回归继续有
192 次 SDIO 读取、10 次 SD DMA/PIO 比较及解绑后的 SD IRQ，最终
`WIFIBUSTEST PASS`、`count=3801 waits=3801`，SD CRC 不变并恢复原启动。
镜像 SHA-256
`06e10acb07fac628574ba14768333719d88b35895440e9f2cf6327151134b9bc`。
公共背板接口及限制见 `../wireless/README.md`。卡端 DMA/function IRQ
和 Wi-Fi 固件/网络仍未实现；512 字节字节模式被此卡拒绝，完整内存
传输使用 FBR 块模式。

## SDIO 中断恢复关闭（2026-12-24）

新增`sdhci_sdio_recover_close`，为SDHCI event IRQ提供有返回值的恢复关闭：
先确认CCCR.IENx读回0，再清CARD_INT的Status/Signal Enable并读回验证，
成功后释放`irq_enabled`，失败则保留事件回调上下文以便重试。模型覆盖CCCR
写失败后重试、主机mask写丢失后重试及已关闭幂等路径；3份反向控制确认不会
在CCCR写失败时提前释放、不会跳过CCCR读回和主机mask检查。尚无真实SDIO
功能设备中断或板级IRQ清理验收，`hardware_verified=false`，全部20类硬件
目标仍未完成。

## SDIO 路由关闭组合（2026-12-24）

`sdhci_sdio_irq_close`把可验证的host关闭和板级共享IRQ注销按顺序组合：
只有CCCR与CARD_INT主机mask均确认关闭后，才调用板级回调注销SDIO客户端。
host关闭失败时不触碰路由；host已关闭而路由注销失败时返回原错误，且不会
重放SDIO寄存器操作。`tests/mmc/test_sdhci_sdio_irq_close.c`覆盖两种错误阶段
和反向控制。Pi 4B释放路径使用该组合接口，并在控制器关闭事实成立后清除
板级已注册标记；真实共享IRQ清理仍待上板验收，`hardware_verified=false`。

路由注销失败后的重试路径进一步用CCCR写计数确认：首次已关闭CCCR与host
mask后，后续重试只再次调用板级注销回调，不再写SDIO寄存器。

## CARD_INT 重武装（2026-12-24）

`sdhci_sdio_rearm_function_irq` 允许串行调用者在任务上下文确认设备端已无
Function 2 中断源后重新武装被 ISR 屏蔽的 CARD_INT。调用前必须仍有待处理
主机信号；没有待处理位时 API 幂等返回，未启用功能中断时拒绝。重新武装
仍检查 Status Enable 已置位并对 Signal Enable 写后读回，失败不会清除
`card_irq_pending`，以保留错误供显式关闭或恢复。

## SDIO 控制器能力边界（2026-12-24）

Linux v6.12 `sdhci-iproc.c` 对 `brcm,bcm2835-sdhci` 使用 `missing_caps`，
能力集合只包含 3.3 V、高速和 1024 字节最大块，没有 ADMA2 位。Pi 4B
eMMC2 是另一控制器，其 ADMA2 能力不能外推给 SDIO/mmcnr。公共 SDIO
数据路径继续使用 PIO；若未来固件或硬件证据证明 SDIO 控制器支持 ADMA2，
必须同时提供经过校验的 DMA 地址转换、缓存一致性和描述符边界实现。
