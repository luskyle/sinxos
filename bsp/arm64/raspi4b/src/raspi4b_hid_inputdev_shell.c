/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hid_inputdev_shell.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/clock.h"
#include "sinxos/libs/signal.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"
#include "raspi4b_hid_inputdev.h"
#include "raspi4b_hid_inputdev_shell.h"
#include "raspi4b_usb_hid_runtime.h"
#include "raspi4b_xhci_owner.h"

/* One single-core console command at a time, including callbacks in write().
 * Keep an uncertain close's file resident and never overwrite or retry it.
 */
static bool g_command_busy, g_command_registered, g_reader_fault;
static struct file g_reader;
static char g_command_path[64];
static unsigned int g_command_protocol;

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static void emit(const struct sinxos_shell_io_s *io, const char *text, int length,
                 size_t capacity)
{
  if (length > 0 && (size_t)length < capacity)
    { io->write(io->arg, text, (size_t)length); }
}
static int reply(const struct sinxos_shell_io_s *io, const char *action, int ret)
{
  char text[96];
  const char *label = strlen(action) <= 16u ? action : "usage";
  int n = snprintf(text, sizeof(text), "USBHID %s error=%d\n", label, ret);
  emit(io, text, n, sizeof(text));
  return ret;
}

static int number(const char **cursor, char end, unsigned int *value)
{
  const char *p = *cursor;
  unsigned int base = 10, result = 0, digits = 0;
  if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
  while (*p && *p != end)
    {
      unsigned int d;
      if (*p >= '0' && *p <= '9') { d = *p - '0'; }
      else if (*p >= 'a' && *p <= 'f') { d = *p - 'a' + 10; }
      else if (*p >= 'A' && *p <= 'F') { d = *p - 'A' + 10; }
      else { return -EINVAL; }
      if (d >= base || result > (UINT32_MAX - d) / base) { return -EINVAL; }
      result = result * base + d; digits++; p++;
    }
  if (!digits || *p != end) { return -EINVAL; }
  *value = result;
  *cursor = end ? p + 1 : p;
  return 0;
}

static int scalar(const char *text, unsigned int *value)
{ return number(&text, '\0', value); }

static int register_node(int argc, char *argv[])
{
  unsigned int field[8], queue, interval;
  if (argc != 6) { return -EINVAL; }
  const char *cursor = argv[3];
  for (unsigned int i = 0; i < 8; i++)
    {
      int ret = number(&cursor, i == 7 ? '\0' : ',', &field[i]);
      if (ret != 0) { return ret; }
    }
  if (scalar(argv[4], &queue) || scalar(argv[5], &interval) ||
      !queue || queue > 255 || !interval || interval > 100) { return -EINVAL; }
  const struct raspi4b_usb_hid_selector_s selector =
    { field[0], field[1], field[2], field[3],
      field[4], field[5], field[6], field[7] };
  int ret = raspi4b_hid_inputdev_register(&selector, argv[2], queue, interval);
  if (ret == 0)
    {
      size_t n = strlen(argv[2]); /* The checked registration bounded this. */
      memcpy(g_command_path, argv[2], n + 1);
      g_command_protocol = selector.protocol;
      g_command_registered = true;
    }
  return ret;
}

static int status(const struct sinxos_shell_io_s *io)
{
  struct usb_hid_inputdev_stats_s s;
  int ret = normal(raspi4b_hid_inputdev_statistics(&s));
  if (ret != 0) { return ret; }
  char text[512];
  int n = snprintf(text, sizeof(text),
    "USBHID STATUS state=%u requested=%u closed=%u hardware_closed=%u pending=%u node=%u operation_error=%d cleanup_error=%d\n",
    (unsigned int)s.state, s.requested_up, s.closed, s.hardware_closed,
    s.pending_event, s.node_registered, s.operation_error, s.cleanup_error);
  emit(io, text, n, sizeof(text));
  n = snprintf(text, sizeof(text),
    "USBHID COUNTERS starts=%u stops=%u reports=%u events=%u releases=%u backpressure=%u unsupported=%u offline=%u errors=%u queue_errors=%u reader_fault=%u\n",
    s.starts, s.stops, s.reports, s.events, s.releases, s.backpressure,
    s.unsupported, s.discarded_offline, s.error_events, s.queue_errors, g_reader_fault);
  emit(io, text, n, sizeof(text));
  struct raspi4b_usb_hid_runtime_status_s r;
  ret = normal(raspi4b_usb_hid_runtime_status(&r));
  if (ret != 0) { return reply(io, "transport-status", ret); }
  n = snprintf(text, sizeof(text),
    "USBHID TRANSPORT claimed=%u close_attempted=%u retired=%u retained=%u guard_failed=%u guard_released=%u watchdog_stopped=%u error=%d cleanup_error=%d\n",
    r.claimed, r.close_attempted, r.retired, r.host.session_retained,
    r.guard_failed, r.host.guard_released, r.host.watchdog_stopped,
    r.host.error, r.host.cleanup_error);
  emit(io, text, n, sizeof(text));
  return 0;
}

static int time_ms(uint64_t *value)
{
  struct timespec ts;
  int ret = clock_systime_timespec(&ts);
  if (ret != 0) { return normal(ret); }
  if (ts.tv_sec < 0 || ts.tv_nsec < 0 || ts.tv_nsec >= 1000000000L ||
      (uint64_t)ts.tv_sec > (UINT64_MAX - 999u) / 1000u) { return -EIO; }
  *value = (uint64_t)ts.tv_sec * 1000u + ts.tv_nsec / 1000000u;
  return 0;
}

