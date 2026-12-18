# SinxOS shell

行编辑、历史、内建命令、解析和帮助在此库中；板级硬件代码放在BSP。
公共接口为 `sinxos/libs/shell.h` 的 `sinxos_shell_run`，IO回调负责字符读写、
提示符及可选reboot。输入上限128字节（含NUL），最多12个参数，不执行
截断命令；引号仅用于组合参数，不提供命令替换或脚本扩展。

IO可提供不超过16项、整个run期间驻留且不可变的commands表。每项填写唯一
ASCII名称、description/usage/details及handler；名称非空且不超过31字节，
不得含空白、引号、反斜线或覆盖内建名称。元数据不合法在读取任何输入前
拒绝。help列表、help COMMAND及COMMAND --help/-h都使用同一份元数据。
handler收到当前IO及解析后的参数，每个shell循环串行调用，返回值由handler
负责向用户说明；库不会把板级请求返回0解释成硬件验收通过。板级实现仍须
防止多个入口或回调重入，不能依赖shell代替驱动的资源归属和失败恢复。

Pi 4B的可选usbhid命令在BSP内提供，本库不依赖USB、PM或板级头文件。
默认IO没有扩展表。`bash tests/shell/run_input_tests.sh` 覆盖行编辑/历史和
实际循环/解析/元数据/分发/帮助，具体硬件命令另有input/USB组合模型。
代码沿用本树Apache-2.0许可；模型/QEMU不代表外设真机支持。
