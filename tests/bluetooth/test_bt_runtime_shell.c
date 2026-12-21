/* SPDX-License-Identifier: Apache-2.0 */
#include "test_kernel.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_runtime_shell.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_runtime_worker.h"

_Thread_local bool test_irq;
_Thread_local unsigned int critical_depth;

struct model_s
{
  bool initialized;
  struct raspi4b_bt_worker_config_s config;
  struct raspi4b_bt_worker_stats_s stats;
  int start_result, stop_result, recover_result, uninit_result, numeric_result;
  int enqueue_result, completion_result, discard_result;
  unsigned int start_calls, stop_calls, recover_calls, uninit_calls;
  unsigned int numeric_calls, enqueue_calls, completion_calls, discard_calls;
  bool numeric_accepted;
  uint8_t last_command;
  uint16_t last_handle, last_end_handle, last_offset;
  uint8_t last_value[512];
  size_t last_value_length;
  bool last_notifications, last_indications;
  uint32_t next_job;
  struct hci_gatt_worker_completion_s completion;
  bool reenter_status;
  int reentrant_result;
};

static struct model_s model;
static char output[4096];
static size_t output_length;

static void write_output(void *argument, const char *data, size_t length)
{
  assert(argument == output);
  assert(output_length + length < sizeof(output));
  memcpy(output + output_length, data, length);
  output_length += length;
  output[output_length] = '\0';
}

static void reset_output(void)
{
  output_length = 0;
  output[0] = '\0';
}

static int run(char *line)
{
  char *argv[24];
  int argc = 0;
  char *cursor = line;
  while (*cursor != '\0')
    {
      while (*cursor == ' ') cursor++;
      if (*cursor == '\0') break;
      assert(argc < 24);
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ') cursor++;
      if (*cursor == ' ') *cursor++ = '\0';
    }
  const struct sinxos_shell_io_s io =
    {.arg = output, .write = write_output};
  reset_output();
  return g_raspi4b_bt_command.handler(&io, argc, argv);
}

int raspi4b_bt_worker_initialize(
  struct raspi4b_bt_worker_s *worker,
  const struct raspi4b_bt_worker_config_s *config)
{
  assert(worker != NULL && config != NULL);
  if (model.initialized) return -EBUSY;
  memset(worker, 0, sizeof(*worker));
  worker->identity = worker;
  worker->stats.state = RASPI4B_BT_WORKER_IDLE;
  model.config = *config;
  model.initialized = true;
  return 0;
}

int raspi4b_bt_worker_start(struct raspi4b_bt_worker_s *worker)
{
  assert(model.initialized && worker != NULL);
  model.start_calls++;
  return model.start_result;
}

int raspi4b_bt_worker_stop(struct raspi4b_bt_worker_s *worker)
{
  assert(model.initialized && worker != NULL);
  model.stop_calls++;
  return model.stop_result;
}

int raspi4b_bt_worker_recover_close(struct raspi4b_bt_worker_s *worker)
{
  assert(model.initialized && worker != NULL);
  model.recover_calls++;
  return model.recover_result;
}

int raspi4b_bt_worker_uninitialize(struct raspi4b_bt_worker_s *worker)
{
  assert(worker != NULL);
  model.uninit_calls++;
  if (model.uninit_result < 0) return model.uninit_result;
  memset(worker, 0, sizeof(*worker));
  model.initialized = false;
  return 0;
}

int raspi4b_bt_worker_status(
  const struct raspi4b_bt_worker_s *worker,
  struct raspi4b_bt_worker_stats_s *stats)
{
  if (!model.initialized || worker == NULL || stats == NULL) return -ENODEV;
  if (model.reenter_status)
    {
      model.reenter_status = false;
      char nested[] = "bt stop";
      model.reentrant_result = run(nested);
    }
  *stats = model.stats;
  return 0;
}

int raspi4b_bt_worker_numeric_confirm(
  struct raspi4b_bt_worker_s *worker, bool accepted)
{
  assert(model.initialized && worker != NULL);
  model.numeric_calls++;
  model.numeric_accepted = accepted;
  return model.numeric_result;
}

static int enqueue(uint8_t command)
{
  assert(model.initialized);
  model.enqueue_calls++;
  model.last_command = command;
  if (model.enqueue_result < 0) return model.enqueue_result;
  if (model.next_job == 0) model.next_job = 1;
  model.next_job++;
  return 0;
}

