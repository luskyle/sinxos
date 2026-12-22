/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_vec.h"

#define BASE UINT32_C(0xfec13000)
#define REGISTERS UINT32_C(0x1000)

#define WSE_RESET       0x0c0u
#define WSE_CONTROL     0x0c4u
#define SCHPH           0x108u
#define SOFT_RESET      0x10cu
#define CLMP0_START     0x144u
#define CLMP0_END       0x148u
#define FREQ3_2         0x180u
#define FREQ1_0         0x184u
#define CONFIG1         0x188u
#define CONFIG2         0x18cu
#define CONFIG3         0x1a0u
#define MASK0           0x204u
#define CFG             0x208u
#define DAC_TEST        0x20cu
#define DAC_CONFIG      0x210u
#define DAC_MISC        0x214u

#define CONFIG0         0x104u

#define DAC_CONFIG_2711 UINT32_C(0x61800000)
#define DAC_ON          ((UINT32_C(1) << 8) | UINT32_C(1))
#define DAC_POWERDOWN   ((UINT32_C(1) << 6) | (UINT32_C(1) << 5) | \
                         (UINT32_C(1) << 2) | (UINT32_C(1) << 1))

static uint32_t g_regs[REGISTERS / 4u];
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_barriers;
static unsigned int g_fail_read;
static unsigned int g_fail_write;
static unsigned int g_corrupt_after_write;
static uint32_t g_corrupt_offset;
static bool g_corrupt_armed;
static bool g_fail_read_positive;
static bool g_fail_write_positive;
static bool g_interrupt_context;
static uint32_t g_write_offsets[128];
static uint32_t g_write_values[128];

static const uint32_t g_persistent[] =
{
  WSE_CONTROL, SCHPH, CLMP0_START, CLMP0_END, FREQ3_2, FREQ1_0,
  CONFIG0, CONFIG1, CONFIG2, CONFIG3, MASK0, DAC_CONFIG, DAC_MISC, CFG
};

static uint32_t baseline(uint32_t offset)
{
  return UINT32_C(0x10000000) | (offset << 16) | UINT32_C(0x100);
}

