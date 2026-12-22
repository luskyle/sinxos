# 公共驱动

跨板可复用的驱动放在本目录；板卡负责硬件资源发现、地址映射、引脚
归属和初始化。各驱动目录的 README 记录来源、配置、接口、测试及限制。
新增驱动时保留上游版权、许可证和固定版本，并同步维护该目录的 README。

| 目录 | 内容 |
| --- | --- |
| [clock](clock/README.md) | CPRMAN 时钟观测、有界 gate 启用/失败恢复及固件时钟查询、rate/state 所有权和恢复会话 |
| [bluetooth](bluetooth/README.md) | HCI H4/ACL编解码与多路复用、连接/LE事件解码、LE扫描/连接发起与连接/断连跟踪、ATT基础/发现/可靠写PDU、GATT MTU/服务/特征/描述符发现、属性读写/长读Blob、CCCD订阅及通知/指示确认、完成包额度记账、ACL发送调度、分片重组、L2CAP基础信令、能力与扫描配置、Broadcom HCD下载及BCM4345初始化序列 |
| [dma](dma/README.md) | BCM2835/BCM2711 DMA 通道与缓存一致性拷贝 |
| [gpu](gpu/README.md) | BCM2711 V3D 4.2 身份、GRAFX/ASB 复位、power/reset/identity 事务、IRQ106 及单级 4 MiB 页表 MMU；无作业调度、命令提交或渲染 |
| [gpio](gpio/README.md) | BCM2711 GPIO 与固件 expgpio |
| [i2c](i2c/README.md) | BCM2711 BSC 轮询/重复起始核心与 OS master、deadline 与恢复隔离；尚无板级总线及真机验收 |
| [i2s](i2s/README.md) | BCM2835/BCM2711 主模式两声道16/24/32位轮询I²S核心、DTB资源准入与BSP资源生命周期；含默认关闭的字符FIFO stream，尚无真实时钟/引脚provider或完整音频栈 |
| [input](input/README.md) | 键鼠事件队列、USB boot HID→X11/相对鼠标和显式配置的私有 worker；未接板级启动及真机 |
| [leds](leds/README.md) | GPIO LED 逻辑与极性 |
| [mailbox](mailbox/README.md) | 固件通用 property、版本、温度和时钟查询 |
| [mmc](mmc/README.md) | SDHCI 主机、轮询 SDIO 识别、CMD52 与 CMD53 数据路径 |
| [pci](pci/README.md) | BCM2711 PCIe root complex、窗口及受限配置空间访问 |
| [perf](perf/README.md) | ARMv8 PMUv3 逐核周期/单事件/多槽位计数、轮询与有限重装溢出中断、状态保存/恢复及失败锁存 |
| [pinctrl](pinctrl/README.md) | BCM2711 引脚组占用、复用/上下拉与失败恢复；BSP 仅只读，待真机验收 |
| [power](power/README.md) | 固件电源域状态查询与请求 |
| [pwm](pwm/README.md) | BCM2711 双通道直接数据 PWM 核心、停机恢复与持续时钟契约；尚无 BSP/OS/引脚/波形验收 |
| [regulator](regulator/README.md) | 固定/GPIO 稳压器只读状态 |
| [reset](reset/README.md) | 固件 VL805/xHCI 复位通知 |
| [net](net/README.md) | 软件回环、MDIO、PHY、GENET DMA/IRQ 与 IPv4 网卡适配 |
| [random](random/README.md) | RNG200 原始随机字读取 |
| [serial](serial/README.md) | PL011 有界中断接收、轮询 8N1/流控/故障恢复核心与独占原始字符设备上层，以及默认关闭的 BCM2835 AUX mini UART 轮询核心 |
| [storage](storage/README.md) | 只读 SCSI 探测、容量/sense 校验、有界读取及显式 VFS 块接口；未接 BSP |
| [thermal](thermal/README.md) | BCM2711 AVS 只读温度传感器 |
| [usb](usb/README.md) | 轮询 xHCI、多设备 EP0/Hub、FS/HS bulk、BOT 恢复与只读 MSC/SCSI 适配 |
| [video](video/README.md) | firmware framebuffer配置/表面、固定保留区与early截断堆provider、一次性adopt会话及默认关闭的启动彩色条诊断或只读metadata `/dev/fb0` 字符设备 |
| [watchdog](watchdog/README.md) | BCM PM 看门狗、整机复位与 `/dev/watchdog0` |
| [wireless](wireless/README.md) | Broadcom 背板/固件/SDPCM/CLM、扫描与 station 控制、独立 worker IPv4/ARP WLAN 网卡；常驻 BSP 重复启停修正待真机重验 |

板级硬件状态和验收范围见[硬件指南](../docs/rpi4b-hardware.md)及
[驱动集成清单](../docs/rpi4b-driver-checklist.md)。
