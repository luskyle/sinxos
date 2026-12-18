/****************************************************************************
 * drivers/usb/xhci.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Polled xHCI controller initialization, root port control and command
 * ring basics independently written from the xHCI 1.0 register interface
 * and cross-checked against U-Boot v2025.01 drivers/usb/host/xhci*.c
 * (GPL-2.0+) and Linux v6.12 drivers/usb/host/xhci*.c (GPL-2.0).
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "xhci.h"

#define XHCI_CAP_CAPLENGTH                         0x00u
#define XHCI_CAP_HCSPARAMS1                        0x04u
#define XHCI_CAP_HCSPARAMS2                        0x08u
#define XHCI_CAP_HCCPARAMS1                        0x10u
#define XHCI_CAP_DBOFF                             0x14u
#define XHCI_CAP_RTSOFF                            0x18u
#define XHCI_CAP_HCCPARAMS2                        0x1cu

#define XHCI_OP_USBCMD                             0x00u
#define XHCI_OP_USBSTS                             0x04u
#define XHCI_OP_PAGESIZE                           0x08u
#define XHCI_OP_DNCTRL                             0x14u
#define XHCI_OP_CRCR                               0x18u
#define XHCI_OP_DCBAAP                             0x30u
#define XHCI_OP_CONFIG                             0x38u
#define XHCI_OP_PORTSC                             0x400u
#define XHCI_PORT_STRIDE                           0x10u

#define XHCI_RT_IMAN                               0x20u
#define XHCI_RT_IMOD                               0x24u
#define XHCI_RT_ERSTSZ                             0x28u
#define XHCI_RT_ERSTBA                             0x30u
#define XHCI_RT_ERDP                               0x38u

#define XHCI_USBCMD_RUN                            (1u << 0)
#define XHCI_USBCMD_HCRST                          (1u << 1)

#define XHCI_USBSTS_HALT                           (1u << 0)
#define XHCI_USBSTS_CNR                            (1u << 11)

#define XHCI_PORTSC_CCS                            (1u << 0)
#define XHCI_PORTSC_PED                            (1u << 1)
#define XHCI_PORTSC_OC                             (1u << 3)
#define XHCI_PORTSC_PR                             (1u << 4)
#define XHCI_PORTSC_POWER                          (1u << 9)
#define XHCI_PORTSC_SPEED_MASK                     (0xfu << 10)
#define XHCI_PORTSC_CSC                            (1u << 17)
#define XHCI_PORTSC_PEC                            (1u << 18)
#define XHCI_PORTSC_WRC                            (1u << 19)
#define XHCI_PORTSC_OCC                            (1u << 20)
#define XHCI_PORTSC_PRC                            (1u << 21)
#define XHCI_PORTSC_PLC                            (1u << 22)
#define XHCI_PORTSC_CEC                            (1u << 23)
#define XHCI_PORTSC_CHANGE_BITS                    \
  (XHCI_PORTSC_CSC | XHCI_PORTSC_PEC |           \
   XHCI_PORTSC_WRC | XHCI_PORTSC_OCC |           \
   XHCI_PORTSC_PRC | XHCI_PORTSC_PLC |           \
   XHCI_PORTSC_CEC)
#define XHCI_PORTSC_PRESERVE                       0x0e00c3e0u

#define XHCI_ERDP_EHB                              (1u << 3)
#define XHCI_ERST_SIZE_MASK                        0xffff0000u
#define XHCI_ERST_PTR_MASK                         0x3full
#define XHCI_CRCR_PTR_MASK                         0x3full

#define XHCI_TRB_CYCLE                             (1u << 0)
#define XHCI_TRB_TOGGLE_CYCLE                      (1u << 1)
#define XHCI_TRB_ISP                               (1u << 2)
#define XHCI_TRB_CHAIN                             (1u << 4)
#define XHCI_TRB_IOC                               (1u << 5)
#define XHCI_TRB_IDT                               (1u << 6)
#define XHCI_TRB_TYPE_SHIFT                        10u
#define XHCI_TRB_TYPE_MASK                         0x0000fc00u
#define XHCI_TRB_TYPE(value)                       ((value) << 10)
#define XHCI_TRB_DIR_IN                            (1u << 16)
#define XHCI_TRB_TX_TYPE(value)                    ((value) << 16)
#define XHCI_TRB_TX_DATA_OUT                       2u
#define XHCI_TRB_TX_DATA_IN                        3u
#define XHCI_TRB_ENDPOINT_SHIFT                    16u
#define XHCI_TRB_SLOT_SHIFT                        24u
#define XHCI_TRB_LEN_MASK                          0x0001ffffu
#define XHCI_TRB_NORMAL                            1u
#define XHCI_TRB_SETUP                             2u
#define XHCI_TRB_DATA                              3u
#define XHCI_TRB_STATUS                            4u
#define XHCI_TRB_LINK                              6u
#define XHCI_TRB_ENABLE_SLOT                       9u
#define XHCI_TRB_ADDRESS_DEVICE                    11u
#define XHCI_TRB_NOOP_COMMAND                      23u
#define XHCI_TRB_TRANSFER_EVENT                    32u
#define XHCI_TRB_COMMAND_COMPLETION                33u

#define XHCI_EP_TYPE_CONTROL                       4u
#define XHCI_EP_ERROR_COUNT_3                      (3u << 1)
#define XHCI_EP_MAX_PACKET(packet)                 ((packet) << 16)

#define XHCI_COMPLETION_SUCCESS                    1u
#define XHCI_COMPLETION_STALL                      6u
#define XHCI_COMPLETION_SHORT_PACKET               13u

#define XHCI_HALT_TIMEOUT_US                       100000u
#define XHCI_RESET_TIMEOUT_US                      500000u
#define XHCI_PORT_RESET_TIMEOUT_US                 100000u
#define XHCI_START_TIMEOUT_US                      100000u
#define XHCI_COMMAND_TIMEOUT_US                    5000000u
#define XHCI_TRANSFER_TIMEOUT_US                   1000000u
#define XHCI_POLL_DELAY_US                         100u

static uint32_t xhci_read32(const struct xhci_s *xhci,
                            uintptr_t base, uintptr_t offset)
{
  return xhci->io.read32(xhci->io.arg, base + offset);
}

static void xhci_write32(const struct xhci_s *xhci,
                         uintptr_t base, uintptr_t offset, uint32_t value)
{
  xhci->io.write32(xhci->io.arg, base + offset, value);
}

static void xhci_write64(const struct xhci_s *xhci,
                         uintptr_t base, uintptr_t offset, uint64_t value)
{
  xhci_write32(xhci, base, offset, (uint32_t)value);
  xhci_write32(xhci, base, offset + 4u, (uint32_t)(value >> 32));
}

static void xhci_delay(const struct xhci_s *xhci, unsigned int microseconds)
{
  xhci->io.delay_us(xhci->io.arg, microseconds);
}

static void xhci_flush(const struct xhci_s *xhci,
                       const void *address, size_t size)
{
  if (xhci->io.flush_dcache != NULL)
    {
      xhci->io.flush_dcache(xhci->io.arg, address, size);
    }
}

static void xhci_invalidate(const struct xhci_s *xhci,
                            const void *address, size_t size)
{
  if (xhci->io.invalidate_dcache != NULL)
    {
      xhci->io.invalidate_dcache(xhci->io.arg, address, size);
    }
}

static unsigned int xhci_scratchpad_count(uint32_t hcsparams2)
{
  return ((hcsparams2 >> 16) & 0x3e0u) |
         ((hcsparams2 >> 27) & 0x1fu);
}

static int xhci_validate_buffer(const struct xhci_dma_buffer_s *buffer,
                                size_t minimum, size_t alignment)
{
  if (buffer->cpu == NULL || buffer->size < minimum || minimum == 0 ||
      ((uintptr_t)buffer->cpu & (alignment - 1u)) != 0 ||
      (buffer->bus & (alignment - 1u)) != 0 ||
      buffer->size - 1u > UINTPTR_MAX - (uintptr_t)buffer->cpu ||
      buffer->size - 1u > UINT64_MAX - buffer->bus)
    {
      return -EINVAL;
    }

  return 0;
}

static int xhci_validate_ring(const struct xhci_dma_buffer_s *buffer)
{
  /* A single ring segment must fit within one 64-KiB region. */

  return buffer->size <= 65536u && buffer->size % XHCI_TRB_SIZE == 0 &&
         (buffer->bus & 0xffffu) + buffer->size <= 65536u ? 0 : -EINVAL;
}

