# BCM2711 V3D 4.2 识别与复位驱动

`bcm2711_v3d.c` 是 Raspberry Pi 4B BCM2711 V3D 4.2 的只读身份识别层。
寄存器偏移和字段含义依据 Linux `rpi-6.6.y` 的公开 V3D 头文件与驱动核对：
hub `IDENT0..3` 为 `0x08..0x14`，core0 `IDENT0..2` 为 `0x00..0x08`；
`IDENT1` 解码技术版本、修订、core/host 数及 MSO/TSY/TFU/L3C 能力，
`IDENT2` 的 bit 8 表示 MMU。实现为本项目独立编写的 Apache-2.0 代码。

`bcm2711_v3d_read_identity` 通过只读 `read32` 回调读取上述七个字，要求两个
窗口非空、对齐且不同，只接受技术版本 42、单 core 和 MMU，并拒绝全 1 的
core 身份。任一次读取失败、版本或能力不符都不发布输出；原值和解码字段
仅在全部检查通过后一次写入调用者缓冲。V3D 窗口和寄存器定义尚未得到
BCM2711 完整公开寄存器手册确认，因此该层不解释命令流、中断或 MMU 位图。

板级层使用运行时 DTB 精确校验 `/v3dbus/v3d@7ec04000`：父节点必须为活动的
`simple-bus`，经过 `/v3dbus` `ranges` 转换后的窗口必须为 hub
`0xfec00000/0x4000` 与 core0 `0xfec04000/0x4000`，`reg-names` 必须为
`"hub", "core0"`，中断必须为 GIC SPI 74（IRQ 106，高电平），clock 5 必须由
CPRMAN phandle 指向的节点提供，power domain 1 和 reset 0 必须由指定 PM
节点提供。校验不访问 MMIO 或固件，也不修改 DTB。原厂 Pi 4B DTB 将该节点
标为 `disabled`，所以默认校验返回 `-ENODEV`；只有外部提供显式启用的节点
或 overlay 后才会进入硬件探测。

`raspi4b_v3d_probe` 在探测前要求 firmware power domain 1 已开启且 firmware
clock 5 已启用，读取七个识别字后再做一次电源和时钟状态核对。状态在读取
期间发生漂移返回 `-EUCLEAN` 且不发布结果；域关闭或时钟未开返回 `-EAGAIN`，
不自动上电或开钟。`RASPI4B_V3D` 由 `board_late_initialize` 显式调用并缓存
结果；`RASPI4B_V3D_SELFTEST` 在控制台注册后以 `V3DTEST` 输出缓存的
`PASS`、原厂 disabled 节点的 `SKIP error=-19` 或其他探测错误。

V3D reset/ASB 会话默认关闭且不自动启动；当前没有 MMU 页表、GIC IRQ 处理、
作业调度、命令提交、着色器、缓存控制、渲染、显示管线或视频编解码；
不注册 `/dev/dri` 或任何图形 ABI。
`tests/gpu/run_tests.sh` 使用 ASan/UBSan 和 DTB 夹具覆盖七次读取故障、
参数与版本/能力拒绝、电源与时钟故障及漂移、资源字段逐项破坏、原厂 DTB
disabled 节点和六份源码反向控制。尚无真机 V3D 读取、reset/MMU/提交或渲染
验收，`hardware_verified=false`。

## V3D 复位与 ASB 所有权

`bcm2711_v3d_reset.c` 独立实现 BCM2711 的 V3D GRAFX 复位位和 RPiVid ASB
master/slave 控制；寄存器偏移与位定义依据 Linux `rpi-6.6.y` 的
`bcm2835-power.c` 核对。初始化要求 firmware power domain1 与 V3D clock5
已经开启，验证 `0xfe00a000 + 0x20` 的 ASB bridge ID `0x62726467`，并快照
`0xfe10010c` 的 GRAFX 寄存器与 `0xfec11008/0xfec1100c` 的 V3D 控制寄存器；
此过程只读，不写电源域或时钟。

显式 `execute` 按 slave 停止、master 停止、断言 reset、释放 reset、master
启用、slave 启用的顺序写入，ASB 写入带 `0x5a000000` password，并将 ACK
轮询限制在 1000 次。每次写入回读核对，序列前后核对电源/时钟；桥 ID、
ACK、写回读、电源或时钟任何失败都会锁存 FAULT。健康 `restore/close` 先
检测外部寄存器漂移再按安全顺序恢复初始快照；`recover_close` 是 FAULT 的
唯一退出，恢复前仍要求电源和时钟开启，不重放 reset 请求。

Pi 4B 的 `RASPI4B_V3D_RESET` 仅在显式构建配置启用时链接上述控制器；
`RASPI4B_V3D_RESET_SELFTEST`/`--v3d-reset-test` 在控制台注册后先读身份，
执行一次 reset，再读身份并逐字段比较，最后恢复原快照并输出
`V3DRESETTEST PASS/SKIP/FAIL`。原厂 disabled DTB 节点输出 SKIP 且不访问
MMIO。该层仍不修改 firmware power/clock、不建立 MMU 页表、不处理 IRQ、
不提交 GPU 作业或渲染；真机复位时序和恢复尚待显式 overlay 验收，
`hardware_verified=false`。

## V3D 设备事务

`bcm2711_v3d_device.c` 在 reset/ASB 控制器之上组合 firmware power、clock 与
V3D 身份读取，提供默认关闭的显式事务。初始化只读：记录 power domain1
与 clock5 的原始开关状态。start 按需先开启电源域，再开启原始关闭的
clock5，并在每一步后重新读取状态；随后打开并执行 reset/ASB、读取七字
身份并再次核对 power/clock。原始域和时钟已经开启时不执行额外写入。

restore/close 先通过 reset 控制器恢复 GRAFX/ASB 快照，再恢复 clock5，最后
恢复原始 firmware power 状态。健康恢复会拒绝外部电源或时钟漂移。
start/restore 任一失败锁存 FAULT，`recover_close` 会先恢复 reset/ASB，
必要时重新上电或开启时钟，再恢复 clock5 与原始域状态。该层现已覆盖
四种原始 power/clock 组合；clock 写通过 firmware `SET_CLOCK_STATE` 并做
响应与后续 GET 确认，真实时钟时序仍待真机验收。

Pi 4B 的 `RASPI4B_V3D_DEVICE` 把上述事务连接到已初始化的 firmware power
与 clock provider、`raspi4b_v3d_reset` 和只读身份探测。
`RASPI4B_V3D_DEVICE_SELFTEST`/`--v3d-session-test` 执行一次显式 start、
记录是否需要上电/开钟和读取到的身份、恢复原状态并输出
`V3DSESSIONTEST PASS/SKIP/FAIL`。原厂 disabled DTB 节点在访问 firmware 或
MMIO 前返回 `-ENODEV` 并输出 SKIP。该层仍未实现 V3D MMU、IRQ、调度、
命令提交或渲染，真机电源事务与恢复时序尚未验收，`hardware_verified=false`。

## V3D 共享 IRQ106 控制器

`bcm2711_v3d_irq.c` 独立实现 V3D 4.2 的共享 hub/core 中断路径；偏移与位定义
依据 Linux `rpi-6.6.y` 的 `v3d_regs.h`/`v3d_irq.c` 核对。拥有 core 位
`0xA7`（FRDONE/FLDONE/OUTOMEM/GMPV/CSDDONE）与 hub 位 `0x3A`（TFUC/MMU
错误），不触碰其余状态位。`start` 先独占绑定 IRQ106，再向两窗口 `MSK_SET`
全 1、`INT_CLR` 只清拥有挂起位、`MSK_CLR` 拥有位、最后启用 GIC；任一步失败
都会锁存 FAULT、关闭 GIC 并保留恢复会话。

ISR 同时读取 core/hub 状态，只清除实际观察到的拥有位并累计 `core_seen`、
`hub_seen`、`dispatches`。无拥有位的虚假中断或任一次读/写失败会关闭 GIC
并锁存 FAULT。`restore/close` 严格按关闭 GIC、屏蔽并清拥有挂起位、独占
detach 的顺序执行；`recover_close` 只重试该清理顺序，不重新启用中断。
`raise` 仅用于诊断，只允许通过 `INT_SET` 写入拥有位子集。

Pi 4B 的 `RASPI4B_V3D_IRQ` 将 hub/core 精确寄存器窗口和 IRQ106 attach/detach/
enable/disable 回调接入通用控制器。`RASPI4B_V3D_IRQ_SELFTEST`/
`--v3d-irq-test` 启动 V3D 设备事务后软件触发 core FRDONE 与 hub TFUC，等待
一次 ISR 并核对两位均被观察，再按 IRQ→设备顺序恢复并输出
`V3DIRQTEST PASS/SKIP/FAIL`。原厂 disabled DTB 在 firmware/MMIO 前 SKIP。
当前没有作业调度器，因此不把完成中断映射为渲染作业完成；真机中断时序、
失败恢复、MMU 与命令提交仍未验收，`hardware_verified=false`。

