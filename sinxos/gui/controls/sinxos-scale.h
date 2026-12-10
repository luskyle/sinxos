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
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/controls/ltd-line.h"
#include "sinxos/gui/controls/ltd-image.h"


/**Default value of total minor ticks. */
#define LTD_SCALE_TOTAL_TICK_COUNT_DEFAULT (11U)
LTD_EXPORT_CONST_INT(LTD_SCALE_TOTAL_TICK_COUNT_DEFAULT);

/**Default value of major tick every nth ticks. */
#define LTD_SCALE_MAJOR_TICK_EVERY_DEFAULT (5U)
LTD_EXPORT_CONST_INT(LTD_SCALE_MAJOR_TICK_EVERY_DEFAULT);

/**Default value of scale label enabled. */
#define LTD_SCALE_LABEL_ENABLED_DEFAULT (1U)
LTD_EXPORT_CONST_INT(LTD_SCALE_LABEL_ENABLED_DEFAULT);


/**
 * Scale mode
 */
enum {
    LTD_SCALE_MODE_HORIZONTAL_TOP    = 0x00U,
    LTD_SCALE_MODE_HORIZONTAL_BOTTOM = 0x01U,
    LTD_SCALE_MODE_VERTICAL_LEFT     = 0x02U,
    LTD_SCALE_MODE_VERTICAL_RIGHT    = 0x04U,
    LTD_SCALE_MODE_ROUND_INNER       = 0x08U,
    LTD_SCALE_MODE_ROUND_OUTER      = 0x10U,
    _LTD_SCALE_MODE_LAST
};
typedef uint32_t ltd_scale_mode_t;

typedef struct {
    ltd_style_t * main_style;
    ltd_style_t * indicator_style;
    ltd_style_t * items_style;
    int32_t minor_range;
    int32_t major_range;
    uint32_t first_tick_idx_in_section;
    uint32_t last_tick_idx_in_section;
    uint32_t first_tick_idx_is_major;
    uint32_t last_tick_idx_is_major;
    int32_t first_tick_in_section_width;
    int32_t last_tick_in_section_width;
    ltd_point_t first_tick_in_section;
    ltd_point_t last_tick_in_section;
} ltd_scale_section_t;

typedef struct {
    ltd_obj_t obj;
    ltd_ll_t section_ll;     /**< Linked list for the sections (stores ltd_scale_section_t)*/
    const char ** txt_src;
    ltd_scale_mode_t mode;
    int32_t range_min;
    int32_t range_max;
    uint32_t total_tick_count   : 15;
    uint32_t major_tick_every   : 15;
    uint32_t label_enabled      : 1;
    uint32_t post_draw          : 1;
    /* Round scale */
    uint32_t angle_range;
    int32_t rotation;
    /* Private properties */
    int32_t custom_label_cnt;
    int32_t last_tick_width;
    int32_t first_tick_width;
} ltd_scale_t;

 extern const ltd_obj_class_t ltd_scale_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create an scale object
 * @param parent    pointer to an object, it will be the parent of the new scale
 * @return          pointer to the created scale
 */
ltd_obj_t * ltd_scale_create(ltd_obj_t * parent);

/**
 * Set scale mode. See @ref ltd_scale_mode_t
 * @param obj       pointer the scale object
 * @param mode      the new scale mode
 */
void ltd_scale_set_mode(ltd_obj_t * obj, ltd_scale_mode_t mode);

/**
 * Set scale total tick count (including minor and major ticks)
 * @param obj       pointer the scale object
 * @param total_tick_count    New total tick count
 */
void ltd_scale_set_total_tick_count(ltd_obj_t * obj, uint32_t total_tick_count);

/**
 * Sets how often the major tick will be drawn
 * @param obj                 pointer the scale object
 * @param major_tick_every    the new count for major tick drawing
 */
void ltd_scale_set_major_tick_every(ltd_obj_t * obj, uint32_t major_tick_every);

/**
 * Sets label visibility
 * @param obj           pointer the scale object
 * @param show_label    true/false to enable tick label
 */
void ltd_scale_set_label_show(ltd_obj_t * obj, bool show_label);

/**
 * Set the minimal and maximal values on a scale
 * @param obj       pointer to a scale object
 * @param min       minimum value of the scale
 * @param max       maximum value of the scale
 */
