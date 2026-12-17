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
#define DTB_ERR_BADNCELLS (-14)
#define DTB_ERR_BADVALUE (-15)

int dtb_check(const void *blob, unsigned int size);
const char *dtb_error(int error);
int dtb_path_offset(const void *blob, const char *path);
int dtb_parent(const void *blob, int node);
/* Resolve a single phandle property; reject malformed or ambiguous targets. */

int dtb_property_node(const void *blob, int node, const char *property);
/* Resolve an explicit phandle and reject duplicate or invalid values. */

int dtb_phandle_node(const void *blob, unsigned int phandle);
/* Start with -1; pass the previous result to find the next matching node. */

int dtb_next_compatible(const void *blob, int previous,
                        const char *compatible);
/* Returns 1 for absent/"ok"/"okay" status, 0 for other valid status
 * strings, or a negative error. This checks only the specified node.
 */

int dtb_node_available(const void *blob, int node);
/* Also checks every ancestor through the root; errors remain negative. */

int dtb_node_available_recursive(const void *blob, int node);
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

/* Resolve a direct arm,gic-400 or arm,cortex-a15-gic interrupt using
 * interrupts and an inherited interrupt-parent. Returns the GIC interrupt
 * ID and the original binding flags, not a platform-specific software IRQ.
 * Interrupt nexuses and interrupts-extended are not supported. The node's
 * own interrupt-map describes its children and does not affect its own
 * interrupts. Disabled nodes, unsupported bindings and malformed properties
 * return errors; outputs are modified only on success.
 */

int dtb_gicv2_interrupt(const void *blob, int node, unsigned int index,
                        unsigned int *id, unsigned int *flags);

/* Read an indexed reg tuple in the parent bus's address space, or translate
 * the entire tuple through each ancestor's ranges to a root physical address.
 * The blob must be validated and unchanged, and output pointers must be
 * non-NULL and distinct. Outputs are modified only on success.
 *
 * Simple numeric addresses use 1 or 2 address cells and 0, 1 or 2 size
 * cells. Callers must ensure each bus uses numeric addresses; bus-specific
 * encodings (such as ISA or PCI) are unsupported and may not be detected.
 * An empty ranges is identity; a missing ranges or unmatched window is
 * NOTFOUND.
 * Malformed properties, out-of-range values and unsupported cell counts
 * produce negative libfdt errors. dma-ranges is not used.
 */

int dtb_reg(const void *blob, int node, unsigned int index,
            unsigned long long *address, unsigned long long *size);
int dtb_translate_reg(const void *blob, int node, unsigned int index,
                      unsigned long long *address, unsigned long long *size);

#endif
