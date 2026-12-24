/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dma_irq_shared.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"
#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/semaphore.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/libs/timers/watchdog.h"
#include "sinxos/string.h"
#include "drivers/dma/bcm2835_dma.h"
#include "raspi4b_dma.h"

#define SHARED_SLOTS 2u
#define SHARED_WAIT_US 1000000u

struct shared_slot_s
{
  struct bcm2835_dma_channel_s channel;
  sem_t done;
  bool semaphore_initialized;
};

static spinlock_t g_shared_lock = SP_UNLOCKED;
static spinlock_t g_shared_irq_lock = SP_UNLOCKED;
static struct shared_slot_s g_slots[SHARED_SLOTS];
static unsigned int g_shared_irq;
static bool g_shared_irq_attached;
static bool g_shared_irq_quiesced;
static uint32_t g_enable_saved;
static uint32_t g_enable_owned_mask;
static bool g_enable_owned;

static unsigned long shared_event_lock(void *context)
{
  (void)context;
  return spin_lock_irqsave(&g_shared_lock);
}

static void shared_event_unlock(void *context, unsigned long flags)
{
  (void)context;
  spin_unlock_irqrestore(&g_shared_lock, flags);
}

static int shared_event_wait(void *context, unsigned int timeout_us)
{
  struct shared_slot_s *slot = context;
  return nxsem_tickwait_uninterruptible(&slot->done, USEC2TICK(timeout_us));
}

static int shared_event_notify(void *context)
{
  struct shared_slot_s *slot = context;
  return nxsem_post(&slot->done);
}

static uint64_t shared_event_time(void *context)
{
  uint64_t count;
  uint64_t frequency;
  (void)context;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (count));
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (frequency));
  return (count / frequency) * 1000000u +
         (count % frequency) * 1000000u / frequency;
}

static int shared_irq_handler(int irq, void *context, void *argument)
{
  irqstate_t flags;
  int ret = 0;
  unsigned int i;

  (void)context;
  (void)argument;
  flags = spin_lock_irqsave(&g_shared_irq_lock);
  if (!g_shared_irq_quiesced && g_shared_irq_attached &&
      irq == (int)g_shared_irq)
    {
      for (i = 0; i < SHARED_SLOTS; i++)
        {
          if (g_slots[i].semaphore_initialized)
            {
              int slot_ret =
                bcm2835_dma_channel_interrupt(&g_slots[i].channel);
              if (slot_ret < 0 && ret == 0)
                {
                  ret = slot_ret;
                }
            }
        }
    }
  spin_unlock_irqrestore(&g_shared_irq_lock, flags);
  return ret;
}

