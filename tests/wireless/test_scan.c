/****************************************************************************
 * tests/wireless/test_scan.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_scan.h"

static struct bcmf_sdpcm_s session;
static struct bcmf_sdio_bus_s bus;
static struct sdhci_sdio_host_s host;
static uint8_t scratch[8192];
static uint8_t mask[16];
static unsigned int sets;
static unsigned int fail_set;
static unsigned int fail_command;
static unsigned int no_event;
static unsigned int late_event;
static unsigned int bad_results;
static unsigned int event_error;
static unsigned int poison;
static unsigned int ups;
static unsigned int downs;
static unsigned int scans;
static unsigned int results;
static unsigned int delivered;
static unsigned int feeds;
static unsigned int fail_feed;
static unsigned int delays;
static int marker;

static uint32_t u32(const uint8_t *p)
{
  return p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void p32(uint8_t *p, uint32_t value)
{
  p[0] = value; p[1] = value >> 8; p[2] = value >> 16; p[3] = value >> 24;
}

static void scan_vector(uint8_t *p)
{
  uint8_t *bss = p + 12;

  memset(p, 0, 145);
  p32(p, 145);
  p32(p + 4, 109);
  p32(p + 8, 1);
  p32(bss, 109);
  p32(bss + 4, 133);
  memcpy(bss + 8, "\x02\x12\x34\x56\x78\x9a", 6);
  bss[16] = 0x31; bss[17] = 4;
  bss[18] = 4;
  memcpy(bss + 19, "test", 4);
  bss[72] = 6; bss[73] = 0x10;
  bss[78] = 0xd6; bss[79] = 0xff;
  bss[88] = 6;
  bss[116] = 128;
  p32(bss + 120, 5);
  memcpy(bss + 128, "abcde", 5);
}

static int old_event(void *context, const struct bcmf_event_s *event)
{
  assert(context == &marker && event->code == 26);
  delivered++;
  return 0;
}

int bcmf_sdpcm_set_receive(struct bcmf_sdpcm_s *s,
                           const struct bcmf_sdpcm_rx_ops_s *ops)
{
  assert(s == &session && ops != NULL);
  s->receive = *ops;
  return 0;
}

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *s, const char *name,
                    void *output, size_t capacity, size_t *length)
{
  assert(s == &session && strcmp(name, "event_msgs") == 0 && capacity == 32);
  if (s->failed) return -EINVAL;
  memset(output, 0, capacity);
  memcpy(output, mask, sizeof(mask));
  *length = capacity;
  return 0;
}

int bcmf_cdc_setvar(struct bcmf_sdpcm_s *s, const char *name,
                    const void *input, size_t length)
{
  assert(s == &session && strcmp(name, "event_msgs") == 0 && length == 16);
  if (s->failed) return -EINVAL;
  sets++;
  memcpy(mask, input, length);
  return sets == fail_set ? -EIO : 0;
}

int bcmf_cdc_ioctl(struct bcmf_sdpcm_s *s, uint32_t command, bool set,
                   const void *input, size_t input_length,
                   void *output, size_t capacity, size_t *length)
{
  assert(s == &session);
  if (s->failed) return -EINVAL;
  if (command == fail_command) return -EIO;
  if (command == 2 || command == 3)
    {
      assert(set && input == NULL && input_length == 0 &&
             output == NULL && capacity == 0);
      if (command == 2) ups++;
      else
        {
          downs++;
          if (late_event)
            {
              struct bcmf_event_s event = { .version = 2, .code = 26,
                                            .status = 4 };
              assert(s->receive.event(s->receive.context, &event) == 0);
            }
        }
    }
  else if (command == 50)
    {
      const uint8_t *p = input;
      assert(set && input_length == 68 && ups == 1);
      assert(p[43] == 1 && u32(p + 44) == 0);
      assert(u32(p + 60) == 2 && p[64] == 6 && p[66] == 36);
      scans++;
    }
  else
    {
      assert(command == 51 && !set && capacity == 8192 &&
             input_length == 4 && u32(input) == 8192);
      results++;
      memset(output, 0, capacity);
      scan_vector(output);
      if (bad_results) ((uint8_t *)output)[30] = 33;
      *length = capacity;
    }
  return 0;
}

int bcmf_sdpcm_poll(struct bcmf_sdpcm_s *s)
{
  struct bcmf_event_s event = { .version = 2, .code = 26 };
  assert(s == &session && scans == 1 && ups == 1);
  if (poison)
    {
      s->failed = true;
      return -ETIMEDOUT;
    }
  if (no_event) return -EAGAIN;
  event.status = event_error;
  return s->receive.event(s->receive.context, &event);
}

static int feed(void *context)
{
  assert(context == &marker);
  return ++feeds == fail_feed ? -EIO : 0;
}

static void delay(void *context, unsigned int usec)
{
  assert(context == &marker && usec == 10000);
  delays++;
}

static void seed(void)
{
  memset(&session, 0, sizeof(session));
  memset(&bus, 0, sizeof(bus));
  memset(&host, 0, sizeof(host));
  memset(mask, 0x5a, sizeof(mask));
  session.bus = &bus;
  session.ops.keepalive = feed;
  session.ops.context = &marker;
  session.receive.event = old_event;
  session.receive.context = &marker;
  bus.host = &host;
  bus.active = true;
  host.ops.delay_us = delay;
  host.ops.context = &marker;
  ups = downs = scans = results = sets = fail_set = fail_command = 0;
  no_event = late_event = bad_results = event_error = poison = delivered = 0;
  feeds = fail_feed = delays = 0;
}

static void test_wire(void)
{
  uint16_t channels[] = { 6, 36 };
  uint8_t params[192];
  uint8_t before[192];
  uint8_t vector[512];
  struct bcmf_scan_bss_s records[2];
  struct bcmf_scan_bss_s previous[2];
  size_t length;
  size_t count;

  memset(params, 0xa5, sizeof(params));
  assert(bcmf_scan_build_passive(channels, 2, params, sizeof(params),
                                &length) == 0);
  assert(length == 68 && params[42] == 2 && params[43] == 1);
  assert(u32(params + 44) == 0 && u32(params + 52) == 60);
  assert(params[36] == 255 && params[41] == 255);
  assert(params[64] == 6 && params[65] == 0x10);
  assert(params[66] == 36 && params[67] == 0xd0);
  memcpy(before, params, sizeof(params));
  channels[1] = 6;
  assert(bcmf_scan_build_passive(channels, 2, params, 192, &length) == -EINVAL);
  assert(length == 0 && memcmp(params, before, sizeof(params)) == 0);
  channels[1] = 36;
  assert(bcmf_scan_build_passive(channels, 2, params, 67, &length) == -EMSGSIZE);

  scan_vector(vector);
  assert(bcmf_scan_decode(vector, 145, records, 2, &count) == 0 && count == 1);
  assert(records[0].ssid_length == 4 && records[0].rssi == -42);
  assert(records[0].capability == 0x431 && records[0].channel == 6);
  assert(memcmp(records[0].ssid, "test", 4) == 0);
  assert(bcmf_scan_decode(vector, 145, NULL, 0, &count) == 0 && count == 1);

  memset(records, 0xa5, sizeof(records));
  memcpy(previous, records, sizeof(records));
  for (unsigned int fault = 0; fault < 9; fault++)
    {
      scan_vector(vector);
      if (fault == 0) p32(vector, 146);
      if (fault == 1) p32(vector + 4, 108);
      if (fault == 2) p32(vector + 8, UINT32_MAX);
      if (fault == 3) p32(vector + 12 + 4, 134);
      if (fault == 4) vector[30] = 33;
      if (fault == 5) vector[128] = 127;
      if (fault == 6) p32(vector + 132, UINT32_MAX);
      if (fault == 7) vector[100] = 0, vector[84] = 0;
      assert(bcmf_scan_decode(vector, fault == 8 ? 144 : 145,
                              records, 2, &count) == -EPROTO);
      assert(count == 0 && memcmp(records, previous, sizeof(records)) == 0);
    }
  scan_vector(vector);
  assert(bcmf_scan_decode(vector, 145, records, 0, &count) == -EMSGSIZE);
  /* Corrupt a second record: no first record is published either. */
  scan_vector(vector);
  memcpy(vector + 145, vector + 12, 133);
  p32(vector, 278); p32(vector + 8, 2);
  vector[145 + 18] = 33;
  assert(bcmf_scan_decode(vector, 278, records, 2, &count) == -EPROTO);
  assert(memcmp(records, previous, sizeof(records)) == 0);
}

