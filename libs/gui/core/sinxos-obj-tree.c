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
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/ltd-display-private.h"
#include "sinxos/gui/core/misc/ltd-anim.h"
#include "sinxos/gui/core/misc/ltd-async.h"
#include "sinxos/gui/ltd-gui-global.h"
// #include "events/ltd-sdl-event.h"


#define MY_CLASS &ltd_obj_class
#define disp_ll_p &(LTD_GLOBAL_DEFAULT()->disp_ll)

#define OBJ_DUMP_STRING_LEN 128


static void ltd_obj_delete_async_cb(void * obj);
static void obj_delete_core(ltd_obj_t * obj);
static ltd_obj_tree_walk_res_t walk_core(ltd_obj_t * obj, ltd_obj_tree_walk_cb_t cb, void * user_data);
static ltd_obj_tree_walk_res_t dump_tree_core(ltd_obj_t * obj, int32_t depth);
static ltd_obj_t * ltd_obj_get_first_not_deleting_child(ltd_obj_t * obj);


void ltd_obj_delete(ltd_obj_t * obj)
{
    if(obj->is_deleting)
        return;

    LTD_LOG_TRACE("begin (delete %p)", (void *)obj);
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_obj_invalidate(obj);

    ltd_obj_t * par = ltd_obj_get_parent(obj);

    ltd_display_t * disp = NULL;
    bool act_screen_del = false;
    if(par == NULL) {
        disp = ltd_obj_get_display(obj);
        if(!disp) return;   /*Shouldn't happen*/
        if(disp->act_scr == obj) act_screen_del = true;
    }

    obj_delete_core(obj);

    /*Call the ancestor's event handler to the parent to notify it about the child delete*/
    if(par && !par->is_deleting) {
        ltd_obj_scrollbar_invalidate(par);
        ltd_obj_send_event(par, GUI_EVENT_CHILD_CHANGED, NULL);
        ltd_obj_send_event(par, GUI_EVENT_CHILD_DELETED, NULL);
    }

    /*Handle if the active screen was deleted*/
    if(act_screen_del) {
        LTD_LOG_WARN("the active screen was deleted");
        disp->act_scr = NULL;
    }

    LTD_LOG_TRACE("finished (delete %p)", (void *)obj);
}

void ltd_obj_clean(ltd_obj_t * obj)
{
    LTD_LOG_TRACE("begin (clean %p)", (void *)obj);
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_invalidate(obj);

    uint32_t cnt = ltd_obj_get_child_count(obj);
    ltd_obj_t * child = ltd_obj_get_first_not_deleting_child(obj);
    while(child) {
        obj_delete_core(child);
        child = ltd_obj_get_first_not_deleting_child(obj);
    }
    /*Just to remove scroll animations if any*/
    ltd_obj_scroll_to(obj, 0, 0, LTD_ANIM_OFF);
    if(obj->spec_attr) {
        obj->spec_attr->scroll.x = 0;
        obj->spec_attr->scroll.y = 0;
    }

    if(ltd_obj_get_child_count(obj) < cnt) {
        ltd_obj_send_event(obj, GUI_EVENT_CHILD_CHANGED, NULL);
        ltd_obj_send_event(obj, GUI_EVENT_CHILD_DELETED, NULL);
    }

#ifdef CONFIG_USE_SDL
    ltd_sdl_event event = {
        .code = GUI_EVENT_TYPE_CLEAN,
        .data1 = NULL
    };
    ltd_sdl_event_send(&event);
#endif

    LTD_LOG_TRACE("finished (clean %p)", (void *)obj);
}

void ltd_obj_delete_delayed(ltd_obj_t * obj, uint32_t delay_ms)
{
    ltd_anim_t a;
    ltd_anim_init(&a);
    ltd_anim_set_var(&a, obj);
    ltd_anim_set_exec_cb(&a, NULL);
    ltd_anim_set_duration(&a, 1);
    ltd_anim_set_delay(&a, delay_ms);
    ltd_anim_set_completed_cb(&a, ltd_obj_delete_anim_completed_cb);
    ltd_anim_start(&a);
}

void ltd_obj_delete_anim_completed_cb(ltd_anim_t * a)
{
    ltd_obj_delete(a->var);
}

void ltd_obj_delete_async(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_async_call(ltd_obj_delete_async_cb, obj);
}

