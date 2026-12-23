/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_cec.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_cec.h"

/* Linux v6.6 VC5 offsets.  Control and data registers are in the CEC
 * window; CPU interrupt status/mask registers are in the HDMI window. */
#define CEC_CNTRL_1 0x010u
#define CEC_CNTRL_2 0x014u
#define CEC_CNTRL_3 0x018u
#define CEC_CNTRL_4 0x01cu
#define CEC_CNTRL_5 0x020u
#define CEC_TX_DATA  0x028u
#define CEC_RX_DATA  0x038u
#define CEC_CPU_STATUS 0x340u
#define CEC_CPU_CLEAR  0x348u
#define CEC_CPU_MASK_STATUS 0x34cu
#define CEC_CPU_MASK_SET 0x350u
#define CEC_CPU_MASK_CLEAR 0x354u

#define CEC_TX_EOM (UINT32_C(1) << 31)
#define CEC_TX_STATUS_GOOD (UINT32_C(1) << 30)
#define CEC_RX_EOM (UINT32_C(1) << 29)
#define CEC_RX_STATUS_GOOD (UINT32_C(1) << 28)
#define CEC_REC_WRD_CNT_SHIFT 24u
#define CEC_REC_WRD_CNT_MASK UINT32_C(0x0f000000)
#define CEC_CLEAR_RECEIVE_OFF (UINT32_C(1) << 21)
#define CEC_START_XMIT_BEGIN (UINT32_C(1) << 20)
#define CEC_MESSAGE_LENGTH_SHIFT 16u
#define CEC_MESSAGE_LENGTH_MASK UINT32_C(0x000f0000)
#define CEC_ADDR_SHIFT 12u
#define CEC_ADDR_MASK UINT32_C(0x0000f000)
#define CEC_DIV_MASK UINT32_C(0x00000fff)
#define CEC_TX_SW_RESET (UINT32_C(1) << 27)
#define CEC_RX_SW_RESET (UINT32_C(1) << 26)
#define CEC_RX_INT (UINT32_C(1) << 23)
#define CEC_CPU_CEC (UINT32_C(1) << 6)
#define CEC_COUNT 9u
#define CEC_CNTRL_1_STATUS_MASK \
  (CEC_TX_EOM | CEC_TX_STATUS_GOOD | CEC_RX_EOM | CEC_RX_STATUS_GOOD | \
   CEC_REC_WRD_CNT_MASK | CEC_CLEAR_RECEIVE_OFF | CEC_START_XMIT_BEGIN)
#define CEC_CNTRL_5_STATUS_MASK (CEC_TX_SW_RESET | CEC_RX_SW_RESET | CEC_RX_INT)

static bool cec_valid(const struct bcm2711_hdmi_cec_session_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->ops.read_cec != NULL && session->ops.write_cec != NULL &&
         session->ops.read_hdmi != NULL && session->ops.write_hdmi != NULL &&
         session->ops.barrier != NULL && session->port < 2u;
}

static int cec_read(struct bcm2711_hdmi_cec_session_s *session,
                    uint32_t offset, uint32_t *value)
{
  int ret = session->ops.read_cec(session->ops.context, offset, value);

  session->ops.barrier(session->ops.context);
  return ret > 0 || (ret == 0 && *value == UINT32_MAX) ? -EIO : ret;
}

static int cec_write(struct bcm2711_hdmi_cec_session_s *session,
                     uint32_t offset, uint32_t value)
{
  int ret = session->ops.write_cec(session->ops.context, offset, value);

  session->ops.barrier(session->ops.context);
  return ret > 0 ? -EIO : ret;
}

static int cec_hdmi_read(struct bcm2711_hdmi_cec_session_s *session,
                         uint32_t offset, uint32_t *value)
{
  int ret = session->ops.read_hdmi(session->ops.context, offset, value);

  session->ops.barrier(session->ops.context);
  return ret > 0 || (ret == 0 && *value == UINT32_MAX) ? -EIO : ret;
}

