# USB xHCI 和 Hub 基础

`xhci.c/.h` 为 Apache-2.0 独立实现，按 xHCI 1.0 寄存器接口编写，
并对照 U-Boot v2025.01 `drivers/usb/host/xhci*.c`（GPL-2.0+）
和 Linux v6.12 xHCI（GPL-2.0）核对，不包含其源码。
`usb_hub.c/.h` 为 Apache-2.0 独立的 USB 2.0 Hub 描述符/状态客户端。

`CONFIG_XHCI` 提供控制器复位、scratchpad/DCBAA、单段 command/event/EP0
环、root port power/reset、Enable Slot、Address Device、No-op 与
同步 control transfer。板级负责 PCIe/VL805 复位、MMIO/DMA 地址验证、
缓存回调和独占的 DMA workspace。

环固定使用末尾 Link TRB、consumer cycle 和跨环 TD 的 CH 位；完整 TD
写好后才发布 Setup TRB。命令完成事件校验命令地址，传输完成事件校验
当前 TD 的 TRB 地址。IN 短包必须继续等待 status stage；超时、STALL
或不匹配事件后禁用 EP0 复用，调用者须停止 DMA 并重新初始化。
`xhci_stop()` 只有观察到 Halted 才清除运行状态；停止失败时调用者必须
保留 DMA 缓冲区。Pi 4B 诊断此时保持硬件看门狗运行。

当前只支持 32 字节 context、一个设备的 EP0 workspace 和轮询模式。
环段不得跨 64 KiB 边界，单次 data TRB 也不得跨该边界；不满足条件的
请求被拒绝。无 AC64 能力时检查全部 workspace 和数据缓冲区的完整
32 位地址范围。尚未接入通用 USB host 框架，没有 bulk/interrupt
endpoint、USB 设备类、多设备/Hub 子设备枚举、热插拔、USB-C/OTG 或
完整的 USB 3 协议支持。不能由控制器枚举推断键盘或存储已可用。

`CONFIG_USB_HUB` 使用独立 control callback，验证两段读取的 USB 2.0
Hub 描述符（1–31 个端口及完整 bitmap），提供 hub/port GET_STATUS，
不切换下游电源或复位下游端口。

```sh
./tests/usb/run_tests.sh
./scripts/build_rpi4b_cli.sh --xhci-test
```

主机模型独立跟踪硬件 consumer cycle，覆盖 257 条命令、200 次控制
传输、command/EP0/event 环回绕、短包后 status、错误完成地址、停机
超时、DMA 范围和不支持的 context。

2026-12-17 Rev 1.4 Pi 4B RAM 诊断通过：VL805 xHCI 1.0、31 个
scratchpad，枚举并配置板载 VIA Hub `2109:3431`，读取四个下游端口
状态 128 次，执行 128 条 No-op，最后 `stopped=1`。当时没有下游
连接设备。原 SD 启动已恢复且启动区 CRC 未变；详细证据见
[硬件指南](../../docs/rpi4b-hardware.md)。
