# Broadcom FullMAC SDIO 接入

`bcmf_sdio_bus.c/.h` 提供 BCM43455 Wi-Fi 固件和协议接入所需的 Function 1
背板访问。它是 Apache-2.0 的独立实现，窗口格式和核心准备流程对照
Apache NuttX `nuttx-12.9.0` 的
`drivers/wireless/ieee80211/bcm43xxx/bcmf_core.c`、
`bcmf_chip_43455.c` 和 `bcmf_sdio_regs.h` 核对；TCM bank 参数对照
Linux v6.12 `drivers/net/wireless/broadcom/brcm80211/brcmfmac/chip.c` 和
`bcmsdh.c`
核对，未包含 Linux 源码或无线固件。

公共驱动使用 `sdhci_sdio_host_s`，不绑定 Pi 的 MMIO、GPIO 或 IRQ。
`CONFIG_BCMF_SDIO_BUS` 要求 `CONFIG_SDHCI_SDIO`。调用者独占 SDIO 主机和
无线芯片，先启用 Function 1 和 ALP 时钟，并串行化全部访问。

- 零初始化 bus 后调用 `bcmf_sdio_bus_begin()` 保存三个 CMD52 窗口选择器。
- `bcmf_sdio_read_memory()` / `write_memory()` 使用增量 CMD53 字节传输，
  每次最多 512 字节，自动在 32 KiB 窗口边界拆分；完整数据使用 begin
  时读取的 Function 1 FBR 块长，尾段使用最多 256 字节的字节模式，
  避免 BCM43455 拒绝的 512 字节 count-zero 编码。两类内存访问均使用
  32 位背板 aperture 标志；拒绝地址回绕，不扩展或填充请求范围。
  bus 活动期间调用者不得改变 Function 1 的 FBR。
- `bcmf_sdio_read32()` / `write32()` 使用背板 32 位访问标志和显式
  little-endian 编码，要求地址对齐。
- 选择器写入后逐字节读回；任何失败使缓存失效，下次访问重新设置全部
  三个选择器。`bytes_done` 仅统计完整完成的分段；错误后的读缓冲区
  不保证有效。
- `bcmf_sdio_bus_end()` 恢复并验证原选择器。清理失败返回 `-EUCLEAN`
  并保留快照，调用者可以重试；不得把失败当作资源已经恢复。
- `bcmf43455_probe()` 只读验证 BCM4345 revision 6、AI 背板以及 CR4
  控制状态；未知芯片不访问其他核心或写核心寄存器。
- `bcmf43455_prepare()` 将 CR4 复位并保持 CPUHALT，验证 TCM banks
  合计 800 KiB，恢复 bank index 后才允许进入下载状态。该接口会终止
  已有固件会话，必须保证 Wi-Fi/蓝牙均无客户端。
- `bcmf43455_hold_reset()` 用于退出下载诊断；核心准备失败后保留
  watchdog，并复位或冷启动芯片后再交给其他客户端。
- `bcmf43455_restore()` 只接受原先已停止或保持复位的核心，恢复并验证
  原 IOCTL/RESET 状态；拒绝把原先运行中的固件会话当作可恢复状态。

`CONFIG_BCMF43455_FIRMWARE` 增加 `bcmf_firmware_load()` /
`bcmf_firmware_start()`。外部固件与已转换的 NVRAM 每 512 字节上传、逐段
读回；最后分段补齐四字节，检查与 RAM 尾部 NVRAM/token 不重叠。写入并
读回 NVRAM 长度 token，将固件前四字节写入背板地址 0 后释放 CR4，
请求 HT、启用 Function 2，并通过 mailbox 协商 SDPCM v4。每段和等待
调用调用者的 keepalive；失败后由调用者复位核心并恢复控制资源。

`CONFIG_BCMF_SDPCM` 增加串行轮询 Function 2 FIFO 与 `bcmf_cdc_getvar()`。
要求 Function 2 已就绪且 FBR 为 512。使用 chipcommon 窗口和 fixed
address FIFO，读取前四字节后检查长度与反码，再按四字节或块长读取余帧；
区分有效帧长和传输填充。校验 SDPCM offset/channel/sequence/credit，
处理空帧、额度更新和事件穿插，CDC 回复须匹配命令、request ID、
interface 0、长度及成功状态。输出缓冲只在成功后更新。传输或协议错误
终止 FIFO 并使会话失效，不能重发可能已执行的部分请求；调用者须复位。
`bcmf_sdpcm_set_receive()` / `bcmf_sdpcm_poll()` 同步交付 BDC v2
数据和有界大端事件，回调中的数据只在该调用期间有效。回调不得重入
CDC、poll 或替换回调，重入返回 `-EBUSY`。未安装回调时仍消费并计数。
坏 BDC/事件体被消费并报错，但不使已验证的 SDPCM FIFO 会话失效。
`bcmf_sdpcm_send_data()` 支持 interface 0、Ethernet 最长 1518 字节，
遵守额度和 priority flow bits；提交 FIFO 不代表无线送达。

