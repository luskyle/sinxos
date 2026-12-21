if(CONFIG_BCM2835_MAILBOX OR CONFIG_BCM2835_FIRMWARE_GPIO OR
   CONFIG_GPIO_LED OR CONFIG_REGULATOR_GPIO OR CONFIG_FIRMWARE_CLOCK OR
   CONFIG_FIRMWARE_RESET OR CONFIG_BCM2711_CPRMAN OR CONFIG_BCM2835_AUX_UART OR CONFIG_BCM2835_AUX_GATE OR CONFIG_HCI_H4 OR CONFIG_HCI_FLOW_CONTROL OR CONFIG_HCI_EVENTS OR CONFIG_HCI_LE_SCANNER OR CONFIG_HCI_LE_INITIATOR OR CONFIG_HCI_LE_CONNECTIONS OR CONFIG_HCI_ACL_TX OR CONFIG_HCI_TRANSPORT OR CONFIG_HCI_ACL_REASSEMBLY OR CONFIG_L2CAP_BASIC OR CONFIG_ATT_BASIC OR CONFIG_GATT_CLIENT OR CONFIG_GATT_WORKER OR CONFIG_HCI_LE_GATT_SESSION OR CONFIG_HCI_SMP_CRYPTO OR CONFIG_HCI_SMP_ECC OR CONFIG_HCI_SMP_BASIC OR CONFIG_HCI_CONTROLLER OR CONFIG_HCI_BCM_PATCH OR CONFIG_HCI_BCM_BRINGUP OR CONFIG_BCMGENET_MDIO OR
   CONFIG_BCMGENET_MAC OR CONFIG_BCMGENET_DMA OR CONFIG_BCMGENET_NETDEV OR CONFIG_MII_PHY_LINK OR
   CONFIG_NET_LOOPBACK OR CONFIG_BCMF_NETDEV OR CONFIG_BCM_RNG200 OR CONFIG_BCM2711_THERMAL OR
   CONFIG_BCM2835_DMA OR CONFIG_BCM2835_PM_WDT OR CONFIG_RASPI_FIRMWARE_POWER OR
   CONFIG_BCM2835_PM_WDT_DEV OR CONFIG_SDHCI_SDIO OR CONFIG_BCMF_SDIO_BUS OR CONFIG_PCIE_BRCMSTB OR
   CONFIG_XHCI OR CONFIG_USB_HUB OR CONFIG_PL011_RX OR CONFIG_BCM2711_BSC OR
   CONFIG_BCM2711_BSC_MASTER OR CONFIG_BCM2711_SPI OR CONFIG_BCM2711_SPI_MASTER OR
   CONFIG_BCM2711_AUX_SPI OR CONFIG_BCM2711_PWM OR CONFIG_BCM2835_I2S OR
   CONFIG_BCM2835_I2S_DEV OR
   CONFIG_INPUT_EVENT_DEV OR
   CONFIG_BCM2835_FRAMEBUFFER_DEV OR
   CONFIG_ARCH_BOARD_QEMU_RASPI4B)
  sinxos_add_library(drivers)
endif()

if(CONFIG_BCM2711_AUX_SPI)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2711_AUX_SPI requires single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE spi/bcm2711_aux_spi.c)
endif()

if(CONFIG_BCM2711_PWM)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2711_PWM requires single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE pwm/bcm2711_pwm.c)
endif()

if(CONFIG_BCM2835_I2S)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2835_I2S requires single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE i2s/bcm2835_i2s.c)
endif()
if(CONFIG_BCM2835_I2S_DEV)
  if(NOT CONFIG_BCM2835_I2S OR CONFIG_DISABLE_PSEUDOFS_OPERATIONS)
    message(FATAL_ERROR "BCM2835_I2S_DEV requires the I2S core and pseudo filesystem")
  endif()
  target_sources(drivers PRIVATE i2s/bcm2835_i2s_dev.c)
endif()

