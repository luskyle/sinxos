/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_early.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_framebuffer_early.h"
#include "raspi4b_framebuffer_resources.h"

static struct raspi4b_framebuffer_early_record_s g_record;
static struct raspi4b_framebuffer_early_diagnostic_s g_diagnostic;
static bool g_active;
static bool g_claimed;

static int release_after_failure(uintptr_t mailbox_base,
                                 uint32_t mailbox_bus_address, int error,
                                 struct bcm2835_framebuffer_info_s *info,
                                 bool have_allocation, uintptr_t physical);
static int release_detailed(uintptr_t mailbox_base,
                            uint32_t mailbox_bus_address,
                            int stage_error,
                            struct bcm2835_framebuffer_info_s *info,
                            bool have_allocation, uintptr_t physical);

void raspi4b_framebuffer_early_diagnostic_get(
  struct raspi4b_framebuffer_early_diagnostic_s *diagnostic)
{
  if (diagnostic == NULL)
    {
      return;
    }

  *diagnostic = g_diagnostic;
}

int raspi4b_framebuffer_early_probe(const void *fdt, unsigned int fdt_size,
                                    uintptr_t mailbox_buffer,
                                    uintptr_t heap_start,
                                    uintptr_t heap_end,
                                    uintptr_t ram_start,
                                    uintptr_t ram_end,
                                    struct raspi4b_framebuffer_early_probe_s
                                      *result)
{
  struct bcm2835_framebuffer_config_s config;
  uintptr_t mailbox_base = 0;
  uint32_t mailbox_bus_address = 0;
  struct bcm2835_framebuffer_info_s info = {0};
  uint64_t physical;
  irqstate_t flags;
  int ret;

  if (fdt == NULL || result == NULL || ram_start >= ram_end ||
      heap_start <= ram_start || heap_start >= heap_end || heap_end > ram_end)
    {
      return -EINVAL;
    }
  memset(&g_diagnostic, 0, sizeof(g_diagnostic));

  ret = raspi4b_framebuffer_path_resources(fdt, fdt_size, mailbox_buffer,
                                           &mailbox_base,
                                           &mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  config = (struct bcm2835_framebuffer_config_s)
  {
    .physical_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
    .physical_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
    .virtual_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
    .virtual_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
    .pixel_order = BCM2835_FRAMEBUFFER_RGB,
    .alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
    .alignment = 4096,
    .maximum_bytes = (uint32_t)(heap_end - heap_start)
  };

  flags = up_irq_save();
  struct bcm2835_framebuffer_diagnostic_s diagnostic;

  ret = bcm2835_framebuffer_configure_detailed(
    mailbox_base, mailbox_bus_address, &config, &info, &diagnostic);
  up_irq_restore(flags);
  g_diagnostic.framebuffer = diagnostic;
  if (ret < 0)
    {
      return release_after_failure(mailbox_base, mailbox_bus_address, ret,
                                   &info, false, 0);
    }

  physical = (uint64_t)info.bus_address - RASPI4B_FRAMEBUFFER_DMA_BASE;
  *result = (struct raspi4b_framebuffer_early_probe_s)
  {
    .info = info,
    .heap_start = heap_start,
    .heap_end = heap_end,
    .ram_start = ram_start,
    .ram_end = ram_end,
    .physical = (uintptr_t)physical,
    .within_heap = physical > heap_start && physical < heap_end &&
                   info.size_bytes <= heap_end - physical &&
                   physical <= UINTPTR_MAX,
    .within_ram = physical >= ram_start && physical < ram_end &&
                  info.size_bytes <= ram_end - physical &&
                  physical <= UINTPTR_MAX,
    .aligned = (physical & (config.alignment - 1u)) == 0
  };

  ret = release_detailed(mailbox_base, mailbox_bus_address, 0, &info, true,
                          (uintptr_t)physical);
  return ret;
}

static int release_detailed(uintptr_t mailbox_base,
                            uint32_t mailbox_bus_address, int stage_error,
                            struct bcm2835_framebuffer_info_s *info,
                            bool have_allocation, uintptr_t physical)
{
  int cleanup = bcm2835_framebuffer_release_detailed(
    mailbox_base, mailbox_bus_address, &g_diagnostic.release);

  g_diagnostic.have_allocation = have_allocation;
  if (info != NULL)
    {
      g_diagnostic.info = *info;
    }
  g_diagnostic.physical = physical;
  g_diagnostic.release.last_error = cleanup;
  g_diagnostic.cleanup_error = cleanup;
  g_diagnostic.stage_error = stage_error;
  return cleanup < 0 ? -EUCLEAN : stage_error;
}

static int release_after_failure(uintptr_t mailbox_base,
                                 uint32_t mailbox_bus_address, int error,
                                 struct bcm2835_framebuffer_info_s *info,
                                 bool have_allocation, uintptr_t physical)
{
  return release_detailed(mailbox_base, mailbox_bus_address, error, info,
                          have_allocation, physical);
}

int raspi4b_framebuffer_early_reserve(const void *fdt, unsigned int fdt_size,
                                     uintptr_t mailbox_buffer,
                                     uintptr_t heap_start,
                                     uintptr_t heap_end,
                                     uintptr_t ram_start,
                                     uintptr_t ram_end,
                                     uintptr_t *capped_heap_end)
{
  struct raspi4b_framebuffer_early_record_s result;
  struct bcm2835_framebuffer_config_s config;
  uintptr_t mailbox_base = 0;
  uint32_t mailbox_bus_address = 0;
  uint64_t physical;
  irqstate_t flags;
  int ret;

  if (fdt == NULL || capped_heap_end == NULL ||
      ram_start >= ram_end || heap_start <= ram_start ||
      heap_start >= heap_end || heap_end > ram_end)
    {
      return -EINVAL;
    }
  if (g_active)
    {
      return -EBUSY;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  memset(&g_diagnostic, 0, sizeof(g_diagnostic));

  result = (struct raspi4b_framebuffer_early_record_s){0};
  ret = raspi4b_framebuffer_path_resources(fdt, fdt_size, mailbox_buffer,
                                           &mailbox_base,
                                           &mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  config = (struct bcm2835_framebuffer_config_s)
  {
    .physical_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
    .physical_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
    .virtual_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
    .virtual_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
    .pixel_order = BCM2835_FRAMEBUFFER_RGB,
    .alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
    .alignment = 4096,
    .maximum_bytes = (uint32_t)(heap_end - heap_start)
  };

  flags = up_irq_save();
  struct bcm2835_framebuffer_diagnostic_s diagnostic;

  ret = bcm2835_framebuffer_configure_detailed(
    mailbox_base, mailbox_bus_address, &config, &result.info, &diagnostic);
  up_irq_restore(flags);
  g_diagnostic.framebuffer = diagnostic;
  if (ret < 0)
    {
      return release_after_failure(mailbox_base, mailbox_bus_address, ret,
                                   &result.info, false, 0);
    }

  if (result.info.bus_address < RASPI4B_FRAMEBUFFER_DMA_BASE)
    {
      return release_after_failure(mailbox_base, mailbox_bus_address,
                                   -ERANGE, &result.info, true,
                                   (uintptr_t)result.info.bus_address);
    }
  physical = (uint64_t)result.info.bus_address -
             RASPI4B_FRAMEBUFFER_DMA_BASE;
  if (physical <= heap_start || physical >= heap_end ||
      result.info.size_bytes > heap_end - physical ||
      physical < ram_start ||
      result.info.size_bytes > ram_end - physical ||
      (physical & (config.alignment - 1u)) != 0)
    {
      return release_after_failure(mailbox_base, mailbox_bus_address,
                                   -ERANGE, &result.info, true,
                                   (uintptr_t)physical);
    }

  result.mailbox_base = mailbox_base;
  result.mailbox_bus_address = mailbox_bus_address;
  result.heap_start = heap_start;
  result.heap_limit_before_cut = heap_end;
  result.ram_start = ram_start;
  result.ram_end = ram_end;
  result.physical = (uintptr_t)physical;
  g_record = result;
  g_active = true;
  g_claimed = false;
  *capped_heap_end = (uintptr_t)physical;
  return 0;
}

int raspi4b_framebuffer_early_get(
  struct raspi4b_framebuffer_early_record_s *record)
{
  if (record == NULL)
    {
      return -EINVAL;
    }
  if (!g_active)
    {
      return -ENODEV;
    }
  if (g_claimed)
    {
      return -EBUSY;
    }
  *record = g_record;
  return 0;
}

int raspi4b_framebuffer_early_claim(void)
{
  if (!g_active)
    {
      return -ENODEV;
    }
  if (g_claimed)
    {
      return -EBUSY;
    }
  g_claimed = true;
  return 0;
}
