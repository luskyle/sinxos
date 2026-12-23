/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "raspi4b_hdmi_l2.h"

static struct raspi4b_hdmi_resources_s g_resources;
static uint32_t g_status;
static uint32_t g_mask;
static unsigned int g_reads;
static unsigned int g_writes;
static bool g_interrupt;
static bool g_fail_write;
static bool g_fail_read;
static int g_irq_attached;
static int g_irq_enabled;
static unsigned int g_irq_attach_calls;
static unsigned int g_irq_detach_calls;
static unsigned int g_irq_enable_calls;
static unsigned int g_irq_disable_calls;
static xcpt_t g_irq_handler;
static void *g_irq_argument;
static bool g_fail_irq_attach;
static bool g_fail_irq_enable;
static bool g_fail_irq_disable;
static bool g_fail_irq_detach;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

uint32_t getreg32(unsigned long address)
{
  assert(address == UINT32_C(0xfef00100) ||
         address == UINT32_C(0xfef00100) + 0x0cu);
  g_reads++;
  if (g_fail_read)
    {
      return UINT32_MAX;
    }
  return address == UINT32_C(0xfef00100) ? g_status : g_mask;
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == UINT32_C(0xfef00100) + 0x08u ||
         address == UINT32_C(0xfef00100) + 0x10u ||
         address == UINT32_C(0xfef00100) + 0x14u);
  g_writes++;
  if (g_fail_write)
    {
      return;
    }
  if (address == UINT32_C(0xfef00100) + 0x08u)
    {
      g_status &= ~value;
    }
  else if (address == UINT32_C(0xfef00100) + 0x10u)
    {
      g_mask |= value;
    }
  else
    {
      g_mask &= ~value;
    }
}

void ARM64_DSB(void)
{
}

int irq_attach_exclusive(int irq, xcpt_t isr, void *argument)
{
  assert(irq == 128 && isr != NULL);
  if (g_fail_irq_attach)
    {
      g_fail_irq_attach = false;
      return -EIO;
    }
  assert(!g_irq_attached);
  g_irq_attached = true;
  g_irq_handler = isr;
  g_irq_argument = argument;
  g_irq_attach_calls++;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t isr, void *argument)
{
  assert(irq == 128 && isr == g_irq_handler && argument == g_irq_argument);
  assert(g_irq_attached);
  if (g_fail_irq_detach)
    {
      g_fail_irq_detach = false;
      return -EIO;
    }
  g_irq_attached = false;
  g_irq_detach_calls++;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(irq == 128 && g_irq_attached);
  if (g_fail_irq_enable)
    {
      g_fail_irq_enable = false;
      return;
    }
  g_irq_enabled = true;
  g_irq_enable_calls++;
}

void up_disable_irq(int irq)
{
  assert(irq == 128 && g_irq_attached);
  if (g_fail_irq_disable)
    {
      g_fail_irq_disable = false;
      return;
    }
  g_irq_enabled = false;
  g_irq_disable_calls++;
}

static int test_dispatch(void *context, uint32_t pending)
{
  (void)context;
  (void)pending;
  return 0;
}

static uint32_t g_client0;
static uint32_t g_client1;

static int client0_dispatch(void *context, uint32_t pending)
{
  (void)context;
  g_client0 |= pending;
  return 0;
}

static int client1_dispatch(void *context, uint32_t pending)
{
  (void)context;
  g_client1 |= pending;
  return 0;
}

static void resource_init(void)
{
  unsigned int line;

  memset(&g_resources, 0, sizeof(g_resources));
  g_resources.port[0].present = true;
  g_resources.port[0].active = true;
  g_resources.port[0].window[9].base = UINT32_C(0xfef00100);
  g_resources.port[0].window[9].size = 0x30u;
  g_resources.port[1].present = true;
  g_resources.port[1].active = true;
  g_resources.port[1].window[9].base = UINT32_C(0xfef00100);
  g_resources.port[1].window[9].size = 0x30u;
  for (line = 0; line < RASPI4B_HDMI_LINE_COUNT; line++)
    {
      static const uint8_t lines0[] = { 0, 1, 2, 3, 4, 5 };
      static const uint8_t lines1[] = { 8, 7, 6, 9, 10, 11 };
      g_resources.port[0].l2_line[line] = lines0[line];
      g_resources.port[1].l2_line[line] = lines1[line];
    }
}