if(CONFIG_BCM2835_FRAMEBUFFER)
  if(NOT CONFIG_BCM2835_MAILBOX OR NOT CONFIG_ARCH_DCACHE)
    message(FATAL_ERROR "BCM2835_FRAMEBUFFER requires BCM2835_MAILBOX and ARCH_DCACHE")
  endif()
  target_sources(drivers PRIVATE video/bcm2835_framebuffer.c)
endif()

if(CONFIG_BCM2835_FRAMEBUFFER_SURFACE)
  if(NOT CONFIG_BCM2835_FRAMEBUFFER)
    message(FATAL_ERROR "BCM2835_FRAMEBUFFER_SURFACE requires BCM2835_FRAMEBUFFER")
  endif()
  target_sources(drivers PRIVATE video/bcm2835_framebuffer_surface.c)
endif()

if(CONFIG_BCM2835_FRAMEBUFFER_DEV)
  if(NOT CONFIG_BCM2835_FRAMEBUFFER_SURFACE)
    message(FATAL_ERROR "BCM2835_FRAMEBUFFER_DEV requires BCM2835_FRAMEBUFFER_SURFACE")
  endif()
  target_sources(drivers PRIVATE video/bcm2835_framebuffer_dev.c)
endif()

if(CONFIG_BCM2711_SPI_MASTER)
  if(NOT CONFIG_BCM2711_SPI OR NOT CONFIG_SPI_EXCHANGE OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2711_SPI_MASTER requires BCM2711_SPI, SPI_EXCHANGE and single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE spi/bcm2711_spi_master.c)
endif()

if(CONFIG_BCM2711_SPI)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2711_SPI requires single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE spi/bcm2711_spi.c)
endif()

if(CONFIG_INPUT_EVENT_DEV)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR CONFIG_SMP OR
     CONFIG_DISABLE_PSEUDOFS_OPERATIONS)
    message(FATAL_ERROR "INPUT_EVENT_DEV requires single-core ARM64 flat build and pseudofs operations")
  endif()
  target_sources(drivers PRIVATE input/input_upper.c)
endif()

if(CONFIG_USB_HID_INPUT)
  if(NOT CONFIG_INPUT_EVENT_DEV OR NOT CONFIG_XHCI)
    message(FATAL_ERROR "USB_HID_INPUT requires INPUT_EVENT_DEV and XHCI")
  endif()
  target_sources(drivers PRIVATE input/usb_hid_input.c)
endif()

if(CONFIG_USB_HID_INPUTDEV)
  if(NOT CONFIG_USB_HID_INPUT OR NOT CONFIG_SCHED_WORKQUEUE)
    message(FATAL_ERROR "USB_HID_INPUTDEV requires USB_HID_INPUT and SCHED_WORKQUEUE")
  endif()
  target_sources(drivers PRIVATE input/usb_hid_inputdev.c)
endif()

if(CONFIG_BCM2711_BSC_MASTER)
  if(NOT CONFIG_BCM2711_BSC OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2711_BSC_MASTER requires BCM2711_BSC and single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE i2c/bcm2711_bsc_master.c)
endif()

if(CONFIG_BCM2711_BSC)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2711_BSC requires single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE i2c/bcm2711_bsc.c)
endif()

if(CONFIG_PL011_RX)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "PL011_RX currently requires ARM64")
  endif()
  target_sources(drivers PRIVATE serial/pl011_rx.c)
endif()

if(CONFIG_BCM2835_MAILBOX)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_ARCH_DCACHE)
    message(FATAL_ERROR "BCM2835_MAILBOX requires ARM64 data cache support")
  endif()
  target_sources(drivers PRIVATE mailbox/bcm2835_mailbox.c)
endif()

if(CONFIG_BCMGENET_DMA)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCMGENET_DMA currently requires ARM64")
  endif()
  target_sources(drivers PRIVATE net/bcmgenet/bcmgenet_dma.c)
endif()

if(CONFIG_BCMGENET_MAC)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCMGENET_MAC currently requires ARM64")
  endif()
  target_sources(drivers PRIVATE net/bcmgenet/bcmgenet_mac.c)
endif()