static bool xhci_buffer_32bit(const struct xhci_dma_buffer_s *buffer)
{
  return buffer->bus <= UINT32_MAX &&
         buffer->size - 1u <= UINT32_MAX - buffer->bus;
}

static int xhci_wait_status(const struct xhci_s *xhci, uintptr_t base,
                            uintptr_t offset, uint32_t mask,
                            uint32_t expected, unsigned int timeout_us)
{
  unsigned int elapsed = 0;
  uint32_t value;

  for (;;)
    {
      value = xhci_read32(xhci, base, offset);
      if ((value & mask) == expected)
        {
          return 0;
        }

      if (elapsed >= timeout_us)
        {
          return -ETIMEDOUT;
        }

      xhci_delay(xhci, XHCI_POLL_DELAY_US);
      elapsed += XHCI_POLL_DELAY_US;
    }
}

static int xhci_reset_controller(struct xhci_s *xhci)
{
  uint32_t command;
  uint32_t status;
  int ret;

  status = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBSTS);
  if ((status & XHCI_USBSTS_HALT) == 0)
    {
      command = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBCMD);
      xhci_write32(xhci, xhci->op_base, XHCI_OP_USBCMD,
                   command & ~XHCI_USBCMD_RUN);
    }

  ret = xhci_wait_status(xhci, xhci->op_base, XHCI_OP_USBSTS,
                         XHCI_USBSTS_HALT, XHCI_USBSTS_HALT,
                         XHCI_HALT_TIMEOUT_US);
  if (ret < 0)
    {
      return ret;
    }

  command = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBCMD);
  xhci_write32(xhci, xhci->op_base, XHCI_OP_USBCMD,
               command | XHCI_USBCMD_HCRST);

  ret = xhci_wait_status(xhci, xhci->op_base, XHCI_OP_USBCMD,
                         XHCI_USBCMD_HCRST, 0, XHCI_RESET_TIMEOUT_US);
  if (ret < 0)
    {
      return ret;
    }

  return xhci_wait_status(xhci, xhci->op_base, XHCI_OP_USBSTS,
                          XHCI_USBSTS_CNR, 0, XHCI_RESET_TIMEOUT_US);
}

static void xhci_set_ep0_link_trb(const struct xhci_s *xhci);

static void xhci_set_link_trb(const struct xhci_s *xhci)
{
  struct xhci_trb_s *ring = (struct xhci_trb_s *)xhci->workspace.command_ring.cpu;
  struct xhci_trb_s *link = &ring[xhci->command_count - 1u];

  link->parameter = xhci->workspace.command_ring.bus;
  link->status = 0;
  link->control = XHCI_TRB_TYPE(XHCI_TRB_LINK) |
                  XHCI_TRB_TOGGLE_CYCLE |
                  (xhci->command_cycle & XHCI_TRB_CYCLE);
  xhci_flush(xhci, link, sizeof(*link));
  (void)ring;
}

