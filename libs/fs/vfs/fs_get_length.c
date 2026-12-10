#include "sinxos-conf.h"

#include "sinxos/sys/types.h"
#include "sinxos/sys/stat.h"
#include "sinxos/stdbool.h"
#include "sinxos/fcntl.h"
#include "kernel/sched/sched.h"
#include "sinxos/sched-private.h"
#include "sinxos/errno.h"
#include "sinxos/assert.h"
#include "sinxos/arch/stdarg.h"

#include "sinxos/libs/cancelpt.h"
#include "sinxos/fs/fs.h"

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