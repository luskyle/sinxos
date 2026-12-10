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


#include "sinxos/stdlib.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/core/misc/sinxos-async.h"
#include "sinxos/gui/sinxos-gui-global.h"
// #include "events/sinxos-sdl-event.h"


#define MY_CLASS &sinxos_obj_class
#define disp_ll_p &(SINXOS_GLOBAL_DEFAULT()->disp_ll)

#define OBJ_DUMP_STRING_LEN 128


static void sinxos_obj_delete_async_cb(void * obj);
static void obj_delete_core(sinxos_obj_t * obj);
static sinxos_obj_tree_walk_res_t walk_core(sinxos_obj_t * obj, sinxos_obj_tree_walk_cb_t cb, void * user_data);
static sinxos_obj_tree_walk_res_t dump_tree_core(sinxos_obj_t * obj, int32_t depth);
static sinxos_obj_t * sinxos_obj_get_first_not_deleting_child(sinxos_obj_t * obj);


void sinxos_obj_delete(sinxos_obj_t * obj)
{
    if(obj->is_deleting)
        return;

    SINXOS_LOG_TRACE("begin (delete %p)", (void *)obj);
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_obj_invalidate(obj);

    sinxos_obj_t * par = sinxos_obj_get_parent(obj);

    sinxos_display_t * disp = NULL;
    bool act_screen_del = false;
    if(par == NULL) {
        disp = sinxos_obj_get_display(obj);
        if(!disp) return;   /*Shouldn't happen*/
        if(disp->act_scr == obj) act_screen_del = true;
    }

    obj_delete_core(obj);

    /*Call the ancestor's event handler to the parent to notify it about the child delete*/
    if(par && !par->is_deleting) {
        sinxos_obj_scrollbar_invalidate(par);
        sinxos_obj_send_event(par, GUI_EVENT_CHILD_CHANGED, NULL);
        sinxos_obj_send_event(par, GUI_EVENT_CHILD_DELETED, NULL);
    }

    /*Handle if the active screen was deleted*/
    if(act_screen_del) {
        SINXOS_LOG_WARN("the active screen was deleted");
        disp->act_scr = NULL;
    }

    SINXOS_LOG_TRACE("finished (delete %p)", (void *)obj);
}

void sinxos_obj_clean(sinxos_obj_t * obj)
{
    SINXOS_LOG_TRACE("begin (clean %p)", (void *)obj);
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_invalidate(obj);

    uint32_t cnt = sinxos_obj_get_child_count(obj);
    sinxos_obj_t * child = sinxos_obj_get_first_not_deleting_child(obj);
    while(child) {
        obj_delete_core(child);
        child = sinxos_obj_get_first_not_deleting_child(obj);
    }
    /*Just to remove scroll animations if any*/
    sinxos_obj_scroll_to(obj, 0, 0, SINXOS_ANIM_OFF);
    if(obj->spec_attr) {
        obj->spec_attr->scroll.x = 0;
        obj->spec_attr->scroll.y = 0;
    }

    if(sinxos_obj_get_child_count(obj) < cnt) {
        sinxos_obj_send_event(obj, GUI_EVENT_CHILD_CHANGED, NULL);
        sinxos_obj_send_event(obj, GUI_EVENT_CHILD_DELETED, NULL);
    }

#ifdef CONFIG_USE_SDL
    sinxos_sdl_event event = {
        .code = GUI_EVENT_TYPE_CLEAN,
        .data1 = NULL
    };
    sinxos_sdl_event_send(&event);
#endif

    SINXOS_LOG_TRACE("finished (clean %p)", (void *)obj);
}

void sinxos_obj_delete_delayed(sinxos_obj_t * obj, uint32_t delay_ms)
{
    sinxos_anim_t a;
    sinxos_anim_init(&a);
    sinxos_anim_set_var(&a, obj);
    sinxos_anim_set_exec_cb(&a, NULL);
    sinxos_anim_set_duration(&a, 1);
    sinxos_anim_set_delay(&a, delay_ms);
    sinxos_anim_set_completed_cb(&a, sinxos_obj_delete_anim_completed_cb);
    sinxos_anim_start(&a);
}

