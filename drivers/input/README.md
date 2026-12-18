# OS 键盘、鼠标事件与 USB boot HID 适配

`INPUT_EVENT_DEV` 默认关闭，仅支持当前 single-core ARM64 flat、可注销
pseudofs 节点的配置。`USB_HID_INPUT` 另要求前者与 XHCI，只构建转换接口。
这两个选项不会注册设备或启动 worker。另有默认关闭的 `USB_HID_INPUTDEV`，
要求 `USB_HID_INPUT && SCHED_WORKQUEUE`，由调用者显式注册节点并启动私有
worker；这些选项均不自动绑定物理端口，没有新增真机验收。

## 来源和许可证

上层接口、每次 open 独立队列与 legacy virtio 转换函数参考/移植自 Apache
NuttX `nuttx-12.8.0`，保留 Apache-2.0 许可；完整文本见 [LICENSE](LICENSE)。
本地合并了两套上层的生命周期和队列实现，并替换了覆盖式队列与注销释放流程。

| 原始文件 | 固定版本与 SHA-256 |
| --- | --- |
| [keyboard_upper.c](https://github.com/apache/nuttx/blob/nuttx-12.8.0/drivers/input/keyboard_upper.c) | `fb51076023e493647b4e64f4ce9744c22c2f0977773f2c6581343fc7ac0a131f` |
| [mouse_upper.c](https://github.com/apache/nuttx/blob/nuttx-12.8.0/drivers/input/mouse_upper.c) | `88eb41334c0e4207ad6ba0ceb19b77326cb1de842f2371883f1d6ffcd84767a1` |

## 字符设备和生命周期

`keyboard_register(lower, path, nums)` / `mouse_register(...)` 显式注册
`/dev/` 下单层节点。`nums=1..255` 为每个 open 的完整事件容量，最多16个
设备/每设备16个打开句柄。上层独占 lower->priv；lower 与回调必须一直有效，
包括注销后仍存在的旧句柄。生产者先停止，再注销；不能凭 namespace 已消失
就释放 lower。`priv` 清空才表示正常退役。close/namespace/同步故障保留对象，
不提供自动重置/覆盖；旧 inode 不会重新绑定到新设备。

read 返回原生 `keyboard_event_s` 或 `mouse_report_s`，长度按完整记录向下
取整，小于一条返回 EINVAL，零长度返回0。空队列非阻塞返回 EAGAIN，阻塞
读取使用可被信号中断的 semaphore；每个 open 可挂一个 poll waiter，支持
数据就绪和断开/故障通知。读者可以排空注销前已排队的输入，之后 ENODEV；
故障后排空则 EUCLEAN。pending open 在 lifecycle lock 下取 inode private，
unlink 在同一锁下清空该指针，再按旧句柄引用保留/释放对象。因而持有旧
inode、尚未进入 open 的路径也不会访问已释放上层。该策略基于本项目实际
`libs/fs/vfs/fs_unlink.c`、`libs/fs/driver/fs_unregisterdriver.c` 和
`libs/fs/inode/fs_inoderemove.c` 的回调/EBUSY语义。

键盘 lower open/close 每个成功句柄分别调用一次，write 转给可选 lower
回调；这些回调在队列/生命周期锁外运行，可以重新投递事件，open 期间
被注销也会配对关闭。lower 负责自身失败 open 的硬件回滚。close 失败或
没有确认 unlink 回调的注销保留故障，唤醒读者，不重试可能已属于其他设备
的路径。解锁失败在解除单核调度锁前发布全局故障并通知读者，后续API拒绝。
所有API/生产者在任务上下文调用，拒绝 IRQ 和同锁重入。输入 mutex 不得与
USB owner 形成嵌套；worker 先把 HID 事件保存在 CPU，再释放 owner 后投递。

## 背压和转换

新 `keyboard_event_try` / `mouse_event_try` 成功时向所有已打开读者各投递
一条完整事件。任意队列满返回 EAGAIN，所有队列保持不变；不能静默覆盖
松键。无读者视为成功丢弃。一个慢读者会阻塞该设备的广播，生产者应保留
待投递事件并在后续调度中重试这一次 enqueue，不能重放 USB 报告或继续
消费下一条。legacy void `keyboard_event` / `mouse_event` 兼容已有签名，
无法返回背压，调用者可能丢弃新事件；HID worker 必须使用 checked API。
鼠标 padding 在上层清零，wheel配置分别保持原生ABI。新
`mouse_unregister_checked` 返回错误；原 void 版本仍保留。
`keyboard_event_retained` / `mouse_event_retained` 在输入锁内查询 lower
是否仍被注册表或旧文件引用，返回1/0/负错误；不能以无锁读取 `priv`
代替这个检查来重用 lower。

`usb_hid_input_keysym` 将标准 US level-one 键盘 usage 转成未组合的 X11
keysym，支持字母/数字/标点、控制/导航、F1..F24、keypad、左右modifier及
Menu/Power。0x32/0x64、international/language和其余未映射usage明确
返回 ENOTSUP，输出参数不变。Shift/Caps/Num状态仍是独立原始事件，不做
文本、national layout、重复、终端或LED策略。键盘原始ABI的code本身没有
统一命名空间约束；本USB适配选择X11，legacy `keyboard_translate_virtio_code`
则保留上游 kbd_codec 命令语义，不能混用或把HID usage直接传给消费者。

`usb_hid_input_event` 验证事件种类/字段，把 HID value1/0转换为
`KEYBOARD_PRESS=0` / `KEYBOARD_RELEASE=1`；鼠标保留有符号相对 dx/dy 和
三按钮，wheel置0，无加速/坐标积分。HID ERROR 返回 EPROTO，非法字段
EINVAL，未知usage ENOTSUP，队列满 EAGAIN。只有相应设备参数需要非空。
该函数不碰 USB、DMA、class 队列或硬件生命周期。

## 验证和限制

运行 `bash tests/input/run_tests.sh`，测试实际上层与转换文件，仅替代OS/VFS
原语。分别验证无wheel/有wheel两种ABI，包含256个独立数值键码预期、
100轮两个实际阻塞pthread读者的到达/断开竞态、1000轮环回绕、16读者和
255事件上限、多读者全有/全无背压、完整记录、poll关联与HUP、late inode、
回调重入/open期间注销、发布失败/注销失败/close失败以及解锁前故障隔离。
17份编译成功行为反向控制均拒绝，前后未修改基线通过；ASan/UBSan、完整
USB回归、默认关闭和六种非法构建配置拒绝通过。

两种ARM64配置的正常库/ELF/镜像与独立保留全部19个API（原12、retained2、
worker5）的ELF链接通过，未定义符号为空，既有RWX LOAD告警保留。

## 显式输入节点与私有 worker

`usb_hid_inputdev.c/.h` 为本项目 Apache-2.0 实现，没有额外上游移植。
`register(config)` 只注册一个 keyboard 或 mouse 节点并创建单任务私有
workqueue；`start()` / `stop()` 异步改变请求，`statistics()` 提供状态与
错误/输入/背压计数。1..100ms间隔至少一个tick，每轮最多32次CPU/USB
动作；NAK、空报告和类队列ENOSPC都受预算限制。请求代数要求快速stop/start
也先关闭旧会话；回调中的请求在worker结束交接时检查，不递归执行worker。

调用者提供驻留context和open/submit/poll/read/close/release/retire/
keepalive回调，每次返回前释放controller owner；输入上层加锁时不能仍
持有owner。open只打开明确目标、不自动submit，失败也必须配对一次close。
read返回一条旧事件或EAGAIN，未绑定的失败open也须报告空输入；板级helper
在绑定前已保留DMA但尚无class时，read的ENODEV应转换为EAGAIN，release的
ENODEV转换为无输入可释放。这个转换不允许跳过最终DMA/slot退役检查。

队列满只重试同一CPU pending事件，不重放报告或提前读取下一条。停止顺序为
close（证明硬件与逻辑电源已关闭/恢复）→排空旧输入→release→排空合成释放
→retire（释放reset guard）。close/release/retire失败不重试；保留对象、
guard及故障状态，不再调度/喂狗。keepalive失败只调用一次，仍尝试一次硬件
关闭；慢读者排空期间不再喂失败guard。worker重排失败时也尽量关闭；无法
排空则保留并报告cleanup_error。实际硬件恢复结果仍由调用者负责。
内部等待/停止状态与负errno分离：submit的任何错误（包括EAGAIN）以及
transport的ECANCELED都进入关闭，不被误当等待或控制请求；只有poll的
EAGAIN/类ENOSPC和输入enqueue背压可以等待下一轮。

外部unlink后旧文件仍持有lower时，保留CPU事件等待关闭；确认没有接收者后
才丢弃并计数，再处理合成释放和退役。不删除新注册的同名设备。unregister
仅允许closed且DOWN/FAULT，先同步取消再注销节点/释放私有队列，接受本树
cancel返回1的“已等待回调结束”语义；旧文件全部关闭前拒绝重新注册。
控制锁的解锁故障在解除调度锁前发布隔离，后续API拒绝。

两种ABI各200轮键鼠启停、42个隔离故障、慢读者/代数/回调请求/有界空报告/
unlink及同名替换/旧文件/guard失败通过。16种行为错误变体在两种ABI均
编译后被拒绝，前后未修改基线通过。`run_usb_composition.sh` 另组合实际
worker/input upper/adapter/BSP helper/owner/HID class/xHCI，两种ABI各18个
LS/FS/HS root/TT会话、4个wire失败、2个隔离close/Halt失败及1087次
owner-free输入加锁检查通过；只有OS、寄存器/USB设备侧与已寻址transport
接入建模，**没有实际板级端口/电源/watchdog绑定**。

上述helper组合的范围不包含BSP端口/电源/watchdog；后续已补共享PM多客户端
协调及实际 `RASPI4B_USB_HID_RUNTIME` 绑定，详见下节。布局/控制台、QEMU内核
运行及键鼠真机尚无新增证据；非boot、IRQ/热插拔仍未实现。

## Pi 4B 显式板级绑定

`raspi4b_hid_inputdev_*` 把真实worker回调连接到板级selected-port生命周期。
注册必须显式提供selector、路径、队列容量及间隔，仅创建CPU节点和私有队列，
不触USB/PM MMIO。start异步执行PCIe门禁和指定目标打开。close确认端口/电源
恢复和Halt后仍保留控制器预约；旧输入与合成松键全部投递、helper退役和本租约
释放后才允许PCIe重建。输入上层始终在controller owner外调用。

binding控制也拒绝IRQ、重入和持controller owner的调用，unlock失败在唤醒前
隔离；其fault后保留安全close/read/release路径，不再open/submit/poll/续期/
retire。停止或guard状态不确定时保留对象，不能借另一个健康peer延长期限。
注册失败busy的worker不能读取、关闭或退役其他helper。unregister后旧输入
文件可排空，空队列非零读取返回ENODEV，最后reader关闭前拒绝新注册。

`tests/input/run_board_composition.py` 跨TU组合真实板级binding/worker/input/
PCIe owner包装/指定端口/helper/Hub/HID/xHCI/PM；PCIe硬件body、内核和设备侧
建模。两种ABI各24会话、4次同板重复启停、29隔离故障和874次owner-free检查
通过。该API阶段使用独立ELF证明绑定可链接；后续已接入usbhid显式shell命令，
正常runtime镜像实际提取binding/worker/input，详见下节。默认配置仍不启用，
没有默认节点/物理目标/供电、自动USB启动或键鼠真机验收。

## 显式命令消费者

`--usb-hid-runtime` 暴露BSP的usbhid命令，register只建CPU节点；start/stop
只提交异步意图，status报告requested、state、closed、pending和两类错误。
watch只打开本命令显式注册的路径，以O_NONBLOCK完整记录读取1..32个事件，
期限1..5000ms，空读通过10ms等待让出CPU。每次读取前后均检查绝对期限和
单调时间，冻结时钟另有有限次数界限，不自动start/stop，不把请求成功报告
为硬件验收。旧读者按原契约保留，无自动重放。

watch文件open返回EUCLEAN或close不确定时，不覆写/重试驻留文件对象，调用
`raspi4b_hid_inputdev_quarantine()`。binding的故障让worker在下一次运行尝试
一次硬件关闭，保留输入对象/原租约，不再续期或retire；不能让一个丢失的
消费者使USB持续喂狗等待。未武装保护的DOWN状态不能因此宣称一定自动复位。

两种ABI的14个命令读取故障、24个实际命令/板级/worker/input/USB/PM会话及
真实关闭失败保留通过。没有键盘布局、键鼠作为控制台、非boot解析、IRQ/
热插拔或真机证据。操作流程和恢复顺序见硬件指南。
