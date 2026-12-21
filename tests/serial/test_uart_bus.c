/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_uart_bus.h"

#define TREE_SIZE 131072u
#define CAPACITY 32u

#define DR 0x00u
#define ECR 0x04u
#define FR 0x18u
#define IBRD 0x24u
#define FBRD 0x28u
#define LCR_H 0x2cu
#define CR 0x30u
#define IFLS 0x34u
#define IMSC 0x38u
#define DMACR 0x48u

#define FR_BUSY (1u << 3)
#define FR_RXFE (1u << 4)
#define FR_TXFF (1u << 5)
#define FR_TXFE (1u << 7)
#define LCR_FEN (1u << 4)
#define CR_RTS (1u << 11)

struct pl011_model_s
{
  uint32_t regs[0x4c / 4];
  uint32_t rx[CAPACITY];
  uint8_t transmitted[CAPACITY];
  unsigned int rx_count;
  unsigned int tx_count;
  unsigned int transmitted_count;
  unsigned int reads;
  unsigned int writes;
  unsigned int relaxes;
  uint64_t now;
  int fail_read_offset;
  int fail_read_count;
  int fail_write_offset;
  int fail_write_count;
  uint32_t rsr;
  uint32_t extra_fr_bits;
  bool cts;
  bool force_busy;
  bool interrupt;
};

static struct pl011_model_s g_uart;
static struct raspi4b_uart_bus_s g_bus;
static struct raspi4b_uart_bus_config_s g_config;
static struct bcm2711_gpio_s g_gpio;
static struct bcm2711_pinctrl_s g_pinctrl;
static struct raspi4b_uart_io_s g_io;
static struct raspi4b_uart_platform_s g_platform;
static unsigned char g_source[TREE_SIZE];
static unsigned char g_tree[TREE_SIZE];
static unsigned int g_source_size;

static unsigned int g_pin_acquire_calls;
static unsigned int g_pin_apply_calls;
static unsigned int g_pin_check_calls;
static unsigned int g_pin_restore_calls;
static unsigned int g_pin_release_calls;
static int g_pin_acquire_error;
static int g_pin_apply_error;
static int g_pin_check_error;
static int g_pin_restore_error;
static int g_pin_release_error;
static unsigned int g_pin_count;
static struct bcm2711_pin_config_s g_pin_original[4];
static struct bcm2711_pin_config_s g_pin_desired[4];
static bool g_pin_active;
static bool g_pin_applied;
static bool g_pin_restored;
static bool g_pin_fault;

static unsigned int g_platform_acquire_calls;
static unsigned int g_platform_release_calls;
static int g_platform_acquire_error;
static int g_platform_release_error;
static bool g_platform_partial;
static bool g_platform_held;
static uint32_t g_platform_clock_hz;
static struct raspi4b_uart_resources_s g_platform_resources;

bool up_interrupt_context(void)
{
  return g_uart.interrupt;
}

static void model_reset(void)
{
  memset(&g_uart, 0, sizeof(g_uart));
  g_uart.regs[IBRD / 4] = 26u;
  g_uart.regs[FBRD / 4] = 3u;
  g_uart.regs[LCR_H / 4] = 0x60u;
  g_uart.regs[CR / 4] = 0x1000u;
  g_uart.regs[IFLS / 4] = 0x12u;
  g_uart.now = 100u;
  g_uart.fail_read_offset = -1;
  g_uart.fail_write_offset = -1;
  g_uart.cts = true;
}

