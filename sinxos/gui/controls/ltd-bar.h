#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/controls/ltd-text.h"


enum _ltd_bar_mode_t {
    LTD_BAR_MODE_NORMAL,
    LTD_BAR_MODE_SYMMETRICAL,
    LTD_BAR_MODE_RANGE
};

typedef uint8_t ltd_bar_mode_t;

typedef struct {
    ltd_obj_t * bar;
    int32_t anim_start;
    int32_t anim_end;
    int32_t anim_state;
} _ltd_bar_anim_t;

typedef struct {
    ltd_obj_t obj;
    int32_t cur_value;          /**< Current value of the bar*/
    int32_t min_value;          /**< Minimum value of the bar*/
    int32_t max_value;          /**< Maximum value of the bar*/
    int32_t start_value;        /**< Start value of the bar*/
    ltd_area_t indic_area;      /**< Save the indicator area. Might be used by derived types*/
    bool val_reversed;          /**< Whether value been reversed */
    _ltd_bar_anim_t cur_value_anim;
    _ltd_bar_anim_t start_value_anim;
    ltd_bar_mode_t mode : 2;     /**< Type of bar*/
} ltd_bar_t;

extern const ltd_obj_class_t ltd_bar_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a bar object
 * @param parent        pointer to an object, it will be the parent of the new bar
 * @return              pointer to the created bar
 */
ltd_obj_t * ltd_bar_create(ltd_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set a new value on the bar
 * @param obj           pointer to a bar object
 * @param value         new value
 * @param anim          LTD_ANIM_ON: set the value with an animation; LTD_ANIM_OFF: change the value immediately
 */
void ltd_bar_set_value(ltd_obj_t * obj, int32_t value, ltd_anim_enable_t anim);

/**
 * Set a new start value on the bar
 * @param obj             pointer to a bar object
 * @param start_value     new start value
 * @param anim            LTD_ANIM_ON: set the value with an animation; LTD_ANIM_OFF: change the value immediately
 */
void ltd_bar_set_start_value(ltd_obj_t * obj, int32_t start_value, ltd_anim_enable_t anim);

/**
 * Set minimum and the maximum values of a bar
 * @param obj       pointer to the bar object
 * @param min       minimum value
 * @param max       maximum value
 * @note If min is greater than max, the drawing direction becomes to the oppsite direction.
 */
void ltd_bar_set_range(ltd_obj_t * obj, int32_t min, int32_t max);

/**
 * Set the type of bar.
 * @param obj       pointer to bar object
 * @param mode      bar type from ::ltd_bar_mode_t
 */
void ltd_bar_set_mode(ltd_obj_t * obj, ltd_bar_mode_t mode);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the value of a bar
 * @param obj       pointer to a bar object
 * @return          the value of the bar
 */
int32_t ltd_bar_get_value(const ltd_obj_t * obj);

/**
 * Get the start value of a bar
 * @param obj       pointer to a bar object
 * @return          the start value of the bar
 */
int32_t ltd_bar_get_start_value(const ltd_obj_t * obj);

/**
 * Get the minimum value of a bar
 * @param obj       pointer to a bar object
 * @return          the minimum value of the bar
 */
int32_t ltd_bar_get_min_value(const ltd_obj_t * obj);

/**
 * Get the maximum value of a bar
 * @param obj       pointer to a bar object
 * @return          the maximum value of the bar
 */
int32_t ltd_bar_get_max_value(const ltd_obj_t * obj);

/**
 * Get the type of bar.
 * @param obj       pointer to bar object
 * @return          bar type from ::ltd_bar_mode_t
 */
ltd_bar_mode_t ltd_bar_get_mode(ltd_obj_t * obj);

/**
 * Give the bar is in symmetrical mode or not
 * @param obj       pointer to bar object
 * @return          true: in symmetrical mode false : not in
*/
bool ltd_bar_is_symmetrical(ltd_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif
