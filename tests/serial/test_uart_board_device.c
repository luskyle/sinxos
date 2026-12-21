/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_uart_board.h"
#include "bsp/arm64/raspi4b/src/raspi4b_vpu_range.h"

#define TREE_SIZE 131072u
#define UART_BASE 0xfe201400u
#define UART_SPAN 0x800u
#define DR 0x00u
#define ECR 0x04u
#define FR 0x18u
#define IBRD 0x24u
#define FBRD 0x28u
#define LCR_H 0x2cu
#define CR 0x30u
#define IFLS 0x34u
#define FR_CTS (1u << 0)
#define FR_CLEAN 0x90u
#define FR_TXFF (1u << 5)
#define CR_RTS (1u << 11)

static uint32_t g_regs[UART_SPAN / sizeof(uint32_t)];
static struct bcm2711_gpio_s g_gpio;
static struct bcm2711_pinctrl_s g_pinctrl;
static struct bcm2711_cprman_s g_cprman;
static struct raspi4b_uart_board_s g_board;
static struct raspi4b_uart_board_config_s g_config;
static unsigned char g_source[TREE_SIZE];
static unsigned char g_tree[TREE_SIZE];
static unsigned int g_source_size;
static const void *g_fdt;
static unsigned int g_fdt_size;

static unsigned int g_enable_calls;
static unsigned int g_controller_calls;
static unsigned int g_pin_read_calls;
static unsigned int g_pin_acquire_calls;
static unsigned int g_pin_apply_calls;
static unsigned int g_pin_check_calls;
static unsigned int g_pin_restore_calls;
static unsigned int g_pin_release_calls;
static unsigned int g_clock_calls;
static unsigned int g_observe_calls;
static unsigned int g_acquire_calls;
static unsigned int g_release_calls;
static unsigned int g_relaxes;
static int g_enable_error;
static int g_controller_error;
static int g_pin_read_error;
static int g_pin_acquire_error;
static int g_pin_apply_error;
static int g_pin_check_error;
static int g_pin_restore_error;
static int g_pin_release_error;
static int g_observe_error;
static int g_acquire_error;
static int g_release_error;
static int g_clock_error;
static bool g_acquire_partial;
static bool g_pin_active;
static bool g_pin_restored;
static bool g_pin_fault;
static bool g_interrupt;
static unsigned int g_pin_count;
static uint32_t g_observed = 300000000u;
static uint32_t g_actual = 48000000u;

const void *fdt_get(void) { return g_fdt; }
unsigned int fdt_get_size(void) { return g_fdt_size; }

uint32_t getreg32(unsigned long address)
{
  assert(address >= UART_BASE && address + 4u <= UART_BASE + UART_SPAN &&
         ((address - UART_BASE) & 3u) == 0);
  return g_regs[(address - UART_BASE) / sizeof(uint32_t)];
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address >= UART_BASE && address + 4u <= UART_BASE + UART_SPAN &&
         ((address - UART_BASE) & 3u) == 0);
  unsigned int index = (unsigned int)((address - UART_BASE) /
                                      sizeof(uint32_t));
  g_regs[index] = value;
  if (((address - UART_BASE) % RASPI4B_UART_PL011_SIZE) == CR && value == 0)
    {
      g_regs[index - CR / 4 + FR / 4] = FR_CLEAN;
    }
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u);
  g_relaxes++;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int raspi4b_pinctrl_enable_writes(void)
{
  g_enable_calls++;
  return g_enable_error;
}

int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **controller)
{
  g_controller_calls++;
  if (g_controller_error < 0)
    {
      return g_controller_error;
    }
  *controller = &g_pinctrl;
  return 0;
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  g_clock_calls++;
  if (g_clock_error < 0)
    {
      return g_clock_error;
    }
  *cprman = &g_cprman;
  return 0;
}

int bcm2711_pinctrl_read(struct bcm2711_pinctrl_s *controller,
                         unsigned int pin, struct bcm2711_pin_state_s *state)
{
  assert(controller == &g_pinctrl && state != NULL && pin < 58u);
  g_pin_read_calls++;
  if (g_pin_read_error < 0)
    {
      return g_pin_read_error;
    }
  state->function = BCM2711_PIN_INPUT;
  state->pull = BCM2711_PIN_PULL_DOWN;
  state->latch_known = false;
  state->latch_value = false;
  return 0;
}

