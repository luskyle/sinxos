# SinxOS 功能回归测试用例清单

## 1. 使用范围和规则

本清单以 Raspberry Pi 4B flat、串口 CLI 为当前目标，默认单核并增加
可选四核 SMP，覆盖主机工具、QEMU、真实硬件和后续内核重构。**本文件是测试要求，不表示所有
用例已经自动化或通过。** 其他架构、USB、网络等只有在相应能力
纳入支持范围后才适用，不能因为源码存在就报告通过。

### 用例标记

- **A**：现有脚本对该行所述内容有直接断言；脚本可能还包含其他场景。
- **M**：现有构建和交互接口可人工执行；应逐条检查输出或副作用。
- **D**：需新增测试、故障注入、诊断接口或功能；没有现成自动测试。
- **H**：需指定真实硬件和安全准备；不能用 QEMU 结果代替。

标记描述**执行方式**而不是通过状态。每次执行记录 `PASS`、`FAIL`、
`BLOCKED`、`SKIP` 或 `NOT RUN`：只有步骤和预期都得到证据才算
`PASS`；环境缺失或功能尚未提供是 `BLOCKED`；不在本次声明范围内才
能注明原因并 `SKIP`。已知缺陷要实际记录 `FAIL`，不能因标为已知而
记通过，也不能把脚本退出码 0 当作每条用例通过。

用例 ID 保持稳定；修改或新增功能时更新其步骤、预期、脚本映射和
状态。需要改动预期语义的项目先记录版本及设计决定，不把未支持的
未来行为描述成当前保证。

### 执行档位

| 档位 | 覆盖 | 判定 |
| --- | --- | --- |
| 快速回归 | BLD、BOOT、CLI、FS 中适用的当前功能，运行 G0 及必要人工检查 | 所选用例无 `FAIL/BLOCKED/NOT RUN` 才能称该档通过 |
| QEMU 完整回归 | 当前支持配置下适用的全部用例，运行 G0–G3 | 缺少测试接口的 D 项明确列为未验证；不能称全部用例通过 |
| 真机只读 | HW 中只读项，另运行与实际镜像一致的基础 CLI 检查 | 单独记录板卡和外设，QEMU 通过不替代真机 |
| 真机写入/故障 | HW 中写入及掉电项 | 仅在专用测试卡、授权、完整备份与恢复方案具备时执行 |

日常回归至少执行快速档；涉及存储、设备树、定时器或构建配置的改动，
还须执行对应功能组。发布或宣布某项功能支持时，必须执行该声明范围内
的全部相关用例；有 `FAIL`、`BLOCKED` 或 `NOT RUN` 就不得宣称该范围
全部通过。D 项如不在本次发布支持范围内，可说明原因标记 `SKIP`，
但不能以此声明该能力已验证。

### 环境、记录与安全

1. 在仓库根目录执行，记录 Git 提交和工作区差异、配置、编译器、
   CMake、Ninja、QEMU、`dtc` 和依赖版本，以及每个实际 ELF/DTB 的
   路径和 SHA-256。不要把已有 `_build` 产物当作当前源码构建的证据。
2. 脚本为各输出目录生成独立配置；不同目录可以并发，同目录脚本构建
   由锁保护，直接调用 CMake 不参与该锁。不要使用 `--clean` 清理现有
   构建目录：其中可能有无法重建的 DTB 或启动文件。构建失败或中断后
   不要将残留旧产物当作新产物。
3. QEMU 镜像不得用于真机。现有 SD 测试只操作其创建的一次性镜像；
   不传入真实块设备。读写测试可能创建逻辑大小 4 GiB 的稀疏文件并
   全量比较/哈希，先确认临时目录容量和稀疏文件支持。
4. 真机测试先记录板卡修订、内存、固件、DTB、串口、电源和卡型号；
   备份并校验，确认设备身份和恢复途径。未经另行授权，不执行写卡、
   分区、格式化、GPIO 输出、断电或固件更新；不要在使用中拔插 SD 卡。
5. CLI 手工测试在新启动的 QEMU 默认 TMPFS 中进行，输入使用回车
   `CR`，每条命令等待输出和下一个 `sinxos-rpi4b>` 提示符后再继续。
   CLI 文件以 `/reg` 为测试目录；重启或每组开始时重新创建。勿对
   `/dev` 或真实介质做破坏性测试。
6. 各表的“操作 → 预期”构成一个独立判断；多条命令按顺序执行。
   数值依赖环境时记录实测及边界，不自定实时性或持久性保证。

建议记录模板：

```text
日期/执行人：
提交/工作区差异：
环境、配置、ELF 与 DTB 路径和 SHA-256：
用例 ID / 执行方式 / 实际步骤：
预期 / 实际 / PASS|FAIL|BLOCKED|SKIP|NOT RUN：
日志或截图、故障编号、限制及恢复情况：
```

## 2. 现有构建和自动测试入口

以下命令现已存在；不同输出目录可并发，同一目录的脚本构建互斥。
执行脚本前先完成对应构建；使用
独立诊断镜像的测试不可用默认镜像替代。完整依赖见
[测试说明](./README.md)和[构建说明](../scripts/README.md)。

### G0：默认启动、CLI、设备树、复位

```sh
./scripts/build_rpi4b_cli.sh
./scripts/build_rpi4b_cli.sh --qemu
./tests/test_rpi4b_build_config.sh
./tests/test_rpi4b_cmake_discovery.sh
./scripts/run_rpi4b_cli.sh --smoke
./tests/shell/run_input_tests.sh
./tests/test_rpi4b_shell_input.sh
./tests/test_rpi4b_file_commands.sh
./tests/test_rpi4b_tree.sh
./tests/test_rpi4b_smoke_guard.sh
./tests/test_rpi4b_dtinfo.sh
./tests/test_rpi4b_console_dtb.sh
./tests/test_rpi4b_reboot.sh
```

`--smoke` 已对当前目录的 `tree` 输出添加命令级判断，其他命令仍有
关联不充分的可能，见[问题分析 A04](../docs/project-assessment.md)。
必须检查 CLI/FS 条目的实际预期，不得把冒烟通过当成全部用例通过。
设备树测试的真实 Pi DTB 对比可能提示跳过；缺少该文件不是通过。

### G1：定时器、GPIO、eMMC2

```sh
./scripts/build_rpi4b_cli.sh --qemu --timer-test
./tests/test_rpi4b_timer.sh
./scripts/build_rpi4b_cli.sh --qemu --gpio-test
./tests/test_rpi4b_gpio.sh
./scripts/build_rpi4b_cli.sh --qemu --storage-test
./tests/test_rpi4b_emmc2.sh
```

### G2：SD 块设备、分区与 FAT

```sh
./scripts/build_rpi4b_cli.sh --qemu --sd-readonly
./scripts/build_rpi4b_cli.sh --qemu --sd-read-test
./tests/test_rpi4b_sd_read.sh
./scripts/build_rpi4b_cli.sh --qemu --sd-write-test
./tests/test_rpi4b_sd_write.sh
./scripts/build_rpi4b_cli.sh --qemu --sd-fat
./tests/test_rpi4b_sd_fat.sh
./tests/test_rpi4b_output_guard.sh
```

### G3：主机镜像 CLI

```sh
python3 -m unittest discover -s tests -p test_rpi4b_sd_image.py -v
```

### 手工 QEMU 入口

完成默认 QEMU 构建后运行 `./scripts/run_rpi4b_cli.sh`；这是交互会话，
须按提示自行退出 QEMU。默认使用 TMPFS，重启后文件消失。除非单独
说明，各行从新会话和空的 `/reg` 目录开始：

```text
mkdir /reg
cd /reg
pwd
```

对 `tree` 的当前目录测试不要用 `ls` 输出代替；检查该命令自己的输出。
当前 shell 不是完整 POSIX shell，不支持管道、重定向或外部程序；
不要用 `echo ... > file` 准备文件。需要非空文件时用 FAT 专用环境
的 `writefile` 或新增测试夹具。

## 3. 构建与运行工具

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| BLD-001 | M | G0 顺序构建真机和 QEMU → 均成功，分别产生真机与 QEMU ELF/裸内核，记录各自哈希。 |
| BLD-002 | A | 临时工作副本中 `.config` 已存在 → 两种配置并发构建后原内容不变。 |
| BLD-003 | M | 在隔离的工作副本中测试原本无 `.config` 的构建 → 成功结束后仍不存在。 |
| BLD-004 | M | 构建脚本传未知选项 → 非零退出并显示错误，不产生声称成功的产物。 |
| BLD-005 | M | 传 `--qemu --sd-read-test --sd-fat` → 拒绝互斥组合，非零退出。 |
| BLD-006 | M | 不加 `--qemu` 传 `--sd-write-test`，或同时传 `--sd-fat` → 拒绝，不能生成可用于真机的破坏性自测配置。 |
| BLD-007 | M | G1/G2 各构建完成后检查输出路径和测试实际内核路径 → 与相应配置一致，不混用。 |
| BLD-008 | D | 在隔离工作副本模拟构建失败、可捕获中断和强制终止 → 根 `.config` 不变；已自动注入配置写入失败并验证旧配置保留，强制终止仍待测。旧产物可能残留，必须检查失败状态并重新构建。 |
| BLD-009 | A | 在临时工作副本以模拟构建工具重叠执行两种配置 → 各构建读取各自配置、根配置不变；同目录构建被锁拒绝。真实不同目录并发构建另行验证；直接 CMake 不受锁保护。 |
| BLD-010 | A | 在临时源码布局新增和删除 CMake 模块 → Ninja 自动重新配置；新增模块实际执行，删除后不再执行。 |
| BLD-011 | M | 运行工具指定不存在的 `--kernel`/`--dtb` 或 QEMU 路径 → 明确报错并非零退出。 |
| BLD-012 | D | 对同一源码、工具链、配置进行两次隔离构建 → 比较 ELF/映像及差异，记录不可复现原因；不能只比较文件名。 |
| BLD-013 | A | 临时构建配置夹具检查默认及定时器镜像显式关闭 CPU 负载统计，UART 诊断选择系统时钟采样且不同时选择关闭选项。 |
| BLD-014 | M | 构建真机、默认 QEMU 和 UART 采样诊断 ELF → 用符号表确认前两者不包含 `clock_cpuload`，诊断 ELF 包含它；真机运行另行验收。 |
| BLD-015 | A | 主机编译夹具检查 `y`、`n`、注释、数字及字符串配置 → 禁用和注释选项不生成宏；重复赋值明确报错。 |
| BLD-016 | A | `--qemu --release` 生成独立后缀目录，保持同功能 Kconfig，选择 MinSizeRel 和关闭调试编译选项；默认目录仍启用调试选项，互不覆盖。主机夹具检查配置隔离，实际镜像检查大小严格小于默认调试镜像。 |
| BLD-017 | A | 精简 ELF 和裸内核镜像分别携带显式有效测试 DTB 启动，完整 CLI 冒烟通过；不能只以 ELF 启动代替裸镜像验证。QEMU 自动生成的 DTB 不纳入此通过结论。 |
| BLD-018 | A | 构建配置夹具检查默认 batched 与 legacy/evidence 参数和独立目录，真实 CMake 拒绝无效 tick 选择；真实镜像的编译数据库、map 和对象引用须另行检查。 |
| BLD-019 | A | 独立指定 dtinfo 测试的 QEMU ELF、真机 ELF 和真实 DTB → 输出各自路径；`test_rpi4b_dtinfo_inputs.sh` 检查不存在的显式输入分别报错。另运行完整 dtinfo 测试验证所选文件；默认 DTB 缺失只跳过真实 DTB 对比。 |
| BLD-020 | A | G0 的 tree、shell 输入、console DTB、reboot 分别通过 `SINXOS_G0_KERNEL` 选用另一 QEMU 构建 → 输出实际路径；`test_rpi4b_g0_inputs.sh` 检查空路径和不存在的文件报错。另实际运行四项测试验证所选镜像。 |
| BLD-021 | A | GPIO、eMMC2、SD 和 UART 诊断分别打印并使用指定 QEMU 镜像，含 SD 的两项及 UART 的三项独立输入；输入测试分别拒绝空值及缺失文件。实际功能需使用相应诊断配置运行，不能以输入夹具代替。 |
| BLD-022 | A | dtinfo 的显式 libfdt 源码缺失时失败；源码树无 `fdt.c` 时选择所选构建目录的 `_deps/dtc-src/libfdt`。输入夹具验证选择及拒绝，完整主机和 QEMU 测试另行运行。 |
| BLD-023 | A | DTC 下载夹具使用正确 SHA-256 → 提取并编译成功；摘要不匹配、缺失或格式错误 → 构建失败。现有源码目录不受此校验覆盖。 |

## 4. 启动、复位与配置

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| BOOT-001 | M | G0 默认 QEMU 启动 → 输出 shell ready，出现 `sinxos-rpi4b>`，可执行 `help`。 |
| BOOT-002 | M | 默认启动运行 `ls /dev` → 包含 `console`，可使用控制台输入输出。 |
| BOOT-003 | M | 默认启动运行 `ls /` → 有 `dev`；在 TMPFS 新建 `/reg` 后重新启动 → `/reg` 不再存在。 |
| BOOT-004 | M | 比较真机与 `--qemu` 输出配置 → 真机不启用 QEMU 未验证堆回退；禁止将 QEMU ELF 或映像加载真机。 |
| BOOT-005 | A | G0 运行 `test_rpi4b_reboot.sh` 的有效复位场景 → 复位后再次进入 shell。 |
| BOOT-006 | A | G0 运行无效看门狗 DTB 场景 → 错误被报告，不应触发误复位。 |
| BOOT-007 | A | `./tests/watchdog/run_tests.sh` 检查 BCM PM 复位寄存器和屏障顺序、非法资源拒绝及未复位时的停止和 EIO 返回；不模拟实际重启。 |
| BOOT-007 | D | 注入板级初始化、init 任务创建失败 → 记录失败阶段和错误，不能输出虚假的正常就绪结果。启动工作线程、init 任务非法优先级及 TMPFS 必需服务故障已有自动验证，见 BOOT-011、BOOT-013；其他错误源仍待测。 |
| BOOT-008 | D | 注入中断或定时器注册失败 → 明确报告错误及不可用状态，不把 CLI 可见等同于系统完整就绪。单核 QEMU 周期 tick 的 IRQ 注册失败已由 BOOT-012 自动覆盖，其他中断和 tickless 路径仍待测。 |
| BOOT-009 | M | 默认配置检查 `ls /dev` → 不应声称默认启用了实验性 SD 块设备。 |
| BOOT-010 | H | 在已知可恢复的真实启动路径只加载真机配置镜像 → 固件交接 DTB、串口进入 CLI；记录具体固件与镜像。 |
| BOOT-011 | A | 关闭调试断言，分别令 AppBringUp 和 init 任务的创建参数无效 → 输出失败阶段和 -EINVAL，无 shell ready；通过 QEMU monitor 读取 `g_nx_initstate`，确认进入 OSINIT_PANIC。正常对照进入 OSINIT_IDLELOOP 和 CLI。 |
| BOOT-012 | A | 关闭调试断言，以临时链接包装令周期 tick IRQ 注册返回 -EIO → 确认对应注入标记和 timer 失败原因，无 shell ready，读取实际状态为 OSINIT_PANIC；健康对照仍进入 CLI。仅适用于 Pi 4B 单核 QEMU 周期 tick；异常时钟频率未注入验证。 |
| BOOT-013 | A | 关闭调试断言，分别注入 TMPFS 根挂载、创建 /dev、注册控制台失败 → 输出对应阶段与 -EIO，无 shell ready，实际状态为 OSINIT_PANIC；健康对照进入 CLI。保留 FAT 根挂载失败后的诊断策略，不将 TMPFS 故障测试推断为 FAT 故障验收。 |
| BOOT-014 | A | 包装健康夹具在启动汇编对象前链接非零初始化数据，使 BSS 初始化参数不再落在数据段首地址 → ARM64 通过低 12 位链接重定位取得完整地址，进入 CLI 和 OSINIT_IDLELOOP；不接受首条串口日志前异常或停滞。 |
| BOOT-015 | A | `test_rpi4b_boot_failure.sh --release` 在 MinSizeRel 且关闭调试断言的实际构建中重复两个健康对照及六种故障 → 健康进入 CLI/idle-loop，故障进入 panic，注入与阶段诊断齐全。 |

## 5. 串口、输入和命令解析

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| CLI-001 | M | 输入 `help` → 列出支持的命令；`help tree` 和 `tree --help` 分别显示同一命令用法。 |
| CLI-002 | M | 输入不存在的命令与 `exit` → 分别报告未知命令，shell 仍可执行随后输入的 `echo alive`。 |
| CLI-003 | M | 输入 `echo alpha beta`、`echo "alpha beta"`、空白行 → 结果分别为 `alpha beta`、`alpha beta`、无命令副作用。 |
| CLI-004 | M | 输入 `echo "unfinished` → 报未匹配引号，不执行该行；下一条有效命令正常。 |
| CLI-005 | M | 输入多于 12 个参数（含命令名）→ 报 `Too many arguments`，不执行截断后的命令。 |
| CLI-006 | A | G0 主机输入测试分别发送 CR、LF、CRLF 和独立空行，QEMU 检查 CRLF 命令与下一提示符 → 行结束处理正确，不多出空行。 |
| CLI-007 | A | G0 主机输入测试覆盖 127、128 和 129 字节，QEMU 执行 127 字节命令并验证 128 字节命令无文件副作用 → 内容完整执行或明确拒绝整行。 |
| CLI-008 | A | G0 主机输入测试：溢出后的光标移动、无效删除不能解除拒绝；实际删除或历史替换可恢复，历史下移恢复草稿时保留溢出状态；回车不能执行截断内容。 |
| CLI-009 | M | 输入 `echo ac`，在末尾左移一次插入 `b` → 执行输出 `abc`。 |
| CLI-010 | M | 对行中字符分别使用 Backspace、Delete、Home/End、Ctrl+A/E → 插入/删除位置正确，回车执行的文本与编辑结果一致。 |
| CLI-011 | M | 顺序输入两条不同命令，方向键上/下浏览 → 顺序正确；浏览后向下越过最新命令应恢复未提交草稿。 |
| CLI-012 | D | 输入超过 50 条不同命令及连续重复命令 → 仅保留最近 50 条非空记录，连续重复不额外占用历史。 |
| CLI-013 | D | 串口读/写分别注入短写、错误或 FIFO 无响应 → 错误可见、不伪报命令成功；记录当前轮询限制。 |
| CLI-014 | A | G0 控制台 DTB 用例检查合法地址转换及无效配置 → 合法节点可交互，错误节点被拒绝并报告。 |
| CLI-015 | A | G0 冒烟执行 `cat /dev/console` 并输入指定文本 → 第二次打开的设备能读到该文本；脚本通过超时结束测试会话。 |
| CLI-016 | D | 空闲等待串口时同时运行相同和更低优先级计数任务 → 记录任务是否得到执行及 CPU idle。QEMU 专用诊断已对比轮询和中断接收时低优先级任务的执行和约一秒的系统时钟 idle 采样比例；不是精确 CPU 占用测量。同优先级尚未测量，默认和真机仍为轮询。 |
| CLI-017 | A | QEMU 专用中断接收诊断：验证启动前输入、无 DTB 和有效 DTB 下交互、长输入恢复及 64 次间隔输入唤醒；拒绝错误或缺失的 UART 中断参数；接收端暂停时 255 字节可读，256 和 1024 字节返回溢出错误。 |
| CLI-018 | A | 实际shell循环/解析/分发的可选扩展表：元数据/名称/16项上限及内建/重复冲突拒绝，help/--help/发现、空/禁用表、引号/参数上限和无副作用的错误返回通过。QEMU普通shell输入回归通过；扩展handler是模型，不替代具体硬件命令验收。 |

## 6. Shell 系统命令

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| SYS-001 | M | `version`、`uname` → 输出版本及系统/机器信息，非空且与构建配置一致。 |
| SYS-002 | M | 连续两次 `uptime`，间隔至少 1 秒 → 第二次数值大于第一次，不倒退。 |
| SYS-003 | M | `meminfo` → 输出堆总量、已用、空闲及最大空闲块；总量非零，空闲块不超过空闲量。 |
| SYS-004 | M | `clear` → 输出终端清屏控制序列，后续提示符与命令仍可用。 |
| SYS-005 | M | `pwd extra`、`uptime extra`、`reboot extra` → 显示用法，不执行不匹配的操作；最后一项不得复位。 |
| SYS-006 | A | G0 的受控复位测试运行 `reboot` → 重新启动并再次看到 shell；不能据此推断写入数据已经同步。 |
| SYS-007 | D | 定时器停止、`clock_gettime` 或堆统计失败注入 → 对应命令明确报告失败，不输出虚假的成功数值。 |

## 7. 目录、文件与路径命令

默认使用手工 QEMU TMPFS 会话和 `/reg`。每行单独重置夹具；涉及非空
文件内容的用例使用 FAT 测试环境或新增诊断夹具，不能用 shell 重定向。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| FS-001 | M | `pwd`、`cd /reg`、`pwd` → 最后输出 `/reg`；`cd /missing` 报错且工作目录不变。 |
| FS-002 | M | `mkdir /reg/d`，再 `mkdir /reg/d` → 首次成功，第二次报告已存在。 |
| FS-003 | M | `touch /reg/a`、`ls /reg` → 列出 `a`；再次 `touch` 保留文件。TMPFS 不承诺更新时间戳。 |
| FS-004 | M | 先 `touch /reg/a`，再 `cat /reg/a` → 空文件无内容且无错误；`cat /reg/missing` → 报不存在，shell 继续运行。 |
| FS-005 | M | 创建 `/reg/.hidden` 和 `/reg/visible`，执行 `ls /reg` → 默认显示 `visible`，不显示隐藏项。 |
| FS-006 | M | 先 `touch /reg/a`，再 `cp /reg/a /reg/b`、`ls /reg` → 源和副本均存在；空文件副本可正常打开。 |
| FS-007 | M | 先 `touch /reg/a`，再 `cp /reg/a /reg/a`、`cp /reg/missing /reg/b` → 报错，不破坏原文件。 |
| FS-007A | A | G0 TMPFS 中将空文件复制到已有的不同空文件及新目标 → 成功；复制自身及连续斜杠别名 → EINVAL。主机端 `fs/run_identity_tests.sh` 另检查无效描述符、ENOSYS、错误透传及引用释放；不以桩代替真实文件系统验证。 |
| FS-008 | M | 先 `touch /reg/a`，再 `mv /reg/a /reg/b`（目标不存在）→ 旧名消失、新名可见。 |
| FS-009 | M | 在 TMPFS 创建 `/reg/a`、`/reg/b` 后 `mv /reg/a /reg/b` → 报不支持替换或相应错误，两个已有文件仍可访问。 |
| FS-010 | M | 先 `touch /reg/a`，再 `rm /reg/a` → 文件不再存在；再次 `rm /reg/a` 报错，`rm -f /reg/a` 不报不存在。 |
| FS-010A | A | G0 输入 `rm -f --invalid rm-keep` → 报用法且保留目标；`rm -f` 忽略不存在的文件，`rm -f -- -flag` 可删除横线开头的文件。 |
| FS-011 | M | 创建空目录 `/reg/d`，`rm /reg/d` → 拒绝；`rmdir /reg/d` → 成功；重建该目录并创建子文件，执行 `rmdir /reg/d` → 报错，子项保留。 |
| FS-012 | M | `basename /reg/file.txt .txt`、`dirname /reg/file.txt`、`basename /` → 分别输出 `file`、`/reg`、`/`。 |
| FS-013 | M | 依次创建 `/reg/d`、`/reg/d/sub` 与空文件 `/reg/d/a`，执行 `tree /reg/d` → 显示层次、1 个子目录和 1 个文件，无错误。 |
| FS-014 | A | G0 在 TMPFS 非空当前目录分别执行 `tree`、`tree .`、`tree ./branch`、`tree ../reg` → 展示预期树及计数；非目录路径报错，不影响后续命令。G2 另检查 FAT 当前目录和相对路径。此项不覆盖其他命令的路径解析。 |
| FS-015 | M | 先 `touch /reg/a`、`mkdir /reg/d`，再执行 `tree /missing`、`tree /reg/a`、`tree /reg/d extra` → 分别报告不存在、非目录、用法错误，shell 继续运行。 |
| FS-016 | M | 先创建 `/reg/d`，再建 `/reg/d/.hidden` 并执行 `tree /reg/d` → 默认不列出隐藏项，计数不包含该项。 |
| FS-017 | D | 准备有符号链接的夹具 → `tree` 展示后代链接但不递归跟随；显式指定目录链接按文件系统解析。 |
| FS-018 | D | 制造深层目录、长路径、目录读取失败或内存不足 → 明确报告错误并标记结果不完整，句柄和分配得到释放。 |
| FS-019 | D | 非空文件复制后逐字节比较；注入读取、写入、关闭失败和空间耗尽 → 返回可见错误，检查目标截断/部分内容并如实记录当前语义。 |
| FS-020 | D | 传相对路径、`.`、`..`、多余分隔符和路径上限边界给文件命令 → 结果与定义的路径解析一致，不误操作其他文件。当前自动范围见 FS-020A–E；任意挂载拓扑、并发路径替换和保护模式仍待测。 |
| FS-020A | A | G0 TMPFS 中创建带叶文件的目录，`ls /paths//dir///` → 正确列出叶文件；`touch /paths/dir///new` 后用规范路径打开成功；普通文件后加多个斜杠仍报 ENOTDIR，缺失目录后加多个斜杠仍报 ENOENT。 |
| FS-020B | A | G0 TMPFS 中列出目录的 `.`/`..`，通过点父路径创建文件并从相对路径读取 → 与规范路径访问相同；目录和叶文件保持完整。 |
| FS-020C | A | G0 通过 `/dev/../paths` 访问根目录文件，缺失目录和普通文件后接 `/../new` 创建 → overlay 穿越成功；错误前缀分别报 ENOENT/ENOTDIR，不在被消除的前缀之外创建文件。 |
| FS-020D | A | G0 删除或移动末尾 `.`/`..` 目录 → `rmdir` 分别报 EINVAL/ENOTEMPTY、`rm` 报 EISDIR、`mv` 拒绝；真实目录与源文件保留。合法点父路径 mkdir/rmdir/touch/mv/rm 成功，普通文件尾斜杠仍报 ENOTDIR。 |
| FS-020E | A | 主机 `fs/run_path_tests.sh` 验证根钳制、相对路径、目录符号链接父级、普通末尾链接不跟随及 PATH_MAX 边界；分别注入两处分配失败并改变 errno → 返回 ENOMEM、原 errno 保持且无泄漏；目录查询不在 inode 锁内，前缀失败不继续搜索。链接查询使用桩，不代表真机符号链接验收。 |
| FS-021 | D | 耗尽文件描述符并重复打开/关闭 → 返回明确资源错误；释放后能重新打开，不泄漏句柄。 |

## 8. 设备树与地址转换