IRQ 阶段最终 ARM64 evidence ELF SHA-256 为
`09672b7f1836d4bb9aa560b7f8033c198c920dceb19e6340e7e0f63c8f9574df`，
raw 镜像为
`e6e1715e479f4b457a6083100902cb062f0738c25555060cce54c79847b2fe92`；
证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-irq-20261222-arm64`。

## V3D 单级页表 MMU

`bcm2711_v3d_mmu.c` 实现 V3D 4.2 的单一 4 MiB 页表：1,048,576 个 4 KiB PTE，
物理页号占低 28 位，bit28 valid、bit29 writeable；当前不实现 superpage。
MMU 寄存器位于 hub 窗口：从 `MMU_DEBUG_INFO` 解析 VA/PA 宽度，保存
`MMU_CTL`、`PT_PA_BASE`、`ILLEGAL_ADDR` 和 `MMUC_CONTROL` 原值，并校验页表/
scratch 物理地址位于硬件宽度允许范围内。

`start` 写入页表基址、错误处理/使能控制、非法地址 scratch、MMU 控制寄存器，
再执行 `MMU_FLUSH` 与 `TLB_CLEAR`；两处等待均限制为 1000 次并核对命令位。
`mmu_map` 要求每个目标 PTE 为空，写入并回读 valid/writeable/物理页号；
`mmu_unmap` 要求所有 PTE 有效。表更新必须先调用调用者提供的缓存同步回调，
MMU 活动时再执行 flush/TLB 清除；失败会尝试回滚并锁存 FAULT。

健康 restore 先检测 MMU 寄存器漂移，再禁用 MMU、恢复原页表基址/非法地址/
控制寄存器并复核。`recover_close` 是 FAULT 和失败恢复的显式出口。调用者
必须拥有连续 4 MiB 页表/4 KiB scratch、完成正确 DMA 映射与缓存语义，并在
恢复前停止 GPU 访问；本层不分配物理内存或实现作业地址空间策略。

`raspi4b_v3d_mmu.c` 把 MMU 核心接到精确 hub 寄存器和调用者页表指针，缓存
同步使用 `up_clean_dcache`。诊断模式在 IRQ106 所有权下使用静态 4 MiB 页表
与 4 KiB scratch，清表、映射/刷新/解除两页、核对无异常中断并恢复；原厂
disabled DTB 节点在 firmware/MMIO 或清表前返回 SKIP。仍有真机 MMU、DMA
一致性、superpage、作业调度、命令提交与渲染未验证，`hardware_verified=false`。

MMU 阶段最终 ARM64 evidence ELF SHA-256 为
`68e229ccd096b72e34fe12c1a35e35fbf4a08f1b9d8957c7a8d36851ee6a7d0d`，
raw 镜像为
`6df2c5917d8027e72c9aae6f6b7af9b251ee7bb7cd87f9c0d630036b32d571fe`；
诊断镜像含 4 MiB 静态页表，证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-mmu-20261222-arm64`。

## V3D 控制列表队列与原生诊断

`bcm2711_v3d_queue.c` 实现默认关闭、一次一个作业的 `BCM2711_V3D_QUEUE`。
提交前检查活动且无故障的 MMU/IRQ、四字节对齐且不超过 16 MiB 的控制列表、
完整映射的 256 字节 CLE readahead 尾部，以及没有未消费的拥有中断位。BIN
作业还要求可写且完整映射的 `QMA/QMS` 与可选 `qts/qts_bytes`，RENDER 作业
拒绝这些 binner 参数。列表本身只要求可读。通过检查后，BIN 按
`CT0QMA→CT0QMS→CT0QTS(enable)→CT0QBA→CT0QEA`，RENDER 按
`CT1QBA→CT1QEA` 写入精确的 core0 寄存器。

TFU 作业要求无控制列表参数，校验输入图像 `IIA`、可选 `ICA/IUA` 和输出
`IOA` 的完整可读/可写映射、宽高上界、V3D 4.2 输入/输出图块格式及 coefficient
一致性。它按 `IIA→IIS→ICA→IUA→IOA→IOS→COEF0→可选COEF1..3→ICFG|IOC`
写入并以 hub `TFUC` 完成。CSD 作业要求三个维度均有工作组、校验低 29 位 shader
地址和 4 字节对齐的 uniform 地址映射，再按 `CFG1..6→CFG0` 启动并以 core
`CSDDONE` 完成；完成后必须先成功执行 cache clean，才发布完成。

等待使用有界微秒轮询并消费全部拥有的事件：BIN 只接受 `FLDONE`，RENDER
只接受 `FRDONE`，TFU 接受 `TFUC`，CSD 接受 `CSDDONE`；`OUTOMEM` 返回
`-ENOSPC`，GMPV、MMU 错误、其他拥有事件
或 IRQ 故障返回错误。超时、等待错误和寄存器写入失败都会锁存 FAULT 并保留
busy，因为 GPU 可能仍会执行或已经接受启动写。只有外部已验证 V3D reset 后
调用 `bcm2711_v3d_queue_acknowledge_reset` 才能清除该状态；健康 close 拒绝
busy，recover_close 拒绝未确认的 busy。提交通过必须注入的 cache 回调在写
队列寄存器前失效 GPU 缓存；本层自身不编码 shader/图形命令，也不提供通用
DMA/地址空间分配。

Pi 4B 的 `RASPI4B_V3D_QUEUE` 把回调限定到 `0xfec0415c`、`0xfec04160`、
`0xfec04164`、`0xfec04168`、`0xfec0416c`、`0xfec04170`、`0xfec04174`，
并在写入后执行 DSB。`RASPI4B_V3D_QUEUE_SELFTEST`/`--v3d-queue-test` 在启用
overlay 后启动设备、IRQ106 和单级 MMU，映射一页只读控制列表，前四字节为
公开 V3D 4.2 规范确认的三个单字节 NOP 与 End of Rendering
（`01 01 01 0d`），其余页填充 NOP 并以 `up_clean_dcache` 清理后提交。等待
通过 FRDONE 完成；失败时先停 IRQ，执行已拥有的 GRAFX/ASB reset，确认队列
reset 后再走 MMU/设备显式恢复。原厂 disabled DTB 在固件、MMIO、清表或清
buffer 前返回 SKIP。

主机 ASan/UBSan 模型直接链接真实 queue、IRQ 与 MMU 驱动，覆盖参数/对齐/
范围、readahead 尾页、写权限、旧中断、BIN/RENDER 写入顺序、每个写入点失败、
完成位区分、GMPV/OUTOMEM/MMU/虚假 IRQ、超时保留 busy、reset 确认和恢复；
八份 queue 源码突变均被断言拒绝。队列阶段最终 ARM64 evidence 编入 864 个
唯一源文件，ELF/raw SHA-256 为
`a012645a7148330354445529a75644147e78a55358763381c8e616908bfc2fa2` 与
`496d7f018c13a3eb292169753b401e9de0eefa9d1797fc9e76349bd5d33ec303`；
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-queue-20261222-arm64`。
真机尚未验收，图形命令编码、缓存控制、完整作业调度器、显示与视频编解码
仍未完成，`hardware_verified=false`。

## V3D 4.2 缓存失效

`bcm2711_v3d_cache.c` 实现默认关闭的 `BCM2711_V3D_CACHE`。初始化只读取
`CTL_L2TCACTL` 并要求 `L2TFLS` 与 `TMUWCF` 均空闲，不修改缓存配置。start
仅取得软件所有权。invalidate 先以最多 1000 次读取等待旧 flush/写合并活动结束，
再写 `CTL_L2TCACTL=L2TFLS|FLM_FLUSH` 并在随后写
`CTL_SLCACTL=0x0f0f0f0f`，按 V3D 4.2 顺序失效 texture/data/uniform/instruction
slice caches。V3D 4.2 不使用旧代 L3 flush 或 L2C invalidate。硬件在异步 L2T
flush 期间阻塞后续访问，队列可继续提交。

`bcm2711_v3d_cache_clean` 是 CSD 输出可见性的回写动作：先写 `TMUWCF` 并有界
等待清零，再写 `L2TFLS|FLM_CLEAN` 并有界等待 L2T flush 完成。它不清除有效
缓存行，也不覆盖队列对 `invalidate` 的所有权与错误隔离。

任意读取、等待或写入失败锁存 FAULT。缓存失效是动作而不是配置，不存在可
恢复的旧缓存内容；健康 close 与 recover_close 会在有界等待排空已触发的
flush/写合并活动后释放所有权。缓存回调失败会使队列提交锁存 FAULT 但不置
busy，因为队列寄存器尚未写入。`raspi4b_v3d_cache.c` 将读写限制为 core0 的
`0xfec04024` 与 `0xfec04030`，写后执行 DSB，并检查 firmware domain1/clock5。

主机 ASan/UBSan 模型覆盖初始化忙状态、非法寄存器地址、启动/关闭边界、严格
L2T→slice 写序、第二次失效前排空、关闭排空、逐写失败、读取错误、1000 次
超时、恢复和中断上下文；六份 cache 源码突变均被断言拒绝。队列模型新增第九
份反向控制，确认 cache 回调错误不会被忽略。缓存阶段最终 ARM64 evidence
编入 866 个唯一源文件，ELF/raw SHA-256 为
`594bdf3fe5bda9b6f5a925d5040187f71cfb537ab28e3982c20c6aebf3fbc04d` 与
`46afe128b3b4f705f1ae19580f3d5ce199850fca5ae5757e63da217a0673930f`；
默认真机/QEMU ELF SHA-256 为
`9e59b1c1d3a0119ece05fff1d82b6dfb14fcdd0f678e036d30a019ffd14854f6` 与
`e8d42d74b5ae866ae55efc70c4bfaddf6397e044c6b9b6cf97b452a9295c51a9`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-cache-20261222-arm64`。
真机尚未验收缓存 flush、异步阻塞、FRDONE 或恢复行为，
`hardware_verified=false`。

## V3D 4.2 TFU/CSD 队列与缓存回写

queue 枚举现覆盖 BIN、RENDER、TFU 与 CSD 四种引擎作业，仍一次只允许一个
未完成作业。TFU/CSD 描述符由调用者给出，驱动不做 shader 编译或通用 VA 分配，
但会拒绝越界、错误格式、空工作组、未对齐地址和未映射 buffer。TFU 与 CSD
仍先执行 L2T/slice cache invalidate；CSD 在 `CSDDONE` 后必须成功完成 TMU
write-combiner/L2T clean，否则队列保留 `busy+FAULT` 并要求外部 reset 确认。

Pi 4B 队列原生写白名单扩展到 core0 TFU `0x408..0x430` 与 CSD `0x904..0x91c`，
并接入同一 cache clean 回调。主机模型新增 TFU 图块/地址/coefficient 校验、
精确写序和 `TFUC`，CSD 工作组/shader/uniform 校验、`CFG1..6→CFG0`、
`CSDDONE` 后回写及 clean 失败恢复；cache 模型新增 TMUWCF→L2T clean、逐写失败
和超时。累计九份 cache、十三份 queue 源码突变全部被拒绝。

本阶段最终 ARM64 evidence 编入 866 个唯一源文件，ELF/raw SHA-256 为
`4fafe14200522cb04901875a7ccc3fea4c549320612ecf683924fa8248051ad0` 与
`8879cf09eb8a327e3cd152e388b8bd657dcc89b66fb423bbf4fc5047541a8a91`；
默认真机/QEMU ELF SHA-256 为
`7e6edeff8ceb4f24c526f4dcfdaa3bffde5fa041a6b4888d181687d1c3ed2b08` 与
`5527492c58bd92d65c1ff42edb6ead006d1120a9a1ee55021605060b4aca4297`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-20261222-arm64`。
真机尚未验收 TFU 拷贝、CSD shader、缓存回写或 TFUC/CSDDONE，
`hardware_verified=false`。

## V3D TFU/CSD 可执行诊断

`--v3d-queue-test` 在完成 render NOP 控制列表后继续执行两个引擎作业：

1. TFU 将一页静态 buffer 中的 4×4、32 位 R32F raster 输入拷贝到另一个
   可写页的 lineartile 输出。4×4 R32F 的每个 utile 本身为 16 个连续 32
   位像素，因此输出可按线性 16 字核对；CPU 提交前 clean 输入和输出缓存，
   等待 `TFUC` 后 invalidate 输出缓存并逐字比较有限浮点位型。
2. CSD 使用单个 V3D 4.2 QPU `NOP ; NOP ; THRSW` 指令，配置一个 1×1×1
   工作组、单线程、单 segment、propagate-NaN，shader 位于 8 字节对齐的
   只读页偏移，uniform 指针指向已映射页。等待 `CSDDONE` 后由队列执行
   cache clean，验证计算引擎启动、完成和脏缓存回写路径。QPU 编码依据
   Mesa 公开的 V3D 4.2 qpu_pack：add/mul NOP、mul-B mux4 和 signal 1。

`V3DQUEUETEST` 输出新增 `cache=<invalidate>/<clean> tfu=<verified>/<words>
csd=<verified>`。任一作业失败仍按停 IRQ → reset → 队列确认 → MMU/cache/
设备恢复执行；输出比对失败不回放作业，只返回 `-EUCLEAN` 并恢复健康状态。

本阶段最终 ARM64 evidence 编入 866 个唯一源文件，ELF/raw SHA-256 为
`c18cc1e48762507790e85cb36bfe90acf8ff8faea946e0c2c2552acd3b068d6c` 与
`13f3be6ce83e9ba3ccf2e8b511d8ee4115bceecaa167fe828c64a1bbfad8ceef`；
默认真机/QEMU ELF SHA-256 为
`746d3eb9b4a3b4e07dbc6191282cadb7f423055434d05f9e6c14627376cefc2e` 与
`4e2e5981677e2edd6770198b7cbb545e2c916a8009c01ce55d6d387c9dc37d70`。
三个 ELF 的 `nm -u` 均为空，默认/QEMU 镜像无 V3D 符号或 `V3DQUEUETEST`
字符串。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-v3d-tfu-csd-diag-20261222-arm64`。
尚无真机运行结果；TFU 拷贝校验与 CSD no-op 只说明引擎执行通道已完成构建，
不代表 shader 编译器、图形 ABI 或媒体编解码已支持，`hardware_verified=false`。

## BCM2835/BCM2711 DSI视频控制器核心

`bcm2711_dsi.c/.h`以固定Linux v6.6 `drivers/gpu/drm/vc4/vc4_dsi.c`
（SHA-256 `00bbfdd8899a7667789415d597b40ebccd05d972a11eedada8f92079f920c4e8`）
的DSI0/DSI1寄存器布局、字段位宽和D-PHY时序关系为参考独立实现；本项目未复制
或链接上游GPL源码。默认关闭的`BCM2711_DSI`只接收注入MMIO/barrier/delay，
不取得GPIO、电源、CPRMAN时钟或面板，不设boot入口。

initialize无MMIO，验证DSI0/1、1..4数据lane及RGB565/RGB666 packed/RGB666/
RGB888与lane能否形成精确整数divider。identify只读variant对应的ID寄存器，
接受0x00647369并拒绝全1及错误ID。start在首次写入前完整计算CLT0..2和
DLT3..7，所有字段范围先于MMIO检查；按参考顺序执行软复位/FIFO清除、AFE校准
与复位、lane/escape/高速时序、PHY时钟连续性、timeout、DISP1、port enable、
AFE释放和DISP0视频模式。持续寄存器每次写后barrier并读回精确核对；软复位和
W1C STAT写只检查总线可读。1ms AFE延迟由调用者注入，positive返回归一为EIO。

任何写/回读失败在第一次MMIO前已置active，因此保留FAULT并要求recover_close
执行DISP0 disable→port disable→PHY lane disable的只进不退清理；清理失败保留
FAULT供后续重试，绝不重放mode程序。健康stop执行同样安全顺序，之后调用者才可
释放三路时钟与power。该核心仍无板级资源绑定、TE、背光、面板
供电、HVS/pixelvalve或KMS接口，不能宣称物理DSI显示支持。

控制器现增加`bcm2711_dsi_dcs_write/read`：0字节参数使用DCS short write0，1
字节使用short write1，2..1023字节参数使用long write0x39，并按参考硬件将长
payload拆为命令FIFO（最多16字节）与字宽pixel FIFO（最多256字）；明确拒绝
超过1024字节的payload。channel进入MIPI DI的6..7位，low_power控制LP模式。
发送前清对应`INT_STAT`并安装variant错误/完成掩码，随后在1秒有界轮询中检查
错误、HSTX超时及DSI0 CMDC完成或DSI1 TXPKT1完成。

