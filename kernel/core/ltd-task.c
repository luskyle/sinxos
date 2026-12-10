
#include "ltd-task.h"
#include "ltd-task-private.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"

#include "sinxos/stdio.h"


ltd_ll_t* ltd_task_list_init()
{
    ltd_ll_t* ll = (ltd_ll_t*)malloc(sizeof(ltd_ll_t));
    ltd_ll_init(ll, sizeof(ltd_task_t));
    
    ltd_task_t* head = ltd_ll_ins_head(ll);
    head->priority = -1;
    
    return ll;
}

void ltd_task_list_free(ltd_ll_t* ll)
{
    free(ll);
}


ltd_task_t* ltd_task_create(uint32_t priority, uint32_t period, ltd_task_cb_t* cb, void* data)
{
    ltd_task_t* task = (ltd_task_t*)malloc(sizeof(ltd_task_t));
    task->priority = priority;
    task->period = period;
    task->cb = cb;
    task->user_data = data;
    return task;
}

void ltd_task_insert(ltd_task_t* task)
{
    ltd_task_t* new_task = NULL;
    new_task = ltd_ll_ins_tail(GLOBAL_TASK_LIST);

    if (new_task == NULL)
    {
        return;
    }

    new_task->priority = task->priority;
    new_task->period = task->period;
    new_task->user_data = task->user_data;
    new_task->cb = task->cb;
}

void ltd_task_order_by_priority_once()
{
    ltd_task_t* head = ltd_ll_get_head(GLOBAL_TASK_LIST);
    
    ltd_task_t *ptr, *min, *prev;
    while (head) {
        min = head;
        prev = NULL;
        ptr = ltd_ll_get_next(GLOBAL_TASK_LIST, head);
        while (ptr) {
            if (ptr->priority <= min->priority) {
                min = ptr;
            }
            prev = ptr;
            ptr = ltd_ll_get_next(GLOBAL_TASK_LIST, ptr);
        }
        if (min != head) {
            // 交换数据
            int temp = head->priority;
            head->priority = min->priority;
            min->priority = temp;
        }
        head = ltd_ll_get_next(GLOBAL_TASK_LIST, head);
    }
    
    ltd_task_t* task = NULL;
    LTD_LL_READ_BACK(GLOBAL_TASK_LIST, task) {
        if (task->priority != -1)
        {
            printf("%d\n", task->priority);
        }
    }
}