static int watch(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  unsigned int count, timeout;
  if (argc != 5 || scalar(argv[3], &count) || scalar(argv[4], &timeout) ||
      !count || count > 32 || !timeout || timeout > 5000) { return -EINVAL; }
  if (!g_command_registered || strcmp(argv[2], g_command_path)) { return -ENODEV; }
  if (g_reader_fault) { return -EUCLEAN; }
  uint64_t before;
  int ret = time_ms(&before);
  if (ret != 0) { return ret; }
  if (before > UINT64_MAX - timeout) { return -EOVERFLOW; }
  uint64_t deadline = before + timeout;
  ret = normal(file_open(&g_reader, g_command_path, O_RDONLY | O_NONBLOCK));
  if (ret != 0)
    {
      if (ret == -EUCLEAN)
        {
          g_reader_fault = true;
          raspi4b_hid_inputdev_quarantine();
        }
      return ret;
    }
  unsigned int events = 0, waits = 0;
  char text[160];
  int n = snprintf(text, sizeof(text),
    "USBHID WATCH path=%s count=%u timeout_ms=%u\n", g_command_path, count, timeout);
  emit(io, text, n, sizeof(text));
  while (events < count)
    {
      uint64_t now;
      ret = time_ms(&now);
      if (ret != 0) { break; }
      if (now < before) { ret = -EIO; break; }
      if (now >= deadline) { ret = -ETIMEDOUT; break; }
      before = now;
      union
      {
        struct keyboard_event_s key;
        struct mouse_report_s mouse;
      } event;
      size_t size = g_command_protocol == USB_HID_BOOT_KEYBOARD ?
                    sizeof(event.key) : sizeof(event.mouse);
      ssize_t read = file_read(&g_reader, &event, size);
      ret = time_ms(&now);
      if (ret != 0) { break; }
      if (now < before) { ret = -EIO; break; }
      if (now >= deadline) { ret = -ETIMEDOUT; break; }
      before = now;
      if (read == -EAGAIN)
        {
          /* A broken/frozen clock must not trap the console forever. */
          if (waits++ > timeout / 10u + 1u) { ret = -EIO; break; }
          ret = normal(nxsig_usleep(10000));
          if (ret != 0) { break; }
          continue;
        }
      if (read < 0) { ret = (int)read; break; }
      if ((size_t)read != size) { ret = -EPROTO; break; }
      if (g_command_protocol == USB_HID_BOOT_KEYBOARD)
        {
          n = snprintf(text, sizeof(text), "USBHID KEY code=0x%08x type=%u\n",
                       event.key.code, event.key.type);
        }
      else
        {
          n = snprintf(text, sizeof(text), "USBHID MOUSE buttons=%u x=%d y=%d\n",
                       event.mouse.buttons, event.mouse.x, event.mouse.y);
        }
      emit(io, text, n, sizeof(text));
      events++;
    }
  int closed = normal(file_close(&g_reader));
  if (closed != 0)
    {
      g_reader_fault = true;
      raspi4b_hid_inputdev_quarantine();
    }
  n = snprintf(text, sizeof(text), "USBHID WATCH-END events=%u error=%d close_error=%d\n",
               events, ret, closed);
  emit(io, text, n, sizeof(text));
  return closed != 0 ? -EUCLEAN : ret;
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL) { return -EINVAL; }
  if (up_interrupt_context()) { return -EPERM; }
  if (raspi4b_xhci_owner_held()) { return -EDEADLK; }
  irqstate_t flags = enter_critical_section();
  if (g_command_busy) { leave_critical_section(flags); return -EBUSY; }
  g_command_busy = true;
  leave_critical_section(flags);
  int ret = -EINVAL;
  if (argc >= 2 && !strcmp(argv[1], "register")) { ret = register_node(argc, argv); }
  else if (argc == 2 && !strcmp(argv[1], "start"))
    { ret = raspi4b_hid_inputdev_start(); }
  else if (argc == 2 && !strcmp(argv[1], "stop"))
    { ret = raspi4b_hid_inputdev_stop(); }
  else if (argc == 2 && !strcmp(argv[1], "unregister"))
    {
      ret = raspi4b_hid_inputdev_unregister();
      if (ret == 0) { g_command_registered = false; }
    }
  else if (argc == 2 && !strcmp(argv[1], "status")) { ret = status(io); }
  else if (argc >= 2 && !strcmp(argv[1], "watch")) { ret = watch(io, argc, argv); }
  ret = reply(io, argc >= 2 ? argv[1] : "usage", normal(ret));
  flags = enter_critical_section();
  g_command_busy = false;
  leave_critical_section(flags);
  return ret;
}

const struct sinxos_shell_command_s g_raspi4b_hid_command =
{
  "usbhid", "Control one explicitly selected USB boot keyboard or mouse",
  "usbhid register PATH ROOT,HUB,VID,PID,CONFIG,INTERFACE,PROTOCOL,MA QUEUE INTERVAL_MS; usbhid start|stop|status|unregister; usbhid watch PATH COUNT TIMEOUT_MS",
  "Registration only creates the input node. All eight target/power fields, "
  "a /dev/ path, QUEUE (1..255) and INTERVAL_MS (1..100) are explicit. "
  "PROTOCOL is 1 keyboard or 2 mouse; numbers are decimal or 0x hex. "
  "start/stop request asynchronous work: inspect status, including operation "
  "and cleanup errors. watch reads 1..32 events with a 1..5000 ms deadline, "
  "without starting or stopping USB. Generate input after WATCH appears. "
  "Stop and wait for closed=1 before unregister. No automatic retry or "
  "hardware acceptance is implied by a successful request.",
  command
};