以下 G0 的设备树脚本还编译运行主机端解析及堆边界测试；具体用例见
[`dtinfo/`](./dtinfo/)。QEMU 显示的是加载的 DTB 描述，不是硬件探测。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| DT-001 | A | G0 用 fixture 执行完整 `dtinfo` → 与同一 DTB 的 `dtc` 输出比较一致。 |
| DT-002 | A | 查询 fixture 子节点 → 子树内容和缩进与 `dtc` 对应部分一致。 |
| DT-003 | M | `dtinfo --summary` → 输出模型、兼容串、CPU 节点、内存及子节点摘要，不把节点数当作运行核心数。 |
| DT-004 | M | `dtinfo /no-such-node`、不支持的参数组合 → 显示明确错误/用法，shell 继续运行。 |
| DT-005 | A | 输入被截断或结构非法的 DTB 夹具 → 返回错误，不越界读取。 |
| DT-006 | A | 节点不存在、属性不存在、长度非法及不可用父节点 → 返回对应错误或不可用，不将错误当作有效资源。 |
| DT-007 | A | 简单总线的 `reg` 经过 `ranges` 转换 → 与 fixture 给定的根物理地址及完整范围一致。 |
| DT-008 | A | 空 `ranges`、缺失 `ranges`、不匹配范围及地址/长度溢出 → 分别按恒等或失败语义处理，不发生回绕。 |
| DT-009 | D | 根和多级总线使用 1/2 个地址单元、0/1/2 个大小单元及非法单元数 → 逐项核对解析值或明确拒绝。 |
| DT-010 | D | 修改 `dma-ranges` 与 `ranges` 为不同值 → CPU 地址转换不将 DMA 范围误作普通地址映射。 |
| DT-011 | A | 固定 console 节点禁用、兼容串错误、寄存器不在映射区域 → 不注册该 DTB 指定设备并报告错误。 |
| DT-012 | A | G0 控制台 DTB 测试运行无已注册 DTB 场景 → 输出配置地址 fallback 提示；不得把 QEMU fallback 当作真机安全保证。 |
| DT-013 | D | 对畸形 DTB 做可复现的边界/模糊输入测试，在主机 sanitizer 下运行 → 不越界、崩溃或无限循环，保留失败种子。 |
| DT-014 | D | 单独破坏 DTB 头部字段及大小 → 返回错误，不越界读取；不把截断或结构损坏用例当成已覆盖所有头字段。 |
| DT-015 | A | `tests/dtinfo/run_genet_tests.sh`：GENET、MDIO 和 PHY 有效资源及缺失、歧义、越界、错误模式/中断 → 返回对应资源或拒绝且不修改输出。 |
| DT-016 | M | 真机 RAM 运行 `--genet-test` → 资源与实际 DTB 一致，诊断前后启动区不变并恢复 SD 启动；不将其视为网卡收发测试。 |
| DT-017 | A | `./tests/genet/run_mdio_tests.sh` → PHY 读取成功、参数错误、忙超时、读取失败及锁错误均符合预期；不依赖真实硬件。 |
| DT-018 | H | 在有恢复路径的真机 RAM 运行 `--genet-phy-test` → 资源有效，PHY ID 与状态读取成功；记录状态及镜像哈希，比较 MBR/系统分区并恢复 SD 启动。链路可能未连接，不能要求 `link=1`，亦不证明网络收发。 |
| DT-019 | A | `./tests/dtinfo/run_genet_tests.sh [实际启动.dtb]` → 非空 DMA 区间正确转换；越界、跨窗口、重叠物理或设备地址、溢出、IOMMU 和畸形窗口被拒绝，失败不改输出。实际 DTB 的重叠物理窗口不得任意选择。 |
| DT-020 | H | 有恢复路径时在真机 RAM 运行 `--genet-test` → `GENETDMATEST` 报告示例区间转换结果；核对实际 DTB、镜像哈希及启动区校验，恢复 SD 启动。地址示例不访问内存，不证明 DMA 或网络收发。 |
| DT-021 | A | `./tests/genet/run_mdio_tests.sh` → 快照仅对预期 GENET 地址读取修订、MAC 命令及 RX/TX DMA 控制寄存器，不写寄存器；无效输入不读取。调用者负责映射。 |
| DT-022 | H | 有恢复路径时在真机 RAM 运行 `--genet-phy-test` → 记录 `GENETREGTEST` 原始寄存器、启动方式和镜像哈希，比较启动区并恢复 SD 启动；启用位为零不证明 DMA 已排空。 |
| DT-023 | A | `./tests/genet/run_mdio_tests.sh` → 按共同能力解析 10/100/1000 Mb/s 半双工和全双工；强制模式、未完成协商、未知选择器、主从故障、读取错误及采样期间链路断开返回错误且不改输出。 |
| DT-024 | H | 真机连接已知对端，在 RAM 运行 `--genet-phy-test` → 记录 `GENETLINKTEST` 推算的速率和双工、对端配置及镜像哈希；比较启动区并恢复 SD 启动。断链或未协商时应报错，不代表数据收发通过。 |
| DT-025 | A/H | 主机桩测试重启协商的状态拒绝、MDIO 错误及超时；有恢复路径且允许短暂断链时，真机 RAM 运行 `--genet-phy-restart-test` → 观察协商重启或链路中断并恢复，核验启动区并恢复 SD 启动；不代表 MAC 收发通过。 |
| NET-001 | H | 在有恢复路径的真机 RAM 运行 `--net-test` → 创建两个 UDP 套接字，验证重复绑定被拒绝及关闭后的端口复用，输出 `NETTEST PASS error=0` 并进入 CLI；比较启动区并恢复 SD 启动。不代表网卡或网络收发可用。 |
| NET-002 | H | 在有恢复路径的真机 RAM 运行 `--loopback-test` → 输出 `NETTEST PASS` 和 `LOOPBACKTEST PASS`，校验 UDP 软件回环载荷，进入 CLI 并恢复 SD 启动；不代表 GENET 或物理网络可用。 |
| NET-003 | M | `./tests/loopback/run_tests.sh` → 验证软件回环注册、重复注册及失败重试，工作队列和网络锁错误、接口关闭与轮询；不模拟真实调度。 |
| RNG-001 | M/H | `./tests/rng200/run_tests.sh` 测试健康故障、超时、锁错误、设备短读及设备树资源拒绝；在真机 RAM 运行 `--rng200-test`，检查 `/dev/hwrng0` 读取、自检、CLI 和 SD 启动恢复。不是熵质量或密码学安全测试。 |
| RNG-002 | A/H | 默认关闭`RASPI4B_RNG200_SESSION`验证Pi 4B根/唯一RNG200/精确映射并提供受控会话：初始化只读原控制，活动期间拒绝第二会话和原始读取，仅从全零控制使能并读回；硬件健康、零/全一、连续重复字、超时、控制漂移及解锁失败不发布且保留FAULT；close/recover_close恢复原始低位并保留未知高位，读回不符或外部漂移拒绝覆盖。10份反向控制全部编译成功并被拒绝，完整RNG200回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制API ELF通过，普通镜像无会话入口；无熵池记账、熵质量评估、密码学认证或真机会话验收。 |
| RNG-003 | A/H | 默认关闭`RASPI4B_RNG200_RANDOM`用16个健康筛选RNG200字播种ChaCha20快速密钥擦除生成器，立即擦除种子并恢复原RNG200控制；`RASPI4B_RNG200_RANDOM_BOOT`显式在late init发布只读`/dev/random`、`/dev/urandom`，每次至多4096字节并支持O_NONBLOCK。RFC 8439/HChaCha20官方向量、确定性生成、回滚/忙关闭/锁及注册/卸载故障、原控制恢复均被测试；11份反向控制编译成功并被拒绝，完整RNG200回归、配置隔离、非boot ARM64普通ELF/镜像/强制十API ELF和boot镜像通过，非boot镜像无入口，boot调用链与arc4random→getrandom重定位已核对；尚无真机播种、熵质量估计、密码学认证、侧信道或长期/掉电验收。 |
| POWER-001 | A/H | 默认关闭 RASPI4B_PM_POWER_SESSION 把已初始化 firmware power provider 绑定为显式单域会话，调用者提供允许域掩码；初始化只快照，set 前核对漂移、SET 后强制 GET 确认，静默无效果/错误锁存 FAULT；健康 restore/close 拒绝覆盖外部漂移，recover_close 还原原状态且不重放 set。9 份反向控制编译成功并被拒绝，完整 power 回归、Pi 4B 配置隔离及真实 BSP ARM64 库/普通 ELF/镜像/强制 API ELF 通过，普通镜像无会话入口；无 boot 域切换、消费者静默、关键域白名单、功耗测量或真机验收。 |
| THERMAL-001 | M/H | `./tests/thermal/run_tests.sh` 测试有效位、10 位采样换算、溢出、只读 `/dev/thermal0` 文本和 DTB 节点/thermal zone 系数拒绝；真机 RAM 运行 `--thermal-test` 要求 `THERMALTEST PASS error=0`，核对直接与设备读数一致、合理范围、CLI 和 SD 启动恢复。不验证持续监控、告警/降频或 thermal 框架。 |
| THERMAL-002 | A/H | 默认关闭的RASPI4B_THERMAL_GUARD绑定已注册AVS传感器与协作worker，记录warning/critical/fault转换计数、最后温度/级别/动作；初始化不采样，start显式启动，recover/uninitialize委托并清零。RASPI4B_THERMAL_GUARD_BOOT显式在late init initialize+start并报告错误，无冷却/降频/硬件写。主机guard回归、配置隔离及ARM64 boot镜像通过；无真机长期温升、告警传输或冷却执行验收。 |
| THERMAL-003 | A/H | 只读thermal status在guard未启动时执行一次AVS读取，启动后读取guard快照而不访问硬件；输出guard计数/级别/最后动作或direct温度/raw，错误原样传播且不接受写操作。thermal service/shell主机回归、配置隔离和GUARD_BOOT+CLI ARM64镜像通过，镜像含命令和service_start且nm -u为空；无真机命令执行、冷却/降频或长期温升验收。 |
| THERMAL-004 | A/H | `RASPI4B_THERMAL_GUARD`新增可选action回调，只在entered normal/warning/critical/fault时于临界区外调用，记录action_failures和last_action_error而不停止采样；默认关闭的`RASPI4B_THERMAL_FREQUENCY`将normal/warning映射同档、critical或sensor fault映射CPU critical，其余动作不改频，CPU错误原样返回并保留控制器/会话FAULT。9份反向控制编译后由断言拒绝，完整thermal回归、配置隔离及启用组合的ARM64构建通过，编入909个唯一源文件，普通ELF无自动guard/CPU改频调用，普通/强制API ELF无未解析符号；尚无真实升温降频、电压/功耗、冷却器或长期验收，`hardware_verified=false`。 |
| THERMAL-005 | A/H | `raspi4b_thermal_frequency`组合CPU频率控制器与guard，initialize不采样/不改频，start先取得原频率再启动guard，失败按反向顺序回滚并保留不确定FAULT，stop/recover先停guard再停止或恢复CPU，成功才清除组合状态；`RASPI4B_THERMAL_FREQUENCY_BOOT`显式late-init以1.5GHz/1GHz/600MHz和80/75/85/80°C启动组合，原频率越界则拒绝且无写入，不与guard-only boot并存。11份反向控制编译后由断言拒绝，组合顺序/故障模型和配置隔离通过，启用BOOT的ARM64普通镜像编入909个唯一源文件并包含真实调用链，普通/强制API ELF无未解析符号；尚无真机升温降频、电压/功耗、冷却器或长期验收，`hardware_verified=false`。 |
| FWFIRM-001 | M/H | `./tests/firmware/run_tests.sh` 覆盖 firmware expgpio 请求/响应校验、LED/regulator 极性状态、DTB 发现与拒绝路径；真机 RAM `--firmware-test` 要求 `FWFIRMTEST PASS error=0`，核对 8 线 expgpio、ACT/PWR 只读状态、SD IO/SD VCC 电压与 5 个调节器节点，并恢复 SD 启动。不验证 GPIO/regulator 写入。 |
| FWFIRM-002 | A/H | 默认关闭`RASPI4B_LED_CONTROL`仅在ACT已为GPIO42输出、PWR已为expgpio输出时打开显式会话；快照原始逻辑状态，写入后回读核对，拒绝重复会话/活动时重新发现，关闭尝试恢复两灯并在失败时保留会话。6份反向控制被拒绝，固件/GPIO回归、配置依赖拒绝及真实BSP ARM64库/普通ELF/镜像/强制四API ELF通过，普通镜像无LED控制入口或调用；尚无LED真机写入、触发器或亮度验收。 |
| FWFIRM-003 | A/H | 默认关闭`RASPI4B_LED_CLI`注册`leds status|open|restore|act/pwr on|off`，status只读、open显式开会话、参数与下层错误传播、restore失败保留会话供重试；6份反向控制被拒绝，完整firmware回归、配置依赖拒绝及ARM64实际镜像通过，`sinxos_shell_main`不直接调用LED API，只注册命令；真机仍需人工执行确认。 |
| FWFIRM-004 | A/H | 默认关闭`RPI_OTP`/`RASPI4B_OTP_RESOURCES`/`RASPI4B_OTP`只读解析Pi 4B `/soc/nvmem`的otp/customer/private 3个rpi-otp节点，拒绝错误firmware phandle、重复block、越界字数、未知活动OTP及QEMU/SMP；GET_USER_OTP按128字节mailbox份额每post最多23字，所有响应成功后发布，短响应/超时/分配失败不改输出。7份反向控制被拒绝，完整nvmem回归、配置依赖拒绝及真实BSP ARM64库/普通镜像/强制四API ELF通过，普通镜像无OTP入口；无OTP写路径、节点或真机读取验收。 |
| FWFIRM-005 | A/H | 默认关闭`RASPI4B_OTP_CLI`注册`otp open|status|close|probe otp|cust|priv`，probe只读整块、输出字节/非零计数并在释放前擦除缓冲；6份反向控制被拒绝，完整nvmem回归、配置依赖拒绝及ARM64实际镜像通过，`sinxos_shell_main`不直接调用OTP API，只注册命令；无OTP内容打印、写命令或真机读取验收。 |
| CLOCK-001 | M/H | `./tests/clock/run_tests.sh` 覆盖 CPRMAN PLL/分频/父源与固件 clock/reset 协议及 DTB 拒绝路径；真机 RAM `--firmware-test` 要求 `CLOCKTEST PASS error=0`，核对 54 MHz 振荡器、CPRMAN 与固件 UART/EMMC2 配置频率一致、只读访问并恢复 SD 启动；不验证改频/门控或 USB 复位执行。 |
| CLOCK-002 | A/H | CPRMAN PCM clock31事务核心仅接受xosc(1)/PLLD_PER(6)及可由12.12定点精确表达的BCLK，拒绝近似/越界/错误源；停止态先写CTL、等待BUSY、写DIV、启用并读回，失败恢复原配置，支持stop/restore/recover、漂移/FAULT隔离及通用get_clock观察，旧通用enable明确ENOTSUP。22错误源码编译断言拒绝，原CPRMAN/gate/firmware/板级回归、配置隔离及ARM64真实库/普通镜像/强制7 API ELF通过。无真实父PLL/provider、MASH抖动/波形验收或I²S总线接入。 |
| CLOCK-003 | A/H | CPRMAN固定父源租约只接受禁用且非VPU/PCM时钟，从54MHz常驻振荡器(source1)配置不超过上界的最快可表示速率；保存原CTL/DIV，租约期间拒绝第二租约/通用enable/回调替换，健康release或失败恢复还原原状态，未文档化漂移保留FAULT。5份反向控制被拒绝，完整clock回归及ARM64普通ELF/镜像/强制二API ELF通过，普通镜像无入口；无PWM平台适配器、GPIO/消费者/电源所有权或真机频率波形验收。 |
| CLOCK-002 | A/H | VPU 没有普通 ENABLE 位，30 个 mux/PLL channel/gate 组合及 oscillator/未知源/CM 零分频边界核对读取语义；PLL channel 零编码为 256，CM 零编码仍未知，通用 enable 对 VPU 固定拒绝且寄存器不变。三种隔离反向源码编译成功且被断言拒绝，ARM64 实际链接通过；尚无 VPU 真机动态采样或稳定时钟 lease，不能以旧 UART/EMMC2 PASS 替代。 |
| CLOCK-003 | A/H | gate 设备模型 124 个故障/时钟用例核对密码、读回、屏障、分频范围、MASH、BUSY 不起/不落、部分写/丢写、外部字段变化、停止后恢复 DIV/CTL、FAULT 保留及显式恢复；BSP 重新发现不得丢失故障快照。四种反向控制均编译成功并被断言拒绝。WLAN 模型覆盖 74 个冷时钟失败边界及沿用 250 MHz 时钟，ARM64 runtime 链接通过；无新增真机 gate/时钟归还/父源 lease 或 BSC 波形验收。 |
| CLOCK-004 | A/H | 固件 limits 29 个用例验证 max/min/current/min/max 五查询及变化/范围/响应/逐步失败；板级 VPU 前后观测 24 个用例验证动态范围、64 位越界、早/迟 fault 和失败输出不变。两种忽略范围检查的反向控制被断言拒绝。真机只新增 `CORECLOCKINFO ... lease=none` 信息行，尚待上板；观测不授予持续上界保证，不构成 I²C 准入。 |
| CLOCK-005 | A/H | 默认关闭BCM2835_AUX_GATE以共享控制器和三个独立租约管理AUX_ENABLES，保留其他位/未知高位；读改写写后核对，失败不盲回滚，恢复只允许故障租约且先证明非拥有位未漂移。覆盖原位已启用、写前/写后/回读错误、外部漂移、恢复重试、先恢复后释放与注销保护。9份错误源码编译拒绝，配置隔离及ARM64真实库/普通镜像/强制8 API通过；无真实外设或硬件门控验收。 |
| CLOCK-006 | A/H | `firmware_clock_get_measured_rate`读取0x30047实测频率；`firmware_clock_set_rate`先用五查询limits检查请求范围，再发送0x38002并要求SET回显非零、GET配置频率一致且仍在范围内，固件钳制时发布实际配置值；SET响应畸形/ID错误/零值或写后GET失败报EUCLEAN、回显不一致EAGAIN、越界ERANGE，失败不改输出，不伪装为lease或自动回滚。板级入口验证DTB mailbox已初始化且CPRMAN无FAULT，boot/selftest/observe不调用改频。34组时钟模型、板级模型、16份编译后断言拒绝反向控制、完整clock/配置隔离及ARM64普通/强制四API ELF通过；尚无真实改频、热保护、并发或DVFS验收，`hardware_verified=false`。 |
| CLOCK-007 | A/H | `firmware_clock_session`为每个固件clock ID提供互斥所有权和范围准入，acquire只读保存原频率，set只提交范围内目标并要求确认值仍在范围，任何写入/确认错误锁存FAULT；release/recover必须恢复精确原频率，恢复失败保留所有权。`RASPI4B_CPU_FREQUENCY`把ARM clock映射到original/normal/warning/critical，warning/critical确认频率不得高于目标，original必须精确，安全边界或恢复失败进入FAULT并保留会话/控制器恢复路径。18份反向控制编译后由断言拒绝，完整clock回归、配置隔离及启用新Kconfig的ARM64构建通过，普通ELF无自动改频调用，普通/强制15 API ELF无未解析符号。尚无真实CPU频率/电压/功耗/热保护联调，`hardware_verified=false`。 |
| CLOCK-008 | A/H | `FIRMWARE_CLOCK`新增`SET_CLOCK_STATE`（0x38001）两字请求，要求SET响应长度/ID正确、bit1不存在返回ENODEV、保留位为零、回显状态一致，并以紧邻GET再确认；`firmware_clock_state_session`在共享rate/state全局owner下acquire快照、set前漂移检查、写入/确认失败锁存FAULT、restore恢复原状态、recover_close不重放请求。六份源码反向控制均编译后被断言拒绝，完整clock回归和ARM64构建通过；尚无真实clock gate切换、共享所有权并发或真机验收，`hardware_verified=false`。 |
| SDIO-001 | A/H | `./tests/mmc/run_tests.sh` 覆盖 CMD5/52/53、字节/块模式、R5 错误和复位及总线宽度回滚；`--sdio-cmd53-test` 校验核心 ID，`--sdio-data-test` 要求 `block=1 rejected=1 recovery=1 wide=1 restored=1`。真机验证单/多块读取、范围错误后的通信恢复与 4 位读取；仍不验证成功数据写入、DMA/中断或无线固件。 |
| HW-001 | A/H | `python3 -m unittest discover -s tests -p test_rpi4b_hardware_ram_unit.py` 覆盖 ping 和传输重试、校验失败、未知状态、意外重启检测和恢复；按测试说明在专用测试卡上运行 `test_rpi4b_hardware_ram.py` 验证 RAM 启动及 SD 恢复。 |
| CACHE-001 | A/H | `./tests/test_rpi4b_build_config.sh` 与 `./tests/genet/run_mdio_tests.sh` 检查缓存配置和诊断异常；`--genet-phy-test` 真机 RAM 镜像需输出 `GENETCACHETEST PASS`、`GENETGEOMETRYTEST PASS` 和 `GENETDMABUFTEST PASS`，不视为 DMA 一致性验证。 |
| GENET-MAC-001 | A/H | `./tests/dtinfo/run_genet_tests.sh` 检查 MAC 地址优先级及无效地址；`--genet-phy-test` 真机 RAM 镜像需输出 `GENETMACTEST PASS` 和 `GENETDMASTATUS PASS`，不配置 MAC 或 DMA。 |
| GENET-MAC-002 | A/H | `./tests/genet/run_mdio_tests.sh` 检查 MAC 寄存器写入及失败恢复；`--genet-mac-write-test` 真机 RAM 镜像需输出 `GENETMACWRITETEST PASS`，并确认恢复原 SD 启动。 |
| GENET-MAC-003 | A/H | 同一主机测试覆盖 10/100 Mbps 半/全双工及 1000 Mbps 全双工的 command 配置，拒绝无效输入、运行中或软件复位状态，验证其他位保留、写入故障回滚和恢复失败。`--genet-mac-write-test` 真机临时配置协商速率及另一速率，每次读回并恢复，输出 `GENETMACLINKTEST PASS` 且 SD 启动区 CRC 不变；不验证 RGMII、pause 协商或报文收发。 |
| GENET-MAC-004 | A/H | `./tests/genet/run_mdio_tests.sh` 验证停止状态下 GENET v5 RGMII-RXID 的 port/OOB 配置、设置 `ID_MODE_DIS` 并清除 `OOB_DISABLE`、无关位保留、配置及恢复写入失败；`--genet-rgmii-test` 真机需输出 `GENETRGMIITEST PASS mode=rgmii-rxid error=0` 并恢复原 SD 启动，启动区 CRC 不变。不验证 PHY 初始化、电气时序或报文收发。 |
| GENET-PHY-001 | A/H | `./tests/genet/run_mdio_tests.sh` 检查软复位及重启超时、能力缺失、写入/回读失败、回滚失败、恢复失败和链路等待边界；`--genet-phy-init-test` 真机 RAM 镜像需输出 `GENETPHYINITTEST PASS`，记录原 BMCR/ANAR/1000BASE-T 寄存器及协商链路，确认恢复原 SD 启动且启动区 CRC 不变。不验证冷启动时钟/引脚、快照外 PHY 配置、MAC/DMA 或报文收发。 |
| GENET-DMA-001 | A/H | `./tests/genet/run_mdio_tests.sh` 检查停止顺序、轮询边界及失败路径；`--genet-dma-stop-test` 真机 RAM 镜像需输出 `GENETDMASTOPTEST PASS`，只验证已停用状态。 |
| GENET-DMA-002 | A/H | `./tests/genet/run_mdio_tests.sh` 验证 UMAC 准备、ring-16 描述符与索引、缓存维护、启动/发送/接收/消费及超时错误路径，以及 MAC 环回快照和保护；`--genet-dma-loopback-test` 真机 RAM 镜像需输出 `GENETLOOPBACKTEST PASS tx=60 rx=60 speed=1000 full=1 error=0`，逐字节校验内部 MAC 环回 60 字节帧，恢复 MAC/链路/RGMII 和原 SD 启动且启动区 CRC 不变。不验证物理 RGMII/PHY 报文、中断、在途停机、缓冲区回收或网络栈。 |
| GENET-IRQ-001 | A/H | 公共 IRQ mask/pending、描述符和错误路径主机测试；`--genet-irq-test` 第二轮真机 513 次 ARP 往返及 IRQ189 收发、两次 ring 回绕和停机通过。保留首轮 226/225 超时记录，两轮间仅增加诊断，不能声明历史失败已修复。 |
| GENET-NET-001 | A/H | 公共网卡测试覆盖单 IRQ 65 帧积压重排队、坏帧后恢复、队列/网络锁/IRQ 故障、超时及启停；`--genet-net-100m-test` 与 `rpi4b_udp_echo.py` 真机要求 529 次 UDP 无重传全部匹配、236464 字节、两轮启停、无 UDP 校验和错误、恢复原千兆广告，SD CRC 不变并恢复。最终真机通过且对端接收错误无增量。 |
| GENET-NET-002 | H | `--genet-net-test` 千兆压力保留失败：四轮发送/匹配 178/177、360/359、308/307、103/102，部分轮次对端 CRC 增加；最新轮在 U-Boot 下载及 UDP 区间均有错误，根因未隔离，不能以重传视为通过。 |
| UART-HW-IRQ-001 | A/H | `bash tests/serial/run_tests.sh` 验证有界 RX FIFO/软件缓冲、错误一次上报、通知失败及停用；`--uart-irq-test` 配合 runner 的同名选项完成 32×128 字节挑战，真机 `bytes=4096 irq=256 error=0`、后续 shell/reboot、SD CRC 与恢复通过。通用 termios、TX IRQ、流控和其他 UART 未覆盖。 |
| UART-002 | A/H | 默认关闭的`RASPI4B_UART_RESOURCES`只读校验启用PL011 UART2..5：精确0x200映射、共享level-high GIC153、CPRMAN clock19/20及名称顺序、PrimeCell ID、ALT4 TX/RX或四针TX/RX/CTS/RTS（反序排序）、pull约束、pinctrl/GPIO/MMIO冲突，拒绝disabled/未知索引/DMA/错误拓扑。11份反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制一API ELF通过，普通镜像无入口；不访问MMIO或取得资源，无通用UART/真机收发验收。 |
| UART-003 | A/H | 默认关闭的`PL011_UART`提供独占PL011停止态快照、8N1/FIFO与可选自动RTS/CTS、2%波特率误差、CTS约束TX、RX错误整段清零、绝对期限与冻结/倒退时源预算。停止/失败经FEN边沿清空FIFO；restore核对漂移并按IFLS先于原CR恢复，FAULT仅由owner修复后显式recover清除且不重放数据。独立模型覆盖分频、初始化拒绝、流控、超时、MMIO/清理失败、漂移、中断和生命周期；14份反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/强制十API ELF通过，普通镜像无入口；未接clock/IRQ/pin provider或真机收发。 |
| UART-004 | A/H | 默认关闭的`RASPI4B_UART_BUS`/`RASPI4B_UART_CLOCK`组合已验证资源、共享pinctrl ALT4租约、轮询PL011核心与CPRMAN平台：两针拒绝流控，四针允许RTS/CTS，数据前核对pin，故障按核心→pin→平台顺序保留，核心故障可在线recover，漂移/清理失败走recover_close。时钟器前后只读核对调用者持续APB范围，固定clock19租约失败/释放保留状态且拒绝冒用既有租约。14份新反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/强制十一API ELF通过，普通镜像无入口；无全局实例、GIC153 IRQ、OS节点或真机收发。 |
| UART-005 | A/H | 默认关闭的`RASPI4B_UART_BOARD`绑定当前FDT、全局CPRMAN/受限pinctrl、direct 0x200 MMIO、ARM Generic Timer和clock19/20适配器，显式构造resident对象并提供configure/收发/stop/restore/recover/close/status；验证provider/映射、部分取得回滚、pin apply、CTS超时恢复、pin漂移、clock释放失败、中断上下文和全局入口。7份反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/强制十二板级API ELF通过，普通镜像无入口；仍无自动boot实例、GIC153消费、OS节点或真机收发。 |
| UART-006 | A/H | 默认关闭的`RASPI4B_UART_IRQ`独占共享level-high GIC153，为DTB启用UART2..5登记pending/handle/quiesce，首次attach安装唯一handler，未覆盖实例禁止enable，按序分派；pending/handle失败屏蔽GIC并锁存FAULT，detach须静默且MIS清零，最后槽位解除handler，recover_close不重放或重新使能。8份反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/强制七API ELF通过，普通镜像无入口；不含PL011 MMIO/IMSC/RX队列或板级handler，无真机中断验收。 |
| UART-007 | A/H | 默认关闭的`RASPI4B_UART_RX_IRQ`把活动板级PL011、PL011_RX 255字节环与共享GIC153组合；支持已使能线上热挂接、IMSC精确RX/RT核查、坏字节/溢出/通知、通知失败屏蔽、IMSC全零/ICR RTIM静默、绝对期限/冻结倒退时源和整段清缓冲，要求owner恢复后释放receiver。9份RX+1份热挂接反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/强制六RX API ELF通过，普通镜像无入口；无自动boot/OS阻塞、termios或真机GIC/串口验收。 |
| UART-008 | A/H | 默认关闭的`PL011_UART_DEV`通过完整lower回调提供0666独占raw设备，验证路径/回调/复用拒绝、显式配置与状态、4096字节读写/flush、别名/回绕/位置边界、写/flush/配置故障锁存、读超时/行错误可重试与EUCLEAN锁存、close恢复、注册/注销/锁故障和中断上下文。11份反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/强制两设备API ELF通过，普通镜像无入口；无板级lower、自动boot、termios/poll/阻塞/TX IRQ或真机节点验收。 |
| UART-009 | A/H | UART2..5共享`raspi4b_uart_clock`按消费者位只取得一次CPRMAN clock19，后续消费者复核APB并共享实际频率；release移除对应位，最后释放才恢复clock19，APB失败保留reconcile状态供幂等重试。板级provider可注入同adapter并正确报告/释放。10份反向控制编译后被拒绝，完整serial回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/强制十三板级/时钟API ELF通过，普通镜像无入口；无多实例并发、共享IRQ整体恢复或真机时钟/串口验收。 |
| UART-010 | A/H | 默认关闭的`RASPI4B_UART_MANAGER`组合共享clock19/20、共享GIC153、UART2..5独立board/RX和`/dev/ttyS2..5`；逐启用实例确认`IMSC==0`和静默覆盖，验证初始化顺序与部分失败回滚、configure/read/write/flush/restore、局部与整组故障恢复、已打开流FAULT隔离、整组关闭预检、清理失败重试及中断上下文。管理器、静默覆盖和`pl011_uart_dev_recover_close`共22份反向控制编译后被拒绝；完整serial、Pi 4B配置隔离、UART QEMU及真实BSP ARM64普通ELF/raw镜像/强制六管理器API ELF通过，普通镜像无管理入口、强制ELF `nm -u`为空。尚无自动boot、termios/阻塞唤醒/poll/行规则、TX IRQ/DMA、实际启用UART2..5的DTB或真实GIC153/CTS-RTS/串口对端验收，`hardware_verified=false`。 |
| UART-011 | A/H | 默认关闭的`RASPI4B_UART_MANAGER_BOOT`在固件/CPRMAN初始化后用48 MHz上限及250..500 MHz APB范围启动唯一管理器并注册FDT已启用设备的原始独占节点；不配置流、不发数据。验证重复启动、无关通知、干净/保留失败、自动recover_close、清理失败返回`-EUCLEAN`及显式重试、关闭/状态传播。7份boot反向控制编译后被拒绝；完整serial、Pi 4B配置隔离、真实BSP ARM64普通ELF实际board-init调用链及强制四boot API ELF通过，强制ELF `nm -u`为空。默认镜像未启用，真实DTB未启用UART2..5，无termios/阻塞/poll/TX IRQ/DMA或真机GIC/串口验收，`hardware_verified=false`。 |
| UART-012 | A/H | 扩展`pl011_uart_dev`独占设备`poll`与IRQ安全`pl011_uart_dev_signal`：按读写权限报告`POLLOUT`/软件环`POLLIN`，未配置或FAULT报告`POLLERR`，lower ready失败锁存故障；单一waiter、等待中关闭拒绝、错误teardown和必填回调均有覆盖。管理器接入RX通知，将用户钩子失败映射为`POLLERR`，就绪查询只读软件环并拒绝共享/board/RX故障。10份poll/ready反向控制编译后被拒绝；完整serial/video及真实BSP ARM64普通ELF实际poll路径/强制API ELF通过，强制ELF `nm -u`为空。仍无termios、阻塞read/write唤醒、行规则、TX IRQ/DMA或真机poll/串口验收，`hardware_verified=false`。 |
| UART-013 | A/H | `pl011_uart_dev`空读在阻塞模式下释放互斥锁并按configured timeout等待RX信号量，IRQ安全通知仅提交一个token；唤醒重查ready/configured/fault，O_NONBLOCK空读返回EAGAIN，超时/EINTR/ready故障清零整段缓冲。等待中close/unregister/recover_close拒绝拆除，信号量初始化失败不发布节点，管理器传播唤醒提交失败。12份反向控制编译后被拒绝；完整serial、真实BSP ARM64普通ELF实际等待路径/nxsem_tickwait及强制API ELF通过。非空O_NONBLOCK、部分raw读、termios/VMIN/VTIME、行规则、阻塞写或真机验收仍未覆盖，`hardware_verified=false`。 |
| UART-014 | A/H | `pl011_uart_dev`增加原始模式termios：TCGETS/TCSETS/TCSETSW/TCSETSF/TCFLSH/TCDRN，默认115200 8N1且open不改硬件；校验指针/重叠、iflag/oflag/lflag零、CS8+CREAD/CLOCAL、拒绝校验/停止位/非对称流控、VMIN=1/VTIME=0及速率/BOTHER映射。TCSETSW先drain、TCSETSF先discard/drain，TCFLSH/TCDRN和故障锁存恢复均有覆盖；PL011_RX增加临界区有界FIFO/软件环flush，失败保留软件环，板级RX/管理器检查故障并桥接discard。15份反向控制编译后被拒绝；完整serial、真实BSP ARM64普通ELF ioctl/flush路径及强制ELF链接四个标准termios入口通过。仍无行规则/信号/回显、可变VMIN/VTIME、5..7位/校验/停止位、独立速率、软件流控、阻塞写或真机termios验收，`hardware_verified=false`。 |
| UART-015 | A/H | PL011 raw read按单字节消费并返回短读：VMIN>0先等阈值，VMIN=0/VTIME=0立即返回，VMIN=0/VTIME>0按deciseconds计时，VMIN>0/VTIME>0逐字节重置interbyte timer；O_NONBLOCK有数据即短读，timeout为外层安全边界，超时/EINTR保留已读部分。模型覆盖阈值、定时tick、VMIN>length、部分返回、ready耗尽和termios回读；10份反向控制编译后被拒绝，完整serial及真实BSP ARM64普通ELF read_raw_locked/定时路径与强制API ELF通过。仍无阻塞写、行规则/信号/回显、校验/停止位、软件流控或真机验收，`hardware_verified=false`。 |
| UART-016 | A/H | PL011核心/总线/板级新增TX/CTS只读就绪和单字节FIFO入口，背压不锁存；字符设备逐字节写，O_NONBLOCK返回部分或EAGAIN，阻塞模式释放互斥锁以1-tick睡眠重试到可写/超时/EINTR，成功表示进入FIFO而tcdrain负责发送完成。等待中close/unregister/recover_close和配置ioctl拒绝，硬件错误保留部分计数并锁存，poll POLLOUT查询真实背压。13份反向控制编译后被拒绝；完整serial/video、真实BSP ARM64普通ELF实际实现路径及强制API ELF通过。尚缺TX IRQ事件唤醒、DMA、行规则/信号/回显、校验/停止位、软件流控或真机验收，`hardware_verified=false`。 |
| UART-017 | A/H | PL011_RX增加仅切换TXIM的掩码，共享GIC153 handler支持RX/RT与按需TX：仅FIFO满arm，事件先清TXIM/等待位再调用IRQ安全通知，未覆盖等待不接纳TX，quiesce/detach/recover_close清除两源。管理器复核pin/就绪后arm/cancel，设备tx_signal唤醒POLLOUT和write_wait，FIFO满阻塞写改事件等待，CTS/非满保留有界sleep-retry。14份反向控制编译后被拒绝；完整serial/video及真实BSP ARM64普通ELF实际TX路径/强制API ELF通过。尚无真实GIC153 TX中断或CTS modem事件验收，DMA/行规则/校验/软件流控仍未完成，`hardware_verified=false`。 |
| UART-018 | A/H | PL011_RX新增CTSMIM位掩码；共享GIC153按需接纳TXIM|CTSMIM，FIFO满优先TXIM，流控开启且CTS低时清旧状态后arm CTSMIM，事件先关两掩码、清ICR并核验MIS，quiesce/cancel清理两源，非事件背压保留有界重试。7份反向控制编译后被拒绝；完整serial/video及真实BSP ARM64普通ELF实际CTS mask/arm/handler路径与强制API ELF通过。尚无真实CTS/RTS接线电气或GIC153模数状态中断验收，DMA/行规则/校验/软件流控仍未完成，`hardware_verified=false`。 |
| UART-019 | A/H | PL011核心新增5..8位、无/偶/奇/stick校验、1/2停止位格式配置并映射WLEN/PEN/EPS/SPS/STP2，校验关闭时拒绝odd/stick，BSP/管理器透传；termios接受CS5..CS8/PARENB/PARODD/CSTOPB、拒绝独立PARODD/缺失CREAD或CLOCAL/未知标志，TCGETS回读且自定义配置重置8N1。10份反向控制编译后被拒绝；完整serial/video及真实BSP ARM64普通ELF实际格式路径/强制API ELF通过。尚无真机帧格式/break/CMSPAR termios验收，DMA/行规则/软件流控仍未完成，`hardware_verified=false`。 |
| UART-020 | A/H | PL011核心新增LCR.BRK启停/漂移读回，break期间拒绝TX写/flush，stop/restore/recover强制清BRK并支持故障恢复；设备实现TIOCSBRK/TIOCCBRK与TCSBRK/TCSBRKP（0→400ms，正值ms≤60s），先drain、释放锁定时并通过write_waiter阻止close/重配，结束必须清break。11份反向控制编译后被拒绝；完整serial/video、真实BSP ARM64普通ELF break路径及强制tcsendbreak ELF通过。尚无真实线缆/对端break验收，输入IGNBRK/BRKINT、DMA/软件流控/canonical未完成，`hardware_verified=false`。 |
| UART-021 | A/H | PL011核心新增modem状态与手动RTS：查询核对完整快照并读FR.CTS，自动RTSEn接管时`rts_known=false`；手动写入核对漂移、写后读回并更新缓存，自动流控返回EBUSY，读/写故障停机清FIFO并锁存FAULT。总线只在四针路线提供并在操作前check pin，两针统一ENOTSUP；板级与管理器桥接故障，正返回归一EIO。设备实现TIOCMGET及TIOCMSET/BIC/BIS，只暴露CTS/手动RTS并拒绝其他位；未配置EAGAIN、FAULT EUCLEAN、缺回调/ENOTSUP/EBUSY不锁存、硬件错误锁存。30份反向控制被拒绝；完整serial/video、Pi 4B配置隔离及ARM64普通ELF真实调用链/强制modem API ELF通过，两ELF无未解析符号。无真实CTS/RTS接线/波形/对端握手、DTR/DSR/DCD/RI、软件流控、DMA或真机验收，`hardware_verified=false`。 |
| UART-022 | A/H | PL011_RX增加临界区计数快照，分别统计DR.FE/PE/BE/OE、环溢出与正常接收字节；字符层新增Linux兼容`serial_icounter_struct`和`TIOCGICOUNT`，累计成功写入FIFO的TX字节并在INT_MAX饱和。板级RX新增独立modem等待所有者、route-filtered status/arm/disarm/counters，TX背压与modem等待可共享CTSMIM并分别通知，CTS采样到开中断窗口内翻转立即返回、停止清理且跨启停累计。字符设备新增独立信号量、`TIOCMIWAIT`仅接受CTS并按configured timeout有界等待，覆盖EINTR、超时后复核、取消失败、关闭/ioctl隔离；34份反向控制均编译成功并被断言拒绝，完整serial/video及Pi 4B配置隔离通过。真实BSP ARM64普通ELF保留共享处理/设备ioctl/管理器桥接且`nm -u`为空，强制6个新API ELF也无未解析符号。无真实四针CTS/GIC153快速脉冲/长期并发验收，`hardware_verified=false`。 |
| SDIO-HOST-IRQ-001 | A/H | `./tests/mmc/run_tests.sh` 检查提前/合并完成、2048 次快速命令 token 合并、多块 PIO、虚假唤醒/计数器回绕及超时/数据/通知/等待错误；`--sdio-irq-test` 真机额外 192 次 1/4 位 CMD53 读取、680 次 IRQ/等待、拒绝写恢复及解绑通过。SD CRC 不变并恢复，DMA/function IRQ 未覆盖。 |
| MMC-SHARED-IRQ-001 | A/H | 同一主机测试覆盖双回调注册顺序、错误后继续分发、身份校验、单方退出保留另一方、最后退出及 attach/detach 故障；组合 `--sdio-irq-test --sd-dma-test` 真机 `SDDMATEST PASS`、`SDIOIRQTEST PASS`、`sd_reads=10 sd_after=1`，证明 SDIO 测试期间及回调移除后 SD ADMA2/PIO 一致并观察到 IRQ。SD CRC 不变并恢复；同时在途压力及 SMP 未覆盖。 |
| RAM-LOADER-001 | A/H | runner 的 `--serial-load` 使用 U-Boot loadx/sx，长度与 CRC 匹配后才启动，跳过网络；单元测试拒绝长度/CRC 错误并在已知 U-Boot 状态恢复，未知 loader 状态不发 reset。SDIO IRQ 镜像 XMODEM 真机加载及 SD 恢复通过；高端口 TFTP 尝试失败记录保留。 |
| WIFI-BUS-001 | A/H | `./tests/wireless/run_tests.sh` 用 ASAN/UBSAN 覆盖跨窗口、FBR 块传输与字节尾段、地址回绕、部分选择器失败、R5/传输错误、完成分段统计及清理重试；`--wifi-bus-test --sd-dma-test` 真机 `WIFIBUSTEST PASS`，800 KiB TCM 核对、1/4 位模式共 4096 字节块写读、四次比较、原 RAM/已停止核心恢复，以及共享 IRQ 的 192 次 SDIO 读取和 10 次 SD DMA/PIO 比较均通过，SD CRC 不变并恢复启动。 |
| WIFI-FW-001 | A/H | 资源准备单测覆盖 NVRAM boardtype/devid/sromrev、重复键、双 NUL/补齐、布局和 notices；固件模型覆盖逐段上传/读回/token 与启动失败。`--wifi-firmware-test --sd-dma-test` 已真机 `uploaded=645379 verified=645379 loaded=1 running=1 protocol=1 stopped=1`，共享 IRQ 和 SD 恢复通过。首轮 NVRAM 字节模式拒绝与 watchdog 恢复记录保留；不验证冷切换、CLM 或联网。 |
| WIFI-CDC-001 | A/H | SDPCM/CDC 模型覆盖 FIFO 地址、帧长/填充、序号/额度回绕、过期回复、事件穿插、失败后输出不变、R5/超时/截断/超大回复及 FIFO 终止；`--wifi-control-test` 必须真机获得有效版本和 MAC 并恢复。具体真机进度见硬件指南；不包含无线扫描、关联或网络设备。 |
| WIFI-CLM-001 | A/H | 模型覆盖 SET ACK、CLM downloader flags/type、逐段确认、完整/单段/整段边界、中途失败、状态失败/短回复和非法输入；`--wifi-clm-test` 真机要求完整 4733 字节七段确认、零状态、有效 CLM 版本及 SD 恢复。进度见硬件指南，不证明 country/扫描/关联或无线数据收发。 |
| WIFI-BDC-001 | A | BDC v2 的 interface/priority/padding、Ethernet 长度和事件 OUI/subtype/大端 datalen/版本边界；坏 body 消费后下一 SDPCM 帧仍可处理，回调重入返回 EBUSY。data TX 遵守 credit/priority，成功只代表 FIFO 提交。 |
| WIFI-CAPS-001 | A/H | 原始 CDC GET 输入、无参数 SET、8 KiB 回复与 1518 字节发送长度分离，1502/1503 字节真实输入边界；`--wifi-caps-test` 已真机核对 ioctl v2、合法信道/双频/country 与事件掩码写入/读回/恢复，保持 country 不变。 |
| WIFI-SCAN-001 | A/H | 被动 D11AC 参数、整组 BSS/SSID/IE 原子边界、UP/SCAN/事件/结果/喂狗/超时/FIFO/清理失败、迟到事件和首事件锁存；`--wifi-scan-test --sd-dma-test` 已两轮真机通过事件26状态零、16条2.4 GHz BSS、DOWN/掩码/核心/共享 IRQ/SD 恢复，5 GHz 实际发现仍待指定 AP 验收。 |
| WIFI-STA-001 | A | 显式开放/WPA2 关联的 LINK/握手/SSID/BSSID 条件、连接前和断链后的 data 抑制、其他 BSSCFG、PMK 主机缓冲清除、配置/UP/join/身份/FIFO/掩码/DOWN 错误和回调重入；主机模型与 ARM64 构建通过，尚未接入 BSP 或真实 AP 握手。 |
| WIFI-CORE-001 | A/H | 同一模型检查未知芯片不写核心、CR4 IOCTL/RESET 读回、TCM 布局错误、bank index 恢复失败及原 inactive 核心恢复。真机诊断要求蓝牙禁用、原 Function 1/2 未占用、WL_ON 已上电和 CR4 已停止/复位；失败保留 watchdog。当前没有固件启动、扫描/关联、Function 2、function IRQ、DMA 或蓝牙验收。 |
| MBOX-001 | A/H | `./tests/mailbox/run_tests.sh` 测试固件版本、温度及时钟请求、地址验证和超时隔离；真机 RAM 运行 `--mailbox-test` 并要求 `MAILBOXTEST PASS error=0` 才可热重启恢复，未收到成功标记须完整断电。 |
| MBOX-002 | A/H | `bcm2835_mailbox_properties` 在单128字节buffer原子提交最多10个唯一tag，完整校验响应后统一发布；13种原模式及13种多tag模式覆盖6-tag/30字framebuffer请求、零长度tag、重复/重叠/容量、响应头/终止字/编号/success/失败不发布/超时隔离。11种多tag反向控制编译并断言拒绝，前后基线通过；无framebuffer/显示真机验收。 |
| FB-001 | A/H | 默认关闭的BCM2835 firmware framebuffer核心通过原子6-tag配置+分配和2-tag pitch/offset验证，检查尺寸/32位RGB或BGR/alpha/对齐/32位DMA范围/size/pitch/offset，失败不发布info；16种模式及11种编译成功反向控制、配置依赖拒绝、ARM64真实库/普通镜像/独立三API ELF通过。显式release不恢复旧像素。无CPU映射/cache、HDMI模式/EDID、OS节点、物理显示或音频验收。 |
| FB-002 | A/H | 默认关闭的framebuffer surface绑定调用者证明的CPU映射和geometry，按真实pitch提供原始32位像素读写/矩形填充/脏范围与全buffer flush，拒绝未对齐、短pitch/size/mapping、DMA回绕、对象重叠和越界矩形；15错误源码编译并断言拒绝，前后基线、配置拒绝、ARM64真实库/普通镜像/独立九API ELF通过。不映射或释放内存、不转换颜色字节。无实际cache/flush/HDMI/OS/真机显示验收。 |
| FB-003 | A/H | 默认关闭的RASPI4B_FRAMEBUFFER_BUS先纯预检，再按display acquire→原子configure/allocate→map→surface绑定的顺序建立显式生命周期；关闭严格为surface flush/卸载→firmware release→unmap→display release，失败保留剩余资源与FAULT，recover_close只前进清理。17错误总线源码编译并断言拒绝，framebuffer/surface旧反向控制复验，缺surface/nonflat/SMP/QEMU配置拒绝；ARM64真实库/普通镜像/独立16 API ELF通过。无真实映射/cache provider、HDMI、OS节点或真机显示验收。 |
| FB-004 | A/H | 默认关闭的RASPI4B_FRAMEBUFFER_PLATFORM只接纳/soc/fb mailbox绑定、无直接MMIO/DMA，以及显式compatible=framebuffer、固定reg、非reusable/no-map、严格高于初始堆且在RAM内的DTB保留区；真实heap limiter确认堆被截断。map核对DMA alias到physical identity指针、完整范围/对齐，flush调用up_clean_dcache；主机组合真实bus完成像素/flush/有序关闭并核对owner竞争。21错误源码编译断言拒绝、六类配置拒绝、ARM64真实库/普通镜像/独立21 API ELF通过。当前运行时DTB无该固定保留区，provider安全拒绝；无HDMI、OS节点或真机验收。 |
| FB-005 | A/H | 默认关闭的RASPI4B_FRAMEBUFFER_EARLY在堆发布前申请640x480 RGB32缓冲，只接受完整落在候选堆和映射RAM内且起点高于heap_start的范围，以physical起点截断堆；失败保守release、清理不确定PANIC。记录单次claim后provider保存info，bus adopt验证完整metadata且不再次allocate；normal/adopt模式由平台acquire交叉拒绝。18错误源码编译拒绝、六类配置拒绝、ARM64 early镜像/库/强制29 API ELF通过。默认关闭，无真机堆截断、屏幕或HDMI验收。 |
| FB-006 | A/H | 默认关闭的RASPI4B_FRAMEBUFFER_SELFTEST通过session接管early缓冲，绘制八个RGB32条块，逐块flush+全量clean后读回样本并保留图样，串口只打印FRAMEBUFFERTEST DRAWN visual=unverified。独立进程验证session只allocate一次、surface/info/flush/clean/release与注销；25个累计错误源码编译断言拒绝、配置拒绝、ARM64启动镜像含early/adopt/selftest及标记、强制36 API ELF通过。没有真实板启动、物理画面或HDMI验收。 |
| FB-007 | A/H | 默认关闭的BCM2835_FRAMEBUFFER_DEV/RASPI4B_FRAMEBUFFER_DEV注册0666 `/dev/fb0`，支持有界原始字节读写、逐fd seek、写入精确flush及VIDEO/PLANE/VSCREEN/FSCREEN只读ioctl；拒绝错误方向/标志/越界/溢出/中断/未关闭注销和session丢失。19错误实现编译拒绝、配置/互斥拒绝、ARM64启动镜像/真实库/强制38 API ELF通过。无mmap/模式/pan/blank/vsync/overlay/release，无真机VFS或物理显示验收。 |
| FB-008 | A/H | 默认关闭的`RASPBERRYPI_EDID`/`RASPI4B_EDID`通过256字节mailbox缓冲读取tag0x30020；要求34字响应、block回显、status=0有效/非零终止，校验EDID头、非零manufacturer ID、major1/checksum和扩展块checksum，并探测下一块确认终止；最多8块/1024字节，任何失败不发布输出。测试覆盖1/3块、缺失/额外扩展、坏头/校验/ID、短响应/错echo/mailbox故障；9份反向控制编译后被拒绝，完整mailbox/video回归、配置隔离及真实BSP ARM64普通ELF/raw镜像/强制两API ELF通过，普通镜像无入口；不改HDMI模式/HPD/framebuffer，无真机显示验收。 |
| FB-009 | A/H | 默认关闭的`RASPI4B_EDID_CLI`注册`edid status|read`：status只报告上次成功内存快照且不访问硬件，read执行一次有界mailbox读取并输出parsed manufacturer/product/serial/version/input/size/blocks；失败保留旧快照和last_error并返回原错误，无原始字节或显示修改。7份shell反向控制编译后被拒绝，完整video回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制三符号ELF通过，普通镜像含命令及完整读链，强制ELF nm -u为空，hardware_verified=false。 |
| I2S-001 | A/H | 默认关闭的BCM2835_I2S在精确持续PCM时钟契约下支持主模式两声道Philips I2S 16/24/32位、纯BCLK公式、停止态预检、FIFO TX/RX、绝对期限、错误/丢写隔离、安全停止及部分apply失败后的完整寄存器恢复；RX失败不发布前缀。21错误源码编译拒绝、配置拒绝、ARM64真实库/普通镜像/强制9 API ELF通过。无DTB/真实时钟/引脚/DMA/IRQ/OS音频/真机波形验收。 |
| I2S-002 | A/H | 默认关闭的RASPI4B_I2S_RESOURCES只读校验唯一启用I²S、0x24映射、CPRMAN clock31、GPIO18..21 ALT0或GPIO28..31 ALT2的CLK/FS加TX/RX数据子集、可选标准DMA 2/3描述及共享pin/GPIO/MMIO冲突；内部路由与错误pinctrl拒绝。59只读场景、18错误源码编译断言拒绝、配置拒绝、ARM64核心/资源库/普通镜像/强制10 API ELF通过。真实基础DTB只在主机内存启用并禁用冲突PL011后通过；无真实持续时钟/引脚/DMA租约、BSP/OS音频或真机波形验收。 |
| I2S-003 | A/H | 默认关闭的RASPI4B_I2S_BUS组合真实resources/core/共享pinctrl和平台精确连续BCLK契约，方向按DOUT/DIN准入，收发前核对pin，停止/restore后才可换速率；关闭按停/恢复核心→恢复释放pin→平台release，故障保留供显式恢复。覆盖固定/切换/复用BCLK、TX-only、FIFO、中断/边界、18类非法配置及平台/核心/pin部分失败；20错误总线源码编译断言拒绝、完整配置隔离、ARM64真实三模块库/普通镜像/强制17 API ELF通过。无真实CLK/pin/DMA provider、OS音频或真机波形验收。 |
| I2S-004 | A/H | 默认关闭的RASPI4B_I2S_CLOCK_ADAPTER把真实PCM clock31对象绑定到I²S platform acquire/set_rate/release；仅接受clock31，配置/调用顺序/精确速率/对象复用/故障保留与owner重试通过。配置隔离、完整I²S回归及ARM64真实库/普通镜像/强制4 API ELF通过；无真实父PLL/GPIO/provider或真机波形。 |
| I2S-005 | A/H | 默认关闭RASPI4B_I2S_DEVICE组合真实DTB资源、原始pin快照、受限pinctrl、CPRMAN父源/PCM clock31、I2S映射与timer；拒绝部分回调/父源不匹配，完成initialize→apply→write→close并恢复寄存器。发布后重绑bus/core/PCM身份、platform context和pinctrl lease链；配置隔离、完整I²S回归、ARM64真实库/普通镜像/强制7 API ELF通过。无启动入口、持续父PLL租约或真机波形。 |
| I2S-006 | A/H | 默认关闭RASPI4B_I2S_DEVICE提供initialize_board，仅接受source1/6，从当前运行时FDT与已初始化全局CPRMAN观察父源并进入真实资源/pinctrl/identity映射/timer组合。空/非法参数、时钟未初始化ENODEV、端到端模型、完整I²S与配置隔离、ARM64真实库/普通镜像/强制8 API ELF通过；无自动启动或持续父PLL租约/硬件验收。 |
| I2S-007 | A/H | 默认关闭RASPI4B_I2S_PROBE仅在专用镜像board init中initialize_board(xosc)后立即close，不设速率或启用方向；仅完整恢复成功输出`I2SDEV PROBE PASS mode=restore-only visual=unverified`，否则FAIL state=unknown_or_retained recovery=reboot-required。ARM64专用镜像核对真实调用与两标记、默认配置隔离；尚无真机探针结果或音频验收。 |
| I2S-008 | A/H | 默认关闭BCM2835_I2S_DEV提供0666独占字符FIFO Stream，格式/状态/restore ioctl、方向/超时和MAX4096字节raw 32位读写；重配先restore，任何失败FAULT，RX失败清整段、TX不重放，关闭/注销保留错误。12反向控制、fops、完整I²S/配置隔离及ARM64真实库/普通镜像/强制2 API通过。无BSP节点、ALSA/mixing/DMA/异步或真机验收。 |
| I2S-009 | A/H | 默认关闭RASPI4B_I2S_AUDIO_DEV在/dev/i2s0包装board-discovered设备，转发格式/read/write/restore；字符故障recover先recover_close再initialize_board(source)，关闭先注销再关闭，忙open不改两层。联合fops/桩模型、配置隔离和ARM64真实库/普通镜像/强制3 API通过；无启动调用、真机节点或音频验收。 |
| I2S-010 | A/H | 默认关闭RASPI4B_I2S_AUDIO_BOOT与I2S_PROBE互斥，在时钟发现后audio_initialize(xosc)注册/dev/i2s0，不配置格式/不启用方向；成功仅打印REGISTERED visual=unverified，失败保留故障并打印reboot-required。配置隔离、ARM64专用镜像符号/标记/无未解析符号通过；无真机注册或read/write验收。 |
| I2S-011 | A/H | 默认关闭且与probe/audio boot互斥的RASPI4B_I2S_TONE执行xosc 48kHz/16-bit TX 4800帧frame-packed方波、150×32字写、restore/close；仅完整恢复打印DONE visual=unverified，失败recover_close并保留。模型/配置隔离/ARM64专用镜像DONE-FAIL标记及强制1 API通过；真实输出需接线电气审核，未上板或接收器验收。 |
| PCIE-001 | A/H | `./tests/dtinfo/run_pcie_tests.sh` 测试资源、窗口转换和错误拒绝；真机 RAM 运行 `--pcie-test` 验证设备树结果及 SD 恢复，不访问 PCIe 寄存器。 |
| PCIE-002 | A/H | `./tests/pcie/run_tests.sh` 覆盖复位/窗口/配置空间、只读 capability list/MSI/MSI-X字段和BCM2711配置适配；真机 `--pcie-bringup-test` 在 watchdog 保护下要求 `PCIEBRINGUP PASS`、`PCIEBRINGUP CAP`、VL805 ID/BAR与 `PCIEXHCI PASS`，恢复SD并保持CRC。尚无INTx/MSI使能、ISR、通用PCI框架或运行中恢复。 |
| USB-001 | A/H | `./tests/usb/run_tests.sh` 检查环回绕、短包 status、完成地址、DMA 边界及停机失败；真机 `--xhci-test` 枚举 VIA Hub 并要求 `reads=128 noop=128 stopped=1`。不验证下游设备类/热插拔。 |
| USB-002 | A/H | 多根端口独立 EP0/context、slot 关闭复用、三设备 1920 次交替传输、20 种命令错误隔离/停机后重新初始化、4 种 EP0 故障及数据保留、72 种初始 DMA 别名拒绝通过；BSP 五根端口/描述符/Evaluate Context/关闭/停机失败的 16 个编排模型通过，十份反向实现被断言拒绝。新版 ARM64 `--xhci-test` 已构建，真机待验收：已知根设备身份、`SLOTS identified=N closed=N`、旧 Hub 标志、`stopped=1` 和原 SD/CRC 恢复。设备类、IRQ 或热插拔仍待实现。 |
| USB-003 | A/H | Hub 五级 route/最近和继承 TT/FS Hub MTT/父先关拒绝/8 种命令错误模型通过；USB 2.0 端口库 27 个状态/时间场景、92 个事务故障，以及真实 BSP 23 个编排场景通过。13 份新增反向实现被断言拒绝。默认关闭的 `--xhci-hub-test` 已构建，真机待验收：已知混合速度设备身份和 route/TT、`identified=closed`、`CHILDREN ... cleanup=1 cleanup_error=0`、`stopped=1` 及原 SD/CRC；端口复位/清理或 Halt 失败必须如实报告并恢复。尚无下游真机、USB 3 Hub 或设备类证据。 |
| USB-004 | A/H | FS/HS bulk 模型 1028 次四 endpoint 交替传输、0/short/64 KiB、Hub child、资源/地址边界及 10 类传输/8 类 xHC 配置/4 类 USB 配置故障通过，13 份错误实现被断言拒绝。先 xHC 配置→成功 USB 配置→数据；失败 DMA/endpoint 到 slot/Halt 才释放，禁止未配对的 alternate/clear halt。两种 ARM64 构建通过，BSP bulk/设备类/真机收发仍待接入；不以 API/模型存在推断存储或键盘可用。 |
| USB-005 | A/H | 显式 bulk pipe reset：24 次成功恢复、4680 次恢复后 TD、191 个转换故障、24 个预检/状态/TT 拒绝及 22 份反向控制通过。Stop/Reset→Drop 并读回 Disabled→最近 HS TT 清理→设备 clear halt/完整零状态→ring 初始化→Add/Running；保留同设备其他 endpoint，host/device DATA0 配对。故障保留对象/数据并隔离设备及后代；命令状态不可信隔离 controller；Disable Slot/Halt 失败不释放。两种 ARM64 链接通过，无 BSP 调用、BOT 类恢复或真机证据。USB-004 的失败数据仅在此显式恢复成功或 slot/Halt 后可归还。 |
| USB-006 | A/H | 完整 USB 2.0 配置读取/两 pipe 选择：68 个有效配置、101 个结构/支持范围拒绝、57 个读取故障、40000 份确定性畸形输入和 22 份反向控制通过。准确 header/full 长度、九字节头一致、完整后缀验证、默认 alternate、endpoint 数/归属、FS/HS 包长及唯一选择；输出只在成功发布。6 个真实核心组合模型含 12 次 EP0 读取和 792 个 bulk TD，区分 descriptor index/配置值/interface。两种 ARM64 库及正常镜像构建通过，独立显式保留 API 的 ELF 链接通过；正常 BSP 未引用该对象，尚无设备类和真机验收。 |
| USB-007 | A/H | 显式匹配 EP0 STALL 恢复：119 次成功会话、15470 次恢复后 control/10010 个 bulk TD、336 个阶段故障、27 个拒绝及 26 份反向控制通过。验证当前 TRB/slot/DCI/ED 后锁存 STALL；Reset→Stopped→最近 HS TT 双向控制 buffer 清理→Set TR Dequeue→完整地址/DCS/Stopped 核对→重建 ring/释放 span。31 个 Setup 起点、Setup/Data/Status、零数据、各速度参数、父子隔离；保留其他 endpoint，不发新 Setup 或重试旧请求。命令/输出故障隔离 controller，其余恢复失败隔离设备/后代，Disable Slot/Halt 失败不释放。两种 ARM64 链接通过，BSP/设备类/真机未接入。 |
| USB-008 | A/H | 独立 host bulk quiesce：289 个配对会话、37570 个恢复后 TD、467 个阶段故障、19 个拒绝及 19 份反向控制。Running→Stop、Halted→Reset、Stopped 无命令；只确认停止，不发 USB、不重建 ring/归还 DMA。延迟 TD 正向控制及 class reset→IN clear→OUT clear 组合、两管四状态/两顺序、FS/HS/最近或继承 TT、31 起点和连续 33 轮 ring 回绕通过。两次停止、类请求和任一 pipe 恢复故障均隔离并保留对象，失败 Disable Slot/Halt 不释放。两种 ARM64 链接通过；生产 BOT/BSP/真机未接入。 |
| USB-009 | A/H | 生产 BOT/config/xHCI 组合：1035 个正常/十三种关系场景、532 个故障、61 个拒绝及 29 份反向控制通过。真实 CBW/data/CSW、GET_MAX_LUN/匹配 EP0 STALL 回退、data STALL/单次 CSW 重取、有效/meaningful CSW、未知 IN 前缀 ENODATA、显式双 quiesce→class reset→IN/OUT reset，不重放 CBW/data。FS/HS/TT、CPU/DMA workspace 隔离、结果发布、重入/tag 回绕与恢复失败持有验证。两种 ARM64 库/正常镜像及独立保留 API 的 ELF 链接通过；正常 BSP 未提取 BOT 对象，SCSI/块设备/真机待接入。 |
| USB-010 | A/H | 只读 SCSI 模型 1426 个场景及实际 SCSI/MSC/BOT/xHCI 的 117 个场景、719 条命令链通过 ASan/UBSan；24 份编译成功的反向控制被断言拒绝。独立 CDB 脚本核对 INQUIRY/TUR/CAPACITY10/16、READ10/16、REQUEST SENSE，覆盖块长/容量/32 位边界/分块、短读和失败块不发布、sense 格式/类型唯一性/错误映射、无自动重放、status1 ENODATA 转一次 sense、显式 reset/reprobe、别名/重入/生命周期拒绝。两种 ARM64 库/镜像及独立 API ELF 链接通过；正常 BSP 未提取新对象，block/VFS/BSP 和真机仍待验收。 |
| USB-011 | A/H | 显式只读 SCSI block/VFS：32/64 位 ABI、有/无 pseudofs operations 四组各 83 个场景，真实 block/SCSI/MSC/BOT/xHCI 两 ABI 各 30 会话（145/185 条 wire 命令）通过 ASan/UBSan。精确 geometry/总字节表示、共享 controller owner、等待注册竞争、部分读/generation、unlock quarantine、offline、EBUSY 已 unlink 后的 tombstone/同路径新介质、实际 Halt/poison 后旧 inode 回调。19 份编译成功的错误实现各被两个 ABI 拒绝，四个非法配置拒绝；两个隔离 ABI ARM64 库/ELF及独立 11 API ELF 链接通过，正常 BSP 未提取对象，无镜像生成或上板。 |
| USB-012 | A/H | Pi 4B 实际共享 owner：270 个 task/IRQ、竞争/重入、等待期间故障、unlock 前后不确定场景；根16/Hub23编排使用同一生产 callbacks，入口失败不碰 MMIO/watchdog；两个 ABI 组合实际 owner/block/SCSI，验证 EBUSY tombstone 与全 controller 隔离。12 份编译成功的错误实现均被断言拒绝，完整 USB/storage ASan/UBSan 通过。根/Hub 正常 ARM64 ELF 实际链接 owner 且无未定义符号；保留既有 RWX 告警，未上板、未接存储 RAM/节点。 |
| USB-013 | A/H | 默认关闭的显式 Pi 4B 只读存储会话：实际 helper/owner/config/SCSI/MSC/BOT/xHCI，144会话/750命令通过 ASan/UBSan；明确端口/身份/config index/interface/LUN/供电额度、私有 DMA/CPU staging、首末块重复全字节比较/独立CRC、sense/超时/短读/失败close与Halt保留。共用 DMA 换算4242边界，18份编译成功反向控制和六种非法配置拒绝通过。完整ARM64库/正常ELF及独立保留helper API的ELF链接通过，正常ELF未提取helper；无启动/shell/端口/watchdog编排、节点、专用镜像或上板。 |
| USB-014 | A/H | 显式 Pi 4B 存储 RAM 启动诊断：实际 BSP/Hub/helper/owner/SCSI/MSC/BOT/xHCI 的173场景/280命令，实际启动入口54场景、单根 PP/PPC 87场景及18份编译成功反向控制通过。八字段目标/供电额度必填、双 PCIe 门禁、仅选定 root/child、逐阶段故障、close/Halt/retire、清理失败 watchdog/常驻故障保持；CRC/重复一致分开报告。完整 USB/配置隔离、15种 CMake 拒绝及四种 ARM64 镜像链接通过；专用 ELF 实际提取存储对象，RWX 告警仍在。未加载镜像、无存储节点或新增真机证据。 |
| USB-015 | A | 实际 xHCI USB2 LS/FS/HS interrupt submit/poll：85会话、132个context、5135次TD提交/5116份报告、52故障、38预检拒绝及26份编译成功反向控制通过。NAK异步lease、IN/OUT/64KiB/long/short/ZLP、HS带宽/间隔、多slot同DCI/TT、与command/control/bulk交错、缓存完成仍持有DMA、坏/重复/未知事件、有界poll/同步等待、失败Configure/close/Halt保留及bulk类型门禁。完整USB/storage/GENET模型、四种ARM64镜像和两个独立三API ELF链接通过，既有RWX告警保留。无BSP periodic、取消恢复/HID/输入节点或新真机证据，不能记为键盘或xHC IRQ完成。 |
| USB-016 | A | 实际 xHCI interrupt 健康取消：394成功会话、25090个取消后新TD、312阶段故障及29份编译成功反向控制通过。Stop/FSE/Stopped→Set Dequeue/64位输出/DCS核对后才退役opaque旧TD、清ring和IN invalidate；保持周期带宽/配对DATA toggle，丢弃部分或已取消报告，无Drop/Add/Reset/USB请求/重放。LS/FS/HS高带宽、三种TT、两cycle/Link两侧、NAK/部分/ZLP/short、正常完成竞态、缓存lease、空队列/重复取消、EP State滞后、错误/重复/缺失FSE及失败close/Halt均验证。完整USB suite、四种ARM64镜像和两个独立四API ELF链接通过；无BSP/HID、错误恢复、新真机或IRQ证据。 |
| USB-017 | A | 实际 interrupt 匹配STALL显式恢复：84会话及84次同对象再次恢复、5544新TD、576阶段故障、26预检拒绝和36份编译成功反向控制通过。Reset(TSP0)/Stopped→USB CLEAR_HALT/两零字节GET_STATUS→Set Dequeue/完整64位指针/DCS/保留位/Stopped核对后才退役旧ring/data，DATA0配对、带宽/配置保持，无TT clear/Drop/Add/失败前缀发布/自动重放。LS/FS/HS高带宽、IN/OUT/部分/ZLP、两cycle/环边界、cached/已poll错误、跨endpoint/slot完成、短状态0/1字节、重复/未知事件和失败close/Halt持有均验证。完整USB suite、四种ARM64镜像和两个独立五API ELF链接通过；无BSP/HID、输入节点或新增真机证据。 |
| USB-018 | A | boot HID配置选择：7727有效、219拒绝、372读取故障、40000畸形输入及12份编译成功配置反向控制通过。LS/FS/HS、键盘/鼠标、可选OUT、packet/interval/HS burst、完整集合/alternate/端点归属、HID位置/条目/版本、包含不支持profile时的歧义拒绝、两次GET_DESCRIPTOR准确长度/头一致、只在完整成功时发布输出。原bulk/config/BOT回归通过；不自动配置/授权供电或尝试其他接口。 |
| USB-019 | A | 实际boot HID/config/xHCI：222会话/1579报告/3116事件、150控制故障、32传输/取消恢复故障、28预检、72关闭/移除及37份编译成功类/生命周期反向控制通过。SET/GET_PROTOCOL、键盘SET/GET_IDLE、集合键码/rollover/modifier顺序、鼠标3..8字节有符号相对位移/空值、LED期间IN完成、32项原子队列/整报告背压、取消/恢复松键、失败映射保留/排空输入后retire、原始绑定cookie/重入/别名/NULL安全验证。完整USB suite、四种ARM64镜像和两个独立16 API ELF链接通过；无BSP调用、OS输入节点/布局/控制台或键鼠真机证据。 |
| USB-020 | A | 实际BSP HID session/owner/config/class/xHCI：132会话、71启动/选择/传输故障、25预检、180已读事件及18份编译成功反向控制通过。显式八字段目标/供电、全DMA预检、身份/配置读取、open先于配置/bind；NAK期间释放owner并由另一任务发命令，IRQ/未持锁/重入拒绝，LED期间IN完成、取消/STALL、失败close/Halt持有，成功close后分别核对旧输入/保持状态/松键未读时拒绝retire。完整USB suite、默认关闭/六种配置拒绝、两个独立11板级API ARM64 ELF链接通过；无启动/端口/watchdog入口、worker、OS输入节点或键鼠真机证据。 |
| USB-021 | A | 实际HID shell启动入口：键盘/鼠标各27场景，分别拒绝两项PCIe失败、保留显式八字段selector/供电及独立COUNT/CRC/TIMEOUT，跳过广泛XHCITEST，检查PASS/FAIL/TARGET/INPUT/逐事件输出并继续shell。CLI严格数值/缺失/重复/混用和11字段CMake范围/必填拒绝、默认关闭及构建隔离通过；五种ARM64正常库/ELF/镜像中HID正常ELF实际提取入口/helper/class/interrupt，未定义符号为空。无真机/OS输入节点/worker证据。 |
| USB-022 | A | 实际BSP selected-port/helper/owner/Hub/HID/config/xHCI：202场景，root/已识别2109:3431 single-TT Hub、LS/FS/HS、键鼠/32事件、独立非空准确事件数量/固定八字节CRC/绝对期限；每阶段控制/命令故障、NAK/立即空报告、错误/额外输入、poll前/内到期和时钟错误，close→逻辑电源核对→Halt→旧输入排空→合成松键/排空→retire，watchdog/故障隔离及Halt后retained门禁通过。25份编译成功反向控制被拒绝（24断言、1外部超时），前后基线通过；完整USB/storage回归通过。无新增真机验收、IRQ/热插拔或非boot解析，不代表键鼠/全硬件完成。 |
| USB-023 | A | 实际OS keyboard/mouse上层与HID事件适配：两种wheel ABI各256个独立数值映射、100轮双阻塞pthread读者到达/断开竞态、1000环回绕、16设备/读者与255事件边界；全读者原子背压、完整记录/鼠标padding、press/release转换、poll绑定/HUP/排空、旧inode/pending open/lower寿命、回调重入/open内注销、发布/注销/close失败和解锁前全局隔离通过。17份编译成功反向控制（16断言/1ASan）、完整USB/config回归、六种非法依赖拒绝、两个ARM64正常库/ELF/镜像与独立12 API ELF链接通过。OS/VFS仍为主机模型，正常BSP无输入调用/节点/worker，无布局/控制台或新真机，不作为键鼠/全硬件完成。 |
| USB-024 | A | 默认关闭的HID输入私有worker：两种ABI各200轮键鼠启停、42隔离故障和16种双ABI编译成功反向控制通过。CPU pending保留、旧输入/释放排空、代数/回调请求、空报告预算、旧unlink文件/同名替换、guard/queue/cleanup隔离；实际worker/input/helper/owner/class/xHCI组合各18个LS/FS/HS root/TT会话、4个wire失败、2个close/Halt隔离失败和1087次owner-free加锁检查通过。两种ARM64正常库/ELF/镜像与19 API独立ELF、三个指定端口诊断ARM64镜像及完整USB/config通过。无实际BSP常驻启动/端口/电源/guard绑定或真机证据，先补USB/WLAN共享watchdog协调，全部20类范围保持。 |
| WDT-001 | A/H | `./tests/watchdog/run_tests.sh` 检查标准 ioctl、超时取整与完整超时重装；真机 `--watchdog-test` 验证启动/喂狗/停止等待/重启，`--watchdog-reset-test` 配合 `--expect-reset-after` 验证故意超时返回 U-Boot 并恢复 SD，CRC 不变。 |
| WDT-002 | A | 实际PM coordinator/raw/字符设备/reset/BSP watchdog诊断：1600租约周期、raw与两个FD混合、dup独立、19隔离故障、51逐寄存器故障边界、IRQ/重入/锁/未知reset mode/终止准入；失败STOP原期限重装、unlock前隔离、真实故意超时文件保留。14份错误实现编译后断言拒绝、前后基线通过；无新增真机。 |
| USB-025 | A | 实际selected-port/owner/helper/Hub/HID/config/xHCI/PM协调器：24个root/Hub LS/FS/HS键鼠会话，USB释放自己的guard后peer继续受保护；Halt失败USB lease保留且健康peer不能覆盖原期限。shell四变体区分物理watchdog_stopped与guard_released；WLAN新旧transport模式回归通过。六种ARM64正常镜像和两个33 API ELF链接通过，不代表WLAN/USB真机并发、常驻BSP输入绑定或全硬件完成。 |
| USB-026 | A | 实际BSP常驻HID binding/worker/input/PCIe owner包装及准入/selected-port/Hub/helper/HID/xHCI/PM组合：两种ABI各24会话、4次同板启停、29隔离故障和874次owner-free加锁检查。CPU-only显式注册、两项PCIe门禁、Halt后背压/旧输入/松键排空期间控制器预约、busy打开不盗取peer事件、到期peer/满租约/PM丢写、失败Halt不能被健康peer掩盖、owner/binding解锁隔离及旧reader ENODEV/复用拒绝通过。15种双ABI编译成功反向控制、完整input/USB/config/PCIe回归、八种ARM64镜像和两个51 API ELF通过。PCIe硬件body仍是桩；无CLI/boot入口、默认目标/节点/供电或新真机，不作为键鼠或全硬件完成。 |
| USB-027 | A | 显式usbhid实际入口：两种ABI的14个读取/时间/文件隔离故障、24命令/板级/worker/input/USB/PM会话、真实reader关闭失败保留和每ABI共1738次owner-free检查。CPU-only注册/异步请求、准确键鼠记录、读取前后绝对期限/冻结界限、不自动启停、文件不确定隔离binding/一次Halt/停止续期且保留guard通过；5个实际boot场景拒绝自动PCIe/xHCI操作并暴露命令表。20种编译成功反向控制、input/USB/shell/config、六种ARM64镜像和QEMU普通输入回归通过。OS/VFS原语与PCIe硬件body仍建模，无新增真机/布局/控制台/IRQ/热插拔/USB3验收，全部20类缺项保留。 |
| ARM64-EXC-001 | H | 真机 RAM 运行 `--exception-test --timer-test`：两次受控 BRK 均返回且异常深度为零，同时验证 IRQ、定时器及调度回归；不触发 SError。 |
| ARM64-EXC-002 | H | 单核 flat `--timer-test` 中向休眠的另一任务发送捕获及忽略的信号 → 相对及绝对休眠正确报告 EINTR，忽略信号不提前唤醒；检查剩余时间、正常超时、处理器内嵌套休眠、屏蔽信号同步等待及异常深度，输出 `SIGNALTEST PASS error=0`。不覆盖取消、SMP、受保护构建或嵌套信号。 |

