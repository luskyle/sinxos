/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_gpio.h"
#include "bsp/arm64/raspi4b/src/raspi4b_gpio_irq.h"

static struct bcm2711_gpio_s g_gpio;
static struct raspi4b_gpio_irq_s g_owner;
static struct bcm2711_gpio_irq_io_s g_io;
static struct raspi4b_gpio_irq_config_s g_captured;
static const unsigned char g_fdt_storage[16] = { 0 };
static const void *g_fdt = g_fdt_storage;
static unsigned int g_fdt_size = sizeof(g_fdt_storage);
static bool g_gpio_ready;
static bool g_gpio_init_sets_ready;
static int g_gpio_init_result;
static unsigned int g_gpio_init_calls;
static unsigned int g_controller_calls;
static unsigned int g_fdt_calls;
static unsigned int g_fdt_size_calls;
static int g_io_result;
static unsigned int g_io_calls;
static struct bcm2711_gpio_s *g_io_gpio;
static int g_init_result;
static unsigned int g_init_calls;

static int dummy_read(void *context, unsigned int offset, uint32_t *value)
{
  (void)context;
  (void)offset;
  *value = 0;
  return 0;
}

static int dummy_write(void *context, unsigned int offset, uint32_t value)
{
  (void)context;
  (void)offset;
  (void)value;
  return 0;
}

static void dummy_barrier(void *context)
{
  (void)context;
}

const char *fdt_get(void)
{
  g_fdt_calls++;
  return g_fdt;
}

uint32_t fdt_get_size(void)
{
  g_fdt_size_calls++;
  return g_fdt_size;
}

struct bcm2711_gpio_s *raspi4b_gpio_controller(void)
{
  g_controller_calls++;
  return g_gpio_ready ? &g_gpio : NULL;
}

int raspi4b_gpio_initialize(void)
{
  g_gpio_init_calls++;
  if (g_gpio_init_result < 0)
    {
      return g_gpio_init_result;
    }
  if (g_gpio_init_sets_ready)
    {
      g_gpio_ready = true;
    }
  return 0;
}

int raspi4b_gpio_irq_mmio_io(struct bcm2711_gpio_s *gpio,
                             struct bcm2711_gpio_irq_io_s *io)
{
  assert(gpio != NULL && io != NULL);
  g_io_calls++;
  g_io_gpio = gpio;
  if (g_io_result < 0)
    {
      return g_io_result;
    }
  *io = g_io;
  return 0;
}

int raspi4b_gpio_irq_initialize(struct raspi4b_gpio_irq_s *owner,
                                const struct raspi4b_gpio_irq_config_s *config)
{
  assert(owner == &g_owner && config != NULL);
  g_init_calls++;
  g_captured = *config;
  if (g_init_result < 0)
    {
      return g_init_result;
    }
  owner->identity = owner;
  owner->ready = true;
  return 0;
}

static void reset(void)
{
  memset(&g_gpio, 0, sizeof(g_gpio));
  memset(&g_owner, 0, sizeof(g_owner));
  memset(&g_captured, 0, sizeof(g_captured));
  g_gpio.base = (volatile uint32_t *)(uintptr_t)0xfe200000u;
  g_gpio.size = 0xb4u;
  g_io = (struct bcm2711_gpio_irq_io_s)
    { dummy_read, dummy_write, dummy_barrier, &g_gpio };
  g_fdt = g_fdt_storage;
  g_fdt_size = sizeof(g_fdt_storage);
  g_gpio_ready = false;
  g_gpio_init_sets_ready = true;
  g_gpio_init_result = 0;
  g_gpio_init_calls = 0;
  g_controller_calls = 0;
  g_fdt_calls = 0;
  g_fdt_size_calls = 0;
  g_io_result = 0;
  g_io_calls = 0;
  g_io_gpio = NULL;
  g_init_result = 0;
  g_init_calls = 0;
}

static void assert_success_config(void)
{
  assert(g_fdt_calls == 1 && g_fdt_size_calls == 1 &&
         g_io_calls == 1 && g_init_calls == 1);
  assert(g_io_gpio == &g_gpio && g_captured.fdt == g_fdt &&
         g_captured.fdt_size == g_fdt_size &&
         g_captured.gpio == &g_gpio &&
         g_captured.mmio_base == 0xfe200000u &&
         g_captured.mmio_size == 0xb4u &&
         g_captured.io.read == dummy_read &&
         g_captured.io.write == dummy_write &&
         g_captured.io.barrier == dummy_barrier &&
         g_captured.io.context == &g_gpio);
}

int main(void)
{
  reset();
  assert(raspi4b_gpio_irq_initialize_board(NULL) == -EINVAL);
  assert(g_gpio_init_calls == 0 && g_io_calls == 0 && g_init_calls == 0);

  reset();
  g_owner.identity = &g_owner;
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == -EBUSY);
  assert(g_controller_calls == 0 && g_gpio_init_calls == 0 &&
         g_io_calls == 0 && g_init_calls == 0);

  reset();
  g_gpio_init_result = -EIO;
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == -EIO);
  assert(g_controller_calls == 1 && g_gpio_init_calls == 1 &&
         g_io_calls == 0 && g_init_calls == 0 && g_owner.identity == NULL);

  reset();
  g_gpio_init_sets_ready = false;
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == -ENODEV);
  assert(g_controller_calls == 2 && g_gpio_init_calls == 1 &&
         g_io_calls == 0 && g_init_calls == 0);

  reset();
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == 0);
  assert(g_controller_calls == 2 && g_gpio_init_calls == 1);
  assert_success_config();
  assert(g_owner.identity == &g_owner && g_owner.ready);
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == -EBUSY);
  assert(g_init_calls == 1);

  reset();
  g_gpio_ready = true;
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == 0);
  assert(g_controller_calls == 1 && g_gpio_init_calls == 0);
  assert_success_config();

  reset();
  g_gpio_ready = true;
  g_io_result = -EINVAL;
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == -EINVAL);
  assert(g_io_calls == 1 && g_init_calls == 0 && g_owner.identity == NULL);

  reset();
  g_gpio_ready = true;
  g_init_result = -EUCLEAN;
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == -EUCLEAN);
  assert(g_init_calls == 1 && g_captured.gpio == &g_gpio &&
         g_owner.identity == NULL);

  reset();
  g_gpio_ready = true;
  g_fdt = NULL;
  g_fdt_size = 0;
  assert(raspi4b_gpio_irq_initialize_board(&g_owner) == 0);
  assert_success_config();

  puts("Pi 4B GPIO IRQ board binding tests passed.");
  return 0;
}
