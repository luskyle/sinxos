/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_runtime.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_cec_runtime.h"

static bool runtime_valid(
  const struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  return runtime != NULL && runtime->identity == runtime && runtime->ready &&
         runtime->hdmi != NULL && runtime->hdmi->identity == runtime->hdmi &&
         runtime->hdmi->ready && runtime->l2 != NULL &&
         runtime->l2->identity == runtime->l2 && runtime->l2->ready &&
         runtime->hdmi->port == runtime->l2->port &&
         runtime->irq.identity == &runtime->irq && runtime->irq.ready &&
         runtime->protocol.identity == &runtime->protocol &&
         runtime->protocol.ready;
}

static int runtime_fault(struct raspi4b_hdmi_cec_runtime_s *runtime,
                         int error)
{
  runtime->fault = true;
  runtime->last_error = error;
  return error;
}

int raspi4b_hdmi_cec_runtime_initialize(
  struct raspi4b_hdmi_cec_runtime_s *runtime,
  struct raspi4b_hdmi_s *hdmi, struct raspi4b_hdmi_l2_s *l2)
{
  int ret;

  if (runtime == NULL || hdmi == NULL || l2 == NULL ||
      runtime->identity != NULL ||
      hdmi->identity != hdmi || !hdmi->ready || hdmi->port >= RASPI4B_HDMI_COUNT ||
      l2->identity != l2 || !l2->ready || hdmi->port != l2->port)
    {
      return -EINVAL;
    }
  memset(runtime, 0, sizeof(*runtime));
  runtime->hdmi = hdmi;
  runtime->l2 = l2;
  ret = raspi4b_hdmi_cec_irq_initialize(&runtime->irq, hdmi, l2);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_cec_protocol_initialize(&runtime->protocol,
                                                 &runtime->irq);
    }
  if (ret < 0)
    {
      memset(runtime, 0, sizeof(*runtime));
      return ret;
    }
  runtime->identity = runtime;
  runtime->ready = true;
  return 0;
}

int raspi4b_hdmi_cec_runtime_start(
  struct raspi4b_hdmi_cec_runtime_s *runtime, uint8_t logical_address)
{
  int ret;

