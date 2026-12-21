# HCI H4 编解码核心

`hci_h4.c/.h` 为本项目 Apache-2.0 独立实现，通过默认关闭的 `CONFIG_HCI_H4`
构建。UART H4 指示符、Command/Event 头、命令操作码及 Command Complete/
Status 布局依据 Bluetooth Core Specification Vol.4 Part E；并以本地固定
Linux 6.6.0 的 `drivers/bluetooth/hci_h4.c`、`h4_recv.h`（GPL-2.0）交叉
核对，不复制或链接上游源码。

`hci_h4_encode_command` 先验证参数长度、输出容量、指针回绕和输出别名，
再编码 `01 | opcode_le16 | plen | parameters`；最大参数 255 字节，失败不
修改输出。事件解析器只接受 H4 Event 指示符 `0x04`，按 event/plen/payload
逐字节推进，长度零可立即完成，未知指示符会清空状态并返回 `-EPROTO`。
完成的 Event 必须调用 `begin` 后才能解析下一包，不静默续接或丢弃部分包。

Command Complete 只接受 event `0x0e`、至少 4 字节且 opcode 精确匹配：
`num_hci_command_packets/opcode/status` 与其余 return parameters 分开发布；
Command Status 只接受 event `0x0f` 的固定 4 字节布局并精确匹配 opcode。
非零协议状态作为数据返回给上层策略，codec 不把它伪装成传输错误；错误
opcode 返回 `-EAGAIN` 且结果不变。

`tests/bluetooth/run_tests.sh` 覆盖命令长度/字节序/最大参数/重叠输入、
事件全部分割位置/零长度/最大负载/未知指示符、两种响应畸形长度、错误
event/opcode 和失败输出不变。12 份错误源码均编译成功并被断言拒绝；
配置隔离及 ARM64 真实库/普通镜像/强制五 API ELF 通过。尚无 UART 命令/
事件事务、ACL、异步事件策略、固件下载或真实控制器验收。

## 有界 HCI 命令事务

`hci_transport.c/.h` 通过默认关闭的 `CONFIG_HCI_TRANSPORT` 构建并依赖
`HCI_H4`。调用者提供有界写、每次一字节有界读和微秒时基；初始化不访问硬件。
`exchange` 把一条 Command 编码后写入，再在同一个 1..1000000µs 绝对期限内
逐字节收 Event，写耗时和最后到达的字节也计入期限。

Complete/Status 只有在 event 类型、长度和 opcode 精确匹配后才发布；非零
HCI status 仍是已收到的协议响应，由上层决定错误处理。其他完整事件交显式
回调处理，无回调则拒绝，不静默丢弃异步状态。返回参数暂指向 transport
内部解析器，只保证到下一次 exchange/reset 前有效。

写失败、读失败、畸形包、超时、错误回调或未匹配事件都会锁存 FAULT，后续
交换直接拒绝，禁止在部分响应仍可能留在串口时自动重试/重放。只有 owner
确认底层已停稳并排空后才能 `clear_fault`；注销也要求无故障。该层没有 ACL、
事件队列、命令重试或 UART 适配器接线，不能当作完整控制器。

主机测试覆盖 Complete/Status/非零状态、异步回调、无回调拒绝、写耗时、
最后字节恰好到期、部分事件超时、写/读/解码失败、FAULT 阻止重试、排空后
清除、注销和参数边界。10 份错误源码均编译成功并被断言拒绝；配置隔离及
ARM64 真实库/普通镜像/强制四 API ELF 通过。尚无真实 UART 事务、固件下载
或控制器验收。

## 控制器 Reset、能力与身份发现

`hci_controller.c/.h` 通过默认关闭的 `CONFIG_HCI_CONTROLLER` 构建，只发送
Reset `0x0c03`、Read Local Version `0x1001`、Read Local Commands `0x1002`、
Read Local Features `0x1003`、Read Buffer Size `0x1005` 与 Read BD_ADDR
`0x1009`。所有命令都必须收到同 opcode 的 Command Complete、状态为零且返回长度严格
符合规范；Command Status 不作为成功完成，非零状态映射 `-EIO`，畸形或截短
响应映射 `-EPROTO`。

Local Version 严格解析 8 字节：HCI version、小端 HCI revision、LMP version、
小端 Broadcom manufacturer 和 LMP subversion。Supported Commands 与 Local
Features 原样保存 64/8 字节位图；Buffer Size 验证 7 字节并解析小端 ACL MTU、
SCO MTU、ACL/SCO packet count。BD_ADDR 严格复制 6 字节线序。
失败不发布输出；异步事件仍只经显式回调。这还不是控制器初始化完整流程，
没有 capability 策略、厂商固件或连接能力；绑定真实蓝牙 UART 的适配器已有
独立主机模型，但尚未在 boot/HCI 流程或真机运行。

主机测试覆盖六个正常响应、非零状态、Command Status 拒绝、截短/超长响应、
错误 opcode 与传输 FAULT、大小端字段、异步回调、失败输出不变及空参数。
14 份错误源码均编译成功并被断言拒绝；ARM64 真实库/普通镜像/强制十 API ELF
通过。尚无真实控制器或真机证据。

## Broadcom HCD/minidriver 补丁下载

`hci_bcm_patch.c/.h` 通过默认关闭的 `CONFIG_HCI_BCM_PATCH` 构建，接受调用者
提供的外部许可 HCD/minidriver 字节。记录格式对照 Linux 6.6 `btbcm.c`
（GPL-2.0）协议行为独立实现：每条记录为小端 opcode、u8 参数长度与参数，
没有 H4 指示符。项目不打包固件，也不关闭许可证约束。

发送任何硬件命令前先遍历完整 blob，拒绝空输入、回绕、截短记录、参数越界
或超过1..4096条上限；畸形尾记录不会留下部分下载。下载先发 Download
Minidriver `0xfc2e`，成功 Command Complete/status0 后等待50ms，再逐条发补丁
命令，每条独立使用1..1000000µs绝对期限并要求匹配 Complete/status0；全部成功
后等待250ms。任何错误立即停止，不延时伪装成功、不重试或重放，transport
FAULT保持锁存。

主机测试覆盖多命令 blob、每个截断位置、合法命令边界、数量边界、Start/补丁
状态错误、Command Status拒绝、写序列/参数、50/250ms延时和失败不改硬件。
9份错误源码均编译成功并被断言拒绝；配置隔离及ARM64真实库/普通镜像/强制
两API ELF通过。尚无许可HCD输入、BCM型号选择、固件需求判断、下载后Reset/
版本复核或真实控制器。

## BCM4345 UART 初始化顺序

`hci_bcm_bringup.c/.h` 通过默认关闭的 `CONFIG_HCI_BCM_BRINGUP` 构建。它不
内嵌文件或自动选择，调用者提供已许可的 C0/C5 patch 和对应型号。先完整
验证patch，再Reset并等待100ms；Local Version必须为Broadcom manufacturer
15且LMP subversion精确为`0x6119`(BCM4345C0)或`0x6606`(BCM4345C5)，patch
型号不符则在发送Download前返回`-EACCES`。

匹配后执行已验证的50/250ms下载流程，再次Reset/等待100ms并核对型号未变，
最后读取BD_ADDR。只在整个序列成功时发布前后版本、型号、地址和补丁命令数；
传输/协议错误保持已有FAULT语义，不绕过、不重试。器件的HCI revision不同
不能单独当作型号变化。

主机测试覆盖C0/C5两条正常序列、延迟与写序列、损坏patch零硬件动作、型号
不匹配、非Broadcom/未知型号、补丁首命令失败、补丁后型号变化和参数边界。
6份错误源码均编译成功并被断言拒绝；配置隔离及ARM64真实库/普通镜像/强制
一API ELF通过。尚无boot调用、真实设备UART、许可固件嵌入或真机结果。

离线核对到Ubuntu `bluez-firmware 1.2-7` 的`BCM4345C0.hcd`（57622字节，
SHA-256 `c723c903655086c9f3a1de94a291f495a0f087f1ee6d3ee7bc4c558497aae7bc`）
可由当前校验器接受，共291条命令；其Debian copyright要求保留BlueZ/Broadcom
及Cypress许可声明。文件仅在`/tmp`解包检查，未安装、未打包、未发送到硬件。

## 外部 HCD 资源生成

`scripts/prepare_bcm_hcd_resources.py`只接受明确文件名`BCM4345C0.hcd`或
`BCM4345C5.hcd`，按记录边界遍历全文件并要求1..4096条命令及1MiB以内大小。
许可文本须为UTF-8、非空并同时含BlueZ/Broadcom、Cypress和BCM固件声明。
失败不创建输出目录。成功输出原始`hcd.bin`、`firmware-license.txt`、含路径/
哈希/型号/命令数的`manifest.json`和只读`resources.c`；生成的全局资源带
型号/subversion、命令数、HCD哈希、内嵌许可和数组长度。

`CONFIG_RASPI4B_BT_FIRMWARE_RESOURCE`默认关闭，只编译显式CMake传入的生成源，
缺源即配置失败。它只嵌入资源，不创建总线、不选择型号、不上电或发送命令。
4个Python单元测试覆盖C0/C5、错误文件名、空/截短/超限HCD、缺许可声明和失败
不发布；实际外部C0与Debian许可生成并由ARM64配置编译，普通默认镜像仍无
固件或蓝牙入口。尚无自动文件选择/CLI参数、启动消费者或真机下载。

HCI H4现在同时提供ACL数据包编码与接收解析：wire头为指示符`0x02`、
12位handle、2位PB/BC与16位小端数据长度。编码支持0..1021字节、重叠输入，
对handle/PB/BC/长度/容量/别名预检且失败不改输出；解析器逐字节验证长度，
声明超过1021字节返回`-ENOSPC`，未知指示符重置并报错，完成后必须begin。
这仍不是ACL分片重组、L2CAP或调度器。

ACL扩展使H4测试覆盖19份编译成功并被断言拒绝的错误源码；ARM64真实库/
普通镜像/强制八API ELF通过，普通镜像无H4入口。尚无真实ACL包、连接或协议。

传输层现在按H4指示符分流Event与ACL：`exchange_mux`允许Command等待期间
通过ACL回调交付数据，旧`exchange`对ACL保持`-EPROTO`；`poll`在绝对期限内
接收一个完整Event或ACL。空闲时超时返回`-ETIMEDOUT`且不锁存FAULT，已
消费指示符的部分包超时、I/O/协议/回调失败则锁存FAULT。最迟一个回调须
非空，未提供对应类型回调的数据不静默丢弃；回调指针只在本次transport调用
内有效，完成后解析器复位。

新增模型覆盖Command中ACL交错、旧接口拒绝、Event/ACL连续poll、空闲后再
接收、部分ACL超时、回调失败、未允许包型、最后字节到期和参数边界。传输层
16份错误源码均编译成功并被断言拒绝；ARM64真实库/普通镜像/强制六API通过。
尚无持续接收worker、流控额度、分片重组、L2CAP、连接或真机包。

## ACL到L2CAP分片重组

`hci_acl_reassembly.c/.h`通过默认关闭的`CONFIG_HCI_ACL_REASSEMBLY`构建。
常驻对象维护4个连接槽，按handle接收PB0/2起始片、PB1续片及PB3完整片；
首片可短至1字节，长度在累计到L2CAP前两字节后解析，总PDU含4字节L2CAP
头，限制2048字节。同一handle的新start清除旧未完成片；不同handle可交错。

