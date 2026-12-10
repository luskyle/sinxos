
#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/stdint.h"
#include "sinxos/stddef.h"
#include "sinxos/stdbool.h"


/** Dummy type to make handling easier*/
typedef uint8_t ltd_ll_node_t;

/** Description of a linked list*/
typedef struct {
    uint32_t n_size;
    ltd_ll_node_t * head;
    ltd_ll_node_t * tail;
} ltd_ll_t;


/**
 * Initialize linked list
 * @param ll_p pointer to ltd_ll_t variable
 * @param node_size the size of 1 node in bytes
 */
void ltd_ll_init(ltd_ll_t * ll_p, uint32_t node_size);

/**
 * Add a new head to a linked list
 * @param ll_p pointer to linked list
 * @return pointer to the new head
 */
void * ltd_ll_ins_head(ltd_ll_t * ll_p);

/**
 * Insert a new node in front of the n_act node
 * @param ll_p pointer to linked list
 * @param n_act pointer a node
 * @return pointer to the new node
 */
void * ltd_ll_ins_prev(ltd_ll_t * ll_p, void * n_act);

/**
 * Add a new tail to a linked list
 * @param ll_p pointer to linked list
 * @return pointer to the new tail
 */
void * ltd_ll_ins_tail(ltd_ll_t * ll_p);

/**
 * Remove the node 'node_p' from 'll_p' linked list.
 * It does not free the memory of node.
 * @param ll_p pointer to the linked list of 'node_p'
 * @param node_p pointer to node in 'll_p' linked list
 */
void ltd_ll_remove(ltd_ll_t * ll_p, void * node_p);

void ltd_ll_clear_custom(ltd_ll_t * ll_p, void(*cleanup)(void *));

/**
 * Remove and free all elements from a linked list. The list remain valid but become empty.
 * @param ll_p pointer to linked list
 */
static inline void ltd_ll_clear(ltd_ll_t * ll_p)
{
    ltd_ll_clear_custom(ll_p, NULL);
}

/**
 * Move a node to a new linked list
 * @param ll_ori_p pointer to the original (old) linked list
 * @param ll_new_p pointer to the new linked list
 * @param node pointer to a node
 * @param head true: be the head in the new list
 *             false be the tail in the new list
 */
void ltd_ll_chg_list(ltd_ll_t * ll_ori_p, ltd_ll_t * ll_new_p, void * node, bool head);

/**
 * Return with head node of the linked list
 * @param ll_p pointer to linked list
 * @return pointer to the head of 'll_p'
 */
void * ltd_ll_get_head(const ltd_ll_t * ll_p);

/**
 * Return with tail node of the linked list
 * @param ll_p pointer to linked list
 * @return pointer to the tail of 'll_p'
 */
void * ltd_ll_get_tail(const ltd_ll_t * ll_p);

/**
 * Return with the pointer of the next node after 'n_act'
 * @param ll_p pointer to linked list
 * @param n_act pointer a node
 * @return pointer to the next node
 */
void * ltd_ll_get_next(const ltd_ll_t * ll_p, const void * n_act);

/**
 * Return with the pointer of the previous node after 'n_act'
 * @param ll_p pointer to linked list
 * @param n_act pointer a node
 * @return pointer to the previous node
 */
void * ltd_ll_get_prev(const ltd_ll_t * ll_p, const void * n_act);

/**
 * Return the length of the linked list.
 * @param ll_p pointer to linked list
 * @return length of the linked list
 */
uint32_t ltd_ll_get_len(const ltd_ll_t * ll_p);

/**
 * Move a node before an other node in the same linked list
 * @param ll_p pointer to a linked list
 * @param n_act pointer to node to move
 * @param n_after pointer to a node which should be after `n_act`
 */
void ltd_ll_move_before(ltd_ll_t * ll_p, void * n_act, void * n_after);

/**
 * Check if a linked list is empty
 * @param ll_p pointer to a linked list
 * @return true: the linked list is empty; false: not empty
 */
bool ltd_ll_is_empty(ltd_ll_t * ll_p);


#define LTD_LL_READ(list, i) for(i = ltd_ll_get_head(list); i != NULL; i = ltd_ll_get_next(list, i))

#define LTD_LL_READ_BACK(list, i) for(i = ltd_ll_get_tail(list); i != NULL; i = ltd_ll_get_prev(list, i))


#ifdef __cplusplus
} /*extern "C"*/
#endif