static int model_read(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &g_uart && value != NULL && offset <= DMACR &&
         (offset & 3u) == 0);
  g_uart.reads++;
  if (g_uart.fail_read_count != 0 &&
      g_uart.fail_read_offset == (int)offset)
    {
      if (g_uart.fail_read_count > 0)
        {
          g_uart.fail_read_count--;
        }
      return -EIO;
    }
  if (offset == DR)
    {
      assert(g_uart.rx_count != 0);
      *value = g_uart.rx[0];
      memmove(g_uart.rx, g_uart.rx + 1,
              --g_uart.rx_count * sizeof(g_uart.rx[0]));
    }
  else if (offset == ECR)
    {
      *value = g_uart.rsr;
    }
  else if (offset == FR)
    {
      uint32_t frame = g_uart.extra_fr_bits;
      if (g_uart.cts)
        {
          frame |= 1u;
        }
      if (g_uart.force_busy || g_uart.tx_count != 0)
        {
          frame |= FR_BUSY;
        }
      if (g_uart.rx_count == 0)
        {
          frame |= FR_RXFE;
        }
      if (g_uart.tx_count != 0)
        {
          frame |= FR_TXFF;
        }
      else
        {
          frame |= FR_TXFE;
        }
      *value = frame;
    }
  else
    {
      *value = g_uart.regs[offset / 4];
    }
  return 0;
}

static int model_write(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &g_uart && offset <= DMACR && (offset & 3u) == 0);
  g_uart.writes++;
  if (g_uart.fail_write_count != 0 &&
      g_uart.fail_write_offset == (int)offset)
    {
      if (g_uart.fail_write_count > 0)
        {
          g_uart.fail_write_count--;
        }
      return -EIO;
    }
  if (offset == DR)
    {
      uint32_t cr = g_uart.regs[CR / 4];
      assert((cr & 0x301u) == 0x301u);
      assert((cr & (1u << 15)) == 0 || g_uart.cts);
      assert(g_uart.tx_count < CAPACITY);
      g_uart.transmitted[g_uart.transmitted_count] = (uint8_t)value;
      g_uart.transmitted_count++;
    }
  else if (offset == ECR)
    {
      assert(value == 0);
      g_uart.rsr = 0;
    }
  else
    {
      if (offset == LCR_H &&
          ((g_uart.regs[LCR_H / 4] ^ value) & LCR_FEN) != 0)
        {
          g_uart.rx_count = 0;
          g_uart.tx_count = 0;
        }
      g_uart.regs[offset / 4] = value;
    }
  return 0;
}

static void model_barrier(void *context)
{
  assert(context == &g_uart);
}

static uint64_t model_now(void *context)
{
  assert(context == &g_uart);
  return g_uart.now;
}

static void model_relax(void *context)
{
  assert(context == &g_uart);
  g_uart.relaxes++;
  g_uart.now++;
}

static void push_rx(uint32_t word)
{
  assert(g_uart.rx_count < CAPACITY);
  g_uart.rx[g_uart.rx_count++] = word;
}

int bcm2711_pinctrl_acquire(struct bcm2711_pinctrl_s *controller,
                            struct bcm2711_pin_lease_s *lease,
                            const struct bcm2711_pin_config_s *expected,
                            unsigned int count)
{
  assert(controller == &g_pinctrl && lease != NULL && expected != NULL);
  assert(g_platform_held);
  assert(g_uart.reads != 0 && g_uart.writes == 0);
  g_pin_acquire_calls++;
  if (g_pin_acquire_error < 0)
    {
      return g_pin_acquire_error;
    }
  assert(!g_pin_active && count == g_pin_count && count >= 2u && count <= 4u);
  memcpy(g_pin_original, expected, count * sizeof(expected[0]));
  g_pin_active = true;
  g_pin_fault = false;
  g_pin_restored = false;
  lease->controller = controller;
  lease->count = count;
  lease->active = true;
  return 0;
}

int bcm2711_pinctrl_apply(struct bcm2711_pin_lease_s *lease,
                          const struct bcm2711_pin_config_s *desired,
                          unsigned int count)
{
  assert(lease == &g_bus.pins && desired != NULL && count == g_pin_count);
  g_pin_apply_calls++;
  if (g_pin_apply_error < 0)
    {
      g_pin_fault |= g_pin_apply_error == -EUCLEAN;
      return g_pin_apply_error;
    }
  memcpy(g_pin_desired, desired, count * sizeof(desired[0]));
  g_pin_applied = true;
  return 0;
}

int bcm2711_pinctrl_check(struct bcm2711_pin_lease_s *lease)
{
  assert(lease == &g_bus.pins);
  g_pin_check_calls++;
  if (g_pin_check_error < 0)
    {
      g_pin_fault |= g_pin_check_error == -EUCLEAN;
      return g_pin_check_error;
    }
  return g_pin_active ? 0 : -ENOENT;
}

