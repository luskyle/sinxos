/****************************************************************************
 * drivers/input/input_upper.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

/* Adapted from Apache NuttX nuttx-12.8.0 keyboard_upper.c / mouse_upper.c.
 * See README.md for source hashes and lifecycle/backpressure changes. */

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/input/keyboard.h"
#include "sinxos/libs/input/kbd_codec.h"
#include "sinxos/libs/input/virtio-input-event-codes.h"
#include "sinxos/libs/input/mouse.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/semaphore.h"
#include "sinxos/poll.h"
#include "sinxos/sched.h"
#include "sinxos/string.h"

#define INPUT_PATH_SIZE 64u
#define INPUT_MAX_DEVICES 16u
#define INPUT_MAX_READERS 16u

enum input_kind_e { INPUT_KEYBOARD, INPUT_MOUSE };
struct input_upper_s;
struct input_reader_s
{
  struct input_reader_s *next;
  struct input_upper_s *upper;
  struct pollfd *poll;
  sem_t wait;
  unsigned int head;
  unsigned int count;
  unsigned int waiters;
  bool ready;
  unsigned char data[];
};

struct input_upper_s
{
  struct input_upper_s *next;
  struct input_reader_s *readers;
  void *lower;
  enum input_kind_e kind;
  unsigned int size;
  unsigned int capacity;
  unsigned int opens;
  unsigned int calls;
  bool live;
  bool retiring;
  bool fault;
  char path[INPUT_PATH_SIZE];
};

/* Task-only single-core flat build: one lifecycle lock also protects inode
 * private-pointer handoff and every reader ring. Never hold it across a lower
 * callback or a blocking read. A pending open acquires it before fetching the
 * inode pointer, so unlink can clear that pointer before freeing an upper.
 */
static mutex_t g_input_lock = NXMUTEX_INITIALIZER;
static struct input_upper_s *g_inputs;
static volatile bool g_input_fault;
static ssize_t input_unlock(ssize_t ret);
static void input_notify(struct input_reader_s *r, pollevent_t events);

static int input_lock(void)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (g_input_fault) { return -EUCLEAN; }
  if (nxmutex_is_hold(&g_input_lock)) { return -EDEADLK; }
  int ret = nxmutex_lock(&g_input_lock);
  if (ret != 0) { return ret > 0 ? -EIO : ret; }
  if (g_input_fault)
    { (void)input_unlock(-EUCLEAN); return -EUCLEAN; }
  return 0;
}

static ssize_t input_unlock(ssize_t ret)
{
  /* Match the BSP owner's single-core release rule: an awakened waiter must
   * not run before an uncertain unlock is quarantined.
   */
  (void)sched_lock();
  int sync = nxmutex_unlock(&g_input_lock);
  if (sync != 0)
    {
      g_input_fault = true;
      for (struct input_upper_s *u = g_inputs; u != NULL; u = u->next)
        for (struct input_reader_s *r = u->readers; r != NULL; r = r->next)
          { input_notify(r, POLLERR | POLLHUP); }
    }
  (void)sched_unlock();
  return sync == 0 ? ret : -EUCLEAN;
}

static struct input_upper_s *input_find(void *lower, enum input_kind_e kind)
{
  for (struct input_upper_s *u = g_inputs; u != NULL; u = u->next)
    if (u->lower == lower && u->kind == kind) { return u; }
  return NULL;
}

static void input_dispose(struct input_upper_s *u)
{
  if (u->live || u->opens || u->calls || u->fault) { return; }
  struct input_upper_s **link = &g_inputs;
  while (*link != u) { link = &(*link)->next; }
  *link = u->next;
  if (u->kind == INPUT_KEYBOARD)
    { ((struct keyboard_lowerhalf_s *)u->lower)->priv = NULL; }
  else { ((struct mouse_lowerhalf_s *)u->lower)->priv = NULL; }
  kmm_free(u);
}

static void input_notify(struct input_reader_s *r, pollevent_t events)
{
  int value;
  if (r->waiters && nxsem_get_value(&r->wait, &value) == 0 && value < 1)
    { (void)nxsem_post(&r->wait); }
  poll_notify(&r->poll, 1, events);
}

static void input_fault(struct input_upper_s *u)
{
  u->fault = true;
  for (struct input_reader_s *r = u->readers; r != NULL; r = r->next)
    { input_notify(r, POLLERR | POLLHUP); }
}

