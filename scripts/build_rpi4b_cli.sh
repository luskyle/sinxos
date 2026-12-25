#!/usr/bin/env bash
set -euo pipefail

# Keep host SDK headers out of the bare-metal cross-compiler search path.
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
CONFIG_SOURCE="${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig"
BUILD_DIR="${ROOT_DIR}/_build/raspi4b-cli"
CONFIG_LINES=()

usage() {
  printf 'Usage: %s [--qemu] [--smp] [--smp-test] [--pmu-test] [--dsi] [--hvs] [--vec] [--dsi-pipeline] [--vec-pipeline] [--hdmi-resources] [--v3d] [--v3d-test] [--v3d-reset-test] [--v3d-session-test] [--v3d-irq-test] [--v3d-mmu-test] [--v3d-queue-test] [--rpivid-test] [--rpivid-session-test] [--rpivid-irq-test] [--rpivid-command-test] [--rpivid-decode-test] [--rpivid-dependent-decode-test] [--rpivid-tile-decode-test] [--rpivid-p-decode-test] [--rpivid-b-decode-test] [--release] [--legacy-ticks] [--sinxos-irq] [--sinxos-dispatch] [--evidence] [--uart-irq] [--uart-irq-test] [--uart-test] [--uart-overrun-test] [--timer-test] [--gpio-test] [--pinctrl] [--pinctrl-test] [--storage-test] [--mailbox-test] [--pcie-test] [--pcie-bringup-test] [--xhci-test] [--xhci-hub-test] [--usb-storage-test --usb-storage-target ROOT,HUB,VID,PID,CONFIG,INTERFACE,LUN,MA] [--usb-storage-crc32 FIRST,LAST] [--usb-hid-test --usb-hid-target ROOT,HUB,VID,PID,CONFIG,INTERFACE,PROTOCOL,MA --usb-hid-expect COUNT,CRC,TIMEOUT_MS] [--usb-hid-runtime] [--el2-test] [--el2-amo-test] [--exception-test] [--genet-test] [--genet-phy-test] [--genet-phy-restart-test] [--genet-phy-init-test] [--genet-mac-write-test] [--genet-rgmii-test] [--genet-dma-stop-test] [--genet-dma-loopback-test] [--genet-physical-test] [--genet-irq-test] [--genet-net-test] [--genet-net-100m-test] [--rng200] [--rng200-test] [--thermal] [--thermal-test] [--firmware] [--firmware-test] [--dma] [--dma-test] [--dma-irq-test] [--dma-shared-irq-test] [--pm] [--pm-test] [--watchdog-test] [--watchdog-reset-test] [--sdio-test] [--sdio-cmd53-test] [--sdio-data-test] [--sdio-irq-test] [--wifi-bus-test] [--wifi-firmware-test] [--wifi-control-test] [--wifi-control-irq-test] [--wifi-clm-test] [--wifi-caps-test] [--wifi-scan-test] [--wifi-runtime-test] [--wifi-fw FILE] [--wifi-nvram FILE] [--wifi-clm FILE] [--wifi-license FILE] [--bt-firmware-test | --bt-cli] [--bt-hcd FILE] [--bt-license FILE] [--net-test] [--loopback-test] [--sd-readonly] [--sd-dma-test] [--sd-write] [--sd-fat] [--sd-read-test] [--sd-write-test] [--clean]\n' "$0"
  printf 'Build the Raspberry Pi 4B CLI; --qemu builds a separate QEMU-only image.\n'
  printf 'Use --smp for a four-core Pi 4B image, or --smp-test to run the SMP self-test first.\n'
  printf 'Use --pmu-test to validate arm-pmu and exercise per-CPU cycle/event, grouped counters and overflow IRQ.\n'
  printf 'Use --v3d for read-only BCM2711 V3D identification when an explicit overlay enables the node.\n'
  printf 'Use --v3d-test to also print the cached probe as V3DTEST after console registration.\n'
  printf 'Use --v3d-reset-test for an explicit V3D ASB/reset diagnostic when an overlay enables the node.\n'
  printf 'Use --v3d-session-test to exercise V3D power/reset/identity and restore on explicit hardware.\n'
  printf 'Use --v3d-irq-test to software-trigger shared V3D IRQ106 and restore after explicit hardware setup.\n'
  printf 'Use --v3d-mmu-test to exercise the single-level V3D MMU and flush path with a diagnostic table.\n'
  printf 'Use --v3d-queue-test to invalidate V3D caches and submit a bounded no-op render list through MMU and IRQ106.\n'
  printf 'Use --rpivid-test to read RPiVid HEVC version and interrupt control on real hardware without writes.\n'
  printf 'Use --rpivid-session-test to enable HEVC clock11 when needed, identify RPiVid and restore its original state.\n'
  printf 'Use --rpivid-irq-test to verify exclusive RPiVid IRQ130 mask/clear/enable ownership and restore state.\n'
  printf 'Use --rpivid-command-test to build, cache-clean and reset a representative RPiVid phase-1 command buffer without MMIO.\n'
  printf 'Use --rpivid-decode-test for the watchdog-protected real-hardware 64x64 IDR decode diagnostic.\n'
  printf 'Use --rpivid-dependent-decode-test for the 136-command dependent-WPP diagnostic.\n'
  printf 'Use --rpivid-tile-decode-test for the 240-command four-slice tile diagnostic.\n'
  printf 'Use --rpivid-p-decode-test for the two-surface watchdog-protected IDR-to-P diagnostic.\n'
  printf 'Use --rpivid-b-decode-test for the three-surface reordered IDR-to-P-to-B diagnostic.\n'
  printf 'Use --rpivid-dev for a hardware image registering read-only /dev/rpivid0.\n'
  printf 'Wi-Fi firmware: %s --wifi-firmware-test [--wifi-fw FILE] [--wifi-nvram FILE] [--wifi-clm FILE] [--wifi-license FILE]\n' "$0"
  printf 'Use --wifi-control-test to also query firmware version and MAC via SDPCM/CDC.\n'
  printf 'Use --wifi-control-irq-test to require GIC Function 2 interrupts during the control queries.\n'
  printf 'Use --wifi-clm-test to also download external CLM and query its status/version.\n'
  printf 'Use --wifi-caps-test to query raw CDC capabilities and verify event-mask restoration.\n'
  printf 'Use --wifi-scan-test for a passive scan with completion-event and radio/mask recovery checks.\n'
  printf 'Use --wifi-runtime-test for two resident WLAN sessions without association (real hardware only).\n'
  printf 'Use --release for a separate size-optimized MinSizeRel image.\n'
  printf 'Use --legacy-ticks for a separate per-tick scheduler comparison build.\n'
  printf 'Use --sinxos-irq for the experimental local IRQ state implementation.\n'
  printf 'Use --sinxos-dispatch for the experimental single-core IRQ dispatcher.\n'
  printf 'Use --evidence for an isolated build with compile_commands.json and sinxos-init.map.\n'
  printf 'Use --qemu --uart-irq for experimental interrupt-driven UART receive.\n'
  printf 'Use --uart-irq for hardware PL011 IRQ receive, or --uart-irq-test for a guarded burst diagnostic.\n'
  printf 'Use --qemu --uart-test for a separate receive scheduling diagnostic.\n'
  printf 'Use --qemu --uart-irq --uart-overrun-test for a buffer overflow diagnostic.\n'
  printf 'Use --timer-test for a separate diagnostic image that tests timer wakeup.\n'
  printf 'Use --gpio-test for a separate GPIO diagnostic image.\n'
  printf 'Use --pinctrl for read-only GPIO2-27 mux/pull access, or --pinctrl-test for a snapshot image.\n'
  printf 'Use --storage-test for a separate read-only eMMC2 diagnostic image.\n'
  printf 'Use --mailbox-test to read firmware revision, temperature and UART clock on real hardware.\n'
  printf 'Use --pcie-test for a device-tree-only PCIe resource diagnostic.\n'
  printf 'Use --pcie-bringup-test for a PM-watchdog-protected PCIe bring-up probe.\n'
  printf 'Use --pcie-msi-test to link the explicit Pi 4B PCIe MSI board adapter without enabling a device.\n'
  printf 'Use --xhci-test to probe VL805, identify connected root devices and explicitly disable their slots.\n'
  printf 'Use --xhci-hub-test to power/reset USB 2.0 hub test ports, identify children and verify cleanup.\n'
  printf 'Use --usb-storage-test with an explicit target/power grant; optional independent first/last CRC32. Numeric fields accept decimal or 0x hex. HUB=0 selects a root device.\n'
  printf 'Use --usb-hid-test with an explicit eight-field target/power grant and --usb-hid-expect COUNT,CRC,TIMEOUT_MS for an independent nonempty event sequence. PROTOCOL=1 keyboard, 2 mouse.\n'
  printf 'Use --usb-hid-runtime to expose usbhid register/start/stop/status/watch/unregister; no default target, node, power grant or boot USB operation.\n'
  printf 'Use --el2-test to report boot exception-level control state on real hardware.\n'
  printf 'Use --el2-amo-test to clear and compare HCR_EL2.AMO in a diagnostic image.\n'
  printf 'Use --exception-test to run a recoverable BRK diagnostic on real hardware.\n'
  printf 'Use --genet-test for a device-tree-only Ethernet resource diagnostic.\n'
  printf 'Use --genet-phy-test to read PHY identification and status over MDIO.\n'
  printf 'Use --genet-phy-restart-test to restart autonegotiation on real hardware; this interrupts the link.\n'
  printf 'Use --genet-phy-init-test to reset, configure, verify and restore the PHY on real hardware; this interrupts the link.\n'
  printf 'Use --genet-mac-write-test to temporarily configure and restore the stopped MAC address and speed/duplex on real hardware.\n'
  printf 'Use --genet-dma-stop-test to test the stop path only on an already stopped real controller.\n'
  printf 'Use --genet-dma-loopback-test to send and receive a frame through internal MAC loopback on real hardware.\n'
  printf 'Use --genet-physical-test to exchange an ARP request/reply over physical RGMII on real hardware.\n'
  printf 'Use --genet-irq-test to verify completion IRQs during 513 physical ARP exchanges under watchdog protection.\n'
  printf 'Use --genet-net-test to verify real IPv4/ARP/UDP payloads and interface restart against 192.168.1.2:55557.\n'
  printf 'Use --genet-net-100m-test to temporarily limit PHY advertisement to 100 Mbps, test UDP and restore it.\n'
  printf 'Use --genet-rgmii-test to temporarily configure and restore stopped RGMII-RXID on real hardware.\n'
  printf 'Use --rng200 to enable the raw /dev/hwrng0 device on real hardware.\n'
  printf 'Use --rng200-test to also test the device during startup.\n'
  printf 'Use --dsi to build the explicit DSI0/1 power, clock, video and DCS session without boot access.\n'
  printf 'Use --hvs to link the explicit BCM2711 HVS5 single-plane scanout core without boot access.\n'
  printf 'Use --vec to build the explicit BCM2711 composite video encoder session without boot access.\n'
  printf 'Use --dsi-pipeline to compose explicit HVS5, PixelValve, DSI, panel and backlight lifecycles without boot access.\n'
  printf 'Use --vec-pipeline to compose explicit HVS5, PV3, VEC/clock/power and surface flush lifecycles without boot access.\n'
  printf 'Use --hdmi-resources to compile the read-only HDMI0/HDMI1 DTB validator without hardware access.\n'
  printf 'Use --hdmi-core to link the read-only BCM2711 HDMI revision/HPD core without boot access.\n'
  printf 'Use --hdmi-observe to build the explicit clock-owned HDMI revision/HPD observer without boot access.\n'
  printf 'Use --hdmi-clocks to build the explicit HDMI HSM/BVB clock ownership session without boot access.\n'
  printf 'Use --hdmi-dvp to build explicit HDMI0/1 DVP gate leases without boot access.\n'
  printf 'Use --hdmi-l2 to build explicit HDMI0/1 shared L2 owner sessions without boot access.\n'
  printf 'Use --hdmi-hpd to build explicit HPD event ownership sessions without boot access.\n'
  printf 'Use --hdmi-timing to link the BCM2711 HDMI VC5 timing planner without boot access.\n'
  printf 'Use --hdmi-phy to link the BCM2711 HDMI PHY planner without boot access.\n'
  printf 'Use --hdmi-pipeline to link the explicit HVS/PV/HDMI output composition without boot access.\n'
  printf 'Use --hdmi-display to compose HDMI HPD, EDID and display pipeline lifecycle without boot access.\n'
  printf 'Use --edid-cli for a hardware image registering read-only edid status|read commands.\n'
  printf 'Use --framebuffer-dev for a hardware image reserving a 640x480 firmware framebuffer and registering /dev/fb0.\n'
  printf 'Use --framebuffer-cli for a hardware image exposing explicit framebuffer status/fill commands.\n'
  printf 'Use --i2s-tone for a one-shot 48 kHz/16-bit I2S TX diagnostic that restores the controller.\n'
  printf 'Use --gpio-cli for a hardware image exposing explicit GPIO2..27 input/output and edge IRQ sessions.\n'
  printf 'Use --i2c-cli for a hardware image exposing explicit registered I2C bus read/write shell commands.\n'
  printf 'Use --spi-cli for a hardware image exposing explicit registered normal SPI bus shell commands.\n'
  printf 'Use --camera-cli for a hardware image exposing explicit camera capture shell commands.\n'
  printf 'Use --i2s-cli for a hardware image exposing explicit I2S FIFO shell commands.\n'
  printf 'Use --uart-cli for a hardware image exposing explicit UART2..5 shell commands.\n'
  printf 'Use --sd-cli for a hardware image exposing explicit /dev/mmcsd0 sector shell commands.\n'
  printf 'Use --led-cli for a hardware image exposing explicit ACT/PWR LED sessions without boot writes.\n'
  printf 'Use --otp-cli for a hardware image exposing explicit read-only OTP block probes.\n'
  printf 'Use --thermal to enable the read-only /dev/thermal0 AVS sensor on real hardware.\n'
  printf 'Use --thermal-test to also test the sensor during startup.\n'
  printf 'Use --firmware to enable firmware GPIO/LED/regulator/clock discovery on real hardware.\n'
  printf 'Use --firmware-test to also run the phase 1 firmware/clock diagnostic during startup.\n'
  printf 'Use --dma-test to run the BCM2835/BCM2711 DMA diagnostic on real hardware.\n'
  printf 'Use --dma-irq-test to require GIC DMA completion and verify channel cleanup on real hardware.\n'
  printf 'Use --dma-shared-irq-test to verify one GIC line dispatches two concurrent DMA channels.\n'
  printf 'Use --pm to enable PM watchdog/power discovery on real hardware.\n'
  printf 'Use --pm-test to also run the PM watchdog/firmware power diagnostic.\n'
  printf 'Use --watchdog-test to verify PM watchdog start, feed, stop and restart.\n'
  printf 'Use --watchdog-reset-test to also verify an intentional watchdog reset.\n'
  printf 'Use --watchdog-cli for a hardware image exposing a bounded watchdog shell session.\n'
  printf 'Use --rng-cli for a hardware image exposing seeded random-device shell commands.\n'
  printf 'Use --sdio-test to probe the mmcnr SDHCI SDIO host on real hardware.\n'
  printf 'Use --sdio-cmd53-test to also verify a read-only CMD53 CCCR transfer on real hardware.\n'
  printf 'Use --sdio-data-test to verify CMD53 block reads, rejected-write recovery and 4-bit transfers.\n'
  printf 'Use --sdio-irq-test to repeat read-only CMD53 transfers using IRQ158 and bounded semaphore waits.\n'
  printf 'Use --wifi-bus-test to test BCM43455 RAM writes in 1/4-bit mode and restore RAM and inactive CR4 state.\n'
  printf 'Use --wifi-firmware-test to upload external firmware/NVRAM, verify it and test Function 2 startup.\n'
  printf 'External input overrides: --wifi-fw FILE --wifi-nvram FILE --wifi-clm FILE --wifi-license FILE.\n'
  printf 'Bluetooth firmware diagnostic: %s --bt-firmware-test --bt-hcd FILE --bt-license FILE\n' "$0"
  printf 'Bluetooth explicit runtime CLI: %s --bt-cli --bt-hcd FILE --bt-license FILE (real hardware only)\n' "$0"
  printf 'Use --net-test to test IPv4 UDP socket binding without a network device.\n'
  printf 'Use --loopback-test to test IPv4 UDP payload delivery over software loopback.\n'
  printf 'Use --sd-readonly to enable the experimental read-only SD block device.\n'
  printf 'Use --sd-dma-test for a real-hardware eMMC2 ADMA2/IRQ sector-read diagnostic.\n'
  printf 'Use --sd-write for unrestricted experimental writes, or --sd-fat for an isolated data partition.\n'
  printf 'Use --sd-read-test for a separate read-only SD card diagnostic image.\n'
  printf 'Use --qemu --sd-write-test for destructive tests on a disposable image only.\n'
}

