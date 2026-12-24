/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sdio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"
#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
#  include "sinxos/arch/irq.h"
#  include "sinxos/fcntl.h"
#  include "sinxos/fs/fs.h"
#  include "sinxos/libs/clock.h"
#  include "sinxos/libs/semaphore.h"
#  include "sinxos/libs/timers/watchdog.h"
#  include "raspi4b_mmc_irq.h"
#  ifdef CONFIG_RASPI4B_SD_DMA
#    include "raspi4b_sd.h"
#  endif
#endif

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/mmc/sdhci_sdio.h"
#include "drivers/mmc/sdhci_sdio_irq_close.h"
#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
#  include "drivers/wireless/bcmf_sdio_bus.h"
#endif
#ifdef CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST
#  include "raspi4b_wifi_resources.h"
#endif
#ifdef CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST
#  include "drivers/wireless/bcmf_sdpcm.h"
#endif
#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
#  include "drivers/wireless/bcmf_sdio_interrupt.h"
#endif
#ifdef CONFIG_RASPI4B_WIFI_CLM_SELFTEST
#  include "drivers/wireless/bcmf_clm.h"
#endif
#ifdef CONFIG_RASPI4B_WIFI_SCAN_SELFTEST
#  include "drivers/wireless/bcmf_scan.h"
#endif
#ifdef CONFIG_RASPI4B_WIFI_RUNTIME
#  include "drivers/wireless/bcmf_clm.h"
#endif

#include "raspi4b_clock.h"
#include "raspi4b_mailbox.h"
#include "raspi4b_sdio.h"
#include "raspi4b_sdio_hal.h"

#define SDIO_MMIO_BASE     (CONFIG_DEVICEIO_BASEADDR + 0x300000u)
#define SDIO_MMIO_SIZE     0x100u
#define SDIO_MAX_CLOCK_HZ  100000000u
#define SDIO_WL_ON_LINE    1u

#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
#  if defined(CONFIG_SUPPRESS_INTERRUPTS)
#    error "SDIO IRQ diagnostic requires interrupts"
#  endif

/* These remain alive even if IRQ detachment fails. The controller is masked
 * before detaching, and the watchdog remains armed on any diagnostic failure.
 */

static sem_t g_sdio_event;
static bool g_sdio_event_initialized;
static bool g_sdio_irq_attached;
static int (*g_sdio_irq_wake)(void);
static struct file g_sdio_guard;
#ifdef CONFIG_RASPI4B_WIFI_RUNTIME
static bool g_sdio_owned;
static bool g_sdio_diag_unsafe;

int raspi4b_sdio_claim(void)
{
  irqstate_t flags = enter_critical_section();
  int ret = g_sdio_owned ? -EBUSY : 0;
  if (ret == 0)
    {
      g_sdio_owned = true;
    }
  leave_critical_section(flags);
  return ret;
}

void raspi4b_sdio_release(void)
{
  irqstate_t flags = enter_critical_section();
  g_sdio_owned = false;
  leave_critical_section(flags);
}
#endif

static unsigned long sdio_irq_lock(void *context)
{
  (void)context;
  return enter_critical_section();
}

static void sdio_irq_unlock(void *context, unsigned long flags)
{
  (void)context;
  leave_critical_section((irqstate_t)flags);
}

static int sdio_irq_wait(void *context, unsigned int timeout_us)
{
  (void)context;
  return nxsem_tickwait_uninterruptible(&g_sdio_event,
                                         USEC2TICK(timeout_us));
}

static int sdio_irq_notify(void *context)
{
  (void)context;
  return nxsem_post(&g_sdio_event);
}

static int sdio_irq_function_notify(void *context)
{
  (void)context;
  if (g_sdio_irq_wake != NULL)
    {
      return g_sdio_irq_wake();
    }
  return 0;
}

static uint64_t sdio_irq_time(void *context)
{
  uint64_t counter;
  uint64_t frequency;

  (void)context;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (counter));
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (frequency));
  return (counter / frequency) * 1000000u +
         (counter % frequency) * 1000000u / frequency;
}

static int sdio_irq_handler(int irq, void *context, void *arg)
{
  (void)irq;
  (void)context;
  return sdhci_sdio_interrupt(arg);
}

static int sdio_irq_unregister(void *context)
{
  return raspi4b_mmc_irq_unregister(RASPI4B_MMC_IRQ_SDIO,
                                    sdio_irq_handler, context);
}

int raspi4b_sdio_irq_setup(struct sdhci_sdio_host_s *host, unsigned int irq)
{
  struct sdhci_sdio_event_ops_s event =
    {
      .lock = sdio_irq_lock,
      .unlock = sdio_irq_unlock,
      .wait = sdio_irq_wait,
      .notify = sdio_irq_notify,
      .function_notify = sdio_irq_function_notify,
      .time_us = sdio_irq_time
    };
  int ret;

  if (g_sdio_irq_attached || irq != RASPI4B_MMC_IRQ)
    {
      return -EBUSY;
    }

  if (!g_sdio_event_initialized)
    {
      ret = nxsem_init(&g_sdio_event, 0, 0);
      if (ret < 0)
        {
          return ret;
        }

      g_sdio_event_initialized = true;
    }

  ret = nxsem_set_protocol(&g_sdio_event, SEM_PRIO_NONE);
  if (ret == 0)
    {
      ret = nxsem_reset(&g_sdio_event, 0);
    }

  if (ret == 0)
    {
      ret = sdhci_sdio_enable_irq(host, &event);
    }

  if (ret == 0)
    {
      ret = raspi4b_mmc_irq_register(RASPI4B_MMC_IRQ_SDIO,
                                     sdio_irq_handler, host);
      if (ret == 0)
        {
          g_sdio_irq_attached = true;
        }
      else
        {
          sdhci_sdio_disable_irq(host);
        }
    }
  if (ret < 0)
    {
      g_sdio_irq_wake = NULL;
    }

  return ret;
}

int raspi4b_sdio_irq_set_wake(int (*wake)(void))
{
  irqstate_t flags;

  flags = enter_critical_section();
  g_sdio_irq_wake = wake;
  leave_critical_section(flags);
  return 0;
}

int raspi4b_sdio_irq_release(struct sdhci_sdio_host_s *host)
{
  int ret = 0;
  if (g_sdio_irq_attached)
    {
      ret = sdhci_sdio_irq_close(host, sdio_irq_unregister, host);
      if (!host->irq_enabled)
        {
          /* The shared router removes this client before detaching the last
           * GIC handler. A negative detach result still means the SDIO
           * callback is gone; retain that error while allowing a later
           * registration/release to reconcile the shared router state.
           */
          g_sdio_irq_attached = false;
          g_sdio_irq_wake = NULL;
        }
    }
  return ret;
}

static int sdio_irq_stress(struct sdhci_sdio_host_s *host,
                            const uint8_t expected[4],
                            struct raspi4b_sdio_test_result_s *result);

#  ifdef CONFIG_RASPI4B_SD_DMA
static int sdio_irq_check_sd(struct raspi4b_sdio_test_result_s *result)
{
  struct raspi4b_sd_dma_result_s sd;
  int ret = raspi4b_sd_dma_selftest(&sd);

  if (ret == 0)
    {
      result->shared_sd_reads++;
    }

  return ret;
}
#  endif
#endif

static uint32_t sdio_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int sdio_node_compatible(const void *fdt, int node,
                                const char *compatible)
{
  int match = -1;

  while ((match = dtb_next_compatible(fdt, match, compatible)) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }

  return match == DTB_ERR_NOTFOUND ? 0 : match;
}

static int sdio_property_u32(const void *fdt, int node,
                             const char *name, uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }

  if (length != 4)
    {
      return -EINVAL;
    }

  *value = sdio_be32(property);
  return 0;
}

