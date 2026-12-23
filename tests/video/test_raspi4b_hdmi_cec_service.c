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
#include "raspi4b_hdmi_cec_service.h"

static bool g_lock_held;
static bool g_irq;
static unsigned int g_hdmi_init_calls;
static unsigned int g_hdmi_close_calls;
static unsigned int g_l2_init_calls;
static unsigned int g_runtime_init_calls;
static unsigned int g_runtime_recover_calls;
static unsigned int g_runtime_close_calls;
static unsigned int g_dev_init_calls;
static unsigned int g_dev_close_calls;
static unsigned int g_l2_close_calls;
static unsigned int g_l2_recover_calls;
static unsigned int g_l2_controller_close_calls;
static unsigned int g_hdmi_recover_calls;
static int g_hdmi_init_result;
static int g_l2_controller_init_result;
static int g_l2_init_result;
static int g_runtime_init_result;
static int g_dev_init_result;
static int g_dev_close_result;

static void reset(void)
{
  g_lock_held = false;
  g_irq = false;
  g_hdmi_init_calls = g_hdmi_close_calls = g_l2_init_calls = 0u;
  g_runtime_init_calls = g_dev_init_calls = g_dev_close_calls = 0u;
  g_runtime_recover_calls = g_runtime_close_calls = 0u;
  g_l2_close_calls = g_l2_recover_calls = 0u;
  g_l2_controller_close_calls = g_hdmi_recover_calls = 0u;
  g_hdmi_init_result = 0;
  g_l2_controller_init_result = 0;
  g_l2_init_result = 0;
  g_runtime_init_result = 0;
  g_dev_init_result = 0;
  g_dev_close_result = 0;
}

bool up_interrupt_context(void) { return g_irq; }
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
  (void)path; (void)ops; (void)mode; (void)priv; return 0;
}
int unregister_driver(const char *path) { (void)path; return 0; }

int raspi4b_hdmi_resources_parse(const void *fdt, unsigned int size,
                                 struct raspi4b_hdmi_resources_s *resources)
{
  (void)fdt; (void)size;
  memset(resources, 0, sizeof(*resources));
  resources->port[0].present = true; resources->port[0].active = true;
  return 0;
}
const void *fdt_get(void) { return (const void *)1; }
unsigned int fdt_get_size(void) { return 1u; }

int raspi4b_hdmi_initialize(struct raspi4b_hdmi_s *session, unsigned int port)
{
  (void)port; g_hdmi_init_calls++;
  if (g_hdmi_init_result < 0)
    {
      return g_hdmi_init_result;
    }
  session->identity = session; session->ready = true;
  session->port = 0u; return 0;
}
int raspi4b_hdmi_close(struct raspi4b_hdmi_s *session)
{
  g_hdmi_close_calls++; (void)session; return 0;
}
int raspi4b_hdmi_recover_close(struct raspi4b_hdmi_s *session)
{
  g_hdmi_recover_calls++; (void)session; return 0;
}
int raspi4b_hdmi_l2_controller_initialize(
  struct raspi4b_hdmi_l2_controller_s *controller,
  const struct raspi4b_hdmi_resources_s *resources)
{
  (void)resources; g_l2_init_calls++; controller->identity = controller;
  controller->ready = true; controller->size = 0x30u;
  controller->controller.identity = &controller->controller;
  return g_l2_controller_init_result;
}
int raspi4b_hdmi_l2_initialize(struct raspi4b_hdmi_l2_s *session,
                               struct raspi4b_hdmi_l2_controller_s *controller,
                               unsigned int port)
{
  (void)controller; (void)port;
  if (g_l2_init_result < 0)
    {
      return g_l2_init_result;
    }
  session->identity = session; session->ready = true;
  session->port = 0u; return 0;
}
int raspi4b_hdmi_l2_close(struct raspi4b_hdmi_l2_s *session)
{
  g_l2_close_calls++; (void)session; return 0;
}
int raspi4b_hdmi_l2_recover_close(struct raspi4b_hdmi_l2_s *session)
{
  g_l2_recover_calls++; session->fault = false; return 0;
}
int raspi4b_hdmi_l2_controller_close(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  g_l2_controller_close_calls++; (void)controller; return 0;
}
int raspi4b_hdmi_l2_controller_parent_recover_close(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller; return 0;
}
int raspi4b_hdmi_cec_runtime_initialize(
  struct raspi4b_hdmi_cec_runtime_s *runtime,
  struct raspi4b_hdmi_s *hdmi, struct raspi4b_hdmi_l2_s *l2)
{
  (void)hdmi; (void)l2; g_runtime_init_calls++;
  if (g_runtime_init_result < 0)
    {
      return g_runtime_init_result;
    }
  runtime->identity = runtime;
  runtime->ready = true; return 0;
}
int raspi4b_hdmi_cec_runtime_recover_close(
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  g_runtime_recover_calls++; runtime->fault = false; return 0;
}
int raspi4b_hdmi_cec_runtime_close(
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  g_runtime_close_calls++; (void)runtime; return 0;
}
int raspi4b_hdmi_cec_dev_initialize(
  struct raspi4b_hdmi_cec_dev_s *owner,
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  (void)runtime; g_dev_init_calls++;
  if (g_dev_init_result < 0)
    {
      return g_dev_init_result;
    }
  owner->identity = owner;
  owner->ready = true; owner->registered = true; return 0;
}
int raspi4b_hdmi_cec_dev_close(struct raspi4b_hdmi_cec_dev_s *owner)
{
  g_dev_close_calls++; (void)owner; return g_dev_close_result;
}
int raspi4b_hdmi_cec_dev_recover_close(struct raspi4b_hdmi_cec_dev_s *owner)
{
  g_dev_close_calls++; (void)owner; return 0;
}

