# BCM2711 PCIe 主控制器

`pcie_brcmstb.c/.h` 是 Apache-2.0 独立实现，寄存器及初始化顺序对照
Linux v6.12 `drivers/pci/controller/pcie-brcmstb.c`（GPL-2.0+）核对，
不包含 Linux 源码。`CONFIG_PCIE_BRCMSTB` 提供受限的单控制器接口：

- 通过调用者提供的 MMIO、延时回调访问控制器。
- 验证一个 outbound 和一个 inbound DMA 窗口，复位并等待链路。
- 配置 bridge bus/window，通过配置空间访问根桥及直接连接的端点。
- 提供有界 SSC/MDIO 操作；板级负责 VL805 固件复位通知和 BAR 分配。

这尚未接入通用 `pci_register_controller()` 框架，也没有 INTx/MSI 启用、
多桥拓扑、热插拔或运行中故障恢复。BSP 必须检查 DTB、全部映射范围与
`no-map`，并在可能挂起的访问前启动 PM 看门狗。初始化会改变桥和
端点状态，不能用纯资源发现选项代替初始化。

新增只读 `pcie_capability_enumerate/read_msi/read_msix`，沿标准
configuration-space capability list 枚举 MSI、MSI-X、PCI Express、PM 和
Slot ID，校验范围、对齐、重复和环路，并读取 INTx pin、MSI address/data
以及 MSI-X table/PBA 字段。它不修改 command、BAR、MSI/MSI-X enable/mask
或任何设备状态；BCM2711 提供只读 16 位配置访问适配器供该层使用。

新增`pcie_intx_state_initialize/enable/restore`单一`COMMAND.INTx Disable`
状态机。初始化要求同一次能力枚举报告INTA..INTD且当前command仍等于枚举
快照，写后精确读回；设备原本已使能INTx时enable不写寄存器。恢复要求当前
command是原值或本次目标值，第三值拒绝；一旦尝试写就保留active，写失败、
写丢失或读回失败都可通过restore复核并重试。该层只改command第10位，不写
MSI/MSI-X能力、地址、数据、BAR或桥路由，也不声称GIC已连接或中断可投递。

新增 `pcie_brcmstb_msi_initialize/msi_mask`，按 BCM2711 修订 3.x 的
内部 MSI 接收器寄存器合同选择目标地址、配置数据、屏蔽全部 32 路并
清除旧 pending。初始化仅在该层成功后把接收器标记为可用，所有向量仍
保持屏蔽；任何回读或清理失败都会撤销地址/数据并保留隔离状态。它不
分配向量、不写设备 MSI capability、不接 GIC 或 ISR。

新增 `pcie_msi_endpoint_initialize/start/stop/close`，用32位配置空间读写
保存并验证一个单向量MSI capability：要求原capability禁用，接受32位
与64位地址布局但当前只编程32位目标地址（64位布局的 Message Address
Upper 显式写0），写入目标和数据后逐DWORD回读，失败回滚到禁用原状态
（含原始 Upper Address 恢复）。per-vector mask 仍不支持。新增
`bcm2711_pcie_msi_irq_*`管理父GIC和32路向量槽位，`start`在屏蔽并证明
无pending后才注册GIC，显式`arm`才解除单路屏蔽；ISR验证pending、清除、
回调并在失败时保持全屏蔽和隔离状态。目前没有默认消费者或真实设备接入。

新增 `pcie_msi_session_*` 编排上述两层：start 依次完成控制器全屏蔽、
GIC attach/enable、单路 arm 和端点 Enable，stop 依次关闭端点源、
GIC 路由和控制器向量；失败保留所属资源并要求显式 recover。Message Data
使用16位配置写，BCM2711提供保留相邻半字的`write_cfg16`。没有默认启动
消费者，也没有把VL805或其他设备绑定到该会话。

主机测试：

```sh
./tests/pcie/run_tests.sh
./tests/dtinfo/run_pcie_tests.sh
```

`./scripts/build_rpi4b_cli.sh --pcie-bringup-test` 在 Rev 1.4 Pi 4B
真机 RAM 启动通过 `PCIEBRINGUP PASS stage=7 link=1`，发现根桥
`14e4:2711`、VL805 `1106:3483`，配置 4 KiB BAR，并通过 `PCIEXHCI`
读取 xHCI 能力。bridge bus/window 配置完成后才发 VL805 reset 通知。
完整镜像、日志和历史访问异常见[硬件指南](../../docs/rpi4b-hardware.md)。

新增`pcie_intx_session_*`把设备INTx状态机与调用方明确提供的单路GIC attach/enable/detach/disable组合。start先用`pcie_intx_state_prepare()`只读确认设备command未漂移（该预检不要求写回调，真正enable仍要求写回调），再依次attach、enable、清设备INTx Disable；任一步失败都逆序撤销并保留错误。stop先恢复设备command，再disable/detach路由；recover只续未完成清理，不重放设备命令；close要求设备、GIC与软件状态全部关闭。GIC号、接线与电平策略仍由调用方提供，不能据此声称Pi 4B板载INTx路线已发现或已真机投递。

Pi 4B 板级 MSI 适配阶段（2026-12-25）：`raspi4b_pcie_msi_board_*`把公共 `pcie_msi_session_*` 与活动 DTB 的第二路 PCIe MSI 中断及平台 IRQ attach/enable/disable/detach 连接。构造不访问硬件；显式启动、停止、失败恢复和关闭不隐式重试。`--pcie-msi-test` 会在 PM watchdog 保护的 PCIe bring-up 中构造并立即关闭适配器，不启用端点 MSI。主机回归、反向控制、配置隔离和 ARM64 构建通过；尚无 VL805 真机 MSI 请求或 GIC 投递验收。