  if (!runtime_valid(runtime) || logical_address >=
      BCM2711_HDMI_CEC_ADDR_UNREGISTERED)
    {
      return !runtime_valid(runtime) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (runtime->fault || runtime->started || runtime->session_enabled ||
      runtime->l2_started || runtime->l2->fault ||
      runtime->l2->session.active ||
      runtime->l2->controller->controller.fault ||
      runtime->hdmi->clock_initialized || runtime->hdmi->clock_acquired ||
      runtime->hdmi->cec.enabled || runtime->hdmi->cec.snapshot_valid)
    {
      return runtime->fault ? -EUCLEAN : -EBUSY;
    }
  ret = raspi4b_hdmi_cec_enable(runtime->hdmi);
  if (ret < 0)
    {
      return runtime_fault(runtime, ret);
    }
  runtime->session_enabled = true;
  runtime->logical_address = logical_address;
  runtime->logical_address_set = true;
  ret = raspi4b_hdmi_cec_set_logical_address(runtime->hdmi, logical_address);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_start(runtime->l2);
      if (ret == 0)
        {
          runtime->l2_started = true;
        }
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_cec_protocol_start(&runtime->protocol);
    }
  if (ret < 0)
    {
      return runtime_fault(runtime, ret);
    }
  runtime->started = true;
  runtime->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_runtime_transmit(
  struct raspi4b_hdmi_cec_runtime_s *runtime, const uint8_t *message,
  size_t length, unsigned int attempts)
{
  int ret;

  if (!runtime_valid(runtime) || message == NULL || length == 0u ||
      length > BCM2711_HDMI_CEC_MAX_MESSAGE)
    {
      return !runtime_valid(runtime) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (runtime->fault)
    {
      return -EUCLEAN;
    }
  if (!runtime->started || !runtime->session_enabled)
    {
      return -EBUSY;
    }
  if (!runtime->logical_address_set ||
      ((message[0] >> 4u) & 0x0fu) != runtime->logical_address)
    {
      return -EINVAL;
    }
  ret = raspi4b_hdmi_cec_protocol_transmit(&runtime->protocol, message,
                                            length, attempts);
  if (ret < 0 && runtime->protocol.fault)
    {
      return runtime_fault(runtime, ret);
    }
  return ret;
}

int raspi4b_hdmi_cec_runtime_service(
  struct raspi4b_hdmi_cec_runtime_s *runtime, uint32_t *events)
{
  int ret;

  if (!runtime_valid(runtime) || events == NULL)
    {
      return !runtime_valid(runtime) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (runtime->fault)
    {
      return -EUCLEAN;
    }
  if (!runtime->started)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_cec_protocol_service(&runtime->protocol, events);
  if (ret < 0 && runtime->protocol.fault)
    {
      runtime_fault(runtime, ret);
    }
  return ret;
}

int raspi4b_hdmi_cec_runtime_receive(
  struct raspi4b_hdmi_cec_runtime_s *runtime, uint8_t *message,
  size_t *length)
{
  int ret;

  if (!runtime_valid(runtime) || message == NULL || length == NULL)
    {
      return !runtime_valid(runtime) ? -ENODEV : -EINVAL;
    }
  if (runtime->fault)
    {
      return -EUCLEAN;
    }
  if (!runtime->started)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_cec_protocol_receive(&runtime->protocol, message,
                                          length);
  if (ret < 0 && ret != -ENOENT && ret != -ENOSPC &&
      runtime->protocol.fault)
    {
      runtime_fault(runtime, ret);
    }
  return ret;
}

int raspi4b_hdmi_cec_runtime_timeout(
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  int ret;

  if (!runtime_valid(runtime))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!runtime->started)
    {
      return runtime->fault ? -EUCLEAN : -EBUSY;
    }
  ret = raspi4b_hdmi_cec_protocol_timeout(&runtime->protocol);
  if (ret < 0 && runtime->protocol.fault)
    {
      runtime_fault(runtime, ret);
    }
  return ret;
}

int raspi4b_hdmi_cec_runtime_stop(
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  int ret;

  if (!runtime_valid(runtime))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (runtime->fault)
    {
      return -EUCLEAN;
    }
  if (!runtime->started)
    {
      return -EINVAL;
    }
  ret = raspi4b_hdmi_cec_protocol_stop(&runtime->protocol);
  if (ret < 0)
    {
      return ret;
    }
  runtime->started = false;
  ret = raspi4b_hdmi_l2_stop(runtime->l2);
  if (ret < 0)
    {
      return runtime_fault(runtime, ret);
    }
  runtime->l2_started = false;
  ret = raspi4b_hdmi_cec_stop(runtime->hdmi);
  if (ret < 0)
    {
      return runtime_fault(runtime, ret);
    }
  runtime->session_enabled = false;
  runtime->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_runtime_recover_close(
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  int ret;

  if (!runtime_valid(runtime))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!runtime->fault)
    {
      return runtime->started || runtime->session_enabled ||
             runtime->l2_started ? -EBUSY : 0;
    }
  if (runtime->protocol.fault || runtime->irq.fault ||
      runtime->protocol.protocol.fault)
    {
      ret = raspi4b_hdmi_cec_protocol_recover_close(&runtime->protocol);
      if (ret < 0)
        {
          return ret;
        }
    }
  else if (runtime->protocol.started || runtime->started)
    {
      ret = raspi4b_hdmi_cec_protocol_stop(&runtime->protocol);
      if (ret < 0 && ret != -EBUSY)
        {
          return ret;
        }
    }
  runtime->started = false;
  if (runtime->l2_started || runtime->l2->session.active ||
      runtime->l2->fault || runtime->l2->controller->controller.fault)
    {
      if (runtime->l2->fault || runtime->l2->controller->controller.fault)
        {
          ret = raspi4b_hdmi_l2_recover_close(runtime->l2);
        }
      else if (runtime->l2->session.active)
        {
          ret = raspi4b_hdmi_l2_stop(runtime->l2);
        }
      else
        {
          ret = 0;
        }
      if (ret < 0)
        {
          runtime->last_error = ret;
          return ret;
        }
      runtime->l2_started = false;
    }
  if (runtime->hdmi->cec.fault || runtime->hdmi->fault ||
      runtime->hdmi->controller.fault)
    {
      ret = raspi4b_hdmi_recover_close(runtime->hdmi);
    }
  else if (runtime->session_enabled || runtime->hdmi->clock_initialized ||
           runtime->hdmi->clock_acquired)
    {
      ret = raspi4b_hdmi_cec_stop(runtime->hdmi);
    }
  else
    {
      ret = 0;
    }
  if (ret < 0)
    {
      runtime->last_error = ret;
      return ret;
    }
  runtime->session_enabled = false;
  runtime->logical_address = 0u;
  runtime->logical_address_set = false;
  runtime->fault = false;
  runtime->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_runtime_close(
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  int ret;

  if (!runtime_valid(runtime))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (runtime->fault || runtime->started || runtime->session_enabled ||
      runtime->l2_started)
    {
      return runtime->fault ? -EUCLEAN : -EBUSY;
    }
  ret = raspi4b_hdmi_cec_protocol_close(&runtime->protocol);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_hdmi_cec_irq_close(&runtime->irq);
  if (ret < 0)
    {
      return ret;
    }
  memset(runtime, 0, sizeof(*runtime));
  return 0;
}
