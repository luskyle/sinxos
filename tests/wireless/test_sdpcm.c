/****************************************************************************
 * tests/wireless/test_sdpcm.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_sdpcm.h"

static struct sdhci_sdio_host_s host;
static struct bcmf_sdio_bus_s bus;
static struct bcmf_sdpcm_s session;
static uint8_t queue[16384];
static uint8_t sent[BCMF_SDPCM_FRAME_MAX];
static size_t queued;
static size_t consumed;
static size_t written;
static unsigned int empty_reads;
static unsigned int aborts;
static unsigned int terminates;
static unsigned int block_reads;
static unsigned int block_writes;
static unsigned int feeds;
static unsigned int fail_feed;
static unsigned int fail_read;
static unsigned int reads;
static unsigned int pauses;
static unsigned int mode;
static uint8_t peer_sequence;
static uint16_t fbr = 512;
static int write_error;
static int r5_error;
static int not_ready;
static unsigned int delivered_events;
static unsigned int delivered_data;
static int callback_error;

static uint16_t u16(const uint8_t *p)
{
  return p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t u32(const uint8_t *p)
{
  return p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void p16(uint8_t *p, uint16_t v)
{
  p[0] = v;
  p[1] = v >> 8;
}

static void p32(uint8_t *p, uint32_t v)
{
  p[0] = v;
  p[1] = v >> 8;
  p[2] = v >> 16;
  p[3] = v >> 24;
}

static void append(unsigned int channel, size_t payload,
                    uint16_t id, unsigned int fault)
{
  size_t size = 12 + payload;
  size_t remainder = size - 4;
  size_t transfer = remainder > 512 ? (remainder + 511) & ~(size_t)511 :
                                     (remainder + 3) & ~(size_t)3;
  uint8_t *p = queue + queued;

  assert(queued + 4 + transfer <= sizeof(queue));
  memset(p, 0, 4 + transfer);
  p16(p, fault == 1 ? 65535 : size);
  p16(p + 2, fault == 2 ? 0 : (uint16_t)~u16(p));
  p[4] = fault == 3 ? peer_sequence + 1 : peer_sequence;
  peer_sequence++;
  p[5] = channel;
  p[7] = fault == 4 ? 11 : 12;
  p[9] = fault == 5 ? 100 : session.tx_sequence + 4;
  if (channel == 0 && payload >= 16)
    {
      bool set = (u32(sent + 20) & 2u) != 0;

      p32(p + 12, fault == 6 ? u32(sent + 12) + 1 : u32(sent + 12));
      p32(p + 16, (set ? u32(sent + 16) :
                  fault == 7 ? payload : payload - 16) |
                  (mode == 15 ? 0x000e0000u : 0));
      p32(p + 20, ((uint32_t)id << 16) |
                  (set && mode != 17 ? 2u : 0) |
                  (fault == 8 ? 0x1000 : fault == 9 ? 1 : 0));
      p32(p + 24, fault == 9 ? (uint32_t)-23 : 0);
      memset(p + 28, 'V', payload - 16);
      if (mode == 20 && payload >= 20)
        {
          p32(p + 28, 2);
        }
      if (payload - 16 == 6 || mode == 14)
        {
          memcpy(p + 28, "\x02\x12\x34\x56\x78\x9a", 6);
        }
    }

  queued += 4 + transfer;
}

static int feed(void *context)
{
  assert(context == &bus);
  return ++feeds == fail_feed ? -EIO : 0;
}

static void delay(void *context, unsigned int usec)
{
  (void)context;
  assert(usec == 10000);
  pauses++;
}

static struct bcmf_firmware_ops_s ops = { .keepalive = feed, .context = &bus };

int bcmf_sdio_read32(struct bcmf_sdio_bus_s *b, uint32_t address,
                     uint32_t *value)
{
  assert(b == &bus && address == 0x18000000);
  *value = 0x15264345;
  return 0;
}

int sdhci_sdio_read_byte(struct sdhci_sdio_host_s *h,
                         unsigned int function, uint32_t address,
                         uint8_t *value, uint8_t *flags)
{
  assert(h == &host);
  *flags = 0;
  if (function == 0)
    {
      if (address == 2 || address == 3)
        {
          *value = not_ready ? 2 : 6;
        }
      else
        {
          assert(address == 0x210 || address == 0x211);
          *value = fbr >> ((address - 0x210) * 8);
        }
    }
  else
    {
      assert(function == 1 && address >= 0x10019 && address <= 0x1001c);
      *value = 0;
    }

  return 0;
}

int sdhci_sdio_write_byte(struct sdhci_sdio_host_s *h,
                          unsigned int function, uint32_t address,
                          uint8_t value, uint8_t *flags)
{
  assert(h == &host);
  *flags = 0;
  if (function == 0)
    {
      assert(address == 6 && value == 2);
      aborts++;
    }
  else
    {
      assert(function == 1 && address == 0x1000d &&
             (value == 1 || value == 2));
      terminates++;
    }

  return 0;
}

int sdhci_sdio_read_extended(struct sdhci_sdio_host_s *h,
                             unsigned int function, uint32_t address,
                             void *buffer, size_t length, size_t block,
                             bool increment, uint8_t *flags)
{
  assert(h == &host && function == 2 && address == 0x8000 && !increment);
  assert(block == 512 ? length % 512 == 0 : block == 0 && length <= 256);
  block_reads += block != 0;
  *flags = 0;
  reads++;
  if (reads == fail_read || r5_error)
    {
      *flags = r5_error ? 1 : 0;
      return r5_error ? 0 : -ETIMEDOUT;
    }

  if (consumed == queued)
    {
      assert(length == 4);
      empty_reads++;
      memset(buffer, 0, length);
    }
  else
    {
      assert(consumed + length <= queued);
      memcpy(buffer, queue + consumed, length);
      consumed += length;
    }

  return 0;
}

int sdhci_sdio_write_extended(struct sdhci_sdio_host_s *h,
                              unsigned int function, uint32_t address,
                              const void *buffer, size_t length, size_t block,
                              bool increment, uint8_t *flags)
{
  size_t transfer;

  assert(h == &host && function == 2 && address == 0x8000 && !increment);
  assert(block == 512 ? length % 512 == 0 : block == 0 && length <= 256);
  block_writes += block != 0;
  *flags = 0;
  if (write_error)
    {
      return -EIO;
    }

  assert(written + length <= sizeof(sent));
  memcpy(sent + written, buffer, length);
  written += length;
  transfer = u16(sent) > 512 ? (u16(sent) + 511u) & ~511u :
                             (u16(sent) + 3u) & ~3u;
  if (written == transfer)
    {
      if (sent[5] == 2)
        {
          assert(sent[7] == 14 && u16(sent) >= 32);
          assert(sent[14] == 0x20 && sent[15] <= 7 &&
                 sent[16] == 0 && sent[17] == 0);
          assert(sent[18] == 0x5a);
          return 0;
        }

      uint16_t id = u32(sent + 20) >> 16;
      bool set = (u32(sent + 20) & 2u) != 0;

      assert(u16(sent) == 28 +
             (u32(sent + 16) > 1502 ? 1502 : u32(sent + 16)));
      assert((uint16_t)(u16(sent) ^ u16(sent + 2)) == 65535);
      assert(sent[4] == session.tx_sequence && sent[5] == 0 && sent[7] == 12);
      assert(u32(sent + 24) == 0);
      assert((u32(sent + 20) & 65535) == (set ? 2u : 0));
      for (size_t i = u16(sent); i < transfer; i++)
        {
          assert(sent[i] == 0);
        }

      if (mode == 10) return 0; /* no response */
      if (mode == 11)
        {
          append(1, 24, 0, 0);  /* asynchronous event */
          append(0, 0, 0, 0);   /* credit only */
          append(0, 32, id - 1, 0); /* stale control response */
        }

      append(0, set ? 16 : mode == 20 ? 20 : mode == 21 ? 8208 :
                mode == 12 ? 8 : mode == 13 ? 1040 : mode == 14 ? 30 :
                strcmp((const char *)sent + 28, "cur_etheraddr") == 0 ? 22 :
                80, id, mode <= 9 ? mode : 0);
    }

  return 0;
}