只在长度完全匹配时发布handle、CID、负载指针/长度和总PDU长度。错序续片、
零长度续片、声明不足/超限、续片溢出、无效PB、错误完整片及无空槽均拒绝；
受影响handle清除，其他槽保持。结果负载指针指向常驻槽并保持到该槽被复用；
该层不解析L2CAP信令、CID路由、连接表或流控。

模型覆盖单/多片、PB0/2/3、1字节起始、四handle交错和新start替换；错误覆盖
无槽续片、零续片、超长声明/续片、空start、槽饱和、坏PB和输出不变。8份
错误源码均编译成功并被断言拒绝；配置隔离及ARM64真实库/普通镜像/强制两API
ELF通过。尚无L2CAP、流控/连接或真机数据。

## L2CAP基础帧和信令解码

`l2cap_basic.c/.h`通过默认关闭的`CONFIG_L2CAP_BASIC`构建。它把ACL重组结果
校验为L2CAP基本帧，仅在total恰为4字节头加payload时发布CID和负载；信令
解析只接纳CID 0x0001的载荷，可连续遍历多个Code/Identifier/Length命令，
精确边界结束，头截短或Length越过帧一律拒绝。

类型化解码严格要求命令code和固定/最小长度：Connection Request PSM/SCID、
Connection Response中的DCID/SCID/result/status、Configure Request/Response
的CID/flags/result/可变选项、Disconnection字段均按小端解析。错误code返回
`-ENOMSG`，畸形返回`-EPROTO`且不修改输出；选项指针别名输入。该层现在包含基础帧与常用信令编码，但尚无
通道管理、选项协商、ERTM/LE credit流控、连接状态机或真机。

模型覆盖帧字段、三条混合信令、所有类型字段/选项、错误code、截短/超长、
非信令CID、边界和失败输出。9份错误源码均编译成功并被断言拒绝；配置隔离
及ARM64真实库/普通镜像/强制八API ELF通过。尚无L2CAP信道状态或连接。

补充编码：`l2cap_basic_encode`生成Length/CID基本帧，`l2cap_signaling_encode`
生成Code/Identifier/Length/Data，连接请求/响应、配置请求/响应、断连提供
类型化编码。16位长度、容量、回绕、输出长度别名先于写入检查，重叠负载先
move再写头，失败不改输出。编码测试与解码往返覆盖所有命令、选项、错误容量
和坏指针；总17份错误源码均编译成功并被断言拒绝，ARM64强制15 API通过。
仍无通道管理或连接状态机。

## HCI ACL 完成包与额度记账

`hci_flow_control.c/.h`通过默认关闭的`CONFIG_HCI_FLOW_CONTROL`构建。它严格
解析`Number Of Completed Packets`事件`0x13`：事件长度必须恰为`1+4*N`，
条目数为1..63，每个handle只允许12位，完成数按小端读取。错误事件、零
条目、长度不符、高位handle、容量不足或坏指针失败时不修改输出。

常驻对象按最多8个handle槽记账，总包额度为1..65535。`reserve`同时检查
全局可用额度和单handle的16位累计值，所有检查成功后才创建槽或扣减额度；
`complete`先在快照上核验整条事件的已知handle、重复条目累计与pending，
全部成功后一次发布pending和归还额度，未知handle、超量完成或畸形条目都
不会留下部分更新。`pending`只读查询；`forget`只在pending为零时清除槽，
否则返回`-EBUSY`。该模块只表示packet-based ACL额度，不把block-based
flow当成兼容，也没有接入异步事件回调、传输调度、完成包关联或连接生命周期。

主机测试覆盖1/63条目与12位上下界、小端字段、错误事件/长度/容量/高位
handle、额度不足、槽满、计数溢出、重新初始化、未知/重复handle、整包
回滚、pending查询和busy清除。14份错误源码均编译成功并被断言拒绝；默认
关闭、完整蓝牙回归、配置隔离和ARM64真实库/普通ELF与镜像/强制六API ELF
通过，强制ELF无未解析符号，普通镜像无流控入口。尚无真实ACL完成事件、
发送排队、真机固件下载或连接验收。

## 受额度约束的 ACL 发送调度

HCI transport增加`hci_transport_send_acl`：在同一传输后端的1..1000000µs
期限下编码并写出一个H4 ACL包；它不读取也不等待完成包事件。非法frame在
写前拒绝；传输已故障返回`-EUCLEAN`，写失败立即锁存FAULT，禁止之后重放。

`hci_acl_tx.c/.h`通过默认关闭的`CONFIG_HCI_ACL_TX`构建，并依赖
`HCI_FLOW_CONTROL`与`HCI_TRANSPORT`。调度器拥有4个常驻PDU槽，每个handle
同时只保留一个1..2048字节PDU；排队时复制负载。`send_one`每次最多发送一个
分片，按MTU 1..1021轮转handle，仅有完成额度时才预留1包。未分片PDU使用
PB3，多片首片使用PB2、后续片使用PB1，广播位保持0。没有额度或待发字节时
返回0且不报故障。一次写成功消耗1额度；失败保留未知线状态并锁存FAULT。

`complete_event`同时核验调度槽的已发与已确认计数及完成额度记账，整条事件
通过后才更新两者。重复handle累计、未知/未活动handle、超过已发包数和畸形
事件均不留下部分状态。只有全部字节已写出且全部分片都确认后才清除槽并释放
对应流控槽；较早确认不会提前复用缓冲。`receive`把该处理接到真实transport
poll：`Number Of Completed Packets`总由调度器消费，其他Event和ACL分别交显式
回调。空闲超时保持健康；部分包超时、协议/回调/传输失败则锁存FAULT。

模型直接组合真实transport、H4、流控和调度器，覆盖三片分装、PB/BC、MTU、
额度耗尽后接收归还、最后一包确认与同handle复用、4槽满、同handle重复排队、
两个handle轮转、未知/重复完成、整事件回滚、未写完不退役、Event/ACL分流、
空闲与部分超时、写失败不重放和全部参数边界。17份错误源码均编译成功并被
断言拒绝；完整蓝牙回归、配置隔离及ARM64真实库/普通ELF与镜像/强制七API
ELF通过，强制ELF无未解析符号，普通镜像无发送调度入口。目前每个handle只有
一个在途PDU，没有持续接收worker、故障重建/恢复、L2CAP通道队列、boot绑定
或真机包验收。

`hci_acl_tx_reset`提供显式owner停机重置：仅在控制器已停止并排空后丢弃全部
排队/在途PDU，重新初始化流控额度，不触碰transport FAULT或硬件；
`hci_acl_tx_recover`只允许调度器或transport已经锁存FAULT时执行同类清理。
真实`raspi4b_bt_hci`现已可选绑定调度器：使用Read Buffer Size的MTU和包数，
队列、单包发送和接收均复核同一设备健康状态。普通close在存在任何未确认PDU
时返回`-EBUSY`且不关闭设备；健康空调度器随设备→调度器→transport顺序释放。
`recover_close`只有设备完整停止、断电、恢复并释放成功后才显式丢弃调度状态、
清理transport FAULT并解绑，失败保留原绑定且不重放。适配器/重置新增10份
编译成功反向控制均被断言拒绝；完整蓝牙回归、配置隔离及真实BSP ARM64库/
普通ELF与镜像/强制六API ELF通过。尚无授权上板、boot常驻worker或真机ACL。

## 控制器事件与扫描配置命令

`hci_controller.c`新增六个标准配置命令，均沿用同一transport、绝对期限、
显式异步回调与FAULT语义：Set Event Mask `0x0c01`与LE Set Event Mask
`0x2001`各写8字节调用者掩码；Write Scan Enable `0x0c1a`只允许Inquiry/Page
两位；Write LE Host Support `0x0c6d`写LE/Simultaneous两个布尔位并拒绝没有
LE支持却要求simultaneous；LE Set Scan Parameters `0x200b`按小端写type、
interval、window、address type和filter policy；LE Set Scan Enable `0x200c`
写enable/filter-duplicate两位。

Scan Parameters写硬件前校验interval/window为`0x0004..0x4000`、window不大于
interval、type/address只允许标准值、filter policy只允许accept-all/whitelist。
六个命令都要求同opcode Command Complete、status0且无返回参数，Command
Status、非零状态、额外参数、超时或传输错误不伪装成功，也不自动重试。真实
`raspi4b_bt_hci`为六个命令提供设备健康门控转发。该层只实现命令编码和策略
边界，没有自动选择默认事件掩码、读取能力后组合初始化、LE连接或配对策略。

主机测试覆盖六个命令的真实H4请求字节、小端扫描字段、边界与非法参数、
status/Command Status/额外返回参数、设备故障门控和失败不写入。14份错误源码
均编译成功并被断言拒绝；完整蓝牙回归、真实BSP ARM64库/普通ELF与镜像/
强制十二API ELF通过，强制ELF无未解析符号，普通镜像无配置命令入口。尚无
真实控制器配置、扫描事件、连接或真机验收。

## 连接、断连与 LE 广播事件解码

`hci_events.c/.h`通过默认关闭的`CONFIG_HCI_EVENTS`构建。经典Connection
Complete要求11字节，解析status、12位handle、6字节BD_ADDR、link type
0..2与encryption 0/1；Disconnection Complete要求4字节并解析status/handle/
reason；Hardware Error严格为1字节错误码。非零status仍作为数据发布，便于上层
统一清理或报告，不伪装成传输故障。

LE Meta中的Connection Complete要求subevent1和完整19字节，解析小端handle、
role、address type/6字节地址、interval/latency/supervision timeout及clock
accuracy；非法role、地址类型或高位handle拒绝。LE Advertising Report要求
subevent2、1..25条报告并精确消耗至事件末尾；每条解析event/address type、
6字节地址、0..31字节数据和有符号RSSI，数据指针只别名本次解析的event载荷。
任何错事件/subevent返回`-ENOMSG`，截短/越界/尾随/非法字段返回`-EPROTO`，
容量不足返回`-ENOSPC`，所有失败都不修改输出或部分报告。

模型覆盖五种事件、非零协议状态、小端字段、12位handle、link/role/address
边界、空/3/31字节广播数据、25条最大报告、截短/尾随、容量不足、输出不变与
空指针。16份错误源码均编译成功并被断言拒绝；完整蓝牙回归、配置隔离及
ARM64真实库/普通ELF与镜像/强制五API ELF通过，强制ELF无未解析符号，普通
镜像无事件解码入口。尚无持续事件队列、连接状态机、报告筛选或真机扫描证据。

## 控制器组合初始化（调用者显式策略）

`hci_controller_initialize`按固定顺序执行Reset、Local Version、Supported
Commands、Local Features、Buffer Size与BD_ADDR，校验 ACL MTU为1..1021且
最大ACL包数非零，再从Local Features byte4读取LE Supported与BR/EDR Not
Supported。调用者提供8字节Event Mask、可选8字节LE Event Mask和LE Host
Mode（disabled/enabled/simultaneous）；没有LE能力时拒绝LE掩码或host写入，
没有BR/EDR能力时拒绝simultaneous，拒绝发生在任何配置命令写入之前。

能力匹配后依次发送Set Event Mask、可选LE Set Event Mask、可选Write LE
Host Support，并要求每条命令零状态、同opcode Complete与空返回；仅全部成功
才发布版本、命令/特征位图、缓冲区、地址、LE和BR/EDR布尔值。任何失败不发
布部分结果、不自动重试或回滚；命令错误可能已改变控制器掩码，因此恢复必须
走完整设备停机/复位，不能直接重放初始化。真实`raspi4b_bt_hci`提供设备健康
门控转发，调用者再用返回的ACL MTU/包数初始化调度器。

