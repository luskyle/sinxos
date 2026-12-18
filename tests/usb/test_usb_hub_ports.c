/****************************************************************************
 * tests/usb/test_usb_hub_ports.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/usb/usb_hub.h"

struct model_s
{
  uint64_t now;
  uint64_t reset_at;
  uint64_t reset_done;
  uint64_t last_bounce;
  uint16_t status;
  uint16_t change;
  unsigned int scenario;
  unsigned int calls;
  unsigned int time_calls;
  unsigned int fail_at;
  unsigned int fail_mode;
  unsigned int speed;
  unsigned int reset_count;
  unsigned int power_count;
  unsigned int change_clears;
  unsigned int delays;
  bool resetting;
  bool completed;
};

static struct model_s model;

static int now_ms(void *context, uint64_t *now)
{
  struct model_s *m = context;
  m->time_calls++;
  if (m->scenario == 12u && m->time_calls == 5u) { return -EIO; }
  *now = m->scenario == 13u && m->now >= 10u ? 1u : m->now;
  return 0;
}

static void delay_ms(void *context, unsigned int delay)
{
  struct model_s *m = context;
  assert(delay == 10u || delay == 50u);
  m->delays++;
  if (m->scenario != 14u) { m->now += delay; }
}

static void update(struct model_s *m)
{
  if (m->scenario == 21u && !m->reset_count && m->now > m->last_bounce + 30u &&
      m->now < 95u)
    {
      m->change |= 1u;
      m->last_bounce = m->now;
    }
  if (m->resetting && m->now >= m->reset_done && m->scenario != 10u)
    {
      m->resetting = false;
      m->completed = true;
      m->status &= ~(USB_HUB_PORT_RESET | 0x600u);
      if (m->scenario != 17u) { m->status |= USB_HUB_PORT_ENABLE; }
      m->status |= m->scenario == 19u ? 0x600u :
                   m->speed == 2u ? 0x200u : m->speed == 3u ? 0x400u : 0;
      m->change |= 16u;
      if (m->scenario == 15u) { m->change |= 1u; }
      if (m->scenario == 16u) { m->status |= USB_HUB_PORT_OVERCURRENT; }
    }
  if (m->completed && m->scenario == 22u && (m->change & 16u) == 0)
    {
      m->change |= 1u;
    }
  if (m->completed && m->scenario == 23u && (m->change & 16u) == 0)
    {
      m->status ^= 0x200u;
    }
}

static int transfer(void *context, uint8_t type, uint8_t request,
                      uint16_t value, uint16_t port, void *buffer,
                      size_t length, size_t *done)
{
  struct model_s *m = context;
  bool fail;
  assert(port == 2u);
  m->calls++;
  fail = m->fail_at != 0 && m->calls == m->fail_at;
  if (fail && m->fail_mode == 0u) { return -EIO; }
  if (m->scenario != 14u) { m->now += m->scenario == 20u ? 200u : 1u; }
  update(m);
  if (request == 0u)
    {
      uint8_t *bytes = buffer;
      assert(type == 0xa3u && value == 0 && length == 4u && buffer);
      bytes[0] = m->status; bytes[1] = m->status >> 8;
      bytes[2] = m->change; bytes[3] = m->change >> 8;
      *done = 4u;
    }
  else
    {
      assert(type == 0x23u && (request == 1u || request == 3u));
      assert(buffer == NULL && length == 0);
      if (value == 8u)
        {
          m->power_count++;
          if (request == 3u) { m->status |= USB_HUB_PORT_POWER; }
          else { m->status &= ~(USB_HUB_PORT_POWER | USB_HUB_PORT_ENABLE); }
        }
      else if (value == 4u)
        {
          assert(request == 3u); /* Never CLEAR(PORT_RESET). */
          assert(m->now >= m->last_bounce + 100u);
          assert((m->status & 0x101u) == 0x101u);
          assert((m->change & 16u) == 0); /* Stale reset was acknowledged. */
          m->reset_count++;
          m->reset_at = m->now;
          if (m->scenario != 11u && m->scenario != 26u)
            {
              m->status |= USB_HUB_PORT_RESET;
              m->status &= ~USB_HUB_PORT_ENABLE;
              m->resetting = true;
              m->reset_done = m->now + 12u;
            }
        }
      else if (value == 1u)
        {
          assert(request == 1u);
          m->status &= ~USB_HUB_PORT_ENABLE;
        }
      else
        {
          assert(request == 1u && (value == 16u || value == 17u || value == 20u));
          m->change_clears++;
          if (!((m->scenario == 18u && m->completed && value == 20u) ||
                (m->scenario == 25u && value == 20u)))
            {
              m->change &= ~(1u << (value - 16u));
            }
        }
      *done = 0;
    }
  if (fail)
    {
      if (m->fail_mode == 1u) { return -EIO; } /* Write may already have applied. */
      if (m->fail_mode == 2u) { return 1; }
      *done = length == 0 ? 1u : 3u;
    }
  return 0;
}

