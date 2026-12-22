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
恢复原 SD 启动。此前板级真机诊断只验证单次只读采样，不含热管理策略。

默认关闭的`BCM2711_THERMAL_MONITOR`在调用者驱动的单调时钟上建立有界热监控
状态机：initialize复制已校验传感器与警告/严重阈值、清除阈值、采样周期和1..16次
连续故障上限；`poll`单次只做到期采样，支持uint64时钟回绕和大间隔后重新按期调度。
警告按`warning_millidegrees`进入、降至`warning_clear_millidegrees`才退出；严重级
按`critical_millidegrees`进入、降至`critical_clear_millidegrees`才退出，再按警告
迟滞落到警告或正常。只有成功采样更新温升及级别输出，失败保留原输出、清
`sample_valid`并记录errno；连续故障达到上限锁存FAULT，后续poll不再触传感器。
`recover`仅允许从FAULT显式执行，丢弃旧温度并安排一次立即健康采样。

模型覆盖阈值/参数校验、初始化不采样、周期节流、警告/严重级进出口迟滞、跨级
跳转、瞬时故障清零计数、连续故障锁存、FAULT短接、显式恢复、状态快照、无效输出
不发布和uint64回绕。31份错误实现全部编译成功并被测试拒绝；完整thermal回归、
Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，强制ELF无未
解析符号，普通镜像无监控入口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-monitor-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-monitor-20261222-final-archive`。
尚无板级定时worker、告警通道、CPU降频/冷却执行器、长期真机温度或恢复验收，
`hardware_verified=false`。

板级`RASPI4B_THERMAL_WORKER`默认关闭，组合已验证AVS传感器、监控状态机和独立
`thermal` work queue；`raspi4b_thermal_get_sensor`只复制已经通过DTB/注册校验的
传感器描述，不再次读硬件。initialize创建队列并把`sample_ticks`转换为监控周期，
不采样；start调度延迟0的首个工作，之后每轮只做一次poll并按sample_ticks重排。
report回调在poll返回后的worker上下文收到状态快照和动作，WAIT不报告；回调内可
查询status或请求stop，worker在当前轮收尾时进入CLOSED且不再重排。

外部stop取消待执行work，重入/重复stop幂等；cancel失败或后续重排失败保留FAILED
与错误，不伪装已停止。监控FAULT令worker进入FAILED并停止调度，仅显式recover
清除监控故障后允许从CLOSED重新start；队列free失败保留对象和FAILED，成功才清
监控与worker内存。模型覆盖初始化/队列/采样/回调/取消/重排/free故障和回调内
stop等27份反向控制；完整thermal回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/
镜像/强制六API ELF通过，普通镜像无worker或监控入口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-worker-20261222c-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-worker-20261222c-final-archive`。
尚无boot自动启动、告警传输、CPU降频/外部冷却执行器或长期真机温度验收，
`hardware_verified=false`。

raspi4b_thermal_guard 在已注册AVS传感器和协作worker之上记录warning/critical/
fault转换计数、最后温度/级别/动作；初始化只绑定，不采样，start才启动周期
work。它自身不写温控硬件、不降频、不驱动冷却器；可选action回调在进入
normal/warning/critical/fault时于临界区外执行，采样失败/等待/稳态动作不触发。
回调、累计action_failures和last_action_error用于明确报告执行失败，guard仍继续
采样；guard不能把下级硬件写入失败伪装为成功，也不宣称真机监控通过。
RASPI4B_THERMAL_GUARD_BOOT 默认关闭，只在显式镜像中由board late init
initialize+start并记录错误。

默认关闭的`RASPI4B_THERMAL_FREQUENCY`提供该guard回调到CPU频率执行器的适配：
entered normal选normal档，warning选warning档，critical或传感器fault选
critical档；其余动作不触碰频率。频率写入错误原样返回，由guard记录错误并由
CPU控制器保留FAULT，后续必须显式recover_close恢复原频率。适配器不由boot
自动安装，不包含电压/功耗或冷却器控制。`test_guard.c`覆盖回调调用次数、
非转换动作忽略和错误计数；`test_thermal_frequency.c`覆盖四档映射、非转换
忽略及EUCLEAN透传。9份反向控制全部编译成功并被断言拒绝；完整thermal回归、
配置隔离和启用新Kconfig的ARM64构建通过，编入909个唯一源文件，普通镜像无
自动guard/CPU改频调用，强制API ELF无未解析符号。尚无真实升温降频、电压/
功耗或长期验收，`hardware_verified=false`。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-frequency-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-thermal-frequency-20261222-reverse`。

`raspi4b_thermal_frequency_s`进一步组合CPU频率控制器与热guard。initialize只建立
绑定；start先取得并保存CPU原频率，再启动温度worker，保证首个回调发生前
执行器已就绪；guard启动失败时回滚CPU，回滚或guard清理失败保留FAULT。
stop按guard→CPU顺序恢复，recover先停止/恢复worker，再根据CPU故障选择
recover_close或健康stop，成功才清除组合状态。适配器仍是唯一改频入口，
动作错误由CPU与guard两层分别保留。

默认关闭的`RASPI4B_THERMAL_FREQUENCY_BOOT`在显式镜像的late init中调用该
组合，固定normal=1.5GHz、warning=1GHz、critical=600MHz和原有80/75/85/80°C
阈值。若固件原频率不在600..1500MHz或guard/CPU启动失败，启动返回错误，
不伪造降频成功；boot不与guard-only启动同时启用。没有电压、风扇或外部
冷却器控制。组合测试验证CPU/guard顺序、部分启动回滚、两种FAULT恢复路径、
状态聚合及注销顺序；新增11份反向控制全部编译成功并被断言拒绝，启用BOOT的
普通ARM64镜像包含真实boardinit→policy→guard/CPU调用链，强制API ELF同样
无未解析符号，编入909个唯一源文件。仍无真机升温、降频、功耗或长期验收，
`hardware_verified=false`。
