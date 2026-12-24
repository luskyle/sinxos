/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dma_irq.c
 *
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

#define DMA_IRQ_WAIT_US 1000000u

static spinlock_t g_dma_event_lock = SP_UNLOCKED;
static spinlock_t g_dma_irq_lock = SP_UNLOCKED;
static sem_t g_dma_event;
static bool g_dma_event_initialized;
static bool g_dma_irq_attached;
static bool g_dma_irq_quiesced;
static unsigned int g_dma_irq;
static struct bcm2835_dma_channel_s g_dma_channel;
static uint32_t g_dma_enable_saved;
static unsigned int g_dma_channel_bit;
static bool g_dma_enable_owned;

static unsigned long dma_event_lock(void *context)
{
  (void)context;
  return spin_lock_irqsave(&g_dma_event_lock);
}

static void dma_event_unlock(void *context, unsigned long flags)
{
  (void)context;
  spin_unlock_irqrestore(&g_dma_event_lock, flags);
}

static int dma_event_wait(void *context, unsigned int timeout_us)
{
  (void)context;
  return nxsem_tickwait_uninterruptible(&g_dma_event,
                                        USEC2TICK(timeout_us));
}

static int dma_event_notify(void *context)
{
  (void)context;
  return nxsem_post(&g_dma_event);
}

static uint64_t dma_event_time(void *context)
{
  uint64_t count;
  uint64_t frequency;

  (void)context;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (count));
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (frequency));
  return (count / frequency) * 1000000u +
         (count % frequency) * 1000000u / frequency;
}

static int dma_irq_handler(int irq, void *context, void *arg)
{
  irqstate_t flags;
  int ret = 0;

  (void)context;
  (void)arg;
  flags = spin_lock_irqsave(&g_dma_irq_lock);
  if (!g_dma_irq_quiesced && g_dma_irq_attached &&
      irq == (int)g_dma_irq)
    {
      ret = bcm2835_dma_channel_interrupt(&g_dma_channel);
    }
  spin_unlock_irqrestore(&g_dma_irq_lock, flags);
  return ret;
}