if(CONFIG_BCMGENET_NETDEV)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_NET OR NOT CONFIG_NET_ETHERNET OR
     NOT CONFIG_NET_IPv4 OR NOT CONFIG_NET_ARP OR NOT CONFIG_SCHED_WORKQUEUE OR
     NOT CONFIG_SCHED_HPWORK OR NOT CONFIG_BCMGENET_DMA OR
     NOT CONFIG_BCMGENET_MAC OR CONFIG_SMP OR CONFIG_NET_IPv6 OR
     CONFIG_NET_MCASTGROUP OR CONFIG_NET_ETH_PKTSIZE GREATER 1536)
    message(FATAL_ERROR "BCMGENET_NETDEV requires ARM64, single-core IPv4 Ethernet/ARP, HPWORK, BCMGENET_DMA and BCMGENET_MAC")
  endif()
  target_sources(drivers PRIVATE net/bcmgenet/bcmgenet_netdev.c)
endif()

if(CONFIG_ARCH_BOARD_QEMU_RASPI4B)
  target_sources(drivers PRIVATE gpio/bcm2711_gpio.c watchdog/bcm_pm_reset.c)
endif()

if(CONFIG_BCM2711_PINCTRL)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_ARCH_BOARD_QEMU_RASPI4B OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2711_PINCTRL requires single-core ARM64 Raspberry Pi 4B flat build")
  endif()
  target_sources(drivers PRIVATE pinctrl/bcm2711_pinctrl.c)
endif()

if(CONFIG_BCM_RNG200)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCM_RNG200 currently requires ARM64")
  endif()
  target_sources(drivers PRIVATE random/bcm_rng200.c random/bcm_rng200_dev.c)
endif()

if(CONFIG_BCM2711_THERMAL)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCM2711_THERMAL currently requires ARM64")
  endif()
  target_sources(drivers PRIVATE thermal/bcm2711_thermal.c
                                  thermal/bcm2711_thermal_dev.c)
endif()

if(CONFIG_BCMGENET_MDIO)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCMGENET_MDIO currently requires ARM64")
  endif()
  target_sources(drivers PRIVATE net/mdio/bcmgenet_mdio.c)
endif()

if(CONFIG_MII_PHY_LINK)
  target_sources(drivers PRIVATE net/phy/mii_link.c)
endif()

if(CONFIG_NET_LOOPBACK)
  target_sources(drivers PRIVATE net/loopback.c)
endif()

if(CONFIG_BCM2835_FIRMWARE_GPIO)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BCM2835_MAILBOX)
    message(FATAL_ERROR "BCM2835_FIRMWARE_GPIO requires ARM64 and BCM2835_MAILBOX")
  endif()
  target_sources(drivers PRIVATE gpio/bcm2835_firmware_gpio.c)
endif()

if(CONFIG_GPIO_LED)
  target_sources(drivers PRIVATE leds/gpio_led.c)
endif()

if(CONFIG_REGULATOR_GPIO)
  target_sources(drivers PRIVATE regulator/regulator_gpio.c)
endif()

if(CONFIG_FIRMWARE_CLOCK)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BCM2835_MAILBOX)
    message(FATAL_ERROR "FIRMWARE_CLOCK requires ARM64 and BCM2835_MAILBOX")
  endif()
  target_sources(drivers PRIVATE clock/firmware_clock.c)
endif()

if(CONFIG_FIRMWARE_RESET)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BCM2835_MAILBOX)
    message(FATAL_ERROR "FIRMWARE_RESET requires ARM64 and BCM2835_MAILBOX")
  endif()
  target_sources(drivers PRIVATE reset/firmware_reset.c)
endif()

if(CONFIG_BCM2711_CPRMAN)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCM2711_CPRMAN requires ARM64")
  endif()
  target_sources(drivers PRIVATE clock/bcm2711_cprman.c)
endif()
if(CONFIG_BCM2835_AUX_UART)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCM2835_AUX_UART requires ARM64")
  endif()
  target_sources(drivers PRIVATE serial/bcm2835_aux_uart.c)
endif()
if(CONFIG_BCM2835_AUX_GATE)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCM2835_AUX_GATE requires ARM64")
  endif()
  target_sources(drivers PRIVATE clock/bcm2835_aux_gate.c)