int bcm2711_pinctrl_acquire(struct bcm2711_pinctrl_s *controller,
                            struct bcm2711_pin_lease_s *lease,
                            const struct bcm2711_pin_config_s *expected,
                            unsigned int count)
{
  assert(controller == &g_pinctrl && lease != NULL && expected != NULL);
  g_pin_acquire_calls++;
  if (g_pin_acquire_error < 0)
    {
      return g_pin_acquire_error;
    }
  assert(!g_pin_active && count == g_pin_count);
  g_pin_active = true;
  g_pin_restored = false;
  g_pin_fault = false;
  lease->active = true;
  return 0;
}

int bcm2711_pinctrl_apply(struct bcm2711_pin_lease_s *lease,
                          const struct bcm2711_pin_config_s *desired,
                          unsigned int count)
{
  assert(lease != NULL && desired != NULL && count == g_pin_count);
  g_pin_apply_calls++;
  if (g_pin_apply_error < 0)
    {
      return g_pin_apply_error;
    }
  g_pin_fault = false;
  return 0;
}

int bcm2711_pinctrl_check(struct bcm2711_pin_lease_s *lease)
{
  assert(lease != NULL);
  g_pin_check_calls++;
  return g_pin_active ? g_pin_check_error : -ENOENT;
}

int bcm2711_pinctrl_restore(struct bcm2711_pin_lease_s *lease)
{
  assert(lease != NULL && g_pin_active);
  g_pin_restore_calls++;
  if (g_pin_restore_error < 0)
    {
      g_pin_fault = true;
      return g_pin_restore_error;
    }
  g_pin_restored = true;
  g_pin_fault = false;
  lease->fault = false;
  return 0;
}

int bcm2711_pinctrl_release(struct bcm2711_pin_lease_s *lease)
{
  assert(lease != NULL && g_pin_active);
  g_pin_release_calls++;
  if (g_pin_release_error < 0)
    {
      return g_pin_release_error;
    }
  if (g_pin_fault || !g_pin_restored)
    {
      return -EUCLEAN;
    }
  g_pin_active = false;
  lease->active = false;
  return 0;
}

int raspi4b_vpu_range_observe(struct bcm2711_cprman_s *cprman,
                              uint32_t minimum_hz, uint32_t maximum_hz,
                              uint32_t *observed_hz)
{
  assert(cprman == &g_cprman && observed_hz != NULL &&
         minimum_hz <= maximum_hz);
  g_observe_calls++;
  if (g_observe_error < 0)
    {
      return g_observe_error;
    }
  *observed_hz = g_observed;
  return 0;
}

int bcm2711_cprman_acquire_fixed_clock(struct bcm2711_cprman_s *cprman,
                                       unsigned int clock_id,
                                       uint32_t max_rate_hz,
                                       uint32_t *actual_hz)
{
  assert(cprman == &g_cprman && clock_id == 19u && max_rate_hz != 0 &&
         actual_hz != NULL);
  g_acquire_calls++;
  if (g_acquire_error < 0)
    {
      if (g_acquire_partial)
        {
          cprman->leased = true;
          cprman->fault = true;
        }
      return g_acquire_error;
    }
  cprman->leased = true;
  cprman->fault = false;
  *actual_hz = g_actual;
  return 0;
}

int bcm2711_cprman_release_clock(struct bcm2711_cprman_s *cprman)
{
  assert(cprman == &g_cprman && cprman->leased);
  g_release_calls++;
  if (g_release_error < 0)
    {
      cprman->leased = true;
      cprman->fault = true;
      return g_release_error;
    }
  cprman->leased = false;
  cprman->fault = false;
  return 0;
}

static void regs_reset(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  for (unsigned int uart = 0; uart < 4u; uart++)
    {
      unsigned int base = uart * (RASPI4B_UART_PL011_SIZE / sizeof(uint32_t));
      g_regs[base + IBRD / 4] = 26u;
      g_regs[base + FBRD / 4] = 3u;
      g_regs[base + LCR_H / 4] = 0x60u;
      g_regs[base + CR / 4] = 0x1000u;
      g_regs[base + IFLS / 4] = 0x12u;
      g_regs[base + FR / 4] = FR_CLEAN;
    }
}