static void reset(uint32_t mask, uint32_t status)
{
  g_mask = mask;
  g_status = status;
  g_reads = 0;
  g_writes = 0;
  g_interrupt = false;
  g_fail_write = false;
  g_fail_read = false;
  g_irq_attached = false;
  g_irq_enabled = false;
  g_irq_attach_calls = 0u;
  g_irq_detach_calls = 0u;
  g_irq_enable_calls = 0u;
  g_irq_disable_calls = 0u;
  g_irq_handler = NULL;
  g_irq_argument = NULL;
  g_fail_irq_attach = false;
  g_fail_irq_enable = false;
  g_fail_irq_disable = false;
  g_fail_irq_detach = false;
  resource_init();
}

static void normal(void)
{
  struct raspi4b_hdmi_l2_controller_s controller = {0};
  struct raspi4b_hdmi_l2_s zero = {0};
  struct raspi4b_hdmi_l2_s one = {0};
  uint32_t pending;

  reset(0xffffffffu, 0x3ffu);
  assert(raspi4b_hdmi_l2_controller_initialize(NULL, &g_resources) == -EINVAL);
  assert(g_reads == 0u && g_writes == 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) ==
         0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_l2_initialize(&one, &controller, 1u) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_clear(&zero) == 0 && (g_status & 0x3fu) == 0u);
  assert(raspi4b_hdmi_l2_unmask(&zero) == 0);
  assert(raspi4b_hdmi_l2_mask(&zero) == 0);
  assert(raspi4b_hdmi_l2_stop(&zero) == 0 && !zero.session.active);
  assert(raspi4b_hdmi_l2_start(&one) == 0);
  g_status |= 0xfc0u;
  assert(raspi4b_hdmi_l2_mask(&one) == 0);
  assert(raspi4b_hdmi_l2_clear(&one) == 0);
  assert(raspi4b_hdmi_l2_stop(&one) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_set_dispatch(&zero, test_dispatch, NULL) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_attach(&controller) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_enable(&controller) == -EINVAL);
  assert(raspi4b_hdmi_l2_unmask(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_enable(&controller) == 0);
  assert(g_irq_enabled && g_irq_attached && g_irq_handler != NULL);
  g_status |= 0x3fu;
  assert(g_irq_handler(128, NULL, g_irq_argument) == 0);
  assert((g_status & 0x3fu) == 0u);
  assert(raspi4b_hdmi_l2_controller_parent_disable(&controller) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_detach(&controller) == 0);
  assert(raspi4b_hdmi_l2_stop(&zero) == 0);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_close(&one) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);
  (void)pending;
}

