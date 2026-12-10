/******************************************************************************
* MIT licence
*
* Copyright (c) 2021 LVGL Kft
* 
* Permission is hereby granted, free of charge, to any person obtaining a copy 
* of this software and associated documentation files (the “Software”), to deal 
* in the Software without restriction, including without limitation the rights 
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell 
* copies of the Software, and to permit persons to whom the Software is furnished
* to do so, subject to the following conditions:
* 
* The above copyright notice and this permission notice shall be included in all 
* copies or substantial portions of the Software.
* 
* THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, 
* INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR 
* PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE 
* FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR 
* OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER 
* DEALINGS IN THE SOFTWARE.
*
********************************************************************************/


#include "sinxos/gui/core/ltd-observer.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-dropdown.h"
#include "sinxos/gui/controls/ltd-roller.h"
#include "sinxos/gui/controls/ltd-arc.h"
#include "sinxos/gui/controls/ltd-slider.h"

#ifdef CONFIG_USE_OBSERVER

typedef struct {
    uint32_t flag;
    ltd_subject_value_t value;
    uint32_t inv    : 1;
} flag_and_cond_t;


static void unsubscribe_on_delete_cb(ltd_event_t * e);
static void group_notify_cb(ltd_observer_t * observer, ltd_subject_t * subject);
static ltd_observer_t * bind_to_bitfield(ltd_subject_t * subject, ltd_obj_t * obj, ltd_observer_cb_t cb, uint32_t flag, int32_t ref_value, bool inv);
static void obj_flag_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject);
static void obj_state_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject);

#ifdef CONFIG_USE_BUTTON
    static void btn_value_changed_event_cb(ltd_event_t * e);
#endif

#ifdef CONFIG_USE_LABEL
    static void label_text_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject);
#endif

    // use arc
    static void arc_value_changed_event_cb(ltd_event_t * e);
    static void arc_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject);

#ifdef CONFIG_USE_SLIDER
    static void slider_value_changed_event_cb(ltd_event_t * e);
    static void slider_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject);
#endif

#ifdef CONFIG_USE_ROLLER
    static void roller_value_changed_event_cb(ltd_event_t * e);
    static void roller_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject);
#endif

#ifdef CONFIG_USE_DROPDOWN
    static void dropdown_value_changed_event_cb(ltd_event_t * e);
    static void dropdown_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject);
#endif

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void ltd_subject_init_int(ltd_subject_t * subject, int32_t value)
{
    memset(subject, 0, sizeof(ltd_subject_t));
    subject->type = LTD_SUBJECT_TYPE_INT;
    subject->value.num = value;
    subject->prev_value.num = value;
    ltd_ll_init(&(subject->subs_ll), sizeof(ltd_observer_t));
}

void ltd_subject_set_int(ltd_subject_t * subject, int32_t value)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_INT");
        return;
    }

    subject->prev_value.num = subject->value.num;
    subject->value.num = value;
    ltd_subject_notify(subject);
}

int32_t ltd_subject_get_int(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_INT");
        return 0;
    }

    return subject->value.num;
}

int32_t ltd_subject_get_previous_int(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_INT");
        return 0;
    }

    return subject->prev_value.num;
}

void ltd_subject_init_string(ltd_subject_t * subject, char * buf, char * prev_buf, size_t size, const char * value)
{
    memset(subject, 0, sizeof(ltd_subject_t));
    strncpy(buf, value, size);
    if(prev_buf) strncpy(prev_buf, value, size);

    subject->type = LTD_SUBJECT_TYPE_STRING;
    subject->size = size;
    subject->value.pointer = buf;
    subject->prev_value.pointer = prev_buf;

    ltd_ll_init(&(subject->subs_ll), sizeof(ltd_observer_t));
}

void ltd_subject_copy_string(ltd_subject_t * subject, const char * buf)
{
    if(subject->type != LTD_SUBJECT_TYPE_STRING) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_INT");
        return;
    }

    if(subject->size < 1) return;
    if(subject->prev_value.pointer) {
        strncpy((char *)subject->prev_value.pointer, subject->value.pointer, subject->size - 1);
    }

    strncpy((char *)subject->value.pointer, buf, subject->size - 1);

    ltd_subject_notify(subject);

}

