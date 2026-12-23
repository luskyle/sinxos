/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "raspi4b_hdmi_cec_dev.h"

static const struct file_operations *g_fops;
static void *g_private;
static char g_path[64];
static unsigned int g_mode;
static bool g_lock_held;
static bool g_interrupt;

bool up_interrupt_context(void) { return g_interrupt; }
int nxmutex_init(mutex_t *mutex) { *mutex = 0; return 0; }
int nxmutex_destroy(mutex_t *mutex) { (void)mutex; return 0; }
int nxmutex_lock(mutex_t *mutex)
{
  assert(!g_lock_held); *mutex = 1; g_lock_held = true; return 0;
}
int nxmutex_unlock(mutex_t *mutex)
{
  assert(g_lock_held); *mutex = 0; g_lock_held = false; return 0;
}
int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  strcpy(g_path, path); g_fops = ops; g_mode = mode; g_private = priv; return 0;
}
int unregister_driver(const char *path)
{
  assert(g_fops != NULL && strcmp(path, g_path) == 0);
  g_fops = NULL; g_private = NULL; return 0;
}

static uint8_t g_address = 4u;
static unsigned int g_enable_calls;
static unsigned int g_address_calls;
static unsigned int g_transmit_calls;
static int g_cec_enable_result;
static int g_cec_address_result;
static unsigned int g_cec_stop_calls;

int raspi4b_hdmi_cec_enable(struct raspi4b_hdmi_s *session)
{
  g_enable_calls++; session->cec.enabled = true; session->clock_acquired = true;
  return g_cec_enable_result;
}
int raspi4b_hdmi_cec_set_logical_address(struct raspi4b_hdmi_s *session,
                                         uint8_t address)
{
  g_address_calls++; g_address = address;
  if (g_cec_address_result < 0)
    {
      session->cec.fault = true;
    }
  return g_cec_address_result;
}
int raspi4b_hdmi_cec_stop(struct raspi4b_hdmi_s *session)
{
  g_cec_stop_calls++;
  session->cec.enabled = false; session->clock_acquired = false; return 0;
}
int raspi4b_hdmi_recover_close(struct raspi4b_hdmi_s *session)
{
  session->fault = false; session->cec.fault = false;
  session->cec.enabled = false; session->clock_acquired = false; return 0;
}
int bcm2711_hdmi_cec_session_transmit_start(
  struct bcm2711_hdmi_cec_session_s *session, const uint8_t *message,
  size_t length)
{
  (void)session; (void)message; (void)length; g_transmit_calls++; return 0;
}
int raspi4b_hdmi_l2_controller_parent_acquire(
  struct raspi4b_hdmi_l2_controller_s *controller) { (void)controller; return 0; }
int raspi4b_hdmi_l2_controller_parent_arm(
  struct raspi4b_hdmi_l2_controller_s *controller) { (void)controller; return 0; }
int raspi4b_hdmi_l2_controller_parent_disarm(
  struct raspi4b_hdmi_l2_controller_s *controller) { (void)controller; return 0; }
int raspi4b_hdmi_l2_controller_parent_release(
  struct raspi4b_hdmi_l2_controller_s *controller) { (void)controller; return 0; }
int raspi4b_hdmi_l2_controller_parent_recover_close(
  struct raspi4b_hdmi_l2_controller_s *controller) { (void)controller; return 0; }
int raspi4b_hdmi_l2_client_start(struct raspi4b_hdmi_l2_s *session,
                                 unsigned int client,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context)
{
  (void)session; (void)client; (void)dispatch; (void)context; return 0;
}
int raspi4b_hdmi_l2_client_stop(struct raspi4b_hdmi_l2_s *session,
                                unsigned int client)
{
  (void)session; (void)client; return 0;
}
int raspi4b_hdmi_l2_start(struct raspi4b_hdmi_l2_s *session)
{
  session->session.active = true; return 0;
}
int raspi4b_hdmi_l2_stop(struct raspi4b_hdmi_l2_s *session)
{
  session->session.active = false; return 0;
}
int raspi4b_hdmi_l2_recover_close(struct raspi4b_hdmi_l2_s *session)
{
  session->session.active = false; session->fault = false; return 0;
}

