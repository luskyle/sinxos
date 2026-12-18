# MII PHY 链路解析与初始化

`mii_link.c` 包含项目现有链路诊断的公共提取，以及适配自
[Zephyr 固定版本 PHY 实现](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/phy/phy_mii.c)
的标识读取，保留上游版权，Apache-2.0；不是完整移植的上游 PHY
驱动。`CONFIG_MII_PHY_LINK` 默认关闭；调用者通过 `mii_read_t`
提供 Clause 22 寄存器读取。

接口读取 PHY 标识或尽力读取已协商的铜缆链路速率和双工状态，失败时
不修改输出；读取不是原子快照。自动协商重启接口要求调用者独占并
串行化 PHY 配置，拒绝复位、隔离、掉电等状态；写入出错后不能假定
设备未发生变化。

`mii_phy_initialize` 在独占 PHY/MDIO 的前提下执行有界 Clause 22
软复位，依据 BMSR 的 10/100 能力和扩展状态中的 1000BASE-T 全双工
能力设置广告，保留 1000BASE-T 控制寄存器中与广告无关的主从位，
清除本 MAC 不支持的 1000BASE-T 半双工广告，再重启自协商。保存的
快照仅包含 BMCR、ANAR 和 1000BASE-T 控制寄存器；复位可能改变
快照之外的 PHY 专属配置（如 EEE、LED 或延迟设置），恢复接口只
恢复这三个寄存器并校验读回。初始化失败会尝试回滚并返回 `-EUCLEAN`
表示状态未知；`mii_phy_wait_link` 只在调用者给定的有限时间内轮询
已完成协商的铜缆链路，不修改输出中的失败值。

主机测试：`./tests/genet/run_mdio_tests.sh`，覆盖复位和重启超时、
写入/回读失败、回滚失败、能力缺失及链路等待边界。树莓派 4B 已用
独立真机诊断验证一次 `--genet-phy-init-test`：软复位、能力广告、
链路恢复并恢复原始三个寄存器；不代表冷启动时钟/引脚、其他 PHY
寄存器、MAC/DMA 或实际报文收发的完成。

`mii_phy_limit_speed` 可在独占 MDIO 时把既有自动协商广告临时限制到
10 或 100 Mbps，不复位 PHY、不写厂商寄存器，也不新增原先未广告的
模式。保留 pause/selector、主从配置，清除超出上限的模式和不支持的
100BASE-T4，保存可交 `mii_phy_restore` 的快照；失败尝试回滚，
`-EUCLEAN` 表示恢复未知。主机测试覆盖模式保留、参数、写入故障和
回滚失败。100 Mbps 限速、UDP 数据收发、恢复原广告和 1000 Mbps
链路已在 Pi 4B RAM 诊断验证；10 Mbps 目前只有主机模型证据。
