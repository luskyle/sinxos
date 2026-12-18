/****************************************************************************
 * drivers/input/usb_hid_inputdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/clock.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/wqueue.h"
#include "sinxos/sched.h"
#include "sinxos/string.h"
#include "usb_hid_inputdev.h"

#define HID_INPUT_BUDGET 32u
#define HID_INPUT_PATH_SIZE 64u
#define HID_INPUT_WAIT 1
#define HID_INPUT_STOP 2

static struct
{
  struct usb_hid_inputdev_config_s config;
  struct usb_hid_inputdev_stats_s stats;
  struct keyboard_lowerhalf_s keyboard;
  struct mouse_lowerhalf_s mouse;
  struct kwork_wqueue_s *queue;
  struct work_s work;
  struct usb_hid_boot_event_s pending;
  char path[HID_INPUT_PATH_SIZE];
  uint32_t generation;
  uint32_t active_generation;
  bool initialized;
  bool registered;
  bool unregistering;
  bool unregister_failed;
  bool executing;
  bool opened;
  bool waiting;
  bool released;
  bool guard_failed;
} g_inputdev;

static mutex_t g_inputdev_lock = NXMUTEX_INITIALIZER;
static volatile bool g_inputdev_lock_fault;
static void inputdev_worker(void *arg);
static int control_unlock(int ret);

static int normalize(int ret) { return ret > 0 ? -EIO : ret; }

static int control_lock(void)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (g_inputdev_lock_fault) { return -EUCLEAN; }
  if (nxmutex_is_hold(&g_inputdev_lock)) { return -EDEADLK; }
  int ret = normalize(nxmutex_lock(&g_inputdev_lock));
  if (ret != 0) { return ret; }
  if (g_inputdev_lock_fault)
    { return control_unlock(-EUCLEAN); }
  return 0;
}

static int control_unlock(int ret)
{
  (void)sched_lock();
  int sync = nxmutex_unlock(&g_inputdev_lock);
  if (sync != 0)
    {
      g_inputdev_lock_fault = true;
      g_inputdev.stats.requested_up = false;
      if (!g_inputdev.stats.operation_error)
        { g_inputdev.stats.operation_error = -EUCLEAN; }
    }
  (void)sched_unlock();
  return sync == 0 ? ret : -EUCLEAN;
}

static void state_set(enum usb_hid_inputdev_state_e state)
{
  irqstate_t flags = enter_critical_section();
  g_inputdev.stats.state = state;
  leave_critical_section(flags);
}

static void operation_error(int error)
{
  irqstate_t flags = enter_critical_section();
  if (g_inputdev.stats.operation_error == 0)
    { g_inputdev.stats.operation_error = normalize(error); }
  g_inputdev.stats.requested_up = false;
  leave_critical_section(flags);
}

static void cleanup_error(int error)
{
  irqstate_t flags = enter_critical_section();
  if (g_inputdev.stats.cleanup_error == 0)
    { g_inputdev.stats.cleanup_error = normalize(error); }
  g_inputdev.stats.requested_up = false;
  g_inputdev.stats.state = USB_HID_INPUTDEV_FAULT;
  leave_critical_section(flags);
}

static bool requested(void)
{
  irqstate_t flags = enter_critical_section();
  bool up = g_inputdev.stats.requested_up && !g_inputdev_lock_fault &&
            g_inputdev.active_generation == g_inputdev.generation;
  leave_critical_section(flags);
  return up;
}

static int schedule(unsigned long ticks)
{
  irqstate_t flags = enter_critical_section();
  int ret = 0;
  if (!g_inputdev.unregistering && work_available(&g_inputdev.work))
    {
      ret = normalize(work_queue_wq(g_inputdev.queue, &g_inputdev.work,
                                     inputdev_worker, NULL, ticks));
    }
  leave_critical_section(flags);
  return ret;
}

static int lower_retained(void)
{
  return g_inputdev.config.protocol == USB_HID_BOOT_KEYBOARD ?
         keyboard_event_retained(&g_inputdev.keyboard) :
         mouse_event_retained(&g_inputdev.mouse);
}

static int publish(void)
{
  const struct usb_hid_boot_event_s *event = &g_inputdev.pending;
  if ((event->type == USB_HID_BOOT_KEY &&
       g_inputdev.config.protocol != USB_HID_BOOT_KEYBOARD) ||
      (event->type == USB_HID_BOOT_MOUSE &&
       g_inputdev.config.protocol != USB_HID_BOOT_MOUSE))
    { return -EPROTO; }
  int ret = usb_hid_input_event(&g_inputdev.keyboard, &g_inputdev.mouse, event);
  if (ret == -ENOTSUP)
    {
      g_inputdev.stats.unsupported++;
      g_inputdev.stats.pending_event = false;
      return 0;
    }
  if (ret == -EAGAIN)
    { g_inputdev.stats.backpressure++; return ret; }
  if (ret == -ENODEV)
    {
      operation_error(ret);
      int retained = lower_retained();
      if (retained < 0) { return retained; }
      /* External unlink: old handles may still drain. Keep the CPU event
       * until they close; only then is there nobody left to receive it.
       */
      if (retained) { return -EAGAIN; }
      g_inputdev.stats.node_registered = false;
      g_inputdev.stats.discarded_offline++;
      g_inputdev.stats.pending_event = false;
      return 0;
    }
  if (ret != 0) { return ret; }
  g_inputdev.stats.events++;
  if (g_inputdev.released) { g_inputdev.stats.releases++; }
  g_inputdev.stats.pending_event = false;
  return 0;
}

