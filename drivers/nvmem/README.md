# Raspberry Pi OTP

`rpi_otp.c/.h` 是独立 Apache-2.0 只读实现，协议参考 Raspberry Pi Linux
`rpi-6.6.y` 的 `drivers/nvmem/raspberrypi-otp.c`（提交
`bba53a117a4a5c29da892962332ff1605990e17a`，SHA-256
`984cca94c0e3be0aff3ebb3395e17a2f41791b47cc279c58f458b837f08f3922`；
原文件为 GPL-2.0/BSD-3-Clause 双许可，本实现未复制其代码）。

`CONFIG_RPI_OTP` 默认关闭并依赖 `CONFIG_BCM2835_MAILBOX`。调用者零初始化
`struct rpi_otp_s` 并显式提供 mailbox 映射、总线地址、OTP block 与 1..192
字长度；最大需要超过 192 字的块必须分多次描述或扩展实现，不能静默截断。
`rpi_otp_read` 接受 4 字节对齐 offset/length，使用 `GET_USER_OTP`
`0x00030024` 逐块请求；每个 mailbox property 最多承载 26 值字，其中前三字
为 `block/index/words`，因此每次最多读取 23 个 OTP 字。

读取先把全部响应暂存到独立缓冲，只有每一块的 mailbox 调用成功且响应长度
足够时才一次性复制给调用者；超时、错误或短响应不发布部分数据。驱动没有
OTP 写函数，也不因 DTB 的 `rw` 属性开放写入口。初始化只保存描述，不访问
mailbox；`uninitialize` 清空描述。无 DTB 解析、板级注册、boot 调用或真机
OTP 读取验收。

主机测试：`./tests/nvmem/run_tests.sh`，覆盖参数、对齐/边界、单/多块读取、
请求内容、短响应、mailbox 失败、分配失败和失败不发布。
默认关闭的 `RASPI4B_OTP_CLI` 另注册 `otp open|status|close|probe REGION`；
probe 读取完整块后擦除暂存，只报告字节数与非零计数，不向串口打印 OTP
内容，也不提供任何写命令。