DCS read0x14只接受1或2字节短响应，并核对VD/DT、ECC/CRC/DET/截断错误及
variant RX头；long响应或不匹配头返回ENXIO且不发布部分输出。成功路径清除
观察状态并恢复always-error中断掩码。任何send/poll/response错误执行TX disable、
1us等待、FIFO reset、TXPKT清空、INT_EN/STAT恢复；清理失败保留FAULT，成功
则保留原传输错误且不破坏当前视频输出。测试覆盖两种variant、短/长写、LP、
1/2字节读、错误中断、错误响应、FIFO复用和清理；真实面板命令仍待板级provider。

Pi 4B侧新增默认关闭的`RASPI4B_DSI_NATIVE`，只接纳已由运行时解析器确认的活动DSI0/1，精确核对基址、窗口、IRQ132/140、PLLD-DSI clock34/35、escape47/48、pixel49/50及power domain17/18，再用白名单get/put回调绑定通用DSI核心。初始化无MMIO；ID寄存器只读，DSI1的ID位于DT reg长度0x8c的紧邻后一字，仅对该只读访问放行，其余越界写入仍拒绝。尚无串接CPRMAN、PM、GPIO或panel的完整板级事务。

板级`raspi4b_dsi.c`现以默认关闭的`RASPI4B_DSI`把上述组件组成显式会话：
start先核对PHY/escape范围，再快照并开启电源域、取得三路CPRMAN时钟、识别
控制器；视频端口只在调用者显式请求时使用实测PHY速率启动。stop先停视频、
再还三钟、最后还电源；任何部分失败保留所有权与FAULT，recover_close只继续
清理，不重放上电/取钟/视频编程。DCS封装只允许在活动视频上转发，核心FAULT
同步为会话FAULT。该阶段仍无面板复位/供电/背光、真实panel命令与响应、TE、
DSI IRQ、HVS/PixelValve/KMS或真机显示验收。

## BCM2711 DSI面板时序会话

默认关闭的`BCM2711_DSI_PANEL`提供`bcm2711_dsi_panel_*`显式面板会话。它不
选择面板型号或命令值，完全接收调用者提供的DCS初始化/关闭表以及注入的
reset、supply、backlight与delay回调；因此不会凭猜测驱动板外GPIO。initialize
不触硬件，限制每表最多128条命令、单条与复位/供电延迟范围以及整个启停组合
最多10秒延迟，并拒绝无参数存储、超长DCS payload和缺失回调却配置延迟。

start依次开启supply、等待稳定、断言并释放reset、执行init表并按其要求延时、
最后开启backlight；任一失败都保留FAULT和已经触及的侧带阶段，供只向前清理。
stop依次关闭backlight、发送调用者提供的off表、断言reset并移除supply；健康
stop后对象可重新start。recover_close仅关闭可能已开的背光、断言reset、断电并
清空对象，不重放off/init命令或重新上电。调用者必须保持DSI视频端口活动直到
off表完成，并于该层之后停止DSI。尚无panel模型、DTB侧带GPIO/regulator绑定、
TE、真实命令响应或像素验收。

## BCM2711 DSI错误中断所有权

默认关闭的`BCM2711_DSI_IRQ`把固定Linux v6.6 `vc4_dsi.c`中的错误集合接到
注入的独占GIC回调：DSI0为`INTERRUPTS_ALWAYS_ENABLED | FIFO_ERR` =
`0x020007f8`，DSI1为`0x00403fc0`；超时子集分别为`0x780`与`0x3c00`。
initialize只校验控制器、IRQ和GIC回调，不访问硬件。start绑定handler后先屏蔽
GIC，保存INT_EN，写0并读回，核销自身拥有的陈旧状态，再启用精确错误掩码并
读回，最后才开放GIC。

armed期间控制器持有`interrupt_owner`，DCS收发、start、stop、uninitialize和
recover_close均返回EBUSY，避免轮询传输与中断handler争用INT_EN/INT_STAT。
ISR只读INT_STAT、W1C并复查实际出现的自有位，记录pending/observed后立即屏蔽
GIC并置FAULT；读/写/清除失败也隔离控制器，可由短notify回调排队任务上下文，
ISR本身不停止显示或归还时钟电源。健康stop核对INT_EN未漂移、确认无未处理
错误后恢复原INT_EN并解绑；发现漂移或错误时保留所有权要求显式恢复。
recover_close只屏蔽、清自有错误、解绑并释放owner，不恢复不确定掩码；之后
由DSI provider的recover_close停止视频并释放时钟/电源。需要off DCS命令的
面板必须先停IRQ，再发命令，最后停视频。

## BCM2711 HVS5 单平面扫描核心

默认关闭的`BCM2711_HVS`独立实现HVS5单通道扫描输出。寄存器与显示列表
契约固定到Linux v6.6：`vc4_regs.h`
`71b14246597584ad511d06ad1c7bd354e9885653fb24e8fb3aeadcb2721e1664`、
`vc4_hvs.c` `d4ef379cf731fcc25ad3c3b1f3ea48d296a29bb1e316754e5111d1aac732c5c7`、
`vc4_plane.c` `488a927e50b3735848cceaef0ad14398776d02dd4337d172efde758e4352e070`、
`vc4_crtc.c` `8b35f07158b35e41ba9d27d47b7c64fdf864d6159824c45721fa94f0165f87a2`。
本项目按这些定义独立实现，没有复制或链接上游GPL代码。

initialize只绑定注入的read32/write32/barrier回调和0..2之一通道，调用者显式
提供位于保留bootloader DList之后、能容纳8个平面字和1个终止字的槽位；
初始化不访问MMIO。调用者还须串行化HVS使用并保证槽位不重叠。核心只支持
全屏、线性、无缩放、单平面XRGB8888或ARGB8888：宽1..4096（对应固定HVS5
COB每行4096像素分配），高1..8191，stride须按4字节对齐且足以容纳一行并
不超过16位pitch，DMA基址按4字节对齐，末字节不得越过32位DMA空间。

start先读三个通道的控制/状态并要求全部禁用，再保存`DISPCTRL`、`DISPECTRL`、
三份COB基址、目标通道CTRL/BKGND/DLIST。之后依次清除DSP2 mux、写HVS5固定
COB分区、启用全局HVS并关闭中断/设置panic模式，写9字DList：HVS5控制字、
POS0、CTL2、POS2、context、像素指针、指针context、pitch和END。ARGB8888
使用预乘像素alpha流水线并请求黑色背景填充；XRGB8888使用固定不透明alpha。
最后写目标通道清零、复位、尺寸、背景、DList槽位，再把通道`ENABLE`作为
最后一次持久写入。每次持久写入均barrier并精确回读，复位命令只作为自清除
命令执行；任一步失败在首次写入前已置active并锁存FAULT。

页翻转采用显式的prepare/commit/complete/abort生命周期。pipeline在关中断区间
内提交`DISPLIST`、丢弃旧pending并记录事件服务计数，只有随后真正清除并记录
新的`VFP_START`才读取`DISPLACT`确认；共享IRQ142上没有本端口事件的服务不增加
计数。prepare只把完整9字
DList写到与活动槽位非重叠的调用者保留槽位，并要求framebuffer尺寸、格式、
stride与当前扫描相同；它不改变`DISPLIST`、`DISPLACT`或当前framebuffer。
commit验证`DISPLIST`仍指向旧列表后只写一次目标槽位；写入开始后的错误保留
pending/committed，使abort不能提前放回旧扫描内存。complete只在读取
`DISPLACT`等于目标槽位时原子提交新framebuffer与槽位并增加翻转序号；
不匹配返回`-EAGAIN`且保留pending状态。commit前可abort；commit后只能由
complete或安全recover_close解除所有权。

健康stop先发通道复位并禁用，确认模式为disabled且FIFO为空，再恢复通道
背景/DList、全局mux、三份COB、原通道控制和原全局控制。recover_close只执行
禁用→确认清空→按快照还原的正向清理，不重新启用或重放扫描。该核心没有
板级资源绑定、clock/power、HVS中断、PixelValve时序、KMS接口或boot调用，
不能据此宣称物理显示支持。

