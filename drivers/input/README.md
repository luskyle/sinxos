# OS 键盘、鼠标事件与 USB boot HID 适配

`INPUT_EVENT_DEV` 默认关闭，仅支持当前 single-core ARM64 flat、可注销
pseudofs 节点的配置。`USB_HID_INPUT` 另要求前者与 XHCI，只构建转换接口。
这些选项不会注册设备、启动 worker 或绑定物理端口，没有新增真机验收。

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

两种ARM64配置的正常库/ELF/镜像与独立保留全部12个API的ELF链接通过，
未定义符号为空，既有RWX LOAD告警保留。正常BSP仍未调用这些输入API，
没有输入节点绑定、常驻HID worker、布局/控制台、QEMU内核运行或真机证据。
下一步接共享owner下的板级start/poll/stop、待投递事件持有、释放事件排空和
节点注销顺序；需要指定物理目标与原启动恢复条件后才能做键鼠真机验收。
