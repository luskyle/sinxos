/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "sinxos/libs/spinlock.h"

#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "raspi4b_dsi_panel_gpio.h"

#define WORDS (BCM2711_PINCTRL_SIZE / sizeof(uint32_t))

static uint32_t g_regs[WORDS];
static struct bcm2711_gpio_s g_gpio;
static struct bcm2711_pinctrl_s g_controller;
static unsigned int g_writes;
static unsigned int g_fail_at;
static bool g_persistent_failure;
static bool g_irq;
static bool g_locked;
static unsigned int g_enable_calls;

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !g_locked);
  g_locked = true;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 42 && g_locked);
  g_locked = false;
}

bool up_interrupt_context(void)
{
  return g_irq;
}

static int model_read(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &g_regs && (offset & 3u) == 0u &&
         offset + 4u <= sizeof(g_regs));
  *value = g_regs[offset / 4u];
  return 0;
}

static int model_write(void *context, unsigned int offset, uint32_t value)
{
  uint32_t mask;

  assert(context == &g_regs && (offset & 3u) == 0u &&
         offset + 4u <= sizeof(g_regs));
  g_writes++;
  if (g_fail_at != 0u &&
      (g_writes == g_fail_at ||
       (g_persistent_failure && g_writes >= g_fail_at)))
    {
      return -EIO;
    }
  if (offset == 0x1cu || offset == 0x20u)
    {
      g_regs[0x34u / 4u + (offset == 0x20u ? 1u : 0u)] |= value;
    }
  else if (offset == 0x28u || offset == 0x2cu)
    {
      mask = 0x34u / 4u + (offset == 0x2cu ? 1u : 0u);
      g_regs[mask] &= ~value;
    }
  else
    {
      g_regs[offset / 4u] = value;
    }
  return 0;
}

static void model_barrier(void *context)
{
  assert(context == &g_regs);
}

static unsigned int pin_function(unsigned int pin)
{
  return (g_regs[(pin / 10u) * 4u / 4u] >> ((pin % 10u) * 3u)) & 7u;
}

static bool pin_level(unsigned int pin)
{
  return (g_regs[(0x34u / 4u) + pin / 32u] & (1u << (pin % 32u))) != 0u;
}

static void model_reset(void)
{
  assert(g_controller.leases == NULL && g_gpio.claimed == 0u);
  memset(g_regs, 0, sizeof(g_regs));
  g_writes = 0u;
  g_fail_at = 0u;
  g_persistent_failure = false;
  g_irq = false;
  g_enable_calls = 0u;
  g_regs[0x34u / 4u] = UINT32_C(1) << 17;
}

int raspi4b_pinctrl_enable_writes(void)
{
  g_enable_calls++;
  return 0;
}

int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **controller)
{
  *controller = &g_controller;
  return 0;
}

int raspi4b_pinctrl_read(unsigned int pin, struct bcm2711_pin_state_s *state)
{
  return bcm2711_pinctrl_read(&g_controller, pin, state);
}

static struct raspi4b_dsi_panel_resources_s resources(bool reset_high)
{
  return (struct raspi4b_dsi_panel_resources_s)
    {
      .present = true,
      .active = true,
      .dsi_index = 0u,
      .dsi_node = 1,
      .endpoint = 2,
      .panel_node = 3,
      .gpio_node = 4,
      .backlight_node = -1,
      .reset = { true, 4u, reset_high },
      .enable = { true, 17u, true }
    };
}

static struct raspi4b_dsi_panel_gpio_config_s config(void)
{
  return (struct raspi4b_dsi_panel_gpio_config_s)
    {
      .reset = { true, false },
      .enable = { true, true }
    };
}

static void init_ok(struct raspi4b_dsi_panel_gpio_s *binding,
                    bool reset_high)
{
  struct raspi4b_dsi_panel_resources_s r = resources(reset_high);
  struct raspi4b_dsi_panel_gpio_config_s c = config();

  model_reset();
  memset(binding, 0, sizeof(*binding));
  assert(raspi4b_dsi_panel_gpio_initialize(binding, &r, &c) == 0);
  assert(binding->identity == binding && binding->ready && !binding->active &&
         g_writes == 0u);
}