`tests/video/test_hvs.c`覆盖两种格式的逐字DList和寄存器结果、禁用通道预检、
reset/背景/DList/enable-last顺序、健康还原、预检读失败、编程写失败、回读
腐蚀、停止写失败、恢复重试，以及两帧页翻转、槽位重叠/几何变更拒绝、提交
失败、确认前读取失败和提交后禁止abort；18份源码反向控制全部被拒绝。完整video回归、
`--hvs` Clean ARM64构建845步、强制6 API ELF零未解析和默认/普通镜像隔离
均已验证。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hvs-core-20261223-arm64`；
尚无真机执行或物理像素验收，`hardware_verified=false`，全部20类硬件目标仍
未完成。

核心另外公开只读的`bcm2711_hvs_validate_framebuffer`，使板级层能在取得
时钟或写MMIO前完成同一套格式、范围、对齐、stride和32位地址跨度检查。

## Raspberry Pi 4B HDMI 页翻转缓冲

默认关闭的`RASPI4B_HDMI_DISPLAY`使用独立的换页缓冲对象管理首尾两块surface：
前缓冲仍由firmware framebuffer session及`/dev/fb0`持有，后缓冲通过可注入的
板级分配器申请，板级实现使用`kmm_memalign`、identity映射、`0xc0000000` DMA别名
和`up_clean_dcache`，并校验Pi 4B RAM窗口、32位地址上限、前后区间不重叠以及
相同尺寸、pitch、pixel order和alpha mode。准备阶段刷新整块后缓冲并让pipeline
写入非重叠DList；提交阶段在关中断区间内写`DISPLIST`、丢弃旧`VFP_START`并记录
服务计数；确认阶段要求新服务后`DISPLACT`等于目标槽位才交换前后缓冲所有权。
完成后内部缓冲对保持resident，只有调用方已停止或恢复pipeline后才会释放私有
后缓冲。`hdmi flip prepare|commit|poll`与`hdmi abort`只提供显式入口，`/dev/fb0`
仍绑定原始front surface，后缓冲不对该节点暴露；尚无真实VSync锁相、显示节点
双缓冲、KMS/OS接口、热插拔或物理像素验收，`hardware_verified=false`。

## BCM2711 VEC 复合视频编码核心

默认关闭的`BCM2711_VEC`独立实现BCM2711复合视频编码器。寄存器、八种TV
模式和DAC参数固定到Linux v6.6 `vc4_vec.c`
`0b03aa30ed8480b12e96b9d4ad9cecabe74ec3d09f1927203d0e17f1654afc08`与
`vc4_regs.h`
`71b14246597584ad511d06ad1c7bd354e9885653fb24e8fb3aeadcb2721e1664`；
本项目按这些定义独立实现，没有复制或链接上游GPL代码。

initialize只绑定调用者注入的read32/write32/barrier回调及非空对齐窗口，
初始化不访问MMIO；调用者仍拥有clock 15、power domain 7和输出路由。核心
接受NTSC、NTSC-443、NTSC-J、PAL、PAL-60、PAL-M、PAL-N和SECAM八种模式，
要求模式对应858或864行、有效行宽为4的倍数，并按上游限制垂直有效区、同步
宽度及尾部消隐。

start先读并保存全部将被修改的十四个寄存器，要求原`VEC_CFG.VEC_EN`和
`VEC_CFG.ENABLE`均关闭；随后写WSE/soft reset、关闭WSE、写公共钳位和色副载波
相位、按是否隔行设置`CONFIG2.PROG_SCAN`、写BCM2711 DAC配置
`0x61800000`和八种模式的`CONFIG0/1`。NTSC-443与PAL-60写定制子载波
`0x2a098acb`，SECAM写`0x29c71c72`；其余模式不触碰两个子载波分数字。DAC
上电后最后写`VEC_CFG.VEC_EN`。每次持久写入均barrier并精确回读，任何忙碌、
总线全1、读写、回读或时序错误都会在首次写入前或故障点隔离控制器。

健康stop写`VEC_CFG=0`、将DAC的VCD/bias/DAC/LDO四路全部下电并回读，再按
快照恢复原寄存器；未写入的`DAC_TEST`不会被恢复流程触碰。编程或停止失败会
保留active/FAULT，recover_close只执行安全下电和快照恢复，不重新启用输出。
该层没有Pi 4B DTB资源校验、firmware时钟/电源事务、VEC中断、PV3/HVS组合、
显示模式选择或boot入口，不能作为复合视频真机输出已支持的证据。

`tests/video/test_vec.c`逐字核对八种模式的普通/隔行组合、FREQ写入位置、
BCM2711 DAC值、写入顺序、健康还原、忙碌/all-ones、每次快照读失败、每个启动
与停止写失败点、回读腐蚀、中断上下文拒绝和仅向前恢复；9份源码反向控制全部
被拒绝。完整video回归、Clean `--vec` ARM64构建845步、强制7 API ELF零未解析
以及默认/普通镜像隔离通过。证据归档于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bcm2711-vec-core-20261223-arm64`；
尚无真机时钟、DAC波形或复合显示验收，`hardware_verified=false`，全部20类硬件
目标仍未完成。

## BCM2711 DSI PixelValve 时序核心

默认关闭的`BCM2711_PIXELVALVE`按固定Linux v6.6 `vc4_regs.h`与`vc4_crtc.c`
独立实现PV0/DSI0和PV1/DSI1的非隔行时序。PV0/PV1均为1 pixel/clock、64字节
FIFO；PV0只选择DSI0、24bpp格式字段0，PV1选择DSI1、`DSIV_24`格式字段4。
控件使用DSI clock选择、FIFO满阈值`64-3*6=46`、BCM2711 `MUX_CFG`
`NO_SWAP`，并支持普通或双时钟下精确换算的水平消隐与`HACT_ACT`。

initialize无MMIO；start先验证字段顺序、1..65535范围和双时钟乘法上界，
读取并保存CONTROL、V_CONTROL、VSYNCD_EVEN、HORZ/VERT、HACT_ACT与MUX_CFG。
只有CONTROL.EN和V_CONTROL.VIDEN原本均关闭才可接管。随后清除FIFO、写全部
持久字段并逐写回读，最后写PV `CONTROL.EN`，再写`V_CONTROL.VIDEN`。健康stop
先清VIDEN并读回，按要求等待20ms避免BCM2711 FIFO残留像素，再清EN/FIFO并
还原快照。任一步失败保留active/FAULT，recover_close只重试VIDEN disable、
20ms、复位和还原，不重新启用或重放时序。该核心没有板级窗口映射、clock/
IRQ、隔行/HDMI/VEC、HVS组合或boot调用。

`tests/video/test_pixelvalve.c`覆盖两variant、普通/双时钟精确字段、FIFO/
时钟/格式/mux、enable-last顺序、20ms顺序、快照还原、占用/范围溢出/写失败/回读
腐蚀/延迟故障和分段恢复；9份源码反向控制全部被拒绝。完整video回归、
Clean `--hvs` ARM64 858步、强制21 API ELF和默认/普通镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pixelvalve-20261223-arm64`，
尚无真机时钟或像素验收，`hardware_verified=false`。

HVS输出路由后续：核心配置现明确区分BCM2711的五个PixelValve输出。Output 0/1
仅接受channel 0/1且直接连接；Output 3/4/5可从0..2选择通道，分别写
`DISPCTRL.DSP3_MUX`、`DISPEOLN.DSP4_MUX`和`DISPDITHER.DSP5_MUX`。start把
未使用的高级输出设为disabled值3，stop恢复所有mux/EOLN/DITHER快照。路由
非法或固定输出搭错通道在initialize拒绝；相关HVS源码反向控制累计14份。
输出3/4/5的mux/restore模型、整份video回归和Clean ARM64构建通过，仍未
真机验收，`hardware_verified=false`。

## PixelValve 时序事件与共享 IRQ 路由

默认关闭的`BCM2711_PIXELVALVE_EVENTS`绑定十种上游时序事件之一或子集。
arm前要求PixelValve活动且`INTEN`没有未拥有使能位，保存原值、关闭自有源、
只清实际挂起的自有W1C位并确认清除，然后启用精确掩码并回读。ISR service只
清实际观察到的自有位，并把事件放入pending供任务上下文take；读/写/清除错误
锁存FAULT。健康disarm要求硬件无自有pending、INTEN无漂移并还原原掩码；
recover只清自有INTEN/W1C，不恢复不确定旧使能。该层不拥有GIC或时钟。

默认关闭的`BCM2711_PIXELVALVE_IRQ`把PV0映射IRQ141、PV1映射142、PV2映射133、
PV3映射138、PV4映射142。PV1/PV4共享一个独占GIC142 handler，enable前要求
整条线的端口集合全部active或由调用者显式断言quiet；ISR只service活动owner，
无事件和MMIO故障会屏蔽该线并置FAULT。最后一个port detach时卸载handler。
7份事件和6份共享路由反向控制均被拒绝。尚无真机GIC、时序波形或page-flip。

## 全五路 BCM2711 PixelValve profile

PixelValve核心现已覆盖固定v6.6表中的全部Pi 4B输出：PV0/DSI0与PV1/DSI1
保持1ppc、FIFO64、DSI时钟选择，其中PV1使用`DSIV_24`格式；PV2/HDMI0使用
2ppc、FIFO256、时钟选择1和FIFO满阈值238；PV4/HDMI1使用2ppc、FIFO64、
时钟选择1，并采用上游特殊FIFO阈值32；PV3/VEC使用1ppc、FIFO64和时钟
选择2。HDMI显式双时钟配置被拒绝，DSI/VEC按上游`DBLCLK && !HDMI`编码
pixel repetition。

时序解析现支持隔行：奇数/偶数场寄存器分别保存，按上游公式计算
`field_delay=htotal*rep/(2*ppc)`；VEC在htotal=858时采用NTSC odd-field-first，
其他隔行模式先输出偶数场并写延迟。所有场值均做16位边界检查，奇数场延迟
限制在17位字段；start快照并校验新增的`VERTA_EVEN/VERTB_EVEN`，stop恢复。
测试覆盖HDMI0/HDMI1/VEC普通、双时钟和隔行精确值；PixelValve源码反向
控制由9份增至12份并全部拒绝。Clean `--dsi-pipeline` 894步、强制65 API ELF及默认/
普通镜像隔离通过，尚无HDMI/VEC encoder或真机像素，`hardware_verified=false`。

## Pi 4B VEC 运行时绑定

默认关闭的`RASPI4B_VEC`现把VEC核心绑定到Pi 4B运行时资源、firmware clock 15
显式rate session和power domain 7会话。start只读取得已声明limits，以当前
configured rate与固定108MHz目标建立有界范围并独占clock 15，随后按电源开启、
设置并确认108MHz、开启时钟、最后启用VEC的顺序执行；stop逆序恢复VEC、原
频率/启停状态和原电源状态。故障保留所有权，recover_close仅向前清理并支持
时钟或电源恢复重试。原生MMIO只允许修改VEC核心使用的寄存器，显式拒绝
`DAC_TEST`及其余窗口。

当前没有VEC中断、PV3/HVS链路组合、模式策略、输出电气测量或真机验收；
`--vec`仅构建显式会话，不产生boot调用。完整video回归、Clean ARM64 863步、
强制14 API ELF和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bcm2711-vec-session-20261223-arm64`。
`hardware_verified=false`，全部20类硬件目标仍未完成。

