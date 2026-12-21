/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_bt_firmware_resources.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_runtime.h"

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
  bool interrupt;
  bool parent_fail, device_fail, device_retain, hci_fail, bringup_fail;
  bool secure_init_fail, secure_start_fail, secure_uninit_fail;
  bool hci_close_fail, hci_recover_fail, device_recover_fail;
  int step_result;
  uint8_t step_phase;
  unsigned int parent_calls, device_calls, hci_init_calls, bringup_calls;
  unsigned int device_recover_calls, hci_recover_calls, hci_close_calls;
  unsigned int secure_init_calls, secure_start_calls, secure_step_calls;
  unsigned int secure_uninit_calls, numeric_calls, completion_calls;
  bool numeric_accepted, close_saw_secure_cleared;
  const struct hci_le_gatt_session_request_s *start_request;
  hci_gatt_worker_completion_fn completion_callback;
  void *completion_argument;
  const struct hci_le_bond_store_s *bound_store;
  uint8_t event_mask_first, le_event_mask_first, le_host_mode;
  uint8_t session_distribution;
  bool session_passkey_available;
  uint32_t session_passkey;
  unsigned int session_timeout;
  hci_transport_event_fn event_callback;
  void *event_argument;
  hci_le_gatt_session_report_fn report_callback;
  void *report_argument;
  hci_gatt_worker_notification_fn notification_callback;
  void *notification_argument;
#ifdef CONFIG_HCI_LE_BOND_VFS
  bool vfs_init_fail;
  bool journal_init_fail;
  bool journal_save_fail;
  int journal_load_result;
  unsigned int vfs_init_calls;
  unsigned int vfs_ops_calls;
  unsigned int vfs_uninit_calls;
  unsigned int journal_init_calls;
  unsigned int journal_load_calls;
  unsigned int journal_save_calls;
  unsigned int journal_uninit_calls;
  const char *bond_directory;
  const uint8_t *bond_wrapping_key;
  hci_le_bond_journal_rng_fn bond_rng;
  void *bond_rng_argument;
  const struct hci_le_bond_store_s *journal_store;
  void *journal_ops_argument;
#endif
};

static struct control_s control;
static struct bcm2711_cprman_s cprman;
static struct hci_le_secure_gatt_session_s *last_secure;

#ifdef CONFIG_HCI_LE_BOND_VFS
static int stub_journal_rng(void *argument, uint8_t *output, size_t length)
{
  (void)argument;
  memset(output, 0x5a, length);
  return 0;
}

static int stub_vfs_read(void *argument, unsigned int slot, uint8_t *buffer,
                         size_t length)
{
  (void)argument;
  (void)slot;
  (void)buffer;
  (void)length;
  return -ENOENT;
}

static int stub_vfs_write(void *argument, unsigned int slot,
                          const uint8_t *buffer, size_t length)
{
  (void)argument;
  (void)slot;
  (void)buffer;
  (void)length;
  return -EIO;
}

static const struct hci_le_bond_journal_ops_s g_stub_vfs_ops =
  {stub_vfs_read, stub_vfs_write};

int hci_le_bond_vfs_initialize(struct hci_le_bond_vfs_s *vfs,
                               const char *directory)
{
  assert(vfs != NULL && directory != NULL);
  control.vfs_init_calls++;
  control.bond_directory = directory;
  if (control.vfs_init_fail)
    {
      return -EIO;
    }
  memset(vfs, 0, sizeof(*vfs));
  vfs->identity = vfs;
  return 0;
}

const struct hci_le_bond_journal_ops_s *hci_le_bond_vfs_ops(
  const struct hci_le_bond_vfs_s *vfs)
{
  if (vfs == NULL || vfs->identity != vfs)
    {
      return NULL;
    }
  control.vfs_ops_calls++;
  return &g_stub_vfs_ops;
}

int hci_le_bond_vfs_uninitialize(struct hci_le_bond_vfs_s *vfs)
{
  assert(vfs != NULL && vfs->identity == vfs);
  control.vfs_uninit_calls++;
  memset(vfs, 0, sizeof(*vfs));
  return 0;
}

