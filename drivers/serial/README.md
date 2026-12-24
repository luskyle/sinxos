# PL011 中断接收核心

`pl011_rx.c/.h` 为本项目 Apache-2.0 实现，从已配置的 PL011 读取字节，
不修改波特率、时钟、FIFO 配置、引脚或发送器。通过 `CONFIG_PL011_RX`
构建，BSP 必须独占控制器、验证 MMIO/IRQ 并在读队列时屏蔽对应并发。

`prepare` 拒绝其他已启用的 UART 中断源；`enable` / `disable` 只改变
RX/receive-timeout 掩码。每次 ISR 最多排空 256 字节，软件环有效容量
255 字节。坏字节被丢弃，错误和溢出通过 `pop` 上报一次，不消耗已排队
的正常字节；调用者用 IRQ 安全的通知回调唤醒读者，剩余数据由调用者
重新通知。通知失败时屏蔽接收中断，交调用者恢复。

主机测试 `bash tests/serial/run_tests.sh` 使用 ASAN/UBSAN，验证环回绕、
通知合并、空队列、错误字节、溢出、FIFO 卡住时的有界处理及通知失败。
Pi 4B 的 `--uart-irq-test` 在启用 IRQ 前启动 15 秒看门狗，接收主机
发送的 32 × 128 字节突发并逐字节比较，然后停止看门狗并进入 IRQ
接收的 shell。2026-12-17 真机输出
`UARTIRQTEST PASS bytes=4096 irq=256 error=0`，SD 校验值未变。

该验收只覆盖当前固件配置的 PL011 控制台 RX。发送仍为轮询，尚无通用
串口 termios、波特率切换、硬件流控、其他 UART 或多核验收。原 QEMU
实验路径继续保留，使用独立配置。

## BCM2835/BCM2711 AUX mini UART 轮询核心

`bcm2835_aux_uart.c/.h` 为本项目 Apache-2.0 实现，通过默认关闭的
`CONFIG_BCM2835_AUX_UART` 构建，要求调用者已经独占 AUX clock0、MMIO
窗口及 GPIO30..33 的 ALT5 路由。寄存器与 8N1 行为对照本地固定 Linux
6.6.0 参考树中的 `drivers/tty/serial/8250/8250_bcm2835aux.c` 和
`8250_port.c`（GPL-2.0）；本实现独立编写，未复制或链接上游源码。

初始化只读保存 IER/MCR/LCR/CNTL/BAUD，不改变控制器。配置只接受停止且
无故障的对象，要求实际 baud 与目标误差不超过 2%，写 IER=0、停用控制器、
设置 8N1/分频/关闭 MCR、启用 RX/TX，最后按需启用自动 RTS/CTS；任一步
写读回或屏障失败都会撤回原配置并保留故障。轮询读写共享单次绝对期限与
操作预算；TX 等待 THRE/TEMT，启用硬件流控时还等待 CTS，RX 只等待 DR，
不受 CTS 或残留接收错误位阻断。RX 遇到 OE/PE/FE/BI 拒绝并清零整段调用者
缓冲，故障会停止 RX/TX 并锁存至显式恢复。恢复或注销前核对外部寄存器
漂移，未恢复的故障不会因重新初始化被清除。显式恢复会重新建立可读回
的停止态：关闭 RX/TX 和中断，写回原 LCR/BAUD/MCR，但不重新启用原 IER/
CNTL；随后配置可在该状态重新开始，`restore` 才恢复完整原寄存器。

`tests/bluetooth/run_tests.sh` 以 ASAN/UBSAN 主机模型覆盖分频与误差边界、
配置写读回、轮询收发、RX 错误清整段、CTS 只约束 TX、RX 错误不阻断 TX、
超时/写失败停机、外部漂移、恢复/注销和 32 位故障注入；12 份错误源码均
编译成功并被断言拒绝。该核心不取得时钟或引脚、不操作 `BT_ON`，没有
DMA/IRQ、HCI、Bluetooth 协议或真机收发，不能据此记为 UART 或蓝牙完成。

## Pi 4B PL011 UART2..5 资源校验（2026-12-22）

默认关闭的 `CONFIG_RASPI4B_UART_RESOURCES` 位于
`bsp/arm64/raspi4b/src/raspi4b_uart_resources.c/.h`。它只校验启用状态的
UART2..5：`/soc/serial@7e201400/1600/1800/1a00`，每实例精确0x200窗口，
共享level-high GIC153（DTB SPI121+32），CPRMAN clock19与clock20及精确
`clock-names`顺序，PrimeCell ID `0x241011`，以及GPIO provider与ALT4 TX/RX
或TX/RX/CTS/RTS四针集合。引脚集合按pin号排序后校验，支持legacy与generic
pinctrl表示；缺省pull可为空，若提供则TX/RTS必须无pull、RX/CTS必须pull-up。

解析拒绝disabled/非活动节点、未知UART、错误MMIO/IRQ/clock/periphid/name、
DMA属性、三针/重复/错误引脚、未知方案及与其他活动节点的pinctrl/GPIO/MMIO
冲突；任何失败不发布资源、不修改DTB。它不注册控制台处理器，不取得clock、
IRQ、pin或GPIO，不访问MMIO，也不启用库存DTB中禁用的UART2..5。

`tests/serial/run_tests.sh`新增`test_uart_board.c`与最小/真实DTB夹具：覆盖
四实例、可选流控四针、反序输入排序、所有拓扑/属性/引脚/冲突故障与失败
输出不变；真实基础DTB四个UART仍因disabled拒绝。11份反向控制编译后被
断言拒绝；完整serial回归、Pi 4B配置隔离及真实BSP ARM64普通ELF/raw镜像/
强制一API ELF通过，强制ELF `nm -u`为空，普通镜像无未使用资源入口。
尚无实际clock provider、通用PL011寄存器/波特率/IRQ/TX会话、流控电气或
真机收发验收；全部20类硬件目标仍未完成。

## PL011 有界轮询收发核心（2026-12-22）

`pl011_uart.c/.h` 为项目自有 Apache-2.0 实现，通过默认关闭的
`CONFIG_PL011_UART` 构建，只接受单核 ARM64 flat 配置。它面向已经由 BSP
独占映射的 PL011，不解析 DTB、不取得 clock/IRQ/pin、不写其他控制器。

初始化只读保存 IBRD/FBRD/LCR_H/CR/IFLS/IMSC/DMACR/RSR，并要求控制器
停止、FIFO 与 BUSY 为空、接收错误清零、中断/DMA 关闭及保留位为零；读取
失败或非空状态不发布对象，初始化拒绝中断上下文。配置仅从已核对的停止态
计算并写回 8N1、FIFO enable、UARTEN/TXE/RXE 和可选自动 RTS/CTS，要求
整数分频得到的波特率与目标误差不超过 2%，每次写均回读。

轮询写等待 FIFO 空间，启用流控时同时等待 CTS，最后在同一绝对期限内等待
TXFE 且 BUSY=0；RX 拒绝 overrun/break/parity/framing，并在失败时清零整段
调用者缓冲。每个 FR 读取都核对绝对期限，期限已到即使 FIFO 恰好就绪也
返回超时；非就绪轮询另受 `timeout_us*2+1024` 预算限制，以约束冻结或倒退的
时间源。任何传输故障都关闭 UART、等待 BUSY 清零、经 FEN 边沿清空收发
FIFO 并锁存 FAULT，绝不重放数据。

