/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "sinxos/fs/fs.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/libs/timers/watchdog.h"
#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/wireless/bcmf_clm.h"
#include "drivers/wireless/bcmf_sdio_interrupt.h"
#include "bsp/arm64/raspi4b/src/raspi4b_clock.h"
#include "bsp/arm64/raspi4b/src/raspi4b_mailbox.h"
#include "bsp/arm64/raspi4b/src/raspi4b_sd.h"
#include "bsp/arm64/raspi4b/src/raspi4b_sdio.h"
#include "bsp/arm64/raspi4b/src/raspi4b_sdio_hal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_wifi_resources.h"

static const uint8_t image[4] = { 1, 2, 3, 4 };
const struct bcmf_firmware_image_s g_raspi4b_wifi_resources = {
  .firmware = image, .firmware_size = sizeof(image),
  .nvram = image, .nvram_size = sizeof(image),
  .clm = image, .clm_size = sizeof(image)
};

static unsigned int steps;
static unsigned int fail_step;
static unsigned int forward_steps;
static unsigned int total_steps;
static unsigned int initializes;
static unsigned int resets;
static unsigned int selects;
static unsigned int core_restores;
static unsigned int sd_reads;
static unsigned int stops;
static unsigned int releases;
static unsigned int uploads;
static unsigned int rearm_attempts;
static unsigned int queries;
static unsigned int interrupt_inits;
static unsigned int interrupt_starts;
static unsigned int interrupt_stops;
static bool interrupt_pending;
static bool interrupt_started;
static bool interrupt_stop_retry;
static uint8_t ioex;
static uint8_t chipclock = 0x40;
static uint8_t fbr[4] = { 8, 1, 16, 1 };
static const uint8_t original_fbr[4] = { 8, 1, 16, 1 };
static bool owned;
static bool irq_attached;
static bool selected;
static bool guarded;
static bool peer_guard;
static bool guard_open;
static bool core_touched;
static bool window_changed;
static bool wide;
static bool wl = true;
static bool bluetooth;
static bool original_running;
static bool no_alp;
static bool r5_error;
static bool bad_version;
static bool bad_mac;
static bool bad_clm;
static bool fail_sd;
static bool rearm_fail;
static bool release_cleanup_fail;
static bool closing;
static bool error_hit;
static struct sdhci_sdio_host_s *resident_host;
static struct bcmf_sdpcm_s *resident_session;
static struct bcm2711_cprman_s clock_provider;
static bool clock_enabled = true;
static uint32_t clock_rate = 100000000;
static unsigned int clock_enables;
static char fdt_blob[8];

static int checkpoint(void)
{
  steps++;
  if (steps == fail_step)
    {
      error_hit = true;
      return -EIO;
    }
  return 0;
}

static void host_event(struct sdhci_sdio_host_s *host)
{
  if (host->irq_enabled)
    {
      assert(irq_attached && resident_host == host);
      host->irq_count++;
      host->irq_waits++;
    }
}

const char *fdt_get(void)
{
  return fdt_blob;
}

uint32_t fdt_get_size(void)
{
  return sizeof(fdt_blob);
}

int dtb_path_offset(const void *fdt, const char *path)
{
  assert(fdt == fdt_blob);
  assert(strcmp(path, "/soc/serial@7e201000/bluetooth") == 0);
  return checkpoint() < 0 ? -EINVAL : 3;
}

int dtb_node_available_recursive(const void *fdt, int node)
{
  assert(fdt == fdt_blob && node == 3);
  return bluetooth ? 1 : 0;
}

int raspi4b_sdio_claim(void)
{
  if (owned)
    {
      return -EBUSY;
    }
  owned = true;
  return 0;
}

void raspi4b_sdio_release(void)
{
  assert(owned && !irq_attached);
  owned = false;
  releases++;
}

int raspi4b_sdio_discover(const void *fdt, unsigned int size,
                          struct raspi4b_sdio_resources_s *resources)
{
  assert(fdt == fdt_blob && size == sizeof(fdt_blob) && owned);
  resources->address = 0xfe300000;
  resources->irq = 158;
  resources->clock_id = 28;
  return checkpoint();
}

