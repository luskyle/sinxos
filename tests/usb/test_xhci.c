/****************************************************************************
 * tests/usb/test_xhci.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/usb/xhci.h"

#define FAKE_MMIO_BASE 0x100000u
#define FAKE_MMIO_SIZE 0x4000u
#define FAKE_BUS_OFFSET 0x400000000ull
#define FAKE_OP_OFFSET 0x20u
#define FAKE_RT_OFFSET 0x200u
#define FAKE_DB_OFFSET 0x100u
#define FAKE_SP_OFFSET (FAKE_OP_OFFSET + 0x400u)
#define FAKE_USBCMD_OFFSET (FAKE_OP_OFFSET + 0x00u)
#define FAKE_USBSTS_OFFSET (FAKE_OP_OFFSET + 0x04u)
#define FAKE_CONFIG_OFFSET (FAKE_OP_OFFSET + 0x38u)
#define FAKE_DCBAAP_OFFSET (FAKE_OP_OFFSET + 0x30u)
#define FAKE_CRCR_OFFSET (FAKE_OP_OFFSET + 0x18u)
#define FAKE_ERSTSZ_OFFSET (FAKE_RT_OFFSET + 0x28u)
#define FAKE_ERSTBA_OFFSET (FAKE_RT_OFFSET + 0x30u)
#define FAKE_ERDP_OFFSET (FAKE_RT_OFFSET + 0x38u)
#define FAKE_IMAN_OFFSET (FAKE_RT_OFFSET + 0x20u)
#define FAKE_DB0_OFFSET FAKE_DB_OFFSET

struct fake_bulk_s
{
  struct xhci_trb_s *ring;
  unsigned int consumer;
  unsigned int cycle;
  unsigned int host_toggle;
  unsigned int device_toggle;
  bool halted;
  bool stopped;
  bool tt_dirty;
  struct xhci_trb_s *pending;
  unsigned int pending_remaining;
};

struct fake_device_s
{
  bool enabled;
  uint32_t *output;
  struct xhci_trb_s *ring;
  unsigned int consumer;
  unsigned int cycle;
  struct fake_bulk_s bulk[32];
  bool control_partial;
  bool protocol_stall;
  unsigned int control_tt_dirty;
  unsigned int setup_count;
};

struct fake_ring_flush_s
{
  const void *base;
  unsigned int link;
  unsigned int full;
};

struct fake_controller_s
{
  uint32_t regs[FAKE_MMIO_SIZE / 4u];
  uint64_t elapsed_us;
  uint64_t reset_done_at;
  uint64_t port_reset_done_at;
  unsigned int doorbell_writes;
  unsigned int mmio_writes;
  unsigned int last_doorbell_offset;
  uint32_t last_doorbell_value;
  bool reset_pending;
  bool port_reset_pending;
  bool port_reset_stuck;
  bool running;
  bool fail_pagesize;
  bool fail_iman_read;
  bool drop_iman_write;
  bool consume_rings;
  bool halt_stuck;
  bool bad_completion;
  bool short_transfer;
  bool omit_control_status;
  bool transfer_stall;
  unsigned int control_stall_stage;
  bool control_event_data;
  unsigned int command_consumer;
  unsigned int command_cycle;
  struct fake_device_s devices[33];
  unsigned int command_fail_type;
  unsigned int command_omit_type;
  bool wrong_command_slot;
  unsigned int mismatch_command_type;
  unsigned int disable_commands;
  unsigned int evaluate_commands;
  unsigned int data_slot_override;
  unsigned int data_endpoint_override;
  unsigned int bulk_completion;
  unsigned int bulk_residual;
  bool bulk_event_data;
  bool defer_bulk;
  bool has_pending_bulk;
  /* Optional independent model checks for non-bulk Normal-TRB endpoints. */
  void (*endpoint_context_hook)(unsigned int slot, unsigned int id,
                                  const uint32_t *ep);
  bool (*normal_trb_hook)(unsigned int slot, unsigned int id,
                            struct xhci_trb_s *trb);
  bool (*endpoint_command_hook)(unsigned int type, unsigned int slot,
                                  unsigned int id, const struct xhci_trb_s *trb,
                                  bool failed);
  void (*control_setup_hook)(unsigned int slot, const struct xhci_trb_s *trb);
  bool (*control_in_hook)(unsigned int slot, const struct xhci_trb_s *trb);
  void (*control_out_hook)(unsigned int slot, const struct xhci_trb_s *trb);
  void (*bulk_payload_hook)(unsigned int slot, unsigned int id,
                              struct xhci_trb_s *trb);
  unsigned int late_bulk_bytes;
  struct xhci_device_s *bot_target;
  unsigned int class_reset_requests;
  unsigned int class_clear_requests;
  unsigned int payload_flushes;
  unsigned int payload_invalidates;
  struct xhci_bulk_endpoint_s *recovery_target;
  size_t recovery_retained;
  unsigned int recovery_steps;
  unsigned int recovery_fail_at;
  unsigned int recovery_fail_mode;
  unsigned int stop_endpoint_commands;
  unsigned int reset_endpoint_commands;
  unsigned int drop_endpoint_commands;
  unsigned int readd_endpoint_commands;
  unsigned int clear_halt_requests;
  unsigned int endpoint_status_requests;
  unsigned int clear_tt_requests;
  bool recovery_ring_initialized;
  struct xhci_trb_s recovery_ring_before[XHCI_DEFAULT_EP0_TRBS];
  const uint8_t *configuration;
  size_t configuration_length;
  unsigned int configuration_index;
  struct xhci_device_s *ep0_target;
  size_t ep0_retained;
  struct xhci_trb_s ep0_ring_before[XHCI_DEFAULT_EP0_TRBS];
  unsigned int ep0_steps;
  unsigned int ep0_fail_at;
  unsigned int ep0_fail_mode;
  unsigned int ep0_reset_commands;
  unsigned int ep0_dequeue_commands;
  unsigned int ep0_tt_requests;
  bool ep0_dequeued;
  bool ep0_initialized;
  unsigned int flush_sequence;
  struct fake_ring_flush_s flushes[16];
  unsigned int event_producer;
  unsigned int event_cycle;
  uint32_t scratchpad_count;
};

static struct fake_controller_s fake;
static struct xhci_s xhci;
static uint8_t bulk_payload[2][65536] __attribute__((aligned(65536)));
static void consume_command(void);
static void consume_control(unsigned int slot);
static void consume_bulk(unsigned int slot, unsigned int id);

static uint64_t fake_bus(const void *cpu)
{
  return (uint64_t)(uintptr_t)cpu + FAKE_BUS_OFFSET;
}

static void check_ep0_retained(void)
{
  struct xhci_device_s *device = fake.ep0_target;
  if (device && device->ep0_recovering)
    {
      assert(!device->ep0_running && device->retained_data.size == fake.ep0_retained);
      if (!fake.ep0_dequeued)
        {
          assert(!memcmp(device->workspace.ep0_ring.cpu, fake.ep0_ring_before,
                         sizeof(fake.ep0_ring_before)));
        }
    }
}

static bool ep0_recovery_point(void)
{
  if (fake.ep0_target && fake.ep0_target->ep0_recovering)
    {
      check_ep0_retained();
      fake.ep0_steps++;
      return fake.ep0_steps == fake.ep0_fail_at;
    }
  return false;
}

static struct fake_ring_flush_s *ring_flush(const void *base)
{
  for (unsigned int i = 0; i < 16u; i++)
    {
      if (fake.flushes[i].base == base || fake.flushes[i].base == NULL)
        {
          fake.flushes[i].base = base;
          return &fake.flushes[i];
        }
    }
  assert(0);
  return NULL;
}

static void fake_flush(void *arg, const void *address, size_t size)
{
  assert(arg == &fake);
  if (fake.ep0_target && fake.ep0_target->ep0_recovering &&
      address == fake.ep0_target->workspace.ep0_ring.cpu &&
      size == fake.ep0_target->workspace.ep0_ring.size)
    {
      uint32_t *output = fake.ep0_target->workspace.device_context.cpu;
      assert(fake.ep0_dequeued && fake.ep0_dequeue_commands && !fake.ep0_initialized);
      assert((output[8] & 7u) == 3u);
      assert(((uint64_t)output[10] | (uint64_t)output[11] << 32) ==
               (fake.ep0_target->workspace.ep0_ring.bus | 1u));
      assert(fake.ep0_target->retained_data.size == fake.ep0_retained);
      const struct xhci_trb_s *ring = address;
      for (unsigned int i = 0; i < fake.ep0_target->ep0_count - 1u; i++)
        { assert(!ring[i].parameter && !ring[i].status && !ring[i].control); }
      const struct xhci_trb_s *link = &ring[fake.ep0_target->ep0_count - 1u];
      assert(link->parameter == fake.ep0_target->workspace.ep0_ring.bus &&
             link->status == 0 && link->control == ((6u << 10) | 3u));
      fake.ep0_initialized = true;
    }
  if (address == bulk_payload[0] || address == bulk_payload[1])
    { fake.payload_flushes++; }
  if (fake.recovery_target && fake.recovery_target->recovering &&
      address == fake.recovery_target->ring.cpu &&
      size == fake.recovery_target->ring.size)
    {
      struct xhci_bulk_endpoint_s *ep = fake.recovery_target;
      assert((fake.devices[ep->device->slot_id].output[ep->id * 8u] & 7u) == 0);
      assert(fake.drop_endpoint_commands);
      assert(ep->retained_data.size == fake.recovery_retained);
      assert(!fake.recovery_ring_initialized);
      fake.recovery_ring_initialized = true;
    }
  fake.flush_sequence++;
  if (size == XHCI_DEFAULT_EP0_TRBS * XHCI_TRB_SIZE)
    {
      ring_flush(address)->full = fake.flush_sequence;
    }
  else if (size == sizeof(struct xhci_trb_s))
    {
      const struct xhci_trb_s *trb = address;
      if (((trb->control >> 10) & 0x3fu) == 6u)
        {
          const void *base = (void *)(uintptr_t)
            (trb->parameter - FAKE_BUS_OFFSET);
          ring_flush(base)->link = fake.flush_sequence;
        }
    }
}

static void fake_invalidate(void *arg, const void *address, size_t size)
{
  assert(arg == &fake && size != 0);
  check_ep0_retained();
  if (fake.recovery_target && fake.recovery_target->recovering)
    { assert(fake.recovery_target->retained_data.size == fake.recovery_retained); }
  if (address == bulk_payload[0] || address == bulk_payload[1])
    { fake.payload_invalidates++; }
}

static uint32_t fake_read_reg(unsigned int offset)
{
  return fake.regs[offset / 4u];
}

static void fake_write_reg(unsigned int offset, uint32_t value)
{
  fake.regs[offset / 4u] = value;
}

static void fake_update_port(void)
{
  unsigned int index = FAKE_SP_OFFSET / 4u;
  uint32_t value = fake.regs[index];

  if (!fake.port_reset_pending)
    {
      return;
    }

  if (!fake.port_reset_stuck && fake.elapsed_us >= fake.port_reset_done_at)
    {
      fake.port_reset_pending = false;
      value &= ~(1u << 4);
      value |= (1u << 1) | (1u << 17) | (1u << 19);
      fake.regs[index] = value;
    }
  else
    {
      value |= (1u << 4);
      value &= ~(1u << 1);
      fake.regs[index] = value;
    }
}

static uint32_t fake_read32(void *arg, uintptr_t address)
{
  unsigned int offset;
  uint32_t value;

  assert(arg == &fake);
  assert(address >= FAKE_MMIO_BASE);
  offset = (unsigned int)(address - FAKE_MMIO_BASE);
  assert(offset < FAKE_MMIO_SIZE && (offset & 3u) == 0);

  if (offset == FAKE_IMAN_OFFSET && fake.fail_iman_read)
    {
      return UINT32_MAX;
    }

  if (offset == FAKE_USBCMD_OFFSET)
    {
      value = fake_read_reg(offset);
      if (fake.reset_pending && fake.elapsed_us >= fake.reset_done_at)
        {
          fake.reset_pending = false;
          value &= ~(1u << 1);
          fake_write_reg(offset, value);
        }
      else if (fake.reset_pending)
        {
          value |= (1u << 1);
        }

      return value;
    }

  if (offset == FAKE_USBSTS_OFFSET)
    {
      value = fake_read_reg(offset) & ~(1u | (1u << 11));
      if (fake.reset_pending)
        {
          if (fake.elapsed_us >= fake.reset_done_at)
            {
              fake.reset_pending = false;
            }
          else
            {
              return value | 1u | (1u << 11);
            }
        }

      return fake.running ? value : value | 1u;
    }

  if (offset >= FAKE_SP_OFFSET && offset < FAKE_SP_OFFSET + 5u * 0x10u)
    {
      if (offset == FAKE_SP_OFFSET)
        {
          fake_update_port();
        }

      return fake_read_reg(offset);
    }

  return fake_read_reg(offset);
}

