/****************************************************************************
 * sinxos/libs/dtb.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __SINXOS_LIBS_DTB_H
#define __SINXOS_LIBS_DTB_H

/* Read-only access to an 8-byte-aligned FDT. Offsets and returned pointers
 * refer to the supplied blob, which must remain unchanged while in use.
 * Call dtb_check() with its actual buffer size before using the other
 * functions. Negative return values are libfdt error codes. Property
 * accessors return NULL and set length to the error code on failure.
 */

#define DTB_ERR_NOTFOUND (-1)

int dtb_check(const void *blob, unsigned int size);
const char *dtb_error(int error);
int dtb_path_offset(const void *blob, const char *path);
const char *dtb_node_name(const void *blob, int node);
const void *dtb_property(const void *blob, int node, const char *name,
                         int *length);
int dtb_first_child(const void *blob, int node);
int dtb_next_child(const void *blob, int node);
int dtb_next_node(const void *blob, int node, int *depth);
int dtb_node_depth(const void *blob, int node);
int dtb_reservation_count(const void *blob);
int dtb_reservation(const void *blob, int index,
                    unsigned long long *address, unsigned long long *size);
/* Iterate all immediate properties, including any placed after subnodes. */

int dtb_first_property(const void *blob, int node);
int dtb_next_property(const void *blob, int property);
const void *dtb_property_by_offset(const void *blob, int property,
                                   const char **name, int *length);
int dtb_address_cells(const void *blob, int node);
int dtb_size_cells(const void *blob, int node);

#endif
