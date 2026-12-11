#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/sys/stat.h"

#include "raspi4b_console.h"

void qemu_memory_initialize(void)
{
}

void qemu_board_initialize(void)
{
}

void board_late_initialize(void)
{
  int ret;

#ifdef CONFIG_FS_TMPFS
  ret = nx_mount(NULL, "/", "tmpfs", 0, NULL);
  if (ret < 0)
    {
      raspi4b_console_error("mount /", ret);
      return;
    }

  if (mkdir("/dev", 0777) < 0)
    {
      raspi4b_console_error("create /dev", -errno);
      return;
    }
#endif

  ret = raspi4b_console_register();
  if (ret < 0)
    {
      raspi4b_console_error("register /dev/console", ret);
    }
}
