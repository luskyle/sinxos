/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_hci.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_bt_hci.h"

static bool valid(struct raspi4b_bt_hci_s *hci)
{
  return hci != NULL && hci->identity == hci;
}

static bool device_healthy(struct raspi4b_bt_hci_s *hci)
{
  return valid(hci) && hci->device != NULL &&
         hci->device->identity == hci->device && hci->device->ready &&
         !hci->device->fault;
}

static int hci_write(void *context, const uint8_t *bytes, size_t count,
                     unsigned int timeout_us)
{
  struct raspi4b_bt_hci_s *hci = context;
  if (!valid(hci) || hci->device == NULL)
    {
      return -ENODEV;
    }
  return raspi4b_bt_device_write(hci->device, bytes, count, timeout_us);
}

static int hci_read(void *context, uint8_t *bytes, size_t count,
                    unsigned int timeout_us)
{
  struct raspi4b_bt_hci_s *hci = context;
  if (!valid(hci) || hci->device == NULL)
    {
      return -ENODEV;
    }
  return raspi4b_bt_device_read(hci->device, bytes, count, timeout_us);
}

static uint64_t hci_now_us(void *context)
{
  struct raspi4b_bt_hci_s *hci = context;
  uint64_t value = 0;
  if (!valid(hci) || hci->device == NULL ||
      raspi4b_bt_device_now_us(hci->device, &value) < 0)
    {
      return 0;
    }
  return value;
}

int raspi4b_bt_hci_initialize(struct raspi4b_bt_hci_s *hci,
                              struct raspi4b_bt_device_s *device)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (hci == NULL || device == NULL)
    {
      return -EINVAL;
    }
  if (hci->identity != NULL)
    {
      return -EBUSY;
    }
  if (device->identity != device || !device->ready || device->fault ||
      device->bus.identity != &device->bus || !device->bus.ready ||
      device->bus.fault)
    {
      return -ENODEV;
    }
  memset(hci, 0, sizeof(*hci));
  hci->device = device;
  struct hci_transport_ops_s ops =
    {hci_write, hci_read, hci_now_us, hci};
  int ret = hci_transport_initialize(&hci->transport, &ops);
  if (ret < 0)
    {
      memset(hci, 0, sizeof(*hci));
      return ret;
    }
  hci->identity = hci;
  return 0;
}

int raspi4b_bt_hci_exchange(
  struct raspi4b_bt_hci_s *hci, uint16_t opcode,
  const uint8_t *parameters, size_t parameter_length,
  struct hci_transport_response_s *response, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(hci))
    {
      return -ENODEV;
    }
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_transport_exchange(&hci->transport, opcode, parameters,
                                parameter_length, response, timeout_us,
                                event_callback, event_argument);
}

int raspi4b_bt_hci_reset(struct raspi4b_bt_hci_s *hci,
                         unsigned int timeout_us,
                         hci_transport_event_fn event_callback,
                         void *event_argument)
{
  if (!valid(hci))
    {
      return -ENODEV;
    }
  return hci_controller_reset(&hci->transport, timeout_us, event_callback,
                              event_argument);
}

int raspi4b_bt_hci_read_local_version(
  struct raspi4b_bt_hci_s *hci, struct hci_local_version_s *version,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(hci))
    {
      return -ENODEV;
    }
  return hci_controller_read_local_version(&hci->transport, version,
                                           timeout_us, event_callback,
                                           event_argument);
}

int raspi4b_bt_hci_read_local_commands(
  struct raspi4b_bt_hci_s *hci,
  struct hci_supported_commands_s *commands, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(hci))
    {
      return -ENODEV;
    }
  return hci_controller_read_local_commands(&hci->transport, commands,
                                            timeout_us, event_callback,
                                            event_argument);
}

int raspi4b_bt_hci_read_local_features(
  struct raspi4b_bt_hci_s *hci, struct hci_local_features_s *features,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(hci))
    {
      return -ENODEV;
    }
  return hci_controller_read_local_features(&hci->transport, features,
                                            timeout_us, event_callback,
                                            event_argument);
}

int raspi4b_bt_hci_read_buffer_size(
  struct raspi4b_bt_hci_s *hci, struct hci_buffer_size_s *buffer,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(hci))
    {
      return -ENODEV;
    }
  return hci_controller_read_buffer_size(&hci->transport, buffer,
                                         timeout_us, event_callback,
                                         event_argument);
}

int raspi4b_bt_hci_read_bd_addr(
  struct raspi4b_bt_hci_s *hci, struct hci_bd_addr_s *address,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(hci))
    {
      return -ENODEV;
    }
  return hci_controller_read_bd_addr(&hci->transport, address, timeout_us,
                                     event_callback, event_argument);
}

int raspi4b_bt_hci_set_event_mask(
  struct raspi4b_bt_hci_s *hci, const uint8_t events[HCI_EVENT_MASK_SIZE],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_controller_set_event_mask(&hci->transport, events, timeout_us,
                                       event_callback, event_argument);
}

int raspi4b_bt_hci_le_set_event_mask(
  struct raspi4b_bt_hci_s *hci, const uint8_t events[HCI_EVENT_MASK_SIZE],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_controller_le_set_event_mask(&hci->transport, events,
                                          timeout_us, event_callback,
                                          event_argument);
}