static int xhci_queue_command(struct xhci_s *xhci, uint64_t parameter,
                              uint32_t status, unsigned int type,
                              unsigned int slot_id, uint64_t *trb_bus)
{
  struct xhci_trb_s *ring = (struct xhci_trb_s *)xhci->workspace.command_ring.cpu;
  struct xhci_trb_s *trb;
  uint32_t index;

  if (xhci->command_count < 2u)
    {
      return -EINVAL;
    }

  if (xhci->command_index >= xhci->command_count - 1u)
    {
      xhci_set_link_trb(xhci);
      xhci->command_index = 0;
      xhci->command_cycle ^= 1u;
    }

  index = xhci->command_index;
  trb = &ring[index];
  trb->parameter = parameter;
  trb->status = status;
  trb->control = XHCI_TRB_TYPE(type) |
                 ((slot_id & 0xffu) << XHCI_TRB_SLOT_SHIFT) |
                 (xhci->command_cycle & XHCI_TRB_CYCLE);
  xhci_flush(xhci, trb, sizeof(*trb));

  if (trb_bus != NULL)
    {
      *trb_bus = xhci->workspace.command_ring.bus +
                 (uint64_t)index * XHCI_TRB_SIZE;
    }

  xhci->command_index++;
  xhci_write32(xhci, xhci->db_base, 0, 0);
  return 0;
}

static int xhci_take_event(struct xhci_s *xhci, struct xhci_event_s *event)
{
  struct xhci_trb_s *ring = (struct xhci_trb_s *)xhci->workspace.event_ring.cpu;
  struct xhci_trb_s *trb = &ring[xhci->event_index];
  volatile uint32_t *raw = (volatile uint32_t *)trb;
  uint32_t control;
  uint32_t status;
  uint64_t dequeue;

  xhci_invalidate(xhci, trb, sizeof(*trb));
  control = raw[3];
  if ((control & XHCI_TRB_CYCLE) !=
      (xhci->event_cycle & XHCI_TRB_CYCLE))
    {
      return 0;
    }

  status = raw[2];
  event->parameter = (uint64_t)raw[0] | ((uint64_t)raw[1] << 32);
  event->status = status;
  event->control = control;
  event->type = (control & XHCI_TRB_TYPE_MASK) >> XHCI_TRB_TYPE_SHIFT;
  event->slot_id = (control >> XHCI_TRB_SLOT_SHIFT) & 0xffu;
  event->endpoint_id = (control >> XHCI_TRB_ENDPOINT_SHIFT) & 0x1fu;
  event->completion_code = (status >> 24) & 0xffu;

  xhci->last_event_type = event->type;
  xhci->last_event_slot_id = event->slot_id;
  xhci->last_event_endpoint_id = event->endpoint_id;
  xhci->last_event_completion_code = event->completion_code;
  xhci->last_event_status = status;
  xhci->last_event_control = control;

  xhci->event_index++;
  if (xhci->event_index >= xhci->event_count)
    {
      xhci->event_index = 0;
      xhci->event_cycle ^= 1u;
    }

  dequeue = xhci->workspace.event_ring.bus +
            (uint64_t)xhci->event_index * XHCI_TRB_SIZE;
  xhci_write64(xhci, xhci->rt_base, XHCI_RT_ERDP,
               (dequeue & ~0x0full) | XHCI_ERDP_EHB);
  return 1;
}

static int xhci_wait_event(struct xhci_s *xhci, unsigned int expected_type,
                           unsigned int timeout_us, struct xhci_event_s *event)
{
  unsigned int elapsed = 0;

  for (;;)
    {
      if (xhci_take_event(xhci, event))
        {
          if (expected_type == 0 || event->type == expected_type)
            {
              return 0;
            }

        }

      if (elapsed >= timeout_us)
        {
          return -ETIMEDOUT;
        }

      xhci_delay(xhci, XHCI_POLL_DELAY_US);
      elapsed += XHCI_POLL_DELAY_US;
    }
}