## 9. 内存、中断、调度与计时

除明确标 A 的当前用例外，需要新增主机测试或专用 QEMU 诊断，不把
这些目标行为视为已经实现或已有实时性保证。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| MEM-001 | A | G0 主机堆范围夹具：有效内存及固定保留区 → 堆边界不超过映射范围，且不跨越已知保留区。 |
| MEM-002 | A | 堆起点落在保留区、内存不存在或布局无效 → 返回错误，不发布不安全堆。 |
| MEM-003 | D | 构造触发 QEMU 未验证 RAM 回退的启动夹具 → 堆日志明确输出提示；真机配置不得启用该回退。 |
| MEM-004 | D | 构造动态 `reserved-memory` → 记录未分配/不支持状态；在支持动态分配前不能断言该区域已得到保护。 |
| MEM-005 | D | 分配不同大小及对齐、释放、重新分配和耗尽 → 对齐正确、不重叠、错误明确，释放后可重用。 |
| MEM-006 | D | `calloc`/大小计算溢出、无可用内存、重复释放或非法指针 → 按明确 API/调试策略处理，不伪报成功；非法输入测试仅在隔离诊断环境执行。 |
| MEM-007 | D | 反复创建/退出任务及打开/关闭文件，记录内存 → 资源回到约定范围，无持续泄漏。QEMU flat 定时器诊断已预热后比较两组各 64 次任务创建和退出的堆占用；文件、长期运行及真机仍未覆盖。 |
| MEM-008 | A | QEMU flat 默认堆诊断检查 posix_memalign 的零、非二次幂和小于指针大小的对齐 → EINVAL；合法对齐但 SIZE_MAX 大小 → ENOMEM；失败不修改输出指针和 errno。合法对齐可分配和释放，底层默认堆拒绝零对齐。 |
| MEM-009 | A | 同一临时构建目录分别禁用、启用 CONFIG_ARCH_USE_TEXT_HEAP 并实际重链接 → ELF 中代码堆边界差分别为 0、1 MiB，起点页对齐且不越入只读数据；两者均进入 CLI。只验证布局与基本启动，不推断动态代码堆分配或执行正确性。 |
| MEM-010 | A | FDT 保留映射或启用的固定保留节点覆盖内核镜像、初始栈，或 RAM 不覆盖镜像起点 → 返回错误；保留区紧邻镜像之前则接受。仅检查静态保留，不能代替装载前保护或动态保留和 `no-map` 验证。 |
| MEM-011 | A | 启用的固定 `no-map` 与固定 RAM 或设备映射重叠或动态 `no-map` 尚无地址 → MMU 启用前报告错误并停止；区间紧邻、禁用节点不触发。宿主夹具覆盖设备映射两端，真机只验证真实 DTB 正常启动；早期加载不在该防护范围。 |
| IRQ-001 | D | 已启用与已屏蔽状态下嵌套保存/恢复中断 → 每层恢复调用前状态，不提前打开中断。 |
| IRQ-002 | D | 注册、触发、注销及错误 IRQ → 正确分发或报告错误，不把中断送给错误处理器。 |
| IRQ-003 | D | 中断中测试禁止阻塞的操作 → 按接口约定拒绝或延后，不死锁。 |
| IRQ-004 | A/H | 单核 Pi 4B 分别构建默认及 `--sinxos-irq` 调试镜像，运行 `test_arm64_irq_boundary.sh` → 调度对象实际调用各自保存/恢复原语、无另一套包装，最终 ELF 包含原语；路径参数选错失败。真机和 QEMU 分别运行 IRQ 状态、计时及任务诊断，验证从屏蔽和启用状态调用启用操作的返回值与恢复。对象检查不适用于优化构建，不证明 FIQ 投递或 SMP 安全。 |
| IRQ-005 | A/H | 单核诊断镜像注册 SGI 7，拒绝负数和 `NR_IRQS` 越界注册；本地屏蔽后触发，检查屏蔽期间无投递，恢复后一次处理且 IRQ、参数、上下文正确，处理器中异常深度为 1，返回后为 0，再注销。输出 `IRQDISPATCHTEST PASS error=0`；发生超时不得注销仍可能待处理的 SGI。异常深度断言已在真机验证，不覆盖注销后触发、外设 IRQ、共享 IRQ、异常嵌套或 SMP。 |
| IRQ-006 | A/H | `--sinxos-dispatch` 主机测试验证注册、注销、锁定及恢复、未注册和越界分发；map/对象检查证明实际选中新核心且不链接旧表及注册对象。与默认路径分别运行真机 IRQ 诊断及新路径 FAT 重启持久性；SMP、IRQ 链、监控等不支持的配置必须拒绝。 |
| IRQ-007 | A/H | GICv2 IRQ/FIQ 确认寄存器返回特殊 ID 1020–1023 → 不分发、不写 EOI 或停用；普通中断在合并/分离 EOI 模式下保持正确顺序和完整确认值。主机寄存器桩验证特殊 ID，真机仅验证 SGI、定时器及正常启动，不声称物理注入了特殊 ID。 |
| IRQ-008 | A/H | GICv2 优先级为 0 或 255 时只更新目标字段；负数、256 及无效 IRQ → 返回 `-EINVAL`，不读写寄存器。组合配置入口遇到无效 IRQ 或优先级应报错且不禁用或改写中断。使能、禁用、触发和配置最高位时用 UBSan 检查无有符号移位溢出；物理诊断覆盖正常 SGI 和定时器，不等同于非法输入真机注入。 |
| IRQ-009 | A/H | GICv2 SPI 亲和性目标 CPU 掩码超出 8 位 → 报错且不读写寄存器；合法掩码不修改邻接字段。优先级、目标、触发方式及安全组读改写在 IRQ 保存锁中执行；主机双线程竞争相邻优先级字段，结果均保留。真机单核诊断不证明 SMP 中断或物理并发正确。 |
| IRQ-010 | A/H | GICv2 SGI ID 超出 0–15 或 SMP 目标 CPU 掩码超出 8 位 → 报错且不写寄存器；合法边界保持过滤器及安全组字段，非 SMP 模式仍忽略 CPU 掩码。宿主桩覆盖 SMP/单核及安全/非安全分支；真机只验证单核正常 SGI。 |
| TMR-001 | A | G1 运行 300 ms 睡眠和高优先级任务抢占自测 → `TIMERTEST PASS`，耗时在测试定义的 250–1500 ms。 |
| TMR-002 | D | 在受控诊断中屏蔽多个 tick 后恢复 → 内核时间补偿与超时唤醒顺序符合设计，无丢失唤醒。 |
| TMR-003 | D | 增加漏 tick 数与负载，测 ISR 时长和唤醒延迟 → 记录数据并与**事先约定**的预算比较；没有预算时仅记录，不声称通过实时期限。 |
| TMR-004 | D | 零/异常时钟频率或 IRQ attach 失败注入 → 报错且不伪报定时器就绪。 |
| TMR-005 | A | G1 屏蔽约 25 个 tick，同时安排 2、4、6 tick 后的三个 watchdog 和一个睡眠 10 ms 的高优先级任务 → 时间及任务醒来时的相对 tick 均至少为 20，回调依次在相对 tick 3、5、7 执行。不覆盖多个任务竞争或最坏实时延迟。 |
| TMR-006 | A | 对已构建的 ARM64 周期定时器、平台适配器和最终 ELF 运行 `test_arm64_tick_boundary.sh` → 硬件对象不直接引用继承调度器，平台对象按 batched/legacy 参数分别引用 `nxsched_process_ticks`/`nxsched_process_timer` 且适配器进入 ELF；错误选择、旧版耦合对象和缺失构建失败。此检查不执行定时器，也不覆盖 tickless。 |
| TMR-007 | H | 在 Pi 4B 单核 FAT 配置下 RAM 启动 `--timer-test` 镜像 → TIMERTEST、CATCHUPTEST、SCHEDQTEST、FIFOTEST、TASKLIFETEST 均通过；补偿和唤醒至少 20 tick，后者堆占用不增长。重新启动正常 FAT 镜像，CLI 和时钟可用、系统区 CRC32 不变。不由此认定 ISR 时长上界或断电安全。 |
| TMR-008 | A | 主机 `sched/run_tick_tests.sh` 使用真实内核 tick 入口：0 tick 无副作用，1 tick 原逻辑，1000 空 tick 的完整调用为 0；25 tick 内两个回调及重注册分别在 3、6 tick 执行且完整调用仅 2 次。到期前/到期点、已过期、32/64 位回绕和超过 UINT32_MAX 的区间均正确。钩子及 CPU 采样配置仍逐 tick；时钟、watchdog 和临界区使用桩，不宣称真实硬件性能。 |
| TMR-009 | A/H | 单核 ARM64 定时器诊断执行 `IRQSTATETEST` → 两层 IRQ 保存后屏蔽，内层恢复仍屏蔽，屏蔽期间 tick 不推进；外层恢复原 DAIF 后 tick 重新推进，输出精确 PASS。QEMU 和真机分别记录；不证明 FIQ 投递、异常嵌套或 SMP 同步。 |
| SCH-001 | D | 创建不同优先级任务，高优先级阻塞后唤醒 → 按优先级抢占；退出后回收任务对象。 |
| SCH-002 | D | 同优先级任务持续就绪 → 按当前 FIFO/让出契约检查，不假设当前 `CONFIG_RR_INTERVAL=0` 已启用时间片。 |
| SCH-003 | D | 阻塞、超时、并发唤醒与取消交错 → 单次唤醒、无丢失、无重复释放。 |
| SCH-004 | D | 堆耗尽时创建任务、锁资源竞争和退出 → 明确失败，恢复后可创建任务且无死锁。QEMU flat 诊断以超过堆大小的栈请求模拟 33 次分配失败，核对 ENOMEM、两组失败后的堆占用及后续正常任务创建；不等于全面堆耗尽或锁竞争测试。 |
| SCH-005 | A | G1 在隔离的合成队列中逐项插入不同及相同优先级节点，核对头尾、双向链接、优先级和 FIFO；重复在 idle 哨兵前插入/移除 → 顺序和链接始终正确。此项不等于任务并发或真机性能测试。 |
| SCH-006 | A | G1 在 `CONFIG_RR_INTERVAL=0` 下锁定调度，创建三个同优先级且高于当前任务的工作任务 → 解锁前均不执行，解锁后按创建顺序执行并退出。此项不覆盖 SMP、时间片或持续运行的公平性。 |
| SCH-007 | A | QEMU flat 诊断直接向 ARM64 栈分配接口请求 `SIZE_MAX`、`SIZE_MAX-1` 和 `SIZE_MAX-15` → 前两者拒绝对齐溢出，最后一个不溢出的请求因内存不足失败；均不得分配零字节栈。 |
| SCH-008 | A | QEMU flat 诊断检查用户提供栈的空地址、零尺寸、对齐后空区间及地址加法溢出 → 分别返回 EINVAL/EOVERFLOW 且保留已有栈；合法区间向下对齐栈顶，不将外部缓冲标记为自有内存。只覆盖当前非 TLS 对齐配置。 |
| SCH-009 | A | QEMU flat 诊断交替使用超长任务名和超长单个参数，共 33 次 → 返回 ENOMEM/ENAMETOOLONG，不触发断言；失败前后非活动队列头尾和 PID 占用数不变，后续正常任务可执行，预热后堆占用不增加。 |
| SCH-010 | A | ARM64 栈帧预留请求极大尺寸和超过可用空间的尺寸 → 返回 NULL 且栈边界不变；合法预留推进栈底并减少可用尺寸。 |
| SCH-011 | A | QEMU flat 诊断以 -1、idle 优先级 0、256、257 和 INT_MAX 创建任务 → 均返回 EINVAL，不得截断为其他优先级创建任务。合法优先级由正常启动和生命周期测试覆盖。 |

## 10. GPIO 与 eMMC2 资源发现