stop 保留当前分频/LCR 并清空 FIFO；restore 只从健康停止态出发，先核对
外部寄存器漂移，再按 CR=0→清 FIFO→IMSC/DMACR/RSR→IBRD/FBRD→IFLS→
LCR→原 CR 的顺序恢复完整快照，最后核对 FIFO/BUSY 为空。recover 仅供
owner 修复原因后显式调用，会强制建立同一停止/清空状态再恢复原快照并清
FAULT，不重新启用收发；uninitialize 要求当前状态及 FIFO 已完整回到原值。

`bash tests/serial/run_tests.sh` 以独立 ASAN/UBSAN 寄存器、FIFO、流控和
时间模型覆盖分频舍入/16 位边界、初始化拒绝、配置与中断上下文、TX/RX/
flush、CTS 流控、绝对期限/冻结/倒退时源、四类 RX 错误、MMIO 和清理失败、
FIFO 清空、外部漂移、恢复顺序、FAULT 恢复与生命周期。14 份反向控制均
编译成功并被断言拒绝；完整 serial 回归与 Pi 4B 配置隔离通过。真实 BSP
ARM64 配置构建真实库、普通 ELF/raw 镜像和强制十 API ELF，强制 ELF
`nm -u` 为空，普通镜像不链接未使用的 PL011 入口。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-pl011-uart-20261222-arm64`，
反向控制位于同日前缀的 `sinxos-pl011-uart-20261222-reverse`。

该核心仍不取得 UART2..5 的 clock19/clock20、共享 IRQ153 或 GPIO 引脚，
也不提供 UART PWM/调制、DMA、TX/RX IRQ、termios 或 OS 字符设备；尚无
板级调用、实际 CTS/RTS 电气或真机收发验收，`hardware_verified=false`。

## Pi 4B UART2..5 总线与时钟组合（2026-12-22）

`bsp/arm64/raspi4b/src/raspi4b_uart_bus.c/.h` 通过默认关闭的
`CONFIG_RASPI4B_UART_BUS` 组合真实 DTB 资源、受限 pinctrl、PL011 轮询核心和
外部平台时钟契约。初始化顺序为资源/原引脚校验→平台取得 UARTCLK 与 APB
控制→PL011 只读停止快照→整组 ALT4 引脚租约/写入；此时不启动收发、IRQ 或
DMA。两针路线只允许无流控，四针 CTS/RTS 路线才允许启用自动流控。

configure/write/read/flush 前都核对完整引脚租约；核心或引脚故障锁存于总线，
健康的“仅核心故障”可由 `recover` 恢复原停止快照后继续使用同一租约。引脚
漂移或清理失败必须显式 `recover_close`：先恢复/注销 PL011，再恢复并释放
引脚，最后释放时钟平台；任一步失败均保留总线，不重放数据或提前放弃资源。

`raspi4b_uart_clock.c/.h` 通过 `CONFIG_RASPI4B_UART_CLOCK` 提供平台回调。
acquire 先用调用者声明的连续 APB 范围只读核对 clock20，再通过 CPRMAN
取得不限速于上限的固定振荡器 clock19 租约，返回实际 UARTCLK，随后复核
APB；失败则回滚已取得的 clock19 并保留可恢复状态。release 在恢复 clock19
前后复核 APB，释放失败保留 acquired/FAULT 供重试。APB 的连续范围仍由调用者
负责，单次观察不是持续保证。

`tests/serial/test_uart_bus.c` 与 `test_uart_clock.c` 覆盖组合顺序、两/四针和
pull、MMIO/引脚/平台故障、CTS 超时恢复、引脚漂移、各阶段关闭失败与重试，
以及 clock19 固定租约、clock20 前后观测、预存租约拒绝、回滚和释放故障。
14份板级总线/时钟反向控制均编译成功并被断言拒绝；完整 serial 回归、Pi 4B
配置隔离通过。真实 BSP ARM64 构建生成库、普通 ELF/raw 镜像和强制十一 API
ELF，普通镜像无总线/时钟入口，强制 ELF `nm -u` 为空。尚无全局板级实例化、
boot/OS 调用、共享 GIC153 中断消费、真实 CTS/RTS 接线或真机收发验收；
`hardware_verified=false`。

## Pi 4B UART2..5 共享 GIC153 分发（2026-12-22）

`bsp/arm64/raspi4b/src/raspi4b_uart_irq.c/.h` 通过默认关闭的
`CONFIG_RASPI4B_UART_IRQ` 独占一个 level-high GIC153 handler，为 UART2..5 提供
共享 pending/handle/quiesce 分派。initialize 只校验 DTB 中启用的 UART 与
冲突，不访问 MMIO、安装 handler 或使能中断；DTB disabled 的实例不进入
可注册掩码。

首次 attach 安装唯一独占 GIC153 handler，之后各 UART 仅登记回调，GIC 保持
屏蔽直到显式 enable。enable 前所有已启用 UART 必须至少登记并由 owner 保证
中断源已配置，避免未覆盖源持续拉高共享 level IRQ。ISR 按 UART2..5 顺序只读
pending；pending 或 handle 失败会屏蔽 GIC153、锁存故障和 last_error。

detach 先屏蔽 GIC，调用槽位 quiesce 并再次确认 pending 为零，才解除槽位；
仍有其它槽位时恢复之前的 GIC 使能状态，摘除最后一个槽位时解除独占 handler。
close 要求无活动槽位且健康；recover_close 在 owner 修复后屏蔽 GIC、逐个
quiesce/核验所有剩余源并重试解除 handler，不重新使能或重放服务回调。

`test_uart_irq.c` 覆盖 DTB 子集/disabled、独占 attach 失败、未覆盖 UART 拒绝
enable、多源顺序分派、pending/handle 故障屏蔽、静默失败/未清 pending、最后
handler 解除失败、close/recover_close 和中断上下文。8 份反向控制均编译成功
并被断言拒绝；完整 serial 回归及配置隔离通过。真实 BSP ARM64 构建生成库、
普通 ELF/raw 镜像及强制七 API ELF，强制 ELF `nm -u` 为空，普通镜像无入口。
该分发器本身不读取 PL011 MMIO、不创建 RX 队列、不改变 IMSC、不接板级对象
或 boot，也没有真实 GIC 中断/串口验收；`hardware_verified=false`。

## Pi 4B UART2..5 板级 provider（2026-12-22）

板级 provider `CONFIG_RASPI4B_UART_BOARD` 仍默认关闭，进一步把当前 FDT、已
初始化全局 CPRMAN、受限可写 pinctrl、直接 0x200 MMIO、ARM Generic Timer、
`up_udelay(1)` 和 UARTCLK/APB 适配器绑定为 resident UART 对象。initialize
先校验实例 2..5 与 provider，再读取原引脚、初始化 clock19/20 平台、让总线
完成时钟取得/PL011 快照/pin 租约；不执行传输、boot 调用或节点注册。

板级 configure/write/read/flush/stop/restore 委托总线并维护 board fault/last_error；
仅核心故障可在线 recover，时钟或引脚不确定时必须 recover_close。成功 close
清空对象，失败保留 provider 以便修复后重试。status 只读内存快照，报告实例、
时钟上限/取得值、APB观测、波特率、活动/取得/健康和最后错误。

`test_uart_board_device.c` 验证真实 resource/bus/clock/pl011 组合与注入的
全局 provider/MMIO 模型：初始化顺序、provider与映射拒绝、clock19部分取得
回滚、pin apply失败、configure/收发/status、中断上下文、CTS超时后的核心
recover、pin漂移、clock释放失败和`initialize_board`。7份反向控制均编译成功
并被断言拒绝，完整serial回归及配置隔离通过；真实BSP ARM64编译真实库、
普通ELF/raw镜像及强制十二板级API ELF，强制ELF `nm -u`为空、普通镜像无
板级入口。该对象仍不会自动启动或占用共享GIC153，也没有OS节点、termios、
真实接线电气或真机收发证据；`hardware_verified=false`。

## Pi 4B UART2..5 共享 RX IRQ 适配（2026-12-22）

默认关闭的`CONFIG_RASPI4B_UART_RX_IRQ`把已配置板级PL011、`PL011_RX`有界
接收环和共享GIC153分发器接起来。initialize只绑定对象、不访问寄存器；start
要求板级PL011已配置且活动，随后准备255字节软件环、清RTIM、安装pending/
handle/quiesce回调、核对IMSC精确为RX/RT两位并启用共享GIC。共享线已启用时，
dispatcher在新UART注册期间短暂屏蔽并在成功后恢复，支持第二路热挂接。

pending只接受分配的RX/RT状态位；handle排空最多256字节并把坏字节/溢出报告
给读者；quiesce要求IMSC全部清零、写ICR清RTIM并再次确认MIS为零。stop摘除
该UART槽位并在仍有其它槽位时恢复之前的GIC使能。读接口从ISR环取数，共享
单绝对期限和轮询预算，超时/错误清零整段调用者缓冲；通知回调保持IRQ安全，
阻塞唤醒由后续OS层承担。

`test_uart_rx_irq.c`验证两UART热挂接/分派、255字节环、通知、坏字节/溢出、
通知失败屏蔽、部分取得回滚、IMSC额外位与静默失败、RTIM清理、绝对期限/
冻结/倒退时源、整段清缓冲及owner先恢复后释放receiver。9份RX IRQ和1份
热挂接GIC恢复反向控制均编译成功并被断言拒绝；完整serial回归及Pi 4B配置
隔离通过。真实BSP ARM64构建生成库、普通ELF/raw镜像及强制六RX API ELF，
强制ELF `nm -u`为空，普通镜像无入口。仍无自动boot/OS唤醒/termios/真实
GIC153中断或串口对端验收；`hardware_verified=false`。

## PL011 独占 UART 字符设备上层（2026-12-22）

`pl011_uart_dev.c/.h` 通过默认关闭的`CONFIG_PL011_UART_DEV`提供可复用0666
独占字符设备。register校验`/dev/...`路径和完整lower回调并初始化互斥锁；
open只允许只读/只写/读写且拒绝TRUNC/APPEND，只允许一个open。lower完全由
调用者拥有，设备层不自动配置、不注册boot节点。

`PL011_UARTIOC_SET_CONFIG`要求非零baud、1..1,000,000us timeout、flow 0/1
及零reserved。已有会话先restore，再configure；`GET_CONFIG`只发布成功配置，
`STATUS`只读内存快照，`RESTORE`执行健康restore或故障recover，`FLUSH`显式
调用lower flush。raw read/write上限4096字节，seek固定ESPIPE。

写、flush、配置和恢复错误锁存FAULT并拒绝后续数据直到显式RESTORE或close
重试成功；读错误始终清零整段调用者缓冲，但只有lower返回`-EUCLEAN`才锁存
硬件故障，超时/帧错误/溢出仍可重试。unregister要求无open/配置/故障；注册、
注销、互斥锁或解锁失败均不发布假成功，正返回统一转为`-EIO`。

`RASPI4B_UART_CLI`默认关闭，注册`uart
status|open|config|write|read|flush|break|rts|modem|close|recover`。
`open`只选择已注册的`/dev/ttyS2..5`；`config`通过termios设置5..8位、校验、
停止位、流控和有界超时，数据操作每次最多128字节，break为1..400ms。
modem/RTS使用现有TIOCM路径，失败不重放，启动时不配置或打开任何端口。

`test_pl011_uart_dev.c`覆盖注册/路径/回调/复用拒绝、独占open、配置与状态、
读写/flush、长度/别名/回绕/位置边界、读超时/行错误可重试与硬件故障锁存、
写/flush/恢复/注册/注销/锁故障以及中断上下文。11份反向控制均编译成功并被
断言拒绝；完整serial回归及Pi 4B配置隔离通过。真实BSP ARM64构建生成库、
普通ELF/raw镜像及强制两设备API ELF，强制ELF `nm -u`为空，普通镜像无入口。
仍无板级lower适配、自动boot节点、termios、阻塞唤醒/poll/输入编辑、DMA或
TX IRQ，也无真机节点读写验收；`hardware_verified=false`。

## UART2..5共享 UARTCLK 租约（2026-12-22）

UART2..5在Pi 4B上共用CPRMAN clock19。`raspi4b_uart_clock`现由单消费者改为
共享适配器：`acquired_mask`按UART2..5位记录消费者，首个acquire取得唯一固定
振荡器clock19租约并保存实际频率，后续acquire复用同一租约但仍执行APB前后
观测。release接收具体resources，只移除对应位；仍有其它消费者时保留clock19，
最后一个消费者释放时才恢复CPRMAN并再次核对clock20。

首消费者取得失败或APB复核失败时保留可重试状态；最后释放后的APB失败以
reconcile UART保留FAULT，重试只完成范围核对，不再次恢复时钟。板级
`raspi4b_uart_board`可在config中注入同一shared_clock并持有其指针，继续
使用自己的bus/resources/status；未注入时维持嵌入式单实例适配器。

`test_uart_clock.c`新增双UART引用计数、重复取得拒绝、首个释放保留租约、最后
释放、附加消费者APB失败和释放后核对恢复；`test_uart_board_device.c`验证共享
指针注入、状态与最后释放。10份共享时钟反向控制均编译成功并被断言拒绝；
完整serial回归及Pi 4B配置隔离通过。真实BSP ARM64构建生成库、普通ELF/raw
镜像及强制十三板级/时钟API ELF，普通镜像无入口、强制ELF `nm -u`为空。
尚无真正多板并发运行/并发锁竞争、共享GIC故障后的多实例恢复、自动boot或
真机时钟/串口验收；`hardware_verified=false`。

## Pi 4B UART2..5 多实例管理组合（2026-12-22）

默认关闭的`CONFIG_RASPI4B_UART_MANAGER`把一个共享CPRMAN clock19/20适配器、
一个共享GIC153 owner、四个独立board/RX槽和`/dev/ttyS2..5`字符设备组合成
单一生命周期对象。initialize依次建立clock、GIC、每个FDT已启用UART的board、
直接核对`IMSC==0`、记录静默源覆盖并建立RX receiver，最后才注册字符节点；
不执行传输，也不创建自动boot实例。部分初始化失败会逆序回收已取得对象；
回收本身失败时保留对象并进入FAULT，供`recover_close`继续处理。

每槽的configure先停止旧RX，再配置board并启动RX；启动失败会恢复board，
清理也失败则返回`-EUCLEAN`保留故障。write/flush委托board，read只从RX环
取数，restore先停RX再恢复board。只有该实例board故障时可局部recover；
共享clock/IRQ故障或RX故障会重建整个下层并保留已注册节点，所有现有流标记
FAULT，不重放数据，文件关闭时再由各流完成上层恢复。

正常close在修改前检查open、configured、fault和RX started，随后先注销节点，
再按GIC→RX→board逆序回收。`recover_close`接受lower或upper故障但要求没有
open文件，并先整体检查所有实例，避免部分注销。GIC新增
`raspi4b_uart_irq_cover_quiet`，由管理器在确认`IMSC==0`后记录覆盖；设备层
新增`pl011_uart_dev_recover_close`，只移除节点，不调用lower或重放数据。

`test_uart_manager.c`验证共享对象、部分可用UART、逐实例IMSC/覆盖/注册顺序、
configure回滚、read/write/flush/restore、通知接线、局部与整组recover、
已打开流故障隔离、normal/recover close、清理失败重试、注册失败回收和中断
上下文。22份管理器/静默覆盖/设备恢复反向控制均编译成功并被断言拒绝；完整
serial回归、Pi 4B配置隔离与UART QEMU回归通过。真实BSP ARM64启用完整管理
栈后生成库、普通ELF/raw镜像及强制六管理器API ELF，普通镜像无管理入口、
强制ELF `nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-20261222-reverse`。
仍无自动boot、termios、阻塞唤醒/poll/行规则、TX IRQ/DMA、UART PWM或调制，
真实DTB也未获准启用UART2..5；没有真实GIC153、CTS/RTS电气或UART2..5串口
对端验收，`hardware_verified=false`。

## Pi 4B UART2..5 启动注册（2026-12-22）

默认关闭的`CONFIG_RASPI4B_UART_MANAGER_BOOT`在late init完成固件和CPRMAN
初始化后调用唯一的板级UART管理器，使用48 MHz UART上限及250..500 MHz APB
连续范围。所有FDT已启用UART仍须通过`IMSC==0`、静默覆盖和RX建立，之后才注册
原始独占`/dev/ttyS2..5`；boot入口不配置波特率、不发送或接收数据、不打开
文件，也不提供termios或阻塞唤醒。通知钩子只接受本boot owner，供RX环空转
就绪时安全返回。

`raspi4b_uart_manager_boot_start`拒绝重复启动；初始化留下已保留部分状态时
自动调用`recover_close`，清理成功返回原初始化错误，清理失败返回`-EUCLEAN`
并保留对象。`boot_recover_close`允许显式重试，`boot_close`委托完整preflight
关闭，`boot_status`返回管理器状态。`test_uart_manager_boot.c`覆盖参数、重复
启动、干净/保留失败、清理成功/失败重试、通知身份、状态和关闭预检传播；
7份boot反向控制均编译成功并被断言拒绝。真实BSP ARM64启用boot配置后，普通
ELF包含实际board init调用链，强制四boot API ELF无未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-boot-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-manager-boot-20261222-reverse`。
默认配置仍不启用；实际DTB的UART2..5仍disabled，无真实节点、GIC153或串口
对端验收，`hardware_verified=false`。

