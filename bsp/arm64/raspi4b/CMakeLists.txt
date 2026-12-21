set(RASPI4B_TEXT_HEAP_SIZE 0)
if(CONFIG_ARCH_USE_TEXT_HEAP)
  set(RASPI4B_TEXT_HEAP_SIZE 1048576)
endif()
configure_file(scripts/raspi4b.ld.in "${CMAKE_CURRENT_BINARY_DIR}/raspi4b.ld" @ONLY)
set_property(GLOBAL PROPERTY LD_SCRIPT
             "${CMAKE_CURRENT_BINARY_DIR}/raspi4b.ld")

sinxos_add_library(board)
target_sources(board PRIVATE src/raspi4b_boardinit.c)
target_sources(board PRIVATE src/raspi4b_console.c)
if(CONFIG_RASPI4B_UART_IRQ_RX)
  if(NOT CONFIG_PL011_RX OR NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_RASPI4B_QEMU_UART_IRQ_RX OR
     CONFIG_SMP OR CONFIG_SUPPRESS_INTERRUPTS OR CONFIG_DEV_CONSOLE OR
     CONFIG_STANDARD_SERIAL)
    message(FATAL_ERROR "Hardware UART IRQ receive requires exclusive single-core PL011 and DTB")
  endif()
endif()
if(CONFIG_RASPI4B_UART_IRQ_SELFTEST)
  if(NOT CONFIG_RASPI4B_UART_IRQ_RX OR NOT CONFIG_RASPI4B_PM OR
     NOT CONFIG_BCM2835_PM_WDT_DEV)
    message(FATAL_ERROR "Hardware UART IRQ diagnostic requires PL011 IRQ receive and PM watchdog")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_irq_test.c)
endif()
target_sources(board PRIVATE src/raspi4b_shell.c)
target_sources(board PRIVATE src/raspi4b_reset.c)
target_sources(board PRIVATE src/raspi4b_gpio.c)
if(CONFIG_RASPI4B_I2C_RESOURCES OR CONFIG_RASPI4B_SPI_RESOURCES OR
   CONFIG_RASPI4B_AUX_SPI_RESOURCES OR CONFIG_RASPI4B_PWM_RESOURCES OR
   CONFIG_RASPI4B_I2S_RESOURCES OR CONFIG_RASPI4B_BT_RESOURCES OR
   CONFIG_RASPI4B_OTP_RESOURCES)
  target_sources(board PRIVATE src/raspi4b_bus_dtb.c)
