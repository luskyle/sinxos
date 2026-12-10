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


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/sinxos-obj-property.h"


typedef enum {
    SINXOS_OBJ_CLASS_EDITABLE_INHERIT,      /**< Check the base class. Must have 0 value to let zero initialized class inherit*/
    SINXOS_OBJ_CLASS_EDITABLE_TRUE,
    SINXOS_OBJ_CLASS_EDITABLE_FALSE,
} sinxos_obj_class_editable_t;

typedef enum {
    SINXOS_OBJ_CLASS_GROUP_DEF_INHERIT,      /**< Check the base class. Must have 0 value to let zero initialized class inherit*/
    SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    SINXOS_OBJ_CLASS_GROUP_DEF_FALSE,
} sinxos_obj_class_group_def_t;

typedef enum {
    SINXOS_OBJ_CLASS_THEME_INHERITABLE_FALSE,    /**< Do not inherit theme from base class. */
    SINXOS_OBJ_CLASS_THEME_INHERITABLE_TRUE,
} sinxos_obj_class_theme_inheritable_t;

typedef void (*sinxos_obj_class_event_cb_t)(sinxos_obj_class_t * class_p, sinxos_event_t * e);

/**
 * Describe the common methods of every object.
 * Similar to a C++ class.
 */
struct _sinxos_obj_class_t {
    const sinxos_obj_class_t * base_class;
    /*class_p is the final class while obj->class_p is the class currently being [de]constructed.*/
    void (*constructor_cb)(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
    void (*destructor_cb)(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);

    /*class_p is the class in which event is being processed.*/
    void (*event_cb)(const sinxos_obj_class_t * class_p, sinxos_event_t * e);  /**< Widget type specific event function*/

#ifdef CONFIG_USE_OBJ_PROPERTY
    uint32_t prop_index_start;
    uint32_t prop_index_end;
    const sinxos_property_ops_t * properties;
    uint32_t properties_count;
#endif

    void * user_data;
    const char * name;
    int32_t width_def;
    int32_t height_def;
    uint32_t editable : 2;             /**< Value from ::sinxos_obj_class_editable_t*/
    uint32_t group_def : 2;            /**< Value from ::sinxos_obj_class_group_def_t*/
    uint32_t instance_size : 16;
    uint32_t theme_inheritable : 1;    /**< Value from ::sinxos_obj_class_theme_inheritable_t*/
};

/**
 * Create an object form a class descriptor
 * @param class_p   pointer to a class
 * @param parent    pointer to an object where the new object should be created
 * @return          pointer to the created object
 */
sinxos_obj_t* sinxos_obj_class_create_obj(const sinxos_obj_class_t * class_p, sinxos_obj_t * parent);

void sinxos_obj_class_init_obj(sinxos_obj_t * obj);

void _sinxos_obj_destruct(sinxos_obj_t * obj);

bool sinxos_obj_is_editable(sinxos_obj_t * obj);

bool sinxos_obj_is_group_def(sinxos_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif

