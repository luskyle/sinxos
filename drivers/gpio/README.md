# BCM2711 GPIO

`bcm2711_gpio.c` 将项目原有板级寄存器操作提取为公共接口，不是
完整的上游 GPIO 驱动。Pi 4B 构建包含该驱动；板级代码负责设备树、
地址映射及限定排针 BCM 2–27。公共寄存器接口支持 BCM 0–57，
不会覆盖已有 ALT 复用；配置输出前先设置输出锁存值。

使用者必须确认引脚归属和电气连接；尚无引脚所有权、上下拉、中断
或用户 GPIO 设备。真机只验证过配置和电平只读，不代表实际输出验证。
主机测试：`./tests/gpio/run_tests.sh`。

## 固件 expgpio

`bcm2835_firmware_gpio.c` 通过 mailbox property tag 访问 VideoCore
expgpio 的 8 条线（固件 GPIO 128–135）。协议和 GPIO 编号偏移参考
[Linux v6.12 `gpio-raspberrypi-exp.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/gpio/gpio-raspberrypi-exp.c)
（GPL-2.0+），本目录为独立 Apache-2.0 实现，支持读取/配置方向与电平。
`CONFIG_BCM2835_FIRMWARE_GPIO` 要求 `CONFIG_BCM2835_MAILBOX`；板级代码
必须先验证 `/soc/firmware/gpio`、父 firmware/mailbox 关系及允许引用的
线号。主机测试：`./tests/firmware/run_tests.sh`。当前板级诊断只读取，
不改变 GPIO 方向或输出；真机 `--firmware-test` 已验证 8 条线的状态/
配置读取。
