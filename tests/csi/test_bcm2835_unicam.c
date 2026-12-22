// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arch.h"

#include "drivers/media/bcm2835_unicam.h"

#define REG_BASE 0x7e800000u
#define REG_SIZE 0x800u
#define CLOCK_BASE 0x7e802000u
#define CLOCK_SIZE 4u
#define MAX_OFFSET 0x400u
#define WORD_COUNT (MAX_OFFSET / 4u + 1u)
#define GATE_PASSWORD 0x5a000000u

static uint32_t g_regs[WORD_COUNT];
static uint32_t g_original[WORD_COUNT];
static uint32_t g_gate;
static uint32_t g_gate_original;
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_barriers;
static unsigned int g_relaxes;
static unsigned int g_scenarios;
static unsigned int g_expected_registers;
static unsigned int g_recorded_start_writes;
static bool g_in_interrupt;
static int g_fail_read_call;
static int g_fail_write_call;
static bool g_fail_write_applies;
static bool g_status_on_relax;
static uint32_t g_status_after_relax;
static uint32_t g_final_pointer;
static bool g_ignore_gate_writes;
static unsigned int g_gate_writes;

static const uint32_t g_snapshot_offsets[BCM2835_UNICAM_SNAPSHOT_COUNT - 1u] =
{
  0x000u, 0x008u, 0x00cu, 0x010u, 0x014u, 0x018u, 0x01cu, 0x020u,
  0x024u, 0x028u, 0x02cu, 0x120u, 0x128u, 0x118u, 0x100u, 0x10cu,
  0x108u, 0x110u, 0x114u, 0x400u
};

bool up_interrupt_context(void)
{
  return g_in_interrupt;
}

static void mock_reset(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_regs[0x000u / 4u] = 0x00100100u;
  g_regs[0x008u / 4u] = 0x00000120u;
  g_regs[0x00cu / 4u] = 0x00001234u;
  g_regs[0x010u / 4u] = 0x00000005u;
  g_regs[0x014u / 4u] = 0x00000101u;
  g_regs[0x018u / 4u] = 0x00000015u;
  g_regs[0x01cu / 4u] = 0x00000005u;
  g_regs[0x020u / 4u] = 0x00000000u;
  g_regs[0x024u / 4u] = 0x00000000u;
  g_regs[0x028u / 4u] = 0x00000101u;
  g_regs[0x02cu / 4u] = 0x00000010u;
  g_regs[0x100u / 4u] = 0x00000017u;
  g_regs[0x104u / 4u] = 0x00000000u;
  g_regs[0x108u / 4u] = 0x0000002au;
  g_regs[0x10cu / 4u] = 0x00000016u;
  g_regs[0x110u / 4u] = 0x10000000u;
  g_regs[0x114u / 4u] = 0x10001000u;
  g_regs[0x118u / 4u] = 0x000000a0u;
  g_regs[0x120u / 4u] = 0x00000123u;
  g_regs[0x128u / 4u] = 0x00000456u;
  g_regs[0x400u / 4u] = 0x00000001u;
  g_gate = 0x55u;
  memcpy(g_original, g_regs, sizeof(g_regs));
  g_gate_original = g_gate;
  g_reads = 0;
  g_writes = 0;
  g_barriers = 0;
  g_relaxes = 0;
  g_expected_registers = 0;
  g_in_interrupt = false;
  g_fail_read_call = 0;
  g_fail_write_call = 0;
  g_fail_write_applies = false;
  g_status_on_relax = true;
  g_status_after_relax = 3;
  g_final_pointer = 0x80000a00u;
  g_ignore_gate_writes = false;
  g_gate_writes = 0;
}

static int mock_read32(void *context, uintptr_t base, uint32_t offset,
                       uint32_t *value)
{
  (void)context;
  g_reads++;
  if (g_fail_read_call > 0 &&
      g_reads == (unsigned int)g_fail_read_call)
    {
      return -EIO;
    }
  if (value == NULL || (offset & 3u) != 0)
    {
      return -EINVAL;
    }
  if (base == CLOCK_BASE && offset == 0)
    {
      *value = g_gate;
      return 0;
    }
  if (base != REG_BASE || offset > MAX_OFFSET)
    {
      return -EINVAL;
    }
  *value = g_regs[offset / 4u];
  return 0;
}

static int mock_write32(void *context, uintptr_t base, uint32_t offset,
                        uint32_t value)
{
  bool fail;

  (void)context;
  g_writes++;
  fail = g_fail_write_call > 0 &&
         g_writes == (unsigned int)g_fail_write_call;
  if (fail && !g_fail_write_applies)
    {
      return -EIO;
    }
  if (base == CLOCK_BASE && offset == 0)
    {
      assert((value & 0xff000000u) == GATE_PASSWORD);
      g_gate_writes++;
      if (!g_ignore_gate_writes)
        {
          g_gate = value & 0xffffu;
        }
    }
  else
    {
      assert(base == REG_BASE && offset <= MAX_OFFSET && (offset & 3u) == 0);
      if (offset == 0x004u || offset == 0x104u)
        {
          g_regs[offset / 4u] &= ~value;
        }
      else
        {
          g_regs[offset / 4u] = value;
        }
    }
  return fail ? -EIO : 0;
}

static void mock_barrier(void *context)
{
  (void)context;
  g_barriers++;
}

static void mock_relax(void *context)
{
  (void)context;
  g_relaxes++;
  if (g_status_on_relax && g_relaxes >= g_status_after_relax)
    {
      g_regs[0x004u / 4u] = (1u << 15);
      g_regs[0x11cu / 4u] = g_final_pointer;
    }
}

static const struct bcm2835_unicam_ops_s g_ops =
{
  .read32 = mock_read32,
  .write32 = mock_write32,
  .barrier = mock_barrier,
  .relax = mock_relax
};

static struct bcm2835_unicam_capture_config_s default_config(void)
{
  return (struct bcm2835_unicam_capture_config_s)
    {
      .width = 640u,
      .height = 4u,
      .stride = 640u,
      .dma_address = 0x80000000u,
      .cpu_address = 0x80000000u,
      .data_lanes = 2u,
      .data_type = 0x2au,
      .unpack = BCM2835_UNICAM_UNPACK_10,
      .pack = BCM2835_UNICAM_PACK_16,
      .clock_continuous = false
    };
}

static void initialize_ok(struct bcm2835_unicam_s *session,
                          unsigned int maximum_lanes)
{
  int ret;

  memset(session, 0, sizeof(*session));
  ret = bcm2835_unicam_initialize(session, &g_ops, NULL,
                                  REG_BASE, REG_SIZE,
                                  CLOCK_BASE, CLOCK_SIZE,
                                  maximum_lanes);
  if (ret != 0)
    {
      fprintf(stderr, "unexpected initialize failure: %d\n", ret);
    }
  assert(ret == 0);
}

static void check_original_registers(void)
{
  unsigned int index;

  for (index = 0; index < sizeof(g_snapshot_offsets) /
                      sizeof(g_snapshot_offsets[0]); index++)
    {
      uint32_t offset = g_snapshot_offsets[index];

      assert(g_regs[offset / 4u] == g_original[offset / 4u]);
    }
  assert(g_gate == g_gate_original);
}

static void check_default_programmed(bool continuous)
{
  uint32_t lane_value = continuous ? 0x1du : 0x05u;

  assert(g_regs[0x000u / 4u] ==
         ((1u << 1) | (0xfu << 8) | (0x80u << 12) | (1u << 0)));
  assert(g_regs[0x008u / 4u] == 0x770u);
  assert(g_regs[0x00cu / 4u] == 0xe85u);
  assert(g_regs[0x010u / 4u] == lane_value);
  assert(g_regs[0x014u / 4u] == 0x602u);
  assert(g_regs[0x018u / 4u] == lane_value);
  assert(g_regs[0x01cu / 4u] == lane_value);
  assert(g_regs[0x020u / 4u] == 0);
  assert(g_regs[0x024u / 4u] == 0);
  assert(g_regs[0x028u / 4u] == 0x602u);
  assert(g_regs[0x02cu / 4u] == 0x80000301u);
  assert(g_regs[0x100u / 4u] == 0x00800027u);
  assert(g_regs[0x108u / 4u] == 0x2au);
  assert(g_regs[0x10cu / 4u] == 0x284u);
  assert(g_regs[0x110u / 4u] == 0x80000000u);
  assert(g_regs[0x114u / 4u] == 0x80000a00u);
  assert(g_regs[0x118u / 4u] == 640u);
  assert(g_regs[0x120u / 4u] == 0);
  assert(g_regs[0x128u / 4u] == 0);
  assert(g_regs[0x400u / 4u] == 0x241u);
  assert(g_gate == 0x15u);
}