const char * ltd_subject_get_string(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_STRING) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_STRING");
        return "";
    }

    return subject->value.pointer;
}

const char * ltd_subject_get_previous_string(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_STRING) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_STRING");
        return NULL;
    }

    return subject->prev_value.pointer;
}

void ltd_subject_init_pointer(ltd_subject_t * subject, void * value)
{
    memset(subject, 0, sizeof(ltd_subject_t));
    subject->type = LTD_SUBJECT_TYPE_POINTER;
    subject->value.pointer = value;
    subject->prev_value.pointer = value;
    ltd_ll_init(&(subject->subs_ll), sizeof(ltd_observer_t));
}

void ltd_subject_set_pointer(ltd_subject_t * subject, void * ptr)
{
    if(subject->type != LTD_SUBJECT_TYPE_POINTER) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_POINTER");
        return;
    }

    subject->prev_value.pointer = subject->value.pointer;
    subject->value.pointer = ptr;
    ltd_subject_notify(subject);
}

const void * ltd_subject_get_pointer(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_POINTER) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_POINTER");
        return NULL;
    }

    return subject->value.pointer;
}

const void * ltd_subject_get_previous_pointer(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_POINTER) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_POINTER");
        return NULL;
    }

    return subject->prev_value.pointer;
}

void ltd_subject_init_color(ltd_subject_t * subject, ltd_color_t color)
{
    memset(subject, 0, sizeof(ltd_subject_t));
    subject->type = LTD_SUBJECT_TYPE_COLOR;
    subject->value.color = color;
    subject->prev_value.color = color;
    ltd_ll_init(&(subject->subs_ll), sizeof(ltd_observer_t));
}

void ltd_subject_set_color(ltd_subject_t * subject, ltd_color_t color)
{
    if(subject->type != LTD_SUBJECT_TYPE_COLOR) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_COLOR");
        return;
    }

    subject->prev_value.color = subject->value.color;
    subject->value.color = color;
    ltd_subject_notify(subject);
}

ltd_color_t ltd_subject_get_color(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_COLOR) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_COLOR");
        return ltd_color_black();
    }

    return subject->value.color;
}

ltd_color_t ltd_subject_get_previous_color(ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_COLOR) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_COLOR");
        return ltd_color_black();
    }

    return subject->prev_value.color;
}

void ltd_subject_init_group(ltd_subject_t * subject, ltd_subject_t * list[], uint32_t list_len)
{
    subject->type = LTD_SUBJECT_TYPE_GROUP;
    subject->size = list_len;
    ltd_ll_init(&(subject->subs_ll), sizeof(ltd_observer_t));
    subject->value.pointer = list;

    /* bind all subjects to this subject */
    uint32_t i;
    for(i = 0; i < list_len; i++) {
        /*If a subject in the group changes notify the group itself*/
        ltd_subject_add_observer(list[i], group_notify_cb, subject);
    }
}

ltd_subject_t * ltd_subject_get_group_element(ltd_subject_t * subject, int32_t index)
{
    if(subject->type != LTD_SUBJECT_TYPE_GROUP) {
        LTD_LOG_WARN("Subject type is not LTD_SUBJECT_TYPE_GROUP");
        return NULL;
    }

    if(index >= subject->size)  return NULL;

    return ((ltd_subject_t **)(subject->value.pointer))[index];
}

ltd_observer_t * ltd_subject_add_observer(ltd_subject_t * subject, ltd_observer_cb_t cb, void * user_data)
{
    ltd_observer_t * observer = ltd_subject_add_observer_obj(subject, cb, NULL, user_data);
    return observer;
}

ltd_observer_t * ltd_subject_add_observer_obj(ltd_subject_t * subject, ltd_observer_cb_t cb, ltd_obj_t * obj,
                                            void * user_data)
{
    assert(subject);
    if(subject->type == LTD_SUBJECT_TYPE_INVALID) {
        LTD_LOG_WARN("Subject not initialized yet");
        return NULL;
    }
    ltd_observer_t * observer = ltd_ll_ins_tail(&(subject->subs_ll));
    assert(observer);
    if(observer == NULL) return NULL;

    memset(observer, 0, sizeof(*observer));

    observer->subject = subject;
    observer->cb = cb;
    observer->user_data = user_data;
    observer->target = obj;
    /* subscribe to delete event of the object */
    if(obj != NULL) {
        ltd_obj_add_event_cb(obj, unsubscribe_on_delete_cb, GUI_EVENT_DELETE, observer);
    }

    /* update object immediately */
    if(observer->cb) observer->cb(observer, subject);

    return observer;
}

