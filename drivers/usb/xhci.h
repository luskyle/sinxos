/****************************************************************************
 * drivers/usb/xhci.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define XHCI_DCBA_ENTRIES          256u
#define XHCI_DEFAULT_EVENT_TRBS    64u
#define XHCI_DEFAULT_COMMAND_TRBS  64u
#define XHCI_DEFAULT_EP0_TRBS      32u
#define XHCI_CONTEXT_SIZE          32u
#define XHCI_INPUT_CONTEXT_SIZE    (33u * XHCI_CONTEXT_SIZE)
#define XHCI_DEVICE_CONTEXT_SIZE   (32u * XHCI_CONTEXT_SIZE)
#define XHCI_DEFAULT_PAGE_SIZE     4096u
#define XHCI_TRB_SIZE              16u
#define XHCI_ERST_ENTRY_SIZE       16u

struct xhci_io_s
{
  uint32_t (*read32)(void *arg, uintptr_t address);
  void (*write32)(void *arg, uintptr_t address, uint32_t value);
  void (*delay_us)(void *arg, unsigned int microseconds);
  void (*flush_dcache)(void *arg, const void *address, size_t size);
  void (*invalidate_dcache)(void *arg, const void *address, size_t size);
  void *arg;
};

struct xhci_dma_buffer_s
{
  void *cpu;
  uint64_t bus;
  size_t size;
};

struct xhci_workspace_s
{
  struct xhci_dma_buffer_s dcbaa;
  struct xhci_dma_buffer_s scratchpad_array;
  struct xhci_dma_buffer_s scratchpad_pages;
  struct xhci_dma_buffer_s command_ring;
  struct xhci_dma_buffer_s event_ring;
  struct xhci_dma_buffer_s erst;
  struct xhci_dma_buffer_s input_context;
  struct xhci_dma_buffer_s device_context;
  struct xhci_dma_buffer_s ep0_ring;
};

struct xhci_trb_s
{
  uint64_t parameter;
  uint32_t status;
  uint32_t control;
};

struct xhci_erst_entry_s
{
  uint64_t segment_base;
  uint32_t segment_size;
  uint32_t reserved;
};

struct xhci_event_s
{
  unsigned int type;
  unsigned int slot_id;
  unsigned int endpoint_id;
  unsigned int completion_code;
  uint64_t parameter;
  uint32_t status;
  uint32_t control;
};

struct xhci_setup_s
{
  uint8_t request_type;
  uint8_t request;
  uint16_t value;
  uint16_t index;
  uint16_t length;
} __attribute__((packed));

struct xhci_s;
struct xhci_device_s;
struct xhci_interrupt_endpoint_s;

/* Original caller-owned object/ring must survive until Disable Slot/Halted.
 * A failed bulk TD retains its data mapping too. An explicit successful
 * reset can retire it; independent endpoint close is not implemented.
 */
struct xhci_bulk_endpoint_s
{
  struct xhci_device_s *device;
  struct xhci_dma_buffer_s ring;
  struct xhci_dma_buffer_s retained_data;
  unsigned int id;
  unsigned int address;
  unsigned int max_packet;
  unsigned int index;
  unsigned int cycle;
  unsigned int count;
  bool running;
  bool recovering;
  bool recovery_failed;
  /* Non-NULL only for the embedded ring state of an interrupt endpoint. */
  struct xhci_interrupt_endpoint_s *interrupt;
};

/* Private ring state is embedded first to share the non-control DCI registry,
 * alias checks, configuration and slot/Halt retirement with existing bulk.
 * Never pass ring_state to bulk transfer/reset/quiesce; those reject it.
 * Zero-initialize before first open. Keep the original entire object and
 * ring resident until slot/Halt, including a failed configuration.
 */
