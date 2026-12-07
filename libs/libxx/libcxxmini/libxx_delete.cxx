#include "ltdos-conf.h"
#include "ltdos/libs/lib/lib.h"


void operator delete(FAR void *ptr) throw()
{
  lib_free(ptr);
}
