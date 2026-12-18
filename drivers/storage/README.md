# 只读 SCSI 公共核心

`scsi.c/.h` 是本项目独立 Apache-2.0 实现，当前随 `CONFIG_XHCI`
编译，传输接口本身不依赖 USB。`drivers/usb/usb_msc.c` 把它接到实际
BOT/xHCI；目前没有块设备注册、VFS/BSP 调用或 USB 存储真机证据。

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
再按恢复顺序完成指定 USB 存储设备真机验收。
