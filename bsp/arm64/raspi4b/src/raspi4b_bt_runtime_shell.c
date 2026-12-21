/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_runtime_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"
#include "raspi4b_bt_runtime_shell.h"
#include "raspi4b_bt_runtime_worker.h"

#define BT_SHELL_VALUE_MAX 512u
#define BT_SHELL_HEX_MAX 1024u

static struct raspi4b_bt_worker_s g_worker;
static bool g_command_busy;

static int worker_event(void *argument,
                        const struct hci_h4_event_packet_s *event)
{
  (void)argument;
  (void)event;
  return 0;
}

static void emit(const struct sinxos_shell_io_s *io, const char *text,
                 int length, size_t capacity)
{
  if (length > 0 && (size_t)length < capacity)
    {
      io->write(io->arg, text, (size_t)length);
    }
}

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[96];
  const char *label = strlen(action) <= 20u ? action : "usage";
  int n = snprintf(text, sizeof(text), "BT %s error=%d\n", label, ret);
  emit(io, text, n, sizeof(text));
  return ret > 0 ? -EIO : ret;
}

static int scalar(const char *text, unsigned int *value)
{
  if (text == NULL || *text == '\0') return -EINVAL;
  unsigned int base = 10, result = 0, digits = 0;
  if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
    {
      base = 16;
      text += 2;
    }
  while (*text)
    {
      unsigned int digit;
      if (*text >= '0' && *text <= '9') digit = (unsigned int)(*text - '0');
      else if (*text >= 'a' && *text <= 'f')
        digit = (unsigned int)(*text - 'a' + 10);
      else if (*text >= 'A' && *text <= 'F')
        digit = (unsigned int)(*text - 'A' + 10);
      else return -EINVAL;
      if (digit >= base || result > (UINT32_MAX - digit) / base)
        return -EINVAL;
      result = result * base + digit;
      digits++;
      text++;
    }
  if (digits == 0) return -EINVAL;
  *value = result;
  return 0;
}

