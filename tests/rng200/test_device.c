/****************************************************************************
 * tests/rng200/test_device.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "drivers/random/bcm_rng200.h"

static const struct file_operations *ops;
static void *registered;
static unsigned int calls;
static unsigned int fail_at;

int register_driver(const char *path, const struct file_operations *fops,
                    unsigned int mode, void *priv)
{
  assert(strcmp(path, "/dev/hwrng0") == 0 && mode == 0444);
  ops = fops;
  registered = priv;
  return 0;
}

int bcm_rng200_read_word(uintptr_t base, uint32_t *value)
{
  assert(base == 0xfe104000u);
  calls++;
  if (calls == fail_at)
    {
      return -EIO;
    }

  *value = calls;
  return 0;
}

int main(void)
{
  struct bcm_rng200_dev_s dev = { .base = 0xfe104000u };
  struct inode inode = { .i_private = &dev };
  struct file file = { .f_oflags = O_RDONLY, .f_inode = &inode };
  char data[160];
  uint32_t word;

  assert(bcm_rng200_register(NULL, &dev) == -EINVAL);
  assert(bcm_rng200_register("/dev/hwrng0", NULL) == -EINVAL);
  assert(bcm_rng200_register("/dev/hwrng0", &dev) == 0);
  assert(registered == &dev && ops != NULL);
  assert(ops->open(&file) == 0);
  file.f_oflags = O_WRONLY;
  assert(ops->open(&file) == -EACCES);
  file.f_oflags = O_RDONLY | O_NONBLOCK;
  assert(ops->open(&file) == -ENOTSUP);
  assert(ops->read(&file, data, 1) == -ENOTSUP && calls == 0);
  file.f_oflags = O_RDONLY;
  assert(ops->read(&file, data, 0) == 0 && calls == 0);
  assert(ops->read(&file, data, 5) == 5 && calls == 2);
  memcpy(&word, data, sizeof(word));
  assert(word == 1);
  assert(ops->read(&file, data, sizeof(data)) == 128 && calls == 34);
  fail_at = calls + 1;
  assert(ops->read(&file, data, 8) == -EIO);
  fail_at = calls + 2;
  assert(ops->read(&file, data, 8) == 4);
  puts("RNG200 device interface tests passed.");
  return 0;
}
