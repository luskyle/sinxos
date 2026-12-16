# MII PHY 链路解析

`mii_link.c` 包含项目现有链路诊断的公共提取，以及适配自
[Zephyr 固定版本 PHY 实现](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/phy/phy_mii.c)
的标识读取，保留上游版权，Apache-2.0；不是完整移植的上游 PHY
驱动。`CONFIG_MII_PHY_LINK` 默认关闭；调用者通过 `mii_read_t`
提供 Clause 22 寄存器读取。

接口读取 PHY 标识或尽力读取已协商的铜缆链路速率和双工状态，失败时
不修改输出；读取不是原子快照。自动协商重启接口要求调用者独占并
串行化 PHY 配置，拒绝复位、隔离、掉电等状态；写入出错后不能假定
设备未发生变化。它不提供完整 PHY 配置或持续链路监控。
主机测试：`./tests/genet/run_mdio_tests.sh`；树莓派 4B 已真机验证
链路读取和一次自动协商重启，不代表所有 PHY 或链路变化场景已通过。