static int sdio_validate_pinctrl(const void *fdt, int node)
{
  static const uint32_t expected_pins[6] =
    { 34, 35, 36, 37, 38, 39 };
  static const uint32_t expected_pull[6] =
    { 0, 2, 2, 2, 2, 2 };
  const unsigned char *property;
  uint32_t phandle;
  unsigned int i;
  int length;
  int pins;

  property = dtb_property(fdt, node, "pinctrl-0", &length);
  if (property == NULL || length != 4)
    {
      return -EINVAL;
    }

  phandle = sdio_be32(property);
  pins = dtb_phandle_node(fdt, phandle);
  if (pins < 0)
    {
      return pins;
    }

  property = dtb_property(fdt, pins, "brcm,pins", &length);
  if (property == NULL || length != 24)
    {
      return -EINVAL;
    }

  for (i = 0; i < 6; i++)
    {
      if (sdio_be32(property + i * 4) != expected_pins[i])
        {
          return -EINVAL;
        }
    }

  if (sdio_property_u32(fdt, pins, "brcm,function",
                        &phandle) < 0 || phandle != 7u)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, pins, "brcm,pull", &length);
  if (property == NULL || length != 24)
    {
      return -EINVAL;
    }

  for (i = 0; i < 6; i++)
    {
      if (sdio_be32(property + i * 4) != expected_pull[i])
        {
          return -EINVAL;
        }
    }

  return 0;
}

int raspi4b_sdio_discover(const void *fdt, unsigned int fdt_size,
                          struct raspi4b_sdio_resources_s *resources)
{
  struct raspi4b_sdio_resources_s result;
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  uint32_t cells;
  int cprman;
  int dma;
  int dma_node;
  int length;
  int node;
  int soc;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_path_offset(fdt, "/soc/mmcnr@7e300000");
  soc = dtb_path_offset(fdt, "/soc");
  if (node < 0 || soc < 0 || dtb_parent(fdt, node) != soc ||
      dtb_parent(fdt, soc) != 0 ||
      dtb_node_available_recursive(fdt, node) != 1 ||
      sdio_node_compatible(fdt, node, "brcm,bcm2835-mmc") != 1 ||
      sdio_node_compatible(fdt, node, "brcm,bcm2835-sdhci") != 1)
    {
      return -ENODEV;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != SDIO_MMIO_BASE ||
      size < SDIO_MMIO_SIZE || size > SDIO_MMIO_SIZE ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  result.address = SDIO_MMIO_BASE;
  result.size = SDIO_MMIO_SIZE;
  ret = dtb_gicv2_interrupt(fdt, node, 0, &result.irq,
                            &result.irq_flags);
  if (ret < 0 || result.irq != 158u || result.irq_flags != 4u ||
      dtb_gicv2_interrupt(fdt, node, 1, &result.irq,
                          &result.irq_flags) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  if (dtb_property(fdt, node, "non-removable", &length) == NULL ||
      length != 0 ||
      sdio_property_u32(fdt, node, "bus-width", &cells) < 0 ||
      cells != 4u)
    {
      return -EINVAL;
    }

  ret = sdio_validate_pinctrl(fdt, node);
  if (ret < 0)
    {
      return ret;
    }

  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != 8)
    {
      return -EINVAL;
    }

  cprman = dtb_phandle_node(fdt, sdio_be32(property));
  if (cprman < 0 ||
      sdio_node_compatible(fdt, cprman, "brcm,bcm2711-cprman") != 1 ||
      sdio_be32(property + 4) != BCM2711_CPRMAN_CLOCK_EMMC)
    {
      return -EINVAL;
    }

  result.clock_id = BCM2711_CPRMAN_CLOCK_EMMC;

  property = dtb_property(fdt, node, "dmas", &length);
  if (property == NULL || length != 8)
    {
      return -EINVAL;
    }

  dma_node = dtb_phandle_node(fdt, sdio_be32(property));
  if (dma_node < 0 ||
      (sdio_node_compatible(fdt, dma_node, "brcm,bcm2835-dma") != 1 &&
       sdio_node_compatible(fdt, dma_node, "brcm,bcm2711-dma") != 1))
    {
      return -EINVAL;
    }

  dma = sdio_be32(property + 4);
  if (dma != 11u)
    {
      return -EINVAL;
    }

  result.dma_channel = (unsigned int)dma;

  property = dtb_property(fdt, node, "dma-names", &length);
  if (property == NULL || length != 6 ||
      memcmp(property, "rx-tx", 6) != 0)
    {
      return -EINVAL;
    }

  *resources = result;
  return 0;
}

uint32_t raspi4b_sdio_reg_read(void *context, unsigned int offset)
{
  return *(volatile uint32_t *)((uintptr_t)context + offset);
}

void raspi4b_sdio_reg_write(void *context, unsigned int offset, uint32_t value)
{
  *(volatile uint32_t *)((uintptr_t)context + offset) = value;
  up_udelay(20);
}

void raspi4b_sdio_delay(void *context, unsigned int microseconds)
{
  (void)context;
  up_udelay(microseconds);
}

int raspi4b_sdio_io_reset(struct sdhci_sdio_host_s *host)
{
  uint8_t abort = 0x08u;
  uint8_t flags = 0;
  int ret;

  ret = sdhci_sdio_read_byte(host, 0, 6, &abort, &flags);
  if (ret < 0 || flags != 0)
    {
      abort = 0x08u;
      flags = 0;
    }

  abort |= 0x08u;
  ret = sdhci_sdio_write_byte(host, 0, 6, abort, &flags);
  if (ret < 0 || flags != 0)
    {
      return -EUCLEAN;
    }

  up_udelay(1000);
  return 0;
}

int raspi4b_sdio_function1_enable(struct sdhci_sdio_host_s *host,
                                 bool *changed, bool *was_enabled)
{
  uint8_t io_ex;
  uint8_t io_ready;
  uint8_t flags;
  unsigned int attempt;
  int ret;

  ret = sdhci_sdio_read_byte(host, 0, 2, &io_ex, &flags);
  if (ret < 0 || flags != 0)
    {
      return ret < 0 ? ret : -EIO;
    }

  *changed = (io_ex & 2u) == 0;
  *was_enabled = !*changed;
  if (*changed)
    {
      ret = sdhci_sdio_write_byte(host, 0, 2, io_ex | 2u, &flags);
      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }
    }

  for (attempt = 0; attempt < 100u; attempt++)
    {
      ret = sdhci_sdio_read_byte(host, 0, 3, &io_ready, &flags);
      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }

      if ((io_ready & 2u) != 0)
        {
          return 0;
        }

      up_udelay(10000);
    }

  return -ETIMEDOUT;
}

static int sdio_function1_disable(struct sdhci_sdio_host_s *host,
                                  bool changed)
{
  uint8_t io_ex;
  uint8_t io_after;
  uint8_t flags;
  int ret;

  if (!changed)
    {
      return 0;
    }

  ret = sdhci_sdio_read_byte(host, 0, 2, &io_ex, &flags);
  if (ret < 0 || flags != 0)
    {
      return ret < 0 ? ret : -EIO;
    }

  if ((io_ex & 2u) != 0)
    {
      ret = sdhci_sdio_write_byte(host, 0, 2, io_ex & ~2u, &flags);
      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }
    }

  ret = sdhci_sdio_read_byte(host, 0, 2, &io_after, &flags);
  if (ret < 0 || flags != 0)
    {
      return ret < 0 ? ret : -EIO;
    }

  return (io_after & 2u) == 0 ? 0 : -EIO;
}

static int sdio_cmd53_blocks(struct sdhci_sdio_host_s *host,
                              const uint8_t expected[4])
{
  uint8_t blocks[8];
  uint8_t bytes[8];
  uint8_t flags = 0;
  int ret;

  ret = sdhci_sdio_read_extended(host, 1, 0x8000u, blocks, 4, 4,
                                 true, &flags);
  if (ret < 0 || flags != 0 || memcmp(blocks, expected, 4) != 0)
    {
      return ret < 0 ? ret : -EIO;
    }

  ret = sdhci_sdio_read_extended(host, 1, 0x8000u, bytes, 8, 0,
                                 false, &flags);
  if (ret < 0 || flags != 0)
    {
      return ret < 0 ? ret : -EIO;
    }

  ret = sdhci_sdio_read_extended(host, 1, 0x8000u, blocks, 8, 4,
                                 false, &flags);
  if (ret < 0 || flags != 0 || memcmp(blocks, bytes, 8) != 0)
    {
      return ret < 0 ? ret : -EIO;
    }

  return 0;
}

