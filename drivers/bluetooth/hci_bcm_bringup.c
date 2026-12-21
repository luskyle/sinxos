/****************************************************************************
 * drivers/bluetooth/hci_bcm_bringup.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_bcm_bringup.h"

static enum hci_bcm_model_e model_from_subversion(uint16_t subversion)
{
  switch (subversion)
    {
      case 0x6119u:
        return HCI_BCM_MODEL_4345C0;
      case 0x6606u:
        return HCI_BCM_MODEL_4345C5;
      default:
        return HCI_BCM_MODEL_UNKNOWN;
    }
}

static int reset_version(struct hci_transport_s *transport,
                         const struct hci_bcm_bringup_config_s *config,
                         struct hci_local_version_s *version,
                         enum hci_bcm_model_e *model)
{
  int ret = hci_controller_reset(transport, config->command_timeout_us,
                                 config->event_callback,
                                 config->event_argument);
  if (ret < 0)
    {
      return ret;
    }
  config->delay_us(config->delay_context, HCI_BCM_RESET_SETTLE_US);
  ret = hci_controller_read_local_version(transport, version,
                                          config->command_timeout_us,
                                          config->event_callback,
                                          config->event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (version->manufacturer != HCI_BCM_MANUFACTURER)
    {
      return -ENOTSUP;
    }
  *model = model_from_subversion(version->lmp_subversion);
  return *model == HCI_BCM_MODEL_UNKNOWN ? -ENOTSUP : 0;
}

int hci_bcm_bringup(struct hci_transport_s *transport,
                    const struct hci_bcm_bringup_config_s *config,
                    struct hci_bcm_bringup_result_s *result)
{
  if (transport == NULL || config == NULL || result == NULL ||
      config->delay_us == NULL || config->command_timeout_us == 0 ||
      config->command_timeout_us > 1000000u ||
      (config->patch_model != HCI_BCM_MODEL_4345C0 &&
       config->patch_model != HCI_BCM_MODEL_4345C5))
    {
      return -EINVAL;
    }
  unsigned int commands;
  int ret = hci_bcm_patch_validate(config->patch, config->patch_size,
                                   config->max_commands, &commands);
  if (ret < 0)
    {
      return ret;
    }

  struct hci_bcm_bringup_result_s local;
  memset(&local, 0, sizeof(local));
  ret = reset_version(transport, config, &local.before, &local.model);
  if (ret < 0)
    {
      return ret;
    }
  if (local.model != config->patch_model)
    {
      return -EACCES;
    }

  struct hci_bcm_patch_config_s patch =
  {
    .blob = config->patch,
    .size = config->patch_size,
    .max_commands = config->max_commands,
    .command_timeout_us = config->command_timeout_us,
    .event_callback = config->event_callback,
    .event_argument = config->event_argument,
    .delay_us = config->delay_us,
    .delay_context = config->delay_context
  };
  ret = hci_bcm_patch_download(transport, &patch);
  if (ret < 0)
    {
      return ret;
    }

  enum hci_bcm_model_e after_model;
  ret = reset_version(transport, config, &local.after, &after_model);
  if (ret < 0)
    {
      return ret;
    }
  if (after_model != local.model)
    {
      return -EPROTO;
    }
  ret = hci_controller_read_bd_addr(transport, &local.bd_addr,
                                    config->command_timeout_us,
                                    config->event_callback,
                                    config->event_argument);
  if (ret < 0)
    {
      return ret;
    }
  local.patch_commands = commands;
  *result = local;
  return 0;
}