static void fake_write32(void *arg, uintptr_t address, uint32_t value)
{
  unsigned int offset;

  assert(arg == &fake);
  assert(address >= FAKE_MMIO_BASE);
  offset = (unsigned int)(address - FAKE_MMIO_BASE);
  assert(offset < FAKE_MMIO_SIZE && (offset & 3u) == 0);

  fake.mmio_writes++;
  if (offset == FAKE_USBCMD_OFFSET)
    {
      if ((value & (1u << 1)) != 0)
        {
          fake.reset_pending = true;
          fake.reset_done_at = fake.elapsed_us + 500u;
          fake.running = false;
          fake.command_consumer = 0;
          fake.command_cycle = 1u;
          fake.event_producer = 0;
          fake.event_cycle = 1u;
          memset(fake.devices, 0, sizeof(fake.devices));
          fake_write_reg(offset, value & ~1u);
        }
      else
        {
          if (!fake.halt_stuck)
            {
              fake.running = (value & 1u) != 0;
            }
          fake_write_reg(offset, value);
        }

      return;
    }

  if (offset >= FAKE_SP_OFFSET && offset < FAKE_SP_OFFSET + 5u * 0x10u)
    {
      if (offset == FAKE_SP_OFFSET && (value & (1u << 4)) != 0)
        {
          fake.port_reset_pending = true;
          fake.port_reset_done_at = fake.elapsed_us + 1000u;
          fake_write_reg(offset,
                         (fake_read_reg(offset) &
                          ((1u << 0) | (0xfu << 10))) |
                         (value & (1u << 9)) | (1u << 4));
          return;
        }

      {
        uint32_t current = fake_read_reg(offset);
        uint32_t state = current & ((1u << 0) | (1u << 1) | (0xfu << 10));
        uint32_t changes = (current & ((1u << 17) | (1u << 18) |
                                       (1u << 19) | (1u << 20))) & ~value;
        uint32_t controls = value & ((1u << 9) | (1u << 4));
        if ((value & (1u << 1)) != 0)
          {
            state &= ~(1u << 1);
          }

        fake_write_reg(offset, state | changes | controls);
      }

      return;
    }

  if (offset >= FAKE_DB_OFFSET && offset < FAKE_DB_OFFSET + 32u * 4u)
    {
      fake.doorbell_writes++;
      fake.last_doorbell_offset = offset - FAKE_DB_OFFSET;
      fake.last_doorbell_value = value;
      if (fake.consume_rings)
        {
          if (offset == FAKE_DB_OFFSET)
            {
              consume_command();
            }
          else
            {
              if (value == 1u)
                { consume_control((offset - FAKE_DB_OFFSET) / 4u); }
              else { consume_bulk((offset - FAKE_DB_OFFSET) / 4u, value); }
            }
        }

      return;
    }

  if (offset == FAKE_USBSTS_OFFSET)
    {
      fake_write_reg(offset, value);
      return;
    }

  if (offset == FAKE_IMAN_OFFSET)
    {
      uint32_t current = fake_read_reg(offset);
      uint32_t next = (current & ~3u) | (value & 2u);
      if ((value & 1u) == 0)
        {
          next |= current & 1u;
        }
      if (fake.drop_iman_write)
        {
          return;
        }
      fake_write_reg(offset, next);
      return;
    }

  fake_write_reg(offset, value);
}

static void fake_delay_us(void *arg, unsigned int microseconds)
{
  assert(arg == &fake);
  fake.elapsed_us += microseconds;
  /* A partially executed TD may progress without another doorbell. Stopping
   * it preserves that cached state; only Drop (or slot/Halt) retires it.
   */
  if (fake.running && fake.has_pending_bulk && !fake.defer_bulk)
    for (unsigned int slot = 1u; slot <= 32u; slot++)
      for (unsigned int id = 2u; id < 32u; id++)
        {
          struct fake_device_s *d = &fake.devices[slot];
          struct fake_bulk_s *b = &d->bulk[id];
          if (!d->enabled || !b->pending || !b->pending_remaining ||
              (d->output[id * 8u] & 7u) != 1u)
            { continue; }
          unsigned int length = b->pending->status & 0x1ffffu;
          uint8_t *bytes = (uint8_t *)(uintptr_t)
            (b->pending->parameter - FAKE_BUS_OFFSET);
          for (unsigned int i = length - b->pending_remaining; i < length; i++)
            {
              if (id & 1u) { bytes[i] = (uint8_t)(slot ^ id ^ i); }
              else if (!fake.bulk_payload_hook)
                { assert(bytes[i] == (uint8_t)(slot ^ id ^ i)); }
            }
          fake.late_bulk_bytes += b->pending_remaining;
          b->pending_remaining = 0;
        }
}

static uint64_t dcbaa[XHCI_DCBA_ENTRIES] __attribute__((aligned(64)));
static uint64_t scratchpad_array[32] __attribute__((aligned(64)));
static uint8_t scratchpad_pages[31u * XHCI_DEFAULT_PAGE_SIZE]
  __attribute__((aligned(XHCI_DEFAULT_PAGE_SIZE)));
static struct xhci_trb_s command_ring[XHCI_DEFAULT_COMMAND_TRBS]
  __attribute__((aligned(4096)));
static struct xhci_trb_s event_ring[XHCI_DEFAULT_EVENT_TRBS]
  __attribute__((aligned(4096)));
static struct xhci_erst_entry_s erst[1] __attribute__((aligned(64)));
static uint32_t input_context[XHCI_INPUT_CONTEXT_SIZE / 4u]
  __attribute__((aligned(64)));
static uint32_t device_context[XHCI_DEVICE_CONTEXT_SIZE / 4u]
  __attribute__((aligned(64)));
static struct xhci_trb_s ep0_ring[XHCI_DEFAULT_EP0_TRBS]
  __attribute__((aligned(4096)));
static uint8_t transfer_buffer[64] __attribute__((aligned(64)));

static struct xhci_trb_s *consume_trb(struct xhci_trb_s *ring,
                                     unsigned int count,
                                     unsigned int *consumer,
                                     unsigned int *cycle)
{
  struct xhci_trb_s *trb;
  unsigned int attempt;

  for (attempt = 0; attempt < 2; attempt++)
    {
      assert(*consumer < count);
      trb = &ring[*consumer];
      assert((trb->control & 1u) == *cycle);
      if (((trb->control >> 10) & 0x3fu) != 6u)
        {
          (*consumer)++;
          return trb;
        }

      assert(trb->parameter == fake_bus(ring));
      if ((trb->control & 2u) != 0)
        {
          *cycle ^= 1u;
        }

      *consumer = 0;
    }

  assert(0);
  return NULL;
}

static void emit_event(uint64_t parameter, unsigned int type,
                        unsigned int slot, unsigned int endpoint)
{
  struct xhci_trb_s *event = &event_ring[fake.event_producer];

  event->parameter = parameter + (fake.bad_completion ? 16u : 0u);
  event->status = 1u << 24;
  event->control = (type << 10) | (slot << 24) | (endpoint << 16) |
                   fake.event_cycle;
  fake.event_producer++;
  if (fake.event_producer == XHCI_DEFAULT_EVENT_TRBS)
    {
      fake.event_producer = 0;
      fake.event_cycle ^= 1u;
    }
}

static bool recovery_point(void)
{
  if (fake.recovery_target && fake.recovery_target->recovering)
    {
      fake.recovery_steps++;
      assert(!fake.recovery_target->running);
      assert(fake.recovery_target->retained_data.size == fake.recovery_retained);
      if (!fake.recovery_ring_initialized)
        {
          assert(!memcmp(fake.recovery_ring_before, fake.recovery_target->ring.cpu,
                         sizeof(fake.recovery_ring_before)));
        }
      return fake.recovery_fail_at == fake.recovery_steps;
    }
  return false;
}

static void consume_command(void)
{
  struct xhci_trb_s *trb =
    consume_trb(command_ring, XHCI_DEFAULT_COMMAND_TRBS,
                  &fake.command_consumer, &fake.command_cycle);
  unsigned int type = (trb->control >> 10) & 0x3fu;
  unsigned int slot = (trb->control >> 24) & 0xffu;
  unsigned int endpoint = (trb->control >> 16) & 31u;
  bool forced = recovery_point();
  bool ep0_forced = ep0_recovery_point();
  if (ep0_forced) { forced = true; }
  unsigned int fail_mode = ep0_forced ? fake.ep0_fail_mode : fake.recovery_fail_mode;
  bool failed = fake.command_fail_type == type ||
                (forced && fail_mode == 0);

  assert(type == 23u || type == 9u || type == 10u || type == 11u || type == 12u ||
         type == 13u || type == 14u || type == 15u || type == 16u);
  assert((type == 14u || type == 15u || type == 16u) ?
           endpoint >= 1u : endpoint == 0);
  if (type == 9u)
    {
      for (slot = 1; slot <= 32u && fake.devices[slot].enabled; slot++)
        {
        }
      assert(slot <= 32u);
      fake.devices[slot].enabled = true;
    }
  else if (type == 11u)
    {
      uint32_t *input = (uint32_t *)(uintptr_t)
        (trb->parameter - FAKE_BUS_OFFSET);
      uint32_t *ep0 = &input[2u * XHCI_CONTEXT_SIZE / 4u];
      uint64_t dequeue = (uint64_t)ep0[2] | ((uint64_t)ep0[3] << 32);

      assert(slot <= 32u && fake.devices[slot].enabled);
      fake.devices[slot].ring = (struct xhci_trb_s *)(uintptr_t)
        ((dequeue & ~0xfull) - FAKE_BUS_OFFSET);
      struct fake_ring_flush_s *flushed = ring_flush(fake.devices[slot].ring);
      assert(flushed->link != 0 && flushed->full > flushed->link);
      fake.devices[slot].cycle = dequeue & 1u;
      fake.devices[slot].consumer = 0;
      fake.devices[slot].output = (uint32_t *)(uintptr_t)
        (dcbaa[slot] - FAKE_BUS_OFFSET);
      memcpy(fake.devices[slot].output, &input[8], 64u);
      fake.devices[slot].output[3] = (slot + 16u) | (2u << 27);
      fake.devices[slot].output[8] = 1u; /* Address enables EP0. */
    }
  else if (type == 10u)
    {
      assert(slot <= 32u && fake.devices[slot].enabled);
      assert(xhci.slot_enabled[slot]);
      if (xhci.devices[slot] != NULL)
        {
          assert(dcbaa[slot] == fake_bus(fake.devices[slot].output));
          assert(xhci.devices[slot]->controller == &xhci);
        }
      fake.disable_commands++;
      if (!failed)
        {
          fake.devices[slot].enabled = false;
        }
    }
  else if (type == 13u)
    {
      uint32_t *input = (uint32_t *)(uintptr_t)
        (trb->parameter - FAKE_BUS_OFFSET);
      assert(slot <= 32u && fake.devices[slot].enabled);
      assert(input[0] == 0 && input[1] == 2u);
      for (unsigned int i = 8; i < 16; i++)
        {
          assert(input[i] == 0); /* Slot was not added to Evaluate. */
        }
      fake.evaluate_commands++;
      if (!failed)
        {
          fake.devices[slot].output[9] = input[17];
        }
    }
  else if (type == 12u)
    {
      uint32_t *input = (uint32_t *)(uintptr_t)
        (trb->parameter - FAKE_BUS_OFFSET);
      assert(slot <= 32u && fake.devices[slot].enabled);
      assert((input[1] & 1u) != 0 && !(input[1] & 2u));
      unsigned int last = 1u;
      for (unsigned int id = 2; id < 32u; id++)
        {
          if ((input[1] & (1u << id)) ||
              (fake.devices[slot].bulk[id].ring && !(input[0] & (1u << id))))
            { last = id; }
        }
      assert((input[8] >> 27) == last);
      if (input[1] == 1u && input[0] == 0)
        {
          assert(input[8] & (1u << 26));
        }
      for (unsigned int id = 1; id < 32u; id++)
        {
          uint32_t *ep = &input[(id + 1u) * 8u];
          if (input[0] & (1u << id))
            {
              assert(input[0] == (1u << id) && input[1] == 1u);
              assert(fake.recovery_target && fake.recovery_target->id == id);
              assert((fake.devices[slot].output[id * 8u] & 7u) == 3u);
              fake.drop_endpoint_commands++;
              if (!failed)
                {
                  fake.devices[slot].bulk[id].ring = NULL;
                  fake.devices[slot].bulk[id].pending = NULL;
                  fake.devices[slot].bulk[id].pending_remaining = 0;
                  if (!(forced && fake.recovery_fail_mode == 5u))
                    {
                      fake.devices[slot].output[id * 8u] =
                        forced && fake.recovery_fail_mode == 4u ? 3u : 0;
                    }
                }
              for (unsigned int i = 0; i < 8u; i++) { assert(ep[i] == 0); }
            }
          else if (input[1] & (1u << id))
            {
              struct fake_bulk_s *b = &fake.devices[slot].bulk[id];
              uint64_t dequeue = (uint64_t)ep[2] | ((uint64_t)ep[3] << 32);
              assert(!b->ring);
              if (fake.endpoint_context_hook)
                { fake.endpoint_context_hook(slot, id, ep); }
              else
                {
                  assert((id & 1u ? 6u : 2u) == ((ep[1] >> 3) & 7u));
                  assert(ep[0] == 0 && (ep[1] & 0xffffu) == ((id & 1u ? 6u : 2u) << 3 | 6u));
                  assert(ep[4] == ep[1] >> 16 && ep[5] == 0 && ep[6] == 0 && ep[7] == 0);
                }
              b->ring = (struct xhci_trb_s *)(uintptr_t)((dequeue & ~15ull) - FAKE_BUS_OFFSET);
              struct fake_ring_flush_s *f = ring_flush(b->ring);
              assert(f->link && f->full > f->link);
              b->cycle = dequeue & 1u; b->consumer = 0;
              if (fake.recovery_target && fake.recovery_target->recovering)
                {
                  fake.readd_endpoint_commands++;
                  assert(fake.clear_halt_requests && fake.endpoint_status_requests);
                  assert(!b->halted && b->device_toggle == 0 && !b->tt_dirty);
                  assert(fake.recovery_target->index == 0 && fake.recovery_target->cycle == 1u);
                }
              if (!failed)
                {
                  memcpy(&fake.devices[slot].output[id * 8u], ep, 32u);
                  fake.devices[slot].output[id * 8u] =
                    forced && fake.recovery_fail_mode == 4u ? 0 : 1u;
                  b->host_toggle = 0;
                }
            }
          else
            {
              for (unsigned int i = 0; i < 8u; i++) { assert(ep[i] == 0); }
            }
        }
      if (!failed)
        {
          memcpy(fake.devices[slot].output, &input[8], 12u);
        }
    }
  else if (fake.endpoint_command_hook && endpoint >= 2u &&
           (type == 14u || type == 15u || type == 16u) &&
           fake.endpoint_command_hook(type, slot, endpoint, trb, failed))
    {
      /* An independent periodic model handles Stop/Set Dequeue. */
    }
  else if (type == 14u && endpoint == 1u)
    {
      struct fake_device_s *device = &fake.devices[slot];
      assert(fake.ep0_target && fake.ep0_target->slot_id == slot &&
             fake.ep0_target->ep0_recovering);
      assert(trb->parameter == 0 && trb->status == 0 &&
             (trb->control & ((1u << 9) | (1u << 23))) == 0);
      assert((device->output[8] & 7u) == 2u && device->control_partial);
      fake.ep0_reset_commands++;
      if (!failed)
        {
          static const unsigned int bad_states[] = { 2u, 1u, 0, 4u };
          device->output[8] = forced && fail_mode >= 4u ?
                                bad_states[fail_mode - 4u] : 3u;
        }
      /* Reset alone must NOT retire a partially consumed control TD. */
    }
  else if (type == 16u)
    {
      struct fake_device_s *device = &fake.devices[slot];
      assert(endpoint == 1u && fake.ep0_target &&
             fake.ep0_target->slot_id == slot && fake.ep0_reset_commands == 1u);
      assert(trb->parameter == (fake_bus(device->ring) | 1u) && trb->status == 0);
      assert((device->output[8] & 7u) == 3u && !device->control_tt_dirty);
      fake.ep0_dequeue_commands++;
      if (!failed)
        {
          device->consumer = 0; device->cycle = 1u;
          device->control_partial = false;
          device->output[10] = trb->parameter;
          device->output[11] = trb->parameter >> 32;
          if (forced && fail_mode == 4u) { device->output[10] ^= 16u; }
          if (forced && fail_mode == 5u) { device->output[10] ^= 1u; }
          if (forced && fail_mode == 6u) { device->output[11] ^= 1u; }
          if (forced && fail_mode == 7u) { device->output[8] = 1u; }
          fake.ep0_dequeued = true;
        }
    }
  else if (type == 14u || type == 15u)
    {
      uint32_t *output = fake.devices[slot].output;
      assert(fake.recovery_target && fake.recovery_target->id == endpoint);
      assert(trb->parameter == 0 && trb->status == 0);
      assert((trb->control & ((1u << 9) | (1u << 23))) == 0); /* TSP/SP=0. */
      assert((output[endpoint * 8u] & 7u) == (type == 14u ? 2u : 1u));
      if (type == 14u) { fake.reset_endpoint_commands++; }
      else { fake.stop_endpoint_commands++; }
      if (!failed)
        {
          static const unsigned int bad_states[] = { 2u, 1u, 0, 4u, 5u, 6u, 7u };
          output[endpoint * 8u] = forced && fake.recovery_fail_mode >= 4u ?
                                   bad_states[fake.recovery_fail_mode - 4u] : 3u;
          if (type == 14u) { fake.devices[slot].bulk[endpoint].host_toggle = 0; }
          else
            {
              /* Stop produces a transfer event before its command event. */
              unsigned int index = fake.event_producer;
              emit_event(fake_bus(fake.devices[slot].bulk[endpoint].ring), 32u, slot, endpoint);
              event_ring[index].status = 27u << 24;
            }
        }
    }

  if (fake.command_omit_type == type || (forced && fail_mode == 3u))
    {
      return;
    }
  {
    unsigned int index = fake.event_producer;
    bool mismatch = fake.mismatch_command_type == 0 ||
                    fake.mismatch_command_type == type;
    bool bad = fake.bad_completion;
    fake.bad_completion = (bad && mismatch) ||
                          (forced && fail_mode == 1u);
    emit_event(fake_bus(trb), 33u,
                 (fake.wrong_command_slot && mismatch) ||
                 (forced && fail_mode == 2u) ?
                   (type == 9u ? 33u : slot + 1u) : slot, 0);
    fake.bad_completion = bad;
    if (failed)
      {
        event_ring[index].status = 19u << 24; /* Context State Error. */
      }
  }
}

