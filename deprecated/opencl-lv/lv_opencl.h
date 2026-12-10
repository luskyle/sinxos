/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* sinxos-ext-gui is free software: you can redistribute it and/or modify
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
* with sinxos-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"

#ifdef CONFIG_USE_OPENCL

#include <CL/cl.h>

typedef cl_platform_id lv_cl_platform_id;
typedef cl_context lv_cl_context;
typedef cl_device_id lv_cl_device_id;

typedef struct _lv_cl_device_info
{
    char* name;
    uint32_t frequency;
    uint32_t global_size;
    int image_support;
}lv_cl_device_info;

typedef struct _lv_cl_device_info_list
{
    int heap_size;
    int size;
    lv_cl_device_info** data;
}lv_cl_device_info_list;


typedef struct _lv_cl_platform_info
{
    char* name;
    char* profile;
    char* version;
    char* vendor;
    lv_cl_platform_id platform_id;
    lv_cl_device_info_list* device_list;
}lv_cl_platform_info;

typedef struct _lv_cl_platform_info_list
{
    int heap_size;
    int size;
    lv_cl_platform_info** data;
}lv_cl_platform_info_list;

typedef struct _lv_cl_sysinfo
{
    lv_cl_platform_info_list* platform_list;
}lv_cl_sysinfo;


lv_cl_sysinfo* sinxos_opencl_init();
lv_cl_context lv_opencl_create_context(lv_cl_platform_id platform);

cl_platform_id lv_get_platform(int id);
cl_device_id lv_get_device(int id, cl_platform_id platform);

char* lv_load_cl_code(char* path);

cl_context sinxos_get_cl_context();
cl_command_queue sinxos_get_cl_cmdqueue();

void lv_program_build(cl_program program);

void lv_opencl_deinit();

cl_kernel sinxos_get_kernel_process_image_row();
cl_kernel sinxos_get_kernel_process_image_row_with_mask();

#endif


#ifdef __cplusplus
}
#endif