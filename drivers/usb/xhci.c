/****************************************************************************
 * drivers/usb/xhci.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Polled xHCI controller initialization, root port control and command
 * ring basics independently written from the xHCI 1.0 register interface
 * and cross-checked against U-Boot v2025.01 drivers/usb/host/xhci*.c
 * (GPL-2.0+) and Linux v6.12 drivers/usb/host/xhci*.c (GPL-2.0).
 * USB2 interrupt scheduling/event routing is independently implemented from
 * xHCI Revision 1.2 sections 4.14/6.2.3 and USB2 sections 5.7/5.9/9.6.6.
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

#define XHCI_IMAN_IP                               (1u << 0)
#define XHCI_IMAN_IE                               (1u << 1)

#define XHCI_USBCMD_RUN                            (1u << 0)
#define XHCI_USBCMD_HCRST                          (1u << 1)

#define XHCI_USBSTS_HALT                           (1u << 0)
#define XHCI_USBSTS_CNR                            (1u << 11)

#define XHCI_HCCPARAMS1_PPC                        (1u << 3)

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
#define XHCI_TRB_DISABLE_SLOT                      10u
#define XHCI_TRB_CONFIGURE_ENDPOINT                12u
#define XHCI_TRB_EVALUATE_CONTEXT                  13u
#define XHCI_TRB_ADDRESS_DEVICE                    11u
#define XHCI_TRB_RESET_ENDPOINT                    14u
#define XHCI_TRB_STOP_ENDPOINT                     15u
#define XHCI_TRB_SET_TR_DEQUEUE                    16u
#define XHCI_TRB_NOOP_COMMAND                      23u
#define XHCI_TRB_TRANSFER_EVENT                    32u
#define XHCI_TRB_COMMAND_COMPLETION                33u
#define XHCI_TRB_PORT_STATUS_CHANGE                34u

#define XHCI_EP_TYPE_CONTROL                       4u
#define XHCI_EP_ERROR_COUNT_3                      (3u << 1)
#define XHCI_EP_MAX_PACKET(packet)                 ((packet) << 16)

#define XHCI_COMPLETION_SUCCESS                    1u
#define XHCI_COMPLETION_STALL                      6u
#define XHCI_COMPLETION_STOPPED                    26u
#define XHCI_COMPLETION_STOPPED_LENGTH_INVALID     27u
#define XHCI_COMPLETION_STOPPED_SHORT              28u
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

static bool xhci_buffers_overlap(const struct xhci_dma_buffer_s *a,
                                  const struct xhci_dma_buffer_s *b)
{
  uintptr_t ac = (uintptr_t)a->cpu;
  uintptr_t bc = (uintptr_t)b->cpu;

  if (a->size == 0 || b->size == 0)
    {
      return false;
    }

  return (ac <= bc ? bc - ac < a->size : ac - bc < b->size) ||
         (a->bus <= b->bus ? b->bus - a->bus < a->size :
                            a->bus - b->bus < b->size);
}

static unsigned int xhci_workspace_buffers(
  const struct xhci_s *xhci, const struct xhci_dma_buffer_s **buffers)
{
  const struct xhci_workspace_s *w = &xhci->workspace;
  unsigned int count = 0;

  buffers[count++] = &w->dcbaa;
  buffers[count++] = &w->command_ring;
  buffers[count++] = &w->event_ring;
  buffers[count++] = &w->erst;
  buffers[count++] = &w->input_context;
  if (xhci->scratchpad_count != 0)
    {
      buffers[count++] = &w->scratchpad_array;
      buffers[count++] = &w->scratchpad_pages;
    }
  /* Keep the legacy device workspace reserved even before it is bound. */
  buffers[count++] = &w->device_context;
  buffers[count++] = &w->ep0_ring;
  return count;
}

static bool xhci_dma_conflict(const struct xhci_s *xhci,
                               const struct xhci_dma_buffer_s *buffer,
                               bool default_workspace)
{
  const struct xhci_dma_buffer_s *buffers[9];
  unsigned int count = xhci_workspace_buffers(xhci, buffers);
  unsigned int i;

  for (i = 0; i < count - (default_workspace ? 2u : 0u); i++)
    {
      if (xhci_buffers_overlap(buffer, buffers[i]))
        {
          return true;
        }
    }
  for (i = 1; i <= xhci->max_slots; i++)
    {
      const struct xhci_device_s *device = xhci->devices[i];
      if (device != NULL &&
          (xhci_buffers_overlap(buffer, &device->workspace.device_context) ||
           xhci_buffers_overlap(buffer, &device->workspace.ep0_ring) ||
           xhci_buffers_overlap(buffer, &device->retained_data)))
        {
          return true;
        }
      if (device != NULL)
        {
          for (unsigned int id = 2; id < 32u; id++)
            {
              const struct xhci_bulk_endpoint_s *ep = device->bulk[id];
              if (ep != NULL &&
                  (xhci_buffers_overlap(buffer, &ep->ring) ||
                   xhci_buffers_overlap(buffer, &ep->retained_data)))
                {
                  return true;
                }
            }
        }
    }
  return false;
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

static void xhci_set_ep0_link_trb(struct xhci_device_s *device);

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
                              unsigned int slot_id, unsigned int endpoint_id,
                              uint64_t *trb_bus)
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
                 ((endpoint_id & 31u) << XHCI_TRB_ENDPOINT_SHIFT) |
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

static int xhci_td_result(const struct xhci_event_s *event, uint64_t trb_bus,
                            size_t length, bool in)
{
  uint32_t residual = event->status & 0x00ffffffu;
  if (event->parameter != trb_bus || (event->control & (1u << 2)))
    { return -EIO; }
  if (event->completion_code == XHCI_COMPLETION_STALL) { return -EPIPE; }
  if ((event->completion_code != XHCI_COMPLETION_SUCCESS || residual != 0) &&
      !(event->completion_code == XHCI_COMPLETION_SHORT_PACKET &&
        in && length != 0 && residual <= length))
    { return -EIO; }
  return 0;
}

static void xhci_interrupt_bad_event(struct xhci_s *xhci)
{
  /* An unclaimed transfer cannot be assigned by guessing which pending
   * interrupt it belonged to. Retain every potentially affected mapping.
   */
  for (unsigned int slot = 1; slot <= xhci->max_slots; slot++)
    {
      struct xhci_device_s *device = xhci->devices[slot];
      if (device == NULL) { continue; }
      for (unsigned int id = 2; id < 32u; id++)
        {
          struct xhci_bulk_endpoint_s *base = device->bulk[id];
          if (base != NULL && base->interrupt != NULL &&
              base->interrupt->stopping)
            { base->interrupt->stop_error = -EIO; }
          if (base != NULL && base->interrupt != NULL &&
              base->interrupt->pending)
            {
              base->interrupt->completion_error = -EIO;
              base->interrupt->completed = true;
              base->running = false;
            }
        }
    }
}

static int xhci_interrupt_stop_event(struct xhci_interrupt_endpoint_s *endpoint,
                                       const struct xhci_event_s *event)
{
  struct xhci_bulk_endpoint_s *base = &endpoint->ring_state;
  size_t length = base->retained_data.size;
  unsigned int code = event->completion_code;
  if ((event->control & (1u << 2)) != 0) { return -EIO; }
  if (code == XHCI_COMPLETION_STOPPED_LENGTH_INVALID)
    {
      /* Empty/between-TD FSE may point at the just-completed TD, the next
       * invalid-cycle TRB, or either side of the final Link. Do not interpret
       * the undefined Length field as a residual or publish any prefix.
       */
      uint64_t next = base->ring.bus + base->index * XHCI_TRB_SIZE;
      if (event->parameter != next &&
          !(base->index != 0 &&
            event->parameter == endpoint->pending_trb) &&
          !(base->index == base->count - 1u &&
            event->parameter == base->ring.bus))
        { return -EIO; }
      if (endpoint->pending && !endpoint->completed &&
          event->parameter != endpoint->pending_trb)
        { return -EIO; }
      return 0;
    }
  if (!endpoint->pending || endpoint->completed ||
      event->parameter != endpoint->pending_trb ||
      (event->status & 0x00ffffffu) > length)
    { return -EIO; }
  if (code == XHCI_COMPLETION_STOPPED_SHORT &&
      (!(base->address & 128u) || length == 0 ||
       !(base->device->controller->hccparams1 & (1u << 9))))
    { return -EIO; }
  return 0;
}

