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

#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/stddef.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/sinxos-gui-global.h"


#define default_group SINXOS_GLOBAL_DEFAULT()->group_default
#define group_ll_p &(SINXOS_GLOBAL_DEFAULT()->group_ll)


static bool focus_next_core(sinxos_group_t * group, void * (*begin)(const sinxos_ll_t *),
                            void * (*move)(const sinxos_ll_t *, const void *));
static void sinxos_group_refocus(sinxos_group_t * g);
static sinxos_indev_t * get_indev(const sinxos_group_t * g);


void _sinxos_group_init(void)
{
    sinxos_ll_init(group_ll_p, sizeof(sinxos_group_t));
}

void _sinxos_group_deinit(void)
{
    sinxos_ll_clear(group_ll_p);
}

sinxos_group_t * sinxos_group_create(void)
{
    sinxos_group_t * group = sinxos_ll_ins_head(group_ll_p);
    assert(group);
    if(group == NULL) return NULL;
    sinxos_ll_init(&group->obj_ll, sizeof(sinxos_obj_t *));

    group->obj_focus      = NULL;
    group->frozen         = 0;
    group->focus_cb       = NULL;
    group->edge_cb        = NULL;
    group->editing        = 0;
    group->refocus_policy = SINXOS_GROUP_REFOCUS_POLICY_PREV;
    group->wrap           = 1;
    group->user_data      = NULL;

    return group;
}

void sinxos_group_delete(sinxos_group_t * group)
{
    /*Defocus the currently focused object*/
    if(group->obj_focus != NULL) {
        sinxos_obj_send_event(*group->obj_focus, GUI_EVENT_DEFOCUSED, get_indev(group));
        sinxos_obj_invalidate(*group->obj_focus);
    }

    /*Remove the objects from the group*/
    sinxos_obj_t ** obj;
    SINXOS_LL_READ(&group->obj_ll, obj) {
        if((*obj)->spec_attr)(*obj)->spec_attr->group_p = NULL;
    }

    /*Remove the group from any indev devices */
    sinxos_indev_t * indev = sinxos_indev_get_next(NULL);
    while(indev) {
        if(sinxos_indev_get_group(indev) == group) {
            sinxos_indev_set_group(indev, NULL);
        }
        indev = sinxos_indev_get_next(indev);
    }

    /*If the group is the default group, set the default group as NULL*/
    if(group == sinxos_group_get_default()) sinxos_group_set_default(NULL);

    sinxos_ll_clear(&(group->obj_ll));
    sinxos_ll_remove(group_ll_p, group);
    free(group);
}

void sinxos_group_set_default(sinxos_group_t * group)
{
    default_group = group;
}

sinxos_group_t * sinxos_group_get_default(void)
{
    return default_group;
}

void sinxos_group_add_obj(sinxos_group_t * group, sinxos_obj_t * obj)
{
    if(group == NULL) return;

    SINXOS_LOG_TRACE("begin");

    /*Be sure the object is removed from its current group*/
    sinxos_group_remove_obj(obj);

    /*Do not add the object twice*/
    sinxos_obj_t ** obj_i;
    SINXOS_LL_READ(&group->obj_ll, obj_i) {
        if((*obj_i) == obj) {
            SINXOS_LOG_INFO("the object is already added to this group");
            return;
        }
    }

    /*If the object is already in a group and focused then refocus it*/
    sinxos_group_t * group_cur = sinxos_obj_get_group(obj);
    if(group_cur) {
        if(obj->spec_attr->group_p && *(obj->spec_attr->group_p->obj_focus) == obj) {
            sinxos_group_refocus(group_cur);

            SINXOS_LOG_INFO("changing object's group");
        }
    }

    if(obj->spec_attr == NULL) sinxos_obj_allocate_spec_attr(obj);
    obj->spec_attr->group_p = group;

    sinxos_obj_t ** next = sinxos_ll_ins_tail(&group->obj_ll);
    assert(next);
    if(next == NULL) return;
    *next = obj;

    /*If the head and the tail is equal then there is only one object in the linked list.
     *In this case automatically activate it*/
    if(sinxos_ll_get_head(&group->obj_ll) == next) {
        sinxos_group_refocus(group);
    }

    SINXOS_LOG_TRACE("finished");
}

