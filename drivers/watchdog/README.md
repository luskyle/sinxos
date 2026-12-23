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

共享 PM 协调器（2026-12-19，尚未真机验收）：

- `BCM2835_PM_WDT_GUARD` 默认关闭，限单核 ARM64 flat task context，
  最多 16 个调用者、一个已验证 PM 窗口。Pi 4B PCIe bringup 和
  `BCM2835_PM_WDT_DEV` 要求启用；手写 CMake 配置须显式写入，
  本项目配置读取器不展开 Kconfig select。
- 协调直接接在原 `bcm2835_pm_wdt_start/keepalive/stop` 内；原始
  PCIe、xHCI 诊断和字符设备都通过同一管理器。原 wdt 对象地址是
  租约标识，成功 STOP 前不能搬动或复用；失败 START/STOP 可能
  保留标识。管理器只保存地址值、超时和期限，不解引用失效调用者。
- 各调用者有独立的 CNTVCT 绝对期限。每次硬件重装取最早期限，
  健康调用者不能掩盖另一个调用者超期；STOP 只撤销本调用者。
  没有后台代喂线程，软件全部停止时硬件仍自行倒计时。
- 寄存器读回、计时源、期限或同步错误锁定故障，拒绝继续正常喂狗。
  STOP 已改变计时器但读回/解锁失败时，保留原租约并按原最早期限
  作一次保护性重装；不重新给完整超时。MMIO 故障也可能令这次重装
  失败，模型不能保证损坏硬件仍受保护。
- 硬件交接预留 66 个 PM tick，检查读回倒计数和交接后的 CNTVCT；
  超期/异常慢交接请求一次短复位。显式 reset/poweroff/reboot
  标记终止状态，故障后仍可使用；正常调用者不能覆盖其短计时器。
- raw timeout/restore 只允许在无租约且物理 watchdog 关闭时执行。
  `bcm2835_pm_guard_status` 是不碰 MMIO、不续期的保留状态快照；
  原硬件状态/剩余时间接口继续返回物理状态。

字符设备启用协调器后，每个 open/dup 分配独立的 inactive 租约与
超时配置；dup 只继承超时，不能停止源文件。先 STOP 再 close；
active/uncertain close 返回 `-EBUSY` 并保留上下文，不能静默关闭
保护。`GETSTATUS.flags.ACTIVE` 和 `timeleft` 表示物理硬件，
`timeout` 是本文件配置；另一个租约仍在时，本文件 STOP 成功也
不能解释为物理 watchdog 已关。`SETTIMEOUT` 在 inactive 文件上
只修改配置。故意超时复位的 BSP 诊断保留原文件到复位发生，
提前取消也只 STOP 这个文件。

新增主机测试组合实际协调器、raw 驱动、字符设备、整机复位和
BSP watchdog 诊断，仅替代内核/计时源/MMIO/VFS 原语；覆盖 1600
租约周期、raw/file/dup 混合、逐寄存器故障和失败 STOP 回滚。
USB suite 另用实际选定端口、owner、helper、Hub/HID/xHCI 和
协调器核对共享退出与失败 Halt 后不被健康调用者掩盖。WLAN
transport 的物理 ACTIVE 共存分支有模型，完整 WLAN＋HID
并发运行与超时精度仍待真机验证；历史 2026-12-17 结果属于旧实现。

Watchdog显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_WATCHDOG_CLI`与`--watchdog-cli`专用构建。`wdt status|open|timeout|start|feed|stop|close`只操作已注册的`/dev/watchdog0`；timeout限制1000..60000ms，feed为1..16次有界keepalive，stop/close始终尝试关狗，失败保留错误供显式关闭，启动时不访问或启动看门狗。完整watchdog回归（新增shell单元及4项反向控制，原有PM、设备、guard、共享期限与故障测试）、配置隔离、清洁`--watchdog-cli`853步和默认844步ARM64构建、启用镜像含wdt命令与PM/设备入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-cli-20261224-arm64`。尚无真实看门狗超时复位、暂停/停止、硬件寄存器异常、长时间guard共存或复位后启动恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