bool up_interrupt_context(void)
{
  return g_interrupt_context;
}

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  assert(context == (void *)0x5678 && base == BASE && value != NULL &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS);
  g_reads++;
  if (g_fail_read != 0u && g_reads == g_fail_read)
    {
      return g_fail_read_positive ? 1 : -EIO;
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
  assert(context == (void *)0x5678 && base == BASE &&
         (offset & 3u) == 0u && offset + 4u <= REGISTERS);
  g_writes++;
  assert(g_writes <= sizeof(g_write_offsets) / sizeof(g_write_offsets[0]));
  g_write_offsets[g_writes - 1u] = offset;
  g_write_values[g_writes - 1u] = value;
  if (g_fail_write != 0u && g_writes == g_fail_write)
    {
      return g_fail_write_positive ? 1 : -EIO;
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
  assert(context == (void *)0x5678);
  g_barriers++;
}

static struct bcm2711_vec_ops_s make_ops(void)
{
  struct bcm2711_vec_ops_s ops =
  {
    mock_read, mock_write, mock_barrier, (void *)0x5678
  };

  return ops;
}

static struct bcm2711_vec_timing_s make_timing(
  enum bcm2711_vec_mode_e mode, bool interlaced)
{
  struct bcm2711_vec_timing_s timing;

  memset(&timing, 0, sizeof(timing));
  if (mode == BCM2711_VEC_PAL || mode == BCM2711_VEC_PAL_N ||
      mode == BCM2711_VEC_SECAM)
    {
      timing.hdisplay = 704u;
      timing.hsync_start = 720u;
      timing.hsync_end = 816u;
      timing.htotal = 864u;
      timing.vdisplay = 288u;
      timing.vsync_start = 289u;
      timing.vsync_end = 292u;
      timing.vtotal = 312u;
    }
  else
    {
      timing.hdisplay = 640u;
      timing.hsync_start = 656u;
      timing.hsync_end = 752u;
      timing.htotal = 858u;
      timing.vdisplay = 240u;
      timing.vsync_start = 241u;
      timing.vsync_end = 244u;
      timing.vtotal = 262u;
    }
  timing.interlaced = interlaced;
  return timing;
}

static void reset_model(void)
{
  unsigned int index;

  memset(g_regs, 0, sizeof(g_regs));
  for (index = 0; index < sizeof(g_persistent) / sizeof(g_persistent[0]);
       index++)
    {
      g_regs[g_persistent[index] / 4u] =
        baseline(g_persistent[index]);
    }
  g_regs[DAC_TEST / 4u] = UINT32_C(0x5a5a5a5a);
  g_reads = 0u;
  g_writes = 0u;
  g_barriers = 0u;
  g_fail_read = 0u;
  g_fail_write = 0u;
  g_corrupt_after_write = 0u;
  g_corrupt_offset = 0u;
  g_corrupt_armed = false;
  g_fail_read_positive = false;
  g_fail_write_positive = false;
  g_interrupt_context = false;
  memset(g_write_offsets, 0, sizeof(g_write_offsets));
  memset(g_write_values, 0, sizeof(g_write_values));
}

static void assert_baseline(void)
{
  unsigned int index;

  for (index = 0; index < sizeof(g_persistent) / sizeof(g_persistent[0]);
       index++)
    {
      assert(g_regs[g_persistent[index] / 4u] ==
             baseline(g_persistent[index]));
    }
  assert(g_regs[DAC_TEST / 4u] == UINT32_C(0x5a5a5a5a));
}

static void assert_write(unsigned int index, uint32_t offset, uint32_t value)
{
  assert(g_write_offsets[index] == offset);
  assert(g_write_values[index] == value);
}

static void test_initialize_and_validation(void)
{
  struct bcm2711_vec_ops_s ops = make_ops();
  struct bcm2711_vec_ops_s bad = ops;
  struct bcm2711_vec_s vec;
  struct bcm2711_vec_status_s status;
  struct bcm2711_vec_timing_s timing;
  enum bcm2711_vec_mode_e mode;

  reset_model();
  memset(&vec, 0, sizeof(vec));
  assert(bcm2711_vec_initialize(NULL, &ops, BASE) == -EINVAL);
  assert(bcm2711_vec_initialize(&vec, NULL, BASE) == -EINVAL);
  assert(bcm2711_vec_initialize(&vec, &ops, 0u) == -EINVAL);
  assert(bcm2711_vec_initialize(&vec, &ops, BASE + 1u) == -EINVAL);
  bad.read32 = NULL;
  assert(bcm2711_vec_initialize(&vec, &bad, BASE) == -EINVAL);
  bad = ops;
  bad.write32 = NULL;
  assert(bcm2711_vec_initialize(&vec, &bad, BASE) == -EINVAL);
  bad = ops;
  bad.barrier = NULL;
  assert(bcm2711_vec_initialize(&vec, &bad, BASE) == -EINVAL);
  bad = ops;
  bad.context = NULL;
  assert(bcm2711_vec_initialize(&vec, &bad, BASE) == 0);
  assert(vec.ready && vec.identity == &vec && !vec.configured &&
         !vec.active && !vec.fault);
  assert(bcm2711_vec_uninitialize(&vec) == 0);
  assert(!vec.ready && vec.identity == NULL);
  assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
  assert(bcm2711_vec_get_status(&vec, &status) == 0);
  assert(status.ready && !status.configured && !status.active &&
         !status.fault && status.last_error == 0);
  assert(bcm2711_vec_get_status(&vec, NULL) == -EINVAL);
  assert(bcm2711_vec_get_status(NULL, &status) == -EINVAL);
  assert(bcm2711_vec_initialize(&vec, &ops, BASE) == -EBUSY);
  assert(bcm2711_vec_uninitialize(&vec) == 0);
  assert(bcm2711_vec_uninitialize(&vec) == -ENODEV);
  assert(g_reads == 0u && g_writes == 0u && g_barriers == 0u);

  for (mode = BCM2711_VEC_NTSC; mode <= BCM2711_VEC_SECAM; mode++)
    {
      timing = make_timing(mode, false);
      assert(bcm2711_vec_validate_timing(mode, &timing) == 0);
      timing.interlaced = true;
      assert(bcm2711_vec_validate_timing(mode, &timing) == 0);
    }
  timing = make_timing(BCM2711_VEC_NTSC, false);
  assert(bcm2711_vec_validate_timing((enum bcm2711_vec_mode_e)-1,
                                     &timing) == -EINVAL);
  assert(bcm2711_vec_validate_timing(8u, &timing) == -EINVAL);
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, NULL) == -EINVAL);
  timing.htotal = 864u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_PAL, false);
  timing.htotal = 858u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_PAL, &timing) == -EINVAL);

  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.hdisplay = 0u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.hdisplay = 638u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.hsync_start = 639u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.hsync_end = timing.hsync_start;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.hsync_end = timing.htotal + 1u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.vdisplay = 0u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.vsync_start = timing.vdisplay;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.vsync_end = timing.vsync_start + 2u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.vtotal = timing.vsync_end + 3u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.vtotal = 263u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_NTSC, false);
  timing.vdisplay = 254u;
  timing.vsync_start = 255u;
  timing.vsync_end = 258u;
  timing.vtotal = 262u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_PAL, false);
  timing.vtotal = 313u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_PAL, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_PAL, false);
  timing.vtotal = timing.vsync_end + 1u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_PAL, &timing) == -EINVAL);
  timing = make_timing(BCM2711_VEC_PAL, false);
  timing.vdisplay = 306u;
  timing.vsync_start = 307u;
  timing.vsync_end = 310u;
  timing.vtotal = 312u;
  assert(bcm2711_vec_validate_timing(BCM2711_VEC_PAL, &timing) == -EINVAL);
  assert(g_reads == 0u && g_writes == 0u && g_barriers == 0u);
}