模型覆盖全部9条命令顺序、LE/BR-EDR组合、disabled/enabled/simultaneous、
可选LE掩码、MTU/包数及能力拒绝、零状态错误、写失败FAULT、输出不发布与参数
校验。14份错误源码编译成功并被断言拒绝；完整蓝牙回归及真实BSP ARM64库/
普通ELF与镜像/强制两API ELF通过，强制ELF无未解析符号，普通镜像无组合
初始化入口。尚无默认策略/配置持久化/boot调用、真实控制器或真机。

## LE 扫描会话与广播报告交付

`hci_le_scanner.c/.h`通过默认关闭的`CONFIG_HCI_LE_SCANNER`构建，依赖
`HCI_CONTROLLER`与`HCI_EVENTS`。初始化要求调用者策略实际提供LE事件掩码且
byte0 bit1置位，否则在任何线缆操作前返回`-EINVAL`；之后调用控制器组合
初始化，失败不发布scanner，成功后只保持ready、不自动开始扫描。

`start`依次写扫描参数与enable，只有两条都status0才进入scanning；失败保留
not-scanning状态且不重试。`receive`只在scanning时运行，完整Advertising
Report先在栈上解码为整组最多25条报告，再以单次回调交付；数据指针只在本次
回调期间别名transport。其他Event交显式回调；空LE Meta或畸形广播令transport
锁存FAULT，空闲超时则保持扫描与健康。`stop`已停止时无I/O返回0；停扫命令
失败保留scanning以便owner恢复；`uninitialize`优先报告transport FAULT，否则
拒绝在扫描中静默卸载。

模型组合真实controller/events/transport/H4，覆盖9条初始化命令、扫描参数/
enable顺序、双start拒绝、整组广播、其他事件、空载超时、start/stop错误状态、
回调/协议故障锁存、无LE掩码/能力、单例与参数校验。11份错误源码均编译成功
并被断言拒绝；完整蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF与镜像/
强制五API ELF通过，强制ELF无未解析符号，普通镜像无扫描会话入口。尚无持续
worker、连接发起、报告缓存/筛选、boot调用或真机扫描。

## LE 连接发起、取消与结果收敛

`hci_controller.c`新增LE Create Connection `0x200d`和Cancel `0x200e`。Create
写25字节参数，写前校验扫描窗口、filter/peer/own地址、interval
`0x0006..0x0c80`、latency`0..0x01f3`、supervision timeout
`0x000a..0x0c80`、严格supervision关系及CE长度；该异步命令必须返回
Command Status且status0，Command Complete或错误状态拒绝。Cancel要求同opcode
Command Complete、status0和空返回。

`hci_le_initiator.c/.h`通过默认关闭的`CONFIG_HCI_LE_INITIATOR`构建，绑定已
配置的健康transport，同时只跟踪一个尝试：start仅在Command Status成功后
进入PENDING并清除旧结果；cancel在IDLE/CANCELLING时幂等无I/O，只有Cancel
Command Complete成功才进入CANCELLING，失败保留PENDING。receive只在pending
状态消费LE Connection Complete，解码成功后返回IDLE并保存完整结果；仅
status0置connected，取消/失败result仍保留供上层判断。其他Event交显式回调，
空闲超时保持状态，协议/回调/I/O错误锁存FAULT并保留pending；uninitialize
要求空闲且transport健康。

模型覆盖25字节请求、所有范围/关系与标志拒绝、Command Status/Complete、
连接成功/错误/cancel结果、重复start、幂等/失败cancel、空闲超时、回调分流、
畸形terminal、FAULT及参数边界。23份错误源码均编译成功并被断言拒绝；完整
蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF与镜像/强制七API ELF通过，
强制ELF无未解析符号，普通镜像无连接发起入口。尚无持续worker、通用多连接
管理、GATT/配对、boot调用或真机连接。

## LE 连接槽与断连生命周期

HCI Link Control Disconnect `0x0406`写入handle/非零reason，要求Command
Status零状态；Command Complete、非零状态、非法handle/零reason均拒绝。
`hci_le_connections.c/.h`通过默认关闭的`CONFIG_HCI_LE_CONNECTIONS`构建，维护
最多4个成功LE Connection Complete handle槽，拒绝非零status、重复handle、
非法handle和满槽。

`disconnect`只对活动槽发命令，仅在Command Status成功后标记disconnecting；
缺失/重复请求或命令失败不改变槽。`receive`对追踪handle消费Disconnection
Complete：status0才释放槽，非零status保留连接并清除disconnecting；未追踪
handle与其他事件转显式回调。空闲超时健康，畸形事件/回调/I/O错误锁存FAULT；
`uninitialize`优先报告FAULT，否则拒绝仍有活动槽的卸载。该层保存最近断连
结果供上层清理，不自行释放L2CAP/GATT状态。

模型覆盖4槽/满槽、重复与非法handle、Disconnect设置与失败保留、成功/失败/
远端断连、幂等重复命令、超时、未追踪事件、回调、畸形事件和FAULT。16份错误
源码均编译成功并被断言拒绝；完整蓝牙回归、配置隔离及真实BSP ARM64库/
普通ELF与镜像/强制六API ELF通过，强制ELF无未解析符号，普通镜像无连接管理
入口。尚无持续worker、L2CAP/GATT清理、配对/boot调用或真机断连。

## ATT 固定信道基础 PDU 编解码

`att_basic.c/.h`通过默认关闭的`CONFIG_ATT_BASIC`构建，目标为LE固定CID
`0x0004`。`att_parse`只接受1..517字节，返回opcode与别名参数；未知opcode保留
供上层拒绝。类型化解码覆盖Error Response、MTU Exchange Request/Response、
Read Request/Read Blob Request、Read/Read Blob Response、Write Request/Command、
Notification/Indication；错误opcode为`-ENOMSG`、长度/MTU不合规为`-EPROTO`，
失败时不改变输出。

编码器生成上述基础PDU、Write Response与Confirmation。参数上限由总PDU 517
字节反推，Exchange MTU最小23；容量、指针回绕、输出长度别名、空非零负载、
最大边界和重叠负载均在写前检查，重叠数据先memmove再写头，失败不修改输出。
该层不包含GATT服务发现、handle数据库、长写/Prepare Write、订阅状态或事务
队列。

模型覆盖全部opcode/精确与最小长度、小端handle/offset/MTU、别名指针、
未知/错误opcode、最小MTU、最大517字节PDU、容量、输出别名、重叠输入和失败
输出不变。16份错误源码均编译成功并被断言拒绝；完整蓝牙回归、配置隔离及
真实BSP ARM64库/普通ELF与镜像/强制十七API ELF通过，强制ELF无未解析符号，
普通镜像无ATT入口。尚无GATT客户端事务、MTU状态机、配对或真机ATT包。

同一层现增加GATT发现所需的Find Information Request/Response
（`0x04/0x05`）、Find By Type Value Request/Response（`0x06/0x07`）与Read By
Type Request/Response（`0x08/0x09`）。请求校验start/end handle范围、UUID
2/16字节和无符号value边界；响应校验格式1/2的4/18字节记录整除、4字节
handle对整除、entry length非零且属性表整除。返回记录数组只别名输入，错误
opcode/长度/范围不修改输出；编码器复用安全前缀/负载移动，覆盖容量、别名、
最大517字节与失败输出不变。

累计27份错误源码均编译成功并被断言拒绝；完整蓝牙回归、配置隔离及真实BSP
ARM64库/普通ELF与镜像/强制二十八API ELF通过，强制ELF无未解析符号，普通
镜像无ATT入口。尚无GATT属性数据库、特征声明解析、发现事务、配对或真机。

## GATT MTU 端到端事务

`hci_acl_tx_sent`新增只读查询，用于判断handle的常驻PDU是否已全部写入transport
（流控完成包仍可为在途）。`gatt_client.c/.h`通过默认关闭的
`CONFIG_GATT_CLIENT`构建，绑定独占的ACL调度器与一个专用LE handle，本地MTU
限制23..517，初始化不发包。

`exchange_mtu`把ATT Exchange MTU Request编成L2CAP CID4帧并排入该handle，只有
IDLE且队列成功才进入SENDING并清旧结果。`pump`每次最多写一个ACL分片；全部
字节写出即转WAITING，不受完成包额度尚未归还影响。`receive`组合真实
scheduler/transport/重组/L2CAP/ATT：完成包事件由调度器消费，ACL分片进入
重组，只有完整CID4帧才解码。匹配Exchange MTU Response时取local/peer较小值
并成功收敛；匹配request-opcode的Error Response保留error code并收敛；其他
opcode、CID、畸形帧、错误匹配或回调失败进入FAULT并保持传输FAULT，不重试。

模型真实发送两片L2CAP/ATT请求、受1额度限制暂停/补额度继续、完成包归还、
两片响应重组、成功MTU协商、Error Response与重新发起、其他Event、空闲超时、
意外/错误CID/低MTU/错误匹配/畸形长度、坏续片、无回调、队列冲突和失败状态。
15份错误源码均编译成功并被断言拒绝；完整蓝牙回归、配置隔离及真实BSP ARM64
库/普通ELF与镜像/强制五API ELF通过，强制ELF无未解析符号，普通镜像无GATT
客户端入口。尚无持续worker、多事务队列、服务发现/订阅、配对或真机。

同一GATT客户端新增`discover_primary_services(start,end)`：经CID4发送ATT Read
By Type Request查询Primary Service Declaration UUID `0x2800`，一次完整响应
可发布1..8个服务声明。每条只接受UUID16的4字节或UUID128的18字节格式，要求
handle位于请求范围且严格递增；服务end handle由下一条start-1或请求end推导。
`Attribute Not Found`等匹配opcode的Error Response作为合法终止并保留错误码；
非预期opcode、非法entry length、越界/乱序、超过8项或畸形响应进入FAULT，
失败不发布部分service数组。

模型验证UUID16双服务区间推导、UUID128单服务、not-found、错误entry length、
9项超容量、越界/乱序、错误opcode与error匹配、范围参数，以及原有MTU/额度/
重组路径。GATT客户端反向控制累计23份全部编译成功并被断言拒绝；完整蓝牙
回归及真实BSP ARM64库/普通ELF与镜像/强制六API ELF通过，强制ELF无未解析
符号，普通镜像无GATT客户端入口。尚无服务/特征/描述符完整发现、
属性数据库、订阅、worker、配对或真机。

同一客户端增加`discover_characteristics(start,end)`，通过CID4 Read By Type
查询Characteristic Declaration `0x2803`，单次响应发布1..16个UUID16(7字节)
或UUID128(21字节)特征声明。每条解析declaration handle、properties、value
handle与UUID，要求handle在请求范围内、声明严格递增、value handle恰为
declaration+1且不超过end；匹配Error Response合法收敛，错误长度/越界/乱序/
value handle不符/超过16项或错误opcode进入FAULT，失败不发布部分数组。

模型覆盖UUID16双特征、UUID128单特征、not-found、错误长度/value handle/
范围/顺序/17项超容量/错误opcode/error匹配和范围参数，同时保留MTU与服务发现
路径。GATT客户端反向控制累计32份全部编译成功并被断言拒绝；完整蓝牙回归及
真实BSP ARM64库/普通ELF与镜像/强制七API ELF通过，强制ELF无未解析符号，普通
镜像无GATT入口。尚无属性读取/写入、描述符/订阅、worker、配对或真机。

同一客户端新增`discover_descriptors(start,end)`，经CID4发送ATT Find
Information请求，单次响应发布1..16个Format 1 UUID16或Format 2 UUID128
描述符。每条解析handle/UUID，要求handle位于请求范围且严格递增；匹配Error
Response合法收敛，错误格式/越界/乱序/超容量/错误opcode进入FAULT且不发布
部分descriptor数组。