int main(void)
{
  struct raspi4b_hdmi_cec_dev_s owner;
  struct raspi4b_hdmi_cec_runtime_s runtime;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_s l2;
  struct raspi4b_hdmi_l2_controller_s controller;
  struct file file;
  uint8_t address = 4u;

  memset(&owner, 0, sizeof(owner)); memset(&runtime, 0, sizeof(runtime));
  memset(&hdmi, 0, sizeof(hdmi)); memset(&l2, 0, sizeof(l2));
  memset(&controller, 0, sizeof(controller)); memset(&file, 0, sizeof(file));
  g_fops = NULL; g_private = NULL; g_lock_held = false; g_interrupt = false;
  g_enable_calls = g_address_calls = g_transmit_calls = 0u;
  g_cec_enable_result = 0; g_cec_address_result = 0; g_cec_stop_calls = 0u;
  hdmi.identity = &hdmi; hdmi.ready = true;
  hdmi.port = 0u; l2.identity = &l2; l2.ready = true; l2.port = 0u;
  l2.controller = &controller; controller.identity = &controller;
  controller.ready = true; controller.size = 0x30u;
  controller.controller.identity = &controller.controller;
  assert(raspi4b_hdmi_cec_runtime_initialize(&runtime, &hdmi, &l2) == 0);
  assert(raspi4b_hdmi_cec_dev_initialize(&owner, &runtime) == 0);
  assert(strcmp(g_path, "/dev/cec0") == 0 && g_private == &owner.device);
  file.f_inode = &(struct inode){ &owner.device }; file.f_oflags = O_RDWR;
  assert(g_fops->open(&file) == 0);
  address = 5u;
  assert(g_fops->ioctl(&file, BCM2711_HDMI_CEC_IOC_SET_ADDRESS,
                       (unsigned long)&address) == 0);
  assert(g_address_calls == 0u && owner.device.logical_address == 5u);
  address = 4u;
  assert(g_fops->ioctl(&file, BCM2711_HDMI_CEC_IOC_SET_ADDRESS,
                       (unsigned long)&address) == 0);
  assert(g_fops->ioctl(&file, BCM2711_HDMI_CEC_IOC_START,
                       (unsigned long)&address) == 0);
  assert(g_enable_calls == 1u && g_address_calls == 1u && g_address == 4u);
  address = 5u;
  assert(g_fops->ioctl(&file, BCM2711_HDMI_CEC_IOC_SET_ADDRESS,
                       (unsigned long)&address) == 0);
  assert(g_address_calls == 2u && g_address == 5u &&
         owner.runtime->logical_address == 5u);
  owner.runtime->protocol.protocol.active = true;
  address = 6u;
  assert(g_fops->ioctl(&file, BCM2711_HDMI_CEC_IOC_SET_ADDRESS,
                       (unsigned long)&address) == -EBUSY);
  owner.runtime->protocol.protocol.active = false;
  g_cec_address_result = -EIO;
  address = 6u;
  assert(g_fops->ioctl(&file, BCM2711_HDMI_CEC_IOC_SET_ADDRESS,
                       (unsigned long)&address) == -EIO);
  assert(owner.device.fault && owner.fault);
  assert(g_fops->close(&file) == -EUCLEAN);
  assert(g_fops->ioctl(&file, BCM2711_HDMI_CEC_IOC_RECOVER, 1u) == 0);
  assert(!owner.device.fault && !owner.fault && !runtime.logical_address_set);
  assert(raspi4b_hdmi_cec_dev_close(&owner) == -EBUSY);
  assert(g_fops->close(&file) == 0);
  assert(raspi4b_hdmi_cec_dev_close(&owner) == 0);
  puts("Pi 4B HDMI CEC device binding tests passed.");
  return 0;
}