static void state_reset(void)
{
  memset(&g_board, 0, sizeof(g_board));
  memset(&g_gpio, 0, sizeof(g_gpio));
  memset(&g_pinctrl, 0, sizeof(g_pinctrl));
  memset(&g_cprman, 0, sizeof(g_cprman));
  g_gpio.base = (volatile uint32_t *)0xfe200000u;
  g_gpio.size = BCM2711_PINCTRL_SIZE;
  g_gpio.pinctrl = &g_pinctrl;
  g_pinctrl.gpio = &g_gpio;
  g_cprman.identity = &g_cprman;
  g_cprman.base = (volatile uint32_t *)0xfe101000u;
  g_cprman.size = BCM2711_CPRMAN_MIN_SIZE;
  g_cprman.oscillator_hz = 54000000u;
  g_enable_calls = 0;
  g_controller_calls = 0;
  g_pin_read_calls = 0;
  g_pin_acquire_calls = 0;
  g_pin_apply_calls = 0;
  g_pin_check_calls = 0;
  g_pin_restore_calls = 0;
  g_pin_release_calls = 0;
  g_clock_calls = 0;
  g_observe_calls = 0;
  g_acquire_calls = 0;
  g_release_calls = 0;
  g_relaxes = 0;
  g_enable_error = 0;
  g_controller_error = 0;
  g_pin_read_error = 0;
  g_pin_acquire_error = 0;
  g_pin_apply_error = 0;
  g_pin_check_error = 0;
  g_pin_restore_error = 0;
  g_pin_release_error = 0;
  g_observe_error = 0;
  g_acquire_error = 0;
  g_release_error = 0;
  g_clock_error = 0;
  g_acquire_partial = false;
  g_pin_active = false;
  g_pin_restored = false;
  g_pin_fault = false;
  g_interrupt = false;
  g_observed = 300000000u;
  g_actual = 48000000u;
  regs_reset();
}

static int node(const char *path)
{
  int result = fdt_path_offset(g_tree, path);
  assert(result >= 0);
  return result;
}

static uint32_t get_u32(int offset, const char *name)
{
  int length = 0;
  const fdt32_t *value = fdt_getprop(g_tree, offset, name, &length);
  assert(value != NULL && length == 4);
  return fdt32_to_cpu(*value);
}

static void fresh_tree(void)
{
  memset(g_tree, 0, sizeof(g_tree));
  assert(fdt_open_into(g_source, g_tree, sizeof(g_tree)) == 0);
  g_fdt = g_tree;
  g_fdt_size = fdt_totalsize(g_tree);
}

static void make_flow_tree(void)
{
  fresh_tree();
  int serial = node("/soc/serial@7e201400");
  int flow = node("/soc/gpio@7e200000/uart2-flow");
  fdt32_t encoded = cpu_to_fdt32(get_u32(flow, "phandle"));
  assert(fdt_setprop(g_tree, serial, "pinctrl-0", &encoded,
                     sizeof(encoded)) == 0);
  g_fdt_size = fdt_totalsize(g_tree);
}

static struct raspi4b_uart_board_config_s make_config(unsigned int uart)
{
  return (struct raspi4b_uart_board_config_s)
    {
      .fdt = g_tree,
      .fdt_size = fdt_totalsize(g_tree),
      .uart = uart,
      .cprman = &g_cprman,
      .maximum_uart_hz = 48000000u,
      .apb_minimum_hz = 250000000u,
      .apb_maximum_hz = 500000000u
    };
}

static void reset_success(unsigned int uart, bool flow)
{
  if (flow)
    {
      make_flow_tree();
      g_pin_count = 4u;
    }
  else
    {
      fresh_tree();
      g_pin_count = 2u;
    }
  state_reset();
  g_config = make_config(uart);
}

