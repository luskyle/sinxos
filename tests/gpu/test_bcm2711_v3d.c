/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/gpu/bcm2711_v3d.h"

#define HUB_BASE  0xfec00000u
#define CORE_BASE 0xfec04000u

struct fake_v3d_s
{
  uint32_t hub[4];
  uint32_t core[3];
  unsigned int reads;
  int fail_index;
};

static int fake_read32(void *context, uintptr_t base, uint32_t offset,
                       uint32_t *value)
{
  struct fake_v3d_s *fake = context;
  unsigned int index;

  if (fake == NULL || value == NULL || (offset & 3u) != 0)
    {
      return -EINVAL;
    }

  if (base == HUB_BASE && offset >= 8 && offset <= 20)
    {
      index = (offset - 8u) / 4u;
      if ((int)index == fake->fail_index)
        {
          return -EIO;
        }
      *value = fake->hub[index];
    }
  else if (base == CORE_BASE && offset < 12)
    {
      index = 4u + offset / 4u;
      if ((int)index == fake->fail_index)
        {
          return -EIO;
        }
      *value = fake->core[offset / 4u];
    }
  else
    {
      return -EINVAL;
    }

  fake->reads++;
  return 0;
}

static const struct bcm2711_v3d_ops_s g_ops =
{
  .read32 = fake_read32
};

static void reset_fake(struct fake_v3d_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->hub[0] = UINT32_C(0x11223344);
  fake->hub[1] = (2u << 12) | (1u << 8) | (2u << 4) | 4u |
                 (1u << 19) | (1u << 18) | (1u << 17) | (1u << 16);
  fake->hub[2] = (1u << 8) | 64u;
  fake->hub[3] = UINT32_C(0x42000000);
  fake->core[0] = UINT32_C(0x45000000);
  fake->core[1] = UINT32_C(0x18100107);
  fake->core[2] = UINT32_C(0x00000001);
  fake->fail_index = -1;
}

int main(void)
{
  struct bcm2711_v3d_identity_s identity;
  struct fake_v3d_s fake;

  reset_fake(&fake);
  memset(&identity, 0xa5, sizeof(identity));
  assert(bcm2711_v3d_read_identity(NULL, &fake, HUB_BASE, CORE_BASE,
                                   &identity) == -EINVAL);
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, 0, CORE_BASE,
                                   &identity) == -EINVAL);
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, CORE_BASE,
                                   NULL) == -EINVAL);
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE + 2,
                                   CORE_BASE, &identity) == -EINVAL);
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, HUB_BASE,
                                   &identity) == -EINVAL);
  assert(fake.reads == 0);

  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, CORE_BASE,
                                   &identity) == 0);
  assert(fake.reads == 7 && identity.hub_base == HUB_BASE &&
         identity.core_base == CORE_BASE &&
         identity.hub_ident0 == fake.hub[0] &&
         identity.hub_ident1 == fake.hub[1] &&
         identity.hub_ident2 == fake.hub[2] &&
         identity.hub_ident3 == fake.hub[3] &&
         identity.core_ident0 == fake.core[0] &&
         identity.core_ident1 == fake.core[1] &&
         identity.core_ident2 == fake.core[2] &&
         identity.technology_version == 42 && identity.revision == 2 &&
         identity.cores == 1 && identity.hosts == 2 &&
         identity.has_mmu && identity.has_tfu && identity.has_tsy &&
         identity.has_mso &&
         identity.has_l3_cache);

  for (unsigned int index = 0; index < 7; index++)
    {
      reset_fake(&fake);
      memset(&identity, 0xa5, sizeof(identity));
      fake.fail_index = (int)index;
      assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, CORE_BASE,
                                       &identity) == -EIO);
      for (unsigned int i = 0; i < sizeof(identity); i++)
        {
          assert(((uint8_t *)&identity)[i] == 0xa5);
        }
    }

  reset_fake(&fake);
  fake.hub[1] = (2u << 12) | (1u << 8) | (2u << 4) | 3u;
  memset(&identity, 0xa5, sizeof(identity));
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, CORE_BASE,
                                   &identity) == -ENODEV);
  fake.hub[1] = (2u << 12) | (1u << 8) | (2u << 4) | 4u;
  fake.hub[2] &= ~(1u << 8);
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, CORE_BASE,
                                   &identity) == -ENOTSUP);
  fake.hub[2] |= 1u << 8;
  fake.hub[1] = (2u << 12) | (2u << 8) | (2u << 4) | 4u;
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, CORE_BASE,
                                   &identity) == -ENOTSUP);
  fake.hub[1] = (2u << 12) | (1u << 8) | (2u << 4) | 4u;
  fake.core[1] = UINT32_MAX;
  assert(bcm2711_v3d_read_identity(&g_ops, &fake, HUB_BASE, CORE_BASE,
                                   &identity) == -ENOTSUP);
  for (unsigned int i = 0; i < sizeof(identity); i++)
    {
      assert(((uint8_t *)&identity)[i] == 0xa5);
    }

  return 0;
}