int raspi4b_clock_initialize(void)
{
  return checkpoint();
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **provider)
{
  *provider = &clock_provider;
  return checkpoint();
}

int bcm2711_cprman_enable_clock(struct bcm2711_cprman_s *provider,
                                unsigned int clock_id, uint32_t max_hz)
{
  assert(provider == &clock_provider && clock_id == 28 && max_hz == 100000000);
  assert(!clock_enabled);
  clock_enables++;
  clock_enabled = true;
  clock_rate = max_hz;
  return checkpoint();
}

int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *provider,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info)
{
  assert(provider == &clock_provider && clock_id == 28);
  info->enabled = clock_enabled;
  info->rate_hz = clock_rate;
  return checkpoint();
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds <= 10000);
}

uint32_t raspi4b_sdio_reg_read(void *context, unsigned int offset)
{
  (void)offset;
  assert((uintptr_t)context == 0xfe300000);
  return 0;
}

void raspi4b_sdio_reg_write(void *context, unsigned int offset, uint32_t value)
{
  (void)offset;
  (void)value;
  assert((uintptr_t)context == 0xfe300000);
}

void raspi4b_sdio_delay(void *context, unsigned int microseconds)
{
  (void)context;
  up_udelay(microseconds);
}

int raspi4b_mailbox_initialize(uintptr_t *mailbox, uint32_t *bus_address)
{
  *mailbox = 0xfe00b880;
  *bus_address = 0xc0004000;
  return checkpoint();
}

int bcm2835_firmware_gpio_initialize(struct bcm2835_firmware_gpio_s *gpio,
                                     uintptr_t mailbox, uint32_t bus_address)
{
  assert(mailbox == 0xfe00b880 && bus_address == 0xc0004000);
  gpio->mailbox_base = mailbox;
  return checkpoint();
}

int bcm2835_firmware_gpio_get_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool *state)
{
  assert(gpio->mailbox_base == 0xfe00b880 && line == 1);
  *state = wl;
  return checkpoint();
}

int file_open(struct file *filep, const char *path, int flags, ...)
{
  int ret;
  (void)flags;
  assert(!guard_open && strcmp(path, "/dev/watchdog0") == 0);
  ret = checkpoint();
  if (ret == 0)
    {
      guard_open = true;
      filep->marker = 42;
    }
  return ret;
}

int file_ioctl(struct file *filep, int command, unsigned long argument)
{
  int ret;
  assert(guard_open && filep->marker == 42);
  ret = checkpoint();
  if (command == WDIOC_START && closing && !guarded)
    {
      rearm_attempts++;
      if (rearm_fail)
        {
          return -EIO;
        }
    }
  if (ret < 0)
    {
      return ret;
    }
  switch (command)
    {
      case WDIOC_GETSTATUS:
        ((struct watchdog_status_s *)(uintptr_t)argument)->flags =
          guarded || peer_guard ? WDFLAGS_ACTIVE : 0;
        break;
      case WDIOC_SETTIMEOUT:
        assert(argument == 15000 && !guarded);
        break;
      case WDIOC_START:
        guarded = true;
        break;
      case WDIOC_KEEPALIVE:
        assert(guarded);
        break;
      case WDIOC_STOP:
        assert(guarded);
        guarded = false;
        stops++;
        break;
      default:
        assert(false);
    }
  return 0;
}

int file_close(struct file *filep)
{
  int ret;
  assert(guard_open && filep->marker == 42);
  ret = checkpoint();
  if (ret == 0)
    {
      guard_open = false;
      filep->marker = 0;
    }
  return ret;
}

