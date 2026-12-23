/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_dvp.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_dvp.h"

static bool controller_valid(
  const struct raspi4b_hdmi_dvp_controller_s *controller)
{
  return controller != NULL && controller->identity == controller &&
         controller->ready &&
         controller->controller.identity == &controller->controller;
}

static bool session_valid(const struct raspi4b_hdmi_dvp_s *dvp)
{
  return dvp != NULL && dvp->identity == dvp && dvp->ready &&
         controller_valid(dvp->controller) &&
         dvp->port < BCM2711_DVP_PORT_COUNT;
}

static int dp_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_hdmi_dvp_controller_s *controller = context;

  (void)controller;
  if (offset != BCM2711_DVP_MISC_CONFIG || value == NULL)
    {
      return -EINVAL;
    }
  *value = getreg32(RASPI4B_HDMI_DVP_BASE + offset);
  if (*value == UINT32_MAX)
    {
      return -EIO;
    }
  return 0;
}

static int dp_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_hdmi_dvp_controller_s *controller = context;

  (void)controller;
  if (offset != BCM2711_DVP_MISC_CONFIG)
    {
      return -EINVAL;
    }
  putreg32(value, RASPI4B_HDMI_DVP_BASE + offset);
  return 0;
}

static void dp_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static const struct bcm2711_dvp_ops_s g_dvp_ops =
{
  .read = dp_read,
  .write = dp_write,
  .barrier = dp_barrier,
  .context = NULL
};

static int resume(struct raspi4b_hdmi_dvp_s *dvp)
{
  int ret;

  if (dvp->lease.active)
    {
      ret = bcm2711_dvp_recover_release(&dvp->lease);
      if (ret < 0)
        {
          dvp->fault = true;
          dvp->last_error = ret;
          return ret;
        }
    }
  return 0;
}

int raspi4b_hdmi_dvp_controller_initialize(
  struct raspi4b_hdmi_dvp_controller_s *controller)
{
  struct bcm2711_dvp_ops_s ops = g_dvp_ops;
  int ret;

  if (controller == NULL || controller->identity != NULL)
    {
      return -EINVAL;
    }
  memset(controller, 0, sizeof(*controller));
  ops.context = controller;
  ret = bcm2711_dvp_initialize(&controller->controller, &ops);
  if (ret < 0)
    {
      memset(controller, 0, sizeof(*controller));
      return ret;
    }
  controller->identity = controller;
  controller->ready = true;
  return 0;
}

int raspi4b_hdmi_dvp_initialize(
  struct raspi4b_hdmi_dvp_s *dvp,
  struct raspi4b_hdmi_dvp_controller_s *controller,
  unsigned int port)
{
  if (dvp == NULL || !controller_valid(controller) ||
      port >= BCM2711_DVP_PORT_COUNT || dvp->identity != NULL)
    {
      return -EINVAL;
    }
  memset(dvp, 0, sizeof(*dvp));
  dvp->controller = controller;
  dvp->port = port;
  dvp->identity = dvp;
  dvp->ready = true;
  return 0;
}

int raspi4b_hdmi_dvp_start(struct raspi4b_hdmi_dvp_s *dvp)
{
  int ret;

  if (!session_valid(dvp))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (dvp->fault)
    {
      return -EUCLEAN;
    }
  if (dvp->lease.active)
    {
      return -EBUSY;
    }
  ret = bcm2711_dvp_acquire(&dvp->controller->controller, &dvp->lease,
                            dvp->port);
  if (ret < 0)
    {
      dvp->fault = dvp->lease.active;
      dvp->last_error = ret;
      return ret;
    }
  ret = bcm2711_dvp_enable(&dvp->lease);
  if (ret < 0)
    {
      dvp->fault = true;
      dvp->last_error = ret;
      return ret;
    }
  dvp->last_error = 0;
  return 0;
}

int raspi4b_hdmi_dvp_stop(struct raspi4b_hdmi_dvp_s *dvp)
{
  int ret;

  if (!session_valid(dvp))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (dvp->fault)
    {
      return -EUCLEAN;
    }
  if (!dvp->lease.active)
    {
      return -EINVAL;
    }
  ret = bcm2711_dvp_restore(&dvp->lease);
  if (ret == 0)
    {
      ret = bcm2711_dvp_release(&dvp->lease);
    }
  if (ret < 0)
    {
      dvp->fault = true;
      dvp->last_error = ret;
      return ret;
    }
  dvp->last_error = 0;
  return 0;
}

int raspi4b_hdmi_dvp_recover_close(struct raspi4b_hdmi_dvp_s *dvp)
{
  int ret;

  if (!session_valid(dvp))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!dvp->fault)
    {
      return dvp->lease.active ? -EBUSY : 0;
    }
  ret = resume(dvp);
  if (ret < 0)
    {
      return ret;
    }
  dvp->fault = false;
  dvp->last_error = 0;
  return 0;
}

int raspi4b_hdmi_dvp_close(struct raspi4b_hdmi_dvp_s *dvp)
{
  if (!session_valid(dvp))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (dvp->fault || dvp->lease.active)
    {
      return dvp->fault ? -EUCLEAN : -EBUSY;
    }
  memset(dvp, 0, sizeof(*dvp));
  return 0;
}

int raspi4b_hdmi_dvp_controller_close(
  struct raspi4b_hdmi_dvp_controller_s *controller)
{
  int ret;

  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = bcm2711_dvp_uninitialize(&controller->controller);
  if (ret < 0)
    {
      return ret;
    }
  memset(controller, 0, sizeof(*controller));
  return 0;
}

int raspi4b_hdmi_dvp_reset(struct raspi4b_hdmi_dvp_s *dvp)
{
  if (!session_valid(dvp))
    {
      return -ENODEV;
    }
  return bcm2711_dvp_reset_unavailable(&dvp->controller->controller,
                                       dvp->port);
}
