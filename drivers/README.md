# 公共驱动

跨板可复用的驱动放在本目录；板卡负责硬件资源发现、地址映射、引脚
归属和初始化。各驱动目录的 README 记录来源、配置、接口、测试及限制。
新增驱动时保留上游版权、许可证和固定版本，并同步维护该目录的 README。

| 目录 | 内容 |
| --- | --- |
| [gpio](gpio/README.md) | BCM2711 GPIO 寄存器操作 |
| [mailbox](mailbox/README.md) | BCM 固件版本、温度和时钟查询 |
| [net](net/README.md) | 软件网络回环及 MDIO、PHY 驱动 |
| [random](random/README.md) | RNG200 原始随机字读取 |
| [thermal](thermal/README.md) | BCM2711 AVS 只读温度传感器 |
| [watchdog](watchdog/README.md) | BCM PM 整机复位 |

板级硬件状态和验收范围见[硬件指南](../docs/rpi4b-hardware.md)及
[驱动集成清单](../docs/rpi4b-driver-checklist.md)。
