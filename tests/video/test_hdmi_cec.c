/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_cec.h"

#define CEC_CNTRL_1 0x010u
#define CEC_CNTRL_5 0x020u
#define CEC_TX_DATA 0x028u
#define CEC_RX_DATA 0x038u
#define CEC_MASK_STATUS 0x34cu
#define CEC_MASK_SET 0x350u
#define CEC_MASK_CLEAR 0x354u
#define CEC_START (UINT32_C(1) << 20)
#define CEC_TX_EOM (UINT32_C(1) << 31)
#define CEC_TX_GOOD (UINT32_C(1) << 30)
#define CEC_RX_EOM (UINT32_C(1) << 29)
#define CEC_CLEAR_RX (UINT32_C(1) << 21)
#define CEC_CPU_CEC (UINT32_C(1) << 6)

static uint32_t g_cec[0x60 / 4u];
static uint32_t g_mask = UINT32_C(0xc1);
static uint32_t g_status;
static unsigned int g_cec_reads;
static unsigned int g_cec_writes;
static unsigned int g_mask_writes;
static int g_fail_cec_read_at;
static int g_fail_cec_write_at;
static bool g_tx_always_busy;
static bool g_tx_complete;
static bool g_tx_ack;
static int g_corrupt_read_at;
static uint32_t g_tx_start;

static bool cec_offset(uint32_t offset)
{
  return offset == CEC_CNTRL_1 || (offset >= 0x014u && offset <= 0x020u) ||
         (offset >= CEC_TX_DATA && offset <= CEC_TX_DATA + 12u) ||
         (offset >= CEC_RX_DATA && offset <= CEC_RX_DATA + 12u);
}

static int mock_read_cec(void *context, uint32_t offset, uint32_t *value)
{
  (void)context;
  assert(cec_offset(offset));
  g_cec_reads++;
  if (g_fail_cec_read_at != 0 &&
      (int)g_cec_reads == g_fail_cec_read_at)
    {
      return -EIO;
    }
  *value = g_cec[offset / 4u];
  if (g_corrupt_read_at != 0 && (int)g_cec_reads == g_corrupt_read_at)
    {
      g_corrupt_read_at = 0;
      *value ^= UINT32_C(0x00000004);
    }
  if (offset == CEC_CNTRL_1 && g_tx_start != 0u)
    {
      if (g_tx_always_busy)
        {
          *value &= ~CEC_TX_EOM;
        }
      else if (g_tx_complete)
        {
          *value &= ~CEC_START;
          *value |= CEC_TX_EOM | (g_tx_ack ? CEC_TX_GOOD : 0u);
        }
    }
  return 0;
}

static int mock_write_cec(void *context, uint32_t offset, uint32_t value)
{
  (void)context;
  assert(cec_offset(offset));
  g_cec_writes++;
  if (g_fail_cec_write_at != 0 &&
      (int)g_cec_writes == g_fail_cec_write_at)
    {
      return -EIO;
    }
  g_cec[offset / 4u] = value;
  if (offset == CEC_CNTRL_1 && (value & CEC_START) != 0u)
    {
      g_tx_start = ((value >> 16u) & 0xfu) + 1u;
    }
  return 0;
}

static int mock_read_hdmi(void *context, uint32_t offset, uint32_t *value)
{
  (void)context;
  if (offset == CEC_MASK_STATUS)
    {
      *value = g_mask;
      return 0;
    }
  assert(offset == 0x340u);
  *value = g_status;
  return 0;
}

