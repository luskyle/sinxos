/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_bus.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "drivers/serial/pl011_uart.h"
#include "raspi4b_uart_resources.h"

struct raspi4b_uart_io_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct raspi4b_uart_platform_s
{
  /* Acquire exclusive/quiesced UARTCLK clock19 and continuously valid APB
   * clock20 control for the complete session and retained failure path.
   * Return the fixed UARTCLK rate used to program PL011. Acquire may have
   * partially succeeded on failure; release is always called afterward.
   */
  int (*acquire)(void *context,
                 const struct raspi4b_uart_resources_s *resources,
                 uint32_t *uart_clock_hz);
  int (*release)(void *context,
                 const struct raspi4b_uart_resources_s *resources);
  void *context;
};

struct raspi4b_uart_bus_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
  unsigned int uart; /* 2..5. */
  uintptr_t mmio_base;
  size_t mmio_size;
  struct raspi4b_uart_io_s io; /* Bound to the concrete PL011 mapping. */
  struct bcm2711_pinctrl_s *pinctrl; /* Unique shared GPIO/pin provider. */
  struct bcm2711_pin_config_s original[RASPI4B_UART_MAX_PINS];
  struct raspi4b_uart_platform_s platform;
};

struct raspi4b_uart_bus_s
{
  struct raspi4b_uart_bus_s *identity;
  struct pl011_uart_s uart; /* Private: clients use this lifecycle. */
  struct bcm2711_pin_lease_s pins;
  struct raspi4b_uart_resources_s resources;
  struct raspi4b_uart_io_s io;
  struct raspi4b_uart_platform_s platform;
  uint32_t uart_clock_hz;
  int error;
  int cleanup_error;
  bool platform_started;
  bool ready;
  bool fault;
};

/* Compose one validated UART2..5 resource description, the shared pinctrl,
 * the bounded polled PL011 core and an explicit clock platform contract.
 * Initialization order is DTB/original-pin validation -> platform clock
 * acquire -> read-only PL011 stopped snapshot -> whole pin lease/ALT4 apply.
 * No transfer, interrupt or DMA operation occurs and no node is registered.
 */
int raspi4b_uart_bus_initialize(struct raspi4b_uart_bus_s *bus,
                                const struct raspi4b_uart_bus_config_s *config);

/* All data operations recheck the complete pin lease before touching PL011.
 * Flow control requires the four-pin CTS/RTS route selected by the DTB.
 * A core or pin fault is retained until recover or recover_close.
 */
int raspi4b_uart_bus_configure(struct raspi4b_uart_bus_s *bus,
                               uint32_t baud_hz, bool flow_control);
int raspi4b_uart_bus_configure_format(
  struct raspi4b_uart_bus_s *bus, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format);
int raspi4b_uart_bus_write(struct raspi4b_uart_bus_s *bus,
                           const uint8_t *bytes, size_t count,
                           unsigned int timeout_us);
int raspi4b_uart_bus_tx_ready(struct raspi4b_uart_bus_s *bus);
int raspi4b_uart_bus_write_byte(struct raspi4b_uart_bus_s *bus, uint8_t byte);
int raspi4b_uart_bus_read(struct raspi4b_uart_bus_s *bus, uint8_t *bytes,
                          size_t count, unsigned int timeout_us);
int raspi4b_uart_bus_flush(struct raspi4b_uart_bus_s *bus,
                           unsigned int timeout_us);
int raspi4b_uart_bus_set_break(struct raspi4b_uart_bus_s *bus, bool enable);
int raspi4b_uart_bus_modem_status(
  struct raspi4b_uart_bus_s *bus, struct pl011_uart_modem_s *modem);
int raspi4b_uart_bus_set_rts(struct raspi4b_uart_bus_s *bus, bool asserted);

/* stop is safe to call while active and does not relinquish pins/clock.
 * restore returns the PL011 to its original stopped snapshot. recover is for
 * a repaired core-only fault while the pin/clock leases remain valid.
 */
int raspi4b_uart_bus_stop(struct raspi4b_uart_bus_s *bus);
int raspi4b_uart_bus_restore(struct raspi4b_uart_bus_s *bus);
int raspi4b_uart_bus_recover(struct raspi4b_uart_bus_s *bus);

/* Healthy close restores/uninitializes PL011, restores/releases every leased
 * pin and finally releases the clock platform. Any failed step retains the
 * resident bus for recover_close after the owner repairs the cause.
 */
int raspi4b_uart_bus_close(struct raspi4b_uart_bus_s *bus);
int raspi4b_uart_bus_recover_close(struct raspi4b_uart_bus_s *bus);