void ltd_obj_set_parent(ltd_obj_t * obj, ltd_obj_t * parent)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    LTD_ASSERT_OBJ(parent, MY_CLASS);

    if(obj->parent == NULL) {
        LTD_LOG_WARN("Can't set the parent of a screen");
        return;
    }

    if(parent == NULL) {
        LTD_LOG_WARN("Can't set parent == NULL to an object");
        return;
    }

    ltd_obj_invalidate(obj);

    ltd_obj_allocate_spec_attr(parent);

    ltd_obj_t * old_parent = obj->parent;
    /*Remove the object from the old parent's child list*/
    int32_t i;
    for(i = ltd_obj_get_index(obj); i <= (int32_t)ltd_obj_get_child_count(old_parent) - 2; i++) {
        old_parent->spec_attr->children[i] = old_parent->spec_attr->children[i + 1];
    }
    old_parent->spec_attr->child_cnt--;
    if(old_parent->spec_attr->child_cnt) {
        old_parent->spec_attr->children = realloc(old_parent->spec_attr->children,
                                                     old_parent->spec_attr->child_cnt * (sizeof(ltd_obj_t *)));
    }
    else {
        free(old_parent->spec_attr->children);
        old_parent->spec_attr->children = NULL;
    }

    /*Add the child to the new parent as the last (newest child)*/
    parent->spec_attr->child_cnt++;
    parent->spec_attr->children = realloc(parent->spec_attr->children,
                                             parent->spec_attr->child_cnt * (sizeof(ltd_obj_t *)));
    parent->spec_attr->children[ltd_obj_get_child_count(parent) - 1] = obj;

    obj->parent = parent;

    /*Notify the original parent because one of its children is lost*/
    ltd_obj_scrollbar_invalidate(old_parent);
    ltd_obj_send_event(old_parent, GUI_EVENT_CHILD_CHANGED, obj);
    ltd_obj_send_event(old_parent, GUI_EVENT_CHILD_DELETED, NULL);

    /*Notify the new parent about the child*/
    ltd_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, obj);
    ltd_obj_send_event(parent, GUI_EVENT_CHILD_CREATED, NULL);

    ltd_obj_mark_layout_as_dirty(obj);

    ltd_obj_invalidate(obj);
}

void ltd_obj_move_to_index(ltd_obj_t * obj, int32_t index)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    /* Check parent validity */
    ltd_obj_t * parent = ltd_obj_get_parent(obj);
    if(!parent) {
        LTD_LOG_WARN("parent is NULL");
        return;
    }

    const uint32_t parent_child_count = ltd_obj_get_child_count(parent);
    /* old_index only can be 0 or greater, this point can not be reached if the parent is not null */
    const int32_t old_index = ltd_obj_get_index(obj);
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
    ltd_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, NULL);
    ltd_obj_invalidate(parent);
}

void ltd_obj_swap(ltd_obj_t * obj1, ltd_obj_t * obj2)
{
    LTD_ASSERT_OBJ(obj1, MY_CLASS);
    LTD_ASSERT_OBJ(obj2, MY_CLASS);

    ltd_obj_t * parent = ltd_obj_get_parent(obj1);
    ltd_obj_t * parent2 = ltd_obj_get_parent(obj2);

    uint_fast32_t index1 = ltd_obj_get_index(obj1);
    uint_fast32_t index2 = ltd_obj_get_index(obj2);

    ltd_obj_send_event(parent2, GUI_EVENT_CHILD_DELETED, obj2);
    ltd_obj_send_event(parent, GUI_EVENT_CHILD_DELETED, obj1);

    parent->spec_attr->children[index1] = obj2;
    obj2->parent = parent;

    parent2->spec_attr->children[index2] = obj1;
    obj1->parent = parent2;

    ltd_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, obj2);
    ltd_obj_send_event(parent, GUI_EVENT_CHILD_CREATED, obj2);
    ltd_obj_send_event(parent2, GUI_EVENT_CHILD_CHANGED, obj1);
    ltd_obj_send_event(parent2, GUI_EVENT_CHILD_CREATED, obj1);

    ltd_obj_invalidate(parent);

    if(parent != parent2) {
        ltd_obj_invalidate(parent2);
    }
    ltd_group_swap_obj(obj1, obj2);
}

ltd_obj_t * ltd_obj_get_screen(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    const ltd_obj_t * par = obj;
    const ltd_obj_t * act_par;

    do {
        act_par = par;
        par = ltd_obj_get_parent(act_par);
    } while(par != NULL);

    return (ltd_obj_t *)act_par;
}

ltd_display_t * ltd_obj_get_display(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    const ltd_obj_t * scr;

    if(obj->parent == NULL) scr = obj;  /*`obj` is a screen*/
    else scr = ltd_obj_get_screen(obj);  /*get the screen of `obj`*/

    ltd_display_t * d;
    ltd_ll_t * disp_head = disp_ll_p;
    LTD_LL_READ(disp_head, d) {
        uint32_t i;
        for(i = 0; i < d->screen_cnt; i++) {
            if(d->screens[i] == scr) return d;
        }
    }

    LTD_LOG_WARN("No screen found");
    return NULL;
}

