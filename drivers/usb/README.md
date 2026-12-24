# USB xHCI 和 Hub 基础

`xhci.c/.h` 为 Apache-2.0 独立实现，按 xHCI 1.0 寄存器接口编写，
并对照 U-Boot v2025.01 `drivers/usb/host/xhci*.c`（GPL-2.0+）
和 Linux v6.12 xHCI（GPL-2.0）核对，不包含其源码。
`usb_hub.c/.h` 为 Apache-2.0 独立的 USB 2.0 Hub 描述符/状态客户端。
`usb_config.c/.h` 为独立 USB 2.0 配置读取/两条 bulk pipe 选择器，
当前随 `CONFIG_XHCI` 编译，已由独立 Pi 4B 只读存储诊断调用。
`usb_bot.c/.h` 为同样随 `CONFIG_XHCI` 编译的独立 BOT 同步传输类，
直接调用实际 xHCI。新增 `usb_msc.c/.h` 连接只读 SCSI 公共核心；
已有 Pi 4B 显式 RAM 诊断和主机组合模型，尚无设备类真机验收；
可选 SCSI 块接口已有模型，BSP 尚未绑定节点。

`CONFIG_XHCI` 提供控制器复位、scratchpad/DCBAA、单段 command/event/EP0
环、root port power/reset、Enable Slot、Address Device、No-op 与
同步 control transfer。板级负责 PCIe/VL805 复位、MMIO/DMA 地址验证、
缓存回调和独占的 DMA workspace。

环固定使用末尾 Link TRB、consumer cycle 和跨环 TD 的 CH 位；完整 TD
写好后才发布 Setup TRB。命令完成事件校验命令地址，传输完成事件校验
当前 TD 的 TRB 地址。IN 短包必须继续等待 status stage；超时、STALL
或不匹配事件后禁用该设备的 EP0 复用。匹配的 STALL 可通过下面的
显式恢复接口退役失败数据；其他错误须成功关闭 slot 或停止控制器。
新建/复用设备的整个 EP0 ring 先清零并
flush，再发布 Address Device，避免未使用部分残留旧 cycle。
`xhci_stop()` 只有观察到 Halted 才清除运行状态；停止失败时调用者必须
保留 DMA 缓冲区。Pi 4B 诊断此时保持硬件看门狗运行。

当前支持 32 字节 context、多台根端口及 Hub 子设备的独立 EP0
workspace 和轮询模式。Device Context 按完整 32 个 context 分配
1024 字节。controller、device 对象首次使用必须为零，管理和传输均由
一个 owner 串行执行所有 API；没有内部并发调度。新增 interrupt
submit/poll 允许多个 endpoint 同时保留异步 TD，见下述周期传输约定。
环段不得跨 64 KiB 边界，单次 data TRB 也不得跨该边界；不满足条件的
请求被拒绝。无 AC64 能力时检查全部 workspace 和数据缓冲区的完整
32 位地址范围。初始化和打开设备前拒绝 workspace 的 CPU/bus 区间重叠，
传输也拒绝覆盖控制器、其他设备或失败 TD 保留的 DMA 区间。caller 仍须
保证映射有效且独占缓存回调涉及的完整 cache line；这些区间检查不能
识别另一个未声明的虚拟映射别名。

新增 `xhci_device_open/close/control/update_ep0_packet`。open 在 Enable
Slot 前完成资源预检，每台设备保留独立输出 context、EP0 ring、producer
index/cycle 和 slot 归属；共享 input context 只用于同步命令。相同根端口
不能重复绑定，复制的 device 对象不能操作原设备。旧
`enable_slot/address_device/control_transfer` 接口使用保留的
`default_device`，可与新接口设备交替工作；裸 Enable Slot 也有配套
`xhci_disable_slot`。

close 只有验证 Disable Slot 的完成地址、slot 和成功码之后，才清除
DCBAA、归属和 caller 对象。EP0 TD 失败保留数据 DMA span，禁止其他设备
复用，直至显式 STALL 恢复成功、slot 成功关闭或控制器确认 Halted。
命令超时、错误地址、
slot 或非成功完成码会隔离整个 command/input context，禁止继续发命令和
控制传输；成功停机后才允许重新初始化。停机失败保留所有设备、数据映射
和运行标记，不能通过重新 initialize 清掉错误。

`xhci_device_clear_ep0_stall` 只接受 `control()` 已验证当前 TD 的
TRB 地址、slot/DCI、Event Data=0 后观察到的 STALL；不会从超时、
错配事件或单独一个硬件 Halted 状态推断可恢复。再次读取硬件必须
为 Halted，再 Reset Endpoint（DCI=1、TSP=0），核对 Stopped。
经 TT 时向最近 HS Hub 清控制 endpoint 0 的 OUT/IN 两个方向，
使用实际 USB 地址，single-TT index=1/multi-TT 真实端口。
随后 Set TR Dequeue 指向原 ring 起点/DCS=1，完成地址、slot、状态
与完整 64 位输出 dequeue/DCS 均验证后，才清零并 flush ring，
释放失败数据。保留 Slot、配置和其他 endpoint，不 Drop EP0。

恢复后硬件仍为 Stopped，等待 caller 明确提交的新 Setup；接受这个
Setup 才清 USB 协议 STALL，不向 EP0 发 CLEAR_HALT，也不重发旧
请求或替类驱动决定 fallback。恢复阶段失败保持 EP0 和后代隔离，
重复恢复拒绝，直到 slot/Halt；命令完成/输出不可信时隔离整个
command context。USB TT 请求失败仍允许其他根设备用独立 buffer
工作。BOT GET_MAX_LUN 的合法 STALL 现由 `usb_bot_bind` 使用此接口
处理；SCSI 现经 MSC/BOT 间接使用，板级恢复调用仍未接入。

`update_ep0_packet` 通过 Evaluate Context 只更新 EP0；从硬件输出 context
保留其他字段，不重新 Address 或重置传输环。全速设备先以 8 字节包读取
前 8 字节描述符，再按合法的 `bMaxPacketSize0` 更新 EP0 并读完整描述符。
低速固定 8、高速 64、SuperSpeed 512；描述符的 SuperSpeed 指数字段只接受
9。板级两次描述符读取必须长度和头部一致。

`xhci_device_configure_hub` 用 Configure Endpoint 仅更新 Slot Context，
保留 EP0；成功后才发布 Hub 属性。同配置调用幂等，改变配置须先关闭
并重新打开设备。`xhci_device_open_child` 检查父 Hub 归属、速度组合、
端口唯一性和五个 route nibble 上限；大于 15 的 USB 2.0 端口在 route
中编码为 15，TT 保留真实端口。FS/LS 使用最近 HS Hub 的 TT，经过 FS
Hub 时继承其上游 TT；FS Hub 自己的硬件 MTT 位清零，软件保留上游 TT
模式供后代继承。必须先关闭后代 slot，才能关闭父 Hub；故障祖先分支
拒绝继续传输或添加子设备。失败寻址仍保留父子归属和 DMA 对象。

`xhci_bulk_open/transfer` 提供 FS/HS 同步 bulk 基础，上层 BOT 传输类
已实现，板级 bulk 诊断尚未接入。每个 endpoint 由 caller 保留独立 ring/producer cycle
及失败数据 span，通过 DCI 登记原始对象；复制对象和重复 endpoint
拒绝。Configure Endpoint 只 Add Slot + 该 endpoint，保留 EP0 和
Hub/route/TT，Context Entries 保持最高有效 DCI。整个 ring 清零并
flush 后才交给 xHC，配置命令失败也保留对象/ring。

调用顺序：从已验证配置的描述符选择 FS/HS bulk 地址和包长 →
`xhci_bulk_open` 准备全部选中 endpoint → EP0 成功执行标准
SET_CONFIGURATION(nonzero) → `xhci_bulk_transfer`。未配置禁止数据
传输；现有 bulk endpoint 禁止再次改配置/alternate 或独立 clear halt。
有已绑定子设备的 Hub 也禁止改配置/alternate。设备关闭或 Halted 后
可以整体归还这些 endpoint；新增的 `xhci_bulk_close` 可单独退役一个
已停止 bulk endpoint：先确认或 Stop/Reset 到 Stopped，再 Drop-only
Configure Endpoint 确认 Disabled 后清空对象，不重加端点、不发 USB
控制请求；失败保留对象/ring/数据并隔离设备直至 slot/Halt。并发调度仍未实现。
端点恢复必须使用下面的配对接口，不能只发 CLEAR_FEATURE。

每次 bulk 使用一个 Normal TRB，长度 0..65536 且不跨 64 KiB bus
边界，显式零长度 TD 不自动追加到 OUT。IN short packet 返回实际
计数，OUT short、错误 TRB/slot/DCI、Event Data 标志、残余长度/
完成码错误、STALL 和超时均拒绝并隔离该 endpoint。失败 DMA span
不能被其他 endpoint、EP0 或新工作区覆盖；成功 pipe reset 可归还失败
数据 span，Disable Slot 完成或确认 Halted 后才清除 caller endpoint。

`xhci_bulk_quiesce(endpoint)` 为类 reset 提供独立的 host 停止阶段。
它只按硬件状态执行 Running→Stop、Halted→Reset（TSP=0），确认
Stopped；已 Stopped 时不发命令。成功后仍禁止该 endpoint 传输，
保留原 ring、index/cycle、失败 DMA 和内部 partial-TD 状态，不发
USB 请求、不改 dequeue、不 Drop、不初始化 ring 或归还数据。
不得用 doorbell 重新启动被停止的旧 TD。预检拒绝不修改对象；
未知硬件状态或开始后的失败隔离设备/后代，命令/输出不可信时
隔离 controller；只能 slot/Halt 收尾。

BOT owner 必须先分别成功 quiesce **两条** bulk pipe，然后才向
设备发 class reset，再依次对 IN、OUT 调用下面的 pipe reset。
前一个 pipe 恢复成功也不能开始新 CBW，须等待整个类恢复完成。
这只是 host 原语，类驱动仍负责请求顺序、失败关闭及不重放未知
CBW/数据。不能把 quiesce 成功视为旧 TD 或 DMA mapping 已退役。

`xhci_bulk_reset(endpoint, scratch)` 显式恢复 FS/HS bulk pipe，不自动
重试失败 TD。独立 EP0 scratch 至少 2 字节，预检 CPU/bus 别名、
32 位地址及 64 KiB 边界。读取硬件 EP State：Running 先 Stop，
Halted 先 Reset（TSP=0），Stopped 可直接继续；其他状态隔离设备。
验证 Stopped 后用 Configure Endpoint Drop-only，确认 Disabled 后
才允许覆盖旧 ring。经 TT 时向最近 HS Hub 发 CLEAR_TT_BUFFER，
使用输出 Slot Context 中的实际 USB 地址；multi-TT 用真实端口，
single-TT 固定 index=1。随后设备 CLEAR_FEATURE(ENDPOINT_HALT)，
GET_STATUS 必须完整返回两个零字节，才清零/flush ring 并 Add-only，
验证 Running 后释放失败数据。Drop/Add 同时将 host DATA0 与设备
clear halt 的 DATA0 配对；保留其他 endpoint、Slot、route 和 TT。

恢复阶段失败保留对象/ring/数据并隔离该设备及后代，禁止再次 reset
或传输，直到成功关闭 slot 或确认 Halted。命令完成或输出状态不可信
时隔离整个 command context；USB 请求失败仍允许其他根设备用独立
buffer 工作。scratch 若遇 EP0 故障也必须保留。类驱动还需协调自身
协议重置；pipe reset 不等于存储 BOT reset recovery。
LS bulk、SS/streams、bulk 大请求拆分、isochronous endpoint、
通用 USB host 框架、BSP 块节点、HID 板级/输入集成和其他设备类、热插拔与 USB-C/OTG
仍待实现。
不能由控制器枚举或 bulk 模型推断键盘/存储已可用。

`xhci_interrupt_open/submit/poll` 新增 USB 2.0 LS/FS/HS interrupt
IN/OUT 基础，仍使用轮询 event ring。按 USB 2.0 §5.7/§5.9、
§9.6.6 Tables9-13/9-14 和 xHCI Revision1.2 §4.14/§6.2.3 独立实现，
没有引用新增 GPL 源码。LS/FS 的 bInterval1..255 向下取可调度的
2幂间隔；此范围遵循USB2端点描述符表9-13和xHCI表6-12。
USB2 §5.7.4另将LS期望周期描述为10..255 ms，这里保留描述符表的
1..255合法范围，不额外施加类策略；配置模型也遍历LS1..9。
HS1..16 转为指数0..15。HS 两次/三次事务只接受
bInterval=1 且包长至少513/683，Max ESIT Payload=包长×事务数。
Configure Endpoint 使用 interrupt Type3/7、CErr3、Interval、
USB2 MaxBurst 与 Max ESIT Payload；Mult=0。准备全部 endpoint 后
才允许 SET_CONFIGURATION，禁止在已登记 endpoint 时改变配置/
alternate 或绕过类型驱动独立 clear halt。

caller 必须先清零整个 `xhci_interrupt_endpoint_s`，并保留原始对象、
ring 和 controller。内部复用历史 `device->bulk[]` 非控制 DCI 表，
统一 DMA 别名检测、配置门禁和 slot/Halt 退役。复制对象拒绝，旧
bulk transfer/reset/quiesce 明确拒绝 interrupt 的内嵌 ring state。
每 endpoint 最多一个 Normal TD（0..65536字节、不跨64KiB bus边界），
长 TD 可跨多个 ESIT；不同 endpoint/slot 可以同时 pending。submit
只发布请求，poll 不等待、不重试，每次最多消费一圈 event ring。
没有报告/持续 NAK 返回 `-EAGAIN`，保留数据 DMA，不能将缓冲区交回
caller 或套用同步 bulk 的等待超时。IN short（包括实际0字节）返回
真实长度；成功 poll 才完成 IN invalidate 并归还该数据映射。

同一 owner 下的同步 command/control/bulk 等待也分发 interrupt
事件到原始对象，cached completion 在其 owner poll 前继续持有 DMA。
检查 slot/DCI、当前 TRB、Event Data=0、完成码和残余；重复/无请求/
错指针等事件隔离对应 endpoint，无法归属的 transfer 隔离所有 pending
interrupt。未知非 transfer/port-status 事件隔离 command context，
同步等待不能因连续 interrupt 事件跳过计时。poll 同一批中的重复
完成会在数据发布前被拒绝。错误保留数据/ring 到成功的匹配 STALL
显式恢复或 slot/Halt；healthy cancel 与 STALL 恢复见下文，
没有自动重放，其他错误仍须 slot/Halt。
port-status 当前只消费通知，
没有热插拔处理；这里的 interrupt endpoint 不代表 xHC IRQ 已接入。

实际 xHCI 模型覆盖85会话、132个 context、5135次TD提交/5116份报告、
52个故障及38个预检拒绝：NAK 无写入、两种方向、低/全/高速、HS带宽
下限、64KiB/short/ZLP、多slot同DCI、single/multi/继承TT、事件交错、
有界poll/同步等待和失败close/Halt保留。完整USB suite及26份编译成功
反向控制通过；四种ARM64镜像重建和两个独立保留三个API的ELF链接
通过。正常BSP仍无periodic调用、HID协议/报告解析/输入节点或指定
键盘真机验收，不将此阶段记为键盘或USB全功能完成。

`xhci_interrupt_cancel` 显式取消健康 endpoint 的当前 TD，也可丢弃
已缓存但尚未 poll 的成功完成，或停止空队列。按照 xHCI Revision1.2
§4.6.9/§4.6.10/§4.8.3 独立实现：Stop Endpoint→核对强制停止事件
及完整输出 dequeue/DCS/Stopped→Set TR Dequeue 到原 ring 起点/DCS1→
再次核对64位dequeue/DCS/Stopped，才清零 ring、invalidate IN 数据并
归还数据映射。不发布部分数据或已取消的成功报告，不发送 endpoint
doorbell、USB clear halt/TT 请求、Reset Endpoint 或 Drop/Add。
保留 endpoint/带宽/配置及配对的 USB2 DATA toggle，硬件保持 Stopped，
等待 caller 明确提交新 TD。已成功取消的空队列可再次调用，只需核对
已知 Stopped 并 Set Dequeue，不伪造新的 Stop/FSE。

输出 EP State 可能落后于 doorbell，取消前不把该瞬时读值当作真实
状态；跟踪自身已验证命令和提交，再以 Stop 完成建立证据。FSE
发生在 Stop 的命令完成之前，空队列同样产生：Stopped 使用剩余数，
Stopped Short 在 SPC 支持的 IN 中使用已传输数，Length Invalid
字段必须忽略。核对当前 TD、正常完成与 FSE 的先后，以及 next/
Link 两侧的合法停止位置和 cycle。其他端点的正常完成仍分发并保留
各自 lease；重复/错配/非法停止事件、完成地址/slot/状态或输出
指针/DCS/保留位不符，均禁止归还 ring/data。

操作期间 poll/cancel 拒绝重入，submit 不开放。命令或读回失败后
保留整个对象、旧 ring 和数据，禁止再次 poll/submit/cancel；只能
成功 slot close/Halt 收尾，不用 cancel 清除原有 STALL/未知错误。
部分 TD 的内部状态只有 Set Dequeue 的成功及读回均验证后才退役，
不能仅因 Stop 成功就覆写 ring 或恢复 doorbell。

`test_xhci_interrupt_cancel.c` 直接运行该实现，394个成功会话、
25090次取消后的新TD、312个阶段故障通过 ASan/UBSan。覆盖根/
single/multi/继承TT、两方向、LS/FS/HS/HS高带宽、两种producer
cycle、Link两侧、NAK/部分/ZLP/短包、正常完成在原TD或next前抢先、
cached完成、空队列/重复取消及输出EP State滞后；复制/未配置拒绝、
Stop/Set读回、错误事件和失败close/Halt保持映射。29份有行为差异
的错误实现均编译后被断言拒绝，完整USB suite、四种ARM64镜像和
两个独立保留四API的ELF链接通过。没有BSP调用或新增真机证据；
该取消阶段未实现错误恢复；后续 STALL 恢复见下文，HID协议/报告/
输入队列的后续公共实现见下文；板级生命周期仍需实现。

`xhci_interrupt_clear_stall` 只接受当前 TD 的匹配 STALL 事件：必须
同时核对原始 endpoint 归属、slot/DCI、TRB、Event Data=0、完成码
和已记录的 `-EPIPE`，允许 cached 或已由 poll 返回的错误。未知错误、
健康 endpoint、失败取消或失败恢复均不能借此解隔离。独立实现依据
xHCI Revision1.2 §4.6.8/§4.6.10 及 USB2.0 §9.4.1/§9.4.5，
没有引入外部驱动代码或新增许可依赖。

顺序为 Reset Endpoint(TSP=0)→核对 Stopped→设备
CLEAR_FEATURE(ENDPOINT_HALT)→GET_STATUS（恰好两字节且全部为0）→
Set TR Dequeue 到原 ring 起点/DCS1→核对完整64位输出指针/DCS/
保留位及 Stopped，最后才清 ring、invalidate 保留的 IN 数据并归还
数据映射。Reset 本身仍保留旧包/部分 TD 的执行位置，不能提前复用
ring/data 或 doorbell。成功同步 USB2 DATA0，保留周期带宽、配置、
原始对象和 ring；硬件保持 Stopped，等待显式新 submit，失败/部分
报告不发布、不自动重放。periodic 不发 CLEAR_TT_BUFFER，不 Drop/Add。

scratch 至少2字节，提交任何命令前完成 CPU/bus 范围、64KiB边界、
32位控制器限制与所有常驻映射别名校验。恢复由同一 controller owner
串行调用，拒绝重入。期间任何新的目标 transfer 事件都使原 STALL
证据失效。各步骤失败保留旧 ring/data 并禁止再次恢复、poll/submit/
cancel；若 EP0 也失败，其数据映射同样保留到成功 slot close/Halt。

`test_xhci_interrupt_stall.c` 使用实际驱动和独立 USB/xHC 模型：
84个会话及84次同对象再次恢复、5544个恢复后新TD、576个阶段故障、
26个预检拒绝通过 ASan/UBSan。覆盖根及single/multi/继承TT、
LS/FS/HS/HS高带宽、IN/OUT/部分/ZLP、两producer cycle和环边界、
cached/已poll错误、同设备及其他slot的在途完成、DATA1→DATA0、
0/1字节短状态、重复/未知事件、完整dequeue读回和失败close/Halt保留。
36份有行为差异的错误实现均编译成功后被断言拒绝，前后未修改基线
退出0。完整USB suite、四种ARM64镜像和两个独立保留五API的ELF链接
通过。无BSP/HID调用或新增真机证据；不把此阶段记为键盘或全USB支持。

`usb_config_select_hid_boot/read_hid_boot` 在原有有界配置读取/walk基础上
增加显式USB2 LS/FS/HS boot键盘/鼠标选择，class03/subclass01、
protocol1/2、alternate0，一条interrupt IN及可选的一条interrupt OUT。
验证完整配置的接口/alternate/端点归属、HID描述符在其端点之前、唯一
Report条目及可选Physical条目长度、BCD版本、周期端点的packet/interval/
HS burst。只支持HID1.00..1.11；未知版本/可选类型显式拒绝，不猜测协议。
匹配多个接口即使其中一个profile不支持也返回EEXIST，调用者可指定接口。
Read沿用两次GET_DESCRIPTOR的准确长度和配置头一致检查，不重试、不
尝试其他配置。输出只在完整成功时发布，供电额度由BSP另行确认。

`usb_hid_boot.c/.h` 是显式绑定到已配置端点的公共类，按USB-IF
HID1.11 §7.2、§8.3/8.4、Appendix B/C/F/G独立实现（Apache-2.0，
没有引用新增外部驱动代码）。它重新校验配置、端点地址/包长/burst/
周期及独立report8字节/EP0 scratch2字节映射，再登记原始类对象归属：
第二个类不能再次绑定同一endpoint，失败也保留归属到slot/Halt。
SET_PROTOCOL(0)→GET_PROTOCOL确认boot0；键盘再SET_IDLE(0/all)→
GET_IDLE确认0，鼠标不要求可选idle请求。预检不改变对象/endpoint，
初始化一旦开始失败须slot/Halt，不自动清EP0、重试或回退其他协议。
该profile不解释Report descriptor；不能将report模式数据当boot报告。

所有API由同一controller owner串行调用，BUSY时拒绝重入，无内部
线程/IRQ/锁。每次`submit`显式请求一个8字节TD，`poll`有界非阻塞；
NAK/EAGAIN保留DMA。成功后复制到独立CPU staging并原子生成事件，
没有自动重提、布局/ASCII转换或按键重复策略。32项有界输入队列满时
保留整份CPU报告和原按键状态，读队列后再次poll完成该报告，不新发TD、
不部分发布或丢报告。`read`仅成功时改变输出，拒绝自身对象/工作区别名。

键盘要求8字节：忽略OEM/保留字节，按usage集合比较六个数组位置，
去重/换序不制造事件；先松旧键，再发布modifier按下、普通键按下。
usage1..3错误/rollover保留原普通键集合，仍处理modifier并发布错误事件；
数组中的modifier usage作为不合法报告拒绝。鼠标接受3..8字节，
忽略扩展/保留位，按钮为绝对状态、X/Y为有符号相对位移；
boot范围外的-128按HID空值规则只忽略该字段。没有wheel/非boot解析。
键盘`set_leds`仅显式SET_REPORT(Output, ID0)，保存成功后的bits0..4；
scratch独立于在途IN，控制等待期间收到的IN仍缓存且不提前释放。

`cancel`和`clear_stall`分别调用真实健康取消/匹配STALL恢复，操作前
保留足够队列空间，成功后丢弃未消费报告并为所有已保持按键/按钮排入
释放事件，等待显式新submit。开始硬件操作后失败不发布输入、不重试、不释放
任何可能在途映射，类进入FAILED直到slot/Halt。关闭/Halt后先读完旧
事件、`release`排入并读完松键事件，最后显式`retire`；队列或保持状态
非空时不能静默退役。原始类对象、endpoint、device、DMA都必须常驻。

独立配置模型7727有效、219拒绝、372读取故障及40000种畸形输入，
实际HID/config/xHCI组合222会话、1579份报告、3116个已读事件、
150控制故障、32传输/取消恢复故障、28预检和72关闭/移除场景通过
ASan/UBSan。49份有行为差异的错误实现（37类/生命周期、12配置）
全部编译后被拒绝：48份断言退出-6，移除NULL guard的一份由sanitizer
退出1；三个未修改基线退出0。完整USB suite、四种ARM64镜像和两个
独立保留9个类/2个配置/5个interrupt API的ELF链接通过。正常BSP仍无
HID调用，没有输入节点、布局/控制台、指定键鼠真机、IRQ/热插拔证据。

后续板级 `raspi4b_usb_hid` 常驻会话已在默认关闭的
`CONFIG_RASPI4B_USB_HID_SESSION` 下接到实际公共类。共享owner必须已持有，
所有操作拒绝IRQ、未持锁或故障owner；NAK等待不占用任务的锁，其他合法
owner任务可以操作controller。显式八字段选择root/Hub child、VID/PID、
配置index、接口、boot协议和上游供电额度。私有常驻control/ring/report/
scratch先完整预检DMA窗口，再读18字节设备身份、两次配置描述符，核对
供电需求后open IN→SET_CONFIGURATION→boot bind。可选OUT不打开，LED走
EP0。start不提交输入，每份新报告均显式submit；不重试失败请求。

第一次USB请求前就保留会话；错误和失败close/Halt不得覆盖或释放对象。
关闭后仍可读旧输入及release产生的松键，未排空或仍有保持键/按钮时
retire拒绝清除。132个真实BSP/owner/config/class/xHCI组合会话、71个
启动/选择/传输故障、25预检和180已读事件通过ASan/UBSan；18份编译成功
的行为错误实现被拒绝，两个未修改基线通过，六种非法构建配置拒绝。
完整USB suite和两个独立保留全部11板级API的ARM64 ELF链接通过、无未定义
符号；正常ELF仍未提取helper。尚无启动/端口/watchdog编排、常驻worker、
输入节点/布局/控制台或键鼠真机验收，不能算键盘已可用。

后续默认关闭的 `CONFIG_RASPI4B_USB_HID_SELFTEST` 已把helper接到实际
shell启动入口。`scripts/build_rpi4b_cli.sh --usb-hid-test` 必须同时给出
`--usb-hid-target ROOT,HUB,VID,PID,CONFIG,INTERFACE,PROTOCOL,MA` 和
`--usb-hid-expect COUNT,CRC,TIMEOUT_MS`，数值支持十进制和0x十六进制。
CONFIG是descriptor index，HUB=0为直接root，PROTOCOL=1键盘/2鼠标；
其余范围见Kconfig和头文件。目标和供电额度无默认授权。COUNT=1..32、
TIMEOUT_MS=1..5000，CRC是独立已知输入序列的CRC32/IEEE。每事件明确编码为
`type, usage, value, buttons, dx LE16, dy LE16` 共八字节，不含C结构padding。
例如测试夹具按键usage4按下/松开两事件的CRC为0x6d457a5c；此夹具不用于
推测物理设备或用户期望。收到报告前后均检查同一绝对期限；NAK和空报告
不能通过，末份报告中超量事件返回EOVERFLOW、错误事件EPROTO、CRC错EILSEQ。