static void expected_profile(enum bcm2711_vec_mode_e mode,
                             uint32_t *config0, uint32_t *config1,
                             uint32_t *freq, bool *custom)
{
  *config1 = 7u << 10;
  *freq = 0u;
  *custom = false;
  switch (mode)
    {
      case BCM2711_VEC_NTSC:
        *config0 = (UINT32_C(1) << 6);
        break;
      case BCM2711_VEC_NTSC_443:
        *config0 = 0u;
        *config1 |= 1u;
        *freq = UINT32_C(0x2a098acb);
        *custom = true;
        break;
      case BCM2711_VEC_NTSC_J:
        *config0 = 0u;
        break;
      case BCM2711_VEC_PAL:
        *config0 = 1u;
        break;
      case BCM2711_VEC_PAL_60:
        *config0 = 2u;
        *config1 |= 1u;
        *freq = UINT32_C(0x2a098acb);
        *custom = true;
        break;
      case BCM2711_VEC_PAL_M:
        *config0 = 2u;
        break;
      case BCM2711_VEC_PAL_N:
        *config0 = 3u;
        break;
      default:
        assert(mode == BCM2711_VEC_SECAM);
        *config0 = UINT32_C(1) << 21;
        *freq = UINT32_C(0x29c71c72);
        *custom = true;
        break;
    }
}

