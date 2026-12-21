/****************************************************************************
 * tests/gpio/test_pinctrl_board.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_gpio.h"
#include "bsp/arm64/raspi4b/src/raspi4b_pinctrl.h"

static uint32_t registers[BCM2711_PINCTRL_SIZE / 4];
static struct bcm2711_gpio_s gpio;
static int init_error = -ENODEV;
static unsigned int inits;
static bool locked;

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !locked);
  locked = true;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 42 && locked);
  locked = false;
}

int raspi4b_gpio_initialize(void)
{
  inits++;
  return init_error;
}

int raspi4b_gpio_pinctrl_prepare(struct raspi4b_gpio_window_s *window)
{
  int ret = 0;
  if (gpio.base == NULL)
    {
      ret = raspi4b_gpio_initialize();
    }
  if (ret == 0)
    {
      *window = (struct raspi4b_gpio_window_s)
      {
        .base = (uintptr_t)gpio.base,
        .declared_size = gpio.size,
        .access_size = gpio.size
      };
    }
  return ret;
}

struct bcm2711_gpio_s *raspi4b_gpio_controller(void)
{
  return gpio.base == NULL ? NULL : &gpio;
}

int main(void)
{
  struct raspi4b_pinctrl_snapshot_s snapshot;
  struct bcm2711_pin_state_s state = { 0 };
  struct bcm2711_pin_lease_s lease = { 0 };
  struct bcm2711_pin_config_s pin = { .pin = 2, .state = { 0 } };
  struct bcm2711_pin_config_s pull_pin = { .pin = 2, .state = { 0 } };
  struct bcm2711_pinctrl_s *controller = NULL;
  uint32_t before[BCM2711_PINCTRL_SIZE / 4];
  unsigned int i;

  assert(raspi4b_pinctrl_read(2, &state) == -ENODEV);
  assert(raspi4b_pinctrl_read(1, &state) == -EINVAL);
  assert(raspi4b_pinctrl_read(28, &state) == -EINVAL);
  assert(raspi4b_pinctrl_read(2, NULL) == -EINVAL);
  assert(raspi4b_pinctrl_snapshot(NULL) == -EINVAL);
  memset(&snapshot, 0xff, sizeof(snapshot));
  assert(raspi4b_pinctrl_snapshot(&snapshot) == -ENODEV);
  assert(snapshot.count == 0 && inits == 1);
  init_error = 0;
  assert(raspi4b_pinctrl_initialize() == -EINVAL); /* no mapping published */
  assert(inits == 2);
  gpio.base = registers;
  gpio.size = BCM2711_PINCTRL_SIZE - 4;
  assert(raspi4b_pinctrl_initialize() == -EINVAL);
  assert(gpio.pinctrl == NULL && inits == 2);
  gpio.size = sizeof(registers);
  assert(raspi4b_pinctrl_snapshot(&snapshot) == 0);
  assert(snapshot.count == RASPI4B_PIN_COUNT && gpio.pinctrl != NULL);
  assert(snapshot.window.base == (uintptr_t)registers &&
         snapshot.window.declared_size == sizeof(registers) &&
         snapshot.window.access_size == sizeof(registers) &&
         !snapshot.window.bcm2711_pull_tail);
  for (i = 0; i < snapshot.count; i++)
    {
      assert(snapshot.pins[i].function == BCM2711_PIN_INPUT &&
             snapshot.pins[i].pull == BCM2711_PIN_PULL_NONE &&
             !snapshot.pins[i].latch_known);
    }

  /* Expose all three pull encodings and raw ALT function values. */
  registers[0] = BCM2711_PIN_ALT0 << 6;
  registers[0xe4 / 4] = BCM2711_PIN_PULL_UP << 4;
  registers[0xe4 / 4 + 1] = BCM2711_PIN_PULL_DOWN << 22; /* pin27 */
  assert(raspi4b_pinctrl_read(2, &state) == 0);
  assert(state.function == BCM2711_PIN_ALT0 &&
         state.pull == BCM2711_PIN_PULL_UP && !state.latch_known);
  assert(raspi4b_pinctrl_read(27, &state) == 0 &&
         state.pull == BCM2711_PIN_PULL_DOWN);
  assert(raspi4b_pinctrl_controller(NULL) == -EINVAL);
  assert(raspi4b_pinctrl_controller(&controller) == 0 &&
         controller == gpio.pinctrl);
  registers[0xe4 / 4] = 3u << 12; /* pin6 reserved pull value */
  assert(raspi4b_pinctrl_snapshot(&snapshot) == -ENOTSUP);
  assert(snapshot.count == 4); /* pin2..5 valid, pin6 fails */
  registers[0] = 0;
  registers[0xe4 / 4] = 0;
  assert(raspi4b_pinctrl_snapshot(&snapshot) == 0);
  assert(snapshot.count == RASPI4B_PIN_COUNT && inits == 2);

  /* Even internal misuse of the common API cannot write via this adapter. */
  memcpy(before, registers, sizeof(before));
  assert(bcm2711_pinctrl_acquire(gpio.pinctrl, &lease, &pin, 1) == 0);
  assert(raspi4b_pinctrl_enable_writes() == -EBUSY);
  pin.state.function = BCM2711_PIN_ALT0;
  assert(bcm2711_pinctrl_apply(&lease, &pin, 1) == -EPERM);
  assert(memcmp(before, registers, sizeof(before)) == 0);
  assert(bcm2711_pinctrl_release(&lease) == 0);
  assert(raspi4b_pinctrl_enable_writes() == 0);
  gpio.size = BCM2711_PINCTRL_SIZE - 4;
  assert(gpio.pinctrl->ops.write(gpio.pinctrl->ops.context, 0, 1) == -EINVAL);
  gpio.size = sizeof(registers);
  assert(gpio.pinctrl->ops.write(gpio.pinctrl->ops.context, 0x18u, 1) ==
         -EINVAL);
  assert(gpio.pinctrl->ops.write(gpio.pinctrl->ops.context, 0x19u, 1) ==
         -EINVAL);
  assert(memcmp(before, registers, sizeof(before)) == 0);

  /* Once explicitly enabled, callers still need a pin lease. Both mux and
   * pull writes use only the validated register window and restore exactly.
   */
  pin = (struct bcm2711_pin_config_s){ .pin = 2, .state = { 0 } };
  pull_pin.state.function = BCM2711_PIN_ALT0;
  pull_pin.state.pull = BCM2711_PIN_PULL_UP;
  assert(bcm2711_pinctrl_acquire(gpio.pinctrl, &lease, &pin, 1) == 0);
  assert(raspi4b_pinctrl_enable_writes() == 0);
  assert(bcm2711_pinctrl_apply(&lease, &pull_pin, 1) == 0);
  assert(((registers[0] >> 6) & 7u) == BCM2711_PIN_ALT0);
  assert(((registers[0xe4 / 4] >> 4) & 3u) == BCM2711_PIN_PULL_UP);
  assert(bcm2711_pinctrl_restore(&lease) == 0);
  assert(memcmp(before, registers, sizeof(before)) == 0);
  assert(bcm2711_pinctrl_release(&lease) == 0);
  assert(!locked);
  puts("BCM2711 pinctrl board: bounds, snapshot, explicit writes and restore "
       "passed.");
  return 0;
}
