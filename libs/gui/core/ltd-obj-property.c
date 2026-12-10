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

#include "sinxos/gui/core/ltd-obj-property.h"
#include "sinxos/string.h"
#include "sinxos/log/ltd-log.h"
#include "sinxos/gui/core/ltd-obj.h"

#ifdef CONFIG_USE_OBJ_PROPERTY


typedef void (*ltd_property_set_int_t)(ltd_obj_t *, int32_t);
typedef void (*ltd_property_set_pointer_t)(ltd_obj_t *, const void *);
typedef void (*ltd_property_set_color_t)(ltd_obj_t *, ltd_color_t);
typedef bool (*ltd_property_setter_t)(ltd_obj_t *, ltd_prop_id_t, const ltd_property_t *);

typedef int32_t (*ltd_property_get_int_t)(const ltd_obj_t *);
typedef void * (*ltd_property_get_pointer_t)(const ltd_obj_t *);
typedef ltd_color_t (*ltd_property_get_color_t)(const ltd_obj_t *);
typedef bool (*ltd_property_getter_t)(const ltd_obj_t *, ltd_prop_id_t, ltd_property_t *);

/**********************
 *  STATIC PROTOTYPES
 **********************/

static bool obj_property(ltd_obj_t * obj, ltd_prop_id_t id, ltd_property_t * value, bool set);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool ltd_obj_set_property(ltd_obj_t * obj, const ltd_property_t * value)
{
    assert(obj && value);

    if(value->id == LTD_PROPERTY_ID_INVALID) {
        LTD_LOG_WARN("invalid property id set to %p\n", obj);
        return false;
    }

    if(value->id < LTD_PROPERTY_ID_START) {
        ltd_obj_set_local_style_prop(obj, value->id, value->_style, 0);
        return true;
    }

    return obj_property(obj, value->id, (ltd_property_t *)value, true);
}

bool ltd_obj_set_properties(ltd_obj_t * obj, const ltd_property_t * value, uint32_t count)
{
    for(uint32_t i = 0; i < count; i++) {
        bool result = ltd_obj_set_property(obj, &value[i]);
        if(result != true) {
            return result;
        }
    }

    return true;
}

ltd_property_t ltd_obj_get_property(ltd_obj_t * obj, ltd_prop_id_t id)
{
    bool result;
    ltd_property_t value;

    if(id == LTD_PROPERTY_ID_INVALID) {
        LTD_LOG_WARN("invalid property id to get from %p\n", obj);
        value.id = 0;
        value.num = 0;
        return value;
    }

    if(id < LTD_PROPERTY_ID_START) {
        ltd_obj_get_local_style_prop(obj, id, &value._style, 0);
        value.id = id;
        return value;
    }

    result = obj_property(obj, id, &value, false);
    if(result != true)
        value.id = 0;

    return value;
}

static bool obj_property(ltd_obj_t * obj, ltd_prop_id_t id, ltd_property_t * value, bool set)
{
    const ltd_property_ops_t * properties;
    const ltd_property_ops_t * prop;

    const ltd_obj_class_t * clz;
    uint32_t index = LTD_PROPERTY_ID_INDEX(id);

    for(clz = obj->class_p ; clz; clz = clz->base_class) {
        properties = clz->properties;
        if(properties == NULL) {
            /* try base class*/
            continue;
        }

        if(id != LTD_PROPERTY_ID_ANY && (index < clz->prop_index_start || index > clz->prop_index_end)) {
            /* try base class*/
            continue;
        }

        /*Check if there's setter available for this class*/
        for(uint32_t i = 0; i < clz->properties_count; i++) {
            prop = &properties[i];

            /*pass id and value directly to widget's property method*/
            if(prop->id == LTD_PROPERTY_ID_ANY) {
                value->id = prop->id;
                if(set) return ((ltd_property_setter_t)prop->setter)(obj, id, value);
                else return ((ltd_property_getter_t)prop->getter)(obj, id, value);
            }

            /*Not this id, check next*/
            if(prop->id != id)
                continue;

            /*id matched but we got null pointer to functions*/
            if(set ? prop->setter == NULL : prop->getter == NULL) {
                LTD_LOG_WARN("null %s provided, id: %d\n", set ? "setter" : "getter", id);
                return false;
            }

            /*Update value id if it's a read*/
            if(!set) value->id = prop->id;

            switch(LTD_PROPERTY_ID_TYPE(prop->id)) {
                case LTD_PROPERTY_TYPE_INT:
                    if(set)((ltd_property_set_int_t)(prop->setter))(obj, value->num);
                    else value->num = ((ltd_property_get_int_t)(prop->getter))(obj);
                    break;
                case LTD_PROPERTY_TYPE_POINTER:
                case LTD_PROPERTY_TYPE_IMGSRC:
                    if(set)((ltd_property_set_pointer_t)(prop->setter))(obj, value->ptr);
                    else value->ptr = ((ltd_property_get_pointer_t)(prop->getter))(obj);
                    break;
                case LTD_PROPERTY_TYPE_COLOR:
                    if(set)((ltd_property_set_color_t)prop->setter)(obj, value->color);
                    else value->color = ((ltd_property_get_color_t)(prop->getter))(obj);
                    break;
                default:
                    LTD_LOG_WARN("unknown property id: 0x%08x\n", prop->id);
                    return false;
                    break;
            }

            return true;
        }

        /*If no setter found, try base class then*/
    }

    LTD_LOG_WARN("unknown property id: 0x%08x\n", id);
    return false;
}

#endif /*CONFIG_USE_OBJ_PROPERTY*/