static int hex_digit(char ch)
{
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

static int address(const char *text, uint8_t output[6])
{
  if (text == NULL || strlen(text) != 12u) return -EINVAL;
  for (unsigned int i = 0; i < 6; i++)
    {
      int high = hex_digit(text[i * 2]);
      int low = hex_digit(text[i * 2 + 1]);
      if (high < 0 || low < 0) return -EINVAL;
      output[i] = (uint8_t)((high << 4) | low);
    }
  return 0;
}

static int bytes(const char *text, uint8_t *output, size_t *length)
{
  if (text == NULL) return -EINVAL;
  size_t n = strlen(text);
  if (n == 0 || (n & 1u) != 0 || n > BT_SHELL_HEX_MAX) return -EINVAL;
  for (size_t i = 0; i < n / 2; i++)
    {
      int high = hex_digit(text[i * 2]);
      int low = hex_digit(text[i * 2 + 1]);
      if (high < 0 || low < 0) return -EINVAL;
      output[i] = (uint8_t)((high << 4) | low);
    }
  *length = n / 2;
  return 0;
}

static bool auth_valid(unsigned int auth, unsigned int io)
{
  return (auth & SMP_AUTH_SC) != 0 &&
         (auth & (unsigned int)~SMP_AUTH_ALLOWED_MASK) == 0 &&
         (auth & SMP_AUTH_BONDING_MASK) <= SMP_AUTH_BONDING &&
         (auth & (SMP_AUTH_KEYPRESS | SMP_AUTH_CT2)) == 0 &&
         ((auth & SMP_AUTH_MITM) == 0 || io != SMP_IO_NO_INPUT_OUTPUT);
}

static int open_command(int argc, char *argv[])
{
  if (argc != 11) return -EINVAL;
  struct raspi4b_bt_worker_config_s config;
  memset(&config, 0, sizeof(config));
  const uint8_t policy_events[8] = {0x14, 0, 4, 2, 0, 0, 0, 0x20};
  const uint8_t le_events[8] = {0x23, 0, 0, 0, 0, 0, 0, 0};
  memcpy(config.runtime.event_mask, policy_events, 8);
  memcpy(config.runtime.le_event_mask, le_events, 8);
  config.runtime.le_host_mode = HCI_LE_HOST_SIMULTANEOUS;
  uint8_t peer_address[6];
  unsigned int peer_type, local_type, io, auth, distribution, timeout;
  if (address(argv[2], peer_address) ||
      scalar(argv[3], &peer_type) || peer_type > 1u ||
      address(argv[4], config.runtime.session.local_address.address) ||
      scalar(argv[5], &local_type) || local_type > 3u ||
      scalar(argv[6], &io) || io > SMP_IO_KEYBOARD_DISPLAY ||
      scalar(argv[7], &auth) || !auth_valid(auth, io) ||
      scalar(argv[8], &distribution) ||
      (distribution & (unsigned int)~(SMP_DIST_IDENTITY_KEY |
                                      SMP_DIST_SIGNING_KEY)) != 0 ||
      scalar(argv[10], &timeout) || timeout == 0 || timeout > 1000000u)
    {
      return -EINVAL;
    }
  if (strcmp(argv[9], "none"))
    {
      unsigned int passkey;
      if (scalar(argv[9], &passkey) || passkey > 999999u) return -EINVAL;
      config.runtime.session.passkey_available = true;
      config.runtime.session.passkey = passkey;
    }
  config.runtime.session.local_address.type = (uint8_t)local_type;
  config.runtime.session.io_capability = (uint8_t)io;
  config.runtime.session.auth_req = (uint8_t)auth;
  config.runtime.session.responder_key_distribution = (uint8_t)distribution;
  config.runtime.timeout_us = timeout;
  config.runtime.event_callback = worker_event;
  config.request.scan_parameters =
    (struct hci_le_scan_parameters_s)
    {.interval = 0x60, .window = 0x30,
     .scan_type = HCI_LE_SCAN_TYPE_ACTIVE,
     .address_type = HCI_LE_OWN_ADDRESS_PUBLIC,
     .filter_policy = HCI_LE_SCAN_FILTER_ACCEPT_ALL};
  config.request.filter_duplicates = true;
  config.request.connection_parameters =
    (struct hci_le_connection_parameters_s)
    {.scan_interval = 0x60, .scan_window = 0x30,
     .interval_min = 0x18, .interval_max = 0x28,
     .latency = 0, .supervision_timeout = 0xfa,
     .minimum_ce_length = 0x10, .maximum_ce_length = 0x20,
     .filter_policy = HCI_LE_CONNECTION_FILTER_ACCEPT_ALL,
     .peer_address_type = (uint8_t)peer_type,
     .own_address_type = HCI_LE_OWN_ADDRESS_PUBLIC};
  memcpy(config.request.connection_parameters.peer_address, peer_address, 6);
  config.request.local_att_mtu = 64;
  config.step_timeout_us = 1000;
  config.delay_ticks = 1;
  return raspi4b_bt_worker_initialize(&g_worker, &config);
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  struct raspi4b_bt_worker_stats_s stats;
  int ret = raspi4b_bt_worker_status(&g_worker, &stats);
  if (ret < 0) return ret;
  char text[384];
  int n = snprintf(
    text, sizeof(text),
    "BT STATUS state=%u runtime=%u phase=%u method=%u keys=%u passkey=%lu bonds=%u\n",
    stats.state, stats.runtime_state, stats.secure_phase,
    stats.pairing_method, stats.keys_captured, (unsigned long)stats.passkey,
    stats.bonds);
  emit(io, text, n, sizeof(text));
  n = snprintf(
    text, sizeof(text),
    "BT COUNTERS runs=%u steps=%u prompts=%u decisions=%u jobs=%u done=%u pending=%u rejected=%u action=%d operation=%d cleanup=%d\n",
    stats.runs, stats.steps, stats.numeric_prompts, stats.numeric_decisions,
    stats.commands_enqueued, stats.commands_completed, stats.commands_pending,
    stats.commands_rejected, stats.last_action, stats.operation_error,
    stats.cleanup_error);
  emit(io, text, n, sizeof(text));
  return 0;
}

static int gatt_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint32_t job = 0;
  unsigned int handle, end, offset, mode;
  uint8_t value[BT_SHELL_VALUE_MAX];
  size_t length = 0;
  int ret;
  if (argc == 2 && !strcmp(argv[1], "mtu"))
    ret = raspi4b_bt_worker_enqueue_exchange_mtu(&g_worker, &job);
  else if (argc == 4 && !strcmp(argv[1], "services") &&
           !scalar(argv[2], &handle) && !scalar(argv[3], &end) &&
           handle <= UINT16_MAX && end <= UINT16_MAX)
    ret = raspi4b_bt_worker_enqueue_discover_services(
      &g_worker, (uint16_t)handle, (uint16_t)end, &job);
  else if (argc == 4 && !strcmp(argv[1], "chars") &&
           !scalar(argv[2], &handle) && !scalar(argv[3], &end) &&
           handle <= UINT16_MAX && end <= UINT16_MAX)
    ret = raspi4b_bt_worker_enqueue_discover_characteristics(
      &g_worker, (uint16_t)handle, (uint16_t)end, &job);
  else if (argc == 4 && !strcmp(argv[1], "descriptors") &&
           !scalar(argv[2], &handle) && !scalar(argv[3], &end) &&
           handle <= UINT16_MAX && end <= UINT16_MAX)
    ret = raspi4b_bt_worker_enqueue_discover_descriptors(
      &g_worker, (uint16_t)handle, (uint16_t)end, &job);
  else if (argc == 3 && !strcmp(argv[1], "read") &&
           !scalar(argv[2], &handle) && handle <= UINT16_MAX)
    ret = raspi4b_bt_worker_enqueue_read_attribute(
      &g_worker, (uint16_t)handle, &job);
  else if (argc == 4 && !strcmp(argv[1], "blob") &&
           !scalar(argv[2], &handle) && !scalar(argv[3], &offset) &&
           handle <= UINT16_MAX && offset <= UINT16_MAX)
    ret = raspi4b_bt_worker_enqueue_read_blob(
      &g_worker, (uint16_t)handle, (uint16_t)offset, &job);
  else if (argc == 4 && !strcmp(argv[1], "write") &&
           !scalar(argv[2], &handle) && handle <= UINT16_MAX &&
           !bytes(argv[3], value, &length))
    ret = raspi4b_bt_worker_enqueue_write_attribute(
      &g_worker, (uint16_t)handle, value, length, &job);
  else if (argc == 4 && !strcmp(argv[1], "subscribe") &&
           !scalar(argv[2], &handle) && !scalar(argv[3], &mode) &&
           handle <= UINT16_MAX && mode >= 1 && mode <= 3)
    ret = raspi4b_bt_worker_enqueue_subscribe(
      &g_worker, (uint16_t)handle, (mode & 1u) != 0,
      (mode & 2u) != 0, &job);
  else if (argc == 3 && !strcmp(argv[1], "readlong") &&
           !scalar(argv[2], &handle) && handle <= UINT16_MAX)
    ret = raspi4b_bt_worker_enqueue_read_long(
      &g_worker, (uint16_t)handle, &job);
  else if (argc == 4 && !strcmp(argv[1], "writelong") &&
           !scalar(argv[2], &handle) && handle <= UINT16_MAX &&
           !bytes(argv[3], value, &length))
    ret = raspi4b_bt_worker_enqueue_write_long(
      &g_worker, (uint16_t)handle, value, length, &job);
  else if (argc == 3 && !strcmp(argv[1], "disconnect") &&
           !scalar(argv[2], &offset) && offset > 0 && offset <= 255)
    ret = raspi4b_bt_worker_disconnect(
      &g_worker, (uint8_t)offset, &job);
  else if (argc == 3 && !strcmp(argv[1], "discard") &&
           !scalar(argv[2], &handle))
    ret = raspi4b_bt_worker_discard(&g_worker, handle);
  else if (argc == 3 && !strcmp(argv[1], "completion") &&
           !scalar(argv[2], &handle))
    {
      struct hci_gatt_worker_completion_s completion;
      ret = raspi4b_bt_worker_completion(&g_worker, handle, &completion);
      if (ret == 0)
        {
          char text[192];
          int n = snprintf(
            text, sizeof(text),
            "BT COMPLETION job=%u sequence=%lu status=%d operation=%u result=%u error=%u\n",
            handle, (unsigned long)completion.sequence, completion.status,
            completion.operation, completion.result, completion.error_code);
          emit(io, text, n, sizeof(text));
        }
      return ret;
    }
  else
    return -EINVAL;
  if (ret == 0)
    {
      char text[120];
      int n = snprintf(text, sizeof(text), "BT JOB action=%s job=%lu\n",
                       argv[1], (unsigned long)job);
      emit(io, text, n, sizeof(text));
    }
  return ret;
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argc < 2) return -EINVAL;
  if (up_interrupt_context()) return -EPERM;
  irqstate_t flags = enter_critical_section();
  if (g_command_busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  g_command_busy = true;
  leave_critical_section(flags);
  int ret;
  if (!strcmp(argv[1], "open")) ret = open_command(argc, argv);
  else if (argc == 2 && !strcmp(argv[1], "start"))
    ret = raspi4b_bt_worker_start(&g_worker);
  else if (argc == 2 && !strcmp(argv[1], "stop"))
    ret = raspi4b_bt_worker_stop(&g_worker);
  else if (argc == 2 && !strcmp(argv[1], "recover"))
    ret = raspi4b_bt_worker_recover_close(&g_worker);
  else if (argc == 2 && !strcmp(argv[1], "uninit"))
    ret = raspi4b_bt_worker_uninitialize(&g_worker);
  else if (argc == 2 && !strcmp(argv[1], "status"))
    {
      ret = status_command(io);
      flags = enter_critical_section();
      g_command_busy = false;
      leave_critical_section(flags);
      return reply(io, "status", ret);
    }
  else if (argc == 3 && !strcmp(argv[1], "numeric"))
    {
      unsigned int accepted;
      if (scalar(argv[2], &accepted) || accepted > 1u) ret = -EINVAL;
      else ret = raspi4b_bt_worker_numeric_confirm(
        &g_worker, accepted != 0);
    }
  else ret = gatt_command(io, argc, argv);
  ret = reply(io, argv[1], ret);
  flags = enter_critical_section();
  g_command_busy = false;
  leave_critical_section(flags);
  return ret;
}

const struct sinxos_shell_command_s g_raspi4b_bt_command =
{
  "bt", "Control the explicit Raspberry Pi 4B LE runtime worker",
  "bt open PEER_MAC PEER_TYPE LOCAL_MAC LOCAL_TYPE IO AUTH DIST PASSKEY TIMEOUT_US; bt start|stop|status|recover|uninit; bt numeric 0|1; bt mtu|services|chars|descriptors|read|blob|write|subscribe|readlong|writelong|disconnect|completion|discard ...",
  "MAC is 12 raw hex digits in HCI wire byte order. open creates only the "
  "cooperative worker queue; target/local identity and IO/Auth/distribution/"
  "passkey/timeout are explicit, while scan/connection air parameters are "
  "fixed conservative values. start explicitly powers and runs the radio. "
  "GATT commands only enqueue and print a job; use completion JOB to retrieve "
  "status/result/error and release the slot. stop may finish asynchronously "
  "in STOPPING; recover is only for FAILED.",
  command
};
