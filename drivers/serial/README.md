# PL011 中断接收核心

`pl011_rx.c/.h` 为本项目 Apache-2.0 实现，从已配置的 PL011 读取字节，
不修改波特率、时钟、FIFO 配置、引脚或发送器。通过 `CONFIG_PL011_RX`
构建，BSP 必须独占控制器、验证 MMIO/IRQ 并在读队列时屏蔽对应并发。

`prepare` 拒绝其他已启用的 UART 中断源；`enable` / `disable` 只改变
RX/receive-timeout 掩码。每次 ISR 最多排空 256 字节，软件环有效容量
255 字节。坏字节被丢弃，错误和溢出通过 `pop` 上报一次，不消耗已排队
的正常字节；调用者用 IRQ 安全的通知回调唤醒读者，剩余数据由调用者
重新通知。通知失败时屏蔽接收中断，交调用者恢复。

主机测试 `bash tests/serial/run_tests.sh` 使用 ASAN/UBSAN，验证环回绕、
通知合并、空队列、错误字节、溢出、FIFO 卡住时的有界处理及通知失败。
Pi 4B 的 `--uart-irq-test` 在启用 IRQ 前启动 15 秒看门狗，接收主机
发送的 32 × 128 字节突发并逐字节比较，然后停止看门狗并进入 IRQ
接收的 shell。2026-12-17 真机输出
`UARTIRQTEST PASS bytes=4096 irq=256 error=0`，SD 校验值未变。

该验收只覆盖当前固件配置的 PL011 控制台 RX。发送仍为轮询，尚无通用
串口 termios、波特率切换、硬件流控、其他 UART 或多核验收。原 QEMU
实验路径继续保留，使用独立配置。

## BCM2835/BCM2711 AUX mini UART 轮询核心

`bcm2835_aux_uart.c/.h` 为本项目 Apache-2.0 实现，通过默认关闭的
`CONFIG_BCM2835_AUX_UART` 构建，要求调用者已经独占 AUX clock0、MMIO
窗口及 GPIO30..33 的 ALT5 路由。寄存器与 8N1 行为对照本地固定 Linux
6.6.0 参考树中的 `drivers/tty/serial/8250/8250_bcm2835aux.c` 和
`8250_port.c`（GPL-2.0）；本实现独立编写，未复制或链接上游源码。

初始化只读保存 IER/MCR/LCR/CNTL/BAUD，不改变控制器。配置只接受停止且
无故障的对象，要求实际 baud 与目标误差不超过 2%，写 IER=0、停用控制器、
设置 8N1/分频/关闭 MCR、启用 RX/TX，最后按需启用自动 RTS/CTS；任一步
写读回或屏障失败都会撤回原配置并保留故障。轮询读写共享单次绝对期限与
操作预算；TX 等待 THRE/TEMT，启用硬件流控时还等待 CTS，RX 只等待 DR，
不受 CTS 或残留接收错误位阻断。RX 遇到 OE/PE/FE/BI 拒绝并清零整段调用者
缓冲，故障会停止 RX/TX 并锁存至显式恢复。恢复或注销前核对外部寄存器
漂移，未恢复的故障不会因重新初始化被清除。显式恢复会重新建立可读回
的停止态：关闭 RX/TX 和中断，写回原 LCR/BAUD/MCR，但不重新启用原 IER/
CNTL；随后配置可在该状态重新开始，`restore` 才恢复完整原寄存器。

`tests/bluetooth/run_tests.sh` 以 ASAN/UBSAN 主机模型覆盖分频与误差边界、
配置写读回、轮询收发、RX 错误清整段、CTS 只约束 TX、RX 错误不阻断 TX、
超时/写失败停机、外部漂移、恢复/注销和 32 位故障注入；12 份错误源码均
编译成功并被断言拒绝。该核心不取得时钟或引脚、不操作 `BT_ON`，没有
DMA/IRQ、HCI、Bluetooth 协议或真机收发，不能据此记为 UART 或蓝牙完成。
