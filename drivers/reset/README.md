# Raspberry Pi 固件复位

`firmware_reset.c` 提供固件 VL805/xHCI 复位通知接口（reset ID 0），
协议参考
[Linux v6.12 `reset-raspberrypi.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/reset/reset-raspberrypi.c)
（GPL-2.0+），本目录为独立 Apache-2.0 实现。`CONFIG_FIRMWARE_RESET`
要求 `CONFIG_BCM2835_MAILBOX`。板级代码只验证 DTB 节点与 mailbox
绑定，不在阶段 1 诊断中触发 USB 复位；该复位将在 PCIe/VL805 路径
验证后启用。主机测试：`./tests/clock/run_tests.sh`（协议与响应校验）。