struct xhci_interrupt_endpoint_s
{
  struct xhci_bulk_endpoint_s ring_state;
  /* Serialized class binding cookie. Claimed by an explicit class binder;
   * retained through class failures and cleared only by slot close/Halt.
   * Generic xHCI callers remain subject to the external owner's protocol.
   */
  const void *class_owner;
  unsigned int interval;       /* xHC exponent in 125 us units. */
  unsigned int burst;          /* USB2 additional transactions, 0..2. */
  unsigned int max_payload;    /* Reserved bytes per ESIT. */
  uint64_t pending_trb;
  struct xhci_event_s completion;
  int completion_error;
  bool pending;
  bool completed;
  struct xhci_event_s stop_event;
  int stop_error;
  bool stopping;
  bool stop_seen;
  bool stopped;
};

struct xhci_device_workspace_s
{
  struct xhci_dma_buffer_s device_context;
  struct xhci_dma_buffer_s ep0_ring;
};

/* Zero-initialize before first use. Keep the original object and its DMA
 * mappings resident until close succeeds or the controller is Halted.
 * Copies are not handles. All controller/device calls must be serialized
 * by one owner; interrupt TDs may remain pending between serialized calls.
 */

struct xhci_device_s
{
  struct xhci_s *controller;
  struct xhci_device_workspace_s workspace;
  /* Retained until explicit successful STALL recovery or slot/Halted. */
  struct xhci_dma_buffer_s retained_data;
  struct xhci_device_s *parent;
  /* All non-control ring states, including embedded interrupt ring_state. */
  struct xhci_bulk_endpoint_s *bulk[32];
  unsigned int configuration;
  bool bulk_recovery_failed;
  unsigned int slot_id;
  unsigned int root_port;
  unsigned int parent_port;
  uint32_t route;
  unsigned int depth;
  unsigned int tt_slot;
  unsigned int tt_port;
  bool tt_multi;
  bool hub_configured;
  bool hub_multi;
  unsigned int hub_ports;
  unsigned int hub_think_time;
  unsigned int speed;
  unsigned int max_packet;
  uint32_t ep0_index;
  uint32_t ep0_cycle;
  unsigned int ep0_count;
  bool ep0_running;
  bool ep0_stalled;
  bool ep0_recovering;
  bool ep0_recovery_failed;
};

struct xhci_s
{
  uintptr_t mmio;
  struct xhci_io_s io;
  struct xhci_workspace_s workspace;
  uint64_t dma_offset;

  uintptr_t op_base;
  uintptr_t rt_base;
  uintptr_t db_base;

  uint32_t caplength;
  uint32_t version;
  uint32_t hcsparams1;
  uint32_t hcsparams2;
  uint32_t hccparams1;
  uint32_t hccparams2;
  uint32_t dboff;
  uint32_t rtsoff;
  uint32_t page_size;

  unsigned int max_slots;
  unsigned int max_interrupters;
  unsigned int max_ports;
  unsigned int scratchpad_count;

  uint32_t command_index;
  uint32_t command_cycle;
  unsigned int command_count;
  uint32_t event_index;
  uint32_t event_cycle;
  unsigned int event_count;

  uint32_t usbcmd;
  uint32_t usbsts;
  bool running;

  unsigned int last_event_type;
  unsigned int last_event_slot_id;
  unsigned int last_event_endpoint_id;
  unsigned int last_event_completion_code;
  uint32_t last_event_status;
  uint32_t last_event_control;

  bool command_fault;
  bool slot_enabled[XHCI_DCBA_ENTRIES];
  struct xhci_device_s *devices[XHCI_DCBA_ENTRIES];
  struct xhci_device_s default_device;
};

/* Controller objects must also start zeroed. Reinitializing a controller
 * with potentially active DMA is rejected; stop must first observe Halted.
 */
int xhci_initialize(struct xhci_s *xhci, uintptr_t mmio,
                    const struct xhci_io_s *io,
                    const struct xhci_workspace_s *workspace,
                    uint64_t dma_offset);
int xhci_port_read(const struct xhci_s *xhci, unsigned int port,
                   uint32_t *portsc);
