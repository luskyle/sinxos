// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arch.h"

#include "drivers/media/bcm2835_unicam_device.h"

#define BASE 0x7e800000u
#define SIZE 0x800u
#define CLOCK_BASE 0x7e802000u
#define CLOCK_SIZE 4u
#define WORDS 257u

static uint32_t g_regs[WORDS];
static uint32_t g_gate;
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_relaxes;
static unsigned int g_scenarios;
static bool g_in_irq;
static int g_fail_read;
static int g_fail_write;
static bool g_fail_write_applies;
static bool g_ignore_gate;
static unsigned int g_prepare_calls;
static unsigned int g_release_calls;
static unsigned int g_recover_releases;
static unsigned int g_before_calls;
static unsigned int g_after_calls;
static bool g_prepare_fail;
static bool g_before_fail;
static bool g_after_fail;
static int g_release_failures;
static uintptr_t g_last_cpu;
static uint32_t g_last_dma;
static size_t g_last_size;

bool up_interrupt_context(void)
{
  return g_in_irq;
}

static void model_reset(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_gate = 0;
  g_reads = 0;
  g_writes = 0;
  g_relaxes = 0;
  g_in_irq = false;
  g_fail_read = 0;
  g_fail_write = 0;
  g_fail_write_applies = false;
  g_ignore_gate = false;
  g_prepare_calls = 0;
  g_release_calls = 0;
  g_recover_releases = 0;
  g_before_calls = 0;
  g_after_calls = 0;
  g_prepare_fail = false;
  g_before_fail = false;
  g_after_fail = false;
  g_release_failures = 0;
  g_last_cpu = 0;
  g_last_dma = 0;
  g_last_size = 0;
}

static int model_read(void *context, uintptr_t base, uint32_t offset,
                      uint32_t *value)
{
  (void)context;
  g_reads++;
  if (g_fail_read > 0 && g_reads == (unsigned int)g_fail_read)
    {
      return -EIO;
    }
  if (base == CLOCK_BASE && offset == 0)
    {
      *value = g_gate;
      return 0;
    }
  if (base != BASE || offset > 0x400u || (offset & 3u) != 0)
    {
      return -EINVAL;
    }
  *value = g_regs[offset / 4u];
  return 0;
}

static int model_write(void *context, uintptr_t base, uint32_t offset,
                       uint32_t value)
{
  bool fail;

  (void)context;
  g_writes++;
  fail = g_fail_write > 0 &&
         g_writes == (unsigned int)g_fail_write;
  if (fail && !g_fail_write_applies)
    {
      return -EIO;
    }
  if (base == CLOCK_BASE && offset == 0)
    {
      if (!g_ignore_gate)
        {
          g_gate = value & 0xffffu;
        }
    }
  else if (base == BASE && offset <= 0x400u)
    {
      if (offset == 0x004u || offset == 0x104u)
        {
          g_regs[offset / 4u] &= ~value;
        }
      else
        {
          g_regs[offset / 4u] = value;
        }
    }
  else
    {
      return -EINVAL;
    }
  return fail ? -EIO : 0;
}

static void model_barrier(void *context)
{
  (void)context;
}

static void model_relax(void *context)
{
  (void)context;
  g_relaxes++;
  if (g_relaxes >= 2u)
    {
      g_regs[0x004u / 4u] = 1u << 15;
      g_regs[0x11cu / 4u] = 0x1100u;
    }
}

static const struct bcm2835_unicam_ops_s g_core_ops =
{
  .read32 = model_read,
  .write32 = model_write,
  .barrier = model_barrier,
  .relax = model_relax
};

static int platform_prepare(void *context)
{
  (void)context;
  g_prepare_calls++;
  return g_prepare_fail ? -EIO : 0;
}

static int platform_release(void *context, bool recover)
{
  (void)context;
  g_release_calls++;
  if (recover)
    {
      g_recover_releases++;
    }
  if (g_release_failures > 0)
    {
      g_release_failures--;
      return -EIO;
    }
  return 0;
}

static int platform_before(void *context, uintptr_t cpu, uint32_t dma,
                           size_t size)
{
  (void)context;
  g_before_calls++;
  g_last_cpu = cpu;
  g_last_dma = dma;
  g_last_size = size;
  return g_before_fail ? -EIO : 0;
}

static int platform_after(void *context, uintptr_t cpu, uint32_t dma,
                          size_t size)
{
  (void)context;
  g_after_calls++;
  g_last_cpu = cpu;
  g_last_dma = dma;
  g_last_size = size;
  return g_after_fail ? -EIO : 0;
}