int xhci_initialize(struct xhci_s *xhci, uintptr_t mmio,
                    const struct xhci_io_s *io,
                    const struct xhci_workspace_s *workspace,
                    uint64_t dma_offset)
{
  uint32_t capability;
  uint32_t value;
  uint64_t *dcbaa;
  uint64_t *scratchpad_array;
  struct xhci_erst_entry_s *erst;
  struct xhci_trb_s *command_ring;
  unsigned int i;
  int ret;

  if (xhci == NULL || mmio == 0 || io == NULL || workspace == NULL ||
      io->read32 == NULL || io->write32 == NULL || io->delay_us == NULL)
    {
      return -EINVAL;
    }

  memset(xhci, 0, sizeof(*xhci));
  xhci->mmio = mmio;
  xhci->io = *io;
  xhci->workspace = *workspace;
  xhci->dma_offset = dma_offset;

  capability = io->read32(io->arg, mmio + XHCI_CAP_CAPLENGTH);
  xhci->caplength = capability & 0xffu;
  xhci->version = capability >> 16;
  xhci->hcsparams1 = io->read32(io->arg, mmio + XHCI_CAP_HCSPARAMS1);
  xhci->hcsparams2 = io->read32(io->arg, mmio + XHCI_CAP_HCSPARAMS2);
  xhci->hccparams1 = io->read32(io->arg, mmio + XHCI_CAP_HCCPARAMS1);
  xhci->dboff = io->read32(io->arg, mmio + XHCI_CAP_DBOFF) & ~3u;
  xhci->rtsoff = io->read32(io->arg, mmio + XHCI_CAP_RTSOFF) & ~0x1fu;
  xhci->hccparams2 = io->read32(io->arg, mmio + XHCI_CAP_HCCPARAMS2);

  xhci->max_slots = xhci->hcsparams1 & 0xffu;
  xhci->max_interrupters = (xhci->hcsparams1 >> 8) & 0x7ffu;
  xhci->max_ports = (xhci->hcsparams1 >> 24) & 0xffu;
  xhci->scratchpad_count = xhci_scratchpad_count(xhci->hcsparams2);

  /* The current workspace and context layout implement 32-byte contexts. */

  if ((xhci->hccparams1 & (1u << 2)) != 0)
    {
      return -ENOTSUP;
    }

  if (xhci->caplength < 0x20u || xhci->caplength > 0x100u ||
      (xhci->caplength & 3u) != 0 || xhci->version < 0x0100u ||
      xhci->max_slots == 0 || xhci->max_slots > 255u ||
      xhci->max_ports == 0 || xhci->max_ports > 255u)
    {
      return -ENODEV;
    }

  xhci->op_base = mmio + xhci->caplength;
  xhci->rt_base = mmio + xhci->rtsoff;
  xhci->db_base = mmio + xhci->dboff;

  value = xhci_read32(xhci, xhci->op_base, XHCI_OP_PAGESIZE);
  if ((value & 1u) == 0)
    {
      return -ENOTSUP;
    }

  xhci->page_size = XHCI_DEFAULT_PAGE_SIZE;

  ret = xhci_validate_buffer(&workspace->dcbaa,
                             (size_t)(xhci->max_slots + 1u) *
                             sizeof(uint64_t), 64u);
  if (ret < 0)
    {
      return ret;
    }

  if (xhci->scratchpad_count > 0)
    {
      ret = xhci_validate_buffer(&workspace->scratchpad_array,
                                 (size_t)xhci->scratchpad_count * 8u, 64u);
      if (ret < 0)
        {
          return ret;
        }

      ret = xhci_validate_buffer(&workspace->scratchpad_pages,
                                 (size_t)xhci->scratchpad_count *
                                 xhci->page_size, xhci->page_size);
      if (ret < 0)
        {
          return ret;
        }
    }

  ret = xhci_validate_buffer(&workspace->command_ring,
                             XHCI_DEFAULT_COMMAND_TRBS * XHCI_TRB_SIZE,
                             64u);
  if (ret < 0)
    {
      return ret;
    }

  ret = xhci_validate_buffer(&workspace->event_ring,
                             XHCI_DEFAULT_EVENT_TRBS * XHCI_TRB_SIZE,
                             64u);
  if (ret < 0)
    {
      return ret;
    }

  ret = xhci_validate_buffer(&workspace->erst,
                             XHCI_ERST_ENTRY_SIZE, 64u);
  if (ret < 0)
    {
      return ret;
    }

  ret = xhci_validate_buffer(&workspace->input_context,
                             XHCI_INPUT_CONTEXT_SIZE, 64u);
  if (ret < 0)
    {
      return ret;
    }

  ret = xhci_validate_buffer(&workspace->device_context,
                             XHCI_DEVICE_CONTEXT_SIZE, 64u);
  if (ret < 0)
    {
      return ret;
    }

  ret = xhci_validate_buffer(&workspace->ep0_ring,
                             XHCI_DEFAULT_EP0_TRBS * XHCI_TRB_SIZE, 64u);
  if (ret < 0)
    {
      return ret;
    }

  if (xhci_validate_ring(&workspace->command_ring) < 0 ||
      xhci_validate_ring(&workspace->event_ring) < 0 ||
      xhci_validate_ring(&workspace->ep0_ring) < 0)
    {
      return -EINVAL;
    }

  if ((xhci->hccparams1 & 1u) == 0 &&
      (!xhci_buffer_32bit(&workspace->dcbaa) ||
       !xhci_buffer_32bit(&workspace->command_ring) ||
       !xhci_buffer_32bit(&workspace->event_ring) ||
       !xhci_buffer_32bit(&workspace->erst) ||
       !xhci_buffer_32bit(&workspace->input_context) ||
       !xhci_buffer_32bit(&workspace->device_context) ||
       !xhci_buffer_32bit(&workspace->ep0_ring) ||
       (xhci->scratchpad_count != 0 &&
        (!xhci_buffer_32bit(&workspace->scratchpad_array) ||
         !xhci_buffer_32bit(&workspace->scratchpad_pages)))))
    {
      return -ENOTSUP;
    }

  ret = xhci_reset_controller(xhci);
  if (ret < 0)
    {
      return ret;
    }

  memset(workspace->dcbaa.cpu, 0, workspace->dcbaa.size);
  memset(workspace->command_ring.cpu, 0, workspace->command_ring.size);
  memset(workspace->event_ring.cpu, 0, workspace->event_ring.size);
  memset(workspace->erst.cpu, 0, workspace->erst.size);
  memset(workspace->input_context.cpu, 0,
         workspace->input_context.size);
  memset(workspace->device_context.cpu, 0,
         workspace->device_context.size);
  memset(workspace->ep0_ring.cpu, 0, workspace->ep0_ring.size);

  if (xhci->scratchpad_count > 0)
    {
      memset(workspace->scratchpad_array.cpu, 0,
             workspace->scratchpad_array.size);
      memset(workspace->scratchpad_pages.cpu, 0,
             workspace->scratchpad_pages.size);

      dcbaa = (uint64_t *)workspace->dcbaa.cpu;
      scratchpad_array = (uint64_t *)workspace->scratchpad_array.cpu;
      dcbaa[0] = workspace->scratchpad_array.bus;
      for (i = 0; i < xhci->scratchpad_count; i++)
        {
          scratchpad_array[i] = workspace->scratchpad_pages.bus +
                                (uint64_t)i * xhci->page_size;
        }

      xhci_flush(xhci, workspace->scratchpad_array.cpu,
                 workspace->scratchpad_array.size);
      xhci_flush(xhci, workspace->scratchpad_pages.cpu,
                 workspace->scratchpad_pages.size);
    }

  xhci->command_count = workspace->command_ring.size / XHCI_TRB_SIZE;
  xhci->command_index = 0;
  xhci->command_cycle = 1;
  xhci->event_count = workspace->event_ring.size / XHCI_TRB_SIZE;
  xhci->event_index = 0;
  xhci->event_cycle = 1;

  xhci->ep0_count = workspace->ep0_ring.size / XHCI_TRB_SIZE;
  xhci->ep0_index = 0;
  xhci->ep0_cycle = 1;
  xhci->ep0_running = false;

  command_ring = (struct xhci_trb_s *)workspace->command_ring.cpu;
  (void)command_ring;
  xhci_set_link_trb(xhci);
  xhci_set_ep0_link_trb(xhci);

  erst = (struct xhci_erst_entry_s *)workspace->erst.cpu;
  erst[0].segment_base = workspace->event_ring.bus;
  erst[0].segment_size = xhci->event_count;
  erst[0].reserved = 0;

  xhci_flush(xhci, workspace->dcbaa.cpu, workspace->dcbaa.size);
  xhci_flush(xhci, workspace->command_ring.cpu,
             workspace->command_ring.size);
  xhci_flush(xhci, workspace->event_ring.cpu,
             workspace->event_ring.size);
  xhci_flush(xhci, workspace->erst.cpu, workspace->erst.size);
  xhci_flush(xhci, workspace->ep0_ring.cpu,
             workspace->ep0_ring.size);

  value = xhci_read32(xhci, xhci->op_base, XHCI_OP_CONFIG);
  value = (value & ~0xffu) | xhci->max_slots;
  xhci_write32(xhci, xhci->op_base, XHCI_OP_CONFIG, value);
  xhci_write32(xhci, xhci->op_base, XHCI_OP_DNCTRL, 0);
  xhci_write64(xhci, xhci->op_base, XHCI_OP_DCBAAP,
               workspace->dcbaa.bus);
  xhci_write64(xhci, xhci->op_base, XHCI_OP_CRCR,
               (workspace->command_ring.bus & ~XHCI_CRCR_PTR_MASK) |
               xhci->command_cycle);

  xhci_write64(xhci, xhci->rt_base, XHCI_RT_ERDP,
               workspace->event_ring.bus & ~XHCI_ERST_PTR_MASK);
  value = xhci_read32(xhci, xhci->rt_base, XHCI_RT_ERSTSZ);
  xhci_write32(xhci, xhci->rt_base, XHCI_RT_ERSTSZ,
               (value & XHCI_ERST_SIZE_MASK) | 1u);
  xhci_write64(xhci, xhci->rt_base, XHCI_RT_ERSTBA,
               workspace->erst.bus & ~XHCI_ERST_PTR_MASK);

  xhci_write32(xhci, xhci->op_base, XHCI_OP_CONFIG,
               (xhci_read32(xhci, xhci->op_base, XHCI_OP_CONFIG) &
                ~0xffu) | xhci->max_slots);

  xhci->usbcmd = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBCMD);
  xhci_write32(xhci, xhci->op_base, XHCI_OP_USBCMD,
               xhci->usbcmd | XHCI_USBCMD_RUN);
  xhci->running = true;
  ret = xhci_wait_status(xhci, xhci->op_base, XHCI_OP_USBSTS,
                         XHCI_USBSTS_HALT, 0, XHCI_START_TIMEOUT_US);
  if (ret < 0)
    {
      return ret;
    }

  xhci_write32(xhci, xhci->rt_base, XHCI_RT_IMAN, 0);
  xhci_write32(xhci, xhci->rt_base, XHCI_RT_IMOD, 0);
  xhci->usbcmd = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBCMD);
  xhci->usbsts = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBSTS);
  xhci->running = true;
  return 0;
}