static void expect_config_failure(struct bcm2835_unicam_s *session,
                                  struct bcm2835_unicam_capture_config_s c,
                                  int expected)
{
  unsigned int writes = g_writes;

  assert(bcm2835_unicam_start_capture(session, &c) == expected);
  assert(g_writes == writes);
  assert(!session->active && !session->owned && !session->fault);
  g_scenarios++;
}

static void test_initialize_and_validation(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_s sentinel;
  struct bcm2835_unicam_capture_config_s c;
  struct bcm2835_unicam_ops_s bad_ops = g_ops;
  unsigned int lanes;

  mock_reset();
  assert(bcm2835_unicam_initialize(NULL, &g_ops, NULL, REG_BASE, REG_SIZE,
                                   CLOCK_BASE, CLOCK_SIZE, 4) == -EINVAL);
  assert(bcm2835_unicam_initialize(&session, NULL, NULL, REG_BASE, REG_SIZE,
                                   CLOCK_BASE, CLOCK_SIZE, 4) == -EINVAL);
  bad_ops.relax = NULL;
  assert(bcm2835_unicam_initialize(&session, &bad_ops, NULL, REG_BASE,
                                   REG_SIZE, CLOCK_BASE, CLOCK_SIZE,
                                   4) == -EINVAL);
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, 0, REG_SIZE,
                                   CLOCK_BASE, CLOCK_SIZE, 4) == -EINVAL);
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE,
                                   0x403u, CLOCK_BASE, CLOCK_SIZE,
                                   4) == -EINVAL);
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE,
                                   REG_SIZE, 0, CLOCK_SIZE,
                                   4) == -EINVAL);
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE,
                                   REG_SIZE, CLOCK_BASE, 3, 4) == -EINVAL);
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE,
                                   REG_SIZE, CLOCK_BASE, CLOCK_SIZE,
                                   0) == -EINVAL);
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE,
                                   REG_SIZE, CLOCK_BASE, CLOCK_SIZE,
                                   5) == -EINVAL);

  initialize_ok(&session, 4);
  assert(session.ready && !session.active && !session.owned && !session.fault);
  assert(session.maximum_lanes == 4 && g_writes == 0);
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE,
                                   REG_SIZE, CLOCK_BASE, CLOCK_SIZE,
                                   4) == -EBUSY);
  assert(bcm2835_unicam_uninitialize(&session) == 0);
  assert(!session.ready && session.identity == NULL);

  g_regs[0x000u / 4u] |= 1u;
  memset(&sentinel, 0x6b, sizeof(sentinel));
  sentinel.identity = NULL;
  session = sentinel;
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE, REG_SIZE,
                                   CLOCK_BASE, CLOCK_SIZE, 4) == -EBUSY);
  assert(memcmp(&session, &sentinel, sizeof(session)) == 0);

  mock_reset();
  g_regs[0x00cu / 4u] = UINT32_MAX;
  memset(&sentinel, 0x7c, sizeof(sentinel));
  sentinel.identity = NULL;
  session = sentinel;
  assert(bcm2835_unicam_initialize(&session, &g_ops, NULL, REG_BASE, REG_SIZE,
                                   CLOCK_BASE, CLOCK_SIZE, 4) == -EIO);
  assert(memcmp(&session, &sentinel, sizeof(session)) == 0);

  mock_reset();
  initialize_ok(&session, 4);
  c = default_config();
  assert(bcm2835_unicam_start_capture(NULL, &c) == -EINVAL);
  assert(bcm2835_unicam_start_capture(&session, NULL) == -EINVAL);
  c = default_config(); c.data_lanes = 0;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.data_lanes = 5;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.data_type = 0;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.data_type = 0x40;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.width = 0;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.height = 0;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.width = 641;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.stride = 628;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.stride = 65536;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.dma_address += 16u;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.unpack = (enum bcm2835_unicam_unpack_e)8;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.pack = (enum bcm2835_unicam_pack_e)4;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.unpack = BCM2835_UNICAM_UNPACK_NONE;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config(); c.height = 0x00ffffffu;
  expect_config_failure(&session, c, -ERANGE);
  c = default_config(); c.dma_address = 0xffffffe0u;
  expect_config_failure(&session, c, -ERANGE);

  c = default_config();
  g_in_interrupt = true;
  assert(bcm2835_unicam_start_capture(&session, &c) == -EPERM);
  g_in_interrupt = false;
  g_regs[0x00cu / 4u] ^= 1u;
  {
    unsigned int writes = g_writes;

    assert(bcm2835_unicam_start_capture(&session, &c) == -EUCLEAN);
    assert(g_writes == writes && !session.active && !session.owned &&
           !session.fault);
  }

  mock_reset();
  initialize_ok(&session, 2);
  c = default_config(); c.data_lanes = 3;
  expect_config_failure(&session, c, -EINVAL);
  c = default_config();
  assert(bcm2835_unicam_start_capture(&session, &c) == 0);
  assert(g_regs[0x020u / 4u] == g_original[0x020u / 4u] &&
         g_regs[0x024u / 4u] == g_original[0x024u / 4u]);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  check_original_registers();
  g_scenarios++;

  for (lanes = 1; lanes <= 4; lanes++)
    {
      uint32_t encoded = 1u;
      uint32_t bit;

      for (bit = 0; bit < lanes; bit++)
        {
          encoded = (encoded << 2) | 1u;
        }
      mock_reset();
      initialize_ok(&session, 4);
      c = default_config();
      c.data_lanes = (uint8_t)lanes;
      assert(bcm2835_unicam_start_capture(&session, &c) == 0);
      assert(g_gate == encoded &&
             g_regs[0x018u / 4u] == 0x05u &&
             g_regs[0x01cu / 4u] == (lanes >= 2 ? 0x05u : 0u) &&
             g_regs[0x020u / 4u] == (lanes >= 3 ? 0x05u : 0u) &&
             g_regs[0x024u / 4u] == (lanes >= 4 ? 0x05u : 0u));
      assert(bcm2835_unicam_stop_capture(&session) == 0);
      check_original_registers();
      g_scenarios++;
    }
  g_scenarios++;
}

static void test_capture_lifecycle(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = default_config();
  struct bcm2835_unicam_frame_s frame;
  struct bcm2835_unicam_frame_s sentinel;

  mock_reset();
  initialize_ok(&session, 4);
  assert(bcm2835_unicam_start_capture(&session, &c) == 0);
  assert(session.active && session.owned && !session.fault);
  check_default_programmed(false);
  assert(g_gate_writes >= 1);

  memset(&sentinel, 0x5a, sizeof(sentinel));
  frame = sentinel;
  assert(bcm2835_unicam_wait_frame(&session, 10, &frame) == 0);
  assert(frame.frame_ready && frame.status == (1u << 15) &&
         frame.polls == 3 && frame.write_pointer == 0x80000a00u &&
         frame.write_pointer_offset == 0xa00u &&
         frame.expected_bytes == 0xa00u);
  assert(g_regs[0x004u / 4u] == 0);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  assert(session.ready && !session.active && !session.owned && !session.fault);
  check_original_registers();
  g_scenarios++;

  c.clock_continuous = true;
  g_relaxes = 0;
  g_status_on_relax = true;
  g_status_after_relax = 3;
  assert(bcm2835_unicam_start_capture(&session, &c) == 0);
  assert(g_regs[0x010u / 4u] == 0x1du &&
         g_regs[0x018u / 4u] == 0x1du);
  assert(bcm2835_unicam_close(&session) == 0);
  assert(session.identity == NULL);
  check_original_registers();
  g_scenarios++;

  mock_reset();
  initialize_ok(&session, 4);
  g_status_on_relax = false;
  c = default_config();
  assert(bcm2835_unicam_start_capture(&session, &c) == 0);
  frame = sentinel;
  assert(bcm2835_unicam_wait_frame(&session, 2, &frame) == -ETIMEDOUT);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(session.active && !session.fault);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  check_original_registers();
  g_scenarios++;
}