static void test_initialize_and_sideband(void)
{
  struct raspi4b_dsi_panel_gpio_s binding = { 0 };
  struct raspi4b_dsi_panel_sideband_s side;
  struct raspi4b_dsi_panel_resources_s r = resources(false);
  struct raspi4b_dsi_panel_gpio_config_s c = config();

  model_reset();
  assert(raspi4b_dsi_panel_gpio_initialize(NULL, &r, &c) == -EINVAL);
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, NULL, &c) == -EINVAL);
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, NULL) == -EINVAL);
  r.active = false;
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, &c) == -EINVAL);
  r = resources(false);
  r.reset.pin = 1u;
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, &c) == -EINVAL);
  r = resources(false);
  r.reset.present = false;
  r.enable.present = false;
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, &c) == -EINVAL);
  r = resources(false);
  c.reset.known = false;
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, &c) == -EINVAL);
  c = config();
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, &c) == 0);
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, &c) == -EBUSY);
  assert(raspi4b_dsi_panel_gpio_sideband(NULL, &side) == -EINVAL);
  assert(raspi4b_dsi_panel_gpio_sideband(&binding, NULL) == -ENODEV);
  assert(raspi4b_dsi_panel_gpio_sideband(&binding, &side) == 0 &&
         side.reset != NULL && side.supply != NULL &&
         side.backlight == NULL && side.context == &binding);
  assert(raspi4b_dsi_panel_gpio_acquire(NULL) == -ENODEV);
  assert(raspi4b_dsi_panel_gpio_set_reset(&binding, true) == -ENODATA);
  assert(raspi4b_dsi_panel_gpio_set_enable(&binding, true) == -ENODATA);
  assert(g_writes == 0u);
  assert(raspi4b_dsi_panel_gpio_close(&binding) == 0 &&
         binding.identity == NULL);
}

static void test_acquire_polarity_and_restore(bool reset_high)
{
  struct raspi4b_dsi_panel_gpio_s binding;
  struct raspi4b_dsi_panel_sideband_s side;

  init_ok(&binding, reset_high);
  assert(raspi4b_dsi_panel_gpio_sideband(&binding, &side) == 0);
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == 0);
  assert(binding.active && !binding.fault && g_enable_calls == 1u &&
         pin_function(4u) == BCM2711_PIN_OUTPUT &&
         pin_function(17u) == BCM2711_PIN_OUTPUT &&
         pin_level(4u) == reset_high && !pin_level(17u));
  assert((g_gpio.claimed & ((UINT64_C(1) << 4) |
                            (UINT64_C(1) << 17))) ==
         ((UINT64_C(1) << 4) | (UINT64_C(1) << 17)));
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == -EBUSY);

  assert(side.supply(side.context, true) == 0 && pin_level(17u));
  assert(side.reset(side.context, false) == 0 &&
         pin_level(4u) != reset_high);
  assert(raspi4b_dsi_panel_gpio_set_enable(&binding, false) == 0 &&
         !pin_level(17u));
  assert(raspi4b_dsi_panel_gpio_set_reset(&binding, true) == 0 &&
         pin_level(4u) == reset_high);

  assert(raspi4b_dsi_panel_gpio_restore(&binding) == 0);
  assert(!binding.active && binding.controller == NULL && !binding.fault &&
         g_gpio.claimed == 0u && g_controller.leases == NULL &&
         pin_function(4u) == BCM2711_PIN_INPUT &&
         pin_function(17u) == BCM2711_PIN_INPUT &&
         !pin_level(4u) && pin_level(17u));
  assert(raspi4b_dsi_panel_gpio_restore(&binding) == -EINVAL);
  assert(raspi4b_dsi_panel_gpio_close(&binding) == 0 &&
         binding.identity == NULL);
}