ltd_obj_t * ltd_obj_get_parent(const ltd_obj_t * obj)
{
    if(obj == NULL) return NULL;
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    return obj->parent;
}

ltd_obj_t * ltd_obj_get_child(const ltd_obj_t * obj, int32_t idx)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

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

ltd_obj_t * ltd_obj_get_child_by_type(const ltd_obj_t * obj, int32_t idx, const ltd_obj_class_t * class_p)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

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

ltd_obj_t * ltd_obj_get_sibling(const ltd_obj_t * obj, int32_t idx)
{
    ltd_obj_t * parent = ltd_obj_get_parent(obj);
    int32_t sibling_idx = (int32_t)ltd_obj_get_index(obj) + idx;
    if(sibling_idx < 0) return NULL;

    return ltd_obj_get_child(parent, sibling_idx);
}

ltd_obj_t * ltd_obj_get_sibling_by_type(const ltd_obj_t * obj, int32_t idx, const ltd_obj_class_t * class_p)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_t * parent = ltd_obj_get_parent(obj);
    int32_t sibling_idx = (int32_t)ltd_obj_get_index_by_type(obj, class_p) + idx;
    if(sibling_idx < 0) return NULL;

    return ltd_obj_get_child(parent, sibling_idx);
}

uint32_t ltd_obj_get_child_count(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    if(obj->spec_attr == NULL) return 0;
    return obj->spec_attr->child_cnt;
}

uint32_t ltd_obj_get_child_count_by_type(const ltd_obj_t * obj, const ltd_obj_class_t * class_p)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    if(obj->spec_attr == NULL) return 0;

    uint32_t i;
    uint32_t cnt = 0;
    for(i = 0; i < obj->spec_attr->child_cnt; i++) {
        if(obj->spec_attr->children[i]->class_p == class_p) cnt++;
    }
    return cnt;
}

int32_t ltd_obj_get_index(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_t * parent = ltd_obj_get_parent(obj);
    if(parent == NULL) return -1;

    int32_t i = 0;
    for(i = 0; i < parent->spec_attr->child_cnt; i++) {
        if(parent->spec_attr->children[i] == obj) return i;
    }

    /*Shouldn't reach this point*/
    assert(0);
    return -1;
}

int32_t ltd_obj_get_index_by_type(const ltd_obj_t * obj, const ltd_obj_class_t * class_p)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_t * parent = ltd_obj_get_parent(obj);
    if(parent == NULL) return 0xFFFFFFFF;

    uint32_t i = 0;
    uint32_t idx = 0;
    for(i = 0; i < parent->spec_attr->child_cnt; i++) {
        ltd_obj_t * child = parent->spec_attr->children[i];
        if(child->class_p == class_p) {
            if(child == obj) return idx;
            idx++;
        }
    }

    /*Can happen if there was no children with the given type*/
    return -1;
}

void ltd_obj_tree_walk(ltd_obj_t * start_obj, ltd_obj_tree_walk_cb_t cb, void * user_data)
{
    walk_core(start_obj, cb, user_data);
}