static void start_and_make_wait(struct bcm2835_unicam_s *session)
{
  struct bcm2835_unicam_capture_config_s c = default_config();

  mock_reset();
  initialize_ok(session, 4);
  g_status_on_relax = false;
  assert(bcm2835_unicam_start_capture(session, &c) == 0);
}

static void test_wait_failures(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_frame_s frame;
  struct bcm2835_unicam_frame_s sentinel;
  int status;

  memset(&sentinel, 0xa6, sizeof(sentinel));
  for (status = 0; status < 3; status++)
    {
      unsigned int error = status == 0 ? (1u << 7) :
                           status == 1 ? (1u << 5) : (1u << 12);
      uint32_t code = status == 1 ? (1u << 15) | error : error;
      int expected = status == 1 ? -ENOSPC : -EIO;

      start_and_make_wait(&session);
      g_regs[0x004u / 4u] = code;
      frame = sentinel;
      assert(bcm2835_unicam_wait_frame(&session, 4, &frame) == expected);
      assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
      assert(session.active && !session.fault);
      assert(bcm2835_unicam_stop_capture(&session) == 0);
      check_original_registers();
      g_scenarios++;
    }

  start_and_make_wait(&session);
  g_status_on_relax = true;
  g_status_after_relax = g_relaxes + 1u;
  g_final_pointer = 0x80000a04u;
  frame = sentinel;
  assert(bcm2835_unicam_wait_frame(&session, 2, &frame) == -EUCLEAN);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(session.fault);
  assert(bcm2835_unicam_recover_close(&session) == 0);
  check_original_registers();
  g_scenarios++;

  start_and_make_wait(&session);
  g_fail_read_call = (int)g_reads + 1;
  frame = sentinel;
  assert(bcm2835_unicam_wait_frame(&session, 2, &frame) == -EIO);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(session.fault);
  assert(bcm2835_unicam_recover_close(&session) == 0);
  check_original_registers();
  g_scenarios++;
}

static void record_capture_sequence(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = default_config();
  unsigned int before;

  mock_reset();
  initialize_ok(&session, 4);
  before = g_writes;
  assert(bcm2835_unicam_start_capture(&session, &c) == 0);
  g_expected_registers = g_writes - before;
  g_recorded_start_writes = g_expected_registers;
  assert(g_expected_registers >= 30 && g_expected_registers < 128);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
}

static void test_mmio_failure_recovery(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = default_config();
  unsigned int index;
  unsigned int apply;

  record_capture_sequence();
  for (apply = 0; apply < 2; apply++)
    {
      for (index = 1; index <= g_expected_registers; index++)
        {
          mock_reset();
          initialize_ok(&session, 4);
          g_fail_write_call = (int)g_writes + (int)index;
          g_fail_write_applies = apply != 0;
          assert(bcm2835_unicam_start_capture(&session, &c) < 0);
          assert(session.fault && session.owned);
          assert(bcm2835_unicam_recover_close(&session) == 0);
          assert(session.identity == NULL);
          check_original_registers();
          g_scenarios++;
        }
    }

  mock_reset();
  initialize_ok(&session, 4);
  assert(bcm2835_unicam_start_capture(&session, &c) == 0);
  g_gate = 0x55u;
  g_ignore_gate_writes = true;
  assert(bcm2835_unicam_recover_close(&session) == -EUCLEAN);
  assert(session.fault && session.owned);
  g_ignore_gate_writes = false;
  assert(bcm2835_unicam_recover_close(&session) == 0);
  check_original_registers();
  g_scenarios++;
}

