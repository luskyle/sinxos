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

`chacha20_rng.c` 是独立的 Apache-2.0 洁净实现：RFC 8439 ChaCha20 block、
draft-irtf-cfrg-xchacha HChaCha20 和快速密钥擦除生成器。初始化用两个
HChaCha20 阶段消费全部 64 字节调用者种子；每次生成用 64 字节 ChaCha20
块的前 32 字节替换当前 256 位密钥，只发布后 32 字节，并在栈上擦除整块。
非 32 字节倍数的请求会丢弃该轮剩余输出，不重放密钥。核心不接受全零种子，
不读取硬件，也不以时钟填充熵。调用者负责串行化与保密，状态含密钥，不提供
fork 语义或认证声明。

`RASPI4B_RNG200_RANDOM` 在板级用 RNG200 受控会话采集 16 个健康筛选字
（64 字节），初始化上述生成器后立即清零原始种子并关闭/恢复 RNG200
控制寄存器，再允许发布 `/dev/random` 与 `/dev/urandom`。两个节点都是
只读、已就绪、共享同一生成器；`open` 支持 `O_NONBLOCK`，每次读取最多
4096 字节并允许短读。`RASPI4B_RNG200_RANDOM_BOOT` 默认关闭，仅在显式
启用时由 `board_late_initialize` 播种并注册；失败不发布未播种节点。
启用 `RASPI4B_RNG200_RANDOM` 时，`arc4random_buf` 会先走 `getrandom`，
设备不可用时仍保留原有回退路径。原始 `/dev/hwrng0` 的既有行为不变。
这仍未进行熵质量估计、密码学认证、侧信道测量或真机随机设备验收。
