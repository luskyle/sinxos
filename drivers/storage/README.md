# 只读 SCSI 公共核心

`scsi.c/.h` 是本项目独立 Apache-2.0 实现，当前随 `CONFIG_XHCI`
编译，传输接口本身不依赖 USB。`drivers/usb/usb_msc.c` 把它接到实际
BOT/xHCI。默认关闭的 `CONFIG_SCSI_BLOCK` 提供显式只读 VFS 块接口；
目前没有 BSP 块节点绑定或 USB 存储真机证据；公共 SCSI 已接入
Pi 4B 独立只读 RAM 诊断。

命令及参数依据 Seagate **SCSI Commands Reference Manual, Rev. M**
（文件 `100293068m.pdf`）的 2.4.1.1/2.4.1.2、3.8、3.18、3.20、
3.24、3.25、3.40，参考
[厂商原始手册](https://www.seagate.com/content/dam/seagate/migrated-assets/staticfiles/support/docs/manual/Interface%20manuals/100293068m.pdf)。
PDF SHA-256：
`7018ef21a061d3cfc0053651a9c9b9173f37e54add942dd5423d836d4737049e`。
没有复制第三方驱动源码。

调用方零初始化并持续持有精确的 `scsi_device_s` 和独立 CPU staging。
所有调用必须由底层 controller 的同一 owner 串行化，`busy` 只是重入
拒绝，不是锁。初始化不发 I/O；复制对象不是新句柄。CPU staging
至少容纳 transport 的最大单次读取（252–65536 字节），不能使用
8 KiB 内核栈上的 64 KiB 数组，也不能和 transport DMA bounce 共用。

- `scsi_probe` 依次发 INQUIRY36、TEST UNIT READY、READ CAPACITY10；
  CAPACITY10 的 last LBA 为 `ffffffff` 或 INQUIRY PROTECT 置位时再发
  CAPACITY16。只接受已连接的 direct-access PDT0；其他类型不注册。
  检查完整返回、块长非零且不超过 transport、两份容量/块长一致性、
  CAPACITY16 的 RC_BASIS/P_TYPE，拒绝 last LBA=`UINT64_MAX`。
  任意非零可容纳块长均可，包括 1/512/520/4096/65536，不假设 512
  或二次幂。块数保留 uint64，不计算可能溢出的总字节数。
- 完整探测成功才发布 geometry/ready 和递增非零 generation。失败时
  旧 geometry 只供诊断，不可读盘；需 owner 显式恢复 transport 后重新
  probe。RC_BASIS0 仅描述设备报告的初始连续范围，不宣称完整 zoned
  支持。PROT_EN/P_TYPE 仅作为元数据保留，READ 的 RDPROTECT=0，
  不传输 PI，不宣称完整保护信息支持或完整 legacy SCSI 兼容。
- `scsi_read` 先验证整请求范围、字节数、CPU 指针溢出和别名。预检
  拒绝不修改输出及 `*completed`；通过预检后从零开始计数。零块请求
  不发命令，允许 LBA 等于块数。按 transport 容量分块，READ10 每次
  最多 65535 块、不跨 32 位地址边界，高地址使用 READ16。
- 每个 chunk 先进入独立 staging，只有命令成功且返回完整块才复制。
  错误 chunk 不发布；已成功的前缀保留，`*completed` 精确计数。
  任一 I/O/协议错误令 ready 失效。没有写、START/STOP、锁盘、模式
  切换、自动挂载、自动 probe 或命令重放。
- 仅已知 status1 发一次 REQUEST SENSE252，不递归、不重发原命令。
  transport 错误不发 sense。fixed70/71 要求完整至少 18 字节，
  descriptor72/73 至少 8 字节；验证声明总长不超过 252、完整 descriptor
  长度和类型唯一性，忽略尾部 padding，畸形输入不发布解析结果。
  NOT READY/3a→ENOMEDIUM、其他 NOT READY→EAGAIN、
  UNIT ATTENTION→ESTALE、ILLEGAL REQUEST→ENOTSUP、
  DATA PROTECT→EACCES；deferred 和其他错误→EIO。记录原 opcode、
  命令错误和独立 sense 错误；没有上层隐式 retry。

测试：

```sh
./tests/storage/run_tests.sh
./tests/usb/run_tests.sh
./scripts/build_rpi4b_cli.sh --xhci-test
./scripts/build_rpi4b_cli.sh --xhci-hub-test
```

2026-12-18 ASan/UBSan 下通用目标 1426 个场景通过，覆盖独立 CDB
脚本、端序、容量和块长、READ10/16 边界及分块、sense 格式/错误映射、
短读/失败块不发布、重入/别名/溢出、generation 和显式重新探测。
实际 SCSI→MSC→BOT→xHCI 组合 117 个场景、719 条命令链通过，
覆盖 FS/HS 根设备及四种最近/继承 single/multi-TT 拓扑；CBW 中的
CDB 在调用生产 API 前由独立脚本确定，不从实际命令反向生成 expected。
24 份编译成功的反向控制均被断言拒绝。完整 USB suite 和两种 ARM64
库/镜像构建通过，既有 RWX LOAD 告警仍在。

正常 ELF 尚未提取 SCSI/MSC/BOT 对象。另存显式保留 API 的独立 ELF
实际链接且无未定义符号，没有替换正常镜像或上板。下一步为只读
block/VFS 适配、controller 统一串行与生命周期、显式 BSP RAM 诊断，
再按恢复顺序完成指定 USB 存储设备真机验收。后续只读块接口如下。

`scsi_block.c/.h` 随 `CONFIG_SCSI_BLOCK` 编译，要求 XHCI、ARM64、
flat、单核和 mountpoint 支持，默认关闭。不更改默认文件系统 ABI。
owner 显式提供已完成 probe 的 SCSI 对象和独占 `/dev/<leaf>` 路径，
通过 `scsi_block_register` 注册 0444 节点；不发探测、写、挂载或 reset。
数据操作使用实际 `scsi_read`，没有替代传输或虚构主机操作。

- 必须提供与**所有** controller、Hub/类调用、恢复和停机共用的有界
  lock/unlock/quarantine。局部 MSC mutex 不满足契约。这三个 block
  生命周期 API 自己取得锁，不能持锁调用。失败 lock 不持锁；失败
  unlock 不能在 quarantine 生效前放行其他 controller 用户。任何
  unlock 错误都要求 owner 隔离整个 controller；已记录 sync_error
  的对象也直接拒绝再锁，不由下一 task 猜测性重试 unlock。
  Pi 4B 已提供常驻同步 owner 并包住现有 BSP 诊断；尚未在 BSP 注册块节点。
- 注册前检查当前 `blkcnt_t`、`blksize_t` 及总字节数的 `off_t` 表示
  能力，拒绝溢出或负值，绝不截断容量。当前 VFS `blksize_t` 是有符号
  16 位；未配置 `FS_LARGEFILE` 时 `blkcnt_t` 是无符号 32 位、
  `off_t` 是有符号 32 位，因此总容量超过 INT32_MAX 字节会拒绝。
  `FS_LARGEFILE` 则使用 64 位块数/offset。也检查 `fs_stat` 和 block
  proxy 的总字节表示，不因 SCSI 能报告大容量就向 VFS 发布错误值。
- 取得锁后再次检查对象是否已被注册，避免等待期间清掉另一调用的对象
  和引用。记录注册时 generation/geometry，介质失效或代次变化后拒绝
  读取；显式 reprobe 也不能把已有 inode 指向新介质，须换新 block
  对象。geometry 此时报告 unavailable/mediachanged，且不发布旧容量。
- `read` 返回验证过的块数；错误前已有完整 chunk 时返回其短前缀，
  `last_read_error/last_completed` 留存诊断。失败 chunk 不发布，
  后续操作看到失效介质，不重试。unlock 失败返回 EUCLEAN；已复制
  的已知前缀可能仍在 buffer，owner 必须保留资源。geometry 只在
  unlock 成功后发布。`write` 不提供，ioctl 返回 ENOTTY，普通 unlink
  返回 EPERM；仅 owner 负责设备节点生命周期。
- `scsi_block_offline` 等待已有操作完成后拒绝新 open/read，并断开
  transport 指针；原 open 仍可 close。只有 offline 成功，owner
  才能按 transport 本身的规则关闭 slot/controller、退役 DMA。
  offline 不是 DMA 停机或外设恢复证明。
- `scsi_block_detach` 要求 offline 且成功 open 计数归零，路径移除只
  尝试一次。本树 `unregister_blockdriver` 调 `inode_remove` **先移除
  路径再检查引用**，EBUSY 已经表示路径不可见，旧 inode 仍可能回调。
  所有移除尝试都令对象进入 RETIRED；保留原始 namespace_error，重复
  detach 返回 EALREADY，不再动可能已被新节点占用的路径。其他错误
  可能仍留离线节点，交外部 namespace 恢复处理。
- 发布过的对象、owner 与 lock context 始终作为常驻 tombstone 保留，
  不在关闭或 detach 后清零复用；没有自动 free。旧 inode 可返回错误/
  unavailable，但不再解引用已退役 transport，也不可能访问新介质。
  调用方独占节点路径，并保持所有 CPU 对象远离 DMA workspace。

此阶段独立实现只依赖本树 `sinxos/fs/fs.h` 的 block_operations/
geometry 和实际 `libs/fs/driver/fs_{register,unregister,open,close}blockdriver.c`、
`libs/fs/inode/fs_inoderemove.c` 的生命周期语义，没有复制第三方实现。

新增 ASan/UBSan 验证：83 个 block 场景分别以 32/64 位文件系统 ABI
和有/无 pseudofs operations 编译运行，共四组。覆盖容量/块长/总字节
边界、共享 owner、注册等待竞争、open/close、部分读、代次变化、unlock
隔离、offline/失败移除、EBUSY 后延迟回调和同路径新介质。真实
block→SCSI→MSC→BOT→xHCI 各 ABI 30 个会话，分别 145/185 条 wire
命令，覆盖五种 root/TT 拓扑；wire 内检查共享 owner 始终被持有，
组合模型调用生产 xhci_stop 后 poison transport，旧 inode 仍安全返回。
19 份编译成功的错误实现分别被两种 ABI 的断言拒绝（38 次拒绝）。
四种非法配置由生产驱动 CMake guard 拒绝。

32/64 位 ABI 的两个隔离 ARM64 目录已编译库及正常 ELF；正常 BSP
仍未提取存储对象。另存显式保留全部 11 个 storage/MSC/BOT API 的
ELF 实际链接且无未定义符号。未生成这些隔离配置的板卡镜像、未上板。
Pi 4B 实际 owner 已接入根/Hub BSP 诊断，并以同一 callbacks 组合
block/SCSI 验证两个 ABI 的读、退役和全 controller 隔离。该 owner
仅用于当前单核 task context；unlock 不确定时先禁止调度，再隔离，
最后恢复调度。270 个锁模型和 12 份编译成功的反向控制通过，
两种正常 ARM64 ELF 实际提取 owner API；尚无 BSP 存储 RAM
诊断入口、块节点绑定或新增真机验收。随后新增默认关闭的
`raspi4b_usb_storage` BSP 会话 helper，已组合实际配置/BOT/MSC/SCSI/
xHCI，在 RAM 比较首末块并可核对外部 CRC；144 个组合会话/750 条
命令通过。它不负责端口/看门狗/控制器生命周期，尚未接启动或 shell；
该 helper 阶段尚未接入显式 BSP 诊断，成功关闭 slot/Halt 后才退役。

后续 `--usb-storage-test` 已接上显式 BSP 启动入口及端口/watchdog/
slot/Halt/retire 生命周期，原先的 helper 保留契约不变。入口要求明确
目标和上游供电额度，首末块各读两次，重复全字节一致和外部期望 CRC
匹配分开报告。173个实际 BSP/Hub/helper/SCSI/MSC/BOT/xHCI场景、
280条命令、54个启动入口场景与18份编译成功反向控制通过。CRC/仅
重复比较两种专用 ARM64 ELF 实际提取 SCSI/MSC/BOT/helper，对应
板卡镜像已生成但未加载；原 root/Hub 镜像也重建通过，既有 RWX
告警仍在。没有新增块节点、写/挂载或介质真机验收，物理恢复顺序及
完整20类硬件范围保持。

SD块设备显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_SD_CLI`与`--sd-cli`专用构建。`sd status|open ro|rw|read sector|write sector byte|close`通过真实`open_blockdriver`打开已注册的`/dev/mmcsd0`，先读geometry再按512字节扇区范围校验；只读会话始终可用，写入仅在`RASPI4B_SD_WRITE`下开放并继续受现有FAT数据分区写边界约束。命令不扫描、不自动切换写权限、不重放扇区，启动时不访问介质。完整storage回归（新增只读/写两种ABI的SD shell单元及反向控制）、配置隔离、清洁`--sd-cli`846步和默认844步ARM64构建、启用镜像含sd命令与块驱动入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-sd-cli-20261224-arm64`。尚无真实SD卡扇区读写、介质错误/热插拔、FAT分区边界真机验证、写回数据持久性或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

USB只读存储恢复后续（2026-12-24）：`raspi4b_usb_storage_reset`现在只对保留的BOT/SCSI会话执行真实`usb_bot_reset`，调用者须持有共享owner；两条bulk pipe停止、class reset、CLEAR_FEATURE/GET_STATUS和端点重建之后，SCSI仍保持not-ready，必须显式reprobe。它不重放失败命令，不释放Slot或DMA。USB回归新增恢复与拒绝控制，ARM64启用/默认镜像及符号隔离通过；仍没有持久块节点绑定、真实介质故障恢复或真机验收。