endif()
if(CONFIG_HCI_H4)
  target_sources(drivers PRIVATE bluetooth/hci_h4.c)
endif()
if(CONFIG_HCI_FLOW_CONTROL)
  target_sources(drivers PRIVATE bluetooth/hci_flow_control.c)
endif()
if(CONFIG_HCI_EVENTS)
  target_sources(drivers PRIVATE bluetooth/hci_events.c)
endif()
if(CONFIG_HCI_LE_SCANNER)
  target_sources(drivers PRIVATE bluetooth/hci_le_scanner.c)
endif()
if(CONFIG_HCI_LE_INITIATOR)
  target_sources(drivers PRIVATE bluetooth/hci_le_initiator.c)
endif()
if(CONFIG_HCI_LE_CONNECTIONS)
  target_sources(drivers PRIVATE bluetooth/hci_le_connections.c)
endif()
if(CONFIG_HCI_ACL_TX)
  target_sources(drivers PRIVATE bluetooth/hci_acl_tx.c)
endif()
if(CONFIG_HCI_TRANSPORT)
  target_sources(drivers PRIVATE bluetooth/hci_transport.c)
endif()
if(CONFIG_HCI_ACL_REASSEMBLY)
  target_sources(drivers PRIVATE bluetooth/hci_acl_reassembly.c)
endif()
if(CONFIG_L2CAP_BASIC)
  target_sources(drivers PRIVATE bluetooth/l2cap_basic.c)
endif()
if(CONFIG_ATT_BASIC)
  target_sources(drivers PRIVATE bluetooth/att_basic.c)
endif()
if(CONFIG_GATT_CLIENT)
  target_sources(drivers PRIVATE bluetooth/gatt_client.c)
endif()
if(CONFIG_GATT_WORKER)
  target_sources(drivers PRIVATE bluetooth/gatt_worker.c)
endif()
if(CONFIG_HCI_LE_GATT_SESSION)
  target_sources(drivers PRIVATE bluetooth/hci_le_gatt_session.c)
endif()
if(CONFIG_HCI_SMP_CRYPTO)
  target_sources(drivers PRIVATE
    bluetooth/smp_crypto.c
    bluetooth/tinycrypt/tc_aes_encrypt.c
    bluetooth/tinycrypt/tc_cmac_mode.c
    bluetooth/tinycrypt/tc_utils.c)
endif()
if(CONFIG_HCI_SMP_ECC)
  target_sources(drivers PRIVATE
    bluetooth/smp_ecc.c
    bluetooth/tinycrypt/tc_ecc.c
    bluetooth/tinycrypt/tc_ecc_dh.c)
endif()
if(CONFIG_HCI_SMP_BASIC)
  target_sources(drivers PRIVATE bluetooth/smp_basic.c)
endif()
if(CONFIG_HCI_CONTROLLER)
  target_sources(drivers PRIVATE bluetooth/hci_controller.c)
endif()
if(CONFIG_HCI_BCM_PATCH)
  target_sources(drivers PRIVATE bluetooth/hci_bcm_patch.c)
endif()
if(CONFIG_HCI_BCM_BRINGUP)
  target_sources(drivers PRIVATE bluetooth/hci_bcm_bringup.c)
endif()

if(CONFIG_BCM2835_DMA)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCM2835_DMA requires ARM64")
  endif()
  target_sources(drivers PRIVATE dma/bcm2835_dma.c)
endif()

if(CONFIG_BCM2835_PM_WDT)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCM2835_PM_WDT requires ARM64")
  endif()
  target_sources(drivers PRIVATE watchdog/bcm2835_pm_wdt.c)
endif()

if(CONFIG_BCM2835_PM_WDT_GUARD)
  if(NOT CONFIG_BCM2835_PM_WDT OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "BCM2835_PM_WDT_GUARD requires BCM2835_PM_WDT and single-core ARM64 flat build")
  endif()
  target_sources(drivers PRIVATE watchdog/bcm2835_pm_guard.c)
