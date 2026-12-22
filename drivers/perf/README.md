# ARMv8 PMUv3 周期与单事件计数驱动

`armv8_pmu.c` 提供显式、单次、按 CPU 绑定的周期或单事件计数会话。
初始化只保存后端和 CPU 身份，不访问系统寄存器；probe 读取
`ID_AA64DFR0_EL1.PMUVer`、`PMCR_EL0`、`PMCEID0_EL0` 和
`PMCEID1_EL0`，仅在 PMUv3 兼容版本、计数器数量和架构字段有效后
发布信息。

`armv8_pmu_cycle_start` 先保存 `PMCR_EL0`、`PMCNTENSET_EL0`、
`PMCCFILTR_EL0` 和 `PMCCNTR_EL0`，再禁用周期计数、设置 PL1/PL0
过滤、清零并启用周期计数。读取只返回本次从零开始的原始 64 位
计数；`cycle_stop` 只在完整恢复原寄存器后发布结果。任一启动写入
失败会立即尝试回滚；回滚失败则锁存 FAULT，拒绝继续测量或重复
发布，只能由 `armv8_pmu_recover_close` 在同一 CPU 上恢复。对象
绑定一个 CPU，操作必须在所属 CPU 执行。

`armv8_pmu_event_start/read/stop` 以 `PMSELR_EL0` 选择单个可编程
事件计数器，先用 `PMCEID0/1` 校验公共事件号，再保存该槽位原事件
类型、计数和 `PMOVSCLR_EL0` 状态。启动清除该槽位溢出后设置事件、
初值和计数使能；读取先取计数再取溢出状态，同时返回原始计数和该槽位溢出标志，用于轮询
或编程接近溢出的周期采样。停止恢复全部原值，包括通过 `PMOVSSET`
恢复原先挂起的溢出位；周期与事件会话互斥。失败路径与周期会话相同，
回滚不确定时保留 FAULT 等待同核显式恢复。

当前不启用溢出中断、同时运行多个事件槽位、事件过滤器、EL0 访问
授权或 OS perf 事件接口；`armv8_pmu_native.c` 是 EL1 系统寄存器后端。Pi 4B
板级 DTB 校验和逐核自检由 `bsp/arm64/raspi4b/src/raspi4b_pmu.c`
及 `raspi4b_pmu_test.c` 提供，不把寄存器测试当作 OS perf 子系统
或真机长期计数验收。
