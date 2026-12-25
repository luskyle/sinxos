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
   CONFIG_RASPI4B_OTP_RESOURCES OR CONFIG_RASPI4B_UART_RESOURCES)
  target_sources(board PRIVATE src/raspi4b_bus_dtb.c)
endif()
if(CONFIG_RASPI4B_UART_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "UART2..5 resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_resources.c)
endif()
if(CONFIG_RASPI4B_UART_BUS)
  if(NOT CONFIG_RASPI4B_UART_RESOURCES OR NOT CONFIG_PL011_UART OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "UART bus lifecycle requires resources, PL011 core, pinctrl and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_bus.c)
endif()
if(CONFIG_RASPI4B_UART_CLOCK)
  if(NOT CONFIG_RASPI4B_UART_BUS OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "UART clock adapter requires the bus lifecycle, CPRMAN and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_clock.c)
endif()
if(CONFIG_RASPI4B_UART_BOARD)
  if(NOT CONFIG_RASPI4B_UART_CLOCK OR NOT CONFIG_RASPI4B_UART_BUS OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "UART board provider requires bus, clock adapter, pinctrl, firmware and single-core ARM64 flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_board.c)
endif()
if(CONFIG_RASPI4B_AUX_IRQ)
  if(NOT CONFIG_BCM2835_AUX_UART OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "AUX shared IRQ dispatcher requires AUX UART, ARM64, flat single-core real hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_aux_irq.c src/raspi4b_aux_irq_board.c
                            src/raspi4b_aux_uart_irq.c
                            src/raspi4b_bt_aux_irq.c)
endif()
if(CONFIG_RASPI4B_UART_IRQ)
  if(NOT CONFIG_RASPI4B_UART_RESOURCES OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "UART shared IRQ dispatcher requires resources and single-core ARM64 flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_irq.c)
endif()
if(CONFIG_RASPI4B_UART_RX_IRQ)
  if(NOT CONFIG_RASPI4B_UART_BOARD OR NOT CONFIG_RASPI4B_UART_IRQ OR
     NOT CONFIG_PL011_RX OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_SMP OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "UART RX IRQ requires board provider, shared GIC153, PL011_RX and single-core ARM64 flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_rx.c)
endif()
if(CONFIG_RASPI4B_UART_MANAGER)
  if(NOT CONFIG_RASPI4B_UART_BOARD OR NOT CONFIG_RASPI4B_UART_RX_IRQ OR
     NOT CONFIG_PL011_UART_DEV OR NOT CONFIG_RASPI4B_FIRMWARE OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "UART manager requires board, RX IRQ, character device, firmware, pinctrl and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_manager.c)
endif()
if(CONFIG_RASPI4B_UART_MANAGER_BOOT)
  if(NOT CONFIG_RASPI4B_UART_MANAGER OR NOT CONFIG_RASPI4B_FIRMWARE OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "UART manager boot requires the manager, firmware clock provider and single-core real-hardware flat build")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_manager_boot.c)
endif()
if(CONFIG_RASPI4B_UART_CLI)
  if(NOT CONFIG_RASPI4B_UART_MANAGER_BOOT)
    message(FATAL_ERROR "UART shell command requires UART manager boot registration")
  endif()
  target_sources(board PRIVATE src/raspi4b_uart_shell.c)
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
if(CONFIG_RASPI4B_OTP_CLI)
  if(NOT CONFIG_RASPI4B_OTP)
    message(FATAL_ERROR "OTP shell command requires RASPI4B_OTP")
  endif()
  target_sources(board PRIVATE src/raspi4b_otp_shell.c)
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
if(CONFIG_RASPI4B_AUX_SPI_BOARD)
  if(NOT CONFIG_RASPI4B_AUX_SPI_BUS OR NOT CONFIG_BCM2835_AUX_GATE OR
     NOT CONFIG_BCM2711_CPRMAN OR NOT CONFIG_RASPI4B_FIRMWARE)
    message(FATAL_ERROR "AUX SPI board provider requires bus, AUX gate, CPRMAN and firmware clock provider")
  endif()
  target_sources(board PRIVATE src/raspi4b_aux_spi_board.c)
endif()
if(CONFIG_RASPI4B_AUX_SPI_NODE)
  if(NOT CONFIG_RASPI4B_AUX_SPI_BOARD OR NOT CONFIG_SPI_DRIVER)
    message(FATAL_ERROR "AUX SPI node requires the board provider and character driver")
  endif()
  target_sources(board PRIVATE src/raspi4b_aux_spi_node.c)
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
if(CONFIG_RASPI4B_I2S_CLI)
  if(NOT CONFIG_RASPI4B_I2S_AUDIO_DEV)
    message(FATAL_ERROR "I2S shell command requires I2S audio device")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2s_shell.c)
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
if(CONFIG_RASPI4B_PWM_CLOCK)
  if(NOT CONFIG_RASPI4B_PWM_BUS OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_BCM2711_PWM OR NOT CONFIG_RASPI4B_PWM_RESOURCES)
    message(FATAL_ERROR "PWM clock adapter requires PWM bus/resources and CPRMAN")
  endif()
  target_sources(board PRIVATE src/raspi4b_pwm_clock.c)
endif()
if(CONFIG_RASPI4B_PWM_DEVICE)
  if(NOT CONFIG_RASPI4B_PWM_CLOCK OR NOT CONFIG_RASPI4B_PINCTRL OR
     NOT CONFIG_BCM2711_PWM OR NOT CONFIG_BCM2711_CPRMAN)
    message(FATAL_ERROR "PWM device requires PWM clock/bus, pinctrl, PWM core and CPRMAN")
  endif()
  target_sources(board PRIVATE src/raspi4b_pwm_device.c)
endif()
if(CONFIG_RASPI4B_PWM_SESSION)
  if(NOT CONFIG_RASPI4B_PWM_BOARD)
    message(FATAL_ERROR "PWM session requires RASPI4B_PWM_BOARD")
  endif()
  target_sources(board PRIVATE src/raspi4b_pwm_session.c)
endif()
if(CONFIG_RASPI4B_PWM_CLI)
  if(NOT CONFIG_RASPI4B_PWM_SESSION)
    message(FATAL_ERROR "PWM shell command requires RASPI4B_PWM_SESSION")
  endif()
  target_sources(board PRIVATE src/raspi4b_pwm_shell.c)
endif()
if(CONFIG_RASPI4B_I2C_CLI)
  if(NOT CONFIG_RASPI4B_I2C_BOOT)
    message(FATAL_ERROR "I2C shell command requires I2C boot registration")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2c_shell.c)
endif()
if(CONFIG_RASPI4B_SPI_CLI)
  if(NOT CONFIG_RASPI4B_SPI_BOOT)
    message(FATAL_ERROR "SPI shell command requires SPI boot registration")
  endif()
  target_sources(board PRIVATE src/raspi4b_spi_shell.c)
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
if(CONFIG_RASPI4B_HDMI_DISPLAY AND NOT CONFIG_RASPI4B_FRAMEBUFFER_DEV)
  target_sources(board PRIVATE src/raspi4b_framebuffer_dev.c)
endif()
if(CONFIG_RASPI4B_FRAMEBUFFER_CLI)
  if(NOT CONFIG_RASPI4B_FRAMEBUFFER_DEV AND NOT CONFIG_RASPI4B_HDMI_DISPLAY)
    message(FATAL_ERROR "Framebuffer shell requires framebuffer or HDMI display support")
  endif()
  target_sources(board PRIVATE src/raspi4b_fb_shell.c)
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
if(CONFIG_RASPI4B_EDID)
  if(NOT CONFIG_RASPBERRYPI_EDID OR NOT CONFIG_BCM2835_MAILBOX OR
     NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "Pi 4B EDID requires mailbox EDID core, mailbox and DTB")
  endif()
  target_sources(board PRIVATE src/raspi4b_edid.c)
endif()
if(CONFIG_RASPI4B_EDID_CLI)
  if(NOT CONFIG_RASPI4B_EDID)
    message(FATAL_ERROR "Pi 4B EDID shell command requires RASPI4B_EDID")
  endif()
  target_sources(board PRIVATE src/raspi4b_edid_shell.c)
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
if(CONFIG_RASPI4B_I2C_BOARD OR CONFIG_RASPI4B_SPI_BOARD OR
   CONFIG_RASPI4B_AUX_SPI_BOARD OR CONFIG_RASPI4B_UART_CLOCK)
  target_sources(board PRIVATE src/raspi4b_vpu_range.c)
endif()
if(CONFIG_RASPI4B_I2C_BOARD)
  if(NOT CONFIG_RASPI4B_I2C_BUS OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_RASPI4B_FIRMWARE)
    message(FATAL_ERROR "I2C board provider requires bus, CPRMAN, pinctrl and firmware clock provider")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2c_vpu_clock.c
                                src/raspi4b_i2c_board.c)
endif()
if(CONFIG_RASPI4B_I2C_NODE)
  if(NOT CONFIG_RASPI4B_I2C_BOARD OR NOT CONFIG_I2C_DRIVER)
    message(FATAL_ERROR "I2C node requires the board provider and character upper half")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2c_node.c)
endif()
if(CONFIG_RASPI4B_I2C_BOOT)
  if(NOT CONFIG_RASPI4B_I2C_NODE OR NOT CONFIG_RASPI4B_FIRMWARE OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "I2C boot registration requires node, firmware and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_i2c_boot.c)
endif()
if(CONFIG_RASPI4B_SPI_BUS)
  if(NOT CONFIG_RASPI4B_SPI_RESOURCES OR NOT CONFIG_BCM2711_SPI_MASTER OR
     NOT CONFIG_RASPI4B_PINCTRL OR NOT CONFIG_BCM2711_PINCTRL OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "SPI bus lifecycle requires resources, SPI master and real-hardware single-core flat pinctrl")
  endif()
  target_sources(board PRIVATE src/raspi4b_spi_bus.c)
endif()
if(CONFIG_RASPI4B_SPI_BOARD)
  if(NOT CONFIG_RASPI4B_SPI_BUS OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_RASPI4B_FIRMWARE)
    message(FATAL_ERROR "SPI board provider requires bus, CPRMAN and firmware clock provider")
  endif()
  target_sources(board PRIVATE src/raspi4b_spi_vpu_clock.c
                                src/raspi4b_spi_board.c)
endif()
if(CONFIG_RASPI4B_SPI_NODE)
  if(NOT CONFIG_RASPI4B_SPI_BOARD OR NOT CONFIG_SPI_DRIVER)
    message(FATAL_ERROR "SPI node requires the board provider and character driver")
  endif()
  target_sources(board PRIVATE src/raspi4b_spi_node.c)
endif()
if(CONFIG_RASPI4B_SPI_BOOT)
  if(NOT CONFIG_RASPI4B_SPI_NODE OR NOT CONFIG_RASPI4B_FIRMWARE OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "SPI boot registration requires node, firmware and single-core flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_spi_boot.c)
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
  target_sources(board PRIVATE src/raspi4b_pinctrl.c)
endif()
if(CONFIG_RASPI4B_GPIO_NODE)
  if(NOT CONFIG_DEV_GPIO OR NOT CONFIG_RASPI4B_PINCTRL)
    message(FATAL_ERROR "GPIO node requires DEV_GPIO and RASPI4B_PINCTRL")
  endif()
  target_sources(board PRIVATE src/raspi4b_gpio_node.c)
endif()
if(CONFIG_RASPI4B_GPIO_NODE_IRQ)
  if(NOT CONFIG_RASPI4B_GPIO_NODE OR NOT CONFIG_RASPI4B_GPIO_IRQ OR
     NOT CONFIG_DEV_GPIO_NSIGNALS)
    message(FATAL_ERROR "GPIO node IRQ requires RASPI4B_GPIO_NODE, RASPI4B_GPIO_IRQ and DEV_GPIO_NSIGNALS")
  endif()
endif()
if(CONFIG_RASPI4B_GPIO_CLI)
  if(NOT CONFIG_RASPI4B_GPIO_NODE)
    message(FATAL_ERROR "GPIO shell command requires RASPI4B_GPIO_NODE")
  endif()
  target_sources(board PRIVATE src/raspi4b_gpio_shell.c)
endif()
if(CONFIG_RASPI4B_PINCTRL OR CONFIG_RASPI4B_GPIO_IRQ_RESOURCES)
  target_sources(board PRIVATE src/raspi4b_gpio_window.c)
endif()
if(CONFIG_RASPI4B_GPIO_IRQ_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "GPIO IRQ resource validation requires DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_gpio_irq_resources.c)
endif()
if(CONFIG_RASPI4B_GPIO_IRQ)
  if(NOT CONFIG_RASPI4B_GPIO_IRQ_RESOURCES OR NOT CONFIG_BCM2711_GPIO_IRQ OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "GPIO IRQ lifecycle requires resources, BCM2711_GPIO_IRQ and single-core real-hardware flat build")
  endif()
  target_sources(board PRIVATE src/raspi4b_gpio_irq.c)
  target_sources(board PRIVATE src/raspi4b_gpio_irq_board.c)
endif()
if(CONFIG_RASPI4B_GPIO_EVENT)
  if(NOT CONFIG_RASPI4B_GPIO_IRQ OR NOT CONFIG_BCM2711_GPIO_IRQ)
    message(FATAL_ERROR "GPIO event queue requires board GPIO IRQ route and core")
  endif()
  target_sources(board PRIVATE src/raspi4b_gpio_event.c)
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
if(CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST AND
   NOT CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST)
  message(FATAL_ERROR "Wi-Fi control IRQ self-test requires control self-test")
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
if(CONFIG_RASPI4B_SD_CLI)
  if(NOT CONFIG_RASPI4B_SD_READONLY)
    message(FATAL_ERROR "SD shell command requires SD read-only block support")
  endif()
  target_sources(board PRIVATE src/raspi4b_sd_shell.c)
endif()
if(CONFIG_RASPI4B_SD_WRITE_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_sd_write_test.c)
endif()
if(CONFIG_RASPI4B_TIMER_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_timer_test.c)
endif()
if(CONFIG_RASPI4B_SMP_SELFTEST)
  if(NOT CONFIG_SMP OR NOT CONFIG_SMP_NCPUS EQUAL 4 OR
     NOT CONFIG_SPINLOCK OR NOT CONFIG_IRQCOUNT OR
     NOT CONFIG_ARCH_HAVE_MULTICPU OR NOT CONFIG_ARCH_HAVE_TESTSET)
    message(FATAL_ERROR "Pi 4B SMP self-test requires four CPUs, spinlocks, IRQ counting and architecture SMP support")
  endif()
  target_sources(board PRIVATE src/raspi4b_smp_test.c)
endif()
if(CONFIG_RASPI4B_PMU OR CONFIG_RASPI4B_PMU_SELFTEST)
  if(NOT CONFIG_ARM64_PMU OR NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_DEVICE_TREE OR
     NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "Pi 4B PMU support requires ARM64_PMU, ARM64, DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_pmu.c)
endif()
if(CONFIG_RASPI4B_PMU_IRQ)
  if(NOT CONFIG_RASPI4B_PMU OR NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "Pi 4B PMU IRQ support requires the PMU driver and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_pmu_irq.c)
endif()
if(CONFIG_RASPI4B_PMU_SELFTEST)
  if(NOT CONFIG_RASPI4B_PMU OR NOT CONFIG_RASPI4B_PMU_IRQ OR
     NOT CONFIG_ARCH_ARM64 OR CONFIG_SUPPRESS_INTERRUPTS)
    message(FATAL_ERROR "Pi 4B PMU self-test requires the PMU driver, PMU IRQ and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_pmu_test.c)
endif()
if(CONFIG_RASPI4B_V3D_RESOURCES OR CONFIG_RASPI4B_V3D)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "Pi 4B V3D resources require DEVICE_TREE, LIBC_FDT and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d_resources.c)
endif()

if(CONFIG_RASPI4B_CSI_DSI_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "CSI/DSI resource validation requires single-core flat ARM64 DTB support")
  endif()
  target_sources(board PRIVATE src/raspi4b_csi_dsi_resources.c)
endif()

if(CONFIG_RASPI4B_UNICAM_NATIVE)
  if(NOT CONFIG_RASPI4B_CSI_DSI_RESOURCES OR NOT CONFIG_BCM2835_UNICAM OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B Unicam native provider requires validated CSI resources, core and single-core ARM64 flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_unicam_native.c)
endif()

if(CONFIG_RASPI4B_HVS_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "Pi 4B HVS resources require DTB, libfdt and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_hvs_resources.c)
endif()

if(CONFIG_RASPI4B_VEC_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "Pi 4B VEC resources require DTB, libfdt and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_vec_resources.c)
endif()

if(CONFIG_RASPI4B_HDMI_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "Pi 4B HDMI resources require DTB, libfdt and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_resources.c)
endif()

if(CONFIG_RASPI4B_HDMI_OBSERVE)
  if(NOT CONFIG_RASPI4B_HDMI_RESOURCES OR NOT CONFIG_BCM2711_HDMI OR
     NOT CONFIG_BCM2711_HDMI_TIMING OR NOT CONFIG_BCM2711_HDMI_PHY OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI observation requires validated resources, HDMI core, firmware clock and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi.c)
endif()

if(CONFIG_RASPI4B_HDMI_CEC)
  if(NOT CONFIG_RASPI4B_HDMI_OBSERVE OR NOT CONFIG_BCM2711_HDMI_CEC OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI CEC requires HDMI observation, CEC core and single-core flat ARM64 hardware")
  endif()
endif()
if(CONFIG_RASPI4B_HDMI_CEC_IRQ)
  if(NOT CONFIG_RASPI4B_HDMI_CEC OR NOT CONFIG_RASPI4B_HDMI_L2 OR
     NOT CONFIG_BCM2711_HDMI_CEC_IRQ OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI CEC IRQ requires CEC session, L2 ownership and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_cec_irq.c)
endif()

if(CONFIG_RASPI4B_HDMI_CEC_PROTOCOL)
  if(NOT CONFIG_RASPI4B_HDMI_CEC_IRQ OR NOT CONFIG_BCM2711_HDMI_CEC_PROTOCOL OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI CEC protocol requires CEC IRQ, protocol core and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_cec_protocol.c)
endif()

if(CONFIG_RASPI4B_HDMI_CEC_CLI)
  if(NOT CONFIG_RASPI4B_HDMI_CEC_SERVICE OR NOT CONFIG_RASPI4B_HDMI_CEC_DEV OR
     NOT CONFIG_ARCH_ARM64 OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI CEC CLI requires service, device and single-core ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_cec_shell.c)
endif()

if(CONFIG_RASPI4B_HDMI_CEC_SERVICE)
  if(NOT CONFIG_RASPI4B_HDMI_CEC_DEV OR NOT CONFIG_RASPI4B_HDMI_L2 OR
     NOT CONFIG_BCM2711_HDMI_CEC_DEV OR NOT CONFIG_ARCH_ARM64 OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI CEC service requires device, L2 and single-core ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_cec_service.c)
endif()

if(CONFIG_RASPI4B_HDMI_CEC_DEV)
  if(NOT CONFIG_RASPI4B_HDMI_CEC_RUNTIME OR NOT CONFIG_BCM2711_HDMI_CEC_DEV OR
     NOT CONFIG_ARCH_ARM64 OR CONFIG_DISABLE_PSEUDOFS_OPERATIONS)
    message(FATAL_ERROR "Pi 4B HDMI CEC device requires CEC runtime, device core and pseudo filesystem")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_cec_dev.c)
endif()

if(CONFIG_RASPI4B_HDMI_CEC_RUNTIME)
  if(NOT CONFIG_RASPI4B_HDMI_CEC_PROTOCOL OR NOT CONFIG_RASPI4B_HDMI_L2 OR
     NOT CONFIG_BCM2711_HDMI_CEC_PROTOCOL OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI CEC runtime requires protocol, L2 ownership and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_cec_runtime.c)
endif()

if(CONFIG_RASPI4B_HDMI_HPD)
  if(NOT CONFIG_RASPI4B_HDMI_L2 OR NOT CONFIG_RASPI4B_HDMI_OBSERVE OR
     NOT CONFIG_RASPI4B_HDMI_L2 OR NOT CONFIG_BCM2711_HDMI_L2 OR
     NOT CONFIG_BCM2711_HDMI_HPD OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI HPD requires L2 ownership, HDMI observer and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_hpd.c)
endif()

if(CONFIG_RASPI4B_HDMI_L2)
  if(NOT CONFIG_RASPI4B_HDMI_RESOURCES OR NOT CONFIG_BCM2711_HDMI_L2 OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI L2 requires validated resources, L2 core and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_l2.c)
endif()

if(CONFIG_RASPI4B_HDMI_DVP)
  if(NOT CONFIG_BCM2711_DVP OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI DVP requires the DVP core and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_dvp.c)
endif()

if(CONFIG_RASPI4B_HDMI_CLOCKS)
  if(NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_BCM2711_HDMI OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI clocks require HDMI core, firmware clocks and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_clocks.c)
endif()

if(CONFIG_RASPI4B_PIXELVALVE_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "Pi 4B PixelValve resources require DTB, libfdt and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_pixelvalve_resources.c)
endif()

if(CONFIG_RASPI4B_PIXELVALVE)
  if(NOT CONFIG_RASPI4B_PIXELVALVE_RESOURCES OR
     NOT CONFIG_BCM2711_PIXELVALVE OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B PixelValve session requires validated resources, timing core and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_pixelvalve.c)
endif()

if(CONFIG_RASPI4B_PIXELVALVE_IRQ)
  if(NOT CONFIG_RASPI4B_PIXELVALVE OR NOT CONFIG_BCM2711_PIXELVALVE_IRQ OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B PixelValve IRQ requires PV session, generic shared router and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_pixelvalve_irq.c)
endif()

if(CONFIG_RASPI4B_HVS)
  if(NOT CONFIG_RASPI4B_HVS_RESOURCES OR NOT CONFIG_BCM2711_HVS OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HVS session requires validated resources, HVS core, firmware clock and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hvs.c)
endif()

if(CONFIG_RASPI4B_VEC)
  if(NOT CONFIG_RASPI4B_VEC_RESOURCES OR NOT CONFIG_BCM2711_VEC OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_RASPI4B_PM OR NOT CONFIG_RASPI_FIRMWARE_POWER OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B VEC session requires validated resources, VEC core, firmware clock/power and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_vec.c)
endif()

if(CONFIG_RASPI4B_DSI_NATIVE)
  if(NOT CONFIG_RASPI4B_CSI_DSI_RESOURCES OR NOT CONFIG_BCM2711_DSI OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI native provider requires validated DSI resources, generic DSI core and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_native.c)
endif()

if(CONFIG_RASPI4B_DSI)
  if(NOT CONFIG_RASPI4B_CSI_DSI_RESOURCES OR NOT CONFIG_RASPI4B_DSI_NATIVE OR
     NOT CONFIG_BCM2711_DSI OR NOT CONFIG_RASPI4B_FIRMWARE OR
     NOT CONFIG_FIRMWARE_CLOCK OR NOT CONFIG_RASPI4B_PM OR
     NOT CONFIG_RASPI_FIRMWARE_POWER OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI transaction requires validated DSI resources, native/core layers, firmware/PM/CPRMAN and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi.c)
endif()

if(CONFIG_RASPI4B_DSI_IRQ)
  if(NOT CONFIG_RASPI4B_DSI OR NOT CONFIG_BCM2711_DSI_IRQ OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI interrupt ownership requires the DSI session, generic DSI IRQ owner and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_irq.c)
endif()

if(CONFIG_RASPI4B_DSI_PANEL)
  if(NOT CONFIG_RASPI4B_DSI OR NOT CONFIG_RASPI4B_DSI_IRQ OR
     NOT CONFIG_BCM2711_DSI_PANEL OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI panel lifecycle requires DSI session/IRQ, generic panel core and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_panel.c)
endif()

if(CONFIG_RASPI4B_DSI_PANEL_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR
     NOT CONFIG_RASPI4B_CSI_DSI_RESOURCES OR NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "Pi 4B DSI panel resources require DTB, libfdt, validated DSI resources and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_panel_resources.c)
endif()

if(CONFIG_RASPI4B_DSI_PANEL_GPIO)
  if(NOT CONFIG_RASPI4B_DSI_PANEL_RESOURCES OR NOT CONFIG_RASPI4B_PINCTRL OR
     NOT CONFIG_BCM2711_PINCTRL OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI panel GPIO requires validated panel resources, pinctrl and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_panel_gpio.c)
endif()

if(CONFIG_RASPI4B_DSI_DISPLAY)
  if(NOT CONFIG_RASPI4B_DSI_PANEL OR NOT CONFIG_RASPI4B_DSI_PANEL_RESOURCES OR
     NOT CONFIG_RASPI4B_DSI_PANEL_GPIO OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI display composition requires panel lifecycle/resources/GPIO and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_display.c)
endif()

if(CONFIG_RASPI4B_DSI_PIPELINE)
  if(NOT CONFIG_RASPI4B_HVS OR NOT CONFIG_RASPI4B_PIXELVALVE OR
     NOT CONFIG_RASPI4B_DSI_DISPLAY OR NOT CONFIG_RASPI4B_PIXELVALVE_IRQ OR
     NOT CONFIG_BCM2835_FRAMEBUFFER_SURFACE OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI pipeline requires HVS, PixelValve, DSI display and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_pipeline.c)
endif()

if(CONFIG_RASPI4B_VEC_PIPELINE)
  if(NOT CONFIG_RASPI4B_HVS OR NOT CONFIG_RASPI4B_PIXELVALVE OR
     NOT CONFIG_RASPI4B_VEC OR NOT CONFIG_RASPI4B_PIXELVALVE_IRQ OR
     NOT CONFIG_BCM2835_FRAMEBUFFER_SURFACE OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B VEC pipeline requires HVS, PixelValve, VEC session, framebuffer surface and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_vec_pipeline.c)
endif()

if(CONFIG_RASPI4B_HDMI_PIPELINE)
  if(NOT CONFIG_RASPI4B_HVS OR NOT CONFIG_RASPI4B_PIXELVALVE OR
     NOT CONFIG_RASPI4B_HDMI_OBSERVE OR NOT CONFIG_RASPI4B_HDMI_CLOCKS OR
     NOT CONFIG_BCM2711_HDMI_TIMING OR NOT CONFIG_BCM2711_HDMI_PHY OR
     NOT CONFIG_BCM2711_HDMI_DDC OR NOT CONFIG_RASPBERRYPI_EDID OR
     NOT CONFIG_RASPBERRYPI_EDID_TIMING OR
     NOT CONFIG_BCM2835_FRAMEBUFFER_SURFACE OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI pipeline requires HVS, PV, HDMI observer, clocks, timing, PHY, DDC, EDID timing, surface and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_pipeline.c)
endif()

if(CONFIG_RASPI4B_HDMI_DISPLAY)
  if(NOT CONFIG_RASPI4B_HDMI_PIPELINE OR NOT CONFIG_RASPI4B_HDMI_HPD OR
     NOT CONFIG_RASPI4B_HDMI_L2 OR NOT CONFIG_BCM2711_HDMI_HPD OR
     NOT CONFIG_BCM2835_FRAMEBUFFER_SURFACE OR NOT CONFIG_BCM2835_FRAMEBUFFER_DEV OR
     NOT CONFIG_RASPI4B_PIXELVALVE_IRQ OR
     NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI display requires pipeline, HPD, L2, surface and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_display.c
                                src/raspi4b_hdmi_flip.c
                                src/raspi4b_hdmi_flip_board.c)
endif()

if(CONFIG_RASPI4B_HDMI_DISPLAY_CLI)
  if(NOT CONFIG_RASPI4B_HDMI_DISPLAY OR
     NOT CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM OR
     NOT CONFIG_ARCH_ARM64 OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B HDMI display CLI requires display service, framebuffer platform and single-core ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_hdmi_display_shell.c)
endif()

if(CONFIG_RASPI4B_DSI_PANEL_BACKLIGHT)
  if(NOT CONFIG_RASPI4B_DSI_PANEL_RESOURCES OR
     NOT CONFIG_RASPI4B_PWM_SESSION OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B DSI panel backlight requires validated panel resources, PWM session and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_dsi_panel_backlight.c)
endif()

if(CONFIG_RASPI4B_UNICAM)
  if(NOT CONFIG_RASPI4B_CSI_DSI_RESOURCES OR NOT CONFIG_RASPI4B_UNICAM_NATIVE OR
     NOT CONFIG_BCM2835_UNICAM OR NOT CONFIG_BCM2835_UNICAM_DEVICE OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_RASPI4B_PM OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B Unicam transaction requires validated resources, native/core/device layers, firmware/PM/CPRMAN and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_unicam.c)
endif()
if(CONFIG_RASPI4B_UNICAM_IRQ)
  if(NOT CONFIG_RASPI4B_UNICAM OR NOT CONFIG_BCM2835_UNICAM_IRQ OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B Unicam interrupt ownership requires controller, generic IRQ owner and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_unicam_irq.c)
endif()

if(CONFIG_RASPI4B_CAMERA_SENSOR_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BCM2835_CAMERA_SENSOR OR
     NOT CONFIG_RASPI4B_CSI_DSI_RESOURCES)
    message(FATAL_ERROR "Pi 4B camera sensor resources require DTB, sensor transport, CSI resource validation and ARM64")
  endif()
  target_sources(board PRIVATE src/raspi4b_camera_sensor_resources.c)
endif()

if(CONFIG_RASPI4B_CAMERA_PROBE)
  if(NOT CONFIG_RASPI4B_CAMERA_SENSOR_RESOURCES OR
     NOT CONFIG_BCM2835_CAMERA_SENSOR OR NOT CONFIG_RASPI4B_I2C_BOARD OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_BCM2835_FIRMWARE_GPIO OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B camera probe requires validated sensor/I2C resources, firmware GPIO, I2C board and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_camera_probe.c)
endif()

if(CONFIG_RASPI4B_CAMERA_CAPTURE)
  if(NOT CONFIG_RASPI4B_CAMERA_PROBE OR NOT CONFIG_RASPI4B_UNICAM OR
     NOT CONFIG_BCM2835_CAMERA_BUFFER_POOL OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B camera capture requires camera probe, Unicam controller and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_camera_capture.c)
endif()
if(CONFIG_RASPI4B_CAMERA_CAPTURE_DEV)
  if(NOT CONFIG_RASPI4B_CAMERA_CAPTURE OR NOT CONFIG_BCM2835_CAMERA_CAPTURE_DEV OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B camera capture device binding requires capture, generic capture device and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_camera_capture_dev.c)
endif()
if(CONFIG_RASPI4B_CAMERA_CAPTURE_SERVICE)
  if(NOT CONFIG_RASPI4B_CAMERA_CAPTURE_DEV OR NOT CONFIG_BCM2835_CAMERA_CAPTURE_DEV OR
     NOT CONFIG_BCM2835_UNICAM_STREAM OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B camera capture service requires device binding and single-core flat ARM64 hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_camera_capture_service.c)
endif()
if(CONFIG_RASPI4B_CAMERA_CAPTURE_BOOT AND
   NOT CONFIG_RASPI4B_CAMERA_CAPTURE_SERVICE)
  message(FATAL_ERROR "Pi 4B camera capture boot requires the capture service")
endif()
if(CONFIG_RASPI4B_CAMERA_CAPTURE_CLI)
  if(NOT CONFIG_RASPI4B_CAMERA_CAPTURE_SERVICE)
    message(FATAL_ERROR "Pi 4B camera shell command requires the capture service")
  endif()
  target_sources(board PRIVATE src/raspi4b_camera_capture_shell.c)
endif()
if(CONFIG_RASPI4B_V3D)
  if(NOT CONFIG_RASPI4B_V3D_RESOURCES OR NOT CONFIG_BCM2711_V3D OR
     NOT CONFIG_RASPI4B_PM OR NOT CONFIG_RASPI4B_FIRMWARE OR
     NOT CONFIG_FIRMWARE_CLOCK OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B V3D probe requires ARM64 flat hardware, PM/firmware clock and V3D resources")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d.c src/raspi4b_v3d_native.c)
endif()
if(CONFIG_RASPI4B_V3D_SELFTEST AND NOT CONFIG_RASPI4B_V3D)
  message(FATAL_ERROR "Pi 4B V3D self-test requires the V3D probe")
endif()
if(CONFIG_RASPI4B_V3D_RESET)
  if(NOT CONFIG_RASPI4B_V3D OR NOT CONFIG_BCM2711_V3D_RESET OR
     NOT CONFIG_RASPI4B_PM OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B V3D reset requires ARM64 flat hardware, PM/firmware clock and V3D probe")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d_reset.c)
endif()
if(CONFIG_RASPI4B_V3D_RESET_SELFTEST AND NOT CONFIG_RASPI4B_V3D_RESET)
  message(FATAL_ERROR "Pi 4B V3D reset self-test requires the V3D reset controller")
endif()
if(CONFIG_RASPI4B_V3D_DEVICE)
  if(NOT CONFIG_RASPI4B_V3D OR NOT CONFIG_RASPI4B_V3D_RESET OR
     NOT CONFIG_BCM2711_V3D_DEVICE OR NOT CONFIG_RASPI4B_PM OR
     NOT CONFIG_FIRMWARE_CLOCK OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B V3D device session requires ARM64 flat hardware, power/clock, reset and V3D probe")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d_device.c)
endif()
if(CONFIG_RASPI4B_V3D_DEVICE_SELFTEST AND NOT CONFIG_RASPI4B_V3D_DEVICE)
  message(FATAL_ERROR "Pi 4B V3D device self-test requires the V3D device session")
endif()
if(CONFIG_RASPI4B_V3D_IRQ)
  if(NOT CONFIG_RASPI4B_V3D_DEVICE OR NOT CONFIG_RASPI4B_V3D_RESET OR
     NOT CONFIG_BCM2711_V3D_IRQ OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B V3D IRQ requires ARM64 flat hardware and V3D device/reset")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d_irq.c)
endif()
if(CONFIG_RASPI4B_V3D_IRQ_SELFTEST AND NOT CONFIG_RASPI4B_V3D_IRQ)
  message(FATAL_ERROR "Pi 4B V3D IRQ self-test requires the V3D IRQ controller")
endif()
if(CONFIG_RASPI4B_V3D_MMU)
  if(NOT CONFIG_RASPI4B_V3D_DEVICE OR NOT CONFIG_BCM2711_V3D_MMU OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B V3D MMU requires ARM64 flat hardware and V3D device")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d_mmu.c)
endif()
if(CONFIG_RASPI4B_V3D_MMU_SELFTEST)
  if(NOT CONFIG_RASPI4B_V3D_MMU OR NOT CONFIG_RASPI4B_V3D_IRQ)
    message(FATAL_ERROR "Pi 4B V3D MMU self-test requires MMU and IRQ controllers")
  endif()
endif()
if(CONFIG_RASPI4B_V3D_CACHE)
  if(NOT CONFIG_RASPI4B_V3D_DEVICE OR NOT CONFIG_BCM2711_V3D_CACHE OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B V3D cache requires ARM64 flat hardware, V3D device and cache core")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d_cache.c)
endif()
if(CONFIG_RASPI4B_V3D_QUEUE)
  if(NOT CONFIG_RASPI4B_V3D_DEVICE OR NOT CONFIG_RASPI4B_V3D_RESET OR
     NOT CONFIG_RASPI4B_V3D_IRQ OR NOT CONFIG_RASPI4B_V3D_MMU OR
     NOT CONFIG_RASPI4B_V3D_CACHE OR NOT CONFIG_BCM2711_V3D_CACHE OR
     NOT CONFIG_BCM2711_V3D_QUEUE OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B V3D queue requires ARM64 flat hardware, reset/device, IRQ106, MMU, cache and queue core")
  endif()
  target_sources(board PRIVATE src/raspi4b_v3d_queue.c)
endif()
if(CONFIG_RASPI4B_V3D_QUEUE_SELFTEST AND NOT CONFIG_RASPI4B_V3D_QUEUE)
  message(FATAL_ERROR "Pi 4B V3D queue self-test requires the V3D queue provider")
endif()
if(CONFIG_RASPI4B_V3D_QUEUE_SELFTEST AND
   (CONFIG_RASPI4B_V3D_RESET_SELFTEST OR
    CONFIG_RASPI4B_V3D_DEVICE_SELFTEST OR
    CONFIG_RASPI4B_V3D_IRQ_SELFTEST OR
    CONFIG_RASPI4B_V3D_MMU_SELFTEST))
  message(FATAL_ERROR "Pi 4B V3D queue self-test requires exclusive V3D hardware ownership")
endif()
if(CONFIG_RASPI4B_V3D_SELFTEST AND
   (CONFIG_RASPI4B_V3D_DEVICE_SELFTEST OR CONFIG_RASPI4B_V3D_IRQ_SELFTEST OR
    CONFIG_RASPI4B_V3D_MMU_SELFTEST OR CONFIG_RASPI4B_V3D_QUEUE_SELFTEST))
  message(FATAL_ERROR "Pi 4B cached V3D probe and lifecycle self-tests are mutually exclusive")
endif()
if(CONFIG_RASPI4B_RPIVID_RESOURCES)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT)
    message(FATAL_ERROR "Pi 4B RPiVid resources require DEVICE_TREE and LIBC_FDT")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_resources.c)
endif()
if(CONFIG_RASPI4B_RPIVID)
  if(NOT CONFIG_RASPI4B_RPIVID_RESOURCES OR NOT CONFIG_BCM2711_RPIVID OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_RASPI4B_PM OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_BCM2835_MAILBOX OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid probe requires ARM64 flat hardware, firmware clock and RPiVid resources")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid.c src/raspi4b_rpivid_native.c)
endif()
if(CONFIG_RASPI4B_RPIVID_SELFTEST AND NOT CONFIG_RASPI4B_RPIVID)
  message(FATAL_ERROR "Pi 4B RPiVid self-test requires the RPiVid probe")
endif()
if(CONFIG_RASPI4B_RPIVID_DEVICE)
  if(NOT CONFIG_RASPI4B_RPIVID OR NOT CONFIG_BCM2711_RPIVID_DEVICE OR
     NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_RASPI4B_PM OR NOT CONFIG_BCM2711_CPRMAN OR
     NOT CONFIG_BCM2835_MAILBOX OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid device requires ARM64 flat hardware, firmware clock and RPiVid probe")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_device.c)
endif()
if(CONFIG_RASPI4B_RPIVID_DEVICE_SELFTEST AND
   NOT CONFIG_RASPI4B_RPIVID_DEVICE)
  message(FATAL_ERROR "Pi 4B RPiVid device self-test requires the RPiVid device")
endif()
if(CONFIG_RASPI4B_RPIVID_IRQ)
  if(NOT CONFIG_RASPI4B_RPIVID_DEVICE OR NOT CONFIG_BCM2711_RPIVID_IRQ OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid IRQ requires ARM64 flat hardware and RPiVid device/controller")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_irq.c)
endif()
if(CONFIG_RASPI4B_RPIVID_IRQ_SELFTEST AND NOT CONFIG_RASPI4B_RPIVID_IRQ)
  message(FATAL_ERROR "Pi 4B RPiVid IRQ self-test requires the RPiVid IRQ controller")
endif()
if(CONFIG_RASPI4B_RPIVID_COMMAND)
  if(NOT CONFIG_BCM2711_RPIVID_COMMAND OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid command builder requires ARM64 flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_command.c)
endif()
if(CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST AND NOT CONFIG_RASPI4B_RPIVID_COMMAND)
  message(FATAL_ERROR "Pi 4B RPiVid command self-test requires the command builder")
endif()
if(CONFIG_RASPI4B_RPIVID_PHASE1)
  if(NOT CONFIG_BCM2711_RPIVID_PHASE1 OR NOT CONFIG_RASPI4B_RPIVID_COMMAND OR
     NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_BUILD_FLAT OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid phase-1 controller requires ARM64 flat hardware and command builder")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_phase1.c)
endif()
if(CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST AND NOT CONFIG_RASPI4B_RPIVID_PHASE1)
  message(FATAL_ERROR "Pi 4B RPiVid command self-test requires the phase-1 controller")
endif()
if(CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST AND NOT CONFIG_RASPI4B_RPIVID_PHASE2)
  message(FATAL_ERROR "Pi 4B RPiVid command self-test requires the phase-2 controller")
endif()
if(CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST AND NOT CONFIG_RASPI4B_RPIVID_BUFFERS)
  message(FATAL_ERROR "Pi 4B RPiVid command self-test requires DMA buffers")
endif()
if(CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST AND NOT CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER)
  message(FATAL_ERROR "Pi 4B RPiVid command self-test requires the job runner")
endif()
if(CONFIG_RASPI4B_RPIVID_PHASE2)
  if(NOT CONFIG_BCM2711_RPIVID_PHASE2 OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid phase-2 controller requires ARM64 flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_phase2.c)
endif()
if(CONFIG_RASPI4B_RPIVID_BUFFERS)
  if(NOT CONFIG_BCM2711_RPIVID_BUFFERS OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid buffers require ARM64 flat hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_buffers.c)
endif()
if(CONFIG_RASPI4B_RPIVID_DECODE_SELFTEST)
  if(NOT CONFIG_RASPI4B_RPIVID_COMMAND OR NOT CONFIG_RASPI4B_RPIVID_PHASE1 OR
     NOT CONFIG_RASPI4B_RPIVID_PHASE2 OR NOT CONFIG_RASPI4B_RPIVID_BUFFERS OR
     NOT CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER OR
     NOT CONFIG_BCM2835_PM_WDT_GUARD OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid decode diagnostic requires full hardware stack and WDT guard")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_decode_test.c)
endif()
if(CONFIG_RASPI4B_RPIVID_DEPENDENT_DECODE_SELFTEST)
  if(NOT CONFIG_RASPI4B_RPIVID_COMMAND OR NOT CONFIG_RASPI4B_RPIVID_PHASE1 OR
     NOT CONFIG_RASPI4B_RPIVID_PHASE2 OR NOT CONFIG_RASPI4B_RPIVID_BUFFERS OR
     NOT CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER OR
     NOT CONFIG_BCM2835_PM_WDT_GUARD OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid dependent-WPP diagnostic requires full hardware stack and WDT guard")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_dependent_decode_test.c)
endif()
if(CONFIG_RASPI4B_RPIVID_TILE_DECODE_SELFTEST)
  if(NOT CONFIG_RASPI4B_RPIVID_COMMAND OR NOT CONFIG_BCM2711_RPIVID_PHASE1 OR
     NOT CONFIG_BCM2711_RPIVID_PHASE2 OR NOT CONFIG_BCM2711_RPIVID_BUFFERS OR
     NOT CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER OR
     NOT CONFIG_BCM2835_PM_WDT_GUARD OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid tile diagnostic requires full hardware stack and WDT guard")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_tile_decode_test.c)
endif()
if(CONFIG_RASPI4B_RPIVID_P_DECODE_SELFTEST)
  if(NOT CONFIG_RASPI4B_RPIVID_COMMAND OR NOT CONFIG_BCM2711_RPIVID_PHASE1 OR
     NOT CONFIG_BCM2711_RPIVID_PHASE2 OR NOT CONFIG_BCM2711_RPIVID_BUFFERS OR
     NOT CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER OR
     NOT CONFIG_BCM2835_PM_WDT_GUARD OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid IDR-to-P diagnostic requires full hardware stack and WDT guard")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_p_decode_test.c)
endif()
if(CONFIG_RASPI4B_RPIVID_B_DECODE_SELFTEST)
  if(NOT CONFIG_RASPI4B_RPIVID_COMMAND OR NOT CONFIG_BCM2711_RPIVID_PHASE1 OR
     NOT CONFIG_BCM2711_RPIVID_PHASE2 OR NOT CONFIG_BCM2711_RPIVID_BUFFERS OR
     NOT CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER OR
     NOT CONFIG_BCM2835_PM_WDT_GUARD OR NOT CONFIG_ARCH_ARM64 OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "Pi 4B RPiVid IDR-to-P-to-B diagnostic requires full hardware stack and WDT guard")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_b_decode_test.c)
endif()
if(CONFIG_RASPI4B_RPIVID_DEV)
  if(NOT CONFIG_BCM2711_RPIVID_DEV OR NOT CONFIG_RASPI4B_RPIVID)
    message(FATAL_ERROR "Pi 4B RPiVid device requires BCM2711_RPIVID_DEV")
  endif()
  target_sources(board PRIVATE src/raspi4b_rpivid_dev.c)
endif()
if(CONFIG_RASPI4B_GPIO_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_gpio_test.c)
endif()
if(CONFIG_RASPI4B_EMMC2_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_emmc2_test.c)
endif()
if(CONFIG_RASPI4B_MAILBOX_SELFTEST OR CONFIG_RASPI4B_FIRMWARE OR
   CONFIG_RASPI4B_OTP OR CONFIG_RASPI4B_PM OR CONFIG_RASPI4B_SDIO OR
   CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST OR CONFIG_RASPI4B_FRAMEBUFFER_EARLY OR
   CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM)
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
if(CONFIG_RASPI4B_PM_POWER_SESSION AND NOT CONFIG_RASPI4B_PM)
  message(FATAL_ERROR "PM power session requires RASPI4B_PM")
endif()
if(CONFIG_RASPI4B_PM_POWER_SESSION)
  target_sources(board PRIVATE src/raspi4b_pm_power.c)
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
if(CONFIG_RASPI4B_WATCHDOG_CLI)
  if(NOT CONFIG_RASPI4B_PM)
    message(FATAL_ERROR "Watchdog shell command requires Pi 4B PM watchdog support")
  endif()
  target_sources(board PRIVATE src/raspi4b_watchdog_shell.c)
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
if(CONFIG_RASPI4B_DMA_IRQ_SELFTEST AND
   (NOT CONFIG_RASPI4B_DMA_SELFTEST OR NOT CONFIG_RASPI4B_PM OR
    NOT CONFIG_BCM2835_PM_WDT_DEV OR CONFIG_SUPPRESS_INTERRUPTS))
  message(FATAL_ERROR "DMA IRQ self-test requires DMA self-test, PM watchdog and interrupts")
endif()
if(CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST AND
   NOT CONFIG_RASPI4B_DMA_IRQ_SELFTEST)
  message(FATAL_ERROR "DMA shared IRQ self-test requires DMA IRQ self-test")
endif()
if(CONFIG_RASPI4B_DMA)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_BCM2835_DMA OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "DMA discovery requires flat real-hardware build, device tree and BCM2835_DMA")
  endif()
  target_sources(board PRIVATE src/raspi4b_dma.c)
  if(CONFIG_RASPI4B_DMA_IRQ_SELFTEST)
    target_sources(board PRIVATE src/raspi4b_dma_irq.c)
  endif()
  if(CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST)
    target_sources(board PRIVATE src/raspi4b_dma_irq_shared.c)
  endif()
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
if(CONFIG_RASPI4B_CPU_FREQUENCY)
  if(NOT CONFIG_RASPI4B_FIRMWARE OR NOT CONFIG_FIRMWARE_CLOCK OR
     NOT CONFIG_BUILD_FLAT OR CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR
     CONFIG_SMP)
    message(FATAL_ERROR "CPU frequency actuator requires firmware clock, flat build and single-core real hardware")
  endif()
  target_sources(board PRIVATE src/raspi4b_cpu_frequency.c)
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
if(CONFIG_RASPI4B_PCIE_MSI_BOARD)
  if(NOT CONFIG_RASPI4B_PCIE_SELFTEST OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_ARCH_DCACHE OR NOT CONFIG_PCIE_BRCMSTB OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "PCIe MSI board adapter requires single-core real-hardware flat build with PCIe resource and controller drivers")
  endif()
  target_sources(board PRIVATE src/raspi4b_pcie_msi.c)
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
if(CONFIG_RASPI4B_THERMAL_GUARD)
  if(NOT CONFIG_RASPI4B_THERMAL_WORKER OR NOT CONFIG_RASPI4B_THERMAL)
    message(FATAL_ERROR "Thermal guard requires thermal worker and sensor")
  endif()
  target_sources(board PRIVATE src/raspi4b_thermal_guard.c
                                src/raspi4b_thermal_service.c)
endif()
if(CONFIG_RASPI4B_THERMAL_GUARD_BOOT AND NOT CONFIG_RASPI4B_THERMAL_GUARD)
  message(FATAL_ERROR "Thermal guard boot requires RASPI4B_THERMAL_GUARD")
endif()
if(CONFIG_RASPI4B_THERMAL_FREQUENCY)
  if(NOT CONFIG_RASPI4B_THERMAL_GUARD OR NOT CONFIG_RASPI4B_CPU_FREQUENCY OR
     NOT CONFIG_BCM2711_THERMAL_MONITOR)
    message(FATAL_ERROR "Thermal frequency adapter requires thermal guard, CPU frequency actuator and monitor")
  endif()
  target_sources(board PRIVATE src/raspi4b_thermal_frequency.c)
endif()
if(CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT)
  if(NOT CONFIG_RASPI4B_THERMAL_FREQUENCY OR
     CONFIG_RASPI4B_THERMAL_GUARD_BOOT)
    message(FATAL_ERROR "Thermal frequency boot requires combined policy and excludes guard-only boot")
  endif()
endif()
if(CONFIG_RASPI4B_THERMAL_CLI)
  if(NOT CONFIG_RASPI4B_THERMAL_GUARD)
    message(FATAL_ERROR "Thermal CLI requires RASPI4B_THERMAL_GUARD")
  endif()
  target_sources(board PRIVATE src/raspi4b_thermal_shell.c)
endif()
if(CONFIG_RASPI4B_RNG200)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_BCM_RNG200 OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP)
    message(FATAL_ERROR "RNG200 requires flat build, device tree, BCM_RNG200 and real hardware")
  endif()
endif()
if(CONFIG_RASPI4B_RNG200_SESSION)
  if(NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR NOT CONFIG_BUILD_FLAT OR
     NOT CONFIG_BCM_RNG200 OR NOT CONFIG_ARCH_ARM64 OR
     CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP OR CONFIG_SMP)
    message(FATAL_ERROR "RNG200 session requires ARM64 flat build, device tree, BCM_RNG200 and single-core real hardware")
  endif()
endif()
if(CONFIG_RASPI4B_RNG200_RANDOM)
  if(NOT CONFIG_RASPI4B_RNG200_SESSION OR NOT CONFIG_CHACHA20_RNG OR
     NOT CONFIG_DEVICE_TREE OR NOT CONFIG_LIBC_FDT OR
     CONFIG_DISABLE_PSEUDOFS_OPERATIONS)
    message(FATAL_ERROR "RNG200 random generator requires session, ChaCha20, DTB and pseudo-fs drivers")
  endif()
  target_sources(board PRIVATE src/raspi4b_rng200_random.c)
endif()
if(CONFIG_RASPI4B_RNG200_RANDOM_BOOT AND NOT CONFIG_RASPI4B_RNG200_RANDOM)
  message(FATAL_ERROR "RNG200 random boot requires RASPI4B_RNG200_RANDOM")
endif()
if(CONFIG_RASPI4B_RNG200_CLI)
  if(NOT CONFIG_RASPI4B_RNG200_RANDOM_BOOT)
    message(FATAL_ERROR "RNG200 shell command requires seeded random boot devices")
  endif()
  target_sources(board PRIVATE src/raspi4b_rng200_shell.c)
endif()
if(CONFIG_RASPI4B_RNG200 OR CONFIG_RASPI4B_RNG200_SESSION)
  target_sources(board PRIVATE src/raspi4b_rng200.c)
endif()
target_include_directories(board
                           PRIVATE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(board PRIVATE c mm)
