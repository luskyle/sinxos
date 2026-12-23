/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hvs.h"

#define BASE UINT32_C(0xfe400000)
#define REGISTERS UINT32_C(0x9000)

#define DISPCTRL                       0x0000u
#define DISPECTRL                      0x000cu
#define DISPDITHER                     0x0014u
#define DISPEOLN                       0x0018u
#define DISPLIST0                      0x0020u
#define DISPCTRL0                      0x0040u
#define DISPBKGND0                     0x0044u
#define DISPSTAT0                      0x0048u
#define DISPBASE0                      0x004cu
#define DISPCTRL1                      0x0050u
#define DISPSTAT1                      0x0058u
#define DISPCTRL2                      0x0060u
#define DISPSTAT2                      0x0068u
#define DISPLACT0                      0x0030u
#define DLIST_START                    0x4000u

#define CONTROL_ENABLE                 (UINT32_C(1) << 31)
#define CONTROL_RESET                  (UINT32_C(1) << 30)
#define MODE_DISABLED                  0u
#define MODE_RUN                       0x80000000u
#define STATUS_EMPTY                   (UINT32_C(1) << 28)
#define BACKGROUND_FILL                (UINT32_C(1) << 24)

#define CONTROL_VALID                  (UINT32_C(1) << 30)
#define CONTROL_END                    (UINT32_C(1) << 31)
#define CONTROL_UNITY                  (UINT32_C(1) << 15)
#define CONTROL_ALPHA_EXPAND           (UINT32_C(1) << 12)
#define CONTROL_RGB_EXPAND             (UINT32_C(1) << 11)
#define CTL2_FIXED                     (UINT32_C(1) << 30)
#define CTL2_PREMULT                   (UINT32_C(1) << 29)

static uint32_t g_regs[REGISTERS / 4u];
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_barriers;
static unsigned int g_fail_read;
static unsigned int g_fail_write;
static unsigned int g_corrupt_after_write;
static uint32_t g_corrupt_offset;
static bool g_corrupt_armed;
static uint32_t g_write_offsets[128];
static uint32_t g_write_values[128];

static bool channel_control_offset(uint32_t offset)
{
  return offset >= DISPCTRL0 && offset <= DISPCTRL2 &&
         ((offset - DISPCTRL0) % 0x10u) == 0u;
}

static void channel_quiesce(uint32_t offset)
{
  uint32_t status = DISPSTAT0 + (offset - DISPCTRL0);

  g_regs[offset / 4u] = 0u;
  g_regs[status / 4u] = MODE_DISABLED | STATUS_EMPTY;
}

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  assert(context == (void *)0x1234 && base == BASE &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS && value != NULL);
  g_reads++;
  if (g_fail_read != 0u && g_reads == g_fail_read)
    {
      return -EIO;
    }
  *value = g_regs[offset / 4u];
  if (g_corrupt_armed && offset == g_corrupt_offset)
    {
      g_corrupt_armed = false;
      *value ^= 1u;
    }
  return 0;
}

static int mock_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  assert(context == (void *)0x1234 && base == BASE &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS);
  g_writes++;
  if (g_fail_write != 0u && g_writes == g_fail_write)
    {
      return -EIO;
    }
  assert(g_writes <= sizeof(g_write_offsets) / sizeof(g_write_offsets[0]));
  g_write_offsets[g_writes - 1u] = offset;
  g_write_values[g_writes - 1u] = value;
  if (channel_control_offset(offset) && (value & CONTROL_RESET) != 0u)
    {
      channel_quiesce(offset);
    }
  else
    {
      g_regs[offset / 4u] = value;
      if (channel_control_offset(offset) &&
          (value & CONTROL_ENABLE) != 0u)
        {
          uint32_t status = DISPSTAT0 + (offset - DISPCTRL0);

          g_regs[status / 4u] = MODE_RUN;
        }
      if (channel_control_offset(offset) &&
          (value & CONTROL_ENABLE) == 0u)
        {
          uint32_t status = DISPSTAT0 + (offset - DISPCTRL0);

          g_regs[status / 4u] = MODE_DISABLED | STATUS_EMPTY;
        }
    }
  if (g_corrupt_after_write != 0u && g_writes == g_corrupt_after_write)
    {
      g_corrupt_armed = true;
      g_corrupt_offset = offset;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  assert(context == (void *)0x1234);
  g_barriers++;
}

