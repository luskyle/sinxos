/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "sinxos/arch/irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_uart_irq.h"

#define TREE_SIZE 131072u

struct irq_model_s
{
  int (*handler)(int irq, void *context, void *argument);
  void *argument;
  unsigned int attach_calls;
  unsigned int detach_calls;
  unsigned int enable_calls;
  unsigned int disable_calls;
  int attach_error;
  int detach_error;
  bool attached;
  bool enabled;
};

struct slot_model_s
{
  unsigned int pending_reads;
  unsigned int handled;
  unsigned int quiesces;
  int pending_error;
  int handle_error;
  int quiesce_error;
  bool pending;
  bool pending_after_quiesce;
};

static struct irq_model_s g_irq;
static struct raspi4b_uart_irq_s g_owner;
static struct slot_model_s g_slots[4];
static unsigned char g_source[TREE_SIZE];
static unsigned char g_tree[TREE_SIZE];
static unsigned int g_source_size;
static bool g_interrupt;

bool up_interrupt_context(void) { return g_interrupt; }

int irq_attach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(irq == 153 && handler != NULL && argument != NULL);
  g_irq.attach_calls++;
  if (g_irq.attach_error < 0)
    {
      return g_irq.attach_error;
    }
  if (g_irq.attached)
    {
      return -EBUSY;
    }
  g_irq.handler = handler;
  g_irq.argument = argument;
  g_irq.attached = true;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(irq == 153 && g_irq.attached && handler == g_irq.handler &&
         argument == g_irq.argument);
  g_irq.detach_calls++;
  if (g_irq.detach_error < 0)
    {
      return g_irq.detach_error;
    }
  g_irq.handler = NULL;
  g_irq.argument = NULL;
  g_irq.attached = false;
  g_irq.enabled = false;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(irq == 153 && g_irq.attached);
  g_irq.enable_calls++;
  g_irq.enabled = true;
}

void up_disable_irq(int irq)
{
  assert(irq == 153 && g_irq.attached);
  g_irq.disable_calls++;
  g_irq.enabled = false;
}

static int slot_pending(void *argument)
{
  struct slot_model_s *slot = argument;
  slot->pending_reads++;
  if (slot->pending_error < 0)
    {
      return slot->pending_error;
    }
  return slot->pending ? 1 : 0;
}

static int slot_handle(void *argument)
{
  struct slot_model_s *slot = argument;
  slot->handled++;
  if (slot->handle_error < 0)
    {
      return slot->handle_error;
    }
  slot->pending = false;
  return 0;
}

static int slot_quiesce(void *argument)
{
  struct slot_model_s *slot = argument;
  slot->quiesces++;
  if (slot->quiesce_error < 0)
    {
      return slot->quiesce_error;
    }
  slot->pending = slot->pending_after_quiesce;
  return 0;
}

static struct raspi4b_uart_irq_handler_s handler(unsigned int uart)
{
  return (struct raspi4b_uart_irq_handler_s)
    { slot_pending, slot_handle, slot_quiesce, &g_slots[uart - 2u] };
}

static int dispatch(void)
{
  assert(g_irq.attached && g_irq.handler != NULL);
  return g_irq.handler(153, NULL, g_irq.argument);
}

static void fresh_tree(void)
{
  memset(g_tree, 0, sizeof(g_tree));
  assert(fdt_open_into(g_source, g_tree, sizeof(g_tree)) == 0);
}

static void disable_uart(unsigned int uart)
{
  char path[32];
  snprintf(path, sizeof(path), "/soc/serial@%x",
           0x7e201400u + (uart - 2u) * 0x200u);
  int offset = fdt_path_offset(g_tree, path);
  assert(offset >= 0);
  assert(fdt_setprop_string(g_tree, offset, "status", "disabled") == 0);
}

static void reset(void)
{
  memset(&g_irq, 0, sizeof(g_irq));
  memset(&g_owner, 0, sizeof(g_owner));
  memset(g_slots, 0, sizeof(g_slots));
  g_interrupt = false;
  fresh_tree();
}

static void initialize(void)
{
  struct raspi4b_uart_irq_config_s config =
    { g_tree, fdt_totalsize(g_tree) };
  assert(raspi4b_uart_irq_initialize(&g_owner, &config) == 0);
  assert(g_owner.ready && g_owner.available == 0x0fu);
  assert(g_irq.attach_calls == 0 && !g_irq.attached);
}

static void initialize_mask(unsigned int mask)
{
  fresh_tree();
  for (unsigned int uart = 2u; uart <= 5u; uart++)
    {
      if ((mask & (1u << (uart - 2u))) == 0)
        {
          disable_uart(uart);
        }
    }
  struct raspi4b_uart_irq_config_s config =
    { g_tree, fdt_totalsize(g_tree) };
  assert(raspi4b_uart_irq_initialize(&g_owner, &config) == 0);
  assert(g_owner.ready && g_owner.available == mask && g_owner.covered == 0);
}

