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
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "sinxos/gui/core/misc/ltd-color.h"
#include "sinxos/gui/core/misc/ltd-style.h"


/*All possible property value types*/
#define LTD_PROPERTY_TYPE_INVALID        0   /*Use default 0 as invalid to detect program outliers*/
#define LTD_PROPERTY_TYPE_INT            1   /*int32_t type*/
#define LTD_PROPERTY_TYPE_PRECISE        2   /*ltd_value_precise_t, int32_t or float depending on CONFIG_HAVE_FLOAT*/
#define LTD_PROPERTY_TYPE_COLOR          3   /*ARGB8888 type*/
#define LTD_PROPERTY_TYPE_POINTER        4   /*void * pointer*/
#define LTD_PROPERTY_TYPE_IMGSRC         5   /*Special pointer for image*/


#define LTD_PROPERTY_ID(clz, name, type, index)    LTD_PROPERTY_## clz ##_##name = (LTD_PROPERTY_## clz ##_START + (index)) | ((type) << 28)

#define LTD_PROPERTY_ID_TYPE(id) ((id) >> 28)
#define LTD_PROPERTY_ID_INDEX(id) ((id) & 0xfffffff)

/*Set properties from an array of ltd_property_t*/
#define LTD_OBJ_SET_PROPERTY_ARRAY(obj, array) ltd_obj_set_properties(obj, array, sizeof(array)/sizeof(array[0]))

/**
 * Group of predefined widget ID start value.
 */
enum {
    LTD_PROPERTY_ID_INVALID = 0,

    /*ID 0 to 0xff are style ID, check ltd_style_prop_t*/
    LTD_PROPERTY_ID_START = 0x100, /*ID little than 0xff is style ID*/

    /* lv_obj.c */
    LTD_PROPERTY_OBJ_START = 1000,

    /* lv_image.c */
    LTD_PROPERTY_IMAGE_START = 1100,

    /*Special ID*/
    LTD_PROPERTY_ID_BUILTIN_LAST, /*Use it to extend ID and make sure it's unique and compile time determinant*/

    LTD_PROPERTY_ID_ANY = 0x7ffffffe, /*Special ID used by lvgl to intercept all setter/getter call.*/
};

typedef uint32_t ltd_prop_id_t;

struct _ltd_property_t{
    ltd_prop_id_t id;
    union {
        int32_t num;                /**< Number integer number (opacity, enums, booleans or "normal" numbers)*/
        const void * ptr;           /**< Constant pointers  (font, cone text, etc)*/
        ltd_color_t color;           /**< Colors*/
        ltd_value_precise_t precise; /**< float or int for precise value*/
        ltd_style_value_t _style;    /**< A place holder for style value which is same as property value.*/
    };
};

typedef struct {
    ltd_prop_id_t id;

    void * setter;
    void * getter;
} ltd_property_ops_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/*=====================
 * Setter functions
 *====================*/

/**
 * Set widget property value.
 * @param obj       pointer to an object
 * @param id        ID of which property
 * @param value     The property value to set
 * @return          return true if success
 */
bool ltd_obj_set_property(ltd_obj_t * obj, const ltd_property_t * value);

bool ltd_obj_set_properties(ltd_obj_t * obj, const ltd_property_t * value, uint32_t count);

/*=====================
 * Getter functions
 *====================*/

/**
 * Read property value from object
 * @param obj       pointer to an object
 * @param id        ID of which property
 * @param value     pointer to a buffer to store the value
 * @return ? to be discussed, true or false
 */
ltd_property_t ltd_obj_get_property(ltd_obj_t * obj, ltd_prop_id_t id);


#ifdef __cplusplus
} /*extern "C"*/
#endif
