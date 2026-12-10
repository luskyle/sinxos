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

#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/controls/image-decoder/ltd-gif-decoder.h"
#include "sinxos/gui/controls/image-decoder/gif/gifdec.h"
#include "sinxos/gui/controls/ltd-image-private.h"

#ifdef CONFIG_USE_GIF

#define MY_CLASS    &ltd_gif_class

static void ltd_gif_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_gif_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void next_frame_task_cb(ltd_timer_t * t);


const ltd_obj_class_t ltd_gif_class = {
    .constructor_cb = ltd_gif_constructor,
    .destructor_cb = ltd_gif_destructor,
    .instance_size = sizeof(ltd_gif_t),
    .base_class = &ltd_image_class,
    .name = "gif",
};


ltd_obj_t * ltd_gif_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

void ltd_gif_set_src(ltd_obj_t * obj, const void * src)
{
    ltd_gif_t * gifobj = (ltd_gif_t *) obj;

    /*Close previous gif if any*/
    if(gifobj->gif) {
        ltd_image_cache_drop(ltd_image_get_src(obj));

        gd_close_gif(gifobj->gif);
        gifobj->gif = NULL;
        gifobj->imgdsc.data = NULL;
    }

    if(ltd_image_src_get_type(src) == LTD_IMAGE_SRC_VARIABLE) {
        const ltd_image_dsc_t * img_dsc = src;
        gifobj->gif = gd_open_gif_data(img_dsc->data);
    }
    else if(ltd_image_src_get_type(src) == LTD_IMAGE_SRC_FILE) {
        gifobj->gif = gd_open_gif_file(src);
    }
    if(gifobj->gif == NULL) {
        LTD_LOG_WARN("Couldn't load the source");
        return;
    }

    gifobj->imgdsc.data = gifobj->gif->canvas;
    gifobj->imgdsc.header.cf = LTD_COLOR_FORMAT_ARGB8888;
    gifobj->imgdsc.header.h = gifobj->gif->height;
    gifobj->imgdsc.header.w = gifobj->gif->width;
    gifobj->last_call = ltd_tick_get();

    ltd_image_set_src(obj, &gifobj->imgdsc);

    ltd_timer_resume(gifobj->timer);
    ltd_timer_reset(gifobj->timer);

    next_frame_task_cb(gifobj->timer);

}

void ltd_gif_restart(ltd_obj_t * obj)
{
    ltd_gif_t * gifobj = (ltd_gif_t *) obj;

    if(gifobj->gif == NULL) {
        LTD_LOG_WARN("Gif resource not loaded correctly");
        return;
    }

    gd_rewind(gifobj->gif);
    ltd_timer_resume(gifobj->timer);
    ltd_timer_reset(gifobj->timer);
}

void ltd_gif_pause(ltd_obj_t * obj)
{
    ltd_gif_t * gifobj = (ltd_gif_t *) obj;
    ltd_timer_pause(gifobj->timer);
}

void ltd_gif_resume(ltd_obj_t * obj)
{
    ltd_gif_t * gifobj = (ltd_gif_t *) obj;

    if(gifobj->gif == NULL) {
        LTD_LOG_WARN("Gif resource not loaded correctly");
        return;
    }

    ltd_timer_resume(gifobj->timer);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_gif_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_gif_t * gifobj = (ltd_gif_t *) obj;

    gifobj->gif = NULL;
    gifobj->timer = ltd_timer_create(next_frame_task_cb, 10, obj);
    ltd_timer_pause(gifobj->timer);
}

static void ltd_gif_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_gif_t * gifobj = (ltd_gif_t *) obj;

    ltd_image_cache_drop(ltd_image_get_src(obj));

    if(gifobj->gif)
        gd_close_gif(gifobj->gif);
    ltd_timer_delete(gifobj->timer);
}

static void next_frame_task_cb(ltd_timer_t * t)
{
    ltd_obj_t * obj = t->user_data;
    ltd_gif_t * gifobj = (ltd_gif_t *) obj;
    uint32_t elaps = ltd_tick_elaps(gifobj->last_call);
    if(elaps < gifobj->gif->gce.delay * 10) return;

    gifobj->last_call = ltd_tick_get();

    int has_next = gd_get_frame(gifobj->gif);
    if(has_next == 0) {
        /*It was the last repeat*/
        bool res = ltd_obj_send_event(obj, GUI_EVENT_READY, NULL);
        ltd_timer_pause(t);
        if(res != 0) return;
    }

    gd_render_frame(gifobj->gif, (uint8_t *)gifobj->imgdsc.data);

    ltd_image_cache_drop(ltd_image_get_src(obj));
    ltd_obj_invalidate(obj);
}

#endif /*CONFIG_USE_GIF*/