int sdhci_sdio_initialize(struct sdhci_sdio_host_s *host,
                          const struct sdhci_sdio_ops_s *ops,
                          const struct sdhci_sdio_config_s *config,
                          struct sdhci_sdio_info_s *info)
{
  int ret;
  assert(guarded && owned && !irq_attached);
  assert(ops->read == raspi4b_sdio_reg_read &&
         ops->write == raspi4b_sdio_reg_write &&
         ops->delay_us == raspi4b_sdio_delay);
  assert(config->base_clock_hz == clock_rate);
  if (resident_host != NULL)
    {
      assert(resident_host == host);
    }
  resident_host = host;
  memset(host, 0, sizeof(*host));
  host->ops = *ops;
  memset(info, 0, sizeof(*info));
  info->stage = 3;
  initializes++;
  ret = checkpoint();
  /* This card-state model intentionally requires CCCR I/O reset between
   * selected sessions. It exercises the ordering added after the real
   * second-round timeout; it is not proof of that hardware's root cause.
   */
  if (ret == 0 && selected)
    {
      return -ETIMEDOUT;
    }
  if (ret == 0)
    {
      selected = true;
      info->cccr[2] = ioex;
      info->stage = 8;
      selects++;
    }
  return ret;
}

int raspi4b_sdio_io_reset(struct sdhci_sdio_host_s *host)
{
  int ret;
  assert(host == resident_host && guarded && owned && !irq_attached);
  assert(host->ops.read == raspi4b_sdio_reg_read && ioex == 0);
  resets++;
  ret = checkpoint();
  if (ret == 0)
    {
      selected = false;
    }
  return ret;
}

int raspi4b_sdio_irq_setup(struct sdhci_sdio_host_s *host, unsigned int irq)
{
  int ret;
  assert(guarded && owned && selected && !irq_attached && irq == 158);
  ret = checkpoint();
  if (ret == 0)
    {
      irq_attached = true;
      host->irq_enabled = true;
    }
  return ret;
}

int raspi4b_sdio_irq_release(struct sdhci_sdio_host_s *host)
{
  int ret = 0;
  if (irq_attached)
    {
      assert(host == resident_host && owned);
      if (release_cleanup_fail)
        {
          assert(host->irq_enabled);
          return -EIO;
        }
      host->irq_enabled = false;
      ret = checkpoint();
      if (ret == 0)
        {
          irq_attached = false;
        }
    }
  return ret;
}

int raspi4b_sdio_function1_enable(struct sdhci_sdio_host_s *host,
                                 bool *changed, bool *was_enabled)
{
  assert(guarded && ioex == 0 && host == resident_host);
  *changed = true;
  *was_enabled = false;
  ioex = 2; /* Partial changes still require close when the call fails. */
  return checkpoint();
}

static int fbr_index(unsigned int address)
{
  switch (address)
    {
      case 0x110: return 0;
      case 0x111: return 1;
      case 0x210: return 2;
      case 0x211: return 3;
      default: return -1;
    }
}

int sdhci_sdio_read_byte(struct sdhci_sdio_host_s *host,
                         unsigned int function, uint32_t address,
                         uint8_t *value, uint8_t *flags)
{
  int index;
  int ret;
  assert(guarded && owned && selected && host == resident_host);
  host_event(host);
  ret = checkpoint();
  *flags = r5_error && !closing ? 1 : 0;
  if (ret < 0)
    {
      return ret;
    }
  if (function == 0 && address == 2)
    {
      *value = ioex;
    }
  else if (function == 1 && address == 0x1000e)
    {
      *value = no_alp && !closing ? chipclock & ~0x40u : chipclock;
    }
  else
    {
      index = fbr_index(address);
      assert(function == 0 && index >= 0);
      *value = fbr[index];
    }
  return 0;
}

int sdhci_sdio_write_byte(struct sdhci_sdio_host_s *host,
                          unsigned int function, uint32_t address,
                          uint8_t value, uint8_t *flags)
{
  int index;
  assert(guarded && owned && selected && host == resident_host);
  host_event(host);
  *flags = 0;
  if (function == 0 && address == 2)
    {
      ioex = value;
    }
  else if (function == 1 && address == 0x1000e)
    {
      chipclock = value | 0x40;
    }
  else
    {
      index = fbr_index(address);
      assert(function == 0 && index >= 0);
      fbr[index] = value;
    }
  return checkpoint(); /* Writes may change hardware before reporting error. */
}

int sdhci_sdio_set_bus_width(struct sdhci_sdio_host_s *host, unsigned int width)
{
  assert(guarded && owned && host == resident_host &&
         (width == 1 || width == 4));
  wide = width == 4;
  return checkpoint();
}