int hci_le_bond_journal_initialize(
  struct hci_le_bond_journal_s *journal,
  const struct hci_le_bond_journal_config_s *config)
{
  assert(journal != NULL && config != NULL);
  control.journal_init_calls++;
  control.journal_ops_argument = config->ops_argument;
  control.bond_wrapping_key = config->wrapping_key;
  control.bond_rng = config->rng;
  control.bond_rng_argument = config->rng_argument;
  if (control.journal_init_fail)
    {
      return -EIO;
    }
  memset(journal, 0, sizeof(*journal));
  journal->identity = journal;
  journal->ops = config->ops;
  journal->ops_argument = config->ops_argument;
  journal->rng = config->rng;
  journal->rng_argument = config->rng_argument;
  return 0;
}

int hci_le_bond_journal_load(struct hci_le_bond_journal_s *journal,
                             struct hci_le_bond_store_s *store)
{
  if (journal == NULL || journal->identity != journal || store == NULL ||
      store->identity != store)
    {
      return -ENODEV;
    }
  control.journal_load_calls++;
  control.journal_store = store;
  if (control.journal_load_result < 0)
    {
      return control.journal_load_result;
    }
  journal->loaded = true;
  journal->has_record = true;
  return 0;
}

int hci_le_bond_journal_save(struct hci_le_bond_journal_s *journal,
                             const struct hci_le_bond_store_s *store)
{
  if (journal == NULL || journal->identity != journal || store == NULL ||
      store->identity != store)
    {
      return -ENODEV;
    }
  control.journal_save_calls++;
  control.journal_store = store;
  return control.journal_save_fail ? -EIO : 0;
}

int hci_le_bond_journal_uninitialize(struct hci_le_bond_journal_s *journal)
{
  if (journal == NULL || journal->identity != journal)
    {
      return -ENODEV;
    }
  control.journal_uninit_calls++;
  memset(journal, 0, sizeof(*journal));
  return 0;
}
#endif

bool up_interrupt_context(void) { return control.interrupt; }
void up_udelay(unsigned int microseconds) { assert(microseconds > 0); }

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
  control.parent_calls++;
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
  if (control.device_fail)
    {
      if (control.device_retain) device->identity = device;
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
  control.device_recover_calls++;
  if (control.device_recover_fail) return -EUCLEAN;
  memset(device, 0, sizeof(*device));
  return 0;
}

int raspi4b_bt_hci_initialize(struct raspi4b_bt_hci_s *hci,
                              struct raspi4b_bt_device_s *device)
{
  assert(hci != NULL && device != NULL && device->ready);
  control.hci_init_calls++;
  if (control.hci_fail) return -EIO;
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
  if (control.bringup_fail) return -EIO;
  memset(result, 0, sizeof(*result));
  result->model = HCI_BCM_MODEL_4345C0;
  result->patch_commands = 1;
  result->bd_addr.bytes[0] = 0x22;
  return 0;
}

int raspi4b_bt_hci_close(struct raspi4b_bt_hci_s *hci)
{
  assert(hci != NULL && hci->identity == hci);
  control.hci_close_calls++;
  control.close_saw_secure_cleared =
    last_secure != NULL && last_secure->identity == NULL;
  if (control.hci_close_fail) return -EIO;
  memset(hci->device, 0, sizeof(*hci->device));
  memset(hci, 0, sizeof(*hci));
  return 0;
}

int raspi4b_bt_hci_recover_close(struct raspi4b_bt_hci_s *hci)
{
  assert(hci != NULL && hci->identity == hci);
  control.hci_recover_calls++;
  if (control.hci_recover_fail || control.device_recover_fail)
    return -EUCLEAN;
  memset(hci->device, 0, sizeof(*hci->device));
  memset(hci, 0, sizeof(*hci));
  return 0;
}

static int event_callback(void *argument,
                          const struct hci_h4_event_packet_s *event)
{
  (void)argument;
  (void)event;
  return 0;
}

