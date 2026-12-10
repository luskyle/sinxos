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

#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/image-decoder/sinxos-gif-decoder.h"
#include "sinxos/gui/controls/image-decoder/gif/gifdec.h"
#include "sinxos/gui/controls/sinxos-image-private.h"

#ifdef CONFIG_USE_GIF

#define MY_CLASS    &sinxos_gif_class

static void sinxos_gif_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_gif_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void next_frame_task_cb(sinxos_timer_t * t);


const sinxos_obj_class_t sinxos_gif_class = {
    .constructor_cb = sinxos_gif_constructor,
    .destructor_cb = sinxos_gif_destructor,
    .instance_size = sizeof(sinxos_gif_t),
    .base_class = &sinxos_image_class,
    .name = "gif",
};


sinxos_obj_t * sinxos_gif_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

void sinxos_gif_set_src(sinxos_obj_t * obj, const void * src)
{
    sinxos_gif_t * gifobj = (sinxos_gif_t *) obj;

    /*Close previous gif if any*/
    if(gifobj->gif) {
        sinxos_image_cache_drop(sinxos_image_get_src(obj));

        gd_close_gif(gifobj->gif);
        gifobj->gif = NULL;
        gifobj->imgdsc.data = NULL;
    }

    if(sinxos_image_src_get_type(src) == SINXOS_IMAGE_SRC_VARIABLE) {
        const sinxos_image_dsc_t * img_dsc = src;
        gifobj->gif = gd_open_gif_data(img_dsc->data);
    }
    else if(sinxos_image_src_get_type(src) == SINXOS_IMAGE_SRC_FILE) {
        gifobj->gif = gd_open_gif_file(src);
    }
    if(gifobj->gif == NULL) {
        SINXOS_LOG_WARN("Couldn't load the source");
        return;
    }

    gifobj->imgdsc.data = gifobj->gif->canvas;
    gifobj->imgdsc.header.cf = SINXOS_COLOR_FORMAT_ARGB8888;
    gifobj->imgdsc.header.h = gifobj->gif->height;
    gifobj->imgdsc.header.w = gifobj->gif->width;
    gifobj->last_call = sinxos_tick_get();

    sinxos_image_set_src(obj, &gifobj->imgdsc);

    sinxos_timer_resume(gifobj->timer);
    sinxos_timer_reset(gifobj->timer);

    next_frame_task_cb(gifobj->timer);

}

void sinxos_gif_restart(sinxos_obj_t * obj)
{
    sinxos_gif_t * gifobj = (sinxos_gif_t *) obj;

    if(gifobj->gif == NULL) {
        SINXOS_LOG_WARN("Gif resource not loaded correctly");
        return;
    }

    gd_rewind(gifobj->gif);
    sinxos_timer_resume(gifobj->timer);
    sinxos_timer_reset(gifobj->timer);
}

void sinxos_gif_pause(sinxos_obj_t * obj)
{
    sinxos_gif_t * gifobj = (sinxos_gif_t *) obj;
    sinxos_timer_pause(gifobj->timer);
}

void sinxos_gif_resume(sinxos_obj_t * obj)
{
    sinxos_gif_t * gifobj = (sinxos_gif_t *) obj;

    if(gifobj->gif == NULL) {
        SINXOS_LOG_WARN("Gif resource not loaded correctly");
        return;
    }

    sinxos_timer_resume(gifobj->timer);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_gif_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_gif_t * gifobj = (sinxos_gif_t *) obj;

    gifobj->gif = NULL;
    gifobj->timer = sinxos_timer_create(next_frame_task_cb, 10, obj);
    sinxos_timer_pause(gifobj->timer);
}

static void sinxos_gif_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_gif_t * gifobj = (sinxos_gif_t *) obj;

    sinxos_image_cache_drop(sinxos_image_get_src(obj));

    if(gifobj->gif)
        gd_close_gif(gifobj->gif);
    sinxos_timer_delete(gifobj->timer);
}

static void next_frame_task_cb(sinxos_timer_t * t)
{
    sinxos_obj_t * obj = t->user_data;
    sinxos_gif_t * gifobj = (sinxos_gif_t *) obj;
    uint32_t elaps = sinxos_tick_elaps(gifobj->last_call);
    if(elaps < gifobj->gif->gce.delay * 10) return;

    gifobj->last_call = sinxos_tick_get();

    int has_next = gd_get_frame(gifobj->gif);
    if(has_next == 0) {
        /*It was the last repeat*/
        bool res = sinxos_obj_send_event(obj, GUI_EVENT_READY, NULL);
        sinxos_timer_pause(t);
        if(res != 0) return;
    }

    gd_render_frame(gifobj->gif, (uint8_t *)gifobj->imgdsc.data);

    sinxos_image_cache_drop(sinxos_image_get_src(obj));
    sinxos_obj_invalidate(obj);
}

#endif /*CONFIG_USE_GIF*/