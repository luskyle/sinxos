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