static int report_callback(
  void *argument, const struct hci_le_advertising_report_s *reports,
  unsigned int report_count)
{
  (void)argument;
  (void)reports;
  (void)report_count;
  return 0;
}

static int notification_callback(
  void *argument, const struct hci_gatt_notification_s *notification)
{
  (void)argument;
  (void)notification;
  return 0;
}

static int completion_callback(
  void *argument, const struct hci_gatt_worker_completion_s *completion)
{
  control.completion_calls++;
  assert(argument == &control && completion != NULL);
  return 0;
}

int hci_le_secure_gatt_session_initialize(
  struct hci_le_secure_gatt_session_s *secure,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event, void *event_argument,
  hci_le_gatt_session_report_fn report, void *report_argument,
  hci_gatt_worker_notification_fn notification,
  void *notification_argument,
  const struct hci_le_secure_gatt_config_s *config)
{
  assert(secure != NULL && transport != NULL && policy != NULL && config != NULL);
  control.secure_init_calls++;
  control.event_mask_first = policy->event_mask[0];
  control.le_event_mask_first = policy->le_event_mask[0];
  control.le_host_mode = policy->le_host_mode;
  control.bound_store = config->bond_store;
  control.session_distribution = config->responder_key_distribution;
  control.session_passkey_available = config->passkey_available;
  control.session_passkey = config->passkey;
  control.session_timeout = timeout_us;
  control.event_callback = event;
  control.event_argument = event_argument;
  control.report_callback = report;
  control.report_argument = report_argument;
  control.notification_callback = notification;
  control.notification_argument = notification_argument;
  if (control.secure_init_fail) return -EIO;
  memset(secure, 0, sizeof(*secure));
  secure->identity = secure;
  secure->phase = HCI_LE_SECURE_GATT_IDLE;
  last_secure = secure;
  return 0;
}

int hci_le_secure_gatt_session_start(
  struct hci_le_secure_gatt_session_s *secure,
  const struct hci_le_gatt_session_request_s *request,
  unsigned int timeout_us, hci_transport_event_fn event,
  void *event_argument)
{
  assert(secure != NULL && secure->identity == secure && request != NULL);
  control.secure_start_calls++;
  control.start_request = request;
  control.session_timeout = timeout_us;
  control.event_callback = event;
  control.event_argument = event_argument;
  if (control.secure_start_fail) return -EIO;
  secure->phase = HCI_LE_SECURE_GATT_CONNECTING;
  return 0;
}

int hci_le_secure_gatt_session_step(
  struct hci_le_secure_gatt_session_s *secure, unsigned int timeout_us,
  hci_transport_event_fn event, void *event_argument,
  hci_gatt_worker_completion_fn completion, void *completion_argument)
{
  assert(secure != NULL && secure->identity == secure);
  (void)timeout_us;
  control.secure_step_calls++;
  control.event_callback = event;
  control.event_argument = event_argument;
  control.completion_callback = completion;
  control.completion_argument = completion_argument;
  secure->phase = control.step_phase;
  return control.step_result;
}

int hci_le_secure_gatt_session_numeric_confirm(
  struct hci_le_secure_gatt_session_s *secure, bool accepted)
{
  assert(secure != NULL && secure->identity == secure);
  control.numeric_calls++;
  control.numeric_accepted = accepted;
  return 0;
}

int hci_le_secure_gatt_session_uninitialize(
  struct hci_le_secure_gatt_session_s *secure)
{
  assert(secure != NULL && secure->identity == secure);
  control.secure_uninit_calls++;
  if (control.secure_uninit_fail) return -EIO;
  if (secure->phase != HCI_LE_SECURE_GATT_IDLE) return -EBUSY;
  memset(secure, 0, sizeof(*secure));
  return 0;
}

static void reset(void)
{
  memset(&control, 0, sizeof(control));
  memset(&cprman, 0, sizeof(cprman));
  last_secure = NULL;
}

