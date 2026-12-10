#include "sinxos-conf.h"
#include "sinxos/libs/lib/lib.h"


void operator delete(FAR void *ptr) throw()
{
  lib_free(ptr);
}
