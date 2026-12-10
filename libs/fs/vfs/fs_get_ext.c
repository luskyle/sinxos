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