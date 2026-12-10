
#include "sinxos-task.h"
#include "sinxos-task-private.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"

#include "sinxos/stdio.h"


sinxos_ll_t* sinxos_task_list_init()
{
    sinxos_ll_t* ll = (sinxos_ll_t*)malloc(sizeof(sinxos_ll_t));
    sinxos_ll_init(ll, sizeof(sinxos_task_t));
    
    sinxos_task_t* head = sinxos_ll_ins_head(ll);
    head->priority = -1;
    
    return ll;
}

void sinxos_task_list_free(sinxos_ll_t* ll)
{
    free(ll);
}


sinxos_task_t* sinxos_task_create(uint32_t priority, uint32_t period, sinxos_task_cb_t* cb, void* data)
{
    sinxos_task_t* task = (sinxos_task_t*)malloc(sizeof(sinxos_task_t));
    task->priority = priority;
    task->period = period;
    task->cb = cb;
    task->user_data = data;
    return task;
}

void sinxos_task_insert(sinxos_task_t* task)
{
    sinxos_task_t* new_task = NULL;
    new_task = sinxos_ll_ins_tail(GLOBAL_TASK_LIST);

    if (new_task == NULL)
    {
        return;
    }

    new_task->priority = task->priority;
    new_task->period = task->period;
    new_task->user_data = task->user_data;
    new_task->cb = task->cb;
}

void sinxos_task_order_by_priority_once()
{
    sinxos_task_t* head = sinxos_ll_get_head(GLOBAL_TASK_LIST);
    
    sinxos_task_t *ptr, *min, *prev;
    while (head) {
        min = head;
        prev = NULL;
        ptr = sinxos_ll_get_next(GLOBAL_TASK_LIST, head);
        while (ptr) {
            if (ptr->priority <= min->priority) {
                min = ptr;
            }
            prev = ptr;
            ptr = sinxos_ll_get_next(GLOBAL_TASK_LIST, ptr);
        }
        if (min != head) {
            // 交换数据
            int temp = head->priority;
            head->priority = min->priority;
            min->priority = temp;
        }
        head = sinxos_ll_get_next(GLOBAL_TASK_LIST, head);
    }
    
    sinxos_task_t* task = NULL;
    SINXOS_LL_READ_BACK(GLOBAL_TASK_LIST, task) {
        if (task->priority != -1)
        {
            printf("%d\n", task->priority);
        }
    }
}