#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
static int sdio_wifi_ram_test(struct sdhci_sdio_host_s *host,
                               struct raspi4b_sdio_test_result_s *result)
{
  static uint8_t saved[1024];
  static uint8_t pattern[1024];
  static uint8_t actual[1024];
  struct bcmf_sdio_bus_s bus = { 0 };
  struct bcmf43455_chip_s chip = { 0 };
  uint32_t address = 0;
  uint8_t enabled;
  uint8_t flags;
  bool saved_valid = false;
  bool ram_touched = false;
  unsigned int mode;
  unsigned int round;
  unsigned int i;
  int node;
  int cleanup;
  int ret;

  result->wifi_stage = 1;
  node = dtb_path_offset(fdt_get(), "/soc/serial@7e201000/bluetooth");
  if (node < 0 || dtb_node_available_recursive(fdt_get(), node) != 0 ||
      result->function1_was_enabled)
    {
      return -EBUSY;
    }

  ret = sdhci_sdio_read_byte(host, 0, 2, &enabled, &flags);
  if (ret < 0 || flags != 0 || enabled != 2u)
    {
      return ret < 0 ? ret : -EBUSY;
    }

  ret = bcmf_sdio_bus_begin(&bus, host);
  if (ret < 0)
    {
      return ret;
    }

  result->wifi_stage = 2;
  ret = bcmf43455_probe(&bus, &chip);
  if (ret == 0 && chip.reset_before == 0 &&
      (chip.ioctl_before & 0x20u) == 0)
    {
      /* Only exercise an already inactive CR4. A running firmware session
       * cannot be restored by putting the old control bits back.
       */

      ret = -EBUSY;
    }

  if (ret == 0)
    {
      result->wifi_stage = 3;
      ret = bcmf43455_prepare(&bus, &chip);
    }

  result->wifi_chip_id = chip.id;
  result->wifi_ram_base = chip.ram_base;
  result->wifi_ram_size = chip.ram_size;
  result->wifi_ioctl_before = chip.ioctl_before;
  result->wifi_reset_before = chip.reset_before;
  result->wifi_touched = chip.touched;
  if (ret == 0)
    {
      /* This region is within the validated TCM and straddles 0x1a0000.
       * It excludes the firmware entry point and the NVRAM length token.
       */

      result->wifi_stage = 4;
      address = chip.ram_base + 0x8000u - sizeof(saved) / 2u;
      ret = bcmf_sdio_read_memory(&bus, address, saved, sizeof(saved));
      saved_valid = ret == 0;
    }

  for (mode = 0; ret == 0 && mode < 2; mode++)
    {
      result->wifi_stage = 5 + mode;
      ret = sdhci_sdio_set_bus_width(host, mode == 0 ? 1u : 4u);
      for (round = 0; ret == 0 && round < 2; round++)
        {
          for (i = 0; i < sizeof(pattern); i++)
            {
              pattern[i] = (uint8_t)((i * 37u + round * 101u +
                                      mode * 53u + 13u) ^ (i >> 8));
            }

          ram_touched = true;
          ret = bcmf_sdio_write_memory(&bus, address, pattern,
                                       sizeof(pattern));
          result->wifi_bytes_written += (unsigned int)bus.bytes_done;
          if (ret == 0)
            {
              ret = bcmf_sdio_read_memory(&bus, address, actual,
                                          sizeof(actual));
            }

          if (ret == 0 && memcmp(pattern, actual, sizeof(actual)) != 0)
            {
              ret = -EILSEQ;
            }

          if (ret == 0)
            {
              result->wifi_checks++;
              ret = file_ioctl(&g_sdio_guard, WDIOC_KEEPALIVE, 0);
            }
        }
    }

  result->wifi_error = ret;
  result->wifi_flags = bus.last_flags;
  result->wifi_status = host->last_status;
  result->wifi_response = host->last_response;
  if (saved_valid && ram_touched)
    {
      cleanup = bcmf_sdio_write_memory(&bus, address, saved, sizeof(saved));
      if (cleanup == 0)
        {
          cleanup = bcmf_sdio_read_memory(&bus, address, actual,
                                           sizeof(actual));
        }

      result->wifi_ram_restored =
        cleanup == 0 && memcmp(saved, actual, sizeof(saved)) == 0;
      if (!result->wifi_ram_restored)
        {
          result->wifi_stage = 7;
          ret = -EUCLEAN;
        }
    }

  if (chip.touched)
    {
      cleanup = bcmf43455_hold_reset(&bus, &chip);
      result->wifi_core_reset = cleanup == 0;
      if (cleanup < 0)
        {
          result->wifi_stage = 8;
          ret = -EUCLEAN;
        }
      else
        {
          cleanup = bcmf43455_restore(&bus, &chip);
          result->wifi_core_restored = cleanup == 0;
          if (cleanup < 0)
            {
              result->wifi_stage = 8;
              ret = -EUCLEAN;
            }
        }
    }

  cleanup = bcmf_sdio_bus_end(&bus);
  if (cleanup < 0)
    {
      result->wifi_stage = 9;
      ret = -EUCLEAN;
    }

  if (ret == 0)
    {
      result->wifi_stage = 10;
    }

  return ret;
}
#endif

#ifdef CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST
static int sdio_wifi_firmware_feed(void *context)
{
  (void)context;
  return file_ioctl(&g_sdio_guard, WDIOC_KEEPALIVE, 0);
}

#ifdef CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST
static bool sdio_wifi_version_valid(char *version, size_t length)
{
  size_t n;

  for (n = 0; n < length && version[n] != '\0'; n++)
    {
      /* Remove shell control characters; firmware versions contain LF. */
      if ((unsigned char)version[n] < 32u ||
          (unsigned char)version[n] > 126u)
        {
          version[n] = ' ';
        }
    }

  return n > 0 && n < length;
}

#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
static int sdio_wifi_control_irq_wait(struct sdhci_sdio_host_s *host,
                                      struct bcmf_sdio_interrupt_s *interrupt,
                                      struct raspi4b_sdio_test_result_s *result)
{
  bool pending = false;
  int ret;

  result->wifi_control_irq_stage = 1;
  ret = sdhci_sdio_wait_function_irq(host, 1000000u);
  if (ret < 0)
    {
      /* Capture device-side state on a missed CARD_INT to separate a
       * device that never raised Function 2 from a host mask/gate fault.
       */
      (void)bcmf_sdio_interrupt_poll(interrupt, &pending);
      result->wifi_control_cccr_pending =
        (uint8_t)interrupt->last_pending;
      result->wifi_control_status_bits = interrupt->last_status;
      result->wifi_control_mask_bits = interrupt->last_mask;
      return ret;
    }

  result->wifi_control_irq_stage = 2;
  ret = bcmf_sdio_interrupt_poll(interrupt, &pending);
  result->wifi_control_irq_polls++;
  result->wifi_control_cccr_pending =
    (uint8_t)interrupt->last_pending;
  result->wifi_control_status_bits = interrupt->last_status;
  result->wifi_control_mask_bits = interrupt->last_mask;
  if (ret < 0)
    {
      return ret;
    }
  if (!pending)
    {
      ret = sdhci_sdio_rearm_function_irq(host);
      return ret < 0 ? ret : -EIO;
    }

  result->wifi_control_irq_stage = 3;
  ret = bcmf_sdio_interrupt_ack(interrupt);
  if (ret < 0)
    {
      return ret;
    }
  result->wifi_control_irq_pending++;
  result->wifi_control_irq_acks++;
  result->wifi_control_irq_stage = 4;
  return 0;
}
#endif
#endif

#ifdef CONFIG_RASPI4B_WIFI_CAPS_SELFTEST
static uint32_t sdio_wifi_little32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int sdio_wifi_event(void *context, const struct bcmf_event_s *event)
{
  struct raspi4b_sdio_test_result_s *result = context;

  result->wifi_events_delivered++;
  result->wifi_last_event = event->code;
  return 0;
}

static int sdio_wifi_caps_test(struct bcmf_sdpcm_s *session,
                                struct raspi4b_sdio_test_result_s *result)
{
  uint8_t output[260];
  uint8_t count[4] = { 64, 0, 0, 0 };
  uint8_t original[16];
  uint8_t modified[16];
  size_t length;
  bool changed = false;
  unsigned int i;
  int ret;

