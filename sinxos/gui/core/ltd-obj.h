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
#include "sinxos/stddef.h"
#include "sinxos/stdbool.h"
#include "sinxos/assert.h"

#include "sinxos/gui/core/misc/ltd-style.h"
#include "sinxos/gui/core/ltd-group.h"
// #include "sinxos/gui/core/ltd-obj-style.h"
#include "sinxos/gui/core/ltd-obj-property.h"
#include "sinxos/gui/core/ltd-obj-class.h"
#include "sinxos/gui/core/ltd-obj-pos.h"
#include "sinxos/gui/core/ltd-obj-tree.h"
#include "sinxos/gui/core/ltd-obj-scroll.h"
#include "sinxos/gui/core/ltd-obj-draw.h"

#include "sinxos/gui/events/ltd-obj-event.h"


/**
 * Possible states of a widget.
 * OR-ed values are possible
 */
enum _ltd_state_t {
    LTD_STATE_DEFAULT     =  0x0000,
    LTD_STATE_CHECKED     =  0x0001,
    LTD_STATE_FOCUSED     =  0x0002,
    LTD_STATE_FOCUS_KEY   =  0x0004,
    LTD_STATE_EDITED      =  0x0008,
    LTD_STATE_HOVERED     =  0x0010,
    LTD_STATE_PRESSED     =  0x0020,
    LTD_STATE_SCROLLED    =  0x0040,
    LTD_STATE_DISABLED    =  0x0080,
    LTD_STATE_USER_1      =  0x1000,
    LTD_STATE_USER_2      =  0x2000,
    LTD_STATE_USER_3      =  0x4000,
    LTD_STATE_USER_4      =  0x8000,

    LTD_STATE_ANY = 0xFFFF,    /**< Special value can be used in some functions to target all states*/
};

/**
 * The possible parts of widgets.
 * The parts can be considered as the internal building block of the widgets.
 * E.g. slider = background + indicator + knob
 * Not all parts are used by every widget
 */

enum _ltd_part_t {
    LTD_PART_MAIN         = 0x000000,   /**< A background like rectangle*/
    LTD_PART_SCROLLBAR    = 0x010000,   /**< The scrollbar(s)*/
    LTD_PART_INDICATOR    = 0x020000,   /**< Indicator, e.g. for slider, bar, switch, or the tick box of the checkbox*/
    LTD_PART_KNOB         = 0x030000,   /**< Like handle to grab to adjust the value*/
    LTD_PART_SELECTED     = 0x040000,   /**< Indicate the currently selected option or section*/
    LTD_PART_ITEMS        = 0x050000,   /**< Used if the widget has multiple similar elements (e.g. table cells)*/
    LTD_PART_CURSOR       = 0x060000,   /**< Mark a specific place e.g. for text area's cursor or on a chart*/
    LTD_PART_CUSTOM_FIRST = 0x080000,    /**< Extension point for custom widgets*/

    LTD_PART_ANY          = 0x0F0000,    /**< Special value can be used in some functions to target all parts*/
};

/**
 * On/Off features controlling the object's behavior.
 * OR-ed values are possible
 *
 * Note: update obj flags corresponding properties below
 * whenever add/remove flags or change bit definition of flags.
 */
