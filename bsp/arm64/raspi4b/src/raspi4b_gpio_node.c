/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_node.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_gpio.h"
#include "raspi4b_gpio_node.h"

#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
#  include "raspi4b_gpio_irq.h"
#endif

static bool valid(const struct raspi4b_gpio_node_s *node)
{
  return node != NULL && node->identity == node;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool base_type(enum gpio_pintype_e type)
{
  return type == GPIO_INPUT_PIN || type == GPIO_INPUT_PIN_PULLUP ||
         type == GPIO_INPUT_PIN_PULLDOWN || type == GPIO_OUTPUT_PIN;
}

static bool edge_interrupt_type(enum gpio_pintype_e type)
{
  return type == GPIO_INTERRUPT_RISING_PIN ||
         type == GPIO_INTERRUPT_FALLING_PIN ||
         type == GPIO_INTERRUPT_BOTH_PIN;
}

static bool supported_type(const struct raspi4b_gpio_node_s *node,
                           enum gpio_pintype_e type)
{
  if (base_type(type))
    {
      return true;
    }
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  return node->irq != NULL && edge_interrupt_type(type);
#else
  (void)node;
  return false;
#endif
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
  if (!supported_type(node, type))
    {
      return -ENOTSUP;
    }
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  if (node->interrupt != NULL || node->interrupt_attached)
    {
      return -EBUSY;
    }
#endif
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

#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
static enum bcm2711_gpio_irq_trigger_e irq_trigger(
  enum gpio_pintype_e type)
{
  if (type == GPIO_INTERRUPT_RISING_PIN)
    {
      return BCM2711_GPIO_IRQ_RISING;
    }
  if (type == GPIO_INTERRUPT_FALLING_PIN)
    {
      return BCM2711_GPIO_IRQ_FALLING;
    }
  if (type == GPIO_INTERRUPT_BOTH_PIN)
    {
      return BCM2711_GPIO_IRQ_BOTH;
    }
  return BCM2711_GPIO_IRQ_NONE;
}

static void gpio_irq_callback(void *argument, unsigned int pin, bool high)
{
  (void)high;
  struct raspi4b_gpio_node_s *node = argument;
  if (node == NULL || node->identity != node || node->interrupt == NULL ||
      pin != node->pin)
    {
      return;
    }
  int ret = normal(node->interrupt(&node->gpio, (uint8_t)pin));
  if (ret < 0)
    {
      node->last_error = ret;
      node->fault = true;
    }
}

static int gpio_attach(struct gpio_dev_s *device, pin_interrupt_t callback)
{
  struct raspi4b_gpio_node_s *node = (struct raspi4b_gpio_node_s *)device;
  if (!valid(node) || !node->ready || !node->acquired)
    {
      return -ENODEV;
    }
  if (!edge_interrupt_type((enum gpio_pintype_e)node->gpio.gp_pintype))
    {
      return -EINVAL;
    }
  if (node->irq == NULL)
    {
      return -ENOTSUP;
    }
  if (callback == NULL)
    {
      if (node->interrupt_attached)
        {
          int ret = normal(raspi4b_gpio_irq_detach(node->irq, node->pin));
          if (ret < 0)
            {
              node->last_error = ret;
              node->fault |= ret == -EUCLEAN;
              return ret;
            }
          node->interrupt_attached = false;
        }
      node->interrupt = NULL;
      return 0;
    }
  if (node->interrupt_attached ||
      (node->interrupt != NULL && node->interrupt != callback))
    {
      return -EBUSY;
    }
  node->interrupt = callback;
  return 0;
}

static int gpio_enable(struct gpio_dev_s *device, bool enable)
{
  struct raspi4b_gpio_node_s *node = (struct raspi4b_gpio_node_s *)device;
  if (!valid(node) || !node->ready || !node->acquired)
    {
      return -ENODEV;
    }
  if (!edge_interrupt_type((enum gpio_pintype_e)node->gpio.gp_pintype))
    {
      return -EINVAL;
    }
  if (node->irq == NULL)
    {
      return -ENOTSUP;
    }
  if (!enable)
    {
      if (!node->interrupt_attached)
        {
          return 0;
        }
      int ret = normal(raspi4b_gpio_irq_detach(node->irq, node->pin));
      if (ret < 0)
        {
          node->last_error = ret;
          node->fault |= ret == -EUCLEAN;
          return ret;
        }
      node->interrupt_attached = false;
      return 0;
    }
  if (node->interrupt_attached)
    {
      return 0;
    }
  if (node->interrupt == NULL)
    {
      return -EINVAL;
    }
  int ret = normal(bcm2711_pinctrl_check(&node->pins));
  if (ret == 0)
    {
      enum bcm2711_gpio_irq_trigger_e trigger =
        irq_trigger((enum gpio_pintype_e)node->gpio.gp_pintype);
      ret = normal(raspi4b_gpio_irq_attach(node->irq, node->pin, trigger,
                                           gpio_irq_callback, node));
    }
  if (ret == 0)
    {
      node->interrupt_attached = true;
    }
  else
    {
      node->last_error = ret;
      node->fault |= ret == -EUCLEAN;
    }
  return ret;
}
#endif

static const struct gpio_operations_s g_gpio_ops =
{
  .go_read = gpio_read,
  .go_write = gpio_write,
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  .go_attach = gpio_attach,
  .go_enable = gpio_enable,
#endif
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

static int initialize_common(
  struct raspi4b_gpio_node_s *node, unsigned int pin,
  struct raspi4b_gpio_irq_s *irq,
  enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value)
{
  if (node == NULL || pin < RASPI4B_PIN_FIRST || pin > RASPI4B_PIN_LAST ||
      (!base_type(type) &&
       !(irq != NULL && edge_interrupt_type(type))) ||
      (type == GPIO_OUTPUT_PIN && !original_latch_known))
    {
      return -EINVAL;
    }
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  if (irq != NULL &&
      (irq->identity != irq || !irq->ready))
    {
      return -EINVAL;
    }
  if (irq != NULL && (irq->fault || irq->core.fault))
    {
      return -EUCLEAN;
    }
#else
  if (irq != NULL)
    {
      return -ENOTSUP;
    }
#endif
  if (node->identity != NULL)
    {
      return -EBUSY;
    }
  memset(node, 0, sizeof(*node));
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  node->irq = irq;
#endif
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
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  if (node->irq != NULL &&
      (node->controller->gpio == NULL ||
       node->irq->gpio != node->controller->gpio))
    {
      memset(node, 0, sizeof(*node));
      return -EINVAL;
    }
#endif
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

int raspi4b_gpio_node_initialize(
  struct raspi4b_gpio_node_s *node, unsigned int pin,
  enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value)
{
  return initialize_common(node, pin, NULL, type, output_value,
                           original_latch_known, original_latch_value);
}

int raspi4b_gpio_node_initialize_irq(
  struct raspi4b_gpio_node_s *node, struct raspi4b_gpio_irq_s *irq,
  unsigned int pin, enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value)
{
  if (irq == NULL)
    {
      return -EINVAL;
    }
  return initialize_common(node, pin, irq, type, output_value,
                           original_latch_known, original_latch_value);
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
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  if (node->interrupt_attached)
    {
      int ret = normal(raspi4b_gpio_irq_detach(node->irq, node->pin));
      if (ret < 0)
        {
          node->fault = true;
          node->last_error = ret;
          return ret;
        }
      node->interrupt_attached = false;
      node->interrupt = NULL;
    }
#endif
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