## PL011 独占设备 poll 就绪通知（2026-12-22）

`pl011_uart_dev`的`poll`回调在已配置且open的独占会话上报告就绪：读写模式
报告`POLLOUT`，读或读写模式通过lower只读`ready`查询报告`POLLIN`。未配置
或已FAULT立即报告`POLLERR`；lower查询失败会锁存设备FAULT并报告错误。每个
独占设备只接受一个poll waiter，重复setup、仍有waiter时close/unregister或
错误teardown均不破坏现有状态。

新增的`pl011_uart_dev_signal`只检查对象、注册位和当前waiter，在IRQ中调用
`poll_notify`发送`POLLIN`或`POLLERR`，不获取互斥锁、不调用lower、不改变
设备状态。管理器RX通知先调用配置的用户钩子，再把钩子失败映射为`POLLERR`、
成功映射为`POLLIN`；管理器就绪查询拒绝共享/board/RX故障和未启动RX，健康时
只读PL011_RX软件环。写、flush、恢复、配置和`-EUCLEAN`读错误锁存FAULT时也
主动唤醒已安装waiter。

设备模型验证配置前/后、数据就绪、读写权限筛选、立即与IRQ通知、等待中close
拒绝、错误通知、lower就绪失败锁存、一次teardown及回调必填；管理器验证RX
状态与故障传播。10份poll/ready反向控制编译后被断言拒绝；完整serial、video
回归和真实BSP ARM64完整UART栈构建通过，普通ELF包含`interface_poll`、
`pl011_uart_dev_signal`和`poll_notify`，强制ELF `nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-poll-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-poll-20261222-reverse`。
仍无termios、阻塞read/write唤醒、行规则、TX IRQ/DMA、UART PWM/调制或真机
节点poll/收发验收，`hardware_verified=false`。