int xhci_stop(struct xhci_s *xhci)
{
  uint32_t command;
  int ret;

  if (xhci == NULL || xhci->op_base == 0)
    {
      return -EINVAL;
    }

  command = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBCMD);
  xhci_write32(xhci, xhci->op_base, XHCI_OP_USBCMD,
               command & ~XHCI_USBCMD_RUN);
  ret = xhci_wait_status(xhci, xhci->op_base, XHCI_OP_USBSTS,
                         XHCI_USBSTS_HALT, XHCI_USBSTS_HALT,
                         XHCI_HALT_TIMEOUT_US);
  if (ret == 0)
    {
      xhci->running = false;
      xhci->ep0_running = false;
      xhci->usbcmd = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBCMD);
      xhci->usbsts = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBSTS);
    }

  return ret;
}

int xhci_noop(struct xhci_s *xhci)
{
  struct xhci_event_s event;
  uint64_t command_bus;
  int ret;

  if (xhci == NULL || !xhci->running)
    {
      return xhci == NULL ? -EINVAL : -ENODEV;
    }

  ret = xhci_queue_command(xhci, 0, 0, XHCI_TRB_NOOP_COMMAND, 0,
                           &command_bus);
  if (ret == 0)
    {
      ret = xhci_wait_event(xhci, XHCI_TRB_COMMAND_COMPLETION,
                            XHCI_COMMAND_TIMEOUT_US, &event);
    }

  if (ret < 0)
    {
      return ret;
    }

  return event.completion_code == XHCI_COMPLETION_SUCCESS &&
         event.parameter == command_bus ? 0 : -EIO;
}

