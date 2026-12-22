/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_command.h"

#define BUFFER_BYTES 256u
#define SMALL_BYTES 64u
#define TEST_DEVICE_ADDRESS UINT64_C(0x0000000000400000)

struct fake_flush_s
{
  const uint8_t *buffer;
  size_t bytes;
  unsigned int calls;
  int error;
};

static bool g_interrupt_context;

bool up_interrupt_context(void)
{
  return g_interrupt_context;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  struct fake_flush_s *fake = context;

  fake->buffer = buffer;
  fake->bytes = bytes;
  fake->calls++;
  return fake->error;
}

static const struct bcm2711_rpivid_command_ops_s g_ops =
{
  .flush = fake_flush
};

static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t g_buffer[BUFFER_BYTES];
static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t g_small[SMALL_BYTES];

static int initialize(struct bcm2711_rpivid_command_s *session,
                      struct fake_flush_s *fake)
{
  memset(session, 0, sizeof(*session));
  memset(fake, 0, sizeof(*fake));
  return bcm2711_rpivid_command_initialize(session, &g_ops, fake, g_buffer,
                                           TEST_DEVICE_ADDRESS,
                                           sizeof(g_buffer));
}

int main(void)
{
  static const uint32_t offsets[] =
  {
    BCM2711_RPIVID_CMD_REG_SPS0,
    BCM2711_RPIVID_CMD_REG_SPS1,
    BCM2711_RPIVID_CMD_REG_PPS,
    BCM2711_RPIVID_CMD_REG_SLICE,
    BCM2711_RPIVID_CMD_REG_TILESTART,
    BCM2711_RPIVID_CMD_REG_TILEEND,
    BCM2711_RPIVID_CMD_REG_SLICESTART,
    BCM2711_RPIVID_CMD_REG_MODE,
    BCM2711_RPIVID_CMD_REG_QP,
    BCM2711_RPIVID_CMD_REG_CONTROL,
    BCM2711_RPIVID_CMD_REG_STATUS,
    BCM2711_RPIVID_CMD_REG_BFBASE,
    BCM2711_RPIVID_CMD_REG_BFNUM,
    BCM2711_RPIVID_CMD_REG_BFCONTROL,
    BCM2711_RPIVID_CMD_REG_SLICECMDS,
    BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
    BCM2711_RPIVID_CMD_REG_TRANSFER,
    BCM2711_RPIVID_CMD_PROB_FIRST,
    BCM2711_RPIVID_CMD_PROB_LAST,
    BCM2711_RPIVID_CMD_SCALING_FIRST,
    BCM2711_RPIVID_CMD_SCALING_LAST,
    BCM2711_RPIVID_CMD_SLICE_MSG_FIRST,
    BCM2711_RPIVID_CMD_SLICE_MSG_LAST
  };
  static const uint32_t rejected[] =
  {
    UINT32_C(0x0002), UINT32_C(0x003c), UINT32_C(0x006c),
    UINT32_C(0x0070), UINT32_C(0x0100), UINT32_C(0x1001),
    UINT32_C(0x1268), UINT32_C(0x2002), UINT32_C(0x2fe0),
    UINT32_C(0x3000), UINT32_C(0x4002), UINT32_C(0x440c),
    UINT32_C(0x5000), UINT32_C(0x8000)
  };
  struct bcm2711_rpivid_command_s session;
  struct fake_flush_s fake;
  unsigned int i;

  g_interrupt_context = false;
  memset(g_buffer, 0, sizeof(g_buffer));
  memset(&session, 0, sizeof(session));
  memset(&fake, 0, sizeof(fake));
  assert(bcm2711_rpivid_command_initialize(NULL, &g_ops, &fake, g_buffer,
                                           TEST_DEVICE_ADDRESS,
                                           sizeof(g_buffer)) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(&session, NULL, &fake, g_buffer,
                                           TEST_DEVICE_ADDRESS,
                                           sizeof(g_buffer)) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(&session, &g_ops, &fake, g_buffer + 1,
                                           TEST_DEVICE_ADDRESS,
                                           sizeof(g_buffer)) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(&session, &g_ops, &fake, g_buffer,
                                           0, sizeof(g_buffer)) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(&session, &g_ops, &fake, g_buffer,
                                           TEST_DEVICE_ADDRESS + 1,
                                           sizeof(g_buffer)) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(&session, &g_ops, &fake, g_buffer,
                                           TEST_DEVICE_ADDRESS,
                                           sizeof(g_buffer) - 1) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(
           &session, &g_ops, &fake, g_buffer, TEST_DEVICE_ADDRESS,
           (size_t)BCM2711_RPIVID_COMMAND_MAX_COUNT * 8u + 64u) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(
           &session, &g_ops, &fake, g_buffer,
           BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - 64u, 128u) == -EINVAL);
  assert(bcm2711_rpivid_command_initialize(
           &session, &g_ops, &fake, g_buffer,
           BCM2711_RPIVID_COMMAND_DEVICE_LIMIT, 64u) == -EINVAL);
  assert(session.identity == NULL);

  assert(initialize(&session, &fake) == 0);
  assert(session.ready && !session.sealed && !session.fault &&
         session.count == 0 && session.buffer == g_buffer &&
         session.device_address == TEST_DEVICE_ADDRESS &&
         session.capacity == sizeof(g_buffer) && fake.calls == 0);
  assert(bcm2711_rpivid_command_initialize(&session, &g_ops, &fake, g_buffer,
                                           TEST_DEVICE_ADDRESS,
                                           sizeof(g_buffer)) == -EBUSY);

  {
    const struct bcm2711_rpivid_command_entry_s rejected_batch[] =
    {
      { BCM2711_RPIVID_CMD_REG_SPS0, UINT32_C(0x11111111) },
      { UINT32_C(0x006c), UINT32_C(0x22222222) }
    };
    const struct bcm2711_rpivid_command_entry_s accepted_batch[] =
    {
      { BCM2711_RPIVID_CMD_REG_SPS0, UINT32_C(0x11111111) },
      { BCM2711_RPIVID_CMD_REG_SPS1, UINT32_C(0x22222222) }
    };

    memset(g_buffer, 0x55, sizeof(g_buffer));
    assert(bcm2711_rpivid_command_append_batch(
             &session, rejected_batch, 2) == -EINVAL);
    assert(session.count == 0 && g_buffer[0] == 0x55 &&
           g_buffer[8] == 0x55);
    assert(bcm2711_rpivid_command_append_batch(NULL, accepted_batch, 2) ==
           -ENODEV);
    assert(bcm2711_rpivid_command_append_batch(&session, NULL, 2) ==
           -EINVAL);
    assert(bcm2711_rpivid_command_append_batch(&session, accepted_batch, 0) ==
           -EINVAL);
    assert(bcm2711_rpivid_command_append_batch(
             &session, accepted_batch, 2) == 0);
    assert(session.count == 2 &&
           g_buffer[0] == BCM2711_RPIVID_CMD_REG_SPS0 &&
           g_buffer[4] == 0x11 && g_buffer[8] == 4 &&
           g_buffer[12] == 0x22);
    assert(bcm2711_rpivid_command_reset(&session) == 0 &&
           session.count == 0);
  }

  memset(g_buffer, 0, sizeof(g_buffer));
  for (i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++)
    {
      uint32_t value = UINT32_C(0x10203040) + i;

      assert(bcm2711_rpivid_command_append(&session, offsets[i], value) == 0);
      if (i == 0)
        {
          static const uint8_t expected[8] =
          {
            0, 0, 0, 0, 0x40, 0x30, 0x20, 0x10
          };

          assert(memcmp(g_buffer, expected, sizeof(expected)) == 0);
        }
    }
  assert(session.count == sizeof(offsets) / sizeof(offsets[0]));
  for (i = 0; i < sizeof(rejected) / sizeof(rejected[0]); i++)
    {
      uint32_t old_count = session.count;

      assert(bcm2711_rpivid_command_append(&session, rejected[i],
                                           UINT32_C(0xffffffff)) == -EINVAL);
      assert(session.count == old_count && !session.fault);
    }

  assert(bcm2711_rpivid_command_reset(&session) == 0);
  assert(session.count == 0 && !session.sealed && !session.fault);
  assert(bcm2711_rpivid_command_seal(&session) == -ENODATA &&
         !session.sealed && fake.calls == 0);

  memset(g_buffer, 0xaa, sizeof(g_buffer));
  assert(bcm2711_rpivid_command_append(
           &session, BCM2711_RPIVID_CMD_REG_SPS0, UINT32_C(0x11111111)) == 0);
  assert(bcm2711_rpivid_command_append(
           &session, BCM2711_RPIVID_CMD_PROB_FIRST, UINT32_C(0x22222222)) == 0);
  assert(bcm2711_rpivid_command_append(
           &session, BCM2711_RPIVID_CMD_REG_TRANSFER, UINT32_C(0x33333333)) == 0);
  g_interrupt_context = true;
  assert(bcm2711_rpivid_command_seal(&session) == -EPERM &&
         !session.sealed && !session.fault && fake.calls == 0);
  g_interrupt_context = false;
  assert(bcm2711_rpivid_command_seal(&session) == 0);
  assert(session.sealed && session.padded_bytes == 64 && fake.calls == 1 &&
         fake.buffer == g_buffer && fake.bytes == 64);
  for (i = 24; i < 64; i++)
    {
      assert(g_buffer[i] == 0);
    }
  for (i = 64; i < sizeof(g_buffer); i++)
    {
      assert(g_buffer[i] == 0xaa);
    }
  assert(bcm2711_rpivid_command_seal(&session) == -EBUSY);
  assert(bcm2711_rpivid_command_append(
           &session, BCM2711_RPIVID_CMD_REG_QP, 1) == -EBUSY);
  assert(bcm2711_rpivid_command_close(&session) == -EBUSY);
  assert(bcm2711_rpivid_command_reset(&session) == 0 && session.count == 0 &&
         !session.sealed && session.padded_bytes == 0);
  assert(bcm2711_rpivid_command_close(&session) == 0 &&
         session.identity == NULL);

  assert(initialize(&session, &fake) == 0);
  assert(bcm2711_rpivid_command_append(
           &session, BCM2711_RPIVID_CMD_REG_PPS, 7) == 0);
  fake.error = -EIO;
  assert(bcm2711_rpivid_command_seal(&session) == -EIO);
  assert(session.fault && !session.sealed && session.last_error == -EIO &&
         fake.calls == 1);
  assert(bcm2711_rpivid_command_append(
           &session, BCM2711_RPIVID_CMD_REG_QP, 2) == -EUCLEAN);
  assert(bcm2711_rpivid_command_seal(&session) == -EUCLEAN && fake.calls == 1);
  assert(bcm2711_rpivid_command_reset(&session) == 0 && !session.fault &&
         session.last_error == 0);
  assert(bcm2711_rpivid_command_close(&session) == 0);

  memset(&session, 0, sizeof(session));
  memset(&fake, 0, sizeof(fake));
  memset(g_small, 0, sizeof(g_small));
  assert(bcm2711_rpivid_command_initialize(&session, &g_ops, &fake, g_small,
                                           TEST_DEVICE_ADDRESS,
                                           sizeof(g_small)) == 0);
  for (i = 0; i < SMALL_BYTES / BCM2711_RPIVID_COMMAND_ENTRY_SIZE; i++)
    {
      assert(bcm2711_rpivid_command_append(
               &session, BCM2711_RPIVID_CMD_REG_SPS0, i) == 0);
    }
  assert(session.count == SMALL_BYTES / BCM2711_RPIVID_COMMAND_ENTRY_SIZE);
  assert(bcm2711_rpivid_command_append(
           &session, BCM2711_RPIVID_CMD_REG_SPS0, 99) == -ENOSPC);
  assert(bcm2711_rpivid_command_seal(&session) == 0 && fake.calls == 1 &&
         session.padded_bytes == SMALL_BYTES);
  assert(bcm2711_rpivid_command_reset(&session) == 0);
  assert(bcm2711_rpivid_command_close(&session) == 0);

  assert(bcm2711_rpivid_command_reset(NULL) == -ENODEV);
  assert(bcm2711_rpivid_command_close(NULL) == -ENODEV);
  return 0;
}