## HVS5、PV3与VEC复合输出组合

默认关闭的`RASPI4B_VEC_PIPELINE`固定连接BCM2711复合视频路径：HVS output1/
channel1供数据、PV3/VEC生成时序、firmware clock15供108MHz时钟、power domain7
供编码器与DAC电源。start先验证HVS framebuffer、VEC模式和转换后的PV3时序，
再按HVS start→VEC prepare（仅上电和时钟，不开启DAC）→PV3 start→VEC enable
的顺序执行，使DAC与encoder在PV3已有有效时序后才使能。stop按VEC disable→
PV3 stop→HVS stop→VEC clock/power release逆序完成；故障恢复先尝试关闭VEC
输出，再清理PV3和HVS，最后归还VEC时钟/电源，失败阶段可在下一次恢复继续。

surface入口在启动任何硬件前flush完整DMA映射，当前只接纳BGR字节序；ignored
alpha映射HVS XRGB8888，enabled alpha映射ARGB8888，RGB和reversed alpha明确
拒绝。组合反向控制累计11份、完整video回归、Clean `--vec-pipeline` ARM64
872步及强制25 API ELF零未解析通过；默认与普通显式镜像均无自动入口。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-20261223-arm64`。
当前仍无PV3 IRQ/VSync、模式选择、KMS、物理复合波形或真机验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

## 复合管线的 PV3 VSync 所有权

`RASPI4B_VEC_PIPELINE`现可显式arm `BCM2711_PIXELVALVE_EVENT_VFP_START`与
PV3独占GIC IRQ138。arm前要求HVS、PV3和VEC整条链路活动，事件核心保存INTEN
并启用W1C精确事件，Pi 4B绑定安装独占GIC handler后才开放中断；take消费
task上下文事件，存在未取事件时disarm返回EBUSY。健康stop先禁GIC、核销并
恢复INTEN、detach handler，再关闭VEC/PV3/HVS；故障恢复先屏蔽并解除VSync
所有权，然后按输出到电源的依赖顺序清理。

组合管线反向控制累计18份、完整video回归、Clean `--vec-pipeline` ARM64
875步及强制28 API ELF零未解析通过；默认和普通显式镜像无自动入口。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-vec-pipeline-irq-20261223-arm64`。
尚无真实GIC138/时序波形、page flip、HPD/模式策略、KMS或真机复合输出验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

## BCM2711 HDMI 只读观察核心

默认关闭的`BCM2711_HDMI`绑定调用者提供的十组HDMI0/1窗口，不经由核心执行任何
MMIO写入。observe读取HDMI窗口`HDMI_CORE_REV`(+0x000)和`HDMI_HOTPLUG`(+0x1a8)，
拒绝负返回值、正错误码及全1总线值；只有两个读取均成功后才原子发布原始修订、
原始hotplug和由上游定义bit0得到的connected状态。核心不执行DVP reset，不开启
时钟，也不访问PHY、L2 IRQ、DDC、CEC、音频或PixelValve。4份源码反向控制全部
拒绝，完整video回归、Clean `--hdmi-core` ARM64 845步、强制3 API ELF零未解析和
默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-core-20261223-arm64`。
尚无真机HPD/修订读取，`hardware_verified=false`，全部20类硬件目标仍未完成。

## Pi 4B HDMI 显式时钟观察

默认关闭的`RASPI4B_HDMI_OBSERVE`把十窗口资源与`BCM2711_HDMI`绑定到firmware
HSM clock13显式会话。每次observe先申请并开启clock13、读取配置频率并要求非零，
随后只读CORE_REV/HOTPLUG，最后恢复并释放原时钟状态；零频率不会触碰MMIO。时钟
恢复失败保留所有权进入FAULT，recover_close只恢复原状态。6份板级源码反向控制
全部拒绝，完整video回归、Clean `--hdmi-observe` ARM64 857步及强制9 API ELF
零未解析通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-observe-20261223-arm64`。
尚无DVP reset、clock14/27MHz、PHY、L2 IRQ、DDC或真机读取，`hardware_verified=false`。

## BCM2711 HDMI 安全停流

`BCM2711_HDMI`新增受控reset：按v6.6 `vc5_hdmi_reset`写`HD`窗口`HDMI_DVP_CTL=0`，
再置`DVP`窗口`HDMI_CLOCK_STOP.PIXEL`；两次持久写均barrier并回读，失败锁存
FAULT，recover_close只重复这项幂等安全序列。缺少写回调时返回ENOTSUP且不锁存。
`RASPI4B_HDMI_OBSERVE`继续以clock13会话保护reset，核心失败时保留clock所有权，
恢复必须先完成DVP安全停流再归还时钟。7份核心与会话反向控制全部拒绝，完整
video回归、Clean `--hdmi-observe` ARM64 857步和强制12 API ELF零未解析通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-dvp-stop-20261223-arm64`。
尚无外部reset provider、clock14、PHY、L2 IRQ/DDC或真机输出，`hardware_verified=false`。

HDMI HSM/BVB时钟阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_CLOCKS`及
`BCM2711_HDMI`时钟规划。规划按HDMI0/1最大像素时钟、120MHz HSM下限和
148.5/297MHz BVB阈值生成目标；双时钟会话先校验firmware clock 13/14上限，
以原配置频率和精确目标建立范围、取得并设置两个session，再开启时钟。stop与
recover_close按BVB、HSM逆序校验或忽略外部漂移、停止、恢复原频率和原启停状态
并release；任一失败保留所有权供恢复重试。6份源码反向控制、完整video回归、
Clean `--hdmi-clocks` ARM64 856步、强制11 API ELF零未解析和默认镜像隔离通过；
证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-clocks-20261223-arm64`。
尚无DVP shared clock gate/reset所有权、clock27、PHY、L2 IRQ、HPD/DDC/EDID、
音频、PixelValve/HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部
20类硬件目标仍未完成。

HDMI DVP共享门控阶段（2026-12-23）：新增默认关闭的`BCM2711_DVP`和
`RASPI4B_HDMI_DVP`，共享0xfef00000的MISC_CONFIG寄存器，为HDMI0/1提供独立
active-low gate租约。start/stop通过RMW、barrier和回读确认位状态，失败保留租约
和FAULT，recover只恢复自己的位并拒绝其他位漂移；release要求门位已恢复。固定
v6.6 reset-simple没有reset_us，reset明确返回ENOTSUP而不伪造脉冲成功。12份
核心/BSP测试、6份反向控制、完整video回归、Clean `--hdmi-dvp` ARM64 846步、
强制17 API ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-dvp-20261223-arm64`。
尚无真实外设DVP reset脉冲、clock27、PHY、L2 IRQ、HPD/DDC/EDID、音频、
PixelValve/HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件
目标仍未完成。

