/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_bt_platform.h"

struct model_s
{
  uint32_t aux;
  unsigned int aux_reads, aux_writes, barriers;
  int aux_read_fail_at, aux_write_mode;
  bool aux_down;
  uint32_t parent_hz, bad_parent_hz;
  unsigned int parent_reads, parent_bad_at;
  bool radio;
  unsigned int radio_reads, radio_writes;
  int radio_get_fail_at, radio_set_mode;
  bool radio_down, radio_stuck_off;
  unsigned int delay_calls, delay_us;
};

static struct model_s model;

static int gate_read(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && value != NULL &&
         offset == BCM2835_AUX_GATE_REGISTER);
  model.aux_reads++;
  if ((int)model.aux_reads == model.aux_read_fail_at)
    return -EIO;
  *value = model.aux;
  return 0;
}

static int gate_write(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &model && offset == BCM2835_AUX_GATE_REGISTER);
  model.aux_writes++;
  if (model.aux_down)
    return -EIO;
  if (model.aux_write_mode == 1)
    {
      model.aux_write_mode = 0;
      return -EIO;
    }
  model.aux = value;
  if (model.aux_write_mode == 2)
    {
      model.aux_write_mode = 0;
      return -EIO;
    }
  return 0;
}

static void barrier(void *context)
{
  assert(context == &model);
  model.barriers++;
}

static int parent_hz(void *context, uint32_t *value)
{
  assert(context == &model && value != NULL);
  model.parent_reads++;
  *value = model.parent_reads == model.parent_bad_at ?
    model.bad_parent_hz : model.parent_hz;
  return 0;
}

static int radio_get(void *context, bool *enabled)
{
  assert(context == &model && enabled != NULL);
  model.radio_reads++;
  if ((int)model.radio_reads == model.radio_get_fail_at)
    return -EIO;
  *enabled = model.radio;
  return 0;
}

static int radio_set(void *context, bool enabled)
{
  assert(context == &model);
  model.radio_writes++;
  if (model.radio_down)
    return -EIO;
  if (model.radio_set_mode == 1)
    {
      model.radio_set_mode = 0;
      return -EIO;
    }
  model.radio = enabled;
  if (enabled && model.radio_stuck_off)
    model.radio = false;
  if (model.radio_set_mode == 2)
    {
      model.radio_set_mode = 0;
      return -EIO;
    }
  return 0;
}

static void delay_us(void *context, uint32_t microseconds)
{
  assert(context == &model && microseconds == 120000u);
  model.delay_calls++;
  model.delay_us = microseconds;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 120000u);
  model.delay_calls++;
  model.delay_us = microseconds;
}

int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *cprman,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info)
{
  (void)cprman;
  (void)clock_id;
  (void)info;
  assert(0);
  return -ENOSYS;
}

int bcm2835_firmware_gpio_get_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool *enabled)
{
  (void)gpio;
  (void)line;
  (void)enabled;
  assert(0);
  return -ENOSYS;
}

int bcm2835_firmware_gpio_set_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool enabled)
{
  (void)gpio;
  (void)line;
  (void)enabled;
  assert(0);
  return -ENOSYS;
}

static const struct raspi4b_bt_provider_ops_s ops =
{
  gate_read, gate_write, barrier, parent_hz, radio_get, radio_set,
  delay_us, &model
};

static const struct raspi4b_bt_resources_s resources =
{
  .aux_base = 0xfe215000,
  .aux_size = 8
};

static void reset(void)
{
  memset(&model, 0, sizeof(model));
  model.aux = 0xa0000006u;
  model.aux_read_fail_at = -1;
  model.parent_hz = model.bad_parent_hz = 48000000;
  model.parent_bad_at = -1;
  model.radio_get_fail_at = -1;
}

static void initialized(struct raspi4b_bt_provider_s *p,
                        struct raspi4b_bt_platform_s *platform)
{
  memset(p, 0, sizeof(*p));
  memset(platform, 0, sizeof(*platform));
  struct raspi4b_bt_provider_config_s config =
  {
    .aux_base = 0xfe215000,
    .aux_size = 8,
    .parent_hz = 48000000,
    .ops = ops
  };
  assert(!raspi4b_bt_provider_initialize(p, &config));
  assert(!raspi4b_bt_provider_platform(p, platform));
}

static void released(struct raspi4b_bt_provider_s *p)
{
  assert(p->held == false && p->powered == false && !p->radio_uncertain &&
         p->gates.identity == NULL && !p->uart_gate.active);
  assert(model.radio == false && model.aux == 0xa0000006u);
  assert(model.barriers == model.aux_reads + model.aux_writes);
}

