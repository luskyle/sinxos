/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_bt_firmware_resources.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_firmware_test.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_device.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_hci.h"

static const uint8_t test_hcd[] = {1, 0xfc, 0};
static const uint8_t test_license[] = "BlueZ Broadcom Cypress BCM firmware";
const struct raspi4b_bt_firmware_resource_s g_raspi4b_bt_firmware_resource =
{
  .hcd = test_hcd,
  .hcd_size = sizeof(test_hcd),
  .commands = 1,
  .model = HCI_BCM_MODEL_4345C0,
  .model_name = "BCM4345C0",
  .subversion = 0x6119,
  .sha256 = "test",
  .license = test_license,
  .license_size = sizeof(test_license)
};

struct control_s
{
  bool parent_fail, device_fail, device_retain, hci_fail;
  bool recover_device_fail, bringup_fail, close_fail, recover_hci_fail;
  unsigned int device_calls, hci_init_calls, bringup_calls;
};

static struct control_s control;
static struct bcm2711_cprman_s cprman;
static struct raspi4b_bt_device_s *active_device;

void up_udelay(unsigned int microseconds)
{
  assert(microseconds > 0);
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **result)
{
  *result = &cprman;
  return 0;
}

int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *object,
                             unsigned int clock,
                             struct bcm2711_cprman_clock_info_s *info)
{
  assert(object == &cprman && clock == BCM2711_CPRMAN_CLOCK_VPU);
  memset(info, 0, sizeof(*info));
  info->enabled = true;
  info->rate_hz = 500000000u;
  return control.parent_fail ? -EIO : 0;
}

int raspi4b_bt_device_initialize_board(struct raspi4b_bt_device_s *device,
                                       uint32_t parent_hz)
{
  assert(device != NULL && parent_hz == 500000000u);
  control.device_calls++;
  active_device = device;
  if (control.device_fail)
    {
      if (control.device_retain)
        device->identity = device;
      return -EIO;
    }
  memset(device, 0, sizeof(*device));
  device->identity = device;
  device->ready = true;
  return 0;
}

int raspi4b_bt_device_recover_close(struct raspi4b_bt_device_s *device)
{
  assert(device != NULL && device->identity == device);
  if (control.recover_device_fail)
    return -EUCLEAN;
  memset(device, 0, sizeof(*device));
  return 0;
}

int raspi4b_bt_hci_initialize(struct raspi4b_bt_hci_s *hci,
                              struct raspi4b_bt_device_s *device)
{
  control.hci_init_calls++;
  if (control.hci_fail)
    return -EIO;
  memset(hci, 0, sizeof(*hci));
  hci->identity = hci;
  hci->device = device;
  return 0;
}

int hci_bcm_bringup(struct hci_transport_s *transport,
                    const struct hci_bcm_bringup_config_s *config,
                    struct hci_bcm_bringup_result_s *result)
{
  assert(transport != NULL && config != NULL && result != NULL);
  control.bringup_calls++;
  assert(config->patch == test_hcd && config->patch_size == sizeof(test_hcd));
  assert(config->patch_model == HCI_BCM_MODEL_4345C0 &&
         config->max_commands == 1 && config->command_timeout_us == 1000000u);
  if (control.bringup_fail)
    return -EIO;
  memset(result, 0, sizeof(*result));
  result->model = HCI_BCM_MODEL_4345C0;
  result->patch_commands = 1;
  result->before.hci_revision = 1;
  result->after.hci_revision = 2;
  result->bd_addr.bytes[0] = 0x11;
  return 0;
}

int raspi4b_bt_hci_close(struct raspi4b_bt_hci_s *hci)
{
  assert(hci != NULL && hci->identity == hci);
  if (control.close_fail)
    return -EIO;
  memset(hci->device, 0, sizeof(*hci->device));
  memset(hci, 0, sizeof(*hci));
  return 0;
}

int raspi4b_bt_hci_recover_close(struct raspi4b_bt_hci_s *hci)
{
  assert(hci != NULL && hci->identity == hci);
  if (control.recover_hci_fail)
    return -EUCLEAN;
  if (control.recover_device_fail)
    return -EUCLEAN;
  memset(hci->device, 0, sizeof(*hci->device));
  memset(hci, 0, sizeof(*hci));
  return 0;
}

static void reset(void)
{
  memset(&control, 0, sizeof(control));
  memset(&cprman, 0, sizeof(cprman));
  active_device = NULL;
}

int main(void)
{
  struct raspi4b_bt_firmware_test_result_s result;
  reset(); control.parent_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EIO);
  assert(result.restored && !result.retained && control.device_calls == 0);

  reset(); control.device_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EIO);
  assert(result.restored && !result.retained);
  reset(); control.device_fail = control.device_retain = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EIO);
  assert(result.retained && !result.restored);

  reset(); control.hci_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EIO);
  assert(result.restored && !result.retained);
  reset(); control.hci_fail = control.recover_device_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EUCLEAN);
  assert(result.retained && active_device->identity != NULL);

  reset();
  assert(raspi4b_bt_firmware_test_run(&result) == 0);
  assert(result.restored && !result.retained &&
         result.model == HCI_BCM_MODEL_4345C0 &&
         result.patch_commands == 1 && result.before.hci_revision == 1 &&
         result.after.hci_revision == 2 && result.bd_addr.bytes[0] == 0x11);
  assert(control.bringup_calls == 1);

  reset(); control.close_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EIO);
  assert(result.restored && !result.retained && result.patch_commands == 1);
  reset(); control.close_fail = control.recover_hci_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EUCLEAN);
  assert(result.retained && !result.restored);

  reset(); control.bringup_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EIO);
  assert(result.restored && !result.retained);
  reset(); control.bringup_fail = control.recover_hci_fail = true;
  assert(raspi4b_bt_firmware_test_run(&result) == -EUCLEAN);
  assert(result.retained && !result.restored);
  assert(raspi4b_bt_firmware_test_run(NULL) == -EINVAL);
  puts("Bluetooth firmware diagnostic orchestration tests passed.");
  return 0;
}
