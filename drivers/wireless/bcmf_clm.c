/****************************************************************************
 * drivers/wireless/bcmf_clm.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent implementation; download header/flags checked against Linux
 * v6.12 brcmfmac common.c and fwil_types.h. Contains no external CLM data.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_clm.h"

int bcmf_clm_load(struct bcmf_sdpcm_s *session, const uint8_t *blob,
                  size_t length, struct bcmf_clm_result_s *result)
{
  uint8_t chunk[12u + 768u];
  uint8_t reply[32];
  size_t offset = 0;
  size_t received;
  int ret = 0;

  if (result == NULL)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  if (session == NULL || blob == NULL || length == 0 ||
      length > 256u * 1024u)
    {
      return -EINVAL;
    }

  result->stage = 1;
  while (ret == 0 && offset < length)
    {
      size_t size = length - offset;
      uint16_t flags = 0x1000u | (offset == 0 ? 2u : 0);

      if (size > 768u)
        {
          size = 768u;
        }

      if (offset + size == length)
        {
          flags |= 4u;
        }

      memset(chunk, 0, 12);
      chunk[0] = (uint8_t)flags;
      chunk[1] = (uint8_t)(flags >> 8);
      chunk[2] = 2; /* DL_TYPE_CLM */
      chunk[4] = (uint8_t)size;
      chunk[5] = (uint8_t)(size >> 8);
      memcpy(chunk + 12, blob + offset, size);
      ret = bcmf_cdc_setvar(session, "clmload", chunk, 12u + size);
      if (ret == 0)
        {
          result->acknowledged += size;
          result->chunks++;
          offset += size;
        }
    }

  if (ret == 0)
    {
      result->stage = 2;
      ret = bcmf_cdc_getvar(session, "clmload_status", reply, sizeof(reply),
                            &received);
      if (ret == 0 && received < 4u)
        {
          ret = -EPROTO;
        }

      if (ret == 0)
        {
          result->status = (uint32_t)reply[0] | ((uint32_t)reply[1] << 8) |
                           ((uint32_t)reply[2] << 16) |
                           ((uint32_t)reply[3] << 24);
          if (result->status != 0)
            {
              ret = -EIO;
            }
        }
    }

  result->complete = ret == 0 && result->acknowledged == length;
  if (result->complete)
    {
      result->stage = 3;
    }

  return ret;
}