static void test_exact_programming(enum bcm2711_vec_mode_e mode,
                                   bool interlaced)
{
  struct bcm2711_vec_ops_s ops = make_ops();
  struct bcm2711_vec_timing_s timing = make_timing(mode, interlaced);
  struct bcm2711_vec_status_s status;
  struct bcm2711_vec_s vec;
  uint32_t config0;
  uint32_t config1;
  uint32_t freq;
  uint32_t write;
  bool custom;

  expected_profile(mode, &config0, &config1, &freq, &custom);
  reset_model();
  memset(&vec, 0, sizeof(vec));
  assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
  assert(bcm2711_vec_start(&vec, mode, &timing) == 0);
  assert(g_reads == (custom ? 28u : 26u));
  assert(g_writes == (custom ? 16u : 14u));
  assert(g_barriers == g_writes);
  write = 0u;
  assert_write(write++, WSE_RESET, 1u);
  assert_write(write++, SOFT_RESET, 1u);
  assert_write(write++, WSE_CONTROL, 0u);
  assert_write(write++, SCHPH, UINT32_C(0x28));
  assert_write(write++, CLMP0_START, UINT32_C(0xac));
  assert_write(write++, CLMP0_END, UINT32_C(0xec));
  assert_write(write++, CONFIG2,
               UINT32_C(0x60) | (interlaced ? 0u : UINT32_C(0x8000)));
  assert_write(write++, CONFIG3, 0u);
  assert_write(write++, DAC_CONFIG, DAC_CONFIG_2711);
  assert_write(write++, MASK0, 0u);
  assert_write(write++, CONFIG0, config0);
  assert_write(write++, CONFIG1, config1);
  if (custom)
    {
      assert_write(write++, FREQ3_2, (freq >> 16) & UINT32_C(0xffff));
      assert_write(write++, FREQ1_0, freq & UINT32_C(0xffff));
    }
  assert_write(write++, DAC_MISC, DAC_ON);
  assert_write(write++, CFG, UINT32_C(1) << 3);
  assert(write == g_writes);
  assert(g_regs[CONFIG2 / 4u] ==
         (UINT32_C(0x60) | (interlaced ? 0u : UINT32_C(0x8000))));
  assert(g_regs[DAC_TEST / 4u] == UINT32_C(0x5a5a5a5a));
  assert(bcm2711_vec_get_status(&vec, &status) == 0);
  assert(status.ready && status.configured && status.active &&
         !status.fault && status.mode == mode &&
         status.htotal == timing.htotal && status.vtotal == timing.vtotal &&
         status.interlaced == interlaced && status.last_error == 0);

  g_reads = 0u;
  g_writes = 0u;
  g_barriers = 0u;
  assert(bcm2711_vec_start(&vec, mode, &timing) == -EBUSY);
  assert(g_reads == 0u && g_writes == 0u);
  assert(bcm2711_vec_stop(&vec) == 0);
  assert(g_writes == 16u && g_barriers == 16u);
  assert_write(0u, CFG, 0u);
  assert_write(1u, DAC_MISC, DAC_POWERDOWN);
  assert_baseline();
  assert(g_regs[WSE_RESET / 4u] == 1u);
  assert(g_regs[SOFT_RESET / 4u] == 1u);
  assert(bcm2711_vec_get_status(&vec, &status) == 0);
  assert(status.configured && !status.active && !status.fault);
  assert(bcm2711_vec_stop(&vec) == -ENODEV);
  assert(bcm2711_vec_uninitialize(&vec) == 0);
}

static void test_snapshot_rejections(void)
{
  static const uint32_t busy[] =
  {
    UINT32_C(1) << 3, UINT32_C(1) << 1
  };
  struct bcm2711_vec_ops_s ops = make_ops();
  struct bcm2711_vec_timing_s timing =
    make_timing(BCM2711_VEC_NTSC, false);
  struct bcm2711_vec_s vec;
  unsigned int index;

  for (index = 0; index < sizeof(busy) / sizeof(busy[0]); index++)
    {
      reset_model();
      g_regs[CFG / 4u] = busy[index];
      memset(&vec, 0, sizeof(vec));
      assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
      assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) ==
             -EBUSY);
      assert(!vec.active && !vec.fault && !vec.configured &&
             g_writes == 0u && g_barriers == 0u);
      assert(bcm2711_vec_uninitialize(&vec) == 0);
    }

  reset_model();
  g_regs[SCHPH / 4u] = UINT32_MAX;
  memset(&vec, 0, sizeof(vec));
  assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
  assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) == -EIO);
  assert(!vec.active && !vec.fault && g_writes == 0u);
  assert(bcm2711_vec_uninitialize(&vec) == 0);

  for (index = 1u; index <= 14u; index++)
    {
      reset_model();
      memset(&vec, 0, sizeof(vec));
      assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
      g_fail_read = index;
      g_fail_read_positive = index == 1u;
      assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) == -EIO);
      assert(!vec.active && !vec.fault && g_writes == 0u);
      g_fail_read = 0u;
      assert(bcm2711_vec_uninitialize(&vec) == 0);
    }
}

