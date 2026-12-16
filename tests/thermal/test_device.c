/****************************************************************************
 * tests/thermal/test_device.c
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
#include "drivers/thermal/bcm2711_thermal.h"

static const struct file_operations *ops;
static void *registered;
static int validate_error;
static int read_error;
static int read_value;
static unsigned int read_calls;

int register_driver(const char *path, const struct file_operations *fops,
                    unsigned int mode, void *priv)
{
  assert(strcmp(path, "/dev/thermal0") == 0 && mode == 0444);
  ops = fops;
  registered = priv;
  return 0;
}

int bcm2711_thermal_validate(const struct bcm2711_thermal_s *sensor)
{
  assert(sensor != NULL);
  return validate_error;
}

int bcm2711_thermal_read_millidegrees(
  const struct bcm2711_thermal_s *sensor, int *millidegrees)
{
  assert(sensor != NULL);
  read_calls++;
  if (read_error < 0)
    {
      return read_error;
    }

  *millidegrees = read_value;
  return 0;
}

int main(void)
{
  struct bcm2711_thermal_dev_s dev =
  {
    .sensor =
    {
      .base = 0xfd5d2000u,
      .size = 0xf00,
      .slope = -487,
      .offset = 410040
    }
  };
  struct inode inode = { .i_private = &dev };
  struct file file = { .f_oflags = O_RDONLY, .f_inode = &inode };
  char data[32];

  assert(bcm2711_thermal_register(NULL, &dev) == -EINVAL);
  assert(bcm2711_thermal_register("/dev/thermal0", NULL) == -EINVAL);
  validate_error = -EINVAL;
  assert(bcm2711_thermal_register("/dev/thermal0", &dev) == -EINVAL);
  validate_error = 0;
  assert(bcm2711_thermal_register("/dev/thermal0", &dev) == 0);
  assert(registered == &dev && ops != NULL);
  assert(ops->open(&file) == 0);
  file.f_oflags = O_WRONLY;
  assert(ops->open(&file) == -EACCES);
  file.f_oflags = O_RDONLY;

  read_value = 52059;
  assert(ops->read(&file, data, 0) == 0 && read_calls == 0);
  assert(ops->read(&file, data, 5) == 5 && read_calls == 1);
  assert(memcmp(data, "52059", 5) == 0);
  assert(ops->read(&file, data, sizeof(data)) == 6 && read_calls == 2);
  assert(memcmp(data, "52059\n", 6) == 0);

  read_value = -12345;
  assert(ops->read(&file, data, sizeof(data)) == 7 && read_calls == 3);
  assert(memcmp(data, "-12345\n", 7) == 0);

  read_value = INT32_MIN;
  assert(ops->read(&file, data, sizeof(data)) == 12 && read_calls == 4);
  assert(memcmp(data, "-2147483648\n", 12) == 0);

  read_error = -EIO;
  read_value = 1234;
  assert(ops->read(&file, data, sizeof(data)) == -EIO);
  read_error = 0;
  file.f_inode = NULL;
  assert(ops->read(&file, data, 1) == -EINVAL);
  file.f_inode = &inode;

  puts("BCM2711 thermal device interface tests passed.");
  return 0;
}