static void consume_bulk(unsigned int slot, unsigned int id)
{
  struct fake_bulk_s *b = &fake.devices[slot].bulk[id];
  assert(fake.devices[slot].enabled && id >= 2u && id < 32u && b->ring);
  assert(!b->pending);
  assert(!b->tt_dirty && b->host_toggle == b->device_toggle);
  assert((fake.devices[slot].output[id * 8u] & 7u) == 1u ||
         (fake.normal_trb_hook &&
          (fake.devices[slot].output[id * 8u] & 7u) == 3u));
  struct xhci_trb_s *trb = consume_trb(b->ring, XHCI_DEFAULT_EP0_TRBS,
                                     &b->consumer, &b->cycle);
  unsigned int length = trb->status & 0x1ffffu;
  assert((trb->control & ~1u) == ((1u << 10) | (1u << 5) | (id & 1u ? 4u : 0)));
  assert((trb->status & ~0x1ffffu) == 0 && length <= 65536u);
  if (fake.normal_trb_hook && fake.normal_trb_hook(slot, id, trb)) { return; }
  assert((fake.devices[slot].output[id * 8u] & 7u) == 1u);
  if (length)
    {
      uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
      assert((trb->parameter & 65535u) + length <= 65536u);
      assert(id & 1u ? fake.payload_invalidates != 0 : fake.payload_flushes != 0);
      if (fake.bulk_payload_hook) { fake.bulk_payload_hook(slot, id, trb); }
      else
        for (unsigned int i = 0; i < (fake.defer_bulk ? length / 2u : length); i++)
          {
            if (id & 1u) { bytes[i] = (uint8_t)(slot ^ id ^ i); }
            else { assert(bytes[i] == (uint8_t)(slot ^ id ^ i)); }
          }
    }
  else { assert(trb->parameter == 0); }
  if (fake.defer_bulk)
    {
      assert(length >= 2u);
      b->pending = trb;
      b->pending_remaining = length - length / 2u;
      fake.has_pending_bulk = true;
      return;
    }
  unsigned int completion = fake.bulk_completion ? fake.bulk_completion :
                            b->halted ? 6u : 1u;
  if (completion == 6u || completion == 19u)
    {
      fake.devices[slot].output[id * 8u] = 2u;
      b->halted = completion == 6u;
      b->tt_dirty = xhci.devices[slot]->tt_slot != 0;
    }
  else
    {
      unsigned int packet = fake.devices[slot].output[id * 8u + 1u] >> 16;
      size_t actual = fake.bulk_residual <= length ? length - fake.bulk_residual : 0;
      unsigned int packets = actual == 0 ? 1u : (actual + packet - 1u) / packet;
      b->host_toggle ^= packets & 1u;
      b->device_toggle ^= packets & 1u;
    }
  if (!fake.omit_control_status)
    {
      unsigned int index = fake.event_producer;
      emit_event(fake_bus(trb), 32u, fake.data_slot_override ? fake.data_slot_override : slot,
                 fake.data_endpoint_override ? fake.data_endpoint_override : id);
      event_ring[index].status = (completion << 24) |
                                 fake.bulk_residual;
      if (fake.bulk_event_data) { event_ring[index].control |= 4u; }
    }
}

static void stall_control(unsigned int slot, unsigned int event_slot,
                            struct xhci_trb_s *trb)
{
  struct fake_device_s *device = &fake.devices[slot];
  unsigned int index = fake.event_producer;
  device->output[8] = 2u;
  device->control_partial = true;
  device->protocol_stall = true;
  device->control_tt_dirty = xhci.devices[slot]->tt_slot ? 3u : 0;
  emit_event(fake_bus(trb), 32u, event_slot,
               fake.data_endpoint_override ? fake.data_endpoint_override : 1u);
  event_ring[index].status = 6u << 24;
  if (fake.control_event_data) { event_ring[index].control |= 4u; }
}

static void consume_control(unsigned int slot)
{
  struct fake_device_s *device = &fake.devices[slot];
  assert((device->output[8] & 7u) == 1u || (device->output[8] & 7u) == 3u);
  assert(!device->control_partial && !device->control_tt_dirty);
  device->output[8] = 1u;
  device->protocol_stall = false; /* Accepted new Setup clears protocol STALL. */
  device->setup_count++;
  struct xhci_trb_s *trb =
    consume_trb(device->ring, XHCI_DEFAULT_EP0_TRBS,
                  &device->consumer, &device->cycle);
  if (fake.control_setup_hook) { fake.control_setup_hook(slot, trb); }
  unsigned int length = (unsigned int)(trb->parameter >> 48);
  bool in = (trb->parameter & 0x80u) != 0;
  unsigned int type = trb->parameter & 0xffu;
  unsigned int request = (trb->parameter >> 8) & 0xffu;
  unsigned int value = (trb->parameter >> 16) & 0xffffu;
  unsigned int target_index = (trb->parameter >> 32) & 0xffffu;
  if (fake.bot_target && type == 0x21u && request == 0xffu)
    {
      assert(slot == fake.bot_target->slot_id && value == 0 &&
             target_index == 9u && length == 0 &&
             fake.class_clear_requests == 2u * fake.class_reset_requests);
      for (unsigned int id = 2u; id < 32u; id++)
        if (fake.bot_target->bulk[id])
          {
            assert((device->output[id * 8u] & 7u) == 3u);
            assert(!fake.bot_target->bulk[id]->running);
          }
      fake.class_reset_requests++;
    }
  bool forced = recovery_point();
  bool ep0_forced = ep0_recovery_point();
  if (ep0_forced) { forced = true; }
  unsigned int fail_mode = ep0_forced ? fake.ep0_fail_mode : fake.recovery_fail_mode;
  struct xhci_bulk_endpoint_s *target =
    fake.recovery_target && fake.recovery_target->recovering ?
      fake.recovery_target : NULL;
  bool endpoint_status = target && type == 0x82u && request == 0;
  if (target)
    {
      struct fake_device_s *child = &fake.devices[target->device->slot_id];
      struct fake_bulk_s *b = &child->bulk[target->id];
      assert((child->output[target->id * 8u] & 7u) == 0);
      if (type == 0x23u && request == 8u)
        {
          assert(slot == target->device->tt_slot && length == 0);
          assert(target_index == (target->device->tt_multi ? target->device->tt_port : 1u));
          assert(value == ((target->address & 15u) |
                   ((child->output[3] & 0xffu) << 4) | 0x1000u |
                   ((target->address & 128u) ? 0x8000u : 0)));
          assert(xhci.devices[slot]->configuration != 0);
          fake.clear_tt_requests++;
          if (!(forced && fake.recovery_fail_mode == 0)) { b->tt_dirty = false; }
        }
      else if (type == 2u && request == 1u)
        {
          assert(slot == target->device->slot_id && length == 0 &&
                 value == 0 && target_index == target->address);
          assert(target->device->tt_slot == 0 || !b->tt_dirty);
          if (fake.bot_target)
            {
              assert(fake.bot_target == target->device &&
                     fake.class_reset_requests != 0 &&
                     fake.class_clear_requests < 2u * fake.class_reset_requests);
              assert((target->address & 128u) ==
                       (fake.class_clear_requests % 2u == 0 ? 128u : 0));
              fake.class_clear_requests++;
            }
          fake.clear_halt_requests++;
          if (!(forced && (fake.recovery_fail_mode == 0 || fake.recovery_fail_mode == 4u)))
            { b->halted = false; b->device_toggle = 0; }
        }
      else
        {
          assert(endpoint_status && slot == target->device->slot_id &&
                 length == 2u && value == 0 && target_index == target->address);
          fake.endpoint_status_requests++;
        }
    }
  if (fake.ep0_target && fake.ep0_target->ep0_recovering)
    {
      struct xhci_device_s *ep0 = fake.ep0_target;
      struct fake_device_s *child = &fake.devices[ep0->slot_id];
      unsigned int direction = (value & 0x8000u) ? 2u : 1u;
      assert(type == 0x23u && request == 8u && length == 0 &&
             slot == ep0->tt_slot && (child->output[8] & 7u) == 3u);
      assert(target_index == (ep0->tt_multi ? ep0->tt_port : 1u));
      assert((value & ~0x8000u) == ((child->output[3] & 0xffu) << 4));
      assert(child->control_tt_dirty & direction);
      fake.ep0_tt_requests++;
      if (!(forced && fail_mode == 0))
        { child->control_tt_dirty &= ~direction; }
    }
  unsigned int event_slot = fake.data_slot_override ?
                            fake.data_slot_override : slot;
  if (forced && fail_mode == 2u) { event_slot = slot + 1u; }

  assert(device->enabled);
  assert(((trb->control >> 10) & 0x3fu) == 2u);
  if (fake.transfer_stall && fake.control_stall_stage == 1u)
    {
      stall_control(slot, event_slot, trb);
      return;
    }
  if (length != 0)
    {
      trb = consume_trb(device->ring, XHCI_DEFAULT_EP0_TRBS,
                         &device->consumer, &device->cycle);
      assert(((trb->control >> 10) & 0x3fu) == 3u);
      assert(trb->status == length);
      if (fake.transfer_stall && fake.control_stall_stage == 2u)
        {
          stall_control(slot, event_slot, trb);
          return;
        }
      if (in)
        {
          uint8_t *bytes = (uint8_t *)(uintptr_t)
            (trb->parameter - FAKE_BUS_OFFSET);
          if (fake.control_in_hook && fake.control_in_hook(slot, trb))
            {
              /* An independent device model supplied the IN data. */
            }
          else if (fake.configuration && type == 0x80u && request == 6u &&
              (value >> 8) == 2u)
            {
              assert(target_index == 0 &&
                     (value & 0xffu) == fake.configuration_index &&
                     length <= fake.configuration_length);
              memcpy(bytes, fake.configuration, length);
            }
          else for (unsigned int i = 0; i < length; i++)
            {
              bytes[i] = endpoint_status ?
                (i == 0 ? fake.devices[slot].bulk[target->id].halted : 0) :
                (uint8_t)(slot ^ i);
            }
          if (endpoint_status && forced && fake.recovery_fail_mode == 4u)
            { bytes[1] = 1u; }
        }
      else if (fake.control_out_hook) { fake.control_out_hook(slot, trb); }
      if (fake.short_transfer)
        {
          unsigned int event_index = fake.event_producer;

          unsigned int residual = length >= 4u ? 4u : length;
          emit_event(fake_bus(trb), 32u, event_slot, 1u);
          event_ring[event_index].status = (13u << 24) | residual;
        }
      if (endpoint_status && forced && fake.recovery_fail_mode == 5u)
        {
          unsigned int index = fake.event_producer;
          emit_event(fake_bus(trb), 32u, slot, 1u);
          event_ring[index].status = (13u << 24) | 1u;
        }
    }

  trb = consume_trb(device->ring, XHCI_DEFAULT_EP0_TRBS,
                     &device->consumer, &device->cycle);
  assert(((trb->control >> 10) & 0x3fu) == 4u);
  if (!fake.omit_control_status && !(forced && fail_mode == 3u))
    {
      unsigned int index = fake.event_producer;
      bool bad = fake.bad_completion;
      fake.bad_completion = bad || (forced && fail_mode == 1u);
      if (fake.transfer_stall || (forced && fail_mode == 0))
        {
          stall_control(slot, event_slot, trb);
          fake.bad_completion = bad;
          return;
        }
      emit_event(fake_bus(trb), 32u, event_slot,
                   fake.data_endpoint_override ? fake.data_endpoint_override : 1u);
      fake.bad_completion = bad;
      if (fake.control_event_data) { event_ring[index].control |= 4u; }
    }
}