GPIO 自动场景运行 G1 的 `test_rpi4b_gpio.sh`；eMMC2 运行
`test_rpi4b_emmc2.sh`。QEMU GPIO 自检操作的是**模拟引脚**，不是实际
板卡的电气测试。当前 GPIO 板级接口接受 BCM 2–27，非通用 GPIO 设备。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| GPIO-001 | A | 启动 GPIO 诊断镜像并测试模拟 GPIO17 输入/输出高低 → 自检通过、读回状态符合设置。 |
| GPIO-002 | A | 测试已有复用功能的模拟引脚 → 保护已有复用，不覆盖其功能。 |
| GPIO-003 | A | 禁用 GPIO 节点、修改寄存器范围或 `#gpio-cells` → 资源验证失败并报告，不访问无效寄存器。 |
| GPIO-004 | D | 调用 GPIO API 验证 BCM 2、27 及 1、28 → 合法边界按接口工作，越界返回错误且不更改寄存器。 |
| GPIO-005 | D | 节点缺失、父节点禁用、缺少 DTB 及非法地址转换分别测试 → 明确拒绝；不更改任何引脚。 |
| GPIO-006 | H | 在经过确认的板卡与接线下只读查询引脚配置、电平 → 与已知硬件状态一致，不切换方向或电平。 |
| GPIO-007 | A/H | 公共 pinctrl 模型覆盖引脚组占用、重复/保留/冲突申请、复制 lease 拒绝、mux/pull、自动回滚、FAULT 保留和显式恢复；383 个 MMIO 故障用例通过。真机写入、电气行为和 GPIO IRQ 仍未验收。 |
| GPIO-008 | A | `./tests/gpio/run_tests.sh` 使用寄存器和锁桩验证两个 bank、引脚及映射边界、复用保护和锁配对；设备树夹具覆盖板级引脚边界、禁用父节点、非法资源和失败后重新初始化；不模拟电气行为。 |
| GPIO-009 | A/H | `--pinctrl-test` 的 BSP 模型验证只读 GPIO2–27 快照及写回调固定拒绝、绑定后重新初始化不清活动映射；ARM64 编译、配置隔离及依赖拒绝通过。真机须输出 26 行 pin 状态及 `PINCTRLTEST PASS mode=hardware-readonly pins=26 error=0`，核对已知引脚并恢复 SD/CRC；当前待验收。 |
| GPIO-010 | A/H | `./tests/gpio/run_tests.sh [基础.dtb]` 的窗口/prepare 模型带基准基础 DTB 共 48 个用例，保留原始长度，仅在精确 `0xb4` legacy 长度且完整 `0xf4` 范围/映射/冲突校验后发布 BCM2711 pull 跨度；其他短长度、尾部歧义、未知重叠及来源变更拒绝，DTB/错误输出不变。三种隔离反向源码均编译成功并被断言拒绝。ARM64 实际链接通过；真机须核对 `PINCTRLWINDOW` 来源及只读快照，仍待验收。 |
| GPIO-011 | A/H | `bcm2711_pinctrl_output` 只更新本lease当前OUTPUT且latch已知的单pin，原子SET/CLR后屏障/完整状态核对；允许非OUTPUT/FAULT/复制lease、跳过前后核对/屏障、错bank、反SET/CLR、清除不确定故障或漏更新记录均被反向源码证明可由测试拒绝。28个输出操作故障和383个原组故障通过；普通GPIO/窗口回归通过，ARM64实际库/普通ELF/强制独立API ELF链接通过。无外设接入、GPIO IRQ或真机电气验收，不计全硬件完成。 |
| GPIO-012 | A/H | 板级`raspi4b_pinctrl`默认只读；显式`enable_writes`仅在完整`0xb4→0xf4`映射、无lease/claim/reservation且唯一控制器匹配时安装受限FSEL/SET/CLR/PUP_PDN回调。活动lease、非对齐/只读偏移、映射不足拒绝；升级后经lease写mux/pull并精确restore，升级幂等且controller getter可验证。6错误源码编译断言拒绝、GPIO完整回归、配置隔离及ARM64真实库/普通镜像/强制3 API ELF通过。无I²S平台实际调用、接线/电气或GPIO IRQ验收。 |
| GPIO-013 | A/H | 默认关闭`BCM2711_GPIO_IRQ`快照bank0/1六组触发寄存器，仅允许已声明所有权引脚挂接同步/异步上升、下降或双边沿回调；写后读回，失败恢复原触发位，恢复不确定锁存FAULT，dispatch仅清除已挂接GPEDS并在释放锁后回调，detach恢复原引脚触发位。6份反向控制被拒绝，完整GPIO回归、配置隔离及真实BSP ARM64库/普通镜像/强制六API ELF通过，普通镜像无IRQ核心入口；尚无GIC IRQ145/146注册、板级准入或真机边沿验收。 |
| GPIO-014 | A/H | `test_irq_resources.c` 从活动Pi 4B DTB校验唯一BCM2711 GPIO窗口、`interrupt-controller`、`#interrupt-cells=2`和恰好两组level-high SPI 113/114，规范化为GIC 145/146；错误顺序/属性/数量/flags、禁用GIC和窗口变化均拒绝，失败不改输出或DTB。21个资源用例及完整GPIO/配置回归通过；无MMIO、IRQ注册或引脚占用，不能代替真机DTB核对。 |
| GPIO-015 | A/H | 默认关闭`RASPI4B_GPIO_IRQ_RESOURCES`与`RASPI4B_GPIO_IRQ`显式安装独占GIC 145/146处理器并保持屏蔽；attach在共享bank仍有未挂接GPEDS或触发位时回滚返回`-EBUSY`；dispatch失败自动屏蔽并保留FAULT；close先屏蔽、卸载handler、再恢复原触发快照，清理失败保留供recover_close。12份反向控制全部编译成功并被拒绝，完整GPIO/IRQ回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制板级六API ELF通过，普通镜像无板级入口；尚无boot调用、水平GPIO触发或真机边沿事件验收。 |
| GPIO-016 | A/H | 默认关闭的raspi4b_gpio_event在已初始化GIC路由上提供32项有界队列；watch仅允许owned pin，ISR记录pin/level/sequence且满队列丢新并计数，drain按序取出，status报告pending/dropped/sequence，close逐pin撤销并保留失败位。完整GPIO回归、配置隔离及ARM64普通ELF/镜像/强制六API ELF通过，普通镜像无事件入口；无OS节点、阻塞消费者、水平触发或真机边沿验收。 |
| GPIO-017 | A/H | 默认关闭`DEV_GPIO`将`gpio_dev_s`发布为`/dev/gpio0..99`或合法`/dev/NAME`，实现输入/输出pin type的GPIOC读取、写入、类型查询与转换；拒绝空/非法参数、输入写、中断pin类型、缺回调及无signal/poll宿的REGISTER/UNREGISTER。17份反向控制被拒绝，完整GPIO回归、Pi 4B配置隔离及ARM64库/普通ELF/raw镜像/强制四注册注销API ELF通过，普通镜像无入口且nm -u为空；上层不申领pin，尚无Pi pin lease节点、信号投递或真实读写验收，hardware_verified=false。 |
| GPIO-018 | A/H | 默认关闭`RASPI4B_GPIO_NODE`显式申领GPIO2..27并发布`/dev/gpioN`，只接纳输入浮空/上拉/下拉和推挽输出；原输出latch未知、ALT、开漏、中断类型及越界pin拒绝。每次访问check lease，输出走原子pinctrl_output，类型切换重apply，关闭先注销再restore/release，初始化/关闭故障保留供recover_close。18份反向控制被拒绝，完整GPIO回归、Pi 4B配置隔离及ARM64库/普通ELF/raw镜像/强制四节点API ELF通过，普通镜像不自动导出且nm -u为空；尚无真实接线/电平、中断事件或长期并发，hardware_verified=false。 |
| GPIO-019 | A/H | `DEV_GPIO_NSIGNALS`默认4槽、支持0槽编译；GPIOC_REGISTER按PID注册1..63信号，同PID只更新信号号、满槽ENOSPC，首个注册attach/enable、末个注销disable/detach，末句柄关闭清理全部槽，注册期间拒绝改动pin type；ISR递增int_count并以SI_QUEUE发送pin值，attach/enable/disable/detach失败传播并保留清理故障。`RASPI4B_GPIO_NODE_IRQ`要求同控制器健康IRQ owner，仅接纳上升/下降/双边沿，使能前复核lease并在关闭/注销时撤销本pin回调，不关闭调用者路由。39份反向控制被拒绝；完整GPIO回归、配置隔离及ARM64普通ELF/强制23符号API ELF通过，两ELF无未解析符号；尚无真实排针/GIC边沿或任务信号实机投递，`hardware_verified=false`。 |
| GPIO-020 | A/H | `raspi4b_gpio_irq_initialize_board`从当前FDT和唯一BSP GPIO provider取得映射，未映射时按需初始化、已有provider时复用不重建，构造有界直接MMIO并完整传入IRQ owner；拒绝空/重复owner、缺失provider和MMIO/初始化错误，不选择或claim pin、不启用borrowed GIC线或改变路由关闭所有权。13份反向控制被拒绝；完整GPIO回归、配置隔离及ARM64普通ELF/强制16符号API ELF通过，普通镜像无新增入口且两ELF无未解析符号；尚无真实排针/GIC边沿或任务信号验收，`hardware_verified=false`。 |
| GPIO-021 | A/H | 默认关闭`RASPI4B_GPIO_CLI`注册`gpio status|open|close|recover`，只接受GPIO2..27和明确模式/latch断言，支持float/up/down、output-low/high及rising/falling/both；输出/原输出pin缺失latch拒绝，边沿先创建IRQ路由再创建节点，失败回滚或保留供recover，close/recover按节点→路由顺序并传播错误。23份反向控制被拒绝；完整GPIO回归、配置隔离及ARM64普通ELF真实命令表注册/强制19符号API ELF通过，两ELF无未解析符号；尚无真实排针/GIC边沿或任务信号实机投递，`hardware_verified=false`。 |
| I2C-001 | A/H | `./tests/i2c/run_tests.sh` 覆盖公共 BSC 核心 691 个单消息、1556 个 Sr MMIO 故障用例、FIFO 长度/频率/地址边界、16 消息链、软件及 CLKT 超时、停滞时钟预算、STOP 竞态、NACK、短读/超额数据、读 abort、自动恢复与失败隔离；ARM64 驱动库编译通过。板级总线、指定外设电气/真实 Sr 波形/收发待实现与验收。 |
| I2C-002 | A/H | OS master 直接链接真实 core/MMIO，I2C_RESET 开/关 ABI 均覆盖 STOP/NOSTOP/NOSTART、跨组全部预检、共用 deadline、gather/部分 scatter、申请失败及 mutex init/lock/unlock/destroy 失败、硬件 FAULT 和显式恢复；通用 RESET 拒绝且无 MMIO。四种 Sr/预检/超时/回填反向源码均编译成功并被测试拒绝。无 BSP 客户端或设备节点，不能代替真机验收。 |
| I2C-003 | A/H | 纯 DTB 板级资源解析覆盖直接 BSC0/1/3/4/5/6、状态/祖先、MMIO/IRQ/CPRMAN、旧/新 pin 编码及合法组合、pinctrl/直接 GPIO/hog 冲突、错误输出不变和 DTB 不变；57 个独立用例，带基准基础 DTB 为 75 个并核对 15 个 pin group。基础禁用节点及未修补串口占位值拒绝，正向变体仅在主机内存，GPIO `0xb4` 范围不扩大。三种 pull/引脚/MMIO 反向控制均编译成功且被拒绝，配置隔离与完整 ARM64 链接通过；无 MMIO、无实际 lease 或总线注册。 |
| I2C-004 | A/H | 条件性父频率上界模式覆盖 30 组 parent/request（含 UINT32_MAX）、不可表示无 MMIO、向上报告及 core/OS Sr；报告 actual=0，上界标志独立。把上界当固定值、声称非零 actual 或向下取整的三种反向控制被拒绝；两种 OS ABI 和强制纳入两入口的 ARM64 ELF 链接通过。调用方仍须提供整个操作/失败/恢复期间的持续上界保证，并验证 DEL/电气时序；尚无 BSP 准入或实际总线验收。 |
| I2C-005 | A/H | 板级生命周期直接链接实际 DTB/core/master/pinctrl，两种 ABI 各 676 个跨资源故障用例：platform 部分获取、fixed/ceiling、精确原 pin、apply/反向清理、BSC 停机→pin 核对/恢复/释放→platform 释放及显式恢复关闭。每种 ABI 106 个 mutex 故障仅验证隔离，需丢弃模拟 OS/设备，不能视为软件恢复完成。覆盖 disabled DTB、初始 ENABLE/TA、只读 pin provider、未指定 pull、外部 mux 变化、正返回值及重新初始化拒绝。五种反向控制被断言拒绝，配置依赖/QEMU/SMP 拒绝和完整 ARM64 链接通过；无实际 clock provider、自动总线注册或真机收发验收。 |
| I2C-006 | A/H | 默认关闭`I2C_DRIVER`注册`/dev/i2c0..99`并实现1..16消息`I2CIOC_TRANSFER`；覆盖重复master/path、分配/mutex/VFS注册失败回滚、打开引用与busy注销、长度/buffer/flags预检、正返回归一、reset开关、两线程真实串行化、lock/unlock故障隔离、迟到open拒绝及VFS失败quarantine。I2C_RESET两种ABI均通过；8份反向控制被断言拒绝，完整I²C回归、Pi 4B配置隔离及两种真实BSP ARM64库/普通ELF/镜像/强制四API ELF通过，普通镜像无上层入口；尚无BSP启动注册、实际provider或真机外设验收。 |
| I2C-007 | A/H | 默认关闭`RASPI4B_I2C_DEVICE`在真实resources/BSC/pinctrl/platform总线ready后注册字符节点；测试覆盖初始化失败、字符注册回滚及二次清理失败、忙打开不改状态、先注销再关bus、上层unlock故障后`-ENOENT`恢复和bus关闭失败后recover_close。5份反向控制被断言拒绝，完整I²C回归、配置依赖拒绝及真实BSP ARM64库/普通ELF/镜像/强制三API ELF通过，普通镜像无组合入口；尚无boot调用、实际provider或真机收发验收。 |
| I2C-008 | A/H | 默认关闭的`raspi4b_i2c_vpu_clock`只安装只读CPRMAN VPU clock20范围获取/释放回调；要求调用者显式持续min..max，拒绝错误资源时钟、CPRMAN fault、未启用/无效源、零/超界rate和固定/上界范围外观测，第二次acquire拒绝，release重新观测并在漂移/读取失败时保留acquired/fault。完整范围边界及错误传播由模型覆盖，4份反向控制编译后被拒绝；不写VPU/PLL/gate，不将固件limits或单次观测当作lease，hardware_verified=false。 |
| I2C-009 | A/H | 默认关闭的`RASPI4B_I2C_BOARD`组合实际BSC资源、全局可写pinctrl、两脚原状态、direct MMIO/ARM generic timer/IRQ transition及只读VPU平台；显式配置/helper采用保守默认限额并在bus清理失败时保留board，close/recover严格区分。覆盖非法参数、pinctrl/resource/clock/bus故障、保留初始化、MMIO越界、状态无硬件访问、外部bus fault及恢复关闭。7份board反向控制编译后被拒绝，完整I²C回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，普通镜像无board入口，hardware_verified=false。 |
| I2C-010 | A/H | 默认关闭`RASPI4B_I2C_NODE`把ready的真实BSC board注册为`/dev/i2cN`，仅使用显式250..500MHz父源契约；初始化/字符注册失败回滚，二次清理失败保留供recover_close，忙打开/注销失败不释放board，健康close及外部故障recover_close均先注销节点再关闭或恢复board。7份反向控制编译成功并被测试拒绝，完整I²C回归、Pi 4B配置隔离及启用组合ARM64普通ELF/raw镜像/强制十API ELF通过，关闭组合基线无入口；尚无启用DTB下的真机节点或指定外设收发。 |
| I2C-011 | A/H | 默认关闭`RASPI4B_I2C_BOOT`在late-init逐个尝试FDT启用BSC0..6，disabled跳过、其他错误回滚；清理失败保留mask/fault与静态组合，恢复逐个按真实fault选择close或recover_close，正返回归一且状态错误安全选择恢复。12份反向控制编译成功并被测试拒绝，完整I²C回归、配置依赖/隔离及真实BSP ARM64普通ELF/raw镜像/强制十API ELF通过，反汇编和map确认启动调用链且nm -u为空；参考SD-root DTB中全部I²C节点disabled，尚无持续时钟、接线/电气或真机验收，hardware_verified=false。 |
| I2C-012 | A/H | 显式`raspi4b_i2c0mux_resources`/`raspi4b_i2c_board_initialize_mux`/`raspi4b_i2c_node_initialize_mux`支持i2c0mux channel0(GPIO0/1 ALT4)和channel1(GPIO44/45 ALT5)，要求启用mux/父BSC0、唯一reg0/1、精确两状态名和合法group；两状态均校验，仅所选路冲突检查并排除BSC0/mux自身，直接节点并存拒绝。79个DTB资源用例、显式board/node通道与18份反向控制通过，完整I²C回归、配置隔离及ARM64普通ELF/raw镜像/强制三API ELF通过且nm -u为空；不按别名/电平猜通道、不自动boot，参考DTB mux仍disabled，尚无真实overlay、切换上电时序或外设收发验收，hardware_verified=false。 |
| SPI-001 | A/H | `bash tests/spi/run_tests.sh` 直接链接normal SPI核心及独立64字节FIFO/移位模型，494场景覆盖mode0..3/CS0..1、1..65535长度、TX/RX满载、原地/dummy/discard、分频/零编码、19请求/25准入拒绝、37处MMIO两种故障效果、初始化读失败、绝对期限/冻结/倒退/晚字节、额外RX/丢写、重入及FAULT保留/显式恢复；16种错误源码全部编译且被断言拒绝，前后基线通过。默认关闭及3种非法平台配置拒绝通过；两个ARM64库和独立四API ELF链接通过，正常ELF无SPI调用。没有BSP/OS入口或真机收发，AUX/IRQ/DMA及实际clock/pin/指定外设验收仍未完成。 |
| SPI-002 | A/H | 默认关闭的normal SPI DTB资源直接链接真实BSP/shared/libfdt，105独立/含基础DTB130用例覆盖五控制器/四mode、35信号路由、native CS、显式单双外设、clock/IRQ/MMIO、状态祖先、pin/GPIO/hog冲突、未知能力/电气拒绝、end wrap及DTB/失败输出不变；17种错误源码全部编译且被断言拒绝，前后基线通过。shared提取后的I²C完整回归、配置依赖、三种ARM64库/正常镜像与独立资源/生命周期API ELF链接通过；正常ELF没有新增SPI入口。真实基础禁用/GPIO CS/缺外设/未修补UART占位保守拒绝，正向变体仅在内存；无MMIO、clock/pin lease、节点或真机收发。 |
| SPI-003 | A/H | 默认关闭的任务序列适配直接链接真实OS描述/master/core与独立FIFO模型，最小/可选字段ABI各485/489用例：四模式/两CS/连续分组、16片段/65535总字节、完整预检/全TX快照/重叠缓冲/部分RX、显式完整设备ID/限速、分配/同步失败、37/74处单/双组MMIO两种写效果、跨组绝对期限/倒退及关闭/恢复。每ABI四个mutex不确定场景仅验证隔离，不冒充软件恢复。20变体各两ABI编译并被断言拒绝，前后基线、五种非法配置拒绝、三种ARM64库/镜像与独立五API ELF通过；正常ELF无SPI调用。接口返回errno，不发布void exchange/select的通用spi_dev_s；尚无实际BSP生命周期、clock/pin provider、节点或真机收发。 |
| SPI-004 | A/H | 默认关闭的BSP生命周期直接组合真实DTB/resources/master/core/GPIO/pinctrl，两ABI各244个正常边界、四类效果共976次跨资源故障；五normal路由、完整ID/DTB模式限速/稀疏CS1、时钟/映射/原状态拒绝、部分acquire、只读/正provider、未知pull/已知latch、外部mux变化、外层bus别名、master→pin→platform关闭及显式恢复。每ABI906个fixture完整关闭，113个mutex不确定模拟OS仅隔离后丢弃。17变体各双ABI编译并断言拒绝，前后基线、七非法配置拒绝、GPIO/I²C回归和两种ARM64库/镜像/独立四API ELF通过；普通镜像无SPI运行入口，无实际platform/pin provider或新真机，不计全硬件完成。 |
| SPI-005 | A/H | core/master/BSP显式initialize_ceiling保留fixed API；上界模式actual=0/标记true且分频仍向上取偶数，合法请求首个MMIO前报告planned bound。1032 core、972/980 master、两ABI各1952次生命周期故障（1814完整关闭fixture/226仅隔离丢弃OS）；半周期父频率变化、四mode/两CS/FIFO/极端分频、慢时钟绝对期限、跨组收发及BSP契约传递通过。11错误实现各两ABI编译/断言拒绝，三层各两ABI前后基线和两种ARM64七API ELF通过；普通镜像无SPI入口。真实持续上界/无毛刺/外设时序由BSP另行证明，观测不等于lease，无新增真机或全硬件完成。 |
| SPI-006 | A/H | 默认关闭的AUX SPI1/2核心直接链接独立四槽FIFO/移位器/CS尾部模型，1047场景覆盖mode0/2、MSB-first、1..65535长度、24位包、固定/ceiling父频率、GPIO CS0/2/31、TX dummy/discard/原地、24准入/26预检、52个MMIO/CS边界五种故障效果、超时/冻结/倒退、额外RX/静默丢写及显式恢复。健康完成要求在移位器/CS尾部结束前保持BUSY；尾包屏障避免短包误报丢失的完整包。22错误源码全部编译并被断言拒绝，前后基线、默认关闭及三种非法平台拒绝、三个ARM64配置真实库/普通ELF/独立四API与组合十一API ELF通过；普通ELF无AUX/SPI入口。无AUX实际资源/gate/provider/OS入口、CPHA1/native CS、指定外设/逻辑分析仪或真机验收，不计全硬件完成。 |
| SPI-007 | A/H | 默认关闭的AUX SPI板级DTB资源直接链接实际解析器/shared/libfdt，86个只读场景覆盖Pi4B SPI1 MMIO/共享IRQ拓扑、CPRMAN→AUX clock1门控链、GPIO provider、显式active-low CS、mode0/2单lane外设、GPIO19..21 ALT4、69类畸形字段与pinctrl/GPIO/MMIO/provider冲突；失败不改DTB/不发布输出。真实基础DTB禁用，仅内存启用仍缺CS/pinctrl拒绝，SPI2明确ENOTSUP。20错误实现编译并断言拒绝，前后基线、默认关闭/缺依赖拒绝和两种ARM64实际库/普通镜像/独立五API ELF通过；普通镜像无AUX入口。无真实gate/clock/pin/GPIO provider、失败恢复生命周期、OS/节点、指定外设或真机验收。 |
| SPI-008 | A/H | 默认关闭的AUX SPI1生命周期组合真实resources/core/共享pinctrl/GPIO；平台取得共享门控掩码和固定/边界时钟，pinctrl租约驱动active-low CS并调用外部时序。固定/ceiling、mode0/2双设备、设备mask/模式/限速、22非法配置、别名/中断、初始化及跨资源释放故障、正返回、CS时序和pinctrl故障外部修复均检查。15错误源码编译并断言拒绝，前后基线、完整SPI/配置7拒绝、ARM64真实库/普通镜像/独立五API ELF通过；普通镜像无入口。无实际platform/provider、可写pinctrl policy、OS mutex/节点或真机验收。 |
| SPI-009 | A/H | 默认关闭的`raspi4b_spi_vpu_clock`只安装normal SPI的只读CPRMAN VPU clock20 acquire/release回调；调用者显式给连续min..max，拒绝错误时钟、CPRMAN fault、无效源/父频、零/超界/范围外rate、重复acquire，release重观测并在漂移/读取失败时保留acquired/fault，等范围返回固定值、宽范围返回上界。4份反向控制编译后被拒绝；不写VPU/PLL/gate，单次观测与固件limits不是lease，hardware_verified=false。 |
| SPI-010 | A/H | 默认关闭的`RASPI4B_SPI_BOARD`组合真实normal SPI资源、五个信号原状态、受限可写板级pinctrl、direct MMIO/ARM generic timer、显式两个native-CS ID及只读VPU平台，等范围走fixed、宽范围走ceiling；初始化不发事务，bus清理失败保留board供recover_close。覆盖参数/资源/pinctrl/clock/bus故障、MMIO边界、fixed/ceiling选择、状态、外部fault及close/recover；8份board反向控制编译后被拒绝，完整SPI回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，普通镜像无board入口，hardware_verified=false。 |
| SPI-011 | A/H | 共享`raspi4b_vpu_range_observe`供I²C/normal/AUX SPI适配器验证CPRMAN clock20的启用/source/parent/rate/故障与显式min..max，只读且仅成功发布observed；不写寄存器、不取得lease，观测本身不证明连续。完整I²C/SPI回归及真实BSP ARM64强制链通过；2份反向控制（忽略CPRMAN fault、忽略范围）编译后被拒绝，hardware_verified=false。 |
| SPI-012 | A/H | 默认关闭的`RASPI4B_AUX_SPI_BOARD`组合真实AUX SPI1资源、共享AUX gate bit1、只读VPU范围、direct AUX/SPI MMIO/timer、三信号/GPIO CS原状态及调用者显式timing/隐藏latch契约；acquire保持其它AUX位，release先恢复门控再释放VPU，等范围fixed/宽范围ceiling，保留故障供recover_close。测试覆盖资源错配、bit保持/漂移、MMIO边界、latch/timing传播、状态和恢复；10份board反向控制及2份共享观测反向控制被拒绝，完整SPI回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/强制六API ELF通过，普通镜像无board入口，hardware_verified=false。 |
| SPI-013 | A/H | 默认关闭`SPI_DRIVER`以错误返回型`spi_master_s`发布`/dev/spi0..99`并执行`SPIIOC_TRANSFER`；校验1..16段/65535累计字节、mode/nbits/频率、末尾deselect、delay/cmd/hwfeature、指针回绕及TX/RX覆盖描述符，负错误传播、非法正值归一`-EIO`。保留打开引用、忙注销、mutex锁定/解锁故障隔离、迟到open拒绝与VFS失败quarantine。可选字段两ABI、18份反向控制被拒绝，完整SPI回归、Pi 4B配置隔离及ARM64驱动库/普通ELF/raw镜像/强制二API ELF通过，普通镜像无入口且nm -u为空；无BSP节点/boot或真实SPI传输，hardware_verified=false。 |
| SPI-014 | A/H | 默认关闭`RASPI4B_SPI_NODE`仅接受normal SPI0/3/4/5/6和显式250..500MHz范围，以`SPIDEV_USER((bus<<1)|cs)`映射native CS ID，并在真实board ready后发布`/dev/spiN`；传输直接委托bus。覆盖注册失败回滚、二次清理失败保留、忙打开、健康close及外部故障recover_close均先注销、恢复失败保留和状态查询。10份反向控制被拒绝，完整SPI回归、Pi 4B配置隔离及ARM64普通ELF/raw镜像/强制十API ELF通过，普通镜像含节点调用链；尚无真实外设或DTB启用节点。 |
| SPI-015 | A/H | 默认关闭`RASPI4B_SPI_BOOT`在late-init尝试全部FDT启用normal SPI0/3/4/5/6并明确跳过独立AUX SPI2；disabled跳过，其他错误逆序回滚，清理失败保留mask/fault，恢复逐个按真实fault选择close或recover_close。13份反向控制被拒绝，完整SPI回归、配置依赖/隔离及ARM64普通ELF/raw镜像/强制十API ELF通过，反汇编和map确认启动链且nm -u为空，关闭组合基线无入口；参考DTB全部SPI节点disabled，尚无真实片选时序/收发或恢复验收，hardware_verified=false。 |
| SPI-016 | A/H | 默认关闭`RASPI4B_AUX_SPI_NODE`保留调用者显式VPU/latch/timing契约并发布`/dev/spi1`；以独立`SPIDEV_USER(0x100|(bus<<5)|cs)`匹配已启用GPIO-CS设备。序列适配器在MMIO前校验1..16段/65535字节/mode0或2/设备频率并快照全量TX，按deselect拆连续CS组；100ms总期限、时钟倒退、partial RX、分配失败、不重放、忙打开、回滚、清理保留与外部故障恢复均覆盖。20份反向控制被拒绝，完整SPI回归、配置隔离及ARM64库/普通镜像/强制四API ELF通过，普通镜像无自动节点入口且nm -u为空；无真实latch/timing授权或GPIO-CS外设验收，hardware_verified=false。 |
| PWM-001 | A/H | 默认关闭的BCM2711 PWM公共核心直接链接真实驱动与独立双通道寄存器模型，23组/100个初始化/apply/restore MMIO故障边界覆盖range/duty、极性/SBIT、先停后改写、固定/ceiling、重入、原静态配置、外部漂移和显式恢复。18错误源码编译并断言拒绝，前后基线、配置3拒绝、QEMU/硬件ARM64真实库/普通镜像/独立六API ELF通过；普通镜像无PWM入口。无DTB资源/时钟/引脚/provider/OS、FIFO/DMA/serialiser/M-S、音频或真机波形验收。 |
| PWM-002 | A/H | 默认关闭的PWM板级DTB资源直接链接真实解析器/shared/libfdt，68只读场景覆盖PWM0/1精确映射、clock30、assigned提示成对、无DMA、GPIO12/13/18/19/40/41/45合法路由、GPIO52/53内部拒绝、单/双通道及pinctrl/GPIO/MMIO冲突。真实基础DTB仍拒绝；16错误源码编译并断言拒绝，前后基线、默认关闭/缺依赖拒绝、ARM64真实库/普通镜像/独立七API ELF通过。无实际连续时钟/pin生命周期、OS、DMA/FIFO/serialiser/M-S、音频或波形验收。 |
| PWM-003 | A/H | 默认关闭的PWM生命周期组合真实resources/core/shared pinctrl/GPIO；平台取得持续固定/上界PWM clock，apply前只读核对pin并拒绝外部漂移，核心执行双通道改写及失败恢复，关闭先停输出恢复PWM再释放pin/platform。固定/ceiling、单路由mask、别名/中断、初始化及释放故障、显式关闭通过；14错误源码编译并断言拒绝，前后基线、配置7拒绝、ARM64真实库/普通镜像/强制13 API ELF通过。普通镜像无入口。无实际provider/policy、OS、音频或真机波形验收。 |
| PWM-004 | A/H | 默认关闭的RASPI4B_PWM_CLOCK把PWM平台acquire/release绑定到CPRMAN clock30固定54MHz振荡器租约；只接受clock_id=30，返回实际parent_hz，获取/释放失败分别保持原状态与acquired供重试，释放恢复原CTL/DIV。5份反向控制被拒绝，完整PWM回归、配置隔离及ARM64真实库/普通ELF/镜像/强制一API ELF通过，普通镜像无适配器入口；无PWM控制器/pin/电源所有权、boot入口或真机波形验收。 |
| PWM-005 | A/H | 默认关闭的RASPI4B_PWM_DEVICE组合真实DTB resources、板级可写pinctrl、精确原pin、IO、CPRMAN固定父源适配器和PWM bus；初始化不输出，失败保留可恢复bus，apply/restore/close委托并拒fault后操作。完整PWM回归、配置隔离及ARM64普通ELF/镜像/强制五API ELF通过，普通镜像无组合入口；无boot调用、完整GPIO/power provider或真机波形验收。 |
| PWM-006 | A/H | RASPI4B_PWM_BOARD提供initialize_board：从已初始化raspi4b_clock取CPRMAN，按实例绑定0xfe20c000/0xfe20c800的0x28 MMIO回调并进入真实设备组合；无输出/boot/OS节点，provider错误返回。完整PWM回归、配置隔离及含firmware/CPRMAN的ARM64普通ELF/镜像/强制board API ELF通过，强制ELF nm -u为空；无真实GPIO/power provider或真机波形验收。 |
| PWM-007 | A/H | 默认关闭的RASPI4B_PWM_SESSION在板级设备上建立单owner显式会话；open校验实例/上界、任务上下文和互斥，取得固定clock30并保留已停止快照；apply严格校验channel/range/duty并保留另一通道配置，无效参数不写硬件，失败保存fault并拒绝继续操作；restore停输出但保留session，close/recover_close按设备安全顺序释放且保留未完成清理。中断上下文、第二owner、init瞬态/保留故障、单/双通道、apply/restore/close故障和状态快照均有模型覆盖；6份会话反向控制编译成功并被拒绝，完整PWM回归、配置隔离和真实BSP ARM64普通ELF/镜像/强制六API ELF通过，普通启动不打开会话，hardware_verified=false。 |
| PWM-008 | A/H | 默认关闭的RASPI4B_PWM_CLI注册`pwm status|open|set|restore|close|recover`；严格解析十进制UINT32、实例/通道、2..UINT32_MAX周期、0..range占空比、normal/inverted、idle-low/idle-high及on/off，核对活动实例并传播负错误、归一正返回值；status无硬件访问。边界/错误/成功参数透传和输出格式由可控会话模型覆盖，4份shell反向控制编译成功并被拒绝；配置隔离及真实BSP ARM64镜像包含命令、六个session API和完整调用链，强制ELF nm -u为空，hardware_verified=false。 |
| EMMC-001 | A | 分别运行无模拟卡及有模拟卡的只读探测 → 正确报告状态，镜像 SHA-256 不变。 |
| EMMC-002 | A | 禁用控制器或提供无效资源 → 探测报告失败，不访问越界寄存器。 |
| EMMC-003 | H | 在真机只读读取控制器资源/状态 → 记录 DTB 与寄存器结果，不仅凭 `broken-cd` 控制器状态认定插拔可用。 |
| EMMC-004 | D | 在模拟控制器中注入寄存器超时及状态不一致 → 有界失败、报告阶段，不将探测结果当作扇区读写通过。 |

## 11. SD 块设备

只读用 G2 的 `test_rpi4b_sd_read.sh`，写入自检只用
`test_rpi4b_sd_write.sh` 自建的一次性 QEMU 镜像。正常 QEMU 测试
不会写实体设备；裸 `--sd-write` 与 `--sd-fat` 的保护范围不同。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| SD-001 | A | 用只读配置分别启动带卡和无卡环境 → 带卡报告 `/dev/mmcsd0` 只读就绪，无卡报告初始化失败。 |
| SD-002 | A | 用 SDSC 临时镜像读取首、次和末扇区 → 读出内容与镜像对应字节一致。 |
| SD-003 | A | 用 SDHC 逻辑 4 GiB 稀疏镜像读取首、次和末扇区 → 数据匹配，按卡类型计算正确地址。 |
| SD-004 | A | 从首扇区连续读两个扇区，再读末扇区并尝试单扇区和跨卡尾越界读 → 有效数据一致，越界被拒绝。 |
| SD-005 | A | 无卡或控制器禁用时初始化 → 在测试超时内报告失败，不伪造可用设备。 |
| SD-006 | A | 只读测试前后对完整临时镜像计算 SHA-256 → 完全一致。 |
| SD-007 | D | 在只读配置尝试通过块设备写入 → 返回只读错误或拒绝，完整镜像不变。 |
| SD-008 | A | 对无写测试标记的一次性镜像运行写入自检 → 拒绝写入、镜像不变。 |
| SD-009 | A | 对带指定测试标记的 SDSC/SDHC 一次性镜像运行自检 → 指定扇区内容与预期逐字节一致，其余部分不变。 |
| SD-010 | A | 对模拟写保护镜像运行写入自检 → 写入拒绝，镜像不变。 |
| SD-011 | D | 分别注入命令超时、数据校验错误和控制器错误 → 返回具体失败并将设备标记不可用；按当前策略重启后重新初始化。 |
| SD-012 | D | 请求长度为零、末尾后一扇区、超过容量和整数溢出的范围 → 按接口约定处理或拒绝，不越界读写。 |
| SD-013 | D | 竞争发起多个块读写请求 → 访问按驱动锁序列化，结果不交错；失败后锁可释放。 |
| SD-014 | D | 构造不支持的卡类型/容量 → 明确拒绝，不当成可访问 SDHC；当前不承诺 SD v1、MMC/eMMC、SDIO、UHS、DMA、中断或热插拔。 |
| SD-015 | H | 真机只读诊断读取首、次、末扇区，与同一卡的可信只读参考比对 → 内容/校验一致；不发送写命令。 |
| SD-016 | D | 需新增卡模拟器或驱动故障注入：读写过程中复位、卡失响应、写超时 → 错误可见且不超范围写；不以拔插真卡替代。 |

## 12. MBR 分区、FAT 与持久化

自动场景使用 G2 的 `test_rpi4b_sd_fat.sh`。本组所有损坏布局只在
**一次性镜像副本**中构造；每个场景重新创建或恢复镜像。预期非法
布局不得挂载可写根文件系统，也不得回退为可写 TMPFS。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| FAT-001 | A | 使用合法两分区 FAT32、第二分区卷标 `SINXOSDATA` 启动 → 数据分区成功作为可写根挂载。 |
| FAT-002 | A | 无卡、空镜像或错误 MBR 签名 → 报错且不能创建持久文件。 |
| FAT-003 | A | 第 2 分区缺失、类型非法或范围越过介质，以及第 1/2 分区重叠 → 拒绝挂载及写入。 |
| FAT-004 | A | 第 3 分区与第 2 数据分区重叠 → 拒绝挂载；原镜像系统区不变。 |
| FAT-005 | A | 分别构造第 1/3、1/4 分区完全与部分重叠 → 拒绝挂载和写入，镜像保持不变。 |
| FAT-006 | A | 分别构造 2/4 和 3/4 分区完全/部分重叠、相邻但不重叠 → 重叠拒绝，相邻合法情况可挂载；检查镜像未被修改。 |
| FAT-007 | A | 修改数据分区 BPB 的隐藏扇区或卷标 → 拒绝并报告，不回退可写根。 |
| FAT-008 | D | 修改 BPB 扇区大小、总扇区、簇及 FAT 几何边界 → 无效组合拒绝；合法边界按支持的 FAT32 契约处理。 |
| FAT-009 | D | 输入 GPT、扩展分区或超过当前扇区整数上限的布局 → 明确拒绝，不将其当作支持格式。 |
| FAT-010 | A | 对已验证数据分区执行边界自测 → 有效分区可打开，越过起止边界及非法计数的写入被拒绝。 |
| FAT-011 | A | 经整卡块设备尝试对系统区写入（FAT 模式）→ 拒绝；完整 MBR 与系统分区前后哈希一致。 |
| FAT-012 | A | 模拟卡写保护 → 不挂载可写根，文件写入失败，镜像哈希不变；现有测试不要求特定写保护错误码。 |
| FAT-013 | A | 创建、覆盖、追加并读取文件 → 内容与输入一致；同步错误注入另见 FAT-016。 |
| FAT-014 | A | 正常重启 QEMU 后再读数据分区文件 → 内容保持；该结果不代表突然断电安全。 |
| FAT-015 | A | 测试后对两个分区执行 `fsck.fat -n` → 无需修复且检查成功，MBR 和系统区哈希不变。 |
| FAT-016 | D | 模拟空间不足、写失败、`fsync` 或关闭失败 → 命令报告错误，记录部分文件和可恢复状态，不报写入成功。 |
| FAT-017 | D | 对打开中的文件、重命名和复制进行正常重启测试 → 按明确的同步契约检查数据和元数据；不能假定 `cp`/`reboot` 自动实现原子性或全局同步。 |
| FAT-018 | D | 在受控 QEMU 环境对写入各阶段中断进程并重启镜像副本 → 记录文件及 `fsck` 结果；在声明掉电保证前先定义可接受状态。 |
| FAT-019 | D | 并发初始化分区与写入，覆盖注册到写保护区间发布之间的状态 → 不允许越界写，也不应错误报告设备已完全就绪。 |
| FAT-020 | H | 专用卡经过授权的写入/正常重启测试：用户区创建并验证内容，测试前后比较 MBR 和完整系统区 → 内容及隔离符合约定；执行前先完成只读及原启动路径验证。 |
| FAT-021 | D | 第 1 分区缺失、第一分区位于第二分区之后 → 拒绝挂载；每种布局独立验证镜像未被写入。 |
| FAT-022 | D | 单独破坏数据区 BPB 的 FAT32 标识 → 拒绝挂载，不回退可写根。 |
| FAT-023 | D | 在有效数据分区最后一个合法扇区写入并读回 → 数据一致，且完整系统区不变。 |
| FAT-024 | A | 将非空文件复制覆盖更长的已有目标 → 目标内容精确相同且无旧尾部；之后创建目录和多扇区文件，重启后副本仍正确、`fsck.fat -n` 成功，防止截断后的句柄继续使用已释放簇链。 |
| FAT-025 | A | 复制自身及仅大小写不同的别名 → EINVAL，源非空内容保留；两个不同空文件可以互相覆盖，同一空文件的大小写别名仍拒绝，不能用起始簇 0 判断身份。 |
| FAT-026 | A | G2 在点父路径写入非空文件、复制并读取，穿越 `/dev/..` 后访问数据目录 → 内容一致，正常重启后仍可读；缺失/非目录前缀写入拒绝。测试后两分区 fsck 成功、系统区不变。 |
| FAT-027 | A | G2 对末尾 `.`/`..` 执行 rmdir 和 mv → 拒绝且目录、源内容保留；通过合法点父路径创建、删除空目录及重命名文件成功，重启后新路径内容保持。 |

