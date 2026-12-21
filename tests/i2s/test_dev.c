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
#include "drivers/i2s/bcm2835_i2s_dev.h"

static const struct file_operations *registered_ops;
static void *registered_device;
static char registered_path[64];
static unsigned int registered_mode;
static bool lock_held, fail_lock, fail_unlock, interrupt;

bool up_interrupt_context(void) { return interrupt; }
int nxmutex_init(mutex_t *mutex) { *mutex = 0; return 0; }
int nxmutex_destroy(mutex_t *mutex) { (void)mutex; return 0; }
int nxmutex_lock(mutex_t *mutex)
{
  assert(!lock_held);
  if (fail_lock) return -EIO;
  *mutex = 1; lock_held = true; return 0;
}
int nxmutex_unlock(mutex_t *mutex)
{
  assert(lock_held);
  if (fail_unlock) return -EIO;
  *mutex = 0; lock_held = false; return 0;
}
int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  assert(strlen(path) < sizeof(registered_path));
  strcpy(registered_path, path);
  registered_ops = ops; registered_device = priv; registered_mode = mode;
  return 0;
}
int unregister_driver(const char *path)
{
  assert(registered_ops != NULL && strcmp(path, registered_path) == 0);
  registered_ops = NULL; registered_device = NULL; return 0;
}

struct model_s
{
  struct bcm2835_i2s_config_s config;
  uint32_t tx[128], rx[128];
  unsigned int tx_count, rx_count, writes, reads, restores, recovers;
  int configure_fail, write_fail, read_fail, restore_fail, recover_fail;
  int read_calls, write_calls;
  bool configured, fault;
};
static struct model_s model;

static int configure(void *context, const struct bcm2835_i2s_config_s *config)
{
  assert(context == &model);
  if (model.configure_fail)
    {
      model.configure_fail--;
      return -EIO;
    }
  if (model.configured) return -EBUSY;
  model.config = *config; model.configured = true; return 0;
}
static int write_words(void *context, const uint32_t *words, size_t count,
                       unsigned int timeout)
{
  assert(context == &model && model.config.direction == BCM2835_I2S_TX);
  assert(timeout >= 1 && timeout <= 1000000);
  model.write_calls++;
  if (model.write_fail && --model.write_fail == 0)
    {
      model.fault = true; return -EIO;
    }
  for (size_t i = 0; i < count; i++) model.tx[model.tx_count++] = words[i];
  model.writes += count; return 0;
}
static int read_words(void *context, uint32_t *words, size_t count,
                      unsigned int timeout)
{
  assert(context == &model && model.config.direction == BCM2835_I2S_RX);
  assert(timeout >= 1 && timeout <= 1000000);
  model.read_calls++;
  if (model.read_fail && --model.read_fail == 0)
    {
      model.fault = true; return -ETIMEDOUT;
    }
  for (size_t i = 0; i < count; i++) words[i] = model.rx[model.rx_count++];
  model.reads += count; return 0;
}
static int restore(void *context)
{
  assert(context == &model); model.restores++;
  if (model.restore_fail)
    {
      model.restore_fail--; model.fault = true; return -EIO;
    }
  model.configured = false; model.fault = false; return 0;
}
static int recover(void *context)
{
  assert(context == &model); model.recovers++;
  if (model.recover_fail) { model.recover_fail--; return -EIO; }
  model.configured = false; model.fault = false; return 0;
}
static struct bcm2835_i2s_dev_ops_s ops =
  {configure, write_words, read_words, restore, recover, &model};

static void reset(void)
{
  memset(&model, 0, sizeof(model));
  for (unsigned int i = 0; i < 128; i++) model.rx[i] = 0x10000000u + i;
}

static void valid_format(struct bcm2835_i2s_dev_format_s *format,
                         uint32_t rate, uint8_t bits,
                         enum bcm2835_i2s_direction_e direction)
{
  memset(format, 0, sizeof(*format));
  format->sample_rate_hz = rate;
  format->timeout_us = 1000;
  format->data_bits = bits;
  format->direction = direction;
}

