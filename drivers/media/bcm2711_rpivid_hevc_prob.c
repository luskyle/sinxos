/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_prob.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * CABAC probability initialization follows ITU-T H.265 9.3.2.2. The
 * normative initValue tables were cross-checked against Linux rpi-6.6.y
 * rpivid_h265.c; this implementation and packing are independent Apache-2.0.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_prob.h"

static const uint8_t g_rpivid_prob_init[3][156] =
{
  {
    153, 200, 139, 141, 157, 154, 154, 154, 154, 154, 184, 154, 154, 154, 184, 63,
    154, 154, 154, 154, 154, 154, 154, 154, 154, 154, 154, 154, 154, 153, 138, 138,
    111, 141, 94, 138, 182, 154, 154, 154, 140, 92, 137, 138, 140, 152, 138, 139,
    153, 74, 149, 92, 139, 107, 122, 152, 140, 179, 166, 182, 140, 227, 122, 197,
    110, 110, 124, 125, 140, 153, 125, 127, 140, 109, 111, 143, 127, 111, 79, 108,
    123, 63, 110, 110, 124, 125, 140, 153, 125, 127, 140, 109, 111, 143, 127, 111,
    79, 108, 123, 63, 91, 171, 134, 141, 138, 153, 136, 167, 152, 152, 139, 139,
    111, 111, 125, 110, 110, 94, 124, 108, 124, 107, 125, 141, 179, 153, 125, 107,
    125, 141, 179, 153, 125, 107, 125, 141, 179, 153, 125, 140, 139, 182, 182, 152,
    136, 152, 136, 153, 136, 139, 111, 136, 139, 111, 0, 0,
  },
  {
    153, 185, 107, 139, 126, 197, 185, 201, 154, 149, 154, 139, 154, 154, 154, 152,
    110, 122, 95, 79, 63, 31, 31, 153, 153, 168, 140, 198, 79, 124, 138, 94,
    153, 111, 149, 107, 167, 154, 154, 154, 154, 196, 196, 167, 154, 152, 167, 182,
    182, 134, 149, 136, 153, 121, 136, 137, 169, 194, 166, 167, 154, 167, 137, 182,
    125, 110, 94, 110, 95, 79, 125, 111, 110, 78, 110, 111, 111, 95, 94, 108,
    123, 108, 125, 110, 94, 110, 95, 79, 125, 111, 110, 78, 110, 111, 111, 95,
    94, 108, 123, 108, 121, 140, 61, 154, 107, 167, 91, 122, 107, 167, 139, 139,
    155, 154, 139, 153, 139, 123, 123, 63, 153, 166, 183, 140, 136, 153, 154, 166,
    183, 140, 136, 153, 154, 166, 183, 140, 136, 153, 154, 170, 153, 123, 123, 107,
    121, 107, 121, 167, 151, 183, 140, 151, 183, 140, 0, 0,
  },
  {
    153, 160, 107, 139, 126, 197, 185, 201, 154, 134, 154, 139, 154, 154, 183, 152,
    154, 137, 95, 79, 63, 31, 31, 153, 153, 168, 169, 198, 79, 224, 167, 122,
    153, 111, 149, 92, 167, 154, 154, 154, 154, 196, 167, 167, 154, 152, 167, 182,
    182, 134, 149, 136, 153, 121, 136, 122, 169, 208, 166, 167, 154, 152, 167, 182,
    125, 110, 124, 110, 95, 94, 125, 111, 111, 79, 125, 126, 111, 111, 79, 108,
    123, 93, 125, 110, 124, 110, 95, 94, 125, 111, 111, 79, 125, 126, 111, 111,
    79, 108, 123, 93, 121, 140, 61, 154, 107, 167, 91, 107, 107, 167, 139, 139,
    170, 154, 139, 153, 139, 123, 123, 63, 124, 166, 183, 140, 136, 153, 154, 166,
    183, 140, 136, 153, 154, 166, 183, 140, 136, 153, 154, 170, 153, 138, 138, 122,
    121, 122, 121, 167, 151, 183, 140, 151, 183, 140, 0, 0,
  }
};