  result->wifi_caps_stage = 1;
  ret = bcmf_cdc_ioctl(session, 1, false, NULL, 0, output, 4, &length);
  if (ret == 0)
    {
      result->wifi_ioctl_version = length == 4 ?
        sdio_wifi_little32(output) : 0;
      ret = result->wifi_ioctl_version == 2 ? 0 : -EPROTO;
    }

  if (ret == 0)
    {
      result->wifi_caps_stage = 2;
      ret = bcmf_cdc_ioctl(session, 217, false, count, sizeof(count),
                           output, sizeof(output), &length);
    }

  if (ret == 0)
    {
      unsigned int n = length >= 4 ? sdio_wifi_little32(output) : 0;

      if (n == 0 || n > 64 || length < 4u + n * 4u)
        {
          ret = -EPROTO;
        }
      else
        {
          result->wifi_channel_count = n;
          for (i = 0; i < n && ret == 0; i++)
            {
              uint32_t channel = sdio_wifi_little32(output + 4u + i * 4u);
              unsigned int j;

              if (channel == 0 || channel > 196u)
                {
                  ret = -EPROTO;
                  break;
                }

              for (j = 0; j < i; j++)
                {
                  if (channel == sdio_wifi_little32(output + 4u + j * 4u))
                    {
                      ret = -EPROTO;
                    }
                }

              result->wifi_channels_2g += channel <= 14u;
              result->wifi_channels_5g += channel > 14u;
              result->wifi_channels[i] = (uint16_t)channel;
            }
        }
    }

  if (ret == 0)
    {
      result->wifi_caps_stage = 3;
      ret = bcmf_cdc_ioctl(session, 140, false, NULL, 0, output, 12, &length);
    }

  if (ret == 0)
    {
      unsigned int n = length >= 4 ? sdio_wifi_little32(output) : 0;

      if (n != 2 || length < 12)
        {
          ret = -EPROTO;
        }
      else
        {
          for (i = 0; i < n; i++)
            {
              uint32_t band = sdio_wifi_little32(output + 4u + i * 4u);

              if (band != 1u && band != 2u)
                {
                  ret = -EPROTO;
                }
              else
                {
                  result->wifi_band_mask |= 1u << band;
                }
            }

          if (result->wifi_band_mask != 6u ||
              result->wifi_channels_2g == 0 || result->wifi_channels_5g == 0)
            {
              ret = -EPROTO;
            }
        }
    }

  if (ret == 0)
    {
      result->wifi_caps_stage = 4;
      ret = bcmf_cdc_getvar(session, "country", output, 32, &length);
      if (ret == 0 && length < 12u)
        {
          ret = -EPROTO;
        }

      if (ret == 0)
        {
          result->wifi_country_revision = sdio_wifi_little32(output + 4);
          for (i = 0; i < 4; i++)
            {
              uint8_t c = output[8u + i];

              result->wifi_country[i] = c == 0 || (c >= 'A' && c <= 'Z') ?
                                        (char)c : '?';
            }
        }
    }

  if (ret == 0)
    {
      result->wifi_caps_stage = 5;
      ret = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
      if (ret == 0 && length < sizeof(original))
        {
          ret = -EPROTO;
        }

      if (ret == 0)
        {
          memcpy(original, output, sizeof(original));
          memcpy(modified, original, sizeof(modified));
          modified[16u / 8u] |= 1u << (16u % 8u);
          modified[26u / 8u] |= 1u << (26u % 8u);
          changed = true;
          ret = bcmf_cdc_setvar(session, "event_msgs", modified,
                                sizeof(modified));
        }

      if (ret == 0)
        {
          ret = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
          if (ret == 0)
            {
              result->wifi_event_mask_verified =
                length >= sizeof(modified) &&
                memcmp(output, modified, sizeof(modified)) == 0;
              ret = result->wifi_event_mask_verified ? 0 : -EPROTO;
            }
        }
    }

  if (changed)
    {
      int cleanup = bcmf_cdc_setvar(session, "event_msgs", original,
                                    sizeof(original));

      if (cleanup == 0)
        {
          cleanup = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
        }

      result->wifi_event_mask_restored = cleanup == 0 &&
        length >= sizeof(original) &&
        memcmp(output, original, sizeof(original)) == 0;
      if (!result->wifi_event_mask_restored)
        {
          ret = -EUCLEAN;
        }
    }

  if (ret == 0)
    {
      result->wifi_caps_stage = 6;
    }

  return ret;
}
#endif

static int sdio_wifi_firmware_test(struct sdhci_sdio_host_s *host,
                                    struct raspi4b_sdio_test_result_s *result)
{
  static const unsigned int fbr[4] = { 0x110, 0x111, 0x210, 0x211 };
  static const uint8_t blocksize[4] = { 64, 0, 0, 2 };
  struct bcmf_sdio_bus_s bus = { 0 };
  struct bcmf43455_chip_s chip = { 0 };
  struct bcmf_firmware_result_s firmware = { 0 };
  struct bcmf_firmware_ops_s ops = { .keepalive = sdio_wifi_firmware_feed };
  uint8_t saved[4];
  uint8_t flags;
  uint8_t enabled;
  bool changed = false;
  bool stopped = true;
  unsigned int i;
  int cleanup;
  int ret = 0;

  result->wifi_fw_size = g_raspi4b_wifi_resources.firmware_size;
  result->wifi_nvram_size = g_raspi4b_wifi_resources.nvram_size;
  for (i = 0; i < 4; i++)
    {
      flags = 0;
      ret = sdhci_sdio_read_byte(host, 0, fbr[i], &saved[i], &flags);
      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }
    }

  for (i = 0; i < 4; i++)
    {
      uint8_t actual = 0;

      flags = 0;
      changed = true;
      ret = sdhci_sdio_write_byte(host, 0, fbr[i], blocksize[i], &flags);
      if (ret == 0 && flags == 0)
        {
          ret = sdhci_sdio_read_byte(host, 0, fbr[i], &actual, &flags);
        }

      if (ret < 0 || flags != 0 || actual != blocksize[i])
        {
          ret = ret < 0 ? ret : -EIO;
          break;
        }
    }

  if (ret == 0)
    {
      ret = bcmf_sdio_bus_begin(&bus, host);
    }

  if (ret == 0)
    {
      ret = bcmf43455_probe(&bus, &chip);
    }

  if (ret == 0 && chip.reset_before == 0 &&
      (chip.ioctl_before & 0x20u) == 0)
    {
      ret = -EBUSY;
    }

  if (ret == 0)
    {
      ret = bcmf43455_prepare(&bus, &chip);
    }

  if (ret == 0)
    {
      ret = bcmf_firmware_load(&bus, &chip, &g_raspi4b_wifi_resources,
                               &ops, &firmware);
    }

  if (ret == 0)
    {
      ret = bcmf_firmware_start(&bus, &chip, &g_raspi4b_wifi_resources,
                                &ops, &firmware);
    }

