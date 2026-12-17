# BCM2711 CPRMAN 与固件时钟

- `bcm2711_cprman.c`：只读读取 BCM2711 CPRMAN 的 PLL/分频寄存器和
  时钟控制寄存器，按 DTB 固定振荡器频率计算时钟源与输出频率。寄存器
  布局和 12.12 定点分频公式参考
  [Linux v6.12 `clk-bcm2835.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/clk/bcm/clk-bcm2835.c)
  （GPL-2.0+），本目录为独立 Apache-2.0 实现；`CONFIG_BCM2711_CPRMAN`
  要求调用者先验证映射窗口和振荡器频率。
- `firmware_clock.c`：通过 mailbox 查询固件时钟 ID 的配置频率、状态、
  最大/最小频率，不提供改频或门控写入。协议参考 Linux v6.12
  `clk-raspberrypi.c`/`raspberrypi-firmware.h`（GPL-2.0+）。
  `CONFIG_FIRMWARE_CLOCK` 要求 `CONFIG_BCM2835_MAILBOX`。

主机测试：`./tests/clock/run_tests.sh` 覆盖 PLL/分频换算、源选择、
错误参数和固件属性响应校验；板级测试验证 `/soc/cprman@7e101000`、
`/soc/firmware/clocks` 及父时钟引用。Pi 4B `--firmware-test` 输出
`CLOCKTEST PASS`，UART/10M EMMC2 相关只读验证结果见硬件指南。当前
尚未让控制台、SD 或 aux UART 实际使用这些时钟。
