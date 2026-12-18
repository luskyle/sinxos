/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "drivers/usb/usb_hid_boot.h"

/* Deliberately opaque OS types: the USB and input fixtures use distinct
 * kernel primitive models in separate translation units. Production public
 * event/config types are used inside the input fixture itself.
 */
struct inputdev_model_ops_s
{
  int (*open)(void *);
  int (*submit)(void *);
  int (*poll)(void *);
  int (*read)(void *,struct usb_hid_boot_event_s *);
  int (*close)(void *);
  int (*release)(void *);
  int (*retire)(void *);
  int (*keepalive)(void *);
  void *context;
};
struct inputdev_model_status_s
{
  bool closed, pending;
  unsigned int events, releases, errors;
  int operation_error, cleanup_error;
};
int inputdev_model_register(unsigned int protocol,unsigned int capacity,
                           const struct inputdev_model_ops_s *ops,
                           void (*lock_observer)(void));
void inputdev_model_observe(void (*lock_observer)(void));
void inputdev_model_fail_outer_unlock(void);
void inputdev_model_clear_unlock_error(void);
void inputdev_model_clock(uint64_t (*now_ms)(void), int (*sleep_us)(unsigned int));
void inputdev_model_file_close_error(int error);
struct inputdev_model_status_s inputdev_model_status(void);
void inputdev_model_expect_key(uint32_t code,uint32_t type);
void inputdev_model_expect_mouse(unsigned int buttons,int x,int y);
bool inputdev_model_tick(void);
void inputdev_model_reader_open(const char *path);
int inputdev_model_reader_read(void *data,size_t size);
void inputdev_model_reader_close(void);
void inputdev_model_unlink(const char *path);
void inputdev_model_assert_clean(void);
int usb_hid_inputdev_start(void);
int usb_hid_inputdev_stop(void);
int usb_hid_inputdev_unregister(void);