static const struct bcm2835_unicam_device_ops_s g_platform_ops =
{
  .prepare = platform_prepare,
  .release = platform_release,
  .before_dma = platform_before,
  .after_dma = platform_after
};

static struct bcm2835_unicam_capture_config_s config(void)
{
  return (struct bcm2835_unicam_capture_config_s)
    {
      .width = 64u,
      .height = 4u,
      .stride = 64u,
      .dma_address = 0x1000u,
      .cpu_address = 0x90000000u,
      .data_lanes = 2u,
      .data_type = 0x2au,
      .unpack = BCM2835_UNICAM_UNPACK_10,
      .pack = BCM2835_UNICAM_PACK_16,
      .clock_continuous = false
    };
}

static void initialize_ok(struct bcm2835_unicam_device_s *device)
{
  memset(device, 0, sizeof(*device));
  assert(bcm2835_unicam_device_initialize(
           device, &g_core_ops, NULL, BASE, SIZE,
           CLOCK_BASE, CLOCK_SIZE, 4u, &g_platform_ops, NULL) == 0);
}

static void test_initialize_and_validation(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_device_s sentinel;
  struct bcm2835_unicam_ops_s bad_core = g_core_ops;
  struct bcm2835_unicam_device_ops_s bad_platform = g_platform_ops;
  struct bcm2835_unicam_capture_config_s c = config();

  model_reset();
  assert(bcm2835_unicam_device_initialize(
           NULL, &g_core_ops, NULL, BASE, SIZE, CLOCK_BASE, CLOCK_SIZE,
           4, &g_platform_ops, NULL) == -EINVAL);
  bad_core.read32 = NULL;
  assert(bcm2835_unicam_device_initialize(
           &device, &bad_core, NULL, BASE, SIZE, CLOCK_BASE, CLOCK_SIZE,
           4, &g_platform_ops, NULL) == -EINVAL);
  bad_platform.prepare = NULL;
  assert(bcm2835_unicam_device_initialize(
           &device, &g_core_ops, NULL, BASE, SIZE, CLOCK_BASE, CLOCK_SIZE,
           4, &bad_platform, NULL) == -EINVAL);
  assert(bcm2835_unicam_device_initialize(
           &device, &g_core_ops, NULL, 0, SIZE, CLOCK_BASE, CLOCK_SIZE,
           4, &g_platform_ops, NULL) == -EINVAL);
  assert(bcm2835_unicam_device_initialize(
           &device, &g_core_ops, NULL, BASE, SIZE, CLOCK_BASE, CLOCK_SIZE,
           0, &g_platform_ops, NULL) == -EINVAL);

  initialize_ok(&device);
  assert(device.ready && !device.prepared && !device.core_initialized &&
         !device.active && !device.fault);
  assert(g_prepare_calls == 0 && g_reads == 0 && g_writes == 0);
  assert(bcm2835_unicam_device_initialize(
           &device, &g_core_ops, NULL, BASE, SIZE, CLOCK_BASE, CLOCK_SIZE,
           4, &g_platform_ops, NULL) == -EBUSY);
  memset(&sentinel, 0x4d, sizeof(sentinel));
  sentinel.identity = NULL;
  device = sentinel;
  assert(bcm2835_unicam_device_initialize(
           &device, &g_core_ops, NULL, BASE, SIZE, CLOCK_BASE, CLOCK_SIZE,
           4, &bad_platform, NULL) == -EINVAL);
  assert(memcmp(&device, &sentinel, sizeof(device)) == 0);

  initialize_ok(&device);
  c.cpu_address = 0;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EINVAL);
  assert(g_prepare_calls == 0 && g_reads == 0 && g_writes == 0);
  c = config(); c.data_lanes = 0;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EINVAL);
  assert(g_prepare_calls == 0);
  c = config(); c.stride = 68;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EINVAL);
  assert(g_prepare_calls == 0);
  assert(bcm2835_unicam_device_start_capture(&device, NULL) == -EINVAL);
  assert(bcm2835_unicam_device_start_capture(NULL, &c) == -EINVAL);
  g_in_irq = true;
  c = config();
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EPERM);
  g_in_irq = false;
  assert(g_prepare_calls == 0);
  assert(bcm2835_unicam_device_close(&device) == 0);
  assert(device.identity == NULL);
  g_scenarios++;
}

static void test_success_and_reuse(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_capture_config_s c = config();
  struct bcm2835_unicam_frame_s frame;
  struct bcm2835_unicam_frame_s sentinel;
  unsigned int pass;

  model_reset();
  initialize_ok(&device);
  for (pass = 0; pass < 2; pass++)
    {
      g_relaxes = 0;
      assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
      assert(device.prepared && device.core_initialized && device.active &&
             !device.fault);
      assert(g_prepare_calls == pass + 1 && g_before_calls == pass + 1 &&
             g_last_cpu == c.cpu_address && g_last_dma == c.dma_address &&
             g_last_size == 256);
      memset(&sentinel, 0x6a, sizeof(sentinel));
      frame = sentinel;
      assert(bcm2835_unicam_device_wait_frame(&device, 4, &frame) == 0);
      assert(frame.frame_ready && frame.expected_bytes == 256 &&
             frame.write_pointer == 0x1100 && frame.polls == 2);
      assert(g_after_calls == pass + 1 && g_last_size == 256);
      assert(bcm2835_unicam_device_stop_capture(&device) == 0);
      assert(g_release_calls == pass + 1 && g_recover_releases == 0);
      assert(device.ready && !device.prepared && !device.core_initialized &&
             !device.active && !device.fault);
      assert(g_gate == 0 && g_regs[0x000u / 4u] == 0);
      g_scenarios++;
    }
  assert(bcm2835_unicam_device_close(&device) == 0);
  assert(device.identity == NULL);
}

static void test_prepare_and_cleanup_failures(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_capture_config_s c = config();
  unsigned int runs = 0;
  int ret;

  model_reset();
  initialize_ok(&device);
  g_prepare_fail = true;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EIO);
  assert(device.fault && device.prepared && !device.core_initialized);
  assert(bcm2835_unicam_device_close(&device) == -EUCLEAN);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  assert(g_recover_releases == 1 && device.identity == NULL);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  g_before_fail = true;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EIO);
  assert(device.ready && !device.fault && !device.prepared &&
         !device.core_initialized && !device.active);
  assert(g_recover_releases == 1 && g_reads == 0 && g_writes == 0);
  g_before_fail = false;
  g_relaxes = 0;
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  g_fail_read = 1;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EIO);
  assert(device.ready && !device.fault && g_recover_releases == 1 &&
         g_writes == 0);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  g_fail_write = 1;
  g_fail_write_applies = true;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EIO);
  assert(device.ready && !device.fault && !device.prepared &&
         !device.core_initialized && !device.active);
  assert(g_recover_releases == 1 && g_gate == 0);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  g_fail_write = 1;
  g_fail_write_applies = false;
  g_release_failures = 1;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == -EIO);
  assert(device.fault && device.prepared && !device.core_initialized);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  assert(g_recover_releases == 2 && device.identity == NULL);
  g_scenarios++;

  for (runs = 0; runs < 5; runs++)
    {
      model_reset();
      initialize_ok(&device);
      if (runs < 3)
        {
          g_fail_read = (int)(runs + 1u);
          ret = bcm2835_unicam_device_start_capture(&device, &c);
          assert(ret < 0);
        }
      else
        {
          g_fail_write = (int)(runs - 1u);
          g_fail_write_applies = (runs == 4);
          assert(bcm2835_unicam_device_start_capture(&device, &c) < 0);
        }
      assert(device.ready && !device.fault && !device.prepared);
      g_scenarios++;
    }
}

static void test_wait_stop_recovery(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_capture_config_s c = config();
  struct bcm2835_unicam_frame_s frame;
  struct bcm2835_unicam_frame_s sentinel;

  memset(&sentinel, 0x72, sizeof(sentinel));

  model_reset();
  initialize_ok(&device);
  g_relaxes = 0;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_after_fail = true;
  frame = sentinel;
  assert(bcm2835_unicam_device_wait_frame(&device, 4, &frame) == -EIO);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(device.fault && device.active && device.core.fault == false);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  assert(g_recover_releases == 1 && device.identity == NULL);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_relaxes = 0;
  g_fail_read = (int)g_reads + 1;
  frame = sentinel;
  assert(bcm2835_unicam_device_wait_frame(&device, 2, &frame) == -EIO);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(device.fault && device.active && device.core.fault);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  assert(g_recover_releases == 1);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  g_relaxes = 0;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_release_failures = 1;
  assert(bcm2835_unicam_device_stop_capture(&device) == -EIO);
  assert(device.fault && device.active && device.core_initialized);
  assert(bcm2835_unicam_device_close(&device) == -EUCLEAN);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  assert(g_recover_releases == 1 && device.identity == NULL);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  g_relaxes = 0;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_regs[0x00cu / 4u] ^= 1u;
  assert(bcm2835_unicam_device_stop_capture(&device) == -EUCLEAN);
  assert(device.fault && device.active);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  g_relaxes = 0;
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_in_irq = true;
  assert(bcm2835_unicam_device_wait_frame(&device, 1, &frame) == -EPERM);
  assert(bcm2835_unicam_device_stop_capture(&device) == -EPERM);
  assert(bcm2835_unicam_device_close(&device) == -EPERM);
  assert(bcm2835_unicam_device_recover_close(&device) == -EPERM);
  g_in_irq = false;
  assert(bcm2835_unicam_device_stop_capture(&device) == 0);
  assert(bcm2835_unicam_device_close(&device) == 0);
  g_scenarios++;
}

