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

#include "sinxos/ltd-array.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


void ltd_array_init(ltd_array_t * array, uint32_t capacity, uint32_t element_size)
{
    array->size = 0;
    array->capacity = capacity;
    array->element_size = element_size;

    array->data = malloc(capacity * element_size);
    assert(array->data);
}

void ltd_array_deinit(ltd_array_t * array)
{
    if(array->data) {
        free(array->data);
        array->data = NULL;
    }

    array->size = 0;
    array->capacity = 0;
}

void ltd_array_copy(ltd_array_t * target, const ltd_array_t * source)
{
    if(ltd_array_is_empty(source)) {
        return;
    }
    ltd_array_deinit(target);
    ltd_array_init(target, source->capacity, source->element_size);
    memcpy(target->data, source->data, source->size * source->element_size);
    target->size = source->size;
}

bool ltd_array_remove(ltd_array_t * array, uint32_t index)
{
    if(index >= array->size) {
        return false;
    }

    /*Shortcut*/
    if(index == array->size - 1) {
        ltd_array_resize(array, array->size - 1);
        return true;
    }

    uint8_t * start = ltd_array_at(array, index);
    uint8_t * remaining = start + array->element_size;
    uint32_t remaining_size = (array->size - index - 1) * array->element_size;
    memcpy(start, remaining, remaining_size);
    ltd_array_resize(array, array->size - 1);
    return true;
}

bool ltd_array_erase(ltd_array_t * array, uint32_t start, uint32_t end)
{
    if(end > array->size) {
        end = array->size;
    }

    if(start >= end) {
        return false;
    }

    /*Shortcut*/
    if(end == array->size) {
        ltd_array_resize(array, start);
        return true;
    }

    uint8_t * start_p = ltd_array_at(array, start);
    uint8_t * remaining = start_p + (end - start) * array->element_size;
    uint32_t remaining_size = (array->size - end) * array->element_size;
    memcpy(start_p, remaining, remaining_size);
    ltd_array_resize(array, array->size - (end - start));
    return true;
}

void ltd_array_resize(ltd_array_t * array, uint32_t new_capacity)
{
    uint8_t * data = realloc(array->data, new_capacity * array->element_size);
    assert(data);
    
    array->data = data;
    array->capacity = new_capacity;
    if(array->size > new_capacity) {
        array->size = new_capacity;
    }
}

bool ltd_array_concat(ltd_array_t * array, const ltd_array_t * other)
{
    assert(array->data);
    uint32_t size = other->size;
    if(array->size + size > array->capacity) {
        /*array is full*/
        ltd_array_resize(array, array->size + size);
    }

    uint8_t * data = array->data + array->size * array->element_size;
    memcpy(data, other->data, array->element_size * size);
    array->size += size;
    return true;
}

bool ltd_array_push_back(ltd_array_t * array, const void * element)
{
    assert(array->data);

    if(array->size == array->capacity) {
        /*array is full*/
        ltd_array_resize(array, array->capacity + 1);
    }

    uint8_t * data = array->data + array->size * array->element_size;
    memcpy(data, element, array->element_size);
    array->size++;
    return true;
}

void * ltd_array_at(const ltd_array_t * array, uint32_t index)
{
    if(index >= array->size) {
        return NULL;
    }

    assert(array->data);
    return array->data + index * array->element_size;
}

bool ltd_array_assign(ltd_array_t * array, uint32_t index, const void * value)
{
    uint8_t * data = ltd_array_at(array, index);
    if(data == NULL) return false;

    memcpy(data, value, array->element_size);
    return true;
}
