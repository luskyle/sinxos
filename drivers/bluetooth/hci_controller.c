/****************************************************************************
 * drivers/bluetooth/hci_controller.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_controller.h"

static int complete(struct hci_transport_s *transport, uint16_t opcode,
                    struct hci_h4_command_result_s *result,
                    unsigned int timeout_us,
                    hci_transport_event_fn callback, void *argument)
{
  struct hci_transport_response_s response;
  int ret = hci_transport_exchange(transport, opcode, NULL, 0, &response,
                                   timeout_us, callback, argument);
  if (ret < 0)
    {
      return ret;
    }
  if (!response.complete || response.result.opcode != opcode)
    {
      return -EPROTO;
    }
  if (response.result.status != 0)
    {
      return -EIO;
    }
  *result = response.result;
  return 0;
}

static int no_response(struct hci_transport_s *transport, uint16_t opcode,
                       const uint8_t *parameters, size_t parameter_length,
                       unsigned int timeout_us,
                       hci_transport_event_fn callback, void *argument)
{
  struct hci_transport_response_s response;
  int ret = hci_transport_exchange(transport, opcode, parameters,
                                   parameter_length, &response, timeout_us,
                                   callback, argument);
  if (ret < 0)
    {
      return ret;
    }
  if (!response.complete || response.result.opcode != opcode)
    {
      return -EPROTO;
    }
  if (response.result.status != 0)
    {
      return -EIO;
    }
  return response.result.return_parameters_length == 0 ? 0 : -EPROTO;
}

static int complete_exchange(
  struct hci_transport_s *transport, uint16_t opcode,
  const uint8_t *parameters, size_t parameter_length,
  struct hci_h4_command_result_s *result, unsigned int timeout_us,
  hci_transport_event_fn callback, void *argument)
{
  struct hci_transport_response_s response;
  int ret = hci_transport_exchange(transport, opcode, parameters,
                                   parameter_length, &response, timeout_us,
                                   callback, argument);
  if (ret < 0)
    {
      return ret;
    }
  if (!response.complete || response.result.opcode != opcode)
    {
      return -EPROTO;
    }
  if (response.result.status != 0)
    {
      return -EIO;
    }
  *result = response.result;
  return 0;
}

static int command_status(
  struct hci_transport_s *transport, uint16_t opcode,
  const uint8_t *parameters, size_t parameter_length,
  unsigned int timeout_us, hci_transport_event_fn callback, void *argument)
{
  struct hci_transport_response_s response;
  int ret = hci_transport_exchange(transport, opcode, parameters,
                                   parameter_length, &response, timeout_us,
                                   callback, argument);
  if (ret < 0)
    {
      return ret;
    }
  if (response.complete)
    {
      return -EPROTO;
    }
  return response.result.status == 0 ? 0 : -EIO;
}

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

int hci_controller_reset(struct hci_transport_s *transport,
                         unsigned int timeout_us,
                         hci_transport_event_fn event_callback,
                         void *event_argument)
{
  struct hci_h4_command_result_s result;
  int ret = complete(transport, HCI_OP_RESET, &result, timeout_us,
                     event_callback, event_argument);
  return ret < 0 ? ret :
    result.return_parameters_length == 0 ? 0 : -EPROTO;
}

int hci_controller_read_local_version(
  struct hci_transport_s *transport, struct hci_local_version_s *version,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (version == NULL)
    {
      return -EINVAL;
    }
  struct hci_h4_command_result_s result;
  int ret = complete(transport, HCI_OP_READ_LOCAL_VERSION, &result,
                     timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (result.return_parameters_length != 8u)
    {
      return -EPROTO;
    }
  const uint8_t *p = result.return_parameters;
  struct hci_local_version_s parsed =
  {
    .hci_version = p[0],
    .hci_revision = little16(p + 1),
    .lmp_version = p[3],
    .manufacturer = little16(p + 4),
    .lmp_subversion = little16(p + 6)
  };
  *version = parsed;
  return 0;
}

int hci_controller_read_local_commands(
  struct hci_transport_s *transport, struct hci_supported_commands_s *commands,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (commands == NULL)
    {
      return -EINVAL;
    }
  struct hci_h4_command_result_s result;
  int ret = complete(transport, HCI_OP_READ_LOCAL_COMMANDS, &result,
                     timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (result.return_parameters_length != HCI_SUPPORTED_COMMANDS_SIZE)
    {
      return -EPROTO;
    }
  struct hci_supported_commands_s parsed;
  memcpy(parsed.bytes, result.return_parameters, sizeof(parsed.bytes));
  *commands = parsed;
  return 0;
}

int hci_controller_read_local_features(
  struct hci_transport_s *transport, struct hci_local_features_s *features,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (features == NULL)
    {
      return -EINVAL;
    }
  struct hci_h4_command_result_s result;
  int ret = complete(transport, HCI_OP_READ_LOCAL_FEATURES, &result,
                     timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (result.return_parameters_length != HCI_LOCAL_FEATURES_SIZE)
    {
      return -EPROTO;
    }
  struct hci_local_features_s parsed;
  memcpy(parsed.bytes, result.return_parameters, sizeof(parsed.bytes));
  *features = parsed;
  return 0;
}

int hci_controller_read_buffer_size(
  struct hci_transport_s *transport, struct hci_buffer_size_s *buffer,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (buffer == NULL)
    {
      return -EINVAL;
    }
  struct hci_h4_command_result_s result;
  int ret = complete(transport, HCI_OP_READ_BUFFER_SIZE, &result,
                     timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (result.return_parameters_length != 7u)
    {
      return -EPROTO;
    }
  const uint8_t *p = result.return_parameters;
  struct hci_buffer_size_s parsed =
  {
    .acl_mtu = little16(p),
    .sco_mtu = p[2],
    .acl_max_packets = little16(p + 3),
    .sco_max_packets = little16(p + 5)
  };
  *buffer = parsed;
  return 0;
}

int hci_controller_read_bd_addr(
  struct hci_transport_s *transport, struct hci_bd_addr_s *address,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (address == NULL)
    {
      return -EINVAL;
    }
  struct hci_h4_command_result_s result;
  int ret = complete(transport, HCI_OP_READ_BD_ADDR, &result, timeout_us,
                     event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (result.return_parameters_length != 6u)
    {
      return -EPROTO;
    }
  struct hci_bd_addr_s parsed;
  memcpy(parsed.bytes, result.return_parameters, sizeof(parsed.bytes));
  *address = parsed;
  return 0;
}

int hci_controller_set_event_mask(
  struct hci_transport_s *transport, const uint8_t events[8],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (events == NULL)
    {
      return -EINVAL;
    }
  return no_response(transport, HCI_OP_SET_EVENT_MASK, events,
                     HCI_EVENT_MASK_SIZE, timeout_us, event_callback,
                     event_argument);
}

int hci_controller_le_set_event_mask(
  struct hci_transport_s *transport, const uint8_t events[8],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (events == NULL)
    {
      return -EINVAL;
    }
  return no_response(transport, HCI_OP_LE_SET_EVENT_MASK, events,
                     HCI_EVENT_MASK_SIZE, timeout_us, event_callback,
                     event_argument);
}

int hci_controller_write_scan_enable(
  struct hci_transport_s *transport, uint8_t scan_enable,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if ((scan_enable &
       ~(HCI_SCAN_ENABLE_INQUIRY | HCI_SCAN_ENABLE_PAGE)) != 0)
    {
      return -EINVAL;
    }
  return no_response(transport, HCI_OP_WRITE_SCAN_ENABLE, &scan_enable, 1,
                     timeout_us, event_callback, event_argument);
}

int hci_controller_write_le_host_support(
  struct hci_transport_s *transport, bool le_supported,
  bool simultaneous_le_host, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (simultaneous_le_host && !le_supported)
    {
      return -EINVAL;
    }
  uint8_t parameters[2] =
    {le_supported ? 1u : 0u, simultaneous_le_host ? 1u : 0u};
  return no_response(transport, HCI_OP_WRITE_LE_HOST_SUPPORT, parameters,
                     sizeof(parameters), timeout_us, event_callback,
                     event_argument);
}

int hci_controller_le_set_scan_parameters(
  struct hci_transport_s *transport,
  const struct hci_le_scan_parameters_s *parameters, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (parameters == NULL || parameters->interval < 4u ||
      parameters->interval > 0x4000u || parameters->window < 4u ||
      parameters->window > parameters->interval ||
      (parameters->scan_type != HCI_LE_SCAN_TYPE_PASSIVE &&
       parameters->scan_type != HCI_LE_SCAN_TYPE_ACTIVE) ||
      (parameters->address_type != HCI_LE_ADDRESS_PUBLIC &&
       parameters->address_type != HCI_LE_ADDRESS_RANDOM) ||
      (parameters->filter_policy != HCI_LE_SCAN_FILTER_ACCEPT_ALL &&
       parameters->filter_policy != HCI_LE_SCAN_FILTER_WHITELIST))
    {
      return -EINVAL;
    }
  uint8_t command[7];
  command[0] = parameters->scan_type;
  command[1] = (uint8_t)(parameters->interval & 0xffu);
  command[2] = (uint8_t)(parameters->interval >> 8);
  command[3] = (uint8_t)(parameters->window & 0xffu);
  command[4] = (uint8_t)(parameters->window >> 8);
  command[5] = parameters->address_type;
  command[6] = parameters->filter_policy;
  return no_response(transport, HCI_OP_LE_SET_SCAN_PARAMETERS, command,
                     sizeof(command), timeout_us, event_callback,
                     event_argument);
}

int hci_controller_le_set_scan_enable(
  struct hci_transport_s *transport, bool enable, bool filter_duplicates,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  uint8_t parameters[2] = {enable ? 1u : 0u,
                           filter_duplicates ? 1u : 0u};
  return no_response(transport, HCI_OP_LE_SET_SCAN_ENABLE, parameters,
                     sizeof(parameters), timeout_us, event_callback,
                     event_argument);
}

int hci_controller_le_set_advertising_parameters(
  struct hci_transport_s *transport,
  const struct hci_le_advertising_parameters_s *parameters,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (parameters == NULL || parameters->interval_min < 0x0020u ||
      parameters->interval_max < parameters->interval_min ||
      parameters->interval_max > 0x4000u ||
      parameters->type > HCI_LE_ADV_TYPE_NONCONNECTABLE_UNDIRECTED ||
      parameters->own_address_type > HCI_LE_OWN_ADDRESS_RANDOM_IDENTITY ||
      parameters->peer_address_type > HCI_LE_OWN_ADDRESS_RANDOM_IDENTITY ||
      parameters->channel_map == 0 ||
      (parameters->channel_map & ~HCI_LE_ADV_CHANNELS_ALL) != 0 ||
      (parameters->filter_policy != HCI_LE_ADV_FILTER_ACCEPT_ALL &&
       parameters->filter_policy != HCI_LE_ADV_FILTER_WHITELIST))
    {
      return -EINVAL;
    }
  uint8_t command[15];
  command[0] = (uint8_t)(parameters->interval_min & 0xffu);
  command[1] = (uint8_t)(parameters->interval_min >> 8);
  command[2] = (uint8_t)(parameters->interval_max & 0xffu);
  command[3] = (uint8_t)(parameters->interval_max >> 8);
  command[4] = parameters->type;
  command[5] = parameters->own_address_type;
  command[6] = parameters->peer_address_type;
  memcpy(command + 7, parameters->peer_address,
         sizeof(parameters->peer_address));
  command[13] = parameters->channel_map;
  command[14] = parameters->filter_policy;
  return no_response(transport, HCI_OP_LE_SET_ADVERTISING_PARAMETERS,
                     command, sizeof(command), timeout_us, event_callback,
                     event_argument);
}

static int set_advertising_payload(
  struct hci_transport_s *transport, uint16_t opcode, const uint8_t *data,
  size_t length, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (length > HCI_LE_ADVERTISING_DATA_MAX ||
      (length != 0 && data == NULL))
    {
      return -EINVAL;
    }
  uint8_t command[HCI_LE_ADVERTISING_DATA_MAX + 1];
  memset(command, 0, sizeof(command));
  command[0] = (uint8_t)length;
  if (length != 0)
    {
      memcpy(command + 1, data, length);
    }
  return no_response(transport, opcode, command, sizeof(command), timeout_us,
                     event_callback, event_argument);
}

int hci_controller_le_set_advertising_data(
  struct hci_transport_s *transport, const uint8_t *data, size_t length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  return set_advertising_payload(transport, HCI_OP_LE_SET_ADVERTISING_DATA,
                                 data, length, timeout_us, event_callback,
                                 event_argument);
}

int hci_controller_le_set_scan_response_data(
  struct hci_transport_s *transport, const uint8_t *data, size_t length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  return set_advertising_payload(transport, HCI_OP_LE_SET_SCAN_RESPONSE_DATA,
                                 data, length, timeout_us, event_callback,
                                 event_argument);
}

int hci_controller_le_set_advertising_enable(
  struct hci_transport_s *transport, bool enable, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  uint8_t parameter = enable ? 1u : 0u;
  return no_response(transport, HCI_OP_LE_SET_ADVERTISING_ENABLE, &parameter,
                     sizeof(parameter), timeout_us, event_callback,
                     event_argument);
}

int hci_controller_le_create_connection(
  struct hci_transport_s *transport,
  const struct hci_le_connection_parameters_s *parameters,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (parameters == NULL || parameters->scan_interval < 4u ||
      parameters->scan_interval > 0x4000u || parameters->scan_window < 4u ||
      parameters->scan_window > parameters->scan_interval ||
      (parameters->filter_policy != HCI_LE_CONNECTION_FILTER_ACCEPT_ALL &&
       parameters->filter_policy != HCI_LE_CONNECTION_FILTER_WHITELIST))
    {
      return -EINVAL;
    }
  if ((parameters->peer_address_type != HCI_LE_ADDRESS_PUBLIC &&
       parameters->peer_address_type != HCI_LE_ADDRESS_RANDOM) ||
      parameters->own_address_type > HCI_LE_OWN_ADDRESS_RANDOM_IDENTITY ||
      parameters->interval_min < 0x0006u ||
      parameters->interval_min > 0x0c80u ||
      parameters->interval_max < parameters->interval_min ||
      parameters->interval_max > 0x0c80u || parameters->latency > 0x01f3u ||
      parameters->supervision_timeout < 0x000au ||
      parameters->supervision_timeout > 0x0c80u ||
      parameters->minimum_ce_length > parameters->maximum_ce_length ||
      (uint64_t)parameters->supervision_timeout * 4u <=
      (uint64_t)(parameters->latency + 1u) * parameters->interval_max)
    {
      return -EINVAL;
    }

  uint8_t command[25];
  command[0] = (uint8_t)(parameters->scan_interval & 0xffu);
  command[1] = (uint8_t)(parameters->scan_interval >> 8);
  command[2] = (uint8_t)(parameters->scan_window & 0xffu);
  command[3] = (uint8_t)(parameters->scan_window >> 8);
  command[4] = parameters->filter_policy;
  command[5] = parameters->peer_address_type;
  memcpy(command + 6, parameters->peer_address,
         sizeof(parameters->peer_address));
  command[12] = parameters->own_address_type;
  command[13] = (uint8_t)(parameters->interval_min & 0xffu);
  command[14] = (uint8_t)(parameters->interval_min >> 8);
  command[15] = (uint8_t)(parameters->interval_max & 0xffu);
  command[16] = (uint8_t)(parameters->interval_max >> 8);
  command[17] = (uint8_t)(parameters->latency & 0xffu);
  command[18] = (uint8_t)(parameters->latency >> 8);
  command[19] = (uint8_t)(parameters->supervision_timeout & 0xffu);
  command[20] = (uint8_t)(parameters->supervision_timeout >> 8);
  command[21] = (uint8_t)(parameters->minimum_ce_length & 0xffu);
  command[22] = (uint8_t)(parameters->minimum_ce_length >> 8);
  command[23] = (uint8_t)(parameters->maximum_ce_length & 0xffu);
  command[24] = (uint8_t)(parameters->maximum_ce_length >> 8);

  struct hci_transport_response_s response;
  int ret = hci_transport_exchange(
    transport, HCI_OP_LE_CREATE_CONNECTION, command, sizeof(command),
    &response, timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (response.complete)
    {
      return -EPROTO;
    }
  return response.result.status == 0 ? 0 : -EIO;
}

int hci_controller_le_create_connection_cancel(
  struct hci_transport_s *transport, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  return no_response(transport, HCI_OP_LE_CREATE_CONNECTION_CANCEL, NULL, 0,
                     timeout_us, event_callback, event_argument);
}

int hci_controller_disconnect(
  struct hci_transport_s *transport, uint16_t handle, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (handle > HCI_H4_ACL_HANDLE_MASK || reason == 0)
    {
      return -EINVAL;
    }
  uint8_t parameters[3] =
    {(uint8_t)handle, (uint8_t)(handle >> 8), reason};
  struct hci_transport_response_s response;
  int ret = hci_transport_exchange(
    transport, HCI_OP_DISCONNECT, parameters, sizeof(parameters), &response,
    timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (response.complete)
    {
      return -EPROTO;
    }
  return response.result.status == 0 ? 0 : -EIO;
}

int hci_controller_le_encrypt(
  struct hci_transport_s *transport, const uint8_t key[16],
  const uint8_t plaintext[16], uint8_t encrypted[16], unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (key == NULL || plaintext == NULL || encrypted == NULL)
    {
      return -EINVAL;
    }
  uint8_t parameters[32];
  memcpy(parameters, key, 16);
  memcpy(parameters + 16, plaintext, 16);
  struct hci_h4_command_result_s result;
  int ret = complete_exchange(transport, HCI_OP_LE_ENCRYPT, parameters,
                              sizeof(parameters), &result, timeout_us,
                              event_callback, event_argument);
  if (ret == 0 && result.return_parameters_length != 16u)
    {
      ret = -EPROTO;
    }
  if (ret == 0)
    {
      memcpy(encrypted, result.return_parameters, 16);
    }
  return ret;
}

int hci_controller_le_rand(
  struct hci_transport_s *transport, uint8_t random[8], unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (random == NULL)
    {
      return -EINVAL;
    }
  struct hci_h4_command_result_s result;
  int ret = complete_exchange(transport, HCI_OP_LE_RAND, NULL, 0, &result,
                              timeout_us, event_callback, event_argument);
  if (ret == 0 && result.return_parameters_length != 8u)
    {
      ret = -EPROTO;
    }
  if (ret == 0)
    {
      memcpy(random, result.return_parameters, 8);
    }
  return ret;
}

int hci_controller_le_ltk_request_reply(
  struct hci_transport_s *transport, uint16_t handle, const uint8_t ltk[16],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (handle > HCI_H4_ACL_HANDLE_MASK || ltk == NULL)
    {
      return -EINVAL;
    }
  uint8_t parameters[18] =
    {(uint8_t)handle, (uint8_t)(handle >> 8)};
  memcpy(parameters + 2, ltk, 16);
  struct hci_h4_command_result_s result;
  int ret = complete_exchange(
    transport, HCI_OP_LE_LTK_REQUEST_REPLY, parameters, sizeof(parameters),
    &result, timeout_us, event_callback, event_argument);
  if (ret == 0 &&
      (result.return_parameters_length != 2u ||
       little16(result.return_parameters) != handle))
    {
      ret = -EPROTO;
    }
  return ret;
}

int hci_controller_le_ltk_request_negative_reply(
  struct hci_transport_s *transport, uint16_t handle,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (handle > HCI_H4_ACL_HANDLE_MASK)
    {
      return -EINVAL;
    }
  uint8_t parameters[2] = {(uint8_t)handle, (uint8_t)(handle >> 8)};
  struct hci_h4_command_result_s result;
  int ret = complete_exchange(
    transport, HCI_OP_LE_LTK_REQUEST_NEGATIVE_REPLY, parameters,
    sizeof(parameters), &result, timeout_us, event_callback,
    event_argument);
  if (ret == 0 &&
      (result.return_parameters_length != 2u ||
       little16(result.return_parameters) != handle))
    {
      ret = -EPROTO;
    }
  return ret;
}

int hci_controller_le_start_encryption(
  struct hci_transport_s *transport, uint16_t handle,
  const uint8_t random[8], uint16_t ediv, const uint8_t ltk[16],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (handle > HCI_H4_ACL_HANDLE_MASK || random == NULL || ltk == NULL)
    {
      return -EINVAL;
    }
  uint8_t parameters[28] =
    {(uint8_t)handle, (uint8_t)(handle >> 8)};
  memcpy(parameters + 2, random, 8);
  parameters[10] = (uint8_t)ediv;
  parameters[11] = (uint8_t)(ediv >> 8);
  memcpy(parameters + 12, ltk, 16);
  return command_status(transport, HCI_OP_LE_START_ENCRYPTION, parameters,
                        sizeof(parameters), timeout_us, event_callback,
                        event_argument);
}

int hci_controller_le_generate_dhkey(
  struct hci_transport_s *transport, const uint8_t peer_public_key[64],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (peer_public_key == NULL)
    {
      return -EINVAL;
    }
  return command_status(transport, HCI_OP_LE_GENERATE_DHKEY,
                        peer_public_key, 64, timeout_us, event_callback,
                        event_argument);
}

int hci_controller_initialize(
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy,
  struct hci_controller_info_s *info, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (policy == NULL || info == NULL || policy->event_mask == NULL ||
      policy->le_host_mode > HCI_LE_HOST_SIMULTANEOUS)
    {
      return -EINVAL;
    }

  struct hci_controller_info_s parsed;
  memset(&parsed, 0, sizeof(parsed));
  int ret = hci_controller_reset(transport, timeout_us, event_callback,
                                 event_argument);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_controller_read_local_version(transport, &parsed.version,
                                          timeout_us, event_callback,
                                          event_argument);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_controller_read_local_commands(transport, &parsed.commands,
                                           timeout_us, event_callback,
                                           event_argument);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_controller_read_local_features(transport, &parsed.features,
                                           timeout_us, event_callback,
                                           event_argument);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_controller_read_buffer_size(transport, &parsed.buffer,
                                        timeout_us, event_callback,
                                        event_argument);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_controller_read_bd_addr(transport, &parsed.address, timeout_us,
                                    event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }

  parsed.le_supported =
    (parsed.features.bytes[4] & HCI_LMP_LE_SUPPORTED) != 0;
  parsed.br_edr_supported =
    (parsed.features.bytes[4] & HCI_LMP_BR_EDR_NOT_SUPPORTED) == 0;
  if (parsed.buffer.acl_mtu == 0 ||
      parsed.buffer.acl_mtu > HCI_H4_ACL_MAX_PAYLOAD ||
      parsed.buffer.acl_max_packets == 0 ||
      (policy->le_event_mask != NULL && !parsed.le_supported) ||
      (policy->le_host_mode != HCI_LE_HOST_DISABLED &&
       !parsed.le_supported) ||
      (policy->le_host_mode == HCI_LE_HOST_SIMULTANEOUS &&
       !parsed.br_edr_supported))
    {
      return -ENOTSUP;
    }

  ret = hci_controller_set_event_mask(transport, policy->event_mask,
                                      timeout_us, event_callback,
                                      event_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (policy->le_event_mask != NULL)
    {
      ret = hci_controller_le_set_event_mask(transport,
                                             policy->le_event_mask,
                                             timeout_us, event_callback,
                                             event_argument);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (policy->le_host_mode != HCI_LE_HOST_DISABLED)
    {
      ret = hci_controller_write_le_host_support(
        transport, true,
        policy->le_host_mode == HCI_LE_HOST_SIMULTANEOUS,
        timeout_us, event_callback, event_argument);
      if (ret < 0)
        {
          return ret;
        }
    }
  *info = parsed;
  return 0;
}