static void test_fault_recovery(void)
{
  struct bcm2711_vec_ops_s ops = make_ops();
  struct bcm2711_vec_timing_s timing =
    make_timing(BCM2711_VEC_NTSC, false);
  struct bcm2711_vec_s vec;
  unsigned int start_writes = 14u;
  unsigned int stop_writes = 16u;
  unsigned int index;

  for (index = 1u; index <= start_writes; index++)
    {
      reset_model();
      memset(&vec, 0, sizeof(vec));
      assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
      g_fail_write = index;
      g_fail_write_positive = index == 1u;
      assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) == -EIO);
      assert(vec.configured && vec.active && vec.fault &&
             vec.last_error == -EIO);
      assert(bcm2711_vec_stop(&vec) == -EUCLEAN);
      assert(bcm2711_vec_uninitialize(&vec) == -EBUSY);
      assert(g_writes == index);
      g_fail_write = 0u;
      assert(bcm2711_vec_recover_close(&vec) == 0);
      assert(!vec.active && !vec.fault && vec.last_error == 0);
      assert_baseline();
      assert(bcm2711_vec_uninitialize(&vec) == 0);
    }

  for (index = 3u; index <= start_writes; index++)
    {
      reset_model();
      memset(&vec, 0, sizeof(vec));
      assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
      g_corrupt_after_write = index;
      assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) ==
             -EUCLEAN);
      assert(vec.active && vec.fault && vec.last_error == -EUCLEAN);
      g_corrupt_after_write = 0u;
      g_corrupt_armed = false;
      assert(bcm2711_vec_recover_close(&vec) == 0);
      assert_baseline();
      assert(bcm2711_vec_uninitialize(&vec) == 0);
    }

  for (index = 1u; index <= stop_writes; index++)
    {
      reset_model();
      memset(&vec, 0, sizeof(vec));
      assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
      assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) == 0);
      g_fail_write = g_writes + index;
      g_fail_write_positive = index == 1u;
      assert(bcm2711_vec_stop(&vec) == -EIO);
      assert(vec.active && vec.fault && vec.last_error == -EIO);
      g_fail_write = 0u;
      assert(bcm2711_vec_recover_close(&vec) == 0);
      assert(!vec.active && !vec.fault);
      assert_baseline();
      assert(bcm2711_vec_uninitialize(&vec) == 0);
    }

  reset_model();
  memset(&vec, 0, sizeof(vec));
  assert(bcm2711_vec_initialize(&vec, &ops, BASE) == 0);
  assert(bcm2711_vec_recover_close(&vec) == 0);
  assert(g_reads == 0u && g_writes == 0u);
  g_interrupt_context = true;
  assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) == -EPERM);
  assert(g_reads == 0u && g_writes == 0u);
  g_interrupt_context = false;
  assert(bcm2711_vec_start(&vec, BCM2711_VEC_NTSC, &timing) == 0);
  g_reads = 0u;
  g_writes = 0u;
  g_barriers = 0u;
  g_interrupt_context = true;
  assert(bcm2711_vec_stop(&vec) == -EPERM);
  assert(bcm2711_vec_recover_close(&vec) == -EPERM);
  assert(g_reads == 0u && g_writes == 0u && g_barriers == 0u);
  assert(g_regs[CFG / 4u] == (UINT32_C(1) << 3));
  g_interrupt_context = false;
  assert(bcm2711_vec_recover_close(&vec) == 0);
  assert_baseline();
  assert(bcm2711_vec_uninitialize(&vec) == 0);
}

int main(void)
{
  enum bcm2711_vec_mode_e mode;
  unsigned int interlaced;

  test_initialize_and_validation();
  for (mode = BCM2711_VEC_NTSC; mode <= BCM2711_VEC_SECAM; mode++)
    {
      for (interlaced = 0u; interlaced < 2u; interlaced++)
        {
          test_exact_programming(mode, interlaced != 0u);
        }
    }
  test_snapshot_rejections();
  test_fault_recovery();
  puts("test_vec: PASS");
  return 0;
}