typedef enum {
    LTD_OBJ_FLAG_HIDDEN          = (1L << 0),  /**< Make the object hidden. (Like it wasn't there at all)*/
    LTD_OBJ_FLAG_CLICKABLE       = (1L << 1),  /**< Make the object clickable by the input devices*/
    LTD_OBJ_FLAG_CLICK_FOCUSABLE = (1L << 2),  /**< Add focused state to the object when clicked*/
    LTD_OBJ_FLAG_CHECKABLE       = (1L << 3),  /**< Toggle checked state when the object is clicked*/
    LTD_OBJ_FLAG_SCROLLABLE      = (1L << 4),  /**< Make the object scrollable*/
    LTD_OBJ_FLAG_SCROLL_ELASTIC  = (1L << 5),  /**< Allow scrolling inside but with slower speed*/
    LTD_OBJ_FLAG_SCROLL_MOMENTUM = (1L << 6),  /**< Make the object scroll further when "thrown"*/
    LTD_OBJ_FLAG_SCROLL_ONE      = (1L << 7),  /**< Allow scrolling only one snappable children*/
    LTD_OBJ_FLAG_SCROLL_CHAIN_HOR = (1L << 8), /**< Allow propagating the horizontal scroll to a parent*/
    LTD_OBJ_FLAG_SCROLL_CHAIN_VER = (1L << 9), /**< Allow propagating the vertical scroll to a parent*/
    LTD_OBJ_FLAG_SCROLL_CHAIN     = (LTD_OBJ_FLAG_SCROLL_CHAIN_HOR | LTD_OBJ_FLAG_SCROLL_CHAIN_VER),
    LTD_OBJ_FLAG_SCROLL_ON_FOCUS = (1L << 10),  /**< Automatically scroll object to make it visible when focused*/
    LTD_OBJ_FLAG_SCROLL_WITH_ARROW  = (1L << 11), /**< Allow scrolling the focused object with arrow keys*/
    LTD_OBJ_FLAG_SNAPPABLE       = (1L << 12), /**< If scroll snap is enabled on the parent it can snap to this object*/
    LTD_OBJ_FLAG_PRESS_LOCK      = (1L << 13), /**< Keep the object pressed even if the press slid from the object*/
    LTD_OBJ_FLAG_EVENT_BUBBLE    = (1L << 14), /**< Propagate the events to the parent too*/
    LTD_OBJ_FLAG_GESTURE_BUBBLE  = (1L << 15), /**< Propagate the gestures to the parent*/
    LTD_OBJ_FLAG_ADV_HITTEST     = (1L << 16), /**< Allow performing more accurate hit (click) test. E.g. consider rounded corners.*/
    LTD_OBJ_FLAG_IGNORE_LAYOUT   = (1L << 17), /**< Make the object position-able by the layouts*/
    LTD_OBJ_FLAG_FLOATING        = (1L << 18), /**< Do not scroll the object when the parent scrolls and ignore layout*/
    LTD_OBJ_FLAG_SEND_DRAW_TASK_EVENTS = (1L << 19), /**< Send `GUI_EVENT_DRAW_TASK_ADDED` events*/
    LTD_OBJ_FLAG_OVERFLOW_VISIBLE = (1L << 20),/**< Do not clip the children to the parent's ext draw size*/

#ifdef CONFIG_USE_FLEX
    LTD_OBJ_FLAG_FLEX_IN_NEW_TRACK = (1L << 21),     /**< Start a new flex track on this item*/
#endif

    LTD_OBJ_FLAG_LAYOUT_1        = (1L << 23), /**< Custom flag, free to use by layouts*/
    LTD_OBJ_FLAG_LAYOUT_2        = (1L << 24), /**< Custom flag, free to use by layouts*/

    LTD_OBJ_FLAG_WIDGET_1        = (1L << 25), /**< Custom flag, free to use by widget*/
    LTD_OBJ_FLAG_WIDGET_2        = (1L << 26), /**< Custom flag, free to use by widget*/
    LTD_OBJ_FLAG_USER_1          = (1L << 27), /**< Custom flag, free to use by user*/
    LTD_OBJ_FLAG_USER_2          = (1L << 28), /**< Custom flag, free to use by user*/
    LTD_OBJ_FLAG_USER_3          = (1L << 29), /**< Custom flag, free to use by user*/
    LTD_OBJ_FLAG_USER_4          = (1L << 30), /**< Custom flag, free to use by user*/
} _ltd_obj_flag_t;