int bcmf_sdio_bus_begin(struct bcmf_sdio_bus_s *bus,
                        struct sdhci_sdio_host_s *host)
{
  assert(guarded && owned && ioex == 2 && wide &&
         memcmp(fbr, "\100\0\0\2", 4) == 0);
  bus->host = host;
  bus->active = true;
  window_changed = true;
  return checkpoint();
}

int bcmf43455_probe(struct bcmf_sdio_bus_s *bus, struct bcmf43455_chip_s *chip)
{
  assert(bus->active && guarded && owned);
  chip->identified = true;
  chip->id = 0x15264345;
  chip->ioctl_before = original_running ? 0 : 0x21;
  chip->reset_before = 0;
  return checkpoint();
}

int bcmf43455_prepare(struct bcmf_sdio_bus_s *bus,
                      struct bcmf43455_chip_s *chip)
{
  assert(bus->active && guarded && !original_running);
  chip->touched = true;
  core_touched = true;
  return checkpoint();
}

int bcmf_firmware_load(struct bcmf_sdio_bus_s *bus,
                       struct bcmf43455_chip_s *chip,
                       const struct bcmf_firmware_image_s *resources,
                       const struct bcmf_firmware_ops_s *ops,
                       struct bcmf_firmware_result_s *result)
{
  int ret;
  assert(bus->active && chip->touched && guarded && core_touched);
  assert(resources == &g_raspi4b_wifi_resources);
  uploads++;
  ret = checkpoint();
  if (ret == 0)
    {
      ret = ops->keepalive(ops->context);
    }
  result->uploaded = 8;
  result->verified = 8;
  result->loaded = ret == 0;
  return ret;
}

int bcmf_firmware_start(struct bcmf_sdio_bus_s *bus,
                        struct bcmf43455_chip_s *chip,
                        const struct bcmf_firmware_image_s *resources,
                        const struct bcmf_firmware_ops_s *ops,
                        struct bcmf_firmware_result_s *result)
{
  (void)ops;
  assert(bus->active && chip->touched && result->loaded &&
         resources == &g_raspi4b_wifi_resources);
  ioex |= 4;
  chipclock = 0xd0;
  return checkpoint();
}

int bcmf_sdpcm_initialize(struct bcmf_sdpcm_s *session,
                          struct bcmf_sdio_bus_s *bus,
                          const struct bcmf_firmware_ops_s *ops)
{
  assert(ioex == 6 && bus->active && guarded && core_touched);
  if (resident_session != NULL)
    {
      assert(resident_session == session);
    }
  resident_session = session;
  memset(session, 0, sizeof(*session));
  session->bus = bus;
  session->ops = *ops;
  return checkpoint();
}

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *session, const char *name,
                     void *output, size_t capacity, size_t *length)
{
  const char *text = "version";
  assert(session == resident_session && session->bus->active && guarded);
  queries++;
  if (strcmp(name, "cur_etheraddr") == 0)
    {
      assert(capacity == 32);
      memset(output, 0, capacity);
      memcpy(output, bad_mac ? "\1\2\3\4\5\6" : "\2\3\4\5\6\7", 6);
      *length = capacity;
    }
  else
    {
      assert(strcmp(name, "ver") == 0 || strcmp(name, "clmver") == 0);
      assert(capacity >= strlen(text) + 1);
      memcpy(output, text, strlen(text) + 1);
      *length = bad_version ? strlen(text) : strlen(text) + 1;
    }
  return checkpoint();
}

int bcmf_clm_load(struct bcmf_sdpcm_s *session, const uint8_t *blob,
                  size_t length, struct bcmf_clm_result_s *result)
{
  assert(session == resident_session && blob == image && length == 4);
  result->complete = !bad_clm;
  return bad_clm ? -EIO : checkpoint();
}

int bcmf_sdio_interrupt_initialize(struct bcmf_sdio_interrupt_s *interrupt,
                                   struct bcmf_sdio_bus_s *bus,
                                   uint32_t status_address)
{
  assert(bus == resident_session->bus && status_address == BCMF_SDIO_INTSTATUS);
  interrupt_inits++;
  memset(interrupt, 0, sizeof(*interrupt));
  interrupt->bus = bus;
  interrupt->status_address = status_address;
  interrupt->ready = true;
  return checkpoint();
}