static void input_remove_reader(struct input_upper_s *u,
                                 struct input_reader_s *r)
{
  struct input_reader_s **link = &u->readers;
  while (*link != r) { link = &(*link)->next; }
  *link = r->next;
  if (r->poll != NULL) { r->poll->priv = NULL; }
  nxsem_destroy(&r->wait);
  kmm_free(r);
  u->opens--;
}

static int input_open(struct file *filep)
{
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct input_upper_s *u = filep->f_inode->i_private;
  if (u == NULL) { return input_unlock(-ENODEV); }
  if (u->fault) { return input_unlock(-EUCLEAN); }
  if (!u->live || u->retiring) { return input_unlock(-ENODEV); }
  if (u->opens == INPUT_MAX_READERS) { return input_unlock(-EMFILE); }
  if (u->kind == INPUT_MOUSE && (filep->f_oflags & O_ACCMODE) != O_RDONLY)
    { return input_unlock(-EACCES); }
  struct input_reader_s *r = kmm_zalloc(sizeof(*r) + u->capacity * u->size);
  if (r == NULL) { return input_unlock(-ENOMEM); }
  ret = nxsem_init(&r->wait, 0, 0);
  if (ret != 0) { kmm_free(r); return input_unlock(ret < 0 ? ret : -EIO); }
  r->upper = u; r->next = u->readers; u->readers = r; u->opens++;
  struct keyboard_lowerhalf_s *lower = u->lower;
  bool callback = u->kind == INPUT_KEYBOARD && lower->open != NULL;
  if (callback)
    {
      ret = input_unlock(0);
      if (ret != 0) { return ret; }
      ret = lower->open(lower);
      if (ret > 0) { ret = -EIO; }
      int sync = input_lock();
      if (sync != 0) { return sync; }
    }
  if (ret == 0 && u->live && !u->retiring && !u->fault)
    { r->ready = true; filep->f_priv = r; return input_unlock(0); }
  if (ret == 0)
    {
      /* Unlink during successful lower open: pair it with one close while
       * the reserved reader still retains the upper/lower objects.
       */
      ret = input_unlock(0);
      if (ret != 0) { return ret; }
      int close_ret = lower->close != NULL ? lower->close(lower) : 0;
      ret = input_lock();
      if (ret != 0) { return ret; }
      if (close_ret != 0) { input_fault(u); }
      ret = -ENODEV;
    }
  input_remove_reader(u, r);
  input_dispose(u);
  return input_unlock(ret);
}

static int input_close(struct file *filep)
{
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct input_reader_s *r = filep->f_priv;
  if (r == NULL) { return input_unlock(-EINVAL); }
  struct input_upper_s *u = r->upper;
  r->ready = false;
  struct keyboard_lowerhalf_s *lower = u->lower;
  if (u->kind == INPUT_KEYBOARD && lower->close != NULL)
    {
      ret = input_unlock(0);
      if (ret != 0) { return ret; }
      ret = lower->close(lower);
      if (ret > 0) { ret = -EIO; }
      int sync = input_lock();
      if (sync != 0) { return sync; }
      if (ret != 0) { input_fault(u); }
    }
  filep->f_priv = NULL;
  input_remove_reader(u, r);
  input_dispose(u);
  return input_unlock(ret);
}

static ssize_t input_read(struct file *filep, char *buffer, size_t length)
{
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct input_reader_s *r = filep->f_priv;
  if (r == NULL || !r->ready) { return input_unlock(-ENODEV); }
  struct input_upper_s *u = r->upper;
  if (length == 0) { return input_unlock(0); }
  if (buffer == NULL || length < u->size) { return input_unlock(-EINVAL); }
  for (;;)
    {
      if (r->count) { break; }
      if (!u->live || u->retiring || u->fault)
        {
          /* Pass disconnect wakeup to any other reader of this same file. */
          input_notify(r, POLLHUP | (u->fault ? POLLERR : 0));
          return input_unlock(u->fault ? -EUCLEAN : -ENODEV);
        }
      if (filep->f_oflags & O_NONBLOCK) { return input_unlock(-EAGAIN); }
      r->waiters++;
      ret = input_unlock(0);
      if (ret != 0) { return ret; }
      int waited = nxsem_wait(&r->wait);
      ret = input_lock();
      if (ret != 0) { return ret; }
      r->waiters--;
      if (waited != 0)
        {
          if (!u->live || u->retiring || u->fault)
            { input_notify(r, POLLHUP | (u->fault ? POLLERR : 0)); }
          return input_unlock(waited < 0 ? waited : -EIO);
        }
    }
  size_t records = length / u->size;
  if (records > r->count) { records = r->count; }
  for (size_t i = 0; i < records; i++)
    {
      memcpy(buffer + i * u->size, r->data + r->head * u->size, u->size);
      r->head = (r->head + 1u) % u->capacity;
    }
  r->count -= records;
  if (r->count) { input_notify(r, POLLIN); }
  else if (!u->live || u->retiring || u->fault) { input_notify(r, POLLHUP); }
  return input_unlock(records * u->size);
}

