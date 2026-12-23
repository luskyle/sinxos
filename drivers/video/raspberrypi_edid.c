/****************************************************************************
 * drivers/video/raspberrypi_edid.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent implementation of the Raspberry Pi firmware mailbox EDID
 * property documented at tag 0x00030020 in the public Mailbox property
 * interface. No firmware or GPL implementation is copied.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "raspberrypi_edid.h"

#define RPI_FIRMWARE_GET_EDID_BLOCK 0x00030020u
#define EDID_RESPONSE_WORDS 34u /* block, status, 128-byte payload. */

static const uint8_t g_edid_header[8] =
  { 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00 };

static bool checksum_valid(const uint8_t block[RASPBERRYPI_EDID_BLOCK_SIZE])
{
  uint8_t sum = 0;
  for (unsigned int i = 0; i < RASPBERRYPI_EDID_BLOCK_SIZE; i++)
    {
      sum = (uint8_t)(sum + block[i]);
    }
  return sum == 0;
}

static int read_block(uintptr_t mailbox_base, uint32_t mailbox_bus_address,
                      unsigned int block,
                      uint8_t output[RASPBERRYPI_EDID_BLOCK_SIZE],
                      uint32_t *status)
{
  uint32_t value[EDID_RESPONSE_WORDS];
  unsigned int response_words = 0;
  memset(value, 0, sizeof(value));
  value[0] = block;
  int ret = bcm2835_mailbox_property(mailbox_base, mailbox_bus_address,
                                     RPI_FIRMWARE_GET_EDID_BLOCK, value,
                                     EDID_RESPONSE_WORDS, &response_words);
  if (ret < 0)
    {
      return ret;
    }
  if (response_words != EDID_RESPONSE_WORDS || value[0] != block)
    {
      return -EIO;
    }
  *status = value[1];
  if (*status == 0)
    {
      memcpy(output, &value[2], RASPBERRYPI_EDID_BLOCK_SIZE);
    }
  return 0;
}

static int validate_base(struct raspberrypi_edid_info_s *info,
                         const uint8_t block[RASPBERRYPI_EDID_BLOCK_SIZE])
{
  if (memcmp(block, g_edid_header, sizeof(g_edid_header)) != 0 ||
      !checksum_valid(block) || block[18] != 1u || (block[8] & 0x80u) != 0)
    {
      return -EBADMSG;
    }
  uint16_t manufacturer = ((uint16_t)(block[8] & 0x7fu) << 8) | block[9];
  if (manufacturer == 0)
    {
      return -EBADMSG;
    }
  memset(info, 0, sizeof(*info));
  info->manufacturer_id = manufacturer;
  info->product_code = (uint16_t)block[10] | (uint16_t)block[11] << 8;
  info->serial_number = (uint32_t)block[12] |
                        (uint32_t)block[13] << 8 |
                        (uint32_t)block[14] << 16 |
                        (uint32_t)block[15] << 24;
  info->version_major = block[18];
  info->version_minor = block[19];
  info->input_type = block[20];
  info->digital_input = (block[20] & 0x80u) != 0;
  info->width_cm = block[21];
  info->height_cm = block[22];
  info->extension_count = block[126];
  return 0;
}

int raspberrypi_edid_validate(
  const struct raspberrypi_edid_s *edid,
  struct raspberrypi_edid_info_s *info)
{
  struct raspberrypi_edid_info_s parsed;
  unsigned int index;

  if (edid == NULL || edid->blocks == 0u ||
      edid->blocks > RASPBERRYPI_EDID_MAX_BLOCKS)
    {
      return -EINVAL;
    }
  if (validate_base(&parsed, edid->data) < 0 ||
      edid->data[126] + 1u > RASPBERRYPI_EDID_MAX_BLOCKS ||
      edid->blocks != (unsigned int)edid->data[126] + 1u)
    {
      return -EBADMSG;
    }
  for (index = 1u; index < edid->blocks; index++)
    {
      if (!checksum_valid(edid->data +
                          index * RASPBERRYPI_EDID_BLOCK_SIZE))
        {
          return -EBADMSG;
        }
    }
  if (info != NULL)
    {
      *info = parsed;
    }
  return 0;
}

int raspberrypi_edid_read(uintptr_t mailbox_base,
                          uint32_t mailbox_bus_address,
                          struct raspberrypi_edid_s *edid)
{
  struct raspberrypi_edid_s candidate;
  uint8_t extra[RASPBERRYPI_EDID_BLOCK_SIZE];
  uint32_t status = 0;
  int ret;
  if (mailbox_base == 0 || mailbox_bus_address == 0 || edid == NULL)
    {
      return -EINVAL;
    }
  memset(&candidate, 0, sizeof(candidate));
  ret = read_block(mailbox_base, mailbox_bus_address, 0u, candidate.data,
                   &status);
  if (ret < 0)
    {
      return ret;
    }
  if (status != 0)
    {
      return -ENODEV;
    }
  ret = validate_base(&candidate.info, candidate.data);
  if (ret < 0)
    {
      return ret;
    }
  unsigned int extensions = candidate.data[126];
  if (extensions + 1u > RASPBERRYPI_EDID_MAX_BLOCKS)
    {
      return -E2BIG;
    }
  candidate.blocks = 1;
  for (unsigned int block = 1; block <= extensions; block++)
    {
      uint8_t *destination =
        &candidate.data[block * RASPBERRYPI_EDID_BLOCK_SIZE];
      ret = read_block(mailbox_base, mailbox_bus_address, block,
                       destination, &status);
      if (ret < 0)
        {
          return ret;
        }
      if (status != 0 || !checksum_valid(destination))
        {
          return status != 0 ? -EIO : -EBADMSG;
        }
      candidate.blocks++;
    }
  ret = read_block(mailbox_base, mailbox_bus_address, extensions + 1u,
                   extra, &status);
  if (ret < 0)
    {
      return ret;
    }
  if (status == 0)
    {
      return -E2BIG;
    }
  *edid = candidate;
  return 0;
}
