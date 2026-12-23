/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "drivers/media/bcm2711_hdmi_cec_dev.h"

static bool g_lock_held;
static bool g_fail_lock;
static bool g_fail_unlock;
static bool g_interrupt;
static const struct file_operations *g_ops;
static void *g_private;
static char g_path[64];
static unsigned int g_mode;

bool up_interrupt_context(void) { return g_interrupt; }
int nxmutex_init(mutex_t *mutex) { *mutex = 0; return 0; }
int nxmutex_destroy(mutex_t *mutex) { (void)mutex; return 0; }
int nxmutex_lock(mutex_t *mutex)
{
  assert(!g_lock_held);
  if (g_fail_lock) { return -EIO; }
  *mutex = 1; g_lock_held = true; return 0;
}
int nxmutex_unlock(mutex_t *mutex)
{
  assert(g_lock_held);
  if (g_fail_unlock) { return -EIO; }
  *mutex = 0; g_lock_held = false; return 0;
}
int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  strcpy(g_path, path); g_ops = ops; g_mode = mode; g_private = priv;
  return 0;
}
int unregister_driver(const char *path)
{
  assert(g_ops != NULL && strcmp(path, g_path) == 0);
  g_ops = NULL; g_private = NULL; return 0;
}

struct model_s
{
  uint8_t rx[BCM2711_HDMI_CEC_MAX_MESSAGE];
  size_t rx_length;
  uint8_t tx[BCM2711_HDMI_CEC_MAX_MESSAGE];
  uint8_t address;
  unsigned int address_calls;
  unsigned int starts;
  unsigned int stops;
  unsigned int recovers;
  int start_result;
  int address_result;
  int tx_result;
  int rx_result;
  bool has_rx;
  bool fault;
};
static struct model_s model;

static int model_start(void *context, uint8_t address)
{
  assert(context == &model); model.starts++; model.address = address;
  return model.start_result;
}
static int model_set_address(void *context, uint8_t address)
{
  assert(context == &model); model.address_calls++; model.address = address;
  return model.address_result;
}
static int model_transmit(void *context, const uint8_t *message,
                          size_t length, unsigned int attempts)
{
  assert(context == &model); assert(attempts == 3u);
  memcpy(model.tx, message, length); return model.tx_result;
}
static int model_receive(void *context, uint8_t *message, size_t *length)
{
  assert(context == &model);
  if (model.rx_result != 0) { return model.rx_result; }
  if (!model.has_rx) { return -ENOENT; }
  memcpy(message, model.rx, model.rx_length); *length = model.rx_length;
  model.has_rx = false; return 0;
}
static int model_stop(void *context) { assert(context == &model); model.stops++; return 0; }
static int model_recover(void *context) { assert(context == &model); model.recovers++; return 0; }
static bool model_faulted(void *context) { assert(context == &model); return model.fault; }

static struct bcm2711_hdmi_cec_dev_ops_s ops(void)
{
  return (struct bcm2711_hdmi_cec_dev_ops_s){
    model_start, model_set_address, model_transmit, model_receive,
    model_stop, model_recover, model_faulted, &model
  };
}

static void reset(void)
{
  memset(&model, 0, sizeof(model)); g_lock_held = false; g_fail_lock = false;
  g_fail_unlock = false; g_interrupt = false; g_ops = NULL; g_private = NULL;
  memset(g_path, 0, sizeof(g_path)); g_mode = 0; model.start_result = 0;
  model.address_result = 0; model.tx_result = 0; model.rx_result = 0;
}

int main(void)
{
  struct bcm2711_hdmi_cec_dev_s dev;
  struct bcm2711_hdmi_cec_dev_ops_s op = ops();
  struct bcm2711_hdmi_cec_dev_status_s status;
  struct file file;
  uint8_t frame[2] = { 0x40u, 0x82u };
  uint8_t rx[2] = { 0x04u, 0x36u };
  uint8_t address = 4u;

  reset(); memset(&dev, 0, sizeof(dev)); memset(&file, 0, sizeof(file));
  assert(bcm2711_hdmi_cec_dev_register(NULL, "/dev/cec", &op) == -EINVAL);
  assert(bcm2711_hdmi_cec_dev_register(&dev, "dev/cec", &op) == -EINVAL);
  assert(bcm2711_hdmi_cec_dev_register(&dev, "/dev/cec", &op) == 0);
  assert(g_mode == 0666 && g_ops != NULL && g_private == &dev);
  file.f_inode = &(struct inode){ &dev };
  file.f_oflags = O_RDWR;
  assert(g_ops->open(&file) == 0);
  assert(g_ops->open(&file) == -EBUSY);
  assert(g_ops->seek(&file, 0, SEEK_SET) == -ESPIPE);
  status.opened = 0xffu;
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_STATUS,
                      (unsigned long)&status) == 0);
  assert(status.opened == 1u && status.started == 0u);
  assert(g_ops->write(&file, (char *)frame, 2u) == -EBUSY);
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_GET_ADDRESS,
                      (unsigned long)&address) == -ENOENT);
  address = 15u;
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_START,
                      (unsigned long)&address) == -EINVAL);
  address = 4u;
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_SET_ADDRESS,
                      (unsigned long)&address) == 0);
  assert(dev.logical_address == 4u && model.address_calls == 0u);
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_START,
                      (unsigned long)&address) == 0);
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_START,
                      (unsigned long)&address) == -EBUSY);
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_GET_ADDRESS,
                      (unsigned long)&address) == 0 && address == 4u);
  file.f_oflags = O_RDONLY;
  assert(g_ops->write(&file, (char *)frame, 2u) == -EBADF);
  file.f_oflags = O_WRONLY;
  assert(g_ops->read(&file, (char *)rx, 2u) == -EBADF);
  file.f_oflags = O_RDWR;
  assert(g_ops->write(&file, (char *)frame, 2u) == 2);
  assert(model.tx[0] == 0x40u && model.tx[1] == 0x82u);
  assert(g_ops->write(&file, (char *)frame, 0u) == -EINVAL);
  assert(g_ops->write(&file, (char *)frame, 17u) == -EINVAL);
  assert(g_ops->read(&file, (char *)rx, 2u) == -ENOENT);
  model.rx[0] = 0x04u; model.rx[1] = 0x36u;
  model.rx_length = 2u; model.has_rx = true;
  assert(g_ops->read(&file, (char *)rx, 2u) == 2);
  assert(rx[0] == 0x04u && rx[1] == 0x36u);
  assert(g_ops->read(&file, (char *)rx, 2u) == -ENOENT);
  model.fault = true; model.tx_result = -EIO;
  assert(g_ops->write(&file, (char *)frame, 2u) == -EIO);
  assert(g_ops->write(&file, (char *)frame, 2u) == -EUCLEAN);
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_STATUS,
                      (unsigned long)&status) == -EUCLEAN);
  assert(dev.fault);
  assert(g_ops->close(&file) == -EUCLEAN && dev.opens == 1u);
  model.fault = false; model.tx_result = 0;
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_RECOVER, 1u) == 0);
  assert(!dev.fault && model.recovers == 1u);
  assert(g_ops->ioctl(&file, BCM2711_HDMI_CEC_IOC_START,
                      (unsigned long)&address) == 0);
  assert(g_ops->close(&file) == 0 && dev.opens == 0u);
  assert(model.stops == 1u);
  assert(bcm2711_hdmi_cec_dev_unregister(&dev) == 0 && g_ops == NULL && !g_lock_held);
  puts("BCM2711 HDMI CEC character device tests passed.");
  return 0;
}