指定端口编排与storage共用，HID允许USB2 LS/FS/HS；两项PCIe检查先通过，
不跑广泛XHCITEST、不搜索其他端口/接口。父Hub严格限定板载2109:3431
single-TT布局；不为未供电的ganged Hub隐式切换全部端口电源。按child
close→指定端口disable/逻辑电源核对→root close/PP核对→Halt→旧输入排空→
release/释放事件排空→retire清理，释放单列released不计期望CRC。无自动
STALL恢复或失败请求重放。close/Halt/恢复/退役失败保留对象与看门狗，
后续诊断拒绝；已Halt但仍retained的类同样阻止覆盖DMA。

202个实际BSP/wire场景、54个实际启动场景、25份编译成功行为反向控制和
完整USB/config suite通过；root、Hub、storage、HID键盘/鼠标五种ARM64
正常库/ELF/镜像无未定义符号。HID正常ELF已提取实际入口/helper/class/
interrupt，其他三种未混入HID入口；既有RWX告警保留。仍无输入上层/worker、
布局/控制台、指定键鼠真机、IRQ/热插拔或非boot解析支持。

`usb_config_read_bulk` 对 caller 选定的配置 descriptor index 先读
9 字节头，再读完整集合，要求准确长度且头部逐字节一致。只发
GET_DESCRIPTOR，不自动尝试下一个配置或重试；callback 自行处理
DMA/CPU 拷贝，不能假设库的栈内存可 DMA。caller 应先验证设备
`bNumConfigurations`，descriptor index 与 `bConfigurationValue`
不同。也可对完整、不可变的内存集合调用 `usb_config_select_bulk`。

配置支持范围限制为 FS/HS、总长最多 4096 字节、alternate 0、
指定 class/subclass/protocol 且恰好一条 bulk IN 和一条 bulk OUT。
校验完整 descriptor walk、标准描述符最小长度、配置头、interface
计数/每个 interface 的 default 0、重复 (interface, alternate)、
每个 alternate 的 endpoint 数/重复地址和跨 interface 地址归属；
同 interface 的不同 alternate 可复用地址，非零 control endpoint
按忽略 direction 处理。允许稀疏 interface number、交错 alternate、
class/vendor 描述符和标准描述符扩展，endpoint 属性的保留位忽略；
bulk 包长按实际 FS/HS 校验，不接受 high-bandwidth 位。
不解释其他 class 或 periodic endpoint 的私有内容/调度语义。

选择必须唯一，多个候选返回 `-EEXIST`，可由 caller 明确 interface
number 后重新解析；不跨 alternate 拼接 endpoint，不返回有效前缀
掩盖畸形后缀。失败不发布选择结果。返回配置值、接口号、地址/包长
和声明的耗电量；耗电量不是供电许可，成功选择也不表示完成设备配置、
类协议、块设备注册或真实收发。更大配置、非默认 alternate、其他
endpoint 布局和速度仍需后续扩展。

`usb_bot_bind` 重新解析完整配置，只接受 class08/subclass06/protocol50、
alternate 0，核对已配置的 FS/HS 原始 IN/OUT 对象、配置值、地址和
包长。它不负责开 endpoint、SET_CONFIGURATION 或供电决定。独立
CBW/CSW/data bounce/EP0 scratch 四个 workspace 必须通过 CPU/bus
别名、溢出、64 KiB 边界与控制器地址位宽预检，再发 GET_MAX_LUN。
只接受完整一字节且最大值 15；合法 STALL 只有在实际 EP0 显式恢复
成功后才回退 LUN0。其他失败不回退或重试，保持 FAILED 至 slot/Halt。
`xhci_device_check_dma` 为这类未来传输提供只读预检，不预留资源；
调用者必须和所有 controller 操作串行，工作区保持独立映射和归属。

`usb_bot_command` 单次发送 31 字节小端 CBW、可选一个 data TD、
13 字节 CSW，data 至多为 bounce 容量（1..65536 字节）。CDB 1..16
字节、LUN 范围、保留位/填充零和非零 tag 都明确编码；普通 CPU
data 与 result 独立于对象/workspace，不提交给 DMA。成功传输后
仍须检查 `result.status`（0 成功、1 命令失败）及 relevant 长度；
不自动发送 REQUEST SENSE。IN 只在 CSW 长度/签名/tag/status/residue
校验后复制 relevant 前缀，忽略设备填充，不能宣称未收到的字节有效。
Phase Error 无论 residue 为何都要求显式 reset；错误结果不发布。

data STALL 后配对 reset 对应 pipe，继续取 CSW；首次 CSW STALL
清 IN 后只重取一次 CSW。第二次失败、传输超时或无效 CSW 保持
NEEDS_RESET，不再接受 CBW，结果和 CPU 数据保持不变。现有 xHCI
在 STALL 时不报告已传前缀；当 IN STALL 的有效 CSW 声明非零 relevant
数据时返回 ENODATA，发布该 CSW 结果、保持 CPU 数据不变并 READY，
由上层明确处理数据不可用，不能暴露未知前缀。OUT 的 processed
长度来自 CSW，绝不重放未知数据。pipe 恢复失败保持 FAILED。

`usb_bot_reset` 从 READY/NEEDS_RESET 显式执行：真实
`xhci_bulk_quiesce(IN)`→`quiesce(OUT)`→class reset→
`xhci_bulk_reset(IN)`→`reset(OUT)`。所有阶段成功前保持 BUSY，
保留 tag/LUN；失败后 FAILED，禁止再次 reset/command 至 slot/Halt。
它只预检独立 scratch，允许旧 CBW/data/CSW span 仍被 xHCI 持有；
数据在 pipe Drop/恢复或 slot/Halt 前均不得重用。预检拒绝没有副作用。
不自动重试 CBW/数据、不挂载磁盘。SCSI CDB 构造/解析和默认关闭的
显式块接口已在公共 storage 层实现，仍无 BSP 入口或真机证据。

`usb_msc_initialize` 将选定 LUN 的只读 SCSI 核心接到实际
`usb_bot_command`，初始化不发 I/O、不自动 probe/reset/注册。验证
BOT READY、合法 LUN，CPU staging 与对象及四个 DMA workspace 不重叠；
单次上限为 BOT bounce 与 CPU staging 的较小值。所有对象/内存常驻，
与同一 xHCI owner 串行；MSC 局部 `busy` 不能替代 controller 锁。
仅 BOT 返回有效 status1/ENODATA 时，允许 SCSI 发一次 REQUEST SENSE；
status0 的未知 IN 前缀仍作为错误且不发布。完整的容量、分块读取、
sense 和 publication 契约见 [storage README](../storage/README.md)。
默认关闭的 `CONFIG_SCSI_BLOCK` 可由 owner 显式注册已 probe 介质，
要求 controller 统一同步回调；容量/块长/总字节需完整适配 VFS ABI。
offline 后拒绝新读取，移除只尝试一次且保留旧 inode tombstone，
不因 EBUSY 清零对象或重试移除同路径。详见 storage README。
Pi 4B 实际 BSP owner 已实现并包住根/Hub 诊断；存储调用、节点绑定、
热插拔及新增真机验收尚无，不能称为 USB 磁盘可用。