int xhci_port_change_read(const struct xhci_s *xhci, unsigned int port,
                          uint32_t *change);
int xhci_port_change_clear(struct xhci_s *xhci, unsigned int port,
                           uint32_t expected, uint32_t *cleared);
/* Manage interrupt generation for the primary interrupter (index 0). The
 * controller object must be running and have at least one interrupter.
 * enable changes IMAN.IE only and verifies the bit by readback. acknowledge
 * clears a pending IP for that interrupter; a missing IP returns -EAGAIN
 * without writing. Neither call modifies IMOD, ERST, ERDP, or event routing.
 * Callers must have claimed the corresponding GIC/INTx route separately. */
int xhci_interrupter_enable(struct xhci_s *xhci);
int xhci_interrupter_disable(struct xhci_s *xhci);
int xhci_interrupter_acknowledge(struct xhci_s *xhci);
int xhci_power_ports(const struct xhci_s *xhci);
/* Change only one root port's logical PP, preserving unrelated RWS fields
 * and not acknowledging W1C changes. Require PPC for an actual change,
 * reject active slots on that root, and verify PP after 20 ms. A failed
 * write/readback can still have changed power; caller retains its snapshot.
 * Logical PP is not proof of electrical VBUS isolation or a power grant.
 */
int xhci_port_power(const struct xhci_s *xhci, unsigned int port, bool on);
int xhci_stop(struct xhci_s *xhci);
int xhci_noop(struct xhci_s *xhci);
int xhci_port_reset(const struct xhci_s *xhci, unsigned int port,
                    uint32_t *portsc_after);
int xhci_enable_slot(struct xhci_s *xhci, unsigned int *slot_id);
int xhci_disable_slot(struct xhci_s *xhci, unsigned int slot_id);
int xhci_address_device(struct xhci_s *xhci, unsigned int slot_id,
                        unsigned int port, unsigned int speed,
                        unsigned int ep0_max_packet);
int xhci_control_transfer(struct xhci_s *xhci, unsigned int slot_id,
                          const struct xhci_setup_s *setup,
                          const struct xhci_dma_buffer_s *data,
                          size_t *transferred);
/* Prevalidate resources before Enable Slot.
 * On an Address failure, device remains bound and must not be discarded.
 * A command fault quarantines the controller until successful stop/reset.
 */
int xhci_device_open(struct xhci_s *xhci, struct xhci_device_s *device,
                      const struct xhci_device_workspace_s *workspace,
                      unsigned int port, unsigned int speed,
                      unsigned int ep0_max_packet);
/* Configure the xHC's hub slot after the USB hub configuration is selected.
 * think_time is the two-bit USB 2.0 descriptor encoding (8..32 FS bit times).
 * A configured hub cannot change topology while its children are bound.
 */
int xhci_device_configure_hub(struct xhci_device_s *device,
                               unsigned int ports, bool multi_tt,
                               unsigned int think_time);
/* Caller owns/debounces/resets the physical port before opening its child.
 * Supports five route nibbles and inherited high-speed TT through FS hubs.
 * Close descendants before the hub; controller stop retires the whole tree.
 */
int xhci_device_open_child(struct xhci_device_s *parent,
                            struct xhci_device_s *device,
                            const struct xhci_device_workspace_s *workspace,
                            unsigned int port, unsigned int speed,
                            unsigned int ep0_max_packet);
int xhci_device_close(struct xhci_device_s *device);
int xhci_device_control(struct xhci_device_s *device,
                         const struct xhci_setup_s *setup,
                         const struct xhci_dma_buffer_s *data,
                         size_t *transferred);
/* Read-only preflight for a future nonzero synchronous transfer buffer:
 * canonical/live device, CPU/bus overflow, registered DMA aliases,
 * at most 64 KiB without crossing a 64-KiB bus boundary, 32-bit capability.
 * Does not reserve the span. One owner must serialize validation and use.
 */