static ssize_t input_write(struct file *filep, const char *buffer, size_t length)
{
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct input_reader_s *r = filep->f_priv;
  if (r == NULL || !r->ready) { return input_unlock(-ENODEV); }
  struct input_upper_s *u = r->upper;
  if (!u->live || u->retiring) { return input_unlock(-ENODEV); }
  if (u->fault) { return input_unlock(-EUCLEAN); }
  if (u->kind != INPUT_KEYBOARD) { return input_unlock(-ENOSYS); }
  struct keyboard_lowerhalf_s *lower = u->lower;
  if (lower->write == NULL) { return input_unlock(-ENOSYS); }
  if (length && buffer == NULL) { return input_unlock(-EINVAL); }
  if (u->calls == (unsigned int)-1) { return input_unlock(-EOVERFLOW); }
  u->calls++;
  ret = input_unlock(0);
  if (ret != 0) { return ret; }
  ssize_t written = lower->write(lower, buffer, length);
  ret = input_lock();
  if (ret != 0) { return ret; }
  u->calls--;
  if (written > 0 && (size_t)written > length) { written = -EIO; }
  input_dispose(u);
  return input_unlock(written);
}

static int input_poll(struct file *filep, struct pollfd *fds, bool setup)
{
  if (fds == NULL) { return -EINVAL; }
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct input_reader_s *r = filep->f_priv;
  if (r == NULL || !r->ready) { return input_unlock(-ENODEV); }
  if (setup)
    {
      if (r->poll != NULL || fds->priv != NULL) { return input_unlock(-EBUSY); }
      r->poll = fds; fds->priv = r;
      pollevent_t events = r->count ? POLLIN : 0;
      if (!r->upper->live || r->upper->retiring) { events |= POLLHUP; }
      if (r->upper->fault) { events |= POLLERR; }
      poll_notify(&r->poll, 1, events);
    }
  else
    {
      if (r->poll != fds || fds->priv != r) { return input_unlock(-EINVAL); }
      r->poll = NULL; fds->priv = NULL;
    }
  return input_unlock(0);
}

#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
static int input_unlink(struct inode *inode)
{
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct input_upper_s *u = inode->i_private;
  if (u == NULL) { return input_unlock(-ENODEV); }
  u->live = false;
  inode->i_private = NULL;
  for (struct input_reader_s *r = u->readers; r != NULL; r = r->next)
    { input_notify(r, POLLHUP | (r->count ? POLLIN : 0)); }
  input_dispose(u);
  return input_unlock(0);
}
#endif

static const struct file_operations g_input_operations =
{
  .open = input_open, .close = input_close, .read = input_read,
  .write = input_write, .poll = input_poll,
#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
  .unlink = input_unlink,
#endif
};

static int input_register(void *lower, const char *path, uint8_t capacity,
                            enum input_kind_e kind)
{
  if (lower == NULL || path == NULL || capacity == 0) { return -EINVAL; }
  size_t n = 0;
  while (n < INPUT_PATH_SIZE && path[n]) { n++; }
  if (n <= 5u || n == INPUT_PATH_SIZE || memcmp(path, "/dev/", 5u) != 0)
    { return -EINVAL; }
  for (size_t i = 5; i < n; i++) if (path[i] == '/') { return -EINVAL; }
  if (!strcmp(path + 5, ".") || !strcmp(path + 5, "..")) { return -EINVAL; }
  int ret = input_lock();
  if (ret != 0) { return ret; }
  void **priv = kind == INPUT_KEYBOARD ?
    &((struct keyboard_lowerhalf_s *)lower)->priv :
    &((struct mouse_lowerhalf_s *)lower)->priv;
  if (*priv != NULL || input_find(lower, kind) != NULL) { return input_unlock(-EBUSY); }
  unsigned int devices = 0;
  for (struct input_upper_s *u = g_inputs; u != NULL; u = u->next) { devices++; }
  if (devices == INPUT_MAX_DEVICES) { return input_unlock(-ENOSPC); }
  struct input_upper_s *u = kmm_zalloc(sizeof(*u));
  if (u == NULL) { return input_unlock(-ENOMEM); }
  u->lower = lower; u->kind = kind; u->capacity = capacity;
  u->size = kind == INPUT_KEYBOARD ? sizeof(struct keyboard_event_s) : sizeof(struct mouse_report_s);
  memcpy(u->path, path, n + 1u);
  u->next = g_inputs; g_inputs = u; *priv = u; u->live = true;
  /* VFS registration has no lower callbacks; publication and state are atomic
   * to input callbacks under our lock. On failure no inode was published.
   */
  ret = register_driver(u->path, &g_input_operations, 0666, u);
  if (ret != 0)
    { u->live = false; input_dispose(u); if (ret > 0) { ret = -EIO; } }
  return input_unlock(ret);
}