void ltd_obj_dump_tree(ltd_obj_t * start_obj)
{
    if(start_obj == NULL) {
        ltd_display_t * disp = ltd_display_get_next(NULL);
        while(disp) {
            uint32_t i;
            for(i = 0; i < disp->screen_cnt; i++) {
                dump_tree_core(disp->screens[i], 0);
            }
            disp = ltd_display_get_next(disp);
        }
    }
    else {
        dump_tree_core(start_obj, 0);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_obj_delete_async_cb(void * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_delete(obj);
}

static void obj_delete_core(ltd_obj_t * obj)
{
    if(obj->is_deleting)
        return;

    obj->is_deleting = true;

    /*Let the user free the resources used in `GUI_EVENT_DELETE`*/
    bool res = ltd_obj_send_event(obj, GUI_EVENT_DELETE, NULL);
    if(res == false) {
        obj->is_deleting = false;
        return;
    }

    /*Clean registered event_cb*/
    if(obj->spec_attr) ltd_event_remove_all(&(obj->spec_attr->event_list));

    /*Recursively delete the children*/
    ltd_obj_t * child = ltd_obj_get_child(obj, 0);
    while(child) {
        obj_delete_core(child);
        child = ltd_obj_get_child(obj, 0);
    }

    ltd_group_t * group = ltd_obj_get_group(obj);

    /*Reset all input devices if the object to delete is used*/
    ltd_indev_t * indev = ltd_indev_get_next(NULL);
    while(indev) {
        ltd_indev_type_t indev_type = ltd_indev_get_type(indev);
        if(indev_type == LTD_INDEV_TYPE_POINTER || indev_type == LTD_INDEV_TYPE_BUTTON) {
            if(indev->pointer.act_obj == obj || indev->pointer.last_obj == obj || indev->pointer.scroll_obj == obj) {
                ltd_indev_reset(indev, obj);
            }
            if(indev->pointer.last_pressed == obj) {
                indev->pointer.last_pressed = NULL;
            }
        }

        if(indev->group == group && obj == ltd_indev_get_active_obj()) {
            ltd_indev_reset(indev, obj);
        }
        indev = ltd_indev_get_next(indev);
    }

    /*Delete all pending async del-s*/
    bool async_cancel_res = true;
    while(async_cancel_res == true) {
        async_cancel_res = ltd_async_call_cancel(ltd_obj_delete_async_cb, obj);
    }

    /*All children deleted. Now clean up the object specific data*/
    _ltd_obj_destruct(obj);

    /*Remove the screen for the screen list*/
    if(obj->parent == NULL) {
        ltd_display_t * disp = ltd_obj_get_display(obj);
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
        disp->screens = realloc(disp->screens, disp->screen_cnt * sizeof(ltd_obj_t *));
    }
    /*Remove the object from the child list of its parent*/
    else {
        int32_t id = ltd_obj_get_index(obj);
        uint16_t i;
        for(i = id; i < obj->parent->spec_attr->child_cnt - 1; i++) {
            obj->parent->spec_attr->children[i] = obj->parent->spec_attr->children[i + 1];
        }
        obj->parent->spec_attr->child_cnt--;
        obj->parent->spec_attr->children = realloc(obj->parent->spec_attr->children,
                                                      obj->parent->spec_attr->child_cnt * sizeof(ltd_obj_t *));
    }

    /*Free the object itself*/
    free(obj);
}

static ltd_obj_tree_walk_res_t walk_core(ltd_obj_t * obj, ltd_obj_tree_walk_cb_t cb, void * user_data)
{
    ltd_obj_tree_walk_res_t res = LTD_OBJ_TREE_WALK_NEXT;

    if(obj == NULL) {
        ltd_display_t * disp = ltd_display_get_next(NULL);
        while(disp) {
            uint32_t i;
            for(i = 0; i < disp->screen_cnt; i++) {
                walk_core(disp->screens[i], cb, user_data);
            }
            disp = ltd_display_get_next(disp);
        }
        return LTD_OBJ_TREE_WALK_END;    /*The value doesn't matter as it wasn't called recursively*/
    }

    res = cb(obj, user_data);

    if(res == LTD_OBJ_TREE_WALK_END) return LTD_OBJ_TREE_WALK_END;

    if(res != LTD_OBJ_TREE_WALK_SKIP_CHILDREN) {
        uint32_t i;
        for(i = 0; i < ltd_obj_get_child_count(obj); i++) {
            res = walk_core(ltd_obj_get_child(obj, i), cb, user_data);
            if(res == LTD_OBJ_TREE_WALK_END) return LTD_OBJ_TREE_WALK_END;
        }
    }
    return LTD_OBJ_TREE_WALK_NEXT;
}

static ltd_obj_tree_walk_res_t dump_tree_core(ltd_obj_t * obj, int32_t depth)
{
    ltd_obj_tree_walk_res_t res;

#ifdef CONFIG_USE_LOG
    const char * id;

#ifdef CONFIG_USE_OBJ_ID
    char buf[OBJ_DUMP_STRING_LEN];
    id = ltd_obj_stringify_id(obj, buf, sizeof(buf));
    if(id == NULL) id = "obj0";
#else
    id = "obj0";
#endif

    /*id of `obj0` is an invalid id for builtin id*/
    LTD_LOG_USER("parent:%p, obj:%p, id:%s;", (void *)(obj ? obj->parent : NULL), (void *)obj, id);
#endif /*CONFIG_USE_LOG*/

    if(obj && obj->spec_attr && obj->spec_attr->child_cnt) {
        for(uint32_t i = 0; i < obj->spec_attr->child_cnt; i++) {
            res = dump_tree_core(ltd_obj_get_child(obj, i), depth + 1);
            if(res == LTD_OBJ_TREE_WALK_END)
                break;
        }
        return LTD_OBJ_TREE_WALK_NEXT;
    }
    else {
        return LTD_OBJ_TREE_WALK_END;
    }
}

static ltd_obj_t * ltd_obj_get_first_not_deleting_child(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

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
