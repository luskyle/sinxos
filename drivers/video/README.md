# Broadcom firmware framebuffer

`bcm2835_framebuffer.c/.h` 是SinxOS自有Apache-2.0协议适配，依据固定版本的
[`Mailbox property interface`](https://github.com/raspberrypi/firmware/wiki/Mailbox-property-interface)
（SHA-256 `1197d7f52ae2ce6b731bb1ea8e1fce93df4395983629994069e71d498160dd8b`）
及其Frame Buffer tag定义。它只通过 `bcm2835_mailbox_properties` 与VideoCore
通信，不直接写显示/像素寄存器。

`CONFIG_BCM2835_FRAMEBUFFER` 默认关闭，要求 `BCM2835_MAILBOX` 和
`ARCH_DCACHE`。当前没有板级启动调用、设备节点、CPU映射或像素访问。

`bcm2835_framebuffer_configure` 必须由确保持有显示和mailbox独占权的owner
显式调用。它首先预检：物理/虚拟宽高为1..16384且virtual>=physical，像素序
BGR/RGB，alpha enabled/reversed/ignored，对齐为16..65536的2次幂，
maximum_bytes非零且足以容纳32位虚拟画面。随后用一个原子6-tag消息设置物理
尺寸、虚拟尺寸、32位深度、像素序、alpha并请求firmware分配缓冲；第二个
2-tag消息取得pitch/虚拟偏移。只有两个响应完整、尺寸/模式精确回显、基址
满足对齐且不跨越32位DMA地址空间、size<=maximum_bytes、size至少为虚拟画面
字节数、pitch>=virtual_width*4且pitch*virtual_height<=size、偏移为(0,0)
时，才发布完整info。任何失败都不修改输出info。若首个消息已分配但后续验证
失败，firmware缓冲可能仍有效，mailbox超时隔离也会阻止继续使用；owner须
确认状态后才可调用release。

`bcm2835_framebuffer_release` 显式提交零长度Release tag，只在返回长度为0的
成功响应时返回成功；它不会自动调用，也不会恢复旧帧缓冲内容。配置分配可能
隐式释放firmware原有缓冲，因此任何调用都会丢失旧像素内容：本API不提供旧
画面备份/恢复。它也不负责blank/unblank、HDMI模式/EDID、热插拔、显示选择、
页翻转、DMA映射或cache同步。

`bash tests/video/run_tests.sh` 直接链接真实mailbox和framebuffer驱动，使用
双事务firmware模型运行16种模式：800x480 RGB32分配成功、全局/单tag响应
失败、固件改分辨率、未对齐/过小/超上限分配、pitch不足、非零virtual offset、
第二事务超时、显式释放成功/异常、重复拒绝及首次超时后的隔离。11种错误实现
全部编译成功并被断言拒绝，前后基线通过。mailbox完整回归另验证原子消息
编码、零长度tag和11种多tag反向控制。

实际ARM64硬件配置编译真实mailbox/framebuffer库、普通镜像和强制保留
mailbox多tag及framebuffer configure/release的独立ELF；普通镜像没有
`bcm2835_framebuffer_*`入口，独立ELF `nm -u`为空。证据索引
`/tmp/sinxos-framebuffer-manifest-20261221.json`。

仍缺真实Board mapping/DMA allocation、CPU可写虚地址与cache策略、显示/HDMI
控制、OS framebuffer设备、实际显示器和像素/模式验收。多tag/framebuffer模型
和ARM64链接不能当作HDMI或帧缓冲真机完成；全部20类目标和原SD恢复顺序保持。


## Framebuffer CPU 表面（2026-12-21，未接实际映射）

默认关闭的 `CONFIG_BCM2835_FRAMEBUFFER_SURFACE` 要求framebuffer核心，位于
`bcm2835_framebuffer_surface.c/.h`。owner提交已验证的geometry和CPU指针，并
证明该指针确实映射info.bus_address的完整size；核心不分配、不建立MMU映射、
不改变cache属性、不调用firmware。initialize严格检查depth32、offset0、
RGB/BGR/alpha元数据、4字节对齐CPU指针、pitch>=width*4且4倍数、
pitch*height<=size<=mapping_bytes、32位DMA不回绕，以及surface/info/io/memory
互不覆盖；失败不发布surface。

write_pixel/read_pixel/fill操作原始native-endian 32位字，不偷偷转换RGB/BGR
或alpha字节；调用者结合pixel_order/alpha_mode编码。row地址使用firmware
pitch而不是连续width*4，填充/刷新严格限定矩形。fill会写入后调用flush的
完整脏区间（从首个像素到末个像素，包含其间行padding）；flush_all覆盖整个
size，包括尾padding；uninitialize先flush_all再清对象，但不会调用
bcm2835_framebuffer_release——owner须先消除全部surface使用者再显式释放
firmware缓冲。read_pixel拒绝输出指针覆盖surface自身。flush回调返回void，
必须自行完成cache行对齐、clean和显示访问所需的同步顺序。

`bash tests/video/run_tests.sh` 新增表面模型：5x3、pitch28带行padding的
映射，验证矩形填充只改目标字、脏范围串行、单像素读写、无效几何/重叠/
指针回绕、零/越界/溢出矩形不改内存或调用flush，以及卸载后全范围flush和
所有API返回ENODEV。15份错误源码全部编译并被断言拒绝，前后基线通过；配置
隔离确认默认关闭且缺framebuffer依赖拒绝。

实际ARM64硬件配置实际构建mailbox/framebuffer/surface库、普通ELF/镜像和
强制保留framebuffer两API加surface七API的独立九API ELF；普通镜像没有
framebuffer入口，独立ELF无未解析符号。证据
`/tmp/sinxos-framebuffer-surface-manifest-20261221.json`。仍缺实际板级
映射/预留内存与cache provider、HDMI显示模式/EDID/HPD、OS framebuffer设备、
像素字节序/色彩转换、页翻转、音频和真机显示验收。


## Framebuffer 板级生命周期（2026-12-21，未接实际provider/显示）

默认关闭的 `CONFIG_RASPI4B_FRAMEBUFFER_BUS` 位于
`bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.c/.h`，依赖
`BCM2835_FRAMEBUFFER_SURFACE`、flat单核构建，并明确拒绝QEMU未验证内存和
SMP配置。它把纯几何预检、显示/firmware/mailbox独占、firmware分配、平台
内存映射/cache契约和CPU surface组合成一个显式生命周期；不自动启动、不
注册OS设备。

open先检查任务上下文、参数/平台回调和framebuffer纯预检，再取得显示及
mailbox独占。取得尝试开始即保留release责任，部分成功后返回错误也必须
释放。只有acquire成功才执行原子configure+allocate和几何响应验证；配置
失败按可能已释放旧firmware缓冲保守清理。随后owner提供的map必须为
info.bus_address..size预留完整范围、建立对应CPU映射并返回匹配flush，不能
把DMA地址当CPU指针或让堆复用该范围。总线记录map返回的任一非空memory并
在后续错误中防御性unmap，但不把它发布为有效surface。surface绑定要求
CPU映射指针4字节对齐且通过全部格式/pitch/size/重叠检查。

get_surface只在ready且surface active时返回指针，get_info复制已验证metadata；
两者在fault时返回EUCLEAN，并拒绝输出参数覆盖总线对象。客户端只能调用
surface像素/填充/flush操作，不能直接uninitialize。close严格先刷新并清除
surface，再显式release firmware缓冲，之后unmap，最后release显示/mailbox
独占；任一步失败立即保留剩余资源和fault，owner修复后可调用recover_close
只继续向前清理，不重新分配、映射或刷新已清理对象，也不恢复旧像素。

`bash tests/video/run_tests.sh` 直接链接真实总线、mailbox/framebuffer核心、
surface与firmware模型，覆盖完整open/pixel/flush/close顺序、重复open、
预检和回调拒绝、中断上下文、部分/正返回acquire、配置/几何/map失败、缺
flush、surface绑定失败、firmware/unmap/display释放失败、getter别名及
FAULT。17份错误总线源码全部编译成功并被断言拒绝，framebuffer 11份和
surface 15份旧反向控制也在预检重构后复验通过；配置隔离确认默认关闭，
拒绝缺surface、非flat、SMP和QEMU四类配置。

实际ARM64硬件配置构建真实mailbox/framebuffer/surface/bus库、普通ELF/镜像
和强制保留16个相关API的独立ELF；普通镜像无framebuffer或总线入口，独立
ELF `nm -u`为空。证据索引
`/tmp/sinxos-framebuffer-bus-manifest-20261221.json`。仍缺真实板级保留内存/
映射/cache flush provider、显示控制器HDMI模式/EDID/HPD、blank与电源管理、
RGB/BGR字节重排、OS framebuffer节点/页翻转或指定显示器像素验收；全部
20类范围和原物理恢复顺序保持。


## Framebuffer 固定保留区与恒等映射 provider（2026-12-21，无真机验收）

默认关闭的 `CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM` 依赖framebuffer bus、
`DEVICE_TREE`、`LIBC_FDT`和flat单核真实板配置，位于
`raspi4b_framebuffer_resources.c/.h`与`raspi4b_framebuffer_platform.c/.h`。
它只接受可由编译期映射证明安全的物理范围，不尝试从已经初始化的堆中
事后挖出VideoCore可能已写入的缓冲。

纯资源校验要求活动`/soc/fb`精确兼容`brcm,bcm2708-fb`、其`firmware` phandle
唯一指向已验证mailbox且不存在直接`reg`/中断/DMA/IOMMU路径。
`/reserved-memory`必须采用与根相同cell布局、空`ranges`和可用状态；只有显式
`compatible = "framebuffer"`、固定`reg`、位于编译期RAM内且地址严格高于
初始堆起点、同时不含`reusable`和`no-map`的条目会被接纳，最多16段。动态
`size`、可复用、不可映射、位于堆内或跨出RAM的条目不会被当作framebuffer
存储。消费者不得把该解析结果当作DTB修改或内存分配。

该门槛与内核`raspi4b_heap_limit`互补：固定保留区会使初始堆在保留区起点
之前截断，因此接纳的完整范围不会进入内核堆。测试同时调用真实heap limiter
确认end被限制到固定保留区起点。`raspi4b_framebuffer_provider_initialize_board`
供板上调用方使用活动运行DTB、真实mailbox缓冲、符号`g_idle_topstack`以及
编译期`CONFIG_RAM_START/END`，避免在物理硬件上传入自选的堆/RAM边界。

map只接受唯一拥有者取得的租约，将Pi 4B DMA alias
`0xc0000000 + physical`还原为physical，要求完整size落在单个接纳的固定保留
区内且满足framebuffer alignment。它返回物理恒等CPU指针，不把DMA bus地址
当指针；flush返回与映射绑定的`up_clean_dcache`回写操作，越出映射区间或
长度为零的调用不操作cache。unmap只撤销firmware-owned映射的会话租约，
DTB固定保留区仍由启动内存布局排除在堆外；release在mapped时拒绝，竞争
platform失败的release不会释放已有拥有者。仍不动态建立页表、不分配内存、
不修改HDMI模式/EDID/HPD、blank、颜色字节序或注册OS节点。

`bash tests/video/run_tests.sh` 新增真实DTB fixture、heap limiter、provider和
mailbox/framebuffer/bus/surface组合：主机把fixture保留区按identity地址映射
为可写CPU页，完成5x3/pitch28填充，核对DMA alias没有泄露为CPU指针、脏范围与
全buffer走`up_clean_dcache`，并保持clean→firmware release→unmap→display
release顺序。测试还覆盖禁用/错误fb路径、直接reg、错误保留区compatible、
reusable/no-map、动态/堆内/越RAM/溢出条目、DMA-range篡改、拥有者竞争、
非法map/unmap/flush以及全失败不发布。21份错误provider/resources源码全部
编译成功并被断言拒绝，前后基线通过；配置隔离确认默认关闭并拒绝缺bus、
DTB、LIBC_FDT、flat、SMP或QEMU六类组合。

实际ARM64硬件配置干净构建真实resources/provider/board/bus/framebuffer/surface/
mailbox库、普通ELF/镜像和强制保留21个相关API的独立ELF；普通镜像没有
framebuffer入口，独立ELF `nm -u`为空，既有RWX LOAD告警保留。证据
`/tmp/sinxos-framebuffer-platform-manifest-20261221.json`。

当前实际运行时DTB没有显式`compatible = "framebuffer"`的固定保留区，因此该
provider会在真实板资源校验时返回ENODEV，不能宣称当前镜像已经输出帧缓冲。
下一步须由启动/DTB策略明确保留该区域后再进行真实mailbox分配、屏幕像素与
刷新延迟验收；HDMI、OS framebuffer节点、页翻转及全部20类缺项仍保持。


## Framebuffer 启动前分配、截断堆与一次性接管（2026-12-21，无真机验收）

默认关闭的 `CONFIG_RASPI4B_FRAMEBUFFER_EARLY` 解决固定DTB保留区之外的
实际启动路径。内核在idle TCB和semaphore已初始化、但`kumm_initialize`尚未
发布堆时调用`raspi4b_framebuffer_early_reserve`。它在临时关闭中断的区间中
用真实mailbox原子申请640x480 RGB32、alignment4096的framebuffer，继续保留
这次firmware分配，不猜测地址、不事后切割已发布堆，也不在第二次打开时
再次调用allocate。

返回DMA alias必须能还原为编译期RAM内的physical范围，完整size必须位于
候选堆`[heap_start, heap_end)`内且起点严格高于heap_start。成功后物理起点
成为新的堆终点，整个尾部不再交给通用堆；firmware缓冲仍归启动过程所有。
返回堆外、跨堆末端、跨映射RAM、非对齐或configure失败均保守调用release；
release失败返回EUCLEAN，启用该选项的启动路径PANIC，避免在未知firmware
分配状态上发布堆。临时关闭中断仅覆盖本阶段唯一mailbox事务；此路径不提供
任意分辨率选择，也不等同于HDMI模式配置。

`raspi4b_framebuffer_early_get`只交付一次记录，`early_claim`把一个记录交给
provider。`raspi4b_framebuffer_provider_initialize_early`把该已分配范围作为
唯一reservation，保存完整info。普通`prepare_bus`在early provider上拒绝，
`prepare_existing_bus`则返回`adopt_existing=true`和原始info。bus的
`raspi4b_framebuffer_adopt`不调用configure/allocate，只用
`bcm2835_framebuffer_validate_info`核对geometry/pitch/alignment/DMA上界，
取得显示租约后建立identity映射与surface。平台acquire收到显式adopt模式，
normal provider拒绝adopt，early provider拒绝normal open；即使调用者改写
bus flag也不能退化成重新分配。关闭仍按surface clean/卸载→firmware release
→unmap→display release，只释放最初那一次分配。

`bash tests/video/run_tests.sh` 在真实mailbox/framebuffer/provider/bus/surface之上
覆盖堆起点/终点/跨末端边界、configure与release失败、记录单次claim、provider
不匹配geometry、改写adopt flag、拒绝第二次allocate，以及640x480缓冲接管、
末像素脏flush、全buffer clean和单次release。18份错误core/bus/provider/early
源码全部编译成功并被断言拒绝，前后基线通过；配置隔离确认默认关闭且缺
framebuffer、DTB、LIBC_FDT、flat、SMP或QEMU均拒绝。

实际ARM64 early配置干净构建真实early/resources/provider/board/bus/core/surface/
mailbox库和镜像。因为启动堆初始化实际引用early_reserve，普通启动镜像包含
该入口和firmware configure/release，但没有provider、bus open或surface入口；
强制保留29个相关API的独立ELF无未解析符号，既有RWX LOAD告警保留。证据
`/tmp/sinxos-framebuffer-early-manifest-20261221.json`。

该选项会改变启动堆终点，默认仍关闭，必须使用专用镜像在真实板确认firmware
分配确实落在当前768 MiB映射且位于候选堆内；任何失败或物理状态未知都不能
宣称显示可用。尚无真实板启动、显示器画面、HDMI模式/EDID/HPD、blank/电源
状态、颜色字节序转换、OS framebuffer节点、页翻转或全部20类完成证据。


## Framebuffer 会话与启动彩色条诊断（2026-12-21，仅软件证据）

`raspi4b_framebuffer_session.c/.h`把当前DTB板级provider和bus组合为一个显式
会话：early provider只走一次性`prepare_existing_bus`+`adopt`，固定保留区
provider走`prepare_bus`+`open`。会话负责get_surface/get_info、顺序close和
recover_close；失败时保留故障bus以便显式恢复，正常关闭后注销provider。

默认关闭的`RASPI4B_FRAMEBUFFER_SELFTEST`依赖early与platform，在
`board_late_initialize`、控制台注册后启动专用诊断。它只接受early会话，
绘制八个不同的RGB32条块到640x480 surface，逐个fill/flush，再执行全buffer
flush_all并从CPU映射读回八个中心像素验证。会话保持打开，使软件写入的图样
留在firmware framebuffer中；串口只打印
`FRAMEBUFFERTEST DRAWN visual=unverified`，明确不宣称物理显示器已接收或
正确显示。失败走recover_close，不能释放或恢复时隔离错误。

`bash tests/video/run_tests.sh` 以同一真实实现分三个独立进程运行：固定保留区/
正反向provider覆盖、early session接管和selftest绘制。session模式核对只分配
一次、取surface/info、像素flush、关闭时clean/release且对象清零；selftest模式
核对八条颜色、9次fill/flush/全量clean、样本checksum、停止后的全buffer clean
与单次release。新增7个session/selftest反向控制，与前一阶段合计25个错误源码
全部编译成功并被断言拒绝，前后基线通过。配置隔离确认selftest默认关闭，
缺early或platform依赖拒绝。

实际ARM64 early+selftest配置清洁构建真实库、启动ELF/镜像与强制保留36个
相关API的独立ELF。启动镜像实际包含early_reserve、adopt和selftest，并含
`FRAMEBUFFERTEST DRAWN visual=unverified`字符串；独立ELF无未解析符号，
既有RWX LOAD告警保留。证据 `/tmp/sinxos-framebuffer-session-manifest-20261221.json`。

以上只证明专用镜像能完成软件图样、读回和cache clean顺序。尚无真实板启动
记录、物理显示器图样/颜色/位置检查、HDMI模式/EDID/HPD、blank/电源状态、
颜色字节序转换或OS framebuffer节点；全部20类目标和原物理恢复顺序保持。


## `/dev/fb0` 字符设备与只读 metadata（2026-12-21，未做真机VFS/物理显示验收）

默认关闭的`CONFIG_BCM2835_FRAMEBUFFER_DEV`在
`drivers/video/bcm2835_framebuffer_dev.c/.h`注册resident surface为0666字符设备。
设备不分配或映射内存、不改变分辨率、不调用firmware release；owner必须保持
surface mapping和session存活直到unregister成功。unregister拒绝仍有打开文件
描述的节点，并在注销失败时保留设备。

每个file描述符以独立f_pos进行原始native-endian字节read/write。读写完整
预检NULL、方向、负位置/越界/回绕，失败不修改内存、位置或调用flush；write成功
后只flush实际写入字节区间，read不改显示内存。lseek支持SET/CUR/END并拒绝负数、
溢出和超出`size_bytes`的位置。open拒绝未知access、O_TRUNC、O_APPEND，计数
有界；read/write互斥串行，中断上下文、关闭不匹配及注销故障保留明确错误。

ioctl支持FBIOGET_VIDEOINFO、FBIOGET_PLANEINFO、FBIOGET_VSCREENINFO和
FBIOGET_FSCREENINFO：报告packed RGB32、一plane、实际width/height/pitch/CPU mapping
长度/identity physical起点，并根据RGB/BGR给出红绿蓝bit offset。第四个alpha字节
没有解释为透明度。FBIOPAN_DISPLAY、模式设置、mmap、blank、电源、vsync、cursor、
overlay、颜色转换均未实现；未知或只写命令返回not supported错误，不伪装成功。

`RASPI4B_FRAMEBUFFER_DEV`依赖early保留与platform provider，选择通用设备并
与启动彩色条diagnostic互斥。BSP glue只在DMA alias还原的physical等于CPU
identity指针时注册，初始化失败保持/重试session recover，注销先撤node再关闭
session。`board_late_initialize`成功注册后打印
`FRAMEBUFFERDEV REGISTERED /dev/fb0 visual=unverified`；该字符串不证明VFS运行期
路径、连接显示器或画面已被观察。

`bash tests/video/run_tests.sh` 新增通用设备与BSP组合夹具，覆盖open方向/标志、
NULL与越界读写、读写f_pos、精确flush长度、SEEK_SET/CUR/END与溢出、四个ioctl
字段、RGB/BGR偏移、锁失败、打开计数、注销错误与session恢复重试。19个错误
device/board glue源码全部编译并被断言拒绝，前后基线通过；配置隔离确认通用
设备默认关闭、缺surface拒绝，板级设备缺early/platform/generic或与selftest
冲突拒绝。

实际ARM64 early+device配置清洁构建真实generic/BSP设备、session/provider/bus/
surface/mailbox库、启动ELF/镜像和强制保留38个相关API的独立ELF；启动镜像
实际包含`raspi4b_framebuffer_dev_initialize`、generic注册和visual=unverified
标记，独立ELF `nm -u`为空，既有RWX LOAD告警保留。证据
`/tmp/sinxos-framebuffer-dev-manifest-20261221.json`。

尚无真实板启动、实际VFS open/read/write/ioctl、物理屏幕像素或失败恢复验收。
显示模式/EDID/HPD、blank/电源管理、颜色转换、mmap/页翻转、cursor/overlay和
全部20类剩余缺项保持。

## Display EDID（2026-12-22，只读 mailbox 读取，无显示模式/真机验收）

默认关闭的 `CONFIG_RASPBERRYPI_EDID` 及板级 `CONFIG_RASPI4B_EDID` 使用官方
Mailbox property接口的 `0x00030020` tag读取已连接HDMI/DVI设备的EDID。
请求为4字节block号，firmware响应固定136字节：block号、status和128字节块。
EDID核心要求正好34个响应字、块号一致；status为0表示该块存在，首个非零
status用于终止。块0检查EDID 1.x固定头、非零15位manufacturer ID、header
保留位、版本major=1和checksum；声明扩展块逐个检查status与checksum；并
额外请求下一块确认firmware返回status非零，防止声明数量与固件不一致。
最多保留8块/1024字节，未知扩展tag只复制不解释，任何错误均不发布输入对象。

board wrapper只从当前FDT/持久mailbox缓冲取得已校验寄存器与DMA总线地址，
执行一次只读读取；它不拥有mailbox、显示模式、HPD、framebuffer或OS节点，
不改变像素/显示状态。由于EDID响应超过原128字节共享缓冲，mailbox持久缓冲
扩为256字节、值容量58字，所有既有客户端继续共享同一串行化和超时隔离。

`test_edid.c`通过可控firmware mailbox模型覆盖有效1/3块、非零终止status、
超长扩展、缺失/额外扩展、坏header/checksum/manufacturer、短响应/错block
回显、mailbox错误及失败输出原子性。9份反向控制均编译成功并被断言拒绝；
完整mailbox/video回归、Pi 4B配置隔离及真实BSP ARM64库/普通ELF/raw镜像/
强制两API ELF通过，强制ELF `nm -u`为空，普通镜像无未使用EDID入口。
连续VPU约束之外，真实显示器EDID、HPD/模式切换、颜色/像素和真机显示仍未
验收；全部20类硬件目标仍未完成。

2026-12-22，新增默认关闭的`RASPI4B_EDID_CLI`，在Pi 4B shell注册`edid`。
`edid status`只读取上一次成功读取的内存快照并报告valid/last_error，不访问
mailbox/硬件；`edid read`显式调用`raspi4b_edid_read`一次，成功后替换快照并
输出manufacturer/product/serial/version/digital-or-analog/size_cm/blocks；
失败保存last_error、保留上一次成功快照并向shell返回原错误。输出不打印原始
EDID字节，不提供模式、HPD、blank或像素命令。测试覆盖参数、只读status、
成功/失败read、旧快照保留、正格式输出和负错误传播；7份shell反向控制编译
后被拒绝。真实BSP ARM64启用EDID_CLI后普通镜像包含命令和完整mailbox读链，
强制三符号ELF `nm -u`为空；仍无真机显示器读取或模式/像素验收。

## Framebuffer surface mapping

The framebuffer device now accepts a whole-surface `MAP_SHARED` mapping at offset
zero with an empty address hint. `PROT_READ` and `PROT_WRITE` are checked against
the descriptor's open mode, while executable and private mappings are rejected.
The returned address is the already validated identity-mapped surface pointer.
The device keeps an independent mapping count, so closing descriptors does not
release a live mapping and unregister remains busy until every mapping is gone.

`msync` validates that its range lies inside the registered mapping and calls
the platform flush for exactly that range. `munmap` removes the mapping record,
flushes the whole surface through the existing surface API and releases the
count. A failed map-registration allocation rolls the count back. As with the
camera mapping, the flat OS address space cannot enforce per-mapping permissions
or revoke a pointer a caller retained after unmap; those are explicit caller
contracts rather than MMU enforcement.

The video suite covers permission, flag, offset, length and rollback failures,
partial and overflowing `msync`, close while mapped, unregister while mapped,
partial unmap and full flush order. Five compiled mutations are rejected. The
dedicated framebuffer ARM64 image and a forced mapping/device ELF link with zero
unresolved symbols. Mode changes, page flip, vsync, blank, EDID/HPD integration
and physical display validation remain outstanding (`hardware_verified=false`).

## Explicit firmware blank control

`bcm2835_framebuffer_blank()` submits the firmware `Blank Screen` property
(tag `0x00040002`) and accepts only a one-word response that exactly echoes the
requested 0/1 state. The board device session exposes that operation through
an optional backend callback, and `/dev/fb0` maps `FBIOSET_BLANK` levels
UNBLANK..POWERDOWN to either unblank or blank. An absent callback returns
ENOTSUP and invalid levels or mailbox/echo errors are preserved.

The firmware protocol has no matching get-blank property. The layer therefore
does not snapshot, guess or automatically restore a previous state during
close, recovery or process exit; callers that must preserve display visibility
have to issue an explicit reverse transition. Tests cover exact echo,
incorrect/missing responses, all five levels, backend error propagation and
incomplete callback rejection. Physical display timing/HPD/page flip/vsync and
DSI/KMS remain unimplemented (`hardware_verified=false`).

Framebuffer显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_FRAMEBUFFER_CLI`与`--framebuffer-cli`专用构建。`fb status|open|fill RGB32HEX|color R,G,B[,A]|blank mode|close`只打开已注册的`/dev/fb0`，通过真实framebuffer ioctl读取宽高、pitch、bpp、长度及`FBIOGET_VSCREENINFO`位域；`fill`以1024字节分块沿真实write路径填满帧缓冲，由设备层逐次flush，`color`只按设备报告的RGB/RGBA位域转换8位分量，alpha字段存在时必须显式给出alpha，拒绝未知格式、越界分量和偏移；`blank`只调用设备公开的`FBIOSET_BLANK`路径，不猜颜色偏移、不修改显示模式。完整video回归（新增framebuffer shell单元、12项shell反向控制和既有HVS/HDMI/DSI/frame设备测试）、配置隔离、清洁`--framebuffer-cli`857步和默认844步ARM64构建、启用镜像含fb命令与framebuffer入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-fb-color-cli-20261224-arm64`。尚无真实HDMI/DSI显示、HPD/DDC、物理像素、颜色布局、刷新/VSync或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

Firmware DMA地址归一化阶段（2026-12-25）：`bcm2835_framebuffer_configure()`
现在接受firmware property mailbox返回的物理地址、`0x40000000 + physical`
VideoCore alias和`0xc0000000 + physical` DMA alias，并统一发布为Pi 4外设
`0xc0000000 + physical`地址；零物理地址和`0x80000000`高位混淆拒绝。
完整video回归新增三种合法返回形式与非法形式、overlay/platform/bus路径和
构建配置隔离测试通过。真机首次`--framebuffer-cli`在早期保留处PANIC，
修复后镜像尚未上板，framebuffer设备/物理显示验收仍为
`hardware_verified=false`。

Firmware DTB拓扑与零长度release响应修正（2026-12-25）：真实Pi 4 DTB中
`/soc/fb`的`firmware` phandle指向`/soc/firmware`，后者用`mboxes`绑定
mailbox；资源校验现显式核对两级链路，并拒绝直连mailbox、错误mboxes和
禁用firmware节点。第二次真机配置成功后，零长度`0x00048001` release
在部分固件上返回响应大小为0且不带通常的成功位，mailbox事务现仅对该
精确形态接受，同时保持tag、请求/响应长度、消息大小、终止符与事务有效性
检查。完整video回归、mailbox回归、构建配置隔离和`--framebuffer-cli`
镜像构建通过；真机configure已运行但release不确定路径停在PANIC，需物理
断电后复验，`hardware_verified=false`。

Firmware早期响应诊断阶段（2026-12-25）：`bcm2835_mailbox_properties_detailed()`记录每个tag的原始请求/响应长度、响应状态、外层状态、消息大小和终止符；`bcm2835_framebuffer_configure_detailed()`记录configure与几何查询及raw allocation、归一化和校验结果；早期预留和探针另存release快照。只读getter供`up_allocate_heap()`在失败现场输出`diag_*`，普通API的接受条件和返回语义不变，不增加mailbox事务。mailbox、framebuffer、平台、完整video、配置隔离与ARM64构建通过；板卡需GLOBAL_EN完整断电后上板，真实framebuffer仍未验收，`hardware_verified=false`。
