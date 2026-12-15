# 测试说明

本目录包含 SinxOS 自有的树莓派 4B 主机、QEMU 及显式启用的真机测试；构建和镜像工具见
[scripts/README.md](../scripts/README.md)。以下命令在仓库根目录运行。
除下述真机入口外，脚本使用临时文件和一次性镜像，不应传入实体 SD 卡。
QEMU 测试通过不代表真机行为、实际电气连接或断电恢复已经验证。

当前项目采用真机优先的迭代流程：先做相关主机测试和真机配置构建，
再在已确认且有备份的 Pi 4B 上验证，不要求每轮先运行 QEMU。
下列 QEMU 脚本仍可用于可丢弃镜像及故障注入，不能改为操作实体卡。
真机准备、串口和从 SD 加载镜像见[硬件指南](../docs/rpi4b-hardware.md)。

按功能分类的用例、人工/自动化状态和验收要求见
[功能回归测试用例清单](./regression-test-cases.md)。

## 依赖和约定

构建依赖 CMake、Ninja 和 `aarch64-none-elf` 交叉工具链，选项和输出目录见
[构建说明](../scripts/README.md#构建-cli)。测试还需要 Bash、Python 3、
支持 `raspi4b` 的 `qemu-system-aarch64`、`dtc`、`fdtput` 和常用 GNU
命令行工具。`dtinfo` 测试需要主机 GCC 的地址及未定义行为 sanitizer，
以及 `aarch64-none-elf-nm`。镜像和 FAT 测试需要 `dosfstools`、
`mtools`；Python 测试还使用 `mdir`。

QEMU 脚本默认从 `PATH` 查找 `qemu-system-aarch64`，可设置
`QEMU_BIN=/path/to/qemu-system-aarch64`。先运行对应的构建命令；
不同测试使用不同的 QEMU 内核，不能相互替代。测试会输出通过信息或
具体错误，非零退出码表示失败；部分用例使用 `timeout` 正常结束 QEMU。
构建脚本隔离不同目录的配置；相同目录的脚本构建会互斥，直接调用
CMake 不参与该锁。

测试数据位于 `dtinfo/`：`fixture.dts` 是设备树样本，
`test_dt_access.c` 和 `test_raspi4b_memory.c` 由 `test_rpi4b_dtinfo.sh`
编译并运行。构建过程中获取的第三方 DTC 有自己的测试和相对路径依赖，
保留在其依赖树中，不属于本目录维护的 SinxOS 测试入口。

## 显式启用的真机 VFS 回归

`test_rpi4b_hardware_vfs.py` 使用 Python 标准库，通过独占串口控制
文档中已备份的 Pi 4B 测试卡，不需要 `pyserial`。先确认串口无人占用，
且为 115200、8N1、raw、无回显；卡须已插入板卡，不能同时由主机挂载。
它只支持已记录的第一分区 `2048+98304`、第二分区
`100352+62232576` 布局，不是任意实体卡测试或烧录工具。

```sh
python3 tests/test_rpi4b_hardware_vfs.py \
  --image _build/raspi4b-cli-sd-write-fat/sinxos-rpi4b.img \
  --log "$HOME/sinxos-hardware-vfs.log" \
  --scratch-dir /SXTEST01 --allow-write
```

SD 上须已有与 `--image` 同名、同内容的真机 FAT 镜像；日志文件必须
尚不存在。默认从已有 SinxOS CLI 软件重启、中断 U-Boot 后测试；若已在
U-Boot 提示符，加 `--at-uboot`。`--allow-write` 必须显式提供，测试目录
须为不存在的大写 8.3 根目录名。发现已有目录时拒绝，不删除或复用。

测试核验 U-Boot RAM 与保留区、实际分区、镜像长度/CRC32，再从 SD
启动；验证时钟递增、点路径、错误前缀、末尾点目录保护、复制覆盖、
大小写同文件拒绝及正常重启持久性。前后读取完整 512 字节 MBR 和
48 MiB 系统分区计算 CRC32，清理后再重启检查系统区及目录删除。
CRC32 是非密码学校验，不能称为 SHA-256 验证。成功后新 FAT CLI
保持运行；失败保留日志和现场，不自动删目录、复位或修改 `saveenv`。
真机 `fsck`、介质故障、突然断电和实时性压力不在此入口范围内。

## 基础启动与设备树

```sh
./scripts/build_rpi4b_cli.sh
./scripts/build_rpi4b_cli.sh --qemu
./tests/test_rpi4b_build_config.sh
./tests/test_rpi4b_cmake_discovery.sh
./tests/test_rpi4b_boot_failure.sh
./tests/shell/run_input_tests.sh
./tests/fs/run_identity_tests.sh
./tests/fs/run_path_tests.sh
./tests/test_rpi4b_shell_input.sh
./tests/test_rpi4b_file_commands.sh
./tests/test_rpi4b_tree.sh
./tests/test_rpi4b_smoke_guard.sh
./tests/test_rpi4b_dtinfo.sh
./tests/test_rpi4b_console_dtb.sh
./tests/test_rpi4b_reboot.sh
```

| 脚本 | 检查内容 |
| --- | --- |
| `test_rpi4b_build_config.sh` | 在临时工作副本中验证不同配置并发、CPU 负载配置选择、根配置不变、同目录锁定及配置写入失败时保留旧配置；用主机编译器和空源码夹具检查缺少源码树 DTC 时的 FDT 路径，不编译真实内核。 |
| `test_rpi4b_cmake_discovery.sh` | 在临时源码布局中检查新增和删除 CMake 模块时 Ninja 自动重新配置，并验证默认配置和缺失配置报错；另用主机编译夹具检查配置解析和重复选项报错，不编译真实内核。 |
| `test_rpi4b_boot_failure.sh` | 在四个隔离目录构建关闭调试断言的镜像，运行八个 QEMU 场景：普通/包装健康对照、两种任务创建失败、周期 tick IRQ 注册失败、TMPFS 根挂载失败、`/dev` 创建失败、控制台注册失败。包装健康对照含前置非零初始化数据，覆盖早期 BSS 地址重定位。检查注入标记、错误原因及实际启动状态，退出清理夹具。不访问实体设备。 |
| `shell/run_input_tests.sh` | 主机端输入层测试，检查 CR/LF/CRLF、行长边界、超长后的编辑与历史记录；命令执行器使用测试桩。 |
| `fs/run_identity_tests.sh` | 使用真实 VFS 头和实现检查文件身份比较、无效描述符、后端错误透传、不支持时的 ENOSYS，以及失败/成功后的文件引用释放；覆盖有/无挂载点及有/无引用计数的构建。后端比较使用测试桩，真实 TMPFS/FAT 另由 QEMU 验证。 |
| `fs/run_path_tests.sh` | 使用真实路径规范化、`inode_find` 和 `lib_realpath`，在有/无符号链接配置中验证相对及点路径、根钳制、目录链接父级、末尾链接不跟随、缺失/非目录前缀、长度与分配失败；检查失败不进入搜索、分配释放、`errno` 保持及目录检查不在 inode 锁内。目录和链接查询使用测试桩。 |
| `test_rpi4b_shell_input.sh` | 在 QEMU 中检查 CRLF、127 字节命令、128 字节命令拒绝、文件副作用及后续输入恢复。 |
| `test_rpi4b_file_commands.sh` | 检查 `rm -f` 选项、TMPFS 连续斜杠及相对/点路径，含 `/dev/..` overlay 穿越、点父路径创建/删除/重命名和缺失/非目录前缀拒绝。末尾点目录不得被删除或移动；空文件复制验证不同目标成功、自身及别名拒绝。可用 `SINXOS_FILE_KERNEL` 指定其他 TMPFS 镜像；不覆盖任意挂载拓扑或完整符号链接语义。 |
| `test_rpi4b_tree.sh` | 在 QEMU 中逐条核对 `tree` 的当前目录、点路径、父目录及非目录路径输出；此测试不代表通用 VFS 点路径已修复。 |
| `test_rpi4b_smoke_guard.sh` | 运行一次真实冒烟，再重放并注入错误目录树和 QEMU 异常退出，验证冒烟脚本拒绝这两类失败。 |
| `test_rpi4b_dtinfo.sh` | 主机端 FDT 访问与内存布局测试；QEMU 中设备树解析、堆边界、错误输入和 `dtinfo` 输出与 `dtc` 的比较。需要真机及 QEMU 两种构建；实际 Pi DTB 不存在时跳过该文件的比较并提示。 |
| `test_rpi4b_console_dtb.sh` | UART 地址转换、串口交互、缺失或无效设备树等场景。 |
| `test_rpi4b_reboot.sh` | 无效看门狗配置的拒绝，以及 QEMU 重启后重新进入 shell。 |

日常 shell 功能也可通过 `./scripts/run_rpi4b_cli.sh --smoke` 检查；
这是运行工具的一个模式，不是单独的测试脚本。

`cp` 不再把挂载文件系统的零值 `st_dev/st_ino` 当作同文件证据：
TMPFS 比较仍存活的文件对象，FAT 比较同一挂载内的目录扇区和目录项。
新目标以 `O_EXCL` 创建；已有目标打开后先确认身份，再截断同一打开句柄。
没有身份比较能力的其他挂载后端会明确报 ENOSYS，保留已有目标，而非
猜测路径相同或依赖截断后的编号/指针哈希；新目标创建不需要该能力。
这没有补全 POSIX `stat` 的 inode 标识，也不证明并发重命名、重复挂载、
符号链接、所有文件系统或保护模式的语义。

VFS 点路径在获取 inode 锁前，复用 `lib_realpath` 验证目录前缀：
不能直接删除 `missing/..` 或 `regular/..`，也不能跟随普通末尾名字，
因为该名字可能尚未创建或要求 nofollow。创建失败不再退回未验证路径；
删除、重命名另行保护末尾 `.`/`..`，避免误操作规范化后的真实目录。
不含点组件的路径保留快速路径。该方案仍有多次查询之间的竞争窗口，
不是原子 path walk、新 VFS 替换或完整 POSIX 认证；真机用例另行验收。

启动故障测试的两个健康对照要求进入 CLI 并处于 `OSINIT_IDLELOOP`，
两种任务创建故障要求输出 `bringup: STAGE failed: -22`。其他故障通过
临时 CMake 注入链接包装：虚拟定时器 IRQ、TMPFS 根挂载和控制台
注册返回 `-EIO`；创建 `/dev` 返回 `-1` 并设置 `errno=EIO`，分别
遵守内部接口与 POSIX 接口的错误约定。未命中的调用转发真实实现。
每种故障须出现对应的 `BOOTFAULT` 标记和失败原因，不能输出 shell
ready，且实际状态必须为 `OSINIT_PANIC`，不接受仅打印错误但继续启动。
包装只链接到临时测试镜像，不修改生产配置或增加内核测试开关。

故障组复用同一构建目录，仅修改临时夹具的选择值并增量编译、重链接；
每次重新读取 ELF 中的状态地址，避免假定不同镜像的符号位置不变。
包装健康对照包含非零初始化全局数据，使启动参数不再位于数据段首地址；
缺少 ARM64 地址低 12 位重定位的旧实现会在首条日志前异常。
可传入一个或多个构建组名运行子集，例如：

```sh
./tests/test_rpi4b_boot_failure.sh faults
./tests/test_rpi4b_boot_failure.sh healthy app-thread init-task
./tests/test_rpi4b_boot_failure.sh --release
```

这些测试限于单核 QEMU flat 配置，不覆盖真实内存耗尽、其他板级服务、
FAT 根挂载失败、异常时钟频率、tickless 定时器或其他外设的中断注册失败。
FAT 失败时保留诊断入口的现有策略不因本次 TMPFS 必需服务错误策略而改变。
故障输出使用低级 UART 接口，不依赖 SYSLOG 和 `/dev/console` 就绪；
UART 硬件自身失效时的诊断送达不在保证范围内。

## 精简镜像与代码堆布局

```sh
./scripts/build_rpi4b_cli.sh --qemu
./scripts/build_rpi4b_cli.sh --qemu --release
./tests/test_rpi4b_release.sh
./tests/test_rpi4b_textheap.sh
```

`test_rpi4b_release.sh` 检查实际缓存中的 MinSizeRel/调试选项关闭，
要求精简裸镜像大小大于零且严格小于同功能默认调试镜像；输出两者字节数
及差值。它分别启动精简 ELF 和裸镜像执行完整 CLI 冒烟，不只比较文件名。
两个入口都使用临时编译的有效测试 DTB，避免裸镜像启动时 QEMU 自动
生成的 DTB 不符合现有内存检查；不修改或绕过堆边界校验。

`test_rpi4b_textheap.sh` 在临时目录先禁用、再启用代码堆，实际编译并
重链接同一目标；从 ELF 读取边界，检查保留区分别为 0 和 1,048,576
字节、页对齐且不越入只读数据，每种配置均须进入 CLI。它验证的是
布局及基本启动，不是动态加载器、可执行内存分配或真机验收。

可构建 `--qemu --timer-test --release`，再设置
`SINXOS_TIMER_KERNEL=_build/raspi4b-qemu-cli-timer-test-release/sinxos-init`
运行定时器测试；中断接收组合对应
`_build/raspi4b-qemu-cli-uart-irq-timer-test-release/sinxos-init`。
`test_rpi4b_boot_failure.sh --release` 在相同优化配置中运行无断言的
八个启动场景；默认不带该参数时仍使用调试构建。

## 实验性串口接收

```sh
./scripts/build_rpi4b_cli.sh --qemu --uart-test
./scripts/build_rpi4b_cli.sh --qemu --uart-irq --uart-test
./scripts/build_rpi4b_cli.sh --qemu --uart-irq --uart-overrun-test
./tests/test_rpi4b_uart_irq.sh
```

此测试对比轮询与中断接收：验证 shell 等待输入时低优先级任务能否
运行，并在单独的诊断镜像中启用系统时钟 CPU 负载采样。高优先级任务
在约一秒内读取两次 idle 和总计数：总计数差至少 500，轮询的 idle
采样比例不超过 5%，中断接收不少于 80%。例如一次 QEMU 运行分别为
`0/910` 和 `910/910`；这是离散采样而非精确 CPU 占用、功耗或实时性
测量，结果受采样时钟、调度及宿主环境影响。诊断本身也会增加开销。

测试还检查启动前输入、交互、长输入、64 次间隔输入唤醒、DTB 中断
校验，以及缓冲区的 255/256 字节边界和 1024 字节溢出。测试只覆盖
单核 QEMU，不测相同优先级公平性、发送等待或真机硬件；默认和真机
构建不会因该诊断启用采样。

## 定时器、GPIO 和存储控制器

```sh
./scripts/build_rpi4b_cli.sh --qemu --timer-test
./tests/test_rpi4b_timer.sh
./scripts/build_rpi4b_cli.sh --qemu --gpio-test
./tests/test_rpi4b_gpio.sh
./scripts/build_rpi4b_cli.sh --qemu --storage-test
./tests/test_rpi4b_emmc2.sh
```

| 脚本 | 检查内容 |
| --- | --- |
| `test_rpi4b_timer.sh` | 定时器唤醒高优先级任务并抢占忙任务；屏蔽约 25 个 tick 后验证时间补偿、watchdog 到期顺序和一个睡眠任务的唤醒；验证真实任务及合成队列的 FIFO。FIFO 自检要求关闭时间片。QEMU flat 配置还检查 ARM64 栈尺寸溢出及 33 次超大栈分配失败的错误码和堆占用，预热后比较两组各 64 次任务创建退出的堆占用；这些短时检查不证明无泄漏或真机行为。输出 64 个同优先级节点加 idle 哨兵时 10 万次插入/移除的虚拟计数器增量；它不是实时性门限，也不代表真机性能。 |
| `test_rpi4b_gpio.sh` | 模拟 GPIO 的输入、输出、资源发现与异常设备树。 |
| `test_rpi4b_emmc2.sh` | eMMC2 只读探测、模拟卡有无及资源异常，并核对临时镜像未被修改；不执行扇区读写。 |

也可构建 `--qemu --uart-irq --timer-test`，然后用
`SINXOS_TIMER_KERNEL=_build/raspi4b-qemu-cli-uart-irq-timer-test/sinxos-init ./tests/test_rpi4b_timer.sh`
验证串口中断与定时器诊断的组合。该选项仍仅用于 QEMU。

`USERSTACKTEST` 验证当前 ARM64 非 TLS 对齐配置的外部栈边界：
空地址、零尺寸、对齐后空区间及地址加法溢出必须拒绝，已有栈保持
不变；合法区间按原有栈顶向下对齐语义处理，外部缓冲不标记为自有内存。
同时检查栈帧预留的对齐溢出和容量不足不会改变栈边界。

`TASKARGTEST` 交替制造任务名占满参数栈和单个参数超长的失败，共 33 次。
每次检查非活动队列头尾及 PID 表占用数保持不变，并创建正常任务验证
恢复；预热后堆占用不得增加。这里只验证单核 flat 配置，不证明全部
任务创建阶段、SMP、保护模式或长时间资源回收的正确性。
`TASKINPUTTEST` 检查负数、保留的 idle 优先级和超过 255 的优先级：
必须返回 `EINVAL`，不能将输入截断后创建成另一优先级的任务。
`HEAPALIGNTEST` 检查非法对齐返回 `EINVAL`，分配失败返回 `ENOMEM`，
两种失败均保留原输出指针和 `errno`；合法的 64 字节对齐、129 字节
分配应成功并可释放。底层默认堆还必须拒绝零对齐，而不是进入除零
断言或返回未对齐的分配。未验证其他堆管理器或保护模式。

## SD 块设备和 FAT

```sh
./scripts/build_rpi4b_cli.sh --qemu --sd-readonly
./scripts/build_rpi4b_cli.sh --qemu --sd-read-test
./tests/test_rpi4b_sd_read.sh

./scripts/build_rpi4b_cli.sh --qemu --sd-write-test
./tests/test_rpi4b_sd_write.sh

./scripts/build_rpi4b_cli.sh --qemu --sd-fat
./tests/test_rpi4b_sd_fat.sh
```

| 脚本 | 检查内容 |
| --- | --- |
| `test_rpi4b_sd_read.sh` | 用临时 SDSC/SDHC 镜像检查首尾扇区、边界、无卡和禁用控制器，并比较镜像哈希；也验证只读设备自动初始化。 |
| `test_rpi4b_sd_write.sh` | 在带测试标记的一次性镜像上检查块写入、无标记拒绝和写保护；逐字节比较预期结果。 |
| `test_rpi4b_sd_fat.sh` | 用临时分区镜像验证 FAT 挂载、`tree`、分区与写保护；检查覆盖内容、同文件及大小写别名拒绝、不同空文件不误判。增加点父路径写入/复制/重命名、末尾点目录保护、缺失/非目录前缀拒绝及 `/dev` overlay 穿越。正常重启后比较内容并执行 `fsck.fat -n`，同时验证系统区完整性。 |

读写测试包含逻辑大小为 4 GiB 的临时稀疏镜像，并执行完整比较或哈希；
请确保临时目录具备足够空间和文件系统支持。测试写入只针对临时镜像，
不要将写入自检镜像用于真机或现有数据。

## 回归脚本反向验证

```sh
./tests/test_rpi4b_output_guard.sh
```

先按上文构建默认 QEMU、定时器、eMMC2、SD 只读和写入诊断镜像。
此测试使用模拟 QEMU 输出，故意只回显 `echo` 命令而不输出结果，检查
控制台、重启、eMMC2、SD 读写和定时器测试均拒绝这种假阳性；另验证
定时器测试拒绝低于 20 tick 的唤醒数值。

## 分区镜像 CLI 单元测试

```sh
python3 -m unittest discover -s tests -p test_rpi4b_sd_image.py -v
```

`test_rpi4b_sd_image.py` 检查自动和手动分区大小、FAT 格式与文件复制、
输入校验以及失败时不发布不完整镜像。使用临时目录，不修改实体卡。
脚本与测试中出现的路径和依赖详见
[镜像工具说明](../scripts/README.md#生成分区镜像)。
