# 网络驱动

`loopback.c` 移植自 [Apache NuttX 固定版本](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/drivers/net/loopback.c)，
Apache-2.0。`CONFIG_NET_LOOPBACK` 启用软件回环，当前要求单核、
高优先级工作队列且不支持组播。`--loopback-test` 的真机 UDP 收发
只经过软件回环，不测试物理网卡。主机测试：`./tests/loopback/run_tests.sh`。

- [mdio](mdio/README.md)：GENET MDIO 控制器。
- [phy](phy/README.md)：Clause 22 标识、链路解析、协商重启及软复位初始化。
- [bcmgenet](bcmgenet/README.md)：GENET MAC、DMA/IRQ 与单核 IPv4 网卡适配。

GENET 已通过 513 次物理 ARP/IRQ 诊断，并接入现有 IPv4/ARP/UDP 栈。
100 Mbps 下 529 次 UDP 回显和两次接口启停真机通过；千兆诊断仍因
对端 CRC 错误丢包失败，不能据此宣称千兆稳定。尚需冷启动独立初始化、
链路变化、持续流量/背压和完整恢复。默认启动不自动注册物理网卡。
