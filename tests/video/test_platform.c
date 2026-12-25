/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "sinxos/arch/irq.h"
#include <libfdt.h>
#include "sinxos/libs/mutex.h"
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform.h"
#include "bsp/arm64/raspi4b/src/raspi4b_framebuffer_selftest.h"
#include "bsp/arm64/raspi4b/src/raspi4b_framebuffer_session.h"
#include "kernel/arch/arm64/qemu/qemu_raspi4b_memory.h"

#define MBOX 0xfe00b880u
#define DMABUS 0xc0100000u
#define EMPTY (1u << 30)
#define OK (1u << 31)
#define MAILBOX_BUFFER 0x00100000u
#define HEAP_START 0x00800000u
#define RAM_START 0u
#define RAM_END 0x30000000u
#define FB_PHYSICAL 0x01000000u
#define FB_BUS 0xc1000000u
#define FB_BYTES 96u
#define REGION_BYTES 0x00400000u
#define EARLY_FB_BYTES (RASPI4B_FRAMEBUFFER_EARLY_WIDTH * \
                        RASPI4B_FRAMEBUFFER_EARLY_HEIGHT * 4u)
#define EARLY_FB_PITCH (RASPI4B_FRAMEBUFFER_EARLY_WIDTH * 4u)
#define EARLY_HEAP_END 0x02000000u

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

enum { EV_CONFIG = 1, EV_RELEASE_FB, EV_CLEAN };
static unsigned int events[32], event_count;
static unsigned int clean_calls;
static uintptr_t clean_start, clean_end;
static size_t cache_line = 64;
static bool submitted, response_read;
static uint32_t configured_bus = FB_PHYSICAL;
static uint32_t configured_size, configured_pitch;
static unsigned int configure_calls, release_calls;
static bool configure_fail, release_fail;
static uint8_t fixture[65536], active[65536];
static size_t fixture_size, active_size;

char _sbss[1];
char _ebss[1];
uint8_t g_idle_topstack[1];

const char *fdt_get(void)
{
  return NULL;
}

uint32_t fdt_get_size(void)
{
  return 0;
}

static void event(unsigned int code)
{
  assert(event_count < 32);
  events[event_count++] = code;
}

int nxmutex_lock(mutex_t *mutex)
{
  (void)mutex;
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  (void)mutex;
  return 0;
}

size_t up_get_dcache_linesize(void)
{
  return cache_line;
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  assert(start == bcm2835_mailbox_buffer_address() &&
         end - start == BCM2835_MAILBOX_BUFFER_SIZE && !submitted);
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  assert(start == bcm2835_mailbox_buffer_address() &&
         end - start == BCM2835_MAILBOX_BUFFER_SIZE && response_read);
}

void up_clean_dcache(uintptr_t start, uintptr_t end)
{
  assert(start < end);
  clean_calls++;
  clean_start = start;
  clean_end = end;
  event(EV_CLEAN);
}

void up_udelay(unsigned int us)
{
  assert(us == 10);
}

bool up_interrupt_context(void)
{
  return false;
}

irqstate_t up_irq_save(void)
{
  return 42;
}

void up_irq_restore(irqstate_t flags)
{
  assert(flags == 42);
}

uint32_t getreg32(unsigned long address)
{
  if (address == MBOX + 0x18)
    {
      return submitted ? 0 : EMPTY;
    }
  if (address == MBOX + 0x38)
    {
      return 0;
    }
  assert(address == MBOX && submitted);
  submitted = false;
  response_read = true;
  return DMABUS + 8;
}

void putreg32(uint32_t value, unsigned long address)
{
  uint32_t *buffer = (uint32_t *)bcm2835_mailbox_buffer_address();

  assert(address == MBOX + 0x20 && value == DMABUS + 8 && !submitted);
  submitted = true;
  response_read = false;
  if (buffer[2] == 0x48003)
    {
      assert(buffer[0] == 120 && buffer[15] == 32 && buffer[19] == 1 &&
             buffer[23] == 2 && buffer[27] == 4096);
      assert((buffer[5] == 5 && buffer[6] == 3 && buffer[10] == 5 &&
              buffer[11] == 3) ||
             (buffer[5] == RASPI4B_FRAMEBUFFER_EARLY_WIDTH &&
              buffer[6] == RASPI4B_FRAMEBUFFER_EARLY_HEIGHT &&
              buffer[10] == RASPI4B_FRAMEBUFFER_EARLY_WIDTH &&
              buffer[11] == RASPI4B_FRAMEBUFFER_EARLY_HEIGHT));
      event(EV_CONFIG);
      configure_calls++;
      if (configure_fail)
        {
          buffer[1] = 0;
          return;
        }
      configured_size = buffer[5] == 5 ? FB_BYTES : EARLY_FB_BYTES;
      configured_pitch = buffer[5] == 5 ? 28 : EARLY_FB_PITCH;
      buffer[1] = OK;
      buffer[4] = buffer[9] = OK | 8;
      buffer[14] = buffer[18] = buffer[22] = OK | 4;
      buffer[26] = OK | 8;
      buffer[27] = configured_bus;
      buffer[28] = configured_size;
      return;
    }
  if (buffer[2] == 0x40008)
    {
      assert(buffer[0] == 48 && buffer[2] == 0x40008 &&
             buffer[6] == 0x40009);
      buffer[1] = OK;
      buffer[4] = OK | 4;
      buffer[5] = configured_pitch;
      buffer[8] = OK | 8;
      buffer[9] = buffer[10] = 0;
      return;
    }
  assert(buffer[2] == 0x48001 && buffer[0] == 24 &&
         buffer[3] == 0 && buffer[4] == 0);
  event(EV_RELEASE_FB);
  release_calls++;
  buffer[1] = release_fail ? 0 : OK;
  buffer[4] = OK;
}

