/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"

#include "raspi4b_dsi_display.h"

enum event_e
{
  EV_DSI_INIT,
  EV_IRQ_INIT,
  EV_GPIO_INIT,
  EV_BACKLIGHT_INIT,
  EV_PANEL_BIND,
  EV_GPIO_ACQUIRE,
  EV_BACKLIGHT_ACQUIRE,
  EV_PANEL_START,
  EV_PANEL_STOP,
  EV_BACKLIGHT_RELEASE,
  EV_GPIO_RESTORE,
  EV_PANEL_RECOVER,
  EV_BACKLIGHT_RECOVER,
  EV_GPIO_RECOVER,
  EV_PANEL_CLOSE,
  EV_BACKLIGHT_CLOSE,
  EV_GPIO_CLOSE,
  EV_IRQ_CLOSE,
  EV_DSI_CLOSE
};

static unsigned int g_events[64];
static unsigned int g_event_count;
static bool g_irq_context;
static int g_parse_error;
static struct raspi4b_dsi_panel_resources_s g_resources;
static bool g_fail_dsi_init;
static bool g_fail_irq_init;
static bool g_fail_gpio_init;
static bool g_fail_backlight_init;
static bool g_fail_panel_bind;
static bool g_fail_gpio_acquire;
static bool g_fail_backlight_acquire;
static bool g_fail_panel_start;
static bool g_fail_panel_stop;
static bool g_fail_backlight_release;
static bool g_fail_gpio_restore;
static bool g_fail_panel_recover;
static bool g_fail_backlight_recover;
static bool g_fail_gpio_recover;

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = (unsigned int)value;
}

static void expect(unsigned int index, enum event_e value)
{
  assert(index < g_event_count && g_events[index] == (unsigned int)value);
}

bool up_interrupt_context(void)
{
  return g_irq_context;
}

const char *fdt_get(void)
{
  return (const char *)1;
}

uint32_t fdt_get_size(void)
{
  return 0u;
}

int raspi4b_dsi_panel_resources_parse(
  const void *fdt, unsigned int fdt_size, const char *compatible,
  struct raspi4b_dsi_panel_resources_s *resources)
{
  (void)fdt;
  (void)fdt_size;
  assert(compatible != NULL);
  if (g_parse_error < 0)
    {
      return g_parse_error;
    }
  *resources = g_resources;
  return 0;
}