static void reset_model(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_regs[DISPSTAT0 / 4u] = MODE_DISABLED | STATUS_EMPTY;
  g_regs[DISPSTAT1 / 4u] = MODE_DISABLED | STATUS_EMPTY;
  g_regs[DISPSTAT2 / 4u] = MODE_DISABLED | STATUS_EMPTY;
  g_reads = 0u;
  g_writes = 0u;
  g_barriers = 0u;
  g_fail_read = 0u;
  g_fail_write = 0u;
  g_corrupt_after_write = 0u;
  g_corrupt_offset = 0u;
  g_corrupt_armed = false;
  memset(g_write_offsets, 0, sizeof(g_write_offsets));
  memset(g_write_values, 0, sizeof(g_write_values));
}

static struct bcm2711_hvs_ops_s make_ops(void)
{
  struct bcm2711_hvs_ops_s ops =
  {
    mock_read, mock_write, mock_barrier, (void *)0x1234
  };

  return ops;
}

static struct bcm2711_hvs_config_s make_config(void)
{
  struct bcm2711_hvs_config_s config =
  {
    0u, 32u, BCM2711_HVS_OUTPUT_0
  };

  return config;
}

static struct bcm2711_hvs_framebuffer_s make_framebuffer(
  enum bcm2711_hvs_format_e format)
{
  struct bcm2711_hvs_framebuffer_s framebuffer =
  {
    UINT32_C(0x100000), 640u, 480u, 2560u, format
  };

  return framebuffer;
}

static void test_initialize_validation(struct bcm2711_hvs_ops_s *ops)
{
  struct bcm2711_hvs_config_s config = make_config();
  struct bcm2711_hvs_config_s bad = config;
  struct bcm2711_hvs_ops_s bad_ops;
  struct bcm2711_hvs_s hvs;

  memset(&hvs, 0, sizeof(hvs));
  assert(bcm2711_hvs_initialize(NULL, ops, BASE, &config) == -EINVAL);
  assert(bcm2711_hvs_initialize(&hvs, NULL, BASE, &config) == -EINVAL);
  assert(bcm2711_hvs_initialize(&hvs, ops, 0u, &config) == -EINVAL);
  assert(bcm2711_hvs_initialize(&hvs, ops, BASE + 1u, &config) ==
         -EINVAL);
  assert(bcm2711_hvs_initialize(&hvs, ops, BASE, NULL) == -EINVAL);
  bad = config;
  bad.channel = BCM2711_HVS_CHANNEL_COUNT;
  assert(bcm2711_hvs_initialize(&hvs, ops, BASE, &bad) == -EINVAL);
  bad = config;
  bad.dlist_dword = BCM2711_HVS_BOOTLOADER_DLIST_END - 1u;
  assert(bcm2711_hvs_initialize(&hvs, ops, BASE, &bad) == -EINVAL);
  bad = config;
  bad.dlist_dword = BCM2711_HVS_DLIST_DWORDS -
                    BCM2711_HVS_PLANE_DLIST_DWORDS + 1u;
  assert(bcm2711_hvs_initialize(&hvs, ops, BASE, &bad) == -EINVAL);
  bad_ops = *ops;
  bad_ops.barrier = NULL;
  assert(bcm2711_hvs_initialize(&hvs, &bad_ops, BASE, &config) == -EINVAL);
  assert(g_reads == 0u && g_writes == 0u && hvs.identity == NULL);

  assert(bcm2711_hvs_initialize(&hvs, ops, BASE, &config) == 0);
  assert(hvs.identity == &hvs && hvs.ready && !hvs.active && !hvs.fault &&
         g_reads == 0u && g_writes == 0u && g_barriers == 0u);
  assert(bcm2711_hvs_initialize(&hvs, ops, BASE, &config) == -EBUSY);
  assert(bcm2711_hvs_uninitialize(&hvs) == 0);
  assert(hvs.identity == NULL);
}

