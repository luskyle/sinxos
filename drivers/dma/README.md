# BCM2835/BCM2711 DMA

`bcm2835_dma.c` / `bcm2835_dma.h` 是 Apache-2.0 的独立实现，寄存器布局、
通道掩码和停止/复位顺序对照 Linux v6.12 `drivers/dma/bcm2835-dma.c`
（GPL-2.0+）核对；未复制 Linux 源码。支持 BCM2711 的两组 DMA 控制器
（第一组通道 0–10，第二组通道 11–14）、通道空闲检测、有界复位以及
轮询式内存到内存拷贝。可选的单通道完成中断传输保存并恢复控制器 `0xff0`
的本通道中断使能位；ISR 只消费已设 `INT` 且 `ADDR` 已归零的完成事实，
等待失败会先复位通道。复位与 ISR 共享通道锁，但公共驱动不负责申请
GIC、其他通道权限或共享 IRQ 分发。

板级负责验证设备树节点、通道掩码、中断和 `dma-ranges`，并将 CPU 物理
地址转换为设备 DMA 地址（Pi 4B 为 `0xc0000000 + physical`）。驱动在
传输前刷新源、目的和控制块缓存，完成后失效目的区间；重叠、越界或
未对齐的控制块会被拒绝，超时则复位通道。`--dma-irq-test` 会额外验证独占 GIC IRQ、一次 1024 字节
内存拷贝、控制器级中断使能位恢复和资源拆卸；它不证明共享 IRQ、分散
聚集链表、持续调度、外设请求中断或压力下停机。

主机测试：`./tests/dma/run_tests.sh`。Pi 4B 真机诊断由
`./scripts/build_rpi4b_cli.sh --dma-test` 构建，输出
`DMATEST PASS`（1024 字节及 256 字节缓存一致性拷贝，随后复位通道）；
`--dma-irq-test` 在 Pi 4B 上输出 `DMAIRQTEST PASS`。新增两阶段
`memcpy_start/wait` 接口和 `--dma-shared-irq-test` 专用双通道诊断：它只在
DTB 中确有两个未共享之外、同一 IRQ 的空闲通道时运行；本轮真机尚未找到
该组合，未将共享 IRQ 算作已验收。
