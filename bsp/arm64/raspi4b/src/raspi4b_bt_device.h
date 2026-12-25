/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_bt_bus.h"
#include "raspi4b_bt_platform.h"
#ifdef CONFIG_RASPI4B_AUX_IRQ
#include "raspi4b_bt_aux_irq.h"
#endif

struct raspi4b_bt_device_config_s
{
  const void *fdt;
  unsigned int fdt_size;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct raspi4b_bt_io_s io;
  struct bcm2711_pinctrl_s *pinctrl;
  struct bcm2711_pin_config_s original_console[RASPI4B_BT_CONSOLE_PINS];
  struct bcm2711_pin_config_s original_bt[RASPI4B_BT_PINS];
  struct raspi4b_bt_provider_config_s provider;
  struct raspi4b_bt_receive_s receive;
};

struct raspi4b_bt_device_s
{
  struct raspi4b_bt_device_s *identity;
  struct raspi4b_bt_provider_s provider;
  struct raspi4b_bt_platform_s platform;
  struct raspi4b_bt_bus_s bus;
#ifdef CONFIG_RASPI4B_AUX_IRQ
  struct raspi4b_aux_irq_s aux_irq;
  struct raspi4b_aux_uart_irq_s aux_uart_irq;
  struct raspi4b_bt_aux_irq_s bt_aux_irq;
#endif
  bool ready;
  bool fault;
};

/* Process-wide unique Bluetooth owner. Injected form composes the real
 * provider and bus using caller-supplied pin snapshots and operations.
 * A failed bus initialization that retained state publishes a faulted device
 * so recover_close can release it; fully cleaned failures do not publish.
 */
int raspi4b_bt_device_initialize(
  struct raspi4b_bt_device_s *device,
  const struct raspi4b_bt_device_config_s *config);

/* Board-discovered form: read the current runtime FDT, require the already
 * initialized CPRMAN, prepare the unique write-capable shared pinctrl, read
 * GPIO14/15 and GPIO30..33 exactly, and bind identity AUX UART MMIO plus ARM
 * generic timer. parent_hz is the caller's continuous stability contract.
 * Enabling pinctrl writes is one-way for this board adapter lifetime.
 */
int raspi4b_bt_device_initialize_board(
  struct raspi4b_bt_device_s *device, uint32_t parent_hz);
int raspi4b_bt_device_write(struct raspi4b_bt_device_s *device,
                            const uint8_t *bytes, size_t count,
                            unsigned int timeout_us);
int raspi4b_bt_device_read(struct raspi4b_bt_device_s *device,
                           uint8_t *bytes, size_t count,
                           unsigned int timeout_us);
/* Read the same monotonic microsecond source used by UART transfer
 * deadlines. Returns ENODEV on non-ARM64/host where no timer is available.
 */
int raspi4b_bt_device_now_us(struct raspi4b_bt_device_s *device,
                             uint64_t *now_us);
int raspi4b_bt_device_close(struct raspi4b_bt_device_s *device);
int raspi4b_bt_device_recover_close(struct raspi4b_bt_device_s *device);