static void fake_reset(void)
{
  /* Discard an independent simulated controller, never a live device. */
  memset(&xhci, 0, sizeof(xhci));
  memset(&fake, 0, sizeof(fake));
  fake_write_reg(0x00, 0x01000020u);
  fake_write_reg(0x04, 0x05000420u);
  fake_write_reg(0x08, 0xfc000031u);
  fake_write_reg(0x10, 0x002841ebu);
  fake_write_reg(0x14, 0x00000100u);
  fake_write_reg(0x18, 0x00000200u);
  fake_write_reg(0x1c, 0x00000000u);
  fake_write_reg(0x28, 1u);
  fake_write_reg(FAKE_USBCMD_OFFSET, 1u);
  fake_write_reg(FAKE_USBSTS_OFFSET, 0u);
  fake_write_reg(FAKE_SP_OFFSET, 1u | (4u << 10));
  fake.running = true;
  fake.command_cycle = 1u;
  fake.event_cycle = 1u;
}

static void init_workspace(struct xhci_workspace_s *workspace)
{
  memset(workspace, 0, sizeof(*workspace));
  workspace->dcbaa.cpu = dcbaa;
  workspace->dcbaa.bus = fake_bus(dcbaa);
  workspace->dcbaa.size = sizeof(dcbaa);
  workspace->scratchpad_array.cpu = scratchpad_array;
  workspace->scratchpad_array.bus = fake_bus(scratchpad_array);
  workspace->scratchpad_array.size = sizeof(scratchpad_array);
  workspace->scratchpad_pages.cpu = scratchpad_pages;
  workspace->scratchpad_pages.bus = fake_bus(scratchpad_pages);
  workspace->scratchpad_pages.size = sizeof(scratchpad_pages);
  workspace->command_ring.cpu = command_ring;
  workspace->command_ring.bus = fake_bus(command_ring);
  workspace->command_ring.size = sizeof(command_ring);
  workspace->event_ring.cpu = event_ring;
  workspace->event_ring.bus = fake_bus(event_ring);
  workspace->event_ring.size = sizeof(event_ring);
  workspace->erst.cpu = erst;
  workspace->erst.bus = fake_bus(erst);
  workspace->erst.size = sizeof(erst);
  workspace->input_context.cpu = input_context;
  workspace->input_context.bus = fake_bus(input_context);
  workspace->input_context.size = sizeof(input_context);
  workspace->device_context.cpu = device_context;
  workspace->device_context.bus = fake_bus(device_context);
  workspace->device_context.size = sizeof(device_context);
  workspace->ep0_ring.cpu = ep0_ring;
  workspace->ep0_ring.bus = fake_bus(ep0_ring);
  workspace->ep0_ring.size = sizeof(ep0_ring);
}

static const struct xhci_io_s test_io =
{
  .read32 = fake_read32,
  .write32 = fake_write32,
  .delay_us = fake_delay_us,
  .flush_dcache = fake_flush,
  .invalidate_dcache = fake_invalidate,
  .arg = &fake,
};

static void check_initialize(void)
{
  struct xhci_workspace_s workspace;
  unsigned int i;

  fake_reset();
  init_workspace(&workspace);
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace,
                         FAKE_BUS_OFFSET) == 0);
  assert(xhci.running);
  assert(xhci.caplength == 0x20 && xhci.version == 0x0100);
  assert(xhci.max_slots == 32 && xhci.max_ports == 5);
  assert(xhci.max_interrupters == 4);
  assert(xhci.scratchpad_count == 31);
  assert(xhci.dboff == 0x100 && xhci.rtsoff == 0x200);
  assert(xhci.page_size == XHCI_DEFAULT_PAGE_SIZE);
  assert(xhci.usbcmd & 1u);
  assert((xhci.usbsts & 1u) == 0);

  assert(dcbaa[0] == fake_bus(scratchpad_array));
  for (i = 0; i < 31u; i++)
    {
      assert(scratchpad_array[i] ==
             fake_bus(scratchpad_pages) + i * XHCI_DEFAULT_PAGE_SIZE);
    }

  assert(erst[0].segment_base == fake_bus(event_ring));
  assert(erst[0].segment_size == XHCI_DEFAULT_EVENT_TRBS);
  assert(erst[0].reserved == 0);
  assert(command_ring[XHCI_DEFAULT_COMMAND_TRBS - 1u].parameter ==
         fake_bus(command_ring));
  assert((command_ring[XHCI_DEFAULT_COMMAND_TRBS - 1u].control &
          0x0000fc00u) == (6u << 10));
  assert((command_ring[XHCI_DEFAULT_COMMAND_TRBS - 1u].control & 3u) == 3u);

  assert((fake_read_reg(FAKE_CONFIG_OFFSET) & 0xffu) == 32u);
  assert(fake_read_reg(FAKE_DCBAAP_OFFSET) ==
         (uint32_t)fake_bus(dcbaa));
  assert(fake_read_reg(FAKE_DCBAAP_OFFSET + 4u) ==
         (uint32_t)(fake_bus(dcbaa) >> 32));
  assert((fake_read_reg(FAKE_CRCR_OFFSET) & 0x3fu) == 1u);
  assert((fake_read_reg(FAKE_CRCR_OFFSET) & ~0x3fu) ==
         ((uint32_t)fake_bus(command_ring) & ~0x3fu));
  assert(fake_read_reg(FAKE_ERSTSZ_OFFSET) == 1u);
  assert((fake_read_reg(FAKE_ERSTBA_OFFSET) & ~0x3fu) ==
         ((uint32_t)fake_bus(erst) & ~0x3fu));
  assert(fake_read_reg(FAKE_ERDP_OFFSET) ==
         ((uint32_t)fake_bus(event_ring) & ~0x3fu));
  assert(fake_read_reg(FAKE_OP_OFFSET + 0x14u) == 0);
}

static void check_ports(void)
{
  uint32_t value = 0;
  unsigned int port;

  assert(xhci_power_ports(&xhci) == 0);
  for (port = 1; port <= 5u; port++)
    {
      assert(xhci_port_read(&xhci, port, &value) == 0);
      assert((value & (1u << 9)) != 0);
    }

  assert(xhci_port_read(&xhci, 0, &value) == -EINVAL);
  assert(xhci_port_read(&xhci, 6, &value) == -EINVAL);
  assert(xhci_port_reset(&xhci, 2, &value) == -ENODEV);
  assert(xhci_port_reset(&xhci, 1, &value) == 0);
  assert((value & 1u) != 0 && (value & 2u) != 0);
  assert(((value >> 10) & 0xfu) == 4u);
  assert((value & (1u << 17)) != 0);

  assert(xhci_port_read(&xhci, 1, &value) == 0);
  assert((value & ((1u << 17) | (1u << 19))) == 0);
  assert((value & 2u) != 0);

  fake.port_reset_stuck = true;
  assert(xhci_port_reset(&xhci, 1, &value) == -ETIMEDOUT);
  fake.port_reset_stuck = false;
}

static void check_enable_slot(void)
{
  uint32_t control;
  unsigned int slot_id = 0;

  memset(event_ring, 0, sizeof(event_ring));
  event_ring[0].parameter = fake_bus(command_ring);
  event_ring[0].status = (1u << 24);
  event_ring[0].control = (33u << 10) | (9u << 24) | 1u;

  assert(xhci_enable_slot(&xhci, &slot_id) == 0);
  assert(slot_id == 9u);
  assert(fake.doorbell_writes == 1);
  assert(fake.last_doorbell_value == 0);

  control = command_ring[0].control;
  assert(((control >> 10) & 0x3fu) == 9u);
  assert((control & 0xffu) == 1u);
  assert(fake_read_reg(FAKE_ERDP_OFFSET) ==
         ((uint32_t)(fake_bus(event_ring) + 16u) | 8u));
  assert(fake_read_reg(FAKE_ERDP_OFFSET + 4u) ==
         (uint32_t)((fake_bus(event_ring) + 16u) >> 32));

  assert(xhci_enable_slot(&xhci, &slot_id) == -ETIMEDOUT);
}

static void check_interrupter(void)
{
  uint32_t value = fake_read_reg(FAKE_IMAN_OFFSET);
  assert(value == 0);

  assert(xhci_interrupter_enable(&xhci) == 0);
  assert((fake_read_reg(FAKE_IMAN_OFFSET) & 3u) == 2u);
  assert(xhci_interrupter_enable(&xhci) == 0);
  assert(xhci_interrupter_acknowledge(&xhci) == -EAGAIN);

  fake_write_reg(FAKE_IMAN_OFFSET, 3u);
  assert(xhci_interrupter_acknowledge(&xhci) == 0);
  assert(fake_read_reg(FAKE_IMAN_OFFSET) == 2u);

  assert(xhci_interrupter_disable(&xhci) == 0);
  assert((fake_read_reg(FAKE_IMAN_OFFSET) & 3u) == 0);
  assert(xhci_interrupter_acknowledge(&xhci) == -EAGAIN);

  fake.fail_iman_read = true;
  assert(xhci_interrupter_enable(&xhci) == -EIO);
  fake.fail_iman_read = false;

  fake.drop_iman_write = true;
  assert(xhci_interrupter_enable(&xhci) == -EIO);
  fake.drop_iman_write = false;
  assert(xhci_interrupter_enable(&xhci) == 0);
  fake_write_reg(FAKE_IMAN_OFFSET, 3u);
  fake.drop_iman_write = true;
  assert(xhci_interrupter_acknowledge(&xhci) == -EIO);
  fake.drop_iman_write = false;
  assert(xhci_interrupter_acknowledge(&xhci) == 0);

  assert(xhci_interrupter_enable(NULL) == -EINVAL);
  assert(xhci_interrupter_disable(NULL) == -EINVAL);
  assert(xhci_interrupter_acknowledge(NULL) == -EINVAL);

  struct xhci_s stopped = xhci;
  stopped.running = false;
  assert(xhci_interrupter_enable(&stopped) == -ENODEV);
  stopped = xhci;
  stopped.max_interrupters = 0;
  assert(xhci_interrupter_enable(&stopped) == -ENODEV);

  assert(xhci_stop(&xhci) == 0);
  assert(xhci_interrupter_enable(&xhci) == -ENODEV);
  assert(xhci_interrupter_disable(&xhci) == -ENODEV);
  assert(xhci_interrupter_acknowledge(&xhci) == -ENODEV);
}


static void preload_event(unsigned int index, uint32_t status,
                          uint32_t control, uint64_t parameter)
{
  event_ring[index].parameter = parameter;
  event_ring[index].status = status;
  event_ring[index].control = control;
}

