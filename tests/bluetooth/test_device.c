/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_bt_device.h"

enum bus_mode_e { BUS_OK, BUS_CLEAN_FAIL, BUS_RETAIN_FAIL };

struct model_s
{
  uint32_t aux;
  uint32_t parent;
  bool radio;
  unsigned int acquire, release, writes, reads;
  bool interrupt;
};

static struct model_s model;
static enum bus_mode_e bus_mode;
static bool bus_write_fault, bus_release_fault;

static int gate_read(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && offset == BCM2835_AUX_GATE_REGISTER && value);
  *value = model.aux;
  return 0;
}

static int gate_write(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &model && offset == BCM2835_AUX_GATE_REGISTER);
  model.aux = value;
  return 0;
}

static void barrier(void *context)
{
  assert(context == &model);
}

static int parent_hz(void *context, uint32_t *value)
{
  assert(context == &model && value);
  *value = model.parent;
  return 0;
}

static int radio_get(void *context, bool *enabled)
{
  assert(context == &model && enabled);
  *enabled = model.radio;
  return 0;
}

static int radio_set(void *context, bool enabled)
{
  assert(context == &model);
  model.radio = enabled;
  return 0;
}

static void delay(void *context, uint32_t microseconds)
{
  assert(context == &model && microseconds == 120000u);
}

void up_udelay(unsigned int microseconds)
{
  (void)microseconds;
  assert(0);
}

bool up_interrupt_context(void)
{
  return model.interrupt;
}

static const struct raspi4b_bt_provider_ops_s provider_ops =
  {gate_read, gate_write, barrier, parent_hz, radio_get, radio_set, delay,
   &model};

static const struct raspi4b_bt_resources_s bus_resources =
  {.aux_base = 0xfe215000,.aux_size = 8};

int raspi4b_bt_bus_initialize(struct raspi4b_bt_bus_s *bus,
                              const struct raspi4b_bt_bus_config_s *config)
{
  assert(bus != NULL && config != NULL && bus->identity == NULL);
  bus->identity = bus;
  bus->platform = config->platform;
  uint32_t hz = 0;
  int ret = config->platform.acquire(config->platform.context,
                                     &bus_resources, &hz);
  if (ret == 0 && hz != model.parent)
    ret = -EAGAIN;
  if (ret < 0)
    {
      int cleanup = config->platform.release(config->platform.context);
      if (cleanup < 0)
        {
          bus->fault = true;
          return -EUCLEAN;
        }
      memset(bus, 0, sizeof(*bus));
      return ret;
    }
  if (bus_mode == BUS_CLEAN_FAIL)
    {
      ret = config->platform.release(config->platform.context);
      if (ret < 0)
        {
          bus->fault = true;
          return -EUCLEAN;
        }
      memset(bus, 0, sizeof(*bus));
      return -EIO;
    }
  if (bus_mode == BUS_RETAIN_FAIL)
    {
      bus->fault = true;
      return -EUCLEAN;
    }
  bus->ready = true;
  return 0;
}

int raspi4b_bt_bus_write(struct raspi4b_bt_bus_s *bus,
                         const uint8_t *bytes, size_t count,
                         unsigned int timeout_us)
{
  assert(bus != NULL && bytes != NULL && count != 0 && timeout_us != 0);
  if (model.interrupt)
    return -EPERM;
  if (!bus->ready || bus->identity == NULL)
    return -ENODEV;
  if (bus->fault)
    return -EUCLEAN;
  if (bus_write_fault)
    {
      bus->fault = true;
      return -EIO;
    }
  model.writes++;
  return 0;
}

int raspi4b_bt_bus_read(struct raspi4b_bt_bus_s *bus,
                        uint8_t *bytes, size_t count,
                        unsigned int timeout_us)
{
  assert(bus != NULL && bytes != NULL && count != 0 && timeout_us != 0);
  if (model.interrupt)
    return -EPERM;
  if (!bus->ready || bus->identity == NULL)
    return -ENODEV;
  if (bus->fault)
    return -EUCLEAN;
  model.reads++;
  return 0;
}