int main(int argc, char **argv)
{
  assert(argc >= 2);
  FILE *input = fopen(argv[1], "rb");
  assert(input != NULL);
  g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source), input);
  assert(g_source_size > 0 && fclose(input) == 0 &&
         fdt_check_full(g_source, g_source_size) == 0);

  reset();
  struct raspi4b_uart_irq_config_s config =
    { g_tree, fdt_totalsize(g_tree) };
  assert(raspi4b_uart_irq_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_uart_irq_initialize(&g_owner, NULL) == -EINVAL);
  config.fdt = NULL;
  assert(raspi4b_uart_irq_initialize(&g_owner, &config) == -EINVAL);
  g_owner.identity = &g_owner;
  assert(raspi4b_uart_irq_initialize(&g_owner,
                                      &(struct raspi4b_uart_irq_config_s)
                                      { g_tree, fdt_totalsize(g_tree) }) ==
         -EBUSY);

  reset();
  for (unsigned int uart = 2u; uart <= 5u; uart++)
    {
      disable_uart(uart);
    }
  assert(raspi4b_uart_irq_initialize(&g_owner,
                                      &(struct raspi4b_uart_irq_config_s)
                                      { g_tree, fdt_totalsize(g_tree) }) ==
         -ENODEV);

  reset();
  int serial = fdt_path_offset(g_tree, "/soc/serial@7e201400");
  assert(serial >= 0);
  assert(fdt_setprop_string(g_tree, serial, "status", "disabled") == 0);
  assert(raspi4b_uart_irq_initialize(&g_owner,
                                      &(struct raspi4b_uart_irq_config_s)
                                      { g_tree, fdt_totalsize(g_tree) }) == 0);
  assert(g_owner.available == 0x0eu);

  reset();
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, NULL) == -ENODEV);
  initialize();
  assert(raspi4b_uart_irq_attach(&g_owner, 1u, &(struct raspi4b_uart_irq_handler_s){0}) ==
         -ENODEV);
  assert(raspi4b_uart_irq_attach(&g_owner, 6u, &(struct raspi4b_uart_irq_handler_s){0}) ==
         -ENODEV);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, NULL) == -EINVAL);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u,
                                 &(struct raspi4b_uart_irq_handler_s){0}) ==
         -EINVAL);
  g_interrupt = true;
  struct raspi4b_uart_irq_handler_s h2 = handler(2u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == -EPERM);
  g_interrupt = false;

  reset();
  assert(raspi4b_uart_irq_enable(&g_owner) == -ENODEV);
  initialize();
  assert(raspi4b_uart_irq_enable(&g_owner) == -EINVAL);
  h2 = handler(2u);
  struct raspi4b_uart_irq_handler_s h3 = handler(3u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_attach(&g_owner, 3u, &h3) == 0);
  assert(raspi4b_uart_irq_enable(&g_owner) == -EBUSY);
  assert(!g_owner.enabled && !g_irq.enabled);
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 3u) == 0);
  assert(raspi4b_uart_irq_close(&g_owner) == 0);

  reset();
  initialize_mask(0x07u);
  h2 = handler(2u);
  h3 = handler(3u);
  struct raspi4b_uart_irq_handler_s h4 = handler(4u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_attach(&g_owner, 3u, &h3) == 0);
  assert(raspi4b_uart_irq_attach(&g_owner, 4u, &h4) == 0);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == 0);
  assert(g_owner.active == 0x06u && g_owner.enabled && g_irq.enabled);
  h2 = handler(2u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(g_owner.active == 0x07u && g_owner.enabled && g_irq.enabled &&
         g_owner.gic_attached && g_irq.attach_calls == 1 &&
         g_irq.disable_calls >= 2 && g_irq.enable_calls >= 3);
  g_slots[2].pending = true;
  assert(dispatch() == 0 && g_slots[2].handled == 1);
  assert(raspi4b_uart_irq_disable(&g_owner) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 3u) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 4u) == 0);
  assert(raspi4b_uart_irq_close(&g_owner) == 0);

  reset();
  initialize_mask(0x03u);
  assert(raspi4b_uart_irq_cover_quiet(&g_owner, 1u) == -ENODEV);
  assert(raspi4b_uart_irq_cover_quiet(&g_owner, 4u) == -ENODEV);
  assert(raspi4b_uart_irq_cover_quiet(&g_owner, 3u) == 0);
  assert(g_owner.covered == 0x02u && g_owner.active == 0);
  h2 = handler(2u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(g_owner.covered == 0x03u);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0 && g_irq.enabled);
  assert(raspi4b_uart_irq_disable(&g_owner) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == 0);
  assert(raspi4b_uart_irq_close(&g_owner) == 0);

  reset();
  initialize_mask(0x03u);
  h2 = handler(2u);
  h3 = handler(3u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(g_owner.active == 0x01u && g_owner.gic_attached &&
         !g_owner.enabled && g_irq.attach_calls == 1 &&
         !g_irq.enabled);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == -EBUSY);
  assert(raspi4b_uart_irq_attach(&g_owner, 3u, &h3) == 0);
  assert(g_irq.attach_calls == 1 && g_owner.active == 0x03u);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0 && g_irq.enabled &&
         g_irq.enable_calls == 1);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0 &&
         g_irq.enable_calls == 1);
  assert(raspi4b_uart_irq_attach(&g_owner, 4u, &h4) == -ENODEV);

  assert(dispatch() == 0 && g_owner.dispatches == 1 &&
         g_owner.handled == 0 && g_slots[0].pending_reads == 1 &&
         g_slots[1].pending_reads == 1 && g_slots[2].pending_reads == 0);
  g_slots[0].pending = true;
  assert(dispatch() == 0 && g_slots[0].handled == 1 &&
         g_slots[1].handled == 0 && g_owner.handled == 1);
  g_slots[0].pending = true;
  g_slots[1].pending = true;
  assert(dispatch() == 0 && g_slots[0].handled == 2 &&
         g_slots[1].handled == 1 && g_owner.handled == 3);

  g_slots[0].pending = true;
  g_slots[1].pending = true;
  g_slots[0].pending_error = -EIO;
  assert(dispatch() == -EIO && g_owner.fault &&
         g_owner.last_error == -EIO && g_owner.errors == 1 &&
         !g_owner.enabled && !g_irq.enabled && g_slots[0].handled == 2 &&
         g_slots[1].handled == 1);
  assert(raspi4b_uart_irq_enable(&g_owner) == -EUCLEAN);
  g_slots[0].pending_error = 0;
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0);
  assert(g_owner.identity == NULL && !g_irq.attached &&
         g_slots[0].quiesces == 1 && g_slots[1].quiesces == 1);

  reset();
  initialize_mask(0x03u);
  h2 = handler(2u); h3 = handler(3u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_attach(&g_owner, 3u, &h3) == 0);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0);
  g_slots[0].pending = true;
  g_slots[1].pending = true;
  g_slots[0].handle_error = -EIO;
  assert(dispatch() == -EIO && g_slots[0].handled == 1 &&
         g_slots[1].handled == 0 && g_owner.fault && !g_irq.enabled);
  g_slots[0].handle_error = 0;
  assert(raspi4b_uart_irq_disable(&g_owner) == 0 && !g_owner.enabled);
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0 && !g_irq.attached);

  reset();
  initialize_mask(0x03u);
  h2 = handler(2u); h3 = handler(3u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_attach(&g_owner, 3u, &h3) == 0);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 4u) == -ENODEV);
  g_interrupt = true;
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == 0);
  assert(g_slots[0].quiesces == 1 && g_slots[0].pending_reads == 1 &&
         g_owner.active == 0x02u && g_owner.gic_attached &&
         g_owner.enabled && g_irq.enabled && g_irq.detach_calls == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 3u) == 0);
  assert(g_owner.active == 0 && !g_owner.gic_attached &&
         !g_owner.enabled && !g_irq.attached && g_irq.detach_calls == 1);
  assert(raspi4b_uart_irq_close(&g_owner) == 0 && g_owner.identity == NULL);

  reset();
  initialize_mask(0x03u);
  h2 = handler(2u); h3 = handler(3u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_attach(&g_owner, 3u, &h3) == 0);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0);
  g_slots[0].quiesce_error = -EIO;
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == -EIO);
  assert(g_owner.fault && !g_owner.enabled && !g_irq.enabled &&
         g_owner.active == 0x03u);
  g_slots[0].quiesce_error = 0;
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0 &&
         !g_irq.attached && g_owner.identity == NULL);

  reset();
  initialize_mask(0x01u);
  h2 = handler(2u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0);
  g_slots[0].pending_after_quiesce = true;
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == -EUCLEAN);
  assert(g_owner.fault && g_owner.active == 0x01u && !g_irq.enabled);
  g_slots[0].pending_after_quiesce = false;
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0 && !g_irq.attached);

  reset();
  initialize_mask(0x01u);
  h2 = handler(2u);
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_enable(&g_owner) == 0);
  g_irq.detach_error = -EIO;
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == -EIO);
  assert(g_owner.fault && g_owner.active == 0 && g_owner.gic_attached &&
         !g_owner.enabled && g_irq.attached);
  assert(raspi4b_uart_irq_close(&g_owner) == -EUCLEAN);
  g_irq.detach_error = 0;
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0 && !g_irq.attached);

  reset();
  initialize_mask(0x01u);
  h2 = handler(2u);
  g_irq.attach_error = -EBUSY;
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == -EBUSY);
  assert(g_owner.active == 0 && !g_owner.gic_attached && !g_irq.attached);
  g_irq.attach_error = 0;
  assert(raspi4b_uart_irq_attach(&g_owner, 2u, &h2) == 0);
  assert(raspi4b_uart_irq_close(&g_owner) == -EBUSY);
  assert(raspi4b_uart_irq_disable(&g_owner) == 0);
  assert(raspi4b_uart_irq_detach(&g_owner, 2u) == 0);
  g_interrupt = true;
  assert(raspi4b_uart_irq_close(&g_owner) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_uart_irq_close(&g_owner) == 0 && g_owner.identity == NULL);

  puts("Pi 4B shared UART GIC153 dispatcher tests passed.");
  return 0;
}
