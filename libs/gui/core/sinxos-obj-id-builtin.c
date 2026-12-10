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

#include "sinxos/gui/sinxos-gui-global.h"


typedef struct _class_info_t {
    const sinxos_obj_class_t * class_p;
    uint32_t obj_count;
} class_info_t;


#ifdef CONFIG_USE_OBJ_ID

void sinxos_obj_assign_id(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    assert(obj && class_p);

    uint32_t i;
    uint32_t id = 0;
    sinxos_gui_global_t * global = SINXOS_GLOBAL_DEFAULT();
    class_info_t * info = NULL;

    if(obj == NULL || class_p == NULL) return;
    if(global == NULL) return;

    obj->id = NULL;

    for(i = 0; i < global->objid_count; i ++) {
        info = ((class_info_t *)global->objid_array) + i;
        if(class_p == info->class_p) break;
    }

    /*Resize array*/
    if(i == global->objid_count) {
        void * array = realloc(global->objid_array, sizeof(class_info_t) * (global->objid_count + 1));
        assert(array);
        if(array == NULL) return;
        global->objid_array = array;
        global->objid_count ++;
        info = ((class_info_t *)global->objid_array) + i;
        info->obj_count = 0;
        info->class_p = class_p;
    }

    id = ++info->obj_count;

    obj->id = (void *)(uintptr_t)id;
}

void sinxos_obj_free_id(sinxos_obj_t * obj)
{
}

const char * sinxos_obj_stringify_id(sinxos_obj_t * obj, char * buf, uint32_t len)
{
    const char * name;
    if(obj == NULL || obj->class_p == NULL) return NULL;
    if(buf == NULL) return NULL;

    name = obj->class_p->name;
    if(name == NULL) name = "nameless";

    snprintf(buf, len, "%s%" PRIu32 "", name, (uint32_t)(uintptr_t)obj->id);
    return buf;
}

void sinxos_objid_builtin_destroy(void)
{
    sinxos_gui_global_t * global = SINXOS_GLOBAL_DEFAULT();
    if(global == NULL) return;

    free(global->objid_array);
    global->objid_count = 0;
}

#endif /*CONFIG_USE_OBJ_ID*/
