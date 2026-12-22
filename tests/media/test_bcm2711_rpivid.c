/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid.h"

#define INTC_BASE ((uintptr_t)0x00100000u)
#define HEVC_BASE ((uintptr_t)0x00200000u)

struct fake_rpivid_s
{
  uint32_t ictrl;
  uint32_t version;
  unsigned int read_calls;
  int fail_index;
};

static struct fake_rpivid_s *g_fake;

static int fake_read32(void *context, uintptr_t base, uint32_t offset,
                       uint32_t *value)
{
  struct fake_rpivid_s *fake = context;
  unsigned int index = fake->read_calls++;

  assert(fake == g_fake && value != NULL);
  if ((int)index == fake->fail_index)
    {
      return -EIO;
    }
  if (index == 0)
    {
      assert(base == INTC_BASE && offset == 0);
      *value = fake->ictrl;
    }
  else if (index == 1)
    {
      assert(base == HEVC_BASE && offset == 0x3cu);
      *value = fake->version;
    }
  else
    {
      assert(false);
    }
  return 0;
}

static const struct bcm2711_rpivid_ops_s g_ops =
{
  .read32 = fake_read32
};

static void assert_unpublished(const struct bcm2711_rpivid_identity_s *id)
{
  for (unsigned int i = 0; i < sizeof(*id); i++)
    {
      assert(((const uint8_t *)id)[i] == 0xa5);
    }
}

int main(void)
{
  struct bcm2711_rpivid_identity_s identity;
  struct fake_rpivid_s fake;

  memset(&fake, 0, sizeof(fake));
  fake.fail_index = -1;
  g_fake = &fake;
  memset(&identity, 0xa5, sizeof(identity));

  assert(bcm2711_rpivid_read_identity(NULL, &fake, INTC_BASE, HEVC_BASE,
                                      &identity) == -EINVAL);
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, 0, HEVC_BASE,
                                      &identity) == -EINVAL);
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, INTC_BASE, 0,
                                      &identity) == -EINVAL);
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, INTC_BASE + 2,
                                      HEVC_BASE, &identity) == -EINVAL);
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, HEVC_BASE,
                                      HEVC_BASE, &identity) == -EINVAL);
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, INTC_BASE,
                                      HEVC_BASE, NULL) == -EINVAL);
  assert(fake.read_calls == 0);

  for (unsigned int failure = 0; failure < 2; failure++)
    {
      memset(&fake, 0, sizeof(fake));
      fake.fail_index = (int)failure;
      memset(&identity, 0xa5, sizeof(identity));
      assert(bcm2711_rpivid_read_identity(&g_ops, &fake, INTC_BASE,
                                          HEVC_BASE, &identity) == -EIO);
      assert_unpublished(&identity);
    }

  memset(&fake, 0, sizeof(fake));
  fake.fail_index = -1;
  fake.ictrl = UINT32_C(0x80c00088);
  fake.version = UINT32_MAX;
  memset(&identity, 0xa5, sizeof(identity));
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, INTC_BASE,
                                      HEVC_BASE, &identity) == -ENODEV);
  assert_unpublished(&identity);

  memset(&fake, 0, sizeof(fake));
  fake.fail_index = -1;
  fake.ictrl = UINT32_C(0x80c00088);
  fake.version = UINT32_C(0x00010000);
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, INTC_BASE,
                                      HEVC_BASE, &identity) == 0);
  assert(identity.intc_base == INTC_BASE &&
         identity.hevc_base == HEVC_BASE &&
         identity.ictrl == fake.ictrl && identity.version == fake.version &&
         identity.active1_status && identity.active2_status &&
         fake.read_calls == 2);

  fake.read_calls = 0;
  fake.ictrl = 0;
  assert(bcm2711_rpivid_read_identity(&g_ops, &fake, INTC_BASE,
                                      HEVC_BASE, &identity) == 0);
  assert(!identity.active1_status && !identity.active2_status);
  return 0;
}
