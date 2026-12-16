# Pi 4B 板级适配与驱动

本目录包含设备树资源检查、板级初始化及 Pi 4B 特定适配；可复用的
公共驱动位于 [drivers](../../../../drivers/README.md)。不要仅凭设备树
节点存在就访问寄存器，也不要在未确认接线时改变引脚。

| 组件 | 当前范围 |
| --- | --- |
| `raspi4b_console` | PL011 控制台，当前真机使用轮询 |
| `raspi4b_gpio` | 检查 GPIO 设备树及排针范围，调用公共 GPIO 驱动 |
| `raspi4b_reset` | 检查 PM 设备树资源，调用公共复位驱动 |
| `raspi4b_emmc2`、`raspi4b_sd` | eMMC2 资源诊断和实验性 SD PIO 块设备 |
| `raspi4b_genet*` | GENET 资源及 MAC 地址、MDIO、PHY 和状态诊断；可选测试会重启链路协商或临时改写 MAC，不是完整网卡 |
| `raspi4b_cache_test` | PHY 诊断镜像中检查 CPU 数据缓存维护；不验证设备 DMA |
| `raspi4b_rng200` | 验证 RNG200 资源并按配置注册原始随机字设备 |
| `raspi4b_mailbox` | 校验固定 DMA 地址窗口，供独占 mailbox 的固件版本、温度和 UART 时钟诊断使用 |
| `raspi4b_pcie` | 解析 PCIe 中断、输出窗口和 DMA 窗口；不访问控制器 |

相关诊断、构建选项、许可来源、主机测试和真机验收限制见
[硬件指南](../../../../docs/rpi4b-hardware.md)及
[驱动集成清单](../../../../docs/rpi4b-driver-checklist.md)。