static int cec_hdmi_write(struct bcm2711_hdmi_cec_session_s *session,
                          uint32_t offset, uint32_t value)
{
  int ret = session->ops.write_hdmi(session->ops.context, offset, value);

  session->ops.barrier(session->ops.context);
  return ret > 0 ? -EIO : ret;
}

static int cec_mask_read(struct bcm2711_hdmi_cec_session_s *session,
                         uint32_t *value)
{
  return cec_hdmi_read(session, CEC_CPU_MASK_STATUS, value);
}

static int cec_mask_write(struct bcm2711_hdmi_cec_session_s *session,
                          uint32_t offset, uint32_t value)
{
  return cec_hdmi_write(session, offset, value);
}

static int cec_write_verify(struct bcm2711_hdmi_cec_session_s *session,
                            uint32_t offset, uint32_t value)
{
  uint32_t actual = 0u;
  int ret = cec_write(session, offset, value);

  if (ret == 0)
    {
      ret = cec_read(session, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int cec_write_verify_masked(
  struct bcm2711_hdmi_cec_session_s *session, uint32_t offset,
  uint32_t value, uint32_t status_mask)
{
  uint32_t actual = 0u;
  int ret = cec_write(session, offset, value);

  if (ret == 0)
    {
      ret = cec_read(session, offset, &actual);
    }
  return ret < 0 ? ret :
         ((actual ^ value) & ~status_mask) == 0u ? 0 : -EUCLEAN;
}

static int cec_mask_owned(struct bcm2711_hdmi_cec_session_s *session,
                          bool masked)
{
  uint32_t current;
  uint32_t target;
  uint32_t actual;
  int ret;

  ret = cec_mask_read(session, &current);
  if (ret < 0)
    {
      return ret;
    }
  target = masked ? current | CEC_CPU_CEC : current & ~CEC_CPU_CEC;
  if (current != target)
    {
      ret = cec_mask_write(session,
                           masked ? CEC_CPU_MASK_SET : CEC_CPU_MASK_CLEAR,
                           CEC_CPU_CEC);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = cec_mask_read(session, &actual);
  return ret < 0 ? ret : actual == target ? 0 : -EUCLEAN;
}

static int cec_status_clear(struct bcm2711_hdmi_cec_session_s *session)
{
  uint32_t status;
  int ret;

  ret = cec_hdmi_read(session, CEC_CPU_STATUS, &status);
  if (ret == 0 && (status & CEC_CPU_CEC) != 0u)
    {
      ret = cec_hdmi_write(session, CEC_CPU_CLEAR, CEC_CPU_CEC);
    }
  return ret;
}

static void cec_offsets(uint32_t offsets[CEC_COUNT])
{
  offsets[0] = CEC_CNTRL_1;
  offsets[1] = CEC_CNTRL_2;
  offsets[2] = CEC_CNTRL_3;
  offsets[3] = CEC_CNTRL_4;
  offsets[4] = CEC_CNTRL_5;
  offsets[5] = CEC_TX_DATA;
  offsets[6] = CEC_TX_DATA + 4u;
  offsets[7] = CEC_TX_DATA + 8u;
  offsets[8] = CEC_TX_DATA + 12u;
}

static int cec_fault(struct bcm2711_hdmi_cec_session_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

static int cec_reset(struct bcm2711_hdmi_cec_session_s *session,
                     uint32_t control5)
{
  int ret = cec_write(session, CEC_CNTRL_5,
                      control5 | CEC_TX_SW_RESET | CEC_RX_SW_RESET);

  if (ret == 0)
    {
      ret = cec_write_verify_masked(
        session, CEC_CNTRL_5,
        control5 & ~(CEC_TX_SW_RESET | CEC_RX_SW_RESET),
        CEC_CNTRL_5_STATUS_MASK);
    }
  return ret;
}

int bcm2711_hdmi_cec_session_initialize(
  struct bcm2711_hdmi_cec_session_s *session,
  const struct bcm2711_hdmi_cec_ops_s *ops, unsigned int port)
{
  if (session == NULL || ops == NULL || ops->read_cec == NULL ||
      ops->write_cec == NULL || ops->read_hdmi == NULL ||
      ops->write_hdmi == NULL || ops->barrier == NULL || port >= 2u ||
      session->identity != NULL)
    {
      return -EINVAL;
    }
  memset(session, 0, sizeof(*session));
  session->ops = *ops;
  session->port = port;
  session->identity = session;
  session->ready = true;
  return 0;
}

int bcm2711_hdmi_cec_session_enable(
  struct bcm2711_hdmi_cec_session_s *session, uint32_t cec_clock_hz)
{
  uint32_t offsets[CEC_COUNT];
  uint32_t values[CEC_COUNT];
  uint32_t mask;
  unsigned int usecs;
  unsigned int i;
  int ret;

  if (!cec_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault || session->enabled || session->snapshot_valid)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  if (cec_clock_hz < BCM2711_HDMI_CEC_CLOCK_HZ ||
      cec_clock_hz / BCM2711_HDMI_CEC_CLOCK_HZ > CEC_DIV_MASK)
    {
      return -ERANGE;
    }
  cec_offsets(offsets);
  for (i = 0u; i < CEC_COUNT; i++)
    {
      ret = cec_read(session, offsets[i], &values[i]);
      if (ret < 0)
        {
          return cec_fault(session, ret);
        }
    }
  if ((values[0] & CEC_RX_EOM) != 0u &&
      (values[0] & CEC_RX_STATUS_GOOD) == 0u)
    {
      return cec_fault(session, -EBADMSG);
    }
  ret = cec_mask_read(session, &mask);
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  if ((mask & CEC_CPU_CEC) == 0u)
    {
      return -EBUSY;
    }
  for (i = 0u; i < CEC_COUNT; i++)
    {
      session->saved[i] = values[i];
    }
  session->saved[0] &= ~CEC_CNTRL_1_STATUS_MASK;
  session->saved[4] &= ~CEC_CNTRL_5_STATUS_MASK;
  session->saved_mask = mask & CEC_CPU_CEC;
  session->snapshot_valid = true;
  ret = cec_mask_owned(session, true);
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  usecs = 1000000u / BCM2711_HDMI_CEC_CLOCK_HZ;
  values[0] = (session->saved[0] &
               ~(CEC_ADDR_MASK | CEC_DIV_MASK | CEC_START_XMIT_BEGIN |
                 CEC_CLEAR_RECEIVE_OFF)) |
              ((uint32_t)BCM2711_HDMI_CEC_ADDR_UNREGISTERED <<
               CEC_ADDR_SHIFT);
  values[0] |= (cec_clock_hz / BCM2711_HDMI_CEC_CLOCK_HZ) & CEC_DIV_MASK;
  values[1] = ((1500u / usecs) << 24u) |
              ((1300u / usecs) << 17u) |
              ((800u / usecs) << 11u) |
              ((600u / usecs) << 5u) |
              (400u / usecs);
  values[2] = ((2750u / usecs) << 24u) |
              ((2400u / usecs) << 16u) |
              ((2050u / usecs) << 8u) |
              (1700u / usecs);
  values[3] = ((4300u / usecs) << 24u) |
              ((3900u / usecs) << 16u) |
              ((3600u / usecs) << 8u) |
              (3500u / usecs);
  values[4] = (session->saved[4] &
               ~(CEC_TX_SW_RESET | CEC_RX_SW_RESET)) |
              ((4700u / usecs) << 8u) | (4500u / usecs);

  ret = cec_reset(session, values[4]);
  for (i = 1u; ret == 0 && i < 4u; i++)
    {
      ret = cec_write_verify(session, offsets[i], values[i]);
    }
  if (ret == 0)
    {
      ret = cec_write_verify_masked(session, CEC_CNTRL_5, values[4],
                                    CEC_CNTRL_5_STATUS_MASK);
    }
  if (ret == 0)
    {
      ret = cec_write_verify_masked(session, CEC_CNTRL_1, values[0],
                                    CEC_CNTRL_1_STATUS_MASK);
    }
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  session->enabled = true;
  return 0;
}

int bcm2711_hdmi_cec_session_set_logical_address(
  struct bcm2711_hdmi_cec_session_s *session, uint8_t address)
{
  uint32_t value;
  int ret;

  if (!cec_valid(session) || address > 15u)
    {
      return !cec_valid(session) ? -ENODEV : -EINVAL;
    }
  if (session->fault || !session->enabled)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  ret = cec_read(session, CEC_CNTRL_1, &value);
  if (ret == 0)
    {
      value = (value & ~(CEC_ADDR_MASK | CEC_START_XMIT_BEGIN)) |
              ((uint32_t)address << CEC_ADDR_SHIFT);
      ret = cec_write_verify_masked(session, CEC_CNTRL_1, value,
                                    CEC_CNTRL_1_STATUS_MASK);
    }
  return ret < 0 ? cec_fault(session, ret) : 0;
}

int bcm2711_hdmi_cec_session_transmit(
  struct bcm2711_hdmi_cec_session_s *session, const uint8_t *message,
  size_t length, unsigned int poll_limit)
{
  uint32_t value;
  uint32_t word;
  unsigned int i;
  unsigned int polls;
  int ret;

  if (!cec_valid(session) || message == NULL || length == 0u ||
      length > BCM2711_HDMI_CEC_MAX_MESSAGE || poll_limit == 0u)
    {
      return !cec_valid(session) ? -ENODEV : -EINVAL;
    }
  if (session->fault || !session->enabled)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  ret = cec_read(session, CEC_CNTRL_1, &value);
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  if ((value & CEC_START_XMIT_BEGIN) != 0u)
    {
      return -EBUSY;
    }
  for (i = 0u; i < length; i += 4u)
    {
      word = 0u;
      for (unsigned int byte = 0u; byte < 4u && i + byte < length; byte++)
        {
          word |= (uint32_t)message[i + byte] << (byte * 8u);
        }
      ret = cec_write_verify(session, CEC_TX_DATA + (i >> 2) * 4u, word);
      if (ret < 0)
        {
          return cec_fault(session, ret);
        }
    }
  value &= ~(CEC_START_XMIT_BEGIN | CEC_MESSAGE_LENGTH_MASK);
  ret = cec_write(session, CEC_CNTRL_1, value);
  if (ret == 0)
    {
      value |= ((uint32_t)length - 1u) << CEC_MESSAGE_LENGTH_SHIFT;
      value |= CEC_START_XMIT_BEGIN;
      ret = cec_write(session, CEC_CNTRL_1, value);
    }
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  for (polls = 0u; polls < poll_limit; polls++)
    {
      ret = cec_read(session, CEC_CNTRL_1, &value);
      if (ret < 0)
        {
          return cec_fault(session, ret);
        }
      if ((value & CEC_TX_EOM) != 0u)
        {
          break;
        }
    }
  if (polls == poll_limit)
    {
      return cec_fault(session, -ETIMEDOUT);
    }
  value &= ~CEC_START_XMIT_BEGIN;
  ret = cec_write_verify_masked(session, CEC_CNTRL_1, value,
                                CEC_CNTRL_1_STATUS_MASK);
  if (ret == 0)
    {
      ret = cec_status_clear(session);
    }
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  return (value & CEC_TX_STATUS_GOOD) != 0u ? 0 : -EREMOTEIO;
}

static int cec_restore_snapshot(
  struct bcm2711_hdmi_cec_session_s *session)
{
  uint32_t offsets[CEC_COUNT];
  uint32_t control1;
  uint32_t control5;
  unsigned int i;
  int ret;

  ret = cec_mask_owned(session, true);
  if (ret == 0)
    {
      ret = cec_read(session, CEC_CNTRL_5, &control5);
      if (ret == 0)
        {
          ret = cec_reset(session, control5 & ~CEC_CNTRL_5_STATUS_MASK);
        }
    }
  cec_offsets(offsets);
  for (i = 1u; ret == 0 && i < 4u; i++)
    {
      ret = cec_write_verify(session, offsets[i], session->saved[i]);
    }
  if (ret == 0)
    {
      ret = cec_write_verify(session, CEC_CNTRL_5,
                             session->saved[4] &
                             ~(CEC_TX_SW_RESET | CEC_RX_SW_RESET));
    }
  if (ret == 0)
    {
      control1 = session->saved[0] &
                 ~(CEC_START_XMIT_BEGIN | CEC_CLEAR_RECEIVE_OFF);
      ret = cec_write_verify_masked(session, CEC_CNTRL_1, control1,
                                    CEC_CNTRL_1_STATUS_MASK);
    }
  for (i = 5u; ret == 0 && i < CEC_COUNT; i++)
    {
      ret = cec_write_verify(session, offsets[i], session->saved[i]);
    }
  if (ret == 0)
    {
      ret = cec_status_clear(session);
    }
  if (ret == 0)
    {
      ret = cec_mask_owned(session, session->saved_mask != 0u);
    }
  return ret;
}

int bcm2711_hdmi_cec_session_stop(
  struct bcm2711_hdmi_cec_session_s *session)
{
  int ret;

  if (!cec_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->enabled)
    {
      return 0;
    }
  ret = cec_restore_snapshot(session);
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  session->enabled = false;
  session->snapshot_valid = false;
  return 0;
}

int bcm2711_hdmi_cec_session_recover_close(
  struct bcm2711_hdmi_cec_session_s *session)
{
  int ret;

  if (!cec_valid(session))
    {
      return -ENODEV;
    }
  if (!session->fault)
    {
      return session->enabled ? -EBUSY : 0;
    }
  ret = session->snapshot_valid ? cec_restore_snapshot(session) : 0;
  if (ret < 0)
    {
      session->last_error = ret;
      return ret;
    }
  session->enabled = false;
  session->snapshot_valid = false;
  session->fault = false;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_cec_session_uninitialize(
  struct bcm2711_hdmi_cec_session_s *session)
{
  if (!cec_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault || session->enabled || session->snapshot_valid)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_hdmi_cec_session_receive(
  struct bcm2711_hdmi_cec_session_s *session, uint8_t *message,
  size_t *length)
{
  uint32_t control;
  uint32_t word;
  unsigned int bytes;
  unsigned int i;
  int ret;

  if (!cec_valid(session) || message == NULL || length == NULL)
    {
      return !cec_valid(session) ? -ENODEV : -EINVAL;
    }
  if (session->fault || !session->enabled)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  ret = cec_read(session, CEC_CNTRL_1, &control);
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  if ((control & CEC_RX_EOM) == 0u)
    {
      return -ENOENT;
    }
  if ((control & CEC_RX_STATUS_GOOD) == 0u)
    {
      return cec_fault(session, -EBADMSG);
    }
  bytes = 1u + ((control & CEC_REC_WRD_CNT_MASK) >>
                CEC_REC_WRD_CNT_SHIFT);
  if (bytes > BCM2711_HDMI_CEC_MAX_MESSAGE)
    {
      return cec_fault(session, -EBADMSG);
    }
  if (*length < bytes)
    {
      return -ENOSPC;
    }
  for (i = 0u; i < bytes; i += 4u)
    {
      ret = cec_read(session, CEC_RX_DATA + (i >> 2) * 4u, &word);
      if (ret < 0)
        {
          return cec_fault(session, ret);
        }
      for (unsigned int byte = 0u; byte < 4u && i + byte < bytes; byte++)
        {
          message[i + byte] = (uint8_t)(word >> (byte * 8u));
        }
    }
  control |= CEC_CLEAR_RECEIVE_OFF;
  ret = cec_write(session, CEC_CNTRL_1, control);
  if (ret == 0)
    {
      control &= ~CEC_CLEAR_RECEIVE_OFF;
      ret = cec_write_verify_masked(session, CEC_CNTRL_1, control,
                                    CEC_CNTRL_1_STATUS_MASK);
    }
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  ret = cec_status_clear(session);
  if (ret < 0)
    {
      return cec_fault(session, ret);
    }
  *length = bytes;
  return 0;
}
