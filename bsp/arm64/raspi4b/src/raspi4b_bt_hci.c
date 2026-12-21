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
  if (hci->device == NULL || hci->device->identity != hci->device ||
      !hci->device->ready || hci->device->fault)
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
  int ret = raspi4b_bt_device_close(hci->device);
  if (ret < 0)
    {
      return ret;
    }
  hci->device = NULL;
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
