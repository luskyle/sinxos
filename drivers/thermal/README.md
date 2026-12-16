# BCM2711 AVS thermal 传感器

`bcm2711_thermal.c` 读取 BCM2711 AVS monitor 中的只读温度状态寄存器。
寄存器位置、有效位、数据掩码及温度换算行为参考
[Linux v6.12 `bcm2711_thermal.c`](https://github.com/torvalds/linux/blob/v6.12/drivers/thermal/broadcom/bcm2711_thermal.c)；
该参考实现为 GPL-2.0+，本目录仅核对硬件行为并使用独立实现。驱动保留
Apache-2.0 许可。

`CONFIG_BCM2711_THERMAL` 默认关闭。公共接口要求调用者先验证并映射 AVS
syscon 窗口，并传入设备树 `cpu-thermal` 区域的 `coefficients`（斜率与
偏移）；`bcm2711_thermal_read()` 检查寄存器有效位、提取 10 位采样值并
使用 `int64_t` 计算毫摄氏度，无效或溢出时不修改输出。
`bcm2711_thermal_register()` 可注册只读 `/dev/thermal0`：每次读取返回
十进制毫摄氏度及换行，较短缓冲区会截断该行；读取不会启动采样、修改
传感器配置或访问 mailbox。

树莓派 4B 板级代码负责检查 `/soc/avs-monitor@7d5d2000`、父节点兼容串、
`/soc` 地址范围、`brcm,bcm2711-thermal` 节点、`#thermal-sensor-cells`
及唯一匹配 thermal zone 的 `thermal-sensors`/`coefficients`。板级
诊断 `--thermal-test` 将直接读取和 `/dev/thermal0` 结果交叉核对，并
检查合理温度范围。主机测试：`./tests/thermal/run_tests.sh`；Pi 4B 真机
RAM 诊断输出 `THERMALTEST PASS error=0 temp_mC=49660 raw=0x000106e4`
的镜像 SHA-256 为
`3ab5cd766974cff40e53e515d7da8f12a36942693fc812eb71d461ab7792f989`，
恢复原 SD 启动。只验证单次只读采样，不含热管理策略。