static void seed(void)
{
  memset(&host, 0, sizeof(host));
  memset(&bus, 0, sizeof(bus));
  memset(&session, 0, sizeof(session));
  queued = consumed = written = 0;
  feeds = fail_feed = fail_read = reads = pauses = 0;
  aborts = terminates = empty_reads = block_reads = block_writes = 0;
  write_error = r5_error = not_ready = 0;
  delivered_events = delivered_data = callback_error = 0;
  peer_sequence = mode = 0;
  fbr = 512;
  host.ops.delay_us = delay;
  bus.host = &host;
  bus.active = true;
  assert(bcmf_sdpcm_initialize(&session, &bus, &ops) == 0);
}

static void test_success(void)
{
  uint8_t output[BCMF_CDC_DATA_MAX];
  size_t length;

  seed();
  mode = 11;
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) == 0);
  assert(length == 64 && output[0] == 'V');
  assert(session.tx_frames == 1 && session.rx_frames == 4);
  assert(session.event_frames == 1 && session.stale_frames == 1);
  assert(session.stage == 4 && !session.failed && aborts == 0);

  written = 0;
  mode = 0;
  assert(bcmf_cdc_getvar(&session, "cur_etheraddr", output, 6, &length) == 0);
  assert(length == 6 && output[0] == 2 && output[5] == 0x9a);
  assert(session.request_id == 2 && session.tx_frames == 2);

  seed();
  mode = 14;
  assert(bcmf_cdc_getvar(&session, "cur_etheraddr", output, 32, &length) == 0);
  assert(length == 14 && output[0] == 2 && output[5] == 0x9a);
  seed();
  mode = 15;
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) == 0);
  assert(length == 64 && session.reply_size == 0x000e0040u);

  seed();
  mode = 13;
  assert(bcmf_cdc_getvar(&session, "ver", output, 1024, &length) == 0);
  assert(length == 1024 && block_reads == 1 && block_writes == 1);

  seed();
  mode = 21;
  assert(bcmf_cdc_getvar(&session, "scan", output, sizeof(output), &length) == 0);
  assert(length == sizeof(output) && block_reads == 1 && block_writes == 1);
  assert(output[8191] == 'V');
  assert(u32(sent + 16) == 8192 && u16(sent) == 1530 && written == 1536);

  seed();
  session.tx_sequence = 255;
  session.credit = 0;
  session.rx_sequence = peer_sequence = 255;
  session.request_id = 65535;
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) == 0);
  assert(session.tx_sequence == 0 && session.rx_sequence == 0);
  assert(session.request_id == 0);
}