endif()
if(CONFIG_RASPI4B_OTP_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "OTP resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_otp_resources.c)
endif()
if(CONFIG_RASPI4B_OTP)
  if(NOT CONFIG_RASPI4B_OTP_RESOURCES OR NOT CONFIG_RPI_OTP OR
     NOT CONFIG_BCM2835_MAILBOX OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_ARCH_DCACHE OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "OTP runtime requires resources, RPI_OTP, mailbox and single-core real-hardware flat build")
  endif()
  target_sources(board PRIVATE src/raspi4b_otp.c)
endif()
if(CONFIG_RASPI4B_I2C_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "I2C resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2c_resources.c)
endif()
if(CONFIG_RASPI4B_SPI_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "SPI resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_spi_resources.c)
endif()
if(CONFIG_RASPI4B_AUX_SPI_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "AUX SPI resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_aux_spi_resources.c)
endif()
if(CONFIG_RASPI4B_AUX_SPI_BUS)
  if(NOT CONFIG_RASPI4B_AUX_SPI_RESOURCES OR NOT CONFIG_BCM2711_AUX_SPI OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "AUX SPI bus lifecycle requires resources, AUX core, pinctrl and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_aux_spi_bus.c)
endif()
if(CONFIG_RASPI4B_PWM_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "PWM resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_pwm_resources.c)
endif()
if(CONFIG_RASPI4B_I2S_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "I2S resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2s_resources.c)
endif()
if(CONFIG_RASPI4B_BT_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "Bluetooth resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_resources.c)
endif()
if(CONFIG_RASPI4B_BT_BUS)
  if(NOT CONFIG_RASPI4B_BT_RESOURCES OR NOT CONFIG_BCM2835_AUX_UART OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Bluetooth bus lifecycle requires resources, AUX UART, pinctrl and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_bus.c)
endif()
if(CONFIG_RASPI4B_BT_PLATFORM)
  if(NOT CONFIG_RASPI4B_BT_BUS OR NOT CONFIG_BCM2835_AUX_GATE OR
     NOT CONFIG_BCM2711_CPRMAN OR NOT CONFIG_BCM2835_FIRMWARE_GPIO OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Bluetooth platform provider requires bus, AUX gate, CPRMAN, firmware GPIO and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_platform.c)
endif()
if(CONFIG_RASPI4B_BT_DEVICE)
  if(NOT CONFIG_RASPI4B_BT_BUS OR NOT CONFIG_RASPI4B_BT_PLATFORM OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_RASPI4B_PINCTRL OR
     NOT CONFIG_BCM2835_MAILBOX OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Bluetooth device requires bus, platform, firmware, CPRMAN, pinctrl and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_device.c)
endif()
if(CONFIG_RASPI4B_BT_HCI)
  if(NOT CONFIG_RASPI4B_BT_DEVICE OR NOT CONFIG_HCI_CONTROLLER OR
     NOT CONFIG_HCI_ACL_TX)
    message(FATAL_ERROR "Bluetooth HCI adapter requires device, HCI controller and ACL scheduler")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_hci.c)
endif()
if(CONFIG_RASPI4B_BT_FIRMWARE_RESOURCE)
  if(NOT CONFIG_HCI_BCM_BRINGUP OR
     NOT DEFINED SINXOS_BT_FIRMWARE_RESOURCE_SOURCE OR
     NOT EXISTS "${SINXOS_BT_FIRMWARE_RESOURCE_SOURCE}")
    message(FATAL_ERROR "Bluetooth firmware resource requires bring-up core and generated external resource source")
  endif()
  target_sources(board PRIVATE "${SINXOS_BT_FIRMWARE_RESOURCE_SOURCE}")
endif()
if(CONFIG_RASPI4B_BT_FIRMWARE_TEST)
  if(NOT CONFIG_RASPI4B_BT_FIRMWARE_RESOURCE OR NOT CONFIG_RASPI4B_BT_HCI OR
     NOT CONFIG_HCI_BCM_BRINGUP OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Bluetooth firmware diagnostic requires embedded BCM resource, HCI adapter, bring-up and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_firmware_test.c)
endif()
if(CONFIG_RASPI4B_BT_RUNTIME)
  if(NOT CONFIG_RASPI4B_BT_FIRMWARE_RESOURCE OR NOT CONFIG_RASPI4B_BT_HCI OR
     NOT CONFIG_HCI_BCM_BRINGUP OR NOT CONFIG_HCI_LE_SECURE_GATT_SESSION OR
     NOT CONFIG_HCI_LE_BOND_STORE OR NOT CONFIG_HCI_LE_RECONNECT_CLIENT OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Bluetooth runtime requires embedded BCM resource, HCI adapter, secure GATT session, bond/reconnect stack and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_runtime.c)
endif()
if(CONFIG_RASPI4B_BT_WORKER)
  if(NOT CONFIG_RASPI4B_BT_RUNTIME OR NOT CONFIG_SCHED_WORKQUEUE OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Bluetooth worker requires the board runtime, work queues and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_runtime_worker.c)
endif()
if(CONFIG_RASPI4B_BT_CLI)
  if(NOT CONFIG_RASPI4B_BT_WORKER)
    message(FATAL_ERROR "Bluetooth CLI requires the cooperative Bluetooth worker")
  endif()
  target_sources(board PRIVATE src/raspi4b_bt_runtime_shell.c)
endif()
if(CONFIG_RASPI4B_I2S_DEVICE)
  if(NOT CONFIG_RASPI4B_I2S_BUS OR NOT CONFIG_RASPI4B_I2S_CLOCK_ADAPTER OR
     NOT CONFIG_BCM2711_CPRMAN OR NOT CONFIG_RASPI4B_PINCTRL OR
     NOT CONFIG_BCM2711_PINCTRL OR NOT CONFIG_RASPI4B_FIRMWARE OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "I2S device composition requires bus, clock adapter, CPRMAN, pinctrl and single-core flat build")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2s_device.c)
endif()
if(CONFIG_RASPI4B_I2S_AUDIO_DEV)
  if(NOT CONFIG_RASPI4B_I2S_DEVICE OR NOT CONFIG_BCM2835_I2S_DEV)
    message(FATAL_ERROR "I2S audio device requires board device and character stream core")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2s_audio.c)
endif()
if(CONFIG_RASPI4B_I2S_TONE)
  if(NOT CONFIG_RASPI4B_I2S_DEVICE OR CONFIG_RASPI4B_I2S_PROBE OR
     CONFIG_RASPI4B_I2S_AUDIO_BOOT)
    message(FATAL_ERROR "I2S tone requires device and excludes probe/audio boot")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2s_tone.c)
endif()
if(CONFIG_RASPI4B_I2S_BUS)
  if(NOT CONFIG_RASPI4B_I2S_RESOURCES OR NOT CONFIG_BCM2835_I2S OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "I2S bus lifecycle requires resources, I2S core, pinctrl and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2s_bus.c)
endif()
if(CONFIG_RASPI4B_I2S_CLOCK_ADAPTER)
  if(NOT CONFIG_BCM2711_CPRMAN OR NOT CONFIG_RASPI4B_I2S_RESOURCES OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP)
    message(FATAL_ERROR "I2S clock adapter requires CPRMAN, I2S resources and single-core flat build")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2s_clock.c)
endif()
if(CONFIG_RASPI4B_PWM_BUS)
  if(NOT CONFIG_RASPI4B_PWM_RESOURCES OR NOT CONFIG_BCM2711_PWM OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "PWM bus lifecycle requires resources, PWM core, pinctrl and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_pwm_bus.c)
endif()
if(CONFIG_RASPI4B_FRAMEBUFFER_EARLY)
  if(NOT CONFIG_BCM2835_FRAMEBUFFER OR NOT CONFIG_DEVICE_TREE OR
     NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Early framebuffer reservation requires core, DTB and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_framebuffer_early.c)
endif()
if(CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM)
  if(NOT CONFIG_RASPI4B_FRAMEBUFFER_BUS OR NOT CONFIG_DEVICE_TREE OR
     NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Framebuffer platform requires bus, DTB and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_framebuffer_resources.c
                                src/raspi4b_framebuffer_platform.c
                                src/raspi4b_framebuffer_platform_board.c
                                src/raspi4b_framebuffer_session.c)
endif()
if(CONFIG_RASPI4B_FRAMEBUFFER_DEV)
  if(NOT CONFIG_RASPI4B_FRAMEBUFFER_EARLY OR
     NOT CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM OR
     NOT CONFIG_BCM2835_FRAMEBUFFER_DEV OR
     CONFIG_RASPI4B_FRAMEBUFFER_SELFTEST)
    message(FATAL_ERROR "Framebuffer device requires early reservation, platform provider and exclusive diagnostic configuration")
  endif()
  target_sources(board PRIVATE src/raspi4b_framebuffer_dev.c)
endif()
if(CONFIG_RASPI4B_FRAMEBUFFER_SELFTEST)
  if(NOT CONFIG_RASPI4B_FRAMEBUFFER_EARLY OR
     NOT CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM OR
     CONFIG_RASPI4B_FRAMEBUFFER_DEV)
    message(FATAL_ERROR "Framebuffer diagnostic requires early reservation and platform provider")
  endif()
  target_sources(board PRIVATE src/raspi4b_framebuffer_selftest.c)
endif()
if(CONFIG_RASPI4B_FRAMEBUFFER_BUS)
  if(NOT CONFIG_BCM2835_FRAMEBUFFER_SURFACE OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Framebuffer bus lifecycle requires BCM2835_FRAMEBUFFER_SURFACE and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_framebuffer_bus.c)
endif()
if(CONFIG_RASPI4B_I2C_BUS)
  if(NOT CONFIG_RASPI4B_I2C_RESOURCES OR NOT CONFIG_BCM2711_BSC_MASTER OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "I2C bus lifecycle requires resources, BSC master and real-hardware single-core flat pinctrl")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2c_bus.c)
endif()
if(CONFIG_RASPI4B_I2C_DEVICE)
  if(NOT CONFIG_RASPI4B_I2C_BUS OR NOT CONFIG_I2C_DRIVER)
    message(FATAL_ERROR "I2C device requires the bus lifecycle and character upper half")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2c_device.c)
endif()
if(CONFIG_RASPI4B_SPI_BUS)
  if(NOT CONFIG_RASPI4B_SPI_RESOURCES OR NOT CONFIG_BCM2711_SPI_MASTER OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "SPI bus lifecycle requires resources, SPI master and real-hardware single-core flat pinctrl")
  endif()
  target_sources(board PRIVATE src/raspi4b_spi_bus.c)
endif()
if(CONFIG_RASPI4B_PINCTRL_SELFTEST AND NOT CONFIG_RASPI4B_PINCTRL)
  message(FATAL_ERROR "Pinctrl diagnostic requires RASPI4B_PINCTRL")
endif()
if(CONFIG_RASPI4B_PINCTRL)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR
     NOT CONFIG_BUILD_FLAT OR NOT CONFIG_BCM2711_PINCTRL OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pinctrl board adapter requires single-core real-hardware flat build, DTB and BCM2711_PINCTRL")
  endif()
  target_sources(board PRIVATE src/raspi4b_pinctrl.c src/raspi4b_gpio_window.c)
endif()
target_sources(board PRIVATE src/raspi4b_emmc2.c)
if(CONFIG_RASPI4B_SD_READONLY)
  target_sources(board PRIVATE src/raspi4b_sd.c)
endif()
if(CONFIG_RASPI4B_SDIO_IRQ_SELFTEST)
  if(NOT CONFIG_RASPI4B_SDIO_DATA_SELFTEST OR NOT CONFIG_RASPI4B_PM OR
     NOT CONFIG_BCM2835_PM_WDT_DEV OR
     CONFIG_SUPPRESS_INTERRUPTS)
    message(FATAL_ERROR "SDIO IRQ self-test requires SDIO data self-test, PM watchdog and interrupts")
  endif()
endif()
if(CONFIG_RASPI4B_WIFI_BUS_SELFTEST AND
   (NOT CONFIG_RASPI4B_SDIO_IRQ_SELFTEST OR NOT CONFIG_BCMF_SDIO_BUS))
  message(FATAL_ERROR "Wi-Fi bus self-test requires SDIO IRQ self-test and BCMF_SDIO_BUS")
endif()
if(CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST)
  if(NOT CONFIG_RASPI4B_WIFI_BUS_SELFTEST OR NOT CONFIG_BCMF43455_FIRMWARE OR
     NOT DEFINED SINXOS_WIFI_RESOURCE_SOURCE OR
     NOT EXISTS "${SINXOS_WIFI_RESOURCE_SOURCE}")
    message(FATAL_ERROR "Wi-Fi firmware self-test requires Wi-Fi bus self-test, BCMF43455_FIRMWARE and generated external resources")
  endif()
  target_sources(board PRIVATE "${SINXOS_WIFI_RESOURCE_SOURCE}")
endif()
if(CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST AND
   (NOT CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST OR NOT CONFIG_BCMF_SDPCM))
  message(FATAL_ERROR "Wi-Fi control self-test requires firmware self-test and BCMF_SDPCM")
endif()
if(CONFIG_RASPI4B_WIFI_CLM_SELFTEST AND NOT CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST)
  message(FATAL_ERROR "Wi-Fi CLM self-test requires control self-test")
endif()
if(CONFIG_RASPI4B_WIFI_CAPS_SELFTEST AND NOT CONFIG_RASPI4B_WIFI_CLM_SELFTEST)
  message(FATAL_ERROR "Wi-Fi capabilities self-test requires CLM self-test")
endif()
if(CONFIG_RASPI4B_WIFI_SCAN_SELFTEST AND NOT CONFIG_RASPI4B_WIFI_CAPS_SELFTEST)
  message(FATAL_ERROR "Wi-Fi scan self-test requires capabilities self-test")
endif()
if(CONFIG_RASPI4B_WIFI_RUNTIME AND
   (NOT CONFIG_RASPI4B_WIFI_CLM_SELFTEST OR
    CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP))
  message(FATAL_ERROR "WLAN runtime requires guarded real-hardware CLM/SDIO support")
endif()
if(CONFIG_RASPI4B_WIFI_RUNTIME)
  target_sources(board PRIVATE src/raspi4b_wifi_transport.c)
endif()
if(CONFIG_RASPI4B_WIFI_NETDEV)
  if(NOT CONFIG_RASPI4B_WIFI_RUNTIME OR NOT CONFIG_BCMF_NETDEV)
    message(FATAL_ERROR "WLAN board adapter requires runtime and BCMF_NETDEV")
  endif()
  target_sources(board PRIVATE src/raspi4b_wifi.c)
endif()
if(CONFIG_RASPI4B_WIFI_RUNTIME_SELFTEST AND
   (NOT CONFIG_RASPI4B_WIFI_NETDEV OR CONFIG_RASPI4B_WIFI_SCAN_SELFTEST))
  message(FATAL_ERROR "WLAN runtime self-test requires board adapter and excludes scan self-test")
endif()
if(CONFIG_RASPI4B_SD_DMA OR CONFIG_RASPI4B_SDIO_IRQ_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_mmc_irq.c)
endif()
if(CONFIG_RASPI4B_SD_DMA_SELFTEST AND NOT CONFIG_RASPI4B_SD_DMA)
  message(FATAL_ERROR "SD DMA self-test requires RASPI4B_SD_DMA")
endif()
if(CONFIG_RASPI4B_SD_DMA)
  if(NOT CONFIG_RASPI4B_SD_READONLY OR NOT CONFIG_DEVICE_TREE OR
     NOT CONFIG_LIBC_FDT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "SD DMA read path requires single-core real-hardware read-only SD build")
  endif()
endif()
if(CONFIG_RASPI4B_SD_READ_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_sd_test.c)
endif()
if(CONFIG_RASPI4B_SD_WRITE_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_sd_write_test.c)
endif()
if(CONFIG_RASPI4B_TIMER_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_timer_test.c)
endif()
if(CONFIG_RASPI4B_GPIO_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_gpio_test.c)
endif()
if(CONFIG_RASPI4B_EMMC2_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_emmc2_test.c)
endif()
if(CONFIG_RASPI4B_MAILBOX_SELFTEST OR CONFIG_RASPI4B_FIRMWARE OR
   CONFIG_RASPI4B_OTP OR CONFIG_RASPI4B_PM OR CONFIG_RASPI4B_SDIO OR
   CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_ARCH_DCACHE OR NOT CONFIG_BCM2835_MAILBOX OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Mailbox/firmware support requires single-core real-hardware flat build, device tree and BCM2835_MAILBOX")
  endif()
  target_sources(board PRIVATE src/raspi4b_mailbox.c)
endif()
if(CONFIG_RASPI4B_PM_SELFTEST AND NOT CONFIG_RASPI4B_PM)
  message(FATAL_ERROR "PM self-test requires RASPI4B_PM")
endif()
if(CONFIG_RASPI4B_WATCHDOG_SELFTEST)
  if(NOT CONFIG_RASPI4B_PM_SELFTEST OR NOT CONFIG_RASPI4B_PM)
    message(FATAL_ERROR "Watchdog self-test requires RASPI4B_PM_SELFTEST and RASPI4B_PM")
  endif()
  target_sources(board PRIVATE src/raspi4b_watchdog_test.c)
endif()
if(CONFIG_RASPI4B_WATCHDOG_RESET_SELFTEST AND
   NOT CONFIG_RASPI4B_WATCHDOG_SELFTEST)
  message(FATAL_ERROR "Watchdog reset self-test requires RASPI4B_WATCHDOG_SELFTEST")
endif()
if(CONFIG_RASPI4B_PM)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_ARCH_DCACHE OR NOT CONFIG_BCM2835_MAILBOX OR
     NOT CONFIG_BCM2835_PM_WDT OR NOT CONFIG_BCM2835_PM_WDT_DEV OR
     NOT CONFIG_RASPI_FIRMWARE_POWER OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "PM watchdog/power requires single-core real-hardware flat build with mailbox, PM and firmware power drivers")
  endif()
  target_sources(board PRIVATE src/raspi4b_pm.c)
endif()
if(CONFIG_RASPI4B_DMA_SELFTEST AND NOT CONFIG_RASPI4B_DMA)
  message(FATAL_ERROR "DMA self-test requires RASPI4B_DMA")
endif()
if(CONFIG_RASPI4B_DMA)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_BCM2835_DMA OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "DMA discovery requires flat real-hardware build, device tree and BCM2835_DMA")
  endif()
  target_sources(board PRIVATE src/raspi4b_dma.c)
endif()
if(CONFIG_RASPI4B_FIRMWARE_SELFTEST AND NOT CONFIG_RASPI4B_FIRMWARE)
  message(FATAL_ERROR "Firmware self-test requires RASPI4B_FIRMWARE")
endif()
if(CONFIG_RASPI4B_LED_CONTROL AND NOT CONFIG_RASPI4B_FIRMWARE)
  message(FATAL_ERROR "LED control requires RASPI4B_FIRMWARE")
endif()
if(CONFIG_RASPI4B_LED_CONTROL)
  target_sources(board PRIVATE src/raspi4b_led.c)
endif()
if(CONFIG_RASPI4B_LED_CLI)
  if(NOT CONFIG_RASPI4B_LED_CONTROL)
    message(FATAL_ERROR "LED shell command requires RASPI4B_LED_CONTROL")
  endif()
  target_sources(board PRIVATE src/raspi4b_led_shell.c)
endif()
if(CONFIG_RASPI4B_FIRMWARE)
  if(NOT CONFIG_BCM2835_FIRMWARE_GPIO OR NOT CONFIG_GPIO_LED OR
     NOT CONFIG_REGULATOR_GPIO OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_FIRMWARE_RESET OR NOT CONFIG_BCM2711_CPRMAN)
    message(FATAL_ERROR "Firmware discovery requires all selected firmware, LED, regulator and clock drivers")
  endif()
  target_sources(board PRIVATE src/raspi4b_firmware.c)
endif()
if(CONFIG_RASPI4B_FIRMWARE OR CONFIG_RASPI4B_SDIO OR CONFIG_RASPI4B_I2S_DEVICE)
  target_sources(board PRIVATE src/raspi4b_clock.c)
endif()
if(CONFIG_RASPI4B_SDIO_SELFTEST AND NOT CONFIG_RASPI4B_SDIO)
  message(FATAL_ERROR "SDIO self-test requires RASPI4B_SDIO")
endif()
if(CONFIG_RASPI4B_SDIO_CMD53_SELFTEST AND
   NOT CONFIG_RASPI4B_SDIO_SELFTEST)
  message(FATAL_ERROR "SDIO CMD53 self-test requires RASPI4B_SDIO_SELFTEST")
endif()
if(CONFIG_RASPI4B_SDIO_DATA_SELFTEST AND
   NOT CONFIG_RASPI4B_SDIO_CMD53_SELFTEST)
  message(FATAL_ERROR "SDIO data self-test requires RASPI4B_SDIO_CMD53_SELFTEST")
endif()
if(CONFIG_RASPI4B_SDIO)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_ARCH_DCACHE OR NOT CONFIG_BCM2835_MAILBOX OR
     NOT CONFIG_BCM2835_FIRMWARE_GPIO OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_FIRMWARE_RESET OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_SDHCI_SDIO OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "SDIO discovery requires single-core real-hardware flat build with clock, mailbox, firmware GPIO and SDHCI SDIO drivers")
  endif()
  target_sources(board PRIVATE src/raspi4b_sdio.c)
endif()
if(CONFIG_RASPI4B_PCIE_SELFTEST)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "PCIe resource diagnostic requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_pcie.c)
endif()
if(CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST)
  if(NOT CONFIG_RASPI4B_PCIE_SELFTEST OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_ARCH_DCACHE OR NOT CONFIG_BCM2835_PM_WDT OR
     NOT CONFIG_BCM2835_PM_WDT_GUARD OR
     NOT CONFIG_BCM2835_MAILBOX OR NOT CONFIG_FIRMWARE_RESET OR
     NOT CONFIG_PCIE_BRCMSTB OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "PCIe bring-up diagnostic requires single-core real-hardware flat build with PCIe, PM watchdog, mailbox, firmware reset and PCIe controller drivers")
  endif()
  target_sources(board PRIVATE src/raspi4b_pcie_owner.c src/raspi4b_xhci_owner.c)
endif()
if(CONFIG_RASPI4B_XHCI_HUB_SELFTEST AND NOT CONFIG_RASPI4B_XHCI_SELFTEST)
  message(FATAL_ERROR "Hub child diagnostic requires the xHCI diagnostic")
endif()
if(CONFIG_RASPI4B_XHCI_SELFTEST)
  if(NOT CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST OR NOT CONFIG_XHCI OR
     NOT CONFIG_USB_HUB OR
     NOT CONFIG_BCM2835_PM_WDT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     NOT CONFIG_BUILD_FLAT OR NOT CONFIG_ARCH_DCACHE OR CONFIG_SMP)
    message(FATAL_ERROR "xHCI diagnostic requires PCIe bring-up, XHCI driver and PM watchdog on single-core real hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_xhci.c
                               src/raspi4b_xhci_dma.c)
endif()
if(CONFIG_RASPI4B_USB_HID_SESSION)
  if(NOT CONFIG_RASPI4B_XHCI_SELFTEST OR NOT CONFIG_XHCI OR
     NOT CONFIG_BUILD_FLAT OR NOT CONFIG_ARCH_DCACHE OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "USB HID session requires real-hardware single-core flat xHCI and DMA")
  endif()
  target_sources(board PRIVATE src/raspi4b_usb_hid.c)
endif()
if(CONFIG_RASPI4B_USB_STORAGE_SESSION)
  if(NOT CONFIG_RASPI4B_XHCI_SELFTEST OR NOT CONFIG_XHCI OR
     NOT CONFIG_BUILD_FLAT OR NOT CONFIG_ARCH_DCACHE OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "USB storage session requires the real-hardware single-core xHCI diagnostic")
  endif()
  target_sources(board PRIVATE src/raspi4b_usb_storage.c)
endif()
if(CONFIG_RASPI4B_USB_HID_RUNTIME)
  if(NOT CONFIG_RASPI4B_USB_HID_SESSION OR NOT CONFIG_USB_HID_INPUTDEV OR
     NOT CONFIG_BCM2835_PM_WDT_GUARD OR CONFIG_RASPI4B_XHCI_HUB_SELFTEST OR
     CONFIG_RASPI4B_USB_STORAGE_SELFTEST OR CONFIG_RASPI4B_USB_HID_SELFTEST)
    message(FATAL_ERROR "USB HID runtime requires its session, input worker and coordinated PM watchdog, separately from Hub/storage/HID boot diagnostics")
  endif()
  target_sources(board PRIVATE src/raspi4b_hid_inputdev.c
                               src/raspi4b_hid_inputdev_shell.c)
endif()
if(CONFIG_RASPI4B_USB_HID_SELFTEST)
  if(NOT CONFIG_RASPI4B_USB_HID_SESSION OR CONFIG_RASPI4B_XHCI_HUB_SELFTEST OR
     CONFIG_RASPI4B_USB_STORAGE_SELFTEST)
    message(FATAL_ERROR "USB HID diagnostic requires its session helper and a separate build from Hub/storage diagnostics")
  endif()
  set(hid_fields ROOT_PORT HUB_PORT VENDOR PRODUCT CONFIGURATION_INDEX INTERFACE
      PROTOCOL POWER_MA EXPECT_EVENTS EXPECT_CRC TIMEOUT_MS)
  set(hid_minimums 1 0 1 0 0 0 1 0 1 0 1)
  set(hid_maximums 5 4 65535 65535 255 255 2 500 32 4294967295 5000)
  foreach(i RANGE 0 10)
    list(GET hid_fields ${i} field)
    list(GET hid_minimums ${i} minimum)
    list(GET hid_maximums ${i} maximum)
    set(setting CONFIG_RASPI4B_USB_HID_${field})
    if(NOT DEFINED ${setting} OR NOT "${${setting}}" MATCHES "^(0x[0-9a-fA-F]+|[0-9]+)$")
      message(FATAL_ERROR "USB HID diagnostic requires explicit numeric ${field}")
    endif()
    if(${setting} LESS ${minimum} OR ${setting} GREATER ${maximum})
      message(FATAL_ERROR "USB HID diagnostic field out of range: ${field}")
    endif()
  endforeach()
endif()
if(CONFIG_RASPI4B_USB_STORAGE_SELFTEST)
  if(NOT CONFIG_RASPI4B_USB_STORAGE_SESSION OR CONFIG_RASPI4B_XHCI_HUB_SELFTEST)
    message(FATAL_ERROR "USB storage diagnostic requires its session helper and a separate build from Hub enumeration")
  endif()
  set(storage_fields ROOT_PORT HUB_PORT VENDOR PRODUCT CONFIGURATION_INDEX INTERFACE LUN POWER_MA)
  set(storage_minimums 1 0 1 0 0 0 0 0)
  set(storage_maximums 5 4 65535 65535 255 255 15 500)
  foreach(i RANGE 0 7)
    list(GET storage_fields ${i} field)
    list(GET storage_minimums ${i} minimum)
    list(GET storage_maximums ${i} maximum)
    set(setting CONFIG_RASPI4B_USB_STORAGE_${field})
    if(NOT DEFINED ${setting} OR NOT "${${setting}}" MATCHES "^(0x[0-9a-fA-F]+|[0-9]+)$")
      message(FATAL_ERROR "USB storage diagnostic requires explicit numeric ${field}")
    endif()
    if(${setting} LESS ${minimum} OR ${setting} GREATER ${maximum})
      message(FATAL_ERROR "USB storage diagnostic field out of range: ${field}")
    endif()
  endforeach()
  if(CONFIG_RASPI4B_USB_STORAGE_VERIFY_CRC)
    foreach(field FIRST_CRC LAST_CRC)
      set(setting CONFIG_RASPI4B_USB_STORAGE_${field})
      if(NOT DEFINED ${setting} OR NOT "${${setting}}" MATCHES "^(0x[0-9a-fA-F]+|[0-9]+)$")
        message(FATAL_ERROR "USB storage CRC verification requires explicit numeric ${field}")
      endif()
      if(${setting} LESS 0 OR ${setting} GREATER 4294967295)
        message(FATAL_ERROR "USB storage CRC out of range: ${field}")
      endif()
    endforeach()
  endif()
endif()
if(CONFIG_RASPI4B_EL2_SELFTEST AND
   (NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP OR
    NOT CONFIG_ARCH_ARM64_EXCEPTION_LEVEL EQUAL 1))
  message(FATAL_ERROR "EL2 diagnostic requires single-core real-hardware flat build running at EL1")
endif()
if(CONFIG_RASPI4B_EL2_AMO_SELFTEST AND NOT CONFIG_RASPI4B_EL2_SELFTEST)
  message(FATAL_ERROR "EL2 AMO diagnostic requires the EL2 diagnostic")
endif()
if(CONFIG_RASPI4B_EXCEPTION_SELFTEST)
  if(NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP OR
     NOT CONFIG_ARCH_ARM64_EXCEPTION_LEVEL EQUAL 1)
    message(FATAL_ERROR "Exception diagnostic requires single-core real-hardware flat build running at EL1")
  endif()
  target_sources(board PRIVATE src/raspi4b_exception_test.c)
endif()
if(CONFIG_RASPI4B_GENET_SELFTEST)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "GENET resource diagnostic requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_genet.c)
endif()
if(CONFIG_RASPI4B_GENET_PHY_SELFTEST)
  if(NOT CONFIG_RASPI4B_GENET_SELFTEST OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_BCMGENET_MDIO OR NOT CONFIG_MII_PHY_LINK)
    message(FATAL_ERROR "GENET PHY diagnostic requires flat build, GENET resource diagnostic, BCMGENET_MDIO and MII_PHY_LINK")
  endif()
  if(CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST)
    if(NOT CONFIG_RASPI4B_GENET_PHY_SELFTEST OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
      message(FATAL_ERROR "GENET PHY restart diagnostic requires the real-hardware PHY diagnostic")
    endif()
    target_sources(board PRIVATE src/raspi4b_genet_restart_test.c)
  endif()
  if(CONFIG_RASPI4B_GENET_PHY_INIT_SELFTEST)
    if(NOT CONFIG_RASPI4B_GENET_PHY_SELFTEST OR NOT CONFIG_MII_PHY_LINK OR
       CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
      message(FATAL_ERROR "GENET PHY init diagnostic requires single-core real-hardware PHY diagnostic and MII_PHY_LINK")
    endif()
    target_sources(board PRIVATE src/raspi4b_genet_phy_init_test.c)
  endif()
  target_sources(board PRIVATE src/raspi4b_genet_mdio.c src/raspi4b_genet_regs.c
                               src/raspi4b_genet_link.c src/raspi4b_cache_test.c)
endif()
if(CONFIG_RASPI4B_GENET_MAC_SELFTEST OR CONFIG_RASPI4B_GENET_RGMII_SELFTEST)
  if(NOT CONFIG_RASPI4B_GENET_PHY_SELFTEST OR NOT CONFIG_BCMGENET_MAC OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "GENET MAC diagnostic requires single-core real-hardware PHY diagnostic and BCMGENET_MAC")
  endif()
  target_sources(board PRIVATE src/raspi4b_genet_mac_test.c)
endif()
if(CONFIG_RASPI4B_GENET_DMA_STOP_SELFTEST)
  if(NOT CONFIG_RASPI4B_GENET_PHY_SELFTEST OR NOT CONFIG_BCMGENET_DMA OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "GENET DMA stop diagnostic requires single-core real-hardware PHY diagnostic and BCMGENET_DMA")
  endif()
  target_sources(board PRIVATE src/raspi4b_genet_dma_test.c)
endif()
if(CONFIG_RASPI4B_GENET_NET_100M_SELFTEST AND NOT CONFIG_RASPI4B_GENET_NET_SELFTEST)
  message(FATAL_ERROR "GENET 100M network diagnostic requires GENET network diagnostic")
endif()
if(CONFIG_RASPI4B_GENET_NET_SELFTEST)
  if(NOT CONFIG_RASPI4B_GENET_PHY_SELFTEST OR NOT CONFIG_BCMGENET_NETDEV OR
     NOT CONFIG_RASPI4B_PM OR NOT CONFIG_BCM2835_PM_WDT_DEV OR
     NOT CONFIG_NET_UDP OR NOT CONFIG_NET_SOCKOPTS OR NOT CONFIG_NET_ARP_SEND OR
     NOT CONFIG_NET_STATISTICS OR NOT CONFIG_NET_IPV4_CHECKSUMS OR
     NOT CONFIG_NET_UDP_CHECKSUMS OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP OR
     CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST OR
     CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST OR
     CONFIG_RASPI4B_GENET_MAC_SELFTEST OR CONFIG_RASPI4B_GENET_RGMII_SELFTEST OR
     CONFIG_RASPI4B_GENET_DMA_STOP_SELFTEST OR CONFIG_RASPI4B_GENET_PHY_INIT_SELFTEST OR
     CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST)
    message(FATAL_ERROR "GENET network diagnostic requires exclusive real-hardware PHY, BCMGENET_NETDEV, UDP, ARP_SEND, socket options and PM watchdog")
  endif()
  target_sources(board PRIVATE src/raspi4b_genet_net_test.c)
endif()
if(CONFIG_RASPI4B_GENET_IRQ_SELFTEST AND
   (NOT CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST OR NOT CONFIG_RASPI4B_PM OR
    NOT CONFIG_BCM2835_PM_WDT_DEV))
  message(FATAL_ERROR "GENET IRQ diagnostic requires physical diagnostic and PM watchdog device")
endif()
if(CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST)
  if(NOT CONFIG_RASPI4B_GENET_PHY_SELFTEST OR NOT CONFIG_BCMGENET_DMA OR
     NOT CONFIG_BCMGENET_MAC OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "GENET physical diagnostic requires single-core real-hardware PHY diagnostic, BCMGENET_DMA and BCMGENET_MAC")
  endif()
  target_sources(board PRIVATE src/raspi4b_genet_physical_test.c)
endif()
if(CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST)
  if(NOT CONFIG_RASPI4B_GENET_PHY_SELFTEST OR NOT CONFIG_BCMGENET_DMA OR
     NOT CONFIG_BCMGENET_MAC OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "GENET DMA loopback diagnostic requires single-core real-hardware PHY diagnostic, BCMGENET_DMA and BCMGENET_MAC")
  endif()
  target_sources(board PRIVATE src/raspi4b_genet_dma_loopback_test.c)
endif()
if(CONFIG_RASPI4B_THERMAL)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_BCM2711_THERMAL OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "Thermal sensor requires flat build, device tree, BCM2711_THERMAL and real hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_thermal.c)
endif()
if(CONFIG_RASPI4B_THERMAL_WORKER)
  if(NOT CONFIG_RASPI4B_THERMAL OR NOT CONFIG_BCM2711_THERMAL_MONITOR OR
     NOT CONFIG_SCHED_WORKQUEUE OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Thermal worker requires AVS thermal, monitor, workqueue and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_thermal_worker.c)
endif()
if(CONFIG_RASPI4B_RNG200)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_BCM_RNG200 OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "RNG200 requires flat build, device tree, BCM_RNG200 and real hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_rng200.c)
endif()
target_include_directories(board
                           PRIVATE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(board PRIVATE c mm)