static bool xhci_route_interrupt_event(struct xhci_s *xhci,
                                         const struct xhci_event_s *event)
{
  if (event->type != XHCI_TRB_TRANSFER_EVENT || event->slot_id == 0 ||
      event->slot_id > xhci->max_slots || event->endpoint_id < 2u)
    { return false; }
  struct xhci_device_s *device = xhci->devices[event->slot_id];
  if (device == NULL) { return false; }
  struct xhci_bulk_endpoint_s *base = device->bulk[event->endpoint_id];
  if (base == NULL || base->interrupt == NULL) { return false; }
  struct xhci_interrupt_endpoint_s *endpoint = base->interrupt;
  if (endpoint->stopping)
    {
      if (event->completion_code >= XHCI_COMPLETION_STOPPED &&
          event->completion_code <= XHCI_COMPLETION_STOPPED_SHORT)
        {
          if (endpoint->stop_seen ||
              xhci_interrupt_stop_event(endpoint, event) < 0)
            { endpoint->stop_error = -EIO; }
          endpoint->stop_seen = true;
          endpoint->stop_event = *event;
          return true;
        }
      /* A normal completion may race BEFORE the forced stopped event.
       * Nothing for this endpoint may complete after that event.
       */
      if (endpoint->stop_seen) { endpoint->stop_error = -EIO; }
    }
  int ret = -EIO;
  if (endpoint->pending && !endpoint->completed)
    {
      ret = xhci_td_result(event, endpoint->pending_trb,
                            base->retained_data.size,
                            (base->address & 128u) != 0);
    }
  endpoint->completion = *event;
  endpoint->completion_error = ret;
  endpoint->completed = true;
  if (ret != 0) { base->running = false; }
  return true;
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
          if (!xhci_route_interrupt_event(xhci, event))
            {
              if (expected_type == 0 || event->type == expected_type)
                {
                  return 0;
                }
              if (event->type == XHCI_TRB_TRANSFER_EVENT)
                { xhci_interrupt_bad_event(xhci); }
              else if (event->type != XHCI_TRB_PORT_STATUS_CHANGE)
                {
                  xhci->command_fault = true;
                  xhci_interrupt_bad_event(xhci);
                  return -EIO;
                }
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

/* There is only one outstanding command, input context and event consumer.
 * A failed completion cannot establish slot ownership or input-context
 * retirement. Quarantine every command client until the controller halts.
 */
static int xhci_command_target(struct xhci_s *xhci, uint64_t parameter,
                                unsigned int type, unsigned int slot,
                                unsigned int endpoint, bool allocate,
                                struct xhci_event_s *event)
{
  uint64_t command_bus;
  int ret;

  if (xhci->command_fault)
    {
      return -EIO;
    }
  ret = xhci_queue_command(xhci, parameter, 0, type, slot, endpoint, &command_bus);
  if (ret == 0)
    {
      ret = xhci_wait_event(xhci, XHCI_TRB_COMMAND_COMPLETION,
                             XHCI_COMMAND_TIMEOUT_US, event);
    }
  if (ret == 0 &&
      (event->completion_code != XHCI_COMPLETION_SUCCESS ||
       event->parameter != command_bus ||
       (allocate ? (event->slot_id == 0 ||
                    event->slot_id > xhci->max_slots ||
                    xhci->slot_enabled[event->slot_id]) :
                   event->slot_id != slot)))
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      xhci->command_fault = true;
    }
  return ret;
}

static int xhci_command(struct xhci_s *xhci, uint64_t parameter,
                         unsigned int type, unsigned int slot,
                         bool allocate, struct xhci_event_s *event)
{
  return xhci_command_target(xhci, parameter, type, slot, 0, allocate, event);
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

  if (xhci->running)
    {
      return -EBUSY;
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

  {
    const struct xhci_dma_buffer_s *buffers[9];
    unsigned int count = xhci_workspace_buffers(xhci, buffers);
    unsigned int j;

    for (i = 0; i < count; i++)
      {
        for (j = i + 1; j < count; j++)
          {
            if (xhci_buffers_overlap(buffers[i], buffers[j]))
              {
                return -EINVAL;
              }
          }
      }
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


  command_ring = (struct xhci_trb_s *)workspace->command_ring.cpu;
  (void)command_ring;
  xhci_set_link_trb(xhci);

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

static void xhci_release_device(struct xhci_device_s *device)
{
  for (unsigned int id = 2; id < 32u; id++)
    {
      if (device->bulk[id] != NULL)
        {
          struct xhci_bulk_endpoint_s *base = device->bulk[id];
          if (base->interrupt != NULL)
            { memset(base->interrupt, 0, sizeof(*base->interrupt)); }
          else { memset(base, 0, sizeof(*base)); }
        }
    }
  memset(device, 0, sizeof(*device));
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
      for (unsigned int slot = 1; slot <= xhci->max_slots; slot++)
        {
          if (xhci->devices[slot] != NULL)
            {
              xhci_release_device(xhci->devices[slot]);
              xhci->devices[slot] = NULL;
            }
          xhci->slot_enabled[slot] = false;
        }
      xhci->usbcmd = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBCMD);
      xhci->usbsts = xhci_read32(xhci, xhci->op_base, XHCI_OP_USBSTS);
    }

  return ret;
}

int xhci_noop(struct xhci_s *xhci)
{
  struct xhci_event_s event;

  if (xhci == NULL || !xhci->running)
    {
      return xhci == NULL ? -EINVAL : -ENODEV;
    }
  return xhci_command(xhci, 0, XHCI_TRB_NOOP_COMMAND, 0, false, &event);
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

static int xhci_port_change_state(const struct xhci_s *xhci,
                                  unsigned int port,
                                  uint32_t *portsc)
{
  uintptr_t address;
  uint32_t value;

  if (xhci == NULL || portsc == NULL || !xhci->running)
    {
      return xhci == NULL || portsc == NULL ? -EINVAL : -ENODEV;
    }
  address = xhci_port_address(xhci, port);
  if (address == 0)
    {
      return -EINVAL;
    }
  value = xhci_read32(xhci, address, 0);
  if (value == UINT32_MAX || (value & (XHCI_PORTSC_OC | XHCI_PORTSC_OCC)))
    {
      return -EIO;
    }
  *portsc = value;
  return 0;
}

int xhci_port_change_read(const struct xhci_s *xhci, unsigned int port,
                          uint32_t *change)
{
  uint32_t value;
  int ret;

  if (change == NULL)
    {
      return -EINVAL;
    }
  ret = xhci_port_change_state(xhci, port, &value);
  if (ret != 0)
    {
      return ret;
    }
  *change = value & XHCI_PORTSC_CHANGE_BITS;
  return 0;
}

int xhci_port_change_clear(struct xhci_s *xhci, unsigned int port,
                           uint32_t expected, uint32_t *cleared)
{
  uintptr_t address;
  uint32_t value;
  uint32_t after;
  int ret;

  if (cleared == NULL || (expected & ~XHCI_PORTSC_CHANGE_BITS) != 0 ||
      expected == 0)
    {
      return -EINVAL;
    }
  ret = xhci_port_change_state(xhci, port, &value);
  if (ret != 0)
    {
      return ret;
    }
  for (unsigned int slot = 1; slot <= xhci->max_slots; slot++)
    {
      if (xhci->devices[slot] != NULL &&
          xhci->devices[slot]->root_port == port)
        {
          return -EBUSY;
        }
    }
  if ((value & expected) != expected)
    {
      return -EUCLEAN;
    }

  address = xhci_port_address(xhci, port);
  xhci_write32(xhci, address, 0,
               (value & XHCI_PORTSC_PRESERVE) | expected);
  after = xhci_read32(xhci, address, 0);
  if (after == UINT32_MAX || (after & (XHCI_PORTSC_OC | XHCI_PORTSC_OCC)))
    {
      return -EIO;
    }
  if ((after & expected) != 0)
    {
      return -EUCLEAN;
    }

  *cleared = expected;
  return 0;
}

static int xhci_interrupter_ready(const struct xhci_s *xhci)
{
  if (xhci == NULL || !xhci->running)
    {
      return xhci == NULL ? -EINVAL : -ENODEV;
    }
  return xhci->max_interrupters != 0 && xhci->rt_base != 0 ? 0 : -ENODEV;
}

static int xhci_interrupter_set(struct xhci_s *xhci, bool enable)
{
  int ret = xhci_interrupter_ready(xhci);
  if (ret < 0)
    {
      return ret;
    }

  uint32_t value = xhci_read32(xhci, xhci->rt_base, XHCI_RT_IMAN);
  if (value == UINT32_MAX)
    {
      return -EIO;
    }
  value = enable ? value | XHCI_IMAN_IE : value & ~XHCI_IMAN_IE;
  xhci_write32(xhci, xhci->rt_base, XHCI_RT_IMAN, value);
  uint32_t after = xhci_read32(xhci, xhci->rt_base, XHCI_RT_IMAN);
  if (after == UINT32_MAX)
    {
      return -EIO;
    }
  return ((after & XHCI_IMAN_IE) != 0) == enable ? 0 : -EIO;
}

int xhci_interrupter_enable(struct xhci_s *xhci)
{
  return xhci_interrupter_set(xhci, true);
}

int xhci_interrupter_disable(struct xhci_s *xhci)
{
  return xhci_interrupter_set(xhci, false);
}

int xhci_interrupter_acknowledge(struct xhci_s *xhci)
{
  int ret = xhci_interrupter_ready(xhci);
  if (ret < 0)
    {
      return ret;
    }

  uint32_t value = xhci_read32(xhci, xhci->rt_base, XHCI_RT_IMAN);
  if (value == UINT32_MAX)
    {
      return -EIO;
    }
  if ((value & XHCI_IMAN_IP) == 0)
    {
      return -EAGAIN;
    }
  xhci_write32(xhci, xhci->rt_base, XHCI_RT_IMAN,
               value | XHCI_IMAN_IP);
  uint32_t after = xhci_read32(xhci, xhci->rt_base, XHCI_RT_IMAN);
  if (after == UINT32_MAX)
    {
      return -EIO;
    }
  return (after & XHCI_IMAN_IP) == 0 ? 0 : -EIO;
}

int xhci_port_power(const struct xhci_s *xhci, unsigned int port, bool on)
{
  if (xhci == NULL || !xhci->running)
    { return xhci == NULL ? -EINVAL : -ENODEV; }
  uintptr_t address = xhci_port_address(xhci, port);
  if (address == 0) { return -EINVAL; }
  uint32_t value = xhci_read32(xhci, address, 0);
  if (value == UINT32_MAX || (value & (XHCI_PORTSC_OC | XHCI_PORTSC_OCC)))
    { return -EIO; }
  if (((value & XHCI_PORTSC_POWER) != 0) == on) { return 0; }
  if ((xhci->hccparams1 & XHCI_HCCPARAMS1_PPC) == 0) { return -ENOTSUP; }
  for (unsigned int slot = 1; slot <= xhci->max_slots; slot++)
    {
      if (xhci->devices[slot] != NULL &&
          xhci->devices[slot]->root_port == port)
        { return -EBUSY; }
    }
  xhci_write32(xhci, address, 0,
               (value & XHCI_PORTSC_PRESERVE & ~XHCI_PORTSC_POWER) |
               (on ? XHCI_PORTSC_POWER : 0));
  xhci_delay(xhci, 20000u);
  value = xhci_read32(xhci, address, 0);
  if (value == UINT32_MAX || (value & (XHCI_PORTSC_OC | XHCI_PORTSC_OCC)))
    { return -EIO; }
  return ((value & XHCI_PORTSC_POWER) != 0) == on ? 0 : -EIO;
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
  int ret;

  if (xhci == NULL || slot_id == NULL)
    {
      return -EINVAL;
    }
  if (!xhci->running)
    {
      return -ENODEV;
    }
  ret = xhci_command(xhci, 0, XHCI_TRB_ENABLE_SLOT, 0, true, &event);
  if (ret == 0)
    {
      xhci->slot_enabled[event.slot_id] = true;
      *slot_id = event.slot_id;
    }
  return ret;
}

static bool xhci_device_owned(const struct xhci_device_s *device)
{
  if (device == NULL) { return false; }
  const struct xhci_s *xhci = device->controller;

  return xhci != NULL && device->slot_id != 0 &&
         device->slot_id <= xhci->max_slots &&
         xhci->devices[device->slot_id] == device &&
         xhci->slot_enabled[device->slot_id];
}

static bool xhci_device_path_ready(const struct xhci_device_s *device)
{
  unsigned int depth = 0;
  const struct xhci_s *controller = device->controller;

  while (device != NULL && depth++ <= 5u)
    {
      if (!xhci_device_owned(device) || device->controller != controller ||
          !device->ep0_running || device->ep0_recovering ||
          device->ep0_recovery_failed || device->bulk_recovery_failed ||
          (device->parent != NULL && !device->parent->hub_configured))
        {
          return false;
        }
      device = device->parent;
    }
  return device == NULL;
}

int xhci_disable_slot(struct xhci_s *xhci, unsigned int slot_id)
{
  struct xhci_event_s event;
  struct xhci_device_s *device;
  uint64_t *dcbaa;
  int ret;

  if (xhci == NULL || slot_id == 0 || slot_id > xhci->max_slots)
    {
      return -EINVAL;
    }
  if (!xhci->running || !xhci->slot_enabled[slot_id])
    {
      return -ENODEV;
    }
  device = xhci->devices[slot_id];
  if (device != NULL)
    {
      for (unsigned int slot = 1; slot <= xhci->max_slots; slot++)
        {
          if (xhci->devices[slot] != NULL &&
              xhci->devices[slot]->parent == device)
            {
              return -EBUSY;
            }
        }
      device->ep0_running = false;
    }
  ret = xhci_command(xhci, 0, XHCI_TRB_DISABLE_SLOT, slot_id, false, &event);
  if (ret < 0)
    {
      return ret;
    }

  /* Disable Slot success retires this device's hardware references. Do not
   * clear DCBAA, the registry or caller's handle before that completion.
   */
  dcbaa = xhci->workspace.dcbaa.cpu;
  dcbaa[slot_id] = 0;
  xhci_flush(xhci, dcbaa, xhci->workspace.dcbaa.size);
  xhci->devices[slot_id] = NULL;
  xhci->slot_enabled[slot_id] = false;
  if (device != NULL)
    {
      xhci_release_device(device);
    }
  return 0;
}

int xhci_device_close(struct xhci_device_s *device)
{
  if (device == NULL)
    {
      return -EINVAL;
    }
  if (!xhci_device_owned(device))
    {
      return -ENODEV;
    }
  return xhci_disable_slot(device->controller, device->slot_id);
}

static void xhci_set_ep0_link_trb(struct xhci_device_s *device)
{
  struct xhci_trb_s *ring =
    (struct xhci_trb_s *)device->workspace.ep0_ring.cpu;
  struct xhci_trb_s *link = &ring[device->ep0_count - 1u];

  link->parameter = device->workspace.ep0_ring.bus;
  link->status = 0;
  link->control = XHCI_TRB_TYPE(XHCI_TRB_LINK) |
                  XHCI_TRB_TOGGLE_CYCLE |
                  (device->ep0_cycle & XHCI_TRB_CYCLE);
  xhci_flush(device->controller, link, sizeof(*link));
}

static void xhci_ep0_wrap(struct xhci_device_s *device, bool chain)
{
  struct xhci_trb_s *ring = device->workspace.ep0_ring.cpu;
  struct xhci_trb_s *link = &ring[device->ep0_count - 1u];

  link->parameter = device->workspace.ep0_ring.bus;
  link->status = 0;
  link->control = XHCI_TRB_TYPE(XHCI_TRB_LINK) |
                  XHCI_TRB_TOGGLE_CYCLE | device->ep0_cycle |
                  (chain ? XHCI_TRB_CHAIN : 0u);
  xhci_flush(device->controller, link, sizeof(*link));
  device->ep0_index = 0;
  device->ep0_cycle ^= 1u;
}

static uint64_t xhci_ep0_queue(struct xhci_device_s *device, uint64_t parameter,
                               uint32_t status, uint32_t control, bool first)
{
  struct xhci_trb_s *ring =
    (struct xhci_trb_s *)device->workspace.ep0_ring.cpu;
  struct xhci_trb_s *trb;

  if (device->ep0_index >= device->ep0_count - 1u)
    {
      xhci_ep0_wrap(device, !first);
    }

  trb = &ring[device->ep0_index];

  trb->parameter = parameter;
  trb->status = status;
  trb->control = control | ((device->ep0_cycle ^ (first ? 1u : 0u)) &
                            XHCI_TRB_CYCLE);
  xhci_flush(device->controller, trb, sizeof(*trb));

  device->ep0_index++;
  return device->workspace.ep0_ring.bus +
         (uint64_t)(device->ep0_index - 1u) * XHCI_TRB_SIZE;
}

static int xhci_wait_transfer_event(struct xhci_s *xhci,
                                    unsigned int slot_id,
                                    unsigned int endpoint_id,
                                    struct xhci_event_s *event)
{
  unsigned int elapsed = 0;

  for (;;)
    {
      if (xhci_take_event(xhci, event))
        {
          if (!xhci_route_interrupt_event(xhci, event))
            {
              if (event->type == XHCI_TRB_TRANSFER_EVENT &&
                  event->slot_id == slot_id && event->endpoint_id == endpoint_id)
                {
                  return 0;
                }
              if (event->type == XHCI_TRB_TRANSFER_EVENT)
                { xhci_interrupt_bad_event(xhci); }
              else if (event->type != XHCI_TRB_PORT_STATUS_CHANGE)
                {
                  xhci->command_fault = true;
                  xhci_interrupt_bad_event(xhci);
                  return -EIO;
                }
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

static bool xhci_ep0_packet_valid(unsigned int speed, unsigned int packet)
{
  switch (speed)
    {
      case 1u: /* USB full speed */
        return packet == 8u || packet == 16u || packet == 32u || packet == 64u;
      case 2u: /* USB low speed */
        return packet == 8u;
      case 3u: /* USB high speed */
        return packet == 64u;
      case 4u:
      case 5u:
        return packet == 512u;
      default:
        return false;
    }
}

static int xhci_device_validate(struct xhci_s *xhci,
                                 struct xhci_device_s *device,
                                 const struct xhci_device_workspace_s *w,
                                 unsigned int port, unsigned int speed,
                                 unsigned int packet)
{
  if (xhci == NULL || device == NULL || w == NULL ||
      port == 0 || port > xhci->max_ports ||
      !xhci_ep0_packet_valid(speed, packet))
    {
      return -EINVAL;
    }
  if (!xhci->running)
    {
      return -ENODEV;
    }
  if (xhci->command_fault)
    {
      return -EIO;
    }
  if (device->controller != NULL)
    {
      return -EBUSY;
    }
  if (xhci_validate_buffer(&w->device_context,
                            XHCI_DEVICE_CONTEXT_SIZE, 64u) < 0 ||
      xhci_validate_buffer(&w->ep0_ring,
                            XHCI_DEFAULT_EP0_TRBS * XHCI_TRB_SIZE, 64u) < 0 ||
      xhci_validate_ring(&w->ep0_ring) < 0 ||
      xhci_buffers_overlap(&w->device_context, &w->ep0_ring) ||
      xhci_dma_conflict(xhci, &w->device_context,
                         device == &xhci->default_device) ||
      xhci_dma_conflict(xhci, &w->ep0_ring,
                         device == &xhci->default_device))
    {
      return -EINVAL;
    }
  if ((xhci->hccparams1 & 1u) == 0 &&
      (!xhci_buffer_32bit(&w->device_context) ||
       !xhci_buffer_32bit(&w->ep0_ring)))
    {
      return -ENOTSUP;
    }
  return 0;
}

struct xhci_attachment_s
{
  struct xhci_device_s *parent;
  unsigned int port;
  unsigned int root_port;
  uint32_t route;
  unsigned int depth;
  unsigned int tt_slot;
  unsigned int tt_port;
  bool tt_multi;
};

static int xhci_attachment(struct xhci_s *xhci, struct xhci_device_s *parent,
                            unsigned int port, unsigned int speed,
                            struct xhci_attachment_s *attachment)
{
  memset(attachment, 0, sizeof(*attachment));
  if (parent == NULL)
    {
      attachment->root_port = port;
    }
  else
    {
      if (!xhci_device_path_ready(parent) || !parent->hub_configured ||
          parent->controller != xhci)
        {
          return -ENODEV;
        }
      if (port == 0 || port > parent->hub_ports)
        {
          return -EINVAL;
        }
      if (parent->depth >= 5u)
        {
          return -E2BIG;
        }
      if ((parent->speed == 1u && speed > 2u) ||
          (parent->speed == 3u && speed > 3u) ||
          (parent->speed >= 4u && (speed < 4u || speed > parent->speed)))
        {
          return -EINVAL;
        }
      attachment->parent = parent;
      attachment->port = port;
      attachment->root_port = parent->root_port;
      attachment->depth = parent->depth + 1u;
      attachment->route = parent->route |
        ((uint32_t)(port > 15u ? 15u : port) << (parent->depth * 4u));
      if (speed <= 2u)
        {
          if (parent->speed == 3u)
            {
              attachment->tt_slot = parent->slot_id;
              attachment->tt_port = port;
              attachment->tt_multi = parent->hub_multi;
            }
          else
            {
              attachment->tt_slot = parent->tt_slot;
              attachment->tt_port = parent->tt_port;
              attachment->tt_multi = parent->tt_multi;
            }
        }
    }
  for (unsigned int slot = 1; slot <= xhci->max_slots; slot++)
    {
      const struct xhci_device_s *existing = xhci->devices[slot];
      if (existing != NULL && existing->parent == parent &&
          (parent != NULL ? existing->parent_port == port :
                            existing->root_port == port))
        {
          return -EBUSY;
        }
    }
  return 0;
}

static int xhci_address_owned(struct xhci_s *xhci,
                               struct xhci_device_s *device,
                               const struct xhci_device_workspace_s *workspace,
                               unsigned int slot_id, unsigned int port,
                               unsigned int speed, unsigned int ep0_max_packet,
                               const struct xhci_attachment_s *attachment)
{
  struct xhci_event_s event;
  uint64_t *dcbaa;
  uint32_t *raw;
  uint32_t *slot;
  uint32_t *ep0;
  int ret;

  device->controller = xhci;
  device->workspace = *workspace;
  device->slot_id = slot_id;
  device->root_port = port;
  device->parent = attachment->parent;
  device->parent_port = attachment->port;
  device->route = attachment->route;
  device->depth = attachment->depth;
  device->tt_slot = attachment->tt_slot;
  device->tt_port = attachment->tt_port;
  device->tt_multi = attachment->tt_multi;
  device->speed = speed;
  device->max_packet = ep0_max_packet;
  device->ep0_count = workspace->ep0_ring.size / XHCI_TRB_SIZE;
  device->ep0_running = false;
  xhci->devices[slot_id] = device;
  memset(device->workspace.ep0_ring.cpu, 0,
         device->workspace.ep0_ring.size);
  device->ep0_index = 0;
  device->ep0_cycle = 1;
  xhci_set_ep0_link_trb(device);
  /* Publish zero cycle bits throughout a new/reused segment before the
   * controller can prefetch past the first TD. Flushing only Link or the
   * next TD would leave old cycle bits visible in the rest of the ring.
   */
  xhci_flush(xhci, device->workspace.ep0_ring.cpu,
               device->workspace.ep0_ring.size);

  memset(device->workspace.device_context.cpu, 0,
         device->workspace.device_context.size);
  xhci_flush(xhci, device->workspace.device_context.cpu,
             device->workspace.device_context.size);

  memset(xhci->workspace.input_context.cpu, 0,
         xhci->workspace.input_context.size);
  raw = (uint32_t *)xhci->workspace.input_context.cpu;
  raw[0] = 0;
  raw[1] = 0x3u;

  slot = raw + (XHCI_CONTEXT_SIZE / sizeof(uint32_t));
  slot[0] = ((speed & 0xfu) << 20) | (1u << 27) | device->route |
            (device->tt_multi ? 1u << 25 : 0u);
  slot[1] = (port & 0xffu) << 16;
  slot[2] = device->tt_slot | (device->tt_port << 8);

  ep0 = slot + (XHCI_CONTEXT_SIZE / sizeof(uint32_t));
  ep0[0] = 0;
  ep0[1] = (XHCI_EP_TYPE_CONTROL << 3) |
           XHCI_EP_ERROR_COUNT_3 |
           XHCI_EP_MAX_PACKET(ep0_max_packet & 0xffffu);
  ep0[2] = (uint32_t)device->workspace.ep0_ring.bus | XHCI_TRB_CYCLE;
  ep0[3] = (uint32_t)(device->workspace.ep0_ring.bus >> 32);
  ep0[4] = 8u;

  dcbaa = (uint64_t *)xhci->workspace.dcbaa.cpu;
  dcbaa[slot_id] = device->workspace.device_context.bus;
  xhci_flush(xhci, dcbaa, xhci->workspace.dcbaa.size);
  xhci_flush(xhci, xhci->workspace.input_context.cpu,
             xhci->workspace.input_context.size);

  ret = xhci_command(xhci, xhci->workspace.input_context.bus,
                      XHCI_TRB_ADDRESS_DEVICE, slot_id, false, &event);
  if (ret < 0)
    {
      return ret;
    }

  device->ep0_running = true;
  return 0;
}

int xhci_address_device(struct xhci_s *xhci, unsigned int slot_id,
                        unsigned int port, unsigned int speed,
                        unsigned int ep0_max_packet)
{
  struct xhci_device_workspace_s workspace;
  struct xhci_attachment_s attachment;
  int ret;

  if (xhci == NULL || slot_id == 0 || slot_id > xhci->max_slots)
    {
      return -EINVAL;
    }
  workspace.device_context = xhci->workspace.device_context;
  workspace.ep0_ring = xhci->workspace.ep0_ring;
  ret = xhci_device_validate(xhci, &xhci->default_device, &workspace,
                               port, speed, ep0_max_packet);
  if (ret < 0)
    {
      return ret;
    }
  if (!xhci->slot_enabled[slot_id] || xhci->devices[slot_id] != NULL)
    {
      return -ENODEV;
    }
  ret = xhci_attachment(xhci, NULL, port, speed, &attachment);
  if (ret < 0)
    {
      return ret;
    }
  return xhci_address_owned(xhci, &xhci->default_device, &workspace,
                             slot_id, port, speed, ep0_max_packet, &attachment);
}

int xhci_device_open(struct xhci_s *xhci, struct xhci_device_s *device,
                      const struct xhci_device_workspace_s *workspace,
                      unsigned int port, unsigned int speed,
                      unsigned int ep0_max_packet)
{
  struct xhci_attachment_s attachment;
  unsigned int slot;
  int ret;

  if (xhci != NULL && device == &xhci->default_device)
    {
      return -EINVAL;
    }
  ret = xhci_device_validate(xhci, device, workspace, port, speed,
                               ep0_max_packet);
  if (ret < 0)
    {
      return ret;
    }
  ret = xhci_attachment(xhci, NULL, port, speed, &attachment);
  if (ret < 0)
    {
      return ret;
    }
  ret = xhci_enable_slot(xhci, &slot);
  if (ret < 0)
    {
      return ret;
    }
  return xhci_address_owned(xhci, device, workspace, slot, port, speed,
                             ep0_max_packet, &attachment);
}

int xhci_device_open_child(struct xhci_device_s *parent,
                            struct xhci_device_s *device,
                            const struct xhci_device_workspace_s *workspace,
                            unsigned int port, unsigned int speed,
                            unsigned int ep0_max_packet)
{
  struct xhci_attachment_s attachment;
  struct xhci_s *xhci;
  unsigned int slot;
  int ret;

  if (parent == NULL || device == NULL)
    {
      return -EINVAL;
    }
  if (!xhci_device_owned(parent))
    {
      return -ENODEV;
    }
  xhci = parent->controller;
  if (device == &xhci->default_device)
    {
      return -EINVAL;
    }
  ret = xhci_device_validate(xhci, device, workspace, parent->root_port,
                               speed, ep0_max_packet);
  if (ret == 0)
    {
      ret = xhci_attachment(xhci, parent, port, speed, &attachment);
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = xhci_enable_slot(xhci, &slot);
  if (ret < 0)
    {
      return ret;
    }
  return xhci_address_owned(xhci, device, workspace, slot, parent->root_port,
                             speed, ep0_max_packet, &attachment);
}

int xhci_device_configure_hub(struct xhci_device_s *device,
                               unsigned int ports, bool multi_tt,
                               unsigned int think_time)
{
  struct xhci_event_s event;
  struct xhci_s *xhci;
  uint32_t *raw;
  uint32_t *slot;
  int ret;

  if (device == NULL || ports == 0 || ports > 255u || think_time > 3u)
    {
      return -EINVAL;
    }
  if (!xhci_device_path_ready(device) || !device->controller->running)
    {
      return -ENODEV;
    }
  xhci = device->controller;
  if (xhci->command_fault)
    {
      return -EIO;
    }
  if (device->speed == 2u ||
      (device->speed != 3u && (multi_tt || think_time != 0)) ||
      (device->speed >= 4u && ports > 15u))
    {
      return -EINVAL;
    }
  if (device->hub_configured)
    {
      return device->hub_ports == ports && device->hub_multi == multi_tt &&
             device->hub_think_time == think_time ? 0 : -EBUSY;
    }

  xhci_invalidate(xhci, device->workspace.device_context.cpu,
                     device->workspace.device_context.size);
  memset(xhci->workspace.input_context.cpu, 0,
             xhci->workspace.input_context.size);
  raw = xhci->workspace.input_context.cpu;
  raw[1] = 1u;
  slot = raw + XHCI_CONTEXT_SIZE / sizeof(uint32_t);
  memcpy(slot, device->workspace.device_context.cpu, XHCI_CONTEXT_SIZE);
  slot[0] = (slot[0] & ~(1u << 25)) | (1u << 26) |
            (multi_tt ? 1u << 25 : 0u);
  slot[1] = (slot[1] & 0x00ffffffu) | (ports << 24);
  slot[2] = (slot[2] & ~(3u << 16)) | (think_time << 16);
  slot[3] = 0;
  xhci_flush(xhci, raw, xhci->workspace.input_context.size);
  ret = xhci_command(xhci, xhci->workspace.input_context.bus,
                      XHCI_TRB_CONFIGURE_ENDPOINT, device->slot_id, false,
                      &event);
  if (ret == 0)
    {
      device->hub_configured = true;
      device->hub_ports = ports;
      device->hub_multi = multi_tt;
      device->hub_think_time = think_time;
    }
  return ret;
}

int xhci_device_update_ep0_packet(struct xhci_device_s *device,
                                  unsigned int max_packet)
{
  struct xhci_event_s event;
  struct xhci_s *xhci;
  uint32_t *raw;
  uint32_t *ep0;
  int ret;

  if (device == NULL)
    {
      return -EINVAL;
    }
  if (!xhci_device_path_ready(device) ||
      !device->controller->running)
    {
      return -ENODEV;
    }
  xhci = device->controller;
  if (xhci->command_fault)
    {
      return -EIO;
    }
  if (!xhci_ep0_packet_valid(device->speed, max_packet))
    {
      return -EINVAL;
    }
  if (max_packet == device->max_packet)
    {
      return 0;
    }

  xhci_invalidate(xhci, device->workspace.device_context.cpu,
                     device->workspace.device_context.size);
  memset(xhci->workspace.input_context.cpu, 0,
             xhci->workspace.input_context.size);
  raw = xhci->workspace.input_context.cpu;
  raw[1] = 2u; /* Evaluate EP0 only, not the slot context. */
  ep0 = raw + 2u * XHCI_CONTEXT_SIZE / sizeof(uint32_t);
  memcpy(ep0, (uint8_t *)device->workspace.device_context.cpu +
                XHCI_CONTEXT_SIZE, XHCI_CONTEXT_SIZE);
  ep0[1] = (ep0[1] & 0x0000ffffu) | XHCI_EP_MAX_PACKET(max_packet);
  xhci_flush(xhci, raw, xhci->workspace.input_context.size);
  ret = xhci_command(xhci, xhci->workspace.input_context.bus,
                      XHCI_TRB_EVALUATE_CONTEXT, device->slot_id, false,
                      &event);
  if (ret == 0)
    {
      device->max_packet = max_packet;
    }
  else
    {
      device->ep0_running = false;
    }
  return ret;
}

static bool xhci_has_bulk(const struct xhci_device_s *device)
{
  for (unsigned int id = 2; id < 32u; id++)
    {
      if (device->bulk[id] != NULL) { return true; }
    }
  return false;
}

static bool xhci_has_children(const struct xhci_device_s *device)
{
  const struct xhci_s *xhci = device->controller;
  for (unsigned int slot = 1; slot <= xhci->max_slots; slot++)
    {
      if (xhci->devices[slot] != NULL && xhci->devices[slot]->parent == device)
        {
          return true;
        }
    }
  return false;
}

static void xhci_bulk_initialize_ring(struct xhci_bulk_endpoint_s *endpoint)
{
  struct xhci_s *xhci = endpoint->device->controller;
  struct xhci_trb_s *link;
  endpoint->index = 0;
  endpoint->cycle = 1u;
  memset(endpoint->ring.cpu, 0, endpoint->ring.size);
  link = &((struct xhci_trb_s *)endpoint->ring.cpu)[endpoint->count - 1u];
  link->parameter = endpoint->ring.bus;
  link->control = XHCI_TRB_TYPE(XHCI_TRB_LINK) | XHCI_TRB_TOGGLE_CYCLE | 1u;
  xhci_flush(xhci, link, sizeof(*link));
  xhci_flush(xhci, endpoint->ring.cpu, endpoint->ring.size);
}

static int xhci_bulk_configure(struct xhci_bulk_endpoint_s *endpoint, bool add)
{
  struct xhci_device_s *device = endpoint->device;
  struct xhci_s *xhci = device->controller;
  struct xhci_event_s event;
  uint32_t *raw;
  uint32_t *slot;
  unsigned int last = 1u;

  xhci_invalidate(xhci, device->workspace.device_context.cpu,
                     device->workspace.device_context.size);
  memset(xhci->workspace.input_context.cpu, 0,
             xhci->workspace.input_context.size);
  raw = xhci->workspace.input_context.cpu;
  raw[0] = add ? 0 : 1u << endpoint->id;
  raw[1] = 1u | (add ? 1u << endpoint->id : 0);
  slot = raw + XHCI_CONTEXT_SIZE / sizeof(uint32_t);
  memcpy(slot, device->workspace.device_context.cpu, XHCI_CONTEXT_SIZE);
  for (unsigned int i = 2; i < 32u; i++)
    {
      if (device->bulk[i] != NULL && (add || i != endpoint->id)) { last = i; }
    }
  slot[0] = (slot[0] & ~(31u << 27)) | (last << 27);
  slot[3] = 0;
  if (add)
    {
      uint32_t *ep =
        raw + (endpoint->id + 1u) * XHCI_CONTEXT_SIZE / sizeof(uint32_t);
      const struct xhci_interrupt_endpoint_s *interrupt = endpoint->interrupt;
      unsigned int type = interrupt != NULL ? 3u : 2u;
      if (interrupt != NULL) { ep[0] = interrupt->interval << 16; }
      ep[1] = XHCI_EP_MAX_PACKET(endpoint->max_packet) | XHCI_EP_ERROR_COUNT_3 |
              ((type | ((endpoint->address & 128u) ? 4u : 0)) << 3) |
              (interrupt != NULL ? interrupt->burst << 8 : 0);
      ep[2] = (uint32_t)endpoint->ring.bus | 1u;
      ep[3] = (uint32_t)(endpoint->ring.bus >> 32);
      ep[4] = endpoint->max_packet;
      if (interrupt != NULL)
        {
          ep[4] = (interrupt->max_payload << 16) | interrupt->max_payload;
        }
    }
  xhci_flush(xhci, raw, xhci->workspace.input_context.size);
  return xhci_command(xhci, xhci->workspace.input_context.bus,
                       XHCI_TRB_CONFIGURE_ENDPOINT, device->slot_id, false,
                       &event);
}

static int xhci_endpoint_open(struct xhci_device_s *device,
                               struct xhci_bulk_endpoint_s *endpoint,
                               const struct xhci_dma_buffer_s *ring,
                               unsigned int address, unsigned int max_packet,
                               struct xhci_interrupt_endpoint_s *interrupt,
                               unsigned int interval, unsigned int burst)
{
  struct xhci_s *xhci;
  unsigned int id;
  int ret;

  if (device == NULL || endpoint == NULL || ring == NULL ||
      (address & ~0x8fu) != 0 || (address & 15u) == 0)
    {
      return -EINVAL;
    }
  if (!xhci_device_path_ready(device) || !device->controller->running)
    {
      return -ENODEV;
    }
  xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (interrupt == NULL &&
      device->speed != 1u && device->speed != 3u) { return -ENOTSUP; }
  if (interrupt == NULL &&
      ((device->speed == 3u && max_packet != 512u) ||
       (device->speed == 1u && max_packet != 8u && max_packet != 16u &&
        max_packet != 32u && max_packet != 64u)))
    {
      return -EINVAL;
    }
  id = 2u * (address & 15u) + ((address & 0x80u) != 0);
  if (endpoint->device != NULL || device->bulk[id] != NULL ||
      device->configuration != 0)
    {
      return -EBUSY;
    }
  if (xhci_validate_buffer(ring, XHCI_DEFAULT_EP0_TRBS * XHCI_TRB_SIZE,
                            64u) < 0 ||
      xhci_validate_ring(ring) < 0 || xhci_dma_conflict(xhci, ring, false))
    {
      return -EINVAL;
    }
  if ((xhci->hccparams1 & 1u) == 0 && !xhci_buffer_32bit(ring))
    {
      return -ENOTSUP;
    }

  /* Ownership is published before the command can expose this ring to DMA.
   * Even an unverified command completion must retain it until slot/Halt.
   */
  endpoint->device = device;
  endpoint->ring = *ring;
  endpoint->id = id;
  endpoint->address = address;
  endpoint->max_packet = max_packet;
  endpoint->index = 0;
  endpoint->cycle = 1u;
  endpoint->count = ring->size / XHCI_TRB_SIZE;
  endpoint->running = false;
  endpoint->recovering = false;
  endpoint->recovery_failed = false;
  endpoint->interrupt = interrupt;
  if (interrupt != NULL)
    {
      interrupt->class_owner = NULL;
      interrupt->interval = interval;
      interrupt->burst = burst;
      interrupt->max_payload = max_packet * (burst + 1u);
      interrupt->pending_trb = 0;
      interrupt->pending = interrupt->completed = false;
      interrupt->completion_error = 0;
      memset(&interrupt->completion, 0, sizeof(interrupt->completion));
      memset(&interrupt->stop_event, 0, sizeof(interrupt->stop_event));
      interrupt->stop_error = 0;
      interrupt->stopping = interrupt->stop_seen = interrupt->stopped = false;
    }
  memset(&endpoint->retained_data, 0, sizeof(endpoint->retained_data));
  device->bulk[id] = endpoint;
  xhci_bulk_initialize_ring(endpoint);
  ret = xhci_bulk_configure(endpoint, true);
  if (ret == 0) { endpoint->running = true; }
  return ret;
}

int xhci_bulk_open(struct xhci_device_s *device,
                    struct xhci_bulk_endpoint_s *endpoint,
                    const struct xhci_dma_buffer_s *ring,
                    unsigned int address, unsigned int max_packet)
{
  return xhci_endpoint_open(device, endpoint, ring, address, max_packet,
                             NULL, 0, 0);
}

int xhci_interrupt_open(struct xhci_device_s *device,
                         struct xhci_interrupt_endpoint_s *endpoint,
                         const struct xhci_dma_buffer_s *ring,
                         unsigned int address, unsigned int wmax_packet,
                         unsigned int binterval)
{
  unsigned int packet = wmax_packet & 0x7ffu;
  unsigned int burst = (wmax_packet >> 11) & 3u;
  unsigned int interval;
  if (device == NULL || endpoint == NULL || (wmax_packet & ~0x1fffu) ||
      packet == 0 || binterval == 0)
    { return -EINVAL; }
  if (device->speed != 1u && device->speed != 2u && device->speed != 3u)
    { return -ENOTSUP; }
  if (device->speed == 3u)
    {
      if (packet > 1024u || burst == 3u || binterval > 16u ||
          (burst != 0 && binterval != 1u) ||
          (burst == 1u && packet < 513u) ||
          (burst == 2u && packet < 683u))
        { return -EINVAL; }
      interval = binterval - 1u;
    }
  else
    {
      if (burst != 0 || packet > (device->speed == 2u ? 8u : 64u) ||
          binterval > 255u)
        { return -EINVAL; }
      interval = 3u;
      while (binterval >= 2u) { binterval >>= 1; interval++; }
    }
  return xhci_endpoint_open(device, &endpoint->ring_state, ring, address,
                             packet, endpoint, interval, burst);
}

static int xhci_endpoint_submit(struct xhci_bulk_endpoint_s *endpoint,
                                 const struct xhci_dma_buffer_s *data,
                                 size_t length, uint64_t *submitted_trb)
{
  struct xhci_device_s *device;
  struct xhci_s *xhci;
  struct xhci_trb_s *trb;
  struct xhci_trb_s *ring;
  uint64_t trb_bus;
  bool in;

  if (endpoint == NULL) { return -EINVAL; }
  device = endpoint->device;
  if (device == NULL || !xhci_device_owned(device) ||
      endpoint->id < 2u || endpoint->id >= 32u ||
      device->bulk[endpoint->id] != endpoint)
    {
      return -ENODEV;
    }
  xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (!xhci->running || !xhci_device_path_ready(device) ||
      !endpoint->running || device->configuration == 0)
    {
      return -ENODEV;
    }
  if (endpoint->interrupt != NULL && endpoint->interrupt->pending)
    { return -EBUSY; }
  if (length > 65536u) { return -ENOTSUP; }
  if (length != 0)
    {
      struct xhci_dma_buffer_s span;
      if (data == NULL || data->cpu == NULL || data->size < length)
        {
          return -EINVAL;
        }
      if (length - 1u > UINT64_MAX - data->bus ||
          length - 1u > UINTPTR_MAX - (uintptr_t)data->cpu ||
          (data->bus & 0xffffu) + length > 65536u ||
          ((xhci->hccparams1 & 1u) == 0 &&
           (data->bus > UINT32_MAX || length - 1u > UINT32_MAX - data->bus)))
        {
          return -ENOTSUP;
        }
      span = *data;
      span.size = length;
      if (xhci_dma_conflict(xhci, &span, false)) { return -EINVAL; }
    }
  else if (data != NULL && data->size != 0) { return -EINVAL; }

  ring = endpoint->ring.cpu;
  if (endpoint->index >= endpoint->count - 1u)
    {
      struct xhci_trb_s *link = &ring[endpoint->count - 1u];
      link->parameter = endpoint->ring.bus;
      link->status = 0;
      link->control = XHCI_TRB_TYPE(XHCI_TRB_LINK) | XHCI_TRB_TOGGLE_CYCLE |
                      endpoint->cycle;
      xhci_flush(xhci, link, sizeof(*link));
      endpoint->index = 0;
      endpoint->cycle ^= 1u;
    }
  in = (endpoint->address & 0x80u) != 0;
  if (length != 0)
    {
      if (in) { xhci_invalidate(xhci, data->cpu, length); }
      else { xhci_flush(xhci, data->cpu, length); }
    }
  trb = &ring[endpoint->index];
  trb_bus = endpoint->ring.bus + endpoint->index * XHCI_TRB_SIZE;
  trb->parameter = length != 0 ? data->bus : 0;
  trb->status = (uint32_t)length;
  trb->control = XHCI_TRB_TYPE(XHCI_TRB_NORMAL) | XHCI_TRB_IOC |
                 (in ? XHCI_TRB_ISP : 0) | (endpoint->cycle ^ 1u);
  xhci_flush(xhci, trb, sizeof(*trb));
  if (length != 0)
    {
      endpoint->retained_data = *data;
      endpoint->retained_data.size = length;
    }
  endpoint->index++;
  if (endpoint->interrupt != NULL)
    {
      endpoint->interrupt->pending_trb = trb_bus;
      endpoint->interrupt->completion_error = 0;
      endpoint->interrupt->completed = false;
      endpoint->interrupt->pending = true;
      endpoint->interrupt->stopped = false;
    }
  *submitted_trb = trb_bus;
  trb->control ^= XHCI_TRB_CYCLE;
  xhci_flush(xhci, trb, sizeof(*trb));
  xhci_write32(xhci, xhci->db_base,
                 device->slot_id * sizeof(uint32_t), endpoint->id);
  return 0;
}

int xhci_bulk_transfer(struct xhci_bulk_endpoint_s *endpoint,
                        const struct xhci_dma_buffer_s *data, size_t length,
                        size_t *transferred)
{
  uint64_t trb_bus;
  struct xhci_event_s event;
  if (endpoint == NULL || transferred == NULL) { return -EINVAL; }
  *transferred = 0;
  if (endpoint->interrupt != NULL) { return -EINVAL; }
  int ret = xhci_endpoint_submit(endpoint, data, length, &trb_bus);
  if (ret != 0) { return ret; }
  struct xhci_device_s *device = endpoint->device;
  struct xhci_s *xhci = device->controller;
  bool in = (endpoint->address & 128u) != 0;
  ret = xhci_wait_transfer_event(xhci, device->slot_id, endpoint->id, &event);
  if (ret == 0)
    {
      ret = xhci_td_result(&event, trb_bus, length, in);
      if (ret == 0)
        {
          if (length != 0 && in) { xhci_invalidate(xhci, data->cpu, length); }
          *transferred = length - (event.status & 0x00ffffffu);
          memset(&endpoint->retained_data, 0, sizeof(endpoint->retained_data));
          return 0;
        }
    }
  endpoint->running = false;
  return ret;
}

int xhci_interrupt_submit(struct xhci_interrupt_endpoint_s *endpoint,
                           const struct xhci_dma_buffer_s *data, size_t length)
{
  uint64_t submitted_trb;
  if (endpoint == NULL) { return -EINVAL; }
  if (endpoint->ring_state.interrupt != endpoint) { return -ENODEV; }
  return xhci_endpoint_submit(&endpoint->ring_state, data, length, &submitted_trb);
}

int xhci_interrupt_poll(struct xhci_interrupt_endpoint_s *endpoint,
                         size_t *transferred)
{
  if (endpoint == NULL || transferred == NULL) { return -EINVAL; }
  *transferred = 0;
  struct xhci_bulk_endpoint_s *base = &endpoint->ring_state;
  struct xhci_device_s *device = base->device;
  if (base->interrupt != endpoint || !xhci_device_owned(device) ||
      base->id < 2u || base->id >= 32u || device->bulk[base->id] != base)
    { return -ENODEV; }
  struct xhci_s *xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (!xhci->running || !xhci_device_path_ready(device)) { return -ENODEV; }
  if (base->recovering) { return -EBUSY; }
  if (base->recovery_failed) { return -EUCLEAN; }
  if (!endpoint->pending) { return base->running ? -EINVAL : -EUCLEAN; }
  /* Drain a bounded batch even for a cached completion, so a duplicate in
   * the same batch cannot silently release an unverified data mapping.
   */
  for (unsigned int n = 0; n < xhci->event_count; n++)
    {
      struct xhci_event_s event;
      if (!xhci_take_event(xhci, &event)) { break; }
      if (!xhci_route_interrupt_event(xhci, &event))
        {
          /* A port-status notification needs separate hotplug handling.
           * No synchronous command/TD can be outstanding during this call.
           */
          if (event.type != XHCI_TRB_PORT_STATUS_CHANGE)
            {
              if (event.type != XHCI_TRB_TRANSFER_EVENT)
                { xhci->command_fault = true; }
              xhci_interrupt_bad_event(xhci);
            }
        }
    }
  if (!endpoint->completed) { return -EAGAIN; }
  endpoint->pending = false;
  endpoint->completed = false;
  int ret = endpoint->completion_error;
  if (ret != 0) { return ret; }
  size_t length = base->retained_data.size;
  if (length != 0 && (base->address & 128u))
    { xhci_invalidate(xhci, base->retained_data.cpu, length); }
  *transferred = length - (endpoint->completion.status & 0x00ffffffu);
  memset(&base->retained_data, 0, sizeof(base->retained_data));
  return 0;
}

static unsigned int xhci_bulk_state(struct xhci_bulk_endpoint_s *endpoint)
{
  struct xhci_device_s *device = endpoint->device;
  uint32_t *output = device->workspace.device_context.cpu;
  xhci_invalidate(device->controller, output,
                     device->workspace.device_context.size);
  return output[endpoint->id * XHCI_CONTEXT_SIZE / sizeof(uint32_t)] & 7u;
}

static int xhci_bulk_expect_state(struct xhci_bulk_endpoint_s *endpoint,
                                   unsigned int expected)
{
  if (xhci_bulk_state(endpoint) != expected)
    {
      /* Completion and output context disagree: do not issue more
       * commands using a controller state that cannot be established.
       */
      endpoint->device->controller->command_fault = true;
      return -EIO;
    }
  return 0;
}

static int xhci_interrupt_expect_stopped(
                 struct xhci_interrupt_endpoint_s *endpoint, bool reset_dequeue)
{
  struct xhci_bulk_endpoint_s *base = &endpoint->ring_state;
  struct xhci_device_s *device = base->device;
  uint32_t *output = device->workspace.device_context.cpu;
  struct xhci_s *xhci = device->controller;
  xhci_invalidate(xhci, output, device->workspace.device_context.size);
  uint32_t *ep = output + base->id * XHCI_CONTEXT_SIZE / sizeof(uint32_t);
  uint64_t dequeue = (uint64_t)ep[2] | ((uint64_t)ep[3] << 32);
  uint64_t expected = base->ring.bus | 1u;
  if (!reset_dequeue)
    {
      expected = endpoint->stop_event.parameter | base->cycle;
      if (base->index == base->count - 1u &&
          endpoint->stop_event.parameter == base->ring.bus)
        { expected = base->ring.bus | (base->cycle ^ 1u); }
    }
  if ((ep[0] & 7u) != 3u || dequeue != expected)
    {
      xhci->command_fault = true;
      return -EIO;
    }
  return 0;
}

int xhci_interrupt_cancel(struct xhci_interrupt_endpoint_s *endpoint)
{
  struct xhci_event_s event;
  if (endpoint == NULL) { return -EINVAL; }
  struct xhci_bulk_endpoint_s *base = &endpoint->ring_state;
  struct xhci_device_s *device = base->device;
  if (base->interrupt != endpoint || !xhci_device_owned(device) ||
      base->id < 2u || base->id >= 32u || device->bulk[base->id] != base)
    { return -ENODEV; }
  struct xhci_s *xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (base->recovering) { return -EBUSY; }
  if (!base->running || base->recovery_failed) { return -EUCLEAN; }
  if (!xhci->running || !xhci_device_path_ready(device) ||
      device->configuration == 0)
    { return -ENODEV; }

  bool already_stopped = endpoint->stopped && !endpoint->pending &&
                         !endpoint->completed;
  /* EP State in the output context may lag a doorbell (xHCI 4.8.3).
   * Track successful commands/our submissions, then let Stop's completion
   * establish state; do not reject a valid pending TD from a stale read.
   */
  base->running = false;
  base->recovering = base->recovery_failed = true;
  endpoint->stopping = true;
  endpoint->stop_seen = already_stopped;
  endpoint->stop_error = 0;
  int ret;
  if (already_stopped)
    { ret = xhci_interrupt_expect_stopped(endpoint, true); }
  else
    {
      ret = xhci_command_target(xhci, 0, XHCI_TRB_STOP_ENDPOINT,
                                  device->slot_id, base->id, false, &event);
      if (ret == 0 &&
          (!endpoint->stop_seen || endpoint->stop_error != 0 ||
           (endpoint->completed && endpoint->completion_error != 0)))
        {
          xhci->command_fault = true;
          ret = -EIO;
        }
      if (ret == 0) { ret = xhci_interrupt_expect_stopped(endpoint, false); }
    }
  if (ret == 0)
    {
      /* Stop alone leaves opaque partial-TD state. Set Dequeue retires it
       * without changing the paired USB2 data toggles or periodic bandwidth.
       * Do not overwrite any old TRB until this command and readback agree.
       */
      ret = xhci_command_target(xhci, base->ring.bus | 1u,
                                  XHCI_TRB_SET_TR_DEQUEUE,
                                  device->slot_id, base->id, false, &event);
      if (ret == 0 &&
          (endpoint->stop_error != 0 ||
           (endpoint->completed && endpoint->completion_error != 0)))
        {
          xhci->command_fault = true;
          ret = -EIO;
        }
      if (ret == 0) { ret = xhci_interrupt_expect_stopped(endpoint, true); }
    }
  if (ret == 0)
    {
      xhci_bulk_initialize_ring(base);
      if (base->retained_data.size != 0 && (base->address & 128u))
        {
          xhci_invalidate(xhci, base->retained_data.cpu,
                            base->retained_data.size);
        }
      memset(&base->retained_data, 0, sizeof(base->retained_data));
      memset(&endpoint->completion, 0, sizeof(endpoint->completion));
      memset(&endpoint->stop_event, 0, sizeof(endpoint->stop_event));
      endpoint->completion_error = endpoint->stop_error = 0;
      endpoint->pending_trb = 0;
      endpoint->pending = endpoint->completed = endpoint->stop_seen = false;
      endpoint->stopped = true;
      base->recovery_failed = false;
      base->running = true;
    }
  endpoint->stopping = false;
  base->recovering = false;
  return ret;
}

static int xhci_prepare_tt_clear(struct xhci_device_s *device,
                                  unsigned int endpoint_address,
                                  unsigned int transfer_type,
                                  struct xhci_device_s **hub,
                                  struct xhci_setup_s *setup)
{
  struct xhci_s *xhci = device->controller;
  uint32_t *output = device->workspace.device_context.cpu;
  struct xhci_device_s *tt;
  unsigned int address;

  *hub = NULL;
  memset(setup, 0, sizeof(*setup));
  if (device->tt_slot == 0) { return 0; }
  if (device->tt_slot > xhci->max_slots) { return -ENODEV; }
  tt = xhci->devices[device->tt_slot];
  if (tt == NULL || !xhci_device_path_ready(tt) || tt->speed != 3u ||
      !tt->hub_configured || tt->configuration == 0 ||
      device->tt_port == 0 || device->tt_port > tt->hub_ports ||
      device->tt_multi != tt->hub_multi)
    {
      return -ENODEV;
    }
  xhci_invalidate(xhci, output, device->workspace.device_context.size);
  address = output[3] & 0xffu;
  if (address == 0 || address > 127u) { return -EPROTO; }
  setup->request_type = 0x23u;
  setup->request = 8u; /* CLEAR_TT_BUFFER, not CLEAR_FEATURE. */
  setup->value = (endpoint_address & 15u) | (address << 4) |
                 (transfer_type << 11) |
                 ((endpoint_address & 0x80u) != 0 ? 0x8000u : 0);
  setup->index = device->tt_multi ? device->tt_port : 1u;
  *hub = tt;
  return 0;
}

int xhci_device_check_dma(struct xhci_device_s *device,
                           const struct xhci_dma_buffer_s *data, size_t length)
{
  struct xhci_dma_buffer_s span;
  struct xhci_s *xhci;
  if (data == NULL || length == 0 || data->size < length) { return -EINVAL; }
  if (!xhci_device_owned(device)) { return -ENODEV; }
  xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (!xhci->running || !xhci_device_path_ready(device)) { return -ENODEV; }
  span = *data;
  span.size = length;
  if (xhci_validate_buffer(&span, length, 1u) < 0 ||
      xhci_dma_conflict(xhci, &span, false))
    {
      return -EINVAL;
    }
  if (length > 65536u || (span.bus & 0xffffu) + length > 65536u ||
      ((xhci->hccparams1 & 1u) == 0 && !xhci_buffer_32bit(&span)))
    {
      return -ENOTSUP;
    }
  return 0;
}

static int xhci_interrupt_stall_evidence(
                 struct xhci_interrupt_endpoint_s *endpoint)
{
  struct xhci_s *xhci = endpoint->ring_state.device->controller;
  if (endpoint->completion_error != -EPIPE || xhci->command_fault)
    {
      xhci->command_fault = true;
      return -EIO;
    }
  return 0;
}

int xhci_interrupt_clear_stall(struct xhci_interrupt_endpoint_s *endpoint,
                               const struct xhci_dma_buffer_s *scratch)
{
  struct xhci_event_s event;
  struct xhci_setup_s setup = { 0 };
  size_t transferred;
  if (endpoint == NULL || scratch == NULL || scratch->size < 2u)
    { return -EINVAL; }
  struct xhci_bulk_endpoint_s *base = &endpoint->ring_state;
  struct xhci_device_s *device = base->device;
  if (base->interrupt != endpoint || !xhci_device_owned(device) ||
      base->id < 2u || base->id >= 32u || device->bulk[base->id] != base)
    { return -ENODEV; }
  struct xhci_s *xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (base->recovering) { return -EBUSY; }
  if (base->recovery_failed) { return -EUCLEAN; }
  if (!xhci->running || !xhci_device_path_ready(device) ||
      device->configuration == 0)
    { return -ENODEV; }
  /* Do not infer a recoverable USB STALL from an output state or an errno
   * alone. poll preserves the exact event and TD pointer on error.
   * The output EP State may lag normal submissions; the verified STALL
   * establishes Halted, and Reset's completion must establish Stopped.
   */
  if (base->running || endpoint->stopped || endpoint->stopping ||
      base->index == 0 || endpoint->completion_error != -EPIPE ||
      endpoint->completion.type != XHCI_TRB_TRANSFER_EVENT ||
      endpoint->completion.completion_code != XHCI_COMPLETION_STALL ||
      endpoint->completion.slot_id != device->slot_id ||
      endpoint->completion.endpoint_id != base->id ||
      endpoint->completion.parameter != endpoint->pending_trb ||
      (endpoint->completion.control & (1u << 2)))
    { return -EINVAL; }
  int ret = xhci_device_check_dma(device, scratch, 2u);
  if (ret < 0) { return ret; }

  base->recovering = base->recovery_failed = true;
  ret = xhci_command_target(xhci, 0, XHCI_TRB_RESET_ENDPOINT,
                              device->slot_id, base->id, false, &event);
  if (ret == 0) { ret = xhci_interrupt_stall_evidence(endpoint); }
  if (ret == 0) { ret = xhci_bulk_expect_state(base, 3u); }
  if (ret == 0)
    {
      /* xHCI 4.6.8: periodic pipes must not clear a TT buffer. Reset alone
       * preserves the old packet offset, even with TSP=0. Keep old TRBs and
       * DMA leased until both USB DATA0 and Set Dequeue are verified.
       */
      setup.request_type = 2u;
      setup.request = 1u;
      setup.index = base->address;
      ret = xhci_device_control(device, &setup, NULL, &transferred);
      if (ret == 0) { ret = xhci_interrupt_stall_evidence(endpoint); }
    }
  if (ret == 0)
    {
      setup.request_type = 0x82u;
      setup.request = 0;
      setup.length = 2u;
      ret = xhci_device_control(device, &setup, scratch, &transferred);
      if (ret == 0) { ret = xhci_interrupt_stall_evidence(endpoint); }
      if (ret == 0 && transferred != 2u) { ret = -EPROTO; }
      if (ret == 0 &&
          (((uint8_t *)scratch->cpu)[0] != 0 ||
           ((uint8_t *)scratch->cpu)[1] != 0))
        { ret = -EIO; }
    }
  if (ret == 0)
    {
      ret = xhci_command_target(xhci, base->ring.bus | 1u,
                                  XHCI_TRB_SET_TR_DEQUEUE,
                                  device->slot_id, base->id, false, &event);
      if (ret == 0) { ret = xhci_interrupt_stall_evidence(endpoint); }
      if (ret == 0) { ret = xhci_interrupt_expect_stopped(endpoint, true); }
    }
  if (ret == 0)
    {
      xhci_bulk_initialize_ring(base);
      if (base->retained_data.size != 0 && (base->address & 128u))
        {
          xhci_invalidate(xhci, base->retained_data.cpu,
                            base->retained_data.size);
        }
      memset(&base->retained_data, 0, sizeof(base->retained_data));
      memset(&endpoint->completion, 0, sizeof(endpoint->completion));
      memset(&endpoint->stop_event, 0, sizeof(endpoint->stop_event));
      endpoint->completion_error = endpoint->stop_error = 0;
      endpoint->pending_trb = 0;
      endpoint->pending = endpoint->completed = endpoint->stop_seen = false;
      endpoint->stopped = true;
      base->recovery_failed = false;
      base->running = true;
    }
  base->recovering = false;
  return ret;
}

int xhci_bulk_quiesce(struct xhci_bulk_endpoint_s *endpoint)
{
  struct xhci_device_s *device;
  struct xhci_s *xhci;
  struct xhci_event_s event;
  unsigned int state;
  int ret = 0;

  if (endpoint == NULL || endpoint->interrupt != NULL) { return -EINVAL; }
  device = endpoint->device;
  if (device == NULL || !xhci_device_owned(device) || endpoint->id < 2u ||
      endpoint->id >= 32u || device->bulk[endpoint->id] != endpoint)
    {
      return -ENODEV;
    }
  xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (endpoint->recovering) { return -EBUSY; }
  if (endpoint->recovery_failed || device->bulk_recovery_failed)
    {
      return -EUCLEAN;
    }
  if (!xhci->running || !xhci_device_path_ready(device) ||
      device->configuration == 0)
    {
      return -ENODEV;
    }
  state = xhci_bulk_state(endpoint);
  endpoint->running = false;
  if (state != 1u && state != 2u && state != 3u)
    {
      endpoint->recovery_failed = true;
      device->bulk_recovery_failed = true;
      return state == 0 ? -ENODEV : -ENOTSUP;
    }
  endpoint->recovering = true;
  endpoint->recovery_failed = true;
  if (state != 3u)
    {
      ret = xhci_command_target(xhci, 0,
                  state == 1u ? XHCI_TRB_STOP_ENDPOINT : XHCI_TRB_RESET_ENDPOINT,
                  device->slot_id, endpoint->id, false, &event);
      if (ret == 0) { ret = xhci_bulk_expect_state(endpoint, 3u); }
    }
  /* Stopped still owns cached/partially executed TD state. Keep the old
   * ring and mappings resident; only explicit pipe reset (or slot/Halt)
   * may retire them. In particular, do not ring the endpoint doorbell.
   */
  endpoint->recovering = false;
  endpoint->recovery_failed = ret < 0;
  if (ret < 0) { device->bulk_recovery_failed = true; }
  return ret;
}

int xhci_bulk_reset(struct xhci_bulk_endpoint_s *endpoint,
                     const struct xhci_dma_buffer_s *scratch)
{
  struct xhci_device_s *device;
  struct xhci_device_s *tt = NULL;
  struct xhci_s *xhci;
  struct xhci_dma_buffer_s span;
  struct xhci_setup_s tt_setup = { 0 };
  struct xhci_setup_s setup = { 0 };
  struct xhci_event_s event;
  unsigned int state;
  size_t transferred;
  int ret;

  if (endpoint == NULL || endpoint->interrupt != NULL ||
      scratch == NULL || scratch->size < 2u)
    {
      return -EINVAL;
    }
  device = endpoint->device;
  if (device == NULL || !xhci_device_owned(device) || endpoint->id < 2u ||
      endpoint->id >= 32u || device->bulk[endpoint->id] != endpoint)
    {
      return -ENODEV;
    }
  xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (endpoint->recovering) { return -EBUSY; }
  if (endpoint->recovery_failed || device->bulk_recovery_failed)
    {
      return -EUCLEAN;
    }
  if (!xhci->running || !xhci_device_path_ready(device) ||
      device->configuration == 0)
    {
      return -ENODEV;
    }
  span = *scratch;
  span.size = 2u;
  if (xhci_validate_buffer(&span, 2u, 1u) < 0 ||
      xhci_dma_conflict(xhci, &span, false))
    {
      return -EINVAL;
    }
  if ((span.bus & 0xffffu) + 2u > 65536u ||
      ((xhci->hccparams1 & 1u) == 0 && !xhci_buffer_32bit(&span)))
    {
      return -ENOTSUP;
    }
  ret = xhci_prepare_tt_clear(device, endpoint->address, 2u, &tt, &tt_setup);
  if (ret < 0) { return ret; }
  state = xhci_bulk_state(endpoint);
  if (state != 1u && state != 2u && state != 3u)
    {
      endpoint->running = false;
      endpoint->recovery_failed = true;
      device->bulk_recovery_failed = true;
      return state == 0 ? -ENODEV : -ENOTSUP;
    }

  endpoint->running = false;
  endpoint->recovering = true;
  endpoint->recovery_failed = true;
  if (state == 1u || state == 2u)
    {
      ret = xhci_command_target(xhci, 0,
                  state == 1u ? XHCI_TRB_STOP_ENDPOINT : XHCI_TRB_RESET_ENDPOINT,
                  device->slot_id, endpoint->id, false, &event);
      if (ret < 0) { goto out; }
      ret = xhci_bulk_expect_state(endpoint, 3u);
      if (ret < 0) { goto out; }
    }
  /* A stopped TD may still be cached and partially executed. Drop first:
   * only successful retirement permits overwriting its old ring memory.
   * Re-adding initializes the host DATA0 toggle even for a non-halted pipe.
   */
  ret = xhci_bulk_configure(endpoint, false);
  if (ret < 0) { goto out; }
  ret = xhci_bulk_expect_state(endpoint, 0);
  if (ret < 0) { goto out; }
  if (tt != NULL)
    {
      ret = xhci_device_control(tt, &tt_setup, NULL, &transferred);
      if (ret < 0) { goto out; }
    }
  setup.request_type = 2u;
  setup.request = 1u; /* CLEAR_FEATURE(ENDPOINT_HALT). */
  setup.index = endpoint->address;
  ret = xhci_device_control(device, &setup, NULL, &transferred);
  if (ret < 0) { goto out; }
  setup.request_type = 0x82u;
  setup.request = 0;
  setup.length = 2u;
  ret = xhci_device_control(device, &setup, scratch, &transferred);
  if (ret < 0) { goto out; }
  if (transferred != 2u)
    {
      ret = -EPROTO;
      goto out;
    }
  if (((uint8_t *)scratch->cpu)[0] != 0 || ((uint8_t *)scratch->cpu)[1] != 0)
    {
      ret = -EIO;
      goto out;
    }
  xhci_bulk_initialize_ring(endpoint);
  ret = xhci_bulk_configure(endpoint, true);
  if (ret < 0) { goto out; }
  ret = xhci_bulk_expect_state(endpoint, 1u);
  if (ret < 0) { goto out; }
  memset(&endpoint->retained_data, 0, sizeof(endpoint->retained_data));
  endpoint->recovery_failed = false;
  endpoint->running = true;

out:
  endpoint->recovering = false;
  if (ret < 0) { device->bulk_recovery_failed = true; }
  return ret;
}

int xhci_bulk_close(struct xhci_bulk_endpoint_s *endpoint)
{
  struct xhci_device_s *device;
  struct xhci_s *xhci;
  struct xhci_event_s event;
  unsigned int state;
  int ret = 0;

  if (endpoint == NULL || endpoint->interrupt != NULL)
    {
      return -EINVAL;
    }
  device = endpoint->device;
  if (device == NULL || !xhci_device_owned(device) ||
      endpoint->id < 2u || endpoint->id >= 32u ||
      device->bulk[endpoint->id] != endpoint)
    {
      return -ENODEV;
    }
  xhci = device->controller;
  if (xhci->command_fault)
    {
      return -EIO;
    }
  if (endpoint->recovering)
    {
      return -EBUSY;
    }
  if (endpoint->recovery_failed || device->bulk_recovery_failed)
    {
      return -EUCLEAN;
    }
  if (!xhci->running || !xhci_device_path_ready(device) ||
      device->configuration == 0)
    {
      return -ENODEV;
    }
  state = xhci_bulk_state(endpoint);
  endpoint->running = false;
  if (state != 1u && state != 2u && state != 3u)
    {
      endpoint->recovery_failed = true;
      device->bulk_recovery_failed = true;
      return state == 0 ? -ENODEV : -ENOTSUP;
    }
  endpoint->recovering = true;
  endpoint->recovery_failed = true;
  if (state != 3u)
    {
      ret = xhci_command_target(
        xhci, 0,
        state == 1u ? XHCI_TRB_STOP_ENDPOINT : XHCI_TRB_RESET_ENDPOINT,
        device->slot_id, endpoint->id, false, &event);
      if (ret == 0)
        {
          ret = xhci_bulk_expect_state(endpoint, 3u);
        }
    }
  if (ret == 0)
    {
      ret = xhci_bulk_configure(endpoint, false);
    }
  if (ret == 0)
    {
      ret = xhci_bulk_expect_state(endpoint, 0u);
    }
  if (ret == 0)
    {
      if (endpoint->retained_data.size != 0 &&
          (endpoint->address & 128u) != 0)
        {
          xhci_invalidate(xhci, endpoint->retained_data.cpu,
                          endpoint->retained_data.size);
        }
      device->bulk[endpoint->id] = NULL;
      memset(endpoint, 0, sizeof(*endpoint));
      return 0;
    }
  endpoint->recovering = false;
  endpoint->recovery_failed = true;
  device->bulk_recovery_failed = true;
  return ret;
}

static int xhci_ep0_expect_stopped(struct xhci_device_s *device,
                                    bool check_dequeue)
{
  struct xhci_s *xhci = device->controller;
  uint32_t *output = device->workspace.device_context.cpu;
  uint32_t *ep = output + XHCI_CONTEXT_SIZE / sizeof(uint32_t);
  uint64_t dequeue;
  xhci_invalidate(xhci, output, device->workspace.device_context.size);
  dequeue = (uint64_t)ep[2] | ((uint64_t)ep[3] << 32);
  if ((ep[0] & 7u) != 3u ||
      (check_dequeue && dequeue != (device->workspace.ep0_ring.bus | 1u)))
    {
      xhci->command_fault = true;
      return -EIO;
    }
  return 0;
}

int xhci_device_clear_ep0_stall(struct xhci_device_s *device)
{
  struct xhci_s *xhci;
  struct xhci_device_s *tt;
  struct xhci_setup_s setup;
  struct xhci_event_s event;
  uint32_t *output;
  size_t transferred;
  int ret;

  if (device == NULL) { return -EINVAL; }
  if (!xhci_device_owned(device)) { return -ENODEV; }
  xhci = device->controller;
  if (xhci->command_fault) { return -EIO; }
  if (device->ep0_recovering) { return -EBUSY; }
  if (device->ep0_recovery_failed) { return -EUCLEAN; }
  if (device->ep0_running || !device->ep0_stalled) { return -EINVAL; }
  if (!xhci->running || device->bulk_recovery_failed ||
      (device->parent != NULL &&
       (!device->parent->hub_configured ||
        !xhci_device_path_ready(device->parent))))
    {
      return -ENODEV;
    }
  ret = xhci_prepare_tt_clear(device, 0, 0, &tt, &setup);
  if (ret < 0) { return ret; }
  output = device->workspace.device_context.cpu;
  xhci_invalidate(xhci, output, device->workspace.device_context.size);
  if ((output[XHCI_CONTEXT_SIZE / sizeof(uint32_t)] & 7u) != 2u)
    {
      device->ep0_recovery_failed = true;
      return -ENOTSUP;
    }
  device->ep0_recovering = true;
  device->ep0_recovery_failed = true;
  ret = xhci_command_target(xhci, 0, XHCI_TRB_RESET_ENDPOINT,
                             device->slot_id, 1u, false, &event);
  if (ret < 0) { goto out; }
  ret = xhci_ep0_expect_stopped(device, false);
  if (ret < 0) { goto out; }
  if (tt != NULL)
    {
      /* Control has Setup/Status and possibly Data transactions in both
       * directions. Clearing an unoccupied non-periodic TT buffer is a
       * defined no-op; do not infer which direction remains cached.
       */
      ret = xhci_device_control(tt, &setup, NULL, &transferred);
      if (ret < 0) { goto out; }
      setup.value |= 0x8000u;
      ret = xhci_device_control(tt, &setup, NULL, &transferred);
      if (ret < 0) { goto out; }
    }
  ret = xhci_command_target(xhci, device->workspace.ep0_ring.bus | 1u,
                             XHCI_TRB_SET_TR_DEQUEUE, device->slot_id, 1u,
                             false, &event);
  if (ret < 0) { goto out; }
  ret = xhci_ep0_expect_stopped(device, true);
  if (ret < 0) { goto out; }
  /* Set Dequeue success retires cached/partially executed old stages. The
   * endpoint stays Stopped until a new Setup is published and doorbelled.
   * Only now may its existing ring and failed data mapping be recycled.
   */
  memset(device->workspace.ep0_ring.cpu, 0, device->workspace.ep0_ring.size);
  device->ep0_index = 0;
  device->ep0_cycle = 1u;
  xhci_set_ep0_link_trb(device);
  xhci_flush(xhci, device->workspace.ep0_ring.cpu,
               device->workspace.ep0_ring.size);
  memset(&device->retained_data, 0, sizeof(device->retained_data));
  device->ep0_stalled = false;
  device->ep0_recovery_failed = false;
  device->ep0_running = true;

out:
  device->ep0_recovering = false;
  return ret;
}

int xhci_device_control(struct xhci_device_s *device,
                          const struct xhci_setup_s *setup,
                          const struct xhci_dma_buffer_s *data,
                          size_t *transferred)
{
  struct xhci_s *xhci;
  unsigned int slot_id;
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
  bool set_configuration;
  int ret;

  if (device == NULL || setup == NULL || transferred == NULL)
    {
      return -EINVAL;
    }

  *transferred = 0;
  xhci = device->controller;
  if (!xhci_device_owned(device))
    {
      return -ENODEV;
    }
  if (xhci->command_fault)
    {
      return -EIO;
    }
  if (!xhci->running || !xhci_device_path_ready(device))
    {
      return -ENODEV;
    }
  slot_id = device->slot_id;
  set_configuration = setup->request_type == 0 && setup->request == 9u;
  if (set_configuration &&
      (setup->index != 0 || setup->length != 0 || setup->value > 255u))
    {
      return -EINVAL;
    }
  if (xhci_has_children(device) &&
      (set_configuration ||
       (setup->request_type == 1u && setup->request == 11u)))
    {
      return -EBUSY;
    }
  if (xhci_has_bulk(device) &&
      ((set_configuration &&
        (setup->value == 0 || device->configuration != 0)) ||
       (setup->request_type == 1u && setup->request == 11u)))
    {
      /* Configuration/alternate changes reset USB endpoint state. This
       * initial API retires all bulk endpoints through slot close/Halt.
       */
      return -EBUSY;
    }
  if (setup->request_type == 2u &&
      (setup->request == 1u || setup->request == 3u) && setup->value == 0 &&
      (setup->index & ~0x8fu) == 0 && (setup->index & 15u) != 0 &&
      device->bulk[2u * (setup->index & 15u) +
                   ((setup->index & 0x80u) != 0)] != NULL)
    {
      struct xhci_bulk_endpoint_s *ep =
        device->bulk[2u * (setup->index & 15u) +
                       ((setup->index & 0x80u) != 0)];
      if (!ep->recovering || setup->request != 1u || setup->length != 0)
        {
          return -EBUSY;
        }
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
      {
        struct xhci_dma_buffer_s span = *data;
        span.size = length;
        if (xhci_dma_conflict(xhci, &span, false))
          {
            return -EINVAL;
          }
      }
    }
  else if (data != NULL && data->size != 0)
    {
      return -EINVAL;
    }

  direction_in = (setup->request_type & 0x80u) != 0;
  if (device->ep0_index >= device->ep0_count - 1u)
    {
      xhci_ep0_wrap(device, false);
    }

  first = &((struct xhci_trb_s *)device->workspace.ep0_ring.cpu)
             [device->ep0_index];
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

  setup_bus = xhci_ep0_queue(device, setup_parameter, 8u, setup_control, true);

  if (length > 0)
    {
      data_control = XHCI_TRB_TYPE(XHCI_TRB_DATA) | XHCI_TRB_CHAIN;
      if (direction_in)
        {
          data_control |= XHCI_TRB_DIR_IN | XHCI_TRB_ISP;
        }

      status = (uint32_t)(length & XHCI_TRB_LEN_MASK);
      data_bus = xhci_ep0_queue(device, data->bus, status, data_control, false);
    }

  status_control = XHCI_TRB_TYPE(XHCI_TRB_STATUS) | XHCI_TRB_IOC;
  if (length == 0 || !direction_in)
    {
      status_control |= XHCI_TRB_DIR_IN;
    }

  status_bus = xhci_ep0_queue(device, 0, 0, status_control, false);
  if (length != 0)
    {
      device->retained_data = *data;
      device->retained_data.size = length;
    }
  device->ep0_stalled = false;
  first->control ^= XHCI_TRB_CYCLE;
  xhci_flush(xhci, first, sizeof(*first));
  xhci_write32(xhci, xhci->db_base,
               (uintptr_t)slot_id * sizeof(uint32_t), 1u);

  for (attempt = 0; attempt < 2u; attempt++)
    {
      ret = xhci_wait_transfer_event(xhci, slot_id, 1u, &event);
      if (ret < 0)
        {
          break;
        }

      /* Do not accept an event left over from an earlier TD.  A short
       * data-stage event does not complete the control status handshake.
       */

      ret = -EIO;
      if ((event.control & (1u << 2)) != 0 ||
          (event.parameter != setup_bus && event.parameter != status_bus &&
           (length == 0 || event.parameter != data_bus)))
        {
          break;
        }

      if (event.completion_code == XHCI_COMPLETION_STALL)
        {
          device->ep0_stalled = true;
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
      if (set_configuration) { device->configuration = setup->value; }
      memset(&device->retained_data, 0, sizeof(device->retained_data));
      return 0;
    }

  /* Stop reuse after a failed or incomplete TD. Retain the data mapping
   * too; only explicit successful STALL recovery or slot/Halted retires it.
   */

  device->ep0_running = false;
  return ret;
}

int xhci_control_transfer(struct xhci_s *xhci, unsigned int slot_id,
                          const struct xhci_setup_s *setup,
                          const struct xhci_dma_buffer_s *data,
                          size_t *transferred)
{
  if (xhci == NULL || setup == NULL || transferred == NULL)
    {
      return -EINVAL;
    }
  *transferred = 0;
  if (!xhci->running || !xhci->default_device.ep0_running)
    {
      return -ENODEV;
    }
  if (slot_id == 0 || slot_id != xhci->default_device.slot_id)
    {
      return -EINVAL;
    }
  return xhci_device_control(&xhci->default_device, setup, data, transferred);
}