void sinxos_group_swap_obj(sinxos_obj_t * obj1, sinxos_obj_t * obj2)
{
    sinxos_group_t * g1 = sinxos_obj_get_group(obj1);
    sinxos_group_t * g2 = sinxos_obj_get_group(obj2);
    if(g1 != g2) return;
    if(g1 == NULL) return;

    /*Do not add the object twice*/
    sinxos_obj_t ** obj_i;
    SINXOS_LL_READ(&g1->obj_ll, obj_i) {
        if((*obj_i) == obj1)(*obj_i) = obj2;
        else if((*obj_i) == obj2)(*obj_i) = obj1;
    }

    if(*g1->obj_focus == obj1) sinxos_group_focus_obj(obj2);
    else if(*g1->obj_focus == obj2) sinxos_group_focus_obj(obj1);

}

void sinxos_group_remove_obj(sinxos_obj_t * obj)
{
    sinxos_group_t * g = sinxos_obj_get_group(obj);
    if(g == NULL) return;

    SINXOS_LOG_TRACE("begin");

    /*Focus on the next object*/
    if(g->obj_focus && *g->obj_focus == obj) {
        if(g->frozen) g->frozen = 0;

        /*If this is the only object in the group then focus to nothing.*/
        if(sinxos_ll_get_head(&g->obj_ll) == g->obj_focus && sinxos_ll_get_tail(&g->obj_ll) == g->obj_focus) {
            sinxos_obj_send_event(*g->obj_focus, GUI_EVENT_DEFOCUSED, get_indev(g));
        }
        /*If there more objects in the group then focus to the next/prev object*/
        else {
            sinxos_group_refocus(g);
        }
    }

    /*If the focuses object is still the same then it was the only object in the group but it will
     *be deleted. Set the `obj_focus` to NULL to get back to the initial state of the group with
     *zero objects*/
    if(g->obj_focus && *g->obj_focus == obj) {
        g->obj_focus = NULL;
    }

    /*Search the object and remove it from its group*/
    sinxos_obj_t ** i;
    SINXOS_LL_READ(&g->obj_ll, i) {
        if(*i == obj) {
            sinxos_ll_remove(&g->obj_ll, i);
            free(i);
            if(obj->spec_attr) obj->spec_attr->group_p = NULL;
            break;
        }
    }
    SINXOS_LOG_TRACE("finished");
}

void sinxos_group_remove_all_objs(sinxos_group_t * group)
{
    /*Defocus the currently focused object*/
    if(group->obj_focus != NULL) {
        sinxos_obj_send_event(*group->obj_focus, GUI_EVENT_DEFOCUSED, get_indev(group));
        sinxos_obj_invalidate(*group->obj_focus);
        group->obj_focus = NULL;
    }

    /*Remove the objects from the group*/
    sinxos_obj_t ** obj;
    SINXOS_LL_READ(&group->obj_ll, obj) {
        if((*obj)->spec_attr)(*obj)->spec_attr->group_p = NULL;
    }

    sinxos_ll_clear(&(group->obj_ll));
}

void sinxos_group_focus_obj(sinxos_obj_t * obj)
{
    if(obj == NULL) return;
    sinxos_group_t * g = sinxos_obj_get_group(obj);
    if(g == NULL) return;

    if(g->frozen != 0) return;

    /*On defocus edit mode must be leaved*/
    sinxos_group_set_editing(g, false);

    sinxos_obj_t ** i;
    SINXOS_LL_READ(&g->obj_ll, i) {
        if(*i == obj) {
            if(g->obj_focus != NULL && obj != *g->obj_focus) {  /*Do not defocus if the same object needs to be focused again*/
                bool res = sinxos_obj_send_event(*g->obj_focus, GUI_EVENT_DEFOCUSED, get_indev(g));
                if(res != true) return;
                sinxos_obj_invalidate(*g->obj_focus);
            }

            g->obj_focus = i;

            if(g->obj_focus != NULL) {
                if(g->focus_cb) g->focus_cb(g);
                bool res = sinxos_obj_send_event(*g->obj_focus, GUI_EVENT_FOCUSED, get_indev(g));
                if(res != true) return;
                sinxos_obj_invalidate(*g->obj_focus);
            }
            break;
        }
    }
}