`CONFIG_USB_HUB` 使用独立 control callback，验证两段读取的 USB 2.0
Hub 描述符（1–31 个端口及完整 bitmap），提供 hub/port GET_STATUS、
逻辑 PORT_POWER、端口禁用和有界复位。复位要求独占已供电端口：
100 ms 稳定连接、清除旧变化位并读回、发 RESET、确认新的 C_RESET
和 ENABLE、清完成位、至少 10 ms recovery 后核对状态/速度。
真实单调时钟预算包含 control 回调耗时，倒退/失败和冻结时钟均有界
退出；失败不自动重发事务，结果只在成功发布。power ACK 不能证明
VBUS；ganged Hub 也保留独立的每端口逻辑 POWER 位。

`--xhci-hub-test` 是独立、默认关闭的板级诊断：配置主 USB 2.0 Hub
的默认 alternate 0，按 single-TT 配置 xHC，再对最多四个测试端口
上电/复位并读取子设备身份。protocol 2 只表示 multi-TT 能力，选择
multi-TT 还需要 SET_INTERFACE；本诊断不切换 alternate。
退出时逆序关闭子 slot、禁用测试端口、恢复并读回原逻辑 POWER 位，
之后关闭根设备及控制器。请求前记录可能发生的 power/reset 改动；
清理失败独立报告，不能由 DMA Halted 推断端口恢复成功。
不配置子设备、不递归 child Hub，也不发存储写入或设备类请求。
原 `--xhci-test` 仍不操作下游端口电源/复位。

```sh
./tests/usb/run_tests.sh
./tests/storage/run_tests.sh
./scripts/build_rpi4b_cli.sh --xhci-test
./scripts/build_rpi4b_cli.sh --xhci-hub-test
```

主机模型独立跟踪硬件 consumer cycle，覆盖 257 条命令、200 次控制
传输、command/EP0/event 环回绕、短包后 status、错误完成地址、停机
超时、DMA 范围和不支持的 context。
2026-12-18 新增三设备 1920 次交替控制传输、slot 关闭复用、20 种命令
故障/停机后重新初始化、4 种 EP0 故障隔离/数据保留、72 种初始
workspace CPU/bus 别名拒绝及新设备资源拒绝模型。实际 BSP 编排直接
编译，16 个场景验证五个根端口设备、全速包长更新、描述符异常、
按序关闭、停机失败后 watchdog 和对象保留。十份隔离错误实现均编译
成功且被断言拒绝。ARM64 `--xhci-test` 镜像已重建，尚未上板。

Hub 新增模型覆盖多层 route/最近和继承 TT/MTT/五跳边界/父先关拒绝、
8 种 Configure Hub/child Address 命令故障、故障父分支隔离。
端口库有 27 个状态/时间场景和 92 个事务故障注入；BSP 另有 23 个
实际编排场景，覆盖混合速度、空/四子设备、默认 single-TT、
电源写后失败、复位/描述符/EP0/关闭/停机异常、端口清理读回和失败
DMA 保留。13 份新增错误实现编译成功且被断言拒绝。
两种 ARM64 镜像均链接，无未定义符号；Hub 镜像包含实际新 API，
原根端口镜像不包含子设备工作区。均未上板，USB 状态仍为部分支持。

bulk 新增 FS/HS 两设备四个 endpoint 共 1028 次交替传输，含 0/1/
63/512/65536 字节、短包、环回绕和 HS Hub 后 FS child 的 route/TT；
10 类传输故障、8 类 xHC endpoint 配置故障、4 类 USB 配置故障、
复制/地址/包长/资源别名/越界拒绝、失败数据 CPU/bus 别名隔离，
以及 Disable Slot/Halt 失败保留 caller endpoint。13 份 bulk 错误
实现编译成功并被断言拒绝。两种 ARM64 镜像重新构建、符号存在且
无未定义符号；BSP 尚未调用 bulk API，未新增真机传输证据。

显式 pipe reset 模型新增 24 次成功恢复、4680 次恢复后 TD、
191 个转换阶段故障及 24 个预检/状态/TT 拒绝。覆盖健康 Running、
未完成 Running、Halted、Stopped，FS/HS、IN/OUT、single/multi-TT
和经 FS Hub 继承 TT；使用不同于 slot 的硬件 USB 地址验证 TT 请求。
同设备另一 endpoint 的 context/ring/对象及其他根设备保持独立；
每个故障再验证 Disable Slot/Halt 失败不释放。22 份错误实现编译后
被断言拒绝。两种 ARM64 镜像链接 `xhci_bulk_reset`，仍无 BSP 调用、
设备类或新增真机证据。

EP0 STALL 恢复新增 119 次成功会话，恢复后 15470 次控制传输和
10010 个 bulk TD；覆盖现有五种速度参数、Setup/Data/Status STALL、
31 个可能的 Setup 起点、Link 跨越、无 Data 阶段、最近/继承
single/multi-TT 与父子路径。336 个阶段故障包含成功完成但状态、
dequeue 地址低/高位或 DCS 错误；27 个预检/错配事件拒绝。Reset
单独保留旧请求的部分执行状态，只有 Set Dequeue 退役后才允许
覆写 ring；恢复不发新 Setup，不改其他 endpoint。每个故障均验证
Disable Slot/Halt 失败保留映射。26 份错误实现编译后被断言拒绝；
两种 ARM64 镜像链接新 API 且无未定义符号。速度参数模型不代表
完整 USB 3 或其他设备类已支持；本阶段仍未上板。

配置选择测试通过 68 个有效配置、101 个结构/支持范围拒绝、57 个
读取故障及 40000 份确定性畸形输入（按实际输入长度分配 ASan 缓冲）。
6 个组合模型经真正的 xHCI EP0 环读取配置、准备两个 endpoint，
再成功设置配置并完成 792 个 bulk TD，覆盖 FS/HS、single/multi-TT
和经 FS Hub 继承 TT；descriptor index=4、配置值=17、接口号=9
分别校验。22 份错误实现编译后被断言拒绝。两种 ARM64 正常镜像
构建通过，库包含新接口，但正常 ELF 因 BSP 未引用而未提取该对象；
另用相同链接输入、显式保留两个 API 的独立 ELF 验证链接且无未定义
符号。未将这个链接检查当作板级接入或真机证据。

本次按 U-Boot v2025.01 commit
`6d41f0a39d6423c8e57e92ebbe9f8c0333a63f72` 的 `xhci.c`、
`xhci-mem.c` 和 `include/usb/xhci.h` 核对 slot 命令、输出 context
布局及 EP0 Evaluate Context 语义，未复制其 GPL 源码。参考文件 SHA-256
分别为 `c315fa490f3337856d299c21c969933d43460035feb92c62f80de0e81479afdb`、
`7b8c61d799affcf25c38180d54ad4e21f8f6af2cd4ed68967ea15d71a92fd182`、
`62bc82c2e1fdf4a081f45aac0cf6902c3ff94bfd007c289ef66ac1ed6e680736`。

