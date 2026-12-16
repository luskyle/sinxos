/****************************************************************************
 * drivers/net/phy/mii_link.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __DRIVERS_NET_PHY_MII_LINK_H
#define __DRIVERS_NET_PHY_MII_LINK_H

struct mii_link_s
{
  unsigned int speed_mbps;
  unsigned int full_duplex;
};

typedef int (*mii_read_t)(const void *context, unsigned int reg,
                          unsigned int *value);
typedef int (*mii_write_t)(const void *context, unsigned int reg,
                           unsigned int value);

/* Read both identification registers; output is unchanged on failure.
 * All-zero and all-one identifiers are treated as an absent PHY.
 */

int mii_phy_id(mii_read_t read, const void *context, unsigned long *id);

/* Caller owns and serializes PHY configuration across the read and write.
 * A write error may leave the restart in progress; do not retry blindly.
 */

int mii_restart_autoneg(mii_read_t read, mii_write_t write,
                        const void *context);

/* Read an already negotiated copper link; output is unchanged on failure.
 * The callback returns a 16-bit Clause 22 register value on success.
 */

int mii_negotiated_link(mii_read_t read, const void *context,
                        struct mii_link_s *link);

#endif
