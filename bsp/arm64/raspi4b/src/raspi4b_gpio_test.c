/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"

#ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
#  include <arch/chip/chip.h>
#  include "sinxos/stdint.h"
#endif

#include "raspi4b_gpio.h"

int raspi4b_gpio_selftest(void)
{
  unsigned int function;
  bool value;
  int ret;

  if (raspi4b_gpio_read(17, &value) != -ENODEV ||
      raspi4b_gpio_read(1, &value) != -EINVAL ||
      raspi4b_gpio_read(28, &value) != -EINVAL)
    {
      return -EIO;
    }

  ret = raspi4b_gpio_initialize();
  if (ret < 0)
    {
      return ret;
    }

  if (raspi4b_gpio_function(14, &function) < 0 ||
      raspi4b_gpio_read(14, &value) < 0 ||
      raspi4b_gpio_function(15, &function) < 0 ||
      raspi4b_gpio_read(15, &value) < 0 ||
      raspi4b_gpio_function(17, &function) < 0 ||
      raspi4b_gpio_read(17, &value) < 0 ||
      raspi4b_gpio_read(17, NULL) != -EINVAL)
    {
      return -EIO;
    }

#ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
  {
    volatile uint32_t *fsel1 =
      (volatile uint32_t *)(CONFIG_DEVICEIO_BASEADDR + 0x200004);
    uint32_t original = *fsel1;
    uint32_t alternate = (original & ~(7u << 21)) | (4u << 21);
    int input_ret;
    int output_ret;
    int write_ret;
    uint32_t after;

    *fsel1 = alternate;
    input_ret = raspi4b_gpio_input(17);
    output_ret = raspi4b_gpio_output(17, true);
    write_ret = raspi4b_gpio_write(17, true);
    after = *fsel1;
    *fsel1 = original;
    if (input_ret != -EBUSY || output_ret != -EBUSY ||
        write_ret != -EPERM || after != alternate)
      {
        return -EIO;
      }
  }

  if (raspi4b_gpio_input(17) < 0 ||
      raspi4b_gpio_write(17, true) != -EPERM ||
      raspi4b_gpio_output(17, true) < 0 ||
      raspi4b_gpio_function(17, &function) < 0 || function != 1 ||
      raspi4b_gpio_read(17, &value) < 0 || !value ||
      raspi4b_gpio_output(17, false) < 0 ||
      raspi4b_gpio_read(17, &value) < 0 || value ||
      raspi4b_gpio_write(17, true) < 0 ||
      raspi4b_gpio_read(17, &value) < 0 || !value ||
      raspi4b_gpio_write(17, false) < 0 ||
      raspi4b_gpio_read(17, &value) < 0 || value ||
      raspi4b_gpio_input(17) < 0 ||
      raspi4b_gpio_function(17, &function) < 0 || function != 0)
    {
      return -EIO;
    }
#endif

  return 0;
}