int raspi4b_bt_worker_enqueue_exchange_mtu(
  struct raspi4b_bt_worker_s *worker, uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_MTU);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_discover_services(
  struct raspi4b_bt_worker_s *worker, uint16_t start, uint16_t end,
  uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_handle = start; model.last_end_handle = end;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_SERVICES);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_discover_characteristics(
  struct raspi4b_bt_worker_s *worker, uint16_t start, uint16_t end,
  uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_handle = start; model.last_end_handle = end;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_CHARACTERISTICS);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_discover_descriptors(
  struct raspi4b_bt_worker_s *worker, uint16_t start, uint16_t end,
  uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_handle = start; model.last_end_handle = end;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_DESCRIPTORS);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_read_attribute(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_handle = handle;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_READ);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_read_blob(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint16_t offset,
  uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_handle = handle; model.last_offset = offset;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_READ_BLOB);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_write_attribute(
  struct raspi4b_bt_worker_s *worker, uint16_t handle,
  const uint8_t *value, size_t length, uint32_t *job)
{
  assert(worker != NULL && job != NULL && length <= sizeof(model.last_value));
  model.last_handle = handle; model.last_value_length = length;
  memcpy(model.last_value, value, length);
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_WRITE);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_subscribe(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, bool notifications,
  bool indications, uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_handle = handle; model.last_notifications = notifications;
  model.last_indications = indications;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_SUBSCRIBE);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_read_long(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_handle = handle;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_READ_LONG);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_enqueue_write_long(
  struct raspi4b_bt_worker_s *worker, uint16_t handle,
  const uint8_t *value, size_t length, uint32_t *job)
{
  assert(worker != NULL && job != NULL && length <= sizeof(model.last_value));
  model.last_handle = handle; model.last_value_length = length;
  memcpy(model.last_value, value, length);
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_WRITE_LONG);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_disconnect(
  struct raspi4b_bt_worker_s *worker, uint8_t reason, uint32_t *job)
{
  assert(worker != NULL && job != NULL);
  model.last_offset = reason;
  int ret = enqueue(RASPI4B_BT_WORKER_COMMAND_DISCONNECT);
  if (ret == 0) *job = model.next_job - 1u;
  return ret;
}

int raspi4b_bt_worker_completion(
  struct raspi4b_bt_worker_s *worker, uint32_t job,
  struct hci_gatt_worker_completion_s *completion)
{
  assert(model.initialized && worker != NULL && completion != NULL);
  model.completion_calls++;
  if (model.completion_result < 0) return model.completion_result;
  *completion = model.completion;
  completion->sequence = job;
  return 0;
}

int raspi4b_bt_worker_discard(
  struct raspi4b_bt_worker_s *worker, uint32_t job)
{
  assert(model.initialized && worker != NULL && job != 0);
  model.discard_calls++;
  return model.discard_result;
}

static void reset(void)
{
  memset(&model, 0, sizeof(model));
  model.next_job = 1;
  test_irq = false;
  critical_depth = 0;
  reset_output();
}