static void test_framebuffer_validation(
  struct bcm2711_hvs_s *hvs, const struct bcm2711_hvs_ops_s *ops)
{
  struct bcm2711_hvs_config_s config = make_config();
  struct bcm2711_hvs_framebuffer_s framebuffer =
    make_framebuffer(BCM2711_HVS_FORMAT_ARGB8888);
  struct bcm2711_hvs_framebuffer_s bad;

  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  assert(bcm2711_hvs_start(hvs, NULL) == -EINVAL);
  bad = framebuffer;
  bad.width = 0u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.width = 4097u;
  bad.stride = bad.width * 4u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.height = 0u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.height = 8192u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.stride = framebuffer.width * 4u - 4u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.stride += 2u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.stride = 65536u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.dma_address = 1u;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.format = (enum bcm2711_hvs_format_e)2;
  assert(bcm2711_hvs_start(hvs, &bad) == -EINVAL);
  bad = framebuffer;
  bad.height = 8191u;
  bad.stride = 65532u;
  bad.dma_address = UINT32_C(0xffff0000);
  assert(bcm2711_hvs_start(hvs, &bad) == -ERANGE);
  assert(g_reads == 0u && g_writes == 0u);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);
}

static void test_busy_channels(
  struct bcm2711_hvs_s *hvs, const struct bcm2711_hvs_ops_s *ops)
{
  struct bcm2711_hvs_config_s config = make_config();
  struct bcm2711_hvs_framebuffer_s framebuffer =
    make_framebuffer(BCM2711_HVS_FORMAT_ARGB8888);

  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  g_regs[DISPCTRL1 / 4u] = CONTROL_ENABLE;
  assert(bcm2711_hvs_start(hvs, &framebuffer) == -EBUSY);
  assert(!hvs->active && !hvs->fault && g_writes == 0u);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);

  reset_model();
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  g_regs[DISPSTAT2 / 4u] = MODE_RUN;
  assert(bcm2711_hvs_start(hvs, &framebuffer) == -EBUSY);
  assert(!hvs->active && !hvs->fault && g_writes == 0u);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);
}

static void test_exact_programming(
  struct bcm2711_hvs_s *hvs, const struct bcm2711_hvs_ops_s *ops,
  enum bcm2711_hvs_format_e format)
{
  struct bcm2711_hvs_config_s config = make_config();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer(format);
  struct bcm2711_hvs_status_s status;
  uint32_t global_baseline = UINT32_C(0x000c0555);
  uint32_t mux_baseline = UINT32_C(0x80000000);
  uint32_t control;
  uint32_t alpha_control;
  uint32_t *dlist;

  reset_model();
  g_regs[DISPCTRL / 4u] = global_baseline;
  g_regs[DISPECTRL / 4u] = mux_baseline;
  g_regs[DISPEOLN / 4u] = UINT32_C(0x12345678);
  g_regs[DISPDITHER / 4u] = UINT32_C(0x23456789);
  g_regs[DISPBKGND0 / 4u] = UINT32_C(0x12340000);
  g_regs[DISPLIST0 / 4u] = UINT32_C(0x77);
  g_regs[DISPBASE0 / 4u] = UINT32_C(0x11223344);
  g_regs[(DISPBASE0 + 0x10u) / 4u] = UINT32_C(0x55667788);
  g_regs[(DISPBASE0 + 0x20u) / 4u] = UINT32_C(0x99aabbcc);
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  assert(bcm2711_hvs_start(hvs, &framebuffer) == 0);
  assert(hvs->active && !hvs->fault && g_writes > 20u && g_barriers == g_writes);
  assert(g_write_offsets[0] == DISPECTRL &&
         g_write_offsets[1] == DISPEOLN &&
         g_write_offsets[2] == DISPDITHER &&
         g_write_offsets[3] == DISPBASE0 &&
         g_write_offsets[4] == DISPBASE0 + 0x10u &&
         g_write_offsets[5] == DISPBASE0 + 0x20u &&
         g_write_offsets[6] == DISPCTRL &&
         g_write_offsets[7] == DISPCTRL0 &&
         g_write_offsets[8] == DISPCTRL0 && (g_write_values[8] & CONTROL_RESET) &&
         g_write_offsets[9] == DISPCTRL0 &&
         g_write_offsets[10] == DISPCTRL0 &&
         (g_write_values[10] & CONTROL_ENABLE) == 0u &&
         g_write_offsets[21] == DISPLIST0 &&
         g_write_offsets[22] == DISPCTRL0 &&
         g_write_values[22] ==
           (CONTROL_ENABLE | (framebuffer.width << 16) |
            framebuffer.height));
  assert(g_regs[DISPCTRL / 4u] ==
         ((global_baseline & ~UINT32_C(0x3f03ffff)) |
          UINT32_C(0x2a000000) | CONTROL_ENABLE | (3u << 18)));
  assert(g_regs[DISPECTRL / 4u] == 0u);
  assert(g_regs[DISPEOLN / 4u] ==
         ((UINT32_C(0x12345678) & ~UINT32_C(0xc0000000)) |
          (3u << 30)));
  assert(g_regs[DISPDITHER / 4u] ==
         ((UINT32_C(0x23456789) & ~UINT32_C(0xc0000000)) |
          (3u << 30)));
  assert(g_regs[DISPBASE0 / 4u] == UINT32_C(0xad806010));
  assert(g_regs[(DISPBASE0 + 0x10u) / 4u] == UINT32_C(0x60003010));
  assert(g_regs[(DISPBASE0 + 0x20u) / 4u] == UINT32_C(0x30000000));
  assert(g_regs[DISPCTRL0 / 4u] ==
         (CONTROL_ENABLE | (framebuffer.width << 16) |
          framebuffer.height));
  assert(g_regs[DISPSTAT0 / 4u] == MODE_RUN);
  assert(g_regs[DISPBKGND0 / 4u] ==
         (format == BCM2711_HVS_FORMAT_ARGB8888 ? BACKGROUND_FILL : 0u));
  assert(g_regs[DISPLIST0 / 4u] == config.dlist_dword);

