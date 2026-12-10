# sinxos

## 内核启动流程

1. 架构与芯片早期初始化
2. 内存子系统初始化（内核堆/用户堆/页分配）
3. 任务与调度基础结构初始化
4. 文件系统核心初始化（inode、file lock、AIO、notify）
5. 中断/时钟/定时器/信号/消息队列
6. 网络与二进制加载器
7. 通用驱动初始化 + 板级 early 初始化
8. 系统 bringup：分页 worker、workqueue
9. 板级 late 初始化
10. 启动 init 线程/程序（用户态入口）
* 主启动入口在 [nx_start.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)，并在其中调用 bringup [nx_start.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)
* 内存初始化（kumm/kmm/pgalloc）在 [nx_start.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)
* fs 初始化在 [nx_start.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)，具体 fs 内容在 [fs_initialize.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)
* up_initialize 和 board_early_initialize 在 [nx_start.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)
* bringup 入口在 [nx_bringup.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)
* bringup 中先启动 pgworker/workqueue，再创建 init 线程在 [nx_bringup.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)
* board_late_initialize 与 init 入口启动在 [nx_bringup.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)

针对 kernel 与 libs 的“模块级规划”建议：

1. Kernel Core Phase
   目标：让调度、内存、IRQ、时钟这些“地基”先稳定
   模块：arch、mm、sched、irq、clock、timer、signal、mqueue、net、binfmt、drivers

2. Service Phase
   目标：把依赖内核地基的后台服务拉起
   模块：paging worker、hp/lp workqueue、可选 usrwork

3. Board/App Phase
   目标：做板级资源收敛并进入业务入口
   模块：board_late_initialize、CONFIG_INIT_ENTRYPOINT 或 CONFIG_INIT_FILEPATH

4. Libs 使用规则（你当前工程）

   * c：无强制 init，随链接可用（见 [CMakeLists.txt](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)）
   * fs：由内核阶段统一 fs_initialize，不建议应用重复初始化
   * mm：内核已有 mm 初始化链路；你自定义的 sinxos_mm_init 仅适合作为“独立运行/测试模式”初始化，不建议在完整 nx_start 之后再调一次（见 [sinxos-mm.c**:33**](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html) 与 [sinxos-init.c](vscode-file://vscode-app/usr/share/code/resources/app/out/vs/code/electron-browser/workbench/workbench.html)）

   ## 按板型自动出包

   仓库提供一键出包脚本：`./package_by_board.sh`

   功能：

   - 自动读取 `.config` 中的板型/架构信息（也支持手工指定板型）
   - 自动使用 CMake + Ninja 构建（可通过 `--skip-build` 跳过）
   - 一次生成可烧录产物：`elf`、`bin`、`hex`、`srec`
   - 自动输出 `SHA256SUMS` 和 `manifest.txt`

   示例：

   ```bash
   # 默认：自动构建并输出 bin/hex/srec
   ./package_by_board.sh
   
   # 指定板型名称与输出格式
   ./package_by_board.sh --board qemu-intel64 --formats bin,hex
   
   # 仅打包，不重新编译
   ./package_by_board.sh --skip-build
   ```

   输出目录：

   - `dist/<board>/<timestamp>/`

   例如：

   - `dist/x86_64-intel64/20260507-163956/`

   ## 使用打包 bin 启动 QEMU

    根目录提供启动脚本：`./run_qemu_from_package.sh`

    功能：

   - 自动读取 `.config` 推断板型（也支持 `--board` 手动指定）
   - 自动定位最新打包目录中的 `.bin`
   - 默认使用 `qemu-system-x86_64` + `-kernel <bin>` 启动
   - 支持切换为磁盘镜像加载模式 `--load-mode drive`

    示例：

   ```bash
   # 自动读取板型并启动最新打包 bin
   ./run_qemu_from_package.sh
   
   # 手工指定板型
   ./run_qemu_from_package.sh --board x86_64-intel64
   
   # 手工指定某个 bin 包并使用 tcg
   ./run_qemu_from_package.sh \
      --bin dist/x86_64-intel64/20260508-093921/sinxos-x86_64-intel64.bin \
      --accel tcg
   ```
