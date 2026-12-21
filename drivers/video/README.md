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