static void normal(void)
{
  struct raspi4b_bt_provider_s p;
  struct raspi4b_bt_platform_s platform;
  uint32_t hz = 0;
  reset(); initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(hz == 48000000u && p.held && p.uart_gate.enabled &&
         model.aux == 0xa0000007u && model.parent_reads == 2 &&
         model.radio_writes == 0);
  assert(!platform.power_on(platform.context));
  assert(model.radio && model.delay_calls == 1 &&
         model.delay_us == 120000u && model.parent_reads == 4);
  assert(!platform.power_off(platform.context));
  assert(!model.radio && p.held);
  assert(!platform.release(platform.context));
  released(&p);

  /* A clean release leaves the provider reusable. */
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(!platform.power_on(platform.context));
  assert(!platform.release(platform.context));
  released(&p);

  reset(); model.radio = true; initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(!model.radio && model.radio_writes == 1 &&
         model.aux == 0xa0000007u);
  assert(!platform.release(platform.context));
  released(&p);
}

static void parent_and_gate_faults(void)
{
  struct raspi4b_bt_provider_s p;
  struct raspi4b_bt_platform_s platform;
  uint32_t hz;

  reset(); model.parent_bad_at = 1; model.bad_parent_hz = 47619048;
  initialized(&p, &platform);
  assert(platform.acquire(platform.context, &resources, &hz) == -EAGAIN);
  assert(!p.held && model.aux_reads == 0 && model.radio_reads == 0);
  assert(!platform.release(platform.context));

  reset(); model.parent_bad_at = 2; model.bad_parent_hz = 47619048;
  initialized(&p, &platform);
  assert(platform.acquire(platform.context, &resources, &hz) == -EAGAIN);
  assert(p.held && model.aux == 0xa0000007u && !model.radio);
  assert(!platform.release(platform.context)); released(&p);

  reset(); model.aux_read_fail_at = 1; initialized(&p, &platform);
  assert(platform.acquire(platform.context, &resources, &hz) == -EIO);
  assert(!p.held && model.aux == 0xa0000006u);
  assert(!platform.release(platform.context));

  for (int mode = 1; mode <= 2; mode++)
    {
      reset(); model.aux_write_mode = mode; initialized(&p, &platform);
      assert(platform.acquire(platform.context, &resources, &hz) == -EIO);
      assert(p.held && p.gates.fault);
      assert(!platform.release(platform.context)); released(&p);
    }

  reset(); model.aux_down = true; initialized(&p, &platform);
  assert(platform.acquire(platform.context, &resources, &hz) == -EIO);
  model.aux = 0xa0000007u; /* Write may have taken effect despite its error. */
  assert(platform.release(platform.context) == -EIO && p.held);
  model.aux_down = false;
  assert(!platform.release(platform.context)); released(&p);

  reset(); initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(!bcm2835_aux_gate_disable(&p.uart_gate));
  assert(platform.power_on(platform.context) == -EUCLEAN);
  assert(model.radio_writes == 0 && !model.radio);
  assert(!platform.release(platform.context)); released(&p);
}

static void radio_and_power_faults(void)
{
  struct raspi4b_bt_provider_s p;
  struct raspi4b_bt_platform_s platform;
  uint32_t hz;

  reset(); model.radio_get_fail_at = 1; initialized(&p, &platform);
  assert(platform.acquire(platform.context, &resources, &hz) == -EIO);
  assert(p.held && !model.radio && p.gates.leases == NULL);
  assert(!platform.release(platform.context)); released(&p);

  reset(); model.radio = true; model.radio_set_mode = 1;
  initialized(&p, &platform);
  assert(platform.acquire(platform.context, &resources, &hz) == -EIO);
  assert(p.held && model.radio && p.powered);
  assert(!platform.release(platform.context)); released(&p);

  for (int mode = 1; mode <= 2; mode++)
    {
      reset(); initialized(&p, &platform);
      assert(!platform.acquire(platform.context, &resources, &hz));
      model.radio_set_mode = mode;
      assert(platform.power_on(platform.context) == -EIO);
      assert(model.radio == (mode == 2));
      assert(!platform.release(platform.context)); released(&p);
    }

  reset(); initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  model.radio_get_fail_at = model.radio_reads + 1;
  assert(platform.power_on(platform.context) == -EIO && p.radio_uncertain &&
         model.radio);
  assert(!platform.release(platform.context)); released(&p);

  reset(); initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  model.parent_bad_at = model.parent_reads + 2;
  model.bad_parent_hz = 42000000;
  assert(platform.power_on(platform.context) == -EAGAIN);
  assert(!model.radio && !p.powered && model.delay_calls == 1);
  assert(!platform.release(platform.context)); released(&p);

  reset(); initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(!platform.power_on(platform.context));
  model.radio_down = true;
  assert(platform.power_off(platform.context) == -EIO && model.radio);
  model.radio_down = false;
  assert(!platform.power_off(platform.context));
  assert(!platform.release(platform.context)); released(&p);

  reset(); initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(!platform.power_on(platform.context));
  model.radio_down = true;
  assert(platform.release(platform.context) == -EIO);
  assert(p.held && p.powered && model.radio && p.uart_gate.active);
  model.radio_down = false;
  assert(!platform.release(platform.context)); released(&p);

  reset(); model.radio_stuck_off = true; initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(platform.power_on(platform.context) == -EIO);
  assert(!model.radio && !p.powered && model.delay_calls == 0);
  assert(!platform.release(platform.context)); released(&p);
}