#ifdef CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST
  if (ret == 0)
    {
      static struct bcmf_sdpcm_s session;
      uint8_t mac_reply[32] = { 0 };
      size_t length = 0;
#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
      struct bcmf_sdio_interrupt_s interrupt = { 0 };
      bool control_irq_touched = false;
      unsigned int card_irq_before;
#endif

      ret = bcmf_sdpcm_initialize(&session, &bus, &ops);
#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
      if (ret == 0)
        {
          ret = bcmf_sdio_interrupt_initialize(&interrupt, &bus,
                                              BCMF_SDIO_INTSTATUS);
        }
      if (ret == 0)
        {
          control_irq_touched = true;
          ret = bcmf_sdio_interrupt_start(&interrupt,
                                          BCMF_SDIO_DEFAULT_HOSTINTMASK);
        }
      result->wifi_control_irq_start_error = ret;
      card_irq_before = host->card_irq_count;
#endif
      if (ret == 0)
        {
          ret = bcmf_cdc_getvar(&session, "ver", result->wifi_version,
                                sizeof(result->wifi_version), &length);
        }

#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
      if (ret == 0)
        {
          ret = sdio_wifi_control_irq_wait(host, &interrupt, result);
          if (ret == 0 && host->card_irq_count == card_irq_before)
            {
              ret = -EIO;
            }
        }
#endif
      if (ret == 0)
        {
          result->wifi_version_valid =
            sdio_wifi_version_valid(result->wifi_version, length);
          if (!result->wifi_version_valid)
            {
              ret = -EPROTO;
            }
        }

      if (ret == 0)
        {
          /* An iovar reply can retain the output buffer length, including
           * space needed for its name. Decode the six-byte MAC field from
           * a bounded reply buffer large enough to hold the request name.
           */
#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
          card_irq_before = host->card_irq_count;
#endif
          ret = bcmf_cdc_getvar(&session, "cur_etheraddr", mac_reply,
                                sizeof(mac_reply), &length);
        }

#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
      if (ret == 0)
        {
          ret = sdio_wifi_control_irq_wait(host, &interrupt, result);
          if (ret == 0 && host->card_irq_count == card_irq_before)
            {
              ret = -EIO;
            }
        }
#endif
      if (ret == 0)
        {
          static const uint8_t zero[6] = { 0 };

          result->wifi_mac_reply_length = length;
          if (length >= sizeof(result->wifi_mac))
            {
              memcpy(result->wifi_mac, mac_reply, sizeof(result->wifi_mac));
            }

          result->wifi_mac_valid = length >= sizeof(result->wifi_mac) &&
            (result->wifi_mac[0] & 1u) == 0 &&
            memcmp(result->wifi_mac, zero, sizeof(zero)) != 0;
          if (!result->wifi_mac_valid)
            {
              ret = -EPROTO;
            }
        }

#ifdef CONFIG_RASPI4B_WIFI_CLM_SELFTEST
      result->wifi_clm_size = g_raspi4b_wifi_resources.clm_size;
      if (ret == 0)
        {
          struct bcmf_clm_result_s clm;

          ret = bcmf_clm_load(&session, g_raspi4b_wifi_resources.clm,
                              g_raspi4b_wifi_resources.clm_size, &clm);
          result->wifi_clm_acknowledged = clm.acknowledged;
          result->wifi_clm_chunks = clm.chunks;
          result->wifi_clm_stage = clm.stage;
          result->wifi_clm_status = clm.status;
          result->wifi_clm_complete = clm.complete;
        }

      if (ret == 0)
        {
          ret = bcmf_cdc_getvar(&session, "clmver", result->wifi_clm_version,
                                sizeof(result->wifi_clm_version), &length);
          if (ret == 0)
            {
              result->wifi_clm_version_valid =
                sdio_wifi_version_valid(result->wifi_clm_version, length);
              if (!result->wifi_clm_version_valid)
                {
                  ret = -EPROTO;
                }
            }
        }
#endif

#ifdef CONFIG_RASPI4B_WIFI_CAPS_SELFTEST
      if (ret == 0)
        {
          struct bcmf_sdpcm_rx_ops_s receive = {
            .event = sdio_wifi_event, .context = result };

          ret = bcmf_sdpcm_set_receive(&session, &receive);
          if (ret == 0)
            {
              ret = sdio_wifi_caps_test(&session, result);
            }
        }
#endif

#ifdef CONFIG_RASPI4B_WIFI_SCAN_SELFTEST
      if (ret == 0)
        {
          /* The CDC session and these large buffers must stay off the task
           * stack. Only one diagnostic owns the chip at a time.
           */

          static uint8_t scratch[8192];
          static struct bcmf_scan_bss_s records[64];
          struct bcmf_scan_result_s scan;

          ret = bcmf_scan_passive(&session, result->wifi_channels,
                                  result->wifi_channel_count,
                                  scratch, sizeof(scratch),
                                  records, 64, &scan);
          result->wifi_scan_stage = scan.stage;
          result->wifi_scan_polls = scan.polls;
          result->wifi_scan_count = scan.count;
          result->wifi_scan_event = scan.event_received;
          result->wifi_scan_event_late = scan.event_late;
          result->wifi_scan_status = scan.event_status;
          result->wifi_scan_reason = scan.event_reason;
          result->wifi_scan_up = scan.radio_started;
          result->wifi_scan_down = scan.radio_stopped;
          result->wifi_scan_mask_restored = scan.mask_restored;
          result->wifi_scan_complete = scan.complete;
          if (scan.complete)
            {
              for (i = 0; i < scan.count; i++)
                {
                  result->wifi_scan_2g += records[i].channel <= 14u;
                  result->wifi_scan_5g += records[i].channel > 14u;
                }
            }
        }
#endif

      result->wifi_control_stage = session.stage;
      result->wifi_control_tx = session.tx_frames;
      result->wifi_control_rx = session.rx_frames;
      result->wifi_control_events = session.event_frames;
      result->wifi_control_stale = session.stale_frames;
      result->wifi_control_status = session.firmware_status;
      result->wifi_control_reply_size = session.reply_size;
      result->wifi_control_reply_command = session.reply_command;
      result->wifi_control_reply_flags = session.reply_flags;
      result->wifi_control_reply_payload = session.reply_payload;
#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
      if (control_irq_touched)
        {
          int irq_cleanup = bcmf_sdio_interrupt_stop(&interrupt);
          result->wifi_control_irq_stopped = irq_cleanup == 0;
          if (irq_cleanup < 0)
            {
              ret = -EUCLEAN;
            }
        }
      result->wifi_control_card_irq = host->card_irq_count;
      result->wifi_control_reads = interrupt.reads;
      result->wifi_control_clears = interrupt.clears;
#endif
    }
#endif

  result->wifi_fw_stage = firmware.stage;
  result->wifi_fw_uploaded = firmware.uploaded;
  result->wifi_fw_verified = firmware.verified;
  result->wifi_nvram_address = firmware.nvram_address;
  result->wifi_nvram_token = firmware.token;
  result->wifi_mailbox = firmware.mailbox;
  result->wifi_ht_clock = firmware.clock;
  result->wifi_f2_ready = firmware.ready;
  result->wifi_fw_loaded = firmware.loaded;
  result->wifi_fw_running = firmware.running;
  result->wifi_protocol_ready = firmware.protocol_ready;
  result->wifi_error = ret;
  result->wifi_flags = bus.last_flags;
  result->wifi_status = host->last_status;
  result->wifi_response = host->last_response;
  result->wifi_touched |= chip.touched;

  if (chip.touched)
    {
      /* Stop Function 2 before restoring the originally inactive CR4.
       * Firmware remains in RAM; this does not restore the old RAM image.
       */

      cleanup = bcmf_sdio_write32(&bus, 0x18004024u, 0);
      stopped &= cleanup == 0;
      flags = 0;
      cleanup = sdhci_sdio_read_byte(host, 0, 2, &enabled, &flags);
      if (cleanup == 0 && flags == 0)
        {
          cleanup = sdhci_sdio_write_byte(host, 0, 2, enabled & ~4u, &flags);
        }

      if (cleanup == 0 && flags == 0)
        {
          cleanup = sdhci_sdio_read_byte(host, 0, 2, &enabled, &flags);
        }

      stopped &= cleanup == 0 && flags == 0 && (enabled & 4u) == 0;
      cleanup = bcmf43455_restore(&bus, &chip);
      stopped &= cleanup == 0;
    }

  if (bus.active)
    {
      cleanup = bcmf_sdio_bus_end(&bus);
      stopped &= cleanup == 0;
    }

  if (changed)
    {
      for (i = 0; i < 4; i++)
        {
          uint8_t actual = 0;

          flags = 0;
          cleanup = sdhci_sdio_write_byte(host, 0, fbr[i], saved[i], &flags);
          if (cleanup == 0 && flags == 0)
            {
              cleanup = sdhci_sdio_read_byte(host, 0, fbr[i], &actual,
                                             &flags);
            }

          stopped &= cleanup == 0 && flags == 0 && actual == saved[i];
        }
    }

  result->wifi_fw_stopped = stopped;
  if (!stopped)
    {
      ret = -EUCLEAN;
    }

  return ret;
}
#endif