static void load_fixture(const char *path)
{
  FILE *stream = fopen(path, "rb");
  assert(stream != NULL);
  fixture_size = fread(fixture, 1, sizeof(fixture), stream);
  assert(fclose(stream) == 0 && fixture_size != 0);
  assert(fdt_check_header(fixture) == 0);
}

static void open_fixture(void)
{
  memcpy(active, fixture, fixture_size);
  assert(fdt_open_into(active, active, sizeof(active)) == 0);
  active_size = fdt_totalsize(active);
  submitted = false;
  response_read = false;
  cache_line = 64;
  configured_bus = FB_PHYSICAL;
  configured_size = configured_pitch = 0;
  configure_calls = release_calls = 0;
  configure_fail = false;
  release_fail = false;
  clean_calls = 0;
  clean_start = clean_end = 0;
  event_count = 0;
}

static struct raspi4b_framebuffer_platform_config_s platform_config(void)
{
  return (struct raspi4b_framebuffer_platform_config_s)
  {
    .fdt = active,
    .fdt_size = active_size,
    .mailbox_buffer = MAILBOX_BUFFER,
    .heap_start = HEAP_START,
    .ram_start = RAM_START,
    .ram_end = RAM_END
  };
}

static struct bcm2835_framebuffer_config_s framebuffer_config(void)
{
  return (struct bcm2835_framebuffer_config_s)
  {
    .physical_width = 5,
    .physical_height = 3,
    .virtual_width = 5,
    .virtual_height = 3,
    .pixel_order = BCM2835_FRAMEBUFFER_RGB,
    .alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
    .alignment = 4096,
    .maximum_bytes = REGION_BYTES
  };
}

static struct bcm2835_framebuffer_info_s framebuffer_info(void)
{
  return (struct bcm2835_framebuffer_info_s)
  {
    .bus_address = FB_BUS,
    .size_bytes = FB_BYTES,
    .alignment = 4096,
    .virtual_width = 5,
    .virtual_height = 3,
    .depth = 32
  };
}

static void resources_valid(void)
{
  struct raspi4b_framebuffer_platform_config_s config = platform_config();
  struct raspi4b_framebuffer_platform_resources_s resources;
  memset(&resources, 0xaa, sizeof(resources));
  assert(raspi4b_framebuffer_resources(&config, &resources) == 0);
  assert(resources.mailbox_base == MBOX);
  assert(resources.mailbox_bus_address == 0xc0000000u + MAILBOX_BUFFER);
  assert(resources.heap_start == HEAP_START &&
         resources.ram_start == RAM_START && resources.ram_end == RAM_END);
  assert(resources.reservation_count == 1);
  assert(resources.reservations[0].physical == FB_PHYSICAL &&
         resources.reservations[0].size == REGION_BYTES);
}

static void heap_limit_matches(void)
{
  uintptr_t end = 0;
  bool unverified = true;
  bool dynamic_reserved = false;

  assert(raspi4b_heap_limit(active, active_size, 0x00400000, HEAP_START,
                            RAM_END, false, &end, &unverified,
                            &dynamic_reserved) == 0);
  assert(end == FB_PHYSICAL && !unverified && dynamic_reserved);
}

static int resources_result(void)
{
  struct raspi4b_framebuffer_platform_config_s config = platform_config();
  struct raspi4b_framebuffer_platform_resources_s resources;
  memset(&resources, 0xaa, sizeof(resources));
  return raspi4b_framebuffer_resources(&config, &resources);
}

