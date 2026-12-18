# BCM GENET MAC

MAC 地址寄存器写入参考 Zephyr
[`eth_bcmgenet.c`](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/eth_bcmgenet.c)，
保留原版权和 Apache-2.0 许可。该模块只在调用者独占控制器、MAC
和 DMA 均已停止时设置地址，校验写入并支持恢复原始寄存器。
停止位不是 DMA 排空或缓冲区可复用的证明。后续已增加下述实验性网卡适配器，
仍不能宣称完整网卡支持。

通过 `CONFIG_BCMGENET_MAC` 构建；`./tests/genet/run_mdio_tests.sh`
测试寄存器写入、停止状态与失败恢复。真机诊断及限制见
[硬件指南](../../../docs/rpi4b-hardware.md)。

`CONFIG_BCMGENET_DMA` 提供有界 DMA 停止流程，以及 GENET v5 UMAC
数据通路和 ring-16 DMA 操作。停止流程保留 Zephyr 的控制寄存器操作
思路，顺序和状态检查参考 Linux v6.12 GENET。调用者必须独占控制器，
失败可能留下部分停止状态；成功也不授权回收 DMA 缓冲区。同一主机
测试覆盖顺序、超时和部分失败；真机还验证了 MAC 内部环回后的完整
停止与快照恢复。

`bcmgenet_dma_prepare_umac` 在有界停止状态下 flush RBUF、复位 UMAC
和 MIB、设置 1536 字节最大帧及 2 字节 RX 对齐，并屏蔽中断。它不保留
原有 RBUF、MTU、MIB 或 UMAC 配置。`bcmgenet_dma_ring16_setup` 要求
调用者在 `dma-ranges` 转换后提供 64 字节对齐的 256 × 2048 字节 RX
缓冲区和 2048 字节 TX 缓冲区，然后写入 256 个 MMIO RX 描述符、
对齐现有 producer/consumer 索引并配置 ring-16 寄存器。缓冲区必须
独占，直到 DMA 停止并确认不再访问。

`bcmgenet_dma_ring16_start` 启用 TX/RX ring-16 DMA 并有限等待状态位；
`send` 清理 TX 缓存、写描述符并有限等待消费者索引前进；`receive`
有限轮询 RX producer，校验 OWN/SOP/EOP、RX 错误位和长度，失效 RX
缓存后返回指针（已跳过 2 字节对齐前缀）和长度；`consume` 推进并
写回消费者索引。调用者必须先读取并校验接收数据，再消费该缓冲区；
超时或错误后环状态可能包含已前移的软件索引，应停止 DMA 并重新设置，
不能直接重试或回收缓冲区。`bcmgenet_mac_loopback_start` /
`stop` 仅在 MAC 和 DMA 停止时启用或恢复内部 MAC 环回，写后读回校验，
`-EUCLEAN` 表示回滚或恢复失败。

独立单核真机选项 `--genet-dma-loopback-test` 从内核堆分配对齐缓冲区、
通过 DTB `dma-ranges` 转换地址、配置 MAC/链路/RGMII 和 ring-16，
经内部 MAC 环回发送并逐字节校验一个 60 字节帧，随后停止 DMA 并恢复
原始 MAC 地址、command 和 RGMII 快照。它不恢复 UMAC/RBUF 数据通路。
主机测试覆盖 UMAC 准备、描述符内容、索引对齐、缓存维护调用、发送/
接收/消费和错误路径；真机输出
`GENETLOOPBACKTEST PASS tx=60 rx=60 speed=1000 full=1 error=0`。
该结果只证明单帧内部 MAC 与 DMA 环路径，不验证物理 PHY/RGMII 线缆
报文、中断、多帧背压、在途停机、独立冷启动时钟/引脚或网络栈。
独立物理诊断 `--genet-physical-test` 通过 EXT GPHY/RGMII-RXID 发送
60 字节 ARP 请求（192.168.1.3 查询 192.168.1.2），轮询 RX DMA 环
接收并校验单播 ARP 回复，随后停止 DMA 并恢复 MAC/RGMII 快照；真机
输出 `GENETPHYSICALTEST PASS tx=60 rx=60 frames=1 speed=1000 full=1
peer=54:bf:64:7c:12:01 stage=0 error=0`。仍不包含中断、持续流量、
多帧背压、在途停机或网络协议栈接入。

## DMA 中断与 IPv4 网络栈

`bcmgenet_dma_irq_configure` 只控制 bank 0 的 ring-16 RX/TX completion。
重开掩码时保留积累事件；ack 仅确认未屏蔽的相关位，不清其他来源。
单 TX 缓冲在覆盖前核对上一 producer 已被消费；提交后的超时或错误会
禁止环复用。RX 检查 producer 距离、拒绝空环消费；坏帧以 `-EBADMSG`
交调用者消费丢弃，控制器/所有权异常仍需停止和重新初始化。

`--genet-irq-test` 在 15 秒 watchdog 下交换 513 对物理 ARP，跨过两次
256 描述符回绕，确认 RX/TX IRQ 并停 DMA。首次在 225 次匹配后超时；
仅增加环诊断记录后，第二轮 513 次匹配通过。未隔离首次丢包的原因，
不能将第二轮视为长期稳定性证明。