  dlist = &g_regs[(DLIST_START + config.dlist_dword * 4u) / 4u];
  control = CONTROL_VALID |
            (BCM2711_HVS_PLANE_WORDS << 24) |
            (UINT32_C(2) << 13) | CONTROL_ALPHA_EXPAND |
            CONTROL_RGB_EXPAND | CONTROL_UNITY | UINT32_C(7);
  alpha_control = (UINT32_C(0xfff) << 4) |
                  (format == BCM2711_HVS_FORMAT_ARGB8888 ?
                   CTL2_PREMULT : CTL2_FIXED);
  assert(dlist[0] == control);
  assert(dlist[1] == 0u);
  assert(dlist[2] == alpha_control);
  assert(dlist[3] == (framebuffer.width | framebuffer.height << 16));
  assert(dlist[4] == UINT32_C(0xc0c0c0c0));
  assert(dlist[5] == framebuffer.dma_address);
  assert(dlist[6] == UINT32_C(0xc0c0c0c0));
  assert(dlist[7] == framebuffer.stride);
  assert(dlist[8] == CONTROL_END);

  assert(bcm2711_hvs_get_status(hvs, &status) == 0 && status.ready &&
         status.active && !status.fault && status.channel == 0u &&
         status.dlist_dword == 32u &&
         status.dma_address == framebuffer.dma_address &&
         status.width == framebuffer.width &&
         status.height == framebuffer.height &&
         status.stride == framebuffer.stride && status.format == format &&
         status.last_error == 0);
  assert(bcm2711_hvs_start(hvs, &framebuffer) == -EBUSY);
  assert(bcm2711_hvs_uninitialize(hvs) == -EBUSY);
  {
    unsigned int stop_write = g_writes;

    assert(bcm2711_hvs_stop(hvs) == 0);
    assert(g_write_offsets[stop_write] == DISPCTRL0 &&
           (g_write_values[stop_write] & CONTROL_RESET) != 0u &&
           g_write_offsets[stop_write + 1u] == DISPCTRL0 &&
           (g_write_values[stop_write + 1u] & CONTROL_ENABLE) == 0u &&
           g_write_offsets[g_writes - 1u] == DISPCTRL);
  }
  assert(!hvs->active && !hvs->fault);
  assert(g_regs[DISPCTRL0 / 4u] == 0u);
  assert(g_regs[DISPSTAT0 / 4u] == (MODE_DISABLED | STATUS_EMPTY));
  assert(g_regs[DISPCTRL / 4u] == global_baseline);
  assert(g_regs[DISPECTRL / 4u] == mux_baseline);
  assert(g_regs[DISPEOLN / 4u] == UINT32_C(0x12345678));
  assert(g_regs[DISPDITHER / 4u] == UINT32_C(0x23456789));
  assert(g_regs[DISPBKGND0 / 4u] == UINT32_C(0x12340000));
  assert(g_regs[DISPLIST0 / 4u] == UINT32_C(0x77));
  assert(g_regs[DISPBASE0 / 4u] == UINT32_C(0x11223344));
  assert(g_regs[(DISPBASE0 + 0x10u) / 4u] == UINT32_C(0x55667788));
  assert(g_regs[(DISPBASE0 + 0x20u) / 4u] == UINT32_C(0x99aabbcc));
  assert(bcm2711_hvs_stop(hvs) == -ENODEV);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);
}

