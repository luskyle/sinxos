/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_bitstream.h"

#define COMMAND_DEVICE UINT64_C(0x00100000)
#define BOUNCE_DEVICE UINT64_C(0x00400000)
#define COMMAND_BYTES 512u
#define SMALL_COMMAND_BYTES 64u
#define BOUNCE_BYTES 256u
#define SMALL_BOUNCE_BYTES 64u

struct fake_flush_s
{
  const uint8_t *buffer;
  size_t bytes;
  unsigned int calls;
  int error;
};

static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT)
  uint8_t g_command[COMMAND_BYTES];
static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT)
  uint8_t g_small_command[SMALL_COMMAND_BYTES];
static _Alignas(BCM2711_RPIVID_BITSTREAM_ALIGNMENT)
  uint8_t g_bounce[BOUNCE_BYTES];
static _Alignas(BCM2711_RPIVID_BITSTREAM_ALIGNMENT)
  uint8_t g_small_bounce[SMALL_BOUNCE_BYTES];

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  struct fake_flush_s *fake = context;

  fake->calls++;
  fake->buffer = buffer;
  fake->bytes = bytes;
  return fake->error;
}

static const struct bcm2711_rpivid_command_ops_s g_ops =
{
  .flush = fake_flush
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

static void initialize_bounce(
  struct bcm2711_rpivid_bitstream_bounce_s *bounce, uint8_t *buffer,
  size_t size)
{
  memset(bounce, 0, sizeof(*bounce));
  memset(buffer, 0xaa, size);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           bounce, buffer, BOUNCE_DEVICE, size) == 0);
}

static void default_request(
  struct bcm2711_rpivid_bitstream_request_s *request,
  const uint8_t *data)
{
  request->data = data;
  request->data_size = 16;
  request->byte_offset = 2;
  request->bit_size = 37;
  request->dma_address = UINT64_C(0x0010003d);
  request->use_emulation_prevention = true;
}