static uintptr_t xhci_port_address(const struct xhci_s *xhci,
                                   unsigned int port)
{
  if (port == 0 || port > xhci->max_ports)
    {
      return 0;
    }

  return xhci->op_base + XHCI_OP_PORTSC +
         (uintptr_t)(port - 1u) * XHCI_PORT_STRIDE;
}

int xhci_port_read(const struct xhci_s *xhci, unsigned int port,
                   uint32_t *portsc)
{
  uintptr_t address;

  if (xhci == NULL || portsc == NULL)
    {
      return -EINVAL;
    }

  address = xhci_port_address(xhci, port);
  if (address == 0)
    {
      return -EINVAL;
    }

  *portsc = xhci_read32(xhci, address, 0);
  return 0;
}

int xhci_power_ports(const struct xhci_s *xhci)
{
  unsigned int port;
  uintptr_t address;
  uint32_t value;

  if (xhci == NULL || !xhci->running)
    {
      return xhci == NULL ? -EINVAL : -ENODEV;
    }

  for (port = 1; port <= xhci->max_ports; port++)
    {
      address = xhci_port_address(xhci, port);
      if (address == 0)
        {
          return -EINVAL;
        }

      value = xhci_read32(xhci, address, 0);
      if ((value & XHCI_PORTSC_POWER) == 0)
        {
          xhci_write32(xhci, address, 0,
                       (value & XHCI_PORTSC_PRESERVE) |
                       XHCI_PORTSC_POWER);
        }
      else if ((value & XHCI_PORTSC_CHANGE_BITS) != 0)
        {
          xhci_write32(xhci, address, 0,
                       (value & XHCI_PORTSC_PRESERVE) |
                       (value & XHCI_PORTSC_CHANGE_BITS));
        }
    }

  xhci_delay(xhci, 20000u);
  return 0;
}

int xhci_port_reset(const struct xhci_s *xhci, unsigned int port,
                    uint32_t *portsc_after)
{
  uintptr_t address;
  uint32_t value;
  int ret;

  if (xhci == NULL || portsc_after == NULL || !xhci->running)
    {
      return xhci == NULL || portsc_after == NULL ? -EINVAL : -ENODEV;
    }

  address = xhci_port_address(xhci, port);
  if (address == 0)
    {
      return -EINVAL;
    }

  value = xhci_read32(xhci, address, 0);
  if ((value & XHCI_PORTSC_CCS) == 0)
    {
      return -ENODEV;
    }

  if ((value & XHCI_PORTSC_POWER) == 0)
    {
      xhci_write32(xhci, address, 0,
                   (value & XHCI_PORTSC_PRESERVE) |
                   XHCI_PORTSC_POWER);
      xhci_delay(xhci, 20000u);
      value = xhci_read32(xhci, address, 0);
    }

  xhci_write32(xhci, address, 0,
               (value & XHCI_PORTSC_PRESERVE) | XHCI_PORTSC_PR);
  xhci_delay(xhci, 10000u);

  ret = xhci_wait_status(xhci, address, 0, XHCI_PORTSC_PR, 0,
                         XHCI_PORT_RESET_TIMEOUT_US);
  if (ret < 0)
    {
      return ret;
    }

  xhci_delay(xhci, 10000u);
  value = xhci_read32(xhci, address, 0);
  *portsc_after = value;

  xhci_write32(xhci, address, 0,
               (value & XHCI_PORTSC_PRESERVE) |
               (value & XHCI_PORTSC_CHANGE_BITS));
  if ((value & XHCI_PORTSC_CCS) == 0)
    {
      return -ENODEV;
    }

  return (value & XHCI_PORTSC_PED) != 0 ? 0 : -EIO;
}

int xhci_enable_slot(struct xhci_s *xhci, unsigned int *slot_id)
{
  struct xhci_event_s event;
  uint64_t command_bus = 0;
  int ret;

  if (xhci == NULL || slot_id == NULL)
    {
      return -EINVAL;
    }

  if (!xhci->running)
    {
      return -ENODEV;
    }

  ret = xhci_queue_command(xhci, 0, 0, XHCI_TRB_ENABLE_SLOT, 0,
                           &command_bus);
  if (ret < 0)
    {
      return ret;
    }

  ret = xhci_wait_event(xhci, XHCI_TRB_COMMAND_COMPLETION,
                        XHCI_COMMAND_TIMEOUT_US, &event);
  if (ret < 0)
    {
      return ret;
    }

  if (event.completion_code != XHCI_COMPLETION_SUCCESS ||
      event.parameter != command_bus ||
      event.slot_id == 0 || event.slot_id > xhci->max_slots)
    {
      return -EIO;
    }

  *slot_id = event.slot_id;
  return 0;
}


static void xhci_set_ep0_link_trb(const struct xhci_s *xhci)
{
  struct xhci_trb_s *ring =
    (struct xhci_trb_s *)xhci->workspace.ep0_ring.cpu;
  struct xhci_trb_s *link = &ring[xhci->ep0_count - 1u];

  link->parameter = xhci->workspace.ep0_ring.bus;
  link->status = 0;
  link->control = XHCI_TRB_TYPE(XHCI_TRB_LINK) |
                  XHCI_TRB_TOGGLE_CYCLE |
                  (xhci->ep0_cycle & XHCI_TRB_CYCLE);
  xhci_flush(xhci, link, sizeof(*link));
}

