#pragma once


#include "sinxos/stdint.h"
#include "sinxos/ltd-ll.h"
#include "ltd-timer.h"

typedef enum _ltd_task_status
{
    TASK_PREPARE_INSERT,
    TASK_PREPARED,
    TASK_EXECUTING,
    TASK_PREPARE_REMOVE
}ltd_task_status;


typedef enum _ltd_task_priority
{
    TASK_PRIORITY_1,
    TASK_PRIORITY_2,
    TASK_PRIORITY_3,
    TASK_PRIORITY_4,
    TASK_PRIORITY_5,
    TASK_PRIORITY_MAX
}ltd_task_priority;


typedef struct _ltd_task_t
{
    uint32_t priority;
    uint32_t period;
    void* user_data;
    ltd_task_cb_t* cb;
}ltd_task_t;


typedef struct _ltd_task_state_t
{
    ltd_task_status status;
    ltd_timer_t* timer;
}ltd_task_state_t;


typedef void (*ltd_task_cb_t) (ltd_task_state_t* state);


ltd_task_t* ltd_task_create(uint32_t priority, uint32_t period, ltd_task_cb_t* cb, void* data);


void ltd_task_insert(ltd_task_t* task);

void ltd_task_order_by_priority_once();
