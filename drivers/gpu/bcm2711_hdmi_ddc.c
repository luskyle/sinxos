/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_ddc.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_ddc.h"

/* Register layout and transaction sequence follow Linux v6.6 i2c-brcmstb.c. */
#define DDC_SLAVE 0x00u
#define DDC_DATAIN 0x04u
#define DDC_COUNT 0x24u
#define DDC_CONTROL 0x28u
#define DDC_ENABLE 0x2cu
#define DDC_DATAOUT 0x30u
#define DDC_CONTROL_HI 0x50u
#define DDC_AUTO_CTRL0 0x26cu

#define DDC_CTL_DTF_MASK 3u
#define DDC_CTL_RD 1u
#define DDC_CTL_DIV_CLK (UINT32_C(1) << 7)
#define DDC_CTL_97K (UINT32_C(1) << 4)
#define DDC_EN_DONE (UINT32_C(1) << 1)
#define DDC_EN_NOACK (UINT32_C(1) << 2)
#define DDC_EN_NOSTART (UINT32_C(1) << 5)
#define DDC_EN_NOSTOP (UINT32_C(1) << 4)
#define DDC_EN_RESTART (UINT32_C(1) << 6)
#define DDC_EN_ENABLE 1u
#define DDC_AUTO_RELEASE (UINT32_C(1) << 1)
#define DDC_WORDS 8u
#define DDC_BYTES_PER_WORD 4u
#define DDC_CHUNK (DDC_WORDS * DDC_BYTES_PER_WORD)
#define DDC_TIMEOUT_US 100000u
#define DDC_SEGMENT_ADDRESS 0x30u

struct ddc_command_s
{
  uint8_t address;
  uint8_t count;
  bool read;
  uint8_t data[DDC_CHUNK];
  uint32_t condition;
};

static bool ddc_valid(const struct bcm2711_hdmi_ddc_s *ddc)
{
  return ddc != NULL && ddc->identity == ddc && ddc->ready &&
         ddc->ops.read != NULL && ddc->ops.write != NULL &&
         ddc->ops.barrier != NULL && ddc->ops.now_us != NULL &&
         ddc->ops.relax != NULL && ddc->poll_limit != 0u;
}

static int ddc_read(struct bcm2711_hdmi_ddc_s *ddc, uint32_t offset,
                    uint32_t *value)
{
  int ret = ddc->ops.read(ddc->ops.context, offset, value);

  if (ret > 0 || (ret == 0 && *value == UINT32_MAX))
    {
      ret = -EIO;
    }
  ddc->ops.barrier(ddc->ops.context);
  return ret;
}