static void xhci_ep0_wrap(struct xhci_s *xhci, bool chain)
{
  struct xhci_trb_s *ring = xhci->workspace.ep0_ring.cpu;
  struct xhci_trb_s *link = &ring[xhci->ep0_count - 1u];

  link->parameter = xhci->workspace.ep0_ring.bus;
  link->status = 0;
  link->control = XHCI_TRB_TYPE(XHCI_TRB_LINK) |
                  XHCI_TRB_TOGGLE_CYCLE | xhci->ep0_cycle |
                  (chain ? XHCI_TRB_CHAIN : 0u);
  xhci_flush(xhci, link, sizeof(*link));
  xhci->ep0_index = 0;
  xhci->ep0_cycle ^= 1u;
}

static uint64_t xhci_ep0_queue(struct xhci_s *xhci, uint64_t parameter,
                               uint32_t status, uint32_t control, bool first)
{
  struct xhci_trb_s *ring =
    (struct xhci_trb_s *)xhci->workspace.ep0_ring.cpu;
  struct xhci_trb_s *trb;

  if (xhci->ep0_index >= xhci->ep0_count - 1u)
    {
      xhci_ep0_wrap(xhci, !first);
    }

  trb = &ring[xhci->ep0_index];

  trb->parameter = parameter;
  trb->status = status;
  trb->control = control | ((xhci->ep0_cycle ^ (first ? 1u : 0u)) &
                            XHCI_TRB_CYCLE);
  xhci_flush(xhci, trb, sizeof(*trb));

  xhci->ep0_index++;
  return xhci->workspace.ep0_ring.bus +
         (uint64_t)(xhci->ep0_index - 1u) * XHCI_TRB_SIZE;
}

static int xhci_wait_transfer_event(struct xhci_s *xhci,
                                    unsigned int slot_id,
                                    struct xhci_event_s *event)
{
  unsigned int elapsed = 0;

  for (;;)
    {
      if (xhci_take_event(xhci, event))
        {
          if (event->type == XHCI_TRB_TRANSFER_EVENT &&
              event->slot_id == slot_id && event->endpoint_id == 1u)
            {
              return 0;
            }

        }

      if (elapsed >= XHCI_TRANSFER_TIMEOUT_US)
        {
          return -ETIMEDOUT;
        }

      xhci_delay(xhci, XHCI_POLL_DELAY_US);
      elapsed += XHCI_POLL_DELAY_US;
    }
}

int xhci_address_device(struct xhci_s *xhci, unsigned int slot_id,
                        unsigned int port, unsigned int speed,
                        unsigned int ep0_max_packet)
{
  struct xhci_event_s event;
  uint64_t *dcbaa;
  uint32_t *raw;
  uint32_t *slot;
  uint32_t *ep0;
  uint64_t command_bus = 0;
  int ret;

  if (xhci == NULL || !xhci->running)
    {
      return xhci == NULL ? -EINVAL : -ENODEV;
    }

  if (slot_id == 0 || slot_id > xhci->max_slots ||
      port == 0 || port > xhci->max_ports ||
      speed < 1u || speed > 5u ||
      ep0_max_packet == 0 || ep0_max_packet > 512u ||
      xhci->ep0_count < 4u)
    {
      return -EINVAL;
    }

  /* One EP0/context workspace is owned by one device until reinitialize. */

  if (xhci->ep0_slot_id != 0)
    {
      return -EBUSY;
    }

  xhci->ep0_slot_id = slot_id;
  xhci->ep0_running = false;
  memset(xhci->workspace.ep0_ring.cpu, 0,
         xhci->workspace.ep0_ring.size);
  xhci->ep0_index = 0;
  xhci->ep0_cycle = 1;
  xhci_set_ep0_link_trb(xhci);

  memset(xhci->workspace.device_context.cpu, 0,
         xhci->workspace.device_context.size);
  xhci_flush(xhci, xhci->workspace.device_context.cpu,
             xhci->workspace.device_context.size);

  memset(xhci->workspace.input_context.cpu, 0,
         xhci->workspace.input_context.size);
  raw = (uint32_t *)xhci->workspace.input_context.cpu;
  raw[0] = 0;
  raw[1] = 0x3u;

  slot = raw + (XHCI_CONTEXT_SIZE / sizeof(uint32_t));
  slot[0] = ((speed & 0xfu) << 20) | (1u << 27);
  slot[1] = (port & 0xffu) << 16;

  ep0 = slot + (XHCI_CONTEXT_SIZE / sizeof(uint32_t));
  ep0[0] = 0;
  ep0[1] = (XHCI_EP_TYPE_CONTROL << 3) |
           XHCI_EP_ERROR_COUNT_3 |
           XHCI_EP_MAX_PACKET(ep0_max_packet & 0xffffu);
  ep0[2] = (uint32_t)xhci->workspace.ep0_ring.bus | XHCI_TRB_CYCLE;
  ep0[3] = (uint32_t)(xhci->workspace.ep0_ring.bus >> 32);
  ep0[4] = 8u;

  dcbaa = (uint64_t *)xhci->workspace.dcbaa.cpu;
  dcbaa[slot_id] = xhci->workspace.device_context.bus;
  xhci_flush(xhci, dcbaa, xhci->workspace.dcbaa.size);
  xhci_flush(xhci, xhci->workspace.input_context.cpu,
             xhci->workspace.input_context.size);

  ret = xhci_queue_command(xhci, xhci->workspace.input_context.bus, 0,
                           XHCI_TRB_ADDRESS_DEVICE, slot_id, &command_bus);
  if (ret < 0)
    {
      return ret;
    }

  ret = xhci_wait_event(xhci, XHCI_TRB_COMMAND_COMPLETION,
                        XHCI_COMMAND_TIMEOUT_US, &event);
  if (ret < 0)
    {
      return ret;
    }

  if (event.completion_code != XHCI_COMPLETION_SUCCESS ||
      event.parameter != command_bus ||
      event.slot_id != slot_id)
    {
      return -EIO;
    }

  xhci->ep0_running = true;
  return 0;
}

