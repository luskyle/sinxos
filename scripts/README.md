# 构建、运行与镜像工具

本目录存放 SinxOS 树莓派 4B 的主机端工具；测试脚本和运行方法见
[tests/README.md](../tests/README.md)。以下命令均从仓库根目录执行。
这些工具目前面向 Linux 主机，QEMU 构建和真机构建使用不同配置。

## 工具一览

| 工具 | 用途 |
| --- | --- |
| `build_rpi4b_cli.sh` | 构建树莓派 4B CLI 的内核 ELF 和裸内核镜像 |
| `run_rpi4b_cli.sh` | 在 QEMU 中交互启动 CLI，或使用 `--smoke` 验证基本交互 |
| `create_rpi4b_sd_image.py` | 将已有启动文件制作成包含系统区和数据区的 SD 卡整盘镜像 |

## 构建 CLI

依赖 CMake、Ninja 和 ARM64 裸机交叉编译工具
`aarch64-none-elf-gcc`、`aarch64-none-elf-g++`、
`aarch64-none-elf-objcopy`。首次构建时，libfdt 集成可能需要下载依赖。

```sh
./scripts/build_rpi4b_cli.sh          # 真机配置
./scripts/build_rpi4b_cli.sh --qemu   # QEMU 专用配置
```

默认输出分别位于 `_build/raspi4b-cli/` 和
`_build/raspi4b-qemu-cli/`；`sinxos-init` 是 ELF，
`sinxos-rpi4b.img` 是裸内核镜像，**不是**分好区的 SD 整盘镜像。
不同诊断配置使用带对应后缀的独立构建目录。脚本会临时替换仓库根目录的
`.config` 并在退出时恢复；不要并发执行多个构建脚本。

常用选项（完整列表可用 `--help` 查看）：

| 选项 | 说明 |
| --- | --- |
| `--qemu` | 启用 QEMU 专用配置；生成物不能用于真机 |
| `--timer-test` | 启用定时器及调度自检 |
| `--gpio-test` | 启用 GPIO 自检 |
| `--storage-test` | 启用 eMMC2 只读探测自检 |
| `--sd-readonly` | 启用实验性 SD 只读块设备 |
| `--sd-read-test` | 启用单独的 SD 读取自检，不可与写入配置组合 |
| `--sd-write` | 启用实验性整卡写入，只用于专用测试卡 |
| `--sd-fat` | 启用写入并限制在有效的 `SINXOSDATA` 第二分区，挂载 FAT |
| `--sd-write-test` | 启用破坏性写入自检，必须与 `--qemu` 使用，不可与 `--sd-fat` 组合 |
| `--clean` | 配置前清理本次选项对应的构建目录 |

真机写入、热插拔和断电恢复不能仅凭 QEMU 测试视为可靠，参见
[硬件指南](../docs/rpi4b-hardware.md)。

## 运行 QEMU

需要支持 `raspi4b` 机型的 `qemu-system-aarch64`：

```sh
./scripts/build_rpi4b_cli.sh --qemu
./scripts/run_rpi4b_cli.sh
./scripts/run_rpi4b_cli.sh --smoke
```

默认使用 `_build/raspi4b-qemu-cli/sinxos-init`；若
`_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb` 存在则自动加载。
可使用 `--kernel <ELF>`、`--dtb <文件>` 和 `--qemu <可执行文件>`
覆盖默认值，也可用环境变量 `QEMU_BIN` 指定 QEMU。
`--smoke` 自动发送命令并检查输出；`--timeout <秒>` 设置该模式的超时，
默认为 35 秒。交互模式需自行退出 QEMU。

## 生成分区镜像

依赖 Python 3、`dosfstools`（`mkfs.fat`、`fsck.fat`）和 `mtools`
（`mcopy`、`mmd`、`mtype`）。先准备包含适用于树莓派 4B 的固件、
DTB、`config.txt` 及内核等文件的启动目录：

```sh
./scripts/build_rpi4b_cli.sh --sd-fat
# 自行准备 boot-files/，并放入所需固件、配置、DTB 和构建出的内核。
./scripts/create_rpi4b_sd_image.py \
  --boot-dir boot-files --output sinxos-disk.img --size 256MiB
```

`--boot-dir` 指向完整启动文件目录；脚本原样复制文件，不负责取得固件
或验证配置能够启动。`--output` 必须是启动目录之外尚不存在的新文件，
不会直接分区或写入设备。`--size` 是整盘镜像总字节数，必须为 512
字节的倍数；接受 `B`、`KB`、`MB`、`GB`、`KiB`、`MiB`、`GiB`。

镜像使用 MBR 和两个 FAT32 分区：系统区卷标 `SINXOS`，数据区卷标
`SINXOSDATA`。默认系统区按文件大小加至少 32 MiB 或 25% 余量及目录开销估算，
最低 48 MiB；可用 `--boot-size 50MB` 指定大小，实际向上取整到 MiB，
且不能小于 48 MiB。第二分区使用剩余空间，至少 64 MiB。脚本检查格式并
校验复制的启动文件；FAT 不兼容名称、大小写冲突和符号链接会被拒绝。

**写卡工具将整盘镜像写入设备时会覆盖现有分区和数据。** 先备份并确认
设备身份和实际容量；镜像不能大于设备。数据区不会随更大的 SD 卡自动扩容。
镜像 CLI 的输出仍需真机启动验证；更多示例与限制见
[QEMU 和 SD 卡指南](../docs/rpi4b-qemu-cli.md)。
