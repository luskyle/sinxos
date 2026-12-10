#pragma once

#include "kernel/core/sinxos-timer.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"

typedef struct _sinxos_device_t
{
    char* vendor;
    char* vpid;
    char* name;
    char* type;
    char* sn;
    char* description;

    sinxos_timer_t* timer;
}sinxos_device_t;



sinxos_device_t* sinxos_device_create();