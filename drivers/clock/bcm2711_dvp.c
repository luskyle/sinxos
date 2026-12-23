/****************************************************************************
 * drivers/clock/bcm2711_dvp.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_dvp.h"

#define DVP_GATE(port) (UINT32_C(1) << (3u + (port)))
#define DVP_GATE_MASK 0x18u

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool valid(const struct bcm2711_dvp_s *dvp)
{
  return dvp != NULL && dvp->identity == dvp;
}

static bool member(const struct bcm2711_dvp_lease_s *lease)
{
  const struct bcm2711_dvp_lease_s *item;

  if (lease == NULL || !lease->active || !valid(lease->controller))
    {
      return false;
    }
  for (item = lease->controller->leases; item != NULL; item = item->next)
    {
      if (item == lease)
        {
          return true;
        }
    }
  return false;
}

static int read_config(struct bcm2711_dvp_s *dvp, uint32_t *value)
{
  int ret = normal(dvp->ops.read(dvp->ops.context,
                                 BCM2711_DVP_MISC_CONFIG, value));
  dvp->ops.barrier(dvp->ops.context);
  return ret;
}

static int verify(struct bcm2711_dvp_s *dvp, uint32_t expected)
{
  uint32_t value;
  int ret = read_config(dvp, &value);
  return ret < 0 ? ret : value == expected ? 0 : -EUCLEAN;
}

static int fault(struct bcm2711_dvp_s *dvp,
                 struct bcm2711_dvp_lease_s *lease, int error)
{
  dvp->fault = true;
  dvp->fault_lease = lease;
  return normal(error);
}

static int change(struct bcm2711_dvp_lease_s *lease, uint32_t desired)
{
  struct bcm2711_dvp_s *dvp;
  uint32_t actual;
  uint32_t bit;
  int ret;

  if (!member(lease))
    {
      return -ENOENT;
    }
  dvp = lease->controller;
  if (dvp->fault)
    {
      return -EUCLEAN;
    }
  bit = DVP_GATE(lease->port);
  ret = read_config(dvp, &actual);
  if (ret < 0)
    {
      return fault(dvp, lease, ret);
    }
  if (actual != dvp->current)
    {
      return fault(dvp, lease, -EUCLEAN);
    }
  if (actual == desired)
    {
      lease->enabled = (desired & bit) == 0u;
      return 0;
    }

  /* A failed write may have changed the shared register. Retain the lease
   * until recover_release proves the original bit and all other bits. */
  dvp->fault = true;
  dvp->fault_lease = lease;
  ret = normal(dvp->ops.write(dvp->ops.context,
                              BCM2711_DVP_MISC_CONFIG, desired));
  dvp->ops.barrier(dvp->ops.context);
  if (ret < 0)
    {
      return ret;
    }
  ret = verify(dvp, desired);
  if (ret < 0)
    {
      return ret;
    }
  dvp->current = desired;
  dvp->fault = false;
  dvp->fault_lease = NULL;
  lease->enabled = (desired & bit) == 0u;
  return 0;
}

int bcm2711_dvp_initialize(struct bcm2711_dvp_s *dvp,
                           const struct bcm2711_dvp_ops_s *ops)
{
  struct bcm2711_dvp_s result;
  int ret;

  if (dvp == NULL || ops == NULL || !ops->read || !ops->write ||
      !ops->barrier || dvp->identity != NULL)
    {
      return -EINVAL;
    }
  memset(&result, 0, sizeof(result));
  result.ops = *ops;
  ret = read_config(&result, &result.original);
  if (ret < 0)
    {
      return ret;
    }
  result.current = result.original;
  result.identity = dvp;
  *dvp = result;
  return 0;
}

int bcm2711_dvp_acquire(struct bcm2711_dvp_s *dvp,
                        struct bcm2711_dvp_lease_s *lease,
                        unsigned int port)
{
  struct bcm2711_dvp_lease_s *item;
  uint32_t actual;
  int ret;

  if (dvp == NULL || !valid(dvp) || lease == NULL ||
      port >= BCM2711_DVP_PORT_COUNT)
    {
      return -EINVAL;
    }
  if (dvp->fault)
    {
      return -EUCLEAN;
    }
  if (lease->active || lease->controller != NULL)
    {
      return -EBUSY;
    }
  for (item = dvp->leases; item != NULL; item = item->next)
    {
      if (item->port == port)
        {
          return -EBUSY;
        }
    }

  lease->controller = dvp;
  lease->port = port;
  lease->active = true;
  lease->enabled = (dvp->current & DVP_GATE(port)) == 0u;
  lease->next = dvp->leases;
  dvp->leases = lease;

  ret = read_config(dvp, &actual);
  if (ret < 0)
    {
      return fault(dvp, lease, ret);
    }
  if (actual != dvp->current)
    {
      return fault(dvp, lease, -EUCLEAN);
    }
  lease->enabled = (actual & DVP_GATE(port)) == 0u;
  return 0;
}