static void clients(void)
{
  struct raspi4b_hdmi_l2_controller_s controller = {0};
  struct raspi4b_hdmi_l2_s zero = {0};
  struct raspi4b_hdmi_l2_s one = {0};

  reset(0xffffffffu, 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) ==
         0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_l2_initialize(&one, &controller, 1u) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_attach(&controller) == 0);
  assert(raspi4b_hdmi_l2_client_start(
    &zero, RASPI4B_HDMI_L2_CLIENT_HPD, client0_dispatch, NULL) == 0);
  assert(raspi4b_hdmi_l2_client_start(
    &zero, RASPI4B_HDMI_L2_CLIENT_CEC, client1_dispatch, NULL) == 0);
  assert((g_mask & (UINT32_C(0x10) | UINT32_C(0x20) |
                    UINT32_C(0x01) | UINT32_C(0x02))) == 0u);
  g_status = UINT32_C(0x30) | UINT32_C(0x03);
  assert(g_irq_handler != NULL);
  assert(raspi4b_hdmi_l2_controller_parent_enable(&controller) == 0);
  assert(g_irq_handler(128, NULL, g_irq_argument) == 0);
  assert(g_client0 == UINT32_C(0x30) && g_client1 == UINT32_C(0x03));
  assert(raspi4b_hdmi_l2_controller_parent_disable(&controller) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_detach(&controller) == 0);
  assert(raspi4b_hdmi_l2_client_stop(
    &zero, RASPI4B_HDMI_L2_CLIENT_HPD) == 0);
  assert(raspi4b_hdmi_l2_client_start(
    &zero, RASPI4B_HDMI_L2_CLIENT_HPD, client0_dispatch, NULL) == 0);
  assert(raspi4b_hdmi_l2_client_stop(
    &zero, RASPI4B_HDMI_L2_CLIENT_CEC) == 0);
  assert(raspi4b_hdmi_l2_client_stop(
    &zero, RASPI4B_HDMI_L2_CLIENT_HPD) == 0);
  assert(raspi4b_hdmi_l2_stop(&zero) == 0);
  assert(raspi4b_hdmi_l2_start(&one) == 0);
  assert(raspi4b_hdmi_l2_client_start(
    &one, RASPI4B_HDMI_L2_CLIENT_HPD, client0_dispatch, NULL) == 0);
  assert(raspi4b_hdmi_l2_client_start(
    &one, RASPI4B_HDMI_L2_CLIENT_CEC, client1_dispatch, NULL) == 0);
  assert((g_mask & UINT32_C(0x40)) != 0u &&
         (g_mask & UINT32_C(0x200)) != 0u &&
         (g_mask & UINT32_C(0x80)) == 0u &&
         (g_mask & UINT32_C(0x100)) == 0u &&
         (g_mask & UINT32_C(0x400)) == 0u &&
         (g_mask & UINT32_C(0x800)) == 0u);
  assert(raspi4b_hdmi_l2_client_stop(
    &one, RASPI4B_HDMI_L2_CLIENT_CEC) == 0);
  assert(raspi4b_hdmi_l2_client_stop(
    &one, RASPI4B_HDMI_L2_CLIENT_HPD) == 0);
  assert(raspi4b_hdmi_l2_stop(&one) == 0);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_close(&one) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);
}

static void managed_parent_lease(void)
{
  struct raspi4b_hdmi_l2_controller_s controller = {0};
  struct raspi4b_hdmi_l2_s zero = {0};
  struct raspi4b_hdmi_l2_s one = {0};

  reset(0xffffffffu, 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) == 0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_l2_initialize(&one, &controller, 1u) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_start(&one) == 0);
  assert(raspi4b_hdmi_l2_set_dispatch(&zero, test_dispatch, NULL) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_acquire(&controller) == 0);
  assert(g_irq_attached && !g_irq_enabled && controller.parent_users == 1u);
  assert(raspi4b_hdmi_l2_controller_parent_acquire(&controller) == 0);
  assert(g_irq_attached && !g_irq_enabled && controller.parent_users == 2u);
  assert(raspi4b_hdmi_l2_controller_parent_release(&controller) == 0);
  assert(controller.parent_users == 1u);
  assert(raspi4b_hdmi_l2_unmask(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_arm(&controller) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_acquire(&controller) == 0);
  assert(controller.parent_users == 2u && g_irq_enabled);
  assert(g_irq_enabled && g_irq_handler != NULL);
  assert(raspi4b_hdmi_l2_controller_parent_disable(&controller) == -EBUSY);
  assert(raspi4b_hdmi_l2_controller_parent_detach(&controller) == -EBUSY);
  assert(raspi4b_hdmi_l2_controller_parent_disarm(&controller) == 0);
  assert(!g_irq_enabled && g_irq_attached);
  assert(raspi4b_hdmi_l2_controller_parent_arm(&controller) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_disarm(&controller) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_release(&controller) == 0);
  assert(controller.parent_users == 1u && g_irq_attached && g_irq_enabled);
  assert(raspi4b_hdmi_l2_controller_parent_release(&controller) == 0);
  assert(controller.parent_users == 0u && !g_irq_attached && !g_irq_enabled);
  assert(raspi4b_hdmi_l2_controller_parent_release(&controller) == -EINVAL);
  assert(raspi4b_hdmi_l2_stop(&zero) == 0);
  assert(raspi4b_hdmi_l2_stop(&one) == 0);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_close(&one) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);
}