int main(int argc, char **argv)
{
  assert(argc >= 2);
  FILE *input = fopen(argv[1], "rb");
  assert(input != NULL);
  g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source), input);
  assert(g_source_size > 0 && fclose(input) == 0 &&
         fdt_check_full(g_source, g_source_size) == 0);

  reset_success(2u, false);
  assert(raspi4b_uart_board_initialize(NULL, &g_config) == -EINVAL);
  assert(raspi4b_uart_board_initialize(&g_board, NULL) == -EINVAL);
  g_config.fdt = NULL;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);
  g_config = make_config(2u); g_config.uart = 1u;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);
  g_config = make_config(2u); g_config.cprman = NULL;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);
  g_config = make_config(2u); g_config.maximum_uart_hz = 0;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);
  g_config = make_config(2u); g_config.apb_minimum_hz = 0;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);
  g_config = make_config(2u); g_config.apb_minimum_hz = 500000001u;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);
  assert(g_enable_calls == 0 && g_regs[CR / 4] == 0x1000u);

  memset(&g_board, 0, sizeof(g_board));
  struct raspi4b_uart_board_status_s status, untouched;
  memset(&status, 0xaa, sizeof(status));
  untouched = status;
  assert(raspi4b_uart_board_status(NULL, &status) == -ENODEV);
  assert(raspi4b_uart_board_status(&g_board, NULL) == -EINVAL);
  assert(raspi4b_uart_board_status(&g_board, &status) == -ENODEV);
  assert(memcmp(&status, &untouched, sizeof(status)) == 0);
  struct pl011_uart_modem_s modem = { true, true, false };
  assert(raspi4b_uart_board_modem_status(NULL, &modem) == -ENODEV);
  assert(raspi4b_uart_board_set_rts(NULL, true) == -ENODEV);
  assert(raspi4b_uart_board_modem_status(&g_board, &modem) == -ENODEV);
  assert(raspi4b_uart_board_set_rts(&g_board, true) == -ENODEV);

  reset_success(2u, false);
  int serial = node("/soc/serial@7e201400");
  assert(fdt_setprop_string(g_tree, serial, "status", "disabled") == 0);
  g_config.fdt_size = fdt_totalsize(g_tree);
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -ENODEV);
  assert(g_enable_calls == 0);

  reset_success(2u, false);
  g_enable_error = -EBUSY;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EBUSY);
  assert(g_board.identity == NULL);
  reset_success(2u, false);
  g_controller_error = -ENODEV;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -ENODEV);
  reset_success(2u, false);
  g_gpio.base = (volatile uint32_t *)0xfe200100u;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);
  reset_success(2u, false);
  g_pin_read_error = -EIO;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EIO);
  assert(g_board.identity == NULL);
  reset_success(2u, false);
  g_cprman.identity = NULL;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL);

  reset_success(2u, false);
  g_acquire_error = -EIO;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EIO);
  assert(g_board.identity == NULL && g_acquire_calls == 1 &&
         g_release_calls == 0 && g_pin_acquire_calls == 0);

  reset_success(2u, false);
  g_acquire_error = -EUCLEAN;
  g_acquire_partial = true;
  g_release_error = -EIO;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EUCLEAN);
  assert(g_board.identity == &g_board && g_board.ready && g_board.fault &&
         g_board.last_error == -EUCLEAN && g_cprman.leased);
  g_release_error = 0;
  assert(raspi4b_uart_board_recover_close(&g_board) == 0);
  assert(g_board.identity == NULL && !g_cprman.leased);

  reset_success(2u, false);
  g_pin_apply_error = -EIO;
  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EUCLEAN);
  assert(g_board.identity == &g_board && g_board.fault && g_pin_active &&
         g_cprman.leased);
  g_pin_check_error = 0;
  g_pin_apply_error = 0;
  assert(raspi4b_uart_board_recover_close(&g_board) == 0);
  assert(!g_pin_active && !g_cprman.leased);

  reset_success(2u, false);
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == 0);
  assert(g_board.ready && !g_board.fault && g_board.uart == 2u &&
         g_board.clock.acquired && g_board.clock.acquired_uart_hz == 48000000u &&
         g_board.clock.observed_apb_hz == 300000000u &&
         g_pin_acquire_calls == 1 && g_pin_apply_calls == 1 &&
         g_acquire_calls == 1 && g_observe_calls == 2);
  assert(g_regs[CR / 4] == 0x1000u && g_pin_count == 2u);
  assert(raspi4b_uart_board_status(&g_board, &status) == 0);
  assert(status.uart == 2u && status.ready && !status.active &&
         status.acquired && !status.fault && status.last_error == 0 &&
         status.uart_clock_hz == 48000000u &&
         status.apb_observed_hz == 300000000u && status.baud_hz == 0);
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EBUSY);
  assert(raspi4b_uart_board_recover_close(&g_board) == -EINVAL);

  assert(raspi4b_uart_board_configure(&g_board, 115200u, false) == 0);
  assert(g_regs[CR / 4] == 0x301u);
  assert(raspi4b_uart_board_configure(&g_board, 115200u, true) == -ENOTSUP);
  assert(!g_board.fault);
  unsigned int checks = g_pin_check_calls;
  assert(raspi4b_uart_board_modem_status(&g_board, &modem) == -ENOTSUP &&
         modem.cts && modem.rts && !modem.rts_known &&
         g_pin_check_calls == checks);
  assert(raspi4b_uart_board_modem_status(&g_board, NULL) == -EINVAL);
  assert(raspi4b_uart_board_set_rts(&g_board, true) == -ENOTSUP &&
         !g_board.fault && g_pin_check_calls == checks &&
         g_regs[CR / 4] == 0x301u);
  uint8_t byte = 'Z';
  assert(raspi4b_uart_board_write(&g_board, &byte, 1, 1000) == 0);
  assert(g_regs[DR / 4] == 'Z');
  assert(raspi4b_uart_board_tx_ready(&g_board) == 1);
  g_regs[FR / 4] = FR_CLEAN | FR_TXFF;
  assert(raspi4b_uart_board_tx_ready(&g_board) == 0 &&
         raspi4b_uart_board_write_byte(&g_board, 'Q') == -EAGAIN);
  g_regs[FR / 4] = FR_CLEAN;
  assert(raspi4b_uart_board_tx_ready(&g_board) == 1 &&
         raspi4b_uart_board_write_byte(&g_board, 'Q') == 0 &&
         g_regs[DR / 4] == 'Q');
  g_regs[FR / 4] = 0x80u;
  g_regs[DR / 4] = 'R';
  byte = 0;
  assert(raspi4b_uart_board_read(&g_board, &byte, 1, 1000) == 0);
  assert(byte == 'R');
  g_regs[FR / 4] = FR_CLEAN;
  assert(raspi4b_uart_board_flush(&g_board, 1000) == 0);
  assert(raspi4b_uart_board_status(&g_board, &status) == 0);
  assert(status.active && status.baud_hz == 115200u &&
         status.actual_baud_hz == 115176u);

  unsigned int reads = g_pin_check_calls;
  g_interrupt = true;
  assert(raspi4b_uart_board_configure(&g_board, 230400u, false) == -EPERM);
  assert(raspi4b_uart_board_tx_ready(&g_board) == -EPERM);
  assert(raspi4b_uart_board_write_byte(&g_board, 'x') == -EPERM);
  assert(raspi4b_uart_board_write(&g_board, &byte, 1, 10) == -EPERM);
  assert(raspi4b_uart_board_read(&g_board, &byte, 1, 10) == -EPERM);
  assert(raspi4b_uart_board_flush(&g_board, 10) == -EPERM);
  assert(raspi4b_uart_board_modem_status(&g_board, &modem) == -EPERM);
  assert(raspi4b_uart_board_set_rts(&g_board, true) == -EPERM);
  assert(raspi4b_uart_board_stop(&g_board) == -EPERM);
  assert(raspi4b_uart_board_restore(&g_board) == -EPERM);
  assert(raspi4b_uart_board_recover(&g_board) == -EPERM);
  assert(raspi4b_uart_board_close(&g_board) == -EPERM);
  assert(g_pin_check_calls == reads);
  g_interrupt = false;

  assert(raspi4b_uart_board_stop(&g_board) == 0);
  assert(raspi4b_uart_board_restore(&g_board) == 0);
  assert(g_regs[CR / 4] == 0x1000u && g_pin_active && g_cprman.leased);
  assert(raspi4b_uart_board_close(&g_board) == 0);
  assert(g_board.identity == NULL && !g_pin_active && !g_cprman.leased &&
         g_pin_restore_calls == 1 && g_pin_release_calls == 1);

  reset_success(2u, true);
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == 0 &&
         g_pin_count == 4u);
  modem = (struct pl011_uart_modem_s){ true, true, false };
  assert(raspi4b_uart_board_modem_status(&g_board, &modem) == -EINVAL &&
         raspi4b_uart_board_set_rts(&g_board, true) == -EINVAL &&
         !g_board.fault);
  assert(raspi4b_uart_board_configure(&g_board, 115200u, false) == 0);
  g_regs[FR / 4] = FR_CLEAN | FR_CTS;
  checks = g_pin_check_calls;
  assert(raspi4b_uart_board_modem_status(&g_board, &modem) == 0 &&
         modem.cts && !modem.rts && modem.rts_known &&
         g_pin_check_calls == checks + 1u);
  assert(raspi4b_uart_board_set_rts(&g_board, true) == 0 &&
         (g_regs[CR / 4] & CR_RTS) != 0 &&
         g_pin_check_calls == checks + 2u);
  assert(raspi4b_uart_board_modem_status(&g_board, &modem) == 0 &&
         modem.cts && modem.rts && modem.rts_known &&
         g_pin_check_calls == checks + 3u);
  assert(raspi4b_uart_board_set_rts(&g_board, false) == 0 &&
         (g_regs[CR / 4] & CR_RTS) == 0 &&
         g_pin_check_calls == checks + 4u);
  assert(raspi4b_uart_board_stop(&g_board) == 0 && g_regs[CR / 4] == 0);
  assert(raspi4b_uart_board_configure(&g_board, 115200u, true) == 0 &&
         g_regs[CR / 4] == 0xc301u);
  g_regs[FR / 4] = FR_CLEAN | FR_TXFF;
  assert(raspi4b_uart_board_write(&g_board, &byte, 1, 2) == -ETIMEDOUT);
  assert(g_board.fault && g_board.bus.fault && g_board.bus.uart.fault &&
         g_cprman.leased && g_pin_active);
  assert(raspi4b_uart_board_recover(&g_board) == 0);
  assert(!g_board.fault && !g_board.bus.fault && g_board.ready);
  assert(raspi4b_uart_board_configure(&g_board, 115200u, false) == 0);
  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_board_modem_status(&g_board, &modem) == -EUCLEAN &&
         g_board.fault && g_board.bus.fault);
  g_pin_check_error = 0;
  assert(raspi4b_uart_board_recover(&g_board) == 0 && !g_board.fault);
  assert(raspi4b_uart_board_configure(&g_board, 115200u, false) == 0);
  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_board_set_rts(&g_board, true) == -EUCLEAN &&
         g_board.fault && g_board.bus.fault &&
         g_regs[CR / 4] == 0x301u);
  g_pin_check_error = 0;
  assert(raspi4b_uart_board_recover(&g_board) == 0 && !g_board.fault);
  assert(raspi4b_uart_board_configure(&g_board, 115200u, true) == 0);
  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_board_write(&g_board, &byte, 1, 100) == -EUCLEAN);
  assert(g_board.fault && g_board.bus.fault);
  assert(raspi4b_uart_board_recover(&g_board) == -EUCLEAN);
  g_pin_check_error = 0;
  assert(raspi4b_uart_board_recover_close(&g_board) == 0);
  assert(!g_pin_active && !g_cprman.leased);

  reset_success(2u, false);
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == 0);
  assert(raspi4b_uart_board_configure(&g_board, 115200u, false) == 0);
  g_release_error = -EIO;
  assert(raspi4b_uart_board_close(&g_board) == -EUCLEAN);
  assert(g_board.identity == &g_board && g_board.fault &&
         g_board.last_error == -EUCLEAN && g_cprman.leased &&
         g_board.clock.fault);
  assert(raspi4b_uart_board_recover(&g_board) == -EUCLEAN);
  g_release_error = 0;
  assert(raspi4b_uart_board_recover_close(&g_board) == 0);
  assert(g_board.identity == NULL && !g_cprman.leased);

  reset_success(3u, false);
  assert(raspi4b_uart_board_initialize_board(&g_board, 3u, 48000000u,
                                              250000000u, 500000000u) == 0);
  assert(g_clock_calls == 1 && g_board.uart == 3u && g_board.ready &&
         raspi4b_uart_board_close(&g_board) == 0);
  reset_success(3u, false);
  g_clock_error = -ENODEV;
  assert(raspi4b_uart_board_initialize_board(&g_board, 3u, 48000000u,
                                              250000000u, 500000000u) ==
         -ENODEV && g_board.identity == NULL);

  reset_success(2u, false);
  struct raspi4b_uart_clock_s shared_clock;
  memset(&shared_clock, 0, sizeof(shared_clock));
  assert(raspi4b_uart_clock_initialize(&shared_clock, &g_cprman,
                                       48000000u, 250000000u,
                                       500000000u) == 0);
  g_config.shared_clock = &shared_clock;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == 0);
  assert(g_board.clock_state == &shared_clock && shared_clock.acquired &&
         shared_clock.acquired_mask == 0x01u && shared_clock.cprman_held &&
         g_cprman.leased);
  assert(raspi4b_uart_board_status(&g_board, &status) == 0 &&
         status.uart_clock_hz == 48000000u && status.acquired);
  assert(raspi4b_uart_board_close(&g_board) == 0 &&
         !shared_clock.acquired && shared_clock.acquired_mask == 0 &&
         !shared_clock.cprman_held && !g_cprman.leased);

  reset_success(2u, false);
  g_config.shared_clock = &shared_clock;
  shared_clock.maximum_uart_hz = 24000000u;
  assert(raspi4b_uart_board_initialize(&g_board, &g_config) == -EINVAL &&
         g_board.identity == NULL);

  puts("Pi 4B PL011 UART board provider tests passed.");
  return 0;
}