void sinxos_obj_delete_anim_completed_cb(sinxos_anim_t * a)
{
    sinxos_obj_delete(a->var);
}

void sinxos_obj_delete_async(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_async_call(sinxos_obj_delete_async_cb, obj);
}

void sinxos_obj_set_parent(sinxos_obj_t * obj, sinxos_obj_t * parent)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    SINXOS_ASSERT_OBJ(parent, MY_CLASS);

    if(obj->parent == NULL) {
        SINXOS_LOG_WARN("Can't set the parent of a screen");
        return;
    }

    if(parent == NULL) {
        SINXOS_LOG_WARN("Can't set parent == NULL to an object");
        return;
    }

    sinxos_obj_invalidate(obj);

    sinxos_obj_allocate_spec_attr(parent);

    sinxos_obj_t * old_parent = obj->parent;
    /*Remove the object from the old parent's child list*/
    int32_t i;
    for(i = sinxos_obj_get_index(obj); i <= (int32_t)sinxos_obj_get_child_count(old_parent) - 2; i++) {
        old_parent->spec_attr->children[i] = old_parent->spec_attr->children[i + 1];
    }
    old_parent->spec_attr->child_cnt--;
    if(old_parent->spec_attr->child_cnt) {
        old_parent->spec_attr->children = realloc(old_parent->spec_attr->children,
                                                     old_parent->spec_attr->child_cnt * (sizeof(sinxos_obj_t *)));
    }
    else {
        free(old_parent->spec_attr->children);
        old_parent->spec_attr->children = NULL;
    }

    /*Add the child to the new parent as the last (newest child)*/
    parent->spec_attr->child_cnt++;
    parent->spec_attr->children = realloc(parent->spec_attr->children,
                                             parent->spec_attr->child_cnt * (sizeof(sinxos_obj_t *)));
    parent->spec_attr->children[sinxos_obj_get_child_count(parent) - 1] = obj;

    obj->parent = parent;

    /*Notify the original parent because one of its children is lost*/
    sinxos_obj_scrollbar_invalidate(old_parent);
    sinxos_obj_send_event(old_parent, GUI_EVENT_CHILD_CHANGED, obj);
    sinxos_obj_send_event(old_parent, GUI_EVENT_CHILD_DELETED, NULL);

    /*Notify the new parent about the child*/
    sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, obj);
    sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CREATED, NULL);

    sinxos_obj_mark_layout_as_dirty(obj);

    sinxos_obj_invalidate(obj);
}

void sinxos_obj_move_to_index(sinxos_obj_t * obj, int32_t index)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    /* Check parent validity */
    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(!parent) {
        SINXOS_LOG_WARN("parent is NULL");
        return;
    }

    const uint32_t parent_child_count = sinxos_obj_get_child_count(parent);
    /* old_index only can be 0 or greater, this point can not be reached if the parent is not null */
    const int32_t old_index = sinxos_obj_get_index(obj);
    assert(0 <= old_index);

    if(index < 0) {
        index += parent_child_count;
    }

    /* Index was negative and the absolute value is greater than parent child count */
    if((index < 0)
       /* Index is same or bigger than parent child count */
       || (index >= (int32_t) parent_child_count)
       /* If both previous and new index are the same */
       || (index == old_index)) {

        return;
    }

    int32_t i = old_index;
    if(index < old_index) {
        while(i > index)  {
            parent->spec_attr->children[i] = parent->spec_attr->children[i - 1];
            i--;
        }
    }
    else {
        while(i < index) {
            parent->spec_attr->children[i] = parent->spec_attr->children[i + 1];
            i++;
        }
    }

    parent->spec_attr->children[index] = obj;
    sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, NULL);
    sinxos_obj_invalidate(parent);
}