static void test_complete_without_poll(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_capture_config_s c = config();
  struct bcm2835_unicam_frame_s frame;
  struct bcm2835_unicam_frame_s sentinel;

  memset(&sentinel, 0x91, sizeof(sentinel));
  model_reset();
  initialize_ok(&device);
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_regs[0x004u / 4u] = 0;
  g_regs[0x11cu / 4u] = 0x1080u;
  frame = sentinel;
  assert(bcm2835_unicam_device_complete_frame(&device, &frame) == -EAGAIN);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0 &&
         g_after_calls == 0u && device.active && !device.fault);
  g_regs[0x004u / 4u] = 1u << 15;
  assert(bcm2835_unicam_device_complete_frame(&device, &frame) == 0);
  assert(frame.frame_ready && frame.expected_bytes == 256u &&
         frame.write_pointer_offset == 0x80u && frame.polls == 0u);
  assert(g_after_calls == 1u && g_last_size == 256u);
  assert(bcm2835_unicam_device_stop_capture(&device) == 0);
  assert(bcm2835_unicam_device_close(&device) == 0);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_regs[0x004u / 4u] = 1u << 15;
  g_regs[0x11cu / 4u] = 0x1080u;
  g_after_fail = true;
  frame = sentinel;
  assert(bcm2835_unicam_device_complete_frame(&device, &frame) == -EIO);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0 &&
         device.fault && device.active && g_after_calls == 1u);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_in_irq = true;
  assert(bcm2835_unicam_device_complete_frame(&device, &frame) == -EPERM);
  g_in_irq = false;
  assert(bcm2835_unicam_device_complete_frame(NULL, &frame) == -EINVAL);
  assert(bcm2835_unicam_device_complete_frame(&device, NULL) == -EINVAL);
  assert(bcm2835_unicam_device_stop_capture(&device) == 0);
  assert(bcm2835_unicam_device_close(&device) == 0);
}

static void test_program_and_promote_next(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_capture_config_s c = config();
  struct bcm2835_unicam_capture_config_s next = c;
  struct bcm2835_unicam_frame_s frame;

  model_reset();
  initialize_ok(&device);
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  next.cpu_address = 0x90000100u;
  next.dma_address = 0x1100u;
  assert(bcm2835_unicam_device_promote_next(&device) == -ENODATA);
  assert(bcm2835_unicam_device_program_next(&device, &next) == 0);
  assert(g_before_calls == 2u && g_last_cpu == next.cpu_address &&
         g_last_dma == next.dma_address && g_last_size == 256u);
  assert(device.pending_rearm &&
         device.pending_config.dma_address == next.dma_address &&
         device.active_config.dma_address == c.dma_address);
  assert(bcm2835_unicam_device_program_next(&device, &next) == -EBUSY);
  assert(bcm2835_unicam_device_promote_next(&device) == 0);
  assert(!device.pending_rearm &&
         device.active_config.dma_address == next.dma_address &&
         device.active_bytes == 256u);
  g_regs[0x004u / 4u] = 1u << 15;
  g_regs[0x11cu / 4u] = next.dma_address + 0x80u;
  assert(bcm2835_unicam_device_complete_frame(&device, &frame) == 0 &&
         frame.write_pointer_offset == 0x80u && g_after_calls == 1u);
  assert(bcm2835_unicam_device_stop_capture(&device) == 0);
  assert(bcm2835_unicam_device_close(&device) == 0);
  g_scenarios++;

  model_reset();
  initialize_ok(&device);
  assert(bcm2835_unicam_device_start_capture(&device, &c) == 0);
  g_before_fail = true;
  assert(bcm2835_unicam_device_program_next(&device, &next) == -EIO);
  assert(device.fault && device.pending_rearm == false &&
         g_before_calls == 2u);
  assert(bcm2835_unicam_device_recover_close(&device) == 0);
  g_scenarios++;
}

int main(void)
{
  test_initialize_and_validation();
  test_success_and_reuse();
  test_prepare_and_cleanup_failures();
  test_wait_stop_recovery();
  test_complete_without_poll();
  test_program_and_promote_next();

  printf("BCM2835 Unicam device tests passed: %u scenarios.\n", g_scenarios);
  return 0;
}