CLEAN=0
QEMU_ONLY=0
SMP=0
SMP_TEST=0
PMU_TEST=0
RELEASE=0
LEGACY_TICKS=0
SINXOS_IRQ=0
SINXOS_DISPATCH=0
EVIDENCE=0
UART_IRQ=0
UART_IRQ_TEST=0
UART_TEST=0
UART_OVERRUN_TEST=0
TIMER_TEST=0
GPIO_TEST=0
PINCTRL=0
PINCTRL_TEST=0
STORAGE_TEST=0
MAILBOX_TEST=0
PCIE_TEST=0
PCIE_BRINGUP_TEST=0
PCIE_MSI_TEST=0
XHCI_TEST=0
XHCI_HUB_TEST=0
USB_STORAGE_TEST=0
USB_STORAGE_TARGET=""
USB_STORAGE_CRC=""
USB_STORAGE_TARGET_SET=0
USB_STORAGE_CRC_SET=0
USB_HID_TEST=0
USB_HID_RUNTIME=0
USB_HID_TARGET=""
USB_HID_EXPECT=""
USB_HID_TARGET_SET=0
USB_HID_EXPECT_SET=0
EL2_TEST=0
EL2_AMO_TEST=0
EXCEPTION_TEST=0
GENET_TEST=0
GENET_PHY_TEST=0
GENET_PHY_RESTART_TEST=0
GENET_PHY_INIT_TEST=0
GENET_MAC_WRITE_TEST=0
GENET_RGMII_TEST=0
GENET_DMA_STOP_TEST=0
GENET_DMA_LOOPBACK_TEST=0
GENET_PHYSICAL_TEST=0
GENET_IRQ_TEST=0
GENET_NET_TEST=0
GENET_NET_100M_TEST=0
RNG200_TEST=0
RNG200=0
DSI=0
HVS=0
VEC=0
VEC_PIPELINE=0
HDMI_RESOURCES=0
HDMI_CORE=0
HDMI_OBSERVE=0
HDMI_CLOCKS=0
HDMI_DVP=0
HDMI_L2=0
HDMI_HPD=0
HDMI_TIMING=0
HDMI_PIPELINE=0
HDMI_DISPLAY=0
HDMI_AUDIO=0
HDMI_CEC=0
HDMI_PHY=0
DSI_PIPELINE=0
THERMAL_TEST=0
THERMAL=0
FIRMWARE_TEST=0
FIRMWARE=0
DMA_TEST=0
DMA_IRQ_TEST=0
DMA_SHARED_IRQ_TEST=0
DMA=0
PM_TEST=0
WATCHDOG_TEST=0
WATCHDOG_RESET_TEST=0
WATCHDOG_CLI=0
RNG_CLI=0
PM=0
V3D=0
V3D_TEST=0
V3D_RESET_TEST=0
V3D_SESSION_TEST=0
V3D_IRQ_TEST=0
V3D_MMU_TEST=0
V3D_QUEUE_TEST=0
RPIVID_TEST=0
RPIVID_SESSION_TEST=0
RPIVID_IRQ_TEST=0
RPIVID_COMMAND_TEST=0
RPIVID_DECODE_TEST=0
RPIVID_DEPENDENT_DECODE_TEST=0
RPIVID_TILE_DECODE_TEST=0
RPIVID_P_DECODE_TEST=0
RPIVID_B_DECODE_TEST=0
RPIVID_DEV=0
I2C_BOOT=0
I2C_CLI=0
SPI_BOOT=0
SPI_CLI=0
I2S_BOOT=0
I2S_CLI=0
CAMERA_BOOT=0
CAMERA_CLI=0
I2S_TONE=0
RNG_BOOT=0
THERMAL_BOOT=0
THERMAL_CLI=0
UART_MANAGER_BOOT=0
UART_CLI=0
PWM_CLI=0
EDID_CLI=0
FRAMEBUFFER_DEV=0
FRAMEBUFFER_CLI=0
GPIO_CLI=0
LED_CLI=0
OTP_CLI=0
SDIO_TEST=0
SDIO_CMD53_TEST=0
SDIO_DATA_TEST=0
SDIO_IRQ_TEST=0
WIFI_BUS_TEST=0
WIFI_FW_TEST=0
WIFI_CONTROL_TEST=0
WIFI_CONTROL_IRQ_TEST=0
WIFI_CLM_TEST=0
WIFI_CAPS_TEST=0
WIFI_SCAN_TEST=0
WIFI_RUNTIME_TEST=0
WIFI_FW_PATH="${SINXOS_WIFI_FW:-/lib/firmware/brcm/brcmfmac43455-sdio.bin}"
WIFI_NVRAM_PATH="${SINXOS_WIFI_NVRAM:-/lib/firmware/brcm/brcmfmac43455-sdio.raspberrypi,4-model-b.txt}"
WIFI_CLM_PATH="${SINXOS_WIFI_CLM:-/lib/firmware/brcm/brcmfmac43455-sdio.clm_blob}"
WIFI_LICENSE_PATH="${SINXOS_WIFI_LICENSE:-/usr/share/doc/linux-firmware/licenses/LICENCE.cypress.gz}"
BT_FW_TEST=0
BT_CLI=0
BT_HCD_PATH=""
BT_LICENSE_PATH=""
NET_TEST=0
LOOPBACK_TEST=0
SD_READ_TEST=0
SD_DMA_TEST=0
SD_READONLY=0
SD_WRITE=0
SD_FAT=0
SD_WRITE_TEST=0
SD_CLI=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --clean) CLEAN=1; shift ;;
    --qemu) QEMU_ONLY=1; shift ;;
    --smp) SMP=1; shift ;;
    --smp-test) SMP=1; SMP_TEST=1; shift ;;
    --pmu-test) PMU_TEST=1; shift ;;
    --v3d) V3D=1; shift ;;
    --v3d-test) V3D=1; V3D_TEST=1; shift ;;
    --v3d-reset-test) V3D=1; V3D_RESET_TEST=1; shift ;;
    --v3d-session-test) V3D=1; V3D_SESSION_TEST=1; shift ;;
    --v3d-irq-test) V3D=1; V3D_IRQ_TEST=1; shift ;;
    --v3d-mmu-test) V3D=1; V3D_MMU_TEST=1; shift ;;
    --v3d-queue-test) V3D=1; V3D_QUEUE_TEST=1; shift ;;
    --rpivid-test) RPIVID_TEST=1; shift ;;
    --rpivid-session-test) RPIVID_TEST=1; RPIVID_SESSION_TEST=1; shift ;;
    --rpivid-irq-test) RPIVID_TEST=1; RPIVID_IRQ_TEST=1; shift ;;
    --rpivid-command-test) RPIVID_TEST=1; RPIVID_COMMAND_TEST=1; shift ;;
    --rpivid-decode-test) RPIVID_TEST=1; RPIVID_DECODE_TEST=1; shift ;;
    --rpivid-dependent-decode-test) RPIVID_TEST=1; RPIVID_DEPENDENT_DECODE_TEST=1; shift ;;
    --rpivid-tile-decode-test) RPIVID_TEST=1; RPIVID_TILE_DECODE_TEST=1; shift ;;
    --rpivid-p-decode-test) RPIVID_TEST=1; RPIVID_P_DECODE_TEST=1; shift ;;
    --rpivid-b-decode-test) RPIVID_TEST=1; RPIVID_B_DECODE_TEST=1; shift ;;
    --rpivid-dev) RPIVID_TEST=1; RPIVID_DEV=1; shift ;;
    --i2c-boot) I2C_BOOT=1; shift ;;
    --i2c-cli) I2C_BOOT=1; I2C_CLI=1; shift ;;
    --spi-boot) SPI_BOOT=1; shift ;;
    --spi-cli) SPI_BOOT=1; SPI_CLI=1; shift ;;
    --i2s-boot) I2S_BOOT=1; shift ;;
    --i2s-cli) I2S_CLI=1; shift ;;
    --camera-boot) CAMERA_BOOT=1; shift ;;
    --camera-cli) CAMERA_CLI=1; shift ;;
    --i2s-tone) I2S_TONE=1; shift ;;
    --rng-boot) RNG_BOOT=1; shift ;;
    --thermal-boot) THERMAL_BOOT=1; shift ;;
    --thermal-cli) THERMAL_CLI=1; shift ;;
    --uart-manager-boot) UART_MANAGER_BOOT=1; shift ;;
    --uart-cli) UART_MANAGER_BOOT=1; UART_CLI=1; shift ;;
    --pwm-cli) PWM_CLI=1; shift ;;
    --edid-cli) EDID_CLI=1; shift ;;
    --framebuffer-dev) FRAMEBUFFER_DEV=1; shift ;;
    --framebuffer-cli) FRAMEBUFFER_DEV=1; FRAMEBUFFER_CLI=1; shift ;;
    --gpio-cli) GPIO_CLI=1; shift ;;
    --led-cli) LED_CLI=1; shift ;;
    --otp-cli) OTP_CLI=1; shift ;;
    --release) RELEASE=1; shift ;;
    --legacy-ticks) LEGACY_TICKS=1; shift ;;
    --sinxos-irq) SINXOS_IRQ=1; shift ;;
    --sinxos-dispatch) SINXOS_DISPATCH=1; shift ;;
    --evidence) EVIDENCE=1; shift ;;
    --uart-irq) UART_IRQ=1; shift ;;
    --uart-irq-test) UART_IRQ=1; UART_IRQ_TEST=1; PM=1; shift ;;
    --uart-test) UART_TEST=1; shift ;;
    --uart-overrun-test) UART_OVERRUN_TEST=1; shift ;;
    --timer-test) TIMER_TEST=1; shift ;;
    --gpio-test) GPIO_TEST=1; shift ;;
    --pinctrl) PINCTRL=1; shift ;;
    --pinctrl-test) PINCTRL=1; PINCTRL_TEST=1; shift ;;
    --storage-test) STORAGE_TEST=1; shift ;;
    --mailbox-test) MAILBOX_TEST=1; shift ;;
    --pcie-test) PCIE_TEST=1; shift ;;
    --pcie-bringup-test) PCIE_TEST=1; PCIE_BRINGUP_TEST=1; shift ;;
    --pcie-msi-test) PCIE_TEST=1; PCIE_BRINGUP_TEST=1; PCIE_MSI_TEST=1; shift ;;
    --xhci-test) PCIE_TEST=1; PCIE_BRINGUP_TEST=1; XHCI_TEST=1; shift ;;
    --xhci-hub-test) PCIE_TEST=1; PCIE_BRINGUP_TEST=1; XHCI_TEST=1; XHCI_HUB_TEST=1; shift ;;
    --usb-storage-test) PCIE_TEST=1; PCIE_BRINGUP_TEST=1; XHCI_TEST=1; USB_STORAGE_TEST=1; shift ;;
    --usb-storage-target)
      [[ $# -ge 2 && "${USB_STORAGE_TARGET_SET}" -eq 0 ]] || { printf 'Specify exactly one --usb-storage-target value.\n' >&2; exit 2; }
      USB_STORAGE_TARGET="$2"; USB_STORAGE_TARGET_SET=1; shift 2 ;;
    --usb-storage-crc32)
      [[ $# -ge 2 && "${USB_STORAGE_CRC_SET}" -eq 0 ]] || { printf 'Specify exactly one --usb-storage-crc32 pair.\n' >&2; exit 2; }
      USB_STORAGE_CRC="$2"; USB_STORAGE_CRC_SET=1; shift 2 ;;
    --usb-hid-test) PCIE_TEST=1; PCIE_BRINGUP_TEST=1; XHCI_TEST=1; USB_HID_TEST=1; shift ;;
    --usb-hid-runtime) PCIE_TEST=1; PCIE_BRINGUP_TEST=1; XHCI_TEST=1; USB_HID_RUNTIME=1; shift ;;
    --usb-hid-target)
      [[ $# -ge 2 && "${USB_HID_TARGET_SET}" -eq 0 ]] || { printf 'Specify exactly one --usb-hid-target value.\n' >&2; exit 2; }
      USB_HID_TARGET="$2"; USB_HID_TARGET_SET=1; shift 2 ;;
    --usb-hid-expect)
      [[ $# -ge 2 && "${USB_HID_EXPECT_SET}" -eq 0 ]] || { printf 'Specify exactly one --usb-hid-expect triplet.\n' >&2; exit 2; }
      USB_HID_EXPECT="$2"; USB_HID_EXPECT_SET=1; shift 2 ;;
    --el2-test) EL2_TEST=1; shift ;;
    --el2-amo-test) EL2_TEST=1; EL2_AMO_TEST=1; shift ;;
    --exception-test) EXCEPTION_TEST=1; shift ;;
    --genet-test) GENET_TEST=1; shift ;;
    --genet-phy-test) GENET_TEST=1; GENET_PHY_TEST=1; shift ;;
    --genet-phy-restart-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_PHY_RESTART_TEST=1; shift ;;
    --genet-phy-init-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_PHY_INIT_TEST=1; shift ;;
    --genet-mac-write-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_MAC_WRITE_TEST=1; shift ;;
    --genet-rgmii-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_RGMII_TEST=1; shift ;;
    --genet-dma-stop-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_DMA_STOP_TEST=1; shift ;;
    --genet-dma-loopback-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_DMA_LOOPBACK_TEST=1; shift ;;
    --genet-physical-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_PHYSICAL_TEST=1; shift ;;
    --genet-irq-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_PHYSICAL_TEST=1; GENET_IRQ_TEST=1; PM=1; shift ;;
    --genet-net-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_NET_TEST=1; NET_TEST=1; PM=1; shift ;;
    --genet-net-100m-test) GENET_TEST=1; GENET_PHY_TEST=1; GENET_NET_TEST=1; GENET_NET_100M_TEST=1; NET_TEST=1; PM=1; shift ;;
    --rng200) RNG200=1; shift ;;
    --dsi) DSI=1; shift ;;
    --hvs) HVS=1; shift ;;
    --vec) VEC=1; shift ;;
    --dsi-pipeline) DSI=1; HVS=1; DSI_PIPELINE=1; shift ;;
    --vec-pipeline) VEC=1; HVS=1; VEC_PIPELINE=1; shift ;;
    --hdmi-resources) HDMI_RESOURCES=1; shift ;;
    --hdmi-core) HDMI_CORE=1; shift ;;
    --hdmi-observe) HDMI_RESOURCES=1; HDMI_CORE=1; HDMI_OBSERVE=1; shift ;;
    --hdmi-clocks) HDMI_CORE=1; HDMI_CLOCKS=1; shift ;;
    --hdmi-dvp) HDMI_DVP=1; shift ;;
    --hdmi-l2) HDMI_L2=1; shift ;;
    --hdmi-hpd) HDMI_HPD=1; shift ;;
    --hdmi-timing) HDMI_TIMING=1; shift ;;
    --hdmi-phy) HDMI_PHY=1; shift ;;
    --hdmi-pipeline) HDMI_PIPELINE=1; shift ;;
    --hdmi-display) HDMI_PIPELINE=1; HDMI_DISPLAY=1; shift ;;
    --hdmi-audio) HDMI_AUDIO=1; shift ;;
    --hdmi-cec) HDMI_CEC=1; shift ;;
    --rng200-test) RNG200=1; RNG200_TEST=1; shift ;;
    --thermal) THERMAL=1; shift ;;
    --thermal-test) THERMAL=1; THERMAL_TEST=1; shift ;;
    --firmware) FIRMWARE=1; shift ;;
    --firmware-test) FIRMWARE=1; FIRMWARE_TEST=1; shift ;;
    --dma) DMA=1; shift ;;
    --dma-test) DMA=1; DMA_TEST=1; shift ;;
    --dma-irq-test) DMA=1; DMA_TEST=1; DMA_IRQ_TEST=1; PM=1; shift ;;
    --dma-shared-irq-test) DMA=1; DMA_TEST=1; DMA_IRQ_TEST=1; DMA_SHARED_IRQ_TEST=1; PM=1; shift ;;
    --pm) PM=1; shift ;;
    --pm-test) PM=1; PM_TEST=1; shift ;;
    --watchdog-test) PM=1; PM_TEST=1; WATCHDOG_TEST=1; shift ;;
    --watchdog-reset-test) PM=1; PM_TEST=1; WATCHDOG_TEST=1; WATCHDOG_RESET_TEST=1; shift ;;
    --watchdog-cli) PM=1; WATCHDOG_CLI=1; shift ;;
    --rng-cli) RNG_BOOT=1; RNG_CLI=1; shift ;;
    --sdio-test) SDIO_TEST=1; shift ;;
    --sdio-cmd53-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; shift ;;
    --sdio-data-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; shift ;;
    --sdio-irq-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; PM=1; shift ;;
    --wifi-bus-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; PM=1; shift ;;
    --wifi-firmware-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; WIFI_FW_TEST=1; PM=1; shift ;;
    --wifi-control-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; WIFI_FW_TEST=1; WIFI_CONTROL_TEST=1; PM=1; shift ;;
    --wifi-control-irq-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; WIFI_FW_TEST=1; WIFI_CONTROL_TEST=1; WIFI_CONTROL_IRQ_TEST=1; PM=1; shift ;;
    --wifi-clm-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; WIFI_FW_TEST=1; WIFI_CONTROL_TEST=1; WIFI_CLM_TEST=1; PM=1; shift ;;
    --wifi-caps-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; WIFI_FW_TEST=1; WIFI_CONTROL_TEST=1; WIFI_CLM_TEST=1; WIFI_CAPS_TEST=1; PM=1; shift ;;
    --wifi-scan-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; WIFI_FW_TEST=1; WIFI_CONTROL_TEST=1; WIFI_CLM_TEST=1; WIFI_CAPS_TEST=1; WIFI_SCAN_TEST=1; PM=1; shift ;;
    --wifi-runtime-test) SDIO_TEST=1; SDIO_CMD53_TEST=1; SDIO_DATA_TEST=1; SDIO_IRQ_TEST=1; WIFI_BUS_TEST=1; WIFI_FW_TEST=1; WIFI_CONTROL_TEST=1; WIFI_CLM_TEST=1; WIFI_RUNTIME_TEST=1; PM=1; shift ;;
    --wifi-fw|--wifi-nvram|--wifi-clm|--wifi-license)
      if [[ $# -lt 2 ]]; then
        printf 'Missing external input path for %s\n' "$1" >&2; exit 2
      fi
      case "$1" in
        --wifi-fw) WIFI_FW_PATH="$2" ;;
        --wifi-nvram) WIFI_NVRAM_PATH="$2" ;;
        --wifi-clm) WIFI_CLM_PATH="$2" ;;
        --wifi-license) WIFI_LICENSE_PATH="$2" ;;
      esac
      shift 2 ;;
    --bt-firmware-test) BT_FW_TEST=1; shift ;;
    --bt-cli) BT_CLI=1; shift ;;
    --bt-hcd|--bt-license)
      if [[ $# -lt 2 ]]; then
        printf 'Missing external input path for %s\n' "$1" >&2; exit 2
      fi
      case "$1" in
        --bt-hcd) BT_HCD_PATH="$2" ;;
        --bt-license) BT_LICENSE_PATH="$2" ;;
      esac
      shift 2 ;;
    --net-test) NET_TEST=1; shift ;;
    --loopback-test) NET_TEST=1; LOOPBACK_TEST=1; shift ;;
    --sd-readonly) SD_READONLY=1; shift ;;
    --sd-dma-test) SD_READONLY=1; SD_DMA_TEST=1; shift ;;
    --sd-write) SD_WRITE=1; shift ;;
    --sd-fat) SD_WRITE=1; SD_FAT=1; shift ;;
    --sd-write-test) SD_WRITE=1; SD_WRITE_TEST=1; shift ;;
    --sd-cli) SD_READONLY=1; SD_CLI=1; shift ;;
    --sd-read-test) SD_READ_TEST=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ "${GENET_NET_TEST}" -eq 1 &&
      ( "${GENET_PHYSICAL_TEST}" -eq 1 || "${GENET_DMA_LOOPBACK_TEST}" -eq 1 ||
        "${GENET_MAC_WRITE_TEST}" -eq 1 || "${GENET_RGMII_TEST}" -eq 1 ||
        "${GENET_DMA_STOP_TEST}" -eq 1 || "${GENET_PHY_INIT_TEST}" -eq 1 ||
        "${GENET_PHY_RESTART_TEST}" -eq 1 || "${LOOPBACK_TEST}" -eq 1 ) ]]; then
  printf '%s\n' '--genet-net-test requires exclusive GENET ownership and cannot be combined with other active GENET or loopback diagnostics.' >&2
  exit 2
