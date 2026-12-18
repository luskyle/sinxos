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
#define XHCI_DEVICE_CONTEXT_SIZE   (2u * XHCI_CONTEXT_SIZE)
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

  uint32_t ep0_index;
  uint32_t ep0_cycle;
  unsigned int ep0_count;
  unsigned int ep0_slot_id;
  bool ep0_running;
};

int xhci_initialize(struct xhci_s *xhci, uintptr_t mmio,
                    const struct xhci_io_s *io,
                    const struct xhci_workspace_s *workspace,
                    uint64_t dma_offset);
int xhci_port_read(const struct xhci_s *xhci, unsigned int port,
                   uint32_t *portsc);
int xhci_power_ports(const struct xhci_s *xhci);
int xhci_stop(struct xhci_s *xhci);
int xhci_noop(struct xhci_s *xhci);
int xhci_port_reset(const struct xhci_s *xhci, unsigned int port,
                    uint32_t *portsc_after);
int xhci_enable_slot(struct xhci_s *xhci, unsigned int *slot_id);
int xhci_address_device(struct xhci_s *xhci, unsigned int slot_id,
                        unsigned int port, unsigned int speed,
                        unsigned int ep0_max_packet);
int xhci_control_transfer(struct xhci_s *xhci, unsigned int slot_id,
                          const struct xhci_setup_s *setup,
                          const struct xhci_dma_buffer_s *data,
                          size_t *transferred);
