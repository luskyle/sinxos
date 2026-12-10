
#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/stdint.h"
#include "sinxos/stddef.h"
#include "sinxos/stdbool.h"


/** Dummy type to make handling easier*/
typedef uint8_t sinxos_ll_node_t;

/** Description of a linked list*/
typedef struct {
    uint32_t n_size;
    sinxos_ll_node_t * head;
    sinxos_ll_node_t * tail;
} sinxos_ll_t;


/**
 * Initialize linked list
 * @param ll_p pointer to sinxos_ll_t variable
 * @param node_size the size of 1 node in bytes
 */
void sinxos_ll_init(sinxos_ll_t * ll_p, uint32_t node_size);

/**
 * Add a new head to a linked list
 * @param ll_p pointer to linked list
 * @return pointer to the new head
 */
void * sinxos_ll_ins_head(sinxos_ll_t * ll_p);

/**
 * Insert a new node in front of the n_act node
 * @param ll_p pointer to linked list
 * @param n_act pointer a node
 * @return pointer to the new node
 */
void * sinxos_ll_ins_prev(sinxos_ll_t * ll_p, void * n_act);

/**
 * Add a new tail to a linked list
 * @param ll_p pointer to linked list
 * @return pointer to the new tail
 */
void * sinxos_ll_ins_tail(sinxos_ll_t * ll_p);

/**
 * Remove the node 'node_p' from 'll_p' linked list.
 * It does not free the memory of node.
 * @param ll_p pointer to the linked list of 'node_p'
 * @param node_p pointer to node in 'll_p' linked list
 */
void sinxos_ll_remove(sinxos_ll_t * ll_p, void * node_p);

void sinxos_ll_clear_custom(sinxos_ll_t * ll_p, void(*cleanup)(void *));

/**
 * Remove and free all elements from a linked list. The list remain valid but become empty.
 * @param ll_p pointer to linked list
 */
static inline void sinxos_ll_clear(sinxos_ll_t * ll_p)
{
    sinxos_ll_clear_custom(ll_p, NULL);
}

/**
 * Move a node to a new linked list
 * @param ll_ori_p pointer to the original (old) linked list
 * @param ll_new_p pointer to the new linked list
 * @param node pointer to a node
 * @param head true: be the head in the new list
 *             false be the tail in the new list
 */
void sinxos_ll_chg_list(sinxos_ll_t * ll_ori_p, sinxos_ll_t * ll_new_p, void * node, bool head);

/**
 * Return with head node of the linked list
 * @param ll_p pointer to linked list
 * @return pointer to the head of 'll_p'
 */
void * sinxos_ll_get_head(const sinxos_ll_t * ll_p);

/**
 * Return with tail node of the linked list
 * @param ll_p pointer to linked list
 * @return pointer to the tail of 'll_p'
 */
void * sinxos_ll_get_tail(const sinxos_ll_t * ll_p);

/**
 * Return with the pointer of the next node after 'n_act'
 * @param ll_p pointer to linked list
 * @param n_act pointer a node
 * @return pointer to the next node
 */
void * sinxos_ll_get_next(const sinxos_ll_t * ll_p, const void * n_act);

/**
 * Return with the pointer of the previous node after 'n_act'
 * @param ll_p pointer to linked list
 * @param n_act pointer a node
 * @return pointer to the previous node
 */
void * sinxos_ll_get_prev(const sinxos_ll_t * ll_p, const void * n_act);

/**
 * Return the length of the linked list.
 * @param ll_p pointer to linked list
 * @return length of the linked list
 */
uint32_t sinxos_ll_get_len(const sinxos_ll_t * ll_p);

/**
 * Move a node before an other node in the same linked list
 * @param ll_p pointer to a linked list
 * @param n_act pointer to node to move
 * @param n_after pointer to a node which should be after `n_act`
 */
void sinxos_ll_move_before(sinxos_ll_t * ll_p, void * n_act, void * n_after);

/**
 * Check if a linked list is empty
 * @param ll_p pointer to a linked list
 * @return true: the linked list is empty; false: not empty
 */
bool sinxos_ll_is_empty(sinxos_ll_t * ll_p);


#define SINXOS_LL_READ(list, i) for(i = sinxos_ll_get_head(list); i != NULL; i = sinxos_ll_get_next(list, i))

#define SINXOS_LL_READ_BACK(list, i) for(i = sinxos_ll_get_tail(list); i != NULL; i = sinxos_ll_get_prev(list, i))


#ifdef __cplusplus
} /*extern "C"*/
#endif
