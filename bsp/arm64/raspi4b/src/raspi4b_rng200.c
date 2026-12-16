/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rng200.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "drivers/random/bcm_rng200.h"

static struct bcm_rng200_dev_s g_rng200;

int raspi4b_rng200_register(void)
{
  const void *fdt = fdt_get();
  unsigned long long address;
  unsigned long long size;
  unsigned long long extra_address;
  unsigned long long extra_size;
  int node;

  if (fdt == NULL || dtb_check(fdt, fdt_get_size()) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-rng200");
  if (node < 0 || dtb_node_available_recursive(fdt, node) != 1 ||
      dtb_next_compatible(fdt, node, "brcm,bcm2711-rng200") !=
        DTB_ERR_NOTFOUND ||
      dtb_translate_reg(fdt, node, 0, &address, &size) < 0 ||
      dtb_reg(fdt, node, 1, &extra_address, &extra_size) != DTB_ERR_NOTFOUND ||
      address != 0xfe104000ULL || size != 0x28)
    {
      return -ENODEV;
    }

  g_rng200.base = (uintptr_t)address;
  return bcm_rng200_register("/dev/hwrng0", &g_rng200);
}

#ifdef CONFIG_RASPI4B_RNG200_SELFTEST
int raspi4b_rng200_selftest(void)
{
  struct file file;
  unsigned char data[32];
  unsigned int i;
  int different = 0;
  int ret;
  int close_ret;
  ssize_t count;

  ret = file_open(&file, "/dev/hwrng0", O_RDONLY);
  if (ret < 0)
    {
      return ret;
    }

  count = file_read(&file, (char *)data, sizeof(data));
  if (count < 0)
    {
      ret = (int)count;
    }
  else if (count != sizeof(data))
    {
      ret = -EIO;
    }
  else
    {
      for (i = 1; i < sizeof(data); i++)
        {
          different |= data[i] != data[0];
        }

      ret = different ? 0 : -EIO;
    }

  close_ret = file_close(&file);
  return ret == 0 && close_ret < 0 ? close_ret : ret;
}
#endif