int main(void)
{
  struct bcm2835_i2s_dev_s dev;
  struct inode inode = {0};
  struct file file = {0}, second = {0};
  struct bcm2835_i2s_dev_format_s format, got;
  struct bcm2835_i2s_dev_status_s status;
  char tx[80], rx[80];
  memset(&dev, 0, sizeof(dev)); memset(tx, 0, sizeof(tx));
  memset(rx, 0xaa, sizeof(rx)); reset();
  inode.i_private = &dev; file.f_inode = &inode; second.f_inode = &inode;

  assert(bcm2835_i2s_dev_register(NULL, "/dev/i2s0", &ops) == -EINVAL);
  assert(bcm2835_i2s_dev_register(&dev, NULL, &ops) == -EINVAL);
  assert(bcm2835_i2s_dev_register(&dev, "/dev/i2s0", NULL) == -EINVAL);
  assert(bcm2835_i2s_dev_register(&dev, "dev/i2s0", &ops) == -EINVAL);
  assert(bcm2835_i2s_dev_register(&dev, "/dev/i2s0", &ops) == 0);
  assert(registered_ops && registered_device == &dev &&
         registered_mode == 0666 && !strcmp(registered_path, "/dev/i2s0"));
  assert(bcm2835_i2s_dev_register(&dev, "/dev/i2s0", &ops) == -EBUSY);

  file.f_oflags = O_RDWR;
  assert(registered_ops->open(&file) == 0 && dev.opens == 1);
  assert(bcm2835_i2s_dev_unregister(&dev) == -EBUSY);
  second.f_oflags = O_RDWR;
  assert(registered_ops->open(&second) == -EBUSY && dev.opens == 1);
  file.f_oflags = O_WRONLY | O_TRUNC;
  assert(registered_ops->open(&file) == -EINVAL);
  file.f_oflags = O_RDWR;
  interrupt = true;
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_STATUS,
                               (unsigned long)&status) == -EPERM);
  interrupt = false;
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_STATUS,
                               (unsigned long)&status) == 0 &&
         status.opens == 1 && !status.configured && !status.fault);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_GET_FORMAT,
                               (unsigned long)&got) == -EAGAIN);

  valid_format(&format, 48000, 16, BCM2835_I2S_TX);
  format.reserved[0] = 1;
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == -EINVAL);
  valid_format(&format, 48001, 20, BCM2835_I2S_TX);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == -EINVAL);
  valid_format(&format, 48000, 16, BCM2835_I2S_TX);
  format.timeout_us = 0;
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == -EINVAL);
  valid_format(&format, 48000, 16, BCM2835_I2S_TX);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&dev) == -EINVAL);
  model.configure_fail = 1;
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == -EIO && dev.fault);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_RESTORE, 0) == 0 &&
         !dev.fault && model.recovers == 1);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == 0 &&
         dev.configured && model.config.sample_rate_hz == 48000);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_GET_FORMAT,
                               (unsigned long)&got) == 0 &&
         !memcmp(&got, &format, sizeof(got)));

  for (unsigned int i = 0; i < 20; i++)
    {
      uint32_t word = 0x20000000u + i;
      memcpy(tx + i * 4, &word, 4);
    }
  assert(registered_ops->write(&file, tx, 80) == 80);
  assert(model.writes == 20 && model.tx[19] == 0x20000013u &&
         model.write_calls == 2 && file.f_pos == 80);
  assert(registered_ops->write(&file, tx, 0) == 0);
  file.f_oflags = O_RDONLY;
  assert(registered_ops->write(&file, tx, 0) == -EBADF);
  file.f_oflags = O_RDWR;
  assert(registered_ops->write(&file, tx, 3) == -EINVAL);
  assert(registered_ops->write(&file, tx, BCM2835_I2S_DEV_MAX_XFER + 4) ==
         -EINVAL);
  assert(registered_ops->write(&file, (char *)&dev, 4) == -EINVAL);
  assert(registered_ops->read(&file, rx, 4) == -EINVAL);
  assert(registered_ops->seek(&file, 0, SEEK_SET) == -ESPIPE);

  valid_format(&format, 44100, 24, BCM2835_I2S_RX);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == 0);
  assert(file.f_pos == 0);
  assert(model.restores == 1 && model.config.direction == BCM2835_I2S_RX);
  assert(registered_ops->read(&file, rx, 80) == 80);
  assert(model.reads == 20 && model.read_calls == 2);
  for (unsigned int i = 0; i < 20; i++)
    {
      uint32_t word; memcpy(&word, rx + i * 4, 4);
      assert(word == 0x10000000u + i);
    }
  file.f_oflags = O_WRONLY;
  assert(registered_ops->read(&file, rx, 0) == -EBADF);
  file.f_oflags = O_RDWR;
  assert(registered_ops->write(&file, tx, 4) == -EINVAL);

  model.read_fail = 2;
  memset(rx, 0x5a, 80);
  assert(registered_ops->read(&file, rx, 80) == -ETIMEDOUT);
  for (unsigned int i = 0; i < 80; i++) assert(rx[i] == 0);
  assert(dev.fault && model.reads == 36);
  assert(registered_ops->write(&file, tx, 4) == -EUCLEAN);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_STATUS,
                               (unsigned long)&status) == 0 && status.fault);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_RESTORE, 0) == 0 &&
         !dev.fault && model.recovers == 2);

  valid_format(&format, 96000, 32, BCM2835_I2S_TX);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == 0);
  model.write_fail = 1;
  unsigned int writes = model.writes;
  assert(registered_ops->write(&file, tx, 8) == -EIO);
  assert(dev.fault && model.writes == writes);
  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_RESTORE, 0) == 0);

  assert(registered_ops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT,
                               (unsigned long)&format) == 0);
  model.restore_fail = 1;
  assert(registered_ops->close(&file) == -EUCLEAN && dev.opens == 1 &&
         dev.fault);
  assert(registered_ops->close(&file) == 0 && dev.opens == 0 &&
         !dev.configured && !dev.fault && dev.format.sample_rate_hz == 0);
  assert(bcm2835_i2s_dev_unregister(&dev) == 0 && !dev.identity &&
         registered_ops == NULL && !lock_held);
  assert(bcm2835_i2s_dev_unregister(&dev) == -ENODEV);

  puts("BCM2835 I2S character device tests passed.");
  return 0;
}