#ifdef CONFIG_USE_OBJ_PROPERTY
enum {
    /*OBJ flag properties */
    LTD_PROPERTY_ID(OBJ, FLAG_START,                 LTD_PROPERTY_TYPE_INT,       0),
    LTD_PROPERTY_ID(OBJ, FLAG_HIDDEN,                LTD_PROPERTY_TYPE_INT,       0),
    LTD_PROPERTY_ID(OBJ, FLAG_CLICKABLE,             LTD_PROPERTY_TYPE_INT,       1),
    LTD_PROPERTY_ID(OBJ, FLAG_CLICK_FOCUSABLE,       LTD_PROPERTY_TYPE_INT,       2),
    LTD_PROPERTY_ID(OBJ, FLAG_CHECKABLE,             LTD_PROPERTY_TYPE_INT,       3),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLLABLE,            LTD_PROPERTY_TYPE_INT,       4),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLL_ELASTIC,        LTD_PROPERTY_TYPE_INT,       5),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLL_MOMENTUM,       LTD_PROPERTY_TYPE_INT,       6),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLL_ONE,            LTD_PROPERTY_TYPE_INT,       7),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLL_CHAIN_HOR,      LTD_PROPERTY_TYPE_INT,       8),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLL_CHAIN_VER,      LTD_PROPERTY_TYPE_INT,       9),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLL_ON_FOCUS,       LTD_PROPERTY_TYPE_INT,       10),
    LTD_PROPERTY_ID(OBJ, FLAG_SCROLL_WITH_ARROW,     LTD_PROPERTY_TYPE_INT,       11),
    LTD_PROPERTY_ID(OBJ, FLAG_SNAPPABLE,             LTD_PROPERTY_TYPE_INT,       12),
    LTD_PROPERTY_ID(OBJ, FLAG_PRESS_LOCK,            LTD_PROPERTY_TYPE_INT,       13),
    LTD_PROPERTY_ID(OBJ, FLAG_EVENT_BUBBLE,          LTD_PROPERTY_TYPE_INT,       14),
    LTD_PROPERTY_ID(OBJ, FLAG_GESTURE_BUBBLE,        LTD_PROPERTY_TYPE_INT,       15),
    LTD_PROPERTY_ID(OBJ, FLAG_ADV_HITTEST,           LTD_PROPERTY_TYPE_INT,       16),
    LTD_PROPERTY_ID(OBJ, FLAG_IGNORE_LAYOUT,         LTD_PROPERTY_TYPE_INT,       17),
    LTD_PROPERTY_ID(OBJ, FLAG_FLOATING,              LTD_PROPERTY_TYPE_INT,       18),
    LTD_PROPERTY_ID(OBJ, FLAG_SEND_DRAW_TASK_EVENTS, LTD_PROPERTY_TYPE_INT,       19),
    LTD_PROPERTY_ID(OBJ, FLAG_OVERFLOW_VISIBLE,      LTD_PROPERTY_TYPE_INT,       20),
    LTD_PROPERTY_ID(OBJ, FLAG_FLEX_IN_NEW_TRACK,     LTD_PROPERTY_TYPE_INT,       21),
    LTD_PROPERTY_ID(OBJ, FLAG_LAYOUT_1,              LTD_PROPERTY_TYPE_INT,       23),
    LTD_PROPERTY_ID(OBJ, FLAG_LAYOUT_2,              LTD_PROPERTY_TYPE_INT,       24),
    LTD_PROPERTY_ID(OBJ, FLAG_WIDGET_1,              LTD_PROPERTY_TYPE_INT,       25),
    LTD_PROPERTY_ID(OBJ, FLAG_WIDGET_2,              LTD_PROPERTY_TYPE_INT,       26),
    LTD_PROPERTY_ID(OBJ, FLAG_USER_1,                LTD_PROPERTY_TYPE_INT,       27),
    LTD_PROPERTY_ID(OBJ, FLAG_USER_2,                LTD_PROPERTY_TYPE_INT,       28),
    LTD_PROPERTY_ID(OBJ, FLAG_USER_3,                LTD_PROPERTY_TYPE_INT,       29),
    LTD_PROPERTY_ID(OBJ, FLAG_USER_4,                LTD_PROPERTY_TYPE_INT,       30),
    LTD_PROPERTY_ID(OBJ, FLAG_END,                   LTD_PROPERTY_TYPE_INT,       30),

    LTD_PROPERTY_ID(OBJ, STATE_START,                LTD_PROPERTY_TYPE_INT,       31),
    LTD_PROPERTY_ID(OBJ, STATE_CHECKED,              LTD_PROPERTY_TYPE_INT,       31),
    LTD_PROPERTY_ID(OBJ, STATE_FOCUSED,              LTD_PROPERTY_TYPE_INT,       32),
    LTD_PROPERTY_ID(OBJ, STATE_FOCUS_KEY,            LTD_PROPERTY_TYPE_INT,       33),
    LTD_PROPERTY_ID(OBJ, STATE_EDITED,               LTD_PROPERTY_TYPE_INT,       34),
    LTD_PROPERTY_ID(OBJ, STATE_HOVERED,              LTD_PROPERTY_TYPE_INT,       35),
    LTD_PROPERTY_ID(OBJ, STATE_PRESSED,              LTD_PROPERTY_TYPE_INT,       36),
    LTD_PROPERTY_ID(OBJ, STATE_SCROLLED,             LTD_PROPERTY_TYPE_INT,       37),
    LTD_PROPERTY_ID(OBJ, STATE_DISABLED,             LTD_PROPERTY_TYPE_INT,       38),
    /*not used bit8-bit11*/
    LTD_PROPERTY_ID(OBJ, STATE_USER_1,               LTD_PROPERTY_TYPE_INT,       43),
    LTD_PROPERTY_ID(OBJ, STATE_USER_2,               LTD_PROPERTY_TYPE_INT,       44),
    LTD_PROPERTY_ID(OBJ, STATE_USER_3,               LTD_PROPERTY_TYPE_INT,       45),
    LTD_PROPERTY_ID(OBJ, STATE_USER_4,               LTD_PROPERTY_TYPE_INT,       46),
    LTD_PROPERTY_ID(OBJ, STATE_ANY,                  LTD_PROPERTY_TYPE_INT,       47),
    LTD_PROPERTY_ID(OBJ, STATE_END,                  LTD_PROPERTY_TYPE_INT,       47),

    /*OBJ normal properties*/
    LTD_PROPERTY_ID(OBJ, PARENT,                     LTD_PROPERTY_TYPE_POINTER,   31),

    LTD_PROPERTY_OBJ_END,
};
#endif