static struct raspi4b_bt_runtime_config_s make_config(void)
{
  struct raspi4b_bt_runtime_config_s config;
  memset(&config, 0, sizeof(config));
  memset(config.event_mask, 0xa5, sizeof(config.event_mask));
  config.le_event_mask[0] = 0x02;
  config.le_host_mode = 1;
  config.session.local_address.type = 0;
  for (unsigned int i = 0; i < 6; i++)
    config.session.local_address.address[i] = (uint8_t)(i + 1);
  config.session.io_capability = SMP_IO_DISPLAY_YES_NO;
  config.session.auth_req = SMP_AUTH_SC | SMP_AUTH_MITM;
  config.session.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  config.session.passkey_available = true;
  config.session.passkey = 654321u;
  config.timeout_us = 1000;
  config.event_callback = event_callback;
  config.event_argument = &control;
  config.report_callback = report_callback;
  config.report_argument = (void *)0x1234;
  config.notification_callback = notification_callback;
  config.notification_argument = (void *)0x5678;
  return config;
}

static void validation_and_initialization_failures(void)
{
  struct raspi4b_bt_runtime_s runtime;
  memset(&runtime, 0, sizeof(runtime));
  struct raspi4b_bt_runtime_config_s config = make_config();
  reset();
  runtime.identity = &runtime;
  runtime.state = RASPI4B_BT_RUNTIME_UNINITIALIZED;
  assert(raspi4b_bt_runtime_abort(&runtime) == -EINVAL &&
         runtime.identity == &runtime);
  runtime.identity = NULL;
  assert(raspi4b_bt_runtime_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_bt_runtime_initialize(&runtime, NULL) == -EINVAL);
  config.timeout_us = 0;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.timeout_us = 1000001;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.local_address.type = 4;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.io_capability = SMP_IO_KEYBOARD_DISPLAY + 1;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.auth_req = SMP_AUTH_MITM;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.responder_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.auth_req |= 0x40;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.auth_req |= 0x02;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.le_event_mask[0] = 0;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.bond_store = (struct hci_le_bond_store_s *)&runtime;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.passkey = 1000000u;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.session.io_capability = SMP_IO_NO_INPUT_OUTPUT;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
#ifdef CONFIG_HCI_LE_BOND_VFS
  const uint8_t key[16] =
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  config = make_config();
  config.bond_directory = "/data";
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.bond_directory = "/data";
  config.bond_wrapping_key = key;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.bond_directory = "/data";
  config.bond_rng = stub_journal_rng;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.bond_wrapping_key = key;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.bond_rng = stub_journal_rng;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.bond_rng_argument = &control;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EINVAL);
  config = make_config();
  config.bond_directory = "/data";
  config.bond_wrapping_key = key;
  config.bond_rng = stub_journal_rng;
  control.vfs_init_fail = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EIO);
  assert(runtime.identity == NULL && control.vfs_init_calls == 1 &&
         control.journal_init_calls == 0 && control.device_calls == 0);
  control.vfs_init_fail = false;
#endif
  config = make_config();
  control.interrupt = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EPERM);
  control.interrupt = false;

  reset(); control.parent_fail = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EIO);
  assert(runtime.identity == NULL && control.device_calls == 0);
  reset(); control.device_fail = control.device_retain = true;
  control.device_recover_fail = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EUCLEAN);
  assert(runtime.identity == &runtime &&
         runtime.state == RASPI4B_BT_RUNTIME_FAILED &&
         control.device_recover_calls == 1);
  control.device_recover_fail = false;
  assert(!raspi4b_bt_runtime_recover_close(&runtime));
  assert(runtime.identity == NULL);
  assert(raspi4b_bt_runtime_recover_close(&runtime) == -ENODEV);

  reset(); control.hci_fail = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EIO);
  assert(runtime.identity == NULL && control.device_recover_calls == 1);
  reset(); control.bringup_fail = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EIO);
  assert(runtime.identity == NULL && control.hci_recover_calls == 1);
  reset(); control.secure_init_fail = control.hci_recover_fail = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EUCLEAN);
  assert(runtime.identity == &runtime &&
         runtime.state == RASPI4B_BT_RUNTIME_FAILED);
  assert(raspi4b_bt_runtime_recover_close(&runtime) == -EUCLEAN);
  control.hci_recover_fail = false;
  assert(!raspi4b_bt_runtime_recover_close(&runtime));
  assert(runtime.identity == NULL);
}

