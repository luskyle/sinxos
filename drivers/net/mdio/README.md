# GENET MDIO

`bcmgenet_mdio.c` 基于 [Zephyr 固定版本](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/mdio/mdio_bcmgenet.c)，
保留原版权，Apache-2.0。`CONFIG_BCMGENET_MDIO` 默认关闭，要求 ARM64。
调用者须验证并映射命令寄存器，负责 PHY 配置和资源生命周期。

Clause 22 读写串行化并有界轮询；读失败不修改输出。写入提交后即使
报错也不能假设 PHY 未改变，不能盲目重试。默认板级诊断只读取；
独立的 `--genet-phy-restart-test` 真机验证过写入以重启自动协商，
该诊断会短暂中断链路，不提供完整 PHY 初始化。

主机测试：`./tests/genet/run_mdio_tests.sh`。Pi 4B 的 PHY 标识和
链路读取已真机验证，不等同于 MAC 收发可用。
