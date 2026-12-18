/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hid_inputdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/sched.h"
#include "raspi4b_hid_inputdev.h"
#include "raspi4b_usb_hid_runtime.h"
#include "raspi4b_xhci_owner.h"

static mutex_t g_binding_lock = NXMUTEX_INITIALIZER;
static volatile bool g_binding_fault;
static bool g_binding_registered;
static struct raspi4b_usb_hid_selector_s g_binding_selector;

void raspi4b_hid_inputdev_quarantine(void)
{
  irqstate_t flags = enter_critical_section();
  g_binding_fault = true;
  leave_critical_section(flags);
}

static int binding_unlock(int ret)
{
  (void)sched_lock();
  int sync = nxmutex_unlock(&g_binding_lock);
  if (sync != 0) { g_binding_fault = true; }
  (void)sched_unlock();
  return sync == 0 ? ret : -EUCLEAN;
}

static int binding_lock(void)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (raspi4b_xhci_owner_held()) { return -EDEADLK; }
  if (g_binding_fault) { return -EUCLEAN; }
  if (nxmutex_is_hold(&g_binding_lock)) { return -EDEADLK; }
  int ret = nxmutex_lock(&g_binding_lock);
  if (ret != 0) { return ret > 0 ? -EIO : ret; }
  return g_binding_fault ? binding_unlock(-EUCLEAN) : 0;
}

static int binding_open(void *context)
{
  if (context != &g_binding_selector) { return -EINVAL; }
  return g_binding_fault ? -EUCLEAN :
    raspi4b_usb_hid_runtime_open(&g_binding_selector);
}
static int binding_submit(void *context)
{
  (void)context;
  return g_binding_fault ? -EUCLEAN : raspi4b_usb_hid_runtime_submit();
}
static int binding_poll(void *context)
{
  (void)context;
  return g_binding_fault ? -EUCLEAN : raspi4b_usb_hid_runtime_poll();
}
static int binding_read(void *context, struct usb_hid_boot_event_s *event)
{ (void)context; return raspi4b_usb_hid_runtime_read(event); }
static int binding_close(void *context)
{ (void)context; return raspi4b_usb_hid_runtime_close(); }
static int binding_release(void *context)
{ (void)context; return raspi4b_usb_hid_runtime_release(); }
static int binding_retire(void *context)
{
  (void)context;
  return g_binding_fault ? -EUCLEAN : raspi4b_usb_hid_runtime_retire();
}
static int binding_keepalive(void *context)
{
  (void)context;
  return g_binding_fault ? -EUCLEAN : raspi4b_usb_hid_runtime_keepalive();
}

int raspi4b_hid_inputdev_register(
  const struct raspi4b_usb_hid_selector_s *selector, const char *path,
  unsigned int queue_events, unsigned int interval_ms)
{
  int ret = raspi4b_usb_hid_validate_selector(selector);
  if (ret != 0) { return ret; }
  ret = binding_lock();
  if (ret != 0) { return ret; }
  if (g_binding_registered) { return binding_unlock(-EALREADY); }
  g_binding_selector = *selector;
  const struct usb_hid_inputdev_config_s config =
    { .protocol = selector->protocol, .path = path,
      .queue_events = queue_events, .interval_ms = interval_ms,
      .open = binding_open, .submit = binding_submit, .poll = binding_poll,
      .read = binding_read, .close = binding_close, .release = binding_release,
      .retire = binding_retire, .keepalive = binding_keepalive,
      .context = &g_binding_selector };
  ret = usb_hid_inputdev_register(&config);
  if (ret == 0) { g_binding_registered = true; }
  else if (ret == -EUCLEAN) { g_binding_fault = true; }
  return binding_unlock(ret);
}

static int binding_control(int (*operation)(void))
{
  int ret = binding_lock();
  if (ret != 0) { return ret; }
  ret = g_binding_registered ? operation() : -ENODEV;
  return binding_unlock(ret);
}
int raspi4b_hid_inputdev_start(void)
{ return binding_control(usb_hid_inputdev_start); }
int raspi4b_hid_inputdev_stop(void)
{ return binding_control(usb_hid_inputdev_stop); }

int raspi4b_hid_inputdev_statistics(struct usb_hid_inputdev_stats_s *stats)
{
  int ret = binding_lock();
  if (ret != 0) { return ret; }
  ret = g_binding_registered ? usb_hid_inputdev_statistics(stats) : -ENODEV;
  return binding_unlock(ret);
}

int raspi4b_hid_inputdev_unregister(void)
{
  int ret = binding_lock();
  if (ret != 0) { return ret; }
  ret = g_binding_registered ? usb_hid_inputdev_unregister() : -ENODEV;
  if (ret == 0) { g_binding_registered = false; }
  return binding_unlock(ret);
}
