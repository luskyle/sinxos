/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_bus.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "drivers/serial/bcm2835_aux_uart.h"
#include "raspi4b_bt_resources.h"

#define RASPI4B_BT_CONSOLE_PINS 2u
#define RASPI4B_BT_PINS 4u
#define RASPI4B_BT_LEASE_PINS \
  (RASPI4B_BT_CONSOLE_PINS + RASPI4B_BT_PINS)

struct raspi4b_bt_io_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct raspi4b_bt_platform_s
{
  /* Admit exclusive/quiesced miniuart controller and mapping, verified radio
   * wiring, firmware GPIO0 power control and a continuously stable parent
   * clock for this session and every retained failure/recovery. Acquire owns
   * and enables AUX clock gate0, preserves the other AUX_ENABLES bits and
   * returns the parent rate in aux_clock_hz. It must leave BT_ON deasserted
   * (radio off). A partially successful acquire is still followed by release.
   *
   * power_on/power_off assert/deassert the board's BT_ON path and return only
   * after required power settling. Errors may have taken effect. Callbacks
   * are serialized, bounded, nonreentrant and return zero or negative errno.
   * After the bus has quiesced the radio and restored pins, release restores
   * the original AUX gate state and relinquishes controller/mapping ownership.
   * Failed release MUST retain remaining guarantees. Recovery may retry a
   * power transition whose previous result was uncertain.
   */
  int (*acquire)(void *context,
                  const struct raspi4b_bt_resources_s *resources,
                  uint32_t *aux_clock_hz);
  int (*power_on)(void *context);
  int (*power_off)(void *context);
  int (*release)(void *context);
  void *context;
};

struct raspi4b_bt_receive_s
{
  int (*initialize)(void *context, struct bcm2835_aux_uart_s *uart);
  int (*start)(void *context);
  int (*read)(void *context, uint8_t *bytes, size_t count,
              unsigned int timeout_us);
  int (*stop)(void *context);
  int (*recover)(void *context);
  void *context;
};

struct raspi4b_bt_bus_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct raspi4b_bt_io_s io; /* Platform binds to this mapping. */
  struct bcm2711_pinctrl_s *pinctrl; /* Unique shared GPIO/pin provider. */
  /* Exact original state for console GPIO14/15 in increasing pin order. */
  struct bcm2711_pin_config_s original_console[RASPI4B_BT_CONSOLE_PINS];
  /* Exact original state for BT GPIO30..33 indexed by pin - 30. */
  struct bcm2711_pin_config_s original_bt[RASPI4B_BT_PINS];
  struct raspi4b_bt_platform_s platform;
  /* Optional receive backend. When all callbacks are NULL, bt_bus_read uses
   * the original polled AUX UART path. A configured backend owns RX setup,
   * IRQ start and teardown in the documented bus lifecycle.
   */
  struct raspi4b_bt_receive_s receive;
};

struct raspi4b_bt_bus_s
{
  struct raspi4b_bt_bus_s *identity;
  struct bcm2835_aux_uart_s core; /* Private to the bus lifecycle. */
  struct bcm2711_pin_lease_s pins;
  struct raspi4b_bt_resources_s resources;
  struct raspi4b_bt_io_s io;
  struct raspi4b_bt_platform_s platform;
  struct raspi4b_bt_receive_s receive;
  uint32_t aux_clock_hz;
  int error;
  int cleanup_error;
  bool platform_started;
  bool power_attempted; /* Includes an uncertain failed power_on/off. */
  bool ready;
  bool fault;
};


/* Resident zero-initialized bus. The BSP owner serializes all calls. Order:
 * pure DTB/mapping/original pin checks -> platform acquire (radio off and AUX
 * gate enabled) -> read-only UART initialize -> whole six-pin lease -> keep
 * console GPIO14/15 ALT0 and apply BT GPIO30..33 ALT5 -> configure 8N1 at the
 * DTB maximum speed with automatic RTS/CTS -> BT_ON power_on -> publish.
 * No Bluetooth command or probe occurs during initialization.
 */
int raspi4b_bt_bus_initialize(struct raspi4b_bt_bus_s *bus,
                              const struct raspi4b_bt_bus_config_s *config);
int raspi4b_bt_bus_write(struct raspi4b_bt_bus_s *bus,
                         const uint8_t *bytes, size_t count,
                         unsigned int timeout_us);
int raspi4b_bt_bus_read(struct raspi4b_bt_bus_s *bus,
                        uint8_t *bytes, size_t count,
                        unsigned int timeout_us);

/* Quiesce/restore/uninitialize UART -> power BT off -> verify/restore/release
 * all six pins -> release the platform gate/clock/controller last. Uncertain
 * state retains the remaining resources and latches bus FAULT. Owner-only
 * recover_close retries a failed UART recovery/power-off while retaining the
 * same order; it never replays/resumes a byte transfer.
 */
int raspi4b_bt_bus_close(struct raspi4b_bt_bus_s *bus);
int raspi4b_bt_bus_recover_close(struct raspi4b_bt_bus_s *bus);
