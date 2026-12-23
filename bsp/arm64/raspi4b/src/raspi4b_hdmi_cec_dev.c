/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_cec_dev.h"

static bool owner_valid(const struct raspi4b_hdmi_cec_dev_s *owner)
{
  return owner != NULL && owner->identity == owner && owner->ready &&
         owner->runtime != NULL && owner->runtime->identity == owner->runtime &&
         owner->runtime->ready && owner->device.identity == &owner->device &&
         owner->device.registered;
}

static int dev_start(void *context, uint8_t logical_address)
{
  struct raspi4b_hdmi_cec_dev_s *owner = context;
  int ret;

  ret = raspi4b_hdmi_cec_runtime_start(owner->runtime, logical_address);
  if (ret < 0 && owner->runtime->fault)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

static int dev_set_address(void *context, uint8_t logical_address)
{
  struct raspi4b_hdmi_cec_dev_s *owner = context;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (logical_address >= BCM2711_HDMI_CEC_ADDR_UNREGISTERED)
    {
      return -EINVAL;
    }
  if (!owner->runtime->started || owner->runtime->fault)
    {
      return owner->runtime->fault ? -EUCLEAN : -EBUSY;
    }
  if (owner->runtime->protocol.protocol.active ||
      owner->runtime->protocol.protocol.starting ||
      owner->runtime->protocol.protocol.count != 0u)
    {
      return -EBUSY;
    }
  {
    int ret = raspi4b_hdmi_cec_set_logical_address(owner->runtime->hdmi,
                                                    logical_address);
    if (ret == 0)
      {
        owner->runtime->logical_address = logical_address;
        owner->runtime->logical_address_set = true;
      }
    else
      {
        if (owner->runtime->hdmi->cec.fault)
          {
            owner->runtime->fault = true;
            owner->fault = true;
          }
        owner->last_error = ret;
      }
    return ret;
  }
}

static int dev_transmit(void *context, const uint8_t *message, size_t length,
                        unsigned int attempts)
{
  struct raspi4b_hdmi_cec_dev_s *owner = context;
  int ret;

  ret = raspi4b_hdmi_cec_runtime_transmit(owner->runtime, message, length,
                                          attempts);
  if (ret < 0 && owner->runtime->fault)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

static int dev_receive(void *context, uint8_t *message, size_t *length)
{
  struct raspi4b_hdmi_cec_dev_s *owner = context;
  int ret;

  ret = raspi4b_hdmi_cec_runtime_receive(owner->runtime, message, length);
  if (ret < 0 && owner->runtime->fault)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

static int dev_stop(void *context)
{
  struct raspi4b_hdmi_cec_dev_s *owner = context;
  int ret;

  ret = raspi4b_hdmi_cec_runtime_stop(owner->runtime);
  if (ret < 0 && owner->runtime->fault)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

static int dev_recover(void *context)
{
  struct raspi4b_hdmi_cec_dev_s *owner = context;
  int ret;

  ret = raspi4b_hdmi_cec_runtime_recover_close(owner->runtime);
  if (ret < 0)
    {
      owner->last_error = ret;
      return ret;
    }
  owner->fault = false;
  owner->device.fault = owner->device.ops.faulted(owner->device.ops.context);
  owner->last_error = 0;
  return 0;
}

static bool dev_faulted(void *context)
{
  struct raspi4b_hdmi_cec_dev_s *owner = context;

  return owner == NULL || owner->fault || owner->runtime == NULL ||
         owner->runtime->fault || owner->runtime->hdmi->cec.fault ||
         owner->runtime->hdmi->controller.fault;
}

int raspi4b_hdmi_cec_dev_initialize(
  struct raspi4b_hdmi_cec_dev_s *owner,
  struct raspi4b_hdmi_cec_runtime_s *runtime)
{
  struct bcm2711_hdmi_cec_dev_ops_s ops =
  {
    dev_start, dev_set_address, dev_transmit, dev_receive,
    dev_stop, dev_recover, dev_faulted, owner
  };
  int ret;

  if (owner == NULL || runtime == NULL || owner->identity != NULL ||
      runtime->identity != runtime || !runtime->ready)
    {
      return -EINVAL;
    }
  memset(owner, 0, sizeof(*owner));
  owner->runtime = runtime;
  ret = bcm2711_hdmi_cec_dev_register(&owner->device, "/dev/cec0", &ops);
  if (ret < 0)
    {
      memset(owner, 0, sizeof(*owner));
      return ret;
    }
  owner->identity = owner;
  owner->registered = true;
  owner->ready = true;
  return 0;
}

int raspi4b_hdmi_cec_dev_close(struct raspi4b_hdmi_cec_dev_s *owner)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  ret = bcm2711_hdmi_cec_dev_unregister(&owner->device);
  if (ret < 0)
    {
      return ret;
    }
  owner->registered = false;
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_hdmi_cec_dev_recover_close(
  struct raspi4b_hdmi_cec_dev_s *owner)
{
  int ret;

  if (owner == NULL || owner->identity != owner || !owner->ready ||
      owner->runtime == NULL || owner->runtime->identity != owner->runtime)
    {
      return -ENODEV;
    }
  if (owner->device.registered)
    {
      ret = bcm2711_hdmi_cec_dev_unregister(&owner->device);
      if (ret < 0)
        {
          owner->last_error = ret;
          return ret;
        }
      owner->registered = false;
    }
  ret = raspi4b_hdmi_cec_runtime_recover_close(owner->runtime);
  if (ret < 0)
    {
      owner->last_error = ret;
      return ret;
    }
  owner->fault = false;
  owner->last_error = 0;
  return 0;
}