int raspi4b_dsi_initialize(struct raspi4b_dsi_s *session,
                           unsigned int dsi_index,
                           enum bcm2711_dsi_format_e format)
{
  event(EV_DSI_INIT);
  assert(dsi_index == g_resources.dsi_index);
  (void)format;
  if (g_fail_dsi_init)
    {
      return -EIO;
    }
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_dsi_irq_initialize(struct raspi4b_dsi_irq_s *binding,
                               struct raspi4b_dsi_s *session)
{
  event(EV_IRQ_INIT);
  assert(session->identity == session);
  if (g_fail_irq_init)
    {
      return -EIO;
    }
  binding->irq.identity = &binding->irq;
  binding->irq.ready = true;
  return 0;
}

int raspi4b_dsi_panel_gpio_initialize(
  struct raspi4b_dsi_panel_gpio_s *binding,
  const struct raspi4b_dsi_panel_resources_s *resources,
  const struct raspi4b_dsi_panel_gpio_config_s *config)
{
  (void)config;
  event(EV_GPIO_INIT);
  assert(resources->active);
  if (g_fail_gpio_init)
    {
      return -EIO;
    }
  binding->identity = binding;
  binding->ready = true;
  return 0;
}

int raspi4b_dsi_panel_backlight_initialize(
  struct raspi4b_dsi_panel_backlight_s *binding,
  const struct raspi4b_dsi_panel_resources_s *resources,
  uint32_t max_clock_hz)
{
  event(EV_BACKLIGHT_INIT);
  assert(resources->backlight_node > 0 && max_clock_hz == 100000000u);
  if (g_fail_backlight_init)
    {
      return -EIO;
    }
  binding->identity = binding;
  binding->ready = true;
  return 0;
}

int raspi4b_dsi_panel_backlight_acquire(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  event(EV_BACKLIGHT_ACQUIRE);
  assert(binding->identity == binding);
  return g_fail_backlight_acquire ? -EIO : 0;
}

int raspi4b_dsi_panel_backlight_release(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  event(EV_BACKLIGHT_RELEASE);
  assert(binding->identity == binding);
  return g_fail_backlight_release ? -EIO : 0;
}

int raspi4b_dsi_panel_backlight_set(
  struct raspi4b_dsi_panel_backlight_s *binding, bool on)
{
  (void)binding;
  (void)on;
  return 0;
}

int raspi4b_dsi_panel_backlight_close(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  event(EV_BACKLIGHT_CLOSE);
  assert(binding->identity == binding);
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_backlight_recover_close(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  event(EV_BACKLIGHT_RECOVER);
  assert(binding->identity == binding);
  if (g_fail_backlight_recover)
    {
      return -EIO;
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_bind(
  struct raspi4b_dsi_panel_s *binding, struct raspi4b_dsi_s *dsi,
  struct raspi4b_dsi_irq_s *irq,
  const struct bcm2711_dsi_panel_config_s *config,
  const struct raspi4b_dsi_panel_sideband_s *sideband)
{
  event(EV_PANEL_BIND);
  assert(dsi->identity == dsi && irq->irq.identity == &irq->irq &&
         config != NULL && sideband != NULL);
  if (g_fail_panel_bind)
    {
      return -EIO;
    }
  binding->identity = binding;
  binding->ready = true;
  return 0;
}

int raspi4b_dsi_panel_start(
  struct raspi4b_dsi_panel_s *binding,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq)
{
  event(EV_PANEL_START);
  assert(binding->identity == binding && limits != NULL);
  (void)enable_irq;
  return g_fail_panel_start ? -EIO : 0;
}

int raspi4b_dsi_panel_stop(struct raspi4b_dsi_panel_s *binding)
{
  event(EV_PANEL_STOP);
  assert(binding->identity == binding);
  return g_fail_panel_stop ? -EIO : 0;
}

int raspi4b_dsi_panel_close(struct raspi4b_dsi_panel_s *binding)
{
  event(EV_PANEL_CLOSE);
  assert(binding->identity == binding);
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_recover_close(
  struct raspi4b_dsi_panel_s *binding)
{
  event(EV_PANEL_RECOVER);
  assert(binding->identity == binding);
  if (g_fail_panel_recover)
    {
      return -EIO;
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_gpio_acquire(
  struct raspi4b_dsi_panel_gpio_s *binding)
{
  event(EV_GPIO_ACQUIRE);
  assert(binding->identity == binding);
  return g_fail_gpio_acquire ? -EIO : 0;
}

int raspi4b_dsi_panel_gpio_set_reset(
  struct raspi4b_dsi_panel_gpio_s *binding, bool asserted)
{
  (void)binding;
  (void)asserted;
  return 0;
}

int raspi4b_dsi_panel_gpio_set_enable(
  struct raspi4b_dsi_panel_gpio_s *binding, bool on)
{
  (void)binding;
  (void)on;
  return 0;
}

int raspi4b_dsi_panel_gpio_restore(
  struct raspi4b_dsi_panel_gpio_s *binding)
{
  event(EV_GPIO_RESTORE);
  assert(binding->identity == binding);
  return g_fail_gpio_restore ? -EIO : 0;
}

int raspi4b_dsi_panel_gpio_close(struct raspi4b_dsi_panel_gpio_s *binding)
{
  event(EV_GPIO_CLOSE);
  assert(binding->identity == binding);
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_gpio_recover_close(
  struct raspi4b_dsi_panel_gpio_s *binding)
{
  event(EV_GPIO_RECOVER);
  assert(binding->identity == binding);
  if (g_fail_gpio_recover)
    {
      return -EIO;
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_irq_close(struct raspi4b_dsi_irq_s *binding)
{
  event(EV_IRQ_CLOSE);
  assert(binding->irq.identity == &binding->irq);
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_close(struct raspi4b_dsi_s *session)
{
  event(EV_DSI_CLOSE);
  assert(session->identity == session);
  memset(session, 0, sizeof(*session));
  return 0;
}

static void model_reset(void)
{
  memset(g_events, 0, sizeof(g_events));
  g_event_count = 0u;
  g_irq_context = false;
  g_parse_error = 0;
  memset(&g_resources, 0, sizeof(g_resources));
  g_resources.present = true;
  g_resources.active = true;
  g_resources.dsi_index = 0u;
  g_resources.panel_node = 1;
  g_resources.dsi_node = 2;
  g_fail_dsi_init = false;
  g_fail_irq_init = false;
  g_fail_gpio_init = false;
  g_fail_backlight_init = false;
  g_fail_panel_bind = false;
  g_fail_gpio_acquire = false;
  g_fail_backlight_acquire = false;
  g_fail_panel_start = false;
  g_fail_panel_stop = false;
  g_fail_backlight_release = false;
  g_fail_gpio_restore = false;
  g_fail_panel_recover = false;
  g_fail_backlight_recover = false;
  g_fail_gpio_recover = false;
}

static void test_initialization(void)
{
  struct raspi4b_dsi_display_s display = { 0 };
  struct bcm2711_dsi_panel_config_s panel = { 0 };
  struct raspi4b_dsi_panel_gpio_config_s gpio = { 0 };

  model_reset();
  assert(raspi4b_dsi_display_initialize(NULL, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -EINVAL);
  assert(raspi4b_dsi_display_initialize(&display, NULL,
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -EINVAL);
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, NULL, &gpio, 0u) == -EINVAL);
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, NULL, 0u) == -EINVAL);
  g_resources.active = false;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -ENODEV);
  assert(display.identity == NULL);

  model_reset();
  g_fail_dsi_init = true;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -EIO);
  assert(display.identity == NULL);
  model_reset();
  g_fail_irq_init = true;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -EIO);
  model_reset();
  g_fail_gpio_init = true;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -EIO);
  model_reset();
  g_fail_panel_bind = true;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -EIO);

  model_reset();
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == 0);
  assert(display.identity == &display && display.ready &&
         g_event_count == 4u);
  expect(0u, EV_DSI_INIT);
  expect(1u, EV_IRQ_INIT);
  expect(2u, EV_GPIO_INIT);
  expect(3u, EV_PANEL_BIND);
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == -EBUSY);
}

static void test_success_lifecycle(void)
{
  struct raspi4b_dsi_display_s display = { 0 };
  struct bcm2711_dsi_panel_config_s panel = { 0 };
  struct raspi4b_dsi_panel_gpio_config_s gpio = { 0 };
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == 0);
  g_event_count = 0u;
  assert(raspi4b_dsi_display_start(&display, &limits, true) == 0);
  assert(g_event_count == 2u);
  expect(0u, EV_GPIO_ACQUIRE);
  expect(1u, EV_PANEL_START);
  assert(display.gpio_owned && display.panel_owned && !display.fault);
  assert(raspi4b_dsi_display_start(&display, &limits, true) == -EBUSY);

  g_event_count = 0u;
  assert(raspi4b_dsi_display_stop(&display) == 0);
  assert(g_event_count == 2u);
  expect(0u, EV_PANEL_STOP);
  expect(1u, EV_GPIO_RESTORE);
  assert(!display.gpio_owned && !display.panel_owned && !display.fault);
  assert(raspi4b_dsi_display_stop(&display) == -EINVAL);

  g_event_count = 0u;
  assert(raspi4b_dsi_display_start(&display, &limits, false) == 0);
  g_event_count = 0u;
  assert(raspi4b_dsi_display_close(&display) == 0 &&
         display.identity == NULL);
  assert(g_event_count == 6u);
  expect(0u, EV_PANEL_STOP);
  expect(1u, EV_GPIO_RESTORE);
  expect(2u, EV_PANEL_CLOSE);
  expect(3u, EV_GPIO_CLOSE);
  expect(4u, EV_IRQ_CLOSE);
  expect(5u, EV_DSI_CLOSE);
}

static void test_failures(void)
{
  struct raspi4b_dsi_display_s display = { 0 };
  struct bcm2711_dsi_panel_config_s panel = { 0 };
  struct raspi4b_dsi_panel_gpio_config_s gpio = { 0 };
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == 0);
  g_event_count = 0u;
  g_fail_gpio_acquire = true;
  assert(raspi4b_dsi_display_start(&display, &limits, true) == -EIO);
  assert(display.fault && display.gpio_owned && !display.panel_owned);
  g_event_count = 0u;
  assert(raspi4b_dsi_display_recover_close(&display) == 0);
  assert(g_event_count == 1u);
  expect(0u, EV_GPIO_RECOVER);