模型覆盖Format 1双描述符、Format 2 UUID128、Attribute Not Found、错误格式/
范围/顺序、17项超容量、错误opcode/error匹配和范围参数，同时保留MTU/服务/
特征路径。GATT客户端反向控制累计39份全部编译成功并被断言拒绝；完整蓝牙
回归及真实BSP ARM64库/普通ELF与镜像/强制八API ELF通过，强制ELF无未解析
符号，普通镜像无GATT入口。尚无属性读取/写入、订阅、worker、配对或真机。

有效ATT MTU现按规范从23开始，只有成功Exchange MTU才提高到local/peer较小值，
后续事务不会重置；Error Response保持原有效值。`read_attribute(handle)`经同一
CID4/ACL事务发送Read Request，只接受Read Response或匹配Error Response。成功
响应长度必须同时不超过516和`mtu-1`，成功后把值和handle原子复制到客户端常驻
缓冲并发布READ_COMPLETE；过大/错误opcode/畸形帧/回调或传输失败进入FAULT，
不发布部分值。

模型覆盖默认23、成功协商48后读取47字节、超过`mtu-1`拒绝、默认MTU下小值
读取、Error Response、错误响应opcode、零/非零handle、BUSY/队列冲突与输出
原子性。GATT客户端反向控制累计47份全部编译成功并被断言拒绝；完整蓝牙回归
及真实BSP ARM64库/普通ELF与镜像/强制九API ELF通过，强制ELF无未解析符号，
普通镜像无GATT入口。尚无写入/长读、通知订阅、worker、配对或真机。

ATT层新增`att_decode_write_response`与`att_decode_confirmation`，两者只接受
对应opcode且精确无参数。`GATT_CLIENT`新增`write_attribute(handle,value,len)`：
value长度受516和当前`MTU-3`限制，编码后的Write Request及值复制到CID4/ACL
队列；等待期间不提前发布handle/length，只有空Write Response才原子发布
WRITE_COMPLETE及handle/length，匹配Error Response保留错误码但不发布字段；
错误opcode、带尾随参数的响应、超长请求或回调/IO失败进入FAULT。

模型验证默认MTU下20字节Write成功、21字节写入前拒绝，协商MTU后45/46字节
边界，请求字节、BUSY、错误响应、错误/畸形响应和字段发布原子性。ATT反向
控制累计29份、GATT客户端累计54份全部编译成功并被断言拒绝；完整蓝牙回归及
真实BSP ARM64库/普通ELF与镜像/强制十API GATT ELF、强制三十API ATT ELF通过，
强制ELF无未解析符号，普通镜像无相应入口。尚无长写/Read Blob、通知订阅、
worker、配对或真机。

同一客户端新增`read_blob(handle, offset)`单事务：经CID4发送ATT Read Blob
Request，只接受Read Blob Response或匹配Error Response；响应继续同时受516
与当前`mtu-1`限制，成功后原子发布handle/offset/value并给出
READ_BLOB_COMPLETE。错误opcode、过大/越界响应、回调或IO失败进入FAULT，失败
不发布部分值。该API只执行一段，不自动循环或维护长值；调用者可按offset推进。

模型验证offset小端编码、成功value/offset、Error Response、错误Read Response
opcode、默认MTU下23字节响应拒绝和BUSY/参数错误。GATT客户端反向控制累计58
份全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/
强制十一API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。尚无自动
长读循环、长写、通知订阅、worker、配对或真机。

`GATT_CLIENT`现有单槽常驻通知缓冲，可在空闲或请求SENDING/WAITING期间消费
ATT Notification/Indication，不打断当前事务。客户端校验handle非零、有效MTU
和516字节上限，保持indication标志与完整value；未clear/confirm前再收到通知
返回`-EBUSY`并进入FAULT，避免静默覆盖。`clear_notification`只释放单槽；
`confirm_indication`仅在IDLE且槽内为指示时排队ATT Confirmation，不提前清除，
队列成功后才清槽；pump在Confirmation全部写出后发布CONFIRMATION_SENT并回到
IDLE，不等待并不存在的响应。

模型验证空闲通知/指示、重复通知背压、clear、指示在普通Read事务等待期间到达
时不破坏结果、确认忙时拒绝、确认字节、pump收敛、超MTU与零handle拒绝。GATT
客户端反向控制累计65份全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP
ARM64库/普通ELF与镜像/强制十三API ELF通过，强制ELF无未解析符号，普通镜像无
GATT入口。尚无订阅自动发现/协议栈策略、持久队列、worker、配对或真机。

同一客户端新增`subscribe(descriptor_handle, notifications, indications)`，将
CCCD mask（bit0/bit1，可同时设置或0关闭）按小端写入ATT Write Request。等待
期间不改变已发布订阅状态；只有空Write Response才一次发布subscription handle/
mask/active，Error Response保留先前稳定订阅而不把失败写入当成生效。

模型验证Notification mask1、Indication mask2、双mask3、mask0关闭、Write Response
前不发布、错误响应保留旧订阅及真实CID4/ACL请求。GATT客户端反向控制累计69份
全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/
强制十四API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。尚无CCCD自动
发现、订阅持久化、通知队列、worker、配对或真机。

同一客户端新增两阶段长读：`read_long_start`发送Read Request并把首段写入
常驻长值；若长度恰为`MTU-1`且未满516，则发布LONG_READ_CONTINUE并保留累计
长度，否则立即发布LONG_READ_COMPLETE。`read_long_continue`只在请求结束后由
调用者按累计长度发送Read Blob，不在回调里嵌套排队，因此不会与旧ACL槽或完成
包竞争；短块、0字节块或达到516上限才将完整长值原子复制到value并发布完成。
错误或意外响应清除长读active且不发布部分逻辑值。

模型验证默认MTU下22字节满块→offset22 Read Blob→3字节短块收敛为25字节、
短首块直接完成、长处理中重复continue拒绝和handle边界。GATT客户端反向控制
累计76份全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF与
镜像/强制十六API ELF通过，强制ELF无未解析符号，普通镜像无GATT入口。尚无
自动持续worker、并发多长读、长写、配对或真机。

ATT层新增Prepare Write Request/Response `0x16/0x17`与Execute Write
Request/Response `0x18/0x19`。Prepare PDU严格解析/生成小端handle、offset和
0..512字节分段值，整PDU仍受517上限、容量、别名和失败输出不变约束；Execute
Request只接受flags 0(cancel)/1(execute)，Response只接受对应opcode且零参数。

模型覆盖Prepare请求/响应字节、handle/offset、零/最大512值、重叠输入、短头、
错误opcode/expected；Execute flags边界、空响应与错误长度。ATT反向控制累计36
份全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP ARM64库更新后的普通ELF/
镜像/强制三十六API ATT ELF与强制十六API GATT ELF通过，强制ELF无未解析符号，
普通镜像无相应入口。尚无GATT长写调度/最终提交策略、worker、配对或真机。

同一客户端新增可靠长写：`write_long_start(handle,value,len)`只接受IDLE且
无活动长读/长写，复制1..516字节并按当前`MTU-5`发送offset 0的ATT Prepare
Write Request。每个Prepare Write Response必须精确回显handle、offset、长度
和全部字节，成功后只累加已确认offset并返回LONG_WRITE_CONTINUE或
LONG_WRITE_READY_EXECUTE；不会在回调中自动发下一包。`write_long_continue`
由调用者按累计offset发下一段，全部分段确认后才发Execute Write flags=1；
`write_long_cancel`发flags=0。只有精确空的Execute Write Response才分别发布
LONG_WRITE_COMPLETE/CANCELLED并清除常驻长值；匹配Error Response保留错误码、
终止active且不发布完成，短/长回显、错误handle/offset/字节、意外响应、畸形
Execute Response或IO故障均进入FAULT并清除长写状态。活跃期间MTU、发现、普通
读写、长读、订阅和Confirmation等常规事务统一返回`-EBUSY`，通知槽仍可消费。

模型验证默认MTU下25字节拆为18+7、逐段真实CID4/ACL字节、回显后显式继续、
flags1提交、任意已确认阶段flags0取消、活跃IDLE时全部常规事务互斥、单段与
516字节/517 MTU边界（512+4）、短/长/改字节/错handle/错offset/错opcode回显、
Prepare/Execute Error Response不误报完成、畸形Execute Response、参数边界及
故障后清理。反向控制累计105份全部编译成功并被断言拒绝，其中新增29个长写
控制点；完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制十九API GATT ELF
通过，强制ELF无未解析符号，普通镜像无GATT入口。尚无持续worker/事件循环、
连接与配对加密、LE流控/ERTM、完整GATT数据库与自动策略、boot调用或真机证据。

新增默认关闭的`GATT_WORKER`协作式队列，绑定一个独占的健康GATT客户端，提供
8项有界队列和10类操作：MTU协商、服务/特征/描述符发现、属性读取、Read Blob、
普通写入、订阅、长读和可靠长写。每次`step`最多写一个ACL分片；写出后立即
返回，只有无分片可写时才接收一个在界包。长读/长写在确认结果后自动继续，
不嵌套回调也不重放；每项终端结果调用一次完成回调，序列号从1开始回绕并跳过
0。本地参数错误作为负status完成当前项，协议或传输故障保留GATT/调度器FAULT。
完成回调返回前不启动下一项，回调可以继续入队；重入`step`返回`-EBUSY`。

通知回调返回0即清普通Notification槽；收到Indication后会保留槽并自动排队
CID4 Confirmation，在下一次普通操作前完成发送，分片和额度不足时保持
confirmation_inflight。回调失败不清槽、不锁硬件故障，可显式重试；其他HCI
Event继续由调用者回调透传。模型验证全部操作顺序与真实CID4/ACL字节、队列满
与序列回绕、参数边界、Error Response、长读/长写自动推进、通知/分片
Confirmation、回调重入与入队、回调错误、信用耗尽及协议FAULT。45份错误实现
全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/
强制三十二API ELF通过，强制ELF无未解析符号，普通镜像无Worker入口。仍无OS
线程、多客户端/连接协调、配对加密、LE流控/ERTM、完整属性库或真机证据。

新增默认关闭的`HCI_LE_GATT_SESSION`，把显式控制器初始化、地址匹配扫描、停止
扫描、连接发起、连接跟踪、ACL调度、GATT客户端和Worker组成一个协作会话。
`start`在任何扫描命令前校验scan/connection范围、peer public/random地址及
23..517本地ATT MTU；扫描报告按address type与6字节地址精确匹配，旁路报告仍可
经观察回调看到。`step`依次执行SCANNING→CONNECTION_START→CONNECTING→
CONNECTED，每次最多推进一个受限阶段，不在扫描回调内嵌套控制命令。连接非零
terminal status回到IDLE；成功后从真实Read Buffer Size建立ACL额度，再绑定
GATT Worker，10类GATT enqueue转发到该Worker。

连接态通过新增纯事件入口`hci_le_connections_event`消费已收到的断连事件，
不再次访问transport；GATT Worker空闲且所有ACL分片确认后，远端断连会卸载
Worker/GATT客户端/ACL调度并回到IDLE，可重新扫描。活动GATT事务中远端断连
不尝试清理不确定的wire状态，而是进入FAULT并返回`-ECONNRESET`。显式disconnect
仅在队列、Confirmation和ACL槽全部静默时允许。新增
`hci_gatt_client_uninitialize`只接受健康空闲客户端，避免部分清理。