static int sdio_cmd53_read_function1(struct sdhci_sdio_host_s *host,
                                     struct raspi4b_sdio_test_result_s *result,
                                     bool data_test)
{
  static const unsigned int chipclock = 0x1000eu;
  static const unsigned int fbr_blksize = 0x110u;
  static const unsigned int window[3] = { 0x1000au, 0x1000bu, 0x1000cu };
  static const uint8_t chipcommon[3] = { 0x00u, 0x00u, 0x18u };
  static const uint8_t clk_alp_req = 0x28u;
  static const uint8_t clk_force_alp = 0x21u;
  static const uint8_t clk_avbits = 0xc0u;
  static const uint8_t clk_alp_available = 0x40u;
  uint8_t value[4] = { 0 };
  uint8_t repeat[4] = { 0 };
  uint8_t fixed = 0;
  uint8_t saved_fbr[2] = { 0 };
  uint8_t saved_clock = 0;
  uint8_t saved_window[3] = { 0 };
  uint8_t flags = 0;
  bool changed = false;
  bool was_enabled = false;
  bool fbr_changed = false;
  bool clock_changed = false;
  bool window_changed = false;
  bool width_changed = false;
  unsigned int failed_stage = 0;
  unsigned int stage = 1;
  unsigned int attempt;
  unsigned int i;
  int restore_window = 0;
  int restore_clock = 0;
  int restore_fbr = 0;
  int restore;
  int ret;

  result->cmd53_attempted = true;
  stage = 1;
  for (i = 0; i < 2u; i++)
    {
      uint8_t byte_flags = 0;

      ret = sdhci_sdio_read_byte(host, 0, fbr_blksize + i,
                                 &saved_fbr[i], &byte_flags);
      if (ret < 0 || byte_flags != 0)
        {
          ret = ret < 0 ? ret : -EIO;
          break;
        }
    }

  if (ret == 0)
    {
      uint8_t blocksize[2] = { data_test ? 4u : 64u, 0u };

      for (i = 0; i < 2u; i++)
        {
          uint8_t byte_flags = 0;

          ret = sdhci_sdio_write_byte(host, 0, fbr_blksize + i,
                                      blocksize[i], &byte_flags);
          fbr_changed = true;
          if (ret < 0 || byte_flags != 0)
            {
              ret = ret < 0 ? ret : -EIO;
              break;
            }
        }
    }

  if (ret < 0 && failed_stage == 0)
    {
      failed_stage = stage;
    }

  if (ret == 0)
    {
      stage = 2;
      ret = raspi4b_sdio_function1_enable(host, &changed, &was_enabled);
      result->function1_was_enabled = was_enabled;
    }

  if (ret < 0 && failed_stage == 0)
    {
      failed_stage = stage;
    }

  if (ret == 0)
    {
      /* Follow Broadcom's bus-core preparation sequence: force the hardware
       * clock requests off, request ALP, wait for ALP availability, then
       * force ALP while leaving HT off.  The original CHIPCLKCSR value is
       * restored during cleanup.
       */

      stage = 3;
      ret = sdhci_sdio_read_byte(host, 1, chipclock, &saved_clock,
                                 &flags);
      if (ret < 0 || flags != 0)
        {
          ret = ret < 0 ? ret : -EIO;
        }

      result->chipclock_before = saved_clock;
      result->chipclock_after = saved_clock;
      if (ret == 0)
        {
          ret = sdhci_sdio_write_byte(host, 1, chipclock,
                                      clk_alp_req, &flags);
          clock_changed = true;
          if (ret < 0 || flags != 0)
            {
              ret = ret < 0 ? ret : -EIO;
            }
        }

      if (ret == 0)
        {
          for (attempt = 0; attempt < 200u; attempt++)
            {
              uint8_t state = 0;

              ret = sdhci_sdio_read_byte(host, 1, chipclock, &state,
                                         &flags);
              if (ret < 0 || flags != 0)
                {
                  ret = ret < 0 ? ret : -EIO;
                  break;
                }

              result->chipclock_after = state;
              if ((state & (uint8_t)~clk_avbits) != clk_alp_req)
                {
                  ret = -EIO;
                  break;
                }

              if ((state & clk_alp_available) != 0)
                {
                  break;
                }

              up_udelay(5000);
            }

          if (ret == 0 && attempt == 200u)
            {
              ret = -ETIMEDOUT;
            }
        }

      if (ret == 0)
        {
          uint8_t state = 0;

          ret = sdhci_sdio_write_byte(host, 1, chipclock,
                                      clk_force_alp, &flags);
          if (ret < 0 || flags != 0)
            {
              ret = ret < 0 ? ret : -EIO;
            }

          up_udelay(65);
          if (ret == 0)
            {
              ret = sdhci_sdio_read_byte(host, 1, chipclock, &state,
                                         &flags);
              if (ret < 0 || flags != 0 ||
                  (state & (uint8_t)~clk_avbits) != clk_force_alp)
                {
                  ret = ret < 0 ? ret : -EIO;
                }
            }

          result->chipclock_after = state;
        }
    }

  if (ret < 0 && failed_stage == 0)
    {
      failed_stage = stage;
    }

  if (ret == 0)
    {
      stage = 4;
      for (i = 0; i < 3u; i++)
        {
          uint8_t byte_flags = 0;

          ret = sdhci_sdio_read_byte(host, 1, window[i],
                                     &saved_window[i], &byte_flags);
          if (ret < 0 || byte_flags != 0)
            {
              ret = ret < 0 ? ret : -EIO;
              break;
            }
        }

      if (ret < 0 && failed_stage == 0)
        {
          failed_stage = stage;
        }

      if (ret == 0)
        {
          stage = 5;
          for (i = 0; i < 3u; i++)
            {
              uint8_t byte_flags = 0;

              ret = sdhci_sdio_write_byte(host, 1, window[i],
                                          chipcommon[i], &byte_flags);
              window_changed = true;
              if (ret < 0 || byte_flags != 0)
                {
                  ret = ret < 0 ? ret : -EIO;
                  break;
                }
            }
        }

      if (ret < 0 && failed_stage == 0)
        {
          failed_stage = stage;
        }

      if (ret == 0)
        {
          /* ChipCommon register 0 at backplane 0x18000000 is the
           * read-only core identification register.  Broadcom function 1
           * accesses it with the bit-15 4-byte backplane flag after
           * selecting the window through 0x1000a..0x1000c.
           */

          stage = 6;
          ret = sdhci_sdio_read_extended(host, 1, 0x8000u, value, 4, 0,
                                         true, &flags);
          result->cmd53_data_stage = host->last_data_stage;
          result->cmd53_host_status = host->last_status;
          result->cmd53_host_response = host->last_response;
          result->cmd53_flags = flags;
          result->cmd53_value = (uint32_t)value[0] |
                                ((uint32_t)value[1] << 8) |
                                ((uint32_t)value[2] << 16) |
                                ((uint32_t)value[3] << 24);
          if (ret == 0 && flags != 0)
            {
              ret = -EIO;
            }
        }

      if (ret < 0 && failed_stage == 0)
        {
          failed_stage = stage;
        }

      if (ret == 0)
        {
          uint8_t byte_flags = 0;

          stage = 7;
          ret = sdhci_sdio_read_extended(host, 1, 0x8000u, &fixed, 1, 0,
                                         false, &byte_flags);
          result->cmd53_fixed_value = fixed;
          if (ret == 0 && byte_flags != 0)
            {
              ret = -EIO;
            }

          if (ret == 0)
            {
              ret = sdhci_sdio_read_extended(host, 1, 0x8000u, repeat, 4,
                                             0, true, &byte_flags);
              if (ret == 0 && byte_flags != 0)
                {
                  ret = -EIO;
                }
            }

          if (ret == 0 &&
              (memcmp(value, repeat, sizeof(value)) != 0 ||
               value[0] != fixed ||
               (value[0] == 0xffu && value[1] == 0xffu &&
                value[2] == 0xffu && value[3] == 0xffu) ||
               (value[0] == 0 && value[1] == 0 &&
                value[2] == 0 && value[3] == 0)))
            {
              ret = -EIO;
            }

          result->cmd53_verified = ret == 0;
        }

      if (ret < 0 && failed_stage == 0)
        {
          failed_stage = stage;
        }

    }

  if (ret == 0 && data_test)
    {
      uint8_t capabilities;

      stage = 9;
      ret = sdhci_sdio_read_byte(host, 0, 8u, &capabilities, &flags);
      if (ret == 0 && (flags != 0 || (capabilities & 2u) == 0))
        {
          ret = -ENOTSUP;
        }

      if (ret == 0)
        {
          ret = sdio_cmd53_blocks(host, value);
        }

      result->cmd53_block_verified = ret == 0;
    }

  if (ret == 0 && data_test)
    {
      uint8_t selector = 0x80u;
      uint8_t readback = 0;

      stage = 10;

      /* BCM43455 Function 1 miscellaneous registers use CMD52 (also the
       * Linux v6.12 brcmfmac convention).  This chip rejects CMD53 here.
       * Exercise that rejection and prove the host data-line reset leaves
       * both CMD52 and subsequent CMD53 block reads usable.  Do not count
       * this as a successful data write.
       */

      ret = sdhci_sdio_write_extended(host, 1, window[0], &selector,
                                      1, 0, true, &flags);
      result->cmd53_write_rejected = ret == -ERANGE && flags == 1u;
      if (result->cmd53_write_rejected)
        {
          ret = sdhci_sdio_read_byte(host, 1, window[0], &readback, &flags);
        }
      else if (ret == 0)
        {
          ret = -EPROTO;
        }

      if (ret == 0 && (flags != 0 || readback != chipcommon[0]))
        {
          ret = -EIO;
        }

      if (ret == 0)
        {
          ret = sdio_cmd53_blocks(host, value);
        }

      result->cmd53_recovery_verified = ret == 0;
    }

#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
  if (ret == 0 && host->irq_enabled)
    {
      ret = sdio_irq_stress(host, value, result);
    }
#endif

  if (ret == 0 && data_test)
    {
      stage = 11;
      ret = sdhci_sdio_set_bus_width(host, 4u);
      if (ret == 0)
        {
          width_changed = true;
          ret = sdio_cmd53_blocks(host, value);
          result->cmd53_wide_verified = ret == 0;
#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
          if (ret == 0 && host->irq_enabled)
            {
              ret = sdio_irq_stress(host, value, result);
            }
#endif
        }
    }

  if (ret < 0 && failed_stage == 0)
    {
      failed_stage = stage;
    }

#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
  if (ret == 0 && data_test && host->irq_enabled)
    {
      stage = 13;
      ret = sdio_wifi_ram_test(host, result);
#ifdef CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST
      if (ret == 0)
        {
          stage = 14;
          ret = sdio_wifi_firmware_test(host, result);
        }
#endif
      if (ret < 0)
        {
          failed_stage = stage;
        }
    }
#endif

  if (width_changed)
    {
      restore = sdhci_sdio_set_bus_width(host, 1u);
      result->bus_width_restored = restore == 0;
      if (restore < 0)
        {
          failed_stage = 12;
          ret = -EUCLEAN;
        }
    }

  if (window_changed)
    {
      for (i = 0; i < 3u; i++)
        {
          uint8_t byte_flags = 0;
          int restore_ret;

          restore_ret = sdhci_sdio_write_byte(host, 1, window[i],
                                              saved_window[i],
                                              &byte_flags);
          if (restore_window == 0 &&
              (restore_ret < 0 || byte_flags != 0))
            {
              restore_window = restore_ret < 0 ? restore_ret : -EIO;
            }
        }
    }

  if (clock_changed)
    {
      uint8_t byte_flags = 0;
      int restore_ret;

      restore_ret = sdhci_sdio_write_byte(host, 1, chipclock,
                                          saved_clock, &byte_flags);
      if (restore_clock == 0 &&
          (restore_ret < 0 || byte_flags != 0))
        {
          restore_clock = restore_ret < 0 ? restore_ret : -EIO;
        }
    }

  if (fbr_changed)
    {
      for (i = 0; i < 2u; i++)
        {
          uint8_t byte_flags = 0;
          int restore_ret;

          restore_ret = sdhci_sdio_write_byte(host, 0, fbr_blksize + i,
                                              saved_fbr[i], &byte_flags);
          if (restore_fbr == 0 &&
              (restore_ret < 0 || byte_flags != 0))
            {
              restore_fbr = restore_ret < 0 ? restore_ret : -EIO;
            }
        }
    }

  if (restore_window < 0)
    {
      failed_stage = 8;
      ret = ret == 0 ? restore_window : -EUCLEAN;
    }

  if (restore_clock < 0)
    {
      failed_stage = 8;
      ret = ret == 0 ? restore_clock : -EUCLEAN;
    }

  if (restore_fbr < 0)
    {
      failed_stage = 8;
      ret = ret == 0 ? restore_fbr : -EUCLEAN;
    }

  if (ret < 0 && failed_stage == 0)
    {
      failed_stage = stage;
    }

  result->cmd53_stage = failed_stage != 0 ? failed_stage : stage;

  restore = sdio_function1_disable(host, changed);
  if (restore < 0)
    {
      (void)raspi4b_sdio_io_reset(host);
      result->cmd53_stage = 8;
      return ret == 0 ? restore : -EUCLEAN;
    }

  return ret;
}


