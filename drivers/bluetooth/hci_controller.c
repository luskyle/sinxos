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
