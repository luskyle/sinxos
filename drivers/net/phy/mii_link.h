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

struct mii_phy_config_s
{
  unsigned int control;
  unsigned int advertise;
  unsigned int gig_control;
  unsigned int has_gig_control;
};

/* Read both identification registers; output is unchanged on failure.
 * All-zero and all-one identifiers are treated as an absent PHY.
 */

int mii_phy_id(mii_read_t mii_read, const void *context, unsigned long *id);

/* Caller owns and serializes PHY configuration across the read and write.
 * A write error may leave the restart in progress; do not retry blindly.
 */

int mii_restart_autoneg(mii_read_t mii_read, mii_write_t mii_write,
                        const void *context);

/* Read an already negotiated copper link; output is unchanged on failure.
 * The callback returns a 16-bit Clause 22 register value on success.
 */

int mii_negotiated_link(mii_read_t mii_read, const void *context,
                        struct mii_link_s *link);

/* Perform a bounded Clause 22 soft reset, advertise supported 10/100
 * half/full modes and 1000BASE-T copper, then restart autonegotiation.
 * Requires exclusive PHY/MDIO ownership. Does not wait for link-up. Only
 * the three saved registers are restored on failure; PHY-specific settings
 * outside them may be reset. A failed initialize leaves snapshot unchanged.
 * -EUCLEAN means rollback could not be verified.
 */

int mii_phy_initialize(mii_read_t mii_read, mii_write_t mii_write,
                       const void *context, struct mii_phy_config_s *snapshot);

/* Temporarily limit an already enabled copper autonegotiation to the
 * currently advertised 10/100 modes at or below max_speed (10 or 100).
 * No PHY reset or vendor register writes. Preserve pause/selector and
 * master/slave settings; clear 1000BASE-T advertisement when present.
 * Requires exclusive MDIO/PHY ownership and interrupts the link. Failure
 * leaves snapshot unchanged and attempts rollback; -EUCLEAN means unknown.
 */

int mii_phy_limit_speed(mii_read_t mii_read, mii_write_t mii_write,
                        const void *context, unsigned int max_speed,
                        struct mii_phy_config_s *snapshot);

/* Restore a successful initialize/limit snapshot and verify readback. Restarts
 * autonegotiation only when the snapshot had it enabled while neither
 * power-down nor isolation was set. -EUCLEAN means the PHY state is unknown.
 */

int mii_phy_restore(mii_read_t mii_read, mii_write_t mii_write,
                    const void *context,
                    const struct mii_phy_config_s *snapshot);

/* Poll a bounded timeout for completed autonegotiation and a supported
 * copper link. Output is unchanged on failure; does not configure the PHY.
 */

int mii_phy_wait_link(mii_read_t mii_read, const void *context,
                      unsigned int timeout_ms, struct mii_link_s *link);

#endif