static void test_fault_recovery(
  struct bcm2711_hvs_s *hvs, const struct bcm2711_hvs_ops_s *ops)
{
  struct bcm2711_hvs_config_s config = make_config();
  struct bcm2711_hvs_framebuffer_s framebuffer =
    make_framebuffer(BCM2711_HVS_FORMAT_XRGB8888);
  uint32_t baseline = UINT32_C(0x00123456);
  uint32_t mux = UINT32_C(0x80000000);

  reset_model();
  g_regs[DISPCTRL / 4u] = baseline;
  g_regs[DISPECTRL / 4u] = mux;
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  g_fail_write = 15u;
  assert(bcm2711_hvs_start(hvs, &framebuffer) == -EIO);
  assert(hvs->active && hvs->fault && hvs->last_error == -EIO);
  assert(bcm2711_hvs_stop(hvs) == -EUCLEAN);
  assert(bcm2711_hvs_uninitialize(hvs) == -EBUSY);
  g_fail_write = 0u;
  assert(bcm2711_hvs_recover_close(hvs) == 0);
  assert(!hvs->active && !hvs->fault && hvs->last_error == 0);
  assert(g_regs[DISPCTRL / 4u] == baseline &&
         g_regs[DISPECTRL / 4u] == mux &&
         g_regs[DISPCTRL0 / 4u] == 0u);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);

  reset_model();
  g_regs[DISPCTRL / 4u] = baseline;
  g_regs[DISPECTRL / 4u] = mux;
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  g_corrupt_after_write = 23u;
  assert(bcm2711_hvs_start(hvs, &framebuffer) == -EUCLEAN);
  assert(hvs->active && hvs->fault);
  g_corrupt_after_write = 0u;
  g_corrupt_armed = false;
  assert(bcm2711_hvs_recover_close(hvs) == 0);
  assert(g_regs[DISPCTRL / 4u] == baseline &&
         g_regs[DISPECTRL / 4u] == mux &&
         g_regs[DISPCTRL0 / 4u] == 0u);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);

  reset_model();
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  g_fail_read = 1u;
  assert(bcm2711_hvs_start(hvs, &framebuffer) == -EIO);
  assert(!hvs->active && !hvs->fault && g_writes == 0u);
  g_fail_read = 0u;
  assert(bcm2711_hvs_uninitialize(hvs) == 0);

  reset_model();
  g_regs[DISPCTRL / 4u] = baseline;
  g_regs[DISPECTRL / 4u] = mux;
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  assert(bcm2711_hvs_start(hvs, &framebuffer) == 0);
  g_fail_write = g_writes + 3u;
  assert(bcm2711_hvs_stop(hvs) == -EIO);
  assert(hvs->active && hvs->fault && hvs->last_error == -EIO);
  g_fail_write = 0u;
  assert(bcm2711_hvs_recover_close(hvs) == 0);
  assert(g_regs[DISPCTRL / 4u] == baseline &&
         g_regs[DISPECTRL / 4u] == mux &&
         g_regs[DISPCTRL0 / 4u] == 0u);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);
}

static void test_page_flip(
  struct bcm2711_hvs_s *hvs, const struct bcm2711_hvs_ops_s *ops)
{
  struct bcm2711_hvs_config_s config = make_config();
  struct bcm2711_hvs_framebuffer_s first =
    make_framebuffer(BCM2711_HVS_FORMAT_XRGB8888);
  struct bcm2711_hvs_framebuffer_s second = first;
  struct bcm2711_hvs_framebuffer_s bad = first;
  struct bcm2711_hvs_status_s status;
  const uint32_t first_slot = 32u;
  const uint32_t second_slot = 64u;
  unsigned int writes;

  second.dma_address = UINT32_C(0x200000);
  config.dlist_dword = first_slot;
  reset_model();
  g_regs[DISPLACT0 / 4u] = first_slot;
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  assert(bcm2711_hvs_prepare_flip(hvs, &second, second_slot) == -EBUSY);
  assert(bcm2711_hvs_start(hvs, &first) == 0);
  assert(hvs->active_dlist_dword == first_slot &&
         g_regs[DISPLACT0 / 4u] == first_slot);

