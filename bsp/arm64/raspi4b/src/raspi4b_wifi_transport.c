/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_wifi_transport.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"
#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/libs/timers/watchdog.h"
#include "sinxos/string.h"
#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/wireless/bcmf_clm.h"
#include "drivers/wireless/bcmf_sdio_interrupt.h"
#include "raspi4b_clock.h"
#include "raspi4b_mailbox.h"
#include "raspi4b_sdio.h"
#include "raspi4b_sdio_hal.h"
#include "raspi4b_wifi_resources.h"
#ifdef CONFIG_RASPI4B_SD_DMA
#  include "raspi4b_sd.h"
#endif

#define SDIO_MAX_CLOCK_HZ 100000000u
#define SDIO_WL_ON_LINE   1u

/* Reuse the diagnostics' HAL and recovery sequence. All objects
 * reachable by IRQ or a background WLAN worker are resident. This first
 * runtime uses the already validated PIO/command IRQ path at init speed.
 */

static struct
{
  struct sdhci_sdio_host_s host;
  struct bcmf_sdio_bus_s bus;
  struct bcmf43455_chip_s chip;
  struct bcmf_sdpcm_s session;
  struct bcmf_sdio_interrupt_s interrupt;
  struct bcm2835_firmware_gpio_s gpio;
  struct file guard;
  struct bcmf_firmware_result_s firmware;
  struct raspi4b_wifi_runtime_result_s result;
  uint8_t fbr[4];
  uint8_t chipclock;
  uint8_t ioex;
  bool owned;
  bool guard_open;
  bool guarded;
  bool gpio_ready;
  bool wl_before;
  bool ioex_changed;
  bool fbr_changed;
  bool clock_changed;
  bool width_changed;
  bool interrupt_ready;
  bool interrupt_started;
  bool close_failed;
} g_wifi_runtime;

static const unsigned int g_wifi_fbr[4] = { 0x110, 0x111, 0x210, 0x211 };
static bool g_wifi_host_reusable;

void raspi4b_sdio_wifi_invalidate_host(void)
{
  g_wifi_host_reusable = false;
}

static bool wifi_version_valid(char *version, size_t length)
{
  size_t n;
  for (n = 0; n < length && version[n] != '\0'; n++)
    {
      if ((unsigned char)version[n] < 32 || (unsigned char)version[n] > 126)
        {
          version[n] = ' ';
        }
    }
  return n > 0 && n < length;
}

static int wifi_read(unsigned int function, unsigned int address,
                       uint8_t *value)
{
  uint8_t flags = 0;
  int ret = sdhci_sdio_read_byte(&g_wifi_runtime.host, function, address,
                                 value, &flags);
  return ret < 0 ? ret : flags != 0 ? -EIO : 0;
}

static int wifi_write(unsigned int function, unsigned int address,
                        uint8_t value, uint8_t mask)
{
  uint8_t flags = 0;
  uint8_t actual = 0;
  int ret = sdhci_sdio_write_byte(&g_wifi_runtime.host, function, address,
                                  value, &flags);
  if (ret == 0 && flags == 0)
    {
      ret = wifi_read(function, address, &actual);
    }
  return ret < 0 ? ret :
    flags != 0 || (actual & mask) != (value & mask) ? -EIO : 0;
}

static int wifi_feed(void *context)
{
  (void)context;
  if (!g_wifi_runtime.guarded)
    {
      return -EIO;
    }
  return file_ioctl(&g_wifi_runtime.guard, WDIOC_KEEPALIVE, 0);
}