## 13. SD 整盘镜像 CLI

自动场景运行 G3；输入为临时启动目录与**不存在的输出镜像文件**。
产物是文件，不会直接写实体卡。每个涉及失败的测试同时确认没有发布
不完整目标文件。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| IMG-001 | A | 自动大小生成包含启动文件的镜像 → 成功，分区、FAT 格式及复制文件内容符合测试预期。 |
| IMG-002 | A | 增大启动文件集合并使用自动系统区大小 → 系统区随需求增长且启动文件校验一致。 |
| IMG-003 | A | 指定合法 `--boot-size` → 系统区达到指定大小（按 MiB 向上取整），数据区使用剩余空间。 |
| IMG-004 | A | 对非 MiB 但按 512 字节对齐的整盘大小生成镜像 → 合法输入可成功，大小和分区边界正确。 |
| IMG-005 | A | 输出路径已存在 → 工具拒绝覆盖，已有文件内容不变。 |
| IMG-006 | A | 输出路径位于启动目录中 → 拒绝，避免把生成文件再次纳入输入树。 |
| IMG-007 | A | 指定使数据区不足的系统区大小，或放入无法容纳的启动文件 → 返回失败，不发布目标文件。 |
| IMG-008 | A | 启动文件含 FAT 大小写冲突或符号链接 → 报错并拒绝发布。 |
| IMG-009 | A | 复制隐藏文件和嵌套目录 → 镜像内目录与文件内容和源一致。 |
| IMG-010 | D | `--size`/`--boot-size` 使用支持的 B、KB、MB、GB、KiB、MiB、GiB 及零、负数、无效后缀 → 合法数值正确转换，非法值明确拒绝。 |
| IMG-011 | D | `--size 113MiB --boot-size 48MiB` → 数据区恰好 64 MiB 并成功；整盘改为 `118488576B`（少 512 字节）→ 拒绝；`--boot-size 50331136B` 向上取整后仍为 48 MiB，合法；`--boot-size 47MiB` → 拒绝。 |
| IMG-012 | D | 源目录不存在、不可读、读取中变化、输出目录无权限、磁盘空间不足 → 明确报错，目标不发布；避免对共享目录更改权限。 |
| IMG-013 | D | 注入 `mkfs.fat`、mtools、内容校验、`fsync`、发布失败 → 返回非零，清理临时产物，不覆盖目标。 |
| IMG-014 | D | 两个进程竞争发布同一新输出路径 → 最多一个成功，另一个报告已存在；成功结果完整。 |
| IMG-015 | D | 大小写冲突、FAT 不兼容字符、深层路径、空目录分别构造 → 按记录的 FAT 名称规则拒绝或完整复制，不静默丢文件。 |
| IMG-016 | H | 按受控真机启动方案准备完整固件和 DTB 后，在专用介质验证所生成镜像启动 → 进入预期固件和 SinxOS；单元测试通过本身不证明可启动。 |

## 14. 真机验收和安全边界

