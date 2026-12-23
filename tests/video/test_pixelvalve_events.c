/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_pixelvalve_events.h"

#define BASE UINT32_C(0xfe206000)
#define REGISTERS 0x100u
#define INTEN 0x24u
#define INTSTAT 0x28u

static uint32_t g_regs[REGISTERS / 4u];
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_skip_write;
static unsigned int g_fail_read;
static unsigned int g_corrupt_after_write;
static uint32_t g_corrupt_offset;
static bool g_corrupt_armed;
static bool g_interrupt;

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  assert(context == (void *)0x3456 && base == BASE && value != NULL &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS);
  g_reads++;
  if (g_fail_read != 0u && g_reads == g_fail_read)
    {
      return -EIO;
    }
  *value = g_regs[offset / 4u];
  if (g_corrupt_armed && offset == g_corrupt_offset)
    {
      g_corrupt_armed = false;
      *value = ~*value;
    }
  return 0;
}

static int mock_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  assert(context == (void *)0x3456 && base == BASE &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS);
  g_writes++;
  if (g_skip_write != 0u && g_writes == g_skip_write)
    {
      return 0;
    }
  if (offset == INTSTAT)
    {
      g_regs[INTSTAT / 4u] &= ~value;
    }
  else
    {
      g_regs[offset / 4u] = value;
    }
  if (g_corrupt_after_write != 0u && g_writes == g_corrupt_after_write)
    {
      g_corrupt_armed = true;
      g_corrupt_offset = offset;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  assert(context == (void *)0x3456);
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static void reset_model(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_reads = 0u;
  g_writes = 0u;
  g_skip_write = 0u;
  g_fail_read = 0u;
  g_corrupt_after_write = 0u;
  g_corrupt_offset = 0u;
  g_corrupt_armed = false;
  g_interrupt = false;
}

static void initialize_pixelvalve(struct bcm2711_pixelvalve_s *pv)
{
  memset(pv, 0, sizeof(*pv));
  pv->identity = pv;
  pv->ready = true;
  pv->active = true;
  pv->base = BASE;
  pv->ops.read32 = mock_read;
  pv->ops.write32 = mock_write;
  pv->ops.barrier = mock_barrier;
  pv->ops.context = (void *)0x3456;
}

static void initialize_ok(struct bcm2711_pixelvalve_events_s *events,
                          struct bcm2711_pixelvalve_s *pv, uint32_t mask)
{
  initialize_pixelvalve(pv);
  memset(events, 0, sizeof(*events));
  assert(bcm2711_pixelvalve_events_initialize(events, pv, mask) == 0);
}

static void test_initialize_and_arm_service_disarm(void)
{
  struct bcm2711_pixelvalve_events_s events;
  struct bcm2711_pixelvalve_s pv;
  uint32_t serviced;

  reset_model();
  initialize_pixelvalve(&pv);
  memset(&events, 0, sizeof(events));
  assert(bcm2711_pixelvalve_events_initialize(NULL, &pv, 1u) == -EINVAL);
  assert(bcm2711_pixelvalve_events_initialize(&events, NULL, 1u) ==
         -EINVAL);
  assert(bcm2711_pixelvalve_events_initialize(&events, &pv, 0u) ==
         -EINVAL);
  assert(bcm2711_pixelvalve_events_initialize(&events, &pv, 0x400u) ==
         -EINVAL);
  assert(bcm2711_pixelvalve_events_initialize(
           &events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START) == 0);
  assert(events.identity == &events && events.ready && !events.armed &&
         g_reads == 0u && g_writes == 0u);
  assert(bcm2711_pixelvalve_events_initialize(&events, &pv, 1u) ==
         -EBUSY);

  g_regs[INTEN / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  g_regs[INTSTAT / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START |
                         BCM2711_PIXELVALVE_EVENT_VID_IDLE;
  assert(bcm2711_pixelvalve_events_arm(&events) == 0);
  assert(events.armed && events.saved_inten ==
         BCM2711_PIXELVALVE_EVENT_VFP_START &&
         g_regs[INTEN / 4u] == BCM2711_PIXELVALVE_EVENT_VFP_START &&
         g_regs[INTSTAT / 4u] == BCM2711_PIXELVALVE_EVENT_VID_IDLE);
  assert(bcm2711_pixelvalve_events_service(&events, &serviced) == 0 &&
         serviced == 0u);
  g_regs[INTSTAT / 4u] |=
    BCM2711_PIXELVALVE_EVENT_VFP_START | BCM2711_PIXELVALVE_EVENT_VFP_END;
  g_interrupt = true;
  assert(bcm2711_pixelvalve_events_service(&events, &serviced) == 0 &&
         serviced == BCM2711_PIXELVALVE_EVENT_VFP_START);
  g_interrupt = false;
  assert(g_regs[INTSTAT / 4u] ==
         (BCM2711_PIXELVALVE_EVENT_VFP_END |
          BCM2711_PIXELVALVE_EVENT_VID_IDLE));
  assert(events.observed == BCM2711_PIXELVALVE_EVENT_VFP_START &&
         bcm2711_pixelvalve_events_peek(&events, 0xffu) ==
           BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(bcm2711_pixelvalve_events_take(&events, 0xffu) ==
           BCM2711_PIXELVALVE_EVENT_VFP_START &&
         bcm2711_pixelvalve_events_peek(&events, 0xffu) == 0u);
  g_regs[INTSTAT / 4u] = 0u;
  assert(bcm2711_pixelvalve_events_disarm(&events) == 0);
  assert(!events.armed &&
         g_regs[INTEN / 4u] == BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(bcm2711_pixelvalve_events_uninitialize(&events) == 0 &&
         events.identity == NULL);
}

static void test_busy_and_preflight(void)
{
  struct bcm2711_pixelvalve_events_s events;
  struct bcm2711_pixelvalve_s pv;

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  g_regs[INTEN / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START |
                      BCM2711_PIXELVALVE_EVENT_VFP_END;
  assert(bcm2711_pixelvalve_events_arm(&events) == -EBUSY);
  assert(!events.armed && !events.fault && g_writes == 0u);

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  pv.active = false;
  assert(bcm2711_pixelvalve_events_arm(&events) == -EBUSY);
  assert(g_writes == 0u);

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  g_fail_read = 1u;
  assert(bcm2711_pixelvalve_events_arm(&events) == -EIO);
  assert(!events.armed && !events.fault && g_writes == 0u);
}

static void test_arm_disarm_and_service_faults(void)
{
  struct bcm2711_pixelvalve_events_s events;
  struct bcm2711_pixelvalve_s pv;
  uint32_t serviced;

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  g_regs[INTSTAT / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  g_skip_write = 3u;
  assert(bcm2711_pixelvalve_events_arm(&events) == -EUCLEAN);
  assert(events.armed && events.fault && events.last_error == -EUCLEAN);
  g_skip_write = 0u;
  assert(bcm2711_pixelvalve_events_recover_close(&events) == 0);
  assert(!events.armed && !events.fault &&
         (g_regs[INTEN / 4u] & BCM2711_PIXELVALVE_EVENT_VFP_START) == 0u &&
         (g_regs[INTSTAT / 4u] & BCM2711_PIXELVALVE_EVENT_VFP_START) == 0u);

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(bcm2711_pixelvalve_events_arm(&events) == 0);
  g_corrupt_after_write = g_writes + 1u;
  g_regs[INTSTAT / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(bcm2711_pixelvalve_events_service(&events, &serviced) == -EIO);
  assert(events.fault && g_corrupt_offset == INTSTAT);
  g_corrupt_after_write = 0u;
  g_corrupt_armed = false;
  assert(bcm2711_pixelvalve_events_recover_close(&events) == 0);

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(bcm2711_pixelvalve_events_arm(&events) == 0);
  g_regs[INTSTAT / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(bcm2711_pixelvalve_events_disarm(&events) == -EUCLEAN);
  assert(events.armed && events.fault);
  assert(bcm2711_pixelvalve_events_recover_close(&events) == 0);
  assert(!events.armed && !events.fault);

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(bcm2711_pixelvalve_events_arm(&events) == 0);
  g_regs[INTEN / 4u] = 0u;
  assert(bcm2711_pixelvalve_events_disarm(&events) == -EUCLEAN);
  assert(events.armed && events.fault);
  g_regs[INTEN / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(bcm2711_pixelvalve_events_recover_close(&events) == 0);
  assert((g_regs[INTEN / 4u] & BCM2711_PIXELVALVE_EVENT_VFP_START) == 0u);
}

static void test_interrupt_and_pending(void)
{
  struct bcm2711_pixelvalve_events_s events;
  struct bcm2711_pixelvalve_s pv;
  uint32_t serviced;

  reset_model();
  initialize_ok(&events, &pv, BCM2711_PIXELVALVE_EVENT_VFP_START);
  g_interrupt = true;
  assert(bcm2711_pixelvalve_events_arm(&events) == -EPERM);
  g_interrupt = false;
  assert(bcm2711_pixelvalve_events_arm(&events) == 0);
  assert(bcm2711_pixelvalve_events_service_count(&events) == 0u);
  g_regs[INTSTAT / 4u] = BCM2711_PIXELVALVE_EVENT_VID_IDLE;
  assert(bcm2711_pixelvalve_events_service(&events, &serviced) == 0 &&
         serviced == 0u &&
         bcm2711_pixelvalve_events_service_count(&events) == 0u);
  g_regs[INTSTAT / 4u] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(bcm2711_pixelvalve_events_service(&events, &serviced) == 0 &&
         serviced == BCM2711_PIXELVALVE_EVENT_VFP_START &&
         bcm2711_pixelvalve_events_service_count(&events) == 1u);
  assert(bcm2711_pixelvalve_events_uninitialize(&events) == -EBUSY);
  g_interrupt = true;
  assert(bcm2711_pixelvalve_events_disarm(&events) == -EPERM);
  assert(bcm2711_pixelvalve_events_recover_close(&events) == -EPERM);
  g_interrupt = false;
  assert(bcm2711_pixelvalve_events_take(&events, 0xffu) ==
         BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(bcm2711_pixelvalve_events_disarm(&events) == 0);
  assert(g_regs[INTEN / 4u] == 0u);
  assert(bcm2711_pixelvalve_events_recover_close(&events) == 0);
  assert(bcm2711_pixelvalve_events_uninitialize(&events) == 0);
}

int main(void)
{
  reset_model();
  test_initialize_and_arm_service_disarm();
  test_busy_and_preflight();
  test_arm_disarm_and_service_faults();
  test_interrupt_and_pending();
  puts("BCM2711 PixelValve event owner tests passed.");
  return 0;
}
