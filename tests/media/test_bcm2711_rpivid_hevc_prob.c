/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_prob.h"

#define COMMAND_DEVICE UINT64_C(0x00100000)
#define COMMAND_BYTES 512u
#define SMALL_BYTES 64u

struct fake_flush_s
{
  unsigned int calls;
  size_t bytes;
};

static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT)
  uint8_t g_command[COMMAND_BYTES];
static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT)
  uint8_t g_small[SMALL_BYTES];

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  struct fake_flush_s *fake = context;

  (void)buffer;
  fake->calls++;
  fake->bytes = bytes;
  return 0;
}

static const struct bcm2711_rpivid_command_ops_s g_ops =
{
  .flush = fake_flush
};

static const struct bcm2711_rpivid_hevc_prob_request_s g_requests[] =
{
  { BCM2711_RPIVID_HEVC_SLICE_I, false, 26 },
  { BCM2711_RPIVID_HEVC_SLICE_P, false, 22 },
  { BCM2711_RPIVID_HEVC_SLICE_P, true, 37 },
  { BCM2711_RPIVID_HEVC_SLICE_B, false, 0 },
  { BCM2711_RPIVID_HEVC_SLICE_B, true, 51 }
};

static const uint8_t g_expected_init_types[] = { 0, 1, 2, 2, 1 };

static const uint32_t g_expected_words[5][39] =
{
  {
    0x1f00110e, 0x01010131, 0x01010101, 0x10010101, 0x01010101,
    0x01010101, 0x01010101, 0x10100e01, 0x10001f1f, 0x0101011e,
    0x1020200f, 0x00101e0f, 0x204e500e, 0x1e202000, 0x1e2e4e0f,
    0x1e201e0f, 0x0f000f0f, 0x2f0f0e0f, 0x3f1f000f, 0x10001f2f,
    0x0f0f1010, 0x0e0f0f00, 0x000f2f0f, 0x1f2f3f1f, 0x10101000,
    0x1f502130, 0x1e300e10, 0x00001e1e, 0x0f0f1f1f, 0x1000000f,
    0x1f0f2000, 0x200f0e4e, 0x0e4e1f0f, 0x1f0f200f, 0x0f0f0e4e,
    0x1e1e1e00, 0x0e301e30, 0x301f0030, 0x00001f00
  },
  {
    0x03180b0e, 0x190b2625, 0x03014e01, 0x1e010101, 0x0b191a17,
    0x0e1c1c02, 0x1613120e, 0x090c050b, 0x184e270e, 0x01010122,
    0x22363601, 0x24221e01, 0x2c4e4c24, 0x1c2c2a0e, 0x22325602,
    0x241c2201, 0x17091715, 0x27150b19, 0x27170417, 0x08091927,
    0x1715080a, 0x0b191709, 0x04172715, 0x19272717, 0x080a0809,
    0x0122132a, 0x1a262218, 0x03032218, 0x0e030111, 0x020a0a03,
    0x1314320e, 0x32010e2c, 0x0e2c1314, 0x13143201, 0x0d010e2c,
    0x180a0a0e, 0x222a182a, 0x2e13142e, 0x00001314
  },
  {
    0x06347c0e, 0x351f0a11, 0x06015601, 0x1e000101, 0x220c2601,
    0x0e68683a, 0x0507080e, 0x2e182c22, 0x3c4e0b0e, 0x01010118,
    0x18181a01, 0x10181e01, 0x364e5610, 0x2e363e0e, 0x18284207,
    0x10181e01, 0x040e0401, 0x0b011c0c, 0x1101220b, 0x24220b0b,
    0x04012c1e, 0x1c0c040e, 0x220b0b01, 0x0b0b1101, 0x2c1e2422,
    0x015a093e, 0x344c1834, 0x06061834, 0x0e060117, 0x3a1e1e06,
    0x0900280e, 0x28010e36, 0x0e360900, 0x09002801, 0x17010e36,
    0x2e16160e, 0x183e2e3e, 0x2e09002e, 0x00000900
  },
  {
    0x11117c0e, 0x0e0e4e41, 0x11013e01, 0x1e2e0101, 0x51510e01,
    0x0e515151, 0x3e0e1e0e, 0x012e7c51, 0x214e510e, 0x0101012e,
    0x2e2e5e01, 0x3e2e1e01, 0x1e4e3e3e, 0x011e0e0e, 0x2e3e7c0e,
    0x3e2e1e01, 0x41214131, 0x51314151, 0x41315151, 0x21515151,
    0x41313111, 0x41514121, 0x51515131, 0x51514131, 0x31112151,
    0x0131210e, 0x11112e11, 0x11112e11, 0x0e110101, 0x51111111,
    0x212e3e21, 0x3e010e1e, 0x0e1e212e, 0x212e3e01, 0x01010e1e,
    0x0101010e, 0x2e0e010e, 0x2e212e2e, 0x0000212e
  },
  {
    0x0e4e2f0e, 0x4f2f0f01, 0x0e014e01, 0x1e010101, 0x4e2e3e1e,
    0x0e7c7c6e, 0x1f01000e, 0x3e1e1e4e, 0x4e4e0e0e, 0x01010110,
    0x10000001, 0x00101e01, 0x3e4e5e00, 0x2e3e4e0e, 0x1020200f,
    0x002e1001, 0x1e3e1e0e, 0x0e0e4e2e, 0x0e1e5e1e, 0x3e3e2e0e,
    0x1e0e3e2e, 0x4e2e1e3e, 0x5e1e0e0e, 0x2e0e0e1e, 0x3e2e3e3e,
    0x017c014e, 0x3e6e104e, 0x0e0e104e, 0x0e0e0111, 0x6e2e2e0e,
    0x010f200e, 0x20010e3e, 0x0e3e010f, 0x010f2001, 0x1f010e3e,
    0x4e2e2e0e, 0x104e4e4e, 0x2e010f2e, 0x0000010f
  }
};