ltd_observer_t * ltd_subject_add_observer_with_target(ltd_subject_t * subject, ltd_observer_cb_t cb, void * target,
                                                    void * user_data)
{
    assert(subject);
    if(subject->type == LTD_SUBJECT_TYPE_INVALID) {
        LTD_LOG_WARN("Subject not initialized yet");
        return NULL;
    }
    ltd_observer_t * observer = ltd_ll_ins_tail(&(subject->subs_ll));
    assert(observer);
    if(observer == NULL) return NULL;

    memset(observer, 0, sizeof(*observer));

    observer->subject = subject;
    observer->cb = cb;
    observer->user_data = user_data;
    observer->target = target;

    /* update object immediately */
    if(observer->cb) observer->cb(observer, subject);

    return observer;
}

void ltd_observer_remove(ltd_observer_t * observer)
{
    assert(observer);

    observer->subject->notify_restart_query = 1;

    ltd_ll_remove(&(observer->subject->subs_ll), observer);

    if(observer->auto_free_user_data) {
        free(observer->user_data);
    }
    free(observer);
}

void ltd_subject_remove_all_obj(ltd_subject_t * subject, ltd_obj_t * obj)
{
    assert(subject);
    if(subject->type == LTD_SUBJECT_TYPE_INVALID) {
        LTD_LOG_WARN("Subject not initialized yet");
        return;
    }
    while(ltd_obj_remove_event_cb(obj, unsubscribe_on_delete_cb));
    while(ltd_obj_remove_event_cb(obj, btn_value_changed_event_cb));
    while(ltd_obj_remove_event_cb(obj, arc_value_changed_event_cb));
#ifdef CONFIG_USE_ROLLER
    while(ltd_obj_remove_event_cb(obj, roller_value_changed_event_cb));
#endif

#ifdef CONFIG_USE_DROPDOWN
    while(ltd_obj_remove_event_cb(obj, dropdown_value_changed_event_cb));
#endif

    ltd_observer_t * observer = ltd_ll_get_head(&subject->subs_ll);
    while(observer) {
        ltd_observer_t * observer_next = ltd_ll_get_next(&subject->subs_ll, observer);
        if(observer->target == obj) {
            ltd_observer_remove(observer);
        }
        observer = observer_next;
    }
}

void * ltd_observer_get_target(ltd_observer_t * observer)
{
    assert(observer);

    return observer->target;
}

void ltd_subject_notify(ltd_subject_t * subject)
{
    assert(subject);

    ltd_observer_t * observer;
    LTD_LL_READ(&(subject->subs_ll), observer) {
        observer->notified = 0;
    }

    do {
        subject->notify_restart_query = 0;
        LTD_LL_READ(&(subject->subs_ll), observer) {
            if(observer->cb && observer->notified == 0) {
                observer->cb(observer, subject);
                if(subject->notify_restart_query) break;
                observer->notified = 1;
            }
        }
    } while(subject->notify_restart_query);
}

ltd_observer_t * ltd_obj_bind_flag_if_eq(ltd_obj_t * obj, ltd_subject_t * subject, ltd_obj_flag_t flag, int32_t ref_value)
{
    ltd_observer_t * observable = bind_to_bitfield(subject, obj, obj_flag_observer_cb, flag, ref_value, false);
    return observable;
}

ltd_observer_t * ltd_obj_bind_flag_if_not_eq(ltd_obj_t * obj, ltd_subject_t * subject, ltd_obj_flag_t flag,
                                           int32_t ref_value)
{
    ltd_observer_t * observable = bind_to_bitfield(subject, obj, obj_flag_observer_cb, flag, ref_value, true);
    return observable;
}

ltd_observer_t * ltd_obj_bind_state_if_eq(ltd_obj_t * obj, ltd_subject_t * subject, ltd_state_t state, int32_t ref_value)
{
    ltd_observer_t * observable = bind_to_bitfield(subject, obj, obj_state_observer_cb, state, ref_value, false);
    return observable;
}