HDMI L2边界阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_L2`与
`RASPI4B_HDMI_L2`。核心只接管同一`0xfef00100/0x30` edge-L2中尚未屏蔽的
HDMI0六线或HDMI1六线，mask/clear分别使用write-one寄存器，只修改本端口位并
做barrier/回读；外部mask漂移或清除未屏蔽线时锁存FAULT并保留租约。板级会话
从已校验的HDMI资源取得共享窗口与线列表，不触碰其他26条L2线。6份反向控制、
完整video回归、Clean `--hdmi-l2` ARM64 847步、强制20 API ELF零未解析及
默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-20261223-arm64`。
尚无GIC父中断attach/enable、HPD事件策略、PHY、DDC/EDID、音频、PixelValve/
HVS组合、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI L2 GIC父中断阶段（2026-12-23）：`BCM2711_HDMI_L2`新增共享GIC128父中断
owner，仅在L2全32线屏蔽时attach；enable要求存在已解屏蔽的拥有租约和有效分发器，
ISR只清除并分发本模块拥有的pending线。父中断开启时拒绝修改子mask；attach、
detach、mask漂移或ISR分发失败会保留父/子所有权，`parent_recover_close`按关闭
父源、恢复mask/clear、释放租约、detach顺序清理。6份父中断源码反向控制、完整
video回归、Clean `--hdmi-l2` ARM64 847步、强制32符号ELF零未解析及默认镜像
隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-parent-20261223-arm64`。
尚无HPD GPIO/DDC事务、EDID模式策略、PHY、音频、PixelValve/HVS组合、KMS或
真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI HPD事件阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_HPD`与
`RASPI4B_HDMI_HPD`，只暴露L2的HDMI0/1 HPD两条子线。ISR只锁存
connected/removed事件，线程上下文通过clock13保护的HDMI观测读取hotplug并发布
连接状态；观测失败保留pending和旧状态并锁存fault，恢复/close按显式顺序清理。
6份反向控制、完整video回归、Clean `--hdmi-hpd` ARM64 861步、强制14符号ELF
零未解析和默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-hpd-20261223-arm64`。
尚无实际HPD GPIO/DDC事务、EDID模式策略、PHY、音频、PixelValve/HVS组合、KMS
或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI VC5时序规划阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_TIMING`，
按Linux v6.6 `vc5_hdmi_set_timings`计算HDMI0/HDMI1的HORZA/HORZB、
VERTA0/1、VERTB0/1、MISC_CONTROL、VID_CTL和调度器位。规划器严格校验时序
顺序和每个VC5字段的实际位宽，支持双像素重复、隔行奇偶场VBP和同步极性，
任何越界均在发布前拒绝。6份源码反向控制、完整video回归、Clean
`--hdmi-timing` ARM64 845步、强制1 API ELF零未解析和默认镜像隔离通过；
证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-timing-20261223-arm64`。
尚无HDMI寄存器写入、PHY、调度器激活、PixelValve/HVS组合、DDC/EDID模式选择、
音频、KMS或真机显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI时序写入会话阶段（2026-12-23）：`BCM2711_HDMI_TIMING`新增寄存器会话，在
clock13所有权下快照HD窗口的scheduler/HORZ/VERT/MISC八个寄存器，按VC5规划
写入并在每次持久写后barrier/回读。stop恢复全部快照；快照不完整时recover只
清理会话，不重放不可靠寄存器值。板级`raspi4b_hdmi_apply_timing`和
`raspi4b_hdmi_restore_timing`复用clock13及DVP安全停流。4份会话反向控制、完整
video回归、Clean `--hdmi-observe` ARM64 858步、强制7符号ELF零未解析及默认镜像
隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-timing-session-20261223-arm64`。
尚无调度器激活、PHY、PixelValve/HVS组合、DDC/EDID模式选择、音频、KMS或真机
显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI PHY规划阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_PHY`，按Linux
v6.6 VC5 HDMI PHY频段表计算TMDS→VCO/分频、RM offset、clock word select、
VCO增益/电流和四路lane振幅规划；HDMI0和HDMI1分别使用原厂lane映射。
严格拒绝HDMI1超过340MHz、任意端口超过600MHz或无效输入，失败不修改输出。
6份源码反向控制、完整video回归、Clean `--hdmi-phy` ARM64 845步、强制1 API
ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-phy-plan-20261223-arm64`。
尚无PHY寄存器写入、复位序列、调度器/控制器激活、DDC/EDID、音频、KMS或真机
显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI PHY寄存器会话阶段（2026-12-23）：`BCM2711_HDMI_PHY`新增快照/写入/恢复
会话，在clock13所有权下覆盖18个PHY/RM寄存器。apply按Linux v6.6 VC5顺序
执行reset/powerdown、PLL/RM/lane配置和逐写回读；stop先隔离TX/PLL再恢复完整
快照，快照不完整时recover只清理状态，不重放不可靠值。板级
`raspi4b_hdmi_apply_phy`与`raspi4b_hdmi_restore_phy`复用clock13与PHY白名单。
6份会话反向控制、完整video回归、Clean `--hdmi-observe` ARM64 859步、强制7符号
ELF零未解析及默认镜像隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-phy-session-20261223-arm64`。
尚无调度器/控制器激活、PixelValve/HVS组合、DDC/EDID模式选择、音频、KMS或真机
显示验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI调度器阶段（2026-12-23）：`BCM2711_HDMI_TIMING`新增VID_CTL与调度器
生命周期，时序会话只准备格式和同步极性，`bcm2711_hdmi_scheduler_start`在
clock13所有权下写VID_CTL、清除BLANKPIX、设置HDMI模式并轮询HDMI_ACTIVE；
stop先撤模式、等待非活动，再恢复调度器与VID_CTL快照。启动前拒绝已有HDMI
模式或活动位，快照读取失败时不重放不可靠值；板级
`raspi4b_hdmi_start_scheduler`/`stop_scheduler`要求时序与PHY均已应用，故障由
`recover_close`按控制器、时序、PHY、调度器和时钟顺序清理。5份调度器反向控制、
11份板级反向控制、完整video回归、Clean `--hdmi-observe` ARM64 859步、强制
2 API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-scheduler-20261223-arm64`。
尚未接入PixelValve/HVS像素源、DDC/EDID、音频、KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI输出组合阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_PIPELINE`，
按HDMI0 HVS output4/PV2、HDMI1 HVS output5/PV4绑定输出路径，并由pipeline统一
持有clock13/14租约，依次执行HVS、HDMI时钟、timing、PHY、PV和调度器启动；
停止与恢复按相反依赖顺序执行。组合层提供完整framebuffer、映射surface适配及
阶段失败恢复，拒绝重复启动、中断上下文、非法surface和未持有HDMI租约的
owned API调用。完整video回归通过，11份HDMI pipeline反向控制被拒绝；
Clean `--hdmi-pipeline` ARM64 869步、强制6 API ELF零未解析及默认镜像符号
隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-pipeline-20261223-arm64`。
尚无DDC/EDID模式选择、音频、KMS或真机显示验收，`hardware_verified=false`，
全部20类硬件目标仍未完成。