  bad = second;
  bad.dma_address = 1u;
  assert(bcm2711_hvs_prepare_flip(hvs, &bad, second_slot) == -EINVAL);
  bad = second;
  bad.width /= 2u;
  bad.stride = bad.width * 4u;
  assert(bcm2711_hvs_prepare_flip(hvs, &bad, second_slot) == -EINVAL);
  assert(bcm2711_hvs_prepare_flip(hvs, &second, first_slot) == -EINVAL);
  assert(bcm2711_hvs_prepare_flip(hvs, &second, first_slot + 1u) ==
         -EINVAL);
  writes = g_writes;
  assert(bcm2711_hvs_prepare_flip(hvs, &second, second_slot) == 0);
  assert(hvs->flip_pending && !hvs->flip_committed);
  assert(g_writes == writes + BCM2711_HVS_PLANE_DLIST_DWORDS);
  assert(g_regs[DISPLIST0 / 4u] == first_slot &&
         g_regs[DISPLACT0 / 4u] == first_slot &&
         hvs->framebuffer.dma_address == first.dma_address &&
         hvs->flip_sequence == 0u);
  assert(bcm2711_hvs_get_status(hvs, &status) == 0 &&
         status.flip_pending && !status.flip_committed &&
         status.active_dlist_dword == first_slot &&
         status.flip_sequence == 0u);

  assert(bcm2711_hvs_commit_flip(hvs) == 0);
  assert(hvs->flip_committed &&
         g_regs[DISPLIST0 / 4u] == second_slot &&
         g_regs[DISPLACT0 / 4u] == first_slot);
  assert(bcm2711_hvs_abort_flip(hvs) == -EBUSY);
  assert(bcm2711_hvs_commit_flip(hvs) == -EBUSY);
  assert(bcm2711_hvs_complete_flip(hvs) == -EAGAIN);
  assert(hvs->flip_pending && hvs->flip_committed &&
         hvs->framebuffer.dma_address == first.dma_address);
  g_regs[DISPLACT0 / 4u] = second_slot;
  assert(bcm2711_hvs_complete_flip(hvs) == 0);
  assert(!hvs->flip_pending && !hvs->flip_committed &&
         hvs->active_dlist_dword == second_slot &&
         hvs->framebuffer.dma_address == second.dma_address &&
         hvs->flip_sequence == 1u);
  assert(bcm2711_hvs_get_status(hvs, &status) == 0 &&
         !status.flip_pending && !status.flip_committed &&
         status.active_dlist_dword == second_slot &&
         status.dma_address == second.dma_address &&
         status.flip_sequence == 1u);

  assert(bcm2711_hvs_prepare_flip(hvs, &first, first_slot) == 0);
  assert(bcm2711_hvs_abort_flip(hvs) == 0);
  assert(!hvs->flip_pending && g_regs[DISPLIST0 / 4u] == second_slot &&
         hvs->framebuffer.dma_address == second.dma_address);

  assert(bcm2711_hvs_prepare_flip(hvs, &first, first_slot) == 0);
  g_fail_write = g_writes + 1u;
  assert(bcm2711_hvs_commit_flip(hvs) == -EIO);
  assert(hvs->fault && hvs->flip_pending && hvs->flip_committed);
  assert(bcm2711_hvs_abort_flip(hvs) == -EUCLEAN);
  assert(bcm2711_hvs_stop(hvs) == -EUCLEAN);
  g_fail_write = 0u;
  assert(bcm2711_hvs_recover_close(hvs) == 0);
  assert(!hvs->active && !hvs->flip_pending && !hvs->flip_committed &&
         g_regs[DISPLIST0 / 4u] == 0u);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);

  reset_model();
  g_regs[DISPLACT0 / 4u] = first_slot;
  assert(bcm2711_hvs_initialize(hvs, ops, BASE, &config) == 0);
  assert(bcm2711_hvs_start(hvs, &first) == 0);
  assert(bcm2711_hvs_prepare_flip(hvs, &second, second_slot) == 0);
  assert(bcm2711_hvs_commit_flip(hvs) == 0);
  g_fail_read = g_reads + 1u;
  assert(bcm2711_hvs_complete_flip(hvs) == -EIO);
  assert(hvs->fault && hvs->flip_pending && hvs->flip_committed);
  g_fail_read = 0u;
  assert(bcm2711_hvs_recover_close(hvs) == 0);
  assert(bcm2711_hvs_uninitialize(hvs) == 0);
}