static void check_address_and_control(void)
{
  struct xhci_workspace_s workspace;
  struct xhci_setup_s setup;
  struct xhci_dma_buffer_s data;
  uint32_t *slot;
  uint32_t *ep0;
  size_t transferred = 0;
  unsigned int i;
  uint64_t expected_setup;

  fake_reset();
  init_workspace(&workspace);
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace,
                         FAKE_BUS_OFFSET) == 0);

  setup.request_type = 0x80;
  setup.request = 6;
  setup.value = 0x0100;
  setup.index = 0;
  setup.length = 18;
  data.cpu = transfer_buffer;
  data.bus = fake_bus(transfer_buffer);
  data.size = sizeof(transfer_buffer);
  assert(xhci_control_transfer(&xhci, 9, &setup, &data, &transferred) ==
         -ENODEV);
  assert(xhci_address_device(&xhci, 0, 1, 3, 64) == -EINVAL);
  assert(xhci_address_device(&xhci, 33, 1, 3, 64) == -EINVAL);
  assert(xhci_address_device(&xhci, 9, 0, 3, 64) == -EINVAL);
  assert(xhci_address_device(&xhci, 9, 1, 0, 64) == -EINVAL);
  assert(xhci_address_device(&xhci, 9, 1, 3, 1024) == -EINVAL);

  xhci.slot_enabled[9] = true; /* Prior successful Enable Slot. */
  preload_event(0, 1u << 24, (33u << 10) | (9u << 24) | 1u,
                  fake_bus(command_ring));
  assert(xhci_address_device(&xhci, 9, 1, 3, 64) == 0);
  assert(xhci.default_device.ep0_running);
  assert(xhci_address_device(&xhci, 10, 1, 3, 64) == -EBUSY);
  assert(xhci_control_transfer(&xhci, 10, &setup, &data, &transferred) ==
         -EINVAL);

  assert(input_context[0] == 0);
  assert(input_context[1] == 3u);
  slot = &input_context[XHCI_CONTEXT_SIZE / 4u];
  ep0 = &input_context[2u * XHCI_CONTEXT_SIZE / 4u];
  assert(slot[0] == ((3u << 20) | (1u << 27)));
  assert(slot[1] == (1u << 16));
  assert(ep0[0] == 0);
  assert(ep0[1] == ((4u << 3) | (3u << 1) | (64u << 16)));
  assert(((uint64_t)ep0[2] | ((uint64_t)ep0[3] << 32)) ==
         (fake_bus(ep0_ring) | 1u));
  assert(ep0[4] == 8u);
  assert(dcbaa[9] == fake_bus(device_context));
  assert(((command_ring[0].control >> 10) & 0x3fu) == 11u);
  assert(((command_ring[0].control >> 24) & 0xffu) == 9u);
  assert((command_ring[0].control & 1u) == 1u);
  assert(command_ring[0].parameter == fake_bus(input_context));
  assert(fake.doorbell_writes == 1u);
  assert(fake.last_doorbell_offset == 0u);
  assert(fake.last_doorbell_value == 0u);
  assert((ep0_ring[XHCI_DEFAULT_EP0_TRBS - 1u].control &
          0x0000fc00u) == (6u << 10));
  assert((ep0_ring[XHCI_DEFAULT_EP0_TRBS - 1u].control & 3u) == 3u);

  for (i = 0; i < sizeof(transfer_buffer); i++)
    {
      transfer_buffer[i] = (uint8_t)(0xa0u + i);
    }

  preload_event(1, 1u << 24, (32u << 10) | (1u << 16) |
                (9u << 24) | 1u, fake_bus(&ep0_ring[2]));
  assert(xhci_control_transfer(&xhci, 9, &setup, &data, &transferred) == 0);
  assert(transferred == 18u);
  assert(transfer_buffer[0] == 0xa0 && transfer_buffer[17] == 0xb1);
  assert(fake.doorbell_writes == 2u);
  assert(fake.last_doorbell_offset == 9u * 4u);
  assert(fake.last_doorbell_value == 1u);

  expected_setup = (uint64_t)setup.request_type |
                   ((uint64_t)setup.request << 8) |
                   ((uint64_t)setup.value << 16) |
                   ((uint64_t)setup.index << 32) |
                   ((uint64_t)setup.length << 48);
  assert(ep0_ring[0].parameter == expected_setup);
  assert(ep0_ring[0].status == 8u);
  assert(((ep0_ring[0].control >> 10) & 0x3fu) == 2u);
  assert((ep0_ring[0].control & (1u << 6)) != 0);
  assert((ep0_ring[0].control & (1u << 4)) != 0);
  assert((ep0_ring[0].control & (3u << 16)) == (3u << 16));
  assert((ep0_ring[0].control & 1u) == 1u);
  assert(ep0_ring[1].parameter == fake_bus(transfer_buffer));
  assert(ep0_ring[1].status == 18u);
  assert(((ep0_ring[1].control >> 10) & 0x3fu) == 3u);
  assert((ep0_ring[1].control & ((1u << 16) | (1u << 2) | (1u << 4))) ==
         ((1u << 16) | (1u << 2) | (1u << 4)));
  assert(((ep0_ring[2].control >> 10) & 0x3fu) == 4u);
  assert((ep0_ring[2].control & (1u << 5)) != 0);
  assert((ep0_ring[2].control & (1u << 16)) == 0);
  assert(fake_read_reg(FAKE_ERDP_OFFSET) ==
         ((uint32_t)(fake_bus(event_ring) + 32u) | 8u));

  preload_event(2, (13u << 24) | 4u, (32u << 10) | (1u << 16) |
                (9u << 24) | 1u, fake_bus(&ep0_ring[4]));
  preload_event(3, 1u << 24, (32u << 10) | (1u << 16) |
                (9u << 24) | 1u, fake_bus(&ep0_ring[5]));
  setup.value = 0x0200;
  setup.length = 9;
  assert(xhci_control_transfer(&xhci, 9, &setup, &data, &transferred) == 0);
  assert(transferred == 5u);
  expected_setup = (uint64_t)setup.request_type |
                   ((uint64_t)setup.request << 8) |
                   ((uint64_t)setup.value << 16) |
                   ((uint64_t)setup.index << 32) |
                   ((uint64_t)setup.length << 48);
  assert(ep0_ring[3].parameter == expected_setup);

  preload_event(4, 1u << 24, (32u << 10) | (1u << 16) |
                (9u << 24) | 1u, fake_bus(&ep0_ring[7]));
  memset(&setup, 0, sizeof(setup));
  setup.request = 9;
  setup.value = 1;
  assert(xhci_control_transfer(&xhci, 9, &setup, NULL, &transferred) == 0);
  assert(transferred == 0);
  assert(((ep0_ring[6].control >> 10) & 0x3fu) == 2u);
  assert(((ep0_ring[7].control >> 10) & 0x3fu) == 4u);
  assert((ep0_ring[7].control & (1u << 16)) != 0);

  setup.request_type = 0x80;
  setup.request = 6;
  setup.value = 0x0100;
  setup.length = 18;
  setup.length = 32;
  assert(xhci_control_transfer(&xhci, 9, &setup, NULL, &transferred) ==
         -EINVAL);
  assert(xhci_control_transfer(&xhci, 0, &setup, &data, &transferred) ==
         -EINVAL);
  data.bus = 0x1fff0u;
  assert(xhci_control_transfer(&xhci, 9, &setup, &data, &transferred) ==
         -ENOTSUP);
  data.bus = fake_bus(transfer_buffer);
  setup.length = 18;
  preload_event(5, (6u << 24), (32u << 10) | (1u << 16) |
                (9u << 24) | 1u, fake_bus(&ep0_ring[9]));
  assert(xhci_control_transfer(&xhci, 9, &setup, &data, &transferred) ==
         -EPIPE);
  assert(transferred == 0 && !xhci.default_device.ep0_running);
  assert(xhci_control_transfer(&xhci, 9, &setup, &data, &transferred) ==
         -ENODEV);
}

static void check_bad_inputs(void)
{
  struct xhci_workspace_s workspace;
  struct xhci_io_s io = test_io;

  fake_reset();
  init_workspace(&workspace);
  assert(xhci_initialize(NULL, FAKE_MMIO_BASE, &io, &workspace, 0) == -EINVAL);
  assert(xhci_initialize(&xhci, 0, &io, &workspace, 0) == -EINVAL);
  io.read32 = NULL;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -EINVAL);
  io = test_io;

  workspace.command_ring.size = 16u;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -EINVAL);
  init_workspace(&workspace);

  workspace.scratchpad_pages.size = 31u * XHCI_DEFAULT_PAGE_SIZE - 1u;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -EINVAL);
  init_workspace(&workspace);

  workspace.event_ring.bus += 8u;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -EINVAL);
  init_workspace(&workspace);

  fake.fail_pagesize = true;
  fake_write_reg(0x28, 0u);
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -ENOTSUP);
  fake.fail_pagesize = false;

  fake_write_reg(0x28, 1u);
  fake_write_reg(0x10, fake_read_reg(0x10) | 4u);
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -ENOTSUP);
  fake_write_reg(0x10, fake_read_reg(0x10) & ~4u);

  workspace.command_ring.size++;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -EINVAL);
  init_workspace(&workspace);
  workspace.command_ring.bus = 0xffc0u;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -EINVAL);
  init_workspace(&workspace);
  workspace.input_context.bus = UINT64_MAX - 63u;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &io, &workspace, 0) ==
         -EINVAL);
}

static void check_dma_width(void)
{
  struct xhci_workspace_s workspace;
  struct xhci_dma_buffer_s *buffers[] =
    {
      &workspace.dcbaa, &workspace.scratchpad_array,
      &workspace.scratchpad_pages, &workspace.command_ring,
      &workspace.event_ring, &workspace.erst, &workspace.input_context,
      &workspace.device_context, &workspace.ep0_ring
    };
  unsigned int index;
  unsigned int high;

  for (high = 0; high < sizeof(buffers) / sizeof(buffers[0]); high++)
    {
      fake_reset();
      fake_write_reg(0x10, fake_read_reg(0x10) & ~1u);
      init_workspace(&workspace);
      for (index = 0; index < sizeof(buffers) / sizeof(buffers[0]); index++)
        {
          buffers[index]->bus = 0x10000u + index * 0x40000u;
        }

      buffers[high]->bus += 0x100000000ull;
      assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace,
                             0) == -ENOTSUP);
      assert(!fake.reset_pending);
    }

  buffers[high - 1u]->bus -= 0x100000000ull;
  workspace.dcbaa.bus = 0xffffffc0u;
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace, 0) ==
         -ENOTSUP);
}

static void check_transfer_failures(void)
{
  struct xhci_workspace_s workspace;
  struct xhci_dma_buffer_s data =
    { transfer_buffer, 0, sizeof(transfer_buffer) };
  struct xhci_setup_s setup = { .request_type = 0x80u, .length = 18u };
  size_t transferred;
  unsigned int slot;
  unsigned int mode;

  data.bus = fake_bus(transfer_buffer);
  for (mode = 0; mode < 4u; mode++)
    {
      fake_reset();
      init_workspace(&workspace);
      assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace,
                             FAKE_BUS_OFFSET) == 0);
      fake.consume_rings = true;
      assert(xhci_enable_slot(&xhci, &slot) == 0);
      if (mode == 3u)
        {
          fake.bad_completion = true;
          assert(xhci_address_device(&xhci, slot, 1u, 3u, 64u) == -EIO);
          assert(!xhci.default_device.ep0_running);
          assert(xhci_address_device(&xhci, slot, 1u, 3u, 64u) == -EIO);
          continue;
        }

      assert(xhci_address_device(&xhci, slot, 1u, 3u, 64u) == 0);
      if (mode == 0u)
        {
          fake.short_transfer = true;
          assert(xhci_control_transfer(&xhci, slot, &setup, &data,
                                       &transferred) == 0);
          assert(transferred == 14u);
          assert(xhci.event_index == 4u);
          fake.short_transfer = false;
          assert(xhci_control_transfer(&xhci, slot, &setup, &data,
                                       &transferred) == 0);
          assert(transferred == 18u);
        }
      else
        {
          fake.bad_completion = mode == 1u;
          fake.short_transfer = mode == 2u;
          fake.omit_control_status = mode == 2u;
          assert(xhci_control_transfer(&xhci, slot, &setup, &data,
                                       &transferred) ==
                 (mode == 1u ? -EIO : -ETIMEDOUT));
          assert(transferred == 0 && !xhci.default_device.ep0_running);
          assert(xhci_control_transfer(&xhci, slot, &setup, &data,
                                       &transferred) == -ENODEV);
        }
    }
}

static void check_ring_lifetimes(void)
{
  struct xhci_workspace_s workspace;
  struct xhci_dma_buffer_s data;
  struct xhci_setup_s setup = { 0 };
  size_t transferred;
  unsigned int attempt;
  unsigned int slot;

  fake_reset();
  init_workspace(&workspace);
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace,
                         FAKE_BUS_OFFSET) == 0);
  fake.consume_rings = true;
  for (attempt = 0; attempt < 257u; attempt++)
    {
      assert(xhci_noop(&xhci) == 0);
    }

  assert(xhci_enable_slot(&xhci, &slot) == 0 && slot == 1u);
  assert(xhci_address_device(&xhci, slot, 1u, 3u, 64u) == 0);
  data.cpu = transfer_buffer;
  data.bus = fake_bus(transfer_buffer);
  data.size = sizeof(transfer_buffer);
  for (attempt = 0; attempt < 200u; attempt++)
    {
      setup.request_type = 0x80u;
      setup.length = (attempt % 3u) == 0 ? 0u : 18u;
      assert(xhci_control_transfer(&xhci, slot, &setup,
                                   setup.length == 0 ? NULL : &data,
                                   &transferred) == 0);
      assert(transferred == setup.length);
    }

  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT && xhci.running);
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !xhci.running && !xhci.default_device.ep0_running);
  assert(xhci.usbsts & 1u);
  assert(xhci_noop(&xhci) == -ENODEV);
  assert(xhci_stop(&xhci) == 0);
}

static struct xhci_device_s devices[8];
static uint32_t device_contexts[8][XHCI_DEVICE_CONTEXT_SIZE / 4u]
  __attribute__((aligned(64)));
static struct test_ring_s
{
  struct xhci_trb_s trbs[XHCI_DEFAULT_EP0_TRBS];
} device_rings[8] __attribute__((aligned(65536)));
static uint8_t device_data[8][64] __attribute__((aligned(64)));

static void init_device_workspace(unsigned int i,
                                   struct xhci_device_workspace_s *w)
{
  w->device_context = (struct xhci_dma_buffer_s)
    { device_contexts[i], fake_bus(device_contexts[i]),
      sizeof(device_contexts[i]) };
  w->ep0_ring = (struct xhci_dma_buffer_s)
    { device_rings[i].trbs, fake_bus(device_rings[i].trbs),
      sizeof(device_rings[i].trbs) };
}

static void start_devices(void)
{
  struct xhci_workspace_s workspace;
  fake_reset();
  memset(devices, 0, sizeof(devices));
  init_workspace(&workspace);
  assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace,
                         FAKE_BUS_OFFSET) == 0);
  fake.consume_rings = true;
}

static void transfer_device(struct xhci_device_s *device, unsigned int i,
                              unsigned int round)
{
  struct xhci_setup_s setup =
    { .request_type = 0x80u, .request = 6u, .length = 18u };
  struct xhci_dma_buffer_s data =
    { device_data[i], fake_bus(device_data[i]), sizeof(device_data[i]) };
  size_t transferred = 99u;
  size_t expected;

  setup.length = round % 3u == 0 ? 0u : (round % 3u == 1 ? 18u : 63u);
  fake.short_transfer = round % 5u == 0 && setup.length != 0;
  expected = setup.length - (fake.short_transfer ? 4u : 0u);
  memset(device_data[i], 0xcc, sizeof(device_data[i]));
  assert(xhci_device_control(device, &setup,
                              setup.length ? &data : NULL,
                              &transferred) == 0);
  assert(transferred == expected);
  for (size_t j = 0; j < expected; j++)
    {
      assert(device_data[i][j] == (uint8_t)(device->slot_id ^ j));
    }
  fake.short_transfer = false;
}

