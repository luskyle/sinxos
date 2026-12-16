# 网络驱动

`loopback.c` 移植自 [Apache NuttX 固定版本](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/drivers/net/loopback.c)，
Apache-2.0。`CONFIG_NET_LOOPBACK` 启用软件回环，当前要求单核、
高优先级工作队列且不支持组播。`--loopback-test` 的真机 UDP 收发
只经过软件回环，不测试物理网卡。主机测试：`./tests/loopback/run_tests.sh`。

- [mdio](mdio/README.md)：GENET MDIO 控制器。
- [phy](phy/README.md)：Clause 22 标识、链路解析及协商重启。
- [bcmgenet](bcmgenet/README.md)：GENET MAC 地址配置。

GENET MAC、DMA 和物理网络收发尚未完成；设备树资源发现不代表网卡可用。