## PL011 独占设备有界阻塞读（2026-12-22）

`pl011_uart_dev`注册时为每个独占设备初始化read等待信号量。read已配置后先用
lower只读ready查询：有数据时进入原有完整请求读取；空读时在`O_NONBLOCK`下
立即返回`-EAGAIN`，否则发布waiter、释放设备互斥锁并按configured timeout执行
相对期限`nxsem_tickwait`。RX通知可提交最多一个待消费唤醒；唤醒后重新核对
configured、fault和ready，再决定读取、继续按剩余期限等待或返回。

若ready报告lower故障，上层锁存FAULT并返回`-EUCLEAN`；超时、信号中断和空
非阻塞读均清零整段调用者缓冲并保持可重试。仍有阻塞waiter时normal close、
unregister和recover_close拒绝拆除；register的信号量初始化失败会清理互斥锁
且不发布节点。`pl011_uart_dev_signal`现返回错误：轮询仍先通知，等待者只在
当前计数为零时提交一个token；管理器把唤醒提交失败传回RX IRQ owner以保留
故障和恢复路径。

设备与管理器测试覆盖初值ready、空非阻塞、释放锁等待、单token唤醒、配置期限
超时、信号中断、ready故障、等待中关闭、信号量初始化失败、缓冲清零和通知
错误传播。12份阻塞读反向控制均编译成功并被断言拒绝；完整serial回归及真实
BSP ARM64完整UART栈构建通过，普通ELF包含`wait_readable`与
`nxsem_tickwait`，强制ELF `nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-20261222-reverse`。
本次只覆盖空读到有数据的有界阻塞；非空`O_NONBLOCK`仍沿用lower完整请求读取，
尚无termios/VMIN/VTIME、部分raw读、行规则、阻塞写、TX IRQ/DMA、UART PWM/
调制或真机节点验收，`hardware_verified=false`。

## PL011 原始模式 termios 与 RX flush（2026-12-22）

`pl011_uart_dev`现支持标准`TCGETS`、`TCSETS`、`TCSETSW`、`TCSETSF`、`TCFLSH`
和`TCDRN`。设备注册时的termios默认值为115200、8N1、CREAD|CLOCAL、
VMIN=1、VTIME=0且无流控；open仅取得独占权，不因此触碰硬件。显式termios
设置沿用现有恢复后配置路径，保留当前timeout，首次设置使用1,000,000us。
`TCGETS`返回默认或最后一次成功设置；FAULT时返回`-EUCLEAN`。

termios仅接受可如实执行的原始配置：iflag/oflag/lflag必须为零，字符大小只
允许CS8，要求CREAD|CLOCAL并拒绝CSTOPB/PARENB/PARODD，速率必须非零且可放入
uint32，CRTSCTS只能同时设置或同时清除，VMIN必须为1且VTIME为0。HUPCL可保留；
close总会恢复原硬件状态。已支持的数值速率映射到对应Bxxx，其他数值映射为
BOTHER并保存实际c_speed。`TCSETSW`先flush输出，`TCSETSF`先discard RX再
flush输出；`TCFLSH`的TCIFLUSH/TCOFLUSH/TCIOFLUSH和`TCDRN`分别调用对应lower
操作。配置、flush或discard失败会锁存FAULT，直到显式RESTORE或成功重配恢复。

