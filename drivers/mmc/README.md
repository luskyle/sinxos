# SDHCI / SDIO 主机支持

`sdhci_sdio.c` / `sdhci_sdio.h` 是 Apache-2.0 的独立实现，寄存器布局、
复位、时钟分频、命令/响应及 CMD52 格式对照 Linux v6.12
`drivers/mmc/host/sdhci.c` 和 `sdhci-iproc.c`（GPL-2.0+）核对；不包含
任何 Linux 源码。当前提供：

- 通过板级回调访问 SDHCI 寄存器（不直接绑定 MMIO 基址）。
- 有界等待的控制器复位、3.3 V 供电、初始化时钟（400 kHz）和命令发送。
- SDIO CMD0、CMD5（OCR/功能数）、CMD3（RCA）、CMD7（选择卡）。
- 轮询 CMD52 单字节读写，读取 CCCR、Common CIS 指针/开头及 Function 1
  基本寄存器。

未实现：中断、SDIO 数据块传输、CMD53、SDIO IRQ、4-bit 总线切换、
多块传输和卡移除恢复。`raspi4b_sdio.c` 负责验证 `mmcnr@7e300000` 的
设备树资源、SDIO 引脚、CPRMAN EMMC 时钟和 WL_ON 固件 GPIO，并完成
一次只读识别诊断。诊断使用轮询模式，不占用共享的 GIC IRQ 158。

主机测试：

```sh
./tests/mmc/run_tests.sh   # SDHCI/SDIO 命令状态机与 CMD52/CCCR/CIS
./tests/sdio/run_tests.sh  # 板级设备树发现与边界校验
```

真机选项：`./scripts/build_rpi4b_cli.sh --sdio-test`。Pi 4B 真机输出
`SDIOTEST PASS`（CMD5/CMD3/CMD7、CCCR、Common CIS 与 Function 1 FBR，
WL_ON 状态已恢复）；镜像 SHA-256
`5725e9227f40cf0e5c4323b58b243841387acee98179439f79fdfe0f1572ee05`。
仍不支持 CMD53、中断、4-bit 总线和 Wi-Fi/蓝牙协议栈。