static void test_output_routing(void)
{
  static const struct
  {
    enum bcm2711_hvs_output_e output;
    uint32_t channel;
    uint32_t dsp3;
    uint32_t eoln;
    uint32_t dither;
  } cases[] =
  {
    { BCM2711_HVS_OUTPUT_0, 0u, 3u, 3u, 3u },
    { BCM2711_HVS_OUTPUT_1, 1u, 3u, 3u, 3u },
    { BCM2711_HVS_OUTPUT_3, 2u, 2u, 3u, 3u },
    { BCM2711_HVS_OUTPUT_4, 1u, 3u, 1u, 3u },
    { BCM2711_HVS_OUTPUT_5, 0u, 3u, 3u, 0u }
  };
  struct bcm2711_hvs_ops_s ops = make_ops();
  struct bcm2711_hvs_framebuffer_s framebuffer =
    make_framebuffer(BCM2711_HVS_FORMAT_XRGB8888);
  struct bcm2711_hvs_config_s config;
  struct bcm2711_hvs_s hvs;
  unsigned int index;

  for (index = 0; index < sizeof(cases) / sizeof(cases[0]); index++)
    {
      reset_model();
      g_regs[DISPCTRL / 4u] = UINT32_C(0x00080000);
      g_regs[DISPEOLN / 4u] = UINT32_C(0x00000001);
      g_regs[DISPDITHER / 4u] = UINT32_C(0x00000002);
      config.channel = cases[index].channel;
      config.dlist_dword = 32u;
      config.output = cases[index].output;
      memset(&hvs, 0, sizeof(hvs));
      assert(bcm2711_hvs_initialize(&hvs, &ops, BASE, &config) == 0);
      assert(bcm2711_hvs_start(&hvs, &framebuffer) == 0);
      assert(((g_regs[DISPCTRL / 4u] >> 18) & 3u) ==
             cases[index].dsp3);
      assert((g_regs[DISPEOLN / 4u] >> 30) == cases[index].eoln);
      assert((g_regs[DISPDITHER / 4u] >> 30) == cases[index].dither);
      assert(bcm2711_hvs_stop(&hvs) == 0);
      assert(g_regs[DISPCTRL / 4u] == UINT32_C(0x00080000));
      assert(g_regs[DISPEOLN / 4u] == UINT32_C(0x00000001));
      assert(g_regs[DISPDITHER / 4u] == UINT32_C(0x00000002));
      assert(bcm2711_hvs_uninitialize(&hvs) == 0);
    }

  config.channel = 1u;
  config.dlist_dword = 32u;
  config.output = BCM2711_HVS_OUTPUT_0;
  memset(&hvs, 0, sizeof(hvs));
  assert(bcm2711_hvs_initialize(&hvs, &ops, BASE, &config) == -EINVAL);
  config.channel = 0u;
  config.output = BCM2711_HVS_OUTPUT_1;
  assert(bcm2711_hvs_initialize(&hvs, &ops, BASE, &config) == -EINVAL);
  config.channel = 0u;
  config.output = (enum bcm2711_hvs_output_e)2;
  assert(bcm2711_hvs_initialize(&hvs, &ops, BASE, &config) == -EINVAL);
}

int main(void)
{
  struct bcm2711_hvs_ops_s ops = make_ops();
  struct bcm2711_hvs_s hvs;

  memset(&hvs, 0, sizeof(hvs));
  reset_model();
  test_initialize_validation(&ops);

  reset_model();
  test_framebuffer_validation(&hvs, &ops);

  reset_model();
  test_busy_channels(&hvs, &ops);

  test_exact_programming(&hvs, &ops, BCM2711_HVS_FORMAT_XRGB8888);
  test_exact_programming(&hvs, &ops, BCM2711_HVS_FORMAT_ARGB8888);
  test_fault_recovery(&hvs, &ops);
  test_page_flip(&hvs, &ops);
  test_output_routing();
  puts("BCM2711 HVS5 core tests passed.");
  return 0;
}
