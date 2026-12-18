/****************************************************************************
 * tests/wireless/test_clm.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_clm.h"

static struct bcmf_sdpcm_s session;
static uint8_t blob[4733];
static size_t total;
static size_t offset;
static unsigned int sets;
static unsigned int gets;
static unsigned int fail_set;
static unsigned int fail_get;
static unsigned int short_status;
static unsigned int status;

int bcmf_cdc_setvar(struct bcmf_sdpcm_s *s, const char *name,
                    const void *input, size_t length)
{
  const uint8_t *p = input;
  uint16_t flags = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
  uint32_t size = p[4] | ((uint32_t)p[5] << 8) |
                  ((uint32_t)p[6] << 16) | ((uint32_t)p[7] << 24);

  assert(s == &session && strcmp(name, "clmload") == 0);
  assert(length > 12 && length <= 780 && size == length - 12);
  assert(p[2] == 2 && p[3] == 0);
  assert((flags & 0xfff9u) == 0x1000u);
  assert(!!(flags & 2u) == (offset == 0));
  assert(!!(flags & 4u) == (offset + size == total));
  assert(p[8] == 0 && p[9] == 0 && p[10] == 0 && p[11] == 0);
  assert(memcmp(blob + offset, p + 12, size) == 0);
  sets++;
  if (sets == fail_set)
    {
      return -EIO;
    }

  offset += size;
  return 0;
}

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *s, const char *name,
                    void *output, size_t capacity, size_t *length)
{
  uint8_t *p = output;

  assert(s == &session && strcmp(name, "clmload_status") == 0);
  assert(offset == total && capacity >= 4);
  gets++;
  if (fail_get)
    {
      return -ETIMEDOUT;
    }

  memset(p, 0, capacity);
  p[0] = status;
  *length = short_status ? 3 : capacity;
  return 0;
}

static void seed(size_t size)
{
  total = size;
  offset = sets = gets = fail_set = fail_get = short_status = status = 0;
  for (size_t i = 0; i < sizeof(blob); i++)
    {
      blob[i] = i * 37u + 11u;
    }
}

int main(void)
{
  struct bcmf_clm_result_s result;

  seed(sizeof(blob));
  assert(bcmf_clm_load(&session, blob, total, &result) == 0);
  assert(result.complete && result.stage == 3 && result.acknowledged == total);
  assert(result.chunks == 7 && sets == 7 && gets == 1);

  seed(20);
  assert(bcmf_clm_load(&session, blob, total, &result) == 0);
  assert(result.chunks == 1 && result.complete);
  seed(1536);
  assert(bcmf_clm_load(&session, blob, total, &result) == 0);
  assert(result.chunks == 2 && result.complete);

  seed(sizeof(blob));
  fail_set = 2;
  assert(bcmf_clm_load(&session, blob, total, &result) == -EIO);
  assert(!result.complete && result.acknowledged == 768 && result.chunks == 1);
  assert(sets == 2 && gets == 0);
  seed(sizeof(blob));
  fail_get = 1;
  assert(bcmf_clm_load(&session, blob, total, &result) == -ETIMEDOUT);
  assert(!result.complete && result.acknowledged == total && result.stage == 2);
  seed(sizeof(blob));
  status = 7;
  assert(bcmf_clm_load(&session, blob, total, &result) == -EIO);
  assert(!result.complete && result.status == 7);
  seed(sizeof(blob));
  short_status = 1;
  assert(bcmf_clm_load(&session, blob, total, &result) == -EPROTO);
  assert(!result.complete);

  seed(sizeof(blob));
  assert(bcmf_clm_load(&session, blob, 0, &result) == -EINVAL);
  assert(bcmf_clm_load(&session, blob, 262145, &result) == -EINVAL);
  assert(bcmf_clm_load(&session, NULL, total, &result) == -EINVAL);
  assert(bcmf_clm_load(&session, blob, total, NULL) == -EINVAL);
  assert(sets == 0 && gets == 0);
  puts("CLM chunk acknowledgement and completion status tests passed");
  return 0;
}
