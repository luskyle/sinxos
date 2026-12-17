# 网络驱动

`loopback.c` 移植自 [Apache NuttX 固定版本](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/drivers/net/loopback.c)，
Apache-2.0。`CONFIG_NET_LOOPBACK` 启用软件回环，当前要求单核、
高优先级工作队列且不支持组播。`--loopback-test` 的真机 UDP 收发
只经过软件回环，不测试物理网卡。主机测试：`./tests/loopback/run_tests.sh`。

- [mdio](mdio/README.md)：GENET MDIO 控制器。
- [phy](phy/README.md)：Clause 22 标识、链路解析、协商重启及软复位初始化。
- [bcmgenet](bcmgenet/README.md)：GENET MAC 地址、UMAC 数据通路和内部环回 DMA 诊断。

GENET 已通过单帧内部 MAC 环回和物理 RGMII/PHY ARP 请求/回复验证
DMA 环收发路径；中断驱动、持续流量、缓冲区生命周期和网络栈尚未
完成，设备树资源发现不代表网卡可用。