/* One bounded CPU/USB action per iteration, including immediate empty
 * reports. Never hold a controller owner while calling the input upper.
 */
static int service(bool stopping)
{
  for (unsigned int n = 0; n < HID_INPUT_BUDGET; n++)
    {
      if (g_inputdev.stats.pending_event)
        {
          int ret = publish();
          if (ret != 0) { return ret == -EAGAIN ? HID_INPUT_WAIT : ret; }
          continue;
        }
      int ret = normalize(g_inputdev.config.read(g_inputdev.config.context,
                                                  &g_inputdev.pending));
      if (ret == 0)
        {
          if (g_inputdev.pending.type == USB_HID_BOOT_ERROR)
            {
              g_inputdev.stats.error_events++;
              if (!stopping) { return -EPROTO; }
              continue; /* Metadata, never a keyboard or mouse event. */
            }
          g_inputdev.stats.pending_event = true;
          continue;
        }
      if (ret != -EAGAIN) { return ret; }
      if (stopping) { return 0; }
      if (!requested()) { return HID_INPUT_STOP; }
      if (g_inputdev.waiting)
        {
          ret = normalize(g_inputdev.config.poll(g_inputdev.config.context));
          if (ret == -EAGAIN) { return HID_INPUT_WAIT; }
          if (ret == -ENOSPC) { continue; } /* Class still holds CPU report. */
          if (ret != 0) { return ret; }
          g_inputdev.waiting = false;
          g_inputdev.stats.reports++;
        }
      else
        {
          ret = normalize(g_inputdev.config.submit(g_inputdev.config.context));
          if (ret != 0) { return ret; }
          g_inputdev.waiting = true;
        }
    }
  return HID_INPUT_WAIT;
}

static void stop_session(void)
{
  state_set(USB_HID_INPUTDEV_STOPPING);
  if (!g_inputdev.stats.hardware_closed)
    {
      int ret = normalize(g_inputdev.config.close(g_inputdev.config.context));
      if (ret != 0) { cleanup_error(ret); return; }
      g_inputdev.stats.hardware_closed = true;
      g_inputdev.waiting = false;
    }
  int ret = service(true);
  if (ret == HID_INPUT_WAIT) { return; }
  if (ret != 0) { cleanup_error(ret); return; }
  if (!g_inputdev.released)
    {
      ret = normalize(g_inputdev.config.release(g_inputdev.config.context));
      if (ret != 0) { cleanup_error(ret); return; }
      g_inputdev.released = true;
      ret = service(true);
      if (ret == HID_INPUT_WAIT) { return; }
      if (ret != 0) { cleanup_error(ret); return; }
    }
  ret = normalize(g_inputdev.config.retire(g_inputdev.config.context));
  if (ret != 0) { cleanup_error(ret); return; }
  g_inputdev.opened = false;
  g_inputdev.stats.closed = true;
  g_inputdev.stats.stops++;
  state_set(g_inputdev.stats.operation_error ? USB_HID_INPUTDEV_FAULT :
                                               USB_HID_INPUTDEV_DOWN);
}