int main(void)
{
  struct raspi4b_hdmi_cec_service_s service;
  struct raspi4b_hdmi_cec_service_s before;
  int i;
  memset(&service, 0, sizeof(service));
  reset();
  assert(raspi4b_hdmi_cec_service_initialize(&service, 0u) == 0);
  assert(g_hdmi_init_calls == 1u && g_l2_init_calls == 1u);
  assert(g_runtime_init_calls == 1u && g_dev_init_calls == 1u);
  assert(service.ready && service.bound);
  assert(raspi4b_hdmi_cec_service_close(&service) == 0);
  assert(g_dev_close_calls == 1u && g_hdmi_close_calls == 1u);
  assert(g_runtime_close_calls == 1u && g_l2_close_calls == 1u &&
         g_l2_controller_close_calls == 1u);
  assert(service.identity == NULL && !service.ready);

  memset(&service, 0, sizeof(service));
  reset();
  assert(raspi4b_hdmi_cec_service_initialize(&service, 0u) == 0);
  g_irq = true;
  assert(raspi4b_hdmi_cec_service_close(&service) == -EPERM);
  g_irq = false;
  assert(service.ready && service.identity == &service);
  assert(raspi4b_hdmi_cec_service_close(&service) == 0);

  memset(&service, 0, sizeof(service));
  reset();
  g_dev_init_result = -EIO;
  assert(raspi4b_hdmi_cec_service_initialize(&service, 0u) == -EIO);
  assert(g_runtime_init_calls == 1u && g_runtime_close_calls == 1u &&
         g_l2_close_calls == 1u && g_l2_controller_close_calls == 1u &&
         g_hdmi_close_calls == 1u && service.identity == NULL);

  memset(&service, 0, sizeof(service));
  reset();
  assert(raspi4b_hdmi_cec_service_initialize(&service, 0u) == 0);
  service.device.identity = NULL;
  service.device.ready = false;
  service.runtime.fault = true;
  assert(raspi4b_hdmi_cec_service_recover_close(&service) == 0);
  assert(g_runtime_recover_calls == 1u && g_runtime_close_calls == 1u &&
         g_l2_close_calls == 1u && g_l2_controller_close_calls == 1u &&
         g_hdmi_close_calls == 1u && service.identity == NULL);

  memset(&service, 0, sizeof(service));
  reset();
  assert(raspi4b_hdmi_cec_service_initialize(&service, 0u) == 0);
  before = service;
  g_dev_close_result = -EIO;
  assert(raspi4b_hdmi_cec_service_close(&service) == -EIO);
  assert(service.fault && service.last_error == -EIO && service.ready);
  assert(memcmp(&service, &before, sizeof(service)) != 0);
  for (i = 0; i < 1; i++)
    {
      assert(g_l2_close_calls == 0u);
    }
  puts("Pi 4B HDMI CEC service composition tests passed.");
  return 0;
}