Hub 端口/等待语义另对照 USB-IF USB 2.0 规范第 7/9/11 章（本地 PDF
SHA-256 `d39698a33486c399124af92bd02e4f978fd9a836b5cf4e52e6e4633eb1d89f61`）；
single/multi-TT alternate 对照同一固定 U-Boot commit 的
`common/usb_hub.c`（SHA-256
`2cfe2d8cf3a6cec6c84bf3284ca07d9bf144710354aa6f61e848ebc672b645dd`）。
仅核对协议，未复制 GPL 实现。

bulk 的 endpoint 配置、USB 配置顺序和 Normal TRB 另核对 Intel
xHCI Requirements Specification Revision 1.2（May 2019）的
4.3.5、4.6.6、6.2.2/6.2.3、6.4.1/6.4.2，仍使用 xHCI 1.0 已有字段，
不表示支持所有 1.2 特性。PDF SHA-256：
`9257ca24f34bff08e6020623f707c788ca0f0df657aa713309ff489a68b1731e`。
pipe reset 另核对同一规范 4.6.6/4.6.8/4.6.9 的 Drop/Reset/Stop
状态与退役规则，以及 USB 2.0 11.24.2.3 的 CLEAR_TT_BUFFER
请求编码。仅核对协议，独立实现；未将规范支持范围扩大为实测范围。
配置规则核对同一 USB 2.0 9.4.3、9.6.3、9.6.5、9.6.6。后续
存储协议参考 USB-IF Mass Storage Class Bulk-Only Transport
Revision 1.0（本地 PDF SHA-256
`9137e8eefaf366ba32c7f081719a75a403c48004d47f4252ec36d711dda84a23`），
配置选择阶段只准备接口依赖；之后新增的 BOT CBW/CSW 与显式恢复
实现和边界见上文，后续已增加只读 SCSI/MSC，仍没有 BSP/真机接入。
EP0 恢复另核对 Intel 同一规范 4.6.8、4.6.10、4.10.2.1.2
及 USB 2.0 5.5.5/11.24.2.3；合法 GET_MAX_LUN STALL 依据 BOT
3.2。bulk 与 EP0 复用同一 TT 请求编码/预检，原 bulk 故障模型继续
通过。类 reset recovery 仍需先保证旧 host bulk TD 已停止，再按
BOT 的 class reset→IN clear halt→OUT clear halt 顺序协调。
这一 host 停止依赖现已由 `xhci_bulk_quiesce` 提供，核对同一 xHCI
4.6.9：Stop 保留 opaque TD 状态，部分 split transaction 在命令
完成前须停止；不能把它当作 Set Dequeue 或 Drop 的退役语义。
BOT 顺序依据同一 BOT Revision 1.0 5.3.4，现由 `usb_bot_reset` 调用，
尚未接入 BSP。

`test_xhci_bulk_quiesce.c` 的实际核心/独立模型通过 289 个配对会话、
37570 个恢复后 TD、467 个阶段故障、19 个拒绝及 19 份编译成功的
反向控制。覆盖 FS/HS、最近/继承 single/multi-TT、两管分别为健康/
部分执行超时/Halted/Stopped 的所有组合和两种停止顺序。延迟模型
的正向控制证实旧 TD 可在无新 doorbell 时继续 DMA；两管停止后，
class reset 期间没有旧 DMA，直到 Drop 才退役 cached TD。31 个
ring 起点、根/继承 multi-TT 各 33 轮连续恢复跨越 command/event/
EP0/bulk ring，实际 class reset→IN clear→OUT clear 与管道 reset
组合通过。故障覆盖两次停止、类 reset 和任一 pipe 的后续阶段；
失败不重放、保留 DMA 并验证 Disable Slot/Halt 失败不释放。两种
ARM64 镜像链接新 API；后续 BOT 已实际引用 quiesce，BSP/真机
调用仍未接入。

BOT/xHCI 组合模型通过 1035 个正常/十三种关系场景、532 个故障、
61 个拒绝，以及 29 份先编译再被断言拒绝的错误实现。840 条正常
命令覆盖 FS/HS、四种最近/继承 TT 拓扑、全部合法 LUN/CDB 长度、
零数据/512/65536、短包与填充、命令失败及 CSW 一次 STALL；另
195 个十三种关系/变体逐项核对。实际 xHCI ring 上编码/解码报文，
直接驱动 EP0、quiesce、pipe reset；没有用虚构回调替代 host 操作。
故障含 CBW/data/两次 CSW 的错配/ED/超时/残余、部分 TD、无效 CSW、
GET_MAX_LUN 和任一恢复阶段；显式恢复不重放，失败 Disable Slot/
Halt 保留对象。工作区/CPU 输出别名、配置/class/归属、复制对象、
BUSY 重入和 tag 回绕也有断言。两种 ARM64 库/正常镜像构建通过；
正常 ELF 尚未提取 BOT 对象，另存显式保留三个 BOT API 的独立 ELF，
实际链接无未定义符号，没有替换正常镜像或上板。

此后只读 SCSI 公共模型 1426 个场景和实际 SCSI/MSC/BOT/xHCI
组合 117 个场景、719 条命令链通过 ASan/UBSan；24 份编译成功的
反向控制均被断言拒绝。覆盖 1/512/520/4096/65536 字节块、CAPACITY16、
READ10/16 地址/计数边界、CPU staging、sense 和显式恢复后的重新探测。
完整 USB 回归及两种 ARM64 库/镜像通过。独立保留 MSC/SCSI/BOT
API 的 ELF 链接无未定义符号，正常 BSP 仍未提取这些对象。

后续只读 block/VFS 模型四组各 83 个场景通过（32/64 位 ABI，
有/无 pseudofs operations）；实际 block/SCSI/MSC/BOT/xHCI 各 ABI
30 个会话、145/185 条 wire 命令通过，保持共享 owner 且验证实际
模型中 xhci_stop/transport poison 后的旧 inode 回调。19 份编译成功的错误实现
被两个 ABI 的断言拒绝，四种非法驱动配置拒绝。两个隔离 ABI 的
ARM64 库/ELF 构建和独立保留 11 个 API 的 ELF 链接通过；正常 ELF
仍未提取这些对象，没有板卡镜像生成或真机证据。

2026-12-17 Rev 1.4 Pi 4B RAM 诊断通过：VL805 xHCI 1.0、31 个
scratchpad，枚举并配置板载 VIA Hub `2109:3431`，读取四个下游端口
状态 128 次，执行 128 条 No-op，最后 `stopped=1`。当时没有下游
连接设备。原 SD 启动已恢复且启动区 CRC 未变；详细证据见
[硬件指南](../../docs/rpi4b-hardware.md)。