static void test_stop_and_recovery_failures(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = default_config();
  unsigned int before;
  unsigned int writes;
  unsigned int index;
  unsigned int apply;

  mock_reset();
  initialize_ok(&session, 4);
  assert(bcm2835_unicam_start_capture(&session, &c) == 0);
  before = g_writes;
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  writes = g_writes - before;
  assert(writes >= 10 && writes < 64);

  for (apply = 0; apply < 2; apply++)
    {
      for (index = 1; index <= writes; index++)
        {
          mock_reset();
          initialize_ok(&session, 4);
          assert(bcm2835_unicam_start_capture(&session, &c) == 0);
          g_fail_write_call = (int)g_writes + (int)index;
          g_fail_write_applies = apply != 0;
          assert(bcm2835_unicam_stop_capture(&session) < 0);
          assert(session.fault && session.owned);
          assert(bcm2835_unicam_recover_close(&session) == 0);
          check_original_registers();
          g_scenarios++;
        }
    }

  start_and_make_wait(&session);
  g_regs[0x00cu / 4u] ^= 1u;
  assert(bcm2835_unicam_stop_capture(&session) == -EUCLEAN);
  assert(session.fault && session.owned);
  assert(bcm2835_unicam_close(&session) == -EUCLEAN);
  assert(session.owned);
  assert(bcm2835_unicam_recover_close(&session) == 0);
  check_original_registers();
  g_scenarios++;

  start_and_make_wait(&session);
  g_fail_read_call = (int)g_reads + 1;
  {
    struct bcm2835_unicam_frame_s frame;

    assert(bcm2835_unicam_wait_frame(&session, 1, &frame) == -EIO);
  }
  g_fail_write_call = (int)g_writes + 1;
  g_fail_write_applies = false;
  assert(bcm2835_unicam_recover_close(&session) == -EIO);
  assert(session.fault && session.owned);
  assert(bcm2835_unicam_recover_close(&session) == 0);
  check_original_registers();
  g_scenarios++;
}

static void test_interrupt_and_state_rejection(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = default_config();
  struct bcm2835_unicam_frame_s frame;

  start_and_make_wait(&session);
  g_in_interrupt = true;
  assert(bcm2835_unicam_wait_frame(&session, 1, &frame) == -EPERM);
  assert(bcm2835_unicam_stop_capture(&session) == -EPERM);
  assert(bcm2835_unicam_close(&session) == -EPERM);
  assert(bcm2835_unicam_recover_close(&session) == -EPERM);
  g_in_interrupt = false;
  assert(bcm2835_unicam_start_capture(&session, &c) == -EBUSY);
  assert(bcm2835_unicam_wait_frame(&session, 0, &frame) == -EINVAL);
  assert(bcm2835_unicam_wait_frame(&session, 1, NULL) == -EINVAL);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  assert(bcm2835_unicam_uninitialize(&session) == 0);
  assert(bcm2835_unicam_close(&session) == -ENODEV);
  assert(bcm2835_unicam_recover_close(&session) == -ENODEV);
  g_scenarios++;
}

static void test_complete_without_poll(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = default_config();
  struct bcm2835_unicam_frame_s frame;
  struct bcm2835_unicam_frame_s sentinel;

  memset(&sentinel, 0x8b, sizeof(sentinel));
  start_and_make_wait(&session);
  g_regs[0x004u / 4u] = 0;
  g_regs[0x11cu / 4u] = 0x80000010u;
  frame = sentinel;
  assert(bcm2835_unicam_complete_frame(&session, &frame) == -EAGAIN);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(session.active && !session.fault);
  g_regs[0x004u / 4u] = 1u << 15;
  assert(bcm2835_unicam_complete_frame(&session, &frame) == 0);
  assert(frame.status == (1u << 15) &&
         frame.write_pointer == 0x80000010u &&
         frame.write_pointer_offset == 0x10u &&
         frame.expected_bytes == 2560u && frame.polls == 0u &&
         frame.frame_ready);
  assert(g_regs[0x004u / 4u] == 0u);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  check_original_registers();
  g_scenarios++;

  start_and_make_wait(&session);
  g_regs[0x004u / 4u] = 1u << 5;
  frame = sentinel;
  assert(bcm2835_unicam_complete_frame(&session, &frame) == -ENOSPC);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(session.active && !session.fault);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  check_original_registers();
  g_scenarios++;

  start_and_make_wait(&session);
  g_regs[0x004u / 4u] = 1u << 15;
  g_regs[0x11cu / 4u] = 0x80000a04u;
  frame = sentinel;
  assert(bcm2835_unicam_complete_frame(&session, &frame) == -EUCLEAN);
  assert(memcmp(&frame, &sentinel, sizeof(frame)) == 0);
  assert(session.fault && session.owned);
  assert(bcm2835_unicam_recover_close(&session) == 0);
  check_original_registers();
  g_scenarios++;

  start_and_make_wait(&session);
  g_in_interrupt = true;
  assert(bcm2835_unicam_complete_frame(&session, &frame) == -EPERM);
  g_in_interrupt = false;
  assert(bcm2835_unicam_complete_frame(NULL, &frame) == -EINVAL);
  assert(bcm2835_unicam_complete_frame(&session, NULL) == -EINVAL);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  (void)c;
}

