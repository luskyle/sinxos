/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_otp_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "drivers/nvmem/rpi_otp.h"
#include "raspi4b_bus_dtb.h"
#include "raspi4b_otp_resources.h"

static const char *const g_otp_paths[RASPI4B_OTP_COUNT] =
{
  "/soc/nvmem/nvmem_otp",
  "/soc/nvmem/nvmem_cust",
  "/soc/nvmem/nvmem_priv"
};

int raspi4b_otp_resources(const void *fdt, unsigned int fdt_size,
                           struct raspi4b_otp_resources_s *resources)
{
  struct raspi4b_otp_resources_s result = { 0 };
  unsigned int mask = 0;
  int soc;
  int nvmem;
  int child;
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0 ||
      raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -EINVAL;
    }
  soc = dtb_path_offset(fdt, "/soc");
  nvmem = dtb_path_offset(fdt, "/soc/nvmem");
  result.firmware_node = dtb_path_offset(fdt, "/soc/firmware");
  if (soc < 0 || nvmem < 0 || result.firmware_node < 0 ||
      dtb_parent(fdt, nvmem) != soc ||
      raspi4b_bus_dtb_compatible(fdt, nvmem, "simple-bus") != 1 ||
      raspi4b_bus_dtb_available(fdt, nvmem) < 0 ||
      dtb_parent(fdt, result.firmware_node) != soc ||
      raspi4b_bus_dtb_compatible(fdt, result.firmware_node,
                                "raspberrypi,bcm2835-firmware") != 1 ||
      raspi4b_bus_dtb_available(fdt, result.firmware_node) < 0 ||
      dtb_address_cells(fdt, nvmem) != 1 || dtb_size_cells(fdt, nvmem) != 1)
    {
      return -ENODEV;
    }
  result.nvmem_node = nvmem;

  for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
    {
      int node = dtb_path_offset(fdt, g_otp_paths[i]);
      int length;
      const unsigned char *property;
      if (node < 0 || dtb_parent(fdt, node) != nvmem ||
          raspi4b_bus_dtb_compatible(fdt, node, "raspberrypi,rpi-otp") != 1 ||
          raspi4b_bus_dtb_available(fdt, node) < 0)
        {
          return -ENODEV;
        }
      property = dtb_property(fdt, node, "reg", &length);
      if (property == NULL || length != 8)
        {
          return -EINVAL;
        }
      uint32_t block = raspi4b_bus_dtb_be32(property);
      uint32_t words = raspi4b_bus_dtb_be32(property + 4);
      if (words == 0 || words > RPI_OTP_MAX_WORDS)
        {
          return -EINVAL;
        }
      for (unsigned int j = 0; j < i; j++)
        {
          if (result.region[j].block == block)
            {
              return -EINVAL;
            }
        }
      property = dtb_property(fdt, node, "firmware", &length);
      if (property == NULL || length != 4 ||
          dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(property)) !=
            result.firmware_node)
        {
          return -EINVAL;
        }
      property = dtb_property(fdt, node, "rw", &length);
      if (property == NULL ? length != DTB_ERR_NOTFOUND : length != 0)
        {
          return -EINVAL;
        }
      result.region[i].block = block;
      result.region[i].words = words;
      mask |= 1u << i;
    }

  for (child = dtb_first_child(fdt, nvmem); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      int match = raspi4b_bus_dtb_compatible(fdt, child,
                                             "raspberrypi,rpi-otp");
      if (match < 0)
        {
          return match;
        }
      if (match == 0 || raspi4b_bus_dtb_available(fdt, child) < 0)
        {
          continue;
        }
      bool known = false;
      for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
        {
          if (dtb_path_offset(fdt, g_otp_paths[i]) == child)
            {
              known = true;
              break;
            }
        }
      if (!known)
        {
          return -ENOTSUP;
        }
    }
  if (mask != (1u << RASPI4B_OTP_COUNT) - 1u)
    {
      return -ENODEV;
    }
  *resources = result;
  return 0;
}