static void check_multiple_devices(void)
{
  struct xhci_device_workspace_s w[3];
  struct xhci_device_s copy;
  struct xhci_setup_s setup = { 0 };
  size_t transferred;
  unsigned int slot;
  unsigned int writes;
  uint32_t ep0_saved[8];

  start_devices();
  assert(xhci_enable_slot(&xhci, &slot) == 0 && slot == 1u);
  assert(xhci_address_device(&xhci, slot, 1u, 3u, 64u) == 0);
  for (unsigned int i = 0; i < 2; i++)
    {
      init_device_workspace(i, &w[i]);
      assert(xhci_device_open(&xhci, &devices[i], &w[i], i + 2u,
                               i ? 1u : 4u, i ? 8u : 512u) == 0);
      assert(devices[i].slot_id == i + 2u);
      assert(dcbaa[i + 2u] == fake_bus(device_contexts[i]));
    }
  for (unsigned int round = 0; round < 640u; round++)
    {
      transfer_device(&xhci.default_device, 2u, round);
      transfer_device(&devices[0], 0u, round + 1u);
      transfer_device(&devices[1], 1u, round + 2u);
      if (round == 5u)
        {
          memcpy(ep0_saved, &device_contexts[1][8], sizeof(ep0_saved));
          assert(xhci_device_update_ep0_packet(&devices[1], 64u) == 0);
          assert((device_contexts[1][9] >> 16) == 64u);
          ep0_saved[1] = (ep0_saved[1] & 0xffffu) | (64u << 16);
          assert(memcmp(ep0_saved, &device_contexts[1][8],
                          sizeof(ep0_saved)) == 0);
          writes = fake.doorbell_writes;
          assert(xhci_device_update_ep0_packet(&devices[1], 64u) == 0);
          assert(xhci_device_update_ep0_packet(&devices[1], 512u) == -EINVAL);
          assert(fake.doorbell_writes == writes);
        }
      assert(xhci_noop(&xhci) == 0);
    }
  copy = devices[0];
  writes = fake.doorbell_writes;
  assert(xhci_device_close(&copy) == -ENODEV);
  assert(xhci_device_control(&copy, &setup, NULL, &transferred) == -ENODEV);
  assert(xhci_device_update_ep0_packet(&copy, 512u) == -ENODEV);
  assert(fake.doorbell_writes == writes);
  assert(xhci_device_close(&devices[0]) == 0);
  assert(dcbaa[2] == 0 && devices[0].controller == NULL);
  assert(xhci_device_close(&devices[0]) == -ENODEV);
  transfer_device(&devices[1], 1u, 3u);
  assert(xhci_device_open(&xhci, &devices[0], &w[0], 4u, 3u, 64u) == 0);
  assert(devices[0].slot_id == 2u);
  transfer_device(&devices[0], 0u, 4u);
  transfer_device(&xhci.default_device, 2u, 4u);
  assert(xhci_device_close(&devices[1]) == 0);
  assert(xhci_device_close(&devices[0]) == 0);
  assert(xhci_disable_slot(&xhci, slot) == 0);
  assert(fake.disable_commands == 4u && fake.evaluate_commands == 1u);
  assert(xhci_noop(&xhci) == 0);
  assert(xhci_stop(&xhci) == 0);
}

static void check_device_rejections(void)
{
  struct xhci_device_workspace_s valid;
  struct xhci_device_workspace_s bad;
  struct xhci_setup_s setup = { .request_type = 0x80u, .length = 8u };
  struct xhci_dma_buffer_s data;
  size_t transferred;
  unsigned int writes;

  start_devices();
  init_device_workspace(0u, &valid);
  memset(device_contexts[0], 0xa5, sizeof(device_contexts[0]));
  for (unsigned int mode = 0; mode < 14u; mode++)
    {
      bad = valid;
      switch (mode)
        {
          case 0: bad.device_context.size = 64u; break;
          case 1: bad.device_context.cpu = NULL; break;
          case 2: bad.device_context.cpu = (void *)1u; break;
          case 3: bad.device_context.bus++; break;
          case 4: bad.device_context.bus = UINT64_MAX - 63u; break;
          case 5: bad.device_context.cpu = (void *)(UINTPTR_MAX - 63u); break;
          case 6: bad.ep0_ring.bus = 0xffc0u; break;
          case 7: bad.ep0_ring.size++; break;
          case 8: bad.ep0_ring.cpu = bad.device_context.cpu; break;
          case 9: bad.ep0_ring.bus = bad.device_context.bus; break;
          case 10: bad.device_context.cpu = device_context; break;
          case 11: bad.device_context.bus = fake_bus(device_context); break;
          case 12: bad.ep0_ring.cpu = command_ring; break;
          case 13: bad.ep0_ring.bus = fake_bus(event_ring); break;
        }
      writes = fake.doorbell_writes;
      assert(xhci_device_open(&xhci, &devices[0], &bad, 2u, 3u, 64u) ==
             -EINVAL);
      assert(devices[0].controller == NULL);
      assert(fake.doorbell_writes == writes);
      for (size_t j = 0; j < sizeof(device_contexts[0]) / 4u; j++)
        {
          assert(device_contexts[0][j] == 0xa5a5a5a5u);
        }
    }
  assert(xhci_device_open(&xhci, &devices[0], &valid, 2u, 3u, 8u) == -EINVAL);
  assert(xhci_device_open(&xhci, &devices[0], &valid, 2u, 2u, 64u) == -EINVAL);
  assert(xhci_device_open(&xhci, &devices[0], &valid, 2u, 4u, 64u) == -EINVAL);
  assert(xhci_device_open(&xhci, &devices[0], &valid, 0u, 3u, 64u) == -EINVAL);
  assert(xhci_device_open(&xhci, &devices[0], &valid, 2u, 3u, 64u) == 0);
  writes = fake.doorbell_writes;
  assert(xhci_device_open(&xhci, &devices[1], &valid, 3u, 3u, 64u) == -EINVAL);
  init_device_workspace(1u, &bad);
  assert(xhci_device_open(&xhci, &devices[1], &bad, 2u, 3u, 64u) == -EBUSY);
  data = valid.device_context;
  assert(xhci_device_control(&devices[0], &setup, &data, &transferred) ==
         -EINVAL);
  data = xhci.workspace.input_context;
  assert(xhci_device_control(&devices[0], &setup, &data, &transferred) ==
         -EINVAL);
  data = valid.ep0_ring;
  assert(xhci_device_control(&devices[0], &setup, &data, &transferred) ==
         -EINVAL);
  assert(fake.doorbell_writes == writes);
  assert(xhci_stop(&xhci) == 0);

  /* The complete new-device DMA spans must fit a 32-bit-only controller. */
  for (unsigned int mode = 0; mode < 2; mode++)
    {
      struct xhci_workspace_s workspace;

      fake_reset();
      memset(devices, 0, sizeof(devices));
      init_workspace(&workspace);
      workspace.dcbaa.bus = 0x10000u;
      workspace.command_ring.bus = 0x20000u;
      workspace.event_ring.bus = 0x30000u;
      workspace.erst.bus = 0x40000u;
      workspace.input_context.bus = 0x50000u;
      workspace.device_context.bus = 0x60000u;
      workspace.ep0_ring.bus = 0x70000u;
      workspace.scratchpad_array.bus = 0x80000u;
      workspace.scratchpad_pages.bus = 0x90000u;
      fake_write_reg(0x10, fake_read_reg(0x10) & ~1u);
      assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace, 0) == 0);
      init_device_workspace(0u, &bad);
      bad.device_context.bus = mode ? 0x100000u : 0xffffffc0u;
      bad.ep0_ring.bus = mode ? 0x100000000ull : 0x110000u;
      writes = fake.doorbell_writes;
      assert(xhci_device_open(&xhci, &devices[0], &bad, 2u, 3u, 64u) ==
             -ENOTSUP);
      assert(fake.doorbell_writes == writes);
      assert(xhci_stop(&xhci) == 0);
    }
}

static void check_workspace_aliases(void)
{
  struct xhci_workspace_s w;
  struct xhci_dma_buffer_s *buffers[] =
    { &w.dcbaa, &w.command_ring, &w.event_ring, &w.erst,
      &w.input_context, &w.scratchpad_array, &w.scratchpad_pages,
      &w.device_context, &w.ep0_ring };

  for (unsigned int a = 0; a < 9u; a++)
    {
      for (unsigned int b = a + 1u; b < 9u; b++)
        {
          for (unsigned int bus_alias = 0; bus_alias < 2; bus_alias++)
            {
              fake_reset();
              init_workspace(&w);
              if (bus_alias)
                {
                  buffers[a]->bus = buffers[b]->bus;
                }
              else
                {
                  buffers[a]->cpu = buffers[b]->cpu;
                }
              assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &w, 0)
                       == -EINVAL);
              assert(fake.mmio_writes == 0 && fake.elapsed_us == 0);
            }
        }
    }
}

static void check_command_quarantine(void)
{
  static const unsigned int types[] = { 9u, 11u, 13u, 10u, 23u };
  struct xhci_device_workspace_s w;
  struct xhci_workspace_s workspace;
  struct xhci_device_s saved;
  uint64_t pointer;
  unsigned int writes;
  int ret;

  for (unsigned int op = 0; op < 5u; op++)
    {
      for (unsigned int mode = 0; mode < 4u; mode++)
        {
          start_devices();
          init_device_workspace(0u, &w);
          if (op >= 2u)
            {
              assert(xhci_device_open(&xhci, &devices[0], &w, 2u, 1u, 8u) == 0);
            }
          fake.bad_completion = mode == 0u;
          fake.wrong_command_slot = mode == 1u;
          fake.command_fail_type = mode == 2u ? types[op] : 0;
          fake.command_omit_type = mode == 3u ? types[op] : 0;
          if (op == 0u || op == 1u)
            {
              if (op == 1u)
                {
                  fake.bad_completion = false;
                  fake.wrong_command_slot = false;
                  fake.command_fail_type = 0;
                  fake.command_omit_type = 0;
                  unsigned int slot;
                  assert(xhci_enable_slot(&xhci, &slot) == 0);
                  fake.bad_completion = mode == 0u;
                  fake.wrong_command_slot = mode == 1u;
                  fake.command_fail_type = mode == 2u ? 11u : 0;
                  fake.command_omit_type = mode == 3u ? 11u : 0;
                  ret = xhci_address_device(&xhci, slot, 1u, 3u, 64u);
                }
              else
                {
                  ret = xhci_device_open(&xhci, &devices[0], &w, 2u, 1u, 8u);
                }
            }
          else if (op == 2u)
            {
              ret = xhci_device_update_ep0_packet(&devices[0], 64u);
              assert(devices[0].max_packet == 8u);
            }
          else if (op == 3u)
            {
              pointer = dcbaa[devices[0].slot_id];
              ret = xhci_device_close(&devices[0]);
              assert(dcbaa[devices[0].slot_id] == pointer);
            }
          else
            {
              ret = xhci_noop(&xhci);
            }
          assert(ret == (mode == 3u ? -ETIMEDOUT : -EIO));
          assert(xhci.command_fault && xhci.running);
          writes = fake.doorbell_writes;
          assert(xhci_noop(&xhci) == -EIO);
          init_workspace(&workspace);
          assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace, 0)
                   == -EBUSY);
          if (op >= 2u)
            {
              assert(xhci_device_close(&devices[0]) == -EIO);
            }
          assert(fake.doorbell_writes == writes);
          saved = devices[0];
          fake.halt_stuck = true;
          assert(xhci_stop(&xhci) == -ETIMEDOUT);
          assert(memcmp(&saved, &devices[0], sizeof(saved)) == 0);
          fake.halt_stuck = false;
          assert(xhci_stop(&xhci) == 0);
          assert(devices[0].controller == NULL);
          assert(xhci.default_device.controller == NULL);
          for (unsigned int i = 1; i <= xhci.max_slots; i++)
            {
              assert(xhci.devices[i] == NULL && !xhci.slot_enabled[i]);
            }
          fake.bad_completion = false;
          fake.wrong_command_slot = false;
          fake.command_fail_type = 0;
          fake.command_omit_type = 0;
          assert(xhci_initialize(&xhci, FAKE_MMIO_BASE, &test_io, &workspace,
                                   FAKE_BUS_OFFSET) == 0);
          assert(!xhci.command_fault);
          assert(xhci_device_open(&xhci, &devices[0], &w, 2u, 3u, 64u) == 0);
          transfer_device(&devices[0], 0u, 4u);
          assert(xhci_device_close(&devices[0]) == 0);
          assert(xhci_stop(&xhci) == 0);
        }
    }
}

static void check_device_fault_isolation(void)
{
  struct xhci_device_workspace_s w;
  struct xhci_setup_s setup = { .request_type = 0x80u, .length = 18u };
  struct xhci_dma_buffer_s data =
    { device_data[0], fake_bus(device_data[0]), sizeof(device_data[0]) };
  size_t transferred;

  for (unsigned int mode = 0; mode < 4u; mode++)
    {
      start_devices();
      for (unsigned int i = 0; i < 2; i++)
        {
          init_device_workspace(i, &w);
          assert(xhci_device_open(&xhci, &devices[i], &w, i + 1u, 3u, 64u) == 0);
        }
      fake.bad_completion = mode == 0u;
      fake.short_transfer = mode == 1u;
      fake.omit_control_status = mode == 1u;
      fake.data_slot_override = mode == 2u ? 2u : 0u;
      fake.transfer_stall = mode == 3u;
      assert(xhci_device_control(&devices[0], &setup, &data, &transferred) ==
               (mode == 0u ? -EIO : mode == 3u ? -EPIPE : -ETIMEDOUT));
      assert(transferred == 0 && !devices[0].ep0_running);
      assert(devices[0].controller == &xhci && !xhci.command_fault);
      assert(devices[0].retained_data.cpu == device_data[0] &&
             devices[0].retained_data.size == setup.length);
      fake.bad_completion = false;
      fake.short_transfer = false;
      fake.omit_control_status = false;
      fake.data_slot_override = 0;
      fake.transfer_stall = false;
      unsigned int writes = fake.doorbell_writes;
      assert(xhci_device_control(&devices[1], &setup, &data, &transferred) ==
               -EINVAL);
      assert(fake.doorbell_writes == writes);
      transfer_device(&devices[1], 1u, 4u);
      assert(xhci_device_close(&devices[0]) == 0);
      assert(xhci_device_control(&devices[1], &setup, &data, &transferred) == 0);
      assert(transferred == 18u && device_data[0][0] == devices[1].slot_id);
      transfer_device(&devices[1], 1u, 5u);
      assert(xhci_device_close(&devices[1]) == 0);
      assert(xhci_stop(&xhci) == 0);
    }
}