int bcm2711_pinctrl_restore(struct bcm2711_pin_lease_s *lease)
{
  assert(lease == &g_bus.pins && g_pin_active);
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
  assert(lease == &g_bus.pins && g_pin_active);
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

static int platform_acquire(void *context,
                            const struct raspi4b_uart_resources_s *resources,
                            uint32_t *clock_hz)
{
  assert(context == &g_platform && resources != NULL && clock_hz != NULL);
  g_platform_acquire_calls++;
  g_platform_resources = *resources;
  if (g_platform_acquire_error < 0)
    {
      g_platform_held = g_platform_partial;
      return g_platform_acquire_error;
    }
  g_platform_held = true;
  *clock_hz = g_platform_clock_hz;
  return 0;
}

static int platform_release(void *context,
                            const struct raspi4b_uart_resources_s *resources)
{
  assert(context == &g_platform);
  assert(resources != NULL && resources->uart == g_platform_resources.uart &&
         resources->clock_id == g_platform_resources.clock_id &&
         resources->apb_clock_id == g_platform_resources.apb_clock_id);
  g_platform_release_calls++;
  if (g_platform_release_error < 0)
    {
      return g_platform_release_error;
    }
  g_platform_held = false;
  return 0;
}

static void state_reset(void)
{
  memset(&g_bus, 0, sizeof(g_bus));
  memset(&g_gpio, 0, sizeof(g_gpio));
  memset(&g_pinctrl, 0, sizeof(g_pinctrl));
  memset(&g_platform_resources, 0, sizeof(g_platform_resources));
  g_gpio.base = (volatile uint32_t *)0xfe200000u;
  g_gpio.size = BCM2711_PINCTRL_SIZE;
  g_gpio.pinctrl = &g_pinctrl;
  g_pinctrl.gpio = &g_gpio;
  g_pin_acquire_calls = 0;
  g_pin_apply_calls = 0;
  g_pin_check_calls = 0;
  g_pin_restore_calls = 0;
  g_pin_release_calls = 0;
  g_pin_acquire_error = 0;
  g_pin_apply_error = 0;
  g_pin_check_error = 0;
  g_pin_restore_error = 0;
  g_pin_release_error = 0;
  g_pin_active = false;
  g_pin_applied = false;
  g_pin_restored = false;
  g_pin_fault = false;
  g_platform_acquire_calls = 0;
  g_platform_release_calls = 0;
  g_platform_acquire_error = 0;
  g_platform_release_error = 0;
  g_platform_partial = false;
  g_platform_held = false;
  g_platform_clock_hz = 48000000u;
  g_io = (struct raspi4b_uart_io_s)
    { model_read, model_write, model_barrier, model_now, model_relax,
      &g_uart };
  g_platform = (struct raspi4b_uart_platform_s)
    { platform_acquire, platform_release, &g_platform };
  model_reset();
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
}

static void make_uart2_flow_tree(void)
{
  fresh_tree();
  int serial = node("/soc/serial@7e201400");
  int flow = node("/soc/gpio@7e200000/uart2-flow");
  fdt32_t encoded = cpu_to_fdt32(get_u32(flow, "phandle"));
  assert(fdt_setprop(g_tree, serial, "pinctrl-0", &encoded,
                     sizeof(encoded)) == 0);
}

static struct raspi4b_uart_bus_config_s make_config(unsigned int uart,
                                                     uintptr_t base)
{
  struct raspi4b_uart_bus_config_s config = { 0 };
  unsigned int first_pin = (uart - 2u) * 4u;
  unsigned int count = (uart == 2u && g_pin_count == 4u) ? 4u : 2u;
  config.fdt = g_tree;
  config.fdt_size = fdt_totalsize(g_tree);
  config.uart = uart;
  config.mmio_base = base;
  config.mmio_size = RASPI4B_UART_PL011_SIZE;
  config.io = g_io;
  config.pinctrl = &g_pinctrl;
  config.platform = g_platform;
  for (unsigned int i = 0; i < count; i++)
    {
      config.original[i].pin = first_pin + i;
      config.original[i].state.function = BCM2711_PIN_INPUT;
      config.original[i].state.pull = BCM2711_PIN_PULL_DOWN;
    }
  return config;
}

static void reset_success(unsigned int uart, bool flow)
{
  if (uart == 2u && flow)
    {
      make_uart2_flow_tree();
      g_pin_count = 4u;
    }
  else
    {
      fresh_tree();
      g_pin_count = 2u;
    }
  state_reset();
  g_config = make_config(uart, 0xfe201400u + (uart - 2u) * 0x200u);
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
  assert(raspi4b_uart_bus_close(&g_bus) == -ENODEV);
  assert(raspi4b_uart_bus_recover_close(&g_bus) == -ENODEV);
  assert(raspi4b_uart_bus_initialize(NULL, &g_config) == -EINVAL);
  assert(raspi4b_uart_bus_initialize(&g_bus, NULL) == -EINVAL);
  g_config.fdt = NULL;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u); g_config.uart = 1u;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u); g_config.uart = 6u;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u); g_config.mmio_base++;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u); g_config.pinctrl = NULL;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u); g_config.io.now_us = NULL;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u); g_config.platform.release = NULL;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u);
  g_config.original[0].pin = 57u;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u);
  g_config.original[1].state.pull = BCM2711_PIN_PULL_DOWN + 1u;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  g_config = make_config(2u, 0xfe201400u);
  g_config.original[1].state.function = BCM2711_PIN_OUTPUT;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EINVAL);
  assert(g_platform_acquire_calls == 0 && g_pin_acquire_calls == 0 &&
         g_uart.reads == 0 && g_uart.writes == 0);

  g_uart.interrupt = true;
  g_config = make_config(2u, 0xfe201400u);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EPERM);
  g_uart.interrupt = false;

  reset_success(2u, false);
  g_config.mmio_base = 0xfe201400u;
  fresh_tree();
  int serial = node("/soc/serial@7e201400");
  assert(fdt_setprop_string(g_tree, serial, "status", "disabled") == 0);
  g_config.fdt = g_tree;
  g_config.fdt_size = fdt_totalsize(g_tree);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -ENODEV);
  assert(g_platform_acquire_calls == 0);

  reset_success(2u, false);
  g_platform_acquire_error = -EIO;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EIO);
  assert(g_platform_acquire_calls == 1 && g_platform_release_calls == 1);
  assert(g_bus.identity == NULL && g_pin_acquire_calls == 0);

  reset_success(2u, false);
  g_platform_acquire_error = -EUCLEAN;
  g_platform_partial = true;
  g_platform_release_error = -EIO;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EUCLEAN);
  assert(g_bus.identity == &g_bus && g_bus.fault &&
         g_bus.cleanup_error == -EIO && g_platform_held);
  g_platform_release_error = 0;
  assert(raspi4b_uart_bus_recover_close(&g_bus) == 0);
  assert(!g_platform_held && g_bus.identity == NULL);

  reset_success(2u, false);
  g_uart.force_busy = true;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EBUSY);
  assert(g_platform_acquire_calls == 1 && g_platform_release_calls == 1 &&
         g_pin_acquire_calls == 0 && g_bus.identity == NULL);

  reset_success(2u, false);
  g_pin_acquire_error = -EBUSY;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EBUSY);
  assert(g_platform_release_calls == 1 && !g_platform_held &&
         g_bus.identity == NULL);

  reset_success(2u, false);
  g_pin_apply_error = -EIO;
  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EUCLEAN);
  assert(g_bus.identity == &g_bus && g_bus.fault && g_pin_active &&
         g_platform_held && g_bus.uart.identity == NULL);
  g_pin_check_error = 0;
  g_pin_apply_error = 0;
  assert(raspi4b_uart_bus_recover_close(&g_bus) == 0);
  assert(!g_pin_active && !g_platform_held && g_bus.identity == NULL);

  reset_success(2u, false);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == 0);
  assert(g_bus.ready && !g_bus.fault && g_bus.uart.ready &&
         g_bus.uart_clock_hz == 48000000u && g_platform_held &&
         g_platform_resources.uart == 2u &&
         g_platform_resources.clock_id == 19u &&
         g_platform_resources.apb_clock_id == 20u);
  assert(g_platform_acquire_calls == 1 && g_pin_acquire_calls == 1 &&
         g_pin_apply_calls == 1 && g_pin_count == 2u &&
         g_pin_original[0].pin == 0u && g_pin_desired[0].pin == 0u &&
         g_pin_desired[0].state.function == BCM2711_PIN_ALT4 &&
         g_pin_desired[0].state.pull == BCM2711_PIN_PULL_NONE &&
         g_pin_desired[1].state.function == BCM2711_PIN_ALT4 &&
         g_pin_desired[1].state.pull == BCM2711_PIN_PULL_UP);
  assert(g_uart.writes == 0 && g_uart.regs[CR / 4] == 0x1000u);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == -EBUSY);

  assert(raspi4b_uart_bus_configure(&g_bus, 0, false) == -EINVAL);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, true) == -ENOTSUP);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  assert(g_uart.regs[CR / 4] == 0x301u && g_bus.uart.active);
  struct pl011_uart_modem_s modem = { true, true, false };
  unsigned int pin_checks = g_pin_check_calls;
  assert(raspi4b_uart_bus_modem_status(&g_bus, NULL) == -EINVAL);
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == -ENOTSUP &&
         modem.cts && modem.rts && !modem.rts_known);
  assert(raspi4b_uart_bus_set_rts(&g_bus, true) == -ENOTSUP &&
         !g_bus.fault && !g_bus.uart.fault &&
         g_pin_check_calls == pin_checks &&
         g_uart.regs[CR / 4] == 0x301u);
  uint8_t tx[] = { 'a', 'b', 'c' };
  assert(raspi4b_uart_bus_write(&g_bus, tx, sizeof(tx), 1000) == 0);
  assert(g_uart.transmitted_count == sizeof(tx) &&
         memcmp(g_uart.transmitted, tx, sizeof(tx)) == 0);
  assert(raspi4b_uart_bus_tx_ready(&g_bus) == 1);
  g_uart.extra_fr_bits = FR_TXFF;
  assert(raspi4b_uart_bus_tx_ready(&g_bus) == 0 &&
         raspi4b_uart_bus_write_byte(&g_bus, 'B') == -EAGAIN);
  g_uart.extra_fr_bits = 0;
  assert(raspi4b_uart_bus_tx_ready(&g_bus) == 1 &&
         raspi4b_uart_bus_write_byte(&g_bus, 'B') == 0 &&
         g_uart.transmitted_count == sizeof(tx) + 1u &&
         g_uart.transmitted[sizeof(tx)] == 'B');
  push_rx('R');
  uint8_t rx = 0;
  assert(raspi4b_uart_bus_read(&g_bus, &rx, 1, 1000) == 0 && rx == 'R');
  assert(raspi4b_uart_bus_flush(&g_bus, 1000) == 0);
  assert(raspi4b_uart_bus_write(&g_bus, NULL, 1, 10) == -EINVAL);
  assert(raspi4b_uart_bus_write(&g_bus, tx, 0, 10) == -EINVAL);
  assert(raspi4b_uart_bus_write(&g_bus, tx, 1, 0) == -EINVAL);
  assert(raspi4b_uart_bus_read(&g_bus, &rx, 0, 10) == -EINVAL);
  assert(raspi4b_uart_bus_read(&g_bus, &rx, 1, 1000001) == -EINVAL);
  assert(raspi4b_uart_bus_flush(&g_bus, 0) == -EINVAL);

  unsigned int reads = g_uart.reads, writes = g_uart.writes;
  pin_checks = g_pin_check_calls;
  g_uart.interrupt = true;
  assert(raspi4b_uart_bus_configure(&g_bus, 230400, false) == -EPERM);
  assert(raspi4b_uart_bus_tx_ready(&g_bus) == -EPERM);
  assert(raspi4b_uart_bus_write_byte(&g_bus, 'x') == -EPERM);
  assert(raspi4b_uart_bus_write(&g_bus, tx, 1, 10) == -EPERM);
  assert(raspi4b_uart_bus_read(&g_bus, &rx, 1, 10) == -EPERM);
  assert(raspi4b_uart_bus_flush(&g_bus, 10) == -EPERM);
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == -EPERM);
  assert(raspi4b_uart_bus_set_rts(&g_bus, true) == -EPERM);
  assert(raspi4b_uart_bus_stop(&g_bus) == -EPERM);
  assert(raspi4b_uart_bus_restore(&g_bus) == -EPERM);
  assert(raspi4b_uart_bus_recover(&g_bus) == -EPERM);
  assert(raspi4b_uart_bus_close(&g_bus) == -EPERM);
  assert(g_uart.reads == reads && g_uart.writes == writes &&
         g_pin_check_calls == pin_checks);
  g_uart.interrupt = false;

  assert(raspi4b_uart_bus_stop(&g_bus) == 0 && !g_bus.uart.active);
  assert(g_uart.regs[CR / 4] == 0 && g_pin_active && g_platform_held);
  assert(raspi4b_uart_bus_restore(&g_bus) == 0);
  assert(g_uart.regs[IBRD / 4] == 26u && g_uart.regs[CR / 4] == 0x1000u &&
         g_pin_active && g_platform_held);
  assert(raspi4b_uart_bus_close(&g_bus) == 0);
  assert(g_bus.identity == NULL && !g_pin_active && !g_platform_held &&
         g_pin_restore_calls >= 1 && g_pin_release_calls >= 1);

  reset_success(2u, true);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == 0);
  assert(g_pin_count == 4u && g_pin_desired[2].state.pull ==
         BCM2711_PIN_PULL_UP &&
         g_pin_desired[3].state.pull == BCM2711_PIN_PULL_NONE);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, true) == 0);
  assert(g_uart.regs[CR / 4] == 0xc301u);
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == 0 && modem.cts &&
         !modem.rts && !modem.rts_known);
  unsigned int modem_writes = g_uart.writes;
  assert(raspi4b_uart_bus_set_rts(&g_bus, true) == -EBUSY &&
         g_uart.writes == modem_writes && !g_bus.fault &&
         !g_bus.uart.fault && g_uart.regs[CR / 4] == 0xc301u);
  g_uart.cts = false;
  unsigned int tx_writes = g_uart.writes;
  assert(raspi4b_uart_bus_tx_ready(&g_bus) == 0);
  assert(raspi4b_uart_bus_write_byte(&g_bus, 'x') == -EAGAIN &&
         g_uart.writes == tx_writes && !g_bus.fault &&
         !g_bus.uart.fault);
  assert(raspi4b_uart_bus_write(&g_bus, tx, 1, 8) == -ETIMEDOUT);
  assert(g_bus.fault && g_bus.uart.fault && g_platform_held && g_pin_active);
  assert(raspi4b_uart_bus_recover(&g_bus) == 0);
  assert(!g_bus.fault && !g_bus.uart.fault && g_platform_held && g_pin_active);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  modem = (struct pl011_uart_modem_s){ true, true, false };
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == 0 &&
         !modem.cts && !modem.rts && modem.rts_known);
  g_uart.cts = true;
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == 0 &&
         modem.cts && !modem.rts && modem.rts_known);
  pin_checks = g_pin_check_calls;
  assert(raspi4b_uart_bus_set_rts(&g_bus, true) == 0 &&
         (g_uart.regs[CR / 4] & CR_RTS) != 0 &&
         g_pin_check_calls == pin_checks + 1u);
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == 0 &&
         modem.cts && modem.rts && modem.rts_known);
  g_uart.cts = false;
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == 0 &&
         !modem.cts && modem.rts && modem.rts_known);
  assert(raspi4b_uart_bus_set_rts(&g_bus, false) == 0 &&
         (g_uart.regs[CR / 4] & CR_RTS) == 0 &&
         g_pin_check_calls == pin_checks + 4u);
  g_uart.cts = true;

  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == -EUCLEAN &&
         g_bus.fault && g_pin_check_calls == pin_checks + 5u);
  g_pin_check_error = 0;
  assert(raspi4b_uart_bus_recover(&g_bus) == 0 &&
         raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_bus_set_rts(&g_bus, true) == -EUCLEAN &&
         g_bus.fault && g_pin_check_calls == pin_checks + 8u &&
         g_uart.regs[CR / 4] == 0x301u);
  g_pin_check_error = 0;
  assert(raspi4b_uart_bus_recover(&g_bus) == 0 &&
         raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  g_uart.fail_write_offset = CR;
  g_uart.fail_write_count = 1;
  assert(raspi4b_uart_bus_set_rts(&g_bus, true) == -EIO &&
         g_bus.fault && g_bus.uart.fault && !g_bus.uart.active);
  assert(raspi4b_uart_bus_recover(&g_bus) == 0);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  g_uart.fail_read_offset = FR;
  g_uart.fail_read_count = 1;
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == -EIO &&
         g_bus.fault && g_bus.uart.fault);
  assert(raspi4b_uart_bus_recover(&g_bus) == 0);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  unsigned int count_before = g_uart.transmitted_count;
  g_pin_check_error = -EUCLEAN;
  assert(raspi4b_uart_bus_write(&g_bus, tx, 1, 100) == -EUCLEAN);
  assert(g_bus.fault && g_uart.transmitted_count == count_before);
  assert(raspi4b_uart_bus_recover(&g_bus) == -EUCLEAN && g_bus.fault);
  g_pin_check_error = 0;
  assert(raspi4b_uart_bus_recover_close(&g_bus) == 0);
  assert(!g_bus.identity && !g_pin_active && !g_platform_held);

  reset_success(2u, false);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == 0);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  g_uart.fail_write_offset = DR;
  g_uart.fail_write_count = 1;
  assert(raspi4b_uart_bus_write(&g_bus, tx, 1, 100) == -EIO);
  assert(g_bus.fault && g_bus.uart.fault);
  assert(raspi4b_uart_bus_recover(&g_bus) == 0 && !g_bus.fault);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);

  g_pin_restore_error = -EIO;
  assert(raspi4b_uart_bus_close(&g_bus) == -EUCLEAN);
  assert(g_bus.identity == &g_bus && g_bus.fault &&
         g_bus.cleanup_error == -EIO && g_bus.uart.identity == NULL &&
         g_pin_active && g_platform_held);
  assert(raspi4b_uart_bus_close(&g_bus) == -EUCLEAN);
  g_pin_restore_error = 0;
  assert(raspi4b_uart_bus_recover_close(&g_bus) == 0);
  assert(!g_pin_active && !g_platform_held && g_bus.identity == NULL);

  reset_success(2u, false);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == 0);
  assert(raspi4b_uart_bus_recover_close(&g_bus) == -EINVAL);
  g_platform_release_error = -EIO;
  assert(raspi4b_uart_bus_close(&g_bus) == -EUCLEAN);
  assert(g_bus.identity == &g_bus && g_bus.fault &&
         g_bus.uart.identity == NULL && !g_pin_active && g_platform_held);
  g_platform_release_error = 0;
  assert(raspi4b_uart_bus_recover_close(&g_bus) == 0);
  assert(!g_platform_held && g_bus.identity == NULL);

  reset_success(3u, false);
  assert(raspi4b_uart_bus_initialize(&g_bus, &g_config) == 0);
  assert(g_pin_count == 2u && g_pin_desired[0].pin == 4u &&
         g_pin_desired[1].pin == 5u &&
         raspi4b_uart_bus_configure(&g_bus, 115200u, true) == -ENOTSUP);
  assert(raspi4b_uart_bus_configure(&g_bus, 115200u, false) == 0);
  assert(raspi4b_uart_bus_modem_status(&g_bus, &modem) == -ENOTSUP &&
         raspi4b_uart_bus_set_rts(&g_bus, true) == -ENOTSUP &&
         !g_bus.fault);
  assert(raspi4b_uart_bus_close(&g_bus) == 0);

  puts("Pi 4B PL011 UART bus lifecycle tests passed.");
  return 0;
}
