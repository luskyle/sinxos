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
#include "sinxos/arch/arch.h"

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
#define CONTROL_RESET           0x8000u
#define CONTROL_LOOPBACK        0x4000u
#define CONTROL_POWERDOWN       0x0800u
#define CONTROL_ISOLATE         0x0400u
#define CONTROL_UNAVAILABLE     0xce00u
#define CONTROL_RESTART         0x0200u
#define STATUS_EXTENDED         0x0100u
#define STATUS_AUTONEG_CAPABLE  0x0008u
#define STATUS_AUTONEG_DONE     0x0020u
#define STATUS_LINK             0x0004u
#define STATUS_10_HALF          0x0800u
#define STATUS_10_FULL          0x1000u
#define STATUS_100_HALF         0x2000u
#define STATUS_100_FULL         0x4000u
#define ADV_SELECTOR_MASK       0x001fu
#define ADV_ETHERNET            0x0001u
#define ADV_10_HALF             0x0020u
#define ADV_10_FULL             0x0040u
#define ADV_100_HALF            0x0080u
#define ADV_100_FULL            0x0100u
#define PARTNER_ACK             0x4000u
#define EXT_GIG_COPPER          0x3000u
#define EXT_GIG_FULL            0x2000u
#define GIG_ADVERTISE_FULL      0x0200u
#define GIG_ADVERTISE_HALF      0x0100u
#define GIG_ADVERTISE_MASK      (GIG_ADVERTISE_FULL | GIG_ADVERTISE_HALF)
#define GIG_MASTER_FAULT        0x8000u
#define MII_RESET_TIMEOUT_MS    600u
#define MII_RESTART_TIMEOUT_MS  1000u
#define MII_POLL_INTERVAL_MS    10u
#define MII_LINK_POLL_MS        100u
#define MII_LINK_MAX_TIMEOUT_MS 10000u

