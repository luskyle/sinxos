/****************************************************************************
 * tests/pcie/test_intx_session.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/pci/pcie_intx_session.h"

static uint8_t config[256];
static unsigned int attach_calls;
static unsigned int detach_calls;
static unsigned int enable_calls;
static unsigned int disable_calls;
static unsigned int handler_calls;
static int attach_error;
static int detach_error;
static int enable_error;
static int disable_error;
static int handler_error;
static unsigned int config_writes;
static int config_write_error;
static bool attached;
static bool enabled;
static xcpt_t attached_handler;
static void *attached_argument;

static int read16(void *context, unsigned int offset, uint16_t *value)
{
  assert(context == config && offset <= 0xfeu && (offset & 1u) == 0);
  *value = config[offset] | (uint16_t)config[offset + 1] << 8;
  return 0;
}

static int write16(void *context, unsigned int offset, uint16_t value)
{
  assert(context == config && offset == 4u);
  config_writes++;
  if (config_write_error != 0)
    {
      int ret = config_write_error;
      config_write_error = 0;
      return ret;
    }
  config[offset] = (uint8_t)value;
  config[offset + 1u] = (uint8_t)(value >> 8);
  return 0;
}

static int attach(void *context, unsigned int irq, xcpt_t handler,
                  void *argument)
{
  assert(context == config && irq == 180u);
  attach_calls++;
  if (attach_error != 0)
    {
      return attach_error;
    }
  assert(!attached && !enabled);
  attached = true;
  attached_handler = handler;
  attached_argument = argument;
  return 0;
}

static int detach(void *context, unsigned int irq, xcpt_t handler,
                  void *argument)
{
  assert(context == config && irq == 180u && handler == attached_handler &&
         argument == attached_argument);
  detach_calls++;
  if (detach_error != 0)
    {
      return detach_error;
    }
  assert(attached && !enabled);
  attached = false;
  return 0;
}

static int enable(void *context, unsigned int irq)
{
  assert(context == config && irq == 180u && attached && !enabled);
  enable_calls++;
  if (enable_error != 0)
    {
      return enable_error;
    }
  enabled = true;
  return 0;
}

static int disable(void *context, unsigned int irq)
{
  assert(context == config && irq == 180u && enabled);
  disable_calls++;
  if (disable_error != 0)
    {
      return disable_error;
    }
  enabled = false;
  return 0;
}

static int handler(int irq, void *context, void *argument)
{
  assert(irq == 180 && argument == config);
  (void)context;
  handler_calls++;
  return handler_error;
}

static const struct pcie_intx_gic_ops_s gic =
{
  .attach = attach,
  .detach = detach,
  .enable = enable,
  .disable = disable
};

static void reset(void)
{
  struct pcie_capability_list_s caps;

  memset(config, 0, sizeof(config));
  config[0] = 0x06;
  config[1] = 0x12;
  config[2] = 0x83;
  config[3] = 0x34;
  config[6] = 0x10;
  config[0x3d] = 1;
  config[0x34] = 0x80;
  config[0x80] = 0x05;
  config[0x04] = 0x06;
  config[0x05] = 0x04;
  assert(pcie_capability_enumerate(read16, config, &caps) == 0);
  attach_calls = detach_calls = enable_calls = disable_calls = 0;
  config_writes = 0;
  handler_calls = 0;
  attach_error = detach_error = enable_error = disable_error = 0;
  handler_error = 0;
  config_write_error = 0;
  attached = enabled = false;
}

static void setup(struct pcie_intx_session_s *session)
{
  struct pcie_capability_list_s caps;

  memset(session, 0, sizeof(*session));
  assert(pcie_capability_enumerate(read16, config, &caps) == 0);
  assert(pcie_intx_session_initialize(session, read16, write16, config,
                                      &caps, &gic, config, 180, handler,
                                      config) == 0);
}

int main(void)
{
  struct pcie_intx_session_s session;
  struct pcie_capability_list_s caps;

  reset();
  assert(pcie_capability_enumerate(read16, config, &caps) == 0);
  assert(pcie_intx_session_initialize(NULL, read16, write16, config, &caps,
                                      &gic, config, 180, handler,
                                      config) == -EINVAL);
  assert(pcie_intx_session_initialize(&session, read16, write16, config,
                                      &caps, &gic, config, 0, handler,
                                      config) == -EINVAL);

  reset();
  setup(&session);
  config[5] = 0;
  assert(pcie_intx_session_start(&session) == -EBUSY &&
         attach_calls == 0 && !session.active);
  assert(pcie_intx_session_stop(&session) == 0);

  reset();
  setup(&session);
  assert(pcie_intx_session_start(&session) == 0);
  assert(attached && enabled && session.active && attach_calls == 1u &&
         enable_calls == 1u && config[4] == 0x06 && config[5] == 0);
  assert(attached_handler(180, NULL, attached_argument) == 0 &&
         handler_calls == 1u);
  assert(pcie_intx_session_close(&session) == -EINVAL && session.ready);
  assert(pcie_intx_session_start(&session) == -EINVAL);
  assert(pcie_intx_session_stop(&session) == 0 && !attached && !enabled &&
         disable_calls == 1u && detach_calls == 1u && !session.active &&
         config[4] == 0x06 && config[5] == 0x04);
  assert(pcie_intx_session_close(&session) == 0 && !session.ready);

  reset();
  setup(&session);
  attach_error = -EIO;
  assert(pcie_intx_session_start(&session) == -EIO && !session.attached &&
         !session.active && config[4] == 0x06 && config[5] == 0x04);
  attach_error = 0;
  assert(pcie_intx_session_start(&session) == 0);
  enable_error = -EIO;
  assert(pcie_intx_session_stop(&session) == 0);
  reset();
  setup(&session);
  enable_error = -EIO;
  assert(pcie_intx_session_start(&session) == -EIO && !attached &&
         !enabled && !session.active);
  assert(detach_calls == 1u);
  enable_error = 0;
  assert(pcie_intx_session_start(&session) == 0);
  disable_error = -EIO;
  assert(pcie_intx_session_stop(&session) == -EIO && session.fault &&
         session.active && session.gic_enabled);
  disable_error = 0;
  assert(pcie_intx_session_recover(&session) == 0 && !session.fault &&
         !session.active && !attached && !enabled);

  reset();
  setup(&session);
  assert(pcie_intx_session_start(&session) == 0);
  detach_error = -EIO;
  assert(pcie_intx_session_stop(&session) == -EIO && session.fault &&
         session.attached && session.state.active == false);
  detach_error = 0;
  assert(pcie_intx_session_recover(&session) == 0 && !session.fault &&
         !session.attached);

  reset();
  setup(&session);
  assert(pcie_intx_session_start(&session) == 0);
  handler_error = -EIO;
  assert(attached_handler(180, NULL, attached_argument) == -EIO &&
         handler_calls == 1u);
  assert(pcie_intx_session_stop(&session) == 0);
  reset();
  setup(&session);
  assert(pcie_intx_session_start(&session) == 0);
  handler_error = 1;
  assert(attached_handler(180, NULL, attached_argument) == -EIO);
  assert(pcie_intx_session_stop(&session) == 0);

  reset();
  setup(&session);
  assert(pcie_intx_session_start(&session) == 0);
  config_write_error = -EIO;
  assert(pcie_intx_session_stop(&session) == -EIO && session.fault &&
         session.state.active && session.active && enabled && attached);
  config_write_error = 0;
  assert(pcie_intx_session_recover(&session) == 0 && !session.fault &&
         !session.active && !attached && !enabled);

  puts("PCI INTx session tests passed.");
  return 0;
}