static void release_drift_and_validation(void)
{
  struct raspi4b_bt_provider_s p;
  struct raspi4b_bt_platform_s platform;
  uint32_t hz;

  reset(); initialized(&p, &platform);
  assert(!platform.acquire(platform.context, &resources, &hz));
  assert(!platform.power_on(platform.context));
  assert(!platform.power_off(platform.context));
  model.aux = 0xa0000003u; /* External loss of SPI2 while UART bit stays on. */
  assert(platform.release(platform.context) == -EUCLEAN);
  assert(p.held && p.gates.fault && p.uart_gate.active);
  model.aux = 0xa0000007u; /* Owner restores the other owner's bit. */
  assert(!platform.release(platform.context)); released(&p);

  memset(&p, 0, sizeof(p));
  struct raspi4b_bt_provider_config_s config =
    {.aux_base = 0xfe215000,.aux_size = 8,.parent_hz = 48000000,.ops = ops};
  assert(raspi4b_bt_provider_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_bt_provider_initialize(&p, NULL) == -EINVAL);
  assert(raspi4b_bt_provider_initialize(&p, (void *)&p) == -EINVAL);
  for (unsigned int i = 0; i < 11; i++)
    {
      struct raspi4b_bt_provider_config_s bad = config;
      if (i == 0) bad.aux_base = 0;
      if (i == 1) bad.aux_base++;
      if (i == 2) bad.aux_size = 7;
      if (i == 3) bad.parent_hz = 0;
      if (i == 4) bad.ops.gate_read = NULL;
      if (i == 5) bad.ops.gate_write = NULL;
      if (i == 6) bad.ops.barrier = NULL;
      if (i == 7) bad.ops.parent_hz = NULL;
      if (i == 8) bad.ops.radio_get = NULL;
      if (i == 9) bad.ops.radio_set = NULL;
      if (i == 10) bad.ops.delay_us = NULL;
      assert(raspi4b_bt_provider_initialize(&p, &bad) == -EINVAL);
      assert(p.identity == NULL);
    }
  assert(raspi4b_bt_provider_platform(&p, &platform) == -EINVAL);
  assert(raspi4b_bt_provider_platform(NULL, &platform) == -EINVAL);

  struct bcm2711_cprman_s cprman = {0};
  struct bcm2835_firmware_gpio_s gpio =
    {.mailbox_base = 0xfe00b880,.mailbox_bus_address = 0xfe00b880};
  assert(raspi4b_bt_provider_initialize_board(NULL, 0xfe215000, &cprman,
                                               &gpio, 48000000) == -EINVAL);
  assert(raspi4b_bt_provider_initialize_board(&p, 0, &cprman, &gpio,
                                               48000000) == -EINVAL);
  assert(raspi4b_bt_provider_initialize_board(&p, 0xfe215000, NULL, &gpio,
                                               48000000) == -EINVAL);
  assert(raspi4b_bt_provider_initialize_board(&p, 0xfe215000, &cprman, NULL,
                                               48000000) == -EINVAL);
  assert(raspi4b_bt_provider_initialize_board(&p, 0xfe215000, &cprman, &gpio,
                                               0) == -EINVAL);
  assert(!raspi4b_bt_provider_initialize_board(&p, 0xfe215000, &cprman,
                                                &gpio, 48000000));
  assert(p.board_aux == (volatile uint32_t *)0xfe215000 &&
         p.board_cprman == &cprman && !memcmp(&p.board_gpio, &gpio,
                                              sizeof(gpio)));
  assert(!raspi4b_bt_provider_platform(&p, &platform));
  assert(platform.acquire != NULL && platform.power_on != NULL &&
         platform.power_off != NULL && platform.release != NULL);
}

int main(void)
{
  normal();
  parent_and_gate_faults();
  radio_and_power_faults();
  release_drift_and_validation();
  puts("Bluetooth platform provider passed: AUX gate0, parent checks, BT_ON and recovery.");
  return 0;
}