static int raspi4b_sdio_run_unowned_selftest(bool extended, bool data_test,
                                     bool irq_test,
                                     struct raspi4b_sdio_test_result_s *result)
{
  struct raspi4b_sdio_resources_s resources;
  struct raspi4b_sdio_test_result_s local;
  struct bcm2711_cprman_s *cprman;
  struct bcm2711_cprman_clock_info_s clock;
  struct bcm2835_firmware_gpio_s gpio;
  struct sdhci_sdio_ops_s ops;
  struct sdhci_sdio_config_s config;
  static struct sdhci_sdio_host_s host;
  struct sdhci_sdio_info_s info;
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  bool wl_before;
  bool wl_changed = false;
#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
  struct watchdog_status_s guard_status;
  bool guard_opened = false;
  bool guarded = false;
#endif
  int ret;

#ifndef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
  (void)irq_test;
#endif

  if (result == NULL)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  ret = raspi4b_sdio_discover(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      return ret;
    }

#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
  {
    int bluetooth = dtb_path_offset(fdt_get(),
                                     "/soc/serial@7e201000/bluetooth");

    if (bluetooth < 0 ||
        dtb_node_available_recursive(fdt_get(), bluetooth) != 0)
      {
        return -EBUSY;
      }
  }
#endif

  ret = raspi4b_clock_initialize();
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2711_cprman_get_clock(cprman, resources.clock_id, &clock);
  if (ret < 0)
    {
      return ret;
    }

  local.clock_ctl_before = clock.ctl;
  local.clock_div_before = clock.div;
  local.clock_was_enabled = clock.enabled;
  if (!clock.enabled)
    {
      ret = bcm2711_cprman_enable_clock(cprman, resources.clock_id,
                                        SDIO_MAX_CLOCK_HZ);
    }
  if (ret < 0)
    {
      return ret;
    }

  up_udelay(1000);
  ret = bcm2711_cprman_get_clock(cprman, resources.clock_id, &clock);
  if (ret < 0)
    {
      return ret;
    }

