/****************************************************************************
 * tests/wireless/test_station.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_station.h"

static struct bcmf_station_s station;
static struct bcmf_sdpcm_s session;
static struct bcmf_sdio_bus_s bus;
static struct sdhci_sdio_host_s host;
static struct bcmf_station_config_s config;
static const uint8_t address[6] = { 2, 0x12, 0x34, 0x56, 0x78, 0x9a };
static const uint8_t phrase[] = "fixture-only";
static uint8_t mask[16];
static unsigned int calls;
static unsigned int sets;
static unsigned int fail_set;
static unsigned int fail_command;
static unsigned int mode;
static unsigned int polls;
static unsigned int feeds;
static unsigned int downs;
static unsigned int disassocs;
static unsigned int joins;
static unsigned int events;
static unsigned int data;
static unsigned int wrong_identity;
static int marker;

static uint32_t u32(const uint8_t *p)
{
  return p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int old_event(void *context, const struct bcmf_event_s *event)
{
  assert(context == &marker && event != NULL);
  events++;
  if (session.busy)
    {
      assert(bcmf_station_leave(&station) == -EBUSY);
    }
  return 0;
}

static int old_data(void *context, const struct bcmf_bdc_view_s *view)
{
  assert(context == &marker && view != NULL);
  data++;
  return 0;
}

int bcmf_sdpcm_set_receive(struct bcmf_sdpcm_s *s,
                           const struct bcmf_sdpcm_rx_ops_s *ops)
{
  assert(s == &session && ops != NULL);
  if (s->busy) return -EBUSY;
  s->receive = *ops;
  return 0;
}

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *s, const char *name,
                    void *output, size_t capacity, size_t *length)
{
  assert(s == &session && strcmp(name, "event_msgs") == 0 && capacity == 32);
  calls++;
  if (s->failed) return -EINVAL;
  memset(output, 0, capacity);
  memcpy(output, mask, 16);
  *length = capacity;
  return 0;
}

int bcmf_cdc_setvar(struct bcmf_sdpcm_s *s, const char *name,
                    const void *input, size_t length)
{
  assert(s == &session);
  calls++;
  if (s->failed) return -EINVAL;
  if (strcmp(name, "event_msgs") == 0)
    {
      assert(length == 16);
      sets++;
      memcpy(mask, input, length);
      return sets == fail_set ? -EIO : 0;
    }
  assert(length == 4);
  if (strcmp(name, "wpa_auth") == 0)
    assert(u32(input) == (config.security == BCMF_STATION_WPA2_PSK ? 128 : 0));
  else
    {
      assert(strcmp(name, "sup_wpa") == 0);
      assert(u32(input) == (config.security == BCMF_STATION_WPA2_PSK ? 1 : 0));
    }
  return 0;
}

int bcmf_cdc_ioctl(struct bcmf_sdpcm_s *s, uint32_t command, bool set,
                   const void *input, size_t input_length,
                   void *output, size_t capacity, size_t *length)
{
  assert(s == &session);
  calls++;
  if (s->failed) return -EINVAL;
  if (command == fail_command) return -EIO;
  if (command == 20 || command == 22 || command == 134)
    {
      assert(set && input_length == 4 && output == NULL && capacity == 0);
      assert(u32(input) == (command == 20 ? 1 :
        command == 134 && config.security == BCMF_STATION_WPA2_PSK ? 4 : 0));
    }
  else if (command == 268)
    {
      const uint8_t *p = input;
      assert(set && input_length == 132 && p[0] == sizeof(phrase) - 1);
      assert(p[1] == 0 && p[2] == 1 && p[3] == 0);
      assert(memcmp(p + 4, phrase, sizeof(phrase) - 1) == 0);
      for (size_t i = 4 + sizeof(phrase) - 1; i < 132; i++)
        assert(p[i] == 0);
      memset(s->tx, 0x5a, sizeof(s->tx));
      memset(s->rx, 0x5a, sizeof(s->rx));
    }
  else if (command == 2 || command == 3 || command == 52)
    {
      assert(set && input == NULL && input_length == 0 &&
             output == NULL && capacity == 0);
      if (command == 3) downs++;
      if (command == 52) disassocs++;
      if (command == 2 && config.security == BCMF_STATION_WPA2_PSK)
        {
          for (size_t i = 0; i < sizeof(s->tx); i++) assert(s->tx[i] == 0);
          for (size_t i = 0; i < sizeof(s->rx); i++) assert(s->rx[i] == 0);
        }
    }
  else if (command == 26)
    {
      const uint8_t *p = input;
      assert(set && input_length == 48 && u32(p) == config.ssid_length);
      assert(memcmp(p + 4, config.ssid, config.ssid_length) == 0);
      assert(memcmp(p + 36, config.bssid, 6) == 0 && u32(p + 44) == 0);
      joins++;
    }
  else if (command == 23)
    {
      assert(!set && capacity == 32 && input_length == 0);
      memset(output, 0, capacity);
      memcpy(output, address, 6);
      if (wrong_identity == 1) ((uint8_t *)output)[0] = 3;
      if (wrong_identity == 2) ((uint8_t *)output)[5]++;
      *length = 32;
    }
  else
    {
      uint8_t *p = output;
      assert(command == 25 && !set && capacity == 64 && input_length == 0);
      memset(output, 0, capacity);
      p[0] = config.ssid_length;
      memcpy(p + 4, config.ssid, config.ssid_length);
      if (wrong_identity == 3) p[4]++;
      *length = wrong_identity == 4 ? 35 : 36;
      if (mode == 6)
        {
          struct bcmf_event_s event = { .code = 16 };
          assert(s->receive.event(s->receive.context, &event) == 0);
        }
    }
  return 0;
}

int bcmf_sdpcm_poll(struct bcmf_sdpcm_s *s)
{
  struct bcmf_event_s event = { .version = 2, .code = 16, .flags = 1 };
  struct bcmf_bdc_view_s view = { 0 };
  int ret;

  assert(s == &session && joins == 1);
  polls++;
  if (mode == 1 || (mode == 2 && polls > 1)) return -EAGAIN;
  if (mode == 5)
    {
      s->failed = true;
      return -ETIMEDOUT;
    }
  if (polls == 1)
    {
      assert(s->receive.data(s->receive.context, &view) == 0 && data == 0);
    }
  if (mode == 3) event.code = 0, event.status = 3;
  else if (mode == 7 && polls == 1) event.bsscfg = 1, event.flags = 0;
  else if (polls > (mode == 7 ? 2u : 1u))
    event.code = 46, event.status = mode == 4 ? 7 : 6;
  s->busy = true;
  ret = s->receive.event(s->receive.context, &event);
  s->busy = false;
  return ret;
}

static int feed(void *context)
{
  assert(context == &marker);
  feeds++;
  return 0;
}

static void delay(void *context, unsigned int us)
{
  assert(context == &marker && us == 10000);
}

static void seed(bool wpa2)
{
  memset(&station, 0, sizeof(station));
  memset(&session, 0, sizeof(session));
  memset(&bus, 0, sizeof(bus));
  memset(&host, 0, sizeof(host));
  memset(&config, 0, sizeof(config));
  memcpy(config.ssid, "lab\0ssid", 8);
  config.ssid_length = 8;
  memcpy(config.bssid, address, 6);
  config.security = wpa2 ? BCMF_STATION_WPA2_PSK : BCMF_STATION_OPEN;
  config.passphrase = wpa2 ? phrase : NULL;
  config.passphrase_length = wpa2 ? sizeof(phrase) - 1 : 0;
  session.bus = &bus;
  session.ops.keepalive = feed;
  session.ops.context = &marker;
  session.receive.event = old_event;
  session.receive.data = old_data;
  session.receive.context = &marker;
  bus.host = &host;
  bus.active = true;
  host.ops.delay_us = delay;
  host.ops.context = &marker;
  memset(mask, 0x5a, sizeof(mask));
  calls = sets = fail_set = fail_command = mode = polls = feeds = 0;
  downs = disassocs = joins = events = data = wrong_identity = 0;
}

static void cleanup_ok(void)
{
  assert(!station.active && !station.connected);
  assert(station.mask_restored && mask[0] == 0x5a && mask[5] == 0x5a);
  assert(session.receive.event == old_event && session.receive.context == &marker);
}

static void test_success(void)
{
  struct bcmf_bdc_view_s view = { 0 };
  struct bcmf_event_s event = { .code = 16 };

  for (unsigned int wpa2 = 0; wpa2 < 2; wpa2++)
    {
      seed(wpa2 != 0);
      assert(bcmf_station_join(&station, &session, &config) == 0);
      assert(station.connected && station.active && station.stage == 6);
      assert(station.linked && station.secured == (wpa2 != 0));
      assert(polls == (wpa2 ? 2u : 1u));
      assert(memcmp(station.bssid, address, 6) == 0);
      assert(session.receive.data(session.receive.context, &view) == 0 && data == 1);
      assert(bcmf_station_join(&station, &session, &config) == -EINVAL);
      event.bsscfg = 1;
      assert(session.receive.event(session.receive.context, &event) == 0);
      assert(station.connected);
      event.bsscfg = 0;
      assert(session.receive.event(session.receive.context, &event) == 0);
      assert(!station.connected && !station.linked);
      assert(session.receive.data(session.receive.context, &view) == 0 && data == 1);
      assert(bcmf_station_leave(&station) == 0);
      assert(downs == 1 && disassocs == 1 && station.radio_stopped);
      cleanup_ok();
    }
  seed(true);
  mode = 7;
  assert(bcmf_station_join(&station, &session, &config) == 0);
  assert(polls == 3 && bcmf_station_leave(&station) == 0);
  cleanup_ok();
}

static void test_failures(void)
{
  for (unsigned int scenario = 0; scenario < 6; scenario++)
    {
      int expected = scenario == 4 ? -EUCLEAN :
        scenario == 3 ? -EACCES :
        scenario == 2 || scenario == 5 ? -ENETDOWN : -ETIMEDOUT;
      seed(true);
      mode = scenario + 1;
      assert(bcmf_station_join(&station, &session, &config) == expected);
      assert(!station.active && !station.connected);
      assert(session.receive.event == old_event);
      if (scenario != 4) cleanup_ok();
    }
  for (unsigned int identity = 1; identity < 5; identity++)
    {
      seed(true);
      wrong_identity = identity;
      assert(bcmf_station_join(&station, &session, &config) == -EPROTO);
      cleanup_ok();
    }
  for (unsigned int command = 0; command < 4; command++)
    {
      static const uint32_t failures[] = { 20, 268, 2, 26 };
      seed(true);
      fail_command = failures[command];
      assert(bcmf_station_join(&station, &session, &config) == -EIO);
      cleanup_ok();
      assert(downs == (command >= 2 ? 1u : 0u));
    }
  seed(true);
  fail_set = 1;
  assert(bcmf_station_join(&station, &session, &config) == -EIO);
  cleanup_ok();
  seed(true);
  mode = 1;
  fail_set = 2;
  assert(bcmf_station_join(&station, &session, &config) == -EUCLEAN);
  assert(!station.active && session.receive.event == old_event);
  seed(true);
  mode = 1;
  fail_command = 3;
  assert(bcmf_station_join(&station, &session, &config) == -EUCLEAN);
  assert(!station.radio_stopped);
  cleanup_ok();
}

static void test_validation(void)
{
  for (unsigned int invalid = 0; invalid < 8; invalid++)
    {
      seed(true);
      if (invalid == 0) config.ssid_length = 0;
      if (invalid == 1) config.ssid_length = 33;
      if (invalid == 2) config.bssid[0] = 3;
      if (invalid == 3) config.passphrase_length = 7;
      if (invalid == 4) config.passphrase_length = 64;
      if (invalid == 5) config.passphrase = NULL;
      if (invalid == 6) config.security = (enum bcmf_station_security_e)9;
      if (invalid == 7) config.security = BCMF_STATION_OPEN;
      assert(bcmf_station_join(&station, &session, &config) == -EINVAL);
      assert(calls == 0 && !station.active && session.receive.event == old_event);
    }
  seed(false);
  session.busy = true;
  assert(bcmf_station_join(&station, &session, &config) == -EBUSY);
  assert(calls == 0 && session.receive.event == old_event);
  for (unsigned int invalid = 0; invalid < 4; invalid++)
    {
      seed(false);
      if (invalid == 0) bus.active = false;
      if (invalid == 1) bus.host = NULL;
      if (invalid == 2) host.ops.delay_us = NULL;
      if (invalid == 3) session.ops.keepalive = NULL;
      assert(bcmf_station_join(&station, &session, &config) == -EINVAL);
      assert(calls == 0 && session.receive.event == old_event);
    }
}

int main(void)
{
  test_success();
  test_failures();
  test_validation();
  puts("Station identity, WPA2 completion, link loss and recovery tests passed");
  return 0;
}
