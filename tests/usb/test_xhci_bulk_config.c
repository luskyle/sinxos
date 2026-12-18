/****************************************************************************
 * tests/usb/test_xhci_bulk_config.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

#include "drivers/usb/usb_config.h"

static unsigned int configuration_reads;

/* Model the same CPU copy / separately mapped DMA boundary used by BSP
 * control callbacks. The configuration library never assumes stack DMA.
 */
static int configuration_transfer(void *context, uint8_t request_type,
                                    uint8_t request, uint16_t value,
                                    uint16_t index, void *buffer, size_t length,
                                    size_t *transferred)
{
  struct xhci_device_s *device = context;
  struct xhci_setup_s setup =
    { request_type, request, value, index, length };
  struct xhci_dma_buffer_s dma =
    { device_data[0], fake_bus(device_data[0]), sizeof(device_data[0]) };
  assert(length <= dma.size && request_type == 0x80u && request == 6u);
  int ret = xhci_device_control(device, &setup, &dma, transferred);
  if (ret == 0)
    {
      assert(*transferred <= length);
      memcpy(buffer, dma.cpu, *transferred);
    }
  configuration_reads++;
  return ret;
}

int main(void)
{
  unsigned int sessions = 0;
  unsigned int transfers = 0;
  for (unsigned int topology = 0; topology < 6u; topology++)
    {
      struct xhci_device_s *device;
      if (topology < 2u)
        {
          start_bulk_root(topology == 0 ? 1u : 3u);
          device = &xhci.default_device;
        }
      else
        {
          open_root_hub(3u, (topology & 1u) != 0, 31u, 2u);
          memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
          select_configuration(&xhci.default_device);
          device = open_child(0u, &xhci.default_device, 17u, 1u);
          if (topology >= 4u)
            {
              assert(xhci_device_configure_hub(device, 4u, false, 0) == 0);
              select_configuration(device);
              device = open_child(1u, device, 3u, 1u);
            }
        }
      unsigned int in_packet = device->speed == 3u ? 512u : 64u;
      unsigned int out_packet = device->speed == 3u ? 512u : 16u;
      uint8_t configuration[] =
        {
          9, 2, 32, 0, 1, 17, 0, 0x80, 50,
          9, 4, 9, 0, 2, 8, 6, 0x50, 0,
          7, 5, 0x8f, 2, in_packet, in_packet >> 8, 0,
          7, 5, 1, 2, out_packet, out_packet >> 8, 0
        };
      fake.configuration = configuration;
      fake.configuration_length = sizeof(configuration);
      fake.configuration_index = 4;
      struct usb_config_control_s control = { configuration_transfer, device };
      struct usb_bulk_match_s match = { USB_CONFIG_ANY_INTERFACE, 8, 6, 0x50 };
      struct usb_bulk_interface_s found;
      uint8_t descriptors[sizeof(configuration)];
      assert(usb_config_read_bulk(&control, 4, descriptors, sizeof(descriptors),
                                   device->speed, &match, &found) == 0);
      assert(found.configuration_value == 17 && found.interface_number == 9 &&
             found.in_address == 0x8f && found.out_address == 1);
      struct xhci_dma_buffer_s in_ring = bulk_ring(0);
      struct xhci_dma_buffer_s out_ring = bulk_ring(1);
      assert(xhci_bulk_open(device, &bulk_endpoints[0], &in_ring,
                             found.in_address, found.in_max_packet) == 0);
      assert(xhci_bulk_open(device, &bulk_endpoints[1], &out_ring,
                             found.out_address, found.out_max_packet) == 0);
      size_t done;
      assert(xhci_bulk_transfer(&bulk_endpoints[0], NULL, 0, &done) == -ENODEV);
      struct xhci_setup_s setup =
        { .request = 9, .value = found.configuration_value };
      assert(xhci_device_control(device, &setup, NULL, &done) == 0);
      assert(device->configuration == 17);
      for (unsigned int i = 0; i < 66u; i++)
        {
          bulk_round(&bulk_endpoints[0], 0, 63u, i % 5u == 0);
          bulk_round(&bulk_endpoints[1], 1, 64u, false);
          transfers += 2u;
        }
      assert(xhci_device_close(device) == 0);
      assert(!bulk_endpoints[0].device && !bulk_endpoints[1].device);
      assert(xhci_stop(&xhci) == 0);
      sessions++;
    }
  printf("USB configuration/xHCI integration passed: %u sessions, %u EP0 reads, "
         "%u bulk TDs; FS/HS, nearest/inherited single/multi-TT, "
         "descriptor index/value/interface separation verified.\n",
         sessions, configuration_reads, transfers);
  return 0;
}