fi

if [[ "${QEMU_ONLY}" -ne 1 && ( "${UART_TEST}" -eq 1 || "${UART_OVERRUN_TEST}" -eq 1 ) ]]; then
  printf '%s\n' 'UART diagnostic options require --qemu.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${PINCTRL}" -eq 1 ]]; then
  printf '%s\n' '--pinctrl and --pinctrl-test are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${RNG200}" -eq 1 ]]; then
  printf '%s\n' '--rng200 and --rng200-test are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${THERMAL}" -eq 1 ]]; then
  printf '%s\n' '--thermal and --thermal-test are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${FIRMWARE}" -eq 1 ]]; then
  printf '%s\n' '--firmware and --firmware-test are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${DMA}" -eq 1 ]]; then
  printf '%s\n' '--dma and --dma-test are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && ( "${DMA_IRQ_TEST}" -eq 1 || "${DMA_SHARED_IRQ_TEST}" -eq 1 ) ]]; then
  printf '%s\n' '--dma-irq-test and --dma-shared-irq-test are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${PM}" -eq 1 ]]; then
  printf '%s\n' '--pm and --pm-test are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${WIFI_RUNTIME_TEST}" -eq 1 && "${WIFI_SCAN_TEST}" -eq 1 ]]; then
  printf '%s\n' 'WLAN runtime and passive scan tests require separate images.' >&2
  exit 2
fi
if [[ "${WIFI_RUNTIME_TEST}" -eq 1 && "${NET_TEST}" -eq 1 ]]; then
  printf '%s\n' 'WLAN runtime and other network tests require separate images.' >&2
  exit 2
fi
if [[ "${BT_FW_TEST}" -eq 1 && "${BT_CLI}" -eq 1 ]]; then
  printf '%s\n' '--bt-firmware-test and --bt-cli require separate images.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${SDIO_TEST}" -eq 1 ]]; then
  printf '%s\n' 'SDIO diagnostics are only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${BT_FW_TEST}" -eq 1 ]]; then
  printf '%s\n' '--bt-firmware-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${BT_CLI}" -eq 1 ]]; then
  printf '%s\n' '--bt-cli is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${BT_FW_TEST}" -eq 1 &&
      ( -z "${BT_HCD_PATH}" || -z "${BT_LICENSE_PATH}" ||
        ! -f "${BT_HCD_PATH}" || ! -f "${BT_LICENSE_PATH}" ) ]]; then
  printf '%s\n' '--bt-firmware-test requires existing --bt-hcd and --bt-license files.' >&2
  exit 2
fi
if [[ "${BT_CLI}" -eq 1 &&
      ( -z "${BT_HCD_PATH}" || -z "${BT_LICENSE_PATH}" ||
        ! -f "${BT_HCD_PATH}" || ! -f "${BT_LICENSE_PATH}" ) ]]; then
  printf '%s\n' '--bt-cli requires existing --bt-hcd and --bt-license files.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${MAILBOX_TEST}" -eq 1 ]]; then
  printf '%s\n' '--mailbox-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${PCIE_BRINGUP_TEST}" -eq 1 ]]; then
  printf '%s\n' '--pcie-bringup-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${PCIE_MSI_TEST}" -eq 1 ]]; then
  printf '%s\n' '--pcie-msi-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${XHCI_TEST}" -eq 1 ]]; then
  printf '%s\n' '--xhci-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${EL2_TEST}" -eq 1 ]]; then
  printf '%s\n' '--el2-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${EXCEPTION_TEST}" -eq 1 ]]; then
  printf '%s\n' '--exception-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${GENET_PHY_RESTART_TEST}" -eq 1 ]]; then
  printf '%s\n' '--genet-phy-restart-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${GENET_PHY_INIT_TEST}" -eq 1 ]]; then
  printf '%s\n' '--genet-phy-init-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${GENET_MAC_WRITE_TEST}" -eq 1 ]]; then
  printf '%s\n' '--genet-mac-write-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${GENET_DMA_STOP_TEST}" -eq 1 ]]; then
  printf '%s\n' '--genet-dma-stop-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${GENET_DMA_LOOPBACK_TEST}" -eq 1 ]]; then
  printf '%s\n' '--genet-dma-loopback-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${GENET_PHYSICAL_TEST}" -eq 1 ]]; then
  printf '%s\n' '--genet-physical-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${GENET_RGMII_TEST}" -eq 1 ]]; then
  printf '%s\n' '--genet-rgmii-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${WATCHDOG_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf '%s\n' '--watchdog-cli is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${UART_OVERRUN_TEST}" -eq 1 && ( "${UART_IRQ}" -ne 1 || "${UART_TEST}" -eq 1 ) ]]; then
  printf '%s\n' '--uart-overrun-test requires --uart-irq and cannot be combined with --uart-test.' >&2
  exit 2
fi
if [[ "${QEMU_ONLY}" -eq 1 && "${SD_DMA_TEST}" -eq 1 ]]; then
  printf '%s\n' '--sd-dma-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${SD_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf '%s\n' '--sd-cli is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${SD_READ_TEST}" -eq 1 && "${SD_WRITE}" -eq 1 ]]; then
  printf '%s\n' '--sd-read-test cannot be combined with write-enabled builds.' >&2
  exit 2