int raspi4b_bt_hci_write_scan_enable(
  struct raspi4b_bt_hci_s *hci, uint8_t scan_enable,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_controller_write_scan_enable(&hci->transport, scan_enable,
                                          timeout_us, event_callback,
                                          event_argument);
}

int raspi4b_bt_hci_write_le_host_support(
  struct raspi4b_bt_hci_s *hci, bool le_supported,
  bool simultaneous_le_host, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_controller_write_le_host_support(
    &hci->transport, le_supported, simultaneous_le_host, timeout_us,
    event_callback, event_argument);
}

int raspi4b_bt_hci_le_set_scan_parameters(
  struct raspi4b_bt_hci_s *hci,
  const struct hci_le_scan_parameters_s *parameters, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_controller_le_set_scan_parameters(
    &hci->transport, parameters, timeout_us, event_callback, event_argument);
}

int raspi4b_bt_hci_le_set_scan_enable(
  struct raspi4b_bt_hci_s *hci, bool enable, bool filter_duplicates,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_controller_le_set_scan_enable(
    &hci->transport, enable, filter_duplicates, timeout_us, event_callback,
    event_argument);
}

int raspi4b_bt_hci_initialize_controller(
  struct raspi4b_bt_hci_s *hci,
  const struct hci_controller_policy_s *policy,
  struct hci_controller_info_s *info, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  return hci_controller_initialize(&hci->transport, policy, info, timeout_us,
                                   event_callback, event_argument);
}

int raspi4b_bt_hci_acl_initialize(struct raspi4b_bt_hci_s *hci,
                                  uint16_t mtu, uint16_t total_packets)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!device_healthy(hci))
    {
      return -ENODEV;
    }
  if (hci->acl.identity != NULL)
    {
      return -EBUSY;
    }
  return hci_acl_tx_initialize(&hci->acl, &hci->transport, mtu,
                               total_packets);
}

int raspi4b_bt_hci_acl_queue(struct raspi4b_bt_hci_s *hci, uint16_t handle,
                             const uint8_t *payload,
                             size_t payload_length)
{
  if (!device_healthy(hci) || hci->acl.identity != &hci->acl)
    {
      return -ENODEV;
    }
  return hci_acl_tx_queue(&hci->acl, handle, payload, payload_length);
}

int raspi4b_bt_hci_acl_send_one(struct raspi4b_bt_hci_s *hci,
                                unsigned int timeout_us)
{
  if (!device_healthy(hci) || hci->acl.identity != &hci->acl)
    {
      return -ENODEV;
    }
  return hci_acl_tx_send_one(&hci->acl, timeout_us);
}

int raspi4b_bt_hci_acl_receive(
  struct raspi4b_bt_hci_s *hci, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_transport_acl_fn acl_callback, void *acl_argument, bool *received)
{
  if (!device_healthy(hci) || hci->acl.identity != &hci->acl)
    {
      return -ENODEV;
    }
  return hci_acl_tx_receive(&hci->acl, timeout_us, event_callback,
                            event_argument, acl_callback, acl_argument,
                            received);
}

int raspi4b_bt_hci_close(struct raspi4b_bt_hci_s *hci)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(hci) || hci->device == NULL)
    {
      return -ENODEV;
    }
  if (hci->transport.fault || hci->device->fault || !hci->device->ready)
    {
      return -EUCLEAN;
    }
  if (hci->acl.identity != NULL)
    {
      if (hci->acl.identity != &hci->acl || hci->acl.fault ||
          hci->acl.transport != &hci->transport)
        {
          return -EUCLEAN;
        }
      for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
        {
          if (hci->acl.slots[i].active)
            {
              return -EBUSY;
            }
        }
    }
  int ret = raspi4b_bt_device_close(hci->device);
  if (ret < 0)
    {
      return ret;
    }
  hci->device = NULL;
  if (hci->acl.identity != NULL)
    {
      ret = hci_acl_tx_uninitialize(&hci->acl);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = hci_transport_uninitialize(&hci->transport);
  if (ret < 0)
    {
      return ret;
    }
  memset(hci, 0, sizeof(*hci));
  return 0;
}

int raspi4b_bt_hci_recover_close(struct raspi4b_bt_hci_s *hci)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(hci) || hci->device == NULL)
    {
      return -ENODEV;
    }
  int ret = raspi4b_bt_device_recover_close(hci->device);
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  hci->device = NULL;
  if (hci->acl.identity != NULL)
    {
      if (hci->acl.identity != &hci->acl ||
          hci->acl.transport != &hci->transport)
        {
          return -EUCLEAN;
        }
      unsigned int discarded;
      ret = hci_acl_tx_reset(&hci->acl, &discarded);
      if (ret < 0)
        {
          return -EUCLEAN;
        }
    }
  ret = hci_transport_clear_fault(&hci->transport);
  if (ret == 0)
    {
      ret = hci_transport_uninitialize(&hci->transport);
    }
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  memset(hci, 0, sizeof(*hci));
  return 0;
}