static void test_failures(void)
{
  uint8_t output[256];
  uint8_t before[256];
  size_t length;

  memset(before, 0xa5, sizeof(before));
  for (unsigned int fault = 1; fault <= 13; fault++)
    {
      int ret;

      if (fault == 11) continue;
      seed();
      mode = fault;
      memcpy(output, before, sizeof(output));
      ret = bcmf_cdc_getvar(&session, "ver", output, sizeof(output), &length);
      assert(ret == (fault == 9 ? -EIO : fault == 10 ? -ETIMEDOUT :
                     fault == 13 ? -EMSGSIZE : -EPROTO));
      assert(length == 0 && memcmp(output, before, sizeof(output)) == 0);
      if (fault != 9 && fault != 10 && fault != 13)
        {
          assert(session.failed && aborts == 1 && terminates == 1);
          assert(bcmf_cdc_getvar(&session, "ver", output, sizeof(output),
                                 &length) == -EINVAL);
        }
    }

  seed();
  write_error = 1;
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) == -EIO);
  assert(session.failed && session.tx_frames == 0 && aborts == 1);
  for (unsigned int failure = 1; failure <= 2; failure++)
    {
      seed();
      fail_read = failure;
      assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) ==
             -ETIMEDOUT);
      assert(session.failed && aborts == 1);
    }

  seed();
  r5_error = 1;
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) == -EIO);
  assert(bus.last_flags == 1 && session.failed);

  seed();
  fail_feed = 1;
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) == -EIO);
  assert(written == 0 && session.failed);

  seed();
  session.credit = 0;
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, &length) ==
         -ETIMEDOUT);
  assert(written == 0 && empty_reads == 200 && pauses == 200);

  seed();
  not_ready = 1;
  assert(bcmf_sdpcm_initialize(&session, &bus, &ops) == -ENODEV);
  seed();
  fbr = 64;
  assert(bcmf_sdpcm_initialize(&session, &bus, &ops) == -ENOTSUP);
  assert(bcmf_cdc_getvar(&session, "", output, 256, &length) == -EINVAL);
  assert(bcmf_cdc_getvar(&session, "ver", output, BCMF_CDC_DATA_MAX + 1,
                        &length) == -EINVAL);
  assert(bcmf_cdc_getvar(&session, "ver", output, 256, NULL) == -EINVAL);
}

