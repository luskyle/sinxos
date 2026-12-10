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

#include "sinxos/assert.h"

#include "sinxos/sinxos-array.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


void sinxos_array_init(sinxos_array_t * array, uint32_t capacity, uint32_t element_size)
{
    array->size = 0;
    array->capacity = capacity;
    array->element_size = element_size;

    array->data = malloc(capacity * element_size);
    assert(array->data);
}

void sinxos_array_deinit(sinxos_array_t * array)
{
    if(array->data) {
        free(array->data);
        array->data = NULL;
    }

    array->size = 0;
    array->capacity = 0;
}

void sinxos_array_copy(sinxos_array_t * target, const sinxos_array_t * source)
{
    if(sinxos_array_is_empty(source)) {
        return;
    }
    sinxos_array_deinit(target);
    sinxos_array_init(target, source->capacity, source->element_size);
    memcpy(target->data, source->data, source->size * source->element_size);
    target->size = source->size;
}

bool sinxos_array_remove(sinxos_array_t * array, uint32_t index)
{
    if(index >= array->size) {
        return false;
    }

    /*Shortcut*/
    if(index == array->size - 1) {
        sinxos_array_resize(array, array->size - 1);
        return true;
    }

    uint8_t * start = sinxos_array_at(array, index);
    uint8_t * remaining = start + array->element_size;
    uint32_t remaining_size = (array->size - index - 1) * array->element_size;
    memcpy(start, remaining, remaining_size);
    sinxos_array_resize(array, array->size - 1);
    return true;
}

bool sinxos_array_erase(sinxos_array_t * array, uint32_t start, uint32_t end)
{
    if(end > array->size) {
        end = array->size;
    }

    if(start >= end) {
        return false;
    }

    /*Shortcut*/
    if(end == array->size) {
        sinxos_array_resize(array, start);
        return true;
    }

    uint8_t * start_p = sinxos_array_at(array, start);
    uint8_t * remaining = start_p + (end - start) * array->element_size;
    uint32_t remaining_size = (array->size - end) * array->element_size;
    memcpy(start_p, remaining, remaining_size);
    sinxos_array_resize(array, array->size - (end - start));
    return true;
}

void sinxos_array_resize(sinxos_array_t * array, uint32_t new_capacity)
{
    uint8_t * data = realloc(array->data, new_capacity * array->element_size);
    assert(data);
    
    array->data = data;
    array->capacity = new_capacity;
    if(array->size > new_capacity) {
        array->size = new_capacity;
    }
}

bool sinxos_array_concat(sinxos_array_t * array, const sinxos_array_t * other)
{
    assert(array->data);
    uint32_t size = other->size;
    if(array->size + size > array->capacity) {
        /*array is full*/
        sinxos_array_resize(array, array->size + size);
    }

    uint8_t * data = array->data + array->size * array->element_size;
    memcpy(data, other->data, array->element_size * size);
    array->size += size;
    return true;
}

bool sinxos_array_push_back(sinxos_array_t * array, const void * element)
{
    assert(array->data);

    if(array->size == array->capacity) {
        /*array is full*/
        sinxos_array_resize(array, array->capacity + 1);
    }

    uint8_t * data = array->data + array->size * array->element_size;
    memcpy(data, element, array->element_size);
    array->size++;
    return true;
}

void * sinxos_array_at(const sinxos_array_t * array, uint32_t index)
{
    if(index >= array->size) {
        return NULL;
    }

    assert(array->data);
    return array->data + index * array->element_size;
}

bool sinxos_array_assign(sinxos_array_t * array, uint32_t index, const void * value)
{
    uint8_t * data = sinxos_array_at(array, index);
    if(data == NULL) return false;

    memcpy(data, value, array->element_size);
    return true;
}
