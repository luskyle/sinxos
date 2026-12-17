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
基址。看门狗驱动会在超时后复位整机；诊断镜像只在不运行状态下临时
改写并恢复超时寄存器，不启动倒计时。设备 ioctl 已有主机测试，
但尚未在真机上触发启动/超时复位。

主机测试：`./tests/watchdog/run_tests.sh`。Pi 4B 真机诊断由
`./scripts/build_rpi4b_cli.sh --pm-test` 构建，输出 `PMTEST PASS`
（包含超时读写恢复及固件电源域只读查询）。