int bcm2711_dvp_enable(struct bcm2711_dvp_lease_s *lease)
{
  uint32_t desired;

  if (!member(lease))
    {
      return -ENOENT;
    }
  desired = lease->controller->current & ~DVP_GATE(lease->port);
  return change(lease, desired);
}

int bcm2711_dvp_disable(struct bcm2711_dvp_lease_s *lease)
{
  uint32_t desired;

  if (!member(lease))
    {
      return -ENOENT;
    }
  desired = lease->controller->current | DVP_GATE(lease->port);
  return change(lease, desired);
}

int bcm2711_dvp_restore(struct bcm2711_dvp_lease_s *lease)
{
  uint32_t bit;
  uint32_t desired;

  if (!member(lease))
    {
      return -ENOENT;
    }
  bit = DVP_GATE(lease->port);
  desired = (lease->controller->current & ~bit) |
            (lease->controller->original & bit);
  return change(lease, desired);
}

int bcm2711_dvp_release(struct bcm2711_dvp_lease_s *lease)
{
  struct bcm2711_dvp_s *dvp;
  uint32_t bit;
  int ret;

  if (!member(lease))
    {
      return -ENOENT;
    }
  dvp = lease->controller;
  if (dvp->fault)
    {
      return -EUCLEAN;
    }
  bit = DVP_GATE(lease->port);
  if (((dvp->current ^ dvp->original) & bit) != 0u)
    {
      return -EBUSY;
    }
  ret = verify(dvp, dvp->current);
  if (ret < 0)
    {
      return fault(dvp, lease, ret);
    }
  for (struct bcm2711_dvp_lease_s **link = &dvp->leases;
       *link != NULL; link = &(*link)->next)
    {
      if (*link == lease)
        {
          *link = lease->next;
          break;
        }
    }
  lease->controller = NULL;
  lease->next = NULL;
  lease->port = 0u;
  lease->active = false;
  lease->enabled = false;
  return 0;
}

int bcm2711_dvp_recover_release(struct bcm2711_dvp_lease_s *lease)
{
  struct bcm2711_dvp_s *dvp;
  uint32_t actual;
  uint32_t bit;
  uint32_t target;
  int ret;

  if (!member(lease))
    {
      return -ENOENT;
    }
  dvp = lease->controller;
  if (dvp->fault && dvp->fault_lease != lease)
    {
      return -EUCLEAN;
    }
  bit = DVP_GATE(lease->port);
  ret = read_config(dvp, &actual);
  if (ret < 0)
    {
      return fault(dvp, lease, ret);
    }
  if (((actual ^ dvp->current) & ~(DVP_GATE_MASK | bit)) != 0u)
    {
      return fault(dvp, lease, -EUCLEAN);
    }
  target = (actual & ~bit) | (dvp->original & bit);
  if (actual != target)
    {
      ret = normal(dvp->ops.write(dvp->ops.context,
                                  BCM2711_DVP_MISC_CONFIG, target));
      dvp->ops.barrier(dvp->ops.context);
      if (ret < 0)
        {
          return fault(dvp, lease, ret);
        }
      ret = verify(dvp, target);
      if (ret < 0)
        {
          return fault(dvp, lease, ret);
        }
    }
  dvp->current = target;
  dvp->fault = false;
  dvp->fault_lease = NULL;
  for (struct bcm2711_dvp_lease_s **link = &dvp->leases;
       *link != NULL; link = &(*link)->next)
    {
      if (*link == lease)
        {
          *link = lease->next;
          break;
        }
    }
  lease->controller = NULL;
  lease->next = NULL;
  lease->port = 0u;
  lease->active = false;
  lease->enabled = false;
  return 0;
}

int bcm2711_dvp_uninitialize(struct bcm2711_dvp_s *dvp)
{
  int ret;

  if (!valid(dvp))
    {
      return -ENODEV;
    }
  if (dvp->leases != NULL || dvp->fault || dvp->current != dvp->original)
    {
      return dvp->fault ? -EUCLEAN : -EBUSY;
    }
  ret = verify(dvp, dvp->original);
  if (ret < 0)
    {
      return ret;
    }
  memset(dvp, 0, sizeof(*dvp));
  return 0;
}

int bcm2711_dvp_reset_unavailable(struct bcm2711_dvp_s *dvp,
                                  unsigned int port)
{
  (void)port;
  if (!valid(dvp))
    {
      return -ENODEV;
    }
  return -ENOTSUP;
}
