# ARMv8 PMUv3 周期、事件与分组计数驱动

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

`armv8_pmu_group_start/read/stop` 可同时配置最多 31 个已由 `PMCEID`
确认的公共事件槽位。会话保存 PMCR、计数使能、`PMINTENSET_EL1`、
原槽位选择、每个槽位的事件类型、初值和溢出状态；`interrupt_mask` 必须是
所选槽位的子集。启动先禁止所选中断和计数、清除溢出，再设置全部槽位并
启用所选中断与计数；读取返回按硬件槽位索引的计数数组以及轮询或中断路径
观察到的溢出位图，并区分当前 `PMOVSCLR` 挂起位、累计观察位和已确认中断
次数。

`armv8_pmu_group_interrupt` 为同核中断上下文入口：它只读取并处理当前已
武装的溢出位，先写 `PMINTENCLR_EL1` 关闭整组请求，再只清除本组命中的
`PMOVSCLR_EL0` 位，累计到会话溢出位图并增加中断计数，避免干扰其他槽位。
`armv8_pmu_group_start_reload` 可给中断槽位的子集提供重装值及有限重装次数：
命中槽位在 ISR 内写回 `PMXEVCNTR`，随后按剩余次数重新允许所选中断，次数
耗尽后保留最后结果并关闭中断源。重装写或重新武装失败仍锁存 FAULT；停止
先取计数和溢出，再恢复原计数、类型、PMCR、计数/中断使能和原先挂起的溢出，
最后发布结果。

Pi 4B 的 `RASPI4B_PMU_IRQ` 把 DTB 校验出的 GIC SPI `48..51` 独占绑定到
CPU0..3，启用 GICv2 时按核设置 affinity。start 先武装 PMU 再打开 GIC，
中断返回后保留中断观察位；错误路径或非法唤醒会屏蔽 GIC 并保留 FAULT。
stop 先屏蔽 GIC 再恢复 PMU，健康 close 要求已停止并移除精确处理器，失败
时可显式 recover_close。分组支持有界自动重装和重复确认，但 ISR 不自行
决定操作系统采样策略；不提供无限重装、事件过滤器、EL0 访问授权或 OS perf
事件接口。
`armv8_pmu_native.c` 是 EL1 系统寄存器后端。Pi 4B DTB 校验、IRQ 适配和
逐核自检见 `bsp/arm64/raspi4b/src/raspi4b_pmu*.c`。QEMU 把 PMU 线接到
各核 PPI7 而非 DTB SPI，因此 QEMU 自检在确认计数实际溢出后注入相应 SPI
并输出 `gic_injected`；只有真机配置等待真实溢出中断。