int raspi4b_sdio_wifi_open(struct bcmf_sdpcm_s **session, uint8_t mac[6],
                          bool *acquired)
{
  static const uint8_t blocksize[4] = { 64, 0, 0, 2 };
  struct raspi4b_sdio_resources_s resources;
  struct bcm2711_cprman_s *cprman;
  struct bcm2711_cprman_clock_info_s clock;
  struct sdhci_sdio_ops_s host_ops = { 0 };
  struct sdhci_sdio_config_s config = { 0 };
  struct sdhci_sdio_info_s info = { 0 };
  struct watchdog_status_s status;
  struct bcmf_firmware_ops_s ops = { .keepalive = wifi_feed };
  struct bcmf_clm_result_s clm;
  uintptr_t mailbox;
  uint32_t bus_address;
  char version[256];
  uint8_t mac_reply[32] = { 0 };
  uint8_t state = 0;
  size_t length = 0;
  unsigned int i;
  bool changed;
  bool was_enabled;
  bool reselect;
  int bluetooth;
  int ret;

  if (acquired == NULL)
    {
      return -EINVAL;
    }
  *acquired = false;
  if (session == NULL || mac == NULL)
    {
      return -EINVAL;
    }
  *session = NULL;
  ret = raspi4b_sdio_claim();
  if (ret < 0)
    {
      return ret;
    }
  reselect = g_wifi_host_reusable;
  g_wifi_host_reusable = false;
  if (reselect)
    {
      /* A previous verified close leaves the card selected. Preserve the
       * resident, IRQ-detached host long enough to reset SDIO I/O before
       * repeating CMD0/CMD5 enumeration. CMD0 alone is not an I/O reset.
       * Do this only after the watchdog is armed below.
       */
      memset((uint8_t *)&g_wifi_runtime + sizeof(g_wifi_runtime.host), 0,
               sizeof(g_wifi_runtime) - sizeof(g_wifi_runtime.host));
    }
  else
    {
      memset(&g_wifi_runtime, 0, sizeof(g_wifi_runtime));
    }
  g_wifi_runtime.owned = true;
  *acquired = true;
  g_wifi_runtime.result.stage = 1;
  ret = raspi4b_sdio_discover(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      return ret;
    }
  bluetooth = dtb_path_offset(fdt_get(), "/soc/serial@7e201000/bluetooth");
  if (bluetooth < 0 ||
      dtb_node_available_recursive(fdt_get(), bluetooth) != 0)
    {
      return -EBUSY;
    }
  ret = raspi4b_clock_initialize();
  if (ret == 0)
    {
      ret = raspi4b_clock_cprman(&cprman);
    }
  if (ret == 0)
    {
      ret = bcm2711_cprman_get_clock(cprman, resources.clock_id, &clock);
    }
  if (ret == 0 && !clock.enabled)
    {
      ret = bcm2711_cprman_enable_clock(cprman, resources.clock_id,
                                        SDIO_MAX_CLOCK_HZ);
    }
  if (ret == 0)
    {
      up_udelay(1000);
      ret = bcm2711_cprman_get_clock(cprman, resources.clock_id, &clock);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (!clock.enabled || clock.rate_hz == 0 || clock.rate_hz > UINT32_MAX)
    {
      return -EIO;
    }
  /* CPRMAN remains enabled, matching the validated diagnostics. We do not
   * claim to restore its original enable/divider state.
   */
  ret = raspi4b_mailbox_initialize(&mailbox, &bus_address);
  if (ret == 0)
    {
      ret = bcm2835_firmware_gpio_initialize(&g_wifi_runtime.gpio, mailbox,
                                             bus_address);
    }
  if (ret == 0)
    {
      ret = bcm2835_firmware_gpio_get_state(&g_wifi_runtime.gpio,
                                            SDIO_WL_ON_LINE,
                                            &g_wifi_runtime.wl_before);
      g_wifi_runtime.gpio_ready = ret == 0;
    }
  if (ret < 0 || !g_wifi_runtime.wl_before)
    {
      return ret < 0 ? ret : -ENODEV;
    }
  g_wifi_runtime.result.stage = 2;
  ret = file_open(&g_wifi_runtime.guard, "/dev/watchdog0", O_RDWR);
  g_wifi_runtime.guard_open = ret == 0;
  if (ret == 0)
    {
      ret = file_ioctl(&g_wifi_runtime.guard, WDIOC_GETSTATUS,
                        (unsigned long)(uintptr_t)&status);
#ifndef CONFIG_BCM2835_PM_WDT_GUARD
      if (ret == 0 && (status.flags & WDFLAGS_ACTIVE) != 0)
        {
          ret = -EBUSY;
        }
#endif
    }
  if (ret == 0)
    {
      ret = file_ioctl(&g_wifi_runtime.guard, WDIOC_SETTIMEOUT, 15000);
    }
  if (ret == 0)
    {
      ret = file_ioctl(&g_wifi_runtime.guard, WDIOC_START, 0);
      g_wifi_runtime.guarded = ret == 0;
    }
  if (ret < 0)
    {
      return ret;
    }
  host_ops.read = raspi4b_sdio_reg_read;
  host_ops.write = raspi4b_sdio_reg_write;
  host_ops.delay_us = raspi4b_sdio_delay;
  host_ops.context = (void *)(uintptr_t)resources.address;
  config.capabilities = (1u << 24) | (1u << 21) | (1u << 16);
  config.base_clock_hz = (uint32_t)clock.rate_hz;
  if (reselect)
    {
      ret = raspi4b_sdio_io_reset(&g_wifi_runtime.host);
    }
  if (ret == 0)
    {
      ret = sdhci_sdio_initialize(&g_wifi_runtime.host, &host_ops,
                                  &config, &info);
    }
  g_wifi_runtime.result.init_stage = info.stage;
  if (ret == 0 && info.cccr[2] != 0)
    {
      return -EBUSY;
    }
  if (ret == 0)
    {
      ret = raspi4b_sdio_io_reset(&g_wifi_runtime.host);
    }
  if (ret == 0)
    {
      ret = sdhci_sdio_initialize(&g_wifi_runtime.host, &host_ops,
                                  &config, &info);
      g_wifi_runtime.result.init_stage = info.stage;
    }
  if (ret == 0)
    {
      ret = raspi4b_sdio_irq_setup(&g_wifi_runtime.host, resources.irq);
    }
  if (ret == 0)
    {
      ret = wifi_read(0, 2, &g_wifi_runtime.ioex);
    }
  if (ret == 0 && g_wifi_runtime.ioex != 0)
    {
      ret = -EBUSY;
    }
  if (ret < 0)
    {
      return ret;
    }
  g_wifi_runtime.result.stage = 3;
  g_wifi_runtime.ioex_changed = true; /* Record before the attempted write. */
  ret = raspi4b_sdio_function1_enable(&g_wifi_runtime.host, &changed, &was_enabled);
  if (ret == 0)
    {
      ret = wifi_read(1, 0x1000e, &g_wifi_runtime.chipclock);
    }
  if (ret == 0)
    {
      g_wifi_runtime.clock_changed = true;
      ret = wifi_write(1, 0x1000e, 0x28, 0x3f);
    }
  for (i = 0; ret == 0 && i < 200; i++)
    {
      ret = wifi_read(1, 0x1000e, &state);
      if (ret == 0 && (state & 0x3f) != 0x28)
        {
          ret = -EIO;
        }
      if (ret < 0 || (state & 0x40) != 0)
        {
          break;
        }
      up_udelay(5000);
    }
  if (ret == 0 && i == 200)
    {
      ret = -ETIMEDOUT;
    }
  if (ret == 0)
    {
      ret = wifi_write(1, 0x1000e, 0x21, 0x3f);
      up_udelay(65);
    }
  for (i = 0; ret == 0 && i < 4; i++)
    {
      ret = wifi_read(0, g_wifi_fbr[i], &g_wifi_runtime.fbr[i]);
    }
  if (ret < 0)
    {
      return ret;
    }
  g_wifi_runtime.fbr_changed = true;
  for (i = 0; ret == 0 && i < 4; i++)
    {
      ret = wifi_write(0, g_wifi_fbr[i], blocksize[i], 0xff);
    }
  if (ret == 0)
    {
      g_wifi_runtime.width_changed = true;
      ret = sdhci_sdio_set_bus_width(&g_wifi_runtime.host, 4);
    }
  g_wifi_runtime.result.stage = 4;
  if (ret == 0)
    {
      ret = bcmf_sdio_bus_begin(&g_wifi_runtime.bus, &g_wifi_runtime.host);
    }
  if (ret == 0)
    {
      ret = bcmf43455_probe(&g_wifi_runtime.bus, &g_wifi_runtime.chip);
    }
  if (ret == 0 && g_wifi_runtime.chip.reset_before == 0 &&
      (g_wifi_runtime.chip.ioctl_before & 0x20) == 0)
    {
      return -EBUSY;
    }
  if (ret == 0)
    {
      ret = bcmf43455_prepare(&g_wifi_runtime.bus, &g_wifi_runtime.chip);
    }
  if (ret == 0)
    {
      ret = bcmf_firmware_load(&g_wifi_runtime.bus, &g_wifi_runtime.chip,
                               &g_raspi4b_wifi_resources, &ops,
                               &g_wifi_runtime.firmware);
    }
  g_wifi_runtime.result.uploaded = g_wifi_runtime.firmware.uploaded;
  g_wifi_runtime.result.verified = g_wifi_runtime.firmware.verified;
  g_wifi_runtime.result.stage = 5;
  if (ret == 0)
    {
      ret = bcmf_firmware_start(&g_wifi_runtime.bus, &g_wifi_runtime.chip,
                                &g_raspi4b_wifi_resources, &ops,
                                &g_wifi_runtime.firmware);
    }
  if (ret == 0)
    {
      ret = bcmf_sdpcm_initialize(&g_wifi_runtime.session,
                                  &g_wifi_runtime.bus, &ops);
    }
  if (ret == 0)
    {
      ret = bcmf_cdc_getvar(&g_wifi_runtime.session, "ver",
                            version, sizeof(version), &length);
    }
  if (ret == 0 && !wifi_version_valid(version, length))
    {
      ret = -EPROTO;
    }
  if (ret == 0)
    {
      ret = bcmf_sdio_interrupt_initialize(&g_wifi_runtime.interrupt,
                                           &g_wifi_runtime.bus,
                                           BCMF_SDIO_INTSTATUS);
      g_wifi_runtime.interrupt_ready = ret == 0;
    }
  if (ret == 0)
    {
      ret = bcmf_cdc_getvar(&g_wifi_runtime.session, "cur_etheraddr",
                            mac_reply, sizeof(mac_reply), &length);
    }
  if (ret == 0 && (length < 6 || (mac_reply[0] & 1) != 0 ||
                  memcmp(mac_reply, "\0\0\0\0\0\0", 6) == 0))
    {
      ret = -EPROTO;
    }
  g_wifi_runtime.result.stage = 6;
  if (ret == 0)
    {
      ret = bcmf_clm_load(&g_wifi_runtime.session,
                          g_raspi4b_wifi_resources.clm,
                          g_raspi4b_wifi_resources.clm_size, &clm);
    }
  if (ret == 0)
    {
      ret = bcmf_cdc_getvar(&g_wifi_runtime.session, "clmver",
                            version, sizeof(version), &length);
    }
  if (ret == 0 && !wifi_version_valid(version, length))
    {
      ret = -EPROTO;
    }
  if (ret == 0)
    {
      memcpy(mac, mac_reply, 6);
      *session = &g_wifi_runtime.session;
      g_wifi_runtime.result.stage = 7;
    }
  return ret;
}

int raspi4b_sdio_wifi_irq_start(void)
{
  int ret;

  if (!g_wifi_runtime.owned || !g_wifi_runtime.interrupt_ready)
    {
      return -EINVAL;
    }
  if (g_wifi_runtime.interrupt_started)
    {
      return -EBUSY;
    }
  ret = bcmf_sdio_interrupt_start(&g_wifi_runtime.interrupt,
                                  BCMF_SDIO_DEFAULT_HOSTINTMASK);
  if (ret == 0)
    {
      g_wifi_runtime.interrupt_started = true;
    }
  return ret;
}

int raspi4b_sdio_wifi_irq_pending(bool *pending)
{
  if (!g_wifi_runtime.owned || !g_wifi_runtime.interrupt_started)
    {
      return -EINVAL;
    }
  return bcmf_sdio_interrupt_poll(&g_wifi_runtime.interrupt, pending);
}

int raspi4b_sdio_wifi_irq_ack(void)
{
  if (!g_wifi_runtime.owned || !g_wifi_runtime.interrupt_started)
    {
      return -EINVAL;
    }
  return bcmf_sdio_interrupt_ack(&g_wifi_runtime.interrupt);
}

int raspi4b_sdio_wifi_irq_rearm(void)
{
  if (!g_wifi_runtime.owned || !g_wifi_runtime.interrupt_started)
    {
      return -EINVAL;
    }
  return sdhci_sdio_rearm_function_irq(g_wifi_runtime.interrupt.bus->host);
}

int raspi4b_sdio_wifi_irq_stop(void)
{
  int ret;

  if (!g_wifi_runtime.owned || !g_wifi_runtime.interrupt_ready)
    {
      return -EINVAL;
    }
  if (!g_wifi_runtime.interrupt_started)
    {
      return 0;
    }
  ret = bcmf_sdio_interrupt_stop(&g_wifi_runtime.interrupt);
  if (ret == 0)
    {
      g_wifi_runtime.interrupt_started = false;
    }
  return ret;
}

int raspi4b_sdio_wifi_close(void)
{
  uint8_t enabled = 0;
  bool wl = false;
  unsigned int i;
  int ret = 0;
  int cleanup;

  if (!g_wifi_runtime.owned)
    {
      /* An open rejected by another owner grants no close rights. */
      return -EBUSY;
    }
  if (g_wifi_runtime.close_failed)
    {
      return -EUCLEAN;
    }
  if (g_wifi_runtime.guarded)
    {
      ret = wifi_feed(NULL);
    }
  if (g_wifi_runtime.interrupt_started)
    {
      cleanup = raspi4b_sdio_wifi_irq_stop();
      if (cleanup < 0)
        {
          g_wifi_runtime.result.cleanup_error = -EUCLEAN;
          g_wifi_runtime.result.closed = false;
          return -EUCLEAN;
        }
    }
  if (g_wifi_runtime.chip.touched)
    {
      cleanup = bcmf_sdio_write32(&g_wifi_runtime.bus, 0x18004024, 0);
      if (cleanup < 0)
        {
          ret = -EUCLEAN;
        }
      cleanup = wifi_read(0, 2, &enabled);
      if (cleanup == 0)
        {
          cleanup = wifi_write(0, 2, enabled & ~4u, 0xff);
        }
      if (cleanup < 0)
        {
          ret = -EUCLEAN;
        }
      cleanup = bcmf43455_restore(&g_wifi_runtime.bus, &g_wifi_runtime.chip);
      if (cleanup < 0)
        {
          ret = -EUCLEAN;
        }
    }
  if (g_wifi_runtime.bus.active &&
      bcmf_sdio_bus_end(&g_wifi_runtime.bus) < 0)
    {
      ret = -EUCLEAN;
    }
  if (g_wifi_runtime.fbr_changed)
    {
      for (i = 0; i < 4; i++)
        {
          if (wifi_write(0, g_wifi_fbr[i], g_wifi_runtime.fbr[i], 0xff) < 0)
            {
              ret = -EUCLEAN;
            }
        }
    }
  if (g_wifi_runtime.clock_changed &&
      wifi_write(1, 0x1000e, g_wifi_runtime.chipclock, 0x3f) < 0)
    {
      ret = -EUCLEAN;
    }
  if (g_wifi_runtime.width_changed &&
      sdhci_sdio_set_bus_width(&g_wifi_runtime.host, 1) < 0)
    {
      ret = -EUCLEAN;
    }
  if (g_wifi_runtime.ioex_changed &&
      wifi_write(0, 2, g_wifi_runtime.ioex, 0xff) < 0)
    {
      ret = -EUCLEAN;
    }
  g_wifi_runtime.result.irq_count = g_wifi_runtime.host.irq_count;
  g_wifi_runtime.result.irq_waits = g_wifi_runtime.host.irq_waits;
  g_wifi_runtime.result.host_status = g_wifi_runtime.host.last_status;
  g_wifi_runtime.result.host_response = g_wifi_runtime.host.last_response;
  if (raspi4b_sdio_irq_release(&g_wifi_runtime.host) < 0)
    {
      ret = -EUCLEAN;
    }
  if (g_wifi_runtime.gpio_ready)
    {
      cleanup = bcm2835_firmware_gpio_get_state(&g_wifi_runtime.gpio,
                                                SDIO_WL_ON_LINE, &wl);
      if (cleanup < 0 || wl != g_wifi_runtime.wl_before)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret == 0 && g_wifi_runtime.guarded)
    {
      ret = file_ioctl(&g_wifi_runtime.guard, WDIOC_STOP, 0);
      if (ret == 0)
        {
          g_wifi_runtime.guarded = false;
        }
    }
  if (ret == 0 && g_wifi_runtime.guard_open)
    {
      ret = file_close(&g_wifi_runtime.guard);
      if (ret == 0)
        {
          g_wifi_runtime.guard_open = false;
        }
      else
        {
          /* This tree's file_close preserves f_inode on negative return.
           * The controller is already quiescent, but ownership is uncertain;
           * rearm reset protection and retain the file/session objects.
           * Do not silently retry close or grant a new controller owner.
           */
          cleanup = file_ioctl(&g_wifi_runtime.guard, WDIOC_START, 0);
          g_wifi_runtime.guarded = cleanup == 0;
          if (cleanup < 0)
            {
              ret = -EUCLEAN;
            }
        }
    }
  g_wifi_runtime.result.cleanup_error = ret;
  g_wifi_runtime.result.closed = ret == 0;
  g_wifi_runtime.close_failed = ret < 0;
  if (ret == 0)
    {
      g_wifi_runtime.owned = false;
      g_wifi_host_reusable = g_wifi_runtime.ioex_changed;
      raspi4b_sdio_release();
    }
  return ret;
}

int raspi4b_sdio_wifi_runtime_selftest(
  struct raspi4b_wifi_runtime_result_s *result)
{
  struct bcmf_sdpcm_s *session;
  struct bcmf_sdpcm_s *rejected;
  uint8_t mac[6];
  unsigned int round;
  unsigned int conflicts = 0;
  unsigned int sd_reads = 0;
  bool acquired;
  bool collided;
  uint32_t host_status;
  uint32_t host_response;
  int ret = 0;
  int cleanup;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  for (round = 0; round < 2 && ret == 0; round++)
    {
      ret = raspi4b_sdio_wifi_open(&session, mac, &acquired);
      if (!acquired)
        {
          return ret;
        }
      if (ret == 0)
        {
          /* No UP/join/scan here: verify the actual persistent lifetime. */
          ret = session != &g_wifi_runtime.session ? -EFAULT : wifi_feed(NULL);
        }
      if (ret == 0)
        {
          int conflict = raspi4b_sdio_wifi_open(&rejected, mac, &collided);
          ret = conflict == -EBUSY && !collided && rejected == NULL ?
                0 : -EUCLEAN;
          conflicts += ret == 0;
        }
#ifdef CONFIG_RASPI4B_SD_DMA
      if (ret == 0)
        {
          struct raspi4b_sd_dma_result_s sd;
          ret = raspi4b_sd_dma_selftest(&sd);
          sd_reads += ret == 0;
        }
#endif
      /* Preserve the failing transfer's status before close issues recovery
       * commands that overwrite the host's last-status fields.
       */
      host_status = g_wifi_runtime.host.last_status;
      host_response = g_wifi_runtime.host.last_response;
      cleanup = raspi4b_sdio_wifi_close();
      *result = g_wifi_runtime.result;
      result->host_status = host_status;
      result->host_response = host_response;
      result->rounds = round + (ret == 0 && cleanup == 0);
      result->conflicts = conflicts;
      if (cleanup < 0)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0 && (result->irq_count == 0 || result->irq_waits == 0 ||
                      result->uploaded == 0 ||
                      result->uploaded != result->verified))
        {
          ret = -EIO;
        }
#ifdef CONFIG_RASPI4B_SD_DMA
      if (ret == 0)
        {
          struct raspi4b_sd_dma_result_s sd;
          ret = raspi4b_sd_dma_selftest(&sd);
          sd_reads += ret == 0;
        }
#endif
      result->sd_reads = sd_reads;
    }
  return ret;
}