static void inputdev_worker(void *arg)
{
  (void)arg;
  irqstate_t flags = enter_critical_section();
  if (g_inputdev.executing || !g_inputdev.registered || g_inputdev.unregistering)
    { leave_critical_section(flags); return; }
  g_inputdev.executing = true;
  g_inputdev.stats.active_workers = 1;
  g_inputdev.stats.worker_runs++;
  bool start = g_inputdev.stats.state == USB_HID_INPUTDEV_DOWN &&
               g_inputdev.stats.requested_up && !g_inputdev_lock_fault;
  if (start)
    {
      g_inputdev.active_generation = g_inputdev.generation;
      g_inputdev.stats.state = USB_HID_INPUTDEV_STARTING;
      g_inputdev.stats.closed = false;
      g_inputdev.stats.hardware_closed = false;
      g_inputdev.stats.starts++;
    }
  leave_critical_section(flags);
  if (start)
    {
      g_inputdev.opened = true; /* close is mandatory even after open error. */
      g_inputdev.waiting = false;
      g_inputdev.released = false;
      g_inputdev.guard_failed = false;
      int ret = normalize(g_inputdev.config.open(g_inputdev.config.context));
      if (ret != 0) { operation_error(ret); }
      else if (requested()) { state_set(USB_HID_INPUTDEV_UP); }
    }
  if (g_inputdev.opened && !g_inputdev.stats.cleanup_error)
    {
      int ret = g_inputdev.guard_failed ? 0 :
        normalize(g_inputdev.config.keepalive(g_inputdev.config.context));
      if (ret != 0)
        {
          /* Try one hardware close, but do not retry an uncertain guard. */
          g_inputdev.guard_failed = true;
          operation_error(ret);
        }
      if (g_inputdev.stats.state == USB_HID_INPUTDEV_UP && requested())
        {
          ret = service(false);
          if (ret != 0 && ret != HID_INPUT_WAIT && ret != HID_INPUT_STOP)
            { operation_error(ret); }
        }
      if (!requested() || g_inputdev.stats.state == USB_HID_INPUTDEV_STOPPING)
        { stop_session(); }
    }
  /* Requests made inside callbacks only change intent. Decide and queue the
   * next run atomically with the executing handoff, so a last-moment start or
   * stop cannot be lost. This driver is restricted to single-core builds.
   */
  flags = enter_critical_section();
  bool again = g_inputdev.opened && !g_inputdev.stats.cleanup_error;
  if (!g_inputdev.opened && g_inputdev.stats.state == USB_HID_INPUTDEV_DOWN &&
      g_inputdev.stats.requested_up && !g_inputdev_lock_fault)
    { again = true; }
  if (again)
    {
      unsigned long ticks = MSEC2TICK(g_inputdev.config.interval_ms);
      int ret = schedule(ticks ? ticks : 1u);
      if (ret != 0)
        {
          g_inputdev.stats.queue_errors++;
          operation_error(ret);
          leave_critical_section(flags);
          if (g_inputdev.opened && !g_inputdev.stats.cleanup_error)
            { stop_session(); }
          /* A slow reader may still retain CPU events. No worker is queued
           * after this error; preserve everything and let the guard recover.
           */
          if (g_inputdev.opened) { cleanup_error(ret); }
          else { state_set(USB_HID_INPUTDEV_FAULT); }
          flags = enter_critical_section();
        }
    }
  g_inputdev.executing = false;
  g_inputdev.stats.active_workers = 0;
  leave_critical_section(flags);
}

int usb_hid_inputdev_register(const struct usb_hid_inputdev_config_s *config)
{
  if (config == NULL || config->path == NULL || config->queue_events == 0 ||
      config->queue_events > 255u || config->interval_ms == 0 ||
      config->interval_ms > 100u ||
      (config->protocol != USB_HID_BOOT_KEYBOARD && config->protocol != USB_HID_BOOT_MOUSE) ||
      config->open == NULL || config->submit == NULL || config->poll == NULL ||
      config->read == NULL || config->close == NULL || config->release == NULL ||
      config->retire == NULL || config->keepalive == NULL)
    { return -EINVAL; }
  size_t n = 0;
  while (n < HID_INPUT_PATH_SIZE && config->path[n]) { n++; }
  if (n <= 5u || n == HID_INPUT_PATH_SIZE || memcmp(config->path, "/dev/", 5u))
    { return -EINVAL; }
  for (size_t i = 5; i < n; i++) if (config->path[i] == '/') { return -EINVAL; }
  if (!strcmp(config->path + 5, ".") || !strcmp(config->path + 5, "..")) { return -EINVAL; }
  int ret = control_lock();
  if (ret != 0) { return ret; }
  if (g_inputdev.registered) { return control_unlock(-EALREADY); }
  if (g_inputdev.queue != NULL || g_inputdev.unregister_failed)
    { return control_unlock(-EUCLEAN); }
  ret = keyboard_event_retained(&g_inputdev.keyboard);
  if (ret == 0) { ret = mouse_event_retained(&g_inputdev.mouse); }
  if (ret != 0) { return control_unlock(ret < 0 ? ret : -EBUSY); }
  struct usb_hid_inputdev_config_s saved = *config;
  char path[HID_INPUT_PATH_SIZE];
  memcpy(path, config->path, n + 1u);
  memset(&g_inputdev, 0, sizeof(g_inputdev));
  g_inputdev.config = saved;
  memcpy(g_inputdev.path, path, n + 1u);
  g_inputdev.config.path = g_inputdev.path;
  g_inputdev.initialized = true;
  g_inputdev.stats.state = USB_HID_INPUTDEV_DOWN;
  g_inputdev.stats.closed = true;
  g_inputdev.stats.hardware_closed = true;
  g_inputdev.queue = work_queue_create("usbhid", 96, NULL, 8192, 1);
  if (g_inputdev.queue == NULL) { return control_unlock(-ENOMEM); }
  ret = saved.protocol == USB_HID_BOOT_KEYBOARD ?
    keyboard_register(&g_inputdev.keyboard, path, saved.queue_events) :
    mouse_register(&g_inputdev.mouse, path, saved.queue_events);
  if (ret != 0)
    {
      int sync = normalize(work_queue_free(g_inputdev.queue));
      if (sync == 0) { g_inputdev.queue = NULL; }
      else { cleanup_error(sync); }
      return control_unlock(sync == 0 ? ret : -EUCLEAN);
    }
  g_inputdev.stats.node_registered = true;
  g_inputdev.registered = true;
  return control_unlock(0);
}