模型经真实初始化命令、Advertising Report、Create Connection Command Status/
Connection Complete、ACL CID4 MTU事务及Disconnect命令验证全生命周期；覆盖
错地址类型/字节不提前停止、目标匹配、失败连接回IDLE、观察者/停扫故障、
活动事务断连FAULT、空闲连接清理、参数前置拒绝和传输故障。30份错误实现全部
编译成功并被断言拒绝，完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制
四十九API ELF通过，强制ELF无未解析符号，普通镜像无会话入口。仍无OS线程、
配对加密、LE Credit/ERTM、多连接调度、完整GATT数据库、boot调用或真机证据。

新增默认关闭的`HCI_SMP_CRYPTO`，提供SMP所需的AES-128块加密、RFC 4493
AES-CMAC及Bluetooth Core密码工具箱`f4/f5/f6/g2/h6/h7/h8`。AES/CMAC区分原始
标准字节串与SMP 128位little-endian数值；f4/f5/f6/g2按Core字节序处理256位
坐标、128位nonce/随机数、public/random地址类型与wire-order地址，g2返回十进制
0..999999 passkey。所有输出先进入局部缓冲再一次性复制，允许与输入别名；空
消息CMAC合法，空指针和非法长度在写前拒绝，AES/CMAC key schedule与临时秘密在
返回前清零。

公式和官方向量依据Zephyr v3.7.0 Apache-2.0 `bt_crypto.c`及`test_bt_crypto.c`
（SHA-256 `09fae7190659797f276144bf93f1c96431a996dd54c145528adc664d83de0ff3`、`1a2d0cf01754a454ffbfdcacd1e6809023afe847e9daf3ab6fa2a44c82cd6950`）；AES-128/CMAC底层采用
Zephyr锁定TinyCrypt提交`1012a3ebee18c15ede5efc8332ee2fc37817670f`的BSD-3
`aes_encrypt.c`/`cmac_mode.c`/`utils.c`。文件置于`tinycrypt/tc_*`命名空间，
并把宿主标准头改为SinxOS类型/字符串接口，避免全局符号和类型冲突。

模型覆盖FIPS-197 AES、AES little-endian变换、RFC 4493空/16/40/64字节CMAC、
全部f4/f5/f6/g2/h6/h7/h8官方向量、空消息、输入输出别名、NULL/非法参数、
f5输出别名拒绝及失败输出不变。38份错误实现全部编译成功并被断言拒绝；完整
蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制十API ELF通过，强制ELF无未解析
符号，普通镜像无密码入口。尚无P-256 ECDH/密钥生成、LE Rand绑定、SMP PDU/
配对状态机、Confirm/DHKeyCheck、密钥分发/持久化或真机配对证据。

新增默认关闭的`HCI_SMP_ECC`（依赖`HCI_SMP_CRYPTO`），提供NIST P-256密钥生成、
私钥推导公钥、公钥验证和ECDH共享秘密。公钥为64字节大端X||Y且无`0x04`前缀，
私钥与共享秘密为32字节大端标量/x坐标；SMP小端转换留给配对层。私钥严格限制
1..n-1，公钥拒绝无穷点、坐标超域和不在曲线上，并按Core允许基点G。TinyCrypt
对标量d=1的退化路径由封装按定义返回G/远端x，其余操作仍使用固定实现。

RNG必须是调用者提供的密码学安全回调，返回0成功或负errno；默认POSIX
`/dev/urandom`后端已关闭。封装为每次生成或共享秘密临时绑定回调，成功、RNG失败
或算法失败后都清除TinyCrypt全局绑定；重入尝试返回`-EBUSY`。公开输出先写局部
缓冲后一次提交，拒绝生成接口的两段输出重叠，失败不修改调用者输出；TinyCrypt
临时RNG字、私钥、点乘局部量和结果、封装秘密均在返回前清空。P-256代码来自Zephyr锁定TinyCrypt提交
`1012a3ebee18c15ede5efc8332ee2fc37817670f`的BSD-2/3-Clause
`ecc.c`/`ecc_dh.c`（固定SHA-256 `b36b10bb...2fece3a`、`ef96bb74...5bdb05`），
重命名到`tc_`命名空间、采用SinxOS头，并补齐防优化清零。

模型覆盖RFC 6979 P-256固定私钥公钥、两方NIST ECDH交叉一致、基点G、d=1与
高位1边界、空/零/阶值私钥、无穷/变形公钥、输入输出别名、RNG成功/失败/重入、
失败输出原子性和内部绑定清除。25份错误实现全部编译成功并被断言拒绝；完整
蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制十四API ELF通过，强制ELF无未解析
符号，普通镜像无密码入口。尚无LE Rand绑定、SMP PDU/配对状态机、Confirm/
DHKeyCheck、密钥分发/安全存储、控制器Generate DHKey调用或真机配对证据。

新增默认关闭的`HCI_SMP_BASIC`，面向LE固定CID `0x0006`实现1..65字节SMP PDU
解析/生成，覆盖Pairing Request/Response、Confirm、Random、Failed、Encryption
Information、Master Identification、Identity Information/Address、Signing
Information、Security Request、Public Key、DHKey Check与Keypress Notification。
字段严格校验IO 0..4、OOB 0/1、AuthReq保留位与Bonding值、最大密钥7..16、密钥
分布低4位、Failed 1..15、Identity Address类型0/1、Keypress 0..3；Master EDIV
按小端解码/编码，其余密钥/摘要/nonce保持wire原始字节。未知命令留给上层拒绝。

类型化解码只接受精确opcode与长度，错命令返回ENOMSG，截短/尾随/范围错误返回
EPROTO且不修改输出。所有编码器在写前检查容量、指针回绕、输出/长度别名和固定
PDU大小，输入可重叠输出；失败保持输出与长度不变。Identity Address首轮ASan
发现实现仅分配7字节而正确总长为8字节，已修复并由编码/解码往返回归覆盖。

模型覆盖全部13种命令的字节往返、1/65与0/66解析边界、opcode/长度/尾随、所有
字段边界及保留位、Master EDIV、公钥x/y、输出容量/别名、输入别名、失败原子性
与输出长度别名。36份错误实现全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP
ARM64库/普通ELF与镜像/强制二十七API ELF通过，强制ELF无未解析符号，普通镜像
无SMP入口。尚无SMP事务状态机、L2CAP CID6绑定、控制器LE Rand/Encrypt/Generate
DHKey、密钥分发/安全存储、配对重试/降级策略或真机配对证据。

`HCI_CONTROLLER`新增LE密码与密钥管理命令：`le_encrypt`/`le_rand`要求匹配0x2017/
0x2018 Command Complete、零状态及精确16/8字节返回，失败不修改调用者输出；
`le_ltk_request_reply`/`negative_reply`发送0x201a/0x201b并要求状态零且回显12位
handle一致；`le_start_encryption`发送0x2019的handle/raw Random8/小端EDIV/LTK16，
`le_generate_dhkey`发送0x2026的64字节对端公钥，两者均只接受零状态Command
Status，异步结果由事件层交付。命令参数和返回保持HCI wire字节，不隐式主机端序
转换。

`HCI_EVENTS`新增Encryption Change `0x08`、LE LTK Request子事件`0x05`与LE Generate
DHKey Complete子事件`0x09`解码。Encryption Change校验12位handle和enabled0/1；
LTK Request解析handle、raw Random8与小端EDIV；Generate DHKey Complete精确保留
status与32字节DHKey。非零status保留给上层策略；错误事件/子事件为ENOMSG，长度、
保留位或handle错误为EPROTO且输出不变。

模型覆盖六命令完整H4字节、Command Complete/Status语义、LTK handle回显、截短与
尾随返回、失败输出不变及三事件解码。29份错误实现全部编译成功并被断言拒绝；
完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制九API ELF通过，强制ELF无未
解析符号。首次证据脚本漏开`HCI_EVENTS`，1048文件不完整构建已归档；补齐配置后
1049文件最终构建通过并校验清理。尚无把上述命令接入SMP配对状态的协调器、LE
Rand熵策略、密钥持久化/请求回调、Start Encryption后续流程或真机配对证据。

新增默认关闭的`HCI_SMP_INITIATOR`（依赖Basic/Crypto/ECC），以显式动作接口实现
LE Secure Connections central配对：`start`生成P-256密钥与本地nonce并输出Pairing
Request；`submit`只复制并语法校验一个SMP PDU，不调用加密或transport，因此可从
ACL回调安全调用；`step`在transport外执行密码运算并返回SEND_PDU、
CONFIRM_NUMERIC、START_ENCRYPTION、FAILED或WAIT，要求65字节输出缓冲。

配对按Pairing Response→Public Key→Confirm→Random→DHKey Check推进。方法表支持
Just Works、Numeric Comparison及LE SC Passkey Entry的local display/entry两方向；
OOB、对端不支持SC、要求MITM但任一方No I/O或没有合法方法组合时明确发送Pairing
Failed。Passkey Entry按20轮执行，每轮用新随机数计算`f4(U,V,r,0x80|bit)`，第20轮
后用最终Random派生f5 MacKey/LTK，f6的R携带4字节小端passkey。local display从RNG
无偏生成0..999999并在公开字段暴露；local entry要求配置`passkey_available`与
`passkey`，缺失时拒绝方法而非误报支持。Pairing
Request可请求responder的Identity/Signing密钥，Pairing Response只接受本地请求的
子集且拒绝Encryption Key、Link Key或本地未请求位。流程使用P-256 ECDH、f4确认
校验、f5派生MacKey/LTK、g2显示6位passkey、f6双向DHKey Check，并保留协商最小
加密密钥长度。成功后返回START_ENCRYPTION，LTK/密钥长度留在resident对象；失败
和完成均擦除私钥、nonce、DHKey、MacKey与确认值，MITM确认仅在CONFIRM_NUMERIC
后接受一次。对端Pairing Failed无回包收敛，本地协议错误返回对应Core reason。

模型中的真实对端策略独立计算密钥，验证Just Works/Numeric/Passkey双方LTK一致、
20轮Nonce/Confirm/DHKey Check字节、6位passkey与方向选择、无偏RNG首次拒绝重采样、
MITM方法表、拒绝/篡改、responder密钥请求/应答子集、RNG失败、输出容量和秘密擦除。
51份错误实现全部编译成功并被断言拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF
与镜像/强制九API ELF通过。尚无OOB、Encryption/Link Key或本地密钥分发、持久化、
Responder角色、并发连接或真机配对证据。

新增默认关闭的`HCI_SMP_CLIENT`（依赖Initiator/ACL TX/重组/L2CAP/Controller/
Events），在专用ACL handle上独占运行一次配对阶段。`start`通过重复HCI LE Rand
补齐P-256生成和nonce所需随机字节，再把Pairing Request编码为CID6 L2CAP帧交给
ACL调度器。`step`每次处于SENDING时至多写一个ACL分片，否则最多接收一个HCI包；
完整CID6帧进入独立重组器后复制给Initiator，密码动作在transport轮询外执行并
返回SEND_PDU、CONFIRM_NUMERIC、START_ENCRYPTION、ENCRYPTED或FAILED。

