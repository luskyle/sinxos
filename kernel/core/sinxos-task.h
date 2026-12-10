#pragma once


#include "sinxos/stdint.h"
#include "sinxos/sinxos-ll.h"
#include "sinxos-timer.h"

typedef enum _sinxos_task_status
{
    TASK_PREPARE_INSERT,
    TASK_PREPARED,
    TASK_EXECUTING,
    TASK_PREPARE_REMOVE
}sinxos_task_status;


typedef enum _sinxos_task_priority
{
    TASK_PRIORITY_1,
    TASK_PRIORITY_2,
    TASK_PRIORITY_3,
    TASK_PRIORITY_4,
    TASK_PRIORITY_5,
    TASK_PRIORITY_MAX
}sinxos_task_priority;


typedef struct _sinxos_task_t
{
    uint32_t priority;
    uint32_t period;
    void* user_data;
    sinxos_task_cb_t* cb;
}sinxos_task_t;


typedef struct _sinxos_task_state_t
{
    sinxos_task_status status;
    sinxos_timer_t* timer;
}sinxos_task_state_t;


typedef void (*sinxos_task_cb_t) (sinxos_task_state_t* state);


sinxos_task_t* sinxos_task_create(uint32_t priority, uint32_t period, sinxos_task_cb_t* cb, void* data);


void sinxos_task_insert(sinxos_task_t* task);

void sinxos_task_order_by_priority_once();