static int mock_write_hdmi(void *context, uint32_t offset, uint32_t value)
{
  (void)context;
  if (offset == 0x348u)
    {
      g_status &= ~value;
      return 0;
    }
  assert(offset == CEC_MASK_SET || offset == CEC_MASK_CLEAR);
  g_mask_writes++;
  if (offset == CEC_MASK_SET)
    {
      g_mask |= value;
    }
  else
    {
      g_mask &= ~value;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  (void)context;
}

static void reset(void)
{
  memset(g_cec, 0, sizeof(g_cec));
  g_cec[CEC_CNTRL_1 / 4u] = UINT32_C(0x85a50000);
  g_cec[CEC_CNTRL_5 / 4u] = UINT32_C(0x12000000);
  g_cec[(CEC_TX_DATA + 12u) / 4u] = UINT32_C(0x55aa55aa);
  g_mask = UINT32_C(0xc1);
  g_status = UINT32_C(1) << 6;
  g_cec_reads = g_cec_writes = g_mask_writes = 0u;
  g_fail_cec_read_at = g_fail_cec_write_at = 0;
  g_tx_always_busy = g_tx_complete = false;
  g_tx_ack = true;
  g_corrupt_read_at = 0;
  g_tx_start = 0u;
}

static struct bcm2711_hdmi_cec_ops_s ops(void)
{
  return (struct bcm2711_hdmi_cec_ops_s)
  {
    mock_read_cec, mock_write_cec, mock_read_hdmi, mock_write_hdmi,
    mock_barrier, NULL
  };
}

static void test_lifecycle(void)
{
  struct bcm2711_hdmi_cec_session_s session;
  struct bcm2711_hdmi_cec_ops_s op = ops();
  uint8_t message[16];
  uint8_t received[16];
  size_t length;

  reset();
  memset(&session, 0, sizeof(session));
  {
    struct bcm2711_hdmi_cec_ops_s missing = op;
    missing.read_hdmi = NULL;
    assert(bcm2711_hdmi_cec_session_initialize(&session, &missing,
                                               0u) == -EINVAL);
  }
  assert(bcm2711_hdmi_cec_session_initialize(NULL, &op, 0u) == -EINVAL);
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 2u) == -EINVAL);
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 0u) == 0);
  assert(bcm2711_hdmi_cec_session_enable(&session, 0u) == -ERANGE);
  assert(!g_mask_writes && g_mask == UINT32_C(0xc1));
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == 0);
  assert(session.enabled && session.snapshot_valid);
  assert(g_mask == UINT32_C(0xc1));
  assert((g_cec[CEC_CNTRL_1 / 4u] & 0x0000f000u) == 0xf000u);
  assert((g_cec[CEC_CNTRL_1 / 4u] & 0x00000fffu) == 1u);
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == -EBUSY);

  assert(bcm2711_hdmi_cec_session_set_logical_address(&session, 4u) == 0);
  assert((g_cec[CEC_CNTRL_1 / 4u] & 0x0000f000u) == 0x4000u);
  assert(bcm2711_hdmi_cec_session_set_logical_address(&session, 16u) ==
         -EINVAL);

  for (unsigned int i = 0u; i < sizeof(message); i++)
    {
      message[i] = (uint8_t)(0x10u + i);
    }
  g_tx_complete = true;
  assert(bcm2711_hdmi_cec_session_transmit(&session, message,
                                           sizeof(message), 4u) == 0);
  assert(g_tx_start == sizeof(message));
  assert(g_cec[CEC_TX_DATA / 4u] == UINT32_C(0x13121110));
  assert(g_cec[(CEC_TX_DATA + 12u) / 4u] == UINT32_C(0x1f1e1d1c));
  assert(bcm2711_hdmi_cec_session_transmit(&session, message, 0u, 1u) ==
         -EINVAL);
  assert(bcm2711_hdmi_cec_session_transmit(&session, message, 17u, 1u) ==
         -EINVAL);
  assert(bcm2711_hdmi_cec_session_transmit(&session, message, 1u, 0u) ==
         -EINVAL);

  length = sizeof(received);
  assert(bcm2711_hdmi_cec_session_receive(&session, received, &length) ==
         -ENOENT);
  g_cec[CEC_CNTRL_1 / 4u] |= CEC_RX_EOM | (UINT32_C(1) << 28) |
                               (15u << 24u);
  for (unsigned int i = 0u; i < 4u; i++)
    {
      static const uint32_t words[4] =
        { UINT32_C(0x44332211), UINT32_C(0x88776655),
          UINT32_C(0xccbbaa99), UINT32_C(0xffeeddcc) };
      g_cec[(CEC_RX_DATA + i * 4u) / 4u] = words[i];
    }
  length = 3u;
  assert(bcm2711_hdmi_cec_session_receive(&session, received, &length) ==
         -ENOSPC);
  assert((g_cec[CEC_CNTRL_1 / 4u] & CEC_CLEAR_RX) == 0u);
  length = sizeof(received);
  assert(bcm2711_hdmi_cec_session_receive(&session, received, &length) == 0);
  assert(length == 16u && received[0] == 0x11u &&
         received[3] == 0x44u && received[12] == 0xccu &&
         received[15] == 0xffu);
  assert((g_cec[CEC_CNTRL_1 / 4u] & CEC_CLEAR_RX) == 0u);

  assert(bcm2711_hdmi_cec_session_stop(&session) == 0);
  assert(!session.enabled && !session.snapshot_valid);
  assert(g_cec[CEC_CNTRL_1 / 4u] == UINT32_C(0x850000));
  assert(g_cec[CEC_CNTRL_5 / 4u] == UINT32_C(0x12000000));
  assert(g_cec[(CEC_TX_DATA + 12u) / 4u] == UINT32_C(0x55aa55aa));
  assert((g_mask & CEC_CPU_CEC) != 0u &&
         (g_mask & UINT32_C(0xc1)) == UINT32_C(0xc1));
  assert(bcm2711_hdmi_cec_session_uninitialize(&session) == 0);

  /* Preserve an interrupt that was already masked before this session. */
  reset();
  g_mask |= CEC_CPU_CEC;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 1u) == 0);
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == 0);
  assert((g_mask & CEC_CPU_CEC) != 0u);
  assert(bcm2711_hdmi_cec_session_stop(&session) == 0);
  assert((g_mask & CEC_CPU_CEC) != 0u);
  assert(bcm2711_hdmi_cec_session_uninitialize(&session) == 0);
}

