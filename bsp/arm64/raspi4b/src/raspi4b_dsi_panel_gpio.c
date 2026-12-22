/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel_gpio.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_dsi_panel_gpio.h"
#include "raspi4b_pinctrl.h"

static bool gpio_valid(const struct raspi4b_dsi_panel_gpio_s *binding)
{
  return binding != NULL && binding->identity == binding && binding->ready;
}

static int gpio_normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool electrical(bool active_high, bool logical)
{
  return active_high ? logical : !logical;
}

static int gpio_fault(struct raspi4b_dsi_panel_gpio_s *binding, int error)
{
  binding->fault = true;
  binding->last_error = error;
  return error;
}

static void configured_original(unsigned int pin,
                                const struct raspi4b_dsi_panel_gpio_latch_s *latch,
                                struct bcm2711_pin_config_s *original)
{
  original->pin = pin;
  original->state.latch_known = latch->known;
  original->state.latch_value = latch->value;
}

static int pin_set(struct raspi4b_dsi_panel_gpio_s *binding,
                   unsigned int pin, bool active_high, bool logical)
{
  int ret;

  if (!gpio_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (!binding->active)
    {
      return -ENODATA;
    }
  ret = gpio_normal(bcm2711_pinctrl_output(
    &binding->pins, pin, electrical(active_high, logical)));
  if (ret < 0)
    {
      binding->last_error = ret;
      binding->fault |= ret == -EUCLEAN || binding->pins.fault;
    }
  return ret;
}

int raspi4b_dsi_panel_gpio_initialize(
  struct raspi4b_dsi_panel_gpio_s *binding,
  const struct raspi4b_dsi_panel_resources_s *resources,
  const struct raspi4b_dsi_panel_gpio_config_s *config)
{
  if (binding == NULL || resources == NULL || config == NULL ||
      !resources->present || !resources->active ||
      resources->dsi_index >= 2u || resources->panel_node <= 0 ||
      resources->gpio_node <= 0 ||
      (!resources->reset.present && !resources->enable.present) ||
      (resources->reset.present &&
       (resources->reset.pin < RASPI4B_PIN_FIRST ||
        resources->reset.pin > RASPI4B_PIN_LAST ||
        !config->reset.known)) ||
      (resources->enable.present &&
       (resources->enable.pin < RASPI4B_PIN_FIRST ||
        resources->enable.pin > RASPI4B_PIN_LAST ||
        !config->enable.known)))
    {
      return -EINVAL;
    }
  if (binding->identity != NULL)
    {
      return -EBUSY;
    }
  memset(binding, 0, sizeof(*binding));
  binding->resources = *resources;
  binding->config = *config;
  binding->identity = binding;
  binding->ready = true;
  return 0;
}

static int gpio_restore_release(struct raspi4b_dsi_panel_gpio_s *binding)
{
  int ret;

  ret = gpio_normal(bcm2711_pinctrl_restore(&binding->pins));
  if (ret < 0)
    {
      return gpio_fault(binding, ret);
    }
  ret = gpio_normal(bcm2711_pinctrl_release(&binding->pins));
  if (ret < 0)
    {
      return gpio_fault(binding, ret);
    }
  binding->active = false;
  binding->controller = NULL;
  binding->fault = false;
  binding->last_error = 0;
  return 0;
}

int raspi4b_dsi_panel_gpio_acquire(
  struct raspi4b_dsi_panel_gpio_s *binding)
{
  struct bcm2711_pin_config_s expected[2];
  struct bcm2711_pin_config_s desired[2];
  unsigned int count = 0u;
  int ret;

  if (!gpio_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (binding->active || binding->pins.active)
    {
      return -EBUSY;
    }

  ret = gpio_normal(raspi4b_pinctrl_enable_writes());
  if (ret == 0)
    {
      ret = gpio_normal(raspi4b_pinctrl_controller(&binding->controller));
    }
  if (ret < 0 || binding->controller == NULL)
    {
      binding->controller = NULL;
      return ret < 0 ? ret : -ENODEV;
    }

  if (binding->resources.reset.present)
    {
      ret = gpio_normal(raspi4b_pinctrl_read(
        binding->resources.reset.pin, &expected[count].state));
      if (ret == 0 &&
          expected[count].state.function != BCM2711_PIN_INPUT &&
          expected[count].state.function != BCM2711_PIN_OUTPUT)
        {
          ret = -EBUSY;
        }
      if (ret == 0)
        {
          configured_original(binding->resources.reset.pin,
                              &binding->config.reset, &expected[count]);
          count++;
        }
    }
  if (ret == 0 && binding->resources.enable.present)
    {
      ret = gpio_normal(raspi4b_pinctrl_read(
        binding->resources.enable.pin, &expected[count].state));
      if (ret == 0 &&
          expected[count].state.function != BCM2711_PIN_INPUT &&
          expected[count].state.function != BCM2711_PIN_OUTPUT)
        {
          ret = -EBUSY;
        }
      if (ret == 0)
        {
          configured_original(binding->resources.enable.pin,
                              &binding->config.enable, &expected[count]);
          count++;
        }
    }
  if (ret < 0)
    {
      binding->controller = NULL;
      return ret;
    }

  ret = gpio_normal(bcm2711_pinctrl_acquire(
    binding->controller, &binding->pins, expected, count));
  if (ret < 0)
    {
      binding->controller = NULL;
      return ret;
    }
  binding->active = true;

  count = 0u;
  if (binding->resources.reset.present)
    {
      desired[count] = (struct bcm2711_pin_config_s)
        {
          binding->resources.reset.pin,
          { BCM2711_PIN_OUTPUT, BCM2711_PIN_PULL_NONE, true,
            electrical(binding->resources.reset.active_high, true) }
        };
      count++;
    }
  if (binding->resources.enable.present)
    {
      desired[count] = (struct bcm2711_pin_config_s)
        {
          binding->resources.enable.pin,
          { BCM2711_PIN_OUTPUT, BCM2711_PIN_PULL_NONE, true,
            electrical(binding->resources.enable.active_high, false) }
        };
      count++;
    }
  ret = gpio_normal(bcm2711_pinctrl_apply(&binding->pins, desired, count));
  if (ret < 0)
    {
      int cleanup = gpio_restore_release(binding);
      return cleanup < 0 ? cleanup : ret;
    }
  binding->fault = false;
  binding->last_error = 0;
  return 0;
}

int raspi4b_dsi_panel_gpio_set_reset(
  struct raspi4b_dsi_panel_gpio_s *binding, bool asserted)
{
  if (!gpio_valid(binding))
    {
      return -ENODEV;
    }
  if (!binding->resources.reset.present)
    {
      return -ENOTSUP;
    }
  return pin_set(binding, binding->resources.reset.pin,
                 binding->resources.reset.active_high, asserted);
}

int raspi4b_dsi_panel_gpio_set_enable(
  struct raspi4b_dsi_panel_gpio_s *binding, bool on)
{
  if (!gpio_valid(binding))
    {
      return -ENODEV;
    }
  if (!binding->resources.enable.present)
    {
      return -ENOTSUP;
    }
  return pin_set(binding, binding->resources.enable.pin,
                 binding->resources.enable.active_high, on);
}

static int sideband_reset(void *context, bool asserted)
{
  return raspi4b_dsi_panel_gpio_set_reset(context, asserted);
}

static int sideband_enable(void *context, bool on)
{
  return raspi4b_dsi_panel_gpio_set_enable(context, on);
}

int raspi4b_dsi_panel_gpio_sideband(
  struct raspi4b_dsi_panel_gpio_s *binding,
  struct raspi4b_dsi_panel_sideband_s *sideband)
{
  if (!gpio_valid(binding) || sideband == NULL)
    {
      return binding == NULL ? -EINVAL : -ENODEV;
    }
  memset(sideband, 0, sizeof(*sideband));
  sideband->context = binding;
  if (binding->resources.reset.present)
    {
      sideband->reset = sideband_reset;
    }
  if (binding->resources.enable.present)
    {
      sideband->supply = sideband_enable;
    }
  return 0;
}

int raspi4b_dsi_panel_gpio_restore(
  struct raspi4b_dsi_panel_gpio_s *binding)
{
  if (!gpio_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (!binding->active)
    {
      return -EINVAL;
    }
  return gpio_restore_release(binding);
}

int raspi4b_dsi_panel_gpio_close(struct raspi4b_dsi_panel_gpio_s *binding)
{
  int ret;

  if (!gpio_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (binding->active)
    {
      ret = gpio_restore_release(binding);
      if (ret < 0)
        {
          return ret;
        }
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_gpio_recover_close(
  struct raspi4b_dsi_panel_gpio_s *binding)
{
  int ret;

  if (!gpio_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->active)
    {
      ret = gpio_restore_release(binding);
      if (ret < 0)
        {
          return ret;
        }
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}
