/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_pixelvalve.h"

#define BASE UINT32_C(0xfe206000)
#define REGISTERS 0x100u
#define CONTROL 0x00u
#define V_CONTROL 0x04u
#define VSYNCD_EVEN 0x08u
#define HORZA 0x0cu
#define HORZB 0x10u
#define VERTA 0x14u
#define VERTB 0x18u
#define VERTA_EVEN 0x1cu
#define VERTB_EVEN 0x20u
#define HACT_ACT 0x30u
#define MUX_CFG 0x34u

static uint32_t g_regs[REGISTERS / 4u];
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_delays;
static unsigned int g_skip_write;
static unsigned int g_fail_read;
static unsigned int g_corrupt_after_write;
static uint32_t g_corrupt_offset;
static bool g_corrupt_armed;
static bool g_fail_delay;

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  assert(context == (void *)0x2345 && base == BASE && value != NULL &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS);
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
  assert(context == (void *)0x2345 && base == BASE &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS);
  g_writes++;
  if (g_skip_write != 0u && g_writes == g_skip_write)
    {
      return 0;
    }
  if (offset == CONTROL)
    {
      value &= ~(UINT32_C(1) << 1);
    }
  g_regs[offset / 4u] = value;
  if (g_corrupt_after_write != 0u && g_writes == g_corrupt_after_write)
    {
      g_corrupt_armed = true;
      g_corrupt_offset = offset;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  assert(context == (void *)0x2345);
}

static int mock_delay(void *context, unsigned int microseconds)
{
  assert(context == (void *)0x2345 && microseconds == 20000u);
  g_delays++;
  return g_fail_delay ? -EIO : 0;
}

static struct bcm2711_pixelvalve_ops_s make_ops(void)
{
  struct bcm2711_pixelvalve_ops_s ops =
  {
    mock_read, mock_write, mock_barrier, mock_delay, (void *)0x2345
  };

  return ops;
}

static struct bcm2711_pixelvalve_config_s make_config(
  enum bcm2711_pixelvalve_variant_e variant, bool double_clock)
{
  struct bcm2711_pixelvalve_config_s config = { variant, double_clock };

  return config;
}

static struct bcm2711_pixelvalve_timing_s make_timing(void)
{
  struct bcm2711_pixelvalve_timing_s timing =
  {
    640u, 656u, 752u, 800u, 480u, 490u, 492u, 525u, false
  };

  return timing;
}

static void reset_model(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_reads = 0u;
  g_writes = 0u;
  g_delays = 0u;
  g_skip_write = 0u;
  g_fail_read = 0u;
  g_corrupt_after_write = 0u;
  g_corrupt_offset = 0u;
  g_corrupt_armed = false;
  g_fail_delay = false;
}