static int request(bool up)
{
  int ret = control_lock();
  if (ret != 0) { return ret; }
  if (!g_inputdev.registered || g_inputdev.unregistering)
    { return control_unlock(-ENODEV); }
  if (g_inputdev.stats.state == USB_HID_INPUTDEV_FAULT ||
      g_inputdev.stats.operation_error)
    { return control_unlock(-EUCLEAN); }
  irqstate_t flags = enter_critical_section();
  if (g_inputdev.stats.requested_up != up)
    { g_inputdev.stats.requested_up = up; g_inputdev.generation++; }
  leave_critical_section(flags);
  flags = enter_critical_section();
  if ((up || g_inputdev.opened) && !g_inputdev.executing)
    {
      ret = schedule(0);
      if (ret != 0)
        {
          g_inputdev.stats.queue_errors++;
          operation_error(ret);
          if (g_inputdev.opened) { cleanup_error(ret); }
          else { state_set(USB_HID_INPUTDEV_FAULT); }
        }
    }
  leave_critical_section(flags);
  return control_unlock(ret);
}

int usb_hid_inputdev_start(void) { return request(true); }
int usb_hid_inputdev_stop(void) { return request(false); }

int usb_hid_inputdev_statistics(struct usb_hid_inputdev_stats_s *stats)
{
  if (stats == NULL) { return -EINVAL; }
  int ret = control_lock();
  if (ret != 0) { return ret; }
  if (!g_inputdev.initialized) { return control_unlock(-ENODEV); }
  irqstate_t flags = enter_critical_section();
  *stats = g_inputdev.stats;
  leave_critical_section(flags);
  return control_unlock(0);
}

int usb_hid_inputdev_unregister(void)
{
  int ret = control_lock();
  if (ret != 0) { return ret; }
  if (!g_inputdev.registered) { return control_unlock(-ENODEV); }
  if (g_inputdev.unregister_failed) { return control_unlock(-EUCLEAN); }
  if (!g_inputdev.stats.closed || g_inputdev.stats.requested_up ||
      (g_inputdev.stats.state != USB_HID_INPUTDEV_DOWN &&
       g_inputdev.stats.state != USB_HID_INPUTDEV_FAULT))
    { return control_unlock(-EBUSY); }
  g_inputdev.unregistering = true;
  ret = work_cancel_sync_wq(g_inputdev.queue, &g_inputdev.work);
  /* This kernel returns 1 when a running callback was waited out. */
  if (ret == 1 || ret == -ENOENT) { ret = 0; }
  if (ret == 0)
    {
      if (g_inputdev.stats.node_registered)
        {
          ret = g_inputdev.config.protocol == USB_HID_BOOT_KEYBOARD ?
            keyboard_unregister(&g_inputdev.keyboard, g_inputdev.path) :
            mouse_unregister_checked(&g_inputdev.mouse, g_inputdev.path);
          /* The checked upper API returns ENODEV before any path removal
           * when this lower was already unlinked. Leave any new same-name
           * device untouched; old files still retain our static lower.
           */
          if (ret == -ENODEV) { ret = 0; }
        }
    }
  if (ret != 0)
    {
      g_inputdev.unregister_failed = true;
      cleanup_error(ret);
      return control_unlock(normalize(ret));
    }
  g_inputdev.stats.node_registered = false;
  g_inputdev.registered = false;
  ret = normalize(work_queue_free(g_inputdev.queue));
  if (ret == 0)
    { g_inputdev.queue = NULL; state_set(USB_HID_INPUTDEV_RETIRED); }
  else { g_inputdev.unregister_failed = true; cleanup_error(ret); }
  return control_unlock(ret);
}
