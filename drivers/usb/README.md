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
或不匹配事件后禁用该设备的 EP0 复用，调用者须成功关闭 slot 或停止
控制器，才能归还其 DMA 资源。新建/复用设备的整个 EP0 ring 先清零并
flush，再发布 Address Device，避免未使用部分残留旧 cycle。
`xhci_stop()` 只有观察到 Halted 才清除运行状态；停止失败时调用者必须
保留 DMA 缓冲区。Pi 4B 诊断此时保持硬件看门狗运行。

当前支持 32 字节 context、多台**直接连接根端口**设备的独立 EP0
workspace 和轮询模式。Device Context 按完整 32 个 context 分配
1024 字节。controller、device 对象首次使用必须为零，管理和传输均由
一个 owner 串行执行；没有内部并发调度或异步传输。
环段不得跨 64 KiB 边界，单次 data TRB 也不得跨该边界；不满足条件的
请求被拒绝。无 AC64 能力时检查全部 workspace 和数据缓冲区的完整
32 位地址范围。初始化和打开设备前拒绝 workspace 的 CPU/bus 区间重叠，
传输也拒绝覆盖控制器、其他设备或失败 TD 保留的 DMA 区间。caller 仍须
保证映射有效且独占缓存回调涉及的完整 cache line；这些区间检查不能
识别另一个未声明的虚拟映射别名。

新增 `xhci_device_open/close/control/update_ep0_packet`。open 在 Enable
Slot 前完成资源预检，每台设备保留独立输出 context、EP0 ring、producer
index/cycle 和 slot 归属；共享 input context 只用于同步命令。相同根端口
不能重复绑定，复制的 device 对象不能操作原设备。旧
`enable_slot/address_device/control_transfer` 接口使用保留的
`default_device`，可与新接口设备交替工作；裸 Enable Slot 也有配套
`xhci_disable_slot`。

close 只有验证 Disable Slot 的完成地址、slot 和成功码之后，才清除
DCBAA、归属和 caller 对象。EP0 TD 失败保留数据 DMA span，禁止其他设备
复用，直至该 slot 成功关闭或控制器确认 Halted。命令超时、错误地址、
slot 或非成功完成码会隔离整个 command/input context，禁止继续发命令和
控制传输；成功停机后才允许重新初始化。停机失败保留所有设备、数据映射
和运行标记，不能通过重新 initialize 清掉错误。

`update_ep0_packet` 通过 Evaluate Context 只更新 EP0；从硬件输出 context
保留其他字段，不重新 Address 或重置传输环。全速设备先以 8 字节包读取
前 8 字节描述符，再按合法的 `bMaxPacketSize0` 更新 EP0 并读完整描述符。
低速固定 8、高速 64、SuperSpeed 512；描述符的 SuperSpeed 指数字段只接受
9。板级两次描述符读取必须长度和头部一致。

尚未接入通用 USB host 框架，没有 bulk/interrupt
endpoint、USB 设备类、Hub 子设备路由/TT、热插拔、USB-C/OTG 或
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
2026-12-18 新增三设备 1920 次交替控制传输、slot 关闭复用、20 种命令
故障/停机后重新初始化、4 种 EP0 故障隔离/数据保留、72 种初始
workspace CPU/bus 别名拒绝及新设备资源拒绝模型。实际 BSP 编排直接
编译，16 个场景验证五个根端口设备、全速包长更新、描述符异常、
按序关闭、停机失败后 watchdog 和对象保留。十份隔离错误实现均编译
成功且被断言拒绝。ARM64 `--xhci-test` 镜像已重建，尚未上板。

本次按 U-Boot v2025.01 commit
`6d41f0a39d6423c8e57e92ebbe9f8c0333a63f72` 的 `xhci.c`、
`xhci-mem.c` 和 `include/usb/xhci.h` 核对 slot 命令、输出 context
布局及 EP0 Evaluate Context 语义，未复制其 GPL 源码。参考文件 SHA-256
分别为 `c315fa490f3337856d299c21c969933d43460035feb92c62f80de0e81479afdb`、
`7b8c61d799affcf25c38180d54ad4e21f8f6af2cd4ed68967ea15d71a92fd182`、
`62bc82c2e1fdf4a081f45aac0cf6902c3ff94bfd007c289ef66ac1ed6e680736`。

2026-12-17 Rev 1.4 Pi 4B RAM 诊断通过：VL805 xHCI 1.0、31 个
scratchpad，枚举并配置板载 VIA Hub `2109:3431`，读取四个下游端口
状态 128 次，执行 128 条 No-op，最后 `stopped=1`。当时没有下游
连接设备。原 SD 启动已恢复且启动区 CRC 未变；详细证据见
[硬件指南](../../docs/rpi4b-hardware.md)。
