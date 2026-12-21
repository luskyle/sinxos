/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_otp.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_mailbox.h"
#include "raspi4b_otp.h"

int raspi4b_otp_initialize(struct raspi4b_otp_s *otp)
{
  struct raspi4b_otp_s local = { 0 };
  uintptr_t mailbox_base;
  uint32_t mailbox_bus;
  int ret;
  if (otp == NULL)
    {
      return -EINVAL;
    }
  if (otp->ready)
    {
      return -EBUSY;
    }
  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_otp_resources(fdt_get(), fdt_get_size(), &local.resources);
  if (ret < 0)
    {
      return ret;
    }
  for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
    {
      ret = rpi_otp_initialize(&local.region[i], mailbox_base, mailbox_bus,
                               local.resources.region[i].block,
                               local.resources.region[i].words);
      if (ret < 0)
        {
          for (unsigned int j = 0; j < i; j++)
            {
              (void)rpi_otp_uninitialize(&local.region[j]);
            }
          return ret;
        }
    }
  local.ready = true;
  *otp = local;
  for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
    {
      otp->region[i].identity = &otp->region[i];
    }
  return 0;
}

int raspi4b_otp_uninitialize(struct raspi4b_otp_s *otp)
{
  if (otp == NULL)
    {
      return -EINVAL;
    }
  if (!otp->ready)
    {
      return -ENODEV;
    }
  for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
    {
      (void)rpi_otp_uninitialize(&otp->region[i]);
    }
  memset(otp, 0, sizeof(*otp));
  return 0;
}

int raspi4b_otp_read(struct raspi4b_otp_s *otp,
                     enum raspi4b_otp_region_e region,
                     unsigned int offset, void *buffer, size_t length)
{
  if (otp == NULL || !otp->ready)
    {
      return -ENODEV;
    }
  if ((unsigned int)region >= RASPI4B_OTP_COUNT)
    {
      return -EINVAL;
    }
  return rpi_otp_read(&otp->region[region], offset, buffer, length);
}