void sinxos_group_focus_next(sinxos_group_t * group)
{
    bool focus_changed = focus_next_core(group, sinxos_ll_get_head, sinxos_ll_get_next);
    if(group->edge_cb) {
        if(!focus_changed)
            group->edge_cb(group, true);
    }
}

void sinxos_group_focus_prev(sinxos_group_t * group)
{
    bool focus_changed = focus_next_core(group, sinxos_ll_get_tail, sinxos_ll_get_prev);
    if(group->edge_cb) {
        if(!focus_changed)
            group->edge_cb(group, false);
    }
}

void sinxos_group_focus_freeze(sinxos_group_t * group, bool en)
{
    if(en == false) group->frozen = 0;
    else group->frozen = 1;
}

bool sinxos_group_send_data(sinxos_group_t * group, uint32_t c)
{
    sinxos_obj_t * act = sinxos_group_get_focused(group);
    if(act == NULL) return true;

    if(sinxos_obj_has_state(act, SINXOS_STATE_DISABLED)) return true;

    return sinxos_obj_send_event(act, GUI_EVENT_KEY, &c);
}

void sinxos_group_set_focus_cb(sinxos_group_t * group, sinxos_group_focus_cb_t focus_cb)
{
    group->focus_cb = focus_cb;
}

void sinxos_group_set_edge_cb(sinxos_group_t * group, sinxos_group_edge_cb_t edge_cb)
{
    group->edge_cb = edge_cb;
}

void sinxos_group_set_editing(sinxos_group_t * group, bool edit)
{
    if(group == NULL) return;
    uint8_t en_val = edit ? 1 : 0;

    if(en_val == group->editing) return; /*Do not set the same mode again*/

    group->editing     = en_val;
    sinxos_obj_t * focused = sinxos_group_get_focused(group);

    if(focused) {
        bool res = sinxos_obj_send_event(*group->obj_focus, GUI_EVENT_FOCUSED, get_indev(group));
        if(res != true) return;

        sinxos_obj_invalidate(focused);
    }
}

void sinxos_group_set_refocus_policy(sinxos_group_t * group, sinxos_group_refocus_policy_t policy)
{
    group->refocus_policy = policy & 0x01;
}

void sinxos_group_set_wrap(sinxos_group_t * group, bool en)
{
    group->wrap = en ? 1 : 0;
}

sinxos_obj_t * sinxos_group_get_focused(const sinxos_group_t * group)
{
    if(!group) return NULL;
    if(group->obj_focus == NULL) return NULL;

    return *group->obj_focus;
}

sinxos_group_focus_cb_t sinxos_group_get_focus_cb(const sinxos_group_t * group)
{
    if(!group) return NULL;
    return group->focus_cb;
}

sinxos_group_edge_cb_t sinxos_group_get_edge_cb(const sinxos_group_t * group)
{
    if(!group) return NULL;
    return group->edge_cb;
}

bool sinxos_group_get_editing(const sinxos_group_t * group)
{
    if(!group) return false;
    return group->editing;
}

bool sinxos_group_get_wrap(sinxos_group_t * group)
{
    if(!group) return false;
    return group->wrap;
}

uint32_t sinxos_group_get_obj_count(sinxos_group_t * group)
{
    return sinxos_ll_get_len(&group->obj_ll);
}

uint32_t sinxos_group_get_count(void)
{
    return sinxos_ll_get_len(group_ll_p);
}

