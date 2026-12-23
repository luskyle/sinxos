/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_service.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_cec_service.h"
#include "raspi4b_hdmi_resources.h"

static bool service_valid(const struct raspi4b_hdmi_cec_service_s *service)
{
  return service != NULL && service->identity == service && service->ready &&
         service->bound;
}

static int service_fail(struct raspi4b_hdmi_cec_service_s *service,
                        int error)
{
  service->fault = true;
  service->last_error = error;
  return error;
}

int raspi4b_hdmi_cec_service_initialize(
  struct raspi4b_hdmi_cec_service_s *service, unsigned int port)
{
  struct raspi4b_hdmi_resources_s resources;
  int ret;

  if (service == NULL || service->identity != NULL ||
      port >= RASPI4B_HDMI_COUNT)
    {
      return -EINVAL;
    }
  memset(service, 0, sizeof(*service));
  ret = raspi4b_hdmi_resources_parse(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (!resources.port[port].present || !resources.port[port].active)
    {
      return -ENODEV;
    }
  ret = raspi4b_hdmi_initialize(&service->hdmi, port);
  if (ret < 0)
    {
      memset(service, 0, sizeof(*service));
      return ret;
    }
  ret = raspi4b_hdmi_l2_controller_initialize(&service->l2_controller,
                                               &resources);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_initialize(&service->l2,
                                        &service->l2_controller, port);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_cec_runtime_initialize(&service->runtime,
                                                &service->hdmi,
                                                &service->l2);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_cec_dev_initialize(&service->device,
                                            &service->runtime);
    }
  if (ret < 0)
    {
      int cleanup;

      service->identity = service;
      service->ready = true;
      service->bound = true;
      cleanup = raspi4b_hdmi_cec_service_recover_close(service);
      memset(service, 0, sizeof(*service));
      return cleanup < 0 ? cleanup : ret;
    }
  service->identity = service;
  service->ready = true;
  service->bound = true;
  return 0;
}

int raspi4b_hdmi_cec_service_close(
  struct raspi4b_hdmi_cec_service_s *service)
{
  int ret;

  if (!service_valid(service))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (service->device.identity != NULL)
    {
      ret = raspi4b_hdmi_cec_dev_close(&service->device);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->runtime.identity != NULL)
    {
      ret = raspi4b_hdmi_cec_runtime_close(&service->runtime);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->l2.identity != NULL)
    {
      ret = raspi4b_hdmi_l2_close(&service->l2);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->l2_controller.identity != NULL)
    {
      ret = raspi4b_hdmi_l2_controller_close(&service->l2_controller);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  ret = raspi4b_hdmi_close(&service->hdmi);
  if (ret < 0)
    {
      return service_fail(service, ret);
    }
  memset(service, 0, sizeof(*service));
  return 0;
}

int raspi4b_hdmi_cec_service_recover_close(
  struct raspi4b_hdmi_cec_service_s *service)
{
  bool runtime_recovered = false;
  int ret;

  if (!service_valid(service))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (service->device.identity != NULL)
    {
      ret = raspi4b_hdmi_cec_dev_recover_close(&service->device);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
      runtime_recovered = true;
    }
  if (service->runtime.identity != NULL)
    {
      if (!runtime_recovered && service->runtime.fault)
        {
          ret = raspi4b_hdmi_cec_runtime_recover_close(&service->runtime);
          if (ret < 0)
            {
              return service_fail(service, ret);
            }
        }
      ret = raspi4b_hdmi_cec_runtime_close(&service->runtime);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->l2.identity != NULL)
    {
      if (service->l2.fault)
        {
          ret = raspi4b_hdmi_l2_recover_close(&service->l2);
          if (ret < 0)
            {
              return service_fail(service, ret);
            }
        }
      ret = raspi4b_hdmi_l2_close(&service->l2);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->l2_controller.identity != NULL)
    {
      ret = raspi4b_hdmi_l2_controller_parent_recover_close(
        &service->l2_controller);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
      ret = raspi4b_hdmi_l2_controller_close(&service->l2_controller);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->hdmi.fault || service->hdmi.controller.fault ||
      service->hdmi.cec.fault)
    {
      ret = raspi4b_hdmi_recover_close(&service->hdmi);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  ret = raspi4b_hdmi_close(&service->hdmi);
  if (ret < 0)
    {
      return service_fail(service, ret);
    }
  memset(service, 0, sizeof(*service));
  return 0;
}
