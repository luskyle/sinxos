/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_edid.h"
#include "drivers/mailbox/bcm2835_mailbox.h"

#define MBOX_BASE 0xfe00b880u
#define MBOX_BUS 0xc0100000u
#define GET_EDID 0x00030020u

static uint8_t g_blocks[10][128];
static unsigned int g_declared;
static int g_property_error;
static int g_mailbox_init_error;
static unsigned int g_calls;
static bool g_short_response;
static bool g_bad_echo;
static bool g_force_extra_status_zero;

static void fix_checksum(uint8_t block[128])
{
  uint8_t sum = 0;
  for (unsigned int i = 0; i < 127u; i++)
    {
      sum = (uint8_t)(sum + block[i]);
    }
  block[127] = (uint8_t)(0u - sum);
}

static void make_blocks(unsigned int extensions)
{
  memset(g_blocks, 0, sizeof(g_blocks));
  g_blocks[0][0] = 0x00;
  for (unsigned int i = 1; i < 7u; i++)
    {
      g_blocks[0][i] = 0xff;
    }
  g_blocks[0][7] = 0x00;
  g_blocks[0][8] = 0x4c;
  g_blocks[0][9] = 0x2d;
  g_blocks[0][10] = 0x34;
  g_blocks[0][11] = 0x12;
  g_blocks[0][12] = 0x44;
  g_blocks[0][13] = 0x33;
  g_blocks[0][14] = 0x22;
  g_blocks[0][15] = 0x11;
  g_blocks[0][18] = 1u;
  g_blocks[0][19] = 4u;
  g_blocks[0][20] = 0xa5u;
  g_blocks[0][21] = 52u;
  g_blocks[0][22] = 30u;
  g_blocks[0][126] = (uint8_t)extensions;
  fix_checksum(g_blocks[0]);
  for (unsigned int block = 1; block < 10u; block++)
    {
      g_blocks[block][0] = 0x02u;
      g_blocks[block][1] = (uint8_t)block;
      g_blocks[block][2] = 0x5au;
      fix_checksum(g_blocks[block]);
    }
  g_declared = extensions + 1u;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  assert(base == MBOX_BASE && bus_address == MBOX_BUS && value != NULL &&
         response_words != NULL);
  assert(tag == GET_EDID && value_words == 34u);
  for (unsigned int i = 1; i < value_words; i++)
    {
      assert(value[i] == 0);
    }
  g_calls++;
  if (g_property_error < 0)
    {
      return g_property_error;
    }
  if (g_short_response)
    {
      *response_words = 33u;
      return 0;
    }
  unsigned int block = value[0];
  if (block < 10u)
    {
      memcpy(&value[2], g_blocks[block], 128u);
    }
  else
    {
      memset(&value[2], 0, 128u);
    }
  value[0] = block + (g_bad_echo ? 1u : 0u);
  value[1] = block < g_declared ||
             (block == g_declared && g_force_extra_status_zero) ? 0u : 1u;
  *response_words = 34u;
  return 0;
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address)
{
  assert(base != NULL && bus_address != NULL);
  if (g_mailbox_init_error < 0)
    {
      return g_mailbox_init_error;
    }
  *base = MBOX_BASE;
  *bus_address = MBOX_BUS;
  return 0;
}

static void reset(unsigned int extensions)
{
  make_blocks(extensions);
  g_property_error = 0;
  g_mailbox_init_error = 0;
  g_calls = 0;
  g_short_response = false;
  g_bad_echo = false;
  g_force_extra_status_zero = false;
}

static void unchanged(const struct raspberrypi_edid_s *edid,
                      const struct raspberrypi_edid_s *sentinel)
{
  assert(memcmp(edid, sentinel, sizeof(*edid)) == 0);
}

int main(void)
{
  struct raspberrypi_edid_s edid;
  struct raspberrypi_edid_s sentinel;
  memset(&edid, 0xaa, sizeof(edid));
  sentinel = edid;
  assert(raspberrypi_edid_read(0, MBOX_BUS, &edid) == -EINVAL);
  assert(raspberrypi_edid_read(MBOX_BASE, 0, &edid) == -EINVAL);
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, NULL) == -EINVAL);
  unchanged(&edid, &sentinel);

  reset(0);
  g_property_error = -EIO;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EIO);
  unchanged(&edid, &sentinel);

  reset(0); g_declared = 0;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -ENODEV);
  unchanged(&edid, &sentinel);

  reset(0); g_short_response = true;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EIO);
  unchanged(&edid, &sentinel);
  reset(0); g_bad_echo = true;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EIO);
  unchanged(&edid, &sentinel);

  reset(0); g_blocks[0][0] = 1u; fix_checksum(g_blocks[0]);
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EBADMSG);
  unchanged(&edid, &sentinel);
  reset(0); g_blocks[0][127] ^= 1u;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EBADMSG);
  unchanged(&edid, &sentinel);
  reset(0); g_blocks[0][8] = 0x80u; fix_checksum(g_blocks[0]);
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EBADMSG);
  unchanged(&edid, &sentinel);
  reset(0); g_blocks[0][8] = 0; g_blocks[0][9] = 0;
  fix_checksum(g_blocks[0]);
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EBADMSG);
  unchanged(&edid, &sentinel);
  reset(0); g_blocks[0][18] = 2u; fix_checksum(g_blocks[0]);
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EBADMSG);
  unchanged(&edid, &sentinel);

  reset(0);
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == 0);
  assert(edid.blocks == 1u && g_calls == 2u);
  assert(edid.info.manufacturer_id == 0x4c2du &&
         edid.info.product_code == 0x1234u &&
         edid.info.serial_number == 0x11223344u &&
         edid.info.version_major == 1u && edid.info.version_minor == 4u &&
         edid.info.extension_count == 0u && edid.info.input_type == 0xa5u &&
         edid.info.digital_input && edid.info.width_cm == 52u &&
         edid.info.height_cm == 30u);
  assert(memcmp(edid.data, g_blocks[0], 128u) == 0);

  reset(2);
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == 0);
  assert(edid.blocks == 3u && g_calls == 4u);
  assert(memcmp(&edid.data[128], g_blocks[1], 128u) == 0 &&
         memcmp(&edid.data[256], g_blocks[2], 128u) == 0);

  reset(8); memset(&edid, 0xaa, sizeof(edid)); sentinel = edid;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -E2BIG);
  unchanged(&edid, &sentinel);

  reset(1); g_declared = 1;
  memset(&edid, 0xaa, sizeof(edid)); sentinel = edid;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EIO);
  unchanged(&edid, &sentinel);
  reset(1); g_blocks[1][127] ^= 1u;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -EBADMSG);
  unchanged(&edid, &sentinel);
  reset(0); g_force_extra_status_zero = true;
  assert(raspberrypi_edid_read(MBOX_BASE, MBOX_BUS, &edid) == -E2BIG);
  unchanged(&edid, &sentinel);

  reset(1); memset(&edid, 0xaa, sizeof(edid));
  assert(raspi4b_edid_read(&edid) == 0 && edid.blocks == 2u);
  assert(raspi4b_edid_read(NULL) == -EINVAL);
  reset(0); g_mailbox_init_error = -ENODEV;
  assert(raspi4b_edid_read(&edid) == -ENODEV);

  puts("Raspberry Pi firmware EDID tests passed.");
  return 0;
}
