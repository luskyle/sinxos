
#include "sinxos-conf.h"
#include "sinxos/sinxos-ll.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


#define LL_NODE_META_SIZE (sizeof(sinxos_ll_node_t *) + sizeof(sinxos_ll_node_t *))
#define LL_PREV_P_OFFSET(ll_p) (ll_p->n_size)
#define LL_NEXT_P_OFFSET(ll_p) (ll_p->n_size + sizeof(sinxos_ll_node_t *))


static void node_set_prev(sinxos_ll_t * ll_p, sinxos_ll_node_t * act, sinxos_ll_node_t * prev);
static void node_set_next(sinxos_ll_t * ll_p, sinxos_ll_node_t * act, sinxos_ll_node_t * next);



void sinxos_ll_init(sinxos_ll_t * ll_p, uint32_t node_size)
{
    ll_p->head = NULL;
    ll_p->tail = NULL;
#ifdef CONFIG_ARCH_X86_64
    /*Round the size up to 8*/
    node_size = (node_size + 7) & (~0x7);
#else
    /*Round the size up to 4*/
    node_size = (node_size + 3) & (~0x3);
#endif

    ll_p->n_size = node_size;
}

void * sinxos_ll_ins_head(sinxos_ll_t * ll_p)
{
    sinxos_ll_node_t * n_new;

    n_new = malloc(ll_p->n_size + LL_NODE_META_SIZE);

    if(n_new != NULL) {
        node_set_prev(ll_p, n_new, NULL);       /*No prev. before the new head*/
        node_set_next(ll_p, n_new, ll_p->head); /*After new comes the old head*/

        if(ll_p->head != NULL) { /*If there is old head then before it goes the new*/
            node_set_prev(ll_p, ll_p->head, n_new);
        }

        ll_p->head = n_new;      /*Set the new head in the dsc.*/
        if(ll_p->tail == NULL) { /*If there is no tail (1. node) set the tail too*/
            ll_p->tail = n_new;
        }
    }

    return n_new;
}

void * sinxos_ll_ins_prev(sinxos_ll_t * ll_p, void * n_act)
{
    sinxos_ll_node_t * n_new;

    if(NULL == ll_p || NULL == n_act) return NULL;

    if(sinxos_ll_get_head(ll_p) == n_act) {
        n_new = sinxos_ll_ins_head(ll_p);
        if(n_new == NULL) return NULL;
    }
    else {
        n_new = malloc(ll_p->n_size + LL_NODE_META_SIZE);
        if(n_new == NULL) return NULL;

        sinxos_ll_node_t * n_prev;
        n_prev = sinxos_ll_get_prev(ll_p, n_act);
        node_set_next(ll_p, n_prev, n_new);
        node_set_prev(ll_p, n_new, n_prev);
        node_set_prev(ll_p, n_act, n_new);
        node_set_next(ll_p, n_new, n_act);
    }

    return n_new;
}

void * sinxos_ll_ins_tail(sinxos_ll_t * ll_p)
{
    sinxos_ll_node_t * n_new;

    n_new = malloc(ll_p->n_size + LL_NODE_META_SIZE);

    if(n_new != NULL) {
        node_set_next(ll_p, n_new, NULL);       /*No next after the new tail*/
        node_set_prev(ll_p, n_new, ll_p->tail); /*The prev. before new is the old tail*/
        if(ll_p->tail != NULL) {                /*If there is old tail then the new comes after it*/
            node_set_next(ll_p, ll_p->tail, n_new);
        }

        ll_p->tail = n_new;      /*Set the new tail in the dsc.*/
        if(ll_p->head == NULL) { /*If there is no head (1. node) set the head too*/
            ll_p->head = n_new;
        }
    }

    return n_new;
}

void sinxos_ll_remove(sinxos_ll_t * ll_p, void * node_p)
{
    if(ll_p == NULL) return;

    if(sinxos_ll_get_head(ll_p) == node_p) {
        /*The new head will be the node after 'n_act'*/
        ll_p->head = sinxos_ll_get_next(ll_p, node_p);
        if(ll_p->head == NULL) {
            ll_p->tail = NULL;
        }
        else {
            node_set_prev(ll_p, ll_p->head, NULL);
        }
    }
    else if(sinxos_ll_get_tail(ll_p) == node_p) {
        /*The new tail will be the node before 'n_act'*/
        ll_p->tail = sinxos_ll_get_prev(ll_p, node_p);
        if(ll_p->tail == NULL) {
            ll_p->head = NULL;
        }
        else {
            node_set_next(ll_p, ll_p->tail, NULL);
        }
    }
    else {
        sinxos_ll_node_t * n_prev = sinxos_ll_get_prev(ll_p, node_p);
        sinxos_ll_node_t * n_next = sinxos_ll_get_next(ll_p, node_p);

        node_set_next(ll_p, n_prev, n_next);
        node_set_prev(ll_p, n_next, n_prev);
    }
}

void sinxos_ll_clear_custom(sinxos_ll_t * ll_p, void(*cleanup)(void *))
{
    void * i;
    void * i_next;

    i      = sinxos_ll_get_head(ll_p);
    i_next = NULL;

    while(i != NULL) {
        i_next = sinxos_ll_get_next(ll_p, i);
        if(cleanup == NULL) {
            sinxos_ll_remove(ll_p, i);
            free(i);
        }
        else {
            cleanup(i);
        }
        i = i_next;
    }
}