int main(void)
{
  static const uint8_t source[16] =
  {
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f
  };
  struct bcm2711_rpivid_bitstream_snapshot_s snapshot;
  struct bcm2711_rpivid_bitstream_request_s request;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct bcm2711_rpivid_command_s command;
  struct fake_flush_s fake;

  memset(&bounce, 0, sizeof(bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           NULL, g_bounce, BOUNCE_DEVICE, sizeof(g_bounce)) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, NULL, BOUNCE_DEVICE, sizeof(g_bounce)) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce + 1, BOUNCE_DEVICE,
           sizeof(g_bounce)) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, 0, sizeof(g_bounce)) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, BOUNCE_DEVICE + 1,
           sizeof(g_bounce)) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, BOUNCE_DEVICE + 1,
           sizeof(g_bounce)) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, BOUNCE_DEVICE,
           BCM2711_RPIVID_BITSTREAM_MAX_BYTES + 64u) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce,
           BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - 64u, 128u) == -EINVAL);
  initialize_bounce(&bounce, g_bounce, sizeof(g_bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, BOUNCE_DEVICE, sizeof(g_bounce)) == -EBUSY);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0 &&
         bounce.identity == NULL);

  initialize_command(&command, &fake, g_command, sizeof(g_command));
  default_request(&request, source);
  memset(&snapshot, 0xa5, sizeof(snapshot));
  assert(bcm2711_rpivid_bitstream_append(NULL, &bounce, &request,
                                         &snapshot) == -ENODEV);
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, NULL,
                                         &snapshot) == -EINVAL);
  assert(bcm2711_rpivid_bitstream_append(&command, NULL, &request,
                                         &snapshot) == 0);
  assert(command.count == 4 && fake.calls == 0 && !snapshot.copied &&
         snapshot.address == UINT64_C(0x0010003f) && snapshot.bytes == 3 &&
         snapshot.offset == 63 && snapshot.bfbase == UINT32_C(0x4000) &&
         snapshot.bfnum == 3 && snapshot.bfcontrol_stop == UINT32_C(0xbf) &&
         snapshot.bfcontrol_start == UINT32_C(0x7f));
  assert(read_word(g_command, 0) == BCM2711_RPIVID_CMD_REG_BFBASE &&
         read_word(g_command, 4) == UINT32_C(0x4000) &&
         read_word(g_command, 8) == BCM2711_RPIVID_CMD_REG_BFNUM &&
         read_word(g_command, 12) == 3 &&
         read_word(g_command, 16) == BCM2711_RPIVID_CMD_REG_BFCONTROL &&
         read_word(g_command, 20) == UINT32_C(0xbf) &&
         read_word(g_command, 24) == BCM2711_RPIVID_CMD_REG_BFCONTROL &&
         read_word(g_command, 28) == UINT32_C(0x7f));

  assert(bcm2711_rpivid_command_reset(&command) == 0);
  request.dma_address = UINT64_C(0x00200030);
  request.byte_offset = 0;
  request.bit_size = 16;
  request.use_emulation_prevention = false;
  assert(bcm2711_rpivid_bitstream_append(&command, NULL, &request,
                                         &snapshot) == 0);
  assert(snapshot.offset == 48 && snapshot.bfcontrol_stop == UINT32_C(0xb0) &&
         snapshot.bfcontrol_start == UINT32_C(0x30) && command.count == 4);

  request = (struct bcm2711_rpivid_bitstream_request_s)
  {
    source, 16, 1, 48, 0, true
  };
  initialize_command(&command, &fake, g_command, sizeof(g_command));
  initialize_bounce(&bounce, g_bounce, sizeof(g_bounce));
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(snapshot.copied && snapshot.address == BOUNCE_DEVICE &&
         snapshot.bytes == 5 && snapshot.offset == 0 &&
         snapshot.bfbase == UINT32_C(0x10000) && snapshot.bfnum == 5 &&
         snapshot.bfcontrol_stop == UINT32_C(0x80) &&
         snapshot.bfcontrol_start == UINT32_C(0x40) &&
         bounce.used == 64 && fake.calls == 1 &&
         fake.buffer == g_bounce && fake.bytes == 64);
  assert(g_bounce[0] == 0x11 && g_bounce[1] == 0x12 &&
         g_bounce[4] == 0x15);
  for (unsigned int i = 5; i < 64; i++)
    {
      assert(g_bounce[i] == 0);
    }
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(snapshot.address == BOUNCE_DEVICE + 64 &&
         snapshot.bfbase == UINT32_C(0x10001) && bounce.used == 128 &&
         fake.calls == 2 && fake.buffer == g_bounce + 64 &&
         command.count == 8);
  assert(bcm2711_rpivid_bitstream_bounce_close(&bounce) == -EBUSY);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  initialize_command(&command, &fake, g_command, sizeof(g_command));
  initialize_bounce(&bounce, g_bounce, sizeof(g_bounce));
  request.data = source;
  request.data_size = 16;
  request.byte_offset = 2;
  request.bit_size = 37;
  request.dma_address = 0;
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(bounce.used == BOUNCE_BYTES && command.count == 16);
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0);

  initialize_command(&command, &fake, g_small_command,
                     sizeof(g_small_command));
  for (unsigned int i = 0; i < 5; i++)
    {
      assert(bcm2711_rpivid_command_append(
               &command, BCM2711_RPIVID_CMD_REG_SPS0, i) == 0);
    }
  initialize_bounce(&bounce, g_small_bounce, sizeof(g_small_bounce));
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -ENOSPC);
  assert(command.count == 5 && bounce.used == 0 && fake.calls == 0 &&
         g_small_bounce[0] == 0xaa && g_small_bounce[63] == 0xaa);

  request.byte_offset = 0;
  request.bit_size = 8;
  request.data_size = 1;
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -ENOSPC);
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  initialize_bounce(&bounce, g_small_bounce, sizeof(g_small_bounce));
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(bounce.used == 64 && fake.calls == 1);
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -ENOSPC);
  assert(bounce.used == 64 && fake.calls == 1 && command.count == 4);

  initialize_command(&command, &fake, g_command, sizeof(g_command));
  initialize_bounce(&bounce, g_bounce, sizeof(g_bounce));
  request.data = source;
  request.data_size = 16;
  request.byte_offset = 1;
  request.bit_size = 48;
  request.dma_address = 0;
  fake.error = -EIO;
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -EIO);
  assert(bounce.fault && bounce.last_error == -EIO && bounce.used == 0 &&
         command.count == 0 && fake.calls == 1);
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -EUCLEAN);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         !bounce.fault && bounce.last_error == 0);
  fake.error = 0;

  request.data_size = 3;
  request.byte_offset = 2;
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -EINVAL);
  request.byte_offset = 0;
  request.bit_size = 0;
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -EINVAL);
  request.bit_size = 16;
  request.dma_address = BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - 1u;
  request.byte_offset = 1;
  request.data_size = 16;
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -EOVERFLOW);

  request.dma_address = UINT64_C(0x00100000);
  request.byte_offset = 0;
  request.bit_size = 16;
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == 0);
  assert(bcm2711_rpivid_command_seal(&command) == 0);
  assert(bcm2711_rpivid_bitstream_append(&command, &bounce, &request,
                                         &snapshot) == -EBUSY);
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);
  return 0;
}