void sinxos_obj_swap(sinxos_obj_t * obj1, sinxos_obj_t * obj2)
{
    SINXOS_ASSERT_OBJ(obj1, MY_CLASS);
    SINXOS_ASSERT_OBJ(obj2, MY_CLASS);

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj1);
    sinxos_obj_t * parent2 = sinxos_obj_get_parent(obj2);

    uint_fast32_t index1 = sinxos_obj_get_index(obj1);
    uint_fast32_t index2 = sinxos_obj_get_index(obj2);

    sinxos_obj_send_event(parent2, GUI_EVENT_CHILD_DELETED, obj2);
    sinxos_obj_send_event(parent, GUI_EVENT_CHILD_DELETED, obj1);

    parent->spec_attr->children[index1] = obj2;
    obj2->parent = parent;

    parent2->spec_attr->children[index2] = obj1;
    obj1->parent = parent2;

    sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, obj2);
    sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CREATED, obj2);
    sinxos_obj_send_event(parent2, GUI_EVENT_CHILD_CHANGED, obj1);
    sinxos_obj_send_event(parent2, GUI_EVENT_CHILD_CREATED, obj1);

    sinxos_obj_invalidate(parent);

    if(parent != parent2) {
        sinxos_obj_invalidate(parent2);
    }
    sinxos_group_swap_obj(obj1, obj2);
}

sinxos_obj_t * sinxos_obj_get_screen(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    const sinxos_obj_t * par = obj;
    const sinxos_obj_t * act_par;

    do {
        act_par = par;
        par = sinxos_obj_get_parent(act_par);
    } while(par != NULL);

    return (sinxos_obj_t *)act_par;
}

sinxos_display_t * sinxos_obj_get_display(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    const sinxos_obj_t * scr;

    if(obj->parent == NULL) scr = obj;  /*`obj` is a screen*/
    else scr = sinxos_obj_get_screen(obj);  /*get the screen of `obj`*/

    sinxos_display_t * d;
    sinxos_ll_t * disp_head = disp_ll_p;
    SINXOS_LL_READ(disp_head, d) {
        uint32_t i;
        for(i = 0; i < d->screen_cnt; i++) {
            if(d->screens[i] == scr) return d;
        }
    }

    SINXOS_LOG_WARN("No screen found");
    return NULL;
}

sinxos_obj_t * sinxos_obj_get_parent(const sinxos_obj_t * obj)
{
    if(obj == NULL) return NULL;
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return obj->parent;
}

sinxos_obj_t * sinxos_obj_get_child(const sinxos_obj_t * obj, int32_t idx)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(obj->spec_attr == NULL) return NULL;

    uint32_t idu;
    if(idx < 0) {
        idx = obj->spec_attr->child_cnt + idx;
        if(idx < 0) return NULL;
        idu = (uint32_t) idx;
    }
    else {
        idu = idx;
    }

    if(idu >= obj->spec_attr->child_cnt) return NULL;
    else return obj->spec_attr->children[idx];
}

sinxos_obj_t * sinxos_obj_get_child_by_type(const sinxos_obj_t * obj, int32_t idx, const sinxos_obj_class_t * class_p)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(obj->spec_attr == NULL) return NULL;

    int32_t i;
    int32_t cnt = (int32_t)obj->spec_attr->child_cnt;
    if(idx >= 0) {
        for(i = 0; i < cnt; i++) {
            if(obj->spec_attr->children[i]->class_p == class_p) {
                if(idx == 0) return obj->spec_attr->children[i];
                else idx--;
            }
        }
    }
    else {
        idx++;   /*-1 means the first child*/
        for(i = cnt - 1; i >= 0; i--) {
            if(obj->spec_attr->children[i]->class_p == class_p) {
                if(idx == 0) return obj->spec_attr->children[i];
                else idx++;
            }
        }
    }
    return NULL;
}

sinxos_obj_t * sinxos_obj_get_sibling(const sinxos_obj_t * obj, int32_t idx)
{
    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    int32_t sibling_idx = (int32_t)sinxos_obj_get_index(obj) + idx;
    if(sibling_idx < 0) return NULL;

    return sinxos_obj_get_child(parent, sibling_idx);
}

sinxos_obj_t * sinxos_obj_get_sibling_by_type(const sinxos_obj_t * obj, int32_t idx, const sinxos_obj_class_t * class_p)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    int32_t sibling_idx = (int32_t)sinxos_obj_get_index_by_type(obj, class_p) + idx;
    if(sibling_idx < 0) return NULL;

    return sinxos_obj_get_child(parent, sibling_idx);
}

uint32_t sinxos_obj_get_child_count(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    if(obj->spec_attr == NULL) return 0;
    return obj->spec_attr->child_cnt;
}

