/****************************************************************************
 * drivers/video/raspberrypi_edid.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPBERRYPI_EDID_BLOCK_SIZE 128u
#define RASPBERRYPI_EDID_MAX_BLOCKS 8u
#define RASPBERRYPI_EDID_MAX_SIZE \
  (RASPBERRYPI_EDID_BLOCK_SIZE * RASPBERRYPI_EDID_MAX_BLOCKS)

struct raspberrypi_edid_info_s
{
  uint16_t manufacturer_id; /* Packed 15-bit PNP ID from bytes 8..9. */
  uint16_t product_code; /* Little-endian bytes 10..11. */
  uint32_t serial_number; /* Little-endian bytes 12..15. */
  uint8_t version_major;
  uint8_t version_minor;
  uint8_t extension_count;
  uint8_t input_type; /* Byte 20, including digital bit 7. */
  uint8_t width_cm;
  uint8_t height_cm;
  bool digital_input;
};

struct raspberrypi_edid_s
{
  struct raspberrypi_edid_info_s info;
  uint8_t data[RASPBERRYPI_EDID_MAX_SIZE];
  unsigned int blocks; /* Base + validated extension blocks. */
};

/* Read the attached display EDID through Raspberry Pi firmware tag 0x30020.
 * The mailbox owner must provide an exclusive, valid mapped mailbox and the
 * persistent DMA-accessible buffer for the complete call. This operation is
 * read-only: it never changes a display mode, HDMI state, framebuffer or HPD.
 *
 * Each valid block response must echo the requested block number and contain
 * exactly 34 response words (block, status, 128 bytes). Status zero means the
 * requested block exists; the first nonzero status terminates enumeration.
 * Block zero requires the EDID 1.x header, nonzero 15-bit manufacturer ID and
 * valid checksum. Every declared extension requires status zero and a valid
 * checksum. A missing/extra block, oversized extension count or malformed
 * response returns an error and leaves *edid unchanged. At most 8 blocks
 * (1024 bytes) are retained; unknown extension tags are copied but not parsed.
 */
int raspberrypi_edid_read(uintptr_t mailbox_base,
                          uint32_t mailbox_bus_address,
                          struct raspberrypi_edid_s *edid);

/* Validate an already-read EDID image, including its base header/checksum,
 * extension count and every extension checksum. If info is non-NULL, publish
 * the parsed base metadata only after validation succeeds. */
int raspberrypi_edid_validate(
  const struct raspberrypi_edid_s *edid,
  struct raspberrypi_edid_info_s *info);
