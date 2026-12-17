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