static void lifecycle_and_close(void)
{
  struct raspi4b_bt_runtime_s runtime;
  memset(&runtime, 0, sizeof(runtime));
  struct raspi4b_bt_runtime_config_s config = make_config();
  reset();
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  assert(runtime.identity == &runtime &&
         runtime.state == RASPI4B_BT_RUNTIME_READY &&
         runtime.parent_hz == 500000000u &&
         runtime.bringup.model == HCI_BCM_MODEL_4345C0 &&
         runtime.bringup.bd_addr.bytes[0] == 0x22);
  assert(control.device_calls == 1 && control.hci_init_calls == 1 &&
         control.bringup_calls == 1 && control.secure_init_calls == 1 &&
         control.bound_store == &runtime.bonds &&
         runtime.bonds.identity == &runtime.bonds &&
         control.event_mask_first == 0xa5 &&
         control.le_event_mask_first == 0x02 && control.le_host_mode == 1 &&
         control.session_distribution ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) &&
         control.session_passkey_available &&
         control.session_passkey == 654321u &&
         control.session_timeout == 1000 &&
         control.event_callback == event_callback &&
         control.event_argument == &control &&
         control.report_callback == report_callback &&
         control.report_argument == (void *)0x1234 &&
         control.notification_callback == notification_callback &&
         control.notification_argument == (void *)0x5678);
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EBUSY);
  assert(raspi4b_bt_runtime_recover_close(&runtime) == -EBUSY);
  assert(raspi4b_bt_runtime_numeric_confirm(&runtime, true) == -EINVAL &&
         control.numeric_calls == 0);

  struct hci_le_gatt_session_request_s request;
  memset(&request, 0, sizeof(request));
  control.secure_start_fail = true;
  assert(raspi4b_bt_runtime_start(&runtime, &request) == -EIO &&
         runtime.state == RASPI4B_BT_RUNTIME_READY);
  control.secure_start_fail = false;
  assert(!raspi4b_bt_runtime_start(&runtime, &request));
  assert(runtime.state == RASPI4B_BT_RUNTIME_ACTIVE &&
         control.start_request == &request &&
         control.session_timeout == 1000 &&
         control.event_callback == event_callback);
  assert(raspi4b_bt_runtime_start(&runtime, &request) == -EBUSY);
  assert(!raspi4b_bt_runtime_numeric_confirm(&runtime, true) &&
         control.numeric_calls == 1 && control.numeric_accepted);

  control.step_phase = HCI_LE_SECURE_GATT_PAIRING;
  control.step_result = HCI_LE_SECURE_GATT_CONFIRM_NUMERIC;
  assert(raspi4b_bt_runtime_step(&runtime, 500, completion_callback,
                                 &control) ==
         HCI_LE_SECURE_GATT_CONFIRM_NUMERIC &&
         runtime.state == RASPI4B_BT_RUNTIME_ACTIVE &&
         control.secure_step_calls == 1 &&
         control.completion_callback == completion_callback &&
         control.completion_argument == &control);
#ifdef CONFIG_HCI_LE_BOND_VFS
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_PAIRED;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_PAIRED &&
         runtime.state == RASPI4B_BT_RUNTIME_ACTIVE &&
         control.journal_save_calls == 0);