void ltd_scale_set_range(ltd_obj_t * obj, int32_t min, int32_t max);

/**
 * Set properties specific to round scale
 * @param obj           pointer to a scale object
 * @param angle_range   the angular range of the scale
 */
void ltd_scale_set_angle_range(ltd_obj_t * obj, uint32_t angle_range);

/**
 * Set properties specific to round scale
 * @param obj       pointer to a scale object
 * @param rotation  the angular offset from the 3 o'clock position (clock-wise)
 */
void ltd_scale_set_rotation(ltd_obj_t * obj, int32_t rotation);

/**
 * Point the needle to the corresponding value through the line
 * @param obj              pointer to a scale object
 * @param needle_line      needle_line of the scale
 * @param needle_length    length of the needle
 *                         needle_length>0 needle_length=needle_length;
 *                         needle_length<0 needle_length=radius-|needle_length|;
 * @param value            needle to point to the corresponding value
 */
void ltd_scale_set_line_needle_value(ltd_obj_t * obj, ltd_obj_t * needle_line, int32_t needle_length, int32_t value);

/**
 * Point the needle to the corresponding value through the image,
   image must point to the right. E.g. -O------>
 * @param obj              pointer to a scale object
 * @param needle_img       needle_img of the scale
 * @param value            needle to point to the corresponding value
 */
void ltd_scale_set_image_needle_value(ltd_obj_t * obj, ltd_obj_t * needle_img, int32_t value);

/**
 * Set custom text source for major ticks labels
 * @param obj       pointer to a scale object
 * @param txt_src   pointer to an array of strings which will be display at major ticks
 */
void ltd_scale_set_text_src(ltd_obj_t * obj, const char * txt_src[]);

/**
 * Draw the scale after all the children are drawn
 * @param obj       pointer to a scale object
 * @param en        true: enable post draw
 */
void ltd_scale_set_post_draw(ltd_obj_t * obj, bool en);

/**
 * Add a section to the given scale
 * @param obj       pointer to a scale object
 * @return          pointer to the new section
 */
ltd_scale_section_t * ltd_scale_add_section(ltd_obj_t * obj);

/**
 * Set the range for the given scale section
 * @param section       pointer to a scale section object
 * @param minor_range   section new minor range
 * @param major_range   section new major range
 */
void ltd_scale_section_set_range(ltd_scale_section_t * section, int32_t minor_range, int32_t major_range);

/**
 * Set the style of the part for the given scale section
 * @param section   pointer to a scale section object
 * @param part      the part for the section, e.g. LTD_PART_INDICATOR
 * @param section_part_style Pointer to the section part style
 */
void ltd_scale_section_set_style(ltd_scale_section_t * section, uint32_t part, ltd_style_t * section_part_style);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get scale mode. See @ref ltd_scale_mode_t
 * @param obj   pointer the scale object
 * @return      Scale mode
 */
ltd_scale_mode_t ltd_scale_get_mode(ltd_obj_t * obj);

/**
 * Get scale total tick count (including minor and major ticks)
 * @param obj   pointer the scale object
 * @return      Scale total tick count
 */
int32_t ltd_scale_get_total_tick_count(ltd_obj_t * obj);

/**
 * Gets how often the major tick will be drawn
 * @param obj   pointer the scale object
 * @return      Scale major tick every count
 */
int32_t ltd_scale_get_major_tick_every(ltd_obj_t * obj);

/**
 * Gets label visibility
 * @param obj   pointer the scale object
 * @return      true if tick label is enabled, false otherwise
 */
bool ltd_scale_get_label_show(ltd_obj_t * obj);

/**
 * Get angle range of a round scale
 * @param obj   pointer to a scale object
 * @return      Scale angle_range
 */
uint32_t ltd_scale_get_angle_range(ltd_obj_t * obj);

/**
 * Get the min range for the given scale section
 * @param obj   pointer to a scale section object
 * @return      section minor range
 */
int32_t ltd_scale_get_range_min_value(ltd_obj_t * obj);

/**
 * Get the max range for the given scale section
 * @param obj   pointer to a scale section object
 * @return      section max range
 */
int32_t ltd_scale_get_range_max_value(ltd_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif
