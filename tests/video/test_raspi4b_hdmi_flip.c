/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "raspi4b_hdmi_flip.h"

static uint8_t g_front_memory[1024];
static uint8_t g_back_memory[4096];
static bool g_allocate_failed;
static uint32_t g_dma;
static unsigned int g_allocations;
static unsigned int g_frees;
static unsigned int g_flushes;
static uintptr_t g_flush_start;
static size_t g_flush_length;
static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static void *mock_allocate(void *context, size_t alignment, size_t size)
{
  (void)context;
  assert(alignment == 4096u && size == sizeof(g_back_memory));
  g_allocations++;
  return g_allocate_failed ? NULL : g_back_memory;
}

static void mock_free(void *context, void *memory)
{
  (void)context;
  assert(memory == g_back_memory);
  g_frees++;
}

static uint32_t mock_dma(void *context, const void *memory, size_t size)
{
  (void)context;
  assert(memory == g_back_memory && size == sizeof(g_back_memory));
  return g_dma;
}

static void mock_flush(void *context, uintptr_t start, size_t length)
{
  (void)context;
  g_flushes++;
  g_flush_start = start;
  g_flush_length = length;
}

static struct raspi4b_hdmi_flip_ops_s make_ops(void)
{
  struct raspi4b_hdmi_flip_ops_s ops =
  {
    mock_allocate, mock_free, mock_dma, mock_flush, (void *)0x1234
  };

  return ops;
}

static void make_front(struct bcm2835_framebuffer_surface_s *surface)
{
  memset(surface, 0, sizeof(*surface));
  surface->memory = g_front_memory;
  surface->mapping_bytes = sizeof(g_front_memory);
  surface->bus_address = UINT32_C(0xc0001000);
  surface->size_bytes = sizeof(g_front_memory);
  surface->pitch_bytes = 64u;
  surface->width = 16u;
  surface->height = 16u;
  surface->pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface->alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  surface->active = true;
}

static void reset(void)
{
  memset(g_front_memory, 0, sizeof(g_front_memory));
  memset(g_back_memory, 0, sizeof(g_back_memory));
  g_allocate_failed = false;
  g_dma = UINT32_C(0xc0004000);
  g_allocations = g_frees = g_flushes = 0u;
  g_flush_start = 0u;
  g_flush_length = 0u;
  g_interrupt = false;
}

static void test_initialize_and_validation(void)
{
  struct raspi4b_hdmi_flip_s flip;
  struct raspi4b_hdmi_flip_ops_s ops = make_ops();
  struct bcm2835_framebuffer_surface_s front;
  struct bcm2835_framebuffer_surface_s bad;

  reset();
  memset(&flip, 0, sizeof(flip));
  make_front(&front);
  assert(raspi4b_hdmi_flip_initialize(NULL, &front, &ops) == -EINVAL);
  assert(raspi4b_hdmi_flip_initialize(&flip, NULL, &ops) == -EINVAL);
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, NULL) == -EINVAL);
  assert(g_allocations == 0u);

  bad = front;
  bad.active = false;
  assert(raspi4b_hdmi_flip_initialize(&flip, &bad, &ops) == -EINVAL);
  bad = front;
  bad.pitch_bytes = 60u;
  assert(raspi4b_hdmi_flip_initialize(&flip, &bad, &ops) == -EINVAL);
  bad = front;
  bad.width = 4097u;
  bad.pitch_bytes = bad.width * 4u;
  assert(raspi4b_hdmi_flip_initialize(&flip, &bad, &ops) == -EINVAL);
  bad = front;
  bad.bus_address = 1u;
  assert(raspi4b_hdmi_flip_initialize(&flip, &bad, &ops) == -EINVAL);
  bad = front;
  bad.bus_address = UINT32_C(0x80000000);
  assert(raspi4b_hdmi_flip_initialize(&flip, &bad, &ops) == -ERANGE);
  bad = front;
  bad.size_bytes = UINT32_MAX;
  assert(raspi4b_hdmi_flip_initialize(&flip, &bad, &ops) == -ERANGE);

  g_allocate_failed = true;
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == -ENOMEM);
  assert(flip.identity == NULL && g_allocations == 1u && g_frees == 0u);
  g_allocate_failed = false;

  g_dma = UINT32_C(0xc0001000);
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == -ERANGE);
  assert(flip.identity == NULL && g_allocations == 2u && g_frees == 1u);
  reset();
  memset(&flip, 0, sizeof(flip));
  g_dma = UINT32_C(0x1000);
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == -ERANGE);
  assert(g_frees == 1u);

  reset();
  memset(&flip, 0, sizeof(flip));
  g_dma = UINT32_C(0xfffffff0);
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == -ERANGE);
  assert(g_frees == 1u);

  reset();
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == 0);
  assert(flip.identity == &flip && flip.ready &&
         flip.front.surface == &front && flip.front.ready &&
         flip.back.surface == &flip.back_storage &&
         flip.back.surface->active &&
         flip.back.surface->memory == g_back_memory &&
         flip.back.surface->bus_address == g_dma &&
         flip.back.surface->size_bytes == sizeof(g_back_memory) &&
         flip.back.surface->mapping_bytes == sizeof(g_back_memory) &&
         flip.back.surface->width == front.width &&
         flip.back.surface->height == front.height &&
         flip.back.surface->pitch_bytes == front.pitch_bytes &&
         flip.back.resident && flip.front.resident);
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == -EBUSY);
  assert(raspi4b_hdmi_flip_next_surface(&flip) == flip.back.surface);
  assert(raspi4b_hdmi_flip_release_stopped(&flip) == 0 && g_frees == 1u);
  assert(flip.identity == NULL);
}

static void test_commit_complete_and_recovery(void)
{
  struct raspi4b_hdmi_flip_s flip;
  struct raspi4b_hdmi_flip_ops_s ops = make_ops();
  struct bcm2835_framebuffer_surface_s front;

  reset();
  memset(&flip, 0, sizeof(flip));
  make_front(&front);
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == 0);
  assert(raspi4b_hdmi_flip_complete(&flip) == -EINVAL);
  assert(raspi4b_hdmi_flip_commit(&flip) == 0);
  assert(flip.committed && flip.commits == 1u);
  assert(raspi4b_hdmi_flip_next_surface(&flip) == NULL);
  assert(raspi4b_hdmi_flip_commit(&flip) == -EBUSY);
  assert(raspi4b_hdmi_flip_complete(&flip) == 0);
  assert(!flip.committed && flip.completions == 1u &&
         g_frees == 0u);
  assert(raspi4b_hdmi_flip_next_surface(&flip) == flip.front.surface);
  assert(raspi4b_hdmi_flip_commit(&flip) == 0);
  assert(raspi4b_hdmi_flip_complete(&flip) == 0);
  assert(flip.completions == 2u);
  assert(raspi4b_hdmi_flip_release_stopped(&flip) == 0 && g_frees == 1u);
}

static void test_interrupt_and_recovery(void)
{
  struct raspi4b_hdmi_flip_s flip;
  struct raspi4b_hdmi_flip_ops_s ops = make_ops();
  struct bcm2835_framebuffer_surface_s front;

  reset();
  memset(&flip, 0, sizeof(flip));
  make_front(&front);
  assert(raspi4b_hdmi_flip_initialize(&flip, &front, &ops) == 0);
  g_interrupt = true;
  assert(raspi4b_hdmi_flip_commit(&flip) == -EPERM);
  assert(raspi4b_hdmi_flip_complete(&flip) == -EPERM);
  assert(raspi4b_hdmi_flip_release_stopped(&flip) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_flip_commit(&flip) == 0);
  assert(raspi4b_hdmi_flip_release_stopped(&flip) == 0);
  assert(flip.identity == NULL && g_frees == 1u);
}

int main(void)
{
  test_initialize_and_validation();
  test_commit_complete_and_recovery();
  test_interrupt_and_recovery();
  puts("Pi 4B HDMI page-flip buffer tests passed.");
  return 0;
}