static void test_setvar(void)
{
  uint8_t data[780];

  memset(data, 0x39, sizeof(data));
  seed();
  assert(bcmf_cdc_setvar(&session, "clmload", data, sizeof(data)) == 0);
  assert(session.tx_frames == 1 && session.stage == 4 && !session.failed);
  assert(session.reply_size == 788 && session.reply_payload == 0);
  assert(memcmp(sent + 36, data, sizeof(data)) == 0);
  assert(block_writes == 1);

  seed();
  mode = 9;
  assert(bcmf_cdc_setvar(&session, "clmload", data, sizeof(data)) == -EIO);
  assert(session.firmware_status == (uint32_t)-23);
  seed();
  mode = 17;
  assert(bcmf_cdc_setvar(&session, "clmload", data, sizeof(data)) == 0);
  assert(session.reply_flags == 0x00010000u && !session.failed);
  seed();
  mode = 6;
  assert(bcmf_cdc_setvar(&session, "clmload", data, sizeof(data)) == -EPROTO);
  assert(session.failed && aborts == 1);
  seed();
  mode = 8;
  assert(bcmf_cdc_setvar(&session, "clmload", data, sizeof(data)) == -EPROTO);
  seed();
  assert(bcmf_cdc_setvar(&session, "clmload", data, BCMF_CDC_DATA_MAX) ==
         -EMSGSIZE);
  assert(written == 0);
  assert(bcmf_cdc_setvar(&session, "clmload", NULL, 10) == -EINVAL);
}

static void test_raw_ioctl(void)
{
  uint8_t output[256];
  uint8_t input[4] = { 0x89, 0xab, 0xcd, 0xef };
  static uint8_t large_input[1503];
  size_t length = 99;

  seed();
  mode = 20;
  assert(bcmf_cdc_ioctl(&session, 1, false, NULL, 0,
                        output, 4, &length) == 0);
  assert(length == 4 && u32(output) == 2);
  assert(u32(sent + 12) == 1 && u32(sent + 16) == 4);
  assert(u32(sent + 28) == 0);

  seed();
  assert(bcmf_cdc_ioctl(&session, 217, false, input, sizeof(input),
                        output, sizeof(output), &length) == 0);
  assert(u32(sent + 12) == 217 && u32(sent + 16) == 256);
  assert(memcmp(sent + 28, input, sizeof(input)) == 0);
  assert(length == 64);

  seed();
  assert(bcmf_cdc_ioctl(&session, 3, true, NULL, 0,
                        NULL, 0, NULL) == 0);
  assert(u16(sent) == 28 && u32(sent + 16) == 0);
  assert((u32(sent + 20) & 2u) != 0 && session.tx_frames == 1);

  seed();
  mode = 6;
  assert(bcmf_cdc_ioctl(&session, 1, false, NULL, 0,
                        output, sizeof(output), &length) == -EPROTO);
  assert(length == 0 && session.failed);
  seed();
  assert(bcmf_cdc_ioctl(&session, 1, false, NULL, 1,
                        output, sizeof(output), &length) == -EINVAL);
  assert(bcmf_cdc_ioctl(&session, 1, false, input, BCMF_CDC_DATA_MAX + 1,
                        output, sizeof(output), &length) == -EINVAL);
  assert(bcmf_cdc_getvar(&session, NULL, output, 256, &length) == -EINVAL);
  assert(bcmf_cdc_setvar(&session, NULL, input, 4) == -EINVAL);
  assert(written == 0 && length == 0);

  seed();
  memset(large_input, 0x5a, sizeof(large_input));
  assert(bcmf_cdc_ioctl(&session, 50, true, large_input, 1502,
                        NULL, 0, NULL) == 0);
  assert(u16(sent) == 1530 && u32(sent + 16) == 1502 && sent[1529] == 0x5a);
  seed();
  assert(bcmf_cdc_ioctl(&session, 50, true, large_input, 1503,
                        NULL, 0, NULL) == -EMSGSIZE);
  assert(bcmf_cdc_ioctl(&session, 51, false, large_input, 1503,
                        output, sizeof(output), &length) == -EMSGSIZE);
  assert(written == 0 && session.request_id == 0 && !session.failed);
}

