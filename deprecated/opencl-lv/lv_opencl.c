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

#include "lv_opencl.h"

#ifdef CONFIG_USE_OPENCL

#include "stdio.h"

lv_cl_platform_info_list* lv_cl_platform_info_list_init()
{
    lv_cl_platform_info_list* list = (lv_cl_platform_info_list*)malloc(sizeof(lv_cl_platform_info_list));
    list->heap_size = 1;
    list->size = 0;
    list->data = (lv_cl_platform_info**)malloc(sizeof(lv_cl_platform_info*) * list->heap_size);

    return list;
}

void lv_cl_platform_info_list_add(lv_cl_platform_info_list* list, lv_cl_platform_info* platform_info)
{
    while (list->size >= list->heap_size) {
        list->heap_size *= 2;
        list->data = (lv_cl_platform_info**) realloc(list->data, sizeof(lv_cl_platform_info*) * list->heap_size);
    }

    list->data[list->size++] = platform_info;
}

lv_cl_device_info_list* lv_cl_device_info_list_init()
{
    lv_cl_device_info_list* list = (lv_cl_device_info_list*)malloc(sizeof(lv_cl_device_info_list));
    list->heap_size = 1;
    list->size = 0;
    list->data = (lv_cl_device_info**)malloc(sizeof(lv_cl_device_info*) * list->heap_size);

    return list;
}

void lv_cl_device_info_list_add(lv_cl_device_info_list* list, lv_cl_device_info* device_info)
{
    while (list->size >= list->heap_size) {
        list->heap_size *= 2;
        list->data = (lv_cl_device_info**) realloc(list->data, sizeof(lv_cl_device_info*) * list->heap_size);
    }

    list->data[list->size++] = device_info;
}

char* get_opencl_platform_infor(cl_platform_id platform, cl_int id, cl_int* error)
{
    size_t size;
    cl_int err;
    err = clGetPlatformInfo(platform, id, 0, NULL, &size);
    char* value = (char*)malloc(size);
    err = clGetPlatformInfo(platform, id, size, value, NULL);
    error = &err;

    return value;
}

static cl_context g_context;
static cl_command_queue g_queue;
static cl_device_id g_device_id;
static cl_kernel kernel_process_image_row;
static cl_kernel kernel_process_image_row_with_mask;
static cl_kernel kernel_process_image_row_with_mask_opa;

lv_cl_sysinfo* sinxos_opencl_init()
{
    cl_int err;
    cl_platform_id* platforms;
    cl_int count_platform;

    lv_cl_sysinfo* sysinfo = (lv_cl_sysinfo*)malloc(sizeof(lv_cl_sysinfo));

    err = clGetPlatformIDs(0, NULL, &count_platform);
    platforms = (cl_platform_id*)malloc(sizeof(cl_platform_id) * count_platform);

    err = clGetPlatformIDs(count_platform, platforms, NULL);

    lv_cl_platform_info_list* platform_list = lv_cl_platform_info_list_init();
    for (int i = 0; i < count_platform; i++)
    {
        char* name = get_opencl_platform_infor(platforms[i], CL_PLATFORM_NAME, &err);
        printf("CL_PLATFORM_NAME:\033[0m\033[33m %s\033[0m \n", name);

        char* profile = get_opencl_platform_infor(platforms[i], CL_PLATFORM_PROFILE, &err);
        printf("CL_PLATFORM_PROFILE:\033[0m\033[33m %s\033[0m \n", profile);

        char* version = get_opencl_platform_infor(platforms[i], CL_PLATFORM_VERSION, &err);
        printf("CL_PLATFORM_VERSION:\033[0m\033[33m %s\033[0m \n", version);

        char* vendor = get_opencl_platform_infor(platforms[i], CL_PLATFORM_VENDOR, &err);
        printf("CL_PLATFORM_VENDOR:\033[0m\033[33m %s\033[0m \n", vendor);

        lv_cl_platform_info* info = (lv_cl_platform_info*)malloc(sizeof(lv_cl_platform_info));
        info->name = name;
        info->profile = profile;
        info->version = version;
        info->vendor = vendor;
        info->platform_id = platforms[i];

        cl_uint count_device;
        cl_device_id* devices;
        err = clGetDeviceIDs(platforms[i], CL_DEVICE_TYPE_ALL, 0, NULL, &count_device);
        devices = (cl_device_id*)malloc(sizeof(cl_device_id) * count_device);

        err = clGetDeviceIDs(platforms[i], CL_DEVICE_TYPE_ALL, count_device, devices, NULL);
        
        lv_cl_device_info_list* device_list = lv_cl_device_info_list_init();
        for (int j = 0; j < count_device; j++)
        {
            char device_name[100];
            err = clGetDeviceInfo(devices[j], CL_DEVICE_NAME, 100, &device_name, NULL);
            printf("CL_DEVICE_NAME:\033[0m\033[33m %s\033[0m \n", device_name);

            cl_uint frequency;
            err = clGetDeviceInfo(devices[j], CL_DEVICE_MAX_CLOCK_FREQUENCY, sizeof(cl_uint), &frequency, NULL);
            printf("CL_DEVICE_MAX_CLOCK_FREQUENCY:\033[0m\033[33m %d MHz\033[0m \n", frequency);

            cl_ulong global_size;
            err = clGetDeviceInfo(devices[j], CL_DEVICE_GLOBAL_MEM_SIZE, sizeof(cl_ulong), &global_size, NULL);
            printf("CL_DEVICE_GLOBAL_MEM_SIZE:\033[0m\033[33m %llu bytes\033[0m \n", global_size);

            cl_bool image_support;
            err = clGetDeviceInfo(devices[j], CL_DEVICE_IMAGE_SUPPORT, sizeof(cl_bool), &image_support, NULL);
            printf("CL_DEVICE_IMAGE_SUPPORT:\033[0m\033[33m %d\033[0m \n", image_support);

            lv_cl_device_info* device_info = (lv_cl_device_info*)malloc(sizeof(lv_cl_device_info));
            device_info->name = device_name;
            device_info->frequency = frequency;
            device_info->global_size = global_size;
            device_info->image_support = image_support;
            lv_cl_device_info_list_add(device_list, device_info);
        }

        info->device_list = device_list;
        lv_cl_platform_info_list_add(platform_list, info);
    }

    sysinfo->platform_list = platforms;

    // init queue & context
    cl_platform_id platform_id = lv_get_platform(1);
    g_device_id = lv_get_device(1, platform_id);

    g_context = lv_opencl_create_context(platform_id);
    g_queue = clCreateCommandQueue(g_context, g_device_id, 0, &err);

    // 编译OpenCL程序
    char* source = lv_load_cl_code("D:/Personal/Project/sinxos/sinxos-ext-gui/core/draw/sw/blend/opencl_rgb565.cl");
    cl_program program = clCreateProgramWithSource(g_context, 1, &source, NULL, &err);
    lv_program_build(program);
    kernel_process_image_row = clCreateKernel(program, "process_image_row", &err);
    kernel_process_image_row_with_mask = clCreateKernel(program, "process_image_row_with_mask", &err);
    kernel_process_image_row_with_mask_opa = clCreateKernel(program, "process_image_row_with_mask_opa", &err);

    return sysinfo;
}