static uint32_t read_word(const uint8_t *source, unsigned int offset)
{
  return (uint32_t)source[offset] |
         ((uint32_t)source[offset + 1u] << 8) |
         ((uint32_t)source[offset + 2u] << 16) |
         ((uint32_t)source[offset + 3u] << 24);
}

static void initialize_command(struct bcm2711_rpivid_command_s *command,
                               struct fake_flush_s *fake, uint8_t *buffer,
                               size_t size)
{
  memset(command, 0, sizeof(*command));
  memset(fake, 0, sizeof(*fake));
  memset(buffer, 0xcc, size);
  assert(bcm2711_rpivid_command_initialize(command, &g_ops, fake, buffer,
                                           COMMAND_DEVICE, size) == 0);
}

int main(void)
{
  struct bcm2711_rpivid_hevc_prob_snapshot_s snapshot;
  struct bcm2711_rpivid_hevc_prob_request_s bad = g_requests[0];
  struct bcm2711_rpivid_command_s command;
  struct fake_flush_s fake;
  unsigned int request_index;
  unsigned int word;
  unsigned int offset;

  memset(&snapshot, 0xa5, sizeof(snapshot));
  assert(bcm2711_rpivid_hevc_probability_compute(NULL, &snapshot) == -EINVAL);
  assert(bcm2711_rpivid_hevc_probability_compute(&bad, NULL) == -EINVAL);
  bad.slice_type = 3;
  assert(bcm2711_rpivid_hevc_probability_compute(&bad, &snapshot) == -EINVAL);
  bad = g_requests[0];
  bad.slice_qp = 52;
  assert(bcm2711_rpivid_hevc_probability_compute(&bad, &snapshot) == -ERANGE);
  assert(snapshot.init_type == 0xa5 && snapshot.words[0] == UINT32_C(0xa5a5a5a5));

  for (request_index = 0;
       request_index < sizeof(g_requests) / sizeof(g_requests[0]);
       request_index++)
    {
      assert(bcm2711_rpivid_hevc_probability_compute(
               &g_requests[request_index], &snapshot) == 0);
      assert(snapshot.init_type == g_expected_init_types[request_index]);
      assert(snapshot.probabilities[154] == 0 &&
             snapshot.probabilities[155] == 0);
      for (word = 0; word < BCM2711_RPIVID_HEVC_PROB_WORDS; word++)
        {
          uint32_t packed =
            (uint32_t)snapshot.probabilities[word * 4u] |
            ((uint32_t)snapshot.probabilities[word * 4u + 1u] << 8) |
            ((uint32_t)snapshot.probabilities[word * 4u + 2u] << 16) |
            ((uint32_t)snapshot.probabilities[word * 4u + 3u] << 24);

          assert(snapshot.words[word] == g_expected_words[request_index][word]);
          assert(snapshot.words[word] == packed);
        }
    }

  initialize_command(&command, &fake, g_command, sizeof(g_command));
  memset(&snapshot, 0xa5, sizeof(snapshot));
  assert(bcm2711_rpivid_hevc_probability_append(
           &command, &g_requests[0], &snapshot) == 0);
  assert(command.count == BCM2711_RPIVID_HEVC_PROB_COMMANDS &&
         snapshot.init_type == 0);
  for (word = 0; word < BCM2711_RPIVID_HEVC_PROB_WORDS; word++)
    {
      offset = word * BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
      assert(read_word(g_command, offset) ==
             BCM2711_RPIVID_CMD_PROB_FIRST + word * 4u);
      assert(read_word(g_command, offset + 4u) == g_expected_words[0][word]);
      assert(snapshot.words[word] == g_expected_words[0][word]);
    }
  offset = BCM2711_RPIVID_HEVC_PROB_WORDS * BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
  assert(read_word(g_command, offset) == BCM2711_RPIVID_CMD_REG_TRANSFER);
  assert(read_word(g_command, offset + 4u) == BCM2711_RPIVID_HEVC_PROB_BACKUP);
  assert(fake.calls == 0);
  assert(bcm2711_rpivid_command_seal(&command) == 0 && fake.calls == 1 &&
         fake.bytes == 320);
  assert(bcm2711_rpivid_hevc_probability_append(
           &command, &g_requests[1], NULL) == -EBUSY);
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  initialize_command(&command, &fake, g_small, sizeof(g_small));
  assert(bcm2711_rpivid_command_append(
           &command, BCM2711_RPIVID_CMD_REG_SPS0, UINT32_C(0x11111111)) == 0);
  assert(bcm2711_rpivid_command_append(
           &command, BCM2711_RPIVID_CMD_REG_SPS1, UINT32_C(0x22222222)) == 0);
  assert(bcm2711_rpivid_command_append(
           &command, BCM2711_RPIVID_CMD_REG_PPS, UINT32_C(0x33333333)) == 0);
  memset(&snapshot, 0xa5, sizeof(snapshot));
  assert(bcm2711_rpivid_hevc_probability_append(
           &command, &g_requests[0], &snapshot) == -ENOSPC);
  assert(command.count == 3 &&
         read_word(g_small, 0) == BCM2711_RPIVID_CMD_REG_SPS0 &&
         read_word(g_small, 8) == BCM2711_RPIVID_CMD_REG_SPS1 &&
         read_word(g_small, 16) == BCM2711_RPIVID_CMD_REG_PPS &&
         g_small[24] == 0xcc &&
         snapshot.init_type == 0xa5 &&
         snapshot.words[0] == UINT32_C(0xa5a5a5a5));
  assert(bcm2711_rpivid_hevc_probability_append(
           &command, &bad, &snapshot) == -ERANGE && command.count == 3 &&
         snapshot.init_type == 0xa5);
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  assert(bcm2711_rpivid_hevc_probability_append(
           NULL, &g_requests[0], NULL) == -ENODEV);
  return 0;
}