fi
if [[ "${SD_WRITE_TEST}" -eq 1 && ( "${QEMU_ONLY}" -ne 1 || "${SD_FAT}" -eq 1 ) ]]; then
  printf '%s\n' '--sd-write-test requires --qemu and cannot be combined with --sd-fat.' >&2
  exit 2
fi
if [[ "${V3D}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf '%s\n' '--v3d is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${HDMI_PIPELINE}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf '%s\n' '--hdmi-pipeline is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${HDMI_AUDIO}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf '%s\n' '--hdmi-audio is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${HDMI_CEC}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf '%s\n' '--hdmi-cec is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${RPIVID_TEST}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf '%s\n' '--rpivid-test is only supported on real hardware.' >&2
  exit 2
fi
if [[ "${I2C_BOOT}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'I2C boot registration is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${SPI_BOOT}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'SPI boot registration is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${I2S_BOOT}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'I2S boot registration is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${I2S_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'I2S shell access is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${CAMERA_BOOT}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'Camera boot registration is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${CAMERA_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'Camera capture shell is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${I2S_TONE}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'I2S tone diagnostic is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${I2S_BOOT}" -eq 1 && "${I2S_TONE}" -eq 1 ]]; then
  printf 'I2S boot registration and tone diagnostic cannot be combined.\n' >&2
  exit 1
fi
if [[ "${RNG_BOOT}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'RNG boot registration is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${THERMAL_BOOT}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'Thermal boot policy is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${UART_MANAGER_BOOT}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'UART manager boot is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${UART_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'UART shell access is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${PWM_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'PWM control is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${EDID_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'EDID mailbox commands are not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${FRAMEBUFFER_DEV}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'Firmware framebuffer device is not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${GPIO_CLI}" -eq 1 && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'GPIO shell sessions are not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ "${GPIO_CLI}" -eq 1 && "${GPIO_TEST}" -eq 1 ]]; then
  printf 'GPIO shell sessions cannot be combined with the GPIO diagnostic image.\n' >&2
  exit 1
fi
if [[ "${GPIO_CLI}" -eq 1 && "${SMP}" -eq 1 ]]; then
  printf 'GPIO edge IRQ sessions require a single-core hardware image.\n' >&2
  exit 1
fi
if [[ ( "${LED_CLI}" -eq 1 || "${OTP_CLI}" -eq 1 ) && "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'Board LED/OTP shell sessions are not available in QEMU builds.\n' >&2
  exit 1
fi
if [[ ( "${LED_CLI}" -eq 1 || "${OTP_CLI}" -eq 1 ) && "${SMP}" -eq 1 ]]; then
  printf 'Board LED/OTP shell sessions require a single-core hardware image.\n' >&2
  exit 1
fi

for tool in cmake ninja flock aarch64-none-elf-gcc aarch64-none-elf-g++ \
  aarch64-none-elf-objcopy aarch64-none-elf-objdump; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing required build tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

if [[ "${QEMU_ONLY}" -eq 1 ]]; then
  BUILD_DIR="${ROOT_DIR}/_build/raspi4b-qemu-cli"
  CONFIG_LINES+=("CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y")
fi
if [[ "${SMP}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-smp"
  CONFIG_LINES+=("CONFIG_SMP=y"
                 "CONFIG_SMP_NCPUS=4"
                 "CONFIG_SMP_DEFAULT_CPUSET=0xf"
                 "CONFIG_SPINLOCK=y"
                 "CONFIG_IRQCOUNT=y"
                 "CONFIG_ARCH_HAVE_IRQTRIGGER=y"
                 "CONFIG_ASSERT_PAUSE_CPU_TIMEOUT=2000")
fi
if [[ "${SMP_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_SMP_SELFTEST=y")
fi
if [[ "${PMU_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-pmu-test"
  CONFIG_LINES+=("CONFIG_ARM64_PMU=y"
                 "CONFIG_RASPI4B_PMU=y"
                 "CONFIG_RASPI4B_PMU_IRQ=y"
                 "CONFIG_RASPI4B_PMU_SELFTEST=y")
fi
if [[ "${UART_IRQ}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-uart-irq"
  if [[ "${QEMU_ONLY}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_QEMU_UART_IRQ_RX=y")
  else
    CONFIG_LINES+=("CONFIG_RASPI4B_UART_IRQ_RX=y" "CONFIG_PL011_RX=y")
  fi
fi
if [[ "${UART_IRQ_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_UART_IRQ_SELFTEST=y")
fi
if [[ "${UART_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-uart-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_QEMU_UART_SELFTEST=y"
                 "CONFIG_SCHED_CPULOAD_SYSCLK=y"
                 "CONFIG_SCHED_CPULOAD_TICKSPERSEC=100")
fi
if [[ "${UART_OVERRUN_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-uart-overrun-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_QEMU_UART_OVERRUN_SELFTEST=y")
fi
if [[ "${TIMER_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-timer-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_TIMER_SELFTEST=y"
                 "CONFIG_ARCH_HAVE_IRQTRIGGER=y")
fi
if [[ "${GPIO_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-gpio-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_GPIO_SELFTEST=y")
fi
if [[ "${PINCTRL}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-pinctrl"
  CONFIG_LINES+=("CONFIG_RASPI4B_PINCTRL=y" "CONFIG_BCM2711_PINCTRL=y")
fi
if [[ "${PINCTRL_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_PINCTRL_SELFTEST=y")
fi
if [[ "${STORAGE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-storage-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_EMMC2_SELFTEST=y")
fi
if [[ "${MAILBOX_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-mailbox-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_MAILBOX_SELFTEST=y"
                 "CONFIG_BCM2835_MAILBOX=y")
fi
# Parse bounded literals before arithmetic: bash arithmetic must never evaluate
# unvalidated user text. No default target, interface, LUN or power grant.
usb_target_numbers() {
  local csv="$1" expected="$2" value number
  local -a fields=()
  [[ "${csv}" =~ ^[^,]+(,[^,]+)*$ ]] || return 1
  IFS=, read -r -a fields <<<"${csv}"
  [[ "${#fields[@]}" -eq "${expected}" ]] || return 1
  USB_TARGET_VALUES=()
  for value in "${fields[@]}"; do
    if [[ "${value}" =~ ^0[xX][[:xdigit:]]{1,8}$ ]]; then
      number=$((16#${value:2}))
    elif [[ "${value}" =~ ^[0-9]{1,10}$ ]]; then
      number=$((10#${value}))
    else
      return 1
    fi
    [[ "${number}" -le 4294967295 ]] || return 1
    USB_TARGET_VALUES+=("${number}")
  done
}
if [[ "${USB_STORAGE_TEST}" -eq 1 ]]; then
  if [[ "${XHCI_HUB_TEST}" -eq 1 ]] || ! usb_target_numbers "${USB_STORAGE_TARGET}" 8; then
    printf 'USB storage requires one explicit ROOT,HUB,VID,PID,CONFIG,INTERFACE,LUN,MA target and a separate build from --xhci-hub-test.\n' >&2
    exit 2
  fi
  usb_min=(1 0 1 0 0 0 0 0)
  usb_max=(5 4 65535 65535 255 255 15 500)
  usb_names=(ROOT_PORT HUB_PORT VENDOR PRODUCT CONFIGURATION_INDEX INTERFACE LUN POWER_MA)
  for i in "${!USB_TARGET_VALUES[@]}"; do
    if [[ "${USB_TARGET_VALUES[i]}" -lt "${usb_min[i]}" || "${USB_TARGET_VALUES[i]}" -gt "${usb_max[i]}" ]]; then
      printf 'USB storage target field out of range: %s\n' "${usb_names[i]}" >&2
      exit 2
    fi
    CONFIG_LINES+=("CONFIG_RASPI4B_USB_STORAGE_${usb_names[i]}=${USB_TARGET_VALUES[i]}")
  done
  if [[ "${USB_STORAGE_CRC_SET}" -eq 1 ]]; then
    usb_target_numbers "${USB_STORAGE_CRC}" 2 || { printf 'USB storage CRC requires two uint32 literals.\n' >&2; exit 2; }
    CONFIG_LINES+=("CONFIG_RASPI4B_USB_STORAGE_VERIFY_CRC=y"
                   "CONFIG_RASPI4B_USB_STORAGE_FIRST_CRC=${USB_TARGET_VALUES[0]}"
                   "CONFIG_RASPI4B_USB_STORAGE_LAST_CRC=${USB_TARGET_VALUES[1]}")
  fi
elif [[ "${USB_STORAGE_TARGET_SET}" -eq 1 || "${USB_STORAGE_CRC_SET}" -eq 1 ]]; then
  printf 'USB storage target/CRC require --usb-storage-test.\n' >&2
  exit 2
fi
if [[ "${USB_HID_RUNTIME}" -eq 1 &&
      ( "${USB_HID_TEST}" -eq 1 || "${USB_STORAGE_TEST}" -eq 1 || "${XHCI_HUB_TEST}" -eq 1 ) ]]; then
  printf 'USB HID runtime requires a separate build from Hub/storage/HID boot diagnostics.\n' >&2
  exit 2
fi
if [[ "${USB_HID_TEST}" -eq 1 ]]; then
  if [[ "${XHCI_HUB_TEST}" -eq 1 || "${USB_STORAGE_TEST}" -eq 1 ]] ||
     ! usb_target_numbers "${USB_HID_TARGET}" 8; then
    printf 'USB HID requires one explicit ROOT,HUB,VID,PID,CONFIG,INTERFACE,PROTOCOL,MA target and a separate build from Hub/storage diagnostics.\n' >&2
    exit 2
  fi
  hid_min=(1 0 1 0 0 0 1 0)
  hid_max=(5 4 65535 65535 255 255 2 500)
  hid_names=(ROOT_PORT HUB_PORT VENDOR PRODUCT CONFIGURATION_INDEX INTERFACE PROTOCOL POWER_MA)
  for i in "${!USB_TARGET_VALUES[@]}"; do
    if [[ "${USB_TARGET_VALUES[i]}" -lt "${hid_min[i]}" || "${USB_TARGET_VALUES[i]}" -gt "${hid_max[i]}" ]]; then
      printf 'USB HID target field out of range: %s\n' "${hid_names[i]}" >&2
      exit 2
    fi
    CONFIG_LINES+=("CONFIG_RASPI4B_USB_HID_${hid_names[i]}=${USB_TARGET_VALUES[i]}")
  done
  usb_target_numbers "${USB_HID_EXPECT}" 3 || { printf 'USB HID requires an explicit COUNT,CRC,TIMEOUT_MS triplet.\n' >&2; exit 2; }
  if [[ "${USB_TARGET_VALUES[0]}" -lt 1 || "${USB_TARGET_VALUES[0]}" -gt 32 ||
        "${USB_TARGET_VALUES[2]}" -lt 1 || "${USB_TARGET_VALUES[2]}" -gt 5000 ]]; then
    printf 'USB HID event count/deadline out of range.\n' >&2; exit 2
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_USB_HID_EXPECT_EVENTS=${USB_TARGET_VALUES[0]}"
                 "CONFIG_RASPI4B_USB_HID_EXPECT_CRC=${USB_TARGET_VALUES[1]}"
                 "CONFIG_RASPI4B_USB_HID_TIMEOUT_MS=${USB_TARGET_VALUES[2]}")
elif [[ "${USB_HID_TARGET_SET}" -eq 1 || "${USB_HID_EXPECT_SET}" -eq 1 ]]; then
  printf 'USB HID target/expect require --usb-hid-test.\n' >&2; exit 2
fi
if [[ "${PCIE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-pcie-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_PCIE_SELFTEST=y")
fi
if [[ "${PCIE_BRINGUP_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-bringup"
  CONFIG_LINES+=("CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST=y"
                 "CONFIG_PCIE_BRCMSTB=y"
                 "CONFIG_BCM2835_PM_WDT=y"
                 "CONFIG_BCM2835_PM_WDT_GUARD=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_FIRMWARE_RESET=y")
fi
if [[ "${PCIE_MSI_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-msi"
  CONFIG_LINES+=("CONFIG_RASPI4B_PCIE_MSI_BOARD=y")
fi
if [[ "${XHCI_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-xhci"
  CONFIG_LINES+=("CONFIG_RASPI4B_XHCI_SELFTEST=y"
                 "CONFIG_XHCI=y"
                 "CONFIG_USB_HUB=y")
fi
if [[ "${XHCI_HUB_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hub"
  CONFIG_LINES+=("CONFIG_RASPI4B_XHCI_HUB_SELFTEST=y")
fi
if [[ "${USB_STORAGE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-storage"
  CONFIG_LINES+=("CONFIG_RASPI4B_USB_STORAGE_SESSION=y"
                 "CONFIG_RASPI4B_USB_STORAGE_SELFTEST=y")
fi
if [[ "${USB_HID_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hid"
  CONFIG_LINES+=("CONFIG_RASPI4B_USB_HID_SESSION=y"
                 "CONFIG_RASPI4B_USB_HID_SELFTEST=y")
fi
if [[ "${USB_HID_RUNTIME}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hid-runtime"
  CONFIG_LINES+=("CONFIG_RASPI4B_USB_HID_SESSION=y"
                 "CONFIG_RASPI4B_USB_HID_RUNTIME=y"
                 "CONFIG_INPUT_EVENT_DEV=y"
                 "CONFIG_USB_HID_INPUT=y"
                 "CONFIG_USB_HID_INPUTDEV=y"
                 "CONFIG_SCHED_WORKQUEUE=y")
fi
if [[ "${EL2_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-el2-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_EL2_SELFTEST=y")
fi
if [[ "${EL2_AMO_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-amo"
  CONFIG_LINES+=("CONFIG_RASPI4B_EL2_AMO_SELFTEST=y")
fi
if [[ "${EXCEPTION_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-exception-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_EXCEPTION_SELFTEST=y")
fi
if [[ "${GENET_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-genet-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_SELFTEST=y")
fi
if [[ "${GENET_PHY_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-phy"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_PHY_SELFTEST=y"
                 "CONFIG_BCMGENET_MDIO=y"
                 "CONFIG_MII_PHY_LINK=y")
fi
if [[ "${GENET_PHY_RESTART_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-restart"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST=y")
fi
if [[ "${GENET_PHY_INIT_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-init"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_PHY_INIT_SELFTEST=y")
fi
if [[ "${GENET_MAC_WRITE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-mac-write"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_MAC_SELFTEST=y"
                 "CONFIG_BCMGENET_MAC=y")
fi
if [[ "${GENET_RGMII_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-rgmii"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_RGMII_SELFTEST=y"
                 "CONFIG_BCMGENET_MAC=y")
fi
if [[ "${GENET_DMA_STOP_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-dma-stop"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_DMA_STOP_SELFTEST=y"
                 "CONFIG_BCMGENET_DMA=y")
fi
if [[ "${GENET_DMA_LOOPBACK_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-loopback"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST=y"
                 "CONFIG_BCMGENET_DMA=y"
                 "CONFIG_BCMGENET_MAC=y")
fi
if [[ "${GENET_PHYSICAL_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-physical"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST=y"
                 "CONFIG_BCMGENET_DMA=y"
                 "CONFIG_BCMGENET_MAC=y")
fi
if [[ "${GENET_IRQ_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-irq"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_IRQ_SELFTEST=y")
fi
if [[ "${RNG200}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-rng200"
  CONFIG_LINES+=("CONFIG_RASPI4B_RNG200=y" "CONFIG_BCM_RNG200=y")
fi
if [[ "${DSI}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-dsi"
  CONFIG_LINES+=("CONFIG_BCM2711_DSI=y"
                 "CONFIG_BCM2711_DSI_PANEL=y"
                 "CONFIG_BCM2711_DSI_IRQ=y"
                 "CONFIG_RASPI4B_CSI_DSI_RESOURCES=y"
                 "CONFIG_RASPI4B_DSI_NATIVE=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_BCM2711_PWM=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_PWM_RESOURCES=y"
                 "CONFIG_RASPI4B_PWM_BUS=y"
                 "CONFIG_RASPI4B_PWM_CLOCK=y"
                 "CONFIG_RASPI4B_PWM_DEVICE=y"
                 "CONFIG_RASPI4B_PWM_BOARD=y"
                 "CONFIG_RASPI4B_PWM_SESSION=y"
                 "CONFIG_RASPI4B_PM=y"
                 "CONFIG_BCM2835_PM_WDT=y"
                 "CONFIG_BCM2835_PM_WDT_DEV=y"
                 "CONFIG_BCM2835_PM_WDT_GUARD=y"
                 "CONFIG_RASPI_FIRMWARE_POWER=y"
                 "CONFIG_RASPI4B_DSI=y"
                 "CONFIG_RASPI4B_DSI_IRQ=y"
                 "CONFIG_RASPI4B_DSI_PANEL=y"
                 "CONFIG_RASPI4B_DSI_PANEL_RESOURCES=y"
                 "CONFIG_RASPI4B_DSI_PANEL_GPIO=y"
                 "CONFIG_RASPI4B_DSI_DISPLAY=y"
                 "CONFIG_RASPI4B_DSI_PANEL_BACKLIGHT=y")
fi
if [[ "${HVS}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hvs"
  CONFIG_LINES+=("CONFIG_BCM2711_HVS=y"
                 "CONFIG_BCM2711_PIXELVALVE=y"
                 "CONFIG_RASPI4B_HVS_RESOURCES=y"
                 "CONFIG_RASPI4B_PIXELVALVE_RESOURCES=y"
                 "CONFIG_RASPI4B_PIXELVALVE=y"
                 "CONFIG_RASPI4B_HVS=y")
  if [[ "${DSI}" -eq 0 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE=y"
                   "CONFIG_BCM2835_MAILBOX=y"
                   "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                   "CONFIG_GPIO_LED=y"
                   "CONFIG_REGULATOR_GPIO=y"
                   "CONFIG_FIRMWARE_CLOCK=y"
                   "CONFIG_FIRMWARE_RESET=y"
                   "CONFIG_BCM2711_CPRMAN=y")
  fi
fi
if [[ "${VEC}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-vec"
  CONFIG_LINES+=("CONFIG_BCM2711_VEC=y"
                 "CONFIG_RASPI4B_VEC_RESOURCES=y"
                 "CONFIG_RASPI4B_VEC=y")
  if [[ "${DSI}" -eq 0 && "${HVS}" -eq 0 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE=y"
                   "CONFIG_BCM2835_MAILBOX=y"
                   "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                   "CONFIG_GPIO_LED=y"
                   "CONFIG_REGULATOR_GPIO=y"
                   "CONFIG_FIRMWARE_CLOCK=y"
                   "CONFIG_FIRMWARE_RESET=y"
                   "CONFIG_BCM2711_CPRMAN=y")
  fi
  if [[ "${DSI}" -eq 0 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_PM=y"
                   "CONFIG_BCM2835_PM_WDT=y"
                   "CONFIG_BCM2835_PM_WDT_DEV=y"
                   "CONFIG_BCM2835_PM_WDT_GUARD=y"
                   "CONFIG_RASPI_FIRMWARE_POWER=y")
  fi
fi
if [[ "${DSI_PIPELINE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-pipeline"
  CONFIG_LINES+=("CONFIG_BCM2835_FRAMEBUFFER=y"
                 "CONFIG_BCM2835_FRAMEBUFFER_SURFACE=y"
                 "CONFIG_BCM2711_PIXELVALVE_EVENTS=y"
                 "CONFIG_BCM2711_PIXELVALVE_IRQ=y"
                 "CONFIG_RASPI4B_PIXELVALVE_IRQ=y"
                 "CONFIG_RASPI4B_DSI_PIPELINE=y")
fi
if [[ "${VEC_PIPELINE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-vec-pipeline"
  CONFIG_LINES+=("CONFIG_BCM2835_FRAMEBUFFER=y"
                 "CONFIG_BCM2835_FRAMEBUFFER_SURFACE=y"
                 "CONFIG_BCM2711_PIXELVALVE_EVENTS=y"
                 "CONFIG_BCM2711_PIXELVALVE_IRQ=y"
                 "CONFIG_RASPI4B_PIXELVALVE_IRQ=y"
                 "CONFIG_RASPI4B_VEC_PIPELINE=y")
fi
if [[ "${HDMI_RESOURCES}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-resources"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_RESOURCES=y")
fi
if [[ "${HDMI_CORE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-core"
  CONFIG_LINES+=("CONFIG_BCM2711_HDMI=y")
fi
if [[ "${HDMI_OBSERVE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-observe"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_OBSERVE=y"
                 "CONFIG_BCM2711_HDMI_TIMING=y"
                 "CONFIG_BCM2711_HDMI_PHY=y")
  if [[ "${DSI}" -eq 0 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE=y"
                   "CONFIG_BCM2835_MAILBOX=y"
                   "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                   "CONFIG_GPIO_LED=y"
                   "CONFIG_REGULATOR_GPIO=y"
                   "CONFIG_FIRMWARE_CLOCK=y"
                   "CONFIG_FIRMWARE_RESET=y"
                   "CONFIG_BCM2711_CPRMAN=y")
  fi
fi
if [[ "${HDMI_PHY}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-phy"
  CONFIG_LINES+=("CONFIG_BCM2711_HDMI_PHY=y")
fi
if [[ "${HDMI_TIMING}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-timing"
  CONFIG_LINES+=("CONFIG_BCM2711_HDMI_TIMING=y")
fi
if [[ "${HDMI_HPD}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-hpd"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_RESOURCES=y"
                 "CONFIG_BCM2711_HDMI=y"
                 "CONFIG_BCM2711_HDMI_TIMING=y"
                 "CONFIG_BCM2711_HDMI_PHY=y"
                 "CONFIG_BCM2711_HDMI_DDC=y"
                 "CONFIG_RASPI4B_HDMI_OBSERVE=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_BCM2711_HDMI_L2=y"
                 "CONFIG_RASPI4B_HDMI_L2=y"
                 "CONFIG_BCM2711_HDMI_HPD=y"
                 "CONFIG_RASPI4B_HDMI_HPD=y")
fi
if [[ "${HDMI_L2}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-l2"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_RESOURCES=y"
                 "CONFIG_BCM2711_HDMI_L2=y"
                 "CONFIG_RASPI4B_HDMI_L2=y")
fi
if [[ "${HDMI_DVP}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-dvp"
  CONFIG_LINES+=("CONFIG_BCM2711_DVP=y" "CONFIG_RASPI4B_HDMI_DVP=y")
fi
if [[ "${HDMI_CLOCKS}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-clocks"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_CLOCKS=y")
  if [[ "${DSI}" -eq 0 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE=y"
                   "CONFIG_BCM2835_MAILBOX=y"
                   "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                   "CONFIG_GPIO_LED=y"
                   "CONFIG_REGULATOR_GPIO=y"
                   "CONFIG_FIRMWARE_CLOCK=y"
                   "CONFIG_FIRMWARE_RESET=y"
                   "CONFIG_BCM2711_CPRMAN=y")
  fi
fi
if [[ "${HDMI_AUDIO}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-audio"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_RESOURCES=y"
                 "CONFIG_BCM2711_HDMI=y"
                 "CONFIG_BCM2711_HDMI_TIMING=y"
                 "CONFIG_BCM2711_HDMI_PHY=y"
                 "CONFIG_BCM2711_HDMI_DDC=y"
                 "CONFIG_BCM2711_HDMI_AUDIO=y"
                 "CONFIG_RASPBERRYPI_EDID=y"
                 "CONFIG_RASPI4B_HDMI_OBSERVE=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_BCM2835_DMA=y")
fi
if [[ "${HDMI_CEC}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-cec"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_RESOURCES=y"
                 "CONFIG_BCM2711_HDMI=y"
                 "CONFIG_BCM2711_HDMI_TIMING=y"
                 "CONFIG_BCM2711_HDMI_PHY=y"
                 "CONFIG_BCM2711_HDMI_DDC=y"
                 "CONFIG_BCM2711_HDMI_AUDIO=y"
                 "CONFIG_BCM2835_DMA=y"
                 "CONFIG_RASPBERRYPI_EDID=y"
                 "CONFIG_BCM2711_HDMI_CEC=y"
                 "CONFIG_RASPI4B_HDMI_CEC=y"
                 "CONFIG_BCM2711_HDMI_CEC_IRQ=y"
                 "CONFIG_RASPI4B_HDMI_CEC_IRQ=y"
                 "CONFIG_BCM2711_HDMI_CEC_PROTOCOL=y"
                 "CONFIG_RASPI4B_HDMI_CEC_PROTOCOL=y"
                 "CONFIG_RASPI4B_HDMI_CEC_RUNTIME=y"
                 "CONFIG_BCM2711_HDMI_CEC_DEV=y"
                 "CONFIG_RASPI4B_HDMI_CEC_DEV=y"
                 "CONFIG_RASPI4B_HDMI_CEC_SERVICE=y"
                 "CONFIG_RASPI4B_HDMI_CEC_CLI=y"
                 "CONFIG_BCM2711_HDMI_L2=y"
                 "CONFIG_RASPI4B_HDMI_L2=y"
                 "CONFIG_RASPI4B_HDMI_OBSERVE=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
fi
if [[ "${HDMI_PIPELINE}" -eq 1 ]]; then
  if [[ "${HDMI_DISPLAY}" -eq 0 ]]; then
    BUILD_DIR="${BUILD_DIR}-hdmi-pipeline"
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_HVS=y"
                 "CONFIG_RASPI4B_PIXELVALVE=y"
                 "CONFIG_RASPI4B_HDMI_PIPELINE=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_BCM2835_FRAMEBUFFER_SURFACE=y"
                 "CONFIG_RASPI4B_HVS_RESOURCES=y"
                 "CONFIG_RASPI4B_PIXELVALVE_RESOURCES=y"
                 "CONFIG_RASPI4B_HDMI_RESOURCES=y"
                 "CONFIG_BCM2711_HVS=y"
                 "CONFIG_BCM2711_PIXELVALVE=y"
                 "CONFIG_BCM2711_HDMI=y"
                 "CONFIG_BCM2711_HDMI_TIMING=y"
                 "CONFIG_BCM2711_HDMI_PHY=y"
                 "CONFIG_BCM2711_HDMI_DDC=y"
                 "CONFIG_RASPBERRYPI_EDID=y"
                 "CONFIG_RASPBERRYPI_EDID_TIMING=y"
                 "CONFIG_RASPI4B_HDMI_OBSERVE=y"
                 "CONFIG_RASPI4B_HDMI_CLOCKS=y"
                 "CONFIG_BCM2835_FRAMEBUFFER=y")
fi
if [[ "${HDMI_DISPLAY}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-hdmi-display"
  CONFIG_LINES+=("CONFIG_RASPI4B_HDMI_HPD=y"
                 "CONFIG_BCM2711_HDMI_HPD=y"
                 "CONFIG_RASPI4B_HDMI_DISPLAY=y"
                 "CONFIG_RASPI4B_HDMI_L2=y"
                 "CONFIG_BCM2711_HDMI_L2=y"
                 "CONFIG_RASPI4B_FRAMEBUFFER_BUS=y"
                 "CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM=y"
                 "CONFIG_BCM2835_FRAMEBUFFER_DEV=y"
                 "CONFIG_BCM2711_PIXELVALVE_EVENTS=y"
                 "CONFIG_BCM2711_PIXELVALVE_IRQ=y"
                 "CONFIG_RASPI4B_PIXELVALVE_IRQ=y"
                 "CONFIG_RASPI4B_HDMI_DISPLAY_CLI=y")
fi
if [[ "${RNG200_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_RNG200_SELFTEST=y")
fi
if [[ "${THERMAL}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-thermal"
  CONFIG_LINES+=("CONFIG_RASPI4B_THERMAL=y"
                 "CONFIG_BCM2711_THERMAL=y")
fi
if [[ "${THERMAL_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_THERMAL_SELFTEST=y")
fi
if [[ "${FIRMWARE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-firmware"
  CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
fi
if [[ "${FIRMWARE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE_SELFTEST=y")
fi
if [[ "${BT_FW_TEST}" -eq 1 || "${BT_CLI}" -eq 1 ]]; then
  if [[ "${BT_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-bt-cli"
  else
    BUILD_DIR="${BUILD_DIR}-bt-firmware-test"
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_BT_RESOURCES=y"
                 "CONFIG_BCM2835_AUX_UART=y"
                 "CONFIG_RASPI4B_AUX_IRQ=y"
                 "CONFIG_RASPI4B_BT_BUS=y"
                 "CONFIG_BCM2835_AUX_GATE=y"
                 "CONFIG_RASPI4B_BT_PLATFORM=y"
                 "CONFIG_RASPI4B_BT_DEVICE=y"
                 "CONFIG_HCI_H4=y"
                 "CONFIG_HCI_TRANSPORT=y"
                 "CONFIG_HCI_FLOW_CONTROL=y"
                 "CONFIG_HCI_ACL_TX=y"
                 "CONFIG_HCI_CONTROLLER=y"
                 "CONFIG_HCI_BCM_PATCH=y"
                 "CONFIG_HCI_BCM_BRINGUP=y"
                 "CONFIG_RASPI4B_BT_HCI=y"
                 "CONFIG_RASPI4B_BT_FIRMWARE_RESOURCE=y")
  if [[ "${BT_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_HCI_EVENTS=y"
                   "CONFIG_HCI_LE_SCANNER=y"
                   "CONFIG_HCI_LE_INITIATOR=y"
                   "CONFIG_HCI_LE_CONNECTIONS=y"
                   "CONFIG_HCI_ACL_REASSEMBLY=y"
                   "CONFIG_L2CAP_BASIC=y"
                   "CONFIG_ATT_BASIC=y"
                   "CONFIG_GATT_CLIENT=y"
                   "CONFIG_GATT_WORKER=y"
                   "CONFIG_HCI_LE_GATT_SESSION=y"
                   "CONFIG_HCI_SMP_CRYPTO=y"
                   "CONFIG_HCI_SMP_ECC=y"
                   "CONFIG_HCI_SMP_BASIC=y"
                   "CONFIG_HCI_SMP_INITIATOR=y"
                   "CONFIG_HCI_SMP_CLIENT=y"
                   "CONFIG_HCI_LE_SECURE_GATT_SESSION=y"
                   "CONFIG_HCI_LE_BOND_STORE=y"
                   "CONFIG_HCI_LE_RECONNECT_CLIENT=y"
                   "CONFIG_RASPI4B_BT_RUNTIME=y"
                   "CONFIG_RASPI4B_BT_WORKER=y"
                   "CONFIG_RASPI4B_BT_CLI=y"
                   "CONFIG_SCHED_WORKQUEUE=y"
                   "CONFIG_SCHED_HPNTHREADS=1"
                   "CONFIG_SCHED_HPWORKSTACKSIZE=16384")
  else
    CONFIG_LINES+=("CONFIG_RASPI4B_BT_FIRMWARE_TEST=y")
  fi
fi
if [[ "${DMA}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-dma"
  CONFIG_LINES+=("CONFIG_RASPI4B_DMA=y" "CONFIG_BCM2835_DMA=y")
fi
if [[ "${DMA_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_DMA_SELFTEST=y")
fi
if [[ "${DMA_IRQ_TEST}" -eq 1 ]]; then
  CONFIG_LINES+=("CONFIG_RASPI4B_DMA_IRQ_SELFTEST=y")
fi
if [[ "${DMA_SHARED_IRQ_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-shared"
  CONFIG_LINES+=("CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST=y")
fi
if [[ "${PM}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-pm"
  CONFIG_LINES+=("CONFIG_RASPI4B_PM=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_PM_WDT=y"
                 "CONFIG_BCM2835_PM_WDT_DEV=y"
                 "CONFIG_BCM2835_PM_WDT_GUARD=y"
                 "CONFIG_RASPI_FIRMWARE_POWER=y")
fi
if [[ "${PM_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_PM_SELFTEST=y")
fi
if [[ "${V3D}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-v3d"
  CONFIG_LINES+=("CONFIG_BCM2711_V3D=y"
                 "CONFIG_RASPI4B_V3D_RESOURCES=y"
                 "CONFIG_RASPI4B_V3D=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_RASPI4B_PM=y"
                 "CONFIG_BCM2835_PM_WDT=y"
                 "CONFIG_BCM2835_PM_WDT_DEV=y"
                 "CONFIG_BCM2835_PM_WDT_GUARD=y"
                 "CONFIG_RASPI_FIRMWARE_POWER=y")
fi
if [[ "${V3D_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_V3D_SELFTEST=y")
fi
if [[ "${V3D_RESET_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-reset-test"
  CONFIG_LINES+=("CONFIG_BCM2711_V3D_RESET=y"
                 "CONFIG_RASPI4B_V3D_RESET=y"
                 "CONFIG_RASPI4B_V3D_RESET_SELFTEST=y")
fi
if [[ "${V3D_SESSION_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-session-test"
  CONFIG_LINES+=("CONFIG_BCM2711_V3D_DEVICE=y"
                 "CONFIG_BCM2711_V3D_RESET=y"
                 "CONFIG_RASPI4B_V3D_RESET=y"
                 "CONFIG_RASPI4B_V3D_DEVICE=y"
                 "CONFIG_RASPI4B_V3D_DEVICE_SELFTEST=y")
fi
if [[ "${V3D_IRQ_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-irq-test"
  CONFIG_LINES+=("CONFIG_BCM2711_V3D_DEVICE=y"
                 "CONFIG_BCM2711_V3D_RESET=y"
                 "CONFIG_BCM2711_V3D_IRQ=y"
                 "CONFIG_RASPI4B_V3D_RESET=y"
                 "CONFIG_RASPI4B_V3D_DEVICE=y"
                 "CONFIG_RASPI4B_V3D_IRQ=y"
                 "CONFIG_RASPI4B_V3D_IRQ_SELFTEST=y")
fi
if [[ "${V3D_MMU_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-mmu-test"
  CONFIG_LINES+=("CONFIG_BCM2711_V3D_DEVICE=y"
                 "CONFIG_BCM2711_V3D_RESET=y"
                 "CONFIG_BCM2711_V3D_IRQ=y"
                 "CONFIG_BCM2711_V3D_MMU=y"
                 "CONFIG_RASPI4B_V3D_RESET=y"
                 "CONFIG_RASPI4B_V3D_DEVICE=y"
                 "CONFIG_RASPI4B_V3D_IRQ=y"
                 "CONFIG_RASPI4B_V3D_MMU=y"
                 "CONFIG_RASPI4B_V3D_MMU_SELFTEST=y")
fi
if [[ "${V3D_QUEUE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-queue-test"
  CONFIG_LINES+=("CONFIG_BCM2711_V3D_DEVICE=y"
                 "CONFIG_BCM2711_V3D_RESET=y"
                 "CONFIG_BCM2711_V3D_IRQ=y"
                 "CONFIG_BCM2711_V3D_MMU=y"
                 "CONFIG_BCM2711_V3D_CACHE=y"
                 "CONFIG_BCM2711_V3D_QUEUE=y"
                 "CONFIG_RASPI4B_V3D_RESET=y"
                 "CONFIG_RASPI4B_V3D_DEVICE=y"
                 "CONFIG_RASPI4B_V3D_IRQ=y"
                 "CONFIG_RASPI4B_V3D_MMU=y"
                 "CONFIG_RASPI4B_V3D_CACHE=y"
                 "CONFIG_RASPI4B_V3D_QUEUE=y"
                 "CONFIG_RASPI4B_V3D_QUEUE_SELFTEST=y")
fi
if [[ "${RPIVID_TEST}" -eq 1 ]]; then
  if [[ "${RPIVID_IRQ_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-irq-test"
  elif [[ "${RPIVID_B_DECODE_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-b-decode-test"
  elif [[ "${RPIVID_P_DECODE_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-p-decode-test"
  elif [[ "${RPIVID_TILE_DECODE_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-tile-decode-test"
  elif [[ "${RPIVID_DEPENDENT_DECODE_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-dependent-decode-test"
  elif [[ "${RPIVID_DECODE_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-decode-test"
  elif [[ "${RPIVID_COMMAND_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-command-test"
  elif [[ "${RPIVID_SESSION_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-session-test"
  elif [[ "${RPIVID_DEV}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rpivid-dev"
  else
    BUILD_DIR="${BUILD_DIR}-rpivid-test"
  fi
  CONFIG_LINES+=("CONFIG_BCM2711_RPIVID=y"
                 "CONFIG_RASPI4B_RPIVID_RESOURCES=y"
                 "CONFIG_RASPI4B_RPIVID=y"
                 "CONFIG_RASPI4B_RPIVID_SELFTEST=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_RASPI4B_PM=y"
                 "CONFIG_BCM2835_PM_WDT=y"
                 "CONFIG_BCM2835_PM_WDT_DEV=y"
                 "CONFIG_BCM2835_PM_WDT_GUARD=y"
                 "CONFIG_RASPI_FIRMWARE_POWER=y")
  if [[ "${RPIVID_DEV}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_BCM2711_RPIVID_DEV=y"
                   "CONFIG_RASPI4B_RPIVID_DEV=y")
  elif [[ "${RPIVID_DECODE_TEST}" -eq 1 || "${RPIVID_DEPENDENT_DECODE_TEST}" -eq 1 || "${RPIVID_TILE_DECODE_TEST}" -eq 1 || "${RPIVID_P_DECODE_TEST}" -eq 1 || "${RPIVID_B_DECODE_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_BCM2711_RPIVID_DEVICE=y"
                   "CONFIG_RASPI4B_RPIVID_DEVICE=y"
                   "CONFIG_BCM2711_RPIVID_IRQ=y"
                   "CONFIG_RASPI4B_RPIVID_IRQ=y"
                   "CONFIG_BCM2711_RPIVID_COMMAND=y"
                   "CONFIG_BCM2711_RPIVID_PHASE1=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_PROB=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_BITSTREAM=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_SPS=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_PPS=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_SLICE=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_IDR_JOB=y"
                   "CONFIG_BCM2711_RPIVID_PHASE2=y"
                   "CONFIG_BCM2711_RPIVID_BUFFERS=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y"
                   "CONFIG_RASPI4B_RPIVID_COMMAND=y"
                   "CONFIG_RASPI4B_RPIVID_PHASE1=y"
                   "CONFIG_RASPI4B_RPIVID_PHASE2=y"
                   "CONFIG_RASPI4B_RPIVID_BUFFERS=y")
    if [[ "${RPIVID_B_DECODE_TEST}" -eq 1 ]]; then
      CONFIG_LINES+=("CONFIG_RASPI4B_RPIVID_B_DECODE_SELFTEST=y")
    elif [[ "${RPIVID_P_DECODE_TEST}" -eq 1 ]]; then
      CONFIG_LINES+=("CONFIG_RASPI4B_RPIVID_P_DECODE_SELFTEST=y")
    elif [[ "${RPIVID_TILE_DECODE_TEST}" -eq 1 ]]; then
      CONFIG_LINES+=("CONFIG_RASPI4B_RPIVID_TILE_DECODE_SELFTEST=y")
    elif [[ "${RPIVID_DEPENDENT_DECODE_TEST}" -eq 1 ]]; then
      CONFIG_LINES+=("CONFIG_RASPI4B_RPIVID_DEPENDENT_DECODE_SELFTEST=y")
    else
      CONFIG_LINES+=("CONFIG_RASPI4B_RPIVID_DECODE_SELFTEST=y")
    fi
  elif [[ "${RPIVID_IRQ_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_BCM2711_RPIVID_DEVICE=y"
                   "CONFIG_RASPI4B_RPIVID_DEVICE=y"
                   "CONFIG_BCM2711_RPIVID_IRQ=y"
                   "CONFIG_RASPI4B_RPIVID_IRQ=y"
                   "CONFIG_RASPI4B_RPIVID_IRQ_SELFTEST=y")
  elif [[ "${RPIVID_COMMAND_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_BCM2711_RPIVID_COMMAND=y"
                   "CONFIG_BCM2711_RPIVID_PHASE1=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_PROB=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_BITSTREAM=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_SPS=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_PPS=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_SLICE=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_IDR_JOB=y"
                   "CONFIG_BCM2711_RPIVID_PHASE2=y"
                   "CONFIG_BCM2711_RPIVID_BUFFERS=y"
                   "CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y"
                   "CONFIG_RASPI4B_RPIVID_COMMAND=y"
                   "CONFIG_RASPI4B_RPIVID_PHASE1=y"
                   "CONFIG_RASPI4B_RPIVID_PHASE2=y"
                   "CONFIG_RASPI4B_RPIVID_BUFFERS=y"
                   "CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST=y")
  elif [[ "${RPIVID_SESSION_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_BCM2711_RPIVID_DEVICE=y"
                   "CONFIG_RASPI4B_RPIVID_DEVICE=y"
                   "CONFIG_RASPI4B_RPIVID_DEVICE_SELFTEST=y")
  fi
fi
if [[ "${I2C_BOOT}" -eq 1 ]]; then
  if [[ "${I2C_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-i2c-cli"
  else
    BUILD_DIR="${BUILD_DIR}-i2c-boot"
  fi
  CONFIG_LINES+=("CONFIG_I2C_DRIVER=y"
                 "CONFIG_BCM2711_BSC=y"
                 "CONFIG_BCM2711_BSC_MASTER=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_I2C_RESOURCES=y"
                 "CONFIG_RASPI4B_I2C_BUS=y"
                 "CONFIG_RASPI4B_I2C_BOARD=y"
                 "CONFIG_RASPI4B_I2C_NODE=y"
                 "CONFIG_RASPI4B_I2C_BOOT=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
  if [[ "${I2C_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_I2C_CLI=y")
  fi
fi
if [[ "${SPI_BOOT}" -eq 1 ]]; then
  if [[ "${SPI_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-spi-cli"
  else
    BUILD_DIR="${BUILD_DIR}-spi-boot"
  fi
  CONFIG_LINES+=("CONFIG_SPI_DRIVER=y"
                 "CONFIG_SPI_EXCHANGE=y"
                 "CONFIG_BCM2711_SPI=y"
                 "CONFIG_BCM2711_SPI_MASTER=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_SPI_RESOURCES=y"
                 "CONFIG_RASPI4B_SPI_BUS=y"
                 "CONFIG_RASPI4B_SPI_BOARD=y"
                 "CONFIG_RASPI4B_SPI_NODE=y"
                 "CONFIG_RASPI4B_SPI_BOOT=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
  if [[ "${SPI_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_SPI_CLI=y")
  fi
fi
if [[ "${I2S_BOOT}" -eq 1 || "${I2S_CLI}" -eq 1 ]]; then
  if [[ "${I2S_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-i2s-cli"
  else
    BUILD_DIR="${BUILD_DIR}-i2s-boot"
  fi
  CONFIG_LINES+=("CONFIG_BCM2835_I2S=y"
                 "CONFIG_BCM2835_I2S_DEV=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_I2S_RESOURCES=y"
                 "CONFIG_RASPI4B_I2S_BUS=y"
                 "CONFIG_RASPI4B_I2S_CLOCK_ADAPTER=y"
                 "CONFIG_RASPI4B_I2S_DEVICE=y"
                 "CONFIG_RASPI4B_I2S_AUDIO_DEV=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
  if [[ "${I2S_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_I2S_CLI=y")
  else
    CONFIG_LINES+=("CONFIG_RASPI4B_I2S_AUDIO_BOOT=y")
  fi
fi
if [[ "${CAMERA_BOOT}" -eq 1 || "${CAMERA_CLI}" -eq 1 ]]; then
  if [[ "${CAMERA_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-camera-cli"
  else
    BUILD_DIR="${BUILD_DIR}-camera-boot"
  fi
  CONFIG_LINES+=("CONFIG_I2C_DRIVER=y"
                 "CONFIG_BCM2711_BSC=y"
                 "CONFIG_BCM2711_BSC_MASTER=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_I2C_RESOURCES=y"
                 "CONFIG_RASPI4B_I2C_BUS=y"
                 "CONFIG_RASPI4B_I2C_BOARD=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_RASPI4B_PM=y"
                 "CONFIG_BCM2835_PM_WDT=y"
                 "CONFIG_BCM2835_PM_WDT_DEV=y"
                 "CONFIG_BCM2835_PM_WDT_GUARD=y"
                 "CONFIG_RASPI_FIRMWARE_POWER=y"
                 "CONFIG_RASPI4B_CSI_DSI_RESOURCES=y"
                 "CONFIG_BCM2835_CAMERA_SENSOR=y"
                 "CONFIG_RASPI4B_CAMERA_SENSOR_RESOURCES=y"
                 "CONFIG_RASPI4B_CAMERA_PROBE=y"
                 "CONFIG_RASPI4B_CAMERA_CAPTURE=y"
                 "CONFIG_BCM2835_UNICAM=y"
                 "CONFIG_BCM2835_UNICAM_DEVICE=y"
                 "CONFIG_RASPI4B_UNICAM_NATIVE=y"
                 "CONFIG_RASPI4B_UNICAM=y"
                 "CONFIG_BCM2835_UNICAM_IRQ=y"
                 "CONFIG_RASPI4B_UNICAM_IRQ=y"
                 "CONFIG_BCM2835_UNICAM_STREAM=y"
                 "CONFIG_BCM2835_CAMERA_BUFFER_POOL=y"
                 "CONFIG_BCM2835_CAMERA_CAPTURE_DEV=y"
                 "CONFIG_RASPI4B_CAMERA_CAPTURE_DEV=y"
                 "CONFIG_RASPI4B_CAMERA_CAPTURE_SERVICE=y"
                 "CONFIG_SCHED_WORKQUEUE=y")
  if [[ "${CAMERA_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_CAMERA_CAPTURE_CLI=y")
  else
    CONFIG_LINES+=("CONFIG_RASPI4B_CAMERA_CAPTURE_BOOT=y")
  fi
fi
if [[ "${I2S_TONE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-i2s-tone"
  CONFIG_LINES+=("CONFIG_BCM2835_I2S=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_I2S_RESOURCES=y"
                 "CONFIG_RASPI4B_I2S_BUS=y"
                 "CONFIG_RASPI4B_I2S_CLOCK_ADAPTER=y"
                 "CONFIG_RASPI4B_I2S_DEVICE=y"
                 "CONFIG_RASPI4B_I2S_TONE=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
fi
if [[ "${RNG_BOOT}" -eq 1 ]]; then
  if [[ "${RNG_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-rng-cli"
  else
    BUILD_DIR="${BUILD_DIR}-rng-boot"
  fi
  CONFIG_LINES+=("CONFIG_CHACHA20_RNG=y"
                 "CONFIG_BCM_RNG200=y"
                 "CONFIG_RASPI4B_RNG200=y"
                 "CONFIG_RASPI4B_RNG200_SESSION=y"
                 "CONFIG_RASPI4B_RNG200_RANDOM=y"
                 "CONFIG_RASPI4B_RNG200_RANDOM_BOOT=y")
  if [[ "${RNG_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_RNG200_CLI=y")
  fi
fi
if [[ "${THERMAL_CLI}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-thermal-cli"
  CONFIG_LINES+=("CONFIG_BCM2711_THERMAL=y"
                 "CONFIG_BCM2711_THERMAL_MONITOR=y"
                 "CONFIG_RASPI4B_THERMAL=y"
                 "CONFIG_RASPI4B_THERMAL_WORKER=y"
                 "CONFIG_RASPI4B_THERMAL_GUARD=y"
                 "CONFIG_RASPI4B_THERMAL_CLI=y"
                 "CONFIG_SCHED_WORKQUEUE=y")
fi
if [[ "${THERMAL_BOOT}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-thermal-boot"
  CONFIG_LINES+=("CONFIG_BCM2711_THERMAL=y"
                 "CONFIG_BCM2711_THERMAL_MONITOR=y"
                 "CONFIG_RASPI4B_THERMAL=y"
                 "CONFIG_RASPI4B_THERMAL_WORKER=y"
                 "CONFIG_RASPI4B_THERMAL_GUARD=y"
                 "CONFIG_RASPI4B_CPU_FREQUENCY=y"
                 "CONFIG_RASPI4B_THERMAL_FREQUENCY=y"
                 "CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT=y"
                 "CONFIG_SCHED_WORKQUEUE=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
fi
if [[ "${UART_MANAGER_BOOT}" -eq 1 ]]; then
  if [[ "${UART_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-uart-cli"
  else
    BUILD_DIR="${BUILD_DIR}-uart-manager-boot"
  fi
  CONFIG_LINES+=("CONFIG_PL011_UART=y"
                 "CONFIG_PL011_RX=y"
                 "CONFIG_PL011_UART_DEV=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_UART_RESOURCES=y"
                 "CONFIG_RASPI4B_UART_BUS=y"
                 "CONFIG_RASPI4B_UART_CLOCK=y"
                 "CONFIG_RASPI4B_UART_BOARD=y"
                 "CONFIG_RASPI4B_UART_IRQ=y"
                 "CONFIG_RASPI4B_UART_RX_IRQ=y"
                 "CONFIG_RASPI4B_UART_MANAGER=y"
                 "CONFIG_RASPI4B_UART_MANAGER_BOOT=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
  if [[ "${UART_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_UART_CLI=y")
  fi
fi
if [[ "${PWM_CLI}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-pwm-cli"
  CONFIG_LINES+=("CONFIG_BCM2711_PWM=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_PWM_RESOURCES=y"
                 "CONFIG_RASPI4B_PWM_BUS=y"
                 "CONFIG_RASPI4B_PWM_CLOCK=y"
                 "CONFIG_RASPI4B_PWM_DEVICE=y"
                 "CONFIG_RASPI4B_PWM_BOARD=y"
                 "CONFIG_RASPI4B_PWM_SESSION=y"
                 "CONFIG_RASPI4B_PWM_CLI=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y")
fi
if [[ "${EDID_CLI}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-edid-cli"
  CONFIG_LINES+=("CONFIG_RASPBERRYPI_EDID=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_RASPI4B_EDID=y"
                 "CONFIG_RASPI4B_EDID_CLI=y")
fi
if [[ "${FRAMEBUFFER_DEV}" -eq 1 ]]; then
  if [[ "${FRAMEBUFFER_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-framebuffer-cli"
  else
    BUILD_DIR="${BUILD_DIR}-framebuffer-dev"
  fi
  CONFIG_LINES+=("CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FRAMEBUFFER=y"
                 "CONFIG_BCM2835_FRAMEBUFFER_SURFACE=y"
                 "CONFIG_BCM2835_FRAMEBUFFER_DEV=y"
                 "CONFIG_RASPI4B_FRAMEBUFFER_BUS=y"
                 "CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM=y"
                 "CONFIG_RASPI4B_FRAMEBUFFER_EARLY=y"
                 "CONFIG_RASPI4B_FRAMEBUFFER_DEV=y")
  if [[ "${FRAMEBUFFER_CLI}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_FRAMEBUFFER_CLI=y")
  fi
fi
if [[ "${GPIO_CLI}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-gpio-cli"
  CONFIG_LINES+=("CONFIG_DEV_GPIO=y"
                 "CONFIG_DEV_GPIO_NSIGNALS=4"
                 "CONFIG_BCM2711_GPIO=y"
                 "CONFIG_BCM2711_PINCTRL=y"
                 "CONFIG_BCM2711_GPIO_IRQ=y"
                 "CONFIG_RASPI4B_PINCTRL=y"
                 "CONFIG_RASPI4B_GPIO_IRQ_RESOURCES=y"
                 "CONFIG_RASPI4B_GPIO_IRQ=y"
                 "CONFIG_RASPI4B_GPIO_NODE=y"
                 "CONFIG_RASPI4B_GPIO_NODE_IRQ=y"
                 "CONFIG_RASPI4B_GPIO_CLI=y")
fi
if [[ "${LED_CLI}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-led-cli"
  CONFIG_LINES+=("CONFIG_RASPI4B_FIRMWARE=y"
                 "CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_GPIO_LED=y"
                 "CONFIG_REGULATOR_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_RASPI4B_LED_CONTROL=y"
                 "CONFIG_RASPI4B_LED_CLI=y")
fi
if [[ "${OTP_CLI}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-otp-cli"
  CONFIG_LINES+=("CONFIG_BCM2835_MAILBOX=y"
                 "CONFIG_RPI_OTP=y"
                 "CONFIG_RASPI4B_OTP_RESOURCES=y"
                 "CONFIG_RASPI4B_OTP=y"
                 "CONFIG_RASPI4B_OTP_CLI=y")
fi
if [[ "${WATCHDOG_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-watchdog"
  CONFIG_LINES+=("CONFIG_RASPI4B_WATCHDOG_SELFTEST=y")
fi
if [[ "${WATCHDOG_RESET_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-reset"
  CONFIG_LINES+=("CONFIG_RASPI4B_WATCHDOG_RESET_SELFTEST=y")
fi
if [[ "${WATCHDOG_CLI}" -eq 1 ]]; then
  if [[ "${BUILD_DIR}" == *-pm ]]; then
    BUILD_DIR="${BUILD_DIR%pm}watchdog-cli"
  else
    BUILD_DIR="${BUILD_DIR}-watchdog-cli"
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_WATCHDOG_CLI=y")
fi
if [[ "${SDIO_TEST}" -eq 1 ]]; then
  if [[ "${WIFI_RUNTIME_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-runtime-test"
  elif [[ "${WIFI_SCAN_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-scan-test"
  elif [[ "${WIFI_CAPS_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-caps-test"
  elif [[ "${WIFI_CLM_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-clm-test"
  elif [[ "${WIFI_CONTROL_IRQ_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-control-irq-test"
  elif [[ "${WIFI_CONTROL_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-control-test"
  elif [[ "${WIFI_FW_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-firmware-test"
  elif [[ "${WIFI_BUS_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-wifi-bus-test"
  elif [[ "${SDIO_IRQ_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-sdio-irq-test"
  elif [[ "${SDIO_DATA_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-sdio-data-test"
  elif [[ "${SDIO_CMD53_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-sdio-cmd53-test"
  else
    BUILD_DIR="${BUILD_DIR}-sdio-test"
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_SDIO=y"
                 "CONFIG_RASPI4B_SDIO_SELFTEST=y"
                 "CONFIG_BCM2835_FIRMWARE_GPIO=y"
                 "CONFIG_FIRMWARE_CLOCK=y"
                 "CONFIG_FIRMWARE_RESET=y"
                 "CONFIG_BCM2711_CPRMAN=y"
                 "CONFIG_SDHCI_SDIO=y")
  if [[ "${PM}" -ne 1 ]]; then
    CONFIG_LINES+=("CONFIG_BCM2835_MAILBOX=y")
  fi
  if [[ "${SDIO_CMD53_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_SDIO_CMD53_SELFTEST=y")
  fi
  if [[ "${SDIO_DATA_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_SDIO_DATA_SELFTEST=y")
  fi
  if [[ "${SDIO_IRQ_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_SDIO_IRQ_SELFTEST=y")
  fi
  if [[ "${WIFI_BUS_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_BUS_SELFTEST=y"
                   "CONFIG_BCMF_SDIO_BUS=y")
  fi
  if [[ "${WIFI_FW_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST=y"
                   "CONFIG_BCMF43455_FIRMWARE=y")
  fi
  if [[ "${WIFI_CONTROL_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST=y"
                   "CONFIG_BCMF_SDPCM=y")
  fi
  if [[ "${WIFI_CONTROL_IRQ_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST=y")
  fi
  if [[ "${WIFI_CLM_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_CLM_SELFTEST=y")
  fi
  if [[ "${WIFI_CAPS_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_CAPS_SELFTEST=y")
  fi
  if [[ "${WIFI_SCAN_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_SCAN_SELFTEST=y")
  fi
  if [[ "${WIFI_RUNTIME_TEST}" -eq 1 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_WIFI_RUNTIME=y"
                   "CONFIG_RASPI4B_WIFI_NETDEV=y"
                   "CONFIG_RASPI4B_WIFI_RUNTIME_SELFTEST=y"
                   "CONFIG_BCMF_NETDEV=y"
                   "CONFIG_DRIVERS_IEEE80211=y"
                   "CONFIG_NET_ARP=y"
                   "CONFIG_NET_ETH_PKTSIZE=1514"
                   "CONFIG_NET_IPV4_CHECKSUMS=y"
                   "CONFIG_NET_UDP_CHECKSUMS=y"
                   "CONFIG_NET_ARP_SEND=y"
                   "CONFIG_NET_ARPTAB_SIZE=16"
                   "CONFIG_NET_ARP_MAXAGE=120"
                   "CONFIG_ARP_SEND_MAXTRIES=5"
                   "CONFIG_ARP_SEND_DELAYMSEC=20"
                   "CONFIG_NET_SOCKOPTS=y"
                   "CONFIG_NET_MAX_RECV_BUFSIZE=8192"
                   "CONFIG_SCHED_WORKQUEUE=y"
                   "CONFIG_SCHED_HPNTHREADS=1"
                   "CONFIG_SCHED_HPWORKSTACKSIZE=16384")
  fi
fi
if [[ "${NET_TEST}" -eq 1 || "${WIFI_RUNTIME_TEST}" -eq 1 ]]; then
  if [[ "${NET_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-net-test"
    CONFIG_LINES+=("CONFIG_RASPI4B_NET_SELFTEST=y")
  fi
  CONFIG_LINES+=("CONFIG_NET=y"
                 "CONFIG_NETDEV_LATEINIT=y"
                 "CONFIG_NET_ETHERNET=y"
                 "CONFIG_NET_LL_GUARDSIZE=14"
                 "CONFIG_NET_IPv4=y"
                 "CONFIG_NET_UDP=y"
                 "CONFIG_NET_RECV_BUFSIZE=$((GENET_NET_TEST == 1 || WIFI_RUNTIME_TEST == 1 ? 8192 : 0))"
                 "CONFIG_NET_UDP_NPOLLWAITERS=1"
                 "CONFIG_NET_UDP_PREALLOC_CONNS=8"
                 "CONFIG_NET_UDP_ALLOC_CONNS=0"
                 "CONFIG_NET_DEFAULT_MIN_PORT=4096"
                 "CONFIG_NET_DEFAULT_MAX_PORT=32000"
                 "CONFIG_MM_IOB=y"
                 "CONFIG_IOB_NBUFFERS=$((GENET_NET_TEST == 1 || WIFI_RUNTIME_TEST == 1 ? 64 : 8))"
                 "CONFIG_IOB_BUFSIZE=196"
                 "CONFIG_IOB_NCHAINS=0"
                 "CONFIG_NET_PREALLOC_DEVIF_CALLBACKS=16"
                 "CONFIG_NET_ALLOC_DEVIF_CALLBACKS=0")
fi
if [[ "${LOOPBACK_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-loopback"
  CONFIG_LINES+=("CONFIG_RASPI4B_LOOPBACK_SELFTEST=y"
                 "CONFIG_NET_LOOPBACK=y"
                 "CONFIG_NET_LOOPBACK_PKTSIZE=1514"
                 "CONFIG_NET_SOCKOPTS=y"
                 "CONFIG_SCHED_WORKQUEUE=y"
                 "CONFIG_SCHED_HPNTHREADS=1"
                 "CONFIG_SCHED_HPWORKSTACKSIZE=8192")
fi
if [[ "${GENET_NET_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-genet"
  CONFIG_LINES+=("CONFIG_RASPI4B_GENET_NET_SELFTEST=y"
                 "CONFIG_BCMGENET_NETDEV=y"
                 "CONFIG_BCMGENET_DMA=y"
                 "CONFIG_BCMGENET_MAC=y"
                 "CONFIG_NET_ETH_PKTSIZE=1514"
                 "CONFIG_NET_IPV4_CHECKSUMS=y"
                 "CONFIG_NET_UDP_CHECKSUMS=y"
                 "CONFIG_NET_STATISTICS=y"
                 "CONFIG_NET_ARP=y"
                 "CONFIG_NET_ARP_SEND=y"
                 "CONFIG_NET_ARPTAB_SIZE=16"
                 "CONFIG_NET_ARP_MAXAGE=120"
                 "CONFIG_ARP_SEND_MAXTRIES=5"
                 "CONFIG_ARP_SEND_DELAYMSEC=20"
                 "CONFIG_NET_SOCKOPTS=y"
                 "CONFIG_NET_MAX_RECV_BUFSIZE=8192"
                 "CONFIG_SCHED_WORKQUEUE=y"
                 "CONFIG_SCHED_HPNTHREADS=1"
                 "CONFIG_SCHED_HPWORKSTACKSIZE=16384")
  if [[ "${GENET_NET_100M_TEST}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-100m"
    CONFIG_LINES+=("CONFIG_RASPI4B_GENET_NET_100M_SELFTEST=y")
  fi
fi
if [[ "${SD_READONLY}" -eq 1 ]]; then
  if [[ "${SD_CLI}" -eq 1 ]]; then
    BUILD_DIR="${BUILD_DIR}-sd-cli"
  else
    BUILD_DIR="${BUILD_DIR}-sd-readonly"
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_SD_READONLY=y")
fi
if [[ "${SD_CLI}" -eq 1 ]]; then
  CONFIG_LINES+=("CONFIG_RASPI4B_SD_CLI=y")
fi
if [[ "${SD_WRITE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sd-write"
  if [[ "${SD_READONLY}" -eq 0 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_SD_READONLY=y")
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_SD_WRITE=y")
fi
if [[ "${SD_FAT}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-fat"
  CONFIG_LINES+=("CONFIG_FS_FAT=y" "CONFIG_RASPI4B_SD_FAT=y")
fi
if [[ "${SD_WRITE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_SD_WRITE_SELFTEST=y")
fi
if [[ "${SD_DMA_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sd-dma-test"
  CONFIG_LINES+=("CONFIG_RASPI4B_SD_DMA=y"
                 "CONFIG_RASPI4B_SD_DMA_SELFTEST=y")
fi
if [[ "${SD_READ_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sd-read-test"
  if [[ "${SD_READONLY}" -eq 0 ]]; then
    CONFIG_LINES+=("CONFIG_RASPI4B_SD_READONLY=y")
  fi
  CONFIG_LINES+=("CONFIG_RASPI4B_SD_READ_SELFTEST=y")
fi

CMAKE_PROFILE=(-DCMAKE_BUILD_TYPE= -DSINXOS_DEBUG_LIBS=ON)
if [[ "${RELEASE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-release"
  CMAKE_PROFILE=(-DCMAKE_BUILD_TYPE=MinSizeRel -DSINXOS_DEBUG_LIBS=OFF)
fi
TICK_PATH=batched
if [[ "${LEGACY_TICKS}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-legacy-ticks"
  TICK_PATH=legacy
fi
IRQ_PATH=legacy
if [[ "${SINXOS_IRQ}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sinxos-irq"
  IRQ_PATH=sinxos
fi
DISPATCH_PATH=legacy
if [[ "${SINXOS_DISPATCH}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sinxos-dispatch"
  DISPATCH_PATH=sinxos
fi
if [[ "${EVIDENCE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-evidence"
fi

mkdir -p "${ROOT_DIR}/_build/.locks"
exec 9>"${ROOT_DIR}/_build/.locks/$(basename "${BUILD_DIR}").lock"
if ! flock -n 9; then
  printf 'Another build is using %s\n' "${BUILD_DIR}" >&2
  exit 1
fi

if [[ "${CLEAN}" -eq 1 ]]; then
  cmake -E rm -rf "${BUILD_DIR}"
fi
mkdir -p "${BUILD_DIR}"
WIFI_CMAKE_ARGS=()
BT_CMAKE_ARGS=()
if [[ "${WIFI_FW_TEST}" -eq 1 ]]; then
  python3 "${ROOT_DIR}/scripts/prepare_bcm43455_resources.py" \
    --firmware "${WIFI_FW_PATH}" --nvram "${WIFI_NVRAM_PATH}" \
    --clm "${WIFI_CLM_PATH}" --license "${WIFI_LICENSE_PATH}" \
    --output "${BUILD_DIR}/wifi-resources"
  WIFI_CMAKE_ARGS+=("-DSINXOS_WIFI_RESOURCE_SOURCE=${BUILD_DIR}/wifi-resources/resources.c")
fi
if [[ "${BT_FW_TEST}" -eq 1 || "${BT_CLI}" -eq 1 ]]; then
  python3 "${ROOT_DIR}/scripts/prepare_bcm_hcd_resources.py" \
    --hcd "${BT_HCD_PATH}" --license "${BT_LICENSE_PATH}" \
    --output "${BUILD_DIR}/bt-firmware-resources"
  BT_CMAKE_ARGS+=("-DSINXOS_BT_FIRMWARE_RESOURCE_SOURCE=${BUILD_DIR}/bt-firmware-resources/resources.c")
fi
CONFIG_FILE="${BUILD_DIR}/sinxos.config"
CONFIG_TMP="$(mktemp "${BUILD_DIR}/.sinxos.config.XXXXXX")"
trap 'rm -f -- "${CONFIG_TMP}"' EXIT
if [[ "${UART_TEST}" -eq 1 ]]; then
  sed '/^CONFIG_SCHED_CPULOAD_NONE=y$/d' "${CONFIG_SOURCE}" >"${CONFIG_TMP}"
else
  cp "${CONFIG_SOURCE}" "${CONFIG_TMP}"
fi
if [[ "${#CONFIG_LINES[@]}" -gt 0 ]]; then
  printf '\n%s\n' "${CONFIG_LINES[@]}" >>"${CONFIG_TMP}"
fi
mv -f -- "${CONFIG_TMP}" "${CONFIG_FILE}"

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${CONFIG_FILE}" \
  -DSINXOS_PERIODIC_TICKS="${TICK_PATH}" \
  -DSINXOS_IRQ_STATE="${IRQ_PATH}" \
  -DSINXOS_IRQ_DISPATCH="${DISPATCH_PATH}" \
  -DSINXOS_LINK_EVIDENCE="${EVIDENCE}" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS="${EVIDENCE}" \
  "${CMAKE_PROFILE[@]}" "${WIFI_CMAKE_ARGS[@]}" "${BT_CMAKE_ARGS[@]}"
cmake --build "${BUILD_DIR}" --target sinxos-init
aarch64-none-elf-objcopy -O binary \
  "${BUILD_DIR}/sinxos-init" "${BUILD_DIR}/sinxos-rpi4b.img"

# Reject oversized stack frames before an image can be loaded on hardware.
# A 16 KiB frame in the RPiVid command selftest overflowed the 8 KiB init
# task stack on Pi 4B; see tests/test_arm64_stack_frame.sh. Skip only when a
# mock toolchain produced no ELF (the build-config isolation harness).
if [[ -f "${BUILD_DIR}/sinxos-init" ]]; then
  bash "${ROOT_DIR}/tests/test_arm64_stack_frame.sh" "${BUILD_DIR}" >/dev/null
fi

printf '\nBuild complete: %s/sinxos-init\n' "${BUILD_DIR}"
printf 'Raspberry Pi boot image: %s/sinxos-rpi4b.img\n' "${BUILD_DIR}"
printf 'Periodic tick path: %s\n' "${TICK_PATH}"
printf 'Local IRQ state path: %s\n' "${IRQ_PATH}"
printf 'IRQ dispatch path: %s\n' "${DISPATCH_PATH}"
if [[ "${EVIDENCE}" -eq 1 ]]; then
  printf 'Build evidence: %s/compile_commands.json and %s/sinxos-init.map\n' \
    "${BUILD_DIR}" "${BUILD_DIR}"
fi
if [[ "${RELEASE}" -eq 1 ]]; then
  printf 'Size-optimized build: MinSizeRel (-Os), debug stepping is limited.\n'
fi
if [[ "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'QEMU-only image: do not use this build on real hardware.\n'
  printf 'Run ./scripts/run_rpi4b_cli.sh --kernel %q to boot it in QEMU.\n' \
    "${BUILD_DIR}/sinxos-init"
fi
if [[ "${TIMER_TEST}" -eq 1 ]]; then
  printf 'Timer self-test image: not intended for normal boot.\n'
fi
if [[ "${SMP_TEST}" -eq 1 ]]; then
  printf 'SMP self-test image: not intended for normal boot.\n'
fi
if [[ "${PMU_TEST}" -eq 1 ]]; then
  printf 'PMU self-test image: not intended for normal boot.\n'
fi
if [[ "${GPIO_TEST}" -eq 1 ]]; then
  printf 'GPIO self-test image: not intended for normal boot.\n'
fi
if [[ "${PINCTRL_TEST}" -eq 1 ]]; then
  printf 'Pinctrl diagnostic image: reads GPIO2-27 mux/pull only; no pin claims or writes.\n'
fi
if [[ "${STORAGE_TEST}" -eq 1 ]]; then
  printf 'eMMC2 self-test image: not intended for normal boot.\n'
fi
if [[ "${GENET_NET_TEST}" -eq 1 ]]; then
  printf 'GENET network self-test: physical UDP traffic to 192.168.1.2:55557; run the echo peer.\n'
elif [[ "${LOOPBACK_TEST}" -eq 1 ]]; then
  printf 'Network self-test: software loopback only; physical networking is disabled.\n'
elif [[ "${NET_TEST}" -eq 1 ]]; then
  printf 'Network self-test: no network device or packet traffic is enabled.\n'
fi
if [[ "${SD_READ_TEST}" -eq 1 ]]; then
  printf 'SD read-only self-test image: not intended for normal boot.\n'
fi
if [[ "${SD_DMA_TEST}" -eq 1 ]]; then
  printf 'eMMC2 SD DMA self-test image: not intended for normal boot.\n'
fi
if [[ "${SDIO_TEST}" -eq 1 ]]; then
  printf 'SDIO probe self-test image: not intended for normal boot.\n'
fi
if [[ "${SD_READONLY}" -eq 1 && "${SD_WRITE}" -eq 0 ]]; then
  printf 'Experimental read-only SD block device enabled.\n'
fi
if [[ "${SD_WRITE}" -eq 1 && "${SD_FAT}" -eq 0 ]]; then
  printf 'WARNING: SD writes enabled; use only a dedicated test card.\n'
fi
if [[ "${SD_FAT}" -eq 1 ]]; then
  printf 'Experimental FAT root: writes restricted to validated SINXOSDATA partition 2.\n'
fi
