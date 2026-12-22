# BCM2711 V3D 4.2 只读识别驱动

`bcm2711_v3d.c` 是 Raspberry Pi 4B BCM2711 V3D 4.2 的只读身份识别层。
寄存器偏移和字段含义依据 Linux `rpi-6.6.y` 的公开 V3D 头文件与驱动核对：
hub `IDENT0..3` 为 `0x08..0x14`，core0 `IDENT0..2` 为 `0x00..0x08`；
`IDENT1` 解码技术版本、修订、core/host 数及 MSO/TSY/TFU/L3C 能力，
`IDENT2` 的 bit 8 表示 MMU。实现为本项目独立编写的 Apache-2.0 代码。

`bcm2711_v3d_read_identity` 通过只读 `read32` 回调读取上述七个字，要求两个
窗口非空、对齐且不同，只接受技术版本 42、单 core 和 MMU，并拒绝全 1 的
core 身份。任一次读取失败、版本或能力不符都不发布输出；原值和解码字段
仅在全部检查通过后一次写入调用者缓冲。V3D 窗口和寄存器定义尚未得到
BCM2711 完整公开寄存器手册确认，因此该层不解释命令流、中断或 MMU 位图。

板级层使用运行时 DTB 精确校验 `/v3dbus/v3d@7ec04000`：父节点必须为活动的
`simple-bus`，经过 `/v3dbus` `ranges` 转换后的窗口必须为 hub
`0xfec00000/0x4000` 与 core0 `0xfec04000/0x4000`，`reg-names` 必须为
`"hub", "core0"`，中断必须为 GIC SPI 74（IRQ 106，高电平），clock 5 必须由
CPRMAN phandle 指向的节点提供，power domain 1 和 reset 0 必须由指定 PM
节点提供。校验不访问 MMIO 或固件，也不修改 DTB。原厂 Pi 4B DTB 将该节点
标为 `disabled`，所以默认校验返回 `-ENODEV`；只有外部提供显式启用的节点
或 overlay 后才会进入硬件探测。

`raspi4b_v3d_probe` 在探测前要求 firmware power domain 1 已开启且 firmware
clock 5 已启用，读取七个识别字后再做一次电源和时钟状态核对。状态在读取
期间发生漂移返回 `-EUCLEAN` 且不发布结果；域关闭或时钟未开返回 `-EAGAIN`，
不自动上电或开钟。`RASPI4B_V3D` 由 `board_late_initialize` 显式调用并缓存
结果；`RASPI4B_V3D_SELFTEST` 在控制台注册后以 `V3DTEST` 输出缓存的
`PASS`、原厂 disabled 节点的 `SKIP error=-19` 或其他探测错误。

当前没有 reset 会话、MMU 页表、GIC IRQ 处理、作业调度、命令提交、着色器、
缓存控制、渲染、显示管线或视频编解码；不注册 `/dev/dri` 或任何图形 ABI。
`tests/gpu/run_tests.sh` 使用 ASan/UBSan 和 DTB 夹具覆盖七次读取故障、
参数与版本/能力拒绝、电源与时钟故障及漂移、资源字段逐项破坏、原厂 DTB
disabled 节点和六份源码反向控制。尚无真机 V3D 读取、reset/MMU/提交或渲染
验收，`hardware_verified=false`。
