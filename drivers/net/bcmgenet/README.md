# BCM GENET MAC

MAC 地址寄存器写入参考 Zephyr
[`eth_bcmgenet.c`](https://github.com/zephyrproject-rtos/zephyr/blob/9c14df822162046618a90ca6b3a65b45350bdf3f/drivers/ethernet/eth_bcmgenet.c)，
保留原版权和 Apache-2.0 许可。该模块只在调用者独占控制器、MAC
和 DMA 均已停止时设置地址，校验写入并支持恢复原始寄存器。
停止位不是 DMA 排空或缓冲区可复用的证明。尚无完整网卡驱动。

通过 `CONFIG_BCMGENET_MAC` 构建；`./tests/genet/run_mdio_tests.sh`
测试寄存器写入、停止状态与失败恢复。真机诊断及限制见
[硬件指南](../../../docs/rpi4b-hardware.md)。

`CONFIG_BCMGENET_DMA` 启用有界 DMA 停止流程；保留 Zephyr 的控制
寄存器操作思路，顺序和状态检查参考 Linux v6.12 GENET。调用者必须
独占控制器，失败可能留下部分停止状态；成功也不授权回收 DMA 缓冲区。
同一主机测试覆盖顺序、超时和部分失败；真机只验证已停用状态。