#endif
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_PROGRESS;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_PROGRESS &&
         runtime.state == RASPI4B_BT_RUNTIME_ACTIVE);
  assert(raspi4b_bt_runtime_close(&runtime) == -EBUSY &&
         control.secure_uninit_calls == 0);
  control.step_phase = HCI_LE_SECURE_GATT_IDLE;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_PROGRESS &&
         runtime.state == RASPI4B_BT_RUNTIME_READY);
  assert(!raspi4b_bt_runtime_close(&runtime));
  assert(runtime.identity == NULL && control.secure_uninit_calls == 1 &&
         control.hci_close_calls == 1 && control.close_saw_secure_cleared);

  reset();
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  assert(!raspi4b_bt_runtime_start(&runtime, &request));
  control.step_phase = HCI_LE_SECURE_GATT_PAIRING;
  control.hci_recover_fail = true;
  assert(raspi4b_bt_runtime_abort(&runtime) == -EUCLEAN &&
         runtime.state == RASPI4B_BT_RUNTIME_FAILED &&
         runtime.identity == &runtime);
  control.hci_recover_fail = false;
  assert(!raspi4b_bt_runtime_recover_close(&runtime));
  assert(runtime.identity == NULL);
  reset();
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  assert(!raspi4b_bt_runtime_start(&runtime, &request));
  control.step_phase = HCI_LE_SECURE_GATT_PAIRING;
  assert(!raspi4b_bt_runtime_abort(&runtime));
  assert(runtime.identity == NULL && control.hci_recover_calls == 1);
}

#ifdef CONFIG_HCI_LE_BOND_VFS
static void persistence_lifecycle(void)
{
  struct raspi4b_bt_runtime_s runtime;
  memset(&runtime, 0, sizeof(runtime));
  struct raspi4b_bt_runtime_config_s config = make_config();
  struct hci_le_gatt_session_request_s request;
  memset(&request, 0, sizeof(request));
  const uint8_t key[16] =
    {0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78,
     0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f, 0x80};
  config.bond_directory = "/data";
  config.bond_wrapping_key = key;
  config.bond_rng = stub_journal_rng;
  config.bond_rng_argument = &control;

  reset();
  control.journal_load_result = -ENOENT;
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  assert(runtime.identity == &runtime &&
         runtime.state == RASPI4B_BT_RUNTIME_READY &&
         runtime.bond_persistence && runtime.bond_vfs.identity == &runtime.bond_vfs &&
         runtime.bond_journal.identity == &runtime.bond_journal &&
         control.vfs_init_calls == 1 && control.vfs_ops_calls == 1 &&
         control.journal_init_calls == 1 && control.journal_load_calls == 1 &&
         control.journal_save_calls == 0 && control.device_calls == 1 &&
         control.bond_directory == config.bond_directory &&
         control.bond_wrapping_key == key &&
         control.bond_rng == stub_journal_rng &&
         control.bond_rng_argument == &control &&
         control.journal_ops_argument == &runtime.bond_vfs &&
         control.journal_store == &runtime.bonds);
  assert(!raspi4b_bt_runtime_start(&runtime, &request));
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_PAIRED;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_PAIRED &&
         runtime.state == RASPI4B_BT_RUNTIME_ACTIVE &&
         control.journal_save_calls == 1 &&
         control.journal_store == &runtime.bonds);
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_REENCRYPTED;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_REENCRYPTED && control.journal_save_calls == 1);
  control.step_phase = HCI_LE_SECURE_GATT_IDLE;
  control.step_result = HCI_LE_SECURE_GATT_PROGRESS;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_PROGRESS &&
         runtime.state == RASPI4B_BT_RUNTIME_READY);
  assert(!raspi4b_bt_runtime_close(&runtime));
  assert(control.journal_uninit_calls == 1 &&
         control.vfs_uninit_calls == 1 && runtime.identity == NULL);

  reset();
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  assert(runtime.bond_persistence && control.journal_load_calls == 1 &&
         control.device_calls == 1 && control.journal_save_calls == 0);
  assert(!raspi4b_bt_runtime_close(&runtime));

  reset();
  control.journal_load_result = -EPROTO;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EPROTO);
  assert(runtime.identity == NULL && control.vfs_init_calls == 1 &&
         control.journal_init_calls == 1 && control.journal_load_calls == 1 &&
         control.device_calls == 0);

  reset();
  control.journal_init_fail = true;
  assert(raspi4b_bt_runtime_initialize(&runtime, &config) == -EIO);
  assert(runtime.identity == NULL && control.vfs_init_calls == 1 &&
         control.journal_init_calls == 1 && control.journal_load_calls == 0 &&
         control.device_calls == 0);

  reset();
  control.journal_load_result = -ENOENT;
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  assert(!raspi4b_bt_runtime_start(&runtime, &request));
  control.journal_save_fail = true;
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_PAIRED;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) == -EIO &&
         runtime.state == RASPI4B_BT_RUNTIME_FAILED &&
         control.journal_save_calls == 1);
  unsigned int secure_steps = control.secure_step_calls;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_FAILED_ACTION &&
         control.secure_step_calls == secure_steps);
  assert(raspi4b_bt_runtime_close(&runtime) == -EUCLEAN);
  assert(!raspi4b_bt_runtime_recover_close(&runtime));
  assert(runtime.identity == NULL);
}
#endif