CDC 长度字段低 16 位为 output buflen，高 16 位为 input buflen，按
Linux v6.12 `bcdc.c` 核对；仍严格检查 output buflen 不超过实际帧体和
调用者容量。iovar 名称也占请求缓冲空间，固定字段查询需要提供足够的
临时回复空间再解码目标字段，例如 `cur_etheraddr` 从有界回复前六字节
取 MAC，不能假定整个 CDC 回复恰好六字节。

`bcmf_cdc_setvar()` 发送 SET_VAR，检查无输出 ACK 的 command/ID/interface/
status，允许 CDC buffer length 回显和回复清除请求的 SET 位。`bcmf_clm_load()` 将外部
CLM 按 downloader v1/type 2/begin/end 标志分为最多 768 字节的数据段，
逐段确认，最后要求 `clmload_status` 为零；失败后必须新建固件会话，
不能续传部分 blob。`--wifi-clm-test` 额外查询并验证 `clmver`。
该接口不改变 country 或启用无线扫描。

`bcmf_cdc_ioctl()` 支持原始 GET/SET 命令、GET 的输入参数和无参数 SET。
控制数据上限 8192 字节，SDPCM 帧上限 9216 字节；约 19 KiB 的 session
须静态分配或另行分配，不能放入小任务栈。`--wifi-caps-test` 查询 ioctl
version、channels、bands、country，并验证事件掩码恢复，已真机通过。
CDC 发送上限为 1518 字节（含 CDC header），与回复容量分开；
8 KiB GET 的零填充会缩短，真实输入加 iovar 前缀超过 1502 字节则拒绝，
不会截断输入。这一限制按 Linux `bcdc.c` 核对。

`bcmf_scan.c/.h` 提供 classic passive scan，输入固件合法信道并编码为
ioctl v2 D11AC 20 MHz chanspec。使用零 probes、60 ms passive dwell，
等待真实 SCAN_COMPLETE 事件，GET_SCAN_RESULTS 后完整验证 v109 的
buflen/count/record length/SSID/IE 边界，全部记录有效才更新调用者输出。
暂时接管事件并链式传递原回调，成功和失败都尝试 radio DOWN、
事件掩码恢复/读回，最后恢复原回调。8 KiB scratch 由调用者提供，
清理失败返回 `-EUCLEAN`，BSP 保留 watchdog 并复位。`--wifi-scan-test`
独立镜像用于真机验收；不改变 country、不关联、不发送无线数据帧。
2026-12-18 该镜像真机通过：扫描事件26正常到达，解析 16 条 2.4 GHz BSS，
radio DOWN/事件掩码/核心/IRQ 恢复通过，SD 原启动和 CRC 保持不变。
尚未用已知 5 GHz AP 验证实际扫描结果，记录见硬件指南。

`bcmf_station.c/.h` 提供显式 SSID/BSSID 的开放网络与 WPA2-PSK
关联控制。设置 infrastructure/auth/wsec/wpa_auth/sup_wpa 与 PMK
passphrase，提交 SET_SSID 后要求 LINK、WPA2 FWSUP_COMPLETED（状态6）、
匹配的 GET_BSSID/GET_SSID，才设置 connected；其他 BSSCFG 的事件不改变
该站点状态。断链、deauth 和 supplicant timeout 清除连接状态，
连接前或断链后的 data 不交付上层。leave 和失败均尝试 DISASSOC/DOWN、
掩码读回恢复和回调恢复；完整释放芯片前还须由 BSP 复位以清除固件密钥。
主机 PMK/CDC TX/RX 缓冲在提交后显式清除，不记录密码。
对象/session 须常驻并串行使用，不能在成功后丢弃栈上的回调对象。

此关联 API 的主机故障模型和 ARM64 构建通过，已经接入可选 WLAN
网络设备和常驻 BSP 入口，尚无实际关联或握手验收。仍须核对目标固件的
supplicant/PMK 兼容性，并用指定测试 AP 的 SSID/认证/部署地区做真机
验收；不从扫描列表自行选择网络或修改当前 country。