endif()

if(CONFIG_BCM2835_PM_WDT_DEV)
  if(NOT CONFIG_BCM2835_PM_WDT OR NOT CONFIG_BCM2835_PM_WDT_GUARD)
    message(FATAL_ERROR "BCM2835_PM_WDT_DEV requires BCM2835_PM_WDT and BCM2835_PM_WDT_GUARD")
  endif()
  target_sources(drivers PRIVATE watchdog/bcm2835_pm_wdt_dev.c)
endif()

if(CONFIG_RASPI_FIRMWARE_POWER)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BCM2835_MAILBOX)
    message(FATAL_ERROR "RASPI_FIRMWARE_POWER requires ARM64 and BCM2835_MAILBOX")
  endif()
  target_sources(drivers PRIVATE power/raspi_firmware_power.c)
endif()

if(CONFIG_SDHCI_SDIO)
  target_sources(drivers PRIVATE mmc/sdhci_sdio.c)
endif()

if(CONFIG_BCMF_SDIO_BUS)
  if(NOT CONFIG_SDHCI_SDIO)
    message(FATAL_ERROR "BCMF_SDIO_BUS requires SDHCI_SDIO")
  endif()
  target_sources(drivers PRIVATE wireless/bcmf_sdio_bus.c)
endif()

if(CONFIG_BCMF43455_FIRMWARE)
  if(NOT CONFIG_BCMF_SDIO_BUS)
    message(FATAL_ERROR "BCMF43455_FIRMWARE requires BCMF_SDIO_BUS")
  endif()
  target_sources(drivers PRIVATE wireless/bcmf_firmware.c)
endif()

if(CONFIG_BCMF_SDPCM)
  if(NOT CONFIG_BCMF43455_FIRMWARE)
    message(FATAL_ERROR "BCMF_SDPCM requires BCMF43455_FIRMWARE")
  endif()
  target_sources(drivers PRIVATE wireless/bcmf_sdpcm.c wireless/bcmf_clm.c
                                wireless/bcmf_bdc.c)
  target_sources(drivers PRIVATE wireless/bcmf_scan.c)
  target_sources(drivers PRIVATE wireless/bcmf_station.c)
endif()

if(CONFIG_BCMF_NETDEV)
  if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR NOT CONFIG_BCMF_SDPCM OR
     NOT CONFIG_NET OR NOT CONFIG_NET_ETHERNET OR NOT CONFIG_NET_IPv4 OR
     NOT CONFIG_NET_ARP OR NOT CONFIG_SCHED_WORKQUEUE OR
     NOT CONFIG_DRIVERS_IEEE80211 OR CONFIG_SMP OR CONFIG_NET_IPv6 OR
     CONFIG_NET_MCASTGROUP OR CONFIG_NET_ETH_PKTSIZE GREATER 1518)
    message(FATAL_ERROR "BCMF_NETDEV requires ARM64, flat single-core IPv4/ARP WLAN, work queues and BCMF_SDPCM")
  endif()
  target_sources(drivers PRIVATE wireless/bcmf_netdev.c)
endif()

if(CONFIG_PCIE_BRCMSTB)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "PCIE_BRCMSTB requires ARM64")
  endif()
  target_sources(drivers PRIVATE pci/pcie_brcmstb.c)
endif()

if(CONFIG_XHCI)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "XHCI requires ARM64")
  endif()
  target_sources(drivers PRIVATE usb/xhci.c usb/usb_config.c usb/usb_hid_boot.c
    usb/usb_bot.c usb/usb_msc.c storage/scsi.c)
endif()

if(CONFIG_SCSI_BLOCK)
  if(NOT CONFIG_XHCI OR NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_SMP OR CONFIG_DISABLE_MOUNTPOINT)
    message(FATAL_ERROR "SCSI_BLOCK requires XHCI, single-core ARM64 flat build and mountpoint support")
  endif()
  target_sources(drivers PRIVATE storage/scsi_block.c)
endif()

if(CONFIG_USB_HUB)
  target_sources(drivers PRIVATE usb/usb_hub.c)
endif()
