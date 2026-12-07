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


const char * file_get_ext(const char * fn)
{
    size_t i;

    for(i = strlen(fn); i > 0; i--) {
        if(fn[i] == '.') {
            return &fn[i + 1];
        }
        else if(fn[i] == '/' || fn[i] == '\\') {
            return ""; /*No extension if a '\' or '/' found*/
        }
    }

    return ""; /*Empty string if no '.' in the file name.*/
}