static struct xhci_device_s *open_child(unsigned int index,
                                        struct xhci_device_s *parent,
                                        unsigned int port, unsigned int speed)
{
  struct xhci_device_workspace_s w;
  init_device_workspace(index, &w);
  assert(xhci_device_open_child(parent, &devices[index], &w, port, speed,
                                  speed == 4u ? 512u : speed == 3u ? 64u : 8u)
           == 0);
  return &devices[index];
}

static void open_root_hub(unsigned int speed, bool multi, unsigned int ports,
                            unsigned int think)
{
  unsigned int slot;
  start_devices();
  assert(xhci_enable_slot(&xhci, &slot) == 0);
  assert(xhci_address_device(&xhci, slot, 1u, speed,
                               speed == 4u ? 512u : 64u) == 0);
  assert(xhci_device_configure_hub(&xhci.default_device, ports, multi, think) == 0);
}

static void check_hub_topology(void)
{
  struct xhci_device_s *root = &xhci.default_device;
  struct xhci_device_workspace_s w;
  struct xhci_device_s copy;
  uint32_t saved_ep0[8];
  unsigned int writes;

  open_root_hub(3u, true, 31u, 3u);
  assert(device_context[0] == ((3u << 20) | (1u << 27) | (3u << 25)));
  assert(device_context[1] == (31u << 24 | 1u << 16));
  assert(device_context[2] == (3u << 16));
  memcpy(saved_ep0, &device_context[8], sizeof(saved_ep0));
  writes = fake.doorbell_writes;
  assert(xhci_device_configure_hub(root, 31u, true, 3u) == 0);
  assert(xhci_device_configure_hub(root, 4u, true, 3u) == -EBUSY);
  assert(fake.doorbell_writes == writes);
  assert(memcmp(saved_ep0, &device_context[8], sizeof(saved_ep0)) == 0);
  open_child(0u, root, 17u, 1u);
  assert(device_contexts[0][0] == (15u | 1u << 20 | 1u << 25 | 1u << 27));
  assert(device_contexts[0][1] == 1u << 16);
  assert(device_contexts[0][2] == (1u | 17u << 8));
  assert(xhci_device_configure_hub(&devices[0], 4u, false, 0) == 0);
  assert((device_contexts[0][0] & (1u << 25)) == 0);
  assert(devices[0].tt_multi); /* FS hub's children still use the HS multi-TT. */
  assert(device_contexts[0][2] == (1u | 17u << 8));
  open_child(1u, &devices[0], 3u, 1u);
  assert(device_contexts[1][0] == (0x3fu | 1u << 20 | 1u << 25 | 1u << 27));
  assert(device_contexts[1][2] == (1u | 17u << 8));
  assert(xhci_device_configure_hub(&devices[1], 4u, false, 0) == 0);
  open_child(2u, &devices[1], 2u, 2u);
  assert(device_contexts[2][0] == (0x23fu | 2u << 20 | 1u << 25 | 1u << 27));
  assert(device_contexts[2][1] == 1u << 16);
  assert(device_contexts[2][2] == (1u | 17u << 8));
  open_child(3u, root, 2u, 3u);
  assert(device_contexts[3][0] == (2u | 3u << 20 | 1u << 27));
  assert(device_contexts[3][2] == 0);
  transfer_device(&devices[2], 2u, 1u);
  transfer_device(&devices[3], 3u, 2u);
  transfer_device(root, 0u, 2u);

  init_device_workspace(4u, &w);
  writes = fake.doorbell_writes;
  assert(xhci_device_open_child(root, &devices[4], &w, 17u, 3u, 64u) == -EBUSY);
  assert(xhci_device_open_child(&devices[0], &devices[4], &w, 1u, 3u, 64u)
           == -EINVAL);
  assert(xhci_device_open_child(root, &devices[4], &w, 0u, 3u, 64u) == -EINVAL);
  assert(xhci_device_open_child(root, &devices[4], &w, 32u, 3u, 64u) == -EINVAL);
  assert(xhci_device_open_child(root, &devices[4], &w, 1u, 4u, 512u) == -EINVAL);
  assert(xhci_device_open_child(&devices[3], &devices[4], &w, 1u, 3u, 64u)
           == -ENODEV);
  assert(xhci_device_configure_hub(&devices[2], 4u, false, 0) == -EINVAL);
  copy = *root;
  assert(xhci_device_open_child(&copy, &devices[4], &w, 1u, 3u, 64u) == -ENODEV);
  assert(xhci_device_configure_hub(&copy, 31u, true, 3u) == -ENODEV);
  assert(xhci_device_close(root) == -EBUSY);
  assert(xhci_disable_slot(&xhci, root->slot_id) == -EBUSY);
  assert(xhci_device_close(&devices[0]) == -EBUSY);
  assert(fake.doorbell_writes == writes && root->ep0_running &&
         devices[0].ep0_running);
  for (int i = 2; i >= 0; i--) { assert(xhci_device_close(&devices[i]) == 0); }
  assert(xhci_device_close(&devices[3]) == 0);
  assert(xhci_device_close(root) == 0);
  assert(xhci_stop(&xhci) == 0);

  /* The closest HS hub supplies the TT, including its real downstream port
   * even when it uses one shared translator rather than multi-TT.
   */
  open_root_hub(3u, true, 31u, 1u);
  open_child(0u, root, 8u, 3u);
  assert(xhci_device_configure_hub(&devices[0], 4u, false, 2u) == 0);
  open_child(1u, &devices[0], 2u, 1u);
  assert(device_contexts[1][0] == (0x28u | 1u << 20 | 1u << 27));
  assert(device_contexts[1][2] == (2u | 2u << 8));
  assert(devices[1].tt_slot == 2u && !devices[1].tt_multi);
  assert(xhci_stop(&xhci) == 0);

  open_root_hub(3u, false, 31u, 0);
  for (unsigned int i = 0; i < 5u; i++)
    {
      open_child(i, i ? &devices[i - 1u] : root, i + 1u, 1u);
      assert(xhci_device_configure_hub(&devices[i], 31u, false, 0) == 0);
    }
  assert(devices[4].route == 0x54321u && devices[4].depth == 5u);
  assert(device_contexts[4][2] == (1u | 1u << 8));
  init_device_workspace(5u, &w);
  writes = fake.doorbell_writes;
  assert(xhci_device_open_child(&devices[4], &devices[5], &w, 1u, 1u, 8u)
           == -E2BIG);
  assert(fake.doorbell_writes == writes);
  for (int i = 4; i >= 0; i--) { assert(xhci_device_close(&devices[i]) == 0); }
  assert(xhci_device_close(root) == 0);
  assert(xhci_stop(&xhci) == 0);

  open_root_hub(4u, false, 15u, 0);
  open_child(0u, root, 3u, 4u);
  assert(device_contexts[0][0] == (3u | 4u << 20 | 1u << 27));
  assert(device_contexts[0][2] == 0);
  init_device_workspace(1u, &w);
  writes = fake.doorbell_writes;
  assert(xhci_device_open_child(root, &devices[1], &w, 2u, 1u, 8u) == -EINVAL);
  assert(xhci_device_configure_hub(root, 16u, false, 0) == -EINVAL);
  assert(xhci_device_configure_hub(root, 15u, true, 0) == -EINVAL);
  assert(fake.doorbell_writes == writes);
  assert(xhci_stop(&xhci) == 0);
}

static void check_hub_faults(void)
{
  struct xhci_device_s *root = &xhci.default_device;
  struct xhci_device_workspace_s w;
  struct xhci_setup_s setup = { .request_type = 0x80u, .length = 18u };
  struct xhci_dma_buffer_s data =
    { device_data[0], fake_bus(device_data[0]), sizeof(device_data[0]) };
  unsigned int slot;
  size_t transferred;

  for (unsigned int op = 0; op < 2u; op++)
    {
      for (unsigned int mode = 0; mode < 4u; mode++)
        {
          start_devices();
          assert(xhci_enable_slot(&xhci, &slot) == 0);
          assert(xhci_address_device(&xhci, slot, 1u, 3u, 64u) == 0);
          if (op) { assert(xhci_device_configure_hub(root, 4u, false, 0) == 0); }
          fake.mismatch_command_type = op ? 11u : 12u;
          fake.bad_completion = mode == 0u;
          fake.wrong_command_slot = mode == 1u;
          fake.command_fail_type = mode == 2u ? (op ? 11u : 12u) : 0;
          fake.command_omit_type = mode == 3u ? (op ? 11u : 12u) : 0;
          int ret;
          if (op)
            {
              init_device_workspace(0u, &w);
              ret = xhci_device_open_child(root, &devices[0], &w, 1u, 1u, 8u);
              assert(devices[0].parent == root && devices[0].controller == &xhci);
              assert(xhci_device_close(root) == -EBUSY);
            }
          else
            {
              ret = xhci_device_configure_hub(root, 4u, true, 1u);
              assert(!root->hub_configured);
            }
          assert(ret == (mode == 3u ? -ETIMEDOUT : -EIO));
          assert(xhci.command_fault && root->controller == &xhci);
          assert(xhci_stop(&xhci) == 0);
        }
    }
  open_root_hub(3u, false, 4u, 0);
  open_child(0u, root, 1u, 1u);
  fake.transfer_stall = true;
  assert(xhci_device_control(root, &setup, &data, &transferred) == -EPIPE);
  fake.transfer_stall = false;
  unsigned int writes = fake.doorbell_writes;
  assert(xhci_device_control(&devices[0], &setup, &data, &transferred) == -ENODEV);
  init_device_workspace(1u, &w);
  assert(xhci_device_open_child(root, &devices[1], &w, 2u, 1u, 8u) == -ENODEV);
  assert(fake.doorbell_writes == writes);
  assert(xhci_device_close(&devices[0]) == 0);
  assert(xhci_device_close(root) == 0);
  assert(xhci_stop(&xhci) == 0);
}

static struct xhci_bulk_endpoint_s bulk_endpoints[4];
static struct bulk_test_ring_s
{
  struct xhci_trb_s trbs[XHCI_DEFAULT_EP0_TRBS];
} __attribute__((aligned(4096))) bulk_rings[4];

static struct xhci_dma_buffer_s bulk_ring(unsigned int i)
{
  struct xhci_dma_buffer_s r =
    { bulk_rings[i].trbs, fake_bus(bulk_rings[i].trbs), sizeof(bulk_rings[i].trbs) };
  return r;
}

static void select_configuration(struct xhci_device_s *device)
{
  struct xhci_setup_s setup = { .request = 9u, .value = 1u };
  size_t done = 99u;
  assert(xhci_device_control(device, &setup, NULL, &done) == 0 && done == 0);
  assert(device->configuration == 1u);
}

static void start_bulk_root(unsigned int speed)
{
  unsigned int slot;
  start_devices();
  memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
  memset(bulk_rings, 0xa5, sizeof(bulk_rings));
  assert(xhci_enable_slot(&xhci, &slot) == 0);
  assert(xhci_address_device(&xhci, slot, 1u, speed,
                             speed >= 4u ? 512u : speed == 2u ? 8u : 64u) == 0);
}

static void open_bulk(unsigned int i, struct xhci_device_s *device,
                       unsigned int address)
{
  struct xhci_dma_buffer_s r = bulk_ring(i);
  unsigned int packet = device->speed == 3u ? 512u : 64u;
  assert(xhci_bulk_open(device, &bulk_endpoints[i], &r, address, packet) == 0);
  assert(bulk_endpoints[i].device == device && bulk_endpoints[i].running);
}

static void bulk_round(struct xhci_bulk_endpoint_s *ep, unsigned int row,
                         size_t length, bool short_in)
{
  struct xhci_dma_buffer_s data =
    { bulk_payload[row], fake_bus(bulk_payload[row]), sizeof(bulk_payload[row]) };
  bool in = (ep->address & 128u) != 0;
  size_t done = 99u;
  unsigned int invalidates = fake.payload_invalidates;
  unsigned int flushes = fake.payload_flushes;
  for (size_t i = 0; i < length; i++)
    {
      bulk_payload[row][i] = in ? 0xccu : (uint8_t)(ep->device->slot_id ^ ep->id ^ i);
    }
  fake.bulk_completion = short_in ? 13u : 0;
  fake.bulk_residual = short_in ? 4u : 0;
  assert(xhci_bulk_transfer(ep, length ? &data : NULL, length, &done) == 0);
  assert(done == length - (short_in ? 4u : 0));
  assert(ep->retained_data.size == 0 && ep->running);
  if (length)
    {
      assert(in ? fake.payload_invalidates == invalidates + 2u :
                  fake.payload_flushes == flushes + 1u);
      for (size_t i = 0; i < done; i++)
        { assert(bulk_payload[row][i] == (uint8_t)(ep->device->slot_id ^ ep->id ^ i)); }
    }
  fake.bulk_completion = fake.bulk_residual = 0;
}

