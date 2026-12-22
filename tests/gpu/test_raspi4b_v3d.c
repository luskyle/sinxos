/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_v3d.h"

struct fake_context_s
{
  bool power_on;
  bool power_exists;
  bool clock_enabled;
  bool change_power_after_read;
  bool change_clock_after_read;
  unsigned int power_calls;
  unsigned int clock_calls;
  unsigned int read_calls;
  int power_error;
  int clock_error;
  int read_fail_index;
};

static int fake_power_state(void *context, unsigned int domain, bool *on,
                            bool *exists)
{
  struct fake_context_s *fake = context;

  assert(domain == RASPI4B_V3D_POWER_DOMAIN);
  fake->power_calls++;
  if (fake->power_error != 0)
    {
      return fake->power_error;
    }
  if (fake->change_power_after_read && fake->read_calls == 7)
    {
      fake->power_on = false;
    }
  *on = fake->power_on;
  *exists = fake->power_exists;
  return 0;
}

static int fake_clock_state(void *context, unsigned int clock_id,
                            bool *enabled)
{
  struct fake_context_s *fake = context;

  assert(clock_id == RASPI4B_V3D_CLOCK_ID);
  fake->clock_calls++;
  if (fake->clock_error != 0)
    {
      return fake->clock_error;
    }
  if (fake->change_clock_after_read && fake->read_calls == 7)
    {
      fake->clock_enabled = false;
    }
  *enabled = fake->clock_enabled;
  return 0;
}

static int fake_read32(void *context, uintptr_t base, uint32_t offset,
                       uint32_t *value)
{
  struct fake_context_s *fake = context;
  unsigned int index = fake->read_calls++;

  if ((int)index == fake->read_fail_index)
    {
      return -EIO;
    }
  if (index == 0)
    {
      assert(base == RASPI4B_V3D_HUB_ADDRESS && offset == 8u);
      *value = UINT32_C(0x11223344);
    }
  else if (index == 1)
    {
      assert(base == RASPI4B_V3D_HUB_ADDRESS && offset == 12u);
      *value = (2u << 12) | (1u << 8) | (2u << 4) | 4u;
    }
  else if (index == 2)
    {
      assert(base == RASPI4B_V3D_HUB_ADDRESS && offset == 16u);
      *value = 1u << 8;
    }
  else if (index == 3)
    {
      assert(base == RASPI4B_V3D_HUB_ADDRESS && offset == 20u);
      *value = UINT32_C(0x42000000);
    }
  else
    {
      assert(base == RASPI4B_V3D_CORE0_ADDRESS && offset <= 8u &&
             (offset & 3u) == 0);
      *value = index == 4 ? UINT32_C(0x45000000) :
               index == 5 ? UINT32_C(0x18100107) : 1u;
    }
  return 0;
}

static const struct raspi4b_v3d_ops_s g_ops =
{
  .power_state = fake_power_state,
  .clock_state = fake_clock_state,
  .read32 = fake_read32
};

static struct raspi4b_v3d_resources_s resources(void)
{
  return (struct raspi4b_v3d_resources_s)
    {
      .node = 1,
      .hub_base = RASPI4B_V3D_HUB_ADDRESS,
      .core_base = RASPI4B_V3D_CORE0_ADDRESS,
      .hub_size = RASPI4B_V3D_WINDOW_SIZE,
      .core_size = RASPI4B_V3D_WINDOW_SIZE,
      .irq = RASPI4B_V3D_IRQ,
      .clock_id = RASPI4B_V3D_CLOCK_ID,
      .power_domain = RASPI4B_V3D_POWER_DOMAIN,
      .reset_id = RASPI4B_V3D_RESET_ID
    };
}

static void reset_fake(struct fake_context_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->power_on = true;
  fake->power_exists = true;
  fake->clock_enabled = true;
  fake->power_error = 0;
  fake->clock_error = 0;
  fake->read_fail_index = -1;
}

static void assert_unpublished(const struct raspi4b_v3d_probe_result_s *r)
{
  for (unsigned int i = 0; i < sizeof(*r); i++)
    {
      assert(((const uint8_t *)r)[i] == 0xa5);
    }
}

int main(void)
{
  struct raspi4b_v3d_resources_s r = resources();
  struct raspi4b_v3d_probe_result_s result;
  struct fake_context_s fake;

  reset_fake(&fake);
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_v3d_probe(NULL, &g_ops, &fake, &result) == -EINVAL);
  assert(raspi4b_v3d_probe(&r, NULL, &fake, &result) == -EINVAL);
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, NULL) == -EINVAL);
  r.hub_base++;
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EINVAL);
  r = resources();
  r.clock_id = 6;
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EINVAL);
  assert(fake.power_calls == 0 && fake.clock_calls == 0 &&
         fake.read_calls == 0);

  r = resources();
  reset_fake(&fake);
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == 0);
  assert(result.power_on_before && result.power_on_after &&
         result.clock_enabled_before && result.clock_enabled_after &&
         result.identity.technology_version == 42 &&
         result.identity.cores == 1 && result.identity.has_mmu &&
         fake.power_calls == 2 && fake.clock_calls == 2 &&
         fake.read_calls == 7);

  reset_fake(&fake);
  fake.power_error = -EIO;
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EIO);
  assert_unpublished(&result);
  reset_fake(&fake);
  fake.power_exists = false;
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -ENODEV);
  reset_fake(&fake);
  fake.power_on = false;
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EAGAIN);
  reset_fake(&fake);
  fake.clock_error = -EIO;
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EIO);
  reset_fake(&fake);
  fake.clock_enabled = false;
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EAGAIN);

  for (unsigned int index = 0; index < 7; index++)
    {
      reset_fake(&fake);
      fake.read_fail_index = (int)index;
      memset(&result, 0xa5, sizeof(result));
      assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EIO);
      assert_unpublished(&result);
    }

  reset_fake(&fake);
  fake.change_power_after_read = true;
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EUCLEAN);
  assert_unpublished(&result);
  reset_fake(&fake);
  fake.change_clock_after_read = true;
  assert(raspi4b_v3d_probe(&r, &g_ops, &fake, &result) == -EUCLEAN);
  assert_unpublished(&result);

  return 0;
}
