#include "sinxos-conf.h"

#include "sinxos/debug.h"
#include "sinxos/fs/fs.h"

void qemu_memory_initialize(void)
{
}

void qemu_board_initialize(void)
{
}

void board_late_initialize(void)
{
#ifdef CONFIG_FS_TMPFS
  int ret = nx_mount(NULL, "/", "tmpfs", 0, NULL);
  if (ret < 0)
    {
      ferr("ERROR: Failed to mount tmpfs at /: %d\n", ret);
    }
#endif
}