uint32_t sinxos_obj_get_child_count_by_type(const sinxos_obj_t * obj, const sinxos_obj_class_t * class_p)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    if(obj->spec_attr == NULL) return 0;

    uint32_t i;
    uint32_t cnt = 0;
    for(i = 0; i < obj->spec_attr->child_cnt; i++) {
        if(obj->spec_attr->children[i]->class_p == class_p) cnt++;
    }
    return cnt;
}

int32_t sinxos_obj_get_index(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(parent == NULL) return -1;

    int32_t i = 0;
    for(i = 0; i < parent->spec_attr->child_cnt; i++) {
        if(parent->spec_attr->children[i] == obj) return i;
    }

    /*Shouldn't reach this point*/
    assert(0);
    return -1;
}

int32_t sinxos_obj_get_index_by_type(const sinxos_obj_t * obj, const sinxos_obj_class_t * class_p)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(parent == NULL) return 0xFFFFFFFF;

    uint32_t i = 0;
    uint32_t idx = 0;
    for(i = 0; i < parent->spec_attr->child_cnt; i++) {
        sinxos_obj_t * child = parent->spec_attr->children[i];
        if(child->class_p == class_p) {
            if(child == obj) return idx;
            idx++;
        }
    }

    /*Can happen if there was no children with the given type*/
    return -1;
}

void sinxos_obj_tree_walk(sinxos_obj_t * start_obj, sinxos_obj_tree_walk_cb_t cb, void * user_data)
{
    walk_core(start_obj, cb, user_data);
}