static int input_unregister(void *lower, const char *path, enum input_kind_e kind)
{
  if (lower == NULL || path == NULL) { return -EINVAL; }
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct input_upper_s *u = input_find(lower, kind);
  if (u == NULL || !u->live) { return input_unlock(-ENODEV); }
  if (strcmp(path, u->path)) { return input_unlock(-EINVAL); }
  if (u->fault) { return input_unlock(-EUCLEAN); }
  if (u->retiring) { return input_unlock(-EBUSY); }
  if (u->calls == (unsigned int)-1) { return input_unlock(-EOVERFLOW); }
  u->retiring = true; u->calls++;
  ret = input_unlock(0);
  if (ret != 0) { return ret; }
  int removed = unregister_driver(path);
  ret = input_lock();
  if (ret != 0) { return ret; }
  u->calls--;
  /* This VFS can unlink an inode on EBUSY even if the driver unlink callback
   * failed. Keep its upper/lower alive on any uncertain removal; never retry a
   * path that may now belong to a different device.
   */
  if (u->live) { input_fault(u); }
  if (removed > 0) { removed = -EIO; }
  if (u->fault && removed == 0) { removed = -EUCLEAN; }
  input_dispose(u);
  return input_unlock(removed);
}

static int input_push_locked(struct input_upper_s *u, const void *event)
{
  if (u == NULL) { return -ENODEV; }
  if (u->fault) { return -EUCLEAN; }
  if (!u->live || u->retiring) { return -ENODEV; }
  /* Check all readers first: no release loss or partial broadcast when one
   * queue is full. A worker retains the event and retries only this enqueue.
   */
  for (struct input_reader_s *r = u->readers; r != NULL; r = r->next)
    if (r->ready && r->count == u->capacity) { return -EAGAIN; }
  for (struct input_reader_s *r = u->readers; r != NULL; r = r->next)
    if (r->ready)
      {
        unsigned int tail = (r->head + r->count) % u->capacity;
        memcpy(r->data + tail * u->size, event, u->size); r->count++;
        input_notify(r, POLLIN);
      }
  return 0;
}

int keyboard_register(struct keyboard_lowerhalf_s *lower, const char *path, uint8_t nums)
{ return input_register(lower, path, nums, INPUT_KEYBOARD); }
int mouse_register(struct mouse_lowerhalf_s *lower, const char *path, uint8_t nums)
{ return input_register(lower, path, nums, INPUT_MOUSE); }
int keyboard_unregister(struct keyboard_lowerhalf_s *lower, const char *path)
{ return input_unregister(lower, path, INPUT_KEYBOARD); }
int mouse_unregister_checked(struct mouse_lowerhalf_s *lower, const char *path)
{ return input_unregister(lower, path, INPUT_MOUSE); }
void mouse_unregister(struct mouse_lowerhalf_s *lower, const char *path)
{ (void)mouse_unregister_checked(lower, path); }

static int input_retained(void *lower, enum input_kind_e kind)
{
  if (lower == NULL) { return -EINVAL; }
  int ret = input_lock();
  if (ret != 0) { return ret; }
  return input_unlock(input_find(lower, kind) != NULL ? 1 : 0);
}
int keyboard_event_retained(struct keyboard_lowerhalf_s *lower)
{ return input_retained(lower, INPUT_KEYBOARD); }
int mouse_event_retained(struct mouse_lowerhalf_s *lower)
{ return input_retained(lower, INPUT_MOUSE); }

int keyboard_event_try(struct keyboard_lowerhalf_s *lower, uint32_t keycode,
                         uint32_t type)
{
  if (lower == NULL || keycode == 0 || type > KEYBOARD_RELEASE) { return -EINVAL; }
  int ret = input_lock();
  if (ret != 0) { return ret; }
  struct keyboard_event_s event = { type, keycode };
  return input_unlock(input_push_locked(input_find(lower, INPUT_KEYBOARD), &event));
}
void keyboard_event(struct keyboard_lowerhalf_s *lower, uint32_t code, uint32_t type)
{ (void)keyboard_event_try(lower, code, type); }