ltd_observer_t * ltd_obj_bind_state_if_not_eq(ltd_obj_t * obj, ltd_subject_t * subject, ltd_state_t state, int32_t ref_value)
{
    ltd_observer_t * observable = bind_to_bitfield(subject, obj, obj_state_observer_cb, state, ref_value, true);
    return observable;
}

#ifdef CONFIG_USE_BUTTON
ltd_observer_t * ltd_button_bind_checked(ltd_obj_t * obj, ltd_subject_t * subject)
{
    ltd_observer_t * observable = bind_to_bitfield(subject, obj, obj_state_observer_cb, LTD_STATE_CHECKED, 1, false);
    ltd_obj_add_event_cb(obj, btn_value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, subject);
    return observable;
}
#endif /*CONFIG_USE_BUTTON*/

#ifdef CONFIG_USE_LABEL
ltd_observer_t * ltd_label_bind_text(ltd_obj_t * obj, ltd_subject_t * subject, const char * fmt)
{
    if(fmt == NULL) {
        if(subject->type != LTD_SUBJECT_TYPE_STRING && subject->type != LTD_SUBJECT_TYPE_POINTER) {
            LTD_LOG_WARN("Incompatible subject type: %d", subject->type);
            return NULL;
        }
    }
    else {
        if(subject->type != LTD_SUBJECT_TYPE_STRING && subject->type != LTD_SUBJECT_TYPE_POINTER &&
           subject->type != LTD_SUBJECT_TYPE_INT) {
            LTD_LOG_WARN("Incompatible subject type: %d", subject->type);
            return NULL;
        }
    }

    ltd_observer_t * observer = ltd_subject_add_observer_obj(subject, label_text_observer_cb, obj, (void *)fmt);
    return observer;
}
#endif /*CONFIG_USE_LABEL*/

ltd_observer_t * ltd_arc_bind_value(ltd_obj_t * obj, ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Incompatible subject type: %d", subject->type);
        return NULL;
    }

    ltd_obj_add_event_cb(obj, arc_value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, subject);

    ltd_observer_t * observer = ltd_subject_add_observer_obj(subject, arc_value_observer_cb, obj, NULL);
    return observer;
}

#ifdef CONFIG_USE_SLIDER
ltd_observer_t * ltd_slider_bind_value(ltd_obj_t * obj, ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Incompatible subject type: %d", subject->type);
        return NULL;
    }

    ltd_obj_add_event_cb(obj, slider_value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, subject);

    ltd_observer_t * observer = ltd_subject_add_observer_obj(subject, slider_value_observer_cb, obj, NULL);
    return observer;
}
#endif /*CONFIG_USE_SLIDER*/

#ifdef CONFIG_USE_ROLLER

ltd_observer_t * ltd_roller_bind_value(ltd_obj_t * obj, ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Incompatible subject type: %d", subject->type);
        return NULL;
    }

    ltd_obj_add_event_cb(obj, roller_value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, subject);

    ltd_observer_t * observer = ltd_subject_add_observer_obj(subject, roller_value_observer_cb, obj, NULL);
    return observer;

}
#endif /*CONFIG_USE_ROLLER*/

#ifdef CONFIG_USE_DROPDOWN

ltd_observer_t * ltd_dropdown_bind_value(ltd_obj_t * obj, ltd_subject_t * subject)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Incompatible subject type: %d", subject->type);
        return NULL;
    }

    ltd_obj_add_event_cb(obj, dropdown_value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, subject);

    ltd_observer_t * observer = ltd_subject_add_observer_obj(subject, dropdown_value_observer_cb, obj, NULL);
    return observer;

}

#endif /*CONFIG_USE_DROPDOWN*/

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void group_notify_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    ltd_subject_t * subject_group = observer->user_data;
    ltd_subject_notify(subject_group);
}

static void unsubscribe_on_delete_cb(ltd_event_t * e)
{
    ltd_observer_t * observer = ltd_event_get_user_data(e);
    ltd_observer_remove(observer);
}