cl_context sinxos_get_cl_context()
{
    return g_context;
}

cl_command_queue sinxos_get_cl_cmdqueue()
{
    return g_queue;
}

cl_kernel sinxos_get_kernel_process_image_row()
{
    return kernel_process_image_row;
}

cl_kernel sinxos_get_kernel_process_image_row_with_mask()
{
    return kernel_process_image_row_with_mask;
}

cl_kernel lv_get_kernel_process_image_row_with_mask_opa()
{
    return kernel_process_image_row_with_mask_opa;
}

void lv_program_build(cl_program program)
{
    cl_int err = clBuildProgram(program, 1, &g_device_id, NULL, NULL, NULL);
    if (err != CL_SUCCESS) {
        // 获取编译日志
        size_t log_size;
        clGetProgramBuildInfo(program, g_device_id, CL_PROGRAM_BUILD_LOG, 0, NULL, &log_size);
        char *log = (char *)malloc(log_size);
        clGetProgramBuildInfo(program, g_device_id, CL_PROGRAM_BUILD_LOG, log_size, log, NULL);
        printf("Build log: %s\n", log);
        free(log);
    }
}

lv_cl_context lv_opencl_create_context(lv_cl_platform_id platform)
{
    cl_int err;

    cl_context_properties properties[] = {
        CL_CONTEXT_PLATFORM,
        (cl_context_properties)platform,
        0
    };

    cl_context context = clCreateContextFromType(properties, CL_DEVICE_TYPE_GPU, NULL, NULL, &err);
    return context;
}

cl_platform_id lv_get_platform(int id)
{
    printf("get platform %d... \n", id);

    cl_int err;
    cl_platform_id* platforms;
    cl_int count_platform;

    err = clGetPlatformIDs(0, NULL, &count_platform);
    platforms = (cl_platform_id*)malloc(sizeof(cl_platform_id) * count_platform);

    if(id > count_platform)
    {
        printf("no platform %d... \n", id);
        return NULL;
    }

    err = clGetPlatformIDs(count_platform, platforms, NULL);
    return platforms[id - 1];
}

cl_device_id lv_get_device(int id, cl_platform_id platform)
{
    printf("get device %d... \n", id);

    cl_int err;
    cl_uint count_device;
    cl_device_id* devices;
    err = clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, 0, NULL, &count_device);

    if (id > count_device)
    {
        printf("no device %d... \n", id);
        return NULL;
    }

    devices = (cl_device_id*)malloc(sizeof(cl_device_id) * count_device);
    err = clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, count_device, devices, NULL);
    return devices[id - 1];
}

char* lv_load_cl_code(char* path)
{
    FILE* file = fopen(path, "r");
    if (!file) {
        fprintf(stderr, "Could not load file from '%s'\n", path);
        return NULL;
    }

    fseek(file, 0, SEEK_END);
    int size = ftell(file);
    fseek(file, 0, SEEK_SET);

    char* buf = (char*) malloc(sizeof(char) * size + 1);
    fread(buf, 1, size, file);
    fclose(file);
    buf[size] = '\0';

    return buf;
}






void lv_opencl_deinit()
{

}

#endif