int mii_phy_id(mii_read_t mii_read, const void *context, unsigned long *id)
{
  unsigned int high;
  unsigned int low;
  int ret;

  if (mii_read == NULL || id == NULL)
    {
      return -EINVAL;
    }

  ret = mii_read(context, PHY_ID1, &high);
  if (ret < 0)
    {
      return ret;
    }

  if (high > 0xffffu)
    {
      return -EIO;
    }

  ret = mii_read(context, PHY_ID2, &low);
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

int mii_restart_autoneg(mii_read_t mii_read, mii_write_t mii_write,
                        const void *context)
{
  unsigned int control;
  int ret;

  if (mii_read == NULL || mii_write == NULL)
    {
      return -EINVAL;
    }

  ret = mii_read(context, PHY_CONTROL, &control);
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

  return mii_write(context, PHY_CONTROL, control | CONTROL_RESTART);
}

int mii_negotiated_link(mii_read_t mii_read, const void *context,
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

  if (mii_read == NULL || link == NULL)
    {
      return -EINVAL;
    }

#define READ_PHY(reg, value) \
  do \
    { \
      ret = mii_read(context, (reg), &(value)); \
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

static int mii_read16(mii_read_t mii_read, const void *context,
                      unsigned int reg, unsigned int *value)
{
  int ret = mii_read(context, reg, value);

  if (ret < 0)
    {
      return ret;
    }

  return *value > 0xffffu ? -EIO : 0;
}

static int mii_write_and_check(mii_read_t mii_read, mii_write_t mii_write,
                               const void *context, unsigned int reg,
                               unsigned int value)
{
  unsigned int observed;
  int ret;

  ret = mii_write(context, reg, value);
  if (ret < 0)
    {
      return ret;
    }

  ret = mii_read16(mii_read, context, reg, &observed);
  if (ret < 0)
    {
      return ret;
    }

  return observed == value ? 0 : -EIO;
}

static int mii_write_control(mii_read_t mii_read, mii_write_t mii_write,
                             const void *context, unsigned int control)
{
  unsigned int observed;
  int ret;

  ret = mii_write(context, PHY_CONTROL, control);
  if (ret < 0)
    {
      return ret;
    }

  ret = mii_read16(mii_read, context, PHY_CONTROL, &observed);
  if (ret < 0)
    {
      return ret;
    }

  return (observed & ~CONTROL_RESTART) == (control & ~CONTROL_RESTART) ?
         0 : -EIO;
}

static int mii_restore_config_raw(mii_read_t mii_read, mii_write_t mii_write,
                                  const void *context,
                                  const struct mii_phy_config_s *config)
{
  unsigned int control;
  int ret;

  ret = mii_write_and_check(mii_read, mii_write, context, PHY_ADVERTISEMENT,
                            config->advertise);
  if (ret < 0)
    {
      return ret;
    }

  if (config->has_gig_control != 0)
    {
      ret = mii_write_and_check(mii_read, mii_write, context, PHY_GIG_CONTROL,
                                config->gig_control);
      if (ret < 0)
        {
          return ret;
        }
    }

  control = config->control & ~(CONTROL_RESET | CONTROL_RESTART);
  if ((control & CONTROL_AUTONEG) != 0 &&
      (control & (CONTROL_POWERDOWN | CONTROL_ISOLATE)) == 0)
    {
      control |= CONTROL_RESTART;
    }

  return mii_write_control(mii_read, mii_write, context, control);
}

static int mii_wait_control(mii_read_t mii_read, const void *context,
                            unsigned int clear_bits, unsigned int set_bits,
                            unsigned int timeout_ms)
{
  unsigned int elapsed;
  unsigned int value;
  int ret;

  for (elapsed = 0; elapsed <= timeout_ms; elapsed += MII_POLL_INTERVAL_MS)
    {
      ret = mii_read16(mii_read, context, PHY_CONTROL, &value);
      if (ret < 0)
        {
          return ret;
        }

      if ((value & clear_bits) == 0 && (value & set_bits) == set_bits)
        {
          return 0;
        }

      if (elapsed == timeout_ms)
        {
          break;
        }

      up_mdelay(MII_POLL_INTERVAL_MS);
    }

  return -ETIMEDOUT;
}

int mii_phy_initialize(mii_read_t mii_read, mii_write_t mii_write,
                       const void *context, struct mii_phy_config_s *snapshot)
{
  struct mii_phy_config_s old;
  unsigned int status;
  unsigned int extended;
  unsigned int post_gig;
  unsigned int advertise;
  unsigned int gig_advertise = 0;
  unsigned int gig_target = 0;
  unsigned int control;
  unsigned long id;
  int ret;

  if (mii_read == NULL || mii_write == NULL || snapshot == NULL)
    {
      return -EINVAL;
    }

  ret = mii_phy_id(mii_read, context, &id);
  if (ret < 0)
    {
      return ret;
    }

  ret = mii_read16(mii_read, context, PHY_CONTROL, &old.control);
  if (ret < 0)
    {
      return ret;
    }

  if ((old.control & (CONTROL_RESET | CONTROL_RESTART)) != 0)
    {
      return -EBUSY;
    }

  ret = mii_read16(mii_read, context, PHY_ADVERTISEMENT, &old.advertise);
  if (ret < 0)
    {
      return ret;
    }

  ret = mii_read16(mii_read, context, PHY_STATUS, &status);
  if (ret < 0)
    {
      return ret;
    }

  ret = mii_read16(mii_read, context, PHY_STATUS, &status);
  if (ret < 0)
    {
      return ret;
    }

  old.gig_control = 0;
  old.has_gig_control = 0;
  if ((status & STATUS_EXTENDED) != 0)
    {
      ret = mii_read16(mii_read, context, PHY_GIG_CONTROL, &old.gig_control);
      if (ret < 0)
        {
          return ret;
        }

      old.has_gig_control = 1;
    }

  if ((status & STATUS_AUTONEG_CAPABLE) == 0)
    {
      return -ENOTSUP;
    }

  advertise = ADV_ETHERNET;
  if ((status & STATUS_10_HALF) != 0)
    {
      advertise |= ADV_10_HALF;
    }

  if ((status & STATUS_10_FULL) != 0)
    {
      advertise |= ADV_10_FULL;
    }

  if ((status & STATUS_100_HALF) != 0)
    {
      advertise |= ADV_100_HALF;
    }

  if ((status & STATUS_100_FULL) != 0)
    {
      advertise |= ADV_100_FULL;
    }

  if (advertise == ADV_ETHERNET)
    {
      return -ENOTSUP;
    }

  if ((status & STATUS_EXTENDED) != 0)
    {
      ret = mii_read16(mii_read, context, PHY_EXT_STATUS, &extended);
      if (ret < 0)
        {
          return ret;
        }

      if ((extended & EXT_GIG_FULL) != 0)
        {
          gig_advertise = GIG_ADVERTISE_FULL;
        }
    }

  /* The reset is the first mutation; all failures attempt rollback. */

  ret = mii_write(context, PHY_CONTROL, CONTROL_RESET);
  if (ret < 0)
    {
      goto rollback;
    }

  ret = mii_wait_control(mii_read, context, CONTROL_RESET, 0,
                         MII_RESET_TIMEOUT_MS);
  if (ret < 0)
    {
      goto rollback;
    }

  if ((status & STATUS_EXTENDED) != 0)
    {
      ret = mii_read16(mii_read, context, PHY_GIG_CONTROL, &post_gig);
      if (ret < 0)
        {
          goto rollback;
        }

      gig_target = (post_gig & ~GIG_ADVERTISE_MASK) | gig_advertise;
    }

  ret = mii_write_and_check(mii_read, mii_write, context, PHY_ADVERTISEMENT,
                            advertise);
  if (ret < 0)
    {
      goto rollback;
    }

  if ((status & STATUS_EXTENDED) != 0)
    {
      ret = mii_write_and_check(mii_read, mii_write, context, PHY_GIG_CONTROL,
                                gig_target);
      if (ret < 0)
        {
          goto rollback;
        }
    }

  ret = mii_write(context, PHY_CONTROL, CONTROL_AUTONEG | CONTROL_RESTART);
  if (ret < 0)
    {
      goto rollback;
    }

  ret = mii_wait_control(mii_read, context, CONTROL_RESET | CONTROL_RESTART,
                         CONTROL_AUTONEG, MII_RESTART_TIMEOUT_MS);
  if (ret < 0)
    {
      goto rollback;
    }

  ret = mii_read16(mii_read, context, PHY_ADVERTISEMENT, &control);
  if (ret < 0 || control != advertise)
    {
      ret = ret < 0 ? ret : -EIO;
      goto rollback;
    }

  if ((status & STATUS_EXTENDED) != 0)
    {
      ret = mii_read16(mii_read, context, PHY_GIG_CONTROL, &control);
      if (ret < 0 || control != gig_target)
        {
          ret = ret < 0 ? ret : -EIO;
          goto rollback;
        }
    }

  *snapshot = old;
  return 0;

rollback:
  return mii_restore_config_raw(mii_read, mii_write, context, &old) < 0 ?
         -EUCLEAN : ret;
}

int mii_phy_limit_speed(mii_read_t mii_read, mii_write_t mii_write,
                        const void *context, unsigned int max_speed,
                        struct mii_phy_config_s *snapshot)
{
  struct mii_phy_config_s old = { 0 };
  unsigned int status;
  unsigned int extended;
  unsigned int advertise;
  int ret;

  if (mii_read == NULL || mii_write == NULL || snapshot == NULL ||
      (max_speed != 10 && max_speed != 100))
    {
      return -EINVAL;
    }

  ret = mii_read16(mii_read, context, PHY_CONTROL, &old.control);
  if (ret < 0)
    {
      return ret;
    }

  if ((old.control & CONTROL_UNAVAILABLE) != 0 ||
      (old.control & CONTROL_AUTONEG) == 0)
    {
      return -EBUSY;
    }

  ret = mii_read16(mii_read, context, PHY_ADVERTISEMENT, &old.advertise);
  if (ret < 0)
    {
      return ret;
    }

  if ((old.advertise & ADV_SELECTOR_MASK) != ADV_ETHERNET)
    {
      return -ENOTSUP;
    }

  /* Do not enable a mode the caller did not already advertise. */

  advertise = old.advertise & ~0x0200u; /* Unsupported 100BASE-T4 */
  if (max_speed == 10)
    {
      advertise &= ~(ADV_100_HALF | ADV_100_FULL);
    }

  if ((advertise & (ADV_10_HALF | ADV_10_FULL |
                    ADV_100_HALF | ADV_100_FULL)) == 0)
    {
      return -ENOTSUP;
    }

  ret = mii_read16(mii_read, context, PHY_STATUS, &status);
  if (ret < 0)
    {
      return ret;
    }

  if ((status & STATUS_AUTONEG_CAPABLE) == 0)
    {
      return -ENOTSUP;
    }

  if ((status & STATUS_EXTENDED) != 0)
    {
      ret = mii_read16(mii_read, context, PHY_EXT_STATUS, &extended);
      if (ret < 0)
        {
          return ret;
        }

      if ((extended & EXT_GIG_COPPER) != 0)
        {
          ret = mii_read16(mii_read, context, PHY_GIG_CONTROL,
                            &old.gig_control);
          if (ret < 0)
            {
              return ret;
            }

          old.has_gig_control = 1;
        }
    }

  ret = mii_write_and_check(mii_read, mii_write, context,
                            PHY_ADVERTISEMENT, advertise);
  if (ret == 0 && old.has_gig_control)
    {
      ret = mii_write_and_check(mii_read, mii_write, context, PHY_GIG_CONTROL,
                                old.gig_control & ~GIG_ADVERTISE_MASK);
    }

  if (ret == 0)
    {
      ret = mii_write_control(mii_read, mii_write, context,
                              old.control | CONTROL_RESTART);
    }

  if (ret == 0)
    {
      ret = mii_wait_control(mii_read, context, CONTROL_RESTART,
                              CONTROL_AUTONEG, MII_RESTART_TIMEOUT_MS);
    }

  if (ret < 0)
    {
      return mii_restore_config_raw(mii_read, mii_write, context, &old) < 0 ?
             -EUCLEAN : ret;
    }

  *snapshot = old;
  return 0;
}

int mii_phy_restore(mii_read_t mii_read, mii_write_t mii_write,
                    const void *context,
                    const struct mii_phy_config_s *snapshot)
{
  if (mii_read == NULL || mii_write == NULL || snapshot == NULL ||
      snapshot->control > 0xffffu || snapshot->advertise > 0xffffu ||
      snapshot->gig_control > 0xffffu || snapshot->has_gig_control > 1 ||
      (snapshot->control & CONTROL_RESET) != 0)
    {
      return -EINVAL;
    }

  return mii_restore_config_raw(mii_read, mii_write, context, snapshot) < 0 ?
         -EUCLEAN : 0;
}

int mii_phy_wait_link(mii_read_t mii_read, const void *context,
                      unsigned int timeout_ms, struct mii_link_s *link)
{
  struct mii_link_s result;
  unsigned int elapsed;
  unsigned int step;
  int ret;

  if (mii_read == NULL || link == NULL || timeout_ms == 0 ||
      timeout_ms > MII_LINK_MAX_TIMEOUT_MS)
    {
      return -EINVAL;
    }

  for (elapsed = 0; ; )
    {
      ret = mii_negotiated_link(mii_read, context, &result);
      if (ret == 0)
        {
          *link = result;
          return 0;
        }

      if (ret != -EAGAIN)
        {
          return ret;
        }

      if (elapsed >= timeout_ms)
        {
          break;
        }

      step = timeout_ms - elapsed;
      if (step > MII_LINK_POLL_MS)
        {
          step = MII_LINK_POLL_MS;
        }

      up_mdelay(step);
      elapsed += step;
    }

  return -ETIMEDOUT;
}