static void test_initialize_and_timing_validation(void)
{
  struct bcm2711_pixelvalve_ops_s ops = make_ops();
  struct bcm2711_pixelvalve_config_s config =
    make_config(BCM2711_PIXELVALVE_DSI0, false);
  struct bcm2711_pixelvalve_config_s bad_config;
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct bcm2711_pixelvalve_timing_s bad;
  struct bcm2711_pixelvalve_s pv;

  reset_model();
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(NULL, &ops, BASE, &config) ==
         -EINVAL);
  assert(bcm2711_pixelvalve_initialize(&pv, NULL, BASE, &config) ==
         -EINVAL);
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, 0u, &config) == -EINVAL);
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE + 1u, &config) ==
         -EINVAL);
  bad_config = config;
  bad_config.variant = (enum bcm2711_pixelvalve_variant_e)5;
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &bad_config) ==
         -EINVAL);
  bad_config = config;
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &bad_config) == 0);
  assert(pv.identity == &pv && pv.ready && !pv.active && !pv.fault &&
         g_reads == 0u && g_writes == 0u && g_delays == 0u);
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) ==
         -EBUSY);
  assert(bcm2711_pixelvalve_validate_timing(&config, &timing) == 0);
  bad = timing;
  bad.hdisplay = 0u;
  assert(bcm2711_pixelvalve_validate_timing(&config, &bad) == -EINVAL);
  bad = timing;
  bad.hsync_start = bad.hdisplay - 1u;
  assert(bcm2711_pixelvalve_validate_timing(&config, &bad) == -EINVAL);
  bad = timing;
  bad.hsync_end = bad.hsync_start;
  assert(bcm2711_pixelvalve_validate_timing(&config, &bad) == -EINVAL);
  bad = timing;
  bad.htotal = bad.hsync_end - 1u;
  assert(bcm2711_pixelvalve_validate_timing(&config, &bad) == -EINVAL);
  bad = timing;
  bad.hdisplay = 40000u;
  bad.hsync_start = 40001u;
  bad.hsync_end = 40002u;
  bad.htotal = 40003u;
  config.double_clock = true;
  assert(bcm2711_pixelvalve_validate_timing(&config, &bad) == -ERANGE);
  config = make_config(BCM2711_PIXELVALVE_DSI0, false);
  bad = timing;
  bad.vdisplay = 0u;
  assert(bcm2711_pixelvalve_validate_timing(&config, &bad) == -EINVAL);
  bad = timing;
  bad.vdisplay = 1u;
  bad.vsync_start = 65537u;
  bad.vsync_end = 65538u;
  bad.vtotal = 65539u;
  assert(bcm2711_pixelvalve_validate_timing(&config, &bad) == -ERANGE);
  assert(g_reads == 0u && g_writes == 0u);
  assert(bcm2711_pixelvalve_uninitialize(&pv) == 0);
}

static void check_extended_case(
  enum bcm2711_pixelvalve_variant_e variant, bool double_clock,
  const struct bcm2711_pixelvalve_timing_s *timing,
  uint32_t expected_horza, uint32_t expected_horzb,
  uint32_t expected_vcontrol, uint32_t expected_vsyncd_even,
  uint32_t expected_verta, uint32_t expected_vertb,
  uint32_t expected_verta_even, uint32_t expected_vertb_even,
  uint32_t expected_control)
{
  struct bcm2711_pixelvalve_ops_s ops = make_ops();
  struct bcm2711_pixelvalve_config_s config =
    make_config(variant, double_clock);
  struct bcm2711_pixelvalve_s pv;
  uint32_t baseline_control = UINT32_C(0x12345678);

  reset_model();
  g_regs[CONTROL / 4u] = baseline_control;
  g_regs[V_CONTROL / 4u] = 0x2u;
  g_regs[VSYNCD_EVEN / 4u] = UINT32_C(0x11);
  g_regs[HORZA / 4u] = UINT32_C(0x11112222);
  g_regs[HORZB / 4u] = UINT32_C(0x33334444);
  g_regs[VERTA / 4u] = UINT32_C(0x55556666);
  g_regs[VERTB / 4u] = UINT32_C(0x77778888);
  g_regs[VERTA_EVEN / 4u] = UINT32_C(0xaaaa);
  g_regs[VERTB_EVEN / 4u] = UINT32_C(0xbbbb);
  g_regs[HACT_ACT / 4u] = UINT32_C(0xdeadbeef);
  g_regs[MUX_CFG / 4u] = UINT32_C(0xaa);
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  assert(bcm2711_pixelvalve_start(&pv, timing) == 0);
  assert(g_regs[HORZA / 4u] == expected_horza &&
         g_regs[HORZB / 4u] == expected_horzb &&
         g_regs[V_CONTROL / 4u] == (expected_vcontrol | 1u) &&
         g_regs[VSYNCD_EVEN / 4u] == expected_vsyncd_even &&
         g_regs[VERTA / 4u] == expected_verta &&
         g_regs[VERTB / 4u] == expected_vertb &&
         g_regs[VERTA_EVEN / 4u] == expected_verta_even &&
         g_regs[VERTB_EVEN / 4u] == expected_vertb_even &&
         g_regs[HACT_ACT / 4u] == UINT32_C(0xdeadbeef) &&
         g_regs[MUX_CFG / 4u] == (8u << 2) &&
         g_regs[CONTROL / 4u] == (expected_control | 1u));
  assert(bcm2711_pixelvalve_stop(&pv) == 0);
  assert(g_regs[CONTROL / 4u] == baseline_control &&
         g_regs[V_CONTROL / 4u] == 0x2u &&
         g_regs[VERTA_EVEN / 4u] == UINT32_C(0xaaaa) &&
         g_regs[VERTB_EVEN / 4u] == UINT32_C(0xbbbb) &&
         g_regs[HACT_ACT / 4u] == UINT32_C(0xdeadbeef));
}