int xhci_control_transfer(struct xhci_s *xhci, unsigned int slot_id,
                          const struct xhci_setup_s *setup,
                          const struct xhci_dma_buffer_s *data,
                          size_t *transferred)
{
  struct xhci_event_s event;
  uint32_t setup_control;
  uint32_t data_control;
  uint32_t status_control;
  uint32_t status;
  uint64_t setup_parameter;
  uint64_t setup_bus;
  uint64_t data_bus = 0;
  uint64_t status_bus;
  struct xhci_trb_s *first;
  size_t length;
  size_t residual = 0;
  unsigned int attempt;
  bool direction_in;
  bool short_packet = false;
  int ret;

  if (xhci == NULL || setup == NULL || transferred == NULL ||
      !xhci->running || !xhci->ep0_running)
    {
      return xhci == NULL || setup == NULL || transferred == NULL ?
             -EINVAL : -ENODEV;
    }

  *transferred = 0;
  if (slot_id == 0 || slot_id != xhci->ep0_slot_id ||
      xhci->ep0_count < 4u)
    {
      return -EINVAL;
    }

  length = setup->length;
  if (length > 0)
    {
      if (data == NULL || data->cpu == NULL || data->size < length)
        {
          return -EINVAL;
        }

      if (length - 1u > UINT64_MAX - data->bus ||
          length - 1u > UINTPTR_MAX - (uintptr_t)data->cpu ||
          (data->bus & 0xffffu) + length > 65536u ||
          ((xhci->hccparams1 & 1u) == 0 &&
           (data->bus > UINT32_MAX ||
            length - 1u > UINT32_MAX - data->bus)))
        {
          return -ENOTSUP;
        }
    }
  else if (data != NULL && data->size != 0)
    {
      return -EINVAL;
    }

  direction_in = (setup->request_type & 0x80u) != 0;
  if (xhci->ep0_index >= xhci->ep0_count - 1u)
    {
      xhci_ep0_wrap(xhci, false);
    }

  first = &((struct xhci_trb_s *)xhci->workspace.ep0_ring.cpu)
             [xhci->ep0_index];
  if (length > 0 && !direction_in)
    {
      xhci_flush(xhci, data->cpu, length);
    }
  else if (length > 0)
    {
      xhci_invalidate(xhci, data->cpu, length);
    }

  setup_parameter = (uint64_t)setup->request_type |
                    ((uint64_t)setup->request << 8) |
                    ((uint64_t)setup->value << 16) |
                    ((uint64_t)setup->index << 32) |
                    ((uint64_t)setup->length << 48);
  setup_control = XHCI_TRB_TYPE(XHCI_TRB_SETUP) |
                  XHCI_TRB_IDT |
                  XHCI_TRB_CHAIN;
  if (length > 0)
    {
      setup_control |= XHCI_TRB_TX_TYPE(direction_in ?
                                        XHCI_TRB_TX_DATA_IN :
                                        XHCI_TRB_TX_DATA_OUT);
    }

  setup_bus = xhci_ep0_queue(xhci, setup_parameter, 8u, setup_control, true);

  if (length > 0)
    {
      data_control = XHCI_TRB_TYPE(XHCI_TRB_DATA) | XHCI_TRB_CHAIN;
      if (direction_in)
        {
          data_control |= XHCI_TRB_DIR_IN | XHCI_TRB_ISP;
        }

      status = (uint32_t)(length & XHCI_TRB_LEN_MASK);
      data_bus = xhci_ep0_queue(xhci, data->bus, status, data_control, false);
    }

  status_control = XHCI_TRB_TYPE(XHCI_TRB_STATUS) | XHCI_TRB_IOC;
  if (length == 0 || !direction_in)
    {
      status_control |= XHCI_TRB_DIR_IN;
    }

  status_bus = xhci_ep0_queue(xhci, 0, 0, status_control, false);
  first->control ^= XHCI_TRB_CYCLE;
  xhci_flush(xhci, first, sizeof(*first));
  xhci_write32(xhci, xhci->db_base,
               (uintptr_t)slot_id * sizeof(uint32_t), 1u);

  for (attempt = 0; attempt < 2u; attempt++)
    {
      ret = xhci_wait_transfer_event(xhci, slot_id, &event);
      if (ret < 0)
        {
          break;
        }

      /* Do not accept an event left over from an earlier TD.  A short
       * data-stage event does not complete the control status handshake.
       */

      ret = -EIO;
      if (event.parameter != setup_bus && event.parameter != status_bus &&
          (length == 0 || event.parameter != data_bus))
        {
          break;
        }

      if (event.completion_code == XHCI_COMPLETION_STALL)
        {
          ret = -EPIPE;
          break;
        }

      status = event.status & 0x00ffffffu;
      if (event.completion_code == XHCI_COMPLETION_SHORT_PACKET &&
          direction_in && length != 0 && event.parameter == data_bus &&
          !short_packet && status <= length)
        {
          residual = status;
          short_packet = true;
          continue;
        }

      if (event.completion_code != XHCI_COMPLETION_SUCCESS ||
          event.parameter != status_bus || status != 0)
        {
          break;
        }

      if (length > 0 && direction_in)
        {
          xhci_invalidate(xhci, data->cpu, length);
        }

      *transferred = length - residual;
      return 0;
    }

  /* Stop reuse after a failed or incomplete TD. The caller must halt the
   * controller before releasing its buffers, then reinitialize it.
   */

  xhci->ep0_running = false;
  return ret;
}