void sinxos_ll_chg_list(sinxos_ll_t * ll_ori_p, sinxos_ll_t * ll_new_p, void * node, bool head)
{
    sinxos_ll_remove(ll_ori_p, node);

    if(head) {
        /*Set node as head*/
        node_set_prev(ll_new_p, node, NULL);
        node_set_next(ll_new_p, node, ll_new_p->head);

        if(ll_new_p->head != NULL) { /*If there is old head then before it goes the new*/
            node_set_prev(ll_new_p, ll_new_p->head, node);
        }

        ll_new_p->head = node;       /*Set the new head in the dsc.*/
        if(ll_new_p->tail == NULL) { /*If there is no tail (first node) set the tail too*/
            ll_new_p->tail = node;
        }
    }
    else {
        /*Set node as tail*/
        node_set_prev(ll_new_p, node, ll_new_p->tail);
        node_set_next(ll_new_p, node, NULL);

        if(ll_new_p->tail != NULL) { /*If there is old tail then after it goes the new*/
            node_set_next(ll_new_p, ll_new_p->tail, node);
        }

        ll_new_p->tail = node;       /*Set the new tail in the dsc.*/
        if(ll_new_p->head == NULL) { /*If there is no head (first node) set the head too*/
            ll_new_p->head = node;
        }
    }
}

void * sinxos_ll_get_head(const sinxos_ll_t * ll_p)
{
    if(ll_p == NULL) return NULL;
    return ll_p->head;
}

void * sinxos_ll_get_tail(const sinxos_ll_t * ll_p)
{
    if(ll_p == NULL) return NULL;
    return ll_p->tail;
}

void * sinxos_ll_get_next(const sinxos_ll_t * ll_p, const void * n_act)
{
    /*Pointer to the next node is stored in the end of this node.
     *Go there and return the address found there*/
    const sinxos_ll_node_t * n_act_d = n_act;
    n_act_d += LL_NEXT_P_OFFSET(ll_p);
    return *((sinxos_ll_node_t **)n_act_d);
}

void * sinxos_ll_get_prev(const sinxos_ll_t * ll_p, const void * n_act)
{
    /*Pointer to the prev. node is stored in the end of this node.
     *Go there and return the address found there*/
    const sinxos_ll_node_t * n_act_d = n_act;
    n_act_d += LL_PREV_P_OFFSET(ll_p);
    return *((sinxos_ll_node_t **)n_act_d);
}

uint32_t sinxos_ll_get_len(const sinxos_ll_t * ll_p)
{
    uint32_t len = 0;
    void * node;

    for(node = sinxos_ll_get_head(ll_p); node != NULL; node = sinxos_ll_get_next(ll_p, node)) {
        len++;
    }

    return len;
}

void sinxos_ll_move_before(sinxos_ll_t * ll_p, void * n_act, void * n_after)
{
    if(n_act == n_after) return; /*Can't move before itself*/

    void * n_before;
    if(n_after != NULL)
        n_before = sinxos_ll_get_prev(ll_p, n_after);
    else
        n_before = sinxos_ll_get_tail(ll_p); /*if `n_after` is NULL `n_act` should be the new tail*/

    if(n_act == n_before) return; /*Already before `n_after`*/

    /*It's much easier to remove from the list and add again*/
    sinxos_ll_remove(ll_p, n_act);

    /*Add again by setting the prev. and next nodes*/
    node_set_next(ll_p, n_before, n_act);
    node_set_prev(ll_p, n_act, n_before);
    node_set_prev(ll_p, n_after, n_act);
    node_set_next(ll_p, n_act, n_after);

    /*If `n_act` was moved before NULL then it become the new tail*/
    if(n_after == NULL) ll_p->tail = n_act;

    /*If `n_act` was moved before `NULL` then it's the new head*/
    if(n_before == NULL) ll_p->head = n_act;
}

bool sinxos_ll_is_empty(sinxos_ll_t * ll_p)
{
    if(ll_p == NULL) return true;

    if(ll_p->head == NULL && ll_p->tail == NULL) return true;

    return false;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * Set the previous node pointer of a node
 * @param ll_p pointer to linked list
 * @param act pointer to a node which prev. node pointer should be set
 * @param prev pointer to a node which should be the previous node before 'act'
 */
static void node_set_prev(sinxos_ll_t * ll_p, sinxos_ll_node_t * act, sinxos_ll_node_t * prev)
{
    if(act == NULL) return; /*Can't set the prev node of `NULL`*/

    uint8_t * act8 = (uint8_t *)act;

    act8 += LL_PREV_P_OFFSET(ll_p);

    sinxos_ll_node_t ** act_node_p = (sinxos_ll_node_t **) act8;
    sinxos_ll_node_t ** prev_node_p = (sinxos_ll_node_t **) &prev;

    *act_node_p = *prev_node_p;
}

/**
 * Set the 'next node pointer' of a node
 * @param ll_p pointer to linked list
 * @param act pointer to a node which next node pointer should be set
 * @param next pointer to a node which should be the next node before 'act'
 */
static void node_set_next(sinxos_ll_t * ll_p, sinxos_ll_node_t * act, sinxos_ll_node_t * next)
{
    if(act == NULL) return; /*Can't set the next node of `NULL`*/
    uint8_t * act8 = (uint8_t *)act;

    act8 += LL_NEXT_P_OFFSET(ll_p);
    sinxos_ll_node_t ** act_node_p = (sinxos_ll_node_t **) act8;
    sinxos_ll_node_t ** next_node_p = (sinxos_ll_node_t **) &next;

    *act_node_p = *next_node_p;
}