static void resources_rejections(void)
{
  static const uint8_t malformed[4] = { 1, 2, 3, 4 };
  static const uint8_t malformed_dynamic[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  int node;

  open_fixture();
  node = fdt_path_offset(active, "/soc/fb");
  assert(node >= 0);
  assert(fdt_setprop_string(active, node, "status", "disabled") == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/soc/fb");
  assert(fdt_setprop_string(active, node, "compatible",
                           "example,other-fb") == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/soc/fb");
  assert(fdt_setprop_u32(active, node, "firmware", 0x99) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/soc/fb");
  assert(fdt_setprop_u32(active, node, "firmware", 0x10) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/soc/firmware");
  assert(fdt_setprop_u32(active, node, "mboxes", 0x99) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/soc/firmware");
  assert(fdt_setprop_string(active, node, "status", "disabled") == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/soc/fb");
  assert(fdt_setprop_u32(active, node, "reg", 0) == 0);
  assert(resources_result() == -ENOTSUP);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  assert(fdt_setprop_string(active, node, "compatible",
                           "shared-dma-pool") == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  assert(fdt_setprop(active, node, "reusable", NULL, 0) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  assert(fdt_setprop(active, node, "no-map", NULL, 0) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  assert(fdt_setprop(active, node, "reusable", malformed,
                     sizeof(malformed)) == 0);
  assert(resources_result() == -EINVAL);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  assert(fdt_delprop(active, node, "reg") == 0);
  assert(fdt_setprop_u32(active, node, "size", REGION_BYTES) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  assert(fdt_delprop(active, node, "reg") == 0);
  assert(fdt_setprop(active, node, "size", malformed_dynamic,
                     sizeof(malformed_dynamic)) == 0);
  assert(resources_result() == -EINVAL);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  uint32_t at_heap[3] = { cpu_to_fdt32(0), cpu_to_fdt32(HEAP_START),
                          cpu_to_fdt32(REGION_BYTES) };
  assert(fdt_setprop(active, node, "reg", at_heap, sizeof(at_heap)) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  uint32_t beyond_ram[3] = { cpu_to_fdt32(0), cpu_to_fdt32(0x2ff00000),
                             cpu_to_fdt32(REGION_BYTES) };
  assert(fdt_setprop(active, node, "reg", beyond_ram,
                     sizeof(beyond_ram)) == 0);
  assert(resources_result() == -ENODEV);

  open_fixture();
  node = fdt_path_offset(active, "/soc");
  uint32_t bad_dma[8] = { cpu_to_fdt32(0xc0000001), cpu_to_fdt32(0),
                          cpu_to_fdt32(0), cpu_to_fdt32(0x40000000),
                          cpu_to_fdt32(0x7c000000), cpu_to_fdt32(0),
                          cpu_to_fdt32(0xfc000000), cpu_to_fdt32(0x03800000) };
  assert(fdt_setprop(active, node, "dma-ranges", bad_dma,
                     sizeof(bad_dma)) == 0);
  assert(resources_result() == -ENOTSUP);

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory");
  assert(node >= 0);
  for (unsigned int i = 0; i < RASPI4B_FRAMEBUFFER_MAX_RESERVATIONS; i++)
    {
      char name[32];
      snprintf(name, sizeof(name), "extra@%x", 0x11000000u + i * 0x1000u);
      int extra = fdt_add_subnode(active, node, name);
      assert(extra >= 0);
      uint32_t reg[3] = { cpu_to_fdt32(0),
                          cpu_to_fdt32(0x11000000u + i * 0x1000u),
                          cpu_to_fdt32(0x1000) };
      assert(fdt_setprop_string(active, extra, "compatible",
                                "framebuffer") == 0);
      assert(fdt_setprop(active, extra, "reg", reg, sizeof(reg)) == 0);
    }
  assert(resources_result() == -E2BIG);

  struct raspi4b_framebuffer_platform_config_s config = platform_config();
  struct raspi4b_framebuffer_platform_resources_s resources;
  struct raspi4b_framebuffer_platform_resources_s sentinel;
  memset(&sentinel, 0x5a, sizeof(sentinel));
  resources = sentinel;
  assert(raspi4b_framebuffer_resources(NULL, &resources) == -EINVAL);
  assert(raspi4b_framebuffer_resources(&config, NULL) == -EINVAL);
  assert(!memcmp(&resources, &sentinel, sizeof(resources)));
  assert(raspi4b_framebuffer_resources(
    &config, (struct raspi4b_framebuffer_platform_resources_s *)&config) ==
    -EINVAL);
  config.heap_start = config.ram_start;
  assert(raspi4b_framebuffer_resources(&config, &resources) == -EINVAL);
}

static void platform_mapping(void)
{
  struct raspi4b_framebuffer_platform_config_s config = platform_config();
  struct raspi4b_framebuffer_provider_s platform, contender;
  struct bcm2835_framebuffer_config_s framebuffer = framebuffer_config();
  struct raspi4b_framebuffer_bus_config_s busconfig, contender_config;
  struct bcm2835_framebuffer_info_s info = framebuffer_info();
  struct bcm2835_framebuffer_flush_s flush = {0};
  uint8_t *memory = (uint8_t *)1;
  unsigned int calls;

  memset(&platform, 0, sizeof(platform));
  memset(&contender, 0, sizeof(contender));
  assert(raspi4b_framebuffer_provider_initialize(&platform, &config) == 0);
  assert(raspi4b_framebuffer_provider_initialize(&platform, &config) == -EBUSY);
  assert(raspi4b_framebuffer_provider_initialize(&contender, &config) == 0);
  assert(raspi4b_framebuffer_provider_prepare_bus(&platform, &framebuffer,
                                                   &busconfig) == 0);
  assert(raspi4b_framebuffer_provider_prepare_bus(&contender, &framebuffer,
                                                   &contender_config) == 0);
  assert(busconfig.mailbox_base == MBOX &&
         busconfig.mailbox_bus_address == 0xc0000000u + MAILBOX_BUFFER);
  assert(busconfig.platform.acquire_display && busconfig.platform.map &&
         busconfig.platform.unmap && busconfig.platform.release_display);
  assert(raspi4b_framebuffer_provider_prepare_bus(&platform, &framebuffer,
                                                   &busconfig) == 0);
  assert(raspi4b_framebuffer_provider_prepare_bus(&platform, NULL,
                                                   &busconfig) == -EINVAL);
  assert(raspi4b_framebuffer_provider_prepare_bus(&platform, &framebuffer,
                                                   NULL) == -EINVAL);

  assert(busconfig.platform.map(busconfig.platform.context, &info,
                                &memory, &flush) == -EINVAL);
  struct raspi4b_framebuffer_bus_s rejected_bus;
  struct raspi4b_framebuffer_bus_config_s adopt_config = busconfig;
  adopt_config.adopt_existing = true;
  struct bcm2835_framebuffer_info_s adopt_info = info;
  adopt_info.pitch_bytes = 28;
  adopt_info.physical_width = 5;
  adopt_info.physical_height = 3;
  adopt_info.depth = 32;
  adopt_info.pixel_order = BCM2835_FRAMEBUFFER_RGB;
  adopt_info.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  memset(&rejected_bus, 0, sizeof(rejected_bus));
  assert(raspi4b_framebuffer_adopt(&rejected_bus, &adopt_config,
                                   &adopt_info) ==
         -EOPNOTSUPP);
  assert(!rejected_bus.identity && !platform.owned);
  assert(busconfig.platform.acquire_display(busconfig.platform.context,
                                             &framebuffer, false) == 0);
  assert(contender_config.platform.acquire_display(
    contender_config.platform.context, &framebuffer, false) == -EBUSY);
  assert(contender_config.platform.release_display(
    contender_config.platform.context) == 0);
  assert(contender_config.platform.acquire_display(
    contender_config.platform.context, &framebuffer, false) == -EBUSY);
  assert(raspi4b_framebuffer_provider_uninitialize(&platform) == -EBUSY);

  struct bcm2835_framebuffer_info_s bad = info;
  bad.bus_address = 0xb0000000u;
  assert(busconfig.platform.map(busconfig.platform.context, &bad,
                                &memory, &flush) == -EINVAL);
  bad = info;
  bad.size_bytes = 0;
  assert(busconfig.platform.map(busconfig.platform.context, &bad,
                                &memory, &flush) == -EINVAL);
  bad = info;
  bad.alignment = 0;
  assert(busconfig.platform.map(busconfig.platform.context, &bad,
                                &memory, &flush) == -EINVAL);
  bad = info;
  bad.bus_address++;
  assert(busconfig.platform.map(busconfig.platform.context, &bad,
                                &memory, &flush) == -EINVAL);
  bad = info;
  bad.bus_address = 0xc9000000u;
  assert(busconfig.platform.map(busconfig.platform.context, &bad,
                                &memory, &flush) == -ENODEV);
  bad = info;
  bad.bus_address = 0xef000000u;
  bad.size_bytes = 0x02000000u;
  assert(busconfig.platform.map(busconfig.platform.context, &bad,
                                &memory, &flush) == -ERANGE);
  bad = info;
  bad.bus_address = FB_BUS + 0x1000u;
  bad.size_bytes = REGION_BYTES;
  assert(busconfig.platform.map(busconfig.platform.context, &bad,
                                &memory, &flush) == -ENODEV);

  cache_line = 0;
  assert(busconfig.platform.map(busconfig.platform.context, &info,
                                &memory, &flush) == -ENOTSUP);
  cache_line = 48;
  assert(busconfig.platform.map(busconfig.platform.context, &info,
                                &memory, &flush) == -ENOTSUP);
  cache_line = 64;
  memory = (uint8_t *)1;
  assert(busconfig.platform.map(busconfig.platform.context, &info,
                                &memory, &flush) == 0);
  assert(memory == (uint8_t *)(uintptr_t)FB_PHYSICAL);
  assert(memory != (uint8_t *)(uintptr_t)FB_BUS);
  assert(flush.flush != NULL && flush.context == &platform);
  assert(busconfig.platform.map(busconfig.platform.context, &info,
                                &memory, &flush) == -EINVAL);

  calls = clean_calls;
  flush.flush(flush.context, FB_PHYSICAL + 72, 4);
  assert(clean_calls == calls + 1 && clean_start == FB_PHYSICAL + 72 &&
         clean_end == FB_PHYSICAL + 76);
  flush.flush(flush.context, FB_PHYSICAL + FB_BYTES, 1);
  flush.flush(flush.context, FB_PHYSICAL, 0);
  flush.flush(flush.context, FB_PHYSICAL - 1, 1);
  assert(clean_calls == calls + 1);

  assert(busconfig.platform.release_display(busconfig.platform.context) ==
         -EBUSY);
  assert(busconfig.platform.unmap(busconfig.platform.context, &info,
                                  memory + 1) == -EINVAL);
  assert(busconfig.platform.unmap(busconfig.platform.context, &info,
                                  memory) == 0);
  assert(busconfig.platform.unmap(busconfig.platform.context, &info,
                                  memory) == -EINVAL);
  assert(busconfig.platform.release_display(busconfig.platform.context) == 0);
  assert(busconfig.platform.acquire_display(busconfig.platform.context,
                                             &framebuffer, false) == 0);
  assert(busconfig.platform.map(busconfig.platform.context, &info,
                                &memory, &flush) == 0);
  assert(busconfig.platform.unmap(busconfig.platform.context, &info,
                                  memory) == 0);
  assert(busconfig.platform.release_display(busconfig.platform.context) == 0);
  assert(raspi4b_framebuffer_provider_uninitialize(&contender) == 0);
  assert(raspi4b_framebuffer_provider_uninitialize(&platform) == 0);
  assert(raspi4b_framebuffer_provider_uninitialize(&platform) == -ENODEV);
}

static void composed_bus(void)
{
  struct raspi4b_framebuffer_platform_config_s config = platform_config();
  struct raspi4b_framebuffer_provider_s platform;
  struct raspi4b_framebuffer_bus_config_s busconfig;
  struct raspi4b_framebuffer_bus_s bus;
  struct bcm2835_framebuffer_config_s framebuffer = framebuffer_config();
  framebuffer.maximum_bytes = FB_BYTES;
  memset(&platform, 0, sizeof(platform));
  memset(&bus, 0, sizeof(bus));
  void *physical = mmap((void *)(uintptr_t)FB_PHYSICAL, REGION_BYTES,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
  assert(physical == (void *)(uintptr_t)FB_PHYSICAL);

  assert(raspi4b_framebuffer_provider_initialize(&platform, &config) == 0);
  assert(raspi4b_framebuffer_provider_prepare_bus(&platform, &framebuffer,
                                                   &busconfig) == 0);
  assert(raspi4b_framebuffer_open(&bus, &busconfig) == 0);
  struct bcm2835_framebuffer_surface_s *surface = NULL;
  assert(raspi4b_framebuffer_get_surface(&bus, &surface) == 0);
  assert(surface->memory == (uint8_t *)(uintptr_t)FB_PHYSICAL);
  assert(bcm2835_framebuffer_surface_fill(surface, 0, 0, 5, 3,
                                          0x12345678u) == 0);
  assert(clean_calls == 1 && clean_start == FB_PHYSICAL &&
         clean_end == FB_PHYSICAL + 76);
  uint32_t *pixels = (uint32_t *)physical;
  for (unsigned int row = 0; row < 3; row++)
    {
      for (unsigned int column = 0; column < 5; column++)
        {
          assert(pixels[(row * 28u + column * 4u) / 4u] == 0x12345678u);
        }
    }
  unsigned int cleans = clean_calls;
  assert(raspi4b_framebuffer_close(&bus) == 0);
  assert(clean_calls == cleans + 1 && clean_start == FB_PHYSICAL &&
         clean_end == FB_PHYSICAL + FB_BYTES);
  assert(events[event_count - 2] == EV_CLEAN &&
         events[event_count - 1] == EV_RELEASE_FB);
  assert(!platform.owned && !platform.mapped);
  assert(raspi4b_framebuffer_provider_uninitialize(&platform) == 0);
  assert(munmap(physical, REGION_BYTES) == 0);
}

static struct bcm2835_framebuffer_config_s early_framebuffer_config(void)
{
  return (struct bcm2835_framebuffer_config_s)
  {
    .physical_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
    .physical_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
    .virtual_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
    .virtual_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
    .pixel_order = BCM2835_FRAMEBUFFER_RGB,
    .alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
    .alignment = 4096,
    .maximum_bytes = EARLY_FB_BYTES
  };
}

static int early_reserve_result(uintptr_t *capped)
{
  return raspi4b_framebuffer_early_reserve(
    active, active_size, MAILBOX_BUFFER, HEAP_START, EARLY_HEAP_END,
    RAM_START, RAM_END, capped);
}

static void early_failures(void)
{
  uintptr_t capped = 0x5a5a5a5a;
  struct raspi4b_framebuffer_early_diagnostic_s diagnostic;
  int node;

  assert(raspi4b_framebuffer_early_reserve(NULL, active_size, MAILBOX_BUFFER,
                                            HEAP_START,
                                            EARLY_HEAP_END, RAM_START, RAM_END,
                                            &capped) == -EINVAL);
  assert(raspi4b_framebuffer_early_reserve(active, active_size, MAILBOX_BUFFER,
                                            HEAP_START,
                                            EARLY_HEAP_END, RAM_START, RAM_END,
                                            NULL) == -EINVAL);

  open_fixture();
  uint32_t below = RASPI4B_FRAMEBUFFER_DMA_BASE + HEAP_START - 0x1000u;
  configured_bus = below;
  assert(early_reserve_result(&capped) == -ERANGE);
  assert(configure_calls == 1 && release_calls == 1);
  assert(capped == 0x5a5a5a5a);
  assert(raspi4b_framebuffer_early_claim() == -ENODEV);

  open_fixture();
  configured_bus = RASPI4B_FRAMEBUFFER_DMA_BASE + HEAP_START;
  assert(early_reserve_result(&capped) == -ERANGE);
  assert(configure_calls == 1 && release_calls == 1);

  open_fixture();
  configured_bus = RASPI4B_FRAMEBUFFER_DMA_BASE + EARLY_HEAP_END;
  assert(early_reserve_result(&capped) == -ERANGE);
  assert(configure_calls == 1 && release_calls == 1);

  open_fixture();
  assert(raspi4b_framebuffer_early_reserve(
    active, active_size, MAILBOX_BUFFER, HEAP_START, FB_PHYSICAL + 0x1000u,
    RAM_START, RAM_END, &capped) == -ERANGE);
  assert(configure_calls == 1 && release_calls == 1);

  open_fixture();
  configure_fail = true;
  assert(early_reserve_result(&capped) == -EIO);
  assert(configure_calls == 1 && release_calls == 1);
  raspi4b_framebuffer_early_diagnostic_get(&diagnostic);
  assert(diagnostic.framebuffer.configure_error == -EIO);
  assert(diagnostic.framebuffer.configure_response_received);
  assert(diagnostic.framebuffer.configure.response_received);
  assert(diagnostic.framebuffer.configure.response_status == 0);
  assert(diagnostic.framebuffer.configure.tag_count == 6);
  assert(diagnostic.framebuffer.configure.tags[0].tag == 0x48003);
  assert(diagnostic.release.response_received);
  assert(diagnostic.release.response_status == OK);
  assert(diagnostic.release.tags[0].response_status == OK);
  assert(diagnostic.release.tags[0].response_bytes == 0);
  assert(diagnostic.stage_error == -EIO && diagnostic.cleanup_error == 0);

  open_fixture();
  configure_fail = true;
  release_fail = true;
  assert(early_reserve_result(&capped) == -EUCLEAN);
  assert(configure_calls == 1 && release_calls == 1);
  raspi4b_framebuffer_early_diagnostic_get(&diagnostic);
  assert(diagnostic.stage_error == -EIO &&
         diagnostic.cleanup_error == -EIO);

  open_fixture();
  node = fdt_path_offset(active, "/soc/fb");
  assert(fdt_setprop_string(active, node, "status", "disabled") == 0);
  assert(early_reserve_result(&capped) == -ENODEV);
  assert(configure_calls == 0 && release_calls == 0);
}

static void early_probe(void)
{
  struct raspi4b_framebuffer_early_probe_s result;
  int node;

  memset(&result, 0xaa, sizeof(result));
  assert(raspi4b_framebuffer_early_probe(NULL, active_size, MAILBOX_BUFFER,
                                         HEAP_START, EARLY_HEAP_END,
                                         RAM_START, RAM_END, &result) ==
         -EINVAL);

  open_fixture();
  configured_bus = FB_BUS;
  assert(raspi4b_framebuffer_early_probe(active, active_size,
                                         MAILBOX_BUFFER, HEAP_START,
                                         EARLY_HEAP_END, RAM_START, RAM_END,
                                         &result) == 0);
  assert(configure_calls == 1 && release_calls == 1);
  assert(result.physical == FB_PHYSICAL &&
         result.info.bus_address == FB_BUS &&
         result.info.size_bytes == EARLY_FB_BYTES &&
         result.heap_start == HEAP_START &&
         result.heap_end == EARLY_HEAP_END &&
         result.ram_start == RAM_START && result.ram_end == RAM_END &&
         result.within_heap && result.within_ram && result.aligned);
  assert(configure_fail == 0);

  open_fixture();
  configured_bus = RASPI4B_FRAMEBUFFER_DMA_BASE + EARLY_HEAP_END;
  assert(raspi4b_framebuffer_early_probe(active, active_size,
                                         MAILBOX_BUFFER, HEAP_START,
                                         EARLY_HEAP_END, RAM_START, RAM_END,
                                         &result) == 0);
  assert(configure_calls == 1 && release_calls == 1 &&
         result.physical == EARLY_HEAP_END &&
         !result.within_heap && result.within_ram && result.aligned);

  open_fixture();
  configured_bus = RASPI4B_FRAMEBUFFER_DMA_BASE + RAM_END;
  assert(raspi4b_framebuffer_early_probe(active, active_size,
                                         MAILBOX_BUFFER, HEAP_START,
                                         EARLY_HEAP_END, RAM_START, RAM_END,
                                         &result) == 0);
  assert(configure_calls == 1 && release_calls == 1 &&
         result.physical == RAM_END && !result.within_heap &&
         !result.within_ram);

  open_fixture();
  configure_fail = true;
  assert(raspi4b_framebuffer_early_probe(active, active_size,
                                         MAILBOX_BUFFER, HEAP_START,
                                         EARLY_HEAP_END, RAM_START, RAM_END,
                                         &result) == -EIO);
  assert(configure_calls == 1 && release_calls == 1);

  open_fixture();
  configure_fail = true;
  release_fail = true;
  assert(raspi4b_framebuffer_early_probe(active, active_size,
                                         MAILBOX_BUFFER, HEAP_START,
                                         EARLY_HEAP_END, RAM_START, RAM_END,
                                         &result) == -EUCLEAN);
  assert(configure_calls == 1 && release_calls == 1);

  open_fixture();
  node = fdt_path_offset(active, "/soc/fb");
  assert(fdt_setprop_string(active, node, "status", "disabled") == 0);
  assert(raspi4b_framebuffer_early_probe(active, active_size,
                                         MAILBOX_BUFFER, HEAP_START,
                                         EARLY_HEAP_END, RAM_START, RAM_END,
                                         &result) == -ENODEV);
  assert(configure_calls == 0 && release_calls == 0);
}

static void early_adopt(void)
{
  struct raspi4b_framebuffer_early_record_s record, copy;
  struct raspi4b_framebuffer_provider_s provider;
  struct raspi4b_framebuffer_bus_s bus;
  struct raspi4b_framebuffer_bus_config_s busconfig;
  struct bcm2835_framebuffer_config_s framebuffer =
    early_framebuffer_config();
  struct bcm2835_framebuffer_info_s info;
  uintptr_t capped = 0;
  int node;

  open_fixture();
  node = fdt_path_offset(active, "/reserved-memory/framebuffer@1000000");
  assert(fdt_setprop_string(active, node, "compatible",
                           "shared-dma-pool") == 0);
  assert(early_reserve_result(&capped) == 0);
  assert(capped == FB_PHYSICAL);
  assert(configure_calls == 1 && release_calls == 0);
  assert(events[event_count - 1] == EV_CONFIG);
  assert(raspi4b_framebuffer_early_get(&record) == 0);
  assert(record.mailbox_base == MBOX &&
         record.mailbox_bus_address == DMABUS);
  assert(record.heap_start == HEAP_START &&
         record.heap_limit_before_cut == EARLY_HEAP_END &&
         record.physical == FB_PHYSICAL);
  assert(record.info.bus_address == FB_BUS &&
         record.info.size_bytes == EARLY_FB_BYTES &&
         record.info.pitch_bytes == EARLY_FB_PITCH);
  assert(raspi4b_framebuffer_early_claim() == 0);
  assert(raspi4b_framebuffer_early_claim() == -EBUSY);
  assert(raspi4b_framebuffer_early_get(&copy) == -EBUSY);
  assert(early_reserve_result(&capped) == -EBUSY);

  memset(&provider, 0, sizeof(provider));
  memset(&bus, 0, sizeof(bus));
  struct raspi4b_framebuffer_provider_s invalid_provider;
  struct raspi4b_framebuffer_early_record_s invalid_record = record;
  invalid_record.physical++;
  memset(&invalid_provider, 0, sizeof(invalid_provider));
  assert(raspi4b_framebuffer_provider_initialize_early(&invalid_provider,
                                                        &invalid_record) ==
         -EINVAL);
  assert(raspi4b_framebuffer_provider_initialize_early(&provider,
                                                        &record) == 0);
  assert(provider.allocated_ready && provider.resources.reservation_count == 1 &&
         provider.resources.reservations[0].physical == FB_PHYSICAL &&
         provider.resources.reservations[0].size == EARLY_FB_BYTES);
  assert(raspi4b_framebuffer_provider_uninitialize(&provider) == -EBUSY);
  assert(raspi4b_framebuffer_provider_prepare_bus(&provider, &framebuffer,
                                                   &busconfig) ==
         -EOPNOTSUPP);
  struct bcm2835_framebuffer_config_s wrong = framebuffer;
  wrong.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  assert(raspi4b_framebuffer_provider_prepare_existing_bus(
    &provider, &wrong, &busconfig, &info) == -EINVAL);
  assert(raspi4b_framebuffer_provider_prepare_existing_bus(
    &provider, &framebuffer, &busconfig, &info) == 0);
  assert(busconfig.adopt_existing && info.bus_address == FB_BUS &&
         info.size_bytes == EARLY_FB_BYTES);
  assert(raspi4b_framebuffer_open(&bus, &busconfig) == -EINVAL);
  busconfig.adopt_existing = false;
  assert(raspi4b_framebuffer_open(&bus, &busconfig) == -EOPNOTSUPP);
  assert(!provider.owned && !provider.allocated_claimed);
  busconfig.adopt_existing = true;
  assert(configure_calls == 1 && release_calls == 0);

  void *physical = mmap((void *)(uintptr_t)FB_PHYSICAL, REGION_BYTES,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
  assert(physical == (void *)(uintptr_t)FB_PHYSICAL);
  event_count = 0;
  clean_calls = 0;
  struct bcm2835_framebuffer_info_s bad_adopt = info;
  bad_adopt.pitch_bytes = 0;
  assert(raspi4b_framebuffer_adopt(&bus, &busconfig, &bad_adopt) == -EINVAL);
  assert(!bus.identity && !provider.owned && configure_calls == 1 &&
         release_calls == 0);
  assert(raspi4b_framebuffer_adopt(&bus, &busconfig, &info) == 0);
  assert(configure_calls == 1 && release_calls == 0 && event_count == 0);
  struct bcm2835_framebuffer_surface_s *surface = NULL;
  assert(raspi4b_framebuffer_get_surface(&bus, &surface) == 0);
  assert(surface->memory == (uint8_t *)(uintptr_t)FB_PHYSICAL);
  assert(bcm2835_framebuffer_surface_write_pixel(
    surface, RASPI4B_FRAMEBUFFER_EARLY_WIDTH - 1,
    RASPI4B_FRAMEBUFFER_EARLY_HEIGHT - 1, 0xabcdef01u) == 0);
  assert(bcm2835_framebuffer_surface_flush_rect(
    surface, RASPI4B_FRAMEBUFFER_EARLY_WIDTH - 1,
    RASPI4B_FRAMEBUFFER_EARLY_HEIGHT - 1, 1, 1) == 0);
  uintptr_t last_offset = (RASPI4B_FRAMEBUFFER_EARLY_HEIGHT - 1u) *
                          EARLY_FB_PITCH +
                          (RASPI4B_FRAMEBUFFER_EARLY_WIDTH - 1u) * 4u;
  assert(clean_calls == 1 && clean_start == FB_PHYSICAL + last_offset &&
         clean_end == clean_start + 4);

  assert(raspi4b_framebuffer_close(&bus) == 0);
  assert(clean_calls == 2 && clean_start == FB_PHYSICAL &&
         clean_end == FB_PHYSICAL + EARLY_FB_BYTES);
  assert(release_calls == 1 && configure_calls == 1);
  assert(events[event_count - 2] == EV_CLEAN &&
         events[event_count - 1] == EV_RELEASE_FB);
  assert(raspi4b_framebuffer_provider_uninitialize(&provider) == 0);
  assert(munmap(physical, REGION_BYTES) == 0);
}

static void open_without_fixed_reservation(void)
{
  open_fixture();
  int node = fdt_path_offset(active,
                             "/reserved-memory/framebuffer@1000000");
  assert(fdt_setprop_string(active, node, "compatible",
                           "shared-dma-pool") == 0);
}

static void session_mode(void)
{
  struct raspi4b_framebuffer_session_s session;
  struct bcm2835_framebuffer_surface_s *surface;
  struct bcm2835_framebuffer_info_s info;
  uintptr_t capped = 0;

  open_without_fixed_reservation();
  assert(early_reserve_result(&capped) == 0 && capped == FB_PHYSICAL);
  void *physical = mmap((void *)(uintptr_t)FB_PHYSICAL, REGION_BYTES,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
  assert(physical == (void *)(uintptr_t)FB_PHYSICAL);
  memset(&session, 0, sizeof(session));
  assert(raspi4b_framebuffer_session_initialize(&session, NULL) == 0);
  assert(session.ready && configure_calls == 1 && release_calls == 0);
  assert(raspi4b_framebuffer_session_get_surface(&session, &surface) == 0);
  assert(raspi4b_framebuffer_session_get_info(&session, &info) == 0);
  assert(surface->memory == physical && info.size_bytes == EARLY_FB_BYTES);
  assert(bcm2835_framebuffer_surface_write_pixel(surface, 10, 10,
                                                 0x11223344u) == 0);
  assert(bcm2835_framebuffer_surface_flush_rect(surface, 10, 10, 1, 1) == 0);
  assert(clean_calls == 1 && release_calls == 0);
  assert(raspi4b_framebuffer_session_initialize(&session, NULL) == -EBUSY);
  assert(raspi4b_framebuffer_session_close(&session) == 0);
  assert(clean_calls == 2 && release_calls == 1 && configure_calls == 1);
  assert(!session.identity && !session.ready);
  assert(munmap(physical, REGION_BYTES) == 0);
}

static void selftest_mode(void)
{
  static const uint32_t bars[8] =
  {
    0xffffffffu, 0xff00ffffu, 0xffffff00u, 0xff00ff00u,
    0xffff00ffu, 0xff0000ffu, 0xffff0000u, 0xff000000u
  };
  struct raspi4b_framebuffer_selftest_s result;
  uintptr_t capped = 0;

  open_without_fixed_reservation();
  assert(early_reserve_result(&capped) == 0 && capped == FB_PHYSICAL);
  void *physical = mmap((void *)(uintptr_t)FB_PHYSICAL, REGION_BYTES,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
  assert(physical == (void *)(uintptr_t)FB_PHYSICAL);
  assert(raspi4b_framebuffer_selftest(&result) == 0);
  assert(result.bus_address == FB_BUS &&
         result.size_bytes == EARLY_FB_BYTES &&
         result.pitch_bytes == EARLY_FB_PITCH &&
         result.width == RASPI4B_FRAMEBUFFER_EARLY_WIDTH &&
         result.height == RASPI4B_FRAMEBUFFER_EARLY_HEIGHT &&
         result.sample_checksum != 0);
  assert(configure_calls == 1 && release_calls == 0 && clean_calls == 9);
  uint32_t *pixels = (uint32_t *)physical;
  unsigned int bar_width = result.width / 8u;
  for (unsigned int i = 0; i < 8; i++)
    {
      size_t offset = (result.height / 2u) * result.pitch_bytes +
                      (i * bar_width + bar_width / 2u) * 4u;
      assert(pixels[offset / 4u] == bars[i]);
    }
  assert(raspi4b_framebuffer_selftest_stop() == 0);
  assert(clean_calls == 10 && release_calls == 1 && configure_calls == 1);
  assert(munmap(physical, REGION_BYTES) == 0);
}

int main(int argc, char **argv)
{
  assert(argc == 2 || argc == 3);
  load_fixture(argv[1]);
  if (argc == 3)
    {
      if (strcmp(argv[2], "session") == 0)
        {
          session_mode();
        }
      else
        {
          assert(strcmp(argv[2], "selftest") == 0);
          selftest_mode();
        }
      return 0;
    }
  open_fixture();
  resources_valid();
  heap_limit_matches();
  resources_rejections();
  open_fixture();
  platform_mapping();
  open_fixture();
  composed_bus();
  open_fixture();
  early_failures();
  early_probe();
  early_adopt();
  puts("Framebuffer platform passed: fixed reservation, pre-heap cutoff, identity mapping, adopt-only bus and cache clean.");
  return 0;
}