static int dma_irq_setup(unsigned int irq)
{
  irqstate_t flags;
  int ret;

  if (g_dma_irq_attached || g_dma_irq_quiesced ||
      irq < 32u || irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  if (!g_dma_event_initialized)
    {
      ret = nxsem_init(&g_dma_event, 0, 0);
      if (ret < 0)
        {
          return ret;
        }
      g_dma_event_initialized = true;
    }
  ret = nxsem_set_protocol(&g_dma_event, SEM_PRIO_NONE);
  if (ret == 0)
    {
      ret = nxsem_reset(&g_dma_event, 0);
    }
  if (ret == 0)
    {
      g_dma_irq = irq;
      ret = irq_attach_exclusive((int)irq, dma_irq_handler, NULL);
    }
  if (ret < 0)
    {
      return ret;
    }
  flags = spin_lock_irqsave(&g_dma_irq_lock);
  g_dma_irq_attached = true;
  g_dma_irq_quiesced = false;
  spin_unlock_irqrestore(&g_dma_irq_lock, flags);
  up_enable_irq((int)irq);
  return 0;
}

static void dma_irq_quiesce(void)
{
  irqstate_t flags;

  if (!g_dma_irq_attached)
    {
      return;
    }
  flags = spin_lock_irqsave(&g_dma_irq_lock);
  up_disable_irq((int)g_dma_irq);
  g_dma_irq_quiesced = true;
  spin_unlock_irqrestore(&g_dma_irq_lock, flags);
}

static int dma_irq_release(void)
{
  irqstate_t flags;
  int ret = 0;

  dma_irq_quiesce();
  if (g_dma_irq_attached)
    {
      ret = irq_detach_exclusive((int)g_dma_irq, dma_irq_handler, NULL);
      if (ret == 0)
        {
          flags = spin_lock_irqsave(&g_dma_irq_lock);
          g_dma_irq_attached = false;
          g_dma_irq_quiesced = false;
          spin_unlock_irqrestore(&g_dma_irq_lock, flags);
        }
    }
  return ret;
}

static unsigned int dma_irq_shared(unsigned int irq,
                                   const struct raspi4b_dma_resources_s *resources)
{
  unsigned int count = 0;
  unsigned int i;

  for (i = 0; i < 15u; i++)
    {
      if (resources->irq[i] == irq)
        {
          count++;
        }
    }
  return count;
}

static int dma_enable_arm(uintptr_t base, unsigned int channel)
{
  volatile uint32_t *enable;
  uint32_t saved;
  uint32_t armed;

  if (channel >= 32u || base > UINTPTR_MAX - 0xff0u - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  enable = (volatile uint32_t *)(base + 0xff0u);
  saved = *enable;
  if (saved == UINT32_MAX)
    {
      return -EIO;
    }
  armed = saved | (1u << channel);
  g_dma_enable_saved = saved;
  g_dma_channel_bit = 1u << channel;
  g_dma_enable_owned = true;
  *enable = armed;
  __asm__ volatile ("dsb sy" ::: "memory");
  return *enable == armed ? 0 : -EIO;
}

static int dma_enable_restore(uintptr_t base, uint32_t *value_out)
{
  volatile uint32_t *enable;
  uint32_t restored;
  int ret = 0;

  if (!g_dma_enable_owned)
    {
      return 0;
    }
  enable = (volatile uint32_t *)(base + 0xff0u);
  restored = (*enable & ~g_dma_channel_bit) |
             (g_dma_enable_saved & g_dma_channel_bit);
  *enable = restored;
  __asm__ volatile ("dsb sy" ::: "memory");
  if (*enable != restored)
    {
      ret = -EIO;
    }
  if (value_out != NULL)
    {
      *value_out = *enable;
    }
  if (ret == 0)
    {
      g_dma_enable_owned = false;
      g_dma_channel_bit = 0;
      g_dma_enable_saved = 0;
    }
  return ret;
}

int raspi4b_dma_irq_selftest(const void *fdt, unsigned int fdt_size,
                             struct raspi4b_dma_test_result_s *result)
{
  struct raspi4b_dma_resources_s resources;
  struct bcm2835_dma_event_ops_s event =
    {
      .lock = dma_event_lock,
      .unlock = dma_event_unlock,
      .wait = dma_event_wait,
      .notify = dma_event_notify,
      .time_us = dma_event_time
    };
  struct bcm2835_dma_cb_s *control_block = NULL;
  unsigned char *source = NULL;
  unsigned char *destination = NULL;
  struct file guard;
  struct watchdog_status_s watchdog_status;
  uint32_t source_dma = 0;
  uint32_t destination_dma = 0;
  uint32_t control_dma = 0;
  unsigned int channel_id = 0;
  unsigned int irq = 0;
  unsigned int i;
  bool idle = false;
  bool guard_open = false;
  bool guarded = false;
  bool channel_ready = false;
  bool guard_stopped = false;
  bool initialized = false;
  bool irq_attached = false;
  bool enable_armed = false;
  bool enable_restored = false;
  bool irq_detached = false;
  int cleanup;
  int reset = 0;
  int ret;

  if (result == NULL || fdt == NULL || fdt_size == 0)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&guard, 0, sizeof(guard));
  memset(&g_dma_channel, 0, sizeof(g_dma_channel));
  result->stage = 1;
  ret = raspi4b_dma_discover(fdt, fdt_size, &resources);
  if (ret < 0)
    {
      return ret;
    }

  result->stage = 2;
  source = kmm_memalign(64, 1024);
  destination = kmm_memalign(64, 1024);
  control_block = kmm_memalign(64, sizeof(*control_block));
  if (source == NULL || destination == NULL || control_block == NULL)
    {
      ret = -ENOMEM;
      goto out;
    }

  result->stage = 3;
  for (i = 0; i < 8u; i++)
    {
      if ((resources.channel_mask & (1u << i)) == 0 ||
          dma_irq_shared(resources.irq[i], &resources) != 1u)
        {
          continue;
        }
      memset(&g_dma_channel, 0, sizeof(g_dma_channel));
      ret = bcm2835_dma_channel_initialize(&g_dma_channel,
                                           resources.controller_base,
                                           resources.controller_size, i,
                                           false);
      if (ret == 0)
        {
          ret = bcm2835_dma_channel_is_idle(&g_dma_channel, &idle);
        }
      if (ret == 0 && idle)
        {
          channel_id = i;
          irq = resources.irq[i];
          channel_ready = true;
          break;
        }
    }
  if (irq == 0)
    {
      ret = -EBUSY;
      goto out;
    }
  result->channel = channel_id;
  result->lite = g_dma_channel.lite;
  result->irq = irq;
  result->controller_enable =
    *(volatile uint32_t *)(resources.controller_base + 0xff0u);
  initialized = true;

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
  ret = bcm2835_dma_channel_reset(&g_dma_channel);
  if (ret == 0)
    {
      ret = dma_enable_arm(resources.controller_base, channel_id);
      enable_armed = ret == 0 || g_dma_enable_owned;
    }
  if (ret == 0)
    {
      ret = bcm2835_dma_channel_enable_irq(&g_dma_channel, &event);
    }
  if (ret == 0)
    {
      ret = dma_irq_setup(irq);
      irq_attached = ret == 0;
    }
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 6;
  ret = raspi4b_dma_translate_ram(fdt, fdt_size, (uintptr_t)source,
                                  1024, &source_dma);
  if (ret == 0)
    {
      ret = raspi4b_dma_translate_ram(fdt, fdt_size,
                                      (uintptr_t)destination, 1024,
                                      &destination_dma);
    }
  if (ret == 0)
    {
      ret = raspi4b_dma_translate_ram(fdt, fdt_size,
                                      (uintptr_t)control_block,
                                      sizeof(*control_block), &control_dma);
    }
  if (ret < 0)
    {
      goto out;
    }
  result->source_dma = source_dma;
  result->destination_dma = destination_dma;
  result->control_dma = control_dma;

  for (i = 0; i < 1024u; i++)
    {
      source[i] = (unsigned char)(i * 37u + 0x5au);
    }
  memset(destination, 0, 1024u);
  result->stage = 7;
  ret = bcm2835_dma_memcpy(&g_dma_channel, destination, destination_dma,
                           source, source_dma, 1024u, control_block,
                           control_dma, DMA_IRQ_WAIT_US);
  if (ret == 0)
    {
      result->bytes = 1024u;
      result->copies = 1u;
      result->stage = 8;
      if (memcmp(destination, source, 1024u) != 0)
        {
          ret = -EIO;
        }
    }

out:
  result->last_cs = g_dma_channel.last_cs;
  result->last_addr = g_dma_channel.last_addr;
  result->last_debug = g_dma_channel.last_debug;
  result->irq_count = g_dma_channel.irq_count;
  result->irq_waits = g_dma_channel.irq_waits;
  if (initialized)
    {
      result->controller_int_after =
        *(volatile uint32_t *)(resources.controller_base + 0xfe0u);
    }

  dma_irq_quiesce();
  if (channel_ready)
    {
      reset = bcm2835_dma_channel_reset(&g_dma_channel);
      if (reset < 0 && ret == 0)
        {
          ret = -EUCLEAN;
        }
    }

  if (reset == 0 && !irq_attached)
    {
      dma_irq_quiesce();
      cleanup = 0;
      irq_detached = true;
    }
  else if (reset == 0)
    {
      cleanup = dma_irq_release();
      if (cleanup < 0 && ret == 0)
        {
          ret = -EUCLEAN;
        }
      irq_detached = cleanup == 0 && !g_dma_irq_attached;
    }
  else
    {
      cleanup = -EUCLEAN;
      irq_detached = false;
    }
  if (irq_detached)
    {
      bcm2835_dma_channel_disable_irq(&g_dma_channel);
    }

  if (enable_armed && reset == 0)
    {
      int restore = dma_enable_restore(resources.controller_base,
                                       &result->controller_enable_after);
      enable_restored = restore == 0;
      if (restore < 0 && ret == 0)
        {
          ret = -EUCLEAN;
        }
    }
  else if (enable_armed)
    {
      result->controller_enable_after =
        *(volatile uint32_t *)(resources.controller_base + 0xff0u);
    }
  else
    {
      result->controller_enable_after = result->controller_enable;
      enable_restored = true;
    }
  result->controller_enable_restored = enable_restored;
  result->irq_detached = irq_detached;
  if (!enable_restored && cleanup == 0)
    {
      cleanup = -EUCLEAN;
    }

  if (guarded && reset == 0 && cleanup == 0 && irq_detached &&
      enable_restored)
    {
      if (file_ioctl(&guard, WDIOC_STOP, 0) < 0)
        {
          if (ret == 0)
            {
              ret = -EUCLEAN;
            }
        }
      else
        {
          guard_stopped = true;
        }
    }
  if (guard_open && (!guarded || guard_stopped) && reset == 0 &&
      cleanup == 0 && irq_detached && enable_restored &&
      file_close(&guard) < 0 && ret == 0)
    {
      ret = -EUCLEAN;
    }

  if (ret == 0 && result->irq_count == 0u)
    {
      ret = -EIO;
    }
  if (ret == 0 && result->irq_waits == 0u)
    {
      ret = -EIO;
    }
  if (ret == 0 && reset == 0 && cleanup == 0 &&
      control_block != NULL)
    {
      result->cb_info = control_block->info;
      result->cb_source = control_block->source;
      result->cb_destination = control_block->destination;
      result->cb_length = control_block->length;
    }

  if (reset == 0 && cleanup == 0 && irq_detached && enable_restored &&
      (!guarded || guard_stopped || !guard_open))
    {
      kmm_free(control_block);
      kmm_free(destination);
      kmm_free(source);
    }
  return ret;
}