static void test_transmit_result_and_busy(void)
{
  struct bcm2711_hdmi_cec_session_s session;
  struct bcm2711_hdmi_cec_ops_s op = ops();
  uint8_t message[2] = { 0x01u, 0x02u };

  reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 0u) == 0);
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == 0);
  g_tx_complete = true;
  g_tx_ack = false;
  assert(bcm2711_hdmi_cec_session_transmit(&session, message,
                                           sizeof(message), 2u) ==
         -EREMOTEIO);
  assert(!session.fault);
  assert(bcm2711_hdmi_cec_session_stop(&session) == 0);

  reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 0u) == 0);
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == 0);
  g_cec[CEC_CNTRL_1 / 4u] |= CEC_START;
  assert(bcm2711_hdmi_cec_session_transmit(&session, message,
                                           sizeof(message), 2u) == -EBUSY);
  assert(!session.fault);

  g_cec[CEC_CNTRL_1 / 4u] &= ~CEC_START;
  g_tx_always_busy = true;
  g_tx_complete = true;
  assert(bcm2711_hdmi_cec_session_transmit(&session, message,
                                           sizeof(message), 3u) ==
         -ETIMEDOUT);
  assert(session.fault);
  g_tx_always_busy = false;
  assert(bcm2711_hdmi_cec_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_cec_session_uninitialize(&session) == 0);
}

static void test_faults(void)
{
  struct bcm2711_hdmi_cec_session_s session;
  struct bcm2711_hdmi_cec_ops_s op = ops();
  uint8_t received[16];
  size_t length = sizeof(received);

  reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 0u) == 0);
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == 0);
  g_cec[CEC_CNTRL_1 / 4u] |= CEC_RX_EOM | (UINT32_C(1) << 28);
  g_cec[CEC_RX_DATA / 4u] = UINT32_C(0x44332211);
  assert(bcm2711_hdmi_cec_session_receive(NULL, received, &length) ==
         -ENODEV);
  assert(bcm2711_hdmi_cec_session_receive(&session, NULL, &length) ==
         -EINVAL);
  assert(bcm2711_hdmi_cec_session_receive(&session, received, NULL) ==
         -EINVAL);
  g_fail_cec_read_at = (int)g_cec_reads + 3;
  assert(bcm2711_hdmi_cec_session_receive(&session, received, &length) ==
         -EIO);
  assert(session.fault);
  g_fail_cec_read_at = 0;
  assert(bcm2711_hdmi_cec_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_cec_session_uninitialize(&session) == 0);

  /* A failed enable remains owned and recover_close restores the snapshot. */
  reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 1u) == 0);
  g_fail_cec_write_at = 5;
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == -EIO);
  assert(session.fault && session.snapshot_valid);
  g_fail_cec_write_at = 0;
  assert(bcm2711_hdmi_cec_session_recover_close(&session) == 0);
  assert(!session.fault);
  assert(bcm2711_hdmi_cec_session_uninitialize(&session) == 0);

  reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 0u) == 0);
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == 0);
  g_fail_cec_write_at = (int)g_cec_writes + 1;
  assert(bcm2711_hdmi_cec_session_set_logical_address(&session, 2u) ==
         -EIO);
  assert(session.fault);
  g_fail_cec_write_at = 0;
  assert(bcm2711_hdmi_cec_session_recover_close(&session) == 0);
  assert((g_mask & CEC_CPU_CEC) != 0u);
  assert(bcm2711_hdmi_cec_session_uninitialize(&session) == 0);

  reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_cec_session_initialize(&session, &op, 0u) == 0);
  assert(bcm2711_hdmi_cec_session_enable(&session,
                                         BCM2711_HDMI_CEC_CLOCK_HZ) == 0);
  g_corrupt_read_at = (int)g_cec_reads + 2;
  assert(bcm2711_hdmi_cec_session_set_logical_address(&session, 3u) ==
         -EUCLEAN);
  assert(session.fault);
  assert(bcm2711_hdmi_cec_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_cec_session_uninitialize(&session) == 0);
}

int main(void)
{
  test_lifecycle();
  test_transmit_result_and_busy();
  test_faults();
  puts("BCM2711 HDMI CEC session tests passed.");
  return 0;
}