`PL011_RX`新增有界`pl011_rx_flush`：在临界区内清除RX/RT状态，最多排空一个
256字节FIFO预算并清除硬件错误；只有FIFO确实为空时才清空软件环和错误锁存，
失败保留软件环。板级RX wrapper拒绝中断上下文、未启动、RX或IRQ故障，并把排空失败
锁存为本实例FAULT；管理器discard桥接该恢复语义。设备模型的非法格式、指针/
重叠、默认值、TCSETSW/F、BOTHER、TCFLSH/TCDRN、故障锁存和恢复均通过断言。

本轮15份反向控制均编译成功并被断言拒绝；完整serial回归及真实BSP ARM64完整
UART栈构建通过，普通ELF包含实际ioctl/flush路径，强制ELF链接
`tcgetattr`/`tcsetattr`/`tcdrain`/`tcflush`且`nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-termios-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-termios-20261222-reverse`。
 当时仍无可变VMIN/VTIME、行规则/信号/回显、5..7位/校验/停止位、独立输入输出
 速率、软件流控、阻塞写、TX IRQ/DMA、UART PWM/调制或真机termios/收发验收；
 这些限制中的可变VMIN/VTIME和部分读取已在下一节补齐。

## PL011 原始模式部分读取与 VMIN/VTIME（2026-12-22）

`pl011_uart_dev`的raw read改为按单字节lower读取和可用字节数返回，不再要求一次
填满调用者请求。VMIN>0时至少等待到`min(VMIN,length)`字节，达到阈值后只继续
读取当前已就绪字节；VMIN=0且VTIME=0立即返回现有字节（无数据返回0），VMIN=0
且VTIME>0等待首字节并最多到VTIME deciseconds；VMIN>0且VTIME>0在首字节后
以每个新字节重置字节间定时器。`O_NONBLOCK`立即返回当前可用字节，无数据才
返回`-EAGAIN`。

configured timeout继续作为外层安全上限，限制VMIN>0/VTIME=0或首字节尚未到达
时无限占用任务。无字节且外层超时为`-ETIMEDOUT`；已读到字节后遇到字节间超时、
外层超时或`EINTR`会返回部分计数，不丢弃已复制数据。lower硬件故障仍锁存FAULT
并返回`-EUCLEAN`；lower行错误或失败按设备负错误契约清零整段缓冲。
`record_termios`保留VMIN/VTIME，`TCGETS`返回新的字节计数设置。

模型验证短读、自动耗尽ready计数、VMIN阈值后继续等待、VMIN=0/VTIME=0立即
返回、VMIN=0/VTIME>0计时、VMIN>0/VTIME>0字节间超时、外层安全超时、
`O_NONBLOCK`部分返回、EINTR部分返回、VMIN>length、待消费时间值及配置回读。
10份反向控制均编译成功并被断言拒绝；完整serial回归与真实BSP ARM64构建通过，
普通ELF包含实际`read_raw_locked`/定时器路径，强制ELF `nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-raw-read-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-raw-read-20261222-reverse`。
仍无行规则/信号/回显、5..7位/校验/停止位、独立速率、软件流控、阻塞写、
TX IRQ/DMA、UART PWM/调制或真机termios/收发验收，`hardware_verified=false`。

## PL011 有界阻塞写与 TX 就绪（2026-12-22）

PL011核心新增`pl011_uart_tx_ready`和`pl011_uart_write_byte`：前者在核对全寄存器
漂移后只读FR，返回FIFO有空间且满足可选CTS为1、背压为0、故障为负；后者只
消费一个获准字节并返回，不等待TXFE/BUSY，背压返回`-EAGAIN`且不锁存FAULT。
原有完整polling write继续提供全量提交并等待flush的语义。UART总线与板级包装
在每次查询/写字节前检查pin租约并传播core fault；管理器将board/TX就绪和单字节
写桥接到字符设备。

独占设备不再用一次完整lower write阻塞调用者，而逐字节查询TX就绪：可写时
调用单字节入口；暂时不可写时，`O_NONBLOCK`立即返回已写计数或`-EAGAIN`，阻塞
模式释放设备互斥锁并在`write_wait`上执行1-tick睡眠重试，使用配置timeout作为
绝对上限并保留轮询预算。当前没有TX IRQ/事件源，因此这是有界的sleep-retry，
不宣称中断驱动发送。成功返回表示所有请求字节已进入FIFO；`TCDRN`/flush继续
负责等待实际发送完成。

超时或`EINTR`前已写入的字节通过正计数返回；字节写入或就绪查询的硬件错误
锁存FAULT，若此前已有字节则先返回该部分计数。存在write waiter时close、
unregister、recover_close和配置类ioctl拒绝拆除/重配。`poll`的POLLOUT现通过
TX就绪查询而非无条件报告，但尚无TX IRQ唤醒，等待者需依赖poll timeout重新
查询。

模型验证FIFO满、CTS背压、pin租约、无阻塞短写、释放锁睡眠、唤醒续写、超时
零写、超时部分返回、背压poll、等待中关闭/ioctl拒绝和管理器故障传播；13份
反向控制均编译成功并被断言拒绝。完整serial/video回归与真实BSP ARM64构建
通过，普通ELF包含`write_raw_locked`、TX就绪及总线/板级单字节路径，强制ELF
`nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-write-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-blocking-write-20261222-reverse`。
仍无TX IRQ/事件唤醒、DMA、行规则/信号/回显、校验/停止位、软件流控、UART PWM/
调制或真机termios/收发验收，`hardware_verified=false`。

## PL011 TX IRQ 事件唤醒（2026-12-22）

PL011_RX底层新增只切换TXIM的`pl011_rx_tx_mask`，保持RX/RT位不变。
`raspi4b_uart_rx`把共享GIC153 handler扩展为RX/RT和按需TXIM的复合入口：
`tx_arm`仅在FIFO满时置`tx_waiting`并启用TXIM，返回1表示已等待FIFO空间；
FIFO未满（包括CTS阻塞）返回0，由上层继续有界重试。共享MIS若出现未授权的TX
位按故障处理。TX事件先关闭TXIM、清`tx_waiting`再调用注册的IRQ安全通知；
quiesce/detach/recover_close同时清除RX/RT与TXIM，确认IMSC为零。

管理器在配置RX时同时绑定TX通知；块设备`write_wait`先复核pin与TX就绪，再
调用RX层arm，`write_cancel`幂等disarm。设备新增`pl011_uart_dev_tx_signal`，
对poll waiter报告POLLOUT，并对阻塞writer提交单个`write_wait` token。
FIFO满的阻塞写现在使用事件唤醒并等待剩余期限；CTS阻塞或无法形成TXIM事件
的状态仍使用1-tick有界睡眠重试。事件返回后先cancel再重查TX/CTS，避免中断
风暴或错误重装。

