#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/usb/usb_hub.h"

static uint8_t descriptor[15];
static unsigned int descriptor_calls;
static unsigned int status_port;
static int transfer_error;
static int short_transfer;
static int changed_descriptor;

static int transfer(void *context, uint8_t request_type, uint8_t request,
                      uint16_t value, uint16_t index, void *buffer,
                      size_t length, size_t *transferred)
{
  assert(context == descriptor);
  if (transfer_error < 0)
    {
      return transfer_error;
    }

  if (request == 6u)
    {
      assert(request_type == 0xa0 && value == 0x2900 && index == 0);
      assert(length <= sizeof(descriptor));
      descriptor_calls++;
      memcpy(buffer, descriptor, length);
      if (changed_descriptor && length > 7u)
        {
          ((uint8_t *)buffer)[5]++;
        }
    }
  else
    {
      assert(request == 0 && value == 0 && length == 4u);
      assert(request_type == (index == 0 ? 0xa0 : 0xa3));
      status_port = index;
      memcpy(buffer, (uint8_t[]){0x03, 0x05, 0x12, 0x34}, 4);
    }

  *transferred = length - (short_transfer ? 1u : 0u);
  return 0;
}

static void reset(void)
{
  memset(descriptor, 0, sizeof(descriptor));
  memcpy(descriptor, (uint8_t[]){9, 0x29, 4, 0x09, 0x01, 50, 12, 2, 0xff}, 9);
  descriptor_calls = 0;
  transfer_error = 0;
  short_transfer = 0;
  changed_descriptor = 0;
}

int main(void)
{
  struct usb_hub_control_s control =
  {
    .transfer = transfer,
    .context = descriptor,
  };
  struct usb_hub_s hub;
  struct usb_hub_status_s status = { 0 };

  reset();
  assert(usb_hub_probe(NULL, &control) == -EINVAL);
  assert(usb_hub_probe(&hub, NULL) == -EINVAL);
  assert(usb_hub_probe(&hub, &(struct usb_hub_control_s){ 0 }) == -EINVAL);
  assert(usb_hub_probe(&hub, &control) == 0);
  assert(descriptor_calls == 2 && hub.ports == 4);
  assert(hub.characteristics == 0x0109 && hub.power_good_ms == 100);
  assert(hub.current_ma == 12 && hub.non_removable == 2);
  assert(usb_hub_read_status(&hub, &status) == 0 && status_port == 0);
  assert(status.status == 0x0503 && status.change == 0x3412);
  assert(usb_hub_read_port_status(&hub, 4, &status) == 0 && status_port == 4);
  assert(usb_hub_read_port_status(&hub, 0, &status) == -EINVAL);
  assert(usb_hub_read_port_status(&hub, 5, &status) == -EINVAL);
  assert(usb_hub_read_status(NULL, &status) == -EINVAL);
  assert(usb_hub_read_status(&hub, NULL) == -EINVAL);
  short_transfer = 1;
  status.status = 0xaaaa;
  assert(usb_hub_read_port_status(&hub, 1, &status) == -EPROTO);
  assert(status.status == 0xaaaa);
  assert(usb_hub_probe(&hub, &control) == -EPROTO);
  assert(hub.ports == 0);
  reset();
  transfer_error = -ETIMEDOUT;
  assert(usb_hub_probe(&hub, &control) == -ETIMEDOUT);
  reset();
  changed_descriptor = 1;
  assert(usb_hub_probe(&hub, &control) == -EPROTO);
  reset();
  descriptor[1] = 0x2a;
  assert(usb_hub_probe(&hub, &control) == -EPROTO);
  reset();
  descriptor[2] = 0;
  assert(usb_hub_probe(&hub, &control) == -EPROTO);
  reset();
  descriptor[2] = 32;
  assert(usb_hub_probe(&hub, &control) == -EPROTO);
  reset();
  descriptor[0] = 10;
  assert(usb_hub_probe(&hub, &control) == -EPROTO);
  reset();
  descriptor[0] = 15;
  descriptor[2] = 31;
  descriptor[7] = 0xfe;
  descriptor[8] = 0xab;
  descriptor[9] = 0xcd;
  descriptor[10] = 0xef;
  assert(usb_hub_probe(&hub, &control) == 0);
  assert(hub.ports == 31 && hub.non_removable == 0xefcdabfeu);
  transfer_error = -EPIPE;
  assert(usb_hub_read_port_status(&hub, 31, &status) == -EPIPE);
  puts("USB 2.0 hub descriptor and status tests passed.");
  return 0;
}
