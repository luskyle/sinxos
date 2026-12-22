/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_rpivid.h"

struct fake_rpivid_board_s
{
  bool clock_enabled;
  bool disable_after_read;
  unsigned int clock_calls;
  unsigned int read_calls;
  int clock_error;
  int read_error;
};

static int fake_clock_state(void *context, unsigned int clock_id,
                            bool *enabled)
{
  struct fake_rpivid_board_s *fake = context;

  assert(clock_id == RASPI4B_RPIVID_CLOCK_ID && enabled != NULL);
  fake->clock_calls++;
  if (fake->clock_error != 0)
    {
      return fake->clock_error;
    }
  if (fake->disable_after_read && fake->read_calls == 2)
    {
      fake->clock_enabled = false;
    }
  *enabled = fake->clock_enabled;
  return 0;
}

static int fake_read32(void *context, uintptr_t base, uint32_t offset,
                       uint32_t *value)
{
  struct fake_rpivid_board_s *fake = context;
  unsigned int index = fake->read_calls++;

  assert(value != NULL);
  if (fake->read_error != 0)
    {
      return fake->read_error;
    }
  if (index == 0)
    {
      assert(base == RASPI4B_RPIVID_INTC_ADDRESS && offset == 0);
      *value = UINT32_C(0x08);
    }
  else if (index == 1)
    {
      assert(base == RASPI4B_RPIVID_HEVC_ADDRESS && offset == 0x3cu);
      *value = UINT32_C(0x00010000);
    }
  else
    {
      assert(false);
    }
  return 0;
}

static const struct raspi4b_rpivid_ops_s g_ops =
{
  .clock_state = fake_clock_state,
  .read32 = fake_read32
};

static struct raspi4b_rpivid_resources_s resources(void)
{
  return (struct raspi4b_rpivid_resources_s)
    {
      .node = 1,
      .intc_base = RASPI4B_RPIVID_INTC_ADDRESS,
      .hevc_base = RASPI4B_RPIVID_HEVC_ADDRESS,
      .intc_size = RASPI4B_RPIVID_INTC_SIZE,
      .hevc_size = RASPI4B_RPIVID_HEVC_SIZE,
      .irq = RASPI4B_RPIVID_IRQ,
      .clock_id = RASPI4B_RPIVID_CLOCK_ID
    };
}

static void reset_fake(struct fake_rpivid_board_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->clock_enabled = true;
}

int main(void)
{
  struct raspi4b_rpivid_resources_s r = resources();
  struct raspi4b_rpivid_probe_result_s result;
  struct fake_rpivid_board_s fake;

  reset_fake(&fake);
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_rpivid_probe(NULL, &g_ops, &fake, &result) == -EINVAL);
  assert(raspi4b_rpivid_probe(&r, NULL, &fake, &result) == -EINVAL);
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, NULL) == -EINVAL);
  r.intc_base++;
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EINVAL);
  r = resources();
  r.hevc_size--;
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EINVAL);
  r = resources();
  r.irq++;
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EINVAL);
  r = resources();
  r.clock_id++;
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EINVAL);
  assert(fake.clock_calls == 0 && fake.read_calls == 0);

  r = resources();
  reset_fake(&fake);
  fake.clock_enabled = false;
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EAGAIN);
  assert(fake.clock_calls == 1 && fake.read_calls == 0);

  reset_fake(&fake);
  fake.clock_error = -EIO;
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EIO);
  fake.clock_error = 1;
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EIO);

  reset_fake(&fake);
  fake.read_error = -EIO;
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == -EIO);
  for (unsigned int i = 0; i < sizeof(result); i++)
    {
      assert(((const uint8_t *)&result)[i] == 0xa5);
    }

  reset_fake(&fake);
  fake.disable_after_read = true;
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) ==
         -EUCLEAN);
  for (unsigned int i = 0; i < sizeof(result); i++)
    {
      assert(((const uint8_t *)&result)[i] == 0xa5);
    }

  reset_fake(&fake);
  assert(raspi4b_rpivid_probe(&r, &g_ops, &fake, &result) == 0);
  assert(result.identity.version == UINT32_C(0x00010000) &&
         result.identity.ictrl == UINT32_C(0x08) &&
         result.identity.active1_status && !result.identity.active2_status &&
         result.clock_enabled_before && result.clock_enabled_after &&
         fake.clock_calls == 2 && fake.read_calls == 2);
  return 0;
}
