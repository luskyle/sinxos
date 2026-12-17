# BCM GENET MAC

MAC 地址寄存器写入参考 Zephyr
[`eth_bcmgenet.c`](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/eth_bcmgenet.c)，
保留原版权和 Apache-2.0 许可。该模块只在调用者独占控制器、MAC
和 DMA 均已停止时设置地址，校验写入并支持恢复原始寄存器。
停止位不是 DMA 排空或缓冲区可复用的证明。尚无完整网卡驱动。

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
