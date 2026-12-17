# BCM2835/BCM2711 DMA

`bcm2835_dma.c` / `bcm2835_dma.h` 是 Apache-2.0 的独立实现，寄存器布局、
通道掩码和停止/复位顺序对照 Linux v6.12 `drivers/dma/bcm2835-dma.c`
（GPL-2.0+）核对；未复制 Linux 源码。支持 BCM2711 的两组 DMA 控制器
（第一组通道 0–10，第二组通道 11–14）、通道空闲检测、有界复位以及
轮询式内存到内存拷贝。

板级负责验证设备树节点、通道掩码、中断和 `dma-ranges`，并将 CPU 物理
地址转换为设备 DMA 地址（Pi 4B 为 `0xc0000000 + physical`）。驱动在
传输前刷新源、目的和控制块缓存，完成后失效目的区间；重叠、越界或
未对齐的控制块会被拒绝，超时则复位通道。当前未提供中断驱动的通道
调度、分散聚集链表或外设请求接口。

主机测试：`./tests/dma/run_tests.sh`。Pi 4B 真机诊断由
`./scripts/build_rpi4b_cli.sh --dma-test` 构建，输出
`DMATEST PASS`（1024 字节及 256 字节缓存一致性拷贝，随后复位通道）。
