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
#include "bsp/arm64/raspi4b/src/raspi4b_i2s_audio.h"

static const struct file_operations *fops;
static void *fops_private;
static char registered[32];
static bool locked, register_fail;

bool up_interrupt_context(void) { return false; }
int nxmutex_init(mutex_t *m) { *m = 0; return 0; }
int nxmutex_destroy(mutex_t *m) { (void)m; return 0; }
int nxmutex_lock(mutex_t *m) { assert(!locked); *m = 1; locked = true; return 0; }
int nxmutex_unlock(mutex_t *m) { assert(locked); *m = 0; locked = false; return 0; }
int register_driver(const char *p, const struct file_operations *o,
                    unsigned int mode, void *priv)
{
  assert(mode == 0666 && !fops);
  if (register_fail) return -EIO;
  strcpy(registered, p); fops = o; fops_private = priv; return 0;
}
int unregister_driver(const char *p)
{ assert(fops && !strcmp(p, registered)); fops = NULL; fops_private = NULL; return 0; }

static struct bcm2835_i2s_config_s last_config;
static unsigned int init_calls, apply_calls, write_calls, read_calls;
static unsigned int restore_calls, close_calls, recover_close_calls;
static int init_fail, apply_fail, write_fail, read_fail;
static int restore_fail, close_fail, recover_close_fail;

int raspi4b_i2s_device_initialize_board(struct raspi4b_i2s_device_s *d,
                                        unsigned int source)
{
  assert(source == 1 || source == 6); init_calls++;
  if (init_fail) { init_fail--; return -EIO; }
  d->ready = true; return 0;
}
int raspi4b_i2s_device_apply(struct raspi4b_i2s_device_s *d,
                             const struct bcm2835_i2s_config_s *c)
{
  assert(d->ready); apply_calls++;
  if (apply_fail) { apply_fail--; return -EIO; }
  last_config = *c; return 0;
}
int raspi4b_i2s_device_write(struct raspi4b_i2s_device_s *d,
                             const uint32_t *w, size_t n, unsigned int t)
{
  (void)w; assert(d->ready && n && t); write_calls++;
  if (write_fail) { write_fail--; return -EIO; }
  return 0;
}
int raspi4b_i2s_device_read(struct raspi4b_i2s_device_s *d, uint32_t *w,
                            size_t n, unsigned int t)
{
  assert(d->ready && w && n && t); read_calls++;
  if (read_fail) { read_fail--; return -ETIMEDOUT; }
  for (size_t i = 0; i < n; i++) w[i] = 0x55u + (uint32_t)i;
  return 0;
}
int raspi4b_i2s_device_restore(struct raspi4b_i2s_device_s *d)
{
  assert(d->ready); restore_calls++;
  if (restore_fail) { restore_fail--; return -EIO; }
  return 0;
}
int raspi4b_i2s_device_close(struct raspi4b_i2s_device_s *d)
{
  close_calls++; if (close_fail) { close_fail--; return -EUCLEAN; }
  memset(d, 0, sizeof(*d)); return 0;
}
int raspi4b_i2s_device_recover_close(struct raspi4b_i2s_device_s *d)
{
  recover_close_calls++; if (recover_close_fail) { recover_close_fail--; return -EUCLEAN; }
  memset(d, 0, sizeof(*d)); return 0;
}

int main(void)
{
  struct raspi4b_i2s_audio_s audio;
  struct inode inode = {0}; struct file file = {0};
  struct bcm2835_i2s_dev_format_s fmt, got;
  char data[8];
  memset(&audio, 0, sizeof(audio)); memset(&file, 0, sizeof(file));
  assert(raspi4b_i2s_audio_initialize(NULL, 1) == -EINVAL);
  assert(raspi4b_i2s_audio_initialize(&audio, 7) == -EINVAL);
  assert(fops == NULL);

  register_fail = true;
  assert(raspi4b_i2s_audio_initialize(&audio, 1) == -EIO);
  assert(!audio.ready && !audio.registered && close_calls == 1);
  register_fail = false;
  assert(raspi4b_i2s_audio_initialize(&audio, 1) == 0 && audio.ready &&
         audio.registered && fops_private == &audio.stream &&
         !strcmp(registered, "/dev/i2s0"));
  assert(raspi4b_i2s_audio_initialize(&audio, 1) == -EBUSY);

  inode.i_private = &audio.stream; file.f_inode = &inode; file.f_oflags = O_RDWR;
  assert(fops->open(&file) == 0);
  assert(raspi4b_i2s_audio_close(&audio) == -EBUSY && audio.registered);
  memset(&fmt, 0, sizeof(fmt)); fmt.sample_rate_hz = 48000; fmt.timeout_us = 1000;
  fmt.data_bits = 16; fmt.direction = BCM2835_I2S_TX;
  assert(fops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT, (unsigned long)&fmt) == 0);
  assert(apply_calls == 1 && last_config.direction == BCM2835_I2S_TX);
  memset(data, 0x11, sizeof(data));
  assert(fops->write(&file, data, sizeof(data)) == 8 && write_calls == 1);
  assert(fops->close(&file) == 0 && restore_calls == 1);

  assert(fops->open(&file) == 0);
  fmt.direction = BCM2835_I2S_RX;
  assert(fops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT, (unsigned long)&fmt) == 0);
  assert(fops->read(&file, data, sizeof(data)) == 8 && read_calls == 1);
  assert(fops->ioctl(&file, BCM2835_I2SIOC_GET_FORMAT, (unsigned long)&got) == 0 &&
         got.direction == BCM2835_I2S_RX);
  assert(fops->close(&file) == 0 && restore_calls == 2);

  assert(fops->open(&file) == 0);
  apply_fail = 1;
  assert(fops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT, (unsigned long)&fmt) == -EIO);
  assert(fops->ioctl(&file, BCM2835_I2SIOC_RESTORE, 0) == 0);
  assert(recover_close_calls == 1 && init_calls == 3 && audio.device.ready);
  assert(fops->ioctl(&file, BCM2835_I2SIOC_SET_FORMAT, (unsigned long)&fmt) == 0);

  restore_fail = 1;
  assert(fops->close(&file) == -EUCLEAN);
  assert(fops->close(&file) == 0 && restore_calls == 3 &&
         recover_close_calls == 2 && init_calls == 4);
  assert(raspi4b_i2s_audio_recover_close(&audio) == 0 && !audio.ready && !fops &&
         recover_close_calls == 3);

  memset(&audio, 0, sizeof(audio));
  assert(raspi4b_i2s_audio_initialize(&audio, 6) == 0);
  close_fail = 1;
  assert(raspi4b_i2s_audio_close(&audio) == -EUCLEAN && audio.ready &&
         !audio.registered && fops == NULL);
  assert(raspi4b_i2s_audio_recover_close(&audio) == 0 && !audio.ready &&
         recover_close_calls == 4);
  puts("Raspberry Pi I2S audio wrapper tests passed.");
  return 0;
}