  local.clock_enabled = clock.enabled;
  local.clock_rate_after = clock.rate_hz > UINT32_MAX ?
                           UINT32_MAX : (uint32_t)clock.rate_hz;
  if (!local.clock_enabled || clock.rate_hz == 0 ||
      clock.rate_hz > UINT32_MAX)
    {
      return -EIO;
    }

  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_firmware_gpio_initialize(&gpio, mailbox_base,
                                         mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_firmware_gpio_get_state(&gpio, SDIO_WL_ON_LINE,
                                        &wl_before);
  if (ret < 0)
    {
      return ret;
    }

  local.wl_before = wl_before;
  local.wl_during = wl_before;
#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
  if (!wl_before)
    {
      *result = local;
      return -ENODEV;
    }
#endif
  if (!wl_before)
    {
      wl_changed = true;
      ret = bcm2835_firmware_gpio_set_state(&gpio, SDIO_WL_ON_LINE, true);
      if (ret < 0)
        {
          goto restore_wl;
        }

      ret = bcm2835_firmware_gpio_get_state(&gpio, SDIO_WL_ON_LINE,
                                            &local.wl_during);
      if (ret < 0)
        {
          goto restore_wl;
        }

      if (!local.wl_during)
        {
          ret = -EIO;
          goto restore_wl;
        }
    }

  up_udelay(10000);
  memset(&ops, 0, sizeof(ops));
  ops.read = raspi4b_sdio_reg_read;
  ops.write = raspi4b_sdio_reg_write;
  ops.delay_us = raspi4b_sdio_delay;
  ops.context = (void *)(uintptr_t)resources.address;
  memset(&config, 0, sizeof(config));

  /* bcm2835-sdhci reports no capability register contents; use the same
   * 3.3 V/high-speed/1024-byte block capabilities as Linux sdhci-iproc and
   * the clock framework rate from CPRMAN.
   */

  config.capabilities = (1u << 24) | (1u << 21) | (1u << 16);
  config.base_clock_hz = local.clock_rate_after;
  ret = sdhci_sdio_initialize(&host, &ops, &config, &info);
#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
  if (ret == 0 && info.cccr[2] != 0)
    {
      ret = -EBUSY;
    }
#endif
  if (ret == 0 && extended)
    {
      /* Reset the card's I/O portion through CCCR.ABORT and perform a full
       * selection sequence again.  This clears a data phase left pending by
       * an earlier interrupted diagnostic before testing CMD53.
       */

      ret = raspi4b_sdio_io_reset(&host);
      if (ret == 0)
        {
          ret = sdhci_sdio_initialize(&host, &ops, &config, &info);
        }
    }

  local.version = host.version;
  local.capabilities = host.capabilities;
  local.stage = info.stage;
  local.ocr = info.ocr;
  local.rca = info.rca;
  local.cis_pointer = info.cis_pointer;
  local.function_count = info.function_count;
  memcpy(local.cccr, info.cccr, sizeof(local.cccr));
  memcpy(local.cis, info.cis, sizeof(local.cis));
  memcpy(local.fbr, info.fbr, sizeof(local.fbr));

  if (ret == 0 && extended)
    {
#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
      if (irq_test)
        {
          ret = file_open(&g_sdio_guard, "/dev/watchdog0", O_RDWR);
          guard_opened = ret == 0;
          if (ret == 0)
            {
              ret = file_ioctl(&g_sdio_guard, WDIOC_GETSTATUS,
                                (unsigned long)(uintptr_t)&guard_status);
              if (ret == 0 && (guard_status.flags & WDFLAGS_ACTIVE) != 0)
                {
                  ret = -EBUSY;
                }
            }

          if (ret == 0)
            {
              ret = file_ioctl(&g_sdio_guard, WDIOC_SETTIMEOUT, 15000);
            }

          if (ret == 0)
            {
              ret = file_ioctl(&g_sdio_guard, WDIOC_START, 0);
              guarded = ret == 0;
            }

          if (ret == 0)
            {
              ret = raspi4b_sdio_irq_setup(&host, resources.irq);
            }
#  ifdef CONFIG_RASPI4B_SD_DMA
          if (ret == 0)
            {
              ret = sdio_irq_check_sd(&local);
            }
#  endif
        }

#endif
      if (ret == 0)
        {
          ret = sdio_cmd53_read_function1(&host, &local, data_test);
        }
    }

  local.last_status = host.last_status;
  local.last_response = host.last_response;
#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
  if (irq_test)
    {
      if (g_sdio_irq_attached)
        {
          int released = raspi4b_sdio_irq_release(&host);
          if (released < 0 && ret == 0)
            {
              ret = -EUCLEAN;
            }
        }

      local.irq_count = host.irq_count;
      local.irq_waits = host.irq_waits;
      local.irq_detached = !g_sdio_irq_attached;
#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
      local.wifi_control_irq_detached =
        !g_sdio_irq_attached && !host.irq_enabled;
#endif
      if (ret == 0 && (host.irq_count == 0 || host.irq_waits == 0 ||
                       local.irq_reads != 192u))
        {
          ret = -EIO;
        }
#  ifdef CONFIG_RASPI4B_SD_DMA
      if (ret == 0)
        {
          ret = sdio_irq_check_sd(&local);
          local.shared_sd_after = ret == 0;
          if (ret == 0 && local.shared_sd_reads != 10u)
            {
              ret = -EIO;
            }
        }
#  endif
    }
#endif

restore_wl:
#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
  if (local.wifi_touched)
    {
      bool state = false;
      int power = bcm2835_firmware_gpio_get_state(&gpio, SDIO_WL_ON_LINE,
                                                  &state);

      local.wifi_power_restored = power == 0 && state == wl_before;
      if (!local.wifi_power_restored)
        {
          ret = -EUCLEAN;
        }
    }
#endif
  if (wl_changed)
    {
      int restore = bcm2835_firmware_gpio_set_state(&gpio,
                                                    SDIO_WL_ON_LINE, false);
      if (restore < 0 && ret == 0)
        {
          ret = restore;
        }

      if (restore == 0)
        {
          bool state = true;

          if (bcm2835_firmware_gpio_get_state(&gpio, SDIO_WL_ON_LINE,
                                              &state) == 0 &&
              !state)
            {
              local.wl_restored = true;
            }
          else if (ret == 0)
            {
              ret = -EIO;
            }
        }
    }
  else
    {
      local.wl_restored = true;
    }

#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
  if (guarded && ret == 0 &&
      file_ioctl(&g_sdio_guard, WDIOC_STOP, 0) < 0)
    {
      ret = -EUCLEAN;
    }

#ifdef CONFIG_RASPI4B_WIFI_RUNTIME
  g_sdio_diag_unsafe = guarded && ret < 0;
  if (guard_opened && !g_sdio_diag_unsafe &&
      file_close(&g_sdio_guard) < 0)
#else
  if (guard_opened && file_close(&g_sdio_guard) < 0)
#endif
    {
      ret = -EUCLEAN;
    }
#ifdef CONFIG_RASPI4B_WIFI_RUNTIME
  g_sdio_diag_unsafe |= guard_opened && ret < 0;
#endif
#endif

  *result = local;
  return ret;
}

static int raspi4b_sdio_run_selftest(bool extended, bool data_test,
                                     bool irq_test,
                                     struct raspi4b_sdio_test_result_s *result)
{
  int ret;
#ifdef CONFIG_RASPI4B_WIFI_RUNTIME
  ret = raspi4b_sdio_claim();
  if (ret < 0)
    {
      return ret;
    }
  raspi4b_sdio_wifi_invalidate_host();
#endif
  ret = raspi4b_sdio_run_unowned_selftest(extended, data_test, irq_test, result);
#ifdef CONFIG_RASPI4B_WIFI_RUNTIME
  if (!g_sdio_diag_unsafe)
    {
      raspi4b_sdio_release();
    }
#endif
  return ret;
}

int raspi4b_sdio_selftest(struct raspi4b_sdio_test_result_s *result)
{
  return raspi4b_sdio_run_selftest(false, false, false, result);
}

int raspi4b_sdio_cmd53_selftest(struct raspi4b_sdio_test_result_s *result)
{
  return raspi4b_sdio_run_selftest(true, false, false, result);
}

int raspi4b_sdio_data_selftest(struct raspi4b_sdio_test_result_s *result)
{
  return raspi4b_sdio_run_selftest(true, true, false, result);
}

#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
static int sdio_irq_stress(struct sdhci_sdio_host_s *host,
                            const uint8_t expected[4],
                            struct raspi4b_sdio_test_result_s *result)
{
  unsigned int round;
  int ret;

  for (round = 0; round < 32u; round++)
    {
      ret = sdio_cmd53_blocks(host, expected);
      if (ret < 0)
        {
          return ret;
        }

      result->irq_reads += 3;
      if ((round & 7u) == 7u)
        {
#  ifdef CONFIG_RASPI4B_SD_DMA
          ret = sdio_irq_check_sd(result);
          if (ret < 0)
            {
              return ret;
            }
#  endif
          ret = file_ioctl(&g_sdio_guard, WDIOC_KEEPALIVE, 0);
          if (ret < 0)
            {
              return ret;
            }
        }
    }

  return 0;
}

int raspi4b_sdio_irq_selftest(struct raspi4b_sdio_test_result_s *result)
{
  return raspi4b_sdio_run_selftest(true, true, true, result);
}
#endif