static struct usb_hub_s hub =
{
  .control = { .transfer = transfer, .context = &model },
  .ports = 4u,
  .characteristics = 0x00e0u,
};
static const struct usb_hub_timing_s timing =
{
  .time_ms = now_ms, .delay_ms = delay_ms, .context = &model,
  .timeout_ms = 1000u,
};

static void reset(unsigned int scenario)
{
  memset(&model, 0, sizeof(model));
  model.scenario = scenario;
  model.status = USB_HUB_PORT_CONNECTION | USB_HUB_PORT_POWER;
  model.change = 1u | 2u | 16u; /* Prior connection/enable/reset events. */
  model.speed = scenario == 1u ? 2u : scenario == 2u ? 3u : 1u;
  if (scenario == 3u) { model.status &= ~USB_HUB_PORT_CONNECTION; }
  if (scenario == 4u) { model.status &= ~USB_HUB_PORT_POWER; }
  if (scenario == 5u) { model.status |= USB_HUB_PORT_OVERCURRENT; }
  if (scenario == 6u) { model.change |= 8u; }
  if (scenario == 7u) { model.status |= USB_HUB_PORT_SUSPEND; }
  if (scenario == 8u) { model.change |= 4u; }
  if (scenario == 9u) { model.status |= USB_HUB_PORT_RESET; }
  if (scenario == 24u) { model.now = UINT64_MAX - 100u; }
  if (scenario == 25u || scenario == 26u) { model.status |= USB_HUB_PORT_ENABLE; }
}

static int sequence(struct usb_hub_port_result_s *result)
{
  int ret = usb_hub_port_power(&hub, 2u, true);
  if (ret == 0) { ret = usb_hub_port_reset(&hub, 2u, &timing, result); }
  if (ret == 0) { ret = usb_hub_port_disable(&hub, 2u); }
  if (ret == 0) { ret = usb_hub_port_power(&hub, 2u, false); }
  return ret;
}

int main(void)
{
  struct usb_hub_port_result_s found;
  struct usb_hub_port_result_s saved;
  struct usb_hub_timing_s bad;
  unsigned int calls;
  unsigned int injections = 0;
  static const int expected[27] =
    { 0, 0, 0, -ENODEV, -EIO, -EIO, -EIO, -EBUSY, -EBUSY, -EBUSY,
      -ETIMEDOUT, -ETIMEDOUT, -EIO, -EIO, -ETIMEDOUT, -ENODEV,
      -EIO, -EIO, -EIO, -EPROTO, -ETIMEDOUT, 0, -EIO, -EIO, -EOVERFLOW,
      -EIO, -ETIMEDOUT };

  for (unsigned int scenario = 0; scenario < 27u; scenario++)
    {
      reset(scenario);
      memset(&found, 0xa5, sizeof(found));
      saved = found;
      int ret = usb_hub_port_reset(&hub, 2u, &timing, &found);
      assert(ret == expected[scenario]);
      assert(model.calls <= 520u && model.power_count == 0u);
      if (ret == 0)
        {
          assert(found.speed == model.speed && model.reset_count == 1u);
          assert((found.state.status & 0x113u) == 0x103u);
          assert((found.state.change & 17u) == 0);
          assert(model.now >= model.reset_done + 10u);
        }
      else
        {
          assert(memcmp(&found, &saved, sizeof(found)) == 0);
        }
    }
  reset(0);
  bad = timing; bad.timeout_ms = 199u;
  assert(usb_hub_port_reset(&hub, 2u, &bad, &found) == -EINVAL);
  bad = timing; bad.time_ms = NULL;
  assert(usb_hub_port_reset(&hub, 2u, &bad, &found) == -EINVAL);
  assert(usb_hub_port_reset(&hub, 0u, &timing, &found) == -EINVAL);
  assert(usb_hub_port_reset(&hub, 5u, &timing, &found) == -EINVAL);
  assert(usb_hub_port_reset(&hub, 2u, &timing, NULL) == -EINVAL);
  assert(model.calls == 0);
  assert(sequence(&found) == 0);
  calls = model.calls;
  assert(model.reset_count == 1u && model.power_count == 2u);
  assert((model.status & 0x102u) == 0);
  for (unsigned int mode = 0; mode < 4u; mode++)
    {
      for (unsigned int step = 1; step <= calls; step++)
        {
          reset(0);
          model.fail_at = step; model.fail_mode = mode;
          memset(&found, 0xa5, sizeof(found));
          int ret = sequence(&found);
          assert(ret == (mode <= 2u ? -EIO : -EPROTO));
          assert(model.calls == step);
          assert(model.reset_count <= 1u); /* No failed transaction retry. */
          injections++;
        }
    }
  printf("USB hub port tests passed: 27 timing/status scenarios, "
         "%u before/after-write, positive-return and length faults.\n", injections);
  return 0;
}
