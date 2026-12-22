/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "sinxos/arch/irq.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "drivers/media/bcm2711_rpivid_dev.h"

static const struct file_operations *g_fops;
static void *g_private;
static char g_path[32];
static int g_probe_error;

bool up_interrupt_context(void) { return false; }
int nxmutex_init(mutex_t *mutex) { *mutex = 0; return 0; }
int nxmutex_destroy(mutex_t *mutex) { (void)mutex; return 0; }
int nxmutex_lock(mutex_t *mutex) { *mutex = 1; return 0; }
int nxmutex_unlock(mutex_t *mutex) { *mutex = 0; return 0; }

int register_driver(const char *path, const struct file_operations *fops,
                    mode_t mode, void *priv)
{
  assert(mode == 0444 && priv != NULL);
  strcpy(g_path, path);
  g_fops = fops;
  g_private = priv;
  return 0;
}

int unregister_driver(const char *path)
{
  assert(strcmp(path, g_path) == 0 && g_fops != NULL);
  g_fops = NULL;
  g_private = NULL;
  return 0;
}

static int fake_probe(void *context, struct bcm2711_rpivid_dev_result_s *result)
{
  assert(context == &g_probe_error);
  if (g_probe_error < 0) return g_probe_error;
  result->identity.version = UINT32_C(0x12345678);
  result->identity.ictrl = 3;
  result->identity.active1_status = true;
  result->clock_enabled_before = true;
  result->clock_enabled_after = true;
  return 0;
}

int main(void)
{
  static const struct bcm2711_rpivid_dev_ops_s ops = { .probe = fake_probe };
  struct bcm2711_rpivid_dev_s dev;
  struct inode inode;
  struct file file;
  char output[128];

  memset(&dev, 0, sizeof(dev));
  memset(&inode, 0, sizeof(inode));
  memset(&file, 0, sizeof(file));
  assert(bcm2711_rpivid_dev_register(&dev, "/dev/rpivid0", &ops,
                                     &g_probe_error) == 0);
  inode.i_private = g_private;
  file.f_inode = &inode;
  file.f_oflags = O_WRONLY;
  assert(g_fops->open(&file) == -EACCES);
  file.f_oflags = O_RDONLY;
  assert(g_fops->open(&file) == 0);
  assert(g_fops->read(&file, output, sizeof(output)) ==
         (ssize_t)sizeof(struct bcm2711_rpivid_dev_result_s));
  struct bcm2711_rpivid_dev_result_s *result =
    (struct bcm2711_rpivid_dev_result_s *)output;
  assert(result->identity.version == UINT32_C(0x12345678) &&
         result->identity.ictrl == 3 && result->identity.active1_status &&
         result->clock_enabled_before && result->clock_enabled_after);
  assert(g_fops->read(&file, output, sizeof(output)) == 0);
  assert(bcm2711_rpivid_dev_unregister(&dev) == -EBUSY);
  assert(g_fops->close(&file) == 0);
  g_probe_error = -EIO;
  assert(g_fops->open(&file) == 0);
  assert(g_fops->read(&file, output, sizeof(output)) == -EIO);
  assert(g_fops->close(&file) == 0);
  assert(bcm2711_rpivid_dev_unregister(&dev) == 0);
  return 0;
}