int main(void)
{
  reset();
  char line[2048];
  strcpy(line, "bt status");
  assert(run(line) == -ENODEV && strstr(output, "BT status error=-19"));

  strcpy(line, "bt open bad 1 010203040506 0 1 0x0c 6 none 1000");
  assert(run(line) == -EINVAL && !model.initialized);
  const char *invalid_opens[] =
    {
      "bt open 060504030201 2 010203040506 0 1 0x0c 6 none 1000",
      "bt open 060504030201 1 010203040506 4 1 0x0c 6 none 1000",
      "bt open 060504030201 1 010203040506 0 5 0x0c 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x100 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x00 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x04 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x0a 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x1c 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x2c 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x4c 6 none 1000",
      "bt open 060504030201 1 010203040506 0 3 0x0c 6 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x0c 1 none 1000",
      "bt open 060504030201 1 010203040506 0 1 0x0c 6 1000000 1000",
      "bt open 060504030201 1 010203040506 0 1 0x0c 6 none 0",
      "bt open 060504030201 1 010203040506 0 1 0x0c 6 none 1000001",
      "bt open 06050403020100 1 010203040506 0 1 0x0c 6 none 1000",
    };
  for (unsigned int i = 0; i < sizeof(invalid_opens) / sizeof(char *); i++)
    {
      strcpy(line, invalid_opens[i]);
      assert(run(line) == -EINVAL && !model.initialized);
    }
  strcpy(line,
         "bt open a1b2c3d4e5f6 1 102030405060 0 1 0x0c 6 654321 1000");
  assert(run(line) == 0 && model.initialized);
  const uint8_t peer[6] = {0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0xf6};
  const uint8_t local[6] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60};
  assert(!memcmp(model.config.request.connection_parameters.peer_address,
                 peer, 6));
  assert(model.config.request.connection_parameters.peer_address_type == 1 &&
         model.config.request.connection_parameters.own_address_type == 0 &&
         model.config.request.connection_parameters.interval_min == 0x18 &&
         model.config.request.connection_parameters.interval_max == 0x28 &&
         model.config.request.connection_parameters.supervision_timeout ==
           0xfa && model.config.request.local_att_mtu == 64);
  assert(model.config.runtime.event_mask[0] == 0x14 &&
         model.config.runtime.le_event_mask[0] == 0x23 &&
         model.config.runtime.le_host_mode == HCI_LE_HOST_SIMULTANEOUS);
  assert(model.config.request.scan_parameters.interval == 0x60 &&
         model.config.request.scan_parameters.window == 0x30 &&
         model.config.request.scan_parameters.scan_type ==
           HCI_LE_SCAN_TYPE_ACTIVE &&
         model.config.request.scan_parameters.filter_policy ==
           HCI_LE_SCAN_FILTER_ACCEPT_ALL &&
         model.config.request.filter_duplicates &&
         model.config.request.connection_parameters.scan_interval == 0x60 &&
         model.config.request.connection_parameters.scan_window == 0x30 &&
         model.config.request.connection_parameters.minimum_ce_length == 0x10 &&
         model.config.request.connection_parameters.maximum_ce_length == 0x20 &&
         model.config.request.connection_parameters.filter_policy ==
           HCI_LE_CONNECTION_FILTER_ACCEPT_ALL);
  assert(model.config.runtime.session.local_address.type == 0 &&
         !memcmp(model.config.runtime.session.local_address.address, local,
                 6) &&
         model.config.runtime.session.io_capability == 1 &&
         model.config.runtime.session.auth_req == 0x0c &&
         model.config.runtime.session.responder_key_distribution == 6 &&
         model.config.runtime.session.passkey_available &&
         model.config.runtime.session.passkey == 654321u &&
         model.config.runtime.timeout_us == 1000 &&
         model.config.step_timeout_us == 1000 && model.config.delay_ticks == 1 &&
         model.config.runtime.event_callback != NULL);
  assert(model.start_calls == 0);

  strcpy(line,
         "bt open a1b2c3d4e5f6 1 102030405060 0 1 0x0c 6 654321 1000");
  assert(run(line) == -EBUSY);
  strcpy(line, "bt start");
  assert(run(line) == 0 && model.start_calls == 1);
  strcpy(line, "bt numeric 1");
  assert(run(line) == 0 && model.numeric_calls == 1 &&
         model.numeric_accepted);
  strcpy(line, "bt numeric 2");
  assert(run(line) == -EINVAL && model.numeric_calls == 1);

  model.stats.state = RASPI4B_BT_WORKER_WAITING_CONFIRM;
  model.stats.runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  model.stats.secure_phase = HCI_LE_SECURE_GATT_PAIRING;
  model.stats.pairing_method = HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY;
  model.stats.passkey = 123456u;
  model.stats.keys_captured = true;
  model.stats.bonds = 2;
  model.stats.runs = 3;
  model.stats.steps = 4;
  model.stats.commands_enqueued = 1;
  model.stats.commands_completed = 1;
  strcpy(line, "bt status");
  assert(run(line) == 0 && strstr(output, "BT STATUS state=2") &&
         strstr(output, "passkey=123456") &&
         strstr(output, "BT COUNTERS runs=3 steps=4") &&
         strstr(output, "jobs=1 done=1"));
  model.reenter_status = true;
  strcpy(line, "bt status");
  assert(run(line) == 0 && model.reentrant_result == -EBUSY);

  strcpy(line, "bt mtu");
  assert(run(line) == 0 && model.last_command == RASPI4B_BT_WORKER_COMMAND_MTU &&
         strstr(output, "BT JOB action=mtu job="));
  strcpy(line, "bt services 1 0x20");
  assert(run(line) == 0 && model.last_command ==
         RASPI4B_BT_WORKER_COMMAND_SERVICES && model.last_handle == 1 &&
         model.last_end_handle == 0x20);
  strcpy(line, "bt chars 2 0x21");
  assert(run(line) == 0 && model.last_handle == 2 &&
         model.last_end_handle == 0x21);
  strcpy(line, "bt descriptors 3 0x22");
  assert(run(line) == 0 && model.last_command ==
         RASPI4B_BT_WORKER_COMMAND_DESCRIPTORS && model.last_handle == 3 &&
         model.last_end_handle == 0x22);
  strcpy(line, "bt read 0x123");
  assert(run(line) == 0 && model.last_handle == 0x123);
  strcpy(line, "bt blob 0x124 42");
  assert(run(line) == 0 && model.last_handle == 0x124 &&
         model.last_offset == 42);
  strcpy(line, "bt write 0x125 0102ff");
  assert(run(line) == 0 && model.last_value_length == 3 &&
         model.last_value[0] == 1 && model.last_value[1] == 2 &&
         model.last_value[2] == 0xff);
  strcpy(line, "bt write 1 aB");
  assert(run(line) == 0 && model.last_value_length == 1 &&
         model.last_value[0] == 0xab);
  strcpy(line, "bt subscribe 0x126 3");
  assert(run(line) == 0 && model.last_notifications &&
         model.last_indications);
  strcpy(line, "bt readlong 0x127");
  assert(run(line) == 0 && model.last_command ==
         RASPI4B_BT_WORKER_COMMAND_READ_LONG && model.last_handle == 0x127);
  strcpy(line, "bt writelong 0x128 a0b1");
  assert(run(line) == 0 && model.last_value_length == 2 &&
         model.last_value[0] == 0xa0 && model.last_value[1] == 0xb1);
  strcpy(line, "bt disconnect 0x13");
  assert(run(line) == 0 && model.last_offset == 0x13);
  strcpy(line, "bt write 1 123");
  assert(run(line) == -EINVAL);
  strcpy(line, "bt read 65536");
  assert(run(line) == -EINVAL);
  strcpy(line, "bt write 1 ");
  for (unsigned int i = 0; i < 1026; i++) strcat(line, "0");
  assert(run(line) == -EINVAL);

  model.completion.status = 0;
  model.completion.operation = HCI_GATT_WORKER_READ_ATTRIBUTE;
  model.completion.result = HCI_GATT_CLIENT_READ_COMPLETE;
  model.completion.error_code = 3;
  strcpy(line, "bt completion 12");
  assert(run(line) == 0 && model.completion_calls == 1 &&
         strstr(output, "BT COMPLETION job=12 sequence=12 status=0") &&
         strstr(output, "result=") && strstr(output, "error=3"));
  model.completion_result = -EAGAIN;
  strcpy(line, "bt completion 13");
  assert(run(line) == -EAGAIN);
  model.discard_result = 0;
  strcpy(line, "bt discard 14");
  assert(run(line) == 0 && model.discard_calls == 1);

  model.stop_result = 0;
  model.start_result = 1;
  strcpy(line, "bt start");
  assert(run(line) == -EIO);
  model.start_result = 0;
  strcpy(line, "bt stop");
  assert(run(line) == 0 && model.stop_calls == 1);
  model.recover_result = 0;
  strcpy(line, "bt recover");
  assert(run(line) == 0 && model.recover_calls == 1);
  strcpy(line, "bt uninit");
  assert(run(line) == 0 && model.uninit_calls == 1 && !model.initialized);

  strcpy(line,
         "bt open 060504030201 0 010203040506 3 3 0x09 2 none 1000000");
  assert(run(line) == 0 && !model.config.runtime.session.passkey_available &&
         model.config.runtime.session.passkey == 0 &&
         model.config.runtime.timeout_us == 1000000);
  strcpy(line, "bt uninit");
  assert(run(line) == 0);

  test_irq = true;
  strcpy(line, "bt start");
  assert(run(line) == -EPERM);
  test_irq = false;
  strcpy(line, "bt unknown");
  assert(run(line) == -EINVAL);
  puts("Bluetooth runtime shell tests passed.");
  return 0;
}