static int release_bus(struct raspi4b_bt_bus_s *bus)
{
  int ret = raspi4b_bt_bus_recover_close(bus);
  return ret;
}

int raspi4b_bt_bus_close(struct raspi4b_bt_bus_s *bus)
{
  if (bus == NULL || bus->identity != bus)
    return -ENODEV;
  if (bus->fault)
    return -EUCLEAN;
  return release_bus(bus);
}

int raspi4b_bt_bus_recover_close(struct raspi4b_bt_bus_s *bus)
{
  if (bus == NULL || bus->identity != bus)
    return -ENODEV;
  if (bus_release_fault)
    {
      bus->fault = true;
      return -EUCLEAN;
    }
  if (bus->platform.release(bus->platform.context) < 0)
    {
      bus->fault = true;
      return -EUCLEAN;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

const void *fdt_get(void) { return NULL; }
unsigned int fdt_get_size(void) { return 0; }
int raspi4b_bt_resources(const void *fdt, unsigned int size,
                         struct raspi4b_bt_resources_s *resources)
{
  (void)fdt; (void)size; (void)resources; assert(0); return -ENOSYS;
}
int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  (void)cprman; assert(0); return -ENOSYS;
}
int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address)
{
  (void)base; (void)bus_address; assert(0); return -ENOSYS;
}
int raspi4b_pinctrl_enable_writes(void) { assert(0); return -ENOSYS; }
int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **controller)
{
  (void)controller; assert(0); return -ENOSYS;
}
int bcm2711_pinctrl_read(struct bcm2711_pinctrl_s *controller,
                         unsigned int pin,
                         struct bcm2711_pin_state_s *state)
{
  (void)controller; (void)pin; (void)state; assert(0); return -ENOSYS;
}
int bcm2835_firmware_gpio_initialize(struct bcm2835_firmware_gpio_s *gpio,
                                     uintptr_t base, uint32_t address)
{
  (void)gpio; (void)base; (void)address; assert(0); return -ENOSYS;
}
int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *cprman,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info)
{
  (void)cprman; (void)clock_id; (void)info; assert(0); return -ENOSYS;
}
int bcm2835_firmware_gpio_get_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool *enabled)
{
  (void)gpio; (void)line; (void)enabled; assert(0); return -ENOSYS;
}
int bcm2835_firmware_gpio_set_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool enabled)
{
  (void)gpio; (void)line; (void)enabled; assert(0); return -ENOSYS;
}

static void reset(void)
{
  memset(&model, 0, sizeof(model));
  model.aux = 0xa0000006u;
  model.parent = 48000000;
  bus_mode = BUS_OK;
  bus_write_fault = bus_release_fault = false;
}

static void config(struct raspi4b_bt_device_config_s *config)
{
  memset(config, 0, sizeof(*config));
  config->fdt = (const void *)1;
  config->fdt_size = 1;
  config->mmio_base = 0xfe215040;
  config->mmio_size = 0x40;
  config->pinctrl = (struct bcm2711_pinctrl_s *)1;
  config->provider.aux_base = 0xfe215000;
  config->provider.aux_size = 8;
  config->provider.parent_hz = 48000000;
  config->provider.ops = provider_ops;
}