static void test_runner(void)
{
  uint16_t channels[] = { 6, 36 };
  struct bcmf_scan_bss_s records[8];
  struct bcmf_scan_result_s result;

  seed();
  assert(bcmf_scan_passive(&session, channels, 2, scratch, sizeof(scratch),
                          records, 8, &result) == 0);
  assert(result.complete && result.stage == 5 && result.count == 1);
  assert(result.radio_started && result.radio_stopped && result.mask_restored);
  assert(result.event_received && result.polls == 1 && delivered == 1);
  assert(ups == 1 && downs == 1 && scans == 1 && results == 1 && sets == 2);
  assert(session.receive.event == old_event && session.receive.context == &marker);
  assert(mask[2] == 0x5a && mask[3] == 0x5a);
  assert(!result.event_late);

  seed();
  no_event = late_event = 1;
  assert(bcmf_scan_passive(&session, channels, 2, scratch, sizeof(scratch),
                          records, 8, &result) == -ETIMEDOUT);
  assert(result.event_received && result.event_late && result.event_status == 4);
  assert(!result.complete && result.radio_stopped && result.mask_restored);

  seed();
  late_event = 1;
  assert(bcmf_scan_passive(&session, channels, 2, scratch, sizeof(scratch),
                          records, 8, &result) == 0);
  assert(result.complete && !result.event_late && result.event_status == 0);

  for (unsigned int fault = 0; fault < 8; fault++)
    {
      int expected = -EIO;
      seed();
      if (fault == 0) fail_command = 2;
      if (fault == 1) fail_command = 50;
      if (fault == 2) event_error = 4;
      if (fault == 3) bad_results = 1, expected = -EPROTO;
      if (fault == 4) fail_set = 1;
      if (fault == 5) fail_set = 2, expected = -EUCLEAN;
      if (fault == 6) no_event = 1, expected = -ETIMEDOUT;
      if (fault == 7) poison = 1, expected = -EUCLEAN;
      assert(bcmf_scan_passive(&session, channels, 2, scratch, sizeof(scratch),
                              records, 8, &result) == expected);
      assert(!result.complete && session.receive.event == old_event);
      if (fault == 6) assert(result.polls == 1500 && feeds == 1500);
      if (fault != 4 && fault != 7) assert(result.radio_stopped);
      if (fault < 5 || fault == 6) assert(result.mask_restored);
    }
  seed();
  no_event = 1; fail_feed = 1;
  assert(bcmf_scan_passive(&session, channels, 2, scratch, sizeof(scratch),
                          records, 8, &result) == -EIO);
  assert(result.radio_stopped && result.mask_restored);
}

int main(void)
{
  test_wire();
  test_runner();
  puts("Passive scan wire, result bounds and cleanup tests passed");
  return 0;
}