int bcmf_sdio_interrupt_start(struct bcmf_sdio_interrupt_s *interrupt,
                              uint32_t mask)
{
  assert(interrupt->bus == resident_session->bus &&
         mask == BCMF_SDIO_DEFAULT_HOSTINTMASK);
  interrupt_starts++;
  interrupt_started = true;
  return checkpoint();
}

int bcmf_sdio_interrupt_poll(struct bcmf_sdio_interrupt_s *interrupt,
                             bool *pending)
{
  assert(interrupt->bus == resident_session->bus && interrupt_started);
  *pending = interrupt_pending;
  return checkpoint();
}

int bcmf_sdio_interrupt_ack(struct bcmf_sdio_interrupt_s *interrupt)
{
  assert(interrupt->bus == resident_session->bus && interrupt_started);
  interrupt_pending = false;
  return checkpoint();
}

int bcmf_sdio_interrupt_stop(struct bcmf_sdio_interrupt_s *interrupt)
{
  assert(interrupt->bus == resident_session->bus && interrupt_started);
  interrupt_stops++;
  if (interrupt_stop_retry)
    {
      interrupt_stop_retry = false;
      return -EIO;
    }
  interrupt_started = false;
  return checkpoint();
}

int sdhci_sdio_rearm_function_irq(struct sdhci_sdio_host_s *host)
{
  assert(host == resident_host && host->irq_enabled &&
         interrupt_started);
  return checkpoint();
}

int bcmf_sdio_write32(struct bcmf_sdio_bus_s *bus, uint32_t address,
                      uint32_t value)
{
  assert(bus->active && guarded && core_touched &&
         address == 0x18004024 && value == 0);
  return checkpoint();
}

int bcmf43455_restore(struct bcmf_sdio_bus_s *bus, struct bcmf43455_chip_s *chip)
{
  int ret;
  assert(bus->active && chip->touched && guarded && core_touched);
  core_restores++;
  ret = checkpoint();
  if (ret == 0)
    {
      core_touched = false;
    }
  return ret;
}

int bcmf_sdio_bus_end(struct bcmf_sdio_bus_s *bus)
{
  int ret;
  assert(bus->active && guarded);
  ret = checkpoint();
  if (ret == 0)
    {
      bus->active = false;
      window_changed = false;
    }
  return ret;
}

int raspi4b_sd_dma_selftest(struct raspi4b_sd_dma_result_s *result)
{
  (void)result;
  sd_reads++;
  if (irq_attached)
    {
      assert(guarded && owned && core_touched);
    }
  else
    {
      assert(!core_touched);
    }
  return fail_sd ? -EIO : 0;
}

static void restored(void)
{
  assert(!owned && !irq_attached && !guarded && !guard_open &&
         !core_touched && !window_changed && !wide && !interrupt_started);
  assert(ioex == 0 && chipclock == 0x40 &&
         memcmp(fbr, original_fbr, 4) == 0);
}

static void baseline(void)
{
  struct bcmf_sdpcm_s *session;
  struct bcmf_sdpcm_s *rejected;
  uint8_t mac[6];
  bool acquired;
  bool collision;
  assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == 0 && acquired);
  assert(session == resident_session && uploads == 1 && guarded);
  forward_steps = steps;
  assert(raspi4b_sdio_wifi_open(&rejected, mac, &collision) == -EBUSY &&
         !collision && rejected == NULL);
  closing = true;
  assert(raspi4b_sdio_wifi_close() == 0);
  total_steps = steps;
  restored();
  assert(interrupt_inits == 1 && interrupt_starts == 0 &&
         interrupt_stops == 0);
  closing = false;
  assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == 0 && acquired);
  assert(initializes == 4 && resets == 3 && uploads == 2);
  assert(session == resident_session);
  closing = true;
  assert(raspi4b_sdio_wifi_close() == 0);
  restored();
  assert(core_restores == 2 && releases == 2);
  assert(interrupt_inits == 2);

  assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == 0 && acquired);
  assert(raspi4b_sdio_wifi_irq_pending(NULL) == -EINVAL);
  interrupt_pending = true;
  assert(raspi4b_sdio_wifi_irq_start() == 0);
  assert(interrupt_starts == 1 && interrupt_started);
  assert(raspi4b_sdio_wifi_irq_start() == -EBUSY);
  bool pending = false;
  assert(raspi4b_sdio_wifi_irq_pending(&pending) == 0 && pending);
  assert(raspi4b_sdio_wifi_irq_ack() == 0 && !interrupt_pending);
  interrupt_stop_retry = true;
  closing = true;
  assert(raspi4b_sdio_wifi_close() == -EUCLEAN);
  assert(owned && selected && interrupt_started);
  assert(raspi4b_sdio_wifi_open(&rejected, mac, &collision) == -EBUSY &&
         !collision);
  assert(raspi4b_sdio_wifi_irq_stop() == 0);
  assert(raspi4b_sdio_wifi_close() == 0);
  restored();
  closing = false;
}