void sinxos_obj_dump_tree(sinxos_obj_t * start_obj)
{
    if(start_obj == NULL) {
        sinxos_display_t * disp = sinxos_display_get_next(NULL);
        while(disp) {
            uint32_t i;
            for(i = 0; i < disp->screen_cnt; i++) {
                dump_tree_core(disp->screens[i], 0);
            }
            disp = sinxos_display_get_next(disp);
        }
    }
    else {
        dump_tree_core(start_obj, 0);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_obj_delete_async_cb(void * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_delete(obj);
}

static void obj_delete_core(sinxos_obj_t * obj)
{
    if(obj->is_deleting)
        return;

    obj->is_deleting = true;

    /*Let the user free the resources used in `GUI_EVENT_DELETE`*/
    bool res = sinxos_obj_send_event(obj, GUI_EVENT_DELETE, NULL);
    if(res == false) {
        obj->is_deleting = false;
        return;
    }

    /*Clean registered event_cb*/
    if(obj->spec_attr) sinxos_event_remove_all(&(obj->spec_attr->event_list));

    /*Recursively delete the children*/
    sinxos_obj_t * child = sinxos_obj_get_child(obj, 0);
    while(child) {
        obj_delete_core(child);
        child = sinxos_obj_get_child(obj, 0);
    }

    sinxos_group_t * group = sinxos_obj_get_group(obj);

    /*Reset all input devices if the object to delete is used*/
    sinxos_indev_t * indev = sinxos_indev_get_next(NULL);
    while(indev) {
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(indev);
        if(indev_type == SINXOS_INDEV_TYPE_POINTER || indev_type == SINXOS_INDEV_TYPE_BUTTON) {
            if(indev->pointer.act_obj == obj || indev->pointer.last_obj == obj || indev->pointer.scroll_obj == obj) {
                sinxos_indev_reset(indev, obj);
            }
            if(indev->pointer.last_pressed == obj) {
                indev->pointer.last_pressed = NULL;
            }
        }

        if(indev->group == group && obj == sinxos_indev_get_active_obj()) {
            sinxos_indev_reset(indev, obj);
        }
        indev = sinxos_indev_get_next(indev);
    }

    /*Delete all pending async del-s*/
    bool async_cancel_res = true;
    while(async_cancel_res == true) {
        async_cancel_res = sinxos_async_call_cancel(sinxos_obj_delete_async_cb, obj);
    }

    /*All children deleted. Now clean up the object specific data*/
    _sinxos_obj_destruct(obj);

    /*Remove the screen for the screen list*/
    if(obj->parent == NULL) {
        sinxos_display_t * disp = sinxos_obj_get_display(obj);
        uint32_t i;
        /*Find the screen in the list*/
        for(i = 0; i < disp->screen_cnt; i++) {
            if(disp->screens[i] == obj) break;
        }

        uint32_t id = i;
        for(i = id; i < disp->screen_cnt - 1; i++) {
            disp->screens[i] = disp->screens[i + 1];
        }
        disp->screen_cnt--;
        disp->screens = realloc(disp->screens, disp->screen_cnt * sizeof(sinxos_obj_t *));
    }
    /*Remove the object from the child list of its parent*/
    else {
        int32_t id = sinxos_obj_get_index(obj);
        uint16_t i;
        for(i = id; i < obj->parent->spec_attr->child_cnt - 1; i++) {
            obj->parent->spec_attr->children[i] = obj->parent->spec_attr->children[i + 1];
        }
        obj->parent->spec_attr->child_cnt--;
        obj->parent->spec_attr->children = realloc(obj->parent->spec_attr->children,
                                                      obj->parent->spec_attr->child_cnt * sizeof(sinxos_obj_t *));
    }

    /*Free the object itself*/
    free(obj);
}

static sinxos_obj_tree_walk_res_t walk_core(sinxos_obj_t * obj, sinxos_obj_tree_walk_cb_t cb, void * user_data)
{
    sinxos_obj_tree_walk_res_t res = SINXOS_OBJ_TREE_WALK_NEXT;

    if(obj == NULL) {
        sinxos_display_t * disp = sinxos_display_get_next(NULL);
        while(disp) {
            uint32_t i;
            for(i = 0; i < disp->screen_cnt; i++) {
                walk_core(disp->screens[i], cb, user_data);
            }
            disp = sinxos_display_get_next(disp);
        }
        return SINXOS_OBJ_TREE_WALK_END;    /*The value doesn't matter as it wasn't called recursively*/
    }

    res = cb(obj, user_data);

    if(res == SINXOS_OBJ_TREE_WALK_END) return SINXOS_OBJ_TREE_WALK_END;

    if(res != SINXOS_OBJ_TREE_WALK_SKIP_CHILDREN) {
        uint32_t i;
        for(i = 0; i < sinxos_obj_get_child_count(obj); i++) {
            res = walk_core(sinxos_obj_get_child(obj, i), cb, user_data);
            if(res == SINXOS_OBJ_TREE_WALK_END) return SINXOS_OBJ_TREE_WALK_END;
        }
    }
    return SINXOS_OBJ_TREE_WALK_NEXT;
}

static sinxos_obj_tree_walk_res_t dump_tree_core(sinxos_obj_t * obj, int32_t depth)
{
    sinxos_obj_tree_walk_res_t res;

#ifdef CONFIG_USE_LOG
    const char * id;

#ifdef CONFIG_USE_OBJ_ID
    char buf[OBJ_DUMP_STRING_LEN];
    id = sinxos_obj_stringify_id(obj, buf, sizeof(buf));
    if(id == NULL) id = "obj0";
#else
    id = "obj0";
#endif

    /*id of `obj0` is an invalid id for builtin id*/
    SINXOS_LOG_USER("parent:%p, obj:%p, id:%s;", (void *)(obj ? obj->parent : NULL), (void *)obj, id);
#endif /*CONFIG_USE_LOG*/

    if(obj && obj->spec_attr && obj->spec_attr->child_cnt) {
        for(uint32_t i = 0; i < obj->spec_attr->child_cnt; i++) {
            res = dump_tree_core(sinxos_obj_get_child(obj, i), depth + 1);
            if(res == SINXOS_OBJ_TREE_WALK_END)
                break;
        }
        return SINXOS_OBJ_TREE_WALK_NEXT;
    }
    else {
        return SINXOS_OBJ_TREE_WALK_END;
    }
}

static sinxos_obj_t * sinxos_obj_get_first_not_deleting_child(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(obj->spec_attr == NULL) return NULL;

    int32_t i;
    int32_t cnt = (int32_t)obj->spec_attr->child_cnt;
    for(i = 0; i < cnt; i++) {
        if(!obj->spec_attr->children[i]->is_deleting) {
            return obj->spec_attr->children[i];
        }
    }

    return NULL;
}