/**
 * Make the base object's class publicly available.
 */
 extern const ltd_obj_class_t ltd_obj_class;

/**
 * Special, rarely used attributes.
 * They are allocated automatically if any elements is set.
 */
typedef struct {
    ltd_obj_t ** children;   /**< Store the pointer of the children in an array.*/
    ltd_group_t * group_p;
    ltd_event_list_t event_list;

    ltd_point_t scroll;              /**< The current X/Y scroll offset*/

    int32_t ext_click_pad;          /**< Extra click padding in all direction*/
    int32_t ext_draw_size;          /**< EXTend the size in every direction for drawing.*/

    uint16_t child_cnt;             /**< Number of children*/
    uint16_t scrollbar_mode : 2;    /**< How to display scrollbars, see `ltd_scrollbar_mode_t`*/
    uint16_t scroll_snap_x : 2;     /**< Where to align the snappable children horizontally, see `ltd_scroll_snap_t`*/
    uint16_t scroll_snap_y : 2;     /**< Where to align the snappable children vertically*/
    uint16_t scroll_dir : 4;        /**< The allowed scroll direction(s), see `ltd_dir_t`*/
    uint16_t layer_type : 2;        /**< Cache the layer type here. Element of @lv_intermediate_layer_type_t */
} _ltd_obj_spec_attr_t;

struct _ltd_obj_t {
    const ltd_obj_class_t * class_p;
    ltd_obj_t * parent;
    _ltd_obj_spec_attr_t * spec_attr;
    ltd_obj_style_t * styles;

#ifdef CONFIG_USE_OBJ_STYLE_CACHE
    uint32_t style_main_prop_is_set;
    uint32_t style_other_prop_is_set;
#endif

    void * user_data;

#ifdef CONFIG_USE_OBJ_ID
    void * id;
#endif

    ltd_area_t coords;
    ltd_obj_flag_t flags;
    ltd_state_t state;