int mouse_event_try(struct mouse_lowerhalf_s *lower, const struct mouse_report_s *event)
{
  if (lower == NULL || event == NULL || (event->buttons & ~7u)) { return -EINVAL; }
  int ret = input_lock();
  if (ret != 0) { return ret; }
  /* Initialize padding too: the character ABI must never disclose caller stack. */
  struct mouse_report_s sample;
  memset(&sample, 0, sizeof(sample));
  sample.buttons = event->buttons; sample.x = event->x; sample.y = event->y;
#ifdef CONFIG_INPUT_MOUSE_WHEEL
  sample.wheel = event->wheel;
#endif
  return input_unlock(input_push_locked(input_find(lower, INPUT_MOUSE), &sample));
}
void mouse_event(void *priv, const struct mouse_report_s *event)
{
  if (event == NULL || (event->buttons & ~7u)) { return; }
  int ret = input_lock();
  if (ret != 0) { return; }
  for (struct input_upper_s *u = g_inputs; u != NULL; u = u->next)
    if (u == priv && u->kind == INPUT_MOUSE)
      {
        struct mouse_report_s sample;
        memset(&sample, 0, sizeof(sample));
        sample.buttons = event->buttons; sample.x = event->x; sample.y = event->y;
#ifdef CONFIG_INPUT_MOUSE_WHEEL
        sample.wheel = event->wheel;
#endif
        (void)input_push_locked(u, &sample);
        break;
      }
  (void)input_unlock(0);
}

/* Existing legacy helper uses the kbd_codec namespace, not X11 keysyms. */
uint32_t keyboard_translate_virtio_code(uint16_t keycode)
{
  switch (keycode)
    {
      case KEY_DELETE:
        return KEYCODE_FWDDEL;
      case KEY_BACKSPACE:
        return KEYCODE_BACKDEL;
      case KEY_HOME:
        return KEYCODE_HOME;
      case KEY_END:
        return KEYCODE_END;
      case KEY_LEFT:
        return KEYCODE_LEFT;
      case KEY_RIGHT:
        return KEYCODE_RIGHT;
      case KEY_UP:
        return KEYCODE_UP;
      case KEY_DOWN:
        return KEYCODE_DOWN;
      case KEY_PAGEUP:
        return KEYCODE_PAGEUP;
      case KEY_PAGEDOWN:
        return KEYCODE_PAGEDOWN;
      case KEY_ENTER:
        return KEYCODE_ENTER;
      case KEY_CAPSLOCK:
        return KEYCODE_CAPSLOCK;
      case KEY_SCROLLLOCK:
        return KEYCODE_SCROLLLOCK;
      case KEY_NUMLOCK:
        return KEYCODE_NUMLOCK;
      case KEY_SYSRQ:
        return KEYCODE_PRTSCRN;
      case KEY_F1:
        return KEYCODE_F1;
      case KEY_F2:
        return KEYCODE_F2;
      case KEY_F3:
        return KEYCODE_F3;
      case KEY_F4:
        return KEYCODE_F4;
      case KEY_F5:
        return KEYCODE_F5;
      case KEY_F6:
        return KEYCODE_F6;
      case KEY_F7:
        return KEYCODE_F7;
      case KEY_F8:
        return KEYCODE_F8;
      case KEY_F9:
        return KEYCODE_F9;
      case KEY_F10:
        return KEYCODE_F10;
      case KEY_F11:
        return KEYCODE_F11;
      case KEY_F12:
        return KEYCODE_F12;
      case KEY_F13:
        return KEYCODE_F13;
      case KEY_F14:
        return KEYCODE_F14;
      case KEY_F15:
        return KEYCODE_F15;
      case KEY_F16:
        return KEYCODE_F16;
      case KEY_F17:
        return KEYCODE_F17;
      case KEY_F18:
        return KEYCODE_F18;
      case KEY_F19:
        return KEYCODE_F19;
      case KEY_F20:
        return KEYCODE_F20;
      case KEY_F21:
        return KEYCODE_F21;
      case KEY_F22:
        return KEYCODE_F22;
      case KEY_F23:
        return KEYCODE_F23;
      case KEY_F24:
        return KEYCODE_F24;
      default:
        return keycode;
    }
}