int xhci_device_check_dma(struct xhci_device_s *device,
                           const struct xhci_dma_buffer_s *data, size_t length);
/* Recover only a matching, non-Event-Data EP0 STALL observed by control().
 * Reset Endpoint -> optional nearest-HS TT clear (both directions) ->
 * Set TR Dequeue -> verify Stopped/new pointer -> initialize the ring.
 * Retire the failed span only after successful command/state verification.
 * The next caller-supplied Setup clears the USB protocol stall; no USB
 * CLEAR_HALT, request retry, class fallback or configuration change is made.
 * A recovery failure requires slot/Halt, retaining every object/DMA span.
 * Other transfer errors still require slot/Halt rather than this API.
 */
int xhci_device_clear_ep0_stall(struct xhci_device_s *device);
/* After the first eight device-descriptor bytes, update a full-speed EP0
 * using Evaluate Context before fetching the rest of the descriptor.
 */
int xhci_device_update_ep0_packet(struct xhci_device_s *device,
                                  unsigned int max_packet);
/* Prepare FS/HS bulk endpoints before a successful standard
 * SET_CONFIGURATION(nonzero) on EP0. No data may be submitted until that
 * request succeeds. Prepared endpoints prohibit SET_INTERFACE or another
 * configuration until their device is closed; SS/LS/streams are unsupported.
 * Configure failure retains the endpoint object and ring until slot/Halt.
 */
int xhci_bulk_open(struct xhci_device_s *device,
                    struct xhci_bulk_endpoint_s *endpoint,
                    const struct xhci_dma_buffer_s *ring,
                    unsigned int address, unsigned int max_packet);
/* One Normal TRB per TD, at most 64 KiB without crossing a 64-KiB bus
 * boundary. A short IN packet succeeds with its actual count; other errors
 * quarantine this endpoint and its DMA span until reset succeeds or slot/Halt.
 */
int xhci_bulk_transfer(struct xhci_bulk_endpoint_s *endpoint,
                        const struct xhci_dma_buffer_s *data, size_t length,
                        size_t *transferred);
/* Stop host activity before a class reset: Running -> Stop Endpoint,
 * Halted -> Reset Endpoint, Stopped -> no command; verify Stopped.
 * No USB request, ring/dequeue edit, DMA retirement or automatic resume.
 * Success keeps running=false and retains opaque partial-TD state/data.
 * Call this for BOTH class pipes before sending a BOT class reset, then
 * explicitly reset the IN and OUT pipes in that order. Only reset or
 * successful slot/Halt may retire the retained mappings; do not doorbell
 * a quiesced ring or replay the interrupted class operation.
 * Any transition failure requires slot/Halt, retaining all objects/DMA.
 */
int xhci_bulk_quiesce(struct xhci_bulk_endpoint_s *endpoint);
/* Explicit pipe reset, including host/device DATA0 synchronization:
 * Stop/Reset Endpoint -> Drop -> optional Clear TT -> USB CLEAR_HALT and
 * GET_STATUS -> initialize ring -> Add. No failed TD or class request retry.
 * scratch is an independent caller-owned EP0 DMA buffer (at least 2 bytes).
 * Any failure after recovery starts quarantines this device/descendants
 * until successful slot close/Halted; keep every object and DMA mapping.
 * The class driver must separately coordinate its own protocol reset.
 */
int xhci_bulk_reset(struct xhci_bulk_endpoint_s *endpoint,
                     const struct xhci_dma_buffer_s *scratch);
/* Explicitly retire one bulk endpoint without re-adding it or issuing USB
 * control requests. Running is stopped, Halted is reset, and Stopped proceeds
 * directly; verify Stopped before Drop-only Configure Endpoint and verify
 * Disabled before clearing the endpoint. Failure retains the object, ring and
 * data and quarantines the device until successful slot close or Halted. */
int xhci_bulk_close(struct xhci_bulk_endpoint_s *endpoint);