    uint16_t layout_inv : 1;
    uint16_t readjust_scroll_after_layout : 1;
    uint16_t scr_layout_inv : 1;
    uint16_t skip_trans : 1;
    uint16_t style_cnt  : 6;
    uint16_t h_layout   : 1;
    uint16_t w_layout   : 1;
    uint16_t is_deleting : 1;
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a base object (a rectangle)
 * @param parent    pointer to a parent object. If NULL then a screen will be created.
 * @return          pointer to the new object
 */
ltd_obj_t * ltd_obj_create(ltd_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set one or more flags
 * @param obj   pointer to an object
 * @param f     R-ed values from `ltd_obj_flag_t` to set.
 */
void ltd_obj_add_flag(ltd_obj_t * obj, ltd_obj_flag_t f);

/**
 * Remove one or more flags
 * @param obj   pointer to an object
 * @param f     OR-ed values from `ltd_obj_flag_t` to set.
 */
void ltd_obj_remove_flag(ltd_obj_t * obj, ltd_obj_flag_t f);

/**
 * Set add or remove one or more flags.
 * @param obj   pointer to an object
 * @param f     OR-ed values from `ltd_obj_flag_t` to update.
 * @param v     true: add the flags; false: remove the flags
 */
void ltd_obj_update_flag(ltd_obj_t * obj, ltd_obj_flag_t f, bool v);

/**
 * Add one or more states to the object. The other state bits will remain unchanged.
 * If specified in the styles, transition animation will be started from the previous state to the current.
 * @param obj       pointer to an object
 * @param state     the states to add. E.g `LTD_STATE_PRESSED | LTD_STATE_FOCUSED`
 */
void ltd_obj_add_state(ltd_obj_t * obj, ltd_state_t state);

/**
 * Remove one or more states to the object. The other state bits will remain unchanged.
 * If specified in the styles, transition animation will be started from the previous state to the current.
 * @param obj       pointer to an object
 * @param state     the states to add. E.g `LTD_STATE_PRESSED | LTD_STATE_FOCUSED`
 */
void ltd_obj_remove_state(ltd_obj_t * obj, ltd_state_t state);

/**
 * Add or remove one or more states to the object. The other state bits will remain unchanged.
 * @param obj       pointer to an object
 * @param state     the states to add. E.g `LTD_STATE_PRESSED | LTD_STATE_FOCUSED`
 * @param v         true: add the states; false: remove the states
 */
void ltd_obj_set_state(ltd_obj_t * obj, ltd_state_t state, bool v);

/**
 * Set the user_data field of the object
 * @param obj   pointer to an object
 * @param user_data   pointer to the new user_data.
 */
static inline void ltd_obj_set_user_data(ltd_obj_t * obj, void * user_data)
{
    obj->user_data = user_data;
}

/*=======================
 * Getter functions
 *======================*/

/**
 * Check if a given flag or all the given flags are set on an object.
 * @param obj   pointer to an object
 * @param f     the flag(s) to check (OR-ed values can be used)
 * @return      true: all flags are set; false: not all flags are set
 */
bool ltd_obj_has_flag(const ltd_obj_t * obj, ltd_obj_flag_t f);

/**
 * Check if a given flag or any of the flags are set on an object.
 * @param obj   pointer to an object
 * @param f     the flag(s) to check (OR-ed values can be used)
 * @return      true: at lest one flag flag is set; false: none of the flags are set
 */
bool ltd_obj_has_flag_any(const ltd_obj_t * obj, ltd_obj_flag_t f);

/**
 * Get the state of an object
 * @param obj   pointer to an object
 * @return      the state (OR-ed values from `ltd_state_t`)
 */
ltd_state_t ltd_obj_get_state(const ltd_obj_t * obj);

/**
 * Check if the object is in a given state or not.
 * @param obj       pointer to an object
 * @param state     a state or combination of states to check
 * @return          true: `obj` is in `state`; false: `obj` is not in `state`
 */
bool ltd_obj_has_state(const ltd_obj_t * obj, ltd_state_t state);

/**
 * Get the group of the object
 * @param       obj pointer to an object
 * @return      the pointer to group of the object
 */
ltd_group_t * ltd_obj_get_group(const ltd_obj_t * obj);

/**
 * Get the user_data field of the object
 * @param obj   pointer to an object
 * @return      the pointer to the user_data of the object
 */
static inline void * ltd_obj_get_user_data(ltd_obj_t * obj)
{
    return obj->user_data;
}

/*=======================
 * Other functions
 *======================*/

/**
 * Allocate special data for an object if not allocated yet.
 * @param obj   pointer to an object
 */
void ltd_obj_allocate_spec_attr(ltd_obj_t * obj);

/**
 * Check the type of obj.
 * @param obj       pointer to an object
 * @param class_p   a class to check (e.g. `ltd_slider_class`)
 * @return          true: `class_p` is the `obj` class.
 */
bool ltd_obj_check_type(const ltd_obj_t * obj, const ltd_obj_class_t * class_p);

/**
 * Check if any object has a given class (type).
 * It checks the ancestor classes too.
 * @param obj       pointer to an object
 * @param class_p   a class to check (e.g. `ltd_slider_class`)
 * @return          true: `obj` has the given class
 */
bool ltd_obj_has_class(const ltd_obj_t * obj, const ltd_obj_class_t * class_p);

/**
 * Get the class (type) of the object
 * @param obj   pointer to an object
 * @return      the class (type) of the object
 */
const ltd_obj_class_t * ltd_obj_get_class(const ltd_obj_t * obj);

/**
 * Check if any object is still "alive".
 * @param obj       pointer to an object
 * @return          true: valid
 */
bool ltd_obj_is_valid(const ltd_obj_t * obj);

#ifdef CONFIG_USE_OBJ_ID

/**
 * Assign an id to an object if not previously assigned
 * Set `CONFIG_USE_OBJ_ID` to 1 to use builtin method to generate object ID.
 * Otherwise, these functions including `lv_obj_[assign|free|stringify]_id` should be implemented externally.
 *
 * @param class_p   the class this obj belongs to. Note obj->class_p is the class currently being constructed.
 * @param obj   pointer to an object
 */
void ltd_obj_assign_id(const ltd_obj_class_t * class_p, ltd_obj_t * obj);

/**
 * Free resources allocated by `ltd_obj_assign_id`
 * @param obj   pointer to an object
 */
void ltd_obj_free_id(ltd_obj_t * obj);

/**
 * Format an object's id into a string.
 * @param obj   pointer to an object
 * @param buf   buffer to write the string into
 * @param len   length of the buffer
 */
const char * ltd_obj_stringify_id(ltd_obj_t * obj, char * buf, uint32_t len);

#ifdef CONFIG_USE_OBJ_ID
/**
 * Free resources used by builtin ID generator.
 */
void ltd_objid_builtin_destroy(void);

#endif

#endif /*CONFIG_USE_OBJ_ID*/

/**
 * Move the object to the foreground.
 * It will look like if it was created as the last child of its parent.
 * It also means it can cover any of the siblings.
 * @param obj       pointer to an object
 */
static inline void ltd_obj_move_foreground(ltd_obj_t * obj)
{
    ltd_obj_t * parent = ltd_obj_get_parent(obj);
    if(!parent) {
        LTD_LOG_WARN("parent is NULL");
        return;
    }

    ltd_obj_move_to_index(obj, ltd_obj_get_child_count(parent) - 1);
}

/**
 * Move the object to the background.
 * It will look like if it was created as the first child of its parent.
 * It also means any of the siblings can cover the object.
 * @param obj       pointer to an object
 */
static inline void ltd_obj_move_background(ltd_obj_t * obj)
{
    ltd_obj_move_to_index(obj, 0);
}


#ifdef CONFIG_USE_ASSERT_OBJ
#  define LTD_ASSERT_OBJ(obj_p, obj_class)                                                               \
    do {                                                                                                \
        assert(obj_p != NULL, "The object is NULL");                                             \
        assert(ltd_obj_has_class(obj_p, obj_class) == true, "Incompatible object type.");         \
        assert(ltd_obj_is_valid(obj_p)  == true, "The object is invalid, deleted or corrupted?"); \
    } while(0)
# else
#  define LTD_ASSERT_OBJ(obj_p, obj_class) do{}while(0)
#endif

#ifdef CONFIG_USE_LOG
#  define LTD_TRACE_OBJ_CREATE(...) LTD_LOG_TRACE(__VA_ARGS__)
#else
#  define LTD_TRACE_OBJ_CREATE(...)
#endif

#ifdef __cplusplus
} /*extern "C"*/
#endif
