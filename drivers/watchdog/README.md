# BCM PM 看门狗与复位

- `bcm_pm_reset.c` / `.h`：提取自本项目原有 Pi 4B 整机复位路径，
  Apache-2.0；用于有界等待的整机复位。
- `bcm2835_pm_wdt.c` / `.h`：BCM2835/BCM2711 PM 看门狗，Apache-2.0
  独立实现；寄存器、密码、超时字段和复位/关机顺序对照 Linux v6.12
  `drivers/watchdog/bcm2835_wdt.c`（GPL-2.0+）核对。支持 1–15 秒超时、
  启动、停止、喂狗、剩余时间、快照/恢复超时以及 reset/poweroff。
- `bcm2835_pm_wdt_dev.c` / `.h`：`/dev/watchdog0` ioctl 接口，支持
  `WDIOC_START/STOP/GETSTATUS/SETTIMEOUT/KEEPALIVE`；未提供文件读写。

板级负责验证 PM/ASB 寄存器窗口、时钟和复位/电源域描述并提供已映射
基址。ioctl 使用标准 `watchdog_status_s` 和 mutex 串行化，毫秒超时
向上取整为秒并返回实际值。驱动保存完整 reload 值，KEEPALIVE 不会
误用剩余倒计时；STOP 后 START 保留原超时。

主机测试：`./tests/watchdog/run_tests.sh`。Pi 4B 真机诊断由
`./scripts/build_rpi4b_cli.sh --pm-test` 构建，输出 `PMTEST PASS`
（包含超时读写恢复及固件电源域只读查询）。

`--watchdog-test` 通过设备 ioctl 验证 2501 ms 向上取整为 3000 ms、
倒计时减少、喂狗恢复完整 3000 ms、停止后等待 3.2 秒仍运行，以及
重新启动/停止。`--watchdog-reset-test` 随后故意不喂狗并自动复位。
2026-12-17 真机输出 `WATCHDOGTEST PASS` 和
`WATCHDOGRESET ARMED timeout_ms=3000`，返回 U-Boot 后恢复原 SD 启动，
MBR/系统分区 CRC32 不变。测试工具须配合
`--expect-reset-after 'WATCHDOGRESET ARMED timeout_ms=3000'`；
banner 时间包含固件启动，不能视为纯倒计时精度。

尚未验证长期服务、所有故障恢复、电源域切换或硬件关机。