static void test_single_pin_and_failures(void)
{
  struct raspi4b_dsi_panel_gpio_s binding = { 0 };
  struct raspi4b_dsi_panel_sideband_s side;
  struct raspi4b_dsi_panel_resources_s r;
  struct raspi4b_dsi_panel_gpio_config_s c = config();

  init_ok(&binding, false);
  r = binding.resources;
  r.reset.present = false;
  assert(raspi4b_dsi_panel_gpio_initialize(NULL, &r, &c) == -EINVAL);
  memset(&binding, 0, sizeof(binding));
  assert(raspi4b_dsi_panel_gpio_initialize(&binding, &r, &c) == 0);
  assert(raspi4b_dsi_panel_gpio_sideband(&binding, &side) == 0);
  assert(side.reset == NULL && side.supply != NULL);
  assert(raspi4b_dsi_panel_gpio_set_reset(&binding, true) == -ENOTSUP);
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == 0);
  assert(!pin_function(4u) && pin_function(17u) == BCM2711_PIN_OUTPUT);
  assert(raspi4b_dsi_panel_gpio_restore(&binding) == 0);
  assert(raspi4b_dsi_panel_gpio_close(&binding) == 0);

  init_ok(&binding, false);
  g_irq = true;
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == -EPERM);
  g_irq = false;
  g_regs[0] = UINT32_C(4) << ((4u % 10u) * 3u);
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == -EBUSY);
  assert(!binding.active && g_controller.leases == NULL);
  model_reset();
  g_gpio.claimed = UINT64_C(1) << 4;
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == -EBUSY);
  g_gpio.claimed = 0u;
  assert(raspi4b_dsi_panel_gpio_close(&binding) == 0);

  init_ok(&binding, false);
  g_fail_at = g_writes + 1u;
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == -EIO);
  assert(!binding.active && !binding.fault && g_gpio.claimed == 0u &&
         g_controller.leases == NULL);
  assert(raspi4b_dsi_panel_gpio_close(&binding) == 0);

  init_ok(&binding, false);
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == 0);
  g_fail_at = g_writes + 1u;
  assert(raspi4b_dsi_panel_gpio_set_reset(&binding, false) == -EUCLEAN);
  assert(binding.fault && binding.active && binding.pins.fault);
  assert(raspi4b_dsi_panel_gpio_restore(&binding) == -EUCLEAN);
  assert(raspi4b_dsi_panel_gpio_close(&binding) == -EUCLEAN);
  g_fail_at = 0u;
  assert(raspi4b_dsi_panel_gpio_recover_close(&binding) == 0 &&
         binding.identity == NULL && g_controller.leases == NULL &&
         g_gpio.claimed == 0u);

  init_ok(&binding, false);
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == 0);
  g_fail_at = g_writes + 1u;
  assert(raspi4b_dsi_panel_gpio_restore(&binding) == -EUCLEAN);
  assert(binding.fault && binding.active && g_controller.leases != NULL);
  g_fail_at = 0u;
  assert(raspi4b_dsi_panel_gpio_recover_close(&binding) == 0 &&
         binding.identity == NULL && g_controller.leases == NULL &&
         g_gpio.claimed == 0u);

  init_ok(&binding, false);
  g_fail_at = g_writes + 1u;
  g_persistent_failure = true;
  assert(raspi4b_dsi_panel_gpio_acquire(&binding) == -EUCLEAN);
  assert(binding.active && binding.fault && g_controller.leases != NULL);
  g_fail_at = 0u;
  g_persistent_failure = false;
  assert(raspi4b_dsi_panel_gpio_recover_close(&binding) == 0 &&
         binding.identity == NULL);
}

int main(void)
{
  struct bcm2711_pinctrl_ops_s ops = { model_read, model_write, model_barrier,
                                       &g_regs };

  memset(g_regs, 0, sizeof(g_regs));
  g_gpio.base = (volatile uint32_t *)g_regs;
  g_gpio.size = sizeof(g_regs);
  assert(bcm2711_pinctrl_initialize(&g_controller, &g_gpio, &ops) == 0);

  test_initialize_and_sideband();
  test_acquire_polarity_and_restore(false);
  test_acquire_polarity_and_restore(true);
  test_single_pin_and_failures();

  puts("Raspberry Pi 4B DSI panel GPIO tests passed.");
  return 0;
}
