/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_node.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_gpio.h"
#include "raspi4b_gpio_node.h"

static bool valid(const struct raspi4b_gpio_node_s *node)
{
  return node != NULL && node->identity == node;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool supported_type(enum gpio_pintype_e type)
{
  return type == GPIO_INPUT_PIN || type == GPIO_INPUT_PIN_PULLUP ||
         type == GPIO_INPUT_PIN_PULLDOWN || type == GPIO_OUTPUT_PIN;
}

static struct bcm2711_pin_config_s desired_config(
  const struct raspi4b_gpio_node_s *node, enum gpio_pintype_e type)
{
  struct bcm2711_pin_config_s desired =
    {
      .pin = node->pin,
      .state =
        {
          .function = type == GPIO_OUTPUT_PIN ?
                      BCM2711_PIN_OUTPUT : BCM2711_PIN_INPUT,
          .pull = type == GPIO_INPUT_PIN_PULLUP ? BCM2711_PIN_PULL_UP :
                  type == GPIO_INPUT_PIN_PULLDOWN ?
                    BCM2711_PIN_PULL_DOWN : BCM2711_PIN_PULL_NONE,
          .latch_known = type == GPIO_OUTPUT_PIN,
          .latch_value = node->output_value
        }
    };
  return desired;
}

static int gpio_read(struct gpio_dev_s *device, bool *value)
{
  struct raspi4b_gpio_node_s *node = (struct raspi4b_gpio_node_s *)device;
  if (!valid(node) || !node->ready || !node->acquired)
    {
      return -ENODEV;
    }
  int ret = normal(bcm2711_pinctrl_check(&node->pins));
  if (ret == 0)
    {
      ret = normal(raspi4b_gpio_read_line(node->pin, value));
    }
  if (ret < 0 && ret == -EUCLEAN)
    {
      node->fault = true;
      node->last_error = ret;
    }
  return ret;
}

static int gpio_write(struct gpio_dev_s *device, bool value)
{
  struct raspi4b_gpio_node_s *node = (struct raspi4b_gpio_node_s *)device;
  if (!valid(node) || !node->ready || !node->acquired)
    {
      return -ENODEV;
    }
  if ((enum gpio_pintype_e)node->gpio.gp_pintype != GPIO_OUTPUT_PIN)
    {
      return -EPERM;
    }
  int ret = normal(bcm2711_pinctrl_output(&node->pins, node->pin, value));
  if (ret == 0)
    {
      node->output_value = value;
    }
  else
    {
      node->last_error = ret;
      node->fault |= ret == -EUCLEAN;
    }
  return ret;
}

static int gpio_setpintype(struct gpio_dev_s *device,
                           enum gpio_pintype_e type)
{
  struct raspi4b_gpio_node_s *node = (struct raspi4b_gpio_node_s *)device;
  if (!valid(node) || !node->ready || !node->acquired)
    {
      return -ENODEV;
    }
  if (!supported_type(type))
    {
      return -ENOTSUP;
    }
  struct bcm2711_pin_config_s desired = desired_config(node, type);
  int ret = normal(bcm2711_pinctrl_apply(&node->pins, &desired, 1));
  if (ret == 0)
    {
      node->gpio.gp_pintype = (uint8_t)type;
    }
  else
    {
      node->last_error = ret;
      node->fault |= ret == -EUCLEAN;
    }
  return ret;
}

static const struct gpio_operations_s g_gpio_ops =
{
  .go_read = gpio_read,
  .go_write = gpio_write,
  .go_setpintype = gpio_setpintype
};

static int release_pins(struct raspi4b_gpio_node_s *node)
{
  int ret = normal(bcm2711_pinctrl_restore(&node->pins));
  if (ret < 0)
    {
      return ret;
    }
  return normal(bcm2711_pinctrl_release(&node->pins));
}

int raspi4b_gpio_node_initialize(
  struct raspi4b_gpio_node_s *node, unsigned int pin,
  enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value)
{
  if (node == NULL || pin < RASPI4B_PIN_FIRST || pin > RASPI4B_PIN_LAST ||
      !supported_type(type) ||
      (type == GPIO_OUTPUT_PIN && !original_latch_known))
    {
      return -EINVAL;
    }
  if (node->identity != NULL)
    {
      return -EBUSY;
    }
  memset(node, 0, sizeof(*node));
  int ret = normal(raspi4b_pinctrl_enable_writes());
  if (ret == 0)
    {
      ret = normal(raspi4b_pinctrl_controller(&node->controller));
    }
  if (ret < 0 || node->controller == NULL)
    {
      memset(node, 0, sizeof(*node));
      return ret < 0 ? ret : -ENODEV;
    }
  struct bcm2711_pin_state_s state;
  ret = normal(raspi4b_pinctrl_read(pin, &state));
  if (ret < 0 ||
      (state.function != BCM2711_PIN_INPUT &&
       state.function != BCM2711_PIN_OUTPUT) ||
      (state.function == BCM2711_PIN_OUTPUT && !original_latch_known))
    {
      memset(node, 0, sizeof(*node));
      return ret < 0 ? ret : -EINVAL;
    }
  if (original_latch_known)
    {
      state.latch_known = true;
      state.latch_value = original_latch_value;
    }
  struct bcm2711_pin_config_s original = { pin, state };

  node->identity = node;
  node->pin = pin;
  node->output_value = output_value;
  node->gpio.gp_pintype = (uint8_t)type;
  node->gpio.gp_ops = &g_gpio_ops;
  ret = normal(bcm2711_pinctrl_acquire(node->controller, &node->pins,
                                       &original, 1));
  if (ret < 0)
    {
      memset(node, 0, sizeof(*node));
      return ret;
    }
  node->acquired = true;
  struct bcm2711_pin_config_s desired = desired_config(node, type);
  ret = normal(bcm2711_pinctrl_apply(&node->pins, &desired, 1));
  if (ret < 0)
    {
      int cleanup = release_pins(node);
      if (cleanup < 0)
        {
          node->ready = true;
          node->fault = true;
          node->last_error = cleanup;
          return -EUCLEAN;
        }
      memset(node, 0, sizeof(*node));
      return ret;
    }

  ret = normal(gpio_pin_register(&node->gpio, (int)pin));
  if (ret < 0)
    {
      int cleanup = release_pins(node);
      if (cleanup < 0)
        {
          node->ready = true;
          node->fault = true;
          node->last_error = cleanup;
          return -EUCLEAN;
        }
      memset(node, 0, sizeof(*node));
      return ret;
    }
  node->registered = true;
  node->ready = true;
  return 0;
}

static int close_node(struct raspi4b_gpio_node_s *node, bool recover)
{
  (void)recover;
  if (!valid(node) || !node->ready)
    {
      return -ENODEV;
    }
  if (node->registered)
    {
      int ret = normal(gpio_pin_unregister(&node->gpio, (int)node->pin));
      if (ret != 0 && ret != -ENOENT)
        {
          return ret;
        }
      node->registered = false;
    }
  if (node->acquired)
    {
      int ret = release_pins(node);
      if (ret < 0)
        {
          node->fault = true;
          node->last_error = ret;
          return ret;
        }
      node->acquired = false;
    }
  memset(node, 0, sizeof(*node));
  return 0;
}

int raspi4b_gpio_node_close(struct raspi4b_gpio_node_s *node)
{
  return close_node(node, false);
}

int raspi4b_gpio_node_recover_close(struct raspi4b_gpio_node_s *node)
{
  return close_node(node, true);
}

int raspi4b_gpio_node_status(
  const struct raspi4b_gpio_node_s *node,
  struct raspi4b_gpio_node_status_s *status)
{
  if (node == NULL || status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(node))
    {
      return -ENODEV;
    }
  *status = (struct raspi4b_gpio_node_status_s)
    {
      node->pin, (enum gpio_pintype_e)node->gpio.gp_pintype,
      node->last_error, node->ready, node->registered, node->acquired,
      node->output_value, node->fault || node->pins.fault
    };
  return 0;
}