公开key交换期间共享秘密的侧信道随机数同样来自HCI Rand。本地协议失败产生的
Pairing Failed经CID6发送，最后一片写完后才发布FAILED；对端Pairing Failed无回包
直接失败。Initiator完成后先等待自己的ACL槽退役，再以全零Random/EDIV和派生LTK
发LE Start Encryption；仅matching handle且status0/enabled1的Encryption Change
进入ENCRYPTED；若协商出responder Identity/Signing密钥则先进入DISTRIBUTING。
客户端接受Identity Information→Identity Address Information→Signing Information
契约，支持仅Identity、仅Signing或两者；received_key_mask只记录已完整接收的SMP
协议位。错序、畸形或未请求PDU发送Pairing Failed，任何分发失败或对端Pairing
Failed都会擦除已经收到的部分IRK、身份地址和CSRK，只有全部请求密钥完成后才报告
ENCRYPTED。其他事件按调用者回调透传；错误CID、畸形/越界SMP PDU、回调或IO失败
进入FAULT且不重放，重入step返回EBUSY。

模型覆盖10次启动Rand+4次共享秘密Rand、真实ACL额度/分片/CID6请求响应、逐段
Pairing流程、独立对端LTK/MacKey/DHKey Check一致、Numeric拒绝后发送Failed、
ACL槽未退役时延后Start Encryption、启动命令字节、Encryption Change成功/失败、
Identity-only/Signing-only/both分发、错序/远端失败后的部分密钥擦除、其他handle
事件透传、地址/参数/槽满/故障、终态和重入。39份错误实现全部编译成功并被断言
拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制五API ELF通过，强制ELF
无未解析符号，普通镜像无SMP Client入口。尚无与GATT Worker的长期共享/切换协调器、
OOB、Encryption/Link Key或本地密钥分发、安全存储/重连、Responder、并发
连接或真机配对。

新增默认关闭的`HCI_LE_SECURE_GATT_SESSION`（依赖现有GATT会话与SMP Client），
把扫描/连接、安全配对和GATT操作合成明确阶段。真实连接完成后不再立即开放GATT，
而是用连接handle和peer地址初始化SMP Client、通过HCI Rand和CID6完成Just Works/
Numeric Comparison并等待Encryption Change。配置可请求responder Identity/Signing
密钥；协商到这些密钥时继续等待分发完成，只有请求密钥全部收齐才释放SMP绑定、
返回PAIRED并进入GATT阶段；调用者此时可对`secure->session`使用原有GATT enqueue。
Numeric提示由外层numeric_confirm转发，错误阶段拒绝。

成功绑定后，会话在RAM保留pairing_method、encryption_key_size、收到的协议密钥位、
peer身份地址、LTK、IRK与CSRK，并用keys_captured标明有效性；这些字段不写入磁盘，
新会话成功start或uninitialize时清零，分发失败/配对失败不会发布或保留部分密钥。
配对失败、Pairing Failed、加密/分发失败、配对期间断连或协议/IO故障都停留在
FAILED，不会开放GATT；uninitialize只允许完整回到IDLE。GATT阶段远端断连由基础
会话完成worker/client/ACL清理并回IDLE，可重新start扫描/配对；基础GATT fault映射
到外层FAILED。模型验证真实控制器初始化、connected ACL/GATT状态、10+4次HCI Rand、
CID6 Just Works、延迟Start Encryption、Encryption Change、IRK/地址/CSRK分发与
RAM留存、新start清理、GATT MTU事务、远端断连清理、Pairing Failed隔离、Numeric
拒绝、阶段/参数/槽满、故障和重入。56份错误实现全部编译成功并被断言拒绝；完整
蓝牙回归及真实BSP ARM64库/普通ELF与镜像/强制五API ELF通过，强制ELF无未解析
符号，普通镜像无安全会话入口。尚无OOB、磁盘持久化安全数据库与重连、
Encryption/Link Key或本地密钥分发、Responder、多连接、boot调用或真机配对证据。

新增默认关闭的`HCI_LE_BOND_STORE`（仅依赖`HCI_SMP_BASIC`常量），提供4槽固定
RAM绑定存储。每条记录保存连接peer地址/类型、身份地址/类型、配对方法、加密密钥
长度、已收到协议键位、LTK、IRK和CSRK；严格校验public/random peer、Just Works/
Numeric/Passkey display/entry方法、密钥长度7..16、仅Identity/Signing分布位，
以及未收到Identity时
身份地址与IRK必须全零、未收到Signing时CSRK必须全零。`put`按peer类型和6字节地址
原位更新或使用首个空槽，满时返回ENOMEM且不改原记录；`find`按同样键原子复制，
缺失返回ENOENT且不改输出；`remove`、`clear`与`uninitialize`在释放前擦除密钥。

`serialize`生成固定284字节规范镜像：`SXBT`魔数、版本1、4槽、68字节记录及末尾
CRC-32；记录对空槽和保留字节要求全零。`restore`先核对精确长度、格式、记录、
空槽和CRC，再一次性替换RAM，任何失败保持旧记录不变。CRC只用于损坏检测，不是
带密钥真实性校验，镜像内LTK/IRK/CSRK为明文；真正落盘后端必须提供原子写入、
机密性和认证存储。本模块不访问平台存储；secure GATT可选配对保存与重连接线见
下节，仍无平台持久化后端或硬件。模型覆盖记录校验、CRUD/容量/原位更新、失败
原子性、镜像布局、全部镜像位
翻转与保留/空槽/记录破坏、秘密擦除；48份错误实现全部编译成功并被断言拒绝，
完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制八API ELF通过。

新增默认关闭的`HCI_LE_RECONNECT_CLIENT`（依赖Bond Store/Controller/Events），
在已建立的健康LE handle上按peer类型和地址查找绑定，检查密钥长度并按配置要求
拒绝Just Works的MITM降级，然后以绑定LTK、全零Random和EDIV0发LE Start
Encryption。step独占轮询该加密阶段，匹配Encryption Change成功才返回ENCRYPTED；
匹配Disconnection先转发调用者再失败，其他事件透传。收到匹配LE LTK Request时
先在事件回调中暂存，轮询外仅对zero Random/EDIV回复绑定LTK，否则发Negative
Reply；回复命令失败、重复请求、畸形事件或传输错误锁存FAULT并擦除副本，成功则
保留绑定供调用者读取直到uninitialize。加密阶段不接受ACL流量。

`HCI_LE_SECURE_GATT_SESSION`的配置现可带调用者持有的可选`bond_store`。配对加密
及密钥分发成功且配置存储时先put绑定；存储失败会在开放GATT前进入FAILED。连接
建立后优先查找绑定并启动Reconnect Client，成功路径不运行SMP或HCI Rand，返回
新`REENCRYPTED`动作并回填RAM内LTK/IRK/CSRK/身份地址/方法/长度/键位，再开放
GATT。缺失绑定或因MITM策略不合格的绑定回退到正常配对；无bond_store配置保持
原配对路径。GATT阶段断连仍清理回IDLE，下一会话可复用同一RAM记录。

模型覆盖存储保存/读取、四种配对方法、MITM策略、缺失存储回退、无存储配对、正/负/
其他handle LTK Request、匹配/不匹配Encryption Change、断连、重复step和失败擦除。
Reconnect Client 38份、安全GATT会话56份错误实现全部编译成功并被断言拒绝；完整
蓝牙回归、配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF通过。尚无磁盘
自动加载/可信持久化后端、OOB、Responder/外设角色、Legacy LTK随机EDIV、
多连接/ACL并发或真机配对/重连证据。

LE SC Passkey Entry现由`HCI_SMP_INITIATOR`实现并贯穿Client/安全会话配置：central
DisplayOnly/DisplayYesNo/KeyboardDisplay对KeyboardOnly，或DisplayOnly对
KeyboardDisplay时由本端显示；central KeyboardOnly对可显示peer及KeyboardDisplay对
DisplayOnly时由本端输入。配置`passkey_available/passkey`校验0..999999并传给
Initiator；显示端用32位无偏拒绝采样生成passkey并写入公开`passkey`，输入端缺失
时发Pairing Not Supported。20轮中每轮重新取Random并按
`f4(localX,peerX,r,0x80|passkey_bit)`产生Confirm、验证对方Confirm；第20轮使用
末轮双方Random派生f5 MacKey/LTK，再用4字节小端passkey构造16字节R完成双向f6
DHKey Check。成功/失败擦除passkey与临时秘密。MITM要求但任一方No I/O拒绝，不再
降级Just Works。

Initiator 51份、Client 39份、安全GATT会话56份、Bond Store 48份、Reconnect 38份
错误实现全部编译成功并被断言拒绝；覆盖20轮双方独立计算、每轮新随机数、非法方法/
缺失输入、首次RNG拒绝采样、Confirm篡改、配置传播、四种绑定方法保存/重连和失败
擦除。完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制九API ELF
通过；尚无OOB、平台持久化后端、Encryption/Link Key或本地密钥分发、Responder、
Legacy LTK、多连接/ACL并发、boot运行或真机配对/重连。

板级新增默认关闭的`RASPI4B_BT_RUNTIME`组合层：它把外部许可BCM4345 HCD bring-up、
BSP设备/HCI ACL、runtime自有的4槽RAM Bond Store和安全GATT会话接入一个显式状态机。
initialize完成上电、固件、控制器与安全会话初始化；start/step/numeric_confirm驱动
扫描、连接、SMP/Numeric/Passkey、重连和GATT；公开`secure`供既有GATT enqueue与
通知接口使用。正常close只从READY/IDLE执行安全会话卸载→HCI/设备关闭→RAM擦除；
FAILED必须先由BSP恢复设备/电源/UART/pins，成功后才清除会话与密钥，失败继续
保留且不重放HCI。33份反向控制、完整蓝牙回归、Pi 4B配置隔离和真实BSP ARM64库/
普通ELF/镜像/强制六API ELF通过。入口不创建OS线程、不接boot/CLI、无默认目标/
配对策略，也尚不代表BCM4345真机可用。

新增默认关闭的`RASPI4B_BT_WORKER`协作调度层：单个16 KiB栈work queue每次执行
有界runtime step，initialize不触硬件，start可在首次、会话结束READY或CLOSED后
重新调度；stop对pending work同步取消并关闭/中止，对正在运行的step标记STOPPING
由worker自行收尾。Numeric确认只在下一轮任务上下文应用，FAILED必须显式恢复，
记录operation/cleanup错误，不自动重试。Runtime新增`abort`用于显式取消READY/
ACTIVE，先BSP恢复硬件并清在途ACL，失败保留FAILED。Worker另有8槽GATT命令队列，
复制10类操作和disconnect，按order逐条在worker上下文提交；job回绕跳过0，
completion原子取得结果并释放槽，discard只取消未提交命令。停止、断连或失败会把
未完成命令收敛为错误结果。公开状态只在Passkey display方向显示生成码，entry方向
不泄露调用者输入；尚无boot入口或默认目标。

新增默认关闭的`RASPI4B_BT_CLI`，在Pi 4B shell显式注册`bt`命令。`bt open`只在
校验peer/local地址、地址类型、IO、AuthReq、Identity/Signing分布、可选
0..999999 passkey和1..1000000 us超时后创建worker，不触硬件；AuthReq要求LE SC、
合法bonding、无Keypress/CT2/保留位，MITM时拒绝NoInputOutput。扫描/连接采用固定
保守参数，本地ATT MTU为64，无默认peer。`bt start`才上电，stop/status/recover/
uninit/numeric透传worker；10类GATT操作与disconnect只入队并打印job，必须由
completion领取结果释放槽，discard只取消未提交项。命令不创建线程、不自动运行，
同一时刻拒绝重入。

模型验证所有命令与参数边界、AuthReq/IO组合、GATT完整操作复制、completion/
discard、重入和状态输出；Worker 74份、Shell 56份反向控制、完整蓝牙回归和Pi 4B
配置隔离通过。真实BSP ARM64库、普通ELF/镜像及强制二十API ELF通过且无未解析
符号；普通镜像现在包含命令表项和worker调用链。尚无真实BCM4345固件bring-up、
配对、GATT、重连或恢复验收；OOB、平台持久化安全后端与可信密钥封装/自动加载、
Responder/peripheral、Legacy LTK及多连接/ACL并发仍待实现，全部硬件目标未完成。