static void injected(void)
{
  struct bcmf_sdpcm_s *session;
  uint8_t mac[6];
  bool acquired;
  unsigned int before;
  int ret = raspi4b_sdio_wifi_open(&session, mac, &acquired);
  int cleanup;
  assert(acquired);
  closing = true;
  cleanup = raspi4b_sdio_wifi_close();
  assert(error_hit && (ret < 0 || cleanup < 0));
  if (cleanup == 0)
    {
      restored();
    }
  else
    {
      assert(owned && guard_open);
      assert(guarded || rearm_fail);
      if (resident_session != NULL)
        {
          resident_session->credit = 0x5a;
        }
      before = steps;
      assert(raspi4b_sdio_wifi_close() == -EUCLEAN && steps == before);
      assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == -EBUSY &&
             !acquired && session == NULL && steps == before);
      if (resident_session != NULL)
        {
          assert(resident_session->credit == 0x5a &&
                 resident_session->bus->host == resident_host);
        }
    }
}

static void runtime(void)
{
  struct raspi4b_wifi_runtime_result_s result;
  assert(raspi4b_sdio_wifi_runtime_selftest(&result) == 0);
  assert(result.rounds == 2 && result.closed && result.cleanup_error == 0);
  assert(result.conflicts == 2 && result.sd_reads == 4 && sd_reads == 4);
  assert(result.init_stage == 8 && result.uploaded == result.verified &&
         result.uploaded == 8 && result.irq_count > 0 && result.irq_waits > 0);
  assert(resets == 3 && initializes == 4);
  restored();
}

static void reused_injected(void)
{
  struct bcmf_sdpcm_s *session;
  uint8_t mac[6];
  bool acquired;
  unsigned int target = fail_step;
  fail_step = 0;
  assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == 0 && acquired);
  closing = true;
  assert(raspi4b_sdio_wifi_close() == 0);
  restored();
  closing = false;
  fail_step = steps + target;
  injected();
}

static void restrictions(void)
{
  struct bcmf_sdpcm_s *session;
  uint8_t mac[6];
  bool acquired;
  int ret;
  assert(raspi4b_sdio_wifi_open(NULL, mac, &acquired) == -EINVAL && !acquired);
  ret = raspi4b_sdio_wifi_open(&session, mac, &acquired);
  assert(ret < 0);
  if (acquired)
    {
      closing = true;
      assert(raspi4b_sdio_wifi_close() == 0);
      assert(!owned && !irq_attached && !core_touched && !wide);
    }
  else
    {
      assert(owned && steps == 0);
    }
}

static void runtime_sd_failure(void)
{
  struct raspi4b_wifi_runtime_result_s result;
  fail_sd = true;
  assert(raspi4b_sdio_wifi_runtime_selftest(&result) == -EIO);
  assert(result.closed && result.cleanup_error == 0 && result.rounds == 0 &&
         result.conflicts == 1 && result.sd_reads == 0);
  assert(sd_reads == 1 && uploads == 1 && core_restores == 1);
  restored();
}