Pi 4B 根/Hub 诊断现由常驻 `raspi4b_xhci_owner` 统一串行，控制
回调要求同一 task 持锁。270 个锁场景、实际 owner/block/SCSI
两个 ABI 组合、12 份编译成功的反向控制通过；正常根/Hub ARM64
ELF 已实际链接 owner，未新增存储 BSP 或真机路径。unlock 失败
先在禁止调度期间隔离，再唤醒等待者，故障后不猜测重试释放。

后续默认关闭的 `CONFIG_RASPI4B_USB_STORAGE_SESSION` 提供独立 BSP
只读会话 helper，显式端口、VID/PID、configuration descriptor index、
interface、LUN 和上游供电额度；额度不足不会准备 endpoint 或选择配置。
私有 4 KiB control DMA/CPU 描述符、两条独立 bulk ring、CBW/CSW/
64 KiB data/scratch DMA、独立 CPU SCSI staging/read/reference 均常驻。
先核对身份/完整配置，准备两管，再 SET_CONFIGURATION，绑定 BOT/MSC，
probe 后将首末逻辑块各读两次，逐字节比较并输出 CRC32。仅显式提供
独立期望 CRC 才报告 expected_crc_match，重复一致不能证明介质内容正确。

144 个实际 helper/owner/config/SCSI/MSC/BOT/xHCI 组合会话、750 条
wire 命令及共用 DMA 换算4242个边界模型通过 ASan/UBSan。失败后不
自动 reset、重放或取消配置，EP0 首次提交起即保留全部会话，须原 slot
成功关闭或 Halt 后显式 retire，失败不能只凭 bulk 指针为空就复用。
该 helper 阶段没有启动调用或端口/watchdog 编排；其后接入的独立入口
如下，仍没有块节点或 USB 存储真机证据。

`xhci_port_power()` 按 xHCI Revision 1.2 §5.3.6/§5.4.8 的 PPC/PP
语义，只改变指定根端口的逻辑 PP，保留 RWS、不确认 W1C/PED/PR，
20 ms 后读回。实际变化要求 PPC，拒绝该根下的活动设备、全1读值和
过流/过流变化；错误也可能已改变电源，调用者必须保留原快照。
PP 不代表 VBUS 电气隔离或供电授权。87个场景验证5端口/双方向/
写丢失/读回错误、其他端口与 W1C 保留。

`xhci_port_change_read/clear` 读取单个根端口的 CSC/PEC/PRC/PLC 等
PORTSC change 位；clear 只允许调用方明确确认的 W1C 集合，拒绝
活动 slot、过流/过流变化，写入时保留其它只读链路和状态字段，
写后回读确认目标位消失。未确认的其他 change 位保留给后续观察，
不自动完成设备移除、重连或端口复位。241个场景覆盖5端口、清除
子集、写丢失/读回错误、过流拒绝和其他端口隔离；尚无真实拔插、
设备重枚举或 xHC IRQ 验收。

Pi 4B `--usb-storage-test` 现显式绑定 root、可选板载 Hub 的直接 child、
VID/PID、configuration descriptor index、interface、LUN 和已确认的
供电额度。两个 PCIe 检查成功后才进入共享 owner/15秒 watchdog，
不先执行广泛端口枚举。父 Hub 限定 HS single-TT 的
`2109:3431`；USB 2.0 §11.23.1 的 device protocol1/interface protocol0
及25字节标准配置被严格核对，尚待板上完整描述符核对。需要改电源
时只接受独立端口供电；成组供电/无切换能力仅在已供电时允许无电源
请求地测试，保留的供电编码拒绝。
child close→选定端口 disable/逻辑电源核对→root close/PP核对→
Halt→retire 后才停 watchdog；失败保留资源/故障直到外部复位。

新增173个实际 BSP/Hub/helper/config/SCSI/MSC/BOT/xHCI场景、
280条 SCSI wire 命令，54个实际启动入口场景及18份编译成功反向
控制通过。CRC/仅重复读取两种专用 ARM64 ELF 已实际链接这些对象，
无未定义符号，原 root/Hub 镜像重建通过，既有 RWX 告警仍在。
还须真机 bulk/介质校验与恢复；interrupt 的 BSP/设备类集成及其他
错误处理、isochronous、键盘、IRQ、热插拔、USB-C 和完整 USB 3 等
支持继续未完成。

后续OS输入依赖已补至 [drivers/input](../input/README.md)：默认关闭的
`INPUT_EVENT_DEV` / `USB_HID_INPUT` 提供标准keyboard/mouse字符事件上层和
显式US level-one X11/相对鼠标转换。checked enqueue在任一读者队列满时
不发布任何一份，worker应持有当前CPU事件、释放USB owner后再投递；不能
重放USB报告或提前消费下一事件。两种wheel ABI、256数值映射、100轮双阻塞
读者竞态、17份反向控制、完整USB/config回归和两种ARM64库/ELF/镜像及
独立12 API ELF通过；正常BSP仍未调用/注册输入节点，没有worker或新真机。


## OS 常驻输入 worker 的接入边界（2026-12-19）

`drivers/input/usb_hid_inputdev` 现提供默认关闭、显式配置的keyboard或mouse
节点/私有worker。两种ABI各18个LS/FS/HS root/TT实际helper/owner/class/xHCI
组合、4个wire失败及2个close/Halt隔离失败通过，真实输入上层加锁时均已
释放USB owner。队列满保留CPU事件，close后排空旧输入、生成并排空释放、
最后retire；未绑定失败open的ENODEV按无class输入处理，DMA仍须独立退役。
指定端口引擎现拆成内部open/close-hardware/finish，原诊断入口行为保留。
这不是BSP常驻启动绑定；仍需PM watchdog多客户端协调，避免raw USB接口
与WLAN的`/dev/watchdog0`互相停保护，然后才接实际端口/电源/guard回调。
具体API和限制见[输入驱动说明](../input/README.md)。没有新增真机证据，
完整USB3、USB-C/OTG、非boot/isochronous、IRQ/热插拔仍未完成。

## xHCI 主中断器寄存器管理（2026-12-24）

`xhci_take_event`继续以轮询方式推进事件环；新增的
`xhci_interrupter_enable`、`xhci_interrupter_disable`和
`xhci_interrupter_acknowledge`只管理主中断器（index 0）的`IMAN.IE`和
`IMAN.IP`。enable/disable只切换`IE`并在写后读回核对；acknowledge只对已
置位的`IP`写1清除，没有pending时返回`-EAGAIN`而不写寄存器。三者都不改
`IMOD`、`ERST`、`ERDP`或事件路由，也不分配/确认PCIe INTx或MSI。

`test_xhci`模型覆盖启用/重复启用/禁用、IP确认及未pending拒绝、读错误、
写丢失和读回失败；4份反向控制确认IP检查、IE切换、acknowledge保留IE和
读回验证。完整USB回归通过，仍无真实VL805/PCIe中断路由、GIC投递、xHC
IRQ处理或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
