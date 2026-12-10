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


#include "sinxos/stdint.h"
#include "sinxos/stddef.h"
#include "sinxos/stdbool.h"


/** Description of a array*/
typedef struct {
    uint8_t * data;
    uint32_t size;
    uint32_t capacity;
    uint32_t element_size;
} sinxos_array_t;


/**
 * Init an array.
 * @param array pointer to an `sinxos_array_t` variable to initialize
 * @param capacity the initial capacity of the array
 * @param element_size the size of an element in bytes
 */
void sinxos_array_init(sinxos_array_t * array, uint32_t capacity, uint32_t element_size);

/**
 * Resize the array to the given capacity.
 * @note if the new capacity is smaller than the current size, the array will be truncated.
 * @param array pointer to an `sinxos_array_t` variable
 * @param new_capacity the new capacity of the array
 */
void sinxos_array_resize(sinxos_array_t * array, uint32_t new_capacity);

/**
 * Deinit the array, and free the allocated memory
 * @param array pointer to an `sinxos_array_t` variable to deinitialize
 */
void sinxos_array_deinit(sinxos_array_t * array);

/**
 * Return how many elements are stored in the array.
 * @param array pointer to an `sinxos_array_t` variable
 * @return the number of elements stored in the array
 */
static inline uint32_t sinxos_array_size(const sinxos_array_t * array)
{
    return array->size;
}

/**
 * Return the capacity of the array, i.e. how many elements can be stored.
 * @param array pointer to an `sinxos_array_t` variable
 * @return the capacity of the array
 */
static inline uint32_t sinxos_array_capacity(const sinxos_array_t * array)
{
    return array->capacity;
}

/**
 * Return if the array is empty
 * @param array pointer to an `sinxos_array_t` variable
 * @return true: array is empty; false: array is not empty
 */
static inline bool sinxos_array_is_empty(const sinxos_array_t * array)
{
    return array->size == 0;
}

/**
 * Return if the array is full
 * @param array pointer to an `sinxos_array_t` variable
 * @return true: array is full; false: array is not full
 */
static inline bool sinxos_array_is_full(const sinxos_array_t * array)
{
    return array->size == array->capacity;
}

/**
 * Copy an array to another.
 * @note this will create a new array with the same capacity and size as the source array.
 * @param target pointer to an `sinxos_array_t` variable to copy to
 * @param source pointer to an `sinxos_array_t` variable to copy from
 */
void sinxos_array_copy(sinxos_array_t * target, const sinxos_array_t * source);

/**
 * Remove all elements in array.
 * @param array pointer to an `sinxos_array_t` variable
 */
static inline void sinxos_array_clear(sinxos_array_t * array)
{
    array->size = 0;
}

/**
 * Remove the element at the specified position in the array.
 * @param array pointer to an `sinxos_array_t` variable
 * @param index the index of the element to remove
 * @return true: success, otherwise: error
 */
bool sinxos_array_remove(sinxos_array_t * array, uint32_t index);

/**
 * Remove from the array either a single element or a range of elements ([start, end)).
 * @note This effectively reduces the container size by the number of elements removed.
 * @note When start equals to end, the function has no effect.
 * @param array pointer to an `sinxos_array_t` variable
 * @param start the index of the first element to be removed
 * @param end the index of the first element that is not to be removed
 * @return true: success, otherwise: error
 */
bool sinxos_array_erase(sinxos_array_t * array, uint32_t start, uint32_t end);

/**
 * Concatenate two arrays. Adds new elements to the end of the array.
 * @note The destination array is automatically expanded as necessary.
 * @param array pointer to an `sinxos_array_t` variable
 * @param other pointer to the array to concatenate
 * @return true: success, otherwise: error
 */
bool sinxos_array_concat(sinxos_array_t * array, const sinxos_array_t * other);

/**
 * Push back element. Adds a new element to the end of the array.
 * If the array capacity is not enough for the new element, the array will be resized automatically.
 * @param array pointer to an `sinxos_array_t` variable
 * @param element pointer to the element to add
 * @return true: success, otherwise: error
 */
bool sinxos_array_push_back(sinxos_array_t * array, const void * element);

/**
 * Assigns one content to the array, replacing its current content.
 * @param array pointer to an `sinxos_array_t` variable
 * @param index the index of the element to replace
 * @param value pointer to the elements to add
 * @return true: success; false: error
 */
bool sinxos_array_assign(sinxos_array_t * array, uint32_t index, const void * value);

/**
 * Returns a pointer to the element at position n in the array.
 * @param array pointer to an `sinxos_array_t` variable
 * @param index the index of the element to return
 * @return a pointer to the requested element, NULL if `index` is out of range
 */
void * sinxos_array_at(const sinxos_array_t * array, uint32_t index);

/**
 * Returns a pointer to the first element in the array.
 * @param array pointer to an `sinxos_array_t` variable
 * @return a pointer to the first element in the array
 */
static inline void * sinxos_array_front(const sinxos_array_t * array)
{
    return sinxos_array_at(array, 0);
}

/**
 * Returns a pointer to the last element in the array.
 * @param array pointer to an `sinxos_array_t` variable
 */
static inline void * sinxos_array_back(const sinxos_array_t * array)
{
    return sinxos_array_at(array, sinxos_array_size(array) - 1);
}

/**********************
 *      MACROS
 **********************/

#ifdef __cplusplus
} /*extern "C"*/
#endif
