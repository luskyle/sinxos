#pragma once


#ifdef __cplusplus
extern "C" {
#endif

#ifndef SINXOS_FORMAT_ATTRIBUTE
#  if defined(PYCPARSER) || defined(__CC_ARM)
#    define SINXOS_FORMAT_ATTRIBUTE(fmtstr, vararg)
#  elif defined(__GNUC__) && ((__GNUC__ == 4 && __GNUC_MINOR__ >= 4) || __GNUC__ > 4)
#    define SINXOS_FORMAT_ATTRIBUTE(fmtstr, vararg) __attribute__((format(gnu_printf, fmtstr, vararg)))
#  elif (defined(__clang__) || defined(__GNUC__) || defined(__GNUG__))
#    define SINXOS_FORMAT_ATTRIBUTE(fmtstr, vararg) __attribute__((format(printf, fmtstr, vararg)))
#  else
#    define SINXOS_FORMAT_ATTRIBUTE(fmtstr, vararg)
#  endif
#endif

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/stdbool.h"

#define SINXOS_FS_STDIO_LETTER 'S'

/*Can break (wrap) texts on these chars*/
#define SINXOS_TXT_BREAK_CHARS " ,.;:-_)]}"

/*If a word is at least this long, will break wherever "prettiest"
 *To disable, set to a value <= 0*/
#define SINXOS_TXT_LINE_BREAK_LONG_LEN 0

/*Minimum number of characters in a long word to put on a line before a break.
 *Depends on SINXOS_TXT_LINE_BREAK_LONG_LEN.*/
#define SINXOS_TXT_LINE_BREAK_LONG_PRE_MIN_LEN 3

/*Minimum number of characters in a long word to put on a line after a break.
 *Depends on SINXOS_TXT_LINE_BREAK_LONG_LEN.*/
#define SINXOS_TXT_LINE_BREAK_LONG_POST_MIN_LEN 3

/*Enable Arabic/Persian processing
 *In these languages characters should be replaced with an other form based on their position in the text*/
#define CONFIG_USE_ARABIC_PERSIAN_CHARS 0

/*==================
 * CONTROLS
 *================*/

#ifdef CONFIG_USE_CALENDAR
    #if CONFIG_CALENDAR_WEEK_STARTS_MONDAY
        #define CONFIG_CALENDAR_DEFAULT_DAY_NAMES {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"}
    #else
        #define CONFIG_CALENDAR_DEFAULT_DAY_NAMES {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"}
    #endif

    #define CONFIG_CALENDAR_DEFAULT_MONTH_NAMES {"January", "February", "March",  "April", "May",  "June", "July", "August", "September", "October", "November", "December"}
#endif  /*CONFIG_USE_CALENDAR*/

/*Enable Vector Graphic APIs*/
#define CONFIG_USE_VECTOR_GRAPHIC

/*==================
 * OTHERS
 *==================*/

/*1: Enable system monitor component*/
#ifdef CONFIG_USE_SYSMON
    /*Get the idle percentage. E.g. uint32_t my_get_idle(void);*/
    #define CONFIG_SYSMON_GET_IDLE sinxos_timer_get_idle

    /*1: Show CPU usage and FPS count
     * Requires `CONFIG_USE_SYSMON = 1`*/
    #define CONFIG_USE_PERF_MONITOR 0
    #ifdef CONFIG_USE_PERF_MONITOR
        #define CONFIG_USE_PERF_MONITOR_POS SINXOS_ALIGN_BOTTOM_RIGHT

        /*0: Displays performance data on the screen, 1: Prints performance data using log.*/
        #define CONFIG_USE_PERF_MONITOR_LOG_MODE 0
    #endif

    /*1: Show the used memory and the memory fragmentation
     * Requires `LV_USE_BUILTIN_MALLOC = 1`
     * Requires `CONFIG_USE_SYSMON = 1`*/
    #define CONFIG_USE_MEM_MONITOR 0
    #ifdef CONFIG_USE_MEM_MONITOR
        #define CONFIG_USE_MEM_MONITOR_POS SINXOS_ALIGN_BOTTOM_LEFT
    #endif

#endif /*CONFIG_USE_SYSMON*/

/*1: Enable the runtime performance profiler*/
#ifdef CONFIG_USE_PROFILER
    /*Default profiler trace buffer size*/
    #define CONFIG_PROFILER_BUILTIN_BUF_SIZE (16 * 1024)     /*[bytes]*/

    /*Header to include for the profiler*/
    #define CONFIG_PROFILER_INCLUDE "core/misc/lv_profiler_builtin.h"

    /*Profiler start point function*/
    #define     SINXOS_PROFILER_BUILTIN_BEGIN

    /*Profiler end point function*/
    #define       SINXOS_PROFILER_BUILTIN_END

    /*Profiler start point function with custom tag*/
    #define CONFIG_PROFILER_BEGIN_TAG SINXOS_PROFILER_BUILTIN_BEGIN_TAG

    /*Profiler end point function with custom tag*/
    #define CONFIG_PROFILER_END_TAG   SINXOS_PROFILER_BUILTIN_END_TAG
#endif

/*Align the stride of all layers and images to this bytes*/
#define CONFIG_DRAW_BUF_STRIDE_ALIGN    1

/*Align the start address of draw_buf addresses to this bytes*/
#define CONFIG_DRAW_BUF_ALIGN   4

/*Export integer constant to binding. This macro is used with constants in the form of LV_<CONST> that
 *should also appear on LVGL binding API such as Micropython.*/
#define SINXOS_EXPORT_CONST_INT(int_value) struct _silence_gcc_warning /*The default value just prevents GCC warning*/

#ifndef __ASSEMBLY__
#include "sinxos/stdint.h"

SINXOS_EXPORT_CONST_INT(CONFIG_DPI);
SINXOS_EXPORT_CONST_INT(CONFIG_DRAW_BUF_STRIDE_ALIGN);
SINXOS_EXPORT_CONST_INT(CONFIG_DRAW_BUF_ALIGN);
#endif


#ifdef CONFIG_USE_FREETYPE
    #define CONFIG_FONT_DEFAULT sinxos_get_default_font()
#else
    #define CONFIG_FONT_DEFAULT NULL
#endif

#define SINXOS_ABS(_x) ((_x) < 0 ? -(_x) : (_x))

/******************
 * PUBLIC DEFINES *
 ******************/

typedef enum _sinxos_brand_color_level{
    GUI_BRAND_COLOR,
    GUI_BRAND_COLOR_LEVEL_1,
    GUI_BRAND_COLOR_LEVEL_2,
    GUI_BRAND_COLOR_LEVEL_3,
    GUI_BRAND_COLOR_LEVEL_4,
    GUI_BRAND_COLOR_LEVEL_5,
    GUI_BRAND_COLOR_LEVEL_6,
    GUI_BRAND_COLOR_LEVEL_7,
    GUI_BRAND_COLOR_LEVEL_8,
    GUI_BRAND_COLOR_LEVEL_9,

    GUI_SUCCESS_COLOR,
    GUI_SUCCESS_COLOR_LEVEL_1,
    GUI_SUCCESS_COLOR_LEVEL_2,

    GUI_WARNING_COLOR,
    GUI_WARNING_COLOR_LEVEL_1,
    GUI_WARNING_COLOR_LEVEL_2,

    GUI_DANGER_COLOR,
    GUI_DANGER_COLOR_LEVEL_1,
    GUI_DANGER_COLOR_LEVEL_2,

    GUI_INFO_COLOR,
    GUI_INFO_COLOR_LEVEL_1,
    GUI_INFO_COLOR_LEVEL_2,

    GUI_TEXT_COLOR,
    GUI_TEXT_COLOR_LEVEL_1,
    GUI_TEXT_COLOR_LEVEL_2,
    GUI_TEXT_COLOR_LEVEL_3,
    GUI_TEXT_COLOR_LEVEL_4,

}sinxos_brand_color_level;


/**
 * @brief 主色 BOEUI 主要品牌颜色是鲜艳、友好的蓝色。
 */

extern const int COLOR_BOE_BRAND_MAIN;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL9;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL8;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL7;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL6;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL5;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL4;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL3;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL2;
extern const int COLOR_BOE_BRAND_MAIN_LEVEL1;

/**
 * @brief 辅助色 除了主色外的场景色，需要在不同的场景中使用（例如危险色表示危险的操作）。
 */

extern const int COLOR_BOE_SUCCESS;
extern const int COLOR_BOE_SUCCESS_LEVEL1;
extern const int COLOR_BOE_SUCCESS_LEVEL2;
extern const int COLOR_BOE_WARNING;
extern const int COLOR_BOE_WARNING_LEVEL1;
extern const int COLOR_BOE_WARNING_LEVEL2;
extern const int COLOR_BOE_DANGER;
extern const int COLOR_BOE_DANGER_LEVEL1;
extern const int COLOR_BOE_DANGER_LEVEL2;
extern const int COLOR_BOE_INFO;
extern const int COLOR_BOE_INFO_LEVEL1;
extern const int COLOR_BOE_INFO_LEVEL2;

/**
 * @brief 中性色 中性色用于文本、背景和边框颜色。通过运用不同的中性色，来表现层次结构。
 */

extern const int COLOR_BOE_TEXT_MAIN;
extern const int COLOR_BOE_TEXT_GENERAL;
extern const int COLOR_BOE_TEXT_SECONDARY;
extern const int COLOR_BOE_TEXT_PLACEHOLDER;
extern const int COLOR_BOE_BORDER_LEVEL1;
extern const int COLOR_BOE_BORDER_LEVEL2;
extern const int COLOR_BOE_BORDER_LEVEL3;
extern const int COLOR_BOE_BORDER_LEVEL4;
extern const int COLOR_BOE_BLACK;
extern const int COLOR_BOE_WHITE;



/*******************
 * PUBLIC　METHODS *
 *******************/

void sinxos_gui_init(void);

void sinxos_gui_deinit(void);

bool sinxos_is_gui_initialized(void);



#ifdef __cplusplus
} /*extern "C"*/
#endif