`CONFIG_BCMF_NETDEV` 增加单核 flat IPv4/ARP WLAN 适配，要求
`NET_ETHERNET`、`NET_IPv4`、`NET_ARP`、`SCHED_WORKQUEUE` 和
`DRIVERS_IEEE80211`；默认关闭，暂不支持 IPv6/SMP/multicast。
注册为 `NET_LL_IEEE80211`，使用本树已有的 Ethernet 帧/IPv4/ARP 路径。
配置中的 open/close、SSID/认证及凭据必须显式提供，凭据保持借用。

独立 `bcmf` worker 独占固件初始化、station join、poll、TX、leave 和
close，ifup/ifdown 只发布异步请求，不在网络锁内等待关联。RX 回调
只复制入 8 帧队列，退出 SDPCM 后才拿网络锁分派；TX 也为 8 帧队列，
每轮最多 32 次 poll，约 10 ms 再调度。credit/flow 背压保留原帧，
已提交帧不重传；为 ARP/IP 即时回复预留两个队列位置。请求代数阻止
快速 down/up 重用旧会话或发送旧排队帧。

`bcmf_netdev_statistics()` 区分 requested、STARTING、UP、DOWN、
closed 和 FAULT；ifup 返回零不等于关联成功，FIFO 提交不等于对端收到。
open 部分失败也调用 close。BSP close 失败保留对象和看门狗，进入
FAULT，不自动重试；unregister 要求 DOWN/closed，并在网络锁外同步
取消工作后释放队列。station 取消时仍在清理阶段喂狗。

Pi BSP 提供 `raspi4b_wifi_register()`，在关联前精确核对显式地区和
固件 revision。当前只核对已有 country，值不一致即拒绝，不自动改地区。
`raspi4b_wifi_transport.c` 常驻 host/bus/chip/session，通过
`raspi4b_sdio_hal.h` 共用诊断的 HAL/清理顺序，互斥诊断与网卡所有权；
失败关闭不释放资源，也不复用 IRQ 缓冲。看门狗文件关闭失败时，
根据本树 `file_close` 失败保留 inode 的约定尝试重新启动看门狗；
重启也失败则保留 FAULT 和全部对象，要求外部复位。
`--wifi-runtime-test` 编译并链接上述真实网卡，执行两轮无关联
固件/CLM open/close。首轮真机通过关闭，第二轮 SDIO 重新枚举超时，
随后诊断退出 shell；修正已构建，重复启停与原 SD 恢复尚待重新验收。
详细失败证据见硬件指南，不能把网卡主机模型或 ARM64 链接算作联网。

目前卡端 function IRQ、SDIO DMA、无线配置 ioctl 和蓝牙仍未实现。

## BCM43455 SDIO Function 2 中断状态（2026-12-24）

新增`bcmf_sdio_interrupt_initialize/enable/poll/ack/disable/start/stop`。
固件层和中断层
共用`BCMF_SDIO_CORE=0x18004000`、`BCMF_SDIO_INTSTATUS=0x18004020`和
`BCMF_SDIO_HOSTINTMASK=0x18004024`，初始化拒绝其他backplane地址。poll
同时读取CCCR.INTx的Function 2 pending位、设备status和实际HOSTINTMASK；
只有mask允许且CCCR报告pending才形成ACK快照。ACK先以W1C精确清除本次观察的
status位并读回确认，再重新武装host CARD_INT；设备失败保留pending，主机
ACK失败保留已清设备位并返回`-EUCLEAN`。enable/disable只管理设备
HOSTINTMASK并读回；start先写mask再启用CCCR Function 2，后者失败时回滚设备
mask；stop先关闭CCCR再清HOSTINTMASK，任一阶段失败保留armed以便检查/重试。
该层不制造固件中未定义的地址、
不启动worker，也不启用CCCR;真实Function 2中断、worker唤醒和无线并发恢复
仍待板级接入，`hardware_verified=false`。
固件就绪与控制查询是独立子项，不能视为无线联网支持。

Pi 4B 运行时在固件、CLM 和 MAC 校验完成后初始化 BCM43455 Function 2
中断对象；`raspi4b_wifi_open` 的国家和安全检查通过后才调用
`raspi4b_sdio_wifi_irq_start`，并把 pending/ACK 交给单一 WLAN worker。
close 先停止 Function 2 和 CCCR 通知，再恢复 SDIO/芯片状态；停止失败会
保留会话和总线，禁止复用或释放。真实中断投递和板级并发验收仍未完成，
`hardware_verified=false`。