static int receive_event(void *context, const struct bcmf_event_s *event)
{
  uint8_t output[4];
  size_t length = 3;

  assert(context == &session && event->code == 26 && event->status == 0);
  assert(event->data_length == 0 && event->interface == 0);
  delivered_events++;
  assert(bcmf_cdc_ioctl(&session, 1, false, NULL, 0, output, 4, &length) ==
         -EBUSY);
  assert(length == 0);
  assert(bcmf_sdpcm_poll(&session) == -EBUSY);
  assert(bcmf_sdpcm_set_receive(&session, NULL) == -EBUSY);
  return callback_error;
}

static int receive_data(void *context, const struct bcmf_bdc_view_s *view)
{
  assert(context == &session && view->length == 64 && view->priority == 3);
  assert(view->checksum_good && view->frame[0] == 0x5a);
  delivered_data++;
  return callback_error;
}

static void append_body(unsigned int channel, bool bad)
{
  size_t start = queued;
  size_t size = channel == 1 ? 76 : 68;
  uint8_t *p;

  append(channel, size, 0, 0);
  p = queue + start + 12;
  memset(p, 0, size);
  p[0] = bad ? 0x10 : 0x24;
  p[1] = 3;
  p += 4;
  if (channel == 1)
    {
      p[12] = 0x88; p[13] = 0x6c;
      p[14] = 0x80; p[15] = 1;
      memcpy(p + 19, "\x00\x10\x18", 3);
      p[23] = 1;
      p[25] = 2;
      p[31] = 26;
    }
  else
    {
      memset(p, 0x5a, 64);
    }
}

static void test_data_event_transport(void)
{
  struct bcmf_sdpcm_rx_ops_s ops = {
    .event = receive_event, .data = receive_data, .context = &session };
  uint8_t frame[1518];

  seed();
  assert(bcmf_sdpcm_set_receive(&session, &ops) == 0);
  append_body(1, false);
  append_body(2, false);
  assert(bcmf_sdpcm_poll(&session) == 0 && delivered_events == 1);
  assert(bcmf_sdpcm_poll(&session) == 0 && delivered_data == 1);
  assert(bcmf_sdpcm_poll(&session) == -EAGAIN && !session.failed);
  assert(session.rx_frames == 2 && session.rx_body_errors == 0);

  append_body(1, true);
  append_body(1, false);
  assert(bcmf_sdpcm_poll(&session) == -EPROTO && !session.failed);
  assert(bcmf_sdpcm_poll(&session) == 0 && delivered_events == 2);
  assert(session.rx_body_errors == 1);
  callback_error = -ENOMEM;
  append_body(2, false);
  assert(bcmf_sdpcm_poll(&session) == -ENOMEM && !session.failed);
  assert(session.rx_body_errors == 2);
  assert(bcmf_sdpcm_set_receive(&session, NULL) == 0);

  seed();
  memset(frame, 0x5a, sizeof(frame));
  session.flow = 8;
  assert(bcmf_sdpcm_send_data(&session, frame, 64, 3) == -EAGAIN);
  assert(written == 0 && session.tx_frames == 0);
  session.flow = 0;
  assert(bcmf_sdpcm_send_data(&session, frame, sizeof(frame), 3) == 0);
  assert(session.tx_data_frames == 1 && session.tx_sequence == 1);
  assert(u16(sent) == 1536 && block_writes == 1);
  assert(bcmf_sdpcm_send_data(&session, frame, 64, 3) == -EAGAIN);
  seed();
  write_error = 1;
  assert(bcmf_sdpcm_send_data(&session, frame, 64, 3) == -EIO);
  assert(session.failed && session.tx_frames == 0 && aborts == 1);
  seed();
  assert(bcmf_sdpcm_send_data(&session, frame, 1519, 3) == -EINVAL);
  assert(bcmf_sdpcm_send_data(&session, frame, 64, 8) == -EINVAL);
  assert(written == 0);
}

int main(void)
{
  test_success();
  test_failures();
  test_setvar();
  test_raw_ioctl();
  test_data_event_transport();
  puts("SDPCM FIFO framing, credits and CDC query tests passed");
  return 0;
}