  model_reset();
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == 0);
  g_event_count = 0u;
  g_fail_panel_start = true;
  assert(raspi4b_dsi_display_start(&display, &limits, true) == -EIO);
  assert(display.gpio_owned && display.panel_owned && display.fault);
  g_fail_panel_start = false;
  g_fail_panel_recover = true;
  g_event_count = 0u;
  assert(raspi4b_dsi_display_recover_close(&display) == -EIO);
  assert(display.panel_owned && display.gpio_owned && display.fault);
  assert(g_event_count == 1u);
  expect(0u, EV_PANEL_RECOVER);
  g_fail_panel_recover = false;
  g_fail_gpio_recover = true;
  assert(raspi4b_dsi_display_recover_close(&display) == -EIO);
  assert(!display.panel_owned && display.gpio_owned);
  assert(g_event_count == 3u);
  expect(1u, EV_PANEL_RECOVER);
  expect(2u, EV_GPIO_RECOVER);
  g_fail_gpio_recover = false;
  assert(raspi4b_dsi_display_recover_close(&display) == 0 &&
         display.identity == NULL);
  expect(3u, EV_GPIO_RECOVER);

  model_reset();
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == 0);
  assert(raspi4b_dsi_display_start(&display, &limits, true) == 0);
  g_fail_panel_stop = true;
  assert(raspi4b_dsi_display_stop(&display) == -EIO);
  assert(display.fault && display.panel_owned && display.gpio_owned);
  g_fail_panel_stop = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_display_recover_close(&display) == 0);
  assert(g_event_count == 2u);
  expect(0u, EV_PANEL_RECOVER);
  expect(1u, EV_GPIO_RECOVER);

  model_reset();
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == 0);
  assert(raspi4b_dsi_display_start(&display, &limits, true) == 0);
  g_fail_gpio_restore = true;
  assert(raspi4b_dsi_display_stop(&display) == -EIO);
  assert(display.fault && !display.panel_owned && display.gpio_owned);
  g_fail_gpio_restore = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_display_recover_close(&display) == 0);
  assert(g_event_count == 1u);
  expect(0u, EV_GPIO_RECOVER);
}