`bcmf_netdev_config_s.irq` 提供可选的 Function 2 pending/ACK 服务契约。
两者必须成对、context 必须有效；pending 只由已连接的单一 WLAN worker
调用并返回设备是否有待处理源，worker 排空 SDPCM FIFO 后才调用ACK。
若本轮预算耗尽而没有观察到FIFO空，保留设备中断等待下一轮；没有该回调
时沿用既有周期轮询。此层不绑定板级GIC、不构造CCCR状态，真机中断唤醒
和板级接线仍待完成，`hardware_verified=false`。

## Function 2 默认掩码与 worker 重武装（2026-12-24）

Linux v6.12 `brcmfmac/sdio.c` 的 `HOSTINTMASK` 同时启用
`I_HMB_SW_MASK` 与 `I_CHIPACTIVE`；Pi 4B 常驻 WLAN runtime 现按这一
默认掩码启动 Function 2。`bcmf_netdev_config_s.irq` 增加可选 `rearm`：
只有当 WLAN worker 确实由设备 IRQ 唤醒，并且 worker 上下文查询确认
已经没有 Function 2 pending 时才调用它。普通定时轮询、错误 pending
或仍有 pending 的轮询不会重武装宿主 CARD_INT。

Worker 保留原 `irq_wake` 的合并和下一轮唤醒语义，不用本轮查询消耗该
标志。重武装失败进入既有故障关闭路径。完整无线回归新增 2 条 worker
反向控制，确认跳过重武装与普通轮询误重武装都会被测试拒绝；SDHCI
接口另有幂等、无 pending、未启用拒绝和读回失败模型。真实 GIC 158
投递、`I_CHIPACTIVE` 硬件状态和伪中断时限仍待上板验收，
`hardware_verified=false`。

## 板级 Function 2 中断诊断（2026-12-24）

`--wifi-control-irq-test` 是默认关闭的独立镜像，要求 `RASPI4B_WIFI_CONTROL_IRQ_SELFTEST`。
它在真实固件身份查询期间启动 Function 2 默认 `HOSTINTMASK`
（`I_HMB_SW_MASK|I_CHIPACTIVE`），然后等待共享 GIC 路由投递的 CARD_INT。
诊断对每次查询先保存宿主中断计数，查询后等待宿主事件、读取 CCCR/设备
INTSTATUS/实际 HOSTINTMASK，只有在 CCCR 报告 Function 2 pending 且
mask 允许当前设备状态时才形成快照并调用 ACK；ACK 后检查设备清除读回和
宿主重新武装。结束时停止 CCCR Function 2、清设备 HOSTINTMASK、释放共享
IRQ 并核对 detach 状态；全过程受 PM watchdog 保护。

输出 `WIFICTRLIRQTEST` 包含 `card_irq/polls/pending/acks/reads/clears/cccr/status/mask/stopped/detached`。
若没有真实 CARD_INT 投递、设备状态无 mask 允许位、ACK 或关闭验证失败，
诊断返回失败而不是降级成轮询成功。该诊断不扫描、不关联也不发送无线数据；
尚未取得真机 GIC 158 投递和硬件寄存器输出，`hardware_verified=false`。


主机故障测试：

```sh
./tests/wireless/run_tests.sh
```

ASAN/UBSAN 模型覆盖跨窗口读写、非整块长度、32 位地址末端/回绕、缓存复用、
选择器部分失败/读回不一致、R5 错误、完成分段统计、清理重试、未知芯片、
核心控制读回失败、无效 RAM 布局和 bank index 恢复失败。
另覆盖 Pi4B NVRAM 起址不按 FBR 块长对齐时的块传输、外部输入布局、
上传/读回/喂狗错误、HT/Function 2/mailbox 超时，以及 SDPCM/CDC
帧长、填充、序号/额度回绕、过期回复、超大/截断回复和 FIFO 失败恢复。
`test_raspi4b_wifi_transport.c` 直接链接真实常驻 BSP 传输代码，注入
49 个首次 open、50 个复用 host 的 open 和 24 个 close 边界失败；
验证两轮会话、排他所有权、部分修改恢复、共享 SD 读取失败、IRQ/
看门狗文件关闭隔离、文件关闭后的看门狗重启及重启失败。移除
重新枚举前的 I/O reset 或关闭失败后的看门狗重启，反向模型均拒绝。
模型的卡状态是显式假设，不能据此认定真机枚举超时根因或验收完成。

真机诊断：

```sh
./scripts/build_rpi4b_cli.sh --wifi-bus-test --sd-dma-test
```

固件及控制查询使用另外的构建目录：

