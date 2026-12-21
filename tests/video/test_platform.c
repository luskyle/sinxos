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

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

enum { EV_CONFIG = 1, EV_RELEASE_FB, EV_CLEAN };
static unsigned int events[32], event_count;
static unsigned int clean_calls;
static uintptr_t clean_start, clean_end;
static size_t cache_line = 64;
static bool submitted, response_read;
static uint8_t fixture[65536], active[65536];
static size_t fixture_size, active_size;

char _sbss[1];
char _ebss[1];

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
      assert(buffer[0] == 120 && buffer[5] == 5 && buffer[6] == 3 &&
             buffer[10] == 5 && buffer[11] == 3 && buffer[15] == 32 &&
             buffer[19] == 1 && buffer[23] == 2 && buffer[27] == 4096);
      event(EV_CONFIG);
      buffer[1] = OK;
      buffer[4] = buffer[9] = OK | 8;
      buffer[14] = buffer[18] = buffer[22] = OK | 4;
      buffer[26] = OK | 8;
      buffer[27] = FB_BUS;
      buffer[28] = FB_BYTES;
      return;
    }
  if (buffer[2] == 0x40008)
    {
      assert(buffer[0] == 48 && buffer[2] == 0x40008 &&
             buffer[6] == 0x40009);
      buffer[1] = OK;
      buffer[4] = OK | 4;
      buffer[5] = 28;
      buffer[8] = OK | 8;
      buffer[9] = buffer[10] = 0;
      return;
    }
  assert(buffer[2] == 0x48001 && buffer[0] == 24 &&
         buffer[3] == 0 && buffer[4] == 0);
  event(EV_RELEASE_FB);
  buffer[1] = OK;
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
  assert(busconfig.platform.acquire_display(busconfig.platform.context,
                                             &framebuffer) == 0);
  assert(contender_config.platform.acquire_display(
    contender_config.platform.context, &framebuffer) == -EBUSY);
  assert(contender_config.platform.release_display(
    contender_config.platform.context) == 0);
  assert(contender_config.platform.acquire_display(
    contender_config.platform.context, &framebuffer) == -EBUSY);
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
                                             &framebuffer) == 0);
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

int main(int argc, char **argv)
{
  assert(argc == 2);
  load_fixture(argv[1]);
  open_fixture();
  resources_valid();
  heap_limit_matches();
  resources_rejections();
  open_fixture();
  platform_mapping();
  open_fixture();
  composed_bus();
  puts("Framebuffer fixed-reservation platform passed: DTB path, identity mapping, cache clean and bus composition.");
  return 0;
}
