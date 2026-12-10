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

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"
#include "sinxos/gui/core/misc/ltd-area.h"
#include "sinxos/gui/core/ltd-obj-property.h"


typedef enum {
    LTD_OBJ_CLASS_EDITABLE_INHERIT,      /**< Check the base class. Must have 0 value to let zero initialized class inherit*/
    LTD_OBJ_CLASS_EDITABLE_TRUE,
    LTD_OBJ_CLASS_EDITABLE_FALSE,
} ltd_obj_class_editable_t;

typedef enum {
    LTD_OBJ_CLASS_GROUP_DEF_INHERIT,      /**< Check the base class. Must have 0 value to let zero initialized class inherit*/
    LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    LTD_OBJ_CLASS_GROUP_DEF_FALSE,
} ltd_obj_class_group_def_t;

typedef enum {
    LTD_OBJ_CLASS_THEME_INHERITABLE_FALSE,    /**< Do not inherit theme from base class. */
    LTD_OBJ_CLASS_THEME_INHERITABLE_TRUE,
} ltd_obj_class_theme_inheritable_t;

typedef void (*ltd_obj_class_event_cb_t)(ltd_obj_class_t * class_p, ltd_event_t * e);

/**
 * Describe the common methods of every object.
 * Similar to a C++ class.
 */
struct _ltd_obj_class_t {
    const ltd_obj_class_t * base_class;
    /*class_p is the final class while obj->class_p is the class currently being [de]constructed.*/
    void (*constructor_cb)(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
    void (*destructor_cb)(const ltd_obj_class_t * class_p, ltd_obj_t * obj);

    /*class_p is the class in which event is being processed.*/
    void (*event_cb)(const ltd_obj_class_t * class_p, ltd_event_t * e);  /**< Widget type specific event function*/

#ifdef CONFIG_USE_OBJ_PROPERTY
    uint32_t prop_index_start;
    uint32_t prop_index_end;
    const ltd_property_ops_t * properties;
    uint32_t properties_count;
#endif

    void * user_data;
    const char * name;
    int32_t width_def;
    int32_t height_def;
    uint32_t editable : 2;             /**< Value from ::ltd_obj_class_editable_t*/
    uint32_t group_def : 2;            /**< Value from ::ltd_obj_class_group_def_t*/
    uint32_t instance_size : 16;
    uint32_t theme_inheritable : 1;    /**< Value from ::ltd_obj_class_theme_inheritable_t*/
};

/**
 * Create an object form a class descriptor
 * @param class_p   pointer to a class
 * @param parent    pointer to an object where the new object should be created
 * @return          pointer to the created object
 */
ltd_obj_t* ltd_obj_class_create_obj(const ltd_obj_class_t * class_p, ltd_obj_t * parent);

void ltd_obj_class_init_obj(ltd_obj_t * obj);

void _ltd_obj_destruct(ltd_obj_t * obj);

bool ltd_obj_is_editable(ltd_obj_t * obj);

bool ltd_obj_is_group_def(ltd_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif

