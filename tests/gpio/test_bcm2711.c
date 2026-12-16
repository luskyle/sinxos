/****************************************************************************
 * tests/gpio/test_bcm2711.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/libs/spinlock.h"
#include "drivers/gpio/bcm2711_gpio.h"

static unsigned int locks;
static unsigned int unlocks;

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock != NULL);
  locks++;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock != NULL && flags == 42);
  unlocks++;
}

int main(void)
{
  uint32_t registers[0x3c / sizeof(uint32_t)] = { 0 };
  uint32_t before[sizeof(registers) / sizeof(registers[0])];
  struct bcm2711_gpio_s gpio = { .base = registers, .size = sizeof(registers) };
  unsigned int function = 99;
  bool value = false;

  assert(bcm2711_gpio_read(NULL, 0, &value) == -ENODEV);
  assert(bcm2711_gpio_read(&gpio, 58, &value) == -EINVAL);
  assert(bcm2711_gpio_read(&gpio, 17, NULL) == -EINVAL);
  gpio.size = 0x38;
  assert(bcm2711_gpio_read(&gpio, 32, &value) == -EINVAL);
  assert(bcm2711_gpio_read(&gpio, 31, &value) == 0);
  gpio.size = sizeof(registers);
  registers[0x34 / 4] = 1u << 31;
  registers[0x38 / 4] = 1u << 25;
  assert(bcm2711_gpio_read(&gpio, 31, &value) == 0 && value);
  assert(bcm2711_gpio_read(&gpio, 57, &value) == 0 && value);
  assert(bcm2711_gpio_read(&gpio, 32, &value) == 0 && !value);

  registers[1] = 4u << 21;
  memcpy(before, registers, sizeof(before));
  assert(bcm2711_gpio_input(&gpio, 17) == -EBUSY);
  assert(bcm2711_gpio_output(&gpio, 17, true) == -EBUSY);
  assert(bcm2711_gpio_write(&gpio, 17, true) == -EPERM);
  assert(memcmp(before, registers, sizeof(before)) == 0);
  assert(bcm2711_gpio_function(&gpio, 17, &function) == 0 && function == 4);

  assert(bcm2711_gpio_output(&gpio, 57, true) == 0);
  assert(registers[0x20 / 4] == 1u << 25);
  assert(bcm2711_gpio_function(&gpio, 57, &function) == 0 && function == 1);
  assert(bcm2711_gpio_write(&gpio, 57, false) == 0);
  assert(registers[0x2c / 4] == 1u << 25);
  assert(bcm2711_gpio_input(&gpio, 57) == 0);
  assert(bcm2711_gpio_write(&gpio, 57, true) == -EPERM);
  assert(locks == unlocks);

  puts("BCM2711 GPIO driver tests passed.");
  return 0;
}
