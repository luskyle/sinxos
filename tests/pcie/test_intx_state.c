/****************************************************************************
 * tests/pcie/test_intx_state.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/pci/pcie_intx_state.h"

static uint8_t config[256];
static unsigned int reads;
static unsigned int writes;
static unsigned int fail_read;
static unsigned int fail_write;
static bool lie_write;

static int read16(void *context, unsigned int offset, uint16_t *value)
{
  assert(context == config && offset <= 0xfeu && (offset & 1u) == 0);
  reads++;
  if (fail_read == reads)
    {
      return -EIO;
    }
  *value = config[offset] | (uint16_t)config[offset + 1u] << 8;
  return 0;
}

static int write16(void *context, unsigned int offset, uint16_t value)
{
  assert(context == config && offset <= 0xfeu && (offset & 1u) == 0);
  writes++;
  if (fail_write == writes)
    {
      return -EIO;
    }
  if (!lie_write)
    {
      config[offset] = (uint8_t)value;
      config[offset + 1u] = (uint8_t)(value >> 8);
    }
  return 0;
}

static void reset(void)
{
  memset(config, 0, sizeof(config));
  config[0] = 0x06;
  config[1] = 0x12;
  config[2] = 0x83;
  config[3] = 0x34;
  config[6] = 0x10;
  config[0x34] = 0x80;
  config[0x80] = 0x05;
  config[0x81] = 0;
  config[0x3d] = 1;
  config[0x04] = 0x06;
  config[0x05] = 0x04;
  reads = writes = 0;
  fail_read = fail_write = 0;
  lie_write = false;
}

static void initialize(struct pcie_capability_list_s *caps,
                       struct pcie_intx_state_s *state)
{
  memset(state, 0, sizeof(*state));
  assert(pcie_capability_enumerate(read16, config, caps) == 0);
  assert(pcie_intx_state_initialize(state, read16, write16, config, caps) ==
         0);
  assert(!state->active && writes == 0);
}

int main(void)
{
  struct pcie_capability_list_s caps;
  struct pcie_intx_state_s state;

  reset();
  assert(pcie_capability_enumerate(read16, config, &caps) == 0);
  assert(pcie_intx_state_initialize(NULL, read16, write16, config, &caps) ==
         -EINVAL);
  assert(pcie_intx_state_initialize(&state, NULL, write16, config, &caps) ==
         -EINVAL);
  assert(pcie_intx_state_initialize(&state, read16, write16, NULL, &caps) ==
         -EINVAL);
  assert(pcie_intx_state_initialize(&state, read16, write16, config, NULL) ==
         -EINVAL);
  caps.interrupt_pin = 0;
  assert(pcie_intx_state_initialize(&state, read16, write16, config, &caps) ==
         -EINVAL);
  caps.interrupt_pin = 5;
  assert(pcie_intx_state_initialize(&state, read16, write16, config, &caps) ==
         -EINVAL);

  reset();
  assert(pcie_capability_enumerate(read16, config, &caps) == 0);
  caps.command = 0x0006u;
  assert(pcie_intx_state_initialize(&state, read16, write16, config, &caps) ==
         -EBUSY);

  reset();
  config[0x05] = 0;
  assert(pcie_capability_enumerate(read16, config, &caps) == 0);
  assert(caps.command == 0x0006u);
  assert(pcie_intx_state_initialize(&state, read16, write16, config, &caps) ==
         0);
  assert(pcie_intx_state_enable(&state) == 0 && writes == 0 && state.active);
  assert(pcie_intx_state_restore(&state) == 0 && writes == 0 &&
         !state.active);

  reset();
  initialize(&caps, &state);
  state.write16 = NULL;
  assert(pcie_intx_state_prepare(&state) == 0);
  assert(pcie_intx_state_enable(&state) == -ENOTSUP && !state.active);

  reset();
  initialize(&caps, &state);
  assert(pcie_intx_state_prepare(&state) == 0);
  config[0x04] ^= 2u;
  assert(pcie_intx_state_prepare(&state) == -EBUSY);
  config[0x04] ^= 2u;
  assert(pcie_intx_state_enable(&state) == 0);
  assert(state.active && writes == 1);
  assert(config[0x04] == 0x06 && config[0x05] == 0x00);
  assert(pcie_intx_state_enable(&state) == -EBUSY);
  assert(pcie_intx_state_restore(&state) == 0);
  assert(!state.active && writes == 2);
  assert(config[0x04] == 0x06 && config[0x05] == 0x04);
  assert(pcie_intx_state_restore(&state) == 0 && writes == 2);

  reset();
  initialize(&caps, &state);
  config[0x04] ^= 2u;
  assert(pcie_intx_state_enable(&state) == -EBUSY && writes == 0);

  reset();
  initialize(&caps, &state);
  fail_write = 1;
  assert(pcie_intx_state_enable(&state) == -EIO && state.active);
  assert(config[0x04] == 0x06);
  assert(pcie_intx_state_restore(&state) == 0 && !state.active);

  reset();
  initialize(&caps, &state);
  lie_write = true;
  assert(pcie_intx_state_enable(&state) == -EIO && state.active);
  assert(config[0x04] == 0x06);
  assert(pcie_intx_state_restore(&state) == 0 && !state.active);

  reset();
  initialize(&caps, &state);
  fail_read = reads + 2u;
  assert(pcie_intx_state_enable(&state) == -EIO && state.active);
  assert(config[0x04] == 0x06 && config[0x05] == 0x00);
  fail_read = 0;
  assert(pcie_intx_state_restore(&state) == 0 && !state.active);
  assert(config[0x04] == 0x06 && config[0x05] == 0x04);

  reset();
  initialize(&caps, &state);
  assert(pcie_intx_state_enable(&state) == 0);
  fail_write = writes + 1u;
  assert(pcie_intx_state_restore(&state) == -EIO && state.active);
  fail_write = 0;
  assert(pcie_intx_state_restore(&state) == 0 && !state.active);
  assert(config[0x04] == 0x06 && config[0x05] == 0x04);

  reset();
  initialize(&caps, &state);
  assert(pcie_intx_state_enable(&state) == 0);
  config[0x04] ^= 2u;
  fail_write = 0;
  unsigned int before = writes;
  assert(pcie_intx_state_restore(&state) == -EBUSY && state.active);
  assert(writes == before);

  puts("PCI INTx command state tests passed.");
  return 0;
}
