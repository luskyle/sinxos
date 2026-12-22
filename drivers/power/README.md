# Raspberry Pi 固件电源域

`raspi_firmware_power.c` / `.h` 是 Apache-2.0 的独立实现，属性协议和
状态位语义对照 Linux v6.12 `drivers/pmdomain/bcm/raspberrypi-power.c`
（GPL-2.0）及 `include/soc/bcm2835/raspberrypi-firmware.h` 核对。

接口使用设备树电源域索引 0–22（对应固件 domain ID 1–23），通过
mailbox 标签 `0x00030030`（获取）和 `0x00038030`（设置）查询或请求
状态。状态响应为未被固件跳过的域状态值：bit0 表示上电；请求哨兵
`UINT32_MAX` 原样返回表示固件不支持该域。`set_state` 在写入后重新
查询，避免仅依赖写入响应。当前只验证了状态读取，未在真机切换电源域。

主机测试：`./tests/power/run_tests.sh`。Pi 4B `--pm-test` 真机诊断
报告全部 23 个域存在及上电掩码，不改变任何电源域状态。

raspi_firmware_power_session_* 提供显式单域生命周期：调用者须给出允许域
位图并确认域身份及消费者已静默。初始化只读取并快照，不写固件；set 在
写入前核对当前状态没有被外部改变，写入后必须重新查询得到精确请求状态，
任何错误、静默无效果或状态漂移都锁存 FAULT。restore/close 仅在健康且未
漂移时还原原状态；recover_close 显式恢复原状态并重新读取核对，不重放 set。
RASPI4B_PM_POWER_SESSION 默认关闭，只封装已初始化的 Pi 4B firmware power
provider；没有 boot 调用或默认域切换，也不能替代具体功耗与消费者验收。

Pi 4B的Unicam与DSI板级provider现已显式使用该会话：各自只允许对应的
domain12/13或17/18，停止时在时钟/视频已静止后恢复原状态，故障恢复不重放
上电请求。它们仍须经过真实板卡功耗、顺序和恢复验收。