`bcmgenet_netdev.c/.h` 为使用本项目网络 API 的独立 Apache-2.0 实现。
`CONFIG_BCMGENET_NETDEV` 注册单个 GENET v5 external-GPHY/RGMII-RXID
接口，要求单核 IPv4/ARP、HPWORK，帧缓冲不大于 1536 字节，不支持
IPv6/组播。BSP 提供已验证的 MMIO、IRQ、MAC、链路回调及永久 DMA 缓冲。
ISR ack/屏蔽后调度 HPWORK；RX 每批 32 帧，满批主动续排，避免一次
IRQ 覆盖多批时漏唤醒。TX 使用单缓冲、20 ms 有界完成轮询。故障后屏蔽
IRQ、标记 fault，需要 ifdown/up；停机失败也不释放注册接口的缓冲。

`--genet-net-test` 开启 IPv4/UDP 软件校验和与统计，注册
`192.168.1.3/24`，使用标准 UDP socket 对 `.2:55557` 校验 12、64、256、
512、1400 字节载荷，先 513 次，再 ifdown/up 后 16 次。无包重传，
任何超时均失败。`--genet-net-100m-test` 只临时移除 gigabit 广告，
以 100 Mbps 全双工运行同一测试，之后恢复原广告与协商速率。

2026-12-17，100 Mbps 两轮均 529/529 匹配，共 236464 字节，接口
启停两轮、DMA 停止及恢复 1000 Mbps 通过；最终 UDP 区间主机接收错误
计数无增加。1000 Mbps 四轮分别在匹配 177、359、307、102 包后超时；
板端 MAC good 计数前进且无 FCS/fragment 记录，后续主机分段统计发现
UDP 期间 CRC 错误，U-Boot 下载阶段也有 CRC 错误。故障仍可能在 MAC
之后的 RGMII、PHY、线缆或对端，尚未隔离，**不把千兆验收标为通过**。

主机测试增加单 IRQ 65 帧积压、坏帧后继续接收、任务取消、发送超时、
队列/IRQ/网络锁故障、停机失败及接口重启；环模型覆盖 1025 次模拟
收发及 16 位计数回绕。日志、SHA-256、重现命令和限制见硬件指南。
仍无独立冷启动 PHY/时钟/引脚初始化、链路监测、DHCP/TCP/IPv6 真机
验收、长时间压力或多队列支持。普通构建不自动启用该网卡。

`bcmgenet_mac_link_set` / `bcmgenet_mac_link_restore` 复用同一固定
Zephyr 版本的速率与双工字段，支持 10/100 Mbps 半/全双工及
1000 Mbps 全双工。只修改 UMAC command 中的速率和双工位，保留其余位，
不启动收发，不修改 PHY、RGMII 时序或 pause 策略；不能替代完整初始化。
调用者须独占控制器，整个配置和恢复期间 MAC 与 DMA 均须停止，且
MAC 不在软件复位中。写入后读回校验；失败时尝试恢复旧值，
`-EUCLEAN` 表示恢复失败，不能继续假定原配置有效。
配置失败不改调用者的 snapshot；restore 只接受此前成功 set 的 snapshot。

`--genet-mac-write-test` 的真机诊断临时配置协商速率和另一速率，
每次均读回并恢复。主机测试覆盖各支持模式、无效参数、
停止与复位保护、写入故障及恢复失败。没有验证实际报文、RGMII 时序、
pause 协商或不同速率的物理链路。

`bcmgenet_rgmii_rxid_set` / `bcmgenet_rgmii_restore` 为 GENET v5
配置外部 `rgmii-rxid` 接口并提供原始 port/OOB 寄存器的恢复。
寄存器定义和位语义对照 U-Boot v2025.01 GENET 与 Linux v6.12
`bcmmii.c` 核对。实际 Pi 4B 运行时 OOB 原值为 `0x00f10050`；
真机物理 ARP 诊断表明该板 RGMII-RXID 路径需要保留/设置
`RGMII_LINK`、`RGMII_MODE_EN` 和 `ID_MODE_DIS`，只清除
`OOB_DISABLE`。清掉 `ID_MODE_DIS` 时链路状态读取仍显示 1000M 全双工，
但物理收发无 RX 帧；因此该诊断使用与 U-Boot 一致的位组合，并在
硬件指南记录实测结果。port 寄存器配置为外部 GPHY，恢复时还原全值。

调用者须确认硬件版本和 PHY 模式，独占控制器并保持 MAC/DMA 停止，
MAC 不在软件复位中；该接口不操作 PHY 延迟或初始化 PHY。
配置时读回校验；失败则反序尝试恢复两个寄存器，`-EUCLEAN` 表示恢复
不完整。snapshot 只在 set 成功时写入，restore 只接受此前保存的快照。
单核真机专用 `--genet-rgmii-test` 默认关闭，不改变普通启动或
`--genet-mac-write-test` 的行为。主机测试覆盖配置、无关位保留、
停用和复位保护、两次写入的故障回滚及恢复失败。真机诊断不验证
RGMII 电气时序或收发报文，不应当作完整独立网卡初始化。