static void normal_and_claim(void)
{
  struct raspi4b_bt_device_s device, other;
  struct raspi4b_bt_device_config_s cfg;
  uint8_t byte = 1;
  reset(); memset(&device, 0, sizeof(device)); memset(&other, 0, sizeof(other));
  config(&cfg);
  assert(raspi4b_bt_device_initialize(NULL, &cfg) == -EINVAL);
  assert(raspi4b_bt_device_initialize(&device, NULL) == -EINVAL);
  assert(raspi4b_bt_device_initialize(&device, (void *)&device) == -EINVAL);
  assert(!raspi4b_bt_device_initialize(&device, &cfg));
  assert(device.identity == &device && device.ready && !device.fault &&
         device.provider.held && model.aux == 0xa0000007u && !model.radio);
  assert(raspi4b_bt_device_initialize(&device, &cfg) == -EBUSY);
  assert(raspi4b_bt_device_initialize(&other, &cfg) == -EBUSY);
  assert(raspi4b_bt_device_initialize_board(&other, 48000000) == -EBUSY);
  assert(!raspi4b_bt_device_write(&device, &byte, 1, 100) && model.writes == 1);
  assert(!raspi4b_bt_device_read(&device, &byte, 1, 100) && model.reads == 1);
  model.interrupt = true;
  assert(raspi4b_bt_device_write(&device, &byte, 1, 100) == -EPERM);
  assert(raspi4b_bt_device_read(&device, &byte, 1, 100) == -EPERM);
  assert(raspi4b_bt_device_close(&device) == -EPERM);
  assert(raspi4b_bt_device_recover_close(&device) == -EPERM);
  model.interrupt = false;
  assert(!raspi4b_bt_device_close(&device));
  assert(device.identity == NULL && model.aux == 0xa0000006u && !model.radio);
  assert(!raspi4b_bt_device_initialize(&other, &cfg));
  assert(!raspi4b_bt_device_close(&other));
}

static void failures_and_recovery(void)
{
  struct raspi4b_bt_device_s device;
  struct raspi4b_bt_device_config_s cfg;
  uint8_t byte = 1;

  reset(); memset(&device, 0, sizeof(device)); config(&cfg);
  bus_mode = BUS_CLEAN_FAIL;
  assert(raspi4b_bt_device_initialize(&device, &cfg) == -EIO);
  assert(device.identity == NULL && !model.radio &&
         model.aux == 0xa0000006u);
  bus_mode = BUS_OK;
  assert(!raspi4b_bt_device_initialize(&device, &cfg));
  bus_write_fault = true;
  assert(raspi4b_bt_device_write(&device, &byte, 1, 100) == -EIO &&
         device.fault);
  assert(raspi4b_bt_device_close(&device) == -EUCLEAN && device.identity);
  assert(!raspi4b_bt_device_recover_close(&device));
  assert(device.identity == NULL && model.aux == 0xa0000006u);

  reset(); memset(&device, 0, sizeof(device)); config(&cfg);
  bus_mode = BUS_RETAIN_FAIL;
  assert(raspi4b_bt_device_initialize(&device, &cfg) == -EUCLEAN);
  assert(device.identity == &device && device.fault && device.provider.held);
  assert(raspi4b_bt_device_initialize(&device, &cfg) == -EBUSY);
  bus_release_fault = true;
  assert(raspi4b_bt_device_recover_close(&device) == -EUCLEAN);
  assert(device.identity == &device);
  bus_release_fault = false;
  assert(!raspi4b_bt_device_recover_close(&device));
  assert(device.identity == NULL && model.aux == 0xa0000006u);

  reset(); memset(&device, 0, sizeof(device)); config(&cfg);
  model.parent = 47000000;
  assert(raspi4b_bt_device_initialize(&device, &cfg) == -EAGAIN);
  assert(device.identity == NULL && model.aux == 0xa0000006u);

  reset(); memset(&device, 0, sizeof(device)); config(&cfg);
  model.interrupt = true;
  assert(raspi4b_bt_device_initialize(&device, &cfg) == -EPERM);
  model.interrupt = false;
  assert(raspi4b_bt_device_initialize_board(NULL, 48000000) == -EINVAL);
  assert(raspi4b_bt_device_initialize_board(&device, 0) == -EINVAL);
  assert(raspi4b_bt_device_initialize_board(&device, 48000000) == -ENODEV);
  assert(device.identity == NULL);
}

int main(void)
{
  normal_and_claim();
  failures_and_recovery();
  puts("Bluetooth device composition passed: unique owner, retained faults and recovery.");
  return 0;
}