static void test_rearm_next(void)
{
  struct bcm2835_unicam_s session;
  struct bcm2835_unicam_capture_config_s current = default_config();
  struct bcm2835_unicam_capture_config_s next = current;
  struct bcm2835_unicam_frame_s frame;
  struct bcm2835_unicam_frame_s sentinel;
  unsigned int writes;

  start_and_make_wait(&session);
  assert(bcm2835_unicam_promote_next(&session) == -ENODATA);
  next.dma_address = 0x80001000u;
  next.cpu_address = 0x80001000u;
  writes = g_writes;
  assert(bcm2835_unicam_program_next(&session, &next) == 0);
  assert(g_writes == writes + 2u && session.pending_rearm &&
         session.programmed[17] == next.dma_address &&
         session.programmed[18] == next.dma_address + 2560u &&
         g_regs[0x110u / 4u] == next.dma_address &&
         g_regs[0x114u / 4u] == next.dma_address + 2560u);
  assert(bcm2835_unicam_program_next(&session, &next) == -EBUSY);
  assert(bcm2835_unicam_promote_next(&session) == 0 &&
         !session.pending_rearm &&
         session.active_config.dma_address == next.dma_address);
  g_regs[0x004u / 4u] = 1u << 15;
  g_regs[0x11cu / 4u] = next.dma_address + 0x10u;
  memset(&sentinel, 0x7c, sizeof(sentinel));
  frame = sentinel;
  assert(bcm2835_unicam_complete_frame(&session, &frame) == 0 &&
         frame.write_pointer_offset == 0x10u &&
         frame.expected_bytes == 2560u);
  assert(bcm2835_unicam_stop_capture(&session) == 0);
  check_original_registers();
  g_scenarios++;

  start_and_make_wait(&session);
  next = current;
  next.dma_address = 0x80001000u;
  next.cpu_address = 0x80001000u;
  next.stride += 32u;
  writes = g_writes;
  assert(bcm2835_unicam_program_next(&session, &next) == -EINVAL);
  assert(g_writes == writes && !session.pending_rearm && !session.fault);
  next = current;
  next.dma_address = 0x80001000u;
  next.cpu_address = 0x80001000u;
  assert(bcm2835_unicam_program_next(&session, &next) == 0);
  assert(bcm2835_unicam_promote_next(&session) == 0);
  g_regs[0x110u / 4u] ^= 32u;
  assert(bcm2835_unicam_program_next(&session, &next) == -EUCLEAN);
  assert(session.fault && session.owned);
  assert(bcm2835_unicam_recover_close(&session) == 0);
  check_original_registers();
  g_scenarios++;
}

int main(void)
{
  test_initialize_and_validation();
  test_capture_lifecycle();
  test_wait_failures();
  test_mmio_failure_recovery();
  test_stop_and_recovery_failures();
  test_interrupt_and_state_rejection();
  test_complete_without_poll();
  test_rearm_next();

  printf("BCM2835 Unicam capture tests passed: %u scenarios, %u start writes.\n",
         g_scenarios, g_recorded_start_writes);
  return 0;
}