static void test_extended_profiles(void)
{
  struct bcm2711_pixelvalve_ops_s ops = make_ops();
  struct bcm2711_pixelvalve_config_s config;
  struct bcm2711_pixelvalve_s pv;
  struct bcm2711_pixelvalve_timing_s timing =
  {
    1920u, 2008u, 2044u, 2200u, 1080u, 1084u, 1086u, 1125u, false
  };
  uint32_t flags = (UINT32_C(1) << 14) | (UINT32_C(1) << 13) |
                   (UINT32_C(1) << 12);

  check_extended_case(
    BCM2711_PIXELVALVE_HDMI0, false, &timing,
    (78u << 16) | 18u, (44u << 16) | 960u, 0x2u, 0u,
    (39u << 16) | 2u, (4u << 16) | 1080u,
    UINT32_C(0xaaaa), UINT32_C(0xbbbb),
    flags | (3u << 25) | (46u << 15) | (1u << 2));
  check_extended_case(
    BCM2711_PIXELVALVE_HDMI1, false, &timing,
    (78u << 16) | 18u, (44u << 16) | 960u, 0x2u, 0u,
    (39u << 16) | 2u, (4u << 16) | 1080u,
    UINT32_C(0xaaaa), UINT32_C(0xbbbb),
    flags | (32u << 15) | (1u << 2));

  timing = (struct bcm2711_pixelvalve_timing_s)
  {
    1920u, 2008u, 2044u, 2200u, 1080u, 1084u, 1086u, 1125u, true
  };
  check_extended_case(
    BCM2711_PIXELVALVE_HDMI0, false, &timing,
    (78u << 16) | 18u, (44u << 16) | 960u,
    0x2u | (1u << 4) | (550u << 6), 0u,
    (39u << 16) | 2u, (4u << 16) | 1080u,
    (40u << 16) | 2u, (4u << 16) | 1080u,
    flags | (3u << 25) | (46u << 15) | (1u << 2));

  timing = (struct bcm2711_pixelvalve_timing_s)
  {
    720u, 736u, 800u, 858u, 480u, 489u, 491u, 525u, false
  };
  check_extended_case(
    BCM2711_PIXELVALVE_VEC, true, &timing,
    (116u << 16) | 128u, (32u << 16) | 1440u, 0x2u, 0u,
    (34u << 16) | 2u, (9u << 16) | 480u,
    UINT32_C(0xaaaa), UINT32_C(0xbbbb),
    flags | (46u << 15) | (1u << 4) | (2u << 2));
  timing.interlaced = true;
  timing.vtotal = 525u;
  timing.vsync_start = 489u;
  timing.vsync_end = 491u;
  check_extended_case(
    BCM2711_PIXELVALVE_VEC, false, &timing,
    (58u << 16) | 64u, (16u << 16) | 720u,
    0x2u | (1u << 4) | (1u << 5), 429u,
    (34u << 16) | 2u, (9u << 16) | 480u,
    (34u << 16) | 2u, (10u << 16) | 480u,
    flags | (46u << 15) | (2u << 2));

  config = make_config(BCM2711_PIXELVALVE_HDMI0, true);
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) ==
         -EINVAL);
}

