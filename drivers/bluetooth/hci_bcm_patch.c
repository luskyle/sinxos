/****************************************************************************
 * drivers/bluetooth/hci_bcm_patch.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_bcm_patch.h"

static bool wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

int hci_bcm_patch_validate(const uint8_t *blob, size_t size,
                           unsigned int max_commands,
                           unsigned int *command_count)
{
  if (blob == NULL || size == 0 || command_count == NULL ||
      wraps(blob, size))
    {
      return -EINVAL;
    }
  if (max_commands == 0 || max_commands > HCI_BCM_PATCH_MAX_COMMANDS)
    {
      return -ERANGE;
    }
  size_t offset = 0;
  unsigned int count = 0;
  while (offset < size)
    {
      if (size - offset < 3u)
        {
          return -EPROTO;
        }
      size_t parameters = blob[offset + 2];
      if (size - offset - 3u < parameters)
        {
          return -EPROTO;
        }
      if (++count > max_commands)
        {
          return -ERANGE;
        }
      offset += 3u + parameters;
    }
  *command_count = count;
  return 0;
}

static int send_verified(struct hci_transport_s *transport,
                         const struct hci_bcm_patch_config_s *config,
                         uint16_t opcode, const uint8_t *parameters,
                         size_t parameter_length)
{
  struct hci_transport_response_s response;
  int ret = hci_transport_exchange(transport, opcode, parameters,
                                   parameter_length, &response,
                                   config->command_timeout_us,
                                   config->event_callback,
                                   config->event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (!response.complete || response.result.opcode != opcode)
    {
      return -EPROTO;
    }
  return response.result.status == 0 ? 0 : -EIO;
}

int hci_bcm_patch_download(struct hci_transport_s *transport,
                           const struct hci_bcm_patch_config_s *config)
{
  if (transport == NULL || config == NULL || config->delay_us == NULL ||
      config->command_timeout_us == 0 ||
      config->command_timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  unsigned int commands;
  int ret = hci_bcm_patch_validate(config->blob, config->size,
                                   config->max_commands, &commands);
  if (ret < 0)
    {
      return ret;
    }

  ret = send_verified(transport, config, HCI_BCM_OP_DOWNLOAD_MINIDRIVER,
                      NULL, 0);
  if (ret < 0)
    {
      return ret;
    }
  config->delay_us(config->delay_context, HCI_BCM_PATCH_START_DELAY_US);

  size_t offset = 0;
  for (unsigned int i = 0; i < commands; i++)
    {
      uint16_t opcode = little16(config->blob + offset);
      size_t length = config->blob[offset + 2];
      ret = send_verified(transport, config, opcode,
                          config->blob + offset + 3, length);
      if (ret < 0)
        {
          return ret;
        }
      offset += 3u + length;
    }
  config->delay_us(config->delay_context, HCI_BCM_PATCH_LAUNCH_DELAY_US);
  return 0;
}