/* Prepare an explicitly selected USB2 LS/FS/HS interrupt IN or OUT endpoint
 * before SET_CONFIGURATION. wmax_packet is the full descriptor field,
 * including HS transactions bits12:11; binterval is descriptor bInterval.
 * FS/LS accept 1..255 per USB2 Table9-13 and xHCI Table6-12, rounded
 * down to a power of two frames. USB2 section5.7.4 separately describes
 * LS desired periods as 10..255 ms; do not infer a 10-ms scheduler floor.
 * Reserves periodic bandwidth through Configure Endpoint. HS high bandwidth
 * requires bInterval=1 and packet>=513/683 for 2/3 transactions respectively.
 * SS/isochronous/streams are not implemented here.
 * A failed configuration still retains the object/ring until slot/Halt.
 */
int xhci_interrupt_open(struct xhci_device_s *device,
                         struct xhci_interrupt_endpoint_s *endpoint,
                         const struct xhci_dma_buffer_s *ring,
                         unsigned int address, unsigned int wmax_packet,
                         unsigned int binterval);
/* One outstanding Normal TD per endpoint; different endpoints may be pending
 * together and coexist with serialized synchronous control/bulk/commands.
 * No blocking wait or retry. At most 64 KiB, no 64 KiB bus-boundary crossing.
 * A successful submit leases the data mapping to hardware, even while NAKing.
 */
int xhci_interrupt_submit(struct xhci_interrupt_endpoint_s *endpoint,
                           const struct xhci_dma_buffer_s *data, size_t length);
/* Nonblocking, bounded event-ring processing. EAGAIN means still pending,
 * including ordinary NAK/no report; do not touch/reuse the data. Success
 * publishes actual count and retires its data lease, including valid IN short.
 * All other completion errors quarantine the endpoint and RETAIN data/ring
 * until successful explicit STALL recovery or slot close/Halt.
 * There is no implicit cancel/reset/replay.
 * Completion events for other pending endpoints are cached in their original
 * objects. Same external controller owner must serialize every API.
 */
int xhci_interrupt_poll(struct xhci_interrupt_endpoint_s *endpoint,
                         size_t *transferred);
/* Explicitly cancel a healthy endpoint's current TD (or discard an unpolled
 * successful completion). Stop/FSE/Stopped then Set TR Dequeue retire opaque
 * partial-TD state before ring/data reuse. No partial payload is published.
 * IN data is invalidated before return; success retires its data lease, keeps
 * the endpoint/ring owned, and leaves hardware Stopped until a new submit.
 * Does not Drop/Add, clear USB halt, reset toggles or replay the old request.
 * Also accepts idle endpoints and repeated successful cancellation.
 * Cannot recover a quarantined endpoint. Any failure after preflight retains
 * ring/data and prohibits further poll/submit/cancel until slot close/Halt.
 * Same external controller owner must serialize the complete operation.
 */
int xhci_interrupt_cancel(struct xhci_interrupt_endpoint_s *endpoint);
/* Recover only a verified STALL from this endpoint's most recent TD, whether
 * cached or already returned by poll. Reset Endpoint(TSP=0) -> USB CLEAR_HALT
 * and GET_STATUS -> Set TR Dequeue/full readback retire the failed TD.
 * Keeps periodic bandwidth/configuration; no Drop/Add or Clear TT Buffer.
 * scratch is an independent caller-owned EP0 DMA buffer (at least 2 bytes).
 * Success invalidates retained IN data without publishing it, synchronizes
 * USB2 DATA0, and leaves hardware Stopped awaiting an explicit new submit.
 * Never replays the failed report. Other errors and failed cancel/recovery
 * require slot close/Halt; every failure after recovery begins retains all
 * endpoint/ring/data mappings (plus any EP0 lease) until that succeeds.
 * Same external controller owner must serialize the complete operation.
 */
int xhci_interrupt_clear_stall(struct xhci_interrupt_endpoint_s *endpoint,
                               const struct xhci_dma_buffer_s *scratch);