新增`HCI_CONTROLLER`四项传统LE广播命令：Set Advertising Parameters、Set
Advertising Data、Set Scan Response Data和Set Advertising Enable。参数在写线前
校验interval 0x0020..0x4000及大小关系、四种legacy类型、own/peer地址类型、非零
37/38/39通道子集和filter policy；data限制0..31字节并在未用区域填零，命令都要求
匹配Command Complete、status零、空返回，失败不重试。

新增默认关闭的`HCI_LE_ADVERTISER`（依赖Controller/Events）。initialize要求显式
LE事件掩码包含Connection Complete并完成控制器初始化；start按参数→广播数据→
扫描响应→enable顺序写四个命令，仅全部成功才发布advertising、参数和最多31字节
两份payload。任一命令失败保持未广播且不重放；已配置前序payload可能留在控制器。
receive在广播态解码LE Connection Complete，成功结果必须为peripheral角色；任何
合法完成事件都会在回调前清除本地广播标记，因为legacy广播已在控制器终止，
非零status作为数据交付而不重试。其他事件须由显式回调接收；超时保留广播状态，
畸形/回调/传输错误锁存FAULT。stop仅在disable成功后才清状态，失败保留用于恢复；
未初始化拒绝仍在广播或FAULT的对象。

模型覆盖命令编码、全部参数/长度边界、四步失败位置、零数据、事件/角色/状态、
回调与传输故障及停止保留。控制器广告命令与状态机共51份错误实现均编译成功并
被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制
九API ELF通过，强制ELF无未解析符号，普通镜像无广告入口。尚无Responder配对、
GATT服务端、广播与连接后的组合生命周期、worker/boot调用或真机广播/连接验收。

修正`HCI_SMP_INITIATOR`的LE Secure Connections Confirm顺序：收到并验证对端公钥、
生成DHKey后，Just Works/Numeric/Passkey三种方法都先发送由本地公钥、对端公钥和
本地Random计算的Pairing Confirm；收到并保存对端Confirm后才发送本端Random。
Passkey Entry继续在后续20轮各取新Random并发送新Confirm。此前非Passkey路径等待
对端Confirm先到，模型虽自洽但偏离Core发起方流程，无法与标准Responder互通。

Initiator单元测试明确核对首条Confirm字节，并让Client与安全GATT组合模型按
Initiator Confirm→Responder Confirm→Initiator Random→Responder Random推进。
Initiator 54份反向控制、Client 39份、安全GATT 56份均编译成功并被断言拒绝；
完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API ELF通过，
普通镜像仍无SMP Initiator入口。尚无Responder实现或真机配对验收。

新增默认关闭的`HCI_SMP_RESPONDER`，提供外设侧LE Secure Connections动作状态机。
initialize绑定本端/对端地址与RNG；start生成P-256密钥对和本地nonce后等待Pairing
Request。step按Request→Response→Public Key→Confirm→Random→DHKey Check推进：
收到Initiator Confirm后计算本端Confirm，收到Initiator Random后校验并发送本端
Random。支持Just Works、Numeric Comparison及20轮Passkey display/entry；Numeric
在本端Random已产生后单独返回CONFIRM_NUMERIC，接受前不接受DHKey Check结果。

Responder在Pairing Response中只请求自己配置且对端实际提供的Identity/Signing
密钥，不宣称可分发本端密钥；当前不转发密钥分发PDU。f4/f5/g2/f6严格按双方
initiator/responder角色、Random和地址顺序计算。最终校验Initiator DHKey Check
后发送本端DHKey Check并进入COMPLETE、发布MacKey/LTK，调用者负责把最终PDU写出
并等待Initiator启动链路加密。成功、拒绝、篡改、协议错误和Pairing Failed均擦除
临时秘密；失败清除LTK，未初始化也清零对象。

测试让真实Initiator与Responder双端走Just Works、Numeric接受/拒绝、Passkey
display/entry，核对双方Numeric值或Passkey、逐轮新Random、相同LTK和DHKey Check；
另覆盖响应密钥交集、OOB/SC/MITM/Passkey缺失、非法公钥、Confirm/DHKey篡改、
RNG失败、Peer Failed、容量、重入和卸载清零。59份错误实现全部编译成功并被
断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制六API
ELF通过，强制ELF无未解析符号，普通镜像无Responder入口。尚无Responder到CID6
ACL传输、广告/连接绑定、本地密钥分发、持久化或GATT服务端/真机配对验收。

新增默认关闭的`HCI_SMP_RESPONDER_CLIENT`，把Responder动作引擎接到独占LE handle
的CID6固定信道。initialize校验健康ACL调度器与未占用handle；start通过HCI LE Rand
补齐P-256/nonce后等待Pairing Request，不主动排队PDU。step每轮至多写一个ACL
分片或收一包，重组完整L2CAP后提交Responder；本地Pairing Failed和最终DHKey
Check发送完最后分片才进入FAILED/WAIT_ENCRYPTION。对端ACL先于本端HCI完成包到达
时保留已重组输入，等自身槽退休再推进，避免输出槽满时丢帧。

Responder客户端不调用Start Encryption，只消费matching Encryption Change；成功后
若Pairing Response协商到Initiator的Identity/Signing密钥，则进入DISTRIBUTING并按
Identity Information→Identity Address→Signing Information接收，部分密钥/错序/
畸形或Pairing Failed会擦除并发送失败。不支持本地Responder密钥分发、重连或外设
广告/连接生命周期绑定。内部错误锁存FAULT，Reentrant step返回EBUSY；卸载清引擎
秘密和接收密钥，不重置ACL调度器。

模型用真实Initiator经L2CAP/ACL双端完成Just Works并核对相同LTK，覆盖Numeric
确认与槽退休后的CONFIRM_NUMERIC门控、HCI Rand拼接、最终DHKey Check与等待发起方
加密、Encryption Change到ENCRYPTED/DISTRIBUTING、三段密钥接收及失败擦除、ACL
先到背压、非SMP CID、非匹配事件路由、Peer Failed、槽占用、容量、重入和故障。
41份错误实现全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP
ARM64库/普通ELF/镜像/强制五API ELF通过，强制ELF无未解析符号，普通镜像无
Responder客户端入口。尚无广告→连接→配对→服务端生命周期、本地密钥分发、重连、
持久化或真机配对验收。

新增默认关闭的`HCI_LE_PERIPHERAL_SESSION`，把传统广播、peripheral Connection
Complete、连接跟踪、controller缓冲区驱动的ACL TX和Responder Client串成显式会话。
initialize完成控制器配置并绑定连接跟踪器；start只要求public own address，启用
广播。step在ADVERTISING只接收一个事件，成功后按控制器ACL MTU/包数建立调度器、
登记连接、以控制器public地址和对端连接地址初始化Responder Client，再通过HCI LE
Rand启动配对并返回CONNECTED_ACTION。非零连接状态清广播后回到IDLE并返回
CONNECTION_FAILED_ACTION。

PAIRING阶段把SMP PDU发送、Numeric确认、加密完成和失败分别映射为会话动作。
匹配Disconnection Complete先由连接跟踪器原子消费，再清除Responder秘密、仅在
ACL调度器健康且为空时卸载并回到可复用IDLE；清理失败保留FAILED。ENCRYPTED阶段
只轮询控制器事件/完成包，尚没有GATT服务端，因此意外ACL数据进入故障而不丢弃。
显式disconnect只允许加密连接并发送HCI Disconnect，随后由step收敛断开；stop只在
ADVERTISING调用广播disable，失败保留ADVERTISING；uninitialize只接受干净IDLE。

模型用真实Initiator和完整HCI模拟器走通广告四命令→Connection Complete→10次HCI
Rand→CID6配对/公钥/Confirm/Random/DHKey Check→Encryption Change→加密态，核对LTK，
再执行HCI Disconnect→清理→重新广告→stop→卸载。另覆盖非零连接失败、错误own
address/配置、停止失败、空广播超时、空闲步骤、配对失败映射和清理门禁。27份错误
实现全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及真实BSP ARM64库/
普通ELF/镜像/强制七API ELF通过，强制ELF无未解析符号，普通镜像无会话入口。尚无
GATT服务端、本地Responder密钥分发、加密态应用数据、重连/持久化、worker或真机
广播/连接/配对验收。

`ATT_BASIC`扩展服务端必需格式：新增Find Information Request解码、Read By Group
Type Request/Response编解码、Read By Group Type错误码集合及严格长度/范围/条目
整除检查。ATT编解码反向控制累计46份，全部编译成功并被断言拒绝。

新增默认关闭的`GATT_SERVER`，在独占健康ACL handle上拥有最多24个调用者属性。
每个属性含唯一递增handle、UUID16/128、Read/Write权限及调用者持有的有界值缓冲；
初始化完整校验表后无线上操作。服务端处理Exchange MTU、Find Information、Find
By Type Value、Read By Type、Read By Group Type（仅Primary Service 0x2800）、
Read/Read Blob、Write Request/Command、Prepare/Execute及Confirmation。发现响应
受当前ATT_MTU严格截断，Read Request截断到MTU-1，
Read Blob校验Attribute Not Long/Invalid Offset。Write验证权限、最大长度和CCCD
0..3值，命令无响应并报告COMMAND_REJECTED/成功；直接写入调用者值存储。

服务端支持从属性表自动选择UUID16/128格式的Find Information、primary group end
推导、按相同条目长度打包Read By Type/Group、no-match Error，以及固定CID4 L2CAP
分片。响应槽尚未收到HCI完成包时到达的后续完整ATT PDU先复制暂存，槽退休后推进；
协议错误锁存FAULT。`notify`可排队Notification/Indication，Indication未确认时拒绝
第二个Indication并禁止卸载；`subscription`读取0x2902 CCCD，断链确认不会到达时
只有槽空闲后显式`clear_indication`才能丢弃。

`HCI_LE_PERIPHERAL_SESSION`在加密后可通过`gatt_initialize`挂载上述服务端；
ENCRYPTED step每次只推进一次服务端pump或receive并返回GATT_ACTION，notify透传，
断开清理会关闭服务端、清除未确认指示和接收状态，再释放空调度器。真实Initiator
全链模型在加密连接上完成CID4 Read并发送Notification。ATT 46份、GATT服务端43份、
外设会话28份错误实现全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及
真实BSP ARM64库/普通ELF/镜像/强制二十一API ELF通过。强制ELF无未解析符号，
普通镜像无GATT服务端或外设会话入口。尚无安全分级权限、本地密钥分发、平台
持久化/重连或真机GATT验收。

GATT服务端新增有界可靠长写：Prepare Write只接受同一目标的1..8个顺序分片，
首片offset必须0，后续从累计长度继续，每片回显handle/offset/value，超出属性
容量、错误offset、权限或不同handle并发返回对应ATT错误。Execute flags1仅在整个
暂存值通过最终权限/容量/CCCD复核后才一次写入属性并更新长度；flags0取消，未
Prepare时Execute返回Invalid PDU。普通写入与未完成Prepare目标冲突时拒绝，暂存
缓冲在成功、取消、错误和卸载时清零。

模型覆盖两段Prepare→Execute原子提交、取消保留旧值、间隙/不同handle队列错误、
空Prepare、无活动Execute和准备缓冲清零，服务端反向控制增至51份。完整蓝牙回归、
Pi 4B配置隔离及真实BSP ARM64库/普通ELF/镜像/强制二十一API ELF通过，普通镜像
无服务端/会话入口；尚无安全分级权限、本地密钥分发、平台持久化/重连或真机GATT
验收。

