/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_aux_irq.h"

#define AUX_BASE 0xfe215000u

struct gic_model_s
{
  int (*handler)(int irq, void *context, void *argument);
  void *argument;
  unsigned int attach_calls, detach_calls, enable_calls, disable_calls;
  int attach_error, detach_error;
  bool attached, enabled;
};

struct slot_model_s
{
  unsigned int pending_calls, handled, quiesces;
  int pending_result, handle_result, quiesce_result;
  bool quiet_after_handle;
  bool pending_flag;
};

struct status_model_s
{
  uint32_t status;
  int read_error;
  unsigned int reads;
};

static struct gic_model_s g_gic;
static struct slot_model_s g_slot[3];
static struct status_model_s g_status;
static struct raspi4b_aux_irq_s g_owner;
static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static int gic_attach(void *context, xcpt_t handler, void *argument)
{
  assert(context == &g_gic && handler != NULL && argument == &g_owner);
  g_gic.attach_calls++;
  if (g_gic.attach_error < 0)
    {
      return g_gic.attach_error;
    }
  if (g_gic.attached)
    {
      return -EBUSY;
    }
  g_gic.handler = handler;
  g_gic.argument = argument;
  g_gic.attached = true;
  return 0;
}

static int gic_detach(void *context, xcpt_t handler, void *argument)
{
  assert(context == &g_gic && handler == g_gic.handler &&
         argument == g_gic.argument);
  g_gic.detach_calls++;
  if (g_gic.detach_error < 0)
    {
      return g_gic.detach_error;
    }
  g_gic.handler = NULL;
  g_gic.argument = NULL;
  g_gic.attached = false;
  return 0;
}

static void gic_enable(void *context)
{
  assert(context == &g_gic && g_gic.attached && !g_gic.enabled);
  g_gic.enable_calls++;
  g_gic.enabled = true;
}

static void gic_disable(void *context)
{
  assert(context == &g_gic);
  g_gic.disable_calls++;
  g_gic.enabled = false;
}

static int mmio_read(void *context, uintptr_t address, uint32_t *value)
{
  assert(context == &g_status && address == AUX_BASE && value != NULL);
  g_status.reads++;
  if (g_status.read_error < 0)
    {
      return g_status.read_error;
    }
  *value = g_status.status;
  return 0;
}

static void mmio_barrier(void *context)
{
  assert(context == &g_status);
}

static int slot_pending(void *argument)
{
  struct slot_model_s *slot = argument;
  slot->pending_calls++;
  if (slot->pending_result != 0)
    {
      return slot->pending_result;
    }
  return slot->pending_flag ? 1 : 0;
}

static int slot_handle(void *argument)
{
  struct slot_model_s *slot = argument;
  slot->handled++;
  if (slot->handle_result < 0)
    {
      return slot->handle_result;
    }
  if (slot->quiet_after_handle)
    {
      slot->pending_flag = false;
    }
  return slot->handle_result;
}

static int slot_quiesce(void *argument)
{
  struct slot_model_s *slot = argument;
  slot->quiesces++;
  if (slot->quiesce_result < 0)
    {
      return slot->quiesce_result;
    }
  slot->pending_flag = false;
  return slot->quiesce_result;
}

static void reset(void)
{
  memset(&g_gic, 0, sizeof(g_gic));
  memset(g_slot, 0, sizeof(g_slot));
  memset(&g_status, 0, sizeof(g_status));
  memset(&g_owner, 0, sizeof(g_owner));
  g_interrupt = false;
  for (unsigned int i = 0; i < 3; i++)
    {
      g_slot[i].pending_result = 0;
      g_slot[i].handle_result = 0;
      g_slot[i].quiesce_result = 0;
      g_slot[i].quiet_after_handle = true;
    }
}

static void init_owner(void)
{
  struct raspi4b_aux_irq_config_s config =
    {
      .aux_base = AUX_BASE,
      .aux_size = 8,
      .gic = {gic_attach, gic_detach, gic_enable, gic_disable, &g_gic},
      .mmio = {mmio_read, mmio_barrier, &g_status}
    };
  assert(raspi4b_aux_irq_initialize(&g_owner, &config) == 0);
}

static struct raspi4b_aux_irq_handler_s handler(unsigned int i)
{
  struct raspi4b_aux_irq_handler_s h =
    {slot_pending, slot_handle, slot_quiesce, &g_slot[i]};
  return h;
}