static void test_exact_programming_and_stop(
  enum bcm2711_pixelvalve_variant_e variant, bool double_clock)
{
  struct bcm2711_pixelvalve_ops_s ops = make_ops();
  struct bcm2711_pixelvalve_config_s config =
    make_config(variant, double_clock);
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct bcm2711_pixelvalve_status_s status;
  struct bcm2711_pixelvalve_s pv;
  uint32_t control;
  uint32_t factor = double_clock ? 2u : 1u;
  unsigned int stop_write;

  reset_model();
  g_regs[CONTROL / 4u] = UINT32_C(0x12345678);
  g_regs[V_CONTROL / 4u] = UINT32_C(0x0000000a);
  g_regs[VSYNCD_EVEN / 4u] = UINT32_C(0x11);
  g_regs[HORZA / 4u] = UINT32_C(0x11112222);
  g_regs[HORZB / 4u] = UINT32_C(0x33334444);
  g_regs[VERTA / 4u] = UINT32_C(0x55556666);
  g_regs[VERTB / 4u] = UINT32_C(0x77778888);
  g_regs[HACT_ACT / 4u] = UINT32_C(0x99);
  g_regs[MUX_CFG / 4u] = UINT32_C(0xaa);
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  assert(bcm2711_pixelvalve_start(&pv, &timing) == 0);
  assert(pv.active && !pv.fault && g_delays == 0u);
  assert(g_regs[HORZA / 4u] ==
         ((((timing.htotal - timing.hsync_end) * factor) << 16) |
          ((timing.hsync_end - timing.hsync_start) * factor)));
  assert(g_regs[HORZB / 4u] ==
         ((((timing.hsync_start - timing.hdisplay) * factor) << 16) |
          (timing.hdisplay * factor)));
  assert(g_regs[V_CONTROL / 4u] ==
         ((UINT32_C(1) << 3) | (UINT32_C(1) << 1) | 1u));
  assert(g_regs[VSYNCD_EVEN / 4u] == 0u);
  assert(g_regs[VERTA / 4u] ==
         (((timing.vtotal - timing.vsync_end) << 16) |
          (timing.vsync_end - timing.vsync_start)));
  assert(g_regs[VERTB / 4u] ==
         (((timing.vsync_start - timing.vdisplay) << 16) |
          timing.vdisplay));
  assert(g_regs[HACT_ACT / 4u] == timing.hdisplay * factor);
  assert(g_regs[MUX_CFG / 4u] == (8u << 2));
  control = (46u << 15) |
            ((variant == BCM2711_PIXELVALVE_DSI1 ? 4u : 0u) << 21) |
            ((double_clock ? 1u : 0u) << 4) |
            (UINT32_C(1) << 14) | (UINT32_C(1) << 13) |
            (UINT32_C(1) << 12) | UINT32_C(1);
  assert(g_regs[CONTROL / 4u] == control);
  assert(bcm2711_pixelvalve_get_status(&pv, &status) == 0 && status.ready &&
         status.active && !status.fault && status.variant == variant &&
         status.double_clock == double_clock &&
         status.hdisplay == timing.hdisplay &&
         status.vdisplay == timing.vdisplay);
  assert(bcm2711_pixelvalve_start(&pv, &timing) == -EBUSY);
  assert(bcm2711_pixelvalve_uninitialize(&pv) == -EBUSY);

  stop_write = g_writes;
  assert(bcm2711_pixelvalve_stop(&pv) == 0);
  assert(g_delays == 1u && !pv.active && !pv.fault);
  assert(g_regs[CONTROL / 4u] == UINT32_C(0x12345678));
  assert(g_regs[V_CONTROL / 4u] == UINT32_C(0x0000000a));
  assert(g_regs[VSYNCD_EVEN / 4u] == UINT32_C(0x11));
  assert(g_regs[HORZA / 4u] == UINT32_C(0x11112222));
  assert(g_regs[HORZB / 4u] == UINT32_C(0x33334444));
  assert(g_regs[VERTA / 4u] == UINT32_C(0x55556666));
  assert(g_regs[VERTB / 4u] == UINT32_C(0x77778888));
  assert(g_regs[HACT_ACT / 4u] == UINT32_C(0x99));
  assert(g_regs[MUX_CFG / 4u] == UINT32_C(0xaa));
  assert(g_writes > stop_write);
  assert(bcm2711_pixelvalve_stop(&pv) == -ENODEV);
  assert(bcm2711_pixelvalve_uninitialize(&pv) == 0);
}