static void invalidation(void)
{
  struct bcmf_sdpcm_s *session;
  uint8_t mac[6];
  bool acquired;
  assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == 0 && acquired);
  assert(raspi4b_sdio_wifi_close() == 0);
  assert(raspi4b_sdio_claim() == 0);
  raspi4b_sdio_wifi_invalidate_host();
  /* Simulate another diagnostic doing a complete I/O reset and detachment.
   * The next WLAN start must not use the old host as a shortcut.
   */
  selected = false;
  raspi4b_sdio_release();
  assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == 0 && acquired);
  assert(resets == 2 && initializes == 4);
  assert(raspi4b_sdio_wifi_close() == 0);
  restored();
}

static void cold_clock(void)
{
  clock_enabled = false;
  clock_rate = 0;
  runtime();
  assert(clock_enabled && clock_enables == 1);
}

static void cold_injected(void)
{
  clock_enabled = false;
  clock_rate = 0;
  injected();
}

static void existing_fast_clock(void)
{
  clock_rate = 250000000;
  runtime();
  assert(clock_enables == 0 && clock_rate == 250000000);
}

static void shared_peer(void)
{
  peer_guard = true; /* GETSTATUS is physical, not a per-file ACTIVE flag. */
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  runtime();
  assert(stops == 2 && !guarded && peer_guard);
#else
  struct bcmf_sdpcm_s *session;
  uint8_t mac[6];
  bool acquired;
  assert(raspi4b_sdio_wifi_open(&session, mac, &acquired) == -EBUSY &&
         acquired && !guarded && !uploads);
  assert(raspi4b_sdio_wifi_close() == 0);
  restored();
  assert(peer_guard && stops == 0);
#endif
}

static void run_child(void (*scenario)(void), int output)
{
  int status;
  pid_t child = fork();
  assert(child >= 0);
  if (child == 0)
    {
      scenario();
      if (output >= 0)
        {
          unsigned int limits[2] = { forward_steps, total_steps };
          assert(write(output, limits, sizeof(limits)) == sizeof(limits));
        }
      exit(0);
    }
  assert(waitpid(child, &status, 0) == child);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
    {
      fprintf(stderr, "WLAN transport scenario failed: injection %u\n", fail_step);
      abort();
    }
}

int main(void)
{
  unsigned int limits[2];
  unsigned int i;
  int descriptors[2];
  assert(pipe(descriptors) == 0);
  run_child(baseline, descriptors[1]);
  assert(read(descriptors[0], limits, sizeof(limits)) == sizeof(limits));
  close(descriptors[0]);
  close(descriptors[1]);
  for (fail_step = 1; fail_step <= limits[1]; fail_step++)
    {
      run_child(injected, -1);
    }
  fail_step = limits[1]; /* Failed file_close followed by failed guard rearm. */
  rearm_fail = true;
  run_child(injected, -1);
  rearm_fail = false;
  for (fail_step = 1; fail_step <= limits[0] + 1; fail_step++)
    {
      /* Reusing the detached host adds one guarded I/O reset before the
       * usual initialization path. Check every failure boundary there too.
       */
      run_child(reused_injected, -1);
    }
  for (fail_step = 1; fail_step <= limits[1] + 1; fail_step++)
    {
      /* Starting a disabled gate adds one fallible enable step. */
      run_child(cold_injected, -1);
    }
  fail_step = 0;
  run_child(runtime, -1);
  run_child(cold_clock, -1);
  run_child(existing_fast_clock, -1);
  run_child(runtime_sd_failure, -1);
  run_child(invalidation, -1);
  run_child(shared_peer, -1);
  for (i = 0; i < 9; i++)
    {
      owned = i == 0;
      bluetooth = i == 1;
      wl = i != 2;
      ioex = i == 3 ? 6 : 0;
      original_running = i == 4;
      no_alp = i == 5;
      r5_error = i == 6;
      bad_version = i == 7;
      bad_mac = i == 8;
      run_child(restrictions, -1);
    }
  owned = bluetooth = original_running = no_alp = r5_error = false;
  bad_version = bad_mac = false;
  ioex = 0;
  wl = true;
  bad_clm = true;
  run_child(restrictions, -1);
  printf("WLAN resident transport: %u fresh / %u reused / %u total / %u cold-clock fault boundaries, "
         "two sessions, ownership, shared SD and quarantine tests passed\n",
         limits[0], limits[0] + 1, limits[1], limits[1] + 1);
  return 0;
}
