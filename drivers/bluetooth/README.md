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
