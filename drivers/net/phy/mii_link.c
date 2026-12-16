/****************************************************************************
 * drivers/net/phy/mii_link.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * PHY identification adapted from Zephyr drivers/ethernet/phy/phy_mii.c at
 * 9c14df822162046618a90ca6b3a65b45350bdf3f.
 * Autonegotiation control adapted from the corresponding phy_mii.h.
 * Copyright (c) 2021 IP-Logix Inc.
 * Copyright 2022 NXP
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "mii_link.h"

#define PHY_CONTROL             0u
#define PHY_STATUS              1u
#define PHY_ID1                 2u
#define PHY_ID2                 3u
#define PHY_ADVERTISEMENT       4u
#define PHY_PARTNER             5u
#define PHY_GIG_CONTROL         9u
#define PHY_GIG_STATUS          10u
#define PHY_EXT_STATUS          15u

#define CONTROL_AUTONEG         0x1000u
#define CONTROL_UNAVAILABLE     0xce00u
#define CONTROL_RESTART         0x0200u
#define STATUS_EXTENDED         0x0100u
#define STATUS_AUTONEG_DONE     0x0020u
#define STATUS_LINK             0x0004u
#define ADV_SELECTOR_MASK       0x001fu
#define ADV_ETHERNET            0x0001u
#define PARTNER_ACK             0x4000u
#define EXT_GIG_COPPER          0x3000u
#define GIG_MASTER_FAULT        0x8000u

int mii_phy_id(mii_read_t read, const void *context, unsigned long *id)
{
  unsigned int high;
  unsigned int low;
  int ret;

  if (read == NULL || id == NULL)
    {
      return -EINVAL;
    }

  ret = read(context, PHY_ID1, &high);
  if (ret < 0)
    {
      return ret;
    }

  if (high > 0xffffu)
    {
      return -EIO;
    }

  ret = read(context, PHY_ID2, &low);
  if (ret < 0)
    {
      return ret;
    }

  if (low > 0xffffu)
    {
      return -EIO;
    }

  if ((high == 0 && low == 0) || (high == 0xffffu && low == 0xffffu))
    {
      return -ENODEV;
    }

  *id = ((unsigned long)high << 16) | low;
  return 0;
}

int mii_restart_autoneg(mii_read_t read, mii_write_t write,
                        const void *context)
{
  unsigned int control;
  int ret;

  if (read == NULL || write == NULL)
    {
      return -EINVAL;
    }

  ret = read(context, PHY_CONTROL, &control);
  if (ret < 0)
    {
      return ret;
    }

  if (control > 0xffffu)
    {
      return -EIO;
    }

  if ((control & CONTROL_UNAVAILABLE) != 0)
    {
      return -EBUSY;
    }

  if ((control & CONTROL_AUTONEG) == 0)
    {
      return -ENOTSUP;
    }

  return write(context, PHY_CONTROL, control | CONTROL_RESTART);
}

int mii_negotiated_link(mii_read_t read, const void *context,
                        struct mii_link_s *link)
{
  struct mii_link_s result;
  unsigned int control;
  unsigned int status;
  unsigned int advertisement;
  unsigned int partner;
  unsigned int extended = 0;
  unsigned int gig_control = 0;
  unsigned int gig_status = 0;
  unsigned int common;
  int ret;

  if (read == NULL || link == NULL)
    {
      return -EINVAL;
    }

#define READ_PHY(reg, value) \
  do \
    { \
      ret = read(context, (reg), &(value)); \
      if (ret < 0) \
        { \
          return ret; \
        } \
      if ((value) > 0xffffu) \
        { \
          return -EIO; \
        } \
    } \
  while (0)

  READ_PHY(PHY_CONTROL, control);
  if ((control & CONTROL_AUTONEG) == 0)
    {
      return -ENOTSUP;
    }

  READ_PHY(PHY_STATUS, status);
  READ_PHY(PHY_STATUS, status);
  if ((status & (STATUS_LINK | STATUS_AUTONEG_DONE)) !=
      (STATUS_LINK | STATUS_AUTONEG_DONE) ||
      (control & CONTROL_UNAVAILABLE) != 0)
    {
      return -EAGAIN;
    }

  READ_PHY(PHY_ADVERTISEMENT, advertisement);
  READ_PHY(PHY_PARTNER, partner);
  if ((advertisement & ADV_SELECTOR_MASK) != ADV_ETHERNET ||
      (partner & ADV_SELECTOR_MASK) != ADV_ETHERNET)
    {
      return -ENOTSUP;
    }

  if ((partner & PARTNER_ACK) == 0)
    {
      return -EAGAIN;
    }

  if ((status & STATUS_EXTENDED) != 0)
    {
      READ_PHY(PHY_EXT_STATUS, extended);
      if ((extended & EXT_GIG_COPPER) != 0)
        {
          READ_PHY(PHY_GIG_CONTROL, gig_control);
          READ_PHY(PHY_GIG_STATUS, gig_status);
        }
    }

  if ((gig_control & 0x0200u) != 0 && (gig_status & 0x0800u) != 0)
    {
      result.speed_mbps = 1000;
      result.full_duplex = 1;
    }
  else if ((gig_control & 0x0100u) != 0 && (gig_status & 0x0400u) != 0)
    {
      result.speed_mbps = 1000;
      result.full_duplex = 0;
    }
  else
    {
      common = advertisement & partner;
      if ((common & 0x0200u) != 0)
        {
          return -ENOTSUP;
        }
      else if ((common & 0x0100u) != 0)
        {
          result.speed_mbps = 100;
          result.full_duplex = 1;
        }
      else if ((common & 0x0080u) != 0)
        {
          result.speed_mbps = 100;
          result.full_duplex = 0;
        }
      else if ((common & 0x0040u) != 0)
        {
          result.speed_mbps = 10;
          result.full_duplex = 1;
        }
      else if ((common & 0x0020u) != 0)
        {
          result.speed_mbps = 10;
          result.full_duplex = 0;
        }
      else
        {
          return -ENOTSUP;
        }
    }

  if (result.speed_mbps == 1000 && (gig_status & GIG_MASTER_FAULT) != 0)
    {
      return -EIO;
    }

  READ_PHY(PHY_CONTROL, control);
  READ_PHY(PHY_STATUS, status);
  if ((control & (CONTROL_AUTONEG | CONTROL_UNAVAILABLE)) != CONTROL_AUTONEG ||
      (status & (STATUS_LINK | STATUS_AUTONEG_DONE)) !=
        (STATUS_LINK | STATUS_AUTONEG_DONE))
    {
      return -EAGAIN;
    }

#undef READ_PHY

  *link = result;
  return 0;
}