```sh
./scripts/build_rpi4b_cli.sh --wifi-firmware-test --sd-dma-test
./scripts/build_rpi4b_cli.sh --wifi-control-test --sd-dma-test
./scripts/build_rpi4b_cli.sh --wifi-clm-test --sd-dma-test
./scripts/build_rpi4b_cli.sh --wifi-caps-test --sd-dma-test
./scripts/build_rpi4b_cli.sh --wifi-scan-test --sd-dma-test
./scripts/build_rpi4b_cli.sh --wifi-runtime-test --sd-dma-test
```

外部输入通过 `--wifi-fw`、`--wifi-nvram`、`--wifi-clm`、`--wifi-license`
或 `SINXOS_WIFI_FW/NVRAM/CLM/LICENSE` 指定，默认使用主机 linux-firmware
文件。`scripts/prepare_bcm43455_resources.py` 检查 Pi4B boardtype/devid/
sromrev，转换双 NUL、补齐 64 字节，检查布局，保留原输入/许可并生成
manifest。资源只保存在被忽略的 `_build` 中，不纳入源码仓库。
CLM 在 CLM/caps/scan/runtime 诊断中应用。分发含资源的镜像前须检查原资源许可及 notices。

固件诊断先运行原 RAM 写读测试，再覆盖芯片 RAM；结束时恢复原 inactive
CR4、Function 2、窗口/FBR/宽度/IRQ 等控制状态。固件内容留在 RAM，
不恢复上传前的全部 RAM。控制诊断额外要求非空且 NUL 终止的版本和有效
单播 MAC。真机结果与失败恢复记录见 `docs/rpi4b-hardware.md`。

该选项继承 SDIO IRQ/data 诊断和 PM watchdog，运行时要求 PL011 下蓝牙
节点禁用、WL_ON 已上电、原 Function 1 未启用且 Function 2 未启用，
CR4 已停止或复位。准备 CR4 后保存
`0x19fe00..0x1a01ff` 的 1024 字节，分别在 1/4 位模式写读两种模式，共
写入 4096 字节并做四次比较，最后恢复并读回原 RAM、保持核心复位、恢复
窗口/FBR/总线宽度/IOEx，恢复并验证原 CR4 停止/复位状态，屏蔽并移除主机
IRQ，读回 WL_ON 电源状态。诊断拒绝原先运行中的核心，不写 SD 卡。
完整成功才停止 watchdog；失败保留整机复位保护。

2026-12-18 真机组合诊断已通过，镜像 SHA-256
`06e10acb07fac628574ba14768333719d88b35895440e9f2cf6327151134b9bc`：
`written=4096 checks=4 restored=1 held_reset=1 core_restored=1 power=1`，
共享 IRQ `count=3801 waits=3801 reads=192 detached=1 sd_reads=10 sd_after=1`。
原 SD 启动恢复且 MBR/system CRC32 保持 `2d26bb8d` / `bff4c85f`。
首轮 RAM 字节模式和冷切换 WL_ON 的失败记录见硬件指南；
当前不声称 WL_ON 输出、RAM 字节尾段或无线固件已经通过真机验收。

## Function 2 中断真机验收（2026-12-24）

BCM43455 把主机中断经 SDIO Function 1 上报（Linux v6.12 brcmfmac 同时
claim Function 1 真实 ISR 与 Function 2 空 handler）；中断层现同时启用
Function 1 和 Function 2 并接受任一 CCCR.INTx pending 位。`sdhci_sdio_enable_function_irq`
在 host 事件锁内完成 SIGNAL_ENABLE 写入与读回校验，避免设备已有挂起中断
时 ISR 立即屏蔽 CARD_INT 导致误判回滚（此前真机 `start_error=-5`）。

真机 `--wifi-control-irq-test` 输出 `WIFICTRLTEST PASS error=0`、
`WIFICTRLTEST CDC stage=4 tx=2 rx=3 ver=1 mac=1 addr=dc:a6:32:e2:a4:96`、
`WIFICTRLIRQTEST stage=4 start_error=0 card_irq=5 polls=2 pending=2 acks=2
reads=2 clears=2 cccr=02 status=00000040 mask=200000f0 stopped=1 detached=1`；
两次 CDC 查询的 GIC 158 CARD_INT 均投递、轮询、ACK 并恢复原 SD/CRC。
证据位于 `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-wifi-function2-irq-pass-20261224-arm64`。
该诊断仍不覆盖 worker 驱动 RX、netdev 吞吐、长期并发或生产无线联网，
`hardware_verified=false`。