sinxos_group_t  * sinxos_group_by_index(uint32_t index)
{
    uint32_t len = 0;
    void * node;

    for(node = sinxos_ll_get_tail(group_ll_p); node != NULL; node = sinxos_ll_get_prev(group_ll_p, node)) {
        if(len == index) {
            return (sinxos_group_t *) node;
        }
        len++;
    }

    return NULL;
}
/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_group_refocus(sinxos_group_t * g)
{
    /*Refocus must temporarily allow wrapping to work correctly*/
    uint8_t temp_wrap = g->wrap;
    g->wrap           = 1;

    if(g->refocus_policy == SINXOS_GROUP_REFOCUS_POLICY_NEXT)
        sinxos_group_focus_next(g);
    else if(g->refocus_policy == SINXOS_GROUP_REFOCUS_POLICY_PREV)
        sinxos_group_focus_prev(g);
    /*Restore wrap property*/
    g->wrap = temp_wrap;
}

static bool focus_next_core(sinxos_group_t * group, void * (*begin)(const sinxos_ll_t *),
                            void * (*move)(const sinxos_ll_t *, const void *))
{
    bool focus_changed = false;
    if(group->frozen) return focus_changed;

    sinxos_obj_t ** obj_next     = group->obj_focus;
    sinxos_obj_t ** obj_sentinel = NULL;
    bool can_move            = true;
    bool can_begin           = true;

    for(;;) {
        if(obj_next == NULL) {
            if(group->wrap || obj_sentinel == NULL) {
                if(!can_begin) return focus_changed;
                obj_next  = begin(&group->obj_ll);
                can_move  = false;
                can_begin = false;
            }
            else {
                /*Currently focused object is the last/first in the group, keep it that way*/
                return focus_changed;
            }
        }

        if(obj_sentinel == NULL) {
            obj_sentinel = obj_next;
            if(obj_sentinel == NULL) return focus_changed; /*Group is empty*/
        }

        if(can_move) {
            obj_next = move(&group->obj_ll, obj_next);

            /*Give up if we walked the entire list and haven't found another visible object*/
            if(obj_next == obj_sentinel) return focus_changed;
        }

        can_move = true;

        if(obj_next == NULL) continue;
        if(sinxos_obj_get_state(*obj_next) & SINXOS_STATE_DISABLED) continue;

        /*Hidden objects don't receive focus.
         *If any parent is hidden, the object is also hidden)*/
        sinxos_obj_t * parent = *obj_next;
        while(parent) {
            if(sinxos_obj_has_flag(parent, SINXOS_OBJ_FLAG_HIDDEN)) break;
            parent = sinxos_obj_get_parent(parent);
        }

        if(parent && sinxos_obj_has_flag(parent, SINXOS_OBJ_FLAG_HIDDEN)) continue;

        /*If we got her a good candidate is found*/
        break;
    }

    if(obj_next == group->obj_focus) return focus_changed; /*There's only one visible object and it's already focused*/

    if(group->obj_focus) {
        bool res = sinxos_obj_send_event(*group->obj_focus, GUI_EVENT_DEFOCUSED, get_indev(group));
        if(res != true) return focus_changed;
        sinxos_obj_invalidate(*group->obj_focus);
    }

    group->obj_focus = obj_next;

    bool res = sinxos_obj_send_event(*group->obj_focus, GUI_EVENT_FOCUSED, get_indev(group));
    if(res != true) return focus_changed;

    sinxos_obj_invalidate(*group->obj_focus);

    if(group->focus_cb) group->focus_cb(group);
    focus_changed = true;
    return focus_changed;
}

/**
 * Find an indev preferably with POINTER type (because it's the most generic) that uses the given group.
 * In other words, find an indev, that is related to the given group.
 * In the worst case simply return the latest indev
 * @param g     a group the find in the indevs
 * @return      the suggested indev
 */
static sinxos_indev_t * get_indev(const sinxos_group_t * g)
{
    sinxos_indev_t * indev_guess = NULL;
    sinxos_indev_t * indev = sinxos_indev_get_next(NULL);

    while(indev) {
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(indev);
        /*Prefer POINTER*/
        if(indev_type == SINXOS_INDEV_TYPE_POINTER) return indev;
        if(sinxos_indev_get_group(indev) == g) {
            indev_guess = indev;
        }
        indev = sinxos_indev_get_next(indev);
    }

    return indev_guess;
}
