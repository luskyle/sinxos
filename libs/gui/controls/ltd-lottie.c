/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* leetide-ext-gui is free software: you can redistribute it and/or modify 
* it under the terms of the GNU Lesser General Public License as published by 
* the Free Software Foundation, either version 3 of the License, or 
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY 
* or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for 
* more details.
*
* You should have received a copy of the GNU Lesser General Public License along 
* with leetide-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#include "ltdos/gui/controls/ltd-lottie.h"
#include "ltdos/gui/controls/ltd-lottie-private.h"

#ifdef CONFIG_USE_LOTTIE


#define MY_CLASS &ltd_lottie_class
#define LTD_ARGB32   32


static void ltd_lottie_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_lottie_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void next_frame_task_cb(ltd_timer_t * t);


const ltd_obj_class_t ltd_lottie_class = {
    .constructor_cb = ltd_lottie_constructor,
    .destructor_cb = ltd_lottie_destructor,
    .instance_size = sizeof(ltd_lottie_t),
    .base_class = &ltd_image_class,
    .name = "rlottie",
};

typedef struct {
    int32_t width;
    int32_t height;
    const char * rlottie_desc;
    const char * path;
} ltd_rlottie_create_info_t;

/*Only used in ltd_obj_class_create_obj, no affect multiple instances*/
static ltd_rlottie_create_info_t create_info;


ltd_obj_t * ltd_lottie_create_from_file(ltd_obj_t * parent, int32_t width, int32_t height, const char * path)
{
    create_info.width = width;
    create_info.height = height;
    create_info.path = path;
    create_info.rlottie_desc = NULL;

    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);

    return obj;
}

ltd_obj_t * ltd_rlottie_create_from_raw(ltd_obj_t * parent, int32_t width, int32_t height, const char * rlottie_desc)
{
    create_info.width = width;
    create_info.height = height;
    create_info.rlottie_desc = rlottie_desc;
    create_info.path = NULL;

    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);

    return obj;
}


void ltd_rlottie_set_current_frame(ltd_obj_t * obj, const size_t goto_frame)
{
    ltd_lottie_t * rlottie = (ltd_lottie_t *) obj;
    rlottie->current_frame = goto_frame < rlottie->total_frames ? goto_frame : rlottie->total_frames - 1;
}


static void ltd_lottie_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_lottie_t * rlottie = (ltd_lottie_t *) obj;

    if(create_info.rlottie_desc) {
        rlottie->animation = lottie_animation_from_data(create_info.rlottie_desc, create_info.rlottie_desc, "");
    }
    else if(create_info.path) {
        rlottie->animation = lottie_animation_from_file(create_info.path);
    }
    if(rlottie->animation == NULL) {
        LTD_LOG_WARN("The animation can't be opened");
        return;
    }

    rlottie->total_frames = lottie_animation_get_totalframe(rlottie->animation);
    rlottie->framerate = (size_t)lottie_animation_get_framerate(rlottie->animation);
    rlottie->current_frame = 0;

    rlottie->scanline_width = create_info.width * LTD_ARGB32 / 8;

    size_t allocated_buf_size = (create_info.width * create_info.height * LTD_ARGB32 / 8);
    rlottie->allocated_buf = malloc(allocated_buf_size);
    if(rlottie->allocated_buf != NULL) {
        rlottie->allocated_buffer_size = allocated_buf_size;
        memset(rlottie->allocated_buf, 0, allocated_buf_size);
    }

    rlottie->imgdsc.header.cf = LTD_COLOR_FORMAT_ARGB8888;
    rlottie->imgdsc.header.h = create_info.height;
    rlottie->imgdsc.header.w = create_info.width;
    rlottie->imgdsc.data = (void *)rlottie->allocated_buf;
    rlottie->imgdsc.data_size = allocated_buf_size;

    ltd_image_set_src(obj, &rlottie->imgdsc);

    rlottie->play_ctrl = LTD_RLOTTIE_CTRL_FORWARD | LTD_RLOTTIE_CTRL_PLAY | LTD_RLOTTIE_CTRL_LOOP;
    rlottie->dest_frame = rlottie->total_frames; /* invalid destination frame so it's possible to pause on frame 0 */

    rlottie->task = ltd_timer_create(next_frame_task_cb, 1000 / rlottie->framerate, obj);

    ltd_obj_update_layout(obj);
}

static void ltd_lottie_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_lottie_t * rlottie = (ltd_lottie_t *) obj;

    if(rlottie->animation) {
        lottie_animation_destroy(rlottie->animation);
        rlottie->animation = 0;
        rlottie->current_frame = 0;
        rlottie->framerate = 0;
        rlottie->scanline_width = 0;
        rlottie->total_frames = 0;
    }

    if(rlottie->task) {
        ltd_timer_delete(rlottie->task);
        rlottie->task = NULL;
        rlottie->play_ctrl = LTD_RLOTTIE_CTRL_FORWARD;
        rlottie->dest_frame = 0;
    }

    ltd_image_cache_drop(&rlottie->imgdsc);

    if(rlottie->allocated_buf) {
        free(rlottie->allocated_buf);
        rlottie->allocated_buf = NULL;
        rlottie->allocated_buffer_size = 0;
    }
}

static void next_frame_task_cb(ltd_timer_t * t)
{
    ltd_obj_t * obj = ltd_timer_get_user_data(t);
    ltd_lottie_t * rlottie = (ltd_lottie_t *) obj;

    if((rlottie->play_ctrl & LTD_RLOTTIE_CTRL_PAUSE) == LTD_RLOTTIE_CTRL_PAUSE) {
        if(rlottie->current_frame == rlottie->dest_frame) {
            /* Pause the timer too when it has run once to avoid CPU consumption */
            ltd_timer_pause(t);
            return;
        }
        rlottie->dest_frame = rlottie->current_frame;
    }
    else {
        if((rlottie->play_ctrl & LTD_RLOTTIE_CTRL_BACKWARD) == LTD_RLOTTIE_CTRL_BACKWARD) {
            if(rlottie->current_frame > 0)
                --rlottie->current_frame;
            else { /* Looping ? */
                if((rlottie->play_ctrl & LTD_RLOTTIE_CTRL_LOOP) == LTD_RLOTTIE_CTRL_LOOP)
                    rlottie->current_frame = rlottie->total_frames - 1;
                else {
                    ltd_obj_send_event(obj, GUI_EVENT_READY, NULL);
                    ltd_timer_pause(t);
                    return;
                }
            }
        }
        else {
            if(rlottie->current_frame < rlottie->total_frames)
                ++rlottie->current_frame;
            else { /* Looping ? */
                if((rlottie->play_ctrl & LTD_RLOTTIE_CTRL_LOOP) == LTD_RLOTTIE_CTRL_LOOP)
                    rlottie->current_frame = 0;
                else {
                    ltd_obj_send_event(obj, GUI_EVENT_READY, NULL);
                    ltd_timer_pause(t);
                    return;
                }
            }
        }
    }

    lottie_animation_render(
        rlottie->animation,
        rlottie->current_frame,
        rlottie->allocated_buf,
        rlottie->imgdsc.header.w,
        rlottie->imgdsc.header.h,
        rlottie->scanline_width
    );

    ltd_obj_invalidate(obj);
}

void ltd_lottie_set_play_mode(ltd_obj_t* lottie, uint32_t mode)
{
    ltd_lottie_t * rlottie = (ltd_lottie_t *)lottie;
    rlottie->play_ctrl = mode;

    if(rlottie->task && (rlottie->dest_frame != rlottie->current_frame ||
                        (rlottie->play_ctrl & LTD_RLOTTIE_CTRL_PAUSE) == LTD_RLOTTIE_CTRL_PLAY)) {
        ltd_timer_resume(rlottie->task);
    }
}

void ltd_lottie_animation_pause(ltd_obj_t* lottie)
{
    ltd_lottie_set_play_mode(lottie, LTD_RLOTTIE_CTRL_PAUSE);
}

void ltd_lottie_animation_play_once(ltd_obj_t* lottie)
{
    ltd_lottie_set_play_mode(lottie, LTD_RLOTTIE_CTRL_PLAY);
}

void ltd_lottie_animation_play_loop(ltd_obj_t* lottie)
{
    ltd_lottie_set_play_mode(lottie, LTD_RLOTTIE_CTRL_LOOP);
}

void ltd_lottie_animation_play_forward(ltd_obj_t* lottie)
{
    ltd_lottie_set_play_mode(lottie, LTD_RLOTTIE_CTRL_FORWARD);
}

void ltd_lottie_animation_play_backward(ltd_obj_t* lottie)
{
    ltd_lottie_set_play_mode(lottie, LTD_RLOTTIE_CTRL_BACKWARD);
}

#endif /*CONFIG_USE_LOTTIE*/