HDMI DDC/EDID阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_DDC`和
`RASPBERRYPI_EDID_TIMING`。HDMI板级会话接入HDMI专属BSC/auto-I2C窗口，快照
BSC控制状态、释放auto-I2C、以97.5kHz读取0x50 EDID，支持32字节FIFO分段、
E-DDC segment 0x30和0x54字节寄存器白名单；失败保留fault并由recover_close
清理，清理失败继续保留板级故障。E-DDC读取的完整EDID现在会填充解析后的
`raspberrypi_edid_info_s`，pipeline新增`raspi4b_hdmi_pipeline_start_edid`入口
读取EDID、解析首个详细时序并启动输出。新增DDC核心、EDID timing与板级
DDC/EDID测试，覆盖block 2 segment、多块、额外块拒绝、NOACK、超时、恢复失败
和pipeline EDID入口。完整video回归、4份DDC反向控制、Clean
`--hdmi-pipeline` ARM64构建、强制7 API ELF零未解析和默认镜像符号隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-ddc-edid-20261223-arm64`。
尚无真实显示器DDC/Sr/STOP/clock-stretch/热插拔、扩展块模式策略、音频、KMS、
boot模式选择和真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI MAI音频阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_AUDIO`，按Linux v6.6
VC5 HDMI路径计算PCM MAI控制/格式/阈值、通道映射、Audio Packet、CTS/N与CRP配置，
并提供HDMI0/1 HD窗口寄存器的快照、逐写回读、恢复和故障清理会话；板级
`raspi4b_hdmi_apply_audio`通过clock13配置速率、释放auto-I2C之外的资源并
只开放音频寄存器白名单。新增规划/会话/板级测试，覆盖48k/44.1k、2/5/8声道、
非法参数、寄存器故障恢复和中断拒绝。完整video回归、配置隔离、Clean
`--hdmi-audio` ARM64 845步、强制6 API ELF零未解析和默认镜像符号隔离通过；
证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-20261223-arm64`。
尚无真实HDMI音频DMA、infoframe/声道电气输出、音频驱动节点、时钟持续租约、音频
编解码和真机播放验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI Audio InfoFrame阶段（2026-12-23）：新增默认关闭的`bcm2711_hdmi_audio_infoframe`
构造/校验和VC5 Packet RAM写入路径，校验CEA-861头、长度、声道载荷和checksum，
按Audio信息包ID 4停止旧包、将10字节载荷按小端写入0x24步长槽位并清空剩余
槽位后启用；板级`raspi4b_hdmi_apply_audio_infoframe`通过共享packet窗口和
HD音频窗口白名单调用，失败保留fault。完整video回归、3份InfoFrame反向控制、
Clean `--hdmi-audio` ARM64 846步、强制9 API ELF零未解析和默认镜像符号隔离
通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-infoframe-20261223-arm64`。
尚无真实Power/DMA提交、InfoFrame真机解析、音频播放、音频电气或HDMI接收端验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI音频DMA阶段（2026-12-23）：新增BCM2835 DMA的memory-to-peripheral单次
传输接口，按Linux v6.6控制块位编码DREQ、固定目标地址、源地址递增、WAIT_RESP
和INT完成条件，失败/超时自动reset；新增`BCM2711_HDMI_AUDIO_DMA`会话，按
HDMI0/1选择DREQ10/17，接收调用者验证过的DMA通道、32字节对齐控制块和DMA地址，
提交前拒绝未初始化/无效/占用通道，失败保留FAULT并由recover_close清理。板级
HDMI资源解析明确暴露audio DMA DREQ，`raspi4b_hdmi_submit_audio_dma`把
`HD_MAI_DATA`（HDMI0 +0x1c，HDMI1 +0x3c）作为固定外设地址接入。完整video
和DMA回归、配置隔离、Clean `--hdmi-audio` ARM64 848步、强制6 API ELF零
未解析及默认镜像DMA符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-dma-20261223-arm64`。
尚无真实连续音频流、DREQ握手时序、DMA中断、MAI FIFO underflow/overflow、
InfoFrame接收端、音频节点或真机播放验收，`hardware_verified=false`，全部20类
硬件目标仍未完成。

HDMI音频生命周期阶段（2026-12-23）：`RASPI4B_HDMI_PIPELINE`和板级HDMI会话现在
常驻持有一个`BCM2711_HDMI_AUDIO`会话，apply后保持寄存器快照与所有权直到显式
stop；`raspi4b_hdmi_stop_audio`负责恢复host寄存器，重复apply返回忙，未stop
不能关闭HDMI会话，故障由板级recover_close先清理音频寄存器再关闭其余组件。
新增板级生命周期、重复apply、中断拒绝和stop后close测试，修复临时会话
`uninitialize`误报忙的问题；强制DMA/InfoFrame/音频入口ELF零未解析。完整video
回归、Clean `--hdmi-audio` ARM64 864步、强制2 API生命周期ELF零未解析和默认
镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-audio-lifecycle-20261223-arm64`。
尚无真实MAI持续音频流、DMA中断、I2S/音频节点、HDMI接收端解析或真机播放验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC寄存器会话阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC`与
`RASPI4B_HDMI_CEC`。该阶段最初的寄存器会话一度把内部CPU mask纳入所有权；随后
按Linux v6.6 Pi 4B VC5的外部AON L2路径校正为只管理CEC窗口，不再依赖或改写
内部CPU状态/mask。当前会话快照CEC配置和TX数据，支持40 kHz分频、逻辑地址、
最长16字节发送与有界完成轮询、接收长度检查、持久写回读以及故障后的前向恢复。
板级`raspi4b_hdmi_cec_*`通过clock13租约执行启用、地址、收发和停止，启用后持续
保持时钟和寄存器所有权，正常stop后释放，异常保留供`recover_close`清理；默认
配置以及QEMU配置均不启用该功能。该阶段的初始完整video回归和ARM64构建证据
保留在`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-20261223-arm64`；
中断路径由下一阶段补齐，故本阶段记录不能视为完整CEC支持。

HDMI CEC中断事件阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC_IRQ`与
`RASPI4B_HDMI_CEC_IRQ`，并按Linux v6.6 Pi 4B VC5路径把CEC TX/RX视为外部
AON L2线而不是内部CPU mask。CEC寄存器会话只管理CEC窗口，事件核心在外部中断
上下文锁存cec-tx/cec-rx，在线程上下文解码TX结果、清receive latch并捕获最长
16字节RX消息；事件pending在临界区内维护，未读接收消息不会被新帧覆盖。
板级共享L2层用一个端口租约同时服务HPD和CEC客户端，按HDMI0/HDMI1真实端口位
各自解除和屏蔽两条线，不改变其他四线；CEC服务要求clock13持续持有。完整
video回归、CEC/CEC IRQ反向控制、配置隔离、清洁`--hdmi-cec` ARM64 864步构建、
强制CEC/CEC IRQ API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-irq-20261223-arm64`。
尚无CEC协议状态机、L2/GIC父级自动启用、CEC适配器、OS节点、物理总线电气、
电源序列、显示器握手或源/接收端真机验收，`hardware_verified=false`，全部20类
硬件目标仍未完成。

HDMI CEC协议阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC_PROTOCOL`与
`RASPI4B_HDMI_CEC_PROTOCOL`，并增加不轮询的`bcm2711_hdmi_cec_session_transmit_start`
异步启动入口。协议核心校验1..16字节CEC消息，维护4项FIFO发送队列、1..5次
总尝试上限、NACK重试和超时故障锁存，队列和活动帧状态在短临界区内维护，硬件
回调在临界区外执行；RX使用单槽背压，未取走接收帧时拒绝覆盖。板级所有者把
寄存器启动、CEC事件核心、共享L2客户端和协议队列串联起来，按TX/RX事件完成
重试与接收转交，正常停止先确认协议空闲和事件清空再屏蔽L2，故障恢复按
协议→事件→L2→寄存器会话的顺序清理。完整video回归、协议与板级反向控制
（共8项）、配置隔离、清洁`--hdmi-cec`和默认ARM64构建（后者866步）、强制
协议/板级API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-protocol-20261223-arm64`。
尚无GIC父级自动启用、CEC适配器、OS节点、物理总线电气、电源序列、显示器
握手或源/接收端真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI L2共享GIC父中断租约阶段（2026-12-23）：`RASPI4B_HDMI_L2`控制器新增引用计数
管理父中断租约，首个客户端取得租约时仅attach GIC128，客户端可先停用父中断修改
专属子线后再arm；多个HPD/CEC客户端共享父中断，最后一个租约释放时才disable并
detach。旧的显式父中断API在托管租约存在时返回忙，避免绕过引用计数。板级HPD和
CEC IRQ所有者改为按租约执行acquire→disarm→client start→arm、disarm→client
stop→release，操作或恢复失败时根据已持有状态回滚或转入控制器recover_close。
完整video回归（新增L2租约2项、HPD托管父中断3项反向控制）、配置隔离、清洁
`--hdmi-cec`和默认ARM64构建通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-l2-parent-lease-20261223-arm64`。
尚无真实GIC128投递、物理HDMI总线/HPD电气事件、CEC互操作、适配器或OS节点验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级运行所有者阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_CEC_RUNTIME`，
以独立所有者显式串联HDMI clock13与CEC寄存器会话启用、逻辑地址、共享L2/GIC128
父中断租约、CEC事件核心、协议发送队列及接收背压。只有显式start才操作硬件，
发送校验发起地址与逻辑地址一致，正常stop按协议→L2/GIC→寄存器会话顺序释放，
故障按协议恢复→父中断/事件清理→HDMI/寄存器清理处理并保留可重试状态。完整
video回归（含运行时3项反向控制）、配置隔离、清洁`--hdmi-cec`与默认ARM64构建、
强制9 API runtime ELF零未解析及默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-runtime-20261223-arm64`。
尚无真实GIC128投递、物理CEC总线电气、HDMI时钟/电源序列、CEC适配器、OS节点或
源/接收端互操作验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