核心、RX/共享IRQ、管理器和设备测试覆盖TXIM位保留、FIFO满准入、未满不arming、
TX通知、TXIM自动关闭、静默清理、pin就绪复核、TX事件唤醒、armed超时取消、
POLLOUT信号及通知失败传播。14份反向控制均编译成功并被断言拒绝；完整
serial/video回归和真实BSP ARM64栈构建通过，普通ELF包含TX mask/arm/handler/
信号路径，强制ELF无未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-tx-irq-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-tx-irq-20261222-reverse`。
尚未在真实GIC153/PL011 FIFO上验收TX中断，CTS低仍无modem-status事件；DMA、
行规则/信号/回显、校验/停止位、软件流控、UART PWM/调制等仍未完成，
`hardware_verified=false`。

## PL011 CTS modem-status 事件唤醒（2026-12-22）

PL011_RX底层新增`pl011_rx_cts_mask`，只切换`CTSMIM`并保持RX/TX/RT位。
共享GIC153 handler的唤醒掩码扩展为TXIM|CTSMIM；只有`tx_waiting`为真时
接纳任一源，未授权位仍按故障处理。事件进入后同时关闭TXIM/CTSMIM，向ICR写
唤醒掩码，确认MIS没有残留TX/CTS位，再清除等待状态并调用IRQ安全TX通知。
quiesce/detach/recover_close同时关闭RX/RT、TXIM、CTSMIM并确认IMSC为零。

manager层arm时先核对pin/TX就绪：FIFO满优先arm TXIM；若FIFO可容纳但启用流控
且FR.CTS为低，则先清旧CTSMIC状态并arm CTSMIM；其他不可形成事件的背压或
流控关闭时返回0，上层继续1-tick有界重试。cancel同时清除两种掩码，部分失败
保留FAULT供owner恢复。设备无需区分来源：任一armed返回1都唤醒write_wait，
随后重新读取FR/TXFF/CTS并决定写入、重新arm或超时。

模型验证CTSMIM位保留、旧CTS状态清除、FIFO满优先、流控关闭不arm CTS、
CTS事件唤醒与自动关掩码、立即cancel清理和中断上下文拒绝；7份反向控制均
编译成功并被断言拒绝。完整serial/video回归和真实BSP ARM64栈构建通过，普通
ELF包含CTS mask/arm/handler路径，强制ELF无未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cts-irq-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cts-irq-20261222-reverse`。
尚无真实CTS/RTS接线电气或GIC153模数状态中断验收；DMA、行规则/信号/回显、
校验/停止位、软件流控、UART PWM/调制等仍未完成，`hardware_verified=false`。

## PL011 帧格式与 termios 映射（2026-12-22）

PL011核心新增`pl011_uart_configure_format`及显式格式结构：数据位5..8、校验
开关、偶/奇、附加奇偶（stick）和1/2停止位，分别映射到LCR的WLEN/PEN/EPS/
SPS/STP2并保留FEN。校验关闭时拒绝odd/stick组合；非法宽度不写寄存器。原
`pl011_uart_configure`保留为固定8N1包装。总线、板级和管理器增加对应格式配置
入口并继续执行pin租约、恢复和故障保留；自定义SET_CONFIG仍固定8N1。

设备termios现接受CS5/CS6/CS7/CS8、PARENB、PARODD与CSTOPB，并继续要求
CREAD|CLOCAL、零iflag/oflag/lflag、对称CRTSCTS或零流控；PARODD未带PARENB
会被拒绝。`TCSETS/W/F`解析格式后调用lower格式入口，保存termios时保留帧格式，
`TCGETS`可完整回读。stick parity只在核心API暴露，当前SinxOS termios没有
CMSPAR接口；无校验/奇偶校验与1/2停止位的收发错误仍由PL011 RX error位报告。

核心模型验证5N1、6E1、7O2和8E2+stick的精确LCR、非法宽度/无校验odd/stick
拒绝和恢复；设备验证CS5/CS7、奇偶、2stop、TCGETS回读、非法独立PARODD及
自定义SET_CONFIG重置8N1。10份反向控制均编译成功并被断言拒绝；完整serial/
video回归和真实BSP ARM64栈构建通过，普通ELF包含格式配置/termios解析路径，
强制ELF无未解析符号。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-framing-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-framing-20261222-reverse`。
尚无真机线缆/对端帧格式、break、CMSPAR termios、软件流控或输入错误策略验收；
DMA、canonical/行规则、UART PWM/调制等仍未完成，`hardware_verified=false`。

## PL011 break 发送与恢复（2026-12-22）

PL011核心新增`pl011_uart_set_break`，在当前LCR帧格式上设置或清除`LCR.BRK`，
每次操作先核对寄存器漂移并写后读回。break期间`tx_ready`报告0、单字节写
`-EAGAIN`、完整write/flush返回`-EBUSY`且不锁存FAULT；stop、restore、recover和
传输失败路径均先清除BRK再停控制器，失败保留FAULT供显式恢复。总线、板级和
管理器增加break入口并继续执行pin核对与故障传播。

字符设备支持`TIOCSBRK`/`TIOCCBRK`立即开关，以及`TCSBRK`/`TCSBRKP`定时break：
0映射400ms，正值按ms解释并限制不超过60s；先drain输出，再开启break、释放
设备互斥锁等待剩余ticks，期间通过write_waiter阻止close/重配，完成后必须关闭
break。超时被视为正常结束，信号中断在关闭break后再返回错误，关闭break失败
或任何硬件错误锁存FAULT。TIOCSBRK在未配置设备上返回EAGAIN，TIOCCBRK幂等返回0。

核心验证BRK读写、break期间的TX/flush拒绝、幂等开关、stop自动清BRK、MMIO
失败恢复与中断上下文；设备/管理器验证未配置拒绝、默认/正值定时tick、最大
时长、锁释放、waiter保护、立即开关、flush返回忙碌不锁存和错误恢复。11份
反向控制均编译成功并被断言拒绝；完整serial/video回归与真实BSP ARM64构建
通过，普通ELF含break路径，强制ELF链接`tcsendbreak`且`nm -u`为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-break-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-break-20261222-reverse`。
尚无真实线缆/对端break时长或接收端验收；远端break仍按PL011错误位报告为行错误，
IGNBRK/BRKINT等输入策略尚未实现；DMA、软件流控、canonical行规则、UART PWM/
调制等仍未完成，`hardware_verified=false`。

## PL011 modem 状态与手动 RTS（2026-12-22）

PL011核心新增`pl011_uart_modem_status`与`pl011_uart_set_rts`。查询先核对
完整配置快照，再从`FR.CTS`读取真实输入；手动模式下从已核对的`UARTCR.RTS`
报告输出状态，自动`RTSEn`接管时返回`rts_known=false`且不把缓存位当作真实
输出。手动RTS只写入`UARTCR.RTS`（bit 11；寄存器1对应拉低有效的nUART RTS），
先核对漂移、写后读回并更新当前快照；自动硬件流控运行时拒绝改写并返回
`-EBUSY`。读故障和写/读回故障执行停机清FIFO并锁存FAULT，漂移锁存FAULT
等待显式恢复，不重放传输。此接口不主张Pi 4B四针UART不存在的DTR/DSR/
DCD/RI信号。

总线只在DTB选出的四针TX/RX/CTS/RTS路线上提供modem状态与手动RTS，并在每
次操作前复核pin租约；两针路线对查询和写入都返回`-ENOTSUP`，避免把不存在
的CTS/RTS误报为低电平。板级与管理器桥接执行相同的故障传播，正返回归一为
`-EIO`。字符设备`TIOCMGET`只报告CTS与已知的手动RTS，自动流控时隐藏RTS；
`TIOCMSET`/`TIOCMBIC`/`TIOCMBIS`只接受`TIOCM_RTS`，其他位返回`-ENOTSUP`。
未配置返回`-EAGAIN`，设备FAULT返回`-EUCLEAN`；缺回调、`-ENOTSUP`和
`-EBUSY`不锁存设备故障，其余下层错误锁存FAULT。BIC/BIS空请求不调用下层。

