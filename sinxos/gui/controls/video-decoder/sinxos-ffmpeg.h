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
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/sinxos-image.h"


#ifdef CONFIG_USE_FFMPEG


struct ffmpeg_context_s;

extern const sinxos_obj_class_t sinxos_ffmpeg_player_class;

typedef struct {
    sinxos_image_t img;
    sinxos_timer_t * timer;
    sinxos_image_dsc_t imgdsc;
    bool auto_restart;
    struct ffmpeg_context_s * ffmpeg_ctx;
} sinxos_ffmpeg_player_t;

typedef enum {
    SINXOS_FFMPEG_PLAYER_CMD_START,
    SINXOS_FFMPEG_PLAYER_CMD_STOP,
    SINXOS_FFMPEG_PLAYER_CMD_PAUSE,
    SINXOS_FFMPEG_PLAYER_CMD_RESUME,
    _SINXOS_FFMPEG_PLAYER_CMD_LAST
} sinxos_ffmpeg_player_cmd_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Register FFMPEG image decoder
 */
void sinxos_ffmpeg_init(void);

/**
 * Get the number of frames contained in the file
 * @param path image or video file name
 * @return Number of frames, less than 0 means failed
 */
int sinxos_ffmpeg_get_frame_num(const char * path);

/**
 * Create ffmpeg_player object
 * @param parent pointer to an object, it will be the parent of the new player
 * @return pointer to the created ffmpeg_player
 */
sinxos_obj_t * sinxos_ffmpeg_player_create(sinxos_obj_t * parent);

/**
 * Set the path of the file to be played
 * @param obj pointer to a ffmpeg_player object
 * @param path video file path
 * @return true: no error; false: can't get the info.
 */
bool sinxos_ffmpeg_player_set_src(sinxos_obj_t * obj, const char * path);

/**
 * Set command control video player
 * @param obj pointer to a ffmpeg_player object
 * @param cmd control commands
 */
void sinxos_ffmpeg_player_set_cmd(sinxos_obj_t * obj, sinxos_ffmpeg_player_cmd_t cmd);

/**
 * Set the video to automatically replay
 * @param obj pointer to a ffmpeg_player object
 * @param en true: enable the auto restart
 */
void sinxos_ffmpeg_player_set_auto_restart(sinxos_obj_t * obj, bool en);


#endif /*CONFIG_USE_FFMPEG*/


#ifdef __cplusplus
} /*extern "C"*/
#endif

