/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/video/bcm2835_framebuffer_surface.h"

struct flush_state_s
{
  unsigned int calls;
  uintptr_t start;
  size_t length;
};

static void flush(void *arg, uintptr_t start, size_t length)
{
  struct flush_state_s *state = arg;
  state->calls++;
  state->start = start;
  state->length = length;
}

static struct bcm2835_framebuffer_info_s geometry(void)
{
  return (struct bcm2835_framebuffer_info_s)
  {
    .bus_address = 0xc1000000u, .size_bytes = 96, .pitch_bytes = 28,
    .physical_width = 5, .physical_height = 3, .virtual_width = 5,
    .virtual_height = 3, .depth = 32,
    .pixel_order = BCM2835_FRAMEBUFFER_RGB,
    .alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
    .virtual_offset_x = 0, .virtual_offset_y = 0, .alignment = 4096
  };
}

int main(void)
{
  _Alignas(8) uint8_t memory[160];
  struct bcm2835_framebuffer_surface_s surface, untouched;
  struct bcm2835_framebuffer_info_s info = geometry();
  struct flush_state_s state = {0};
  struct bcm2835_framebuffer_flush_s io = {flush, &state};
  memset(memory, 0xaa, sizeof(memory));
  memset(&surface, 0xaa, sizeof(surface));
  untouched = surface;

  assert(bcm2835_framebuffer_surface_initialize(NULL, &info, memory,
                                                 sizeof(memory), &io) == -EINVAL);
  assert(bcm2835_framebuffer_surface_initialize(&surface, NULL, memory,
                                                 sizeof(memory), &io) == -EINVAL);
  assert(bcm2835_framebuffer_surface_initialize(&surface, &info, NULL,
                                                 sizeof(memory), &io) == -EINVAL);
  assert(bcm2835_framebuffer_surface_initialize(&surface, &info, memory,
                                                 sizeof(memory), NULL) == -EINVAL);
  assert(bcm2835_framebuffer_surface_initialize(&surface, (void *)&surface,
                                                 memory, sizeof(memory), &io) == -EINVAL);
  assert(bcm2835_framebuffer_surface_initialize(&surface, &info,
                                                 (void *)&surface, sizeof(surface), &io) == -EINVAL);
  assert(bcm2835_framebuffer_surface_initialize(&surface, &info, memory + 1,
                                                 sizeof(memory)-1, &io) == -EINVAL);
  assert(bcm2835_framebuffer_surface_initialize(&surface, &info,
                                                 (uint8_t *)(UINTPTR_MAX - 4), 8, &io) == -EINVAL);
  for (unsigned int i = 0; i < 17; i++)
    {
      info = geometry(); size_t mapping = sizeof(memory);
      struct bcm2835_framebuffer_flush_s badio = io;
      if (i == 0) info.virtual_width = 0;
      if (i == 1) info.virtual_height = 0;
      if (i == 2) info.depth = 16;
      if (i == 3) info.pitch_bytes = 16;
      if (i == 4) info.pitch_bytes = 22;
      if (i == 5) info.size_bytes = 83;
      if (i == 6) mapping = 95;
      if (i == 7) info.pixel_order = (enum bcm2835_framebuffer_order_e)2;
      if (i == 8) info.alpha_mode = (enum bcm2835_framebuffer_alpha_e)3;
      if (i == 9) info.virtual_offset_x = 1;
      if (i == 10) info.virtual_offset_y = 1;
      if (i == 11) {info.bus_address = UINT32_MAX; info.size_bytes = 96;}
      if (i == 12) badio.flush = NULL;
      if (i == 13) info.size_bytes = 0;
      if (i == 14) info.pitch_bytes = 3200;
      if (i == 15) mapping = SIZE_MAX;
      if (i == 16) info.depth = 0;
      assert(bcm2835_framebuffer_surface_initialize(&surface, &info, memory,
                                                     mapping, &badio) < 0);
      assert(!memcmp(&surface, &untouched, sizeof(surface)) && state.calls == 0);
    }
  info = geometry();
  assert(!bcm2835_framebuffer_surface_initialize(&surface, &info, memory,
                                                  sizeof(memory), &io));
  assert(surface.active && surface.memory == memory &&
         surface.mapping_bytes == sizeof(memory) &&
         surface.bus_address == info.bus_address && surface.size_bytes == 96 &&
         surface.pitch_bytes == 28 && surface.width == 5 && surface.height == 3 &&
         surface.pixel_order == info.pixel_order && surface.alpha_mode == info.alpha_mode);

  uint8_t expected[sizeof(memory)];
  memcpy(expected, memory, sizeof(memory));
  for (unsigned int y = 1; y <= 2; y++)
    for (unsigned int x = 1; x <= 3; x++)
      memcpy(expected + y * 28 + x * 4, &(uint32_t){0x11223344}, 4);
  assert(!bcm2835_framebuffer_surface_fill(&surface, 1, 1, 3, 2, 0x11223344));
  assert(!memcmp(memory, expected, sizeof(memory)));
  assert(state.calls == 1 && state.start == (uintptr_t)memory + 32 && state.length == 40);

  assert(!bcm2835_framebuffer_surface_write_pixel(&surface, 4, 2, 0x55667788));
  uint32_t word = 0;
  assert(!bcm2835_framebuffer_surface_read_pixel(&surface, 4, 2, &word));
  assert(word == 0x55667788 && state.calls == 1);
  assert(bcm2835_framebuffer_surface_read_pixel(&surface, 5, 2, &word) == -ERANGE);
  assert(bcm2835_framebuffer_surface_read_pixel(&surface, 4, 2, NULL) == -EINVAL);
  assert(bcm2835_framebuffer_surface_read_pixel(&surface, 4, 2,
                                                 (uint32_t *)&surface) == -EINVAL);
  assert(bcm2835_framebuffer_surface_write_pixel(&surface, 0, 3, 1) == -ERANGE);
  assert(!bcm2835_framebuffer_surface_flush_rect(&surface, 4, 2, 1, 1));
  assert(state.calls == 2 && state.start == (uintptr_t)memory + 72 && state.length == 4);
  assert(!bcm2835_framebuffer_surface_flush_all(&surface));
  assert(state.calls == 3 && state.start == (uintptr_t)memory && state.length == 96);

  memcpy(expected, memory, sizeof(memory));
  unsigned int calls = state.calls;
  assert(bcm2835_framebuffer_surface_fill(&surface, 0, 0, 0, 1, 1) == -ERANGE);
  assert(bcm2835_framebuffer_surface_fill(&surface, 0, 0, 1, 0, 1) == -ERANGE);
  assert(bcm2835_framebuffer_surface_fill(&surface, 5, 0, 1, 1, 1) == -ERANGE);
  assert(bcm2835_framebuffer_surface_fill(&surface, 0, 3, 1, 1, 1) == -ERANGE);
  assert(bcm2835_framebuffer_surface_fill(&surface, 4, 2, 2, 1, 1) == -ERANGE);
  assert(bcm2835_framebuffer_surface_fill(&surface, 0, 2, 1, 2, 1) == -ERANGE);
  assert(bcm2835_framebuffer_surface_fill(&surface, UINT32_MAX, 0, 2, 1, 1) == -ERANGE);
  assert(!memcmp(memory, expected, sizeof(memory)) && state.calls == calls);
  assert(!bcm2835_framebuffer_surface_uninitialize(&surface));
  assert(state.calls == calls + 1 && state.start == (uintptr_t)memory && state.length == 96);
  assert(!surface.active && surface.memory == NULL);
  assert(bcm2835_framebuffer_surface_fill(&surface, 0, 0, 1, 1, 1) == -ENODEV);
  assert(bcm2835_framebuffer_surface_write_pixel(&surface, 0, 0, 1) == -ENODEV);
  assert(bcm2835_framebuffer_surface_read_pixel(&surface, 0, 0, &word) == -ENODEV);
  assert(bcm2835_framebuffer_surface_flush_all(&surface) == -ENODEV);
  puts("BCM2835 framebuffer surface tests passed.");
  return 0;
}
