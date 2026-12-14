# 测试说明

本目录包含 SinxOS 自有的树莓派 4B 主机测试和 QEMU 测试；构建和镜像工具见
[scripts/README.md](../scripts/README.md)。以下命令在仓库根目录运行。
脚本创建临时文件并在退出时清理，不需要也不应传入实体 SD 卡。
QEMU 测试通过不代表真机行为、实际电气连接或断电恢复已经验证。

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
构建脚本临时修改公共 `.config`，不要并发构建。

测试数据位于 `dtinfo/`：`fixture.dts` 是设备树样本，
`test_dt_access.c` 和 `test_raspi4b_memory.c` 由 `test_rpi4b_dtinfo.sh`
编译并运行。构建过程中获取的第三方 DTC 有自己的测试和相对路径依赖，
保留在其依赖树中，不属于本目录维护的 SinxOS 测试入口。

## 基础启动与设备树

```sh
./scripts/build_rpi4b_cli.sh
./scripts/build_rpi4b_cli.sh --qemu
./tests/test_rpi4b_dtinfo.sh
./tests/test_rpi4b_console_dtb.sh
./tests/test_rpi4b_reboot.sh
```

| 脚本 | 检查内容 |
| --- | --- |
| `test_rpi4b_dtinfo.sh` | 主机端 FDT 访问与内存布局测试；QEMU 中设备树解析、堆边界、错误输入和 `dtinfo` 输出与 `dtc` 的比较。需要真机及 QEMU 两种构建；实际 Pi DTB 不存在时跳过该文件的比较并提示。 |
| `test_rpi4b_console_dtb.sh` | UART 地址转换、串口交互、缺失或无效设备树等场景。 |
| `test_rpi4b_reboot.sh` | 无效看门狗配置的拒绝，以及 QEMU 重启后重新进入 shell。 |

日常 shell 功能也可通过 `./scripts/run_rpi4b_cli.sh --smoke` 检查；
这是运行工具的一个模式，不是单独的测试脚本。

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
| `test_rpi4b_timer.sh` | 定时器唤醒高优先级任务并抢占忙任务，检查耗时范围。 |
| `test_rpi4b_gpio.sh` | 模拟 GPIO 的输入、输出、资源发现与异常设备树。 |
| `test_rpi4b_emmc2.sh` | eMMC2 只读探测、模拟卡有无及资源异常，并核对临时镜像未被修改；不执行扇区读写。 |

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
| `test_rpi4b_sd_fat.sh` | 用镜像生成工具创建临时分区镜像，验证 FAT 挂载、MBR/BPB 错误、分区边界、写保护、系统区完整性及重启后持久性。 |

读写测试包含逻辑大小为 4 GiB 的临时稀疏镜像，并执行完整比较或哈希；
请确保临时目录具备足够空间和文件系统支持。测试写入只针对临时镜像，
不要将写入自检镜像用于真机或现有数据。

## 分区镜像 CLI 单元测试

```sh
python3 -m unittest discover -s tests -p test_rpi4b_sd_image.py -v
```

`test_rpi4b_sd_image.py` 检查自动和手动分区大小、FAT 格式与文件复制、
输入校验以及失败时不发布不完整镜像。使用临时目录，不修改实体卡。
脚本与测试中出现的路径和依赖详见
[镜像工具说明](../scripts/README.md#生成分区镜像)。