static ltd_observer_t * bind_to_bitfield(ltd_subject_t * subject, ltd_obj_t * obj, ltd_observer_cb_t cb, uint32_t flag,
                                        int32_t ref_value, bool inv)
{
    if(subject->type != LTD_SUBJECT_TYPE_INT) {
        LTD_LOG_WARN("Incompatible subject type: %d", subject->type);
        return NULL;
    }

    flag_and_cond_t * p = malloc(sizeof(flag_and_cond_t));
    if(p == NULL) {
        LTD_LOG_WARN("Out of memory");
        return NULL;
    }

    p->flag = flag;
    p->value.num = ref_value;
    p->inv = inv;

    ltd_observer_t * observable = ltd_subject_add_observer_obj(subject, cb, obj, p);
    observable->auto_free_user_data = 1;
    return observable;
}

static void obj_flag_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    flag_and_cond_t * p = observer->user_data;

    bool res = subject->value.num == p->value.num;
    if(p->inv) res = !res;

    if(res) {
        ltd_obj_add_flag(observer->target, p->flag);
    }
    else {
        ltd_obj_remove_flag(observer->target, p->flag);
    }
}

static void obj_state_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    flag_and_cond_t * p = observer->user_data;

    bool res = subject->value.num == p->value.num;
    if(p->inv) res = !res;

    if(res) {
        ltd_obj_add_state(observer->target, p->flag);
    }
    else {
        ltd_obj_remove_state(observer->target, p->flag);
    }
}

#ifdef CONFIG_USE_BUTTON

static void btn_value_changed_event_cb(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_subject_t * subject = ltd_event_get_user_data(e);

    ltd_subject_set_int(subject, ltd_obj_has_state(obj, LTD_STATE_CHECKED));
}

#endif /*CONFIG_USE_BUTTON*/

#ifdef CONFIG_USE_LABEL

static void label_text_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    const char * fmt = observer->user_data;

    if(fmt == NULL) {
        ltd_text_set_text(observer->target, subject->value.pointer);
    }
    else {
        switch(subject->type) {
            case LTD_SUBJECT_TYPE_INT:
                ltd_text_set_text_fmt(observer->target, fmt, subject->value.num);
                break;
            case LTD_SUBJECT_TYPE_STRING:
            case LTD_SUBJECT_TYPE_POINTER:
                ltd_text_set_text_fmt(observer->target, fmt, subject->value.pointer);
                break;
            default:
                break;
        }
    }
}

#endif /*CONFIG_USE_LABEL*/


static void arc_value_changed_event_cb(ltd_event_t * e)
{
    ltd_obj_t * arc = ltd_event_get_current_target(e);
    ltd_subject_t * subject = ltd_event_get_user_data(e);

    ltd_subject_set_int(subject, ltd_arc_get_value(arc));
}

static void arc_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    ltd_arc_set_value(observer->target, subject->value.num);
}


#ifdef CONFIG_USE_SLIDER

static void slider_value_changed_event_cb(ltd_event_t * e)
{
    ltd_obj_t * slider = ltd_event_get_current_target(e);
    ltd_subject_t * subject = ltd_event_get_user_data(e);

    ltd_subject_set_int(subject, ltd_slider_get_value(slider));
}

static void slider_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    ltd_slider_set_value(observer->target, subject->value.num, LTD_ANIM_OFF);
}

#endif /*CONFIG_USE_SLIDER*/

#ifdef CONFIG_USE_ROLLER

static void roller_value_changed_event_cb(ltd_event_t * e)
{
    ltd_obj_t * roller = ltd_event_get_current_target(e);
    ltd_subject_t * subject = ltd_event_get_user_data(e);

    ltd_subject_set_int(subject, ltd_roller_get_selected(roller));
}

static void roller_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    if((int32_t)ltd_roller_get_selected(observer->target) != subject->value.num) {
        ltd_roller_set_selected(observer->target, subject->value.num, LTD_ANIM_OFF);
    }
}

#endif /*CONFIG_USE_ROLLER*/

#ifdef CONFIG_USE_DROPDOWN

static void dropdown_value_changed_event_cb(ltd_event_t * e)
{
    ltd_obj_t * dropdown = ltd_event_get_current_target(e);
    ltd_subject_t * subject = ltd_event_get_user_data(e);

    ltd_subject_set_int(subject, ltd_dropdown_get_selected(dropdown));
}

static void dropdown_value_observer_cb(ltd_observer_t * observer, ltd_subject_t * subject)
{
    ltd_dropdown_set_selected(observer->target, subject->value.num);
}

#endif /*CONFIG_USE_DROPDOWN*/

#endif /*CONFIG_USE_OBSERVER*/