真机用例需使用**真机配置**，具体准备见[硬件指南](../docs/rpi4b-hardware.md#安全建立真机基线)。
先记录现场及完整备份，使用可恢复的 RAM 启动或专用卡；不得依赖当前
主力启动卡进行破坏性实验。未满足安全前置条件时记 `BLOCKED`。

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| HW-001 | H | 确认板卡修订、RAM、电源、固件、DTB、镜像哈希及串口接线 → 均有记录，且镜像为真机配置。 |
| HW-002 | H | 保持原启动介质及数据不变，先验证已有固件/U-Boot 路径 → 按既有配置启动，保留串口日志；失败则停止后续写入测试。 |
| HW-003 | H | 安全加载真机 CLI → 进入 shell，`help`、`uname`、`uptime` 可交互；记录所用 DTB。 |
| HW-004 | H | 读取并检查实际 DTB 的内存、保留区和堆范围 → 确认不与已知保留区及固件区域重叠；无法确认时记 `BLOCKED`。 |
| HW-005 | H | 在不修改引脚复用的前提下只读 GPIO → 与已知接线和状态一致；不据此宣称输出或中断已验证。 |
| HW-006 | H | 使用只读 SD 诊断读取已知扇区并与可信只读参考比较 → 一致，记录卡与地址；不得在运行中拔卡。 |
| HW-007 | H | 在可恢复路径执行一次软件复位 → 恢复既有启动路径并重新交互；记录重启链路，不能等同于断电恢复。 |
| HW-008 | H | 获得单独授权，确认专用测试卡及可恢复备份，在 `--sd-fat` 真机配置下验证数据区写入和正常重启 → 文件内容一致、MBR 和系统区完整哈希不变。 |
| HW-009 | H | 对专用可丢弃卡分别测试无效布局及写保护 → 拒绝危险写入、错误可见；测试前后比较 MBR 和系统区。 |
| HW-010 | H | 仅在有受控电源、专用卡、恢复工具和明确可接受损坏范围后进行中断电源测试 → 每个中断点记录结果及文件系统检查；未定义掉电契约时不得声称掉电安全。 |
| HW-011 | H | 逐个验证声明支持的 SD 卡型号、容量及板卡修订 → 各自单独记录，只覆盖实际执行的组合。 |
| HW-012 | D | PCIe、USB、以太网、Wi-Fi、蓝牙、SPI、I2C、显示或多核纳入支持后，为指定控制器、外设和错误场景新增独立用例 → 分项验证实际声明的能力；当前不得由本清单推断已通过。 |
| BT-001 | A/H | 默认关闭RASPI4B_BT_RESOURCES只读校验AUX UART1蓝牙路径：精确UART/aux/CPRMAN、AUX clock0、IRQ93、BCM43438 230400、固件GPIO0 shutdown、GPIO30..33 ALT5及pin/GPIO/MMIO冲突。36场景含真实DTB仅内存启用/控制台EBUSY/保持PL011启用并迁其pinctrl到GPIO14/15后通过；ARM64真实库/普通镜像/强制1 API通过。未改DTB、无MMIO/固件/HCI/蓝牙验收。 |
| BT-002 | A/H | 默认关闭BCM2835_AUX_UART轮询核心：分频/误差、8N1配置、TX/RX期限、CTS仅约束TX、RX错误不阻断TX且失败清零整段缓冲、写读回/失败停机、外部漂移及恢复/注销；恢复关闭RX/TX/IER并核对原LCR/BAUD/MCR，原CNTL非零时能经restore完整归还。13份错误源码编译成功并被拒绝；配置隔离与ARM64真实库/普通镜像/强制9 API通过。未取得时钟/引脚/BT_ON、无HCI/蓝牙协议或真机收发。 |
| BT-003 | A/H | 默认关闭RASPI4B_BT_BUS组合真实蓝牙资源、mini UART与共享pinctrl：六脚租约保持GPIO14/15控制台ALT0且不写，配置GPIO30..33 ALT5；平台先取得AUX clock0/稳定父时钟并断电，随后UART 230400/自动流控、BT_ON上电；关闭按UART→断电→pin→平台顺序。部分初始化、CTS/RX/UART/引脚/时钟/上下电/释放故障全部保留并可显式恢复；13份反向控制、配置隔离及ARM64普通镜像/强制5 API通过。实际门控/CPRMAN/固件GPIO适配器、HCI或真机未完成。 |
| BT-004 | A/H | 默认关闭RASPI4B_BT_PLATFORM取得前/后核对稳定父频，使用真实共享AUX门控bit0并保留其他位；先强制BT_ON关断，上电写读回后等待120ms并复核父频，关闭先断电再恢复释放门控。覆盖已上电、写前/写后/回读错误、父频漂移、引脚/门控漂移和释放失败重试；12份反向控制、配置隔离及ARM64真实库/普通镜像/强制3 API通过。持续父频仍由调用者保证，无boot绑定、HCI或真机验收。 |
| BT-005 | A/H | 默认关闭RASPI4B_BT_DEVICE以唯一owner串接provider和bus；板级入口从当前FDT、已初始化CPRMAN/固件GPIO、唯一写可用pinctrl和六脚原快照组成设备。完整失败清理不发布、保留故障可recover、普通close失败不清owner、中断拒绝；11份反向控制、配置隔离及ARM64真实库/普通镜像/强制6 API通过。尚无boot调用、HCI或真机。 |
| BT-006 | A/H | 默认关闭HCI_H4验证Command指示符/小端opcode/参数长度/最大255/重叠输入与失败输出不变；事件解析逐字节覆盖所有分割点、零/最大长度、未知指示符和完成后拒绝续接；Complete/Status严格校验event、固定/最小长度和精确opcode，错误时不发布结果。12份反向控制、配置隔离及ARM64真实库/普通镜像/强制5 API通过；无UART事务/ACL/固件/真机。 |
| BT-007 | A/H | 默认关闭HCI_TRANSPORT在同一绝对期限串接Command写入与Event读取，最后字节恰好到期仍超时；Complete/Status匹配、非零状态保留、异步回调与无回调拒绝、写/读/环回/解码/超时失败锁存FAULT、排空前禁止重试及显式清除/注销。10份反向控制、配置隔离及ARM64真实库/普通镜像/强制4 API通过；无真实UART绑定/ACL/固件/真机。 |
| BT-008 | A/H | 默认关闭HCI_CONTROLLER只发Reset、Local Version/Commands/Features、Buffer Size和BD_ADDR并验证同opcode Complete、零状态、严格响应长度；解析小端版本/manufacturer/subversion、64/8字节位图、ACL/SCO MTU与包数和6字节地址，status/畸形/错误响应不发布，异步回调透传。14份反向控制及ARM64真实库/普通镜像/强制10 API通过；无能力策略/LE/厂商固件/真实UART控制器/真机。 |
| BT-009 | A/H | 默认关闭RASPI4B_BT_HCI将真实设备对象绑定到HCI事务：仅接受健康ready/bus对象，Reset/Version/BD_ADDR经真实回调；正常close先停设备再注销transport，设备/transport故障拒绝close，recover_close先恢复设备再清HCI状态且失败保留。8份反向控制、配置隔离及ARM64真实库/普通镜像/强制7 API通过；无boot命令/ACL/固件/真机。 |
| BT-010 | A/H | 默认关闭HCI_BCM_PATCH先验证外部Broadcom HCD全部记录与1..4096上限，再发Download Minidriver和逐条补丁命令；拒绝空/截短/尾记录/越界，Start或补丁status非零/Command Status立即失败，核验50/250ms延时、H4写序列、无提前硬件动作及不重试。9份反向控制、配置隔离及ARM64真实库/普通镜像/强制2 API通过；无许可blob/型号选择/下载后复核/真机。 |
| BT-011 | A/H | 默认关闭HCI_BCM_BRINGUP预验完整patch并核验C0(0x6119)/C5(0x6606)型号、Broadcom manufacturer15和显式patch匹配；按Reset/100ms/Version→Download50/250ms→Reset100ms/Version→BD_ADDR顺序，失败不发布/重试。6份反向控制、配置隔离及ARM64强制1 API通过；外部C0文件仅离线验证，无boot/真实下载。 |
| HW-013 | H | 显式运行 `test_rpi4b_hardware_vfs.py --allow-write`，只使用不存在的新根目录：核验 RAM/保留区、已知双分区及 SD 镜像长度/CRC，验证点路径、修改保护、复制覆盖和正常重启内容 → 实际输出匹配；完整 MBR 与 48 MiB 系统分区 CRC32 前后及清理后不变，清理后重启目录仍不存在。CRC32 不等于 SHA-256；失败保留现场，不自动删除既有目录或 saveenv。 |
| HW-014 | H | 有环境与镜像备份、可用串口和回退路径时，测试 SD 优先自动启动：正确长度及 CRC → 软件复位后进入 SD shell；临时设置错误 CRC → 拒绝 SD 镜像并进入既有网络回退；再次复位 → 恢复 SD 启动。断电重上电及其他回退故障分别记录，不能由软件复位推断。 |

## 15. 稳定性、回归门禁与覆盖维护

| ID | 方式 | 操作 → 预期 |
| --- | --- | --- |
| REL-001 | D | 反复启动、进入 CLI、执行文件操作、复位；事先固定次数和超时 → 每次达到预期，记录失败次数和资源变化。 |
| REL-002 | D | 在混合定时器、串口和 SD 负载下运行；事先固定负载、时长和预算 → 无未报告错误，延迟和资源指标满足已声明的限值。 |
| REL-003 | D | 模拟低内存、句柄耗尽与设备不可用 → 错误可观察，其他已就绪服务按设计继续或明确进入降级状态。 |
| REL-004 | D | 对自动测试故意注入错误输出、缺失提示符及错误返回 → 对应测试必须失败，避免 A04 类假阳性。G0 检查冒烟错误树及 QEMU 异常退出；G2 对控制台、重启、eMMC2、SD 和定时器测试注入只有命令回显、没有结果的日志；其他情况仍待覆盖。 |
| REL-005 | D | 中断测试或清理失败后检查临时镜像、子进程和共享配置 → 只清理本次测试创建的明确路径，不影响其他工作。 |
| REL-006 | D | 在持续集成中分别执行所选自动测试 → 保存用例 ID、实际内核哈希、配置、退出码、日志与跳过原因。 |
| REL-007 | M | 每次增加命令、配置、驱动或修复缺陷 → 增加对应正向、边界及失败用例，维护自动脚本映射。 |
| REL-008 | M | 本轮结束按功能/环境汇总 PASS、FAIL、BLOCKED、SKIP、NOT RUN → 所有未执行项和证据缺失明确列出，不以通过数量覆盖失败。 |

## 16. 当前已知失败与测试缺口

- **CLI-006、CLI-007**：原有 QEMU 产物曾复现异常；现有修复已从当前
  源码重建，并通过对应主机和 QEMU 测试。
- **FS-014、FS-020B–E、FAT-026–027**：当前 TMPFS/FAT 点路径和修改
  保护已有主机或 QEMU 测试；不代表任意挂载拓扑、原子查找、全部符号
  链接、保护模式及真机已验收。
- **FAT-005、FAT-006**：已有一次性 QEMU 镜像重叠及相邻测试；不代表
  真机写入、异常断电或全部 MBR 边界已经验收。
- **G0 冒烟**：已断言工作目录的 `tree` 输出，并反向验证错误树和
  QEMU 异常退出；其他命令仍需补充完整的命令级判断和反向验证。
- **D 项和 H 项**：在所需诊断接口、隔离夹具或硬件条件具备并实际
  执行前不能记 PASS。HW-013 已在 Rev 1.4/8 GiB、已备份的 32 GB
  双分区卡上通过两轮功能回归；真机 fsck、介质故障、其他卡及断电
  仍未形成完整验收证据，不由此宣称 HW-008 的全部验证完成。
- **WLAN runtime**：2026-12-18 无关联常驻会话首轮关闭成功，第二轮
  stage2 枚举超时；旧诊断关闭成功后退出 shell，runner 未能恢复原 SD
  启动。枚举前 I/O reset 和安全关闭后保留 shell 的修正已经构建，
  仍需真机两轮重验、共享 SD/所有权测试以及失败恢复。WLAN worker/
  station/BSP 的主机模型及 ARM64 链接不能代替实际 AP 关联和联网。

详细原因和代码证据见[项目现状与问题分析](../docs/project-assessment.md)；
内核重构期间的新旧路径验证要求见
[NuttX 解耦路线](../docs/nuttx-independence-roadmap.md)。
| BT-012 | A/H | prepare_bcm_hcd_resources.py仅接受BCM4345C0/C5，验证1..4096条HCD记录和1MiB界、BlueZ/Broadcom/Cypress许可声明；成功生成原始HCD/许可/manifest/只读C资源，失败不建输出。真实Ubuntu 1.2-7 C0 57622字节/291命令与23043字节许可生成并ARM64编译，强制2 API链接；默认无固件，无CLI选择/启动消费者/真机。 |
| BT-013 | A/H | 默认关闭RASPI4B_BT_FIRMWARE_TEST及--bt-firmware-test要求真实硬件和显式HCD/license，读VPU父频、初始化真实设备/HCI并嵌入C0/C5 bring-up；成功后PASS visual=unverified并关闭，失败recover_close不重放，保留状态另报FAIL；主机orchestration、真实CLI ARM64镜像及配置隔离通过。未加载真机，不证明物理下载/控制器可用。 |
| BT-014 | A/H | HCI_H4 ACL编码/解析校验0x02指示符、12位handle、PB/BC、16位小端长度、0..1021边界、容量/别名/重叠输入与失败不变；逐字节覆盖所有分割点、空/最大包、未知指示符、超长声明ENOSPC及完成后拒绝续接。19份反向控制及ARM64真实库/普通镜像/强制8 API通过；无分片重组/ACL调度/L2CAP/真机。 |
| BT-015 | A/H | HCI_TRANSPORT按H4指示符在Command等待中分流ACL，旧exchange拒绝ACL；poll交付完整Event/ACL，空闲超时健康可重试，部分ACL超时/I/O/回调/未允许类型锁存取清，回调后复位且最后字节到期限仍失败。16份反向控制、完整蓝牙回归及ARM64真实库/普通镜像/强制6 API通过；无worker/流控/重组/L2CAP/连接/真机。 |
| BT-016 | A/H | 默认关闭HCI_ACL_REASSEMBLY按4个handle有界重组最多2048字节L2CAP PDU，支持PB0/2起始、PB1续片、PB3精确完整、1字节起始、交错和同handle新start替换；无槽/零续片、错序、声明/续片溢出、超长声明、槽饱和、坏PB失败并隔离。8份反向控制、配置隔离及ARM64真实库/普通镜像/强制2 API通过；无L2CAP信令/连接/流控/真机。 |
| BT-017 | A/H | 默认关闭L2CAP_BASIC校验基本头/length/CID并从CID1连续解码信令命令；类型化解析Connection Request/Response、Configure Request/Response、Disconnection的小端字段与选项，错code ENOMSG、截短/超长EPROTO且输出不变。9份反向控制、配置隔离及ARM64真实库/普通镜像/强制8 API通过；无编码/通道管理/流控/连接/真机。 |
| BT-018 | A/H | L2CAP_BASIC编码基础帧及连接请求/响应、配置请求/响应、断连；验证小端字段、可变选项、16位长度/容量、重叠输入先复制、输出长度别名、坏code和失败不改输出，并与对应解码往返。累计17份反向控制、完整蓝牙回归及ARM64真实库/普通镜像/强制15 API通过；无通道状态机/协商策略/流控/连接/真机。 |
| BT-019 | A/H | 默认关闭HCI_FLOW_CONTROL严格解析Number Of Completed Packets 0x13，校验1/63条目、精确1+4*N长度、12位handle和小端完成数；8个handle槽与1..65535 packet-based额度支持reserve/pending/forget，检查额度、槽满和16位溢出；complete在快照上验证整条事件后一次提交，未知/重复handle、超量完成和畸形不留下部分状态，forget仅允许pending为零。14份编译成功反向控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF/镜像/强制6 API ELF通过；无block-based流控、异步事件接线、发送调度或真机。 |
| BT-020 | A/H | 默认关闭HCI_ACL_TX绑定健康transport，保留4个普通handle的1..2048字节常驻PDU，按MTU 1..1021轮转分片并使用PB3/PB2/PB1、BC0与发送前单包额度预留；complete_event先整事件核验调度槽再原子更新额度和槽，未知/重复超量/部分更新/未写完退役均拒绝；receive将0x13消费归还额度并把其他Event/ACL交显式回调，空闲超时健康，部分超时/回调/协议/写错误锁存FAULT且不重放。17份编译成功反向控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF/镜像/强制7 API ELF通过；无worker、每handle多PDU队列、故障重建或真机。 |
| BT-021 | A/H | RASPI4B_BT_HCI可选绑定真实HCI_ACL_TX，以Read Buffer Size的MTU/包数初始化，并对队列、发送、接收统一检查设备健康；普通close在存在未确认PDU时EBUSY且不关设备，空健康时按设备→ACL→transport释放；recover_close仅在设备完整恢复后显式reset丢弃在途PDU、重建额度、清transport FAULT并解绑，失败保留。新增reset只接受owner停机后显式调用，recover只接受已锁存FAULT。10份编译成功反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制6 API ELF通过；无boot运行、worker或真机。 |
| BT-022 | A/H | HCI_CONTROLLER新增Set Event Mask、LE Set Event Mask、Write Scan Enable、Write LE Host Support、LE Set Scan Parameters与LE Set Scan Enable；校验opcode/8字节掩码/合法标志/小端interval和window范围与窗口关系/type/address/filter，只接受同opcode Command Complete、零状态和空返回参数并透传显式异步回调。RASPI4B_BT_HCI六包装校验真实设备健康并转发。14份编译成功反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制12 API ELF通过；无默认掩码选择/组合初始化/扫描/连接或真机。 |
| BT-023 | A/H | 默认关闭HCI_EVENTS解码经典Connection/Disconnection/Hardware Error、LE Connection Complete与1..25条Advertising Report；校验精确长度/尾部、小端字段、12位handle、link/role/address边界、0..31字节数据与有符号RSSI，非零status作为数据，所有失败及容量不足不发布部分输出。16份编译成功反向控制、完整蓝牙回归、配置隔离及ARM64真实库/普通ELF/镜像/强制5 API ELF通过；无事件队列/连接状态机/扫描筛选或真机。 |
| BT-024 | A/H | HCI_CONTROLLER组合初始化按Reset→Version→Commands→Features→Buffer→BD_ADDR读取并校验ACL MTU 1..1021/包数非零与LE/BR-EDR能力，再按显式策略发送Event Mask、可选LE Event Mask和LE Host Support；能力拒绝发生在配置写入前，所有命令要求零状态/同opcode Complete/空返回，仅全成功发布结果且不重试。14份编译成功反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制2 API ELF通过；无默认策略/持久化/boot调用或真机。 |
| BT-025 | A/H | 默认关闭HCI_LE_SCANNER要求LE事件掩码含Advertising Report位，组合初始化后由start按序写扫描参数/enable，全部成功才进入扫描；receive只在scanner状态解码并整组交付1..25条类型化报告、其他Event显式回调，空闲超时健康，协议/回调/IO故障锁存，stop失败保留状态且停止幂等。11份编译成功反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制5 API ELF通过；无worker/连接/报告缓存/boot或真机。 |
| BT-026 | A/H | HCI_CONTROLLER新增LE Create Connection/Connection Cancel，校验扫描窗口、地址/filter、interval/latency/supervision范围与关系、CE顺序及25字节小端布局，Create只接受Command Status零状态，Cancel要求零状态Complete；HCI_LE_INITIATOR单实例跟踪start→pending→terminal结果，cancel成功进cancelling且失败保持pending，其他Event显式回调，超时健康，错误锁存。23份编译成功反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制7 API ELF通过；无worker/通用多连接/GATT/配对或真机。 |
| BT-027 | A/H | HCI_CONTROLLER新增Disconnect handle/非零reason及Command Status零状态校验；默认关闭HCI_LE_CONNECTIONS维护4个成功LE handle槽，disconnect仅成功命令后标disconnecting，Disconnection Complete status0才释放、非零保留并清标记，未追踪/其他Event显式回调，超时健康，协议/回调/IO错误锁存且不允许带活动槽卸载。16份编译成功反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制6 API ELF通过；无worker/L2CAP/GATT清理/配对或真机。 |
| BT-028 | A/H | 默认关闭ATT_BASIC处理LE固定CID4的基础与GATT发现PDU：Error、MTU Exchange、Find Information、Find By Type Value、Read By Type、Read/Read Blob、Write Request/Command/Response、Notification/Indication与Confirmation；校验1..517字节、handle范围、UUID16/128、响应记录整除、最小MTU23、容量/别名/重叠及失败输出不变。累计27份编译成功反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制28 API ELF通过；无GATT数据库/事务/配对或真机。 |
| BT-029 | A/H | 默认关闭GATT_CLIENT绑定独占ACL调度器和专用LE handle，将ATT Exchange MTU经CID4排入调度器；pump按额度分片并在全部写出后等待，receive经真实transport重组/L2CAP/ATT，仅匹配MTU Response或对应Error Response才收敛，取local/peer最小值，意外帧/错误CID/续片/回调/传输失败进入FAULT且不重试。15份编译成功反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制5 API ELF通过；无worker/多事务/服务发现/订阅/配对或真机。 |
| BT-030 | A/H | GATT_CLIENT通过CID4 Read By Type查询0x2800主服务声明，一次完整响应发布1..8个UUID16(4字节)/UUID128(18字节)服务，校验请求范围/严格递增并由下一条推导end handle；匹配Error Response收敛，非法长度/越界/乱序/超容量/错误opcode进入FAULT且不发布部分结果。累计23份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制6 API ELF通过；无完整特征/描述符发现/属性库/订阅/worker或真机。 |
| BT-031 | A/H | GATT_CLIENT通过CID4 Read By Type 0x2803发现1..16特征声明，解析UUID16(7字节)/UUID128(21字节)、properties与value handle，校验范围/严格递增/value=declaration+1/end界限；Error Response收敛，错误长度/value/范围/顺序/超容量/opcode进入FAULT且不发布部分表。GATT累计32份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制7 API ELF通过；无描述符/读写/订阅/worker或真机。 |
| BT-032 | A/H | GATT_CLIENT通过CID4 Find Information发现1..16个UUID16/UUID128描述符，校验format/handle范围/严格递增和容量；Error Response收敛，错误格式/越界/乱序/超容量/opcode进入FAULT且不发布部分数组。GATT累计39份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制8 API ELF通过；无属性读写/订阅/worker或真机。 |
| BT-033 | A/H | GATT_CLIENT有效MTU初始23且仅成功Exchange MTU提升，read_attribute经CID4/ACL发送Read Request并仅接受Read Response/匹配Error，成功长度受516和mtu-1约束、原子发布value/handle，错误opcode/过大/回调/IO进入FAULT；模型覆盖真实48协商后47字节读及拒绝边界。GATT累计47份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制9 API ELF通过；无写入/长读/订阅/worker或真机。 |
| BT-034 | A/H | ATT新增Write Response/Confirmation精确空参数解码；GATT_CLIENT write_attribute限制value长度516与当前MTU-3，经CID4/ACL发Write Request，仅空Write Response才发布WRITE_COMPLETE/handle/length，Error Response保留码不发布字段，错误/超长/畸形进入FAULT。ATT累计29、GATT累计54份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制10 API GATT与30 API ATT ELF通过；无长写/Read Blob/订阅/worker或真机。 |
| BT-035 | A/H | GATT_CLIENT read_blob经CID4/ACL发送Read Blob Request并校验小端offset，仅接受Read Blob Response或匹配Error，响应受516和mtu-1限制并原子发布handle/offset/value，错误opcode/超长/IO进入FAULT。GATT累计58份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制11 API ELF通过；无自动长读循环/长写/订阅/worker或真机。 |
| BT-036 | A/H | GATT_CLIENT以单槽消费空闲/并发等待中的Notification/Indication，校验handle/MTU/容量，未clear前第二通知EBUSY并不覆盖；clear纯释放，confirm仅在IDLE对指示排队CID4 Confirmation、成功入队后清槽，pump发送完发布CONFIRMATION_SENT。GATT累计65份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制13 API ELF通过；无订阅策略/持久队列/worker或真机。 |
| BT-037 | A/H | GATT_CLIENT subscribe将CCCD mask1/2/3/0作为小端ATT Write Request经CID4/ACL发送，Write Response前不发布订阅状态，仅精确空响应才一次更新subscription handle/mask/active，Error Response保留旧订阅且不把失败当生效。GATT累计69份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制14 API ELF通过；无CCCD自动发现/订阅持久化/通知队列/worker或真机。 |
| BT-038 | A/H | GATT_CLIENT read_long_start/continue以显式两阶段状态机把Read Response满块转为Read Blob offset续读，短/零块或516上限才原子发布完整LONG_READ_COMPLETE，不在回调中嵌套发包；模型验证22+3字节、短首块、忙/边界与失败不发布。GATT累计76份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制16 API ELF通过；无worker/并发长读/长写/配对或真机。 |
| BT-039 | A/H | ATT_BASIC新增Prepare Write Request/Response(handle/offset/0..512值)与Execute Write Request flags0/1、空Response；校验PDU 517界、短头、错误opcode/flags、重叠输入和失败输出。ATT累计36份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制36 API ATT与强制16 API GATT ELF通过；无客户端长写调度/提交策略或真机。 |
| BT-040 | A/H | GATT_CLIENT新增显式可靠长写：按MTU-5分段发送Prepare Write并逐段校验handle/offset/长度/完整字节回显，全部确认后由调用者显式发Execute Write flags1，取消发flags0，只有严格空响应才发布COMPLETE/CANCELLED；默认MTU 18+7、单段/取消、516字节与517 MTU下512+4、活跃期间常规事务BUSY、短/长/换字节/错handle/offset/opcode回显、Prepare/Execute Error Response与畸形Execute Response均有模型断言且失败清active。反向控制累计105份（新增29份），完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十九API ELF通过；尚无worker/配对/真机。 |
| BT-041 | A/H | GATT_WORKER独占绑定健康空闲GATT客户端，提供8深队列、10类操作、1起回绕序列、参数校验和单次step至多写一分片或收一包；长读/可靠长写按结果自动推进且完成回调前不启下项，不重放。通知回调成功清槽，Indication自动经CID4确认并在分片/额度不足时保持在途；回调可入队但重入step为BUSY，回调错误不重放，协议/传输FAULT传播。验证全部操作真实CID4/ACL请求、Error Response、3字节MTU/1额度、队列满/序列回绕和其他Event。45份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制三十二API ELF通过；无OS线程、连接协调、配对或真机。 |
| BT-042 | A/H | HCI_LE_GATT_SESSION前置校验scan/connection范围、public/random目标与23..517本地ATT MTU，扫描按地址类型和6字节地址精确匹配，旁路报告可观察；阶段式停扫、发起连接、消费Command Status/Connection Complete，失败回IDLE，成功后按真实Read Buffer Size建立ACL、GATT客户端和Worker并转发10类操作；空闲断连完整卸载回IDLE，活动GATT事务中断连ECONNRESET/FAULT且不误清理。新增连接跟踪纯事件入口和GATT客户端安全卸载；30份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制四十九API ELF通过；无OS线程、配对、多连接或真机。 |
| BT-043 | A/H | HCI_SMP_CRYPTO提供AES-128原始/little-endian块加密、RFC 4493 AES-CMAC及Bluetooth Core f4/f5/f6/g2/h6/h7/h8，严格转换SMP数值与wire地址，输出经局部缓冲并允许输入别名，空CMAC消息、非法参数、f5输出重叠和失败不写输出均建模，临时key schedule清零。通过FIPS-197、RFC 4493空/16/40/64字节及全部Core官方向量；38份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十API ELF通过；尚无P-256、密钥生成、SMP状态机、持久化或真机。 |
| BT-044 | A/H | HCI_SMP_ECC提供NIST P-256密钥生成、私钥推导/验证公钥和ECDH，公钥X||Y/标量/秘密采用标准大端并限制私钥1..n-1，公钥拒绝无穷点/超域/非曲线点而允许G，d=1按定义处理；POSIX默认RNG关闭，显式安全回调临时绑定，成功/失败后清除且重入EBUSY，失败不改输出，临时秘密擦除。通过RFC6979公钥和两方NIST ECDH向量、G/d=1/高位边界、非法输入、别名和RNG失败；25份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制十四API ELF通过；无LE Rand、SMP状态机或真机。 |
| BT-045 | A/H | HCI_SMP_BASIC覆盖LE固定CID6上13种SMP命令，解析1..65总长，类型化解码严格要求opcode与精确长度，校验IO/OOB/AuthReq保留位与Bonding/密钥长度/分布/Failed/地址类型/Keypress范围，Master EDIV小端且其余wire字段保持；编码检查容量、回绕、输出长度别名并允许输入重叠输出，失败不改输出。ASan发现并修复Identity Address总长7/8字节错误；36份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制二十七API ELF通过；无事务状态机、L2CAP绑定、密码命令或真机。 |
| BT-046 | A/H | HCI_CONTROLLER新增LE Encrypt、Rand、LTK Request Reply/Negative、Start Encryption、Generate DHKey：同步命令严格Complete/零状态/16或8字节返回，LTK应答核验12位handle回显，异步命令要求零状态Command Status，失败不改输出；HCI_EVENTS新增Encryption Change、LTK Request与Generate DHKey Complete，校验长度/handle/enabled并保留非零status。29份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过；无SMP状态协调器、密钥持久化或真机。 |
| BT-047 | A/H | HCI_SMP_INITIATOR以submit/step动作模型实现LE Secure Connections central Just Works与Numeric Comparison，start生成P-256密钥/nonce，流程覆盖公钥、Confirm、Random、g2数字确认、f5 LTK/MacKey及f6双向DHKey Check并给出Start Encryption动作；Passkey/OOB/非零密钥分发/不支持方法明确Pairing Failed，成功或失败擦除临时秘密。真实对端验证双方LTK一致、篡改/拒绝/RNG两轮失败/容量和终态；32份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过；无CID6传输适配、密钥持久化或真机。 |
| BT-048 | A/H | HCI_SMP_CLIENT独占ACL handle，将Initiator动作编码为CID6 L2CAP，HCI LE Rand分块提供密钥/nonce/侧信道熵，独立重组并推进配对；本地错误发送Pairing Failed，ACL槽退役后发Start Encryption，仅matching handle的status0/enabled1 Encryption Change完成，其他事件透传，错误CID/畸形/IO进入FAULT且不重放。验证真实H4/ACL/额度/CID6全流程、10+4次Rand、独立对端LTK、Numeric拒绝、延迟加密和失败事件；27份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过；无长期GATT共享协调、持久化或真机。 |
| BT-049 | A/H | HCI_LE_SECURE_GATT_SESSION组合扫描/连接/GATT与SMP Client：连接后启动HCI Rand/CID6配对，Just Works或Numeric Comparison并等待Encryption Change，PAIRED前不开放GATT，成功后释放SMP绑定；失败、配对断连和GATT fault隔离，GATT远端断连卸载worker/client/ACL回可复用IDLE。验证真实控制器初始化、10+4 Rand、延迟加密、GATT MTU、Pairing Failed/Numeric拒绝和阶段门控；18份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过；无Passkey/OOB、持久化、多连接或真机。 |
| BT-050 | A/H | SMP Initiator可请求responder Identity/Signing密钥，只接受本地请求子集并拒绝Encryption/Link Key或未请求位；SMP Client加密后经CID6按Identity Information→Identity Address→Signing Information接收所需密钥，支持Identity-only/Signing-only/both，received_key_mask仅报告已完成SMP协议位；错序、畸形、未请求PDU或远端Pairing Failed会发送相应Pairing Failed并擦除部分IRK/地址/CSRK/分发缓冲。安全GATT会话等待全部分发完成才PAIRED并保留RAM内LTK/IRK/CSRK/身份地址/方法/密钥长度/键位，新start或uninitialize清除；不持久化。Initiator 33份、Client 38份、安全GATT 29份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过；无Passkey/OOB、安全存储/重连、本地分发、Responder或真机配对。 |
| BT-051 | A/H | HCI_LE_BOND_STORE在4槽RAM保存peer/身份地址、配对方法、密钥长度、Identity/Signing位、LTK/IRK/CSRK；校验字段及缺省密钥全零一致性，put按peer类型/地址原位更新或首个空槽，满槽ENOMEM且不改旧记录，find/remove原子，clear/uninitialize擦除密钥。284字节规范镜像含SXBT头/版本/4×68字节记录/CRC-32，restore核对精确长度、格式、记录、空槽、保留字节和CRC后才替换，任何失败不改旧状态；全部数据位与校验和位翻转均拒绝。48份反向控制、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制八API ELF通过；CRC非MAC、镜像明文，尚无平台持久化后端、安全封装、自动配对落盘或旧LTK重连。 |
| BT-052 | A/H | HCI_LE_RECONNECT_CLIENT按peer查RAM绑定，校验密钥长度/MITM要求后以LTK/零Random/零EDIV发Start Encryption；匹配Encryption Change完成，匹配LTK Request在轮询外正回复SC LTK或对非零Random/EDIV负回复，其他handle事件透传，断连/错误擦除副本。HCI_LE_SECURE_GATT_SESSION可选bond_store保存成功配对，后续优先旧LTK重加密并返回REENCRYPTED、不运行SMP/RNG；缺失或MITM不合格绑定回退配对，无store保持原流程，GATT断连回IDLE。Reconnect 36份、安全GATT累计50份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过；仍无平台持久化自动加载、Passkey/OOB、Responder、Legacy LTK、多连接并发或真机。 |
| BT-053 | A/H | HCI_SMP_INITIATOR实现LE SC Passkey Entry display/entry方向与20轮Confirm/Random：每轮新RNG，f4使用0x80|passkey_bit，末轮Random派生f5 MacKey/LTK，f6 R使用4字节小端passkey；display无偏拒绝采样生成0..999999，entry由配置提供，缺失/非法方法发Pairing Failed，MITM+No I/O不再降级JW。Client/安全会话传播配置，Bond Store/Reconnect支持Passkey方法并视作MITM合格。Initiator累计51份、Client39份、安全GATT56份、Bond Store48份、Reconnect38份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过；尚无OOB、平台持久化、Responder、Legacy LTK、多连接并发或真机Passkey配对。 |
| BT-054 | A/H | RASPI4B_BT_RUNTIME显式组合VM parent观测、BCM4345许可HCD bring-up、BSP设备/HCI ACL、runtime自有RAM Bond Store和secure GATT会话。initialize校验配置并注入自有store；READY start经有界step/numeric_confirm驱动配对/GATT/断连回到READY；正常close先卸载会话再关HCI并擦除RAM。HCI关闭失败、会话失败或清理不确定进入FAILED；恢复仅从FAILED先恢复设备/电源/UART/pins并丢弃在途ACL，成功后才擦除密钥，失败继续保留且不重放。33份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过；首次漏开固件资源依赖的配置失败已归档，补齐后1074文件构建通过。无OS线程、boot/CLI、默认目标或真机验收。 |
| BT-055 | A/H | Runtime新增显式abort取消READY/ACTIVE，先BSP恢复设备/电源/UART/pins并丢弃在途ACL，成功后才清会话/密钥。RASPI4B_BT_WORKER用单work item协作执行初始化、重新start、有界step和延迟Numeric决定；pending stop同步取消，running回调stop转STOPPING由当前step收尾，FAILED需显式recover_close，分别保留operation/cleanup错误。模型覆盖队列创建/入队/取消/释放故障、重连周期、状态快照、正常close/强制abort和恢复。Runtime37份、Worker34份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过；Worker尚无GATT命令注入队列、CLI/boot、默认目标或真机验收。 |
| BT-056 | A/H | RASPI4B_BT_WORKER增加8槽GATT命令队列，控制任务只在临界区复制10类操作和disconnect；worker按独立64位order保持跨槽/job回绕FIFO，每轮最多提交一条到底层GATT Worker。sequence在worker上下文绑定，完成回调原子保存status/result/error/client并调用观察回调，调用者按job领取释放；discard只取消QUEUED。底层拒绝合成完成错误，停止/断连/失败/IDLE将未完成命令收敛为ECONNRESET或实际错误，未领取DONE槽阻止卸载。模型覆盖全部操作参数、满槽、回绕、延迟提交、FIFO、完成/取消边界及失败收敛。Runtime37份、Worker73份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十API ELF通过；仍无CLI/boot、默认目标或真机验收。 |
| BT-057 | A/H | 默认关闭的RASPI4B_BT_CLI依赖worker并在Pi 4B shell注册bt；open只校验peer/local地址、类型、IO、AuthReq、Identity/Signing分布、可选passkey和超时后创建队列，不触硬件；AuthReq在入口拒绝缺LE SC、非法bonding、Keypress/CT2/保留位及MITM+NoInputOutput，start才显式上电。控制/GATT命令、disconnect、completion、discard及重入拒绝覆盖；worker状态只在Passkey display方向公开生成码，entry输入保持0。Shell56份、Worker74份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十API ELF通过，普通ELF含g_raspi4b_bt_command和全部worker API且强制ELF无未解析符号。仍无boot调用、真机固件/配对/GATT/重连验收，并缺OOB、平台安全持久化自动加载、Responder、Legacy LTK和多连接并发。 |
| BT-058 | A/H | HCI_CONTROLLER新增LE Set Advertising Parameters/Data、Set Scan Response Data和Set Advertising Enable，校验interval、legacy类型、地址、37/38/39通道、filter和0..31字节payload并零填充。HCI_LE_ADVERTISER要求Connection Complete事件掩码，按参数→数据→扫描响应→enable写四命令，仅全成功发布状态；失败不重放。receive解码连接完成，成功要求peripheral角色并在回调前清本地广播标记，非零status交付，其他事件路由、超时保持、协议/回调/传输故障锁存，stop失败保留及卸载约束明确。控制器与状态机51份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过，普通镜像无广告入口。尚无Responder配对、GATT服务端、广告到连接组合生命周期、worker/boot或真机广播/连接验收。 |
| BT-059 | A/H | 修正HCI_SMP_INITIATOR LE Secure Connections顺序：验证对端公钥并生成DHKey后，Just Works/Numeric/Passkey先以本地/对端公钥和本地Random发送Confirm，收到对端Confirm才发送Random；Passkey继续20轮新Random/Confirm。单元测试核对首Confirm字节，Client和安全GATT会话改为标准Initiator Confirm→Responder Confirm→Initiator Random→Responder Random。Initiator54份、Client39份、安全GATT56份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，普通镜像无Initiator入口。修复模型原Responder-first流程无法与标准设备互通的问题；尚无Responder或真机配对验收。 |
| BT-060 | A/H | 新增默认关闭HCI_SMP_RESPONDER，以Request→Response→公钥→Confirm→Random→DHKey Check推进Just Works/Numeric/Passkey display/entry；收到Initiator Confirm/Random后按标准顺序计算并发送Responder PDU，Passkey每轮新Random，Numeric发出随机数后显式确认。Pairing Response仅取对端提供的Identity/Signing交集，DHKey Check验证后保留LTK，所有失败/Pairing Failed/卸载擦除秘密。真实Initiator/Responder双端验证Passkey、Numeric、LTK、篡改、非法公钥、RNG失败、容量和重入；59份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，普通镜像无Responder入口。尚无Responder CID6 ACL/外设绑定、本地密钥分发、平台持久化、GATT服务端或真机。 |
| BT-061 | A/H | 新增默认关闭HCI_SMP_RESPONDER_CLIENT，占用健康独占LE handle，以HCI LE Rand驱动Responder，经真实ACL分片/重组与CID6收发放置；输入早于本端完成包时延迟到槽退休，最终DHKey Check写完才WAIT_ENCRYPTION，本地失败发送后FAILED。Responder客户端不Start Encryption，仅消费matching Encryption Change后在直接加密或Identity/地址/CSRK分发间切换，部分密钥/错序/远端失败擦除，非SMP CID/事件/槽/传输错误锁存FAULT。真实Initiator双端Just Works、Numeric提示、Rand拼接、加密/分发与失败背压模型通过；41份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，普通镜像无入口。尚无广告→连接→配对→GATT服务端组合、本地分发/重连/持久化或真机。 |
| BT-062 | A/H | 新增默认关闭HCI_LE_PERIPHERAL_SESSION，串起传统广播、peripheral Connection Complete、连接跟踪、控制器MTU/包数ACL TX与Responder Client。连接后HCI Rand启动配对，PAIRING映射SEND/CONFIRM/PAIRED/FAILED，ENCRYPTED仅处理事件/完成包；匹配Disconnect清秘密、仅空健康槽可卸载并允许重新广播，失败清理保留FAILED，stop失败保留ADVERTISING。真实Initiator走通广告→连接→配对→加密→断开→重连广播与27份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制七API ELF通过，普通镜像无入口。尚无GATT服务端、加密态应用数据、本地密钥分发/重连/持久化或真机。 |
| BT-063 | A/H | ATT_BASIC新增Find Information Request及Read By Group Type编解码与错误码。GATT_SERVER以最多24项调用者属性表处理MTU、服务/特征/描述符发现、Read/Blob、Write/Command、CCCD、通知与确认指示，校验权限/长度/偏移/CCCD，错误解码故障，输入槽占用时暂存完整ATT PDU；Prepare/Execute明确不支持。HCI_LE_PERIPHERAL_SESSION在PAIRED后挂载服务端，加密态逐次pump/receive并真实完成CID4读与通知，断开清理服务端。ATT46份、GATT服务端43份、外设会话28份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十一API ELF通过，普通镜像无入口。尚无服务端可靠长写、安全分级权限、本地密钥分发/重连/持久化或真机。 |
| BT-064 | A/H | GATT_SERVER实现有界可靠长写：同一目标1..8个顺序Prepare分片，首片offset0，后续从累计长度继续，逐片校验写权限/容量/offset并回显；不同目标并发、队列满、空分片返回错误。Execute flags1在最终权限/容量/CCCD复核后原子替换属性，flags0取消，无活动事务Invalid PDU，成功/取消/错误/卸载擦除暂存值。模型覆盖两段提交、取消、间隙、不同handle、空Prepare、无活动Execute和响应回显。服务端反向控制51份、ATT46份、外设会话28份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十一API ELF通过，普通镜像无入口。尚无安全分级权限、本地密钥分发/重连/持久化或真机。 |
| BT-065 | A/H | SMP Initiator/Responder新增本端Identity/Signing分发配置，只允许Identity/Signing位并要求IRK/CSRK与合法地址类型；Pairing Request声明、Response取交集。Responder加密后先按Identity Information→Identity Address→Signing Information发送本端密钥，再接收Central密钥；Central先接收Responder密钥，再发送本端协商集合。逐段等待ACL完成额度，最后分片后才报告ENCRYPTED，错序/畸形/部分密钥/远端失败/编码或传输故障清除状态。安全GATT和外设会话透传配置并校验缺密钥/非法位/地址类型。Initiator58份、Responder62份、Central Client44份、Responder Client48份、安全GATT56份、外设会话28份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制三十一API ELF通过；归档1075正则文件/清单/3符号链接逐项校验，`hardware_verified=false`。仍无平台安全持久化/自动加载、密钥生成UI、Encryption/Link Key分发、OOB或真机。 |
| BT-066 | A/H | 默认关闭HCI_LE_BOND_JOURNAL通过注入槽读写/RNG/16字节根密钥，派生独立AES-128-CTR与AES-128-CMAC密钥。双512字节槽含SXBJ v1头、64位代次、96位nonce、284字节规范绑定镜像、零填充和CMAC；认证后解密并校验内部镜像，选最高有效代次，回退部分写损坏，读/双损坏/相同代次失败不改RAM。save要求先load，仅持久写成功后提交非活动槽下一代；clear连续提交两个空代以覆盖旧密文，第二步失败保留逻辑空状态。测试锁定独立向量、4096位翻转、有效MAC错误头、错误根密钥、RNG/写/回退/重入/溢出/清除故障。36份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，归档1076构建文件/清单/3符号链接，`hardware_verified=false`。无块/VFS适配器、根密钥托管、自动加载、物理防回滚或真机。 |
| BT-067 | A/H | 默认关闭HCI_LE_BOND_VFS把日志绑定到既有绝对目录的btbond0/1.bin，拒绝相对/尾部/空/点段/超界路径且不挂载、建目录或打开文件。读取以O_NOFOLLOW打开，缺失ENOENT，短文件补零交由MAC拒绝并回退，超长文件清空为损坏槽；写入以O_CREAT|O_TRUNC|O_NOFOLLOW和0600循环写满512字节，只有file_fsync与close均成功才提交，传播首个open/read/write/fsync/close错误。模型与真实日志/绑定存储组合验证保存、掉电短槽回退和清除。23份反向控制、完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制八API组合ELF通过，归档1077构建文件/清单/3符号链接，`hardware_verified=false`。尚无板级持久目录、根密钥托管、运行时自动加载、真实FAT断电或介质验收。 |
| BT-068 | A/H | RASPI4B_BT_RUNTIME在HCI_LE_BOND_VFS启用时接受可选目录/16字节根密钥/RNG，字段必须成组或全空；initialize在父频观测和上电前绑定VFS/日志并load，-ENOENT视首次空库，其他错误清runtime且不触硬件。step只在安全会话PAIRED且持久化启用时save，成功后返回PAIRED，失败返回底层错误并置FAILED；重连不重复写，未配置不写，close卸载日志/VFS并清RAM，abort/recover最终擦除。用启用/不启用两种编译、25份反向控制、完整蓝牙回归及显式许可BCM4345C0资源的真实BSP ARM64库/普通ELF/镜像/强制十五API组合ELF验证，归档1081构建文件/清单/3符号链接，`hardware_verified=false`。尚无板级目录/根密钥托管、平台RNG、worker/CLI字段、boot调用或真机FAT/BCM4345验收。 |
| BT-069 | A/H | GATT_SERVER新增属性最低安全级NONE/ENCRYPTED/AUTHENTICATED及可选7..16字节密钥下限；读、Blob、写、命令、Prepare/Execute在权限后检查并返回Encryption/Authentication/KeySize不足，命令不响应，失败不修改值，Execute重新核对并清Prepare。set_security拒绝活动输出、延迟输入、指示或Prepare时修改，getter读取快照；外设会话从Just Works或Numeric/Passkey与协商密钥长度自动发布加密/认证状态并清理非法投影。新增20份GATT+6份外设会话反向控制，累计71/34份、完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制七API组合ELF通过，归档1077构建文件/清单/3符号链接，`hardware_verified=false`。尚无应用授权回调、多连接策略、签名写或真机GATT安全验收。 |
| BT-070 | A/H | GATT_SERVER新增可选应用授权回调，收到opcode/handle/安全级/密钥长度，0允许、负值返回Insufficient Authorization、正值锁存FAULT；覆盖Read/Blob/Write/Command/Prepare/Execute且失败不提交。回调仅静默时可安装/清除，重入写API返回EBUSY；ACL输入先暂存，回调在transport读取返回后执行。新增15份控制使GATT累计86份反向控制，完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制八API组合ELF通过，归档1077构建文件/清单/3符号链接，`hardware_verified=false`。尚无内置同意策略、多连接隔离、签名写或真机GATT安全验收。 |
| THERMAL-002 | A/H | 默认关闭BCM2711_THERMAL_MONITOR复制已验证AVS传感器与警告/严重进入/清除阈值、周期和1..16连续故障上限；poll每个到期点最多采样一次，支持uint64回绕和大间隔重排。警告/严重独立迟滞，严重解除可回警告/正常；成功才发布温度/级别并清故障，连续失败锁存FAULT且不再读取，recover仅从FAULT立即重采样并丢弃旧值。31份反向控制、完整thermal回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制五API ELF通过，归档1080构建文件/清单/3符号链接；无板级worker/告警/冷却/CPU降频或真机连续验收。 |
| THERMAL-003 | A/H | 默认关闭RASPI4B_THERMAL_WORKER组合已验证AVS快照、监控器和独立work queue；start首采样并周期重排，poll后回调状态/动作跳过WAIT，回调内stop和外部同步cancel安全收敛，取消/重排/free失败保留FAILED，监控FAULT仅显式recover恢复。板级getter仅返回已注册传感器快照。27份反向控制、完整thermal回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，归档1082构建文件/清单/3符号链接，`hardware_verified=false`。尚无boot启动、告警/降频/冷却执行器或真机连续验收。 |
| SMP-001 | A/H | 默认关闭的`--smp`按运行时Pi 4B DTB `0xd8/e0/e8/f0`槽位释放CPU1..3，公共ARM64启动修正每核空闲栈顶并在释放前执行缓存维护/屏障。主机测试核对精确槽位、CPU0/越界/配置边界/空指针/未对齐/溢出不改输出，两份源码突变反向控制编译后被断言拒绝；`--qemu --smp-test`让四核绑核任务同时到达屏障、各完成20 ms定时唤醒、80,000次共享自旋锁计数及四个GIC SGI回调，输出`SMPTEST PASS cpus=0000000f ... error=0`，软件重启后再次通过；正常四核QEMU shell冒烟、真机配置ARM64构建和默认单核QEMU冒烟通过。仍需Pi 4B真机四核启动、真实固件交接、缓存/MMU/GIC/定时器压力、内存压力和保护模式验收，`hardware_verified=false`。 |
| PMU-001 | A/H | 默认关闭的`ARM64_PMU`按CPU绑定周期、单事件或最多31槽位分组；probe读取PMUVer/PMCR/PMCEID，周期/事件/分组分别保存恢复PMCR、计数与中断使能、槽位类型/初值/选择/溢出。分组经`PMINTENSET/PMINTENCLR`武装整组溢出，支持槽位重装值与有限重装次数；ISR先关闭整组请求、只清命中`PMOVSCLR`位、重装命中槽位并按剩余次数重新武装，read分离挂起/累计/中断计数，stop仅完整恢复后发布。读/写/中断/重装失败回滚或锁存FAULT只允许同核恢复。`RASPI4B_PMU_IRQ`独占attach SPI48–51、SMP按核路由、先武装PMU再开GIC、stop先关GIC，错误屏蔽并保留FAULT。主机核心与单核/SMP适配器模型、十八份源码突变、Pi DTB夹具和真实DTB反向用例通过。`--qemu --pmu-test`单核及四核取得逐核周期/单事件/双槽位计数，每核完成两次溢出中断；QEMU模型把PMU线接PPI7而非DTB SPI，因此每次确认计数器溢出后注入对应SPI并明确输出`gic_injected=2/8`，真机配置只等真实溢出线且ARM64构建链接通过。仍需真机PMU到SPI48–51直连、周期频率、长期精度与中断压力，无限采样、过滤器、EL0及OS perf未实现，`hardware_verified=false`。 |
| V3D-001 | A/H | 默认关闭的`BCM2711_V3D`通过注入只读后端读取hub/core各识别字，校验技术版本42、单core、MMU和非全1身份，失败不发布输出。`RASPI4B_V3D_RESOURCES`只接受活动的`/v3dbus/v3d@7ec04000`，经bus ranges转换的hub `0xfec00000/0x4000`与core0 `0xfec04000/0x4000`、GIC IRQ106、CPRMAN clock5和PM domain1/reset0；原厂DTB节点为disabled，返回`-ENODEV`且不改树。`RASPI4B_V3D`在late-init核对power domain1与clock5已开，读取七字后复核状态，漂移返回`-EUCLEAN`且不发布；`RASPI4B_V3D_SELFTEST`只报告缓存结果，输出`V3DTEST PASS/SKIP/FAIL`。主机ASan/UBSan、DTB夹具、当前Pi 4B DTB、六份源码反向控制、完整配置隔离及真机配置ARM64镜像通过；不包含reset、MMU、IRQ、命令提交或渲染，真机读取尚未验收，`hardware_verified=false`。 |
| V3D-002 | A/H | 默认关闭的`BCM2711_V3D_RESET`在firmware power domain1与clock5已开时快照GRAFX/ASB并校验ASB bridge ID；execute按slave停→master停→assert reset→release reset→master启→slave启执行，写入带password并回读、ACK轮询有界，失败锁存FAULT。健康restore/close拒绝外部漂移并恢复快照，recover_close只在电源/时钟健康时恢复且不重放reset。`RASPI4B_V3D_RESET`限于精确MMIO地址，`--v3d-reset-test`读身份、reset、重读身份并恢复，原厂disabled DTB输出SKIP。主机故障模型与六份反向控制、配置隔离和ARM64专用镜像通过；尚无真机复位时序、overlay或fail-safe验收，`hardware_verified=false`。 |
| V3D-003 | A/H | 默认关闭的`BCM2711_V3D_DEVICE`组合显式firmware power、clock、reset/ASB和身份读取，覆盖domain1/clock5原始开关四种组合；start按电源→clock5顺序按需开启，执行reset/ASB并读身份，restore/close按reset/ASB→clock5→原始domain恢复，recover_close恢复部分掉电/关钟，失败锁存FAULT且不发布身份。九份设备事务反向控制、六份clock-state反向控制、配置隔离及`--v3d-session-test` ARM64镜像通过；原厂disabled DTB在firmware/MMIO前SKIP。尚无真机overlay时序、clock稳定性、MMU/IRQ/渲染验收，`hardware_verified=false`。 |
| V3D-004 | A/H | V3D设备事务扩展到firmware clock5：初始化记录domain1/clock5原始状态；start按电源→clock5顺序按需开启，reset/ASB后读取身份并复核；restore按reset/ASB→clock5→原始domain恢复；recover_close可重新上电/开钟后恢复reset并关闭。主机模型覆盖四种power/clock组合、掉电/关钟故障与恢复，九份设备事务反向控制及六份clock-state反向控制、配置隔离和`--v3d-session-test` ARM64镜像通过，输出`powered`和`clocked`；尚无真机domain1/clock5时序、MMU/IRQ/调度/渲染验收，`hardware_verified=false`。 |
| V3D-005 | A/H | 默认关闭的`BCM2711_V3D_IRQ`/`RASPI4B_V3D_IRQ`绑定4.2共享hub/core中断到独占GIC IRQ106；start按attach→mask all→clear owned→unmask owned→enable GIC，ISR只读取/清除属于core `0xA7`或hub `0x3A`的观察位，虚假/MMIO错误锁存FAULT并关GIC，stop按disable GIC→mask/clear→detach。`--v3d-irq-test`软件触发core FRDONE与hub TFUC等待一次分发后恢复，原厂disabled节点SKIP；主机六份反向控制、配置隔离和ARM64镜像通过；尚无真机IRQ乱序、中断压力、作业完成语义或MMU/渲染验收，`hardware_verified=false`。 |
| V3D-006 | A/H | 默认关闭的`BCM2711_V3D_MMU`管理调用者提供的连续4MiB单级页表与4KiB scratch：解析MMU宽度、4KiB PTE valid/writeable、范围/重叠拒绝、表缓存同步、flush与TLB清除有界轮询、外部漂移拒绝和原寄存器恢复。`--v3d-mmu-test`在IRQ106所有权下用静态表映射/刷新/解除两页并恢复，原厂disabled节点SKIP；六份MMU反向控制、配置隔离和ARM64镜像通过；尚无真机MMU、DMA内存一致性、超级页、作业调度、命令提交或渲染验收，`hardware_verified=false`。 |
| V3D-007 | A/H | 默认关闭的`BCM2711_V3D_QUEUE`/`RASPI4B_V3D_QUEUE`在活动且健康MMU/IRQ上执行单作业控制列表提交：列表4字节对齐、非空、≤16MiB并完整映射含CLE 256字节readahead；BIN要求可写QMA/QMS及成对qts/qts_bytes，RENDER拒绝binner参数，拒绝未消费拥有IRQ。提交必须成功调用注入的cache失效回调；之后写序为CT0QMA→QMS→QTS(enable)→QBA→QEA或CT1QBA→QEA，并在core0精确七个地址写后DSB。有界等待只接受对应FLDONE/FRDONE；OUTOMEM、GMPV、MMU/意外事件、IRQ故障、超时及每个写入失败均锁存FAULT，超时/错误保留busy直到外部reset确认，close/recover不越过未确认作业。`--v3d-queue-test`用只读`01 01 01 0d`三NOP+End of Rendering控制页经MMU/IRQ106提交，失败先停IRQ→reset→确认→恢复MMU/缓存/设备，disabled DTB在硬件访问前SKIP。主机ASan/UBSan组合真实queue/IRQ/MMU、九份queue反向控制、完整配置隔离及默认真机/QEMU/专用ARM64镜像通过；尚无真机队列/缓存/真实FRDONE或渲染验收，图形命令编码/ABI与视频编解码仍未实现，`hardware_verified=false`。 |
| V3D-008 | A/H | 默认关闭的`BCM2711_V3D_CACHE`/`RASPI4B_V3D_CACHE`拥有core0 `CTL_L2TCACTL(0x30)`与`CTL_SLCACTL(0x24)`动作：initialize只读并要求L2TFLS/TMUWCF空闲；invalidate最多1000次轮询旧活动，再按L2T flush→slice all `0x0f0f0f0f`失效；硬件异步阻塞后续访问，关闭/恢复在有界期限内排空flush及写合并。失败锁存FAULT，动作无持久配置可恢复。Pi 4B写后DSB并核对firmware domain1/clock5，队列提交接入该回调并在回调失败时锁存FAULT且不写队列。六份cache与新增queue反向控制、ASan/UBSan、完整配置隔离及默认真机/QEMU/专用ARM64镜像通过；尚无真机缓存/FRDONE/渲染验收，`hardware_verified=false`。 |
| V3D-009 | A/H | 队列扩展TFU/CSD：TFU校验IIA/可选ICA/IUA/IOA MMU范围、宽高≤16384、V3D4.2图块格式、coefficient组合，精确写IIA→IIS→ICA→IUA→IOA→IOS→COEF0/1..3→ICFG并接受TFUC；CSD校验三维工作组、低29位shader与uniform映射，写CFG1..6→CFG0并接受CSDDONE。缓存新增clean：TMUWCF清零后执行L2TFLS\|FLM_CLEAN并等待完成，CSD仅clean成功才发布完成；clean失败保持busy+FAULT供reset确认。Pi 4B白名单加入TFU `0x408..0x430`与CSD `0x904..0x91c`。九份cache、十三份queue反向控制及TFU/CSD/clean故障恢复模型、完整配置隔离和默认真机/QEMU/专用ARM64镜像通过；尚无真机TFU/CSD/回写/渲染验收，`hardware_verified=false`。 |
| V3D-010 | A/H | `--v3d-queue-test`扩展为render NOP后执行4×4 R32F raster→lineartile TFU拷贝与单条V3D4.2 QPU `NOP;NOP;THRSW` CSD。TFU输出页提交前clean、TFUC后invalidate并逐字核对16个有限浮点位型；CSD以1×1×1工作组、单线程、单segment、propagate-NaN运行，CSDDONE后验证cache clean。CSD CFG5按Mesa改为高29位8字节对齐地址与低3位flags。输出新增`cache=invalidations/cleans tfu=verified/words csd=verified`，失败保留reset恢复路径。主机ASan/UBSan、55份V3D反向控制、完整配置隔离、默认真机/QEMU及866源文件ARM64专用镜像通过；尚无受控overlay真机结果，shader编译器/图形ABI/rpivid仍未实现，`hardware_verified=false`。 |
| RPIVID-001 | A/H | 默认关闭的`BCM2711_RPIVID`只读`ARG_IC_ICTRL`与`RPI_VERSION`，校验双窗口对齐/非重叠，失败或全1 version不发布，解码active1/active2状态且无写回调。`RASPI4B_RPIVID_RESOURCES`只接受启用的`/scb/codec@7eb10000`、转换后intc `0xfeb10000/0x1000`与hevc `0xfeb00000/0x10000`、IRQ130 level-high、firmware HEVC clock11；`RASPI4B_RPIVID`要求clock读取前后启用，漂移返回EUCLEAN。`--rpivid-test`输出`RPIVIDTEST`。主机ASan/UBSan、夹具及当前Pi4B DTB、5份反向控制、配置隔离及默认/QEMU/854源文件ARM64专用镜像通过；尚未真机读取、IRQ/clock所有权或解码，`hardware_verified=false`。 |
| RPIVID-002 | A/H | 默认关闭的`BCM2711_RPIVID_DEVICE`组合注入clock-state/acquire/set/restore/recovery及只读identity。初始化只快照clock；start claim后拒绝漂移，仅原关闭时开启，读身份并复核仍开启；显式cycle拒绝未持有/未启动会话，在START后关闭再开启、重读身份、检测周期后漂移并锁存FAULT；失败保留clock所有权和FAULT，健康restore拒绝漂移并回原状态，recover_close不重放开启。`RASPI4B_RPIVID_DEVICE`绑定firmware clock11，`--rpivid-session-test`输出`RPIVIDSESSIONTEST`并报告`cycled`，仍无RPiVid MMIO写。device及媒体反向控制、完整媒体回归、配置隔离及专用ARM64镜像通过；真机已验收clock11关闭/开启与恢复，但IRQ/缓冲或HEVC解码仍未验收，`hardware_verified=false`。 |
| RPIVID-003 | A/H | 默认关闭的`BCM2711_RPIVID_IRQ`独占GIC IRQ130并写`ARG_IC_ICTRL`：初始化只读；start按独占attach→关active输出/W1C清owned回读→只开active1/active2回读→开GIC；ISR只清观察到的owned active1/active2/H264/VP9位并保留非owned配置与保留零位，空owned/MMIO/回读失败先关GIC并保留FAULT与attach；健康stop与recover先关GIC再mask/clear/detach，recover不重开。`RASPI4B_RPIVID_IRQ`仅接受精确intc窗口、clock11启用前置与IRQ130，`--rpivid-irq-test`输出`RPIVIDIRQTEST`且不伪造中断或提交解码。6份IRQ反向控制、RPiVid累计16份、完整媒体/GPU回归、配置隔离及默认/QEMU/858源文件ARM64镜像通过；尚无真机IRQ/时钟/缓冲/HEVC解码验收，`hardware_verified=false`。 |
| RPIVID-004 | A/H | 默认关闭的`BCM2711_RPIVID_COMMAND`在64字节对齐DMA内存构造小端`(offset,value)`命令。只接受17个phase-1标量、probability `0x1000..0x1264`、scaling `0x2000..0x2fdc`、slice-message `0x4000..0x4408`；拒绝CFBASE/CFNUM/phase2/version/非对齐/越界且失败不改计数或缓冲；容量和38位上界受限。seal先补零缓存行尾，再经注入flush清理（Pi 4B用clean dcache+DSB），失败锁存FAULT，封存后不可append/close。7份反向控制及主机ASan/UBSan通过；不访问MMIO，`hardware_verified=false`。 |
| RPIVID-005 | A/H | 默认关闭的`BCM2711_RPIVID_PHASE1`验证封存命令元数据、PU/系数/命令DMA不重叠、64字节对齐、38位上界、CTB高度和步长编码，不发布失败输出。start要求活动独占IRQ130，记录active1代次，按PU/COEFF基址与步长→CFNUM→最后CFBASE写六个寄存器；poll须见新active1事件，读CFSTATUS/CFNUM/STATUS，要求计数一致且CFSTATUS==CFNUM，溢出返回ENOSPC。CFBASE前失败可安全recover_close；启动尝试后、超时或异常完成保留busy/FAULT且拒绝无外部停止证据的恢复。Pi4B直接写/读分别仅六个/三个白名单寄存器。7份反向控制、累计30份、完整媒体/GPU回归、配置隔离及默认/QEMU/858源文件ARM64镜像通过；`--rpivid-command-test`输出`RPIVIDCMDTEST`但不start/访问MMIO，尚无真机执行或HEVC输出，`hardware_verified=false`。 |
| RPIVID-006 | A/H | 默认关闭的`BCM2711_RPIVID_HEVC_PROB`按H.265 9.3.2.2计算154个CABAC初值，覆盖I/P/B与cabac_init_flag三表映射、QP0..51、负数折叠、124/125上界、156字节补零和39字小端打包，最终追加TRANSFER=PROB_BACKUP(0x14500)。非法类型/QP或ENOSPC不发布快照；批量追加先校验所有地址/容量，失败不写部分命令。I QP26、P QP22、P CABAC QP37、B QP0、B CABAC QP51共195字与独立向量一致；7份反向控制使RPiVid累计37份，完整媒体/GPU回归、配置隔离及默认/QEMU/859源文件ARM64镜像通过；概率表仍只写命令内存、未加载真机，`hardware_verified=false`。 |
| RPIVID-007 | A/H | 默认关闭的`BCM2711_RPIVID_HEVC_BITSTREAM`把slice可见范围编码为BFBASE=addr>>6、BFNUM=bytes、BFCONTROL=offset\|0x80、BFCONTROL=offset\|(use_emu?0x40:0)。直接DMA必须位于38位范围并核对CPU长度；bounce须64字节对齐，逐片按缓存行递增、尾部清零、调用命令会话flush，容量/状态/范围检查先于复制，四条命令原子追加，flush失败保留used/命令计数并锁存FAULT。7份反向控制使RPiVid累计44份，完整媒体/GPU回归、配置隔离及默认/QEMU/860源文件ARM64镜像通过；`--rpivid-command-test`验证27条命令但不访问MMIO，尚无真机位流取指/HEVC输出，`hardware_verified=false`。 |
| RPIVID-008 | A/H | 默认关闭的`BCM2711_RPIVID_HEVC_SPS`流式去`00 00 03`防竞争并严格解析NAL(33)、VPS/子层、general/子层PTL与profile约束、尺寸/裁剪、位深、POC、逐层DPB、CTB/TB/层次及标志；trailing必须精确且无残字节。scaling data、PCM、短/长期参考集、VUI、扩展返回ENOTSUP，失败不发布。固定27字节NAL和profile5/子层/10位/1920x1080/裁剪向量逐字段验证；7份反向控制使RPiVid累计51份，完整媒体/GPU回归、配置隔离及默认/QEMU/861源文件ARM64镜像通过；无真机码流或HEVC输出，`hardware_verified=false`。 |
| RPIVID-009 | A/H | 默认关闭的`BCM2711_RPIVID_HEVC_PPS`关联SPS解析PPS/SPS ID、slice flags、参考索引、signed QP、CU差分、加权/无损、tile/WPP、去块、并行合并及扩展标志；均匀/显式tile网格最多16×16并展开为CTB尺寸，非法范围、SPS不符、零尾tile、trailing或缩放表/PPS扩展原子拒绝。7份反向控制使RPiVid累计58份，完整媒体/GPU回归、配置隔离及默认/QEMU/862源文件ARM64镜像通过；尚无真机码流或HEVC输出，`hardware_verified=false`。 |
| RPIVID-010 | A/H | 默认关闭的`BCM2711_RPIVID_HEVC_SLICE`解析首片IDR_W_RADL/IDR_N_LP I-slice，核对SPS/PPS关联、保留头位、输出/色面、SAO、slice QP、去块、entry point及精确字节对齐，输出slice data偏移和bit_size；非首片/非IDR/非I/扩展/越界/空数据原子拒绝。7份反向控制使RPiVid累计65份，完整媒体/GPU回归、配置隔离及默认/QEMU/863源文件ARM64镜像通过；尚无真机码流或HEVC输出，`hardware_verified=false`。 |
| RPIVID-011 | A/H | 默认关闭的`BCM2711_RPIVID_HEVC_IDR_JOB`把SPS/PPS/slice、概率、位流、切片消息/tile/status原子编码为60条命令，支持8/10位4:2:0单片单tile并关闭WPP/缩放/PCM；QP含位深偏移，tile/status按CTB尺寸。不支持和容量/flush失败不留下命令。7份反向控制使RPiVid累计72份，完整回归、配置隔离及默认/QEMU/864源文件ARM64镜像通过；尚无真机提交/HEVC输出，`hardware_verified=false`。 |
| RPIVID-012 | A/H | 默认关闭的`BCM2711_RPIVID_PHASE2`验证NV12_COL128/NV12_10_COL128输出几何、列步长、32MiB上界、C偏移、COL128辅助区，生成80条直接寄存器写序列并以NUMROWS最后启动；start快照active2 IRQ，poll要求新派发，启动前失败可恢复、末写失败/超时保留busy/FAULT。Pi4B适配精确白名单寄存器。7份反向控制使RPiVid累计79份，完整回归、配置隔离及默认/QEMU/866源文件ARM64镜像通过；尚无真机phase-2/HEVC输出，`hardware_verified=false`。 |
| RPIVID-013 | A/H | 默认关闭的`BCM2711_RPIVID_BUFFERS`通过注入分配器持有命令/PU/系数/位流/输出/aux六区，校验尺寸、64字节对齐与38位地址，清零并丢弃CPU缓存；任一分配/地址/clean失败回滚全部块，release释放全部，device写后invalidate输出/aux。Pi4B适配使用kmm_memalign和ARM64 cache维护。7份反向控制使RPiVid累计86份，完整回归、配置隔离及默认/QEMU/868源文件ARM64镜像通过；尚无真机提交/HEVC输出，`hardware_verified=false`。 |
| RPIVID-014 | A/H | 默认关闭的`BCM2711_RPIVID_HEVC_JOB_RUNNER`组合真实DMA工作区、phase1和phase2：prepare封存60条命令并验证PU/系数/输出计划而不写硬件；submit后新active1才启动phase2，新active2后才invalidate输出并DONE；不支持模式清理、故障/超时保留busy直到确认停止。7份反向控制使RPiVid累计93份，完整回归、配置隔离及默认/QEMU/869源文件ARM64镜像通过；尚无真机提交/HEVC输出，`hardware_verified=false`。 |
| RPIVID-015 | A/H | 固定FFmpeg/libx265生成的105字节64×64 8位4:2:0 IDR夹具（SHA-256 `0ce12ee7…e57b84a`）；SPS完整解析VUI/HRD，slice按PPS去块覆盖开关消费语法，真实VPS/SPS/PPS/IDR贯通到4字节头偏移、10字节位流、60条phase-1和80写phase-2计划。3份VUI反向控制使RPiVid累计96份，完整回归、配置隔离及默认/QEMU/869源文件ARM64镜像通过；夹具尚未真机提交或产生像素，`hardware_verified=false`。 |
| RPIVID-016 | H | 真机专用`--rpivid-decode-test`组合clock11/IRQ130/真实DMA/phase1/phase2 runner与内嵌x265 IDR，提交前启动15秒PM看门狗，2秒有界轮询新active1/active2，核对COL128中Y16/C128，正常恢复并停表；busy未确认时保留内存和看门狗等待复位。仅完成ARM64专用镜像构建和配置隔离（decode 874源文件，ELF/raw SHA-256 `d7aa3615…9adb`/`6e8c5730…ea44`），QEMU拒绝，尚未真机执行，不能据此宣称HEVC支持完成，`hardware_verified=false`。 |
| RPIVID-017 | A/H | `BCM2711_RPIVID_HEVC_IDR_JOB`支持无WPP的60条基线和最多17个CTB行的WPP：精确计数、行间STATUS/PROB_BACKUP/MODE/CONTROL暂停、PROB_RELOAD、带行位移TILEEND、逐行SLICE/QP/MODE/CONTROL、末行暂停及最终状态；256×256/CTB64/4行真实x265夹具生成100条，非对齐末行、17行上限和缺失entry point offsets均校验，phase2复用NUMROWS，runner按动态容量准备。7份WPP反向控制使RPiVid累计103份，完整媒体/GPU/配置/冒烟回归及命令869/解码874/默认真机834/QEMU834源文件ARM64 evidence通过，默认/QEMU无RPiVid符号，四ELF无未解析符号；WPP尚未在真机提交，`hardware_verified=false`。 |
| RPIVID-018 | A/H | `BCM2711_RPIVID_HEVC_IDR_JOB`接受PPS展开的平面tile网格并校验非零列/行宽高之和等于CTB几何，整幅单slice按raster顺序生成命令：一tile为60条，每增一个tile追加STATUS/PROB_RELOAD/TILESTART/TILEEND/SLICE/QP/MODE/CONTROL共8条，2×2真实Kvazaar IDR夹具生成84条；SLICE只在最右/最下tile使用非对齐余宽高，逐tile设置图像边界位，phase2复用NUMROWS，tiles/WPP同时启用、错误网格和缺失entry points原子拒绝。8份tile反向控制使RPiVid累计111份，完整媒体/GPU/配置/冒烟回归及命令869/解码874/默认真机834/QEMU834源文件ARM64 evidence通过，默认/QEMU无RPiVid符号，四ELF无未解析符号；tile尚未在真机提交，`hardware_verified=false`。 |
| RPIVID-019 | A/H | slice解析支持非首独立IDR I-slice的IRAP no-output、dependent flag与固定宽度CTB地址；picture API接受1..17个按CTB行对齐、地址递增的独立slice，逐片验证entry points并预检全部NAL/直接DMA/bounce/容量。命令按Linux WPP多slice顺序补齐前片余行/pause/STATUS，再写每片位流、概率、带slice-id<<8消息、SPS/PPS/行起点和初始WPP项，最后收尾；失败回滚命令数与bounce游标。159字节x265 WPP+`slices=2`夹具地址0/8各1 entry point，生成152条并接入runner prepare_picture两级状态机。13份解析/构造反向控制使RPiVid累计124份，完整媒体/GPU/配置/冒烟回归及命令869/解码874/默认真机834/QEMU834源文件ARM64 evidence通过，默认/QEMU无RPiVid符号，四ELF无未解析符号；多slice WPP尚未在真机提交，`hardware_verified=false`。 |
| RPIVID-020 | A/H | picture API扩展平面tile多slice：固定宽度segment address映射到PPS tile网格，只接受有序tile原点，每片覆盖一个或多个完整tile且entry points=tile数-1；S片T tile生成`60*S+8*(T-S)`条命令，片内追加STATUS(2)/PROB_RELOAD及下一tile项，跨片写STATUS(1)，末片写图像末状态。372字节Kvazaar `--tiles 2x2 --slices tiles`夹具地址0/4/16/20、各0 entry offset生成240条；每片2 tile的136条向量验证片内步进。9份tile-picture反向控制使RPiVid累计133份，完整媒体/GPU/配置/冒烟回归及命令869/解码874/默认真机834/QEMU834源文件ARM64 evidence通过，默认/QEMU无RPiVid符号，四ELF无未解析符号；tile多slice尚未在真机提交，`hardware_verified=false`。 |
| RPIVID-021 | A/H | slice解析支持dependent flag，picture API在PPS启用时允许首独立、后续单行dependent链并验证entry points；继承QP/SAO/去块/消息/SLICESTART，宽度>1的dependent行只发PROB_RELOAD并省略BEGINTILEEND。332字节Kvazaar `--slices wpp`夹具首片地址0/3 entry offsets，dependent片地址4/8/12/0 offset，生成136条。8份dependent反向控制使RPiVid累计141份，完整媒体/GPU/配置/冒烟回归及命令869/解码874/默认真机834/QEMU834源文件ARM64 evidence通过，默认/QEMU无RPiVid符号，四ELF无未解析符号；尚未在真机提交，`hardware_verified=false`。 |
| RPIVID-022 | H | 新增`--rpivid-dependent-decode-test`专用镜像，保留原60条诊断；2048字节命令区装载332字节dependent-WPP夹具并提交136条多slice作业，15秒PM看门狗、2秒轮询、恢复与首个64×256 COL128列的16384个Y16/8192个C128校验，输出`RPIVIDDEPDECODETEST`。ARM64 dependent/command/默认真机/QEMU分别874/869/834/834源文件，无未解析符号，QEMU拒绝且默认无诊断字符串；真机尚未执行，`hardware_verified=false`。 |
| RPIVID-023 | H | 新增`--rpivid-tile-decode-test`专用镜像，以2048字节命令区装载372字节四slice tile流并提交240条作业，保留15秒PM看门狗、2秒轮询、恢复及首个64×256 COL128列的16384个Y16/8192个C128校验，输出`RPIVIDTILEDECODETEST`。ARM64 tile/command/默认真机/QEMU分别874/869/834/834源文件，无未解析符号，QEMU拒绝且默认无诊断字符串；真机尚未执行，`hardware_verified=false`。 |
| RPIVID-024 | A/H | tile picture API支持同一tile内dependent slice：继承寄存器，不写概率/QP/BEGINTILEEND，CONTROL使用实际CTB，边界STATUS为前一CTB；新独立片仍须下一tile原点。102条合成向量及7份反向控制使RPiVid累计148份，完整媒体回归与四组ARM64构建通过；命令/解码869/874源文件和181/228 RPiVid符号，默认零符号，四ELF无未解析符号；无真机结果，`hardware_verified=false`。 |
| RPIVID-025 | A/H | tile picture API允许独立slice在同一tile内后续CTB起始，完整重载概率与寄存器，SLICESTART/CONTROL使用实际坐标，边界STATUS为前一CTB；同tile后一独立片按单tile段校验，tile步进按去重独立起始tile计数。两独立片同tile的144条向量通过，完整媒体回归与四组ARM64构建通过，默认零RPiVid符号；非IDR/参考帧与真机仍未完成，`hardware_verified=false`。 |
| RPIVID-026 | A/H | SPS解析支持最多16个显式short-term RPS，派生负/正POC列表和used flags；预测型RPS、长参考及超限保持ENOTSUP且失败不发布。新增3份RPS反向控制使RPiVid累计151份，完整媒体回归和四组ARM64构建通过；真机视频仍待验收，`hardware_verified=false`。 |
| RPIVID-027 | A/H | slice解析扩展定义的VCL NAL：非IDR I/P解析POC LSB、SPS选择或切片内显式RPS、temporal MVP；P-slice解析L0活动数、列表修改位、CABAC init、collocated索引、完整权重表及merge数。B-slice、预测RPS、long-term、真实列表修改、保留NAL和超范围字段原子拒绝，硬件作业仍IDR-only。116字节x265双帧夹具验证真实TRAIL_R P（POC1、RPS-1、TMVP、加权分母7/−1）；10份新增反向控制使RPiVid累计161份，媒体/GPU/配置/冒烟回归及四组ARM64 evidence通过；真机P帧/参考面仍未验收，`hardware_verified=false`。 |
| RPIVID-028 | A/H | 新增1..16槽固定表面DPB，校验范围/重叠/aux，派生完整POC（含MSB回绕）、匹配显式short-term RPS、生成L0顺序/collocated/no-backward、复用槽并generation原子提交；输出释放保留引用，IDR no-output清场。P低层作业输出Linux参考描述、权重/偏移和68条phase-1命令，参考感知phase-2映射16槽地址、完整CURRPOC和collocated aux并输出80写。18份反向控制使RPiVid累计179份；媒体/GPU/配置/冒烟与四组ARM64 evidence通过，runner仍IDR-only，真机未验收，`hardware_verified=false`。 |
| RPIVID-029 | A/H | 多表面buffer扩展1..16槽并保留槽0兼容，额外Y/aux独立分配、清零、缓存失效与完整回滚。新增DPB绑定runner与frame准备，真实x265 IDR→P依次占用槽0/1，分别生成60/68条phase-1及80/80写phase-2，核对参考地址、完整POC、MVBASE/COLBASE；仅phase2完成并失效对应槽后提交DPB，失败/超时/关闭不污染状态。4份buffer和4份P-runner反向控制使RPiVid累计187份；媒体/GPU/配置/冒烟及四组ARM64 evidence通过，P专用Pi 4B诊断/显示重排/B-slice仍未完成，`hardware_verified=false`。 |
| RPIVID-030 | H | 新增`--rpivid-p-decode-test`专用ARM64镜像，分配两套Y/aux表面并以同一DPB提交槽0 IDR与引用槽0的槽1 P，分别执行60/68条phase-1和80/80写phase-2，校验两个黑帧、参考输出保留及generation 1→2。15秒PM看门狗覆盖两个2秒有界轮询作业，异常保留DMA与看门狗；QEMU/普通配置拒绝。P专用证据875源文件、266 RPiVid符号、无未解析符号及五ELF归档SHA通过；尚未真机执行，`hardware_verified=false`。 |
| RPIVID-031 | A/H | slice解析新增B类型：L0/L1活动数、mvd_l1_zero、双向列表修改拒绝、B collocated列表选择/索引、共享分母的L0/L1完整权重表及公共尾部字段。133字节x265三帧夹具验证IDR→P2→B1、局部RPS -1/+1、L1 collocated、双向权重和精确数据偏移；6份新增反向控制使RPiVid累计193份，完整媒体/GPU/配置/冒烟及五组ARM64 evidence通过。DPB/P作业/phase-2仍显式拒绝B，L1列表构造、显示重排与真机未完成，`hardware_verified=false`。 |
| RPIVID-032 | A/H | DPB新增B初始L0/L1顺序、双列表no_backward、按选定列表collocated和L1提交校验；B job编码type3、L0/L1参考描述/权重、mvd_l1_zero与slice寄存器，phase-2/runner支持三表面IDR→P→B。133字节x265夹具生成19消息/76命令及80写phase-2，连续事务提交并释放非参考B槽；9份反向控制使RPiVid累计202份，完整媒体/GPU/配置/冒烟及五组ARM64 evidence通过。显示重排、B专用硬件诊断和真机输出未完成，`hardware_verified=false`。 |
| RPIVID-033 | A/H | DPB按SPS max_num_reorder_pics持有待输出图，take_output按最小epoch再按最小POC输出，消费只清pending并保留引用，flush_output显式排空；IDR递增epoch隔离旧序列。真实IDR0→P2→B1验证显示顺序IDR0→B1→P2及runner取图。3份反向控制使RPiVid累计205份，完整媒体/GPU/配置/冒烟及五组ARM64 evidence通过。三表面B专用真机诊断和真实输出未完成，`hardware_verified=false`。 |
| RPIVID-034 | H | 新增`--rpivid-b-decode-test`专用ARM64镜像，内嵌133字节x265 IDR(0)→P(2)→B(1)夹具，为同一DPB分配三套Y/aux表面并依次执行60/68/76条phase-1与各80写phase-2，校验三块黑帧、参考面保留及显示顺序0→2→1。15秒PM看门狗覆盖三个2秒有界轮询作业，正常恢复全部owner，不确定busy状态保留DMA与看门狗；QEMU/普通镜像拒绝。六组evidence中B专用875源文件/277 RPiVid符号、ELF/raw SHA-256 `26aba8fbea363ed6e2e2ed379341a4ac9263c65f756c75e1f4807a15d4d27db9`/`8380ace5d64a53186c75282f40af1848121a54c789f6e908fdf2f505b6513a6f`，P/命令/IDR/默认/QEMU组通过且六ELF无未解析符号；尚未上板执行，`hardware_verified=false`。 |
| RPIVID-035 | A/H | P/B slice按`CeilLog2(NumPicTotalCurr)`解析固定宽度`list_entry_l0/l1`与独立修改标志，拒绝越界、错误宽度和缺项；DPB将L0负向/正向、L1正向/负向临时列表映射为最终槽列表，并据此计算no_backward与collocated。真实三帧夹具状态上的P/双参考加权B计划完成重排，92条命令/35条消息的槽号、完整POC和同位置权重/偏移一致。9份新反向控制替换2份过期控制，RPiVid累计212份；完整媒体/GPU/配置/冒烟回归及六组ARM64 evidence通过，默认/QEMU零RPiVid符号、六ELF无未解析符号。真机输出未验收，`hardware_verified=false`。 |
| RPIVID-036 | A/H | SPS从第二套short-term RPS起解析`inter_ref_pic_set_prediction_flag`、正负delta、used/use-delta及当前图槽并按H.265顺序派生S0/S1；slice-local用有界`delta_idx_minus1`选择先前SPS集合。拒绝超32767 delta、派生有符号溢出、超过16图和非法引用且失败不发布。8份新增反向控制使RPiVid累计220份；完整媒体/GPU/配置/冒烟回归与六组ARM64 evidence通过，B/P/命令/IDR诊断284/283/235/282个RPiVid符号，默认/QEMU零符号、六ELF无未解析符号。真机码流和HEVC输出未验收，`hardware_verified=false`。 |
| RPIVID-037 | A/H | SPS解析最多32项长期参考候选，slice解析SPS/显式长期条目并累计MSB cycle，与short-term合计受16图限制。DPB按当前MSB与cycle计算完整POC匹配槽，保留全部当前LT条目、更新long-term标记，把LtCurr追加在short-term之后构造最终L0/L1；参考列表修改计数、no_backward与collocated使用同一最终列表。8份新反向控制使RPiVid累计228份；完整媒体/GPU/配置/冒烟回归与六组ARM64 evidence通过，B/P/命令/IDR诊断287/286/238/285个RPiVid符号，默认/QEMU零符号、六ELF无未解析符号。真机长期参考流和输出未验收，`hardware_verified=false`。 |
| RPIVID-038 | A/H | 按Pi Linux RPiVid参考描述符协议，为最终参考列表中的当前LT used槽设置bit4，并与weighted位及槽号/POC组合。P双参考作业确认short-term槽3/POC17描述符0x0063、长期槽0/POC0为0x0070；遗漏bit4反向控制使RPiVid累计229份。完整媒体/GPU/配置/冒烟回归与六组ARM64 evidence通过，六ELF无未解析符号；真机仍未验收，`hardware_verified=false`。 |
| RPIVID-039 | A/H | SPS解析默认/显式HEVC缩放矩阵、DC及delta折叠，PPS解析继承或独立覆盖，保存4种尺寸矩阵。1份新反向控制使RPiVid累计230份；完整媒体回归和六组ARM64构建通过，B诊断875文件/291 RPiVid符号、六ELF无未解析符号。硬件0x2000起1016条缩放寄存器写尚未接入，作业仍拒绝启用缩放，真机未验收，`hardware_verified=false`。 |
| RPIVID-040 | A/H | 单-slice无WPP/tile IDR按Pi Linux RPiVid布局将对角线扫描还原为栅格并展开16×16/32×32/DC，生成0x2000起1016条缩放因子寄存器写，位于PPS后和SLICESTART前；验证uniform矩阵与DC边界。P/B、WPP/tile仍拒绝缩放，真机未验收，`hardware_verified=false`。 |
| RPIVID-041 | A/H | 单-slice无WPP/tile P/B复用缩放栅格还原、16/32/DC展开和1016条寄存器写，PPS后SLICESTART前插入；P双参考作业76→1092条。WPP/tile及多slice仍拒绝缩放，真机未验收，`hardware_verified=false`。 |
| RPIVID-042 | A/H | 单-slice IDR tile与WPP路径在SPS/PPS后插入1016条缩放写，单tile/单行命令计数1076；P/B WPP/tile和多slice图片仍拒绝缩放，真机未验收，`hardware_verified=false`。 |
| RPIVID-043 | A/H | IDR WPP/tile多slice仅在首片PPS后注入一次1016条缩放写，后续片不重复；容量与命令计数同步增加，两片WPP作业152→1168条。P/B WPP/tile仍拒绝缩放，真机未验收，`hardware_verified=false`。 |
| RPIVID-044 | A/H | SPS解析PCM位深/块尺寸/滤波标志，IDR/P/B和多slice IDR构造器按实际PCM字段编码SPS1低16位并解除PCM拒绝；定向SPS与IDR作业用例通过。真机未验收，`hardware_verified=false`。 |
| RPIVID-045 | A/H | slice与DPB接受SPS允许的16位POC LSB宽度，60000 LSB解析通过；真机未验收，`hardware_verified=false`。 |
| RPIVID-046 | A/H | CRA/BLA I-slice可作为独立随机接入重置点，无历史TID0时建立POC，清除旧DPB并提交参考；IDR作业/phase-2接受SPS16..21 I-slice并解除PCM/缩放的二次拒绝。RASL隐藏输出未实现，真机未验收，`hardware_verified=false`。 |
| RPIVID-047 | A/H | 新增默认关闭的RPiVid只读字符设备层，注册`/dev/rpivid0`并返回二进制身份/时钟探测记录；主机验证只读门禁、分次读取、失败不发布和打开期间拒绝注销。不claim clock/IRQ/DMA，应用侧ARM64与真机未验收。 |
| RPIVID-048 | H | 新增`--rpivid-dev`配置，ARM64链接设备API与`/dev/rpivid0`且零未解析符号；配置隔离确认QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| RPIVID-049 | A/H | runner将SPS16..21 CRA/BLA统一路由到IRAP I作业，CRA首图完成60条phase-1/80写phase-2及DPB提交，后续P/B继续执行；RASL与真机未验收，`hardware_verified=false`。 |
| RPIVID-050 | A/H | CRA/BLA后设置RASL输出抑制，NAL8/9可解码/保留参考但不进入显示队列，首个后续TRAIL清除状态；P/B作业和phase-2接受RASL。定向主机用例通过，真机未验收，`hardware_verified=false`。 |
| RPIVID-051 | A/H | IDR/I作业与runner接受TRAIL_N/TRAIL_R I-slice，复用60条phase-1并由DPB决定重置；定向主机用例通过，真机未验收，`hardware_verified=false`。 |
| RPIVID-052 | A/H | 连续CRA无`no_output_of_prior_pics`时保留DPB并正常解析RPS；IDR/BLA始终重置，带位CRA重置并设置RASL抑制。定向DPB用例通过，真机未验收，`hardware_verified=false`。 |
| RPIVID-053 | A/H | runner新增DONE态当前槽输出复制API，验证12288字节表面、错误槽ENODATA和短缓冲ENOSPC；真机未验收，`hardware_verified=false`。 |
| RPIVID-054 | A/H | 输出复制API扩展为任意仍驻留DPB槽，支持按take_output顺序取IDR/B/P；未占用槽仍被拒绝，P完成后槽0/1复制用例通过。真机未验收，`hardware_verified=false`。 |
| RPIVID-055 | A/H | SPS增加PCM最小块不得小于luma最小编码块且最大块不超过CTB的校验；非法配置EINVAL定向用例通过，真机未验收，`hardware_verified=false`。 |
| RPIVID-056 | A/H | DPB新增peek选择，runner新增copy_next_output原子选择/复制/释放；短缓冲不消费输出，P完成后成功复制槽0 IDR并保持后续reorder语义。真机未验收，`hardware_verified=false`。 |
| RPIVID-057 | A/H | 三表面runner验证copy_next_output在B完成后复制非参考槽2并释放，P仍按reorder保留且可flush；真机未验收，`hardware_verified=false`。 |
| RPIVID-058 | A/H | 修正RASL抑制设置条件，IDR不再误置状态，仅BLA和带重置CRA设置；IDR定向DPB断言通过，真机未验收，`hardware_verified=false`。 |
| I2C-001 | H | 新增`--i2c-boot`真机flat镜像，包含I2C boot/node/master、CPRMAN、firmware和pinctrl，ARM64链接零未解析符号；QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| SPI-001 | H | 新增`--spi-boot`真机flat镜像，包含SPI boot/node/master、exchange、CPRMAN、firmware和pinctrl，ARM64链接零未解析符号；QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| I2S-001 | H | 新增`--i2s-boot`真机flat镜像，初始化I2S并注册`/dev/i2s0`，不配置流或启用PCM时钟；ARM64链接零未解析符号，QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| RNG-001 | H | 新增`--rng-boot`真机flat镜像，启用RNG200 session/random和ChaCha20并注册`/dev/random`、`/dev/urandom`；ARM64链接零未解析符号，QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| THERMAL-001 | H | 新增`--thermal-boot`真机flat镜像，组合thermal worker/guard与CPU频率1.5/1.0/0.6 GHz策略；ARM64链接零未解析符号，QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| UART-001 | H | 新增`--uart-manager-boot`真机flat镜像，注册FDT已启用UART2..5为原始独占`/dev/ttyS2..5`；ARM64链接零未解析符号，QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| PWM-001 | H | 新增`--pwm-cli`真机flat镜像，注册显式PWM session控制命令且不自动输出；ARM64链接零未解析符号，QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| EDID-001 | H | 新增`--edid-cli`真机flat镜像，组合EDID只读核心、firmware mailbox/CPRMAN与`RASPI4B_EDID_CLI`，注册`edid status|read`且启动不访问硬件；ARM64链接零未解析符号，QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| FB-010 | H | 新增`--framebuffer-dev`真机flat镜像，在堆发布前预留640×480 RGB32 firmware缓冲，late init注册`/dev/fb0`并启用有界读写/flush/元数据ioctl；修复early/platform组合的mailbox资源源依赖。ARM64链接零未解析符号，QEMU拒绝。真机未验收，`hardware_verified=false`。 |
| FB-011 | A/H | 为`/dev/fb0`新增整surface共享mmap：按open权限校验PROT_READ/PROT_WRITE，仅允许空提示、offset0、精确长度和MAP_SHARED；mappings独立于opens，关闭fd保留映射且阻止注销，msync精确子范围flush，munmap全量flush，mmap_add失败回滚。5份反向控制、完整video回归、`--framebuffer-dev` ARM64镜像及强制映射/设备API ELF零未解析；无逐页写保护或真机显示验收，`hardware_verified=false`。 |
| FB-012 | A/H | firmware framebuffer新增Blank Screen tag 0x00040002和严格0/1回显；设备/board session增加可选FBIOSET_BLANK回调，支持五级standard blank并拒绝无回调/非法级别，公共fb.h修正ioctl可见性。新增5份反向控制、完整video回归及专用ARM64镜像通过；协议没有get操作，不能自动恢复原状态，真机显示blank/HPD/模式仍缺。 |
| I2S-012 | H | 新增`--i2s-tone`真机flat一次性诊断镜像，建立xosc 48kHz/16-bit stereo TX，150次写入4800帧方波后恢复关闭；与`--i2s-boot`互斥，QEMU拒绝。7组I2S主机模型通过，ARM64链接零未解析符号。真机未验收，`hardware_verified=false`。 |
| GPIO-022 | H | 新增`--gpio-cli`真机flat镜像，组合DEV_GPIO、信号投递、BCM2711 GPIO/pinctrl/IRQ及RASPI4B GPIO node/node-IRQ，注册`gpio status|open|close|recover`；启动不占用引脚，输出要求latch断言，边沿显式建路由后建节点。完整GPIO回归通过，ARM64链接零未解析符号；QEMU/SMP/GPIO诊断互斥。真机未验收，`hardware_verified=false`。 |
| LED-001 | H | 新增`--led-cli`真机flat镜像，组合firmware与LED控制会话，注册`leds status|open|restore|act/pwr on|off`且启动不写LED；固件/LED shell回归通过，ARM64链接零未解析符号，QEMU/SMP拒绝。真机未验收，`hardware_verified=false`。 |
| OTP-001 | H | 新增`--otp-cli`真机flat镜像，组合mailbox/OTP runtime与只读探测命令，启动不访问OTP，启动后仅在显式probe时读取并擦除缓冲；OTP core/resources/shell回归通过，ARM64链接零未解析符号，QEMU/SMP拒绝。真机未验收，`hardware_verified=false`。 |
| RPIVID-059 | A/H | 单slice P/B预测作业支持平面tile或无冲突WPP：动态DPB消息header后插缩放写，再执行tile/WPP几何；验证entry_points精确等于tiles-1或height-1，多slice/dependent预测仍拒绝。P 2×2 partial tile+缩放1102条、B 2×2 tile100条、P 4×2 CTB WPP78条；完整媒体回归、新反向控制及875源ARM64 B诊断镜像通过，零未解析符号。真机未验收，`hardware_verified=false`。 |
| RPIVID-060 | A/H | 新增多slice预测picture API、`dpb_prepare_slice()`和runner `prepare_prediction_frame()`：1..17个同类型独立P/B切片支持WPP或平面tile，每片独立生成预测消息，缩放仅首片一次；追加前要求整帧DPB槽/POC/RPS/参考面一致，dependent预测仍拒绝。真实x265 WPP双slice P168/缩放1184、B164及2×2 tile P152条通过，runner168命令/80写phase2；完整媒体回归、5项反向控制及875源/321符号ARM64 B诊断镜像通过。真机未验收，`hardware_verified=false`。 |
| RPIVID-061 | A/H | 多slice预测picture支持PPS启用的dependent段：WPP限定单CTB行，tile限定同tile递进；几何/参考消息继承最近独立片，DPB只为独立片解析并维持整帧一致性。WPP dependent发PROB_RELOAD、省略BEGINTILEEND并保留QP；tile dependent省略概率/QP/BEGINTILEEND。四切片WPP链168条、tile独立+依赖+独立178条和runner168/80写通过；3项dependent反向控制及完整媒体回归通过，875源/321符号ARM64镜像零未解析。真机未验收，`hardware_verified=false`。 |
| CSI-001 | A/H | 新增默认关闭的CSI/DSI只读运行时DTB资源解析：识别四控制器，禁用节点保持原状态，活动节点核对精确MMIO、IRQ、CPRMAN/固件clock、PM域、唯一phandle、互指一跳endpoint与1..4递增lane，CSI1限双lane。50个ASan/UBSan场景、真实基础DTB、专用ARM64 835单元构建及强制API ELF零未解析通过，默认镜像零符号；尚无MMIO/clock/power/IRQ/控制器/媒体或真机验收，`hardware_verified=false`。 |
| CSI-002 | A/H | 新增默认关闭的BCM2835 Unicam单帧CSI-2轮询核心：快照/恢复21项配置与密码lane gate，校验32位DMA/stride/lane/type/pack，配置接收并回读，有界轮询区分overflow/线路错误和IBWP越界，start/stop所有写故障保留FAULT供recover_close。97个ASan/UBSan场景、5份源码突变拒绝、专用ARM64 835对象及七API ELF零未解析通过，默认库/镜像零符号；尚无BSP provider/传感器/缓存/中断或真机帧验收，`hardware_verified=false`。 |
| CSI-003 | A/H | 新增默认关闭的Unicam平台事务层：捕获参数先于prepare校验，平台prepare/release与CPU/DMA前后缓存维护明确，失败按core→platform回滚并保留不确定清理，after_dma成功后才发布frame。18个ASan/UBSan场景、3份源码突变拒绝、专用ARM64 836对象及14API ELF零未解析通过，默认库/镜像零符号；尚无具体BSP provider/传感器或真机帧验收，`hardware_verified=false`。 |
| CSI-004 | A/H | 新增默认关闭的Pi 4B Unicam native provider：只接纳活动CSI0/1，严格白名单核心/gate MMIO、IBWP只读、全1拒绝、写后DSB，DMA前后CPU/32位窗口校验与缓存失效。25个ASan/UBSan场景和3份源码突变拒绝；尚无clock/power/传感器或真机MMIO验收，`hardware_verified=false`。 |
| CSI-005 | A/H | 新增默认关闭的Pi 4B Unicam controller：绑定固件power/VPU/CPRMAN CAM与native/core/device，start核对VPU>=250MHz、CAM<=100MHz并按需上电，stop按CAM→VPU→电源恢复，追踪CPRMAN retained lease并在recover重试。15个ASan/UBSan场景、3份源码突变、完整ARM64 855对象及25API ELF零未解析通过，默认库/镜像零符号；尚无传感器/GIC/DMA/节点/DSI或真机帧验收，`hardware_verified=false`。 |
| CSI-006 | A/H | 新增默认关闭的IMX219/OV5647 I²C transport：固定0x10/0x36地址、16位大端寄存器、100..400kHz，只读身份不写reset，0x0100 stream读-写-回读与显式standby恢复，故障保留FAULT。10个分组ASan/UBSan场景、2份源码突变拒绝、ARM64 835对象及5API ELF零未解析通过，默认库/镜像零符号；尚无完整模式表/上电复位/真实I2C或真机摄像头验收，`hardware_verified=false`。 |
| CSI-007 | A/H | 新增默认关闭的Pi 4B摄像头overlay资源解析：唯一活动IMX219/OV5647、i2c0mux通道、固定地址、24/25MHz fixed XCLK、三项fixed supply、firmware expgpio主电源与活动CSI endpoint祖先链；禁用/缺失保持present/inactive。18个ASan/UBSan场景、3份源码突变拒绝、ARM64 837对象及解析API ELF零未解析通过，默认库/镜像零符号；尚无GPIO上电/真实I2C/模式表或真机验收，`hardware_verified=false`。 |
| CSI-008 | A/H | 新增默认关闭的Pi 4B摄像头真实probe：校验expgpio原值/output/active-high并按需上电回读，按连续VPU范围初始化I2C0mux+BSC/pins/clock，只读IMX219/OV5647 ID；close/recover按传感器→I2C→原供电恢复并保留部分失败。16个ASan/UBSan场景、3份源码突变拒绝、完整ARM64 862对象及探针/解析器/5传感器API ELF零未解析通过，默认库/镜像零符号；尚无模式/stream/CSI DMA或真机ID验收，`hardware_verified=false`。 |
| CSI-009 | A/H | 摄像头transport新增IMX219 1640×1232与OV5647 640×480固定2-lane RAW10模式，快照全部目标、写common/lane/format、OV注入5ms复位延迟并回读关键值，失败逆序回滚或保留FAULT；probe新增configure和真实up_udelay。sensor 13分组/4突变、probe 19场景/3突变、完整ARM64 862对象及解析器+8传感器API ELF零未解析通过；尚无联合stream/像素或真机模式验收，`hardware_verified=false`。 |
| CSI-010 | H | 新增默认关闭的摄像头联合capture：从固定模式派生Unicam窗口/stride/lane/RAW10/非连续时钟，receiver先启动后sensor stream，sensor失败先停receiver；stop先standby再停receiver，recover先standby后Unicam恢复。9场景/3突变、完整ARM64 873对象及45个相关API ELF零未解析通过；尚无帧队列/CSI节点/真机stream或像素验收，`hardware_verified=false`。 |
| CSI-011 | A/H | 新增固定工作区帧池：1..8帧32字节CPU/DMA对齐，官方面积/范围/溢出校验，单CAPTURE、FIFO READY、USER释放、generation跳过0与健康关闭门禁；capture start_pool自动预留/完成后入队，硬件关闭后才abort故障帧。271总场景/30反向控制、ARM64 874对象及53个相关API ELF零未解析；尚无物理映射/字符节点/中断或真机连续帧验收，`hardware_verified=false`。 |
| CSI-012 | A | 新增默认关闭的同步摄像头捕获字符设备：0444只读单打开，IDLE/READING/DRAINED/FAULT状态、有限轮询、短读保持同一USER帧、读尽/close释放、状态与显式恢复ioctl、非法帧回滚及注销重试；5场景/5反向控制、ARM64真实库和强制API链接通过。尚无V4L2/mmap/DMA队列或真机验收，`hardware_verified=false`。 |
| CSI-013 | A/H | 新增默认关闭的Pi 4B捕获字符设备绑定：逐帧start_pool→wait→take→stop后发布USER缓冲，stop/恢复先关闭硬件再归还帧，并按Unicam→模式→capture顺序可重试重建部分恢复；5场景/5反向控制、281总场景/40反向控制、ARM64 876对象及完整强制ELF零未解析通过；未注册boot节点或真机验收，`hardware_verified=false`。 |
| CSI-014 | A/H | 新增默认关闭的Pi 4B摄像头捕获服务：先校验资源CSI索引、分配并对齐32位恒等DMA工作区，再执行probe识别/配置、固定池、绑定与`/dev/camera0`注册；正常关闭和可重试恢复保留未清理对象并延迟释放DMA内存，字符层新增无fd恢复API。5场景/6突变、291总场景/46反向控制、ARM64 877对象及强制ELF零未解析；尚无boot入口或真机验收，`hardware_verified=false`。 |
| CSI-015 | H | 新增默认关闭的`RASPI4B_CAMERA_CAPTURE_BOOT`/`--camera-boot`：服务支持从overlay自动选CSI；late init在PM/固件初始化后注册`/dev/camera0`但不自动stream，脚本补齐依赖并拒绝QEMU。291场景/47反向控制、专用875单元镜像零未解析、board调用链/默认隔离与ELF/raw哈希通过；未真机执行，`hardware_verified=false`。 |
| CSI-016 | A | 新增默认关闭的`BCM2835_UNICAM_IRQ`独占中断层：保留ICTL行计数、先掩码清owned状态再开GIC、ISR只清实际观察位、支持arm与安全停用/恢复；4场景/6反向控制、完整ARM64强制14 API ELF零未解析。尚未接入capture DMA队列或真机IRQ触发，`hardware_verified=false`。 |
| CSI-017 | A/H | 新增默认关闭的`RASPI4B_UNICAM_IRQ`：校验CSI0/1对应GIC134/135，接入真实native MMIO和GIC attach/detach/enable/disable而不自动启动；2场景/3反向控制、297总场景/56反向控制、ARM64 879对象及强制ELF零未解析通过；未接入capture或真机验收，`hardware_verified=false`。 |
| CSI-018 | A | 新增Unicam非轮询完成与IRQ帧桥：complete一次验证STA/IBWP，设备层在发布前after-DMA，IRQ仅在FE/IBOB后触发并处理EAGAIN/超时/故障；核心100、设备20、IRQ桥5场景，总303场景/61反向控制，ARM64 880对象及强制ELF零未解析；仍未接入连续多缓冲队列或真机验收，`hardware_verified=false`。 |
| CSI-019 | A | 新增`BCM2835_UNICAM_STREAM`双缓冲队列：池支持CAPTURE/QUEUED，FS预装下一IBSA/IBEA，FE完成并晋升，无FREE用dummy，合并事件FE优先；311总场景/71反向控制、ARM64 881对象及强制流/池/完成ELF零未解析；未接生产字符服务或真机验收，`hardware_verified=false`。 |
| CSI-020 | A/H | 持续流接入Pi 4B捕获绑定与服务：工作区追加dummy，首次read启动receiver/IRQ/队列/sensor，后续read复用持续流，release保持active，close先IRQ后硬件并排空READY，恢复重建完整链；2场景/5反向控制、313总场景/76反向控制、ARM64 881对象及强制服务/流/节点ELF零未解析。真机连续帧/像素未验收，`hardware_verified=false`。 |
| CSI-021 | A/H | 新增ISR-only通知、HPWORK服务、有界信号量读取和字符poll：工作标志在中断临界区排空以避免重入/丢事件，关闭先解绑再同步取消，初始化/失败/恢复路径覆盖；310场景/86反向控制、ARM64补齐工作队列并强制HPWORK/poll ELF零未解析。真机唤醒未验收，`hardware_verified=false`。 |
| CSI-022 | A | 新增摄像头只读整帧mmap：仅PROT_READ|MAP_SHARED、offset0、完整长度和空提示；映射固定同一USER帧，关闭fd不释放映射，read/重开/注销拒绝，mmap_add失败回滚，munmap释放失败保留FAULT；311场景/92反向控制、ARM64强制mm-map/字符API零未解析。尚非V4L2或真机验收，`hardware_verified=false`。 |
| CLKGROUP-001 | A | 新增CPRMAN 1..4路固定父源时钟组：初始化无MMIO并拒绝重复/VPU/PCM；acquire独占reservation、逐路保存配置、失败逆序回滚、成功才发布actual；漂移/写失败保留剩余lease与FAULT供显式重试，单lease/enable/gate_ops拒绝夹入。三路PWM/GP0/GP1模型和4份反向控制、完整clock回归及强制五API ARM64 ELF零未解析；尚无具体DSI provider或真机验收。 |
| DSI-001 | A | 新增BCM2711_DSI视频核心：DSI0/DSI1寄存器映射、0x00647369 ID、RGB565/R666 pack/R666/R888和1..4 lane整数divider；全部D-PHY CLT/DLT预检后编程AFE/PHY/DISP1/DISP0并逐写回读，失败保留active/FAULT，recover仅disable display→port→lane。4份反向控制、完整video回归、ARM64专用配置和强制七API ELF零未解析；无板级provider或真机显示验收。 |
| DSI-002 | A | 新增BCM2711 DSI DCS short write0/1、long write及1/2字节short read：支持channel/LP，长payload按命令/pixel FIFO拆分并限1024字节；按variant清INT_STAT、启用错误/完成位并1秒轮询，核对ECC/CRC/DET/截断和VD/DT；失败执行TX disable/FIFO reset/INT恢复。新增4反向控制、ARM64强制九API ELF零未解析；无真实面板或板级provider验收。 |
| CLKDSI-001 | A | 新增PLLD_DSI0/1共享PLL不调频的整数分频lease：无MMIO初始化、父PLL启用与漂移检查、通道原值DISABLE要求、1..256最小divider、LOAD脉冲和CM/通道回读、失败回滚及释放重试。4份反向控制、完整clock回归、`--camera-boot` ARM64构建及强制五API ELF零未解析；尚无escape/pixel组合与真机验收。 |
| DSI-003 | A/H | 新增RASPI4B_DSI_NATIVE：绑定活动DSI0/1精确MMIO/IRQ/三路时钟ID/PM域，提供白名单get/put与延迟；DSI1 0x8c只读ID的一后置窗口特例受控放行，其余ID写/越界拒绝。双variant、全1总线、通用start/stop通过；4反向控制、完整video回归、ARM64 847对象配置和强制API ELF零未解析；尚无power/clock/panel provider或真机显示验收。 |
| CLKDSI-002 | A | PLLD DSI lease扩展escape/pixel CM：escape从启用PLLD_PER选4.8分频并校验范围，pixel选择DSI byte mux且报告PHY/8；两CM须原关闭，三钟失败逆序回滚，释放先验CM漂移并恢复。双variant、范围/运行态拒绝、漂移与重试通过；累计8PLLD反向控制、完整clock回归和强制四API ARM64 ELF零未解析；尚无power/GPIO/panel provider或真机验收。 |
| DSI-004 | A/H | 新增RASPI4B_DSI板级会话：bind/init无硬件访问，start按电源快照/上电→三钟→ID→可选视频，stop按视频→三钟→电源，失败保留FAULT/租约，recover只向前清理；DCS仅活动视频可用。两variant、阶段故障、重启及IRQ拒绝覆盖，7份反向控制被拒绝；完整video回归、864对象ARM64镜像及强制28API ELF零未解析，默认镜像无DSI入口；尚无GPIO/panel/TE/IRQ/HVS/KMS或真机验收。 |
| DSI-005 | A | 新增BCM2711_DSI_PANEL面板时序层：调用者DCS命令表与注入reset/supply/backlight/delay；init无硬件访问并验证128命令、payload与10秒预算；start按供稳→reset→init→背光，stop逆序发送off，失败保留FAULT，recover只向前清理且不重放。7份反向控制、完整video回归、ARM64 865对象及强制33API ELF零未解析；尚无具体panel/DTB GPIO绑定或真机验收。 |
| DSI-006 | A/H | 新增BCM2711_DSI_IRQ与RASPI4B_DSI_IRQ：固定上游错误/FIFO掩码，独占GIC132/140，arm先屏蔽/clear/INT_EN读回再开GIC；ISR只清拥有位、关GIC并置错误，owner排斥DCS与核心停机/恢复；recover只解除拥有关系。两variant、漂移/未处理错误/spurious/失败路径、11份反向控制、867对象ARM64及强制49API ELF通过；尚无真实IRQ/显示验收。 |
| DSI-007 | A/H | 新增RASPI4B_DSI_PANEL组合DSI视频、调用者面板侧带/DCS表和可选IRQ：start视频→面板→IRQ，stop IRQ→面板→DSI，故障保留阶段，recover IRQ→无命令侧带→DSI且支持下游重试；8份反向控制、完整video回归、868对象ARM64及强制54API ELF通过；尚无GPIO/regulator解析、具体panel或真机验收。 |
| DSI-008 | A/H | 新增RASPI4B_DSI_PANEL_RESOURCES只读DTB解析：匹配活动DSI endpoint面板，校验reset/enable-gpios为唯一活动BCM2711 GPIO的2..27单引脚、0/1极性且不冲突，可选backlight phandle；禁用/未连接报present/inactive，图/多匹配失败原子，无硬件访问。21场景、7反向控制、869对象ARM64及强制55API ELF通过；尚无实际GPIO/backlight绑定或真机验收。 |
| DSI-009 | A/H | 新增RASPI4B_DSI_PANEL_GPIO：调用者断言原始latch，以单pinctrl lease获取reset/enable，按极性预装reset asserted/enable off，sideband回调输出并先restore后release，失败保留FAULT/lease。真实pinctrl模型覆盖ALT/占用/极性/清理失败与恢复，7反向控制、完整video回归、873对象ARM64及强制63API ELF通过；尚无真实引脚/背光驱动或真机验收。 |
| DSI-010 | A/H | 新增RASPI4B_DSI_DISPLAY组合DTB面板资源、DSI/IRQ、面板lifecycle与pinctrl GPIO：初始化无硬件，start先GPIO acquire再video/panel/IRQ，stop逆向并最后restore，recover只续剩余阶段，close健康后逐层清除。7反向控制、完整video回归、874对象ARM64及强制68API ELF通过；尚无背光驱动、TE/像素或真机验收。 |
| DSI-011 | A/H | 解析pwm-backlight精确PWM节点/通道/周期/极性并新增背光适配器：显式PWM session、parent周期换算、全亮/零占空、restore快照与fault恢复；28资源场景、7背光反向控制、完整video回归、882对象ARM64及强制75API ELF通过；尚未接入display组合或真机背光验收。 |
| DSI-012 | A/H | DSI显示组合接入PWM背光：init构造组合sideband，start按GPIO→PWM→panel/IRQ，stop按panel→PWM release→GPIO，recover分段继续；新增backlight release保留描述符支持重启。display反向控制增至11份均拒绝，完整video回归、882对象ARM64及强制76API ELF通过；尚无真机背光验收。 |
| HVS-001 | A/H | 新增默认关闭的BCM2711_HVS5单平面扫描核心：只接受线性全屏XRGB8888/ARGB8888、0..2空闲通道及bootloader后的显式DList槽；保存全局/通道快照，按HVS5 COB和8字平面DList编码，配置reset/尺寸/背景/指针/pitch并把ENABLE放在最后，持久写均回读。健康stop确认FIFO空后还原；写/读回/停止失败保留ACTIVE/FAULT，recover只禁用并按快照清理。10份反向控制、完整video回归、845步ARM64 Clean构建、强制6API ELF及默认/普通镜像隔离通过；无板级资源/clock/power/IRQ/PixelValve/物理像素和真机验收，`hardware_verified=false`。 |
| HVS-002 | A/H | 新增RASPI4B_HVS_RESOURCES只读解析唯一Pi 4B HVS节点：disabled报告present/inactive且不验证；active要求ranges翻译为0xfe400000/0x8000、GIC SPI97高电平IRQ129、唯一firmware clocks id4、无clock-names且拒绝未拥有power-domains。29场景含真实基础DTB、9份反向控制、完整video回归、--hvs Clean ARM64 846步及强制7API ELF通过；尚无MMIO/clock事务/IRQ/PixelValve或真机验收。 |
| HVS-003 | A/H | 新增RASPI4B_HVS显式会话，绑定active资源、firmware clock状态租约和HVS5核心，直接MMIO仅允许控制寄存器/DList窗口。start在claim前预检framebuffer，再acquire/enable clock且先于任何HVS写；stop按HVS→clock恢复，失败保留所有权供正向恢复。9份反向控制、完整video回归、--hvs Clean ARM64 857步及强制14API ELF通过；独占clock4限制、无IRQ/PixelValve/KMS或真机验收。 |

| PV-001 | A/H | 新增BCM2711_PIXELVALVE DSI0/PV0与DSI1/PV1非隔行时序核心：精确消隐/HACT/双时钟、24bpp/DSIV24格式、FIFO46、no-swap、enable-last及停止VIDEN→20ms→reset/restore；失败保留ACTIVE/FAULT并正向恢复。9份反向控制、完整video回归、--hvs Clean ARM64 858步及强制21API ELF通过；尚无板级MMIO/IRQ/HVS组合或真机验收。 |

| PV-002 | A/H | 新增RASPI4B_PIXELVALVE_RESOURCES只读解析PV0..PV4：disabled不验证、active校验翻译窗口/GIC IRQ/无未拥有clock-reset-power，并发布固定v6.6 HVS输出/通道/FIFO/PPC五组参数。25场景含真实基础DTB、7反向控制、完整video回归、--hvs Clean ARM64 859步及强制22API ELF通过；尚无板级MMIO包装/通道组装或真机验收。 |

| HVS-004 | A/H | HVS输出路由：output0/1固定channel并直接连接；output3/4/5经DSP3/4/5 mux选0..2，启动写回未用输出并停止恢复。14份累计HVS反向控制、完整video回归和Clean ARM64通过；尚无真机输出。 |
| PV-003 | A/H | 新增RASPI4B_PIXELVALVE直接MMIO：仅活动PV0/DSI0或PV1/DSI1正确profile、九寄存器白名单、ARM64 20ms延迟、中断上下文拒绝和故障恢复；7份反向控制、完整video回归和Clean ARM64通过；尚无IRQ或真机验收。 |
| PIPE-001 | A/H | 新增RASPI4B_DSI_PIPELINE：HVS→DSI/面板→背光灭→PV→背光亮，反向停止与分段恢复；FB/时序一致，未拥有背光不被恢复触碰。8份反向控制、完整video回归、--dsi-pipeline Clean ARM64 889步及强制33API ELF通过；尚无分配器/KMS/IRQ或真机像素。 |

| PIPE-002 | A/H | DSI管线接入已映射framebuffer表面：仅BGR、ignored/enabled alpha映射XRGB/ARGB，拒绝RGB/reversed alpha与尺寸不符，启动前全表面flush且失败不触硬件。管线反向控制累计12份、完整video回归、Clean ARM64 891步及强制34API ELF通过；尚无IRQ/vsync/KMS或真机像素。 |

| PV-004 | A/H | 新增PixelValve事件owner与共享IRQ路由：PV0/1/2/3/4映射141/142/133/138/142，PV1/PV4共享handler且enable需全集active或quiet；INTEN快照/W1C/service/故障屏蔽。7+6份反向控制、完整video回归、Clean ARM64 894步通过；尚无真机GIC验收。 |
| PIPE-003 | A/H | DSI管线接入VSync：DSI0直接arm IRQ141，DSI1须显式确认PV4静默后arm共享142；停止先关GIC/恢复INTEN/解绑，未取事件EBUSY，故障可恢复。4份反向控制、完整video回归、Clean ARM64 894步及强制65API ELF通过；尚无page-flip/真机GIC。 |

| PV-005 | A/H | PixelValve扩展全五路：PV2/HDMI0 2ppc/FIFO238/clock1，PV4/HDMI1 2ppc/FIFO32/clock1，PV3/VEC clock2/双时钟；支持隔行even/odd场、NTSC858 odd-first、even快照恢复，拒绝HDMI双时钟。板级绑定五profile和隔行/INTEN白名单；12份PV反向控制、完整video回归、Clean ARM64 894步及强制65API ELF通过；尚无HDMI/VEC encoder或真机验收。 |
| VEC-001 | A/H | 新增默认关闭的BCM2711 VEC复合视频编码核心：接受八种上游TV模式，校验858/864行和垂直边界；保存十四个修改寄存器，按固定v6.6顺序配置reset、钳位、模式、BCM2711 DAC、定制子载波并在最后写VEC_EN，持久写回读。健康stop关闭CFG、DAC四路下电并还原；失败保留ACTIVE/FAULT供正向清理。9份反向控制、完整video回归、Clean `--vec` ARM64 845步、强制7API ELF及默认/普通镜像隔离通过；尚无VEC板级资源、clock15/power7、PV3/HVS、真机复合输出或硬件验收，`hardware_verified=false`。 |
| VEC-002 | A/H | 新增RASPI4B_VEC_RESOURCES只读解析唯一VEC节点：disabled/absent不验证，active要求翻译为0xfec13000/0x1000、GIC SPI123 IRQ155、firmware clock15和/soc/power domain7；34场景含真实DTB，9份反向控制、完整video回归和Clean `--vec`通过；尚无会话/真机验收。 |
| VEC-003 | A/H | 新增RASPI4B_VEC运行时会话：16偏移MMIO白名单、power domain7快照、clock15显式范围rate ownership、108MHz确认与state快照，power→rate→clock→VEC启用和VEC→clock→power逆序恢复，故障重试。12份反向控制、完整video回归、Clean ARM64 863步及强制14API ELF通过；尚无IRQ/PV3/HVS/波形或真机验收，`hardware_verified=false`。 |
| PIPE-004 | A/H | 新增RASPI4B_VEC_PIPELINE：固定HVS output1/channel1→PV3→VEC，VEC拆分为prepare/enable、disable/release和output recovery；start按HVS→VEC准备→PV3→VEC/DAC，stop逆向，故障按VEC输出→PV3→HVS→VEC时钟电源恢复。surface入口硬件前整表面flush，仅BGR及非reversed alpha。11份反向控制、完整video回归、Clean ARM64 872步及强制25API ELF通过；尚无IRQ/HPD/KMS/波形或真机验收，`hardware_verified=false`。 |
| PIPE-005 | A/H | VEC管线接入PV3 VFP_START和独占GIC IRQ138：链路完全活动后才能arm，pending阻止disarm，stop先关GIC/恢复INTEN/detach，故障先解除VSync再按VEC→PV3→HVS资源清理。18份组合反向控制、完整video回归、Clean ARM64 875步及强制28API ELF通过；尚无真实GIC/波形、page flip或真机验收，`hardware_verified=false`。 |
| HDMI-001 | A/H | 新增RASPI4B_HDMI_RESOURCES只读校验HDMI0/HDMI1各十个窗口、DVP时钟/reset、firmware clocks13/14、27MHz、L2六中断、DDC及音频DMA；24场景含真实disabled DTB，6份反向控制、完整video回归、Clean ARM64 845步通过；尚无HDMI控制器或真机输出验收，`hardware_verified=false`。 |
| HDMI-002 | A/H | 新增BCM2711_HDMI只读观察核心：绑定HDMI0/1十窗口，读取CORE_REV与HOTPLUG，拒绝全1/正负错误并原子发布修订/原始hotplug/bit0连接；4份反向控制、完整video回归、Clean ARM64 845步和强制3API ELF通过；尚无DVP/时钟/PHY/IRQ或真机读取，`hardware_verified=false`。 |
| HDMI-003 | A/H | 新增RASPI4B_HDMI_OBSERVE：十窗口绑定、两偏移MMIO白名单、clock13独占开启/非零频率门禁/读数/原状态恢复，故障保留时钟所有权并支持recover重试；6份反向控制、完整video回归、Clean ARM64 857步及强制9API ELF通过；尚无DVP/PHY/IRQ/DDC或真机读取，`hardware_verified=false`。 |
| HDMI-004 | A/H | HDMI核心/会话新增安全DVP停流：HD DVP_CTL=0、DVP CLOCK_STOP.PIXEL=1、逐写回读；失败保持clock13与FAULT，recover先完成停流再恢复时钟。7+7份反向控制、完整video回归、Clean ARM64 857步及强制12API ELF通过；尚无PHY/IRQ/DDC或真机验收，`hardware_verified=false`。 |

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

HDMI调度器回归阶段（2026-12-23）：`test_hdmi_timing`覆盖VID_CTL0/1、极性、
模式冲突、活动位超时、逐写失败、部分快照恢复和中断拒绝；板级
`test_raspi4b_hdmi`覆盖时序/PHY前置检查、启动/停止快照恢复、活动资源保护、
超时故障与recover_close。完整video套件通过，5份调度器反向控制与11份板级
反向控制均被测试杀死；Clean `--hdmi-observe` ARM64 859步、强制2 API ELF
零未解析及默认镜像隔离通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-scheduler-20261223-arm64`。
尚无PixelValve/HVS、DDC/EDID、音频、KMS或真机显示验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI输出组合回归阶段（2026-12-23）：新增pipeline启动/停止顺序、端口/routing、
阶段故障恢复后重启、surface限制、重复关闭和中断拒绝测试。完整video套件
通过，11份HDMI pipeline反向控制被测试杀死；Clean `--hdmi-pipeline`
ARM64 869步、强制6 API ELF零未解析和默认镜像符号隔离通过。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-pipeline-20261223-arm64`。
尚无DDC/EDID、音频、KMS或真机显示验收，`hardware_verified=false`，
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

HDMI CEC字符设备阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC_DEV`，提供
独占CEC字符设备适配器：open建立句柄，START设置逻辑地址并启动，ioctl支持地址
设置/查询、状态与显式恢复，write提交1..16字节帧，read取走一帧；使用互斥锁
串行化设备状态，拒绝中断上下文、未启动、空帧、溢出、错误访问模式和未授权
注销。完整media回归（含2项设备反向控制）、配置隔离、清洁`--hdmi-cec`与默认
ARM64构建、强制设备API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-dev-20261223-arm64`。
尚无真实`/dev/cec`节点执行、CEC framework适配器、物理总线电气、源/接收端
协议互操作或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级设备绑定阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_CEC_DEV`，
把显式CEC运行时绑定到独占`/dev/cec0`字符设备。设备open不启动硬件，START
经运行时完成逻辑地址与L2/GIC/协议启动，write最多16字节帧，read一次取一帧；
已启动时地址切换要求发送队列空闲且必须经过HDMI寄存器更新，设备故障保留
所有权并由显式recover_close清理。完整video回归、配置隔离、清洁`--hdmi-cec`
与默认ARM64构建、强制3 API绑定ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-board-dev-20261223-arm64`。
尚无真实`/dev/cec0`执行、自动启动注册、CEC framework适配器、物理总线电气、
源/接收端互操作或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级服务与显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_CEC_SERVICE`与`RASPI4B_HDMI_CEC_CLI`。服务组合器解析当前Pi 4B活动HDMI0 DTB，按HDMI→L2控制器→L2会话→CEC runtime→独占字符设备的顺序绑定，初始化不访问硬件；`cec open`只绑定资源与`/dev/cec0`，`cec start ADDR`才启用clock13、CEC、L2/GIC128和协议队列。runtime现显式启动/停止L2 session，服务按device→runtime→L2→控制器→HDMI逐层关闭，初始化失败和恢复路径逐层恢复后关闭并保留首个错误。完整video回归（新增服务2项、shell2项反向控制）、配置隔离、清洁`--hdmi-cec`877步和默认844步ARM64构建、CEC对象30个未解析引用零缺失及默认镜像符号隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-cli-20261224-arm64`。尚无真实`/dev/cec0`执行、GIC128投递、物理CEC总线电气、CEC framework适配器、适配显示的KMS/OS节点或源/接收端真机互操作验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI热插拔显示服务阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_DISPLAY`，组合活动HDMI0/1的HPD、共享L2、EDID读取和HVS/PixelValve/HDMI pipeline；新增不消费pending边沿的HPD只读观察接口、pipeline的surface+EDID启动入口和`--hdmi-display`专用配置。显式start依次启动L2/HPD、观察当前连接状态，仅在connected时读EDID并启动显示；HPD service先停止视频释放clock13，再消费connected/removed边沿，connected需显式重新start，removed保持HPD并断开视频。stop按video→HPD→L2释放，失败恢复按video→HPD→L2逐层清理；初始化无硬件访问。完整video回归（含3项display反向控制、HPD observe回归）、配置隔离、清洁`--hdmi-display`877步和默认844步ARM64构建、显示服务对象未解析引用零缺失及默认镜像符号隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-20261224-arm64`。尚无显式shell/boot调用入口、真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示显式入口与EDID协商阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_DISPLAY_CLI`，提供显式`hdmi open|start|service|status|stop|close|recover`命令；显示服务现持有framebuffer session，`hdmi start`在确认连接后先读EDID、按首选时序分配匹配的RGB/BGR framebuffer，再启动HVS/PixelValve/HDMI pipeline。service先停止视频释放clock13再消费HPD边沿，connected要求再次显式start，removed保持HPD并关闭视频；stop按video→framebuffer→HPD→L2释放，恢复路径逐层推进。`--hdmi-display`启用pipeline、HPD、L2、framebuffer bus/platform和CLI，且HDMI音频代码按`BCM2711_HDMI_AUDIO`条件隔离以保持视频专用镜像可链接。完整video回归（含display 3项、display shell2项反向控制）、配置隔离、清洁`--hdmi-display`883步和默认844步ARM64构建、启用镜像含`hdmi`命令与全部display入口、默认镜像无display符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-cli-20261224-arm64`。尚无真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI热插拔重协商修复阶段（2026-12-24）：显示服务在HPD service消费边沿前通过统一`display_stop_video`释放pipeline与EDID匹配的framebuffer，确保断线后释放clock13与framebuffer资源、重插后显式`hdmi start`可重新读取EDID并创建新framebuffer；同时修正无故障recover路径识别framebuffer并清理、`hdmi start`成功后清除reconnect状态。完整video回归（新增断线不释放framebuffer反向控制，共display4项、display shell2项反向控制）、配置隔离、清洁`--hdmi-display`883步与默认844步ARM64构建、启用镜像符号存在及默认镜像隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-reconnect-20261224-arm64`。尚无真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示framebuffer节点阶段（2026-12-24）：`RASPI4B_HDMI_DISPLAY`与`RASPI4B_HDMI_DISPLAY_CLI`在EDID匹配framebuffer注册成功后，通过新增的附加式framebuffer设备接口发布`/dev/fb0`。该接口不重复分配、不拥有显示服务的session；停止或断线时先注销节点再释放surface，重插后重新attach新节点。保留既有`RASPI4B_FRAMEBUFFER_DEV`早期预留约束不变，HDMI显示配置可在无early配置下独立编译动态fbdev桥接源。完整video回归（含framebuffer设备1项反向控制、display4项和display shell2项反向控制）、配置隔离、清洁`--hdmi-display`885步与默认844步ARM64构建、启用镜像包含`hdmi`命令/显示服务/fbdev attach入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-fbdev-20261224-arm64`。尚无真实`/dev/fb0`挂载、HPD/DDC/EDID、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示VSync事件阶段（2026-12-24）：HDMI pipeline新增PV2/PV4 VFP_START事件所有权、PixelValve IRQ attach/arm/enable/disarm/stop/recover生命周期，HDMI1共享IRQ142时要求显式确认DSI1静默，stop/recover先释放VSync IRQ再停PixelValve。显示服务与显式`hdmi`命令新增`vsync`查询入口，视频活动时按需arm并取走`VFP_START`事件（0x80），停止前自动disarm；`--hdmi-display`补齐generic PixelValve IRQ/event依赖。完整video回归（HDMI pipeline反向控制增至14项、display4项、display shell2项、framebuffer device1项）、配置隔离、清洁`--hdmi-display`888步和默认844步ARM64构建、启用镜像包含vsync/display/command符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-vsync-20261224-arm64`。尚无真实GIC133/142投递、HPD/DDC/EDID、VSync/页翻转锁相、KMS/OS显示节点或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI页翻转生命周期阶段（2026-12-24）：HVS5核心新增prepare→commit→complete/abort页翻转状态机，只在非重叠的调用者保留槽位写入同尺寸、格式和stride的备用DList；commit在关中断区间内写入`DISPLIST`、丢弃旧VFP_START并记录事件服务计数，complete只在新的`VFP_START`服务后读取`DISPLACT`等于目标槽位时提交新framebuffer，否则保留pending；commit后禁止abort，读写错误锁存FAULT并走recover。板级HVS会话保留时钟/MMIO所有权，HDMI pipeline公开页翻转入口并要求先拥有活动VSync；PixelValve事件服务计数只在真正清除并记录自有事件时递增。完整video回归（HVS反向控制18项、HDMI pipeline反向控制17项，display4项、display shell2项、framebuffer device1项，PixelValve events7项）、配置隔离、清洁`--hdmi-display`888步和默认844步ARM64构建、启用镜像包含核心/会话/pipeline页翻转符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-page-flip-20261224-arm64`。尚无真实GIC133/142投递、HPD/DDC/EDID、真实VSync/页翻转锁相、显示服务双缓冲/CLI或KMS/OS显示节点，无真机像素或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示服务双缓冲与显式换页阶段（2026-12-24）：显示服务新增与framebuffer session分离的HVS换页缓冲对象：前缓冲仍由firmware framebuffer session和`/dev/fb0`持有，后缓冲使用板级`kmm_memalign`、identity物理映射、`0xc0000000` DMA别名和整面cache clean，并校验P4B RAM窗口、32位上限、完整前后区间不重叠及同尺寸/格式/stride。`hdmi flip prepare|commit|poll`分别完成备用DList写入与VSync武装、关中断提交、新VFP_START后读`DISPLACT`确认；`hdmi abort`只撤销未提交显示列表。完成后交换前后缓冲所有权但保留内部缓冲对，停止和失败恢复严格在pipeline stop/recover之后释放私有后缓冲；`/dev/fb0`继续绑定原始framebuffer，后缓冲不通过该节点暴露。完整video回归（显示服务反向控制7项、display shell2项、HDMI flip buffer5项，HVS反向控制18项、HDMI pipeline反向控制18项）、配置隔离、清洁`--hdmi-display`890步和默认844步ARM64构建、启用镜像包含display/flip/pipeline/command符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-page-flip-20261224-arm64`。尚无真实HPD/DDC/EDID、GIC133/142投递、真实VSync/页翻转锁相、显示节点双缓冲页翻转语义、KMS/OS显示节点、物理像素或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²C显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_I2C_CLI`与`--i2c-cli`专用构建。`i2c status|open|read|write|close`复用已注册的`/dev/i2c0..6`和`I2CIOC_TRANSFER`，显式选择7位地址与100..400kHz频率；读写各执行一次有界1..32字节传输，所有参数在ioctl前验证，不扫描、不reset、不自动重试，不在启动时访问总线。完整I²C回归（新增shell单元及5项反向控制、原有资源81场景、总线676故障、BSC 1556 MMIO场景）、配置隔离、清洁`--i2c-cli`869步和默认844步ARM64构建、启用镜像包含i2c命令与boot状态入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2c-cli-20261224-arm64`。尚无真实排针接线/电平、外设ACK/寄存器读写、i2c0mux物理通道、时钟漂移、热插拔或长期压力验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_SPI_CLI`与`--spi-cli`专用构建。`spi status|open|read|write|exchange|close`复用已注册的normal `/dev/spi0/3/4/5/6`和`SPIIOC_TRANSFER`，显式选择原生CS0/1、MODE0..3与1 kHz..125 MHz；每种数据操作只发起一次1..32字节、8位、末尾取消片选的传输，所有参数在ioctl前验证，不扫描、不reset、不自动重试，不在启动时访问总线。完整SPI回归（新增shell单元及8项反向控制、normal/AUX核心与故障注入、字符层、节点与启动恢复、DTB资源及总线生命周期）、配置隔离、清洁`--spi-cli`869步和默认844步ARM64构建、启用镜像包含SPI命令与启动状态入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-spi-cli-20261224-arm64`。尚无真实排针接线/电平、外设命令与寄存器读写、片选/SCLK时序、模式/频率精度、热插拔或长期压力验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

CSI摄像头显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_CAMERA_CAPTURE_CLI`与`--camera-cli`专用构建。`camera status|open|capture|close|recover`在当前DTB/overlay下显式建立传感器供电与I²C识别、程序配置和固定帧池，`open`不启动采集；`capture`按256字节分块读完一帧并报告长度、CRC32与非零字节数，第一读启动stream，`close`先停采集再按帧池/Unicam/传感器恢复释放，`recover`只重试显式故障。完整CSI回归（新增shell单元及5项反向控制，原有Unicam、传感器probe、帧池、IRQ/stream、采集设备与服务反向控制）、配置隔离、清洁`--camera-cli`893步和默认844步ARM64构建、启用镜像含摄像头命令与服务入口、默认镜像无相关符号及不启用启动注册通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-camera-cli-20261224-arm64`。尚无真实CSI排线/摄像头供电与I²C识别、IMX219/OV5647模式配置、帧数据/CRC、GIC134/135 IRQ、热插拔或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²S显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_I2S_CLI`与`--i2s-cli`专用构建。`i2s status|open|format|restore|write|read|close|recover`显式选择xosc/DSI时钟源并打开`/dev/i2s0`，`format`校验采样率8000..384000Hz、16/24/32位、TX/RX方向及1..1000000us超时；读写各执行一次4字节FIFO字对齐、最多256字节的原始传输，失败不重放并通过`restore`/`recover`显式恢复，启动不配置或访问流。完整I²S回归（新增shell单元及7项反向控制，原有核心、时钟适配、资源、总线、字符层、音频包装及tone测试）、配置隔离、清洁`--i2s-cli`866步和默认844步ARM64构建、启用镜像含i2s命令与音频入口、默认镜像无相关符号且不启用启动注册通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-i2s-cli-20261224-arm64`。尚无真实BCM/I²S排针电平、PCM时钟精度、FIFO欠载/溢出、DMA音频、外接编解码器/接收端、热插拔或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

UART显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_UART_CLI`与`--uart-cli`专用构建。`uart status|open|config|write|read|flush|break|rts|modem|close|recover`只选择已注册的`/dev/ttyS2..5`，通过真实termios配置5..8位、校验、停止位、RTS/CTS与有界超时；每个读写执行一次最多128字节的传输，break为1..400ms，modem/RTS经现有TIOCM路径，错误不重放并通过显式restore/recover关闭。完整serial回归（新增shell单元及6项反向控制，原有PL011、IRQ、RX、字符设备、manager与boot组合）、配置隔离、清洁`--uart-cli`871步和默认844步ARM64构建、启用镜像含uart命令与manager入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cli-20261224-arm64`。尚无真实UART2..5排针/TTL电平、对端波特率/帧格式、GIC153中断、break/CTS/RTS物理信号、热插拔或长期故障恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SD块设备显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_SD_CLI`与`--sd-cli`专用构建。`sd status|open ro|rw|read sector|write sector byte|close`通过真实`open_blockdriver`打开已注册的`/dev/mmcsd0`，先读geometry再按512字节扇区范围校验；只读会话始终可用，写入仅在`RASPI4B_SD_WRITE`下开放并继续受现有FAT数据分区写边界约束。命令不扫描、不自动切换写权限、不重放扇区，启动时不访问介质。完整storage回归（新增只读/写两种ABI的SD shell单元及反向控制）、配置隔离、清洁`--sd-cli`846步和默认844步ARM64构建、启用镜像含sd命令与块驱动入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-sd-cli-20261224-arm64`。尚无真实SD卡扇区读写、介质错误/热插拔、FAT分区边界真机验证、写回数据持久性或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Watchdog显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_WATCHDOG_CLI`与`--watchdog-cli`专用构建。`wdt status|open|timeout|start|feed|stop|close`只操作已注册的`/dev/watchdog0`；timeout限制1000..60000ms，feed为1..16次有界keepalive，stop/close始终尝试关狗，失败保留错误供显式关闭，启动时不访问或启动看门狗。完整watchdog回归（新增shell单元及4项反向控制，原有PM、设备、guard、共享期限与故障测试）、配置隔离、清洁`--watchdog-cli`853步和默认844步ARM64构建、启用镜像含wdt命令与PM/设备入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-watchdog-cli-20261224-arm64`。尚无真实看门狗超时复位、暂停/停止、硬件寄存器异常、长时间guard共存或复位后启动恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

RNG显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_RNG200_CLI`与`--rng-cli`专用构建。`rng status|open random|urandom|read bytes|close`只打开已注册的已播种`/dev/random`或`/dev/urandom`；读取1..4096字节并只输出长度、CRC32，不打印随机字节；命令不访问原始RNG200寄存器、不重新播种、不自动恢复或启动时采样。完整RNG200回归（新增shell单元及反向控制，原有RNG200、会话、ChaCha20、随机设备、DTB与配置模型）、配置隔离、清洁`--rng-cli`850步和默认844步ARM64构建、启用镜像含rng命令与随机生成器入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rng-cli-20261224-arm64`。尚无真实RNG200播种、熵质量/健康字统计、随机节点连续读取、端口复用、断电/低功耗或长期并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Framebuffer显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_FRAMEBUFFER_CLI`与`--framebuffer-cli`专用构建。`fb status|open|fill RGB32HEX|color R,G,B[,A]|blank mode|close`只打开已注册的`/dev/fb0`，通过真实framebuffer ioctl读取宽高、pitch、bpp、长度及`FBIOGET_VSCREENINFO`位域；`fill`以1024字节分块沿真实write路径填满帧缓冲，由设备层逐次flush，`color`只按设备报告的RGB/RGBA位域转换8位分量，alpha字段存在时必须显式给出alpha，拒绝未知格式、越界分量和偏移；`blank`只调用设备公开的`FBIOSET_BLANK`路径，不猜颜色偏移、不修改显示模式。完整video回归（新增framebuffer shell单元、12项shell反向控制和既有HVS/HDMI/DSI/frame设备测试）、配置隔离、清洁`--framebuffer-cli`857步和默认844步ARM64构建、启用镜像含fb命令与framebuffer入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-fb-color-cli-20261224-arm64`。尚无真实HDMI/DSI显示、HPD/DDC、物理像素、颜色布局、刷新/VSync或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。


GPIO显式字符读写阶段（2026-12-24）：`RASPI4B_GPIO_CLI`的`gpio open`在节点注册后打开对应`/dev/gpioN`，新增`gpio read`与`gpio write 0|1`经真实`GPIOC_READ/WRITE`执行；输入引脚写由字符设备返回`EPERM`，未打开、非法值、ioctl错误和文件关闭失败均显式返回并保留会话。`close`与`recover`改为先关闭文件，再关闭节点和IRQ路由，避免字符设备打开引用阻止节点注销。完整GPIO回归（新增5项shell反向控制及文件故障、关闭顺序和输入写拒绝测试）、配置隔离、清洁`--gpio-cli`854步和默认844步ARM64构建、启用镜像含GPIO命令/节点/字符设备注册入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gpio-io-cli-20261224-arm64`。尚无真实GPIO2..27排针电平、逻辑分析仪、GIC145/146边沿、任务信号或高负载并发验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI bulk端点关闭阶段（2026-12-24）：公共xHCI新增`xhci_bulk_close`，只退役一个已归属的bulk endpoint；Running先Stop、Halted先Reset、Stopped直接继续，核对Stopped后用Drop-only Configure Endpoint并确认Disabled，成功才清空端点对象、保留的ring和数据映射。该路径不重加端点、不发USB控制请求、不改Slot/配置/其他端点；任何阶段失败保留对象/ring/数据并隔离设备，重复关闭拒绝，直至显式Slot close或确认Halted。完整USB回归新增关闭单元（4个成功退役、7阶段故障、12预检/状态拒绝、5项源码反向控制）及既有HID/存储启动测试、配置隔离、清洁`--xhci-test`862步和默认844步ARM64构建、启用镜像含`xhci_bulk_close`符号、默认镜像无该符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-xhci-close-20261224-arm64`。尚无真实USB bulk端点关闭、设备类生命周期、物理热插拔或恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI主控制器组末延迟阶段（2026-12-24）：`BCM2711_SPI_MASTER`现在只在CS组最后一段（`deselect=true`）接受`spi_trans_s.delay`；组内delay、控制器delay、hwfeat和cmd仍明确拒绝。组末delay在整组数据成功结束后使用同一绝对期限、单调时钟和relax回调有界等待，拒绝时钟冻结/倒退和剩余期限不足，失败不产生额外CS边沿、不重放数据且保留已完成组计数；所有组末delay总和在MMIO/分配前预检，超过本次期限直接`-ETIMEDOUT`。完整SPI回归（master固定/上限时钟各996用例、5项新源码反向控制、SPI设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SCLK/CS波形或逻辑分析仪验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SPI字符层组末延迟传递阶段（2026-12-24）：`SPI_DRIVER`的`SPIIOC_TRANSFER`预检现在只放行CS组末的`spi_trans_s.delay`并要求原样传给下层，组内delay继续返回`-ENOTSUP`。字符层不复制、不等待、不拆组、不重放，继续检查长度、地址、指针别名和可选字段；合法组末delay可以由`BCM2711_SPI_MASTER`的有界期限路径执行。完整SPI回归（新增3项字符层源码反向控制，原有SPI master 992用例、设备/节点/shell/AUX/资源/板级生命周期）通过；尚无真实SPI排针、CS/SCLK时延或外设接收验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

GPIO显式信号注册阶段（2026-12-24）：`gpio open`后的`gpio signal SIG`和`gpio unsignal`通过真实`/dev/gpioN`调用`GPIOC_REGISTER/UNREGISTER`，只接受1..63信号号并把任务信号槽、中断类型和回调可用性检查留给字符设备。未打开、空/越界信号号、下层错误均显式返回；`close`先关闭文件再撤销节点/IRQ路由。完整GPIO回归（新增4项信号反向控制，原有9项shell反向控制及GPIO核心/设备/节点/IRQ测试）通过；尚无真实GIC145/146边沿、任务信号投递或排针接线验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

I²C组合传输阶段（2026-12-24）：`i2c xfer TXHEX RXCOUNT`在已打开会话上发起一次二消息事务，第一段写带`I2C_M_NOSTOP`，第二段带`I2C_M_READ`，由底层BSC master保持片选并执行repeated START；写/读长度均限制1..32字节，全部参数在ioctl前校验。命令不扫描、不拆为独立STOP事务、不自动重试，错误和既有失败恢复语义原样传播。完整I²C回归（新增xfer单元及8项shell反向控制、BSC 691/1556 MMIO场景、master STOP/NOSTOP/NOSTART、总线676故障与资源81场景）通过；尚无真实目标ACK、排针电平、repeated START波形或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

UART modem等待与中断计数阶段（2026-12-24）：`uart wait cts`在已打开会话上调用真实`TIOCMIWAIT`，只接受`cts`并使用配置的timeout作有界等待；`uart counters`调用`TIOCGICOUNT`，只输出真实CTS、收发、帧错误、溢出、校验、break和缓冲溢出计数，不制造未接线的DTR/DSR/DCD/RI数据。两者未打开、参数错误和下层错误均显式返回，`uart open`后的config/session恢复语义不变。完整serial回归（新增2项shell反向控制，原有UART核心/IRQ/RX/设备/manager和shell回归）通过；尚无真实CTS边沿、GIC153 modem等待、计数准确性或排针电平验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

USB存储BOT恢复阶段（2026-12-24）：真实BSP会话/owner/MSC/BOT/xHCI测试新增CSW损坏后的显式恢复，要求IN/OUT停止后仅发一次class reset及两条clear/status，恢复成功仍拒绝读取直到显式SCSI reprobe；无会话、缺owner、setup失败三类反向控制验证零写硬件。完整USB回归、配置隔离和启用/默认ARM64镜像通过；没有真机故障恢复证据。

PCIe MSI接收器阶段（2026-12-24）：BCM2711主机控制器新增内部MSI接收器初始化与向量屏蔽接口，覆盖低于/高于4 GiB目标地址、寄存器读回、全32路屏蔽、旧pending清除、非法状态、版本拒绝、读回失败和清理失败；`tests/pcie/run_tests.sh`、USB主机回归和配置隔离通过。尚未实现端点MSI配置、向量分配、GIC路由和ISR，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI接收器接入阶段（2026-12-24）：资源层校验DTB中的`msi-controller`、自引用`msi-parent`和`pcie\0msi`中断名，并保持失败输出不变；捕获的Pi 4B DTB通过。PCIe bring-up在能力查询后初始化接收器并显式屏蔽全32路，输出`PCIEBRINGUP MSI`诊断。尚未写设备MSI capability、分配向量、接GIC/ISR或验证真实中断，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI端点与GIC层阶段（2026-12-24）：新增端点MSI capability配置和BCM2711父GIC向量分发层，覆盖单向量32位地址、回读、原状态恢复、32路槽位、显式arm、all-mask/clear、未知pending、回调失败、GIC生命周期和故障恢复；PCIe/USB主机回归通过。尚未启用真实设备MSI或验证GIC真机投递，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCIe MSI组合会话阶段（2026-12-24）：新增`pcie_msi_session_*`编排控制器接收器、端点MSI、父GIC和单路向量，覆盖正常启动/停止、GIC回调分发、端点写入失败、配置读回失败、清理与recover/close；BCM2711 16位配置写回读测试通过。尚未启用任何真实设备MSI或验证GIC真机投递，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI端口变更监测阶段（2026-12-24）：新增根端口PORTSC change读取和显式W1C清除，覆盖五端口隔离、确认子集、写丢失、读回错误、活动槽和过流拒绝；未验证真实拔插、重枚举、xHC IRQ或设备类热插拔恢复，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO功能中断主机层阶段（2026-12-24）：新增CCCR.IENx function使能、INTx pending读取、CARD_INT主机信号和ACK测试，覆盖多function保留、inhibit、CCCR读写失败、sticky错误及全局IRQ清理；未验证真实SDIO功能设备中断或无线联网，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011接收行错误分类阶段（2026-12-24）：新增FE/PE/BE/OE分类快照、非消费查询、软件排空确认、错误消费/flush清除及正常字节续读测试，4份反向控制验证查询不消费、错误消费清除、排空检查软件字节环与flush清除；尚无termios输入策略、硬件按类确认、真实线缆误码/break或GIC153真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

xHCI主中断器阶段（2026-12-24）：新增IMAN.IE启停和IMAN.IP确认的寄存器模型，覆盖无pending拒绝、保留IE、读错误、写丢失及4份反向控制；尚无VL805/PCIe INTx/MSI、GIC路由、真实xHC IRQ或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCI INTx命令状态阶段（2026-12-24）：新增command快照绑定、INTx Disable启停、零写入已启用路径、精确写后读回、失败保持可恢复及多份反向控制；尚无桥级INTx路由、GIC接线或真机中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO中断恢复关闭阶段（2026-12-24）：新增CCCR与主机mask双重读回关闭、失败保留重试和已关闭幂等测试，3份反向控制验证提前释放、跳过CCCR读回和跳过mask检查均被拒绝；尚无真实功能设备中断或板级IRQ清理验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

SDIO板级中断路由关闭阶段（2026-12-24）：新增host关闭→共享路由注销组合测试，覆盖关闭失败不解绑、注销失败不重放硬件关闭、Pi 4B释放与自检清理路径及2份反向控制；尚无真实共享IRQ或SDIO功能中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011接收错误上层查询阶段（2026-12-24）：新增`PL011_UARTIOC_RX_ERRORS`字符设备、板级/管理器桥接、重复只读查询、错误锁存、`uart errors` shell输出和跳过ioctl反向控制；尚无termios行策略、硬件ECR清除或真实误码/break验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011 IGNBRK阶段（2026-12-24）：新增允许掩码取走错误、纯break忽略、组合错误保留、termios保存回读及板级/管理器接线测试和反向控制；尚无BRKINT信号、PARMRK、完整行规则、硬件ECR清除或真机break验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011 ISTRIP阶段（2026-12-24）：新增`ISTRIP` termios保存回读和正常字节最高位剥离测试，`INPCK`等未支持输入标志继续拒绝；尚无完整termios行规则或真机字节剥离验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PL011 CR/NL输入映射阶段（2026-12-24）：新增`ICRNL` CR→NL、`INLCR` NL→CR、`IGNCR`丢弃CR以及与`ISTRIP`组合的正常字节测试；尚无完整termios行规则、信号或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

BCM43455 SDIO Function 2中断阶段（2026-12-24）：新增CCCR Function 2与设备I_RI联合pending、精确W1C ACK、状态读回和3份反向控制；尚无真实SDIO core地址解析、worker唤醒或真机无线中断验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

PCI INTx会话阶段（2026-12-24）：新增显式GIC路由与设备INTx命令位的有序启动/停止、失败逆序回滚、recover重试和2份反向控制；尚无桥级INTx映射、VL805请求或真机投递验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