static void test_busy_and_preflight_failures(void)
{
  struct bcm2711_pixelvalve_ops_s ops = make_ops();
  struct bcm2711_pixelvalve_config_s config =
    make_config(BCM2711_PIXELVALVE_DSI0, false);
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct bcm2711_pixelvalve_s pv;

  reset_model();
  g_regs[CONTROL / 4u] = 1u;
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  assert(bcm2711_pixelvalve_start(&pv, &timing) == -EBUSY);
  assert(!pv.active && !pv.fault && g_writes == 0u);

  reset_model();
  g_regs[V_CONTROL / 4u] = 1u;
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  assert(bcm2711_pixelvalve_start(&pv, &timing) == -EBUSY);
  assert(!pv.active && !pv.fault && g_writes == 0u);

  reset_model();
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  g_fail_read = 1u;
  assert(bcm2711_pixelvalve_start(&pv, &timing) == -EIO);
  assert(!pv.active && !pv.fault && g_writes == 0u);
}

static void test_program_delay_and_recovery_failures(void)
{
  struct bcm2711_pixelvalve_ops_s ops = make_ops();
  struct bcm2711_pixelvalve_config_s config =
    make_config(BCM2711_PIXELVALVE_DSI1, false);
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct bcm2711_pixelvalve_s pv;
  uint32_t baseline = UINT32_C(0x12345678);

  reset_model();
  g_regs[CONTROL / 4u] = baseline;
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  g_skip_write = 5u;
  assert(bcm2711_pixelvalve_start(&pv, &timing) == -EUCLEAN);
  assert(pv.active && pv.fault && pv.last_error == -EUCLEAN);
  g_skip_write = 0u;
  assert(bcm2711_pixelvalve_recover_close(&pv) == 0);
  assert(!pv.active && !pv.fault && g_delays == 1u &&
         g_regs[CONTROL / 4u] == baseline);

  reset_model();
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  g_corrupt_after_write = 7u;
  assert(bcm2711_pixelvalve_start(&pv, &timing) == -EUCLEAN);
  assert(pv.active && pv.fault);
  g_corrupt_after_write = 0u;
  g_corrupt_armed = false;
  assert(bcm2711_pixelvalve_recover_close(&pv) == 0);

  reset_model();
  g_regs[CONTROL / 4u] = baseline;
  memset(&pv, 0, sizeof(pv));
  assert(bcm2711_pixelvalve_initialize(&pv, &ops, BASE, &config) == 0);
  assert(bcm2711_pixelvalve_start(&pv, &timing) == 0);
  g_fail_delay = true;
  assert(bcm2711_pixelvalve_stop(&pv) == -EIO);
  assert(pv.active && pv.fault && g_delays == 1u &&
         (g_regs[V_CONTROL / 4u] & 1u) == 0u);
  assert(bcm2711_pixelvalve_recover_close(&pv) == -EIO);
  assert(pv.active && pv.fault && g_delays == 2u);
  g_fail_delay = false;
  assert(bcm2711_pixelvalve_recover_close(&pv) == 0);
  assert(!pv.active && !pv.fault && g_delays == 3u &&
         g_regs[CONTROL / 4u] == baseline);
}

int main(void)
{
  reset_model();
  test_initialize_and_timing_validation();
  test_extended_profiles();
  test_exact_programming_and_stop(BCM2711_PIXELVALVE_DSI0, false);
  test_exact_programming_and_stop(BCM2711_PIXELVALVE_DSI1, true);
  test_busy_and_preflight_failures();
  test_program_delay_and_recovery_failures();
  puts("BCM2711 PixelValve DSI timing tests passed.");
  return 0;
}