static void check_bulk_devices(void)
{
  struct xhci_device_workspace_s w;
  struct xhci_device_s *root = &xhci.default_device;
  struct xhci_setup_s setup = { .request = 9u, .value = 1u };
  size_t done;
  static const size_t lengths[] = { 0, 1, 63, 512, 65536 };
  start_bulk_root(3u);
  init_device_workspace(0u, &w);
  assert(xhci_device_open(&xhci, &devices[0], &w, 2u, 1u, 8u) == 0);
  open_bulk(0u, root, 0x8fu); /* DCI 31, then lower DCI must retain entries=31. */
  open_bulk(1u, root, 1u);
  open_bulk(2u, &devices[0], 0x81u);
  open_bulk(3u, &devices[0], 1u);
  assert((device_context[0] >> 27) == 31u);
  assert((device_contexts[0][0] >> 27) == 3u);
  assert(device_context[8] == 1u && (device_context[9] >> 16) == 64u);
  unsigned int writes = fake.doorbell_writes;
  assert(xhci_bulk_transfer(&bulk_endpoints[0], NULL, 0, &done) == -ENODEV);
  assert(fake.doorbell_writes == writes);
  select_configuration(root);
  select_configuration(&devices[0]);
  assert(xhci_device_control(root, &setup, NULL, &done) == -EBUSY);
  setup.value = 0;
  assert(xhci_device_control(root, &setup, NULL, &done) == -EBUSY);
  setup.request_type = 1u; setup.request = 11u;
  assert(xhci_device_control(root, &setup, NULL, &done) == -EBUSY);
  setup = (struct xhci_setup_s){ .request_type = 2u, .request = 1u, .index = 0x8fu };
  assert(xhci_device_control(root, &setup, NULL, &done) == -EBUSY);
  struct xhci_bulk_endpoint_s copy = bulk_endpoints[0];
  assert(xhci_bulk_transfer(&copy, NULL, 0, &done) == -ENODEV);
  for (unsigned int round = 0; round < 257u; round++)
    {
      for (unsigned int i = 0; i < 4u; i++)
        {
          size_t length = lengths[round % 5u];
          bulk_round(&bulk_endpoints[i], i & 1u, length,
                       !(i & 1u) && length >= 4u && round % 7u == 0);
        }
    }
  assert(xhci_device_close(&devices[0]) == 0);
  assert(!bulk_endpoints[2].device && !bulk_endpoints[3].device);
  assert(bulk_endpoints[0].device == root && bulk_endpoints[1].device == root);
  assert(xhci_device_close(root) == 0);
  for (unsigned int i = 0; i < 4u; i++) { assert(!bulk_endpoints[i].device); }
  assert(xhci_stop(&xhci) == 0);

  open_root_hub(3u, true, 4u, 2u);
  select_configuration(root);
  memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
  struct xhci_device_s *child = open_child(0u, root, 2u, 1u);
  open_bulk(0u, child, 0x81u);
  assert(device_contexts[0][0] == (2u | 1u << 20 | 1u << 25 | 3u << 27));
  assert(device_contexts[0][2] == (1u | 2u << 8));
  select_configuration(child);
  setup = (struct xhci_setup_s){ .request = 9u, .value = 0 };
  assert(xhci_device_control(root, &setup, NULL, &done) == -EBUSY);
  setup = (struct xhci_setup_s){ .request_type = 1u, .request = 11u };
  assert(xhci_device_control(root, &setup, NULL, &done) == -EBUSY);
  bulk_round(&bulk_endpoints[0], 0, 63u, true);
  assert(xhci_device_close(root) == -EBUSY);
  fake.transfer_stall = true;
  setup = (struct xhci_setup_s){ .request_type = 0x80u, .request = 6u };
  assert(xhci_device_control(root, &setup, NULL, &done) == -EPIPE);
  fake.transfer_stall = false;
  assert(xhci_bulk_transfer(&bulk_endpoints[0], NULL, 0, &done) == -ENODEV);
  assert(xhci_stop(&xhci) == 0 && !bulk_endpoints[0].device);
}

static void check_bulk_rejections(void)
{
  struct xhci_device_s *root = &xhci.default_device;
  struct xhci_dma_buffer_s ring;
  struct xhci_dma_buffer_s data =
    { bulk_payload[0], fake_bus(bulk_payload[0]), sizeof(bulk_payload[0]) };
  struct xhci_dma_buffer_s bad;
  size_t done;
  start_bulk_root(3u);
  ring = bulk_ring(0u);
  unsigned int writes = fake.doorbell_writes;
  static const unsigned int bad_addresses[] = { 0, 0x80u, 0x10u, 0x90u, 0x101u };
  for (unsigned int i = 0; i < sizeof(bad_addresses) / sizeof(bad_addresses[0]); i++)
    { assert(xhci_bulk_open(root, &bulk_endpoints[0], &ring, bad_addresses[i], 512u) == -EINVAL); }
  assert(xhci_bulk_open(root, &bulk_endpoints[0], &ring, 0x81u, 64u) == -EINVAL);
  bad = ring; bad.bus++;
  assert(xhci_bulk_open(root, &bulk_endpoints[0], &bad, 0x81u, 512u) == -EINVAL);
  bad = ring; bad.bus = 0xffc0u;
  assert(xhci_bulk_open(root, &bulk_endpoints[0], &bad, 0x81u, 512u) == -EINVAL);
  bad = ring; bad.cpu = ep0_ring;
  assert(xhci_bulk_open(root, &bulk_endpoints[0], &bad, 0x81u, 512u) == -EINVAL);
  bad = ring; bad.bus = fake_bus(device_context);
  assert(xhci_bulk_open(root, &bulk_endpoints[0], &bad, 0x81u, 512u) == -EINVAL);
  xhci.hccparams1 &= ~1u;
  assert(xhci_bulk_open(root, &bulk_endpoints[0], &ring, 0x81u, 512u) == -ENOTSUP);
  xhci.hccparams1 |= 1u;
  assert(fake.doorbell_writes == writes && !bulk_endpoints[0].device);
  open_bulk(0u, root, 0x81u);
  writes = fake.doorbell_writes;
  bad = bulk_ring(1u);
  assert(xhci_bulk_open(root, &bulk_endpoints[1], &bad, 0x81u, 512u) == -EBUSY);
  assert(xhci_bulk_open(root, &bulk_endpoints[1], &ring, 2u, 512u) == -EINVAL);
  for (unsigned int alias = 0; alias < 2u; alias++)
    {
      struct xhci_device_workspace_s w;
      init_device_workspace(0u, &w);
      if (alias) { w.ep0_ring.bus = ring.bus; }
      else { w.ep0_ring.cpu = ring.cpu; }
      assert(xhci_device_open(&xhci, &devices[0], &w, 2u, 1u, 8u) == -EINVAL);
      assert(!devices[0].controller);
    }
  select_configuration(root);
  writes++;
  assert(xhci_bulk_open(root, &bulk_endpoints[1], &bad, 2u, 512u) == -EBUSY);
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &data, 65537u, &done) == -ENOTSUP);
  bad = data; bad.bus += 1u;
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &bad, 65536u, &done) == -ENOTSUP);
  bad = data; bad.bus = UINT64_MAX - 3u;
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &bad, 8u, &done) == -ENOTSUP);
  bad = data; bad.cpu = (void *)(UINTPTR_MAX - 3u);
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &bad, 8u, &done) == -ENOTSUP);
  bad = data; bad.size = 3u;
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &bad, 8u, &done) == -EINVAL);
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &ring, 32u, &done) == -EINVAL);
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &data, 0, &done) == -EINVAL);
  xhci.hccparams1 &= ~1u;
  assert(xhci_bulk_transfer(&bulk_endpoints[0], &data, 8u, &done) == -ENOTSUP);
  xhci.hccparams1 |= 1u;
  assert(fake.doorbell_writes == writes && bulk_endpoints[0].running);
  assert(xhci_stop(&xhci) == 0);
  for (unsigned int speed = 2u; speed <= 4u; speed += 2u)
    {
      start_bulk_root(speed);
      ring = bulk_ring(0u);
      assert(xhci_bulk_open(root, &bulk_endpoints[0], &ring, 0x81u, 512u) == -ENOTSUP);
      assert(xhci_stop(&xhci) == 0);
    }
  for (unsigned int packet = 8u; packet <= 64u; packet *= 2u)
    {
      start_bulk_root(1u);
      ring = bulk_ring(0u);
      assert(xhci_bulk_open(root, &bulk_endpoints[0], &ring, 1u, packet) == 0);
      assert(xhci_stop(&xhci) == 0);
    }
}

static void check_bulk_faults(void)
{
  struct xhci_device_s *root = &xhci.default_device;
  struct xhci_dma_buffer_s data =
    { bulk_payload[0], fake_bus(bulk_payload[0]), sizeof(bulk_payload[0]) };
  size_t done;
  for (unsigned int mode = 0; mode < 10u; mode++)
    {
      start_bulk_root(3u);
      open_bulk(0u, root, mode == 6u ? 1u : 0x81u);
      open_bulk(1u, root, 0x82u);
      struct xhci_device_workspace_s w;
      init_device_workspace(0u, &w);
      assert(xhci_device_open(&xhci, &devices[0], &w, 2u, 1u, 8u) == 0);
      select_configuration(root);
      fake.bad_completion = mode == 0u;
      fake.data_slot_override = mode == 1u ? 2u : 0;
      fake.data_endpoint_override = mode == 2u ? 9u : 0;
      fake.bulk_completion = mode == 3u ? 6u : mode == 4u ? 19u :
                             mode == 6u || mode == 7u ? 13u : 0;
      fake.bulk_residual = mode == 5u ? 1u : mode == 6u ? 4u : mode == 7u ? 65u : 0;
      fake.omit_control_status = mode == 8u;
      fake.bulk_event_data = mode == 9u;
      for (unsigned int i = 0; i < 64u; i++) { bulk_payload[0][i] = 1u ^ 2u ^ i; }
      int expected = mode == 1u || mode == 2u || mode == 8u ? -ETIMEDOUT :
                     mode == 3u ? -EPIPE : -EIO;
      assert(xhci_bulk_transfer(&bulk_endpoints[0], &data, 64u, &done) == expected);
      assert(done == 0 && !bulk_endpoints[0].running && bulk_endpoints[0].retained_data.size == 64u);
      fake.bad_completion = fake.omit_control_status = fake.bulk_event_data = false;
      fake.data_slot_override = fake.data_endpoint_override = 0;
      fake.bulk_completion = fake.bulk_residual = 0;
      unsigned int writes = fake.doorbell_writes;
      assert(xhci_bulk_transfer(&bulk_endpoints[0], NULL, 0, &done) == -ENODEV);
      assert(xhci_bulk_transfer(&bulk_endpoints[1], &data, 64u, &done) == -EINVAL);
      struct xhci_setup_s setup = { .request_type = 0x80u, .request = 6u, .length = 8u };
      assert(xhci_device_control(root, &setup, &data, &done) == -EINVAL);
      for (unsigned int alias = 0; alias < 2u; alias++)
        {
          struct xhci_dma_buffer_s bad = bulk_ring(2u);
          if (alias) { bad.bus = data.bus; }
          else { bad.cpu = data.cpu; }
          assert(xhci_bulk_open(&devices[0], &bulk_endpoints[2], &bad, 0x81u, 64u) == -EINVAL);
          assert(!bulk_endpoints[2].device);
        }
      assert(fake.doorbell_writes == writes);
      bulk_round(&bulk_endpoints[1], 1u, 512u, true);
      /* Even Disable Slot failure must retain the caller-owned endpoint. */
      struct xhci_bulk_endpoint_s saved = bulk_endpoints[0];
      fake.command_fail_type = 10u;
      assert(xhci_device_close(root) == -EIO);
      assert(!memcmp(&saved, &bulk_endpoints[0], sizeof(saved)));
      fake.halt_stuck = true;
      assert(xhci_stop(&xhci) == -ETIMEDOUT);
      assert(!memcmp(&saved, &bulk_endpoints[0], sizeof(saved)));
      fake.halt_stuck = false;
      assert(xhci_stop(&xhci) == 0 && !bulk_endpoints[0].device && !bulk_endpoints[1].device);
    }
  for (unsigned int phase = 0; phase < 2u; phase++)
    {
      for (unsigned int mode = 0; mode < 4u; mode++)
        {
          start_bulk_root(3u);
          if (phase) { open_bulk(0u, root, 1u); }
          fake.mismatch_command_type = 12u;
          fake.bad_completion = mode == 0u; fake.wrong_command_slot = mode == 1u;
          fake.command_fail_type = mode == 2u ? 12u : 0;
          fake.command_omit_type = mode == 3u ? 12u : 0;
          struct xhci_dma_buffer_s r = bulk_ring(phase);
          assert(xhci_bulk_open(root, &bulk_endpoints[phase], &r, 0x81u, 512u) ==
                 (mode == 3u ? -ETIMEDOUT : -EIO));
          assert(xhci.command_fault && bulk_endpoints[phase].device == root &&
                 !bulk_endpoints[phase].running);
          struct xhci_bulk_endpoint_s saved = bulk_endpoints[phase];
          assert(xhci_bulk_transfer(&bulk_endpoints[phase], NULL, 0, &done) == -EIO);
          fake.halt_stuck = true;
          assert(xhci_stop(&xhci) == -ETIMEDOUT);
          assert(!memcmp(&saved, &bulk_endpoints[phase], sizeof(saved)));
          fake.halt_stuck = false;
          assert(xhci_stop(&xhci) == 0 && !bulk_endpoints[phase].device);
        }
    }
  for (unsigned int mode = 0; mode < 4u; mode++)
    {
      start_bulk_root(3u);
      open_bulk(0u, root, 0x81u);
      fake.bad_completion = mode == 0u; fake.transfer_stall = mode == 1u;
      fake.omit_control_status = mode == 2u;
      fake.data_slot_override = mode == 3u ? 2u : 0;
      struct xhci_setup_s setup = { .request = 9u, .value = 1u };
      assert(xhci_device_control(root, &setup, NULL, &done) ==
               (mode == 0u ? -EIO : mode == 1u ? -EPIPE : -ETIMEDOUT));
      assert(root->configuration == 0 && !root->ep0_running);
      unsigned int writes = fake.doorbell_writes;
      assert(xhci_bulk_transfer(&bulk_endpoints[0], NULL, 0, &done) == -ENODEV);
      assert(writes == fake.doorbell_writes);
      assert(xhci_stop(&xhci) == 0 && !bulk_endpoints[0].device);
    }
}

int main(void)
{
  check_initialize();
  check_ports();
  check_enable_slot();
  check_interrupter();
  check_address_and_control();
  check_bad_inputs();
  check_dma_width();
  check_transfer_failures();
  check_ring_lifetimes();
  check_multiple_devices();
  check_device_rejections();
  check_workspace_aliases();
  check_command_quarantine();
  check_device_fault_isolation();
  check_hub_topology();
  check_hub_faults();
  check_bulk_devices();
  check_bulk_rejections();
  check_bulk_faults();
  puts("xHCI controller tests passed.");
  puts("xHCI multi-device tests passed: 1920 interleaved controls, "
       "slot reuse, 20 command faults/reinitializations, "
       "4 EP0 isolation scenarios.");
  puts("xHCI hub topology passed: routes, inherited/nearest TT, MTT, "
       "five hops, parent close ordering and faulted branches.");
  puts("xHCI bulk passed: 1028 interleaved FS/HS transfers, 64-KiB/short/zero TDs, "
       "Hub child, 10 transfer/8 xHC configure/4 USB configure faults and DMA quarantine.");
  return 0;
}