核心/总线/板级/设备与管理器模型覆盖CTS高低、自动流控隐藏RTS、手动RTS
置位/清除/幂等、寄存器漂移、pin租约、读/写/读回/清理失败、两针拒绝、
非法modem位、参数回绕/重叠、未配置/FAULT、EBUSY/ENOTSUP与硬件错误锁存。
30份反向控制全部编译成功并被断言拒绝；完整`tests/serial/run_tests.sh`、
`tests/video/run_tests.sh`与Pi 4B配置隔离通过。启用UART管理器启动配置的真实
BSP ARM64普通ELF保留核心、总线、板级和管理器桥接调用链，`g_bridge_ops`中
`modem_status`/`set_rts`分别指向`bridge_modem_status`/`bridge_set_rts`；普通与
强制modem API ELF的`nm -u`均为空。证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-20261222-reverse`。
尚无真实四针接线、CTS/RTS电平/波形、对端握手或故障恢复验收；DTR/DSR/
DCD/RI、软件流控、canonical/回显/信号、DMA、UART PWM/调制及真实启用
UART2..5的DTB仍未完成，`hardware_verified=false`。

## PL011 modem 变化等待与中断计数（2026-12-22）

`pl011_rx`新增临界区快照的`pl011_rx_counters`，累计已送入软件环的正常字节，
并分别统计DR.FE/PE/BE/OE与软件环溢出；`TIOCGICOUNT`映射为
Linux兼容的`struct serial_icounter_struct`，发送计数由字符层累计成功写入
FIFO的字节，32位计数在ioctl边界饱和为INT_MAX。接收计数在停止/重启间由
板级对象保留，flush不擦除累计值，整组关闭或`recover_close`才随对象释放。
Pi 4B四针路线只有CTS输入，因此dsr/rng/dcd明确保持0，不虚构未接线状态。

共享GIC153处理把TX背压与modem等待分成两个独立所有者。TX等待记录自己等待
TXIM还是CTSMIM；modem等待单独记录`modem_waiting`。两者共享CTSMIM时，事件
只关闭一次源、清ICR并核对MIS，然后分别调用`tx_notify`和`modem_notify`；
仅等待TX FIFO或仅等待modem时不会误清另一路状态。arm modem先在临界区读取
CTS基线、清旧pending、开CTSMIM并复读FR；若变化发生在采样与开中断窗口，
返回0要求调用者立即重读而不是吞掉事件。任何软件状态更新都在临界区与ISR
串行化，quiesce统一撤销两个等待和掩码。

板级RX新增`raspi4b_uart_rx_modem_status`、`modem_arm`、`modem_disarm`与
`counters`，管理器把通知接至`pl011_uart_dev_modem_signal`，并把四个操作桥接
到字符设备回调。两针路线仍由原板级modem检查返回`-ENOTSUP`。TX背压与modem
等待并发、互不接管、分路通知、共享取消、停止清理以及接收会话累计均纳入
模型测试。

字符设备新增独立`modem_wait`信号量和`modem_waiters`。`TIOCMIWAIT`按值接收
modem位掩码，只接受`TIOCM_CTS`，空掩码返回`-EINVAL`，包含未支持位返回
`-ENOTSUP`；以当前CTS为基线，释放设备互斥锁后有界等待，长度沿用configured
timeout。arm返回的即时快照已变化时无需睡眠，超时后仍复核最终CTS，避免把
超时边界上的变化误报为`-ETIMEDOUT`；信号中断先cancel再返回，下层cancel
失败锁存FAULT。等待期间拒绝close、注销和其他ioctl修改，poll/读写仍按正常
设备锁串行化。`TIOCGICOUNT`校验空指针、回绕和与设备对象重叠，未配置返回
`-EAGAIN`，缺回调返回`-ENOTSUP`，硬件错误按既有策略锁存。

`test_pl011_rx`、`test_uart_rx_irq`、`test_pl011_uart_dev`和
`test_uart_manager`覆盖四类DR错误、环溢出、计数饱和、CTS采样/开中断竞态、
arm即时变化、超时瞬间变化、EINTR、告警通知/取消失败、TX与modem共享掩码、
停止清理、跨启停累计和并发ioctl拒绝。完整串口、video和Pi 4B配置隔离通过；
34份反向控制均编译成功并被断言拒绝。真实BSP ARM64配置编入897个唯一源文件，
普通ELF含`g_bridge_ops`、共享中断arm/cancel、`TIOCMIWAIT`/`TIOCGICOUNT`
路径且`nm -u`为空，强制6个新API/7符号ELF也无未解析符号；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-wait-20261222-arm64`，
反向控制位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-modem-wait-20261222-reverse`。
尚无真实四针握手、快速CTS脉冲、长时间并发等待或GIC153 modem中断真机验收；
两个采样点之间的多次快速翻转可能合并为一次观察，软件流控、DTR/DSR/DCD/RI、
canonical/信号、DMA和UART PWM/调制仍未完成，`hardware_verified=false`。

UART显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_UART_CLI`与`--uart-cli`专用构建。`uart status|open|config|write|read|flush|break|rts|modem|close|recover`只选择已注册的`/dev/ttyS2..5`，通过真实termios配置5..8位、校验、停止位、RTS/CTS与有界超时；每个读写执行一次最多128字节的传输，break为1..400ms，modem/RTS经现有TIOCM路径，错误不重放并通过显式restore/recover关闭。完整serial回归（新增shell单元及6项反向控制，原有PL011、IRQ、RX、字符设备、manager与boot组合）、配置隔离、清洁`--uart-cli`871步和默认844步ARM64构建、启用镜像含uart命令与manager入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-uart-cli-20261224-arm64`。尚无真实UART2..5排针/TTL电平、对端波特率/帧格式、GIC153中断、break/CTS/RTS物理信号、热插拔或长期故障恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。


UART modem等待与中断计数阶段（2026-12-24）：`uart wait cts`在已打开会话上调用真实`TIOCMIWAIT`，只接受`cts`并使用配置的timeout作有界等待；`uart counters`调用`TIOCGICOUNT`，只输出真实CTS、收发、帧错误、溢出、校验、break和缓冲溢出计数，不制造未接线的DTR/DSR/DCD/RI数据。两者未打开、参数错误和下层错误均显式返回，`uart open`后的config/session恢复语义不变。完整serial回归（新增2项shell反向控制，原有UART核心/IRQ/RX/设备/manager和shell回归）通过；尚无真实CTS边沿、GIC153 modem等待、计数准确性或排针电平验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

## PL011 接收行错误分类（2026-12-24）

`pl011_rx`保留每次中断读取`UARTDR`时的FE、PE、BE、OE分类位，直至软件
错误锁存被`pl011_rx_pop()`消费，或`pl011_rx_flush()`成功排空。新增
`pl011_rx_error_pending()`在关中断区间取得一致分类快照且不消费错误；
`pl011_rx_error_drained()`只在软件字节环、错误锁存和分类位图均为空时返回0，
否则返回`-EBUSY`。该查询不访问MMIO，不执行此前未验证的PL011错误清除。

`test_pl011_rx`覆盖四类错误组合、重复读取不消费、未排空时确认拒绝、空参数
拒绝、错误-pop后位图清除、后续正常字节可读、完全排空后确认以及flush清除
分类位图；4份反向控制确认查询不消费、错误-pop清除分类、排空查询检查字节
环和flush清除分类。完整`tests/serial/run_tests.sh`、Pi 4B配置隔离、清洁
默认与启用PL011 RX的ARM64构建及符号隔离验证见后续证据归档。尚无真实线缆误码或break
注入、termios `IGNBRK`/`BRKINT`等输入策略、硬件ECR分类清除或真机验收，
`hardware_verified=false`，全部20类硬件目标仍未完成。

## PL011 接收错误的上层只读查询（2026-12-24）

`pl011_uart`公共头保留FE/PE/BE/OE位定义；`pl011_uart_dev_ops_s`新增
可选`rx_errors`回调，`PL011_UARTIOC_RX_ERRORS`只返回当前待消费分类位图。
Pi 4B `raspi4b_uart_rx_errors`要求接收器已启动且无故障，管理器将其桥接到
独占字符设备，`uart errors`向真实`/dev/ttyS*`发出该ioctl。查询不消费
错误、不清分类、不改变termios或行规则；设备fault返回`-EUCLEAN`，缺回调
返回`-ENOTSUP`。模型覆盖参数、重复查询、错误锁存、管理器桥接、shell输出
及跳过ioctl反向控制。完整串口回归通过；尚无termios `IGNBRK`/`BRKINT`
信号/丢弃行为、硬件ECR按类清除或真实误码/break验收，`hardware_verified=false`。

## PL011 IGNBRK 局部行策略（2026-12-24）

字符设备接受`c_iflag`中的`IGNBRK`和`ISTRIP`，`BRKINT`、`PARMRK`、
输入折叠等仍拒绝。`pl011_rx_error_take()`在关中断下只允许取走
“错误锁存存在、分类位图非空且完全属于调用方允许集合”的一次错误；底层、
板级和管理器有对应接口。读取遇到`-EIO`时，只有在`IGNBRK`已设置、取走
接口确认该次错误仅为break后才继续等待下一正常字节；帧/校验/overrun组合
错误仍返回原错误。`IGNBRK`保存并可TCGETS回读，设备FAULT或取走失败不
伪装成功。

完整串口回归覆盖纯break忽略、组合错误保留、不接受`BRKINT`、底层匹配/
不匹配、板级取走错误及反向控制；尚无`BRKINT`信号、PARMRK转义、完整
canonical行规则、硬件ECR按类清除或真实线缆break验收，`hardware_verified=false`。

`ISTRIP`在正常字节进入字符层返回前执行`byte &= 0x7f`，不改变软件环里的
原始字节或错误分类；`TCGETS`可回读该标志。模型已覆盖标志保存和字节剥离，
尚无完整输入行规则或真实字节剥离验收，`hardware_verified=false`。

新增`ICRNL`、`INLCR`和`IGNCR`的正常字节映射：读取到CR时可按`IGNCR`丢弃，
或按`ICRNL`转为NL；读取到NL时可按`INLCR`转为CR，再应用`ISTRIP`。这些
转换只作用于错误分类已处理的正常字节，错误仍按原路径上报；`TCGETS`保存
回读这些标志，`INPCK`、`IXON`等仍未支持。

## BCM2835/BCM2711 AUX mini UART 中断接收核心（2026-12-24）

`bcm2835_aux_uart.c/.h` 在同一 `CONFIG_BCM2835_AUX_UART` 对象中新增中断
接收路径：`rx_prepare` 要求控制器已配置且 IER 没有除 RX 之外的位，
`rx_enable`/`rx_disable` 只切换 `IER` bit0（TX 中断保持关闭），每次
`rx_interrupt` 检查 IIR bit0（1 表示无挂起）与 bits2:1（`10` 表示接收），
并以 8 字节预算排空 8 字节硬件 FIFO。软件环容量 64 字节、有效 63 字节；
接收错误（位 4..2，含 overrun）与环溢出分别计入 `overruns`/`overflow`，
`pop` 先一次性上报 `-EIO`/`-EOVERFLOW`，不破坏已排队的正常字节。
通知只在空到非空或错误出现时调用一次；通知或寄存器失败锁存错误、关闭
RX 中断并保留计数器供恢复检查。启用 IRQ 接收期间轮询读返回 `-EBUSY`。
`stop`/`restore`/`recover` 都关闭 IER 并清空软件环，保持原寄存器恢复语义。

`tests/bluetooth/run_tests.sh` 新增 `tests/bluetooth/test_aux_uart_irq.c`
覆盖 IIR 无挂起、RX ID、8 字节 FIFO、环回绕、错误字节、溢出、通知合并、
计数器、读失败和恢复/还原；该核心不注册 GIC，由板级共享 AUX 中断
（GIC 125，对应 DT SPI93）分发给 mini UART/SPI1/SPI2 三个源，尚无板级
装配或真机验收。

## Pi 4B 共享 AUX 中断分发器（GIC 125，2026-12-24）

`bsp/arm64/raspi4b/src/raspi4b_aux_irq.c/.h` 以默认关闭的
`CONFIG_RASPI4B_AUX_IRQ` 构建，独占安装 GIC 125（DT `interrupts` 为
SPI 93，helper 加 32 得到 125）的 level-high 处理器。AUX 顶层状态
`AUX_IRQ` 位于 AUX block 偏移 0：bit0 mini UART、bit1 SPI1、bit2 SPI2，
没有独立 mask/ack 寄存器，每个源只有在自己的外设中断条件被清除后才会
撤销。分发器要求每个已挂接槽提供 `pending`（只读、不清）、`handle`
（中断上下文清除自己的源）和 `quiesce`（共享线屏蔽后关闭自己的中断使能
并清 pending）；未挂接的顶层 bit 会被报告为 `-ENOENT` 并屏蔽 GIC，避免
无人服务的源造成中断风暴。挂接不开放 GIC，`enable` 显式开放；任何回调
失败或状态读失败都会关闭 GIC 并锁存 FAULT；`detach` 先 quiesce 并要求
pending 为 0，最后一个源移除后拆处理器；`recover_close` 在共享线屏蔽下
对每个剩余槽执行 quiesce。主机模型覆盖挂接/去重/共享分发/未归属源/
回调失败/去挂与恢复路径，尚无板级装配或真机中断验收。

## AUX 共享中断的板级原生绑定（2026-12-24）

`bsp/arm64/raspi4b/src/raspi4b_aux_irq_board.c/.h` 把通用 AUX 共享中断
分发器接到真实 Pi 4B 资源：校验 `/soc/aux@7e215000` 的 8 字节窗口与
`brcm,bcm2835-aux` 兼容串，安装独占 GIC 125（DT SPI 93 + 32）handler、
`up_enable_irq`/`up_disable_irq` 与直接身份映射的 `AUX_IRQ` 读取；
`raspi4b_aux_irq_board_ops` 可在调用者已解析资源时直接填充 ops。
初始化只做 DTB 校验与 ops 安装，不访问 MMIO、不 attach GIC、不开放线。
`tests/bluetooth/test_aux_irq_board.c` 用现有 fixture 验证绑定结果、
窗口地址与二次初始化拒绝；完整蓝牙回归及含该适配的 `--bt-cli` ARM64
构建通过。尚无板级槽位接入、真实 GIC 125 投递或 AUX 中断收发验收，
`hardware_verified=false`。

## AUX UART 作为共享 AUX 中断槽位（2026-12-24）

`bsp/arm64/raspi4b/src/raspi4b_aux_uart_irq.c/.h` 把已配置好的 AUX mini UART
接到共享 AUX 分发器的 UART 槽（bit0）：`attach` 只接受未启用 RX 中断的
UART，安装 pending（读取 IIR 的 RX id、不清源）、handle（调用已有
`bcm2835_aux_uart_rx_interrupt` 的 8 字节 FIFO 排空与通知）、quiesce
（`rx_disable` 关闭 IER bit0）三个回调，不重复寄存器逻辑，也不做 GIC 或
MMIO 访问。`detach` 要求源已静默后移除槽位。`bcm2835_aux_uart_rx_pending`
是新增的只读 IIR 检查。消息驱动测试覆盖 attach 拒绝（RX 已启用）与
挂载后 pending/handle/quiesce/detach 全路径，完整蓝牙回归及含该适配的
`--bt-cli` ARM64 构建通过。尚无板级槽位装配或真实 GIC 125 中断收发验收，
`hardware_verified=false`。