static void test_backlight_composition(void)
{
  struct raspi4b_dsi_display_s display = { 0 };
  struct bcm2711_dsi_panel_config_s panel = { 0 };
  struct raspi4b_dsi_panel_gpio_config_s gpio = { 0 };
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  g_resources.backlight_node = 3;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 100000000u) == 0);
  assert(g_event_count == 5u);
  expect(3u, EV_BACKLIGHT_INIT);
  expect(4u, EV_PANEL_BIND);

  g_event_count = 0u;
  assert(raspi4b_dsi_display_start(&display, &limits, true) == 0);
  assert(g_event_count == 3u);
  expect(0u, EV_GPIO_ACQUIRE);
  expect(1u, EV_BACKLIGHT_ACQUIRE);
  expect(2u, EV_PANEL_START);
  assert(display.gpio_owned && display.backlight_owned &&
         display.panel_owned);

  g_event_count = 0u;
  assert(raspi4b_dsi_display_stop(&display) == 0);
  assert(g_event_count == 3u);
  expect(0u, EV_PANEL_STOP);
  expect(1u, EV_BACKLIGHT_RELEASE);
  expect(2u, EV_GPIO_RESTORE);
  assert(!display.gpio_owned && !display.backlight_owned &&
         !display.panel_owned && display.backlight.ready);

  g_fail_backlight_acquire = true;
  g_event_count = 0u;
  assert(raspi4b_dsi_display_start(&display, &limits, true) == -EIO);
  assert(display.gpio_owned && display.backlight_owned &&
         !display.panel_owned && display.fault);
  g_fail_backlight_acquire = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_display_recover_close(&display) == 0);
  assert(g_event_count == 2u);
  expect(0u, EV_BACKLIGHT_RECOVER);
  expect(1u, EV_GPIO_RECOVER);

  model_reset();
  g_resources.backlight_node = 3;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 100000000u) == 0);
  assert(raspi4b_dsi_display_start(&display, &limits, true) == 0);
  g_fail_backlight_release = true;
  assert(raspi4b_dsi_display_stop(&display) == -EIO);
  assert(display.fault && !display.panel_owned && display.backlight_owned &&
         display.gpio_owned);
  g_fail_backlight_release = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_display_recover_close(&display) == 0);
  assert(g_event_count == 2u);
  expect(0u, EV_BACKLIGHT_RECOVER);
  expect(1u, EV_GPIO_RECOVER);

  model_reset();
  g_resources.backlight_node = 3;
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 100000000u) == 0);
  g_event_count = 0u;
  assert(raspi4b_dsi_display_close(&display) == 0);
  assert(g_event_count == 5u);
  expect(0u, EV_PANEL_CLOSE);
  expect(1u, EV_BACKLIGHT_CLOSE);
  expect(2u, EV_GPIO_CLOSE);
  expect(3u, EV_IRQ_CLOSE);
  expect(4u, EV_DSI_CLOSE);
}

static void test_interrupt_guard(void)
{
  struct raspi4b_dsi_display_s display = { 0 };
  struct bcm2711_dsi_panel_config_s panel = { 0 };
  struct raspi4b_dsi_panel_gpio_config_s gpio = { 0 };
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  assert(raspi4b_dsi_display_initialize(&display, "generic,panel-dsi",
         BCM2711_DSI_FORMAT_RGB888, &panel, &gpio, 0u) == 0);
  g_event_count = 0u;
  g_irq_context = true;
  assert(raspi4b_dsi_display_start(&display, &limits, true) == -EPERM);
  assert(raspi4b_dsi_display_stop(&display) == -EPERM);
  assert(raspi4b_dsi_display_close(&display) == -EPERM);
  assert(raspi4b_dsi_display_recover_close(&display) == -EPERM);
  assert(g_event_count == 0u);
  g_irq_context = false;
  assert(raspi4b_dsi_display_close(&display) == 0 &&
         display.identity == NULL);
}

int main(void)
{
  test_initialization();
  test_success_lifecycle();
  test_failures();
  test_backlight_composition();
  test_interrupt_guard();

  puts("Raspberry Pi 4B DSI display composition tests passed.");
  return 0;
}
