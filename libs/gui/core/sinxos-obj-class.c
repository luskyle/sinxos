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


#include "sinxos/gui/styles/sinxos-theme.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


#define MY_CLASS &sinxos_obj_class

static void sinxos_obj_construct(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static uint32_t get_instance_size(const sinxos_obj_class_t * class_p);


sinxos_obj_t * sinxos_obj_class_create_obj(const sinxos_obj_class_t * class_p, sinxos_obj_t * parent)
{
    SINXOS_TRACE_OBJ_CREATE("Creating object with %p class on %p parent", (void *)class_p, (void *)parent);
    uint32_t s = get_instance_size(class_p);
    sinxos_obj_t * obj = calloc(1, s);
    if(obj == NULL) return NULL;
    obj->class_p = class_p;
    obj->parent = parent;

    /*Create a screen*/
    if(parent == NULL) {
        SINXOS_TRACE_OBJ_CREATE("creating a screen");
        sinxos_display_t * disp = sinxos_display_get_default();
        if(!disp) {
            SINXOS_LOG_WARN("No display created yet. No place to assign the new screen");
            free(obj);
            return NULL;
        }

        if(disp->screens == NULL) {
            disp->screen_cnt = 0;
        }

        disp->screen_cnt++;
        disp->screens = realloc(disp->screens, sizeof(sinxos_obj_t *) * disp->screen_cnt);
        disp->screens[disp->screen_cnt - 1] = obj;

        /*Set coordinates to full screen size*/
        obj->coords.x1 = 0;
        obj->coords.y1 = 0;
        obj->coords.x2 = sinxos_display_get_horizontal_resolution(NULL) - 1;
        obj->coords.y2 = sinxos_display_get_vertical_resolution(NULL) - 1;
    }
    /*Create a normal object*/
    else {
        SINXOS_TRACE_OBJ_CREATE("creating normal object");
        SINXOS_ASSERT_OBJ(parent, MY_CLASS);
        if(parent->spec_attr == NULL) {
            sinxos_obj_allocate_spec_attr(parent);
        }

        parent->spec_attr->child_cnt++;
        parent->spec_attr->children = realloc(parent->spec_attr->children,
                                                 sizeof(sinxos_obj_t *) * parent->spec_attr->child_cnt);
        parent->spec_attr->children[parent->spec_attr->child_cnt - 1] = obj;
    }

    return obj;
}

void sinxos_obj_class_init_obj(sinxos_obj_t * obj)
{
    sinxos_obj_mark_layout_as_dirty(obj);
    sinxos_obj_enable_style_refresh(false);

    sinxos_theme_apply(obj);
    sinxos_obj_construct(obj->class_p, obj);

    sinxos_obj_enable_style_refresh(true);
    sinxos_obj_refresh_style(obj, SINXOS_PART_ANY, SINXOS_STYLE_PROP_ANY);

    sinxos_obj_refresh_self_size(obj);

    sinxos_group_t * def_group = sinxos_group_get_default();
    if(def_group && sinxos_obj_is_group_def(obj)) {
        sinxos_group_add_obj(def_group, obj);
    }

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(parent) {
        /*Call the ancestor's event handler to the parent to notify it about the new child.
         *Also triggers layout update*/
        sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, obj);
        sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CREATED, obj);

        /*Invalidate the area if not screen created*/
        sinxos_obj_invalidate(obj);
    }
}

void _sinxos_obj_destruct(sinxos_obj_t * obj)
{
    if(obj->class_p->destructor_cb) obj->class_p->destructor_cb(obj->class_p, obj);

    if(obj->class_p->base_class) {
        /*Don't let the descendant methods run during destructing the ancestor type*/
        obj->class_p = obj->class_p->base_class;

        /*Call the base class's destructor too*/
        _sinxos_obj_destruct(obj);
    }
}

bool sinxos_obj_is_editable(sinxos_obj_t * obj)
{
    const sinxos_obj_class_t * class_p = obj->class_p;

    /*Find a base in which editable is set*/
    while(class_p && class_p->editable == SINXOS_OBJ_CLASS_EDITABLE_INHERIT) class_p = class_p->base_class;

    if(class_p == NULL) return false;

    return class_p->editable == SINXOS_OBJ_CLASS_EDITABLE_TRUE;
}

bool sinxos_obj_is_group_def(sinxos_obj_t * obj)
{
    const sinxos_obj_class_t * class_p = obj->class_p;

    /*Find a base in which group_def is set*/
    while(class_p && class_p->group_def == SINXOS_OBJ_CLASS_GROUP_DEF_INHERIT) class_p = class_p->base_class;

    if(class_p == NULL) return false;

    return class_p->group_def == SINXOS_OBJ_CLASS_GROUP_DEF_TRUE;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_obj_construct(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    if(obj->class_p->base_class) {
        const sinxos_obj_class_t * original_class_p = obj->class_p;

        /*Don't let the descendant methods run during constructing the ancestor type*/
        obj->class_p = obj->class_p->base_class;

        /*Construct the base first*/
        sinxos_obj_construct(class_p, obj);

        /*Restore the original class*/
        obj->class_p = original_class_p;
    }

    if(obj->class_p->constructor_cb) obj->class_p->constructor_cb(class_p, obj);
}

static uint32_t get_instance_size(const sinxos_obj_class_t * class_p)
{
    /*Find a base in which instance size is set*/
    const sinxos_obj_class_t * base = class_p;
    while(base && base->instance_size == 0) base = base->base_class;

    if(base == NULL) return 0;  /*Never happens: set at least in `sinxos_obj` class*/

    return base->instance_size;
}