int main(void)
{
  /* Argument and validity checks. */
  reset();
  struct raspi4b_aux_irq_config_s bad = {0};
  assert(raspi4b_aux_irq_initialize(NULL, &bad) == -EINVAL);
  assert(raspi4b_aux_irq_initialize(&g_owner, NULL) == -EINVAL);
  assert(raspi4b_aux_irq_initialize(&g_owner, &bad) == -EINVAL);

  /* Initialize publishes identity without touching hardware. */
  reset();
  init_owner();
  assert(g_owner.ready && g_owner.identity == &g_owner && !g_owner.attached);
  assert(g_status.reads == 0 && !g_gic.attached);
  assert(raspi4b_aux_irq_initialize(&g_owner, &bad) == -EINVAL);

  /* An interrupt needs attached/enabled/owned sources. */
  g_owner.enabled = true;
  assert(raspi4b_aux_irq_enable(&g_owner) == -EINVAL);
  g_owner.enabled = false;

  /* Attach UART only; the handler is installed, the line stays masked. */
  struct raspi4b_aux_irq_handler_s uart = handler(0);
  assert(raspi4b_aux_irq_attach(&g_owner, RASPI4B_AUX_IRQ_UART, NULL) == -EINVAL);
  assert(raspi4b_aux_irq_attach(&g_owner, RASPI4B_AUX_IRQ_SLOTS, &uart) == -EINVAL);
  assert(raspi4b_aux_irq_attach(&g_owner, RASPI4B_AUX_IRQ_UART, &uart) == 0);
  assert(g_gic.attached && !g_gic.enabled && g_owner.attached &&
         (g_owner.active == 1) && raspi4b_aux_irq_enable(&g_owner) == 0);
  assert(g_gic.enabled);

  /* UART pending bit dispatches exactly its own handler. */
  g_status.status = 1;
  g_slot[0].pending_flag = true;
  assert(g_gic.handler((int)RASPI4B_AUX_IRQ_LINE, NULL, &g_owner) == 0);
  assert(g_slot[0].handled == 1 && g_owner.dispatches == 1 &&
         g_owner.handled == 1);

  /* A top-level bit with no owner is never silently ignored. */
  g_status.status = 2u;
  assert(g_gic.handler((int)RASPI4B_AUX_IRQ_LINE, NULL, &g_owner) == -ENOENT);
  assert(g_owner.fault && !g_owner.enabled && !g_gic.enabled);
  assert(raspi4b_aux_irq_enable(&g_owner) == -EUCLEAN);
  assert(raspi4b_aux_irq_detach(&g_owner, RASPI4B_AUX_IRQ_UART) == -EUCLEAN);

  /* Recovery close after repair, then a fresh multi-source session. */
  reset();
  init_owner();
  uart = handler(0);
  assert(raspi4b_aux_irq_attach(&g_owner, RASPI4B_AUX_IRQ_UART, &uart) == 0);
  assert(raspi4b_aux_irq_enable(&g_owner) == 0);
  g_status.status = 1;
  g_slot[0].pending_flag = true;
  g_slot[0].handle_result = -EIO;
  assert(g_gic.handler((int)RASPI4B_AUX_IRQ_LINE, NULL, &g_owner) == -EIO);
  assert(g_owner.fault && !g_gic.enabled);
  g_slot[0].handle_result = 0;
  assert(raspi4b_aux_irq_recover_close(&g_owner) == 0 &&
         !g_gic.attached && g_owner.identity == NULL);

  /* Two sources share the line; each pending source is handled once. */
  reset();
  init_owner();
  uart = handler(0);
  struct raspi4b_aux_irq_handler_s spi = handler(1);
  assert(raspi4b_aux_irq_attach(&g_owner, RASPI4B_AUX_IRQ_UART, &uart) == 0);
  assert(raspi4b_aux_irq_attach(&g_owner, RASPI4B_AUX_IRQ_SPI1, &spi) == 0);
  assert(g_gic.attach_calls == 1);
  assert(raspi4b_aux_irq_attach(&g_owner, RASPI4B_AUX_IRQ_UART, &uart) == -EBUSY);
  assert(raspi4b_aux_irq_enable(&g_owner) == 0);
  g_status.status = 3;
  g_slot[0].pending_flag = true;
  g_slot[1].pending_flag = true;
  assert(g_gic.handler((int)RASPI4B_AUX_IRQ_LINE, NULL, &g_owner) == 0);
  assert(g_slot[0].handled == 1 && g_slot[1].handled == 1);

  /* Detach quiesces the source, keeps the line masked on failure, then removes it. */
  g_status.status = 1;
  g_slot[0].pending_flag = true;
  g_slot[0].quiesce_result = -EIO;
  assert(raspi4b_aux_irq_detach(&g_owner, RASPI4B_AUX_IRQ_UART) == -EIO);
  assert(!g_gic.enabled && g_owner.fault);
  g_slot[0].quiesce_result = 0;
  g_slot[0].pending_flag = false;
  g_owner.fault = false;
  assert(raspi4b_aux_irq_detach(&g_owner, RASPI4B_AUX_IRQ_UART) == 0);
  assert(g_slot[0].quiesces == 2);
  assert(g_gic.attached && (g_owner.active == 2));
  assert(raspi4b_aux_irq_detach(&g_owner, RASPI4B_AUX_IRQ_SPI1) == 0);
  assert(!g_gic.attached && raspi4b_aux_irq_close(&g_owner) == 0);

  /* In interrupt context no lifecycle call is allowed. */
  reset();
  init_owner();
  g_interrupt = true;
  assert(raspi4b_aux_irq_attach(&g_owner, 0, &uart) == -EPERM);
  assert(raspi4b_aux_irq_enable(&g_owner) == -EPERM);
  assert(raspi4b_aux_irq_close(&g_owner) == -EPERM);

  puts("BCM2835 AUX IRQ dispatcher tests passed.");
  return 0;
}