static int shared_irq_attach(unsigned int irq)
{
  irqstate_t flags;
  int ret;

  if (g_shared_irq_attached || g_shared_irq_quiesced || irq < 32u ||
      irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  g_shared_irq = irq;
  ret = irq_attach_exclusive((int)irq, shared_irq_handler, NULL);
  if (ret < 0)
    {
      return ret;
    }
  flags = spin_lock_irqsave(&g_shared_irq_lock);
  g_shared_irq_attached = true;
  g_shared_irq_quiesced = false;
  spin_unlock_irqrestore(&g_shared_irq_lock, flags);
  return 0;
}

static void shared_irq_mask(void)
{
  irqstate_t flags;

  if (!g_shared_irq_attached)
    {
      return;
    }
  flags = spin_lock_irqsave(&g_shared_irq_lock);
  up_disable_irq((int)g_shared_irq);
  g_shared_irq_quiesced = true;
  spin_unlock_irqrestore(&g_shared_irq_lock, flags);
}

static void shared_irq_unmask(void)
{
  irqstate_t flags;

  if (!g_shared_irq_attached)
    {
      return;
    }
  flags = spin_lock_irqsave(&g_shared_irq_lock);
  g_shared_irq_quiesced = false;
  spin_unlock_irqrestore(&g_shared_irq_lock, flags);
  up_enable_irq((int)g_shared_irq);
}

static int shared_irq_detach(void)
{
  irqstate_t flags;
  int ret;

  shared_irq_mask();
  if (!g_shared_irq_attached)
    {
      return 0;
    }
  ret = irq_detach_exclusive((int)g_shared_irq, shared_irq_handler, NULL);
  if (ret == 0)
    {
      flags = spin_lock_irqsave(&g_shared_irq_lock);
      g_shared_irq_attached = false;
      g_shared_irq_quiesced = false;
      spin_unlock_irqrestore(&g_shared_irq_lock, flags);
    }
  return ret;
}

static int shared_enable_arm(uintptr_t base, uint32_t bits)
{
  volatile uint32_t *reg;
  uint32_t saved;
  uint32_t armed;

  if (bits == 0 || base > UINTPTR_MAX - 0xff0u - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  reg = (volatile uint32_t *)(base + 0xff0u);
  saved = *reg;
  if (saved == UINT32_MAX)
    {
      return -EIO;
    }
  armed = saved | bits;
  g_enable_saved = saved;
  g_enable_owned_mask = bits;
  g_enable_owned = true;
  *reg = armed;
  __asm__ volatile ("dsb sy" ::: "memory");
  return *reg == armed ? 0 : -EIO;
}

static int shared_enable_restore(uintptr_t base, uint32_t *observed)
{
  volatile uint32_t *reg;
  uint32_t restored;
  int ret = 0;

  if (!g_enable_owned)
    {
      return 0;
    }
  reg = (volatile uint32_t *)(base + 0xff0u);
  restored = (*reg & ~g_enable_owned_mask) |
             (g_enable_saved & g_enable_owned_mask);
  *reg = restored;
  __asm__ volatile ("dsb sy" ::: "memory");
  if (*reg != restored)
    {
      ret = -EIO;
    }
  if (observed != NULL)
    {
      *observed = *reg;
    }
  if (ret == 0)
    {
      g_enable_saved = 0;
      g_enable_owned_mask = 0;
      g_enable_owned = false;
    }
  return ret;
}

int raspi4b_dma_irq_shared_selftest(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_dma_test_result_s *result)
{
  struct raspi4b_dma_resources_s resources;
  struct bcm2835_dma_cb_s *control = NULL;
  unsigned char *source = NULL;
  unsigned char *destination = NULL;
  struct file guard;
  struct watchdog_status_s watchdog_status;
  uint32_t source_dma[SHARED_SLOTS] = {0};
  uint32_t destination_dma[SHARED_SLOTS] = {0};
  uint32_t control_dma[SHARED_SLOTS] = {0};
  unsigned int selected[SHARED_SLOTS] = {0};
  unsigned int irq = 0;
  unsigned int i;
  unsigned int j;
  bool ready[SHARED_SLOTS] = {false, false};
  bool enable_armed = false;
  bool enable_restored = false;
  bool irq_attached = false;
  bool irq_detached = false;
  bool guard_open = false;
  bool guarded = false;
  bool guard_stopped = false;
  int reset = 0;
  int cleanup = 0;
  int ret;

  if (result == NULL || fdt == NULL || fdt_size == 0)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(g_slots, 0, sizeof(g_slots));
  memset(&guard, 0, sizeof(guard));
  result->stage = 1;
  ret = raspi4b_dma_discover(fdt, fdt_size, &resources);
  if (ret < 0)
    {
      return ret;
    }

  source = kmm_memalign(64, 256u * SHARED_SLOTS);
  destination = kmm_memalign(64, 256u * SHARED_SLOTS);
  control = kmm_memalign(64, sizeof(*control) * SHARED_SLOTS);
  if (source == NULL || destination == NULL || control == NULL)
    {
      ret = -ENOMEM;
      goto out;
    }

  result->stage = 2;
  for (i = 0; i < 11u && selected[1] == 0; i++)
    {
      if ((resources.channel_mask & (1u << i)) == 0)
        {
          continue;
        }
      for (j = i + 1u; j < 11u; j++)
        {
          if ((resources.channel_mask & (1u << j)) == 0 ||
              resources.irq[i] != resources.irq[j])
            {
              continue;
            }
          selected[0] = i;
          selected[1] = j;
          irq = resources.irq[i];
          break;
        }
    }
  if (selected[1] == 0)
    {
      ret = -EOPNOTSUPP;
      goto out;
    }

  result->stage = 3;
  for (i = 0; i < SHARED_SLOTS; i++)
    {
      bool idle = false;
      ret = bcm2835_dma_channel_initialize(&g_slots[i].channel,
                                           resources.controller_base,
                                           resources.controller_size,
                                           selected[i], false);
      if (ret == 0)
        {
          ret = bcm2835_dma_channel_is_idle(&g_slots[i].channel, &idle);
        }
      ready[i] = ret == 0 && idle;
      if (!ready[i])
        {
          ret = ret < 0 ? ret : -EBUSY;
          goto out;
        }
      ret = nxsem_init(&g_slots[i].done, 0, 0);
      if (ret == 0)
        {
          g_slots[i].semaphore_initialized = true;
          ret = nxsem_set_protocol(&g_slots[i].done, SEM_PRIO_NONE);
        }
      if (ret < 0)
        {
          goto out;
        }
    }

  result->stage = 4;
  ret = file_open(&guard, "/dev/watchdog0", O_RDWR);
  guard_open = ret == 0;
  if (ret == 0)
    {
      ret = file_ioctl(&guard, WDIOC_GETSTATUS,
                       (unsigned long)(uintptr_t)&watchdog_status);
      if (ret == 0 && (watchdog_status.flags & WDFLAGS_ACTIVE) != 0)
        {
          ret = -EBUSY;
        }
    }
  if (ret == 0)
    {
      ret = file_ioctl(&guard, WDIOC_SETTIMEOUT, 15000);
    }
  if (ret == 0)
    {
      ret = file_ioctl(&guard, WDIOC_START, 0);
      guarded = ret == 0;
    }
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 5;
  ret = shared_enable_arm(resources.controller_base,
                          (1u << selected[0]) | (1u << selected[1]));
  enable_armed = ret == 0 || g_enable_owned;
  for (i = 0; ret == 0 && i < SHARED_SLOTS; i++)
    {
      struct bcm2835_dma_event_ops_s event =
        {
          .lock = shared_event_lock,
          .unlock = shared_event_unlock,
          .wait = shared_event_wait,
          .notify = shared_event_notify,
          .time_us = shared_event_time,
          .context = &g_slots[i]
        };
      ret = bcm2835_dma_channel_enable_irq(&g_slots[i].channel, &event);
    }
  if (ret == 0)
    {
      ret = shared_irq_attach(irq);
      irq_attached = ret == 0;
      shared_irq_mask();
    }
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 6;
  for (i = 0; i < SHARED_SLOTS; i++)
    {
      unsigned int offset = i * 256u;
      for (j = 0; j < 256u; j++)
        {
          source[offset + j] = (unsigned char)(j * 29u + i * 17u + 0x31u);
        }
      memset(destination + offset, 0, 256u);
      ret = raspi4b_dma_translate_ram(fdt, fdt_size,
                                      (uintptr_t)(source + offset), 256u,
                                      &source_dma[i]);
      if (ret == 0)
        {
          ret = raspi4b_dma_translate_ram(fdt, fdt_size,
                                          (uintptr_t)(destination + offset),
                                          256u, &destination_dma[i]);
        }
      if (ret == 0)
        {
          ret = raspi4b_dma_translate_ram(fdt, fdt_size,
                                          (uintptr_t)(control + i),
                                          sizeof(*control), &control_dma[i]);
        }
      if (ret < 0)
        {
          goto out;
        }
      ret = bcm2835_dma_memcpy_start(&g_slots[i].channel,
                                     destination + offset, destination_dma[i],
                                     source + offset, source_dma[i], 256u,
                                     control + i, control_dma[i]);
      if (ret < 0)
        {
          goto out;
        }
    }

  result->stage = 7;
  shared_irq_unmask();
  for (i = 0; i < SHARED_SLOTS; i++)
    {
      ret = bcm2835_dma_memcpy_wait(&g_slots[i].channel,
                                    destination + i * 256u, 256u,
                                    SHARED_WAIT_US);
      if (ret < 0)
        {
          goto out;
        }
      if (memcmp(destination + i * 256u, source + i * 256u, 256u) != 0 ||
          g_slots[i].channel.irq_count != 1u ||
          g_slots[i].channel.irq_waits == 0u)
        {
          ret = -EIO;
          goto out;
        }
    }

out:
  result->irq = irq;
  result->irq_count = g_slots[0].channel.irq_count +
                      g_slots[1].channel.irq_count;
  result->irq_waits = g_slots[0].channel.irq_waits +
                      g_slots[1].channel.irq_waits;
  result->last_cs = g_slots[0].channel.last_cs;
  result->last_addr = g_slots[0].channel.last_addr;
  result->controller_enable =
    *(volatile uint32_t *)(resources.controller_base + 0xff0u);
  shared_irq_mask();
  for (i = 0; i < SHARED_SLOTS; i++)
    {
      if (!ready[i])
        {
          continue;
        }
      int current = bcm2835_dma_channel_reset(&g_slots[i].channel);
      if (current < 0)
        {
          reset = -EUCLEAN;
          if (ret == 0)
            {
              ret = reset;
            }
        }
    }
  if (reset == 0 && irq_attached)
    {
      cleanup = shared_irq_detach();
      irq_detached = cleanup == 0;
      if (cleanup < 0 && ret == 0)
        {
          ret = -EUCLEAN;
        }
    }
  else
    {
      irq_detached = !irq_attached;
      cleanup = reset;
    }
  if (irq_attached && irq_detached)
    {
      for (i = 0; i < SHARED_SLOTS; i++)
        {
          bcm2835_dma_channel_disable_irq(&g_slots[i].channel);
        }
    }
  if (enable_armed && reset == 0 && cleanup == 0 && irq_detached)
    {
      int restore = shared_enable_restore(resources.controller_base,
                                          &result->controller_enable_after);
      enable_restored = restore == 0;
      if (restore < 0 && ret == 0)
        {
          ret = -EUCLEAN;
        }
    }
  else if (!enable_armed)
    {
      result->controller_enable_after = result->controller_enable;
      enable_restored = true;
    }
  else if (enable_armed)
    {
      result->controller_enable_after =
        *(volatile uint32_t *)(resources.controller_base + 0xff0u);
    }
  result->controller_enable_restored = enable_restored;
  result->irq_detached = irq_detached;
  if (guarded && reset == 0 && cleanup == 0 && irq_detached &&
      enable_restored)
    {
      if (file_ioctl(&guard, WDIOC_STOP, 0) == 0)
        {
          guard_stopped = true;
        }
      else if (ret == 0)
        {
          ret = -EUCLEAN;
        }
    }
  if (guard_open && (!guarded || guard_stopped) && reset == 0 &&
      cleanup == 0 && irq_detached && enable_restored)
    {
      if (file_close(&guard) < 0 && ret == 0)
        {
          ret = -EUCLEAN;
        }
    }
  if (reset == 0 && cleanup == 0 && irq_detached && enable_restored &&
      (!guarded || guard_stopped || !guard_open))
    {
      kmm_free(control);
      kmm_free(destination);
      kmm_free(source);
      for (i = 0; i < SHARED_SLOTS; i++)
        {
          if (g_slots[i].semaphore_initialized)
            {
              nxsem_destroy(&g_slots[i].done);
            }
        }
    }
  return ret;
}
