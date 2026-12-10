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
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-style.h"


/*All possible property value types*/
#define SINXOS_PROPERTY_TYPE_INVALID        0   /*Use default 0 as invalid to detect program outliers*/
#define SINXOS_PROPERTY_TYPE_INT            1   /*int32_t type*/
#define SINXOS_PROPERTY_TYPE_PRECISE        2   /*sinxos_value_precise_t, int32_t or float depending on CONFIG_HAVE_FLOAT*/
#define SINXOS_PROPERTY_TYPE_COLOR          3   /*ARGB8888 type*/
#define SINXOS_PROPERTY_TYPE_POINTER        4   /*void * pointer*/
#define SINXOS_PROPERTY_TYPE_IMGSRC         5   /*Special pointer for image*/


#define SINXOS_PROPERTY_ID(clz, name, type, index)    SINXOS_PROPERTY_## clz ##_##name = (SINXOS_PROPERTY_## clz ##_START + (index)) | ((type) << 28)

#define SINXOS_PROPERTY_ID_TYPE(id) ((id) >> 28)
#define SINXOS_PROPERTY_ID_INDEX(id) ((id) & 0xfffffff)

/*Set properties from an array of sinxos_property_t*/
#define SINXOS_OBJ_SET_PROPERTY_ARRAY(obj, array) sinxos_obj_set_properties(obj, array, sizeof(array)/sizeof(array[0]))

/**
 * Group of predefined widget ID start value.
 */
enum {
    SINXOS_PROPERTY_ID_INVALID = 0,

    /*ID 0 to 0xff are style ID, check sinxos_style_prop_t*/
    SINXOS_PROPERTY_ID_START = 0x100, /*ID little than 0xff is style ID*/

    /* lv_obj.c */
    SINXOS_PROPERTY_OBJ_START = 1000,

    /* lv_image.c */
    SINXOS_PROPERTY_IMAGE_START = 1100,

    /*Special ID*/
    SINXOS_PROPERTY_ID_BUILTIN_LAST, /*Use it to extend ID and make sure it's unique and compile time determinant*/

    SINXOS_PROPERTY_ID_ANY = 0x7ffffffe, /*Special ID used by lvgl to intercept all setter/getter call.*/
};

typedef uint32_t sinxos_prop_id_t;

struct _sinxos_property_t{
    sinxos_prop_id_t id;
    union {
        int32_t num;                /**< Number integer number (opacity, enums, booleans or "normal" numbers)*/
        const void * ptr;           /**< Constant pointers  (font, cone text, etc)*/
        sinxos_color_t color;           /**< Colors*/
        sinxos_value_precise_t precise; /**< float or int for precise value*/
        sinxos_style_value_t _style;    /**< A place holder for style value which is same as property value.*/
    };
};

typedef struct {
    sinxos_prop_id_t id;

    void * setter;
    void * getter;
} sinxos_property_ops_t;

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
bool sinxos_obj_set_property(sinxos_obj_t * obj, const sinxos_property_t * value);

bool sinxos_obj_set_properties(sinxos_obj_t * obj, const sinxos_property_t * value, uint32_t count);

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
sinxos_property_t sinxos_obj_get_property(sinxos_obj_t * obj, sinxos_prop_id_t id);


#ifdef __cplusplus
} /*extern "C"*/
#endif
