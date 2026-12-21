# BCM RNG200

`bcm_rng200.c` 基于 [OP-TEE 固定版本](https://github.com/OP-TEE/optee_os/blob/bce2f88ab347b28f4149dacef2ad48ac67a500b6/core/drivers/bcm_hwrng.c)，
版权属于 Broadcom，BSD-2-Clause；许可见
[bcm-rng200.txt](../../docs/licenses/bcm-rng200.txt)。
`CONFIG_BCM_RNG200` 默认关闭，要求 ARM64；Pi 4B 使用 `--rng200`
显式注册只读 `/dev/hwrng0`，`--rng200-test` 附加启动自检。

调用方须验证资源并负责控制器所有权。设备每次最多读取 128 字节，
可能短读，不支持非阻塞打开；原始输出未接入熵池，也未经熵质量认证，
不能作为加密随机源使用。主机测试：`./tests/rng200/run_tests.sh`；
原始读取经 Pi 4B 真机验证。

`bcm_rng200_session_*` 提供默认不启用的受控会话：初始化只读取并保存
CONTROL，不写寄存器；只接纳全零禁用态或已有合法使能态。读取仅在全零
掩码时置使能位并读回核对，检查硬件健康位、拒绝全零/全一及连续四个
相同字，任一失败不发布输出并保留 FAULT。关闭或显式恢复只还原原始低位
掩码并保留未知高位，要求读回一致；外部控制漂移不会被覆盖。活动会话与
原始读取共享锁并互斥。此会话仍未接入熵池、未提供熵质量评估或密码学
认证，`hardware_verified=false`。
