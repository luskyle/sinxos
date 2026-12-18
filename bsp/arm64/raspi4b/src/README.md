# Pi 4B 板级适配与驱动

本目录包含设备树资源检查、板级初始化及 Pi 4B 特定适配；可复用的
公共驱动位于 [drivers](../../../../drivers/README.md)。不要仅凭设备树
节点存在就访问寄存器，也不要在未确认接线时改变引脚。

| 组件 | 当前范围 |
| --- | --- |
| `raspi4b_console` | PL011 控制台，真机可选 RX IRQ/缓冲/阻塞读取，TX 轮询 |
| `raspi4b_uart_irq_test` | 看门狗保护下接收 32×128 字节串口挑战，验证 RX IRQ 后进入交互 shell |
| `raspi4b_gpio` | 检查 GPIO 设备树及排针范围，调用公共 GPIO 驱动 |
| `raspi4b_reset` | 检查 PM 设备树资源，调用公共复位驱动 |
| `raspi4b_emmc2`、`raspi4b_sd` | eMMC2 资源诊断和实验性 SD PIO 块设备 |
| `raspi4b_mmc_irq` | 单核 eMMC2/mmcnr 共用 IRQ158 的注册/分发/解除；一方移除后保留另一方 |
| `raspi4b_sdio` | 校验 mmcnr 资源；诊断 CMD52/CMD53、错误恢复、1/4 位总线及可选 IRQ158/阻塞完成，额外 192 次读取真机通过 |
| `raspi4b_genet*` | GENET 资源、MDIO/PHY/MAC/RGMII 适配、DMA 与 IRQ 诊断；`bcmgenet_netdev` 接入单核 IPv4/ARP 网络栈 |
| `raspi4b_genet_net_test` | 标准 UDP socket 的 529 次往返、两轮启停及可选 PHY 限速恢复；100 Mbps 已真机通过，千兆 CRC/丢包未解决 |
| `raspi4b_cache_test` | PHY 诊断镜像中检查 CPU 数据缓存维护；不验证设备 DMA |
| `raspi4b_rng200` | 验证 RNG200 资源并按配置注册原始随机字设备 |
| `raspi4b_thermal` | 验证 AVS monitor/thermal zone DTB 资源并按配置注册只读 `/dev/thermal0` |
| `raspi4b_mailbox` | 校验固定 DMA 地址窗口，供独占 mailbox 的固件版本、温度和 UART 时钟诊断使用 |
| `raspi4b_pcie` | 解析 PCIe 资源；独立诊断在看门狗保护下初始化桥、窗口、VL805 BAR 与固件复位 |
| `raspi4b_xhci` | 独立诊断枚举板载 Hub、重复 control transfer 和环回绕；结束时停 DMA |
| `raspi4b_watchdog_test` | 通过 `/dev/watchdog0` 验证喂狗/停止/重启，可选故意超时复位 |
| `raspi4b_exception_test` | 专用镜像中执行可恢复 BRK，检查异常返回和深度 |

相关诊断、构建选项、许可来源、主机测试和真机验收限制见
[硬件指南](../../../../docs/rpi4b-hardware.md)及
[驱动集成清单](../../../../docs/rpi4b-driver-checklist.md)。