static int ddc_write(struct bcm2711_hdmi_ddc_s *ddc, uint32_t offset,
                     uint32_t value)
{
  int ret = ddc->ops.write(ddc->ops.context, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  ddc->ops.barrier(ddc->ops.context);
  return ret;
}

static int ddc_write_verify(struct bcm2711_hdmi_ddc_s *ddc, uint32_t offset,
                            uint32_t value)
{
  uint32_t actual;
  int ret = ddc_write(ddc, offset, value);

  if (ret == 0)
    {
      ret = ddc_read(ddc, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int ddc_wait_idle(struct bcm2711_hdmi_ddc_s *ddc)
{
  uint64_t start = ddc->ops.now_us(ddc->ops.context);
  unsigned int polls;

  for (polls = 0; polls < ddc->poll_limit; polls++)
    {
      uint32_t value;
      int ret = ddc_read(ddc, DDC_ENABLE, &value);

      if (ret < 0)
        {
          return ret;
        }
      if ((value & DDC_EN_DONE) == 0u)
        {
          return 0;
        }
      if (ddc->ops.now_us(ddc->ops.context) - start >= DDC_TIMEOUT_US)
        {
          return -ETIMEDOUT;
        }
      ddc->ops.relax(ddc->ops.context);
    }
  return -ETIMEDOUT;
}

static int ddc_complete(struct bcm2711_hdmi_ddc_s *ddc)
{
  uint64_t start = ddc->ops.now_us(ddc->ops.context);
  unsigned int polls;

  for (polls = 0; polls < ddc->poll_limit; polls++)
    {
      uint32_t value;
      int ret = ddc_read(ddc, DDC_ENABLE, &value);

      if (ret < 0)
        {
          return ret;
        }
      if ((value & DDC_EN_DONE) != 0u)
        {
          if ((value & DDC_EN_NOACK) != 0u)
            {
              return -EREMOTEIO;
            }
          return 0;
        }
      if (ddc->ops.now_us(ddc->ops.context) - start >= DDC_TIMEOUT_US)
        {
          return -ETIMEDOUT;
        }
      ddc->ops.relax(ddc->ops.context);
    }
  return -ETIMEDOUT;
}

static int ddc_issue(struct bcm2711_hdmi_ddc_s *ddc,
                     const struct ddc_command_s *command)
{
  unsigned int word;
  uint32_t current;
  uint32_t ctl;
  int ret;

  ret = ddc_wait_idle(ddc);
  if (ret == 0)
    {
      ret = ddc_write_verify(ddc, DDC_CONTROL_HI,
                             ddc->saved_bsc[4] | (UINT32_C(1) << 6));
    }
  if (ret == 0)
    {
      ret = ddc_read(ddc, DDC_CONTROL, &current);
      ctl = (current & ~DDC_CTL_DTF_MASK) |
            (command->read ? DDC_CTL_RD : 0u);
    }
  if (ret == 0)
    {
      ret = ddc_write_verify(ddc, DDC_CONTROL, ctl);
    }
  if (ret == 0)
    {
      ret = ddc_write(ddc, DDC_SLAVE,
                      (uint32_t)command->address << 1 |
                      (command->read ? 1u : 0u));
    }
  if (ret == 0)
    {
      ret = ddc_write(ddc, DDC_COUNT, command->count);
    }
  for (word = 0; ret == 0 && !command->read && word < DDC_WORDS; word++)
    {
      uint32_t packed = 0u;
      unsigned int byte;

      if (word * DDC_BYTES_PER_WORD >= command->count)
        {
          break;
        }
      for (byte = 0; byte < DDC_BYTES_PER_WORD; byte++)
        {
          unsigned int position = word * DDC_BYTES_PER_WORD + byte;
          if (position < command->count)
            {
              packed |= (uint32_t)command->data[position] <<
                        (byte * 8u);
            }
        }
      ret = ddc_write(ddc, DDC_DATAIN + word * 4u, packed);
    }
  if (ret == 0)
    {
      ret = ddc_write(ddc, DDC_ENABLE,
                      DDC_EN_ENABLE | command->condition);
    }
  if (ret == 0)
    {
      ret = ddc_complete(ddc);
    }
  return ret;
}

static int ddc_end_command(struct bcm2711_hdmi_ddc_s *ddc)
{
  int first = 0;
  int ret;
  ret = ddc_write(ddc, DDC_COUNT, 0u);
  if (ret < 0)
    {
      first = ret;
    }
  ret = ddc_write(ddc, DDC_ENABLE, 0u);
  if (ret < 0 && first == 0)
    {
      first = ret;
    }
  return first;
}

static int ddc_restore(struct bcm2711_hdmi_ddc_s *ddc)
{
  int first = 0;
  int ret;

  ret = ddc_end_command(ddc);
  if (ret < 0)
    {
      first = ret;
    }
  if (first == 0 && ddc->snapshot_valid)
    {
      ret = ddc_write_verify(ddc, DDC_CONTROL_HI,
                             ddc->saved_bsc[4]);
      if (ret < 0)
        {
          first = ret;
        }
      ret = ddc_write_verify(ddc, DDC_CONTROL,
                             ddc->saved_bsc[2]);
      if (ret < 0 && first == 0)
        {
          first = ret;
        }
      ret = ddc_write_verify(ddc, DDC_AUTO_CTRL0,
                             ddc->saved_auto);
      if (ret < 0 && first == 0)
        {
          first = ret;
        }
    }
  return first;
}

int bcm2711_hdmi_ddc_initialize(
  struct bcm2711_hdmi_ddc_s *ddc,
  const struct bcm2711_hdmi_ddc_ops_s *ops, unsigned int poll_limit)
{
  if (ddc == NULL || ops == NULL || ops->read == NULL ||
      ops->write == NULL || ops->barrier == NULL ||
      ops->now_us == NULL || ops->relax == NULL ||
      poll_limit == 0u || ddc->identity != NULL)
    {
      return -EINVAL;
    }
  memset(ddc, 0, sizeof(*ddc));
  ddc->ops = *ops;
  ddc->poll_limit = poll_limit;
  ddc->identity = ddc;
  ddc->ready = true;
  return 0;
}

static int ddc_read_edid_block(
  struct bcm2711_hdmi_ddc_s *ddc, unsigned int block,
  uint8_t output[BCM2711_HDMI_DDC_MAX_BLOCK])
{
  struct ddc_command_s command;
  uint8_t segment = (uint8_t)(block >> 1);
  uint8_t start = (uint8_t)((block & 1u) * BCM2711_HDMI_DDC_MAX_BLOCK);
  uint8_t candidate[BCM2711_HDMI_DDC_MAX_BLOCK];
  uint32_t data;
  unsigned int offset;
  unsigned int word;
  unsigned int byte;
  int ret = 0;

  memset(&command, 0, sizeof(command));
  if (block >= 2u)
    {
      command.address = DDC_SEGMENT_ADDRESS;
      command.count = 1u;
      command.data[0] = segment;
      command.condition = DDC_EN_RESTART | DDC_EN_NOSTOP;
      ret = ddc_issue(ddc, &command);
      ret = ret < 0 ? ret : ddc_end_command(ddc);
    }
  if (ret == 0)
    {
      memset(&command, 0, sizeof(command));
      command.address = BCM2711_HDMI_DDC_EDID_ADDRESS;
      command.count = 1u;
      command.data[0] = start;
      command.condition = DDC_EN_RESTART | DDC_EN_NOSTOP;
      ret = ddc_issue(ddc, &command);
      ret = ret < 0 ? ret : ddc_end_command(ddc);
    }
  for (offset = 0; ret == 0 && offset < BCM2711_HDMI_DDC_MAX_BLOCK;
       offset += DDC_CHUNK)
    {
      unsigned int chunk = BCM2711_HDMI_DDC_MAX_BLOCK - offset;
      if (chunk > DDC_CHUNK)
        {
          chunk = DDC_CHUNK;
        }
      memset(&command, 0, sizeof(command));
      command.address = BCM2711_HDMI_DDC_EDID_ADDRESS;
      command.count = (uint8_t)chunk;
      command.read = true;
      command.condition = offset == 0u ?
        DDC_EN_NOSTOP : DDC_EN_NOSTART | DDC_EN_NOSTOP;
      if (offset + chunk == BCM2711_HDMI_DDC_MAX_BLOCK)
        {
          command.condition &= ~DDC_EN_NOSTOP;
        }
      ret = ddc_issue(ddc, &command);
      if (ret == 0)
        {
          for (word = 0; word < DDC_WORDS; word++)
            {
              ret = ddc_read(ddc, DDC_DATAOUT + word * 4u, &data);
              if (ret < 0)
                {
                  break;
                }
              for (byte = 0; byte < DDC_BYTES_PER_WORD; byte++)
                {
                  unsigned int position = word * DDC_BYTES_PER_WORD + byte;
                  if (position < chunk)
                    {
                      candidate[offset + position] =
                        (uint8_t)(data >> (byte * 8u));
                    }
                }
            }
        }
      ret = ret < 0 ? ret : ddc_end_command(ddc);
    }
  if (ret == 0)
    {
      memcpy(output, candidate, sizeof(candidate));
    }
  return ret;
}

int bcm2711_hdmi_ddc_read_edid_block(
  struct bcm2711_hdmi_ddc_s *ddc, unsigned int block,
  uint8_t output[BCM2711_HDMI_DDC_MAX_BLOCK])
{
  static const uint32_t offsets[6] =
  {
    DDC_SLAVE, DDC_COUNT, DDC_CONTROL,
    DDC_ENABLE, DDC_CONTROL_HI, DDC_AUTO_CTRL0
  };
  uint32_t value;
  unsigned int index;
  int ret;

  if (!ddc_valid(ddc) || output == NULL || block > UINT32_MAX / 128u)
    {
      return -EINVAL;
    }
  if (ddc->fault)
    {
      return -EUCLEAN;
    }
  if (ddc->active)
    {
      return -EBUSY;
    }
  for (index = 0; index < 6u; index++)
    {
      ret = ddc_read(ddc, offsets[index], &value);
      if (ret < 0)
        {
          return ret;
        }
      if (index < 5u)
        {
          ddc->saved_bsc[index] = value;
        }
      else
        {
          ddc->saved_auto = value;
        }
    }
  ddc->snapshot_valid = true;
  ddc->active = true;
  ret = ddc_wait_idle(ddc);
  if (ret == 0)
    {
      ret = ddc_write(ddc, DDC_AUTO_CTRL0, DDC_AUTO_RELEASE);
    }
  if (ret == 0)
    {
      ret = ddc_write_verify(ddc, DDC_CONTROL_HI,
                             ddc->saved_bsc[4] | (UINT32_C(1) << 6));
    }
  if (ret == 0)
    {
      ret = ddc_write_verify(ddc, DDC_CONTROL,
                             (ddc->saved_bsc[2] & ~DDC_CTL_DTF_MASK) |
                             DDC_CTL_DIV_CLK | DDC_CTL_97K);
    }
  if (ret == 0)
    {
      ret = ddc_read_edid_block(ddc, block, output);
    }
  if (ret == 0)
    {
      ret = ddc_restore(ddc);
    }
  ddc->active = false;
  if (ret < 0)
    {
      ddc->fault = true;
    }
  return ret;
}

int bcm2711_hdmi_ddc_recover_close(struct bcm2711_hdmi_ddc_s *ddc)
{
  int ret;

  if (!ddc_valid(ddc))
    {
      return -ENODEV;
    }
  if (!ddc->fault)
    {
      return ddc->active ? -EBUSY : 0;
    }
  ret = ddc->snapshot_valid ? ddc_restore(ddc) : 0;
  if (ret < 0)
    {
      return ret;
    }
  ddc->active = false;
  ddc->fault = false;
  return 0;
}

int bcm2711_hdmi_ddc_uninitialize(struct bcm2711_hdmi_ddc_s *ddc)
{
  if (!ddc_valid(ddc))
    {
      return -ENODEV;
    }
  if (ddc->fault || ddc->active)
    {
      return ddc->fault ? -EUCLEAN : -EBUSY;
    }
  memset(ddc, 0, sizeof(*ddc));
  return 0;
}
