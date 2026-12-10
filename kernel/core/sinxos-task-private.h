#pragma once

#include "sinxos/sinxos-ll.h"

sinxos_ll_t* sinxos_task_list_init();

void sinxos_task_list_free(sinxos_ll_t* ll);