static void failures(void)
{
  struct raspi4b_hdmi_l2_controller_s controller = {0};
  struct raspi4b_hdmi_l2_s zero = {0};
  uint32_t pending;

  reset(0xffffffffu, 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) ==
         0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  g_interrupt = true;
  assert(raspi4b_hdmi_l2_start(&zero) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  g_interrupt = true;
  assert(raspi4b_hdmi_l2_take(&zero, &pending) == 0);
  g_interrupt = false;
  assert(raspi4b_hdmi_l2_stop(&zero) == 0);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);

  reset(0xffffffffu, 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) ==
         0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_unmask(&zero) == 0);
  g_fail_read = true;
  assert(raspi4b_hdmi_l2_mask(&zero) == -EIO || raspi4b_hdmi_l2_mask(&zero) == -EUCLEAN);
  assert(zero.fault);
  g_fail_read = false;
  assert(raspi4b_hdmi_l2_recover_close(&zero) == 0 && !zero.fault);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);

  reset(0xffffffffu, 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) ==
         0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_unmask(&zero) == 0);
  g_fail_write = true;
  assert((raspi4b_hdmi_l2_mask(&zero) == -EIO || raspi4b_hdmi_l2_mask(&zero) == -EUCLEAN) && zero.fault);
  g_fail_write = false;
  assert(raspi4b_hdmi_l2_recover_close(&zero) == 0 && !zero.fault);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);

  reset(0xffffffffu, 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) ==
         0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_set_dispatch(&zero, (bcm2711_hdmi_l2_dispatch_t)1,
                                      NULL) == 0);
  g_fail_irq_attach = true;
  assert(raspi4b_hdmi_l2_controller_parent_attach(&controller) == -EIO);
  assert(raspi4b_hdmi_l2_controller_parent_attach(&controller) == 0);
  assert(raspi4b_hdmi_l2_unmask(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_enable(&controller) == 0);
  assert(raspi4b_hdmi_l2_mask(&zero) == -EBUSY);
  assert(raspi4b_hdmi_l2_controller_parent_recover_close(&controller) == 0);
  assert(!zero.session.active);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);

  reset(0xffffffffu, 0u);
  assert(raspi4b_hdmi_l2_controller_initialize(&controller, &g_resources) ==
         0);
  assert(raspi4b_hdmi_l2_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_l2_start(&zero) == 0);
  assert(raspi4b_hdmi_l2_set_dispatch(&zero, test_dispatch, NULL) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_attach(&controller) == 0);
  assert(raspi4b_hdmi_l2_unmask(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_enable(&controller) == 0);
  assert(raspi4b_hdmi_l2_controller_parent_disable(&controller) == 0);
  g_fail_irq_detach = true;
  assert(raspi4b_hdmi_l2_controller_parent_detach(&controller) == -EIO);
  assert(g_irq_attached);
  assert(raspi4b_hdmi_l2_controller_parent_recover_close(&controller) == 0);
  assert(!g_irq_attached && !zero.session.active);
  assert(raspi4b_hdmi_l2_close(&zero) == 0);
  assert(raspi4b_hdmi_l2_controller_close(&controller) == 0);
}

int main(void)
{
  normal();
  clients();
  managed_parent_lease();
  failures();
  puts("Pi 4B HDMI L2 session tests passed.");
  return 0;
}
