/****************************************************************************
 * drivers/pci/pcie_intx_state.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "pcie_intx_state.h"

static int read_command(struct pcie_intx_state_s *state, uint16_t *value)
{
  int ret = state->read16(state->context, 0x04u, value);
  return ret > 0 ? -EIO : ret;
}

static int write_command(struct pcie_intx_state_s *state, uint16_t value)
{
  int ret = state->write16(state->context, 0x04u, value);
  if (ret != 0)
    {
      return ret > 0 ? -EIO : ret;
    }
  uint16_t after = 0;
  ret = read_command(state, &after);
  return ret < 0 ? ret : after == value ? 0 : -EIO;
}

int pcie_intx_state_initialize(struct pcie_intx_state_s *state,
                               pcie_cfg16_s read16,
                               int (*write16)(void *context,
                                              unsigned int offset,
                                              uint16_t value),
                               void *context,
                               const struct pcie_capability_list_s *caps)
{
  if (state == NULL || state->identity != NULL || read16 == NULL ||
      context == NULL || caps == NULL || caps->interrupt_pin < 1u ||
      caps->interrupt_pin > 4u)
    {
      return -EINVAL;
    }

  uint16_t command = 0;
  int ret = read16(context, 0x04u, &command);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (command != caps->command)
    {
      return -EBUSY;
    }

  memset(state, 0, sizeof(*state));
  state->identity = state;
  state->read16 = read16;
  state->write16 = write16;
  state->context = context;
  state->original_command = command;
  state->active_command = command;
  return 0;
}

int pcie_intx_state_enable(struct pcie_intx_state_s *state)
{
  if (state == NULL || state->identity != state || state->read16 == NULL)
    {
      return -EINVAL;
    }
  if (state->write16 == NULL)
    {
      return -ENOTSUP;
    }
  if (state->active)
    {
      return -EBUSY;
    }
  uint16_t command = 0;
  int ret = read_command(state, &command);
  if (ret < 0)
    {
      return ret;
    }
  if (command != state->original_command)
    {
      return -EBUSY;
    }
  uint16_t target = (uint16_t)(command & ~PCIE_COMMAND_INTX_DISABLE);
  state->active_command = target;
  state->active = true;
  if (target == command)
    {
      return 0;
    }
  ret = write_command(state, target);
  if (ret < 0)
    {
      return ret;
    }
  return 0;
}

int pcie_intx_state_prepare(struct pcie_intx_state_s *state)
{
  uint16_t command = 0;
  int ret;

  if (state == NULL || state->identity != state ||
      state->read16 == NULL || state->write16 == NULL || state->active)
    {
      return state != NULL && state->active ? -EBUSY : -EINVAL;
    }
  ret = read_command(state, &command);
  if (ret < 0)
    {
      return ret;
    }
  return command == state->original_command ? 0 : -EBUSY;
}

int pcie_intx_state_restore(struct pcie_intx_state_s *state)
{
  if (state == NULL || state->identity != state || state->read16 == NULL)
    {
      return -EINVAL;
    }
  if (!state->active)
    {
      return 0;
    }
  if (state->write16 == NULL)
    {
      return -ENOTSUP;
    }
  uint16_t command = 0;
  int ret = read_command(state, &command);
  if (ret < 0)
    {
      return ret;
    }
  if (command != state->active_command)
    {
      if (command != state->original_command)
        {
          return -EBUSY;
        }
      state->active = false;
      return 0;
    }
  if (state->active_command == state->original_command)
    {
      state->active = false;
      return 0;
    }
  ret = write_command(state, state->original_command);
  if (ret == 0)
    {
      state->active = false;
    }
  return ret;
}