static void failures_and_recovery(void)
{
  struct raspi4b_bt_runtime_s runtime;
  memset(&runtime, 0, sizeof(runtime));
  struct raspi4b_bt_runtime_config_s config = make_config();
  reset();
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  control.hci_close_fail = true;
  assert(raspi4b_bt_runtime_close(&runtime) == -EIO &&
         runtime.state == RASPI4B_BT_RUNTIME_FAILED &&
         control.close_saw_secure_cleared);
  control.hci_recover_fail = true;
  assert(raspi4b_bt_runtime_recover_close(&runtime) == -EUCLEAN);
  control.hci_close_fail = false;
  control.hci_recover_fail = false;
  assert(!raspi4b_bt_runtime_recover_close(&runtime));
  assert(runtime.identity == NULL && control.hci_recover_calls == 2);

  reset();
  assert(!raspi4b_bt_runtime_initialize(&runtime, &config));
  struct hci_le_gatt_session_request_s request;
  memset(&request, 0, sizeof(request));
  assert(!raspi4b_bt_runtime_start(&runtime, &request));
  control.step_phase = HCI_LE_SECURE_GATT_FAILED;
  control.step_result = HCI_LE_SECURE_GATT_FAILED_ACTION;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_FAILED_ACTION &&
         runtime.state == RASPI4B_BT_RUNTIME_FAILED);
  assert(raspi4b_bt_runtime_close(&runtime) == -EUCLEAN);
  unsigned int steps = control.secure_step_calls;
  assert(raspi4b_bt_runtime_step(&runtime, 500, NULL, NULL) ==
         HCI_LE_SECURE_GATT_FAILED_ACTION &&
         control.secure_step_calls == steps);
  assert(!raspi4b_bt_runtime_recover_close(&runtime));
  assert(runtime.identity == NULL);

  control.interrupt = true;
  assert(raspi4b_bt_runtime_start(&runtime, &request) == -EPERM);
  assert(raspi4b_bt_runtime_step(&runtime, 1, NULL, NULL) == -EPERM);
  assert(raspi4b_bt_runtime_close(&runtime) == -EPERM);
  assert(raspi4b_bt_runtime_abort(&runtime) == -EPERM);
  assert(raspi4b_bt_runtime_recover_close(&runtime) == -EPERM);
  control.interrupt = false;
  assert(raspi4b_bt_runtime_start(NULL, &request) == -ENODEV);
  assert(raspi4b_bt_runtime_step(NULL, 1, NULL, NULL) == -ENODEV);
  assert(raspi4b_bt_runtime_close(NULL) == -ENODEV);
  assert(raspi4b_bt_runtime_abort(NULL) == -ENODEV);
  assert(raspi4b_bt_runtime_recover_close(NULL) == -ENODEV);
}

int main(void)
{
  validation_and_initialization_failures();
  lifecycle_and_close();
#ifdef CONFIG_HCI_LE_BOND_VFS
  persistence_lifecycle();
#endif
  failures_and_recovery();
  puts("Bluetooth runtime composition tests passed.");
  return 0;
}
