/****************************************************************************
 * drivers/clock/bcm2835_aux_gate.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "bcm2835_aux_gate.h"

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool controller_valid(const struct bcm2835_aux_gate_controller_s *ctl)
{
  return ctl != NULL && ctl->identity == ctl;
}

static bool member(const struct bcm2835_aux_gate_s *gate)
{
  const struct bcm2835_aux_gate_s *item;
  if (gate == NULL || !gate->active ||
      !controller_valid(gate->controller))
    {
      return false;
    }
  for (item = gate->controller->leases; item != NULL; item = item->next)
    {
      if (item == gate)
        {
          return true;
        }
    }
  return false;
}

static int read_enables(struct bcm2835_aux_gate_controller_s *ctl,
                        uint32_t *value)
{
  int ret = normal(ctl->ops.read(ctl->ops.context,
                                 BCM2835_AUX_GATE_REGISTER, value));
  ctl->ops.barrier(ctl->ops.context);
  return ret;
}

static int verify(struct bcm2835_aux_gate_controller_s *ctl, uint32_t expected)
{
  uint32_t value;
  int ret = read_enables(ctl, &value);
  return ret < 0 ? ret : value == expected ? 0 : -EUCLEAN;
}

static int fault(struct bcm2835_aux_gate_controller_s *ctl,
                 struct bcm2835_aux_gate_s *gate, int error)
{
  ctl->fault = true;
  ctl->fault_gate = gate;
  return normal(error);
}

static int change(struct bcm2835_aux_gate_s *gate, uint32_t desired)
{
  if (!member(gate))
    {
      return -ENOENT;
    }
  struct bcm2835_aux_gate_controller_s *ctl = gate->controller;
  if (ctl->fault)
    {
      return -EUCLEAN;
    }
  uint32_t actual;
  int ret = read_enables(ctl, &actual);
  if (ret < 0)
    {
      return fault(ctl, gate, ret);
    }
  if (actual != ctl->current)
    {
      return fault(ctl, gate, -EUCLEAN);
    }
  if (actual == desired)
    {
      gate->enabled = (desired & (1u << gate->index)) != 0;
      return 0;
    }

  ctl->fault = true;
  ctl->fault_gate = gate;
  ret = normal(ctl->ops.write(ctl->ops.context, BCM2835_AUX_GATE_REGISTER,
                              desired));
  ctl->ops.barrier(ctl->ops.context);
  if (ret < 0)
    {
      return ret;
    }
  ret = verify(ctl, desired);
  if (ret < 0)
    {
      return ret == -EUCLEAN ? ret : normal(ret);
    }
  ctl->current = desired;
  ctl->fault = false;
  ctl->fault_gate = NULL;
  gate->enabled = (desired & (1u << gate->index)) != 0;
  return 0;
}

int bcm2835_aux_gate_initialize(struct bcm2835_aux_gate_controller_s *ctl,
                                const struct bcm2835_aux_gate_ops_s *ops)
{
  if (ctl == NULL || ops == NULL || !ops->read || !ops->write ||
      !ops->barrier || ctl->identity != NULL)
    {
      return -EINVAL;
    }
  struct bcm2835_aux_gate_controller_s result;
  memset(&result, 0, sizeof(result));
  result.ops = *ops;
  int ret = read_enables(&result, &result.original);
  if (ret < 0)
    {
      return ret;
    }
  result.current = result.original;
  result.identity = ctl;
  *ctl = result;
  return 0;
}

int bcm2835_aux_gate_acquire(struct bcm2835_aux_gate_controller_s *ctl,
                             struct bcm2835_aux_gate_s *gate,
                             unsigned int index)
{
  if (!controller_valid(ctl) || gate == NULL ||
      index >= BCM2835_AUX_GATE_COUNT)
    {
      return -EINVAL;
    }
  if (ctl->fault)
    {
      return -EUCLEAN;
    }
  if (gate->active || gate->controller != NULL)
    {
      return -EBUSY;
    }
  for (struct bcm2835_aux_gate_s *item = ctl->leases; item != NULL;
       item = item->next)
    {
      if (item->index == index)
        {
          return -EBUSY;
        }
    }

  gate->controller = ctl;
  gate->index = index;
  gate->active = true;
  gate->enabled = (ctl->current & (1u << index)) != 0;
  gate->next = ctl->leases;
  ctl->leases = gate;

  uint32_t actual;
  int ret = read_enables(ctl, &actual);
  if (ret < 0)
    {
      return fault(ctl, gate, ret);
    }
  if (actual != ctl->current)
    {
      return fault(ctl, gate, -EUCLEAN);
    }
  gate->enabled = (actual & (1u << index)) != 0;
  return 0;
}

int bcm2835_aux_gate_enable(struct bcm2835_aux_gate_s *gate)
{
  if (!member(gate))
    {
      return -ENOENT;
    }
  return change(gate, gate->controller->current | (1u << gate->index));
}

int bcm2835_aux_gate_disable(struct bcm2835_aux_gate_s *gate)
{
  if (!member(gate))
    {
      return -ENOENT;
    }
  return change(gate, gate->controller->current & ~(1u << gate->index));
}

int bcm2835_aux_gate_restore(struct bcm2835_aux_gate_s *gate)
{
  if (!member(gate))
    {
      return -ENOENT;
    }
  struct bcm2835_aux_gate_controller_s *ctl = gate->controller;
  uint32_t original = (ctl->original >> gate->index) & 1u;
  uint32_t desired = (ctl->current & ~(1u << gate->index)) |
                     (original << gate->index);
  return change(gate, desired);
}

int bcm2835_aux_gate_release(struct bcm2835_aux_gate_s *gate)
{
  if (!member(gate) || gate->controller->fault)
    {
      return !member(gate) ? -ENOENT : -EUCLEAN;
    }
  struct bcm2835_aux_gate_controller_s *ctl = gate->controller;
  uint32_t expected = (ctl->original >> gate->index) & 1u;
  if (((ctl->current >> gate->index) & 1u) != expected)
    {
      return -EBUSY;
    }
  int ret = verify(ctl, ctl->current);
  if (ret < 0)
    {
      return fault(ctl, gate, ret);
    }
  struct bcm2835_aux_gate_s **link = &ctl->leases;
  while (*link != NULL && *link != gate)
    {
      link = &(*link)->next;
    }
  *link = gate->next;
  gate->controller = NULL;
  gate->next = NULL;
  gate->index = 0;
  gate->active = false;
  gate->enabled = false;
  return 0;
}

int bcm2835_aux_gate_recover_release(struct bcm2835_aux_gate_s *gate)
{
  if (!member(gate))
    {
      return -ENOENT;
    }
  struct bcm2835_aux_gate_controller_s *ctl = gate->controller;
  if (ctl->fault && ctl->fault_gate != gate)
    {
      return -EUCLEAN;
    }
  uint32_t bit = 1u << gate->index;
  uint32_t actual;
  int ret = read_enables(ctl, &actual);
  if (ret < 0)
    {
      return fault(ctl, gate, ret);
    }
  if (((actual ^ ctl->current) & ~bit) != 0)
    {
      return fault(ctl, gate, -EUCLEAN);
    }
  uint32_t target = (actual & ~bit) | (ctl->original & bit);
  if (actual != target)
    {
      ret = normal(ctl->ops.write(ctl->ops.context,
                                  BCM2835_AUX_GATE_REGISTER, target));
      ctl->ops.barrier(ctl->ops.context);
      if (ret < 0)
        {
          return fault(ctl, gate, ret);
        }
      ret = verify(ctl, target);
      if (ret < 0)
        {
          return fault(ctl, gate, ret);
        }
    }
  ctl->current = target;
  ctl->fault = false;
  ctl->fault_gate = NULL;
  struct bcm2835_aux_gate_s **link = &ctl->leases;
  while (*link != NULL && *link != gate)
    {
      link = &(*link)->next;
    }
  *link = gate->next;
  gate->controller = NULL;
  gate->next = NULL;
  gate->index = 0;
  gate->active = false;
  gate->enabled = false;
  return 0;
}

int bcm2835_aux_gate_uninitialize(struct bcm2835_aux_gate_controller_s *ctl)
{
  if (!controller_valid(ctl))
    {
      return -ENODEV;
    }
  if (ctl->leases != NULL || ctl->fault ||
      ctl->current != ctl->original)
    {
      return ctl->fault ? -EUCLEAN : -EBUSY;
    }
  int ret = verify(ctl, ctl->original);
  if (ret < 0)
    {
      return ret;
    }
  memset(ctl, 0, sizeof(*ctl));
  return 0;
}
