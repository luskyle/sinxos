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
#define FAKE_DB0_OFFSET FAKE_DB_OFFSET

struct fake_controller_s
{
  uint32_t regs[FAKE_MMIO_SIZE / 4u];
  uint64_t elapsed_us;
  uint64_t reset_done_at;
  uint64_t port_reset_done_at;
  unsigned int doorbell_writes;
  unsigned int last_doorbell_offset;
  uint32_t last_doorbell_value;
  bool reset_pending;
  bool port_reset_pending;
  bool port_reset_stuck;
  bool running;
  bool fail_pagesize;
  bool consume_rings;
  bool halt_stuck;
  bool bad_completion;
  bool short_transfer;
  bool omit_control_status;
  unsigned int command_consumer;
  unsigned int command_cycle;
  unsigned int ep0_consumer;
  unsigned int ep0_cycle;
  unsigned int event_producer;
  unsigned int event_cycle;
  uint32_t scratchpad_count;
};

static struct fake_controller_s fake;
static void consume_command(void);
static void consume_control(void);

static uint64_t fake_bus(const void *cpu)
{
  return (uint64_t)(uintptr_t)cpu + FAKE_BUS_OFFSET;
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

  if (offset == FAKE_USBCMD_OFFSET)
    {
      if ((value & (1u << 1)) != 0)
        {
          fake.reset_pending = true;
          fake.reset_done_at = fake.elapsed_us + 500u;
          fake.running = false;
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
              consume_control();
            }
        }

      return;
    }

  if (offset == FAKE_USBSTS_OFFSET)
    {
      fake_write_reg(offset, value);
      return;
    }

  fake_write_reg(offset, value);
}

static void fake_delay_us(void *arg, unsigned int microseconds)
{
  assert(arg == &fake);
  fake.elapsed_us += microseconds;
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

static struct xhci_s xhci;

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

static void consume_command(void)
{
  struct xhci_trb_s *trb =
    consume_trb(command_ring, XHCI_DEFAULT_COMMAND_TRBS,
                  &fake.command_consumer, &fake.command_cycle);
  unsigned int type = (trb->control >> 10) & 0x3fu;
  unsigned int slot = (trb->control >> 24) & 0xffu;

  assert(type == 23u || type == 9u || type == 11u);
  if (type == 9u)
    {
      slot = 1;
    }
  else if (type == 11u)
    {
      uint32_t *input = (uint32_t *)(uintptr_t)
        (trb->parameter - FAKE_BUS_OFFSET);
      uint32_t *ep0 = &input[2u * XHCI_CONTEXT_SIZE / 4u];
      uint64_t dequeue = (uint64_t)ep0[2] | ((uint64_t)ep0[3] << 32);

      assert((dequeue & ~0xfull) == fake_bus(ep0_ring));
      fake.ep0_cycle = dequeue & 1u;
      fake.ep0_consumer = 0;
    }

  emit_event(fake_bus(trb), 33u, slot, 0);
}

static void consume_control(void)
{
  struct xhci_trb_s *trb =
    consume_trb(ep0_ring, XHCI_DEFAULT_EP0_TRBS,
                  &fake.ep0_consumer, &fake.ep0_cycle);
  unsigned int length = (unsigned int)(trb->parameter >> 48);

  assert(((trb->control >> 10) & 0x3fu) == 2u);
  if (length != 0)
    {
      trb = consume_trb(ep0_ring, XHCI_DEFAULT_EP0_TRBS,
                         &fake.ep0_consumer, &fake.ep0_cycle);
      assert(((trb->control >> 10) & 0x3fu) == 3u);
      assert(trb->parameter == fake_bus(transfer_buffer));
      assert(trb->status == length);
      if (fake.short_transfer)
        {
          unsigned int event_index = fake.event_producer;

          assert(length >= 4u);
          emit_event(fake_bus(trb), 32u, 1u, 1u);
          event_ring[event_index].status = (13u << 24) | 4u;
        }
    }

  trb = consume_trb(ep0_ring, XHCI_DEFAULT_EP0_TRBS,
                     &fake.ep0_consumer, &fake.ep0_cycle);
  assert(((trb->control >> 10) & 0x3fu) == 4u);
  if (!fake.omit_control_status)
    {
      emit_event(fake_bus(trb), 32u, 1u, 1u);
    }
}

static void fake_reset(void)
{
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
  .flush_dcache = NULL,
  .invalidate_dcache = NULL,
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

  preload_event(0, 1u << 24, (33u << 10) | (9u << 24) | 1u,
                  fake_bus(command_ring));
  assert(xhci_address_device(&xhci, 9, 1, 3, 64) == 0);
  assert(xhci.ep0_running);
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
  assert(transferred == 0 && !xhci.ep0_running);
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
          assert(!xhci.ep0_running);
          assert(xhci_address_device(&xhci, slot, 1u, 3u, 64u) == -EBUSY);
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
          assert(transferred == 0 && !xhci.ep0_running);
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

  fake.bad_completion = true;
  assert(xhci_noop(&xhci) == -EIO);
  assert(xhci_enable_slot(&xhci, &slot) == -EIO);
  fake.bad_completion = false;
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
  assert(xhci_stop(&xhci) == 0 && !xhci.running && !xhci.ep0_running);
  assert(xhci.usbsts & 1u);
  assert(xhci_noop(&xhci) == -ENODEV);
  assert(xhci_stop(&xhci) == 0);
}

int main(void)
{
  check_initialize();
  check_ports();
  check_enable_slot();
  check_address_and_control();
  check_bad_inputs();
  check_dma_width();
  check_transfer_failures();
  check_ring_lifetimes();
  puts("xHCI controller tests passed.");
  return 0;
}
