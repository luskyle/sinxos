#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/sinxos-text.h"


enum _sinxos_bar_mode_t {
    SINXOS_BAR_MODE_NORMAL,
    SINXOS_BAR_MODE_SYMMETRICAL,
    SINXOS_BAR_MODE_RANGE
};

typedef uint8_t sinxos_bar_mode_t;

typedef struct {
    sinxos_obj_t * bar;
    int32_t anim_start;
    int32_t anim_end;
    int32_t anim_state;
} _sinxos_bar_anim_t;

typedef struct {
    sinxos_obj_t obj;
    int32_t cur_value;          /**< Current value of the bar*/
    int32_t min_value;          /**< Minimum value of the bar*/
    int32_t max_value;          /**< Maximum value of the bar*/
    int32_t start_value;        /**< Start value of the bar*/
    sinxos_area_t indic_area;      /**< Save the indicator area. Might be used by derived types*/
    bool val_reversed;          /**< Whether value been reversed */
    _sinxos_bar_anim_t cur_value_anim;
    _sinxos_bar_anim_t start_value_anim;
    sinxos_bar_mode_t mode : 2;     /**< Type of bar*/
} sinxos_bar_t;

extern const sinxos_obj_class_t sinxos_bar_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a bar object
 * @param parent        pointer to an object, it will be the parent of the new bar
 * @return              pointer to the created bar
 */
sinxos_obj_t * sinxos_bar_create(sinxos_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set a new value on the bar
 * @param obj           pointer to a bar object
 * @param value         new value
 * @param anim          SINXOS_ANIM_ON: set the value with an animation; SINXOS_ANIM_OFF: change the value immediately
 */
void sinxos_bar_set_value(sinxos_obj_t * obj, int32_t value, sinxos_anim_enable_t anim);

/**
 * Set a new start value on the bar
 * @param obj             pointer to a bar object
 * @param start_value     new start value
 * @param anim            SINXOS_ANIM_ON: set the value with an animation; SINXOS_ANIM_OFF: change the value immediately
 */
void sinxos_bar_set_start_value(sinxos_obj_t * obj, int32_t start_value, sinxos_anim_enable_t anim);

/**
 * Set minimum and the maximum values of a bar
 * @param obj       pointer to the bar object
 * @param min       minimum value
 * @param max       maximum value
 * @note If min is greater than max, the drawing direction becomes to the oppsite direction.
 */
void sinxos_bar_set_range(sinxos_obj_t * obj, int32_t min, int32_t max);

/**
 * Set the type of bar.
 * @param obj       pointer to bar object
 * @param mode      bar type from ::sinxos_bar_mode_t
 */
void sinxos_bar_set_mode(sinxos_obj_t * obj, sinxos_bar_mode_t mode);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the value of a bar
 * @param obj       pointer to a bar object
 * @return          the value of the bar
 */
int32_t sinxos_bar_get_value(const sinxos_obj_t * obj);

/**
 * Get the start value of a bar
 * @param obj       pointer to a bar object
 * @return          the start value of the bar
 */
int32_t sinxos_bar_get_start_value(const sinxos_obj_t * obj);

/**
 * Get the minimum value of a bar
 * @param obj       pointer to a bar object
 * @return          the minimum value of the bar
 */
int32_t sinxos_bar_get_min_value(const sinxos_obj_t * obj);

/**
 * Get the maximum value of a bar
 * @param obj       pointer to a bar object
 * @return          the maximum value of the bar
 */
int32_t sinxos_bar_get_max_value(const sinxos_obj_t * obj);

/**
 * Get the type of bar.
 * @param obj       pointer to bar object
 * @return          bar type from ::sinxos_bar_mode_t
 */
sinxos_bar_mode_t sinxos_bar_get_mode(sinxos_obj_t * obj);

/**
 * Give the bar is in symmetrical mode or not
 * @param obj       pointer to bar object
 * @return          true: in symmetrical mode false : not in
*/
bool sinxos_bar_is_symmetrical(sinxos_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif
