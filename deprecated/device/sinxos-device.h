#pragma once

#include "kernel/core/ltd-timer.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"

typedef struct _ltd_device_t
{
    char* vendor;
    char* vpid;
    char* name;
    char* type;
    char* sn;
    char* description;

    ltd_timer_t* timer;
}ltd_device_t;



ltd_device_t* ltd_device_create();