SMP Initiator/Responder现在可协商并分发本端Identity/Signing密钥。配置新增
initiator_key_distribution或responder_key_distribution、local_irk/local_csrk；
只允许Identity(0x02)/Signing(0x04)，声明对应位时必须提供密钥指针，分发Identity
时本端身份地址类型必须为public或random。Initiator在Pairing Request声明本端
可提供密钥，并只接受来自本地声明集合的Pairing Response交集；Responder按请求与
本地配置取交集写Pairing Response。现有OOB、Encryption/Link Key和本地Encryption
密钥仍拒绝。

`HCI_SMP_CLIENT`在Encryption Change后维持标准顺序：先接收Responder协商的
Identity Information→Identity Address→Signing Information；若本地Initiator
也协商到密钥，再按相同顺序发送本端密钥，最后分片写出后才报告ENCRYPTED_ACTION。
`HCI_SMP_RESPONDER_CLIENT`先发送本地Responder协商密钥；若同时请求Initiator
密钥，最后一个本地分片写完后进入DISTRIBUTING接收对方，否则直接加密完成。
本地分片间必须等待ACL完成额度，保留输入背压；编码/queue/传输失败擦除事务状态，
不重放或发布部分成功。

`HCI_LE_SECURE_GATT_SESSION`和`HCI_LE_PERIPHERAL_SESSION`配置同步暴露本端密钥
分发策略，可供Central/外设组合层传入持久身份密钥。模型新增引擎交集与密钥/地址
类型校验、Central三段发送、Responder两段发送后接收Central密钥。Initiator 58份、
Responder 62份、Central Client 44份、Responder Client 48份、安全GATT 56份、
外设会话28份反向控制全部编译成功并被断言拒绝；完整蓝牙回归、Pi 4B配置隔离及
真实BSP ARM64库/普通ELF/镜像/强制三十一API ELF通过。仍无平台安全持久化/自动加载、
密钥生成UI、Encryption/Link Key分发、OOB、Responder重连或真机配对验收。

新增默认关闭的`HCI_LE_BOND_JOURNAL`，依赖`HCI_LE_BOND_STORE`和
`HCI_SMP_CRYPTO`。配置注入两个512字节槽的完整读取/持久写入回调、96位RNG和调用
者持有的16字节平台封装根密钥；初始化为AES-CMAC派生的独立Encryption/Authentication
密钥后不保留根密钥，拒绝全零根密钥、缺失回调或重复初始化。槽格式为固定`SXBJ`
v1头、64位代次、96位nonce、284字节现有绑定镜像、180字节认证填充和16字节CMAC；
负载使用AES-128-CTR加密，CMAC覆盖标签前的全部496字节，认证成功后才解密和调用
`hci_le_bond_store_restore`校验规范镜像。

`load`从两槽选择认证/格式/内部CRC均有效的最新代次，原子替换RAM绑定；较新槽因
掉电部分写损坏时可回退较旧完整槽。读I/O错误、两个有效槽代次相同或两槽均损坏
均拒绝且不改绑定；两个槽都返回`-ENOENT`时把日志标为已加载空状态并允许首次
`save`。`save`要求先`load`，每次取新RNG nonce、写非活动槽的下一个代次，仅写成功
后更新活动槽/代次，失败后可在同槽重试；非零根密钥/RNG/写回调重入返回`-EBUSY`
或原错误。`clear`先提交认证空镜像并清RAM，再提交第二个空镜像覆盖旧槽，仅两槽
均写成功后报告完成；第二步失败时仍保持逻辑空代次并允许重试，所有路径擦除派生
密钥和临时明文。

模型用独立生成的测试向量锁定派生密钥、nonce、CTR前后段密文和CMAC；
遍历512字节槽的全部4096个位翻转，构造带有效CMAC但零代次/保留位/零nonce/非零
填充的镜像，覆盖错误根密钥、部分写回退、RNG失败/零nonce、重复load、写前load
约束、重入、代次溢出/冲突和`clear`两步故障。36份错误实现全部编译成功并被测试
拒绝；完整蓝牙回归、Pi 4B配置隔离及开启该模块的真实BSP ARM64库/普通ELF/镜像/
强制五API ELF通过，强制ELF无未解析符号，普通镜像无日志入口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-journal-20261222-arm64`
和`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-journal-20261222-final-archive`。
尚无具体块/VFS适配器、根密钥安全托管/注入、运行时自动加载保存或硬件验收；
64位代次不防御能整体回滚两个槽的外部攻击者，平台清除也不能控制底层闪存/FTL
保留的旧物理页，仍不构成真机绑定或全硬件完成。

新增默认关闭的`HCI_LE_BOND_VFS`，把日志两槽绑定到既有绝对VFS目录中的固定
`btbond0.bin`/`btbond1.bin`。initialize只校验目录不含尾斜线、空段、`.`或`..`段，
且在128字节路径边界内；不挂载、不创建目录、不打开文件。read只用
`O_RDONLY|O_NOFOLLOW`打开固定路径，缺失返回`-ENOENT`；短文件补零为完整512字节
后返回0，让日志按认证失败处理并回退另一槽；恰好512字节后的额外数据也清空输出，
继续视为损坏槽。write以`O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW`和0600打开非活动
路径，逐次写满512字节后调用`file_fsync`，并总是关闭和传播读写/同步/关闭的首个
错误。初始化/读取/卸载不写文件，也没有块设备、目录或固件自动选择。

测试覆盖路径规范化、未初始化/重复初始化/卸载、固定路径和标志、短读补零、超长
文件拒绝、分段读写、零进度、写前/写中/fsync/close/read/open故障、未同步文件不
提交，以及适配器与日志/绑定存储的真实组合、部分写回退和双槽清除。23份错误实现
全部编译成功并被测试拒绝；完整蓝牙回归、Pi 4B配置隔离及开启适配层的真实BSP
ARM64库/普通ELF/镜像/强制八API组合ELF通过，强制ELF无未解析符号，普通镜像无日志
或VFS入口。证据与归档为
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-vfs-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bond-vfs-20261222-final-archive`。
仍无平台目录选择、根密钥安全托管/注入、运行时加载保存、真实FAT断电/介质故障或
板卡验收；`file_fsync`不支持的文件系统会按设计拒绝提交，`hardware_verified=false`。

`RASPI4B_BT_RUNTIME`在构建启用`HCI_LE_BOND_VFS`时可显式配置
`bond_directory`、`bond_wrapping_key`、`bond_rng`/`bond_rng_argument`。目录非空时
必须同时提供16字节根封装密钥与RNG；目录为空时其余字段必须为空。initialize按
VFS→日志顺序绑定并`load`，整个读取发生在VPU父频观测和蓝牙上电之前；
`-ENOENT`视为首次空库，其他读取/认证错误直接清除runtime且不操作硬件。加载成功后
runtime的RAM Bond Store可直接用于重连。

step仅在安全会话返回`HCI_LE_SECURE_GATT_PAIRED`且持久化已启用时调用
`hci_le_bond_journal_save`；持久提交成功后才向调用者返回PAIRED，失败则返回原错误、
把runtime置为FAILED并保留显式恢复路径。`REENCRYPTED`重连不重复写入。正常close
在安全会话卸载和HCI关闭成功后卸载日志/VFS、清除派生密钥与RAM，持久绑定留在
调用者目录中；abort或recover的最终擦除也会清除整个runtime。worker/CLI尚未配置
这些字段，boot也不自动选择目录或根密钥。

主机模型以不启用/启用`CONFIG_HCI_LE_BOND_VFS`两种编译覆盖配置互斥、VFS/日志
失败、首次空库、加载现有绑定、配对提交、重连不提交、提交失败进入FAILED、后续
step短接恢复、正常close卸载和失败恢复。25份错误实现全部编译成功并被测试拒绝；
完整蓝牙回归、Pi 4B配置隔离及使用外部许可BCM4345C0 HCD资源的真实BSP ARM64
库/普通ELF/镜像/强制十五API组合ELF通过，强制ELF无未解析符号，普通镜像无runtime
或持久化入口。证据、固件资源与归档位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-arm64`、
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-resource`
和`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-bt-runtime-persist-20261222-final-archive`。
尚无板级目录与根密钥安全供给/托管、平台RNG
接线、boot/worker/CLI调用、真实FAT断电或板卡验收，`hardware_verified=false`。

`GATT_SERVER`属性新增独立`security`与`minimum_key_size`：每个读写操作在权限位之后
检查NONE/ENCRYPTED/AUTHENTICATED最低链路级及可选7..16字节密钥下限。未加密时受保护
读/Blob/写/命令/Prepare/Execute返回`Insufficient Encryption`，仅加密但要求认证时
返回`Insufficient Authentication`，密钥过短返回`Insufficient Encryption Key Size`；
Write Command仍不响应且报告COMMAND_REJECTED，值不变。Prepare不暂存越权值，
Execute重新核对安全状态，失败清除暂存且不提交。结构发现不被属性值权限阻塞。

新服务默认NONE；`hci_gatt_server_set_security`校验链路级与密钥长度，并在输出槽、
延迟输入、未确认指示或Prepare活动时返回EBUSY，`get_security`读取当前快照。
`HCI_LE_PERIPHERAL_SESSION`挂载服务端时把Just Works映射为ENCRYPTED，把Numeric/
Passkey映射为AUTHENTICATED，并传入协商的加密密钥长度；未知方法或非法长度清除
刚初始化的服务端并返回错误。

模型覆盖无安全、15字节不足、16字节加密、认证升级、读/Blob/写/命令/Prepare拒绝、
Execute降级重检、权限与安全顺序、忙状态拒绝及Just Works/Numeric/Passkey映射。
GATT服务端反向控制由51增至71、外设会话由28增至34，新增26份全部编译成功并被测试
拒绝；完整蓝牙回归及真实BSP ARM64库/普通ELF/镜像/强制七API组合ELF通过，强制
ELF无未解析符号，普通镜像无GATT服务端或外设会话入口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-security-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-security-20261222-final-archive`。
尚无应用授权回调、多连接安全策略、签名写、真实BCM4345或板卡GATT验收，
`hardware_verified=false`。

GATT服务端再增可选应用授权回调。`hci_gatt_server_set_authorize`仅在服务静默时安装
或移除，回调参数为opcode、handle、当前安全级与密钥长度；返回0允许、负值映射为
ATT `Insufficient Authorization`、正值作为内部故障锁存FAULT。Read/Blob/Write/
Command/Prepare/Execute在权限、链路安全和协议长度检查后调用，拒绝不修改值，
Prepare/Execute拒绝清理事务，Write Command仍无响应。回调运行在transport接收返回后，
重入notify/set_security/set_authorize等写操作返回`-EBUSY`。

模型验证允许/拒绝/正向故障、读/Blob/写/命令/Prepare/Execute覆盖、错误参数、忙时
安装、回调禁用/参数传递、重入拒绝及传输读取期间不调用回调。GATT服务端累计反向
控制由71增至86，新增15份全部编译成功并被测试拒绝；完整蓝牙回归及真实BSP ARM64
库/普通ELF/镜像/强制八API组合ELF通过，强制ELF无未解析符号，普通镜像无服务端
入口。证据与归档在
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-authorization-20261222-arm64`和
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-gatt-authorization-20261222-final-archive`。
尚无内置用户同意策略、多连接授权/隔离、签名写或真机GATT安全验收，
`hardware_verified=false`。