static int32_t rpivid_probability_shift4(int32_t value)
{
  if (value >= 0)
    {
      return value / 16;
    }
  return -(((-value) + 15) / 16);
}

static uint8_t rpivid_probability_value(uint8_t init, uint8_t qp)
{
  int32_t m = (int32_t)(init >> 4) * 5 - 45;
  int32_t n = ((int32_t)(init & 15u) << 3) - 16;
  int32_t pre = 2 * (rpivid_probability_shift4(m * (int32_t)qp) + n) - 127;

  if (pre < 0)
    {
      pre = -pre - 1;
    }
  if (pre > 124)
    {
      pre = 124 + (pre & 1);
    }
  return (uint8_t)pre;
}

int bcm2711_rpivid_hevc_probability_compute(
  const struct bcm2711_rpivid_hevc_prob_request_s *request,
  struct bcm2711_rpivid_hevc_prob_snapshot_s *snapshot)
{
  struct bcm2711_rpivid_hevc_prob_snapshot_s local;
  unsigned int init_type;
  unsigned int index;

  if (request == NULL || snapshot == NULL ||
      request->slice_type > BCM2711_RPIVID_HEVC_SLICE_I)
    {
      return -EINVAL;
    }
  if (request->slice_qp > 51)
    {
      return -ERANGE;
    }
  if (request->slice_type == BCM2711_RPIVID_HEVC_SLICE_I)
    {
      init_type = 0;
    }
  else if (request->cabac_init_flag)
    {
      init_type = request->slice_type + 1u;
    }
  else
    {
      init_type = 2u - request->slice_type;
    }

  memset(&local, 0, sizeof(local));
  local.init_type = (uint8_t)init_type;
  for (index = 0; index < BCM2711_RPIVID_HEVC_PROB_VALUES; index++)
    {
      local.probabilities[index] =
        rpivid_probability_value(g_rpivid_prob_init[init_type][index],
                                 request->slice_qp);
    }
  for (index = 0; index < BCM2711_RPIVID_HEVC_PROB_WORDS; index++)
    {
      unsigned int offset = index * 4u;

      local.words[index] =
        (uint32_t)local.probabilities[offset] |
        ((uint32_t)local.probabilities[offset + 1u] << 8) |
        ((uint32_t)local.probabilities[offset + 2u] << 16) |
        ((uint32_t)local.probabilities[offset + 3u] << 24);
    }
  *snapshot = local;
  return 0;
}

int bcm2711_rpivid_hevc_probability_append(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_prob_request_s *request,
  struct bcm2711_rpivid_hevc_prob_snapshot_s *snapshot)
{
  struct bcm2711_rpivid_hevc_prob_snapshot_s local;
  struct bcm2711_rpivid_command_entry_s entries[
    BCM2711_RPIVID_HEVC_PROB_COMMANDS];
  unsigned int index;
  int ret;

  ret = bcm2711_rpivid_hevc_probability_compute(request, &local);
  if (ret < 0)
    {
      return ret;
    }
  for (index = 0; index < BCM2711_RPIVID_HEVC_PROB_WORDS; index++)
    {
      entries[index].offset = BCM2711_RPIVID_CMD_PROB_FIRST + index * 4u;
      entries[index].value = local.words[index];
    }
  entries[BCM2711_RPIVID_HEVC_PROB_WORDS].offset =
    BCM2711_RPIVID_CMD_REG_TRANSFER;
  entries[BCM2711_RPIVID_HEVC_PROB_WORDS].value =
    BCM2711_RPIVID_HEVC_PROB_BACKUP;

  ret = bcm2711_rpivid_command_append_batch(command, entries,
                                             BCM2711_RPIVID_HEVC_PROB_COMMANDS);
  if (ret < 0)
    {
      return ret;
    }
  if (snapshot != NULL)
    {
      *snapshot = local;
    }
  return 0;
}
