#include "ltdos-conf.h"

#include "ltdos/sys/types.h"
#include "ltdos/sys/stat.h"
#include "ltdos/stdbool.h"
#include "ltdos/fcntl.h"
#include "kernel/sched/sched.h"
#include "ltdos/sched-private.h"
#include "ltdos/errno.h"
#include "ltdos/assert.h"
#include "ltdos/arch/stdarg.h"

#include "ltdos/libs/cancelpt.h"
#include "ltdos/fs/fs.h"

#include "../inode/inode.h"
#include "../driver/driver.h"
#include "../notify/notify.h"

int file_get_length(FAR struct file *filep, int *length)
{
    int res = -1;
    struct stat buf;
    res = file_fstat(filep, &buf);
    length = &buf.st_size;

    return res;
}