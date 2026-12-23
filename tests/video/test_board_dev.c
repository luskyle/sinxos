/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_framebuffer_dev.h"

static struct bcm2835_framebuffer_surface_s surface;
static struct bcm2835_framebuffer_info_s info =
{
  .bus_address = 0xc1000000u,
  .size_bytes = 96
};
static int session_init_result, surface_result, info_result, close_result;
static int generic_register_result, generic_unregister_result;
static unsigned int session_init_calls, session_close_calls;
static unsigned int generic_register_calls, generic_unregister_calls;
static uintptr_t registered_physical;
static struct bcm2835_framebuffer_surface_s *registered_surface;
static const struct bcm2835_framebuffer_dev_ops_s *registered_ops;
static unsigned int blank_calls;
static int blank_result;
static bool blank_argument;

int raspi4b_framebuffer_session_initialize(
  struct raspi4b_framebuffer_session_s *session,
  const struct bcm2835_framebuffer_config_s *requested)
{
  (void)requested;
  session_init_calls++;
  if (session_init_result == 0)
    {
      session->identity = session;
      session->ready = true;
    }
  else if (session_init_result == -EUCLEAN)
    {
      session->identity = session;
    }
  return session_init_result;
}

int raspi4b_framebuffer_session_get_surface(
  struct raspi4b_framebuffer_session_s *session,
  struct bcm2835_framebuffer_surface_s **result)
{
  (void)session;
  *result = &surface;
  return surface_result;
}

int raspi4b_framebuffer_session_get_info(
  struct raspi4b_framebuffer_session_s *session,
  struct bcm2835_framebuffer_info_s *result)
{
  (void)session;
  *result = info;
  return info_result;
}

int raspi4b_framebuffer_session_blank(
  struct raspi4b_framebuffer_session_s *session, bool blank)
{
  (void)session;
  blank_calls++;
  blank_argument = blank;
  return blank_result;
}

int raspi4b_framebuffer_session_recover_close(
  struct raspi4b_framebuffer_session_s *session)
{
  session_close_calls++;
  if (close_result == 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return close_result;
}

int bcm2835_framebuffer_dev_register(
  struct bcm2835_framebuffer_dev_s *dev, const char *path,
  struct bcm2835_framebuffer_surface_s *s, uintptr_t physical,
  const struct bcm2835_framebuffer_dev_ops_s *ops)
{
  assert(dev != NULL && strcmp(path, "/dev/fb0") == 0 && s == &surface);
  assert(ops == NULL || ops->blank != NULL);
  generic_register_calls++;
  registered_surface = s;
  registered_physical = physical;
  registered_ops = ops;
  if (generic_register_result == 0)
    {
      dev->identity = dev;
      dev->registered = true;
    }
  return generic_register_result;
}

int bcm2835_framebuffer_dev_unregister(
  struct bcm2835_framebuffer_dev_s *dev)
{
  (void)dev;
  generic_unregister_calls++;
  return generic_unregister_result;
}

int main(void)
{
  struct raspi4b_framebuffer_dev_s dev;
  struct raspi4b_framebuffer_session_s session;

  memset(&surface, 0, sizeof(surface));
  surface.active = true;
  surface.memory = (uint8_t *)(uintptr_t)0x01000000;
  memset(&dev, 0, sizeof(dev));
  assert(raspi4b_framebuffer_dev_register(NULL, "/dev/fb0") == -EINVAL);
  assert(raspi4b_framebuffer_dev_register(&dev, NULL) == -EINVAL);

  session_init_result = -EIO;
  assert(raspi4b_framebuffer_dev_register(&dev, "/dev/fb0") == -EIO);
  assert(dev.identity == NULL && session_init_calls == 1);

  session_init_result = -EUCLEAN;
  assert(raspi4b_framebuffer_dev_register(&dev, "/dev/fb0") == -EUCLEAN);
  assert(dev.identity == &dev);
  close_result = 0;
  assert(raspi4b_framebuffer_dev_unregister(&dev) == 0);
  assert(session_close_calls == 1 && !dev.identity);

  memset(&dev, 0, sizeof(dev));
  session_init_result = 0;
  surface_result = -EIO;
  close_result = -EIO;
  assert(raspi4b_framebuffer_dev_register(&dev, "/dev/fb0") == -EUCLEAN);
  assert(dev.identity == &dev);
  close_result = 0;
  assert(raspi4b_framebuffer_dev_unregister(&dev) == 0);

  memset(&dev, 0, sizeof(dev));
  surface_result = info_result = 0;
  surface.memory = (uint8_t *)(uintptr_t)0x20000000;
  assert(raspi4b_framebuffer_dev_register(&dev, "/dev/fb0") == -ENOTSUP);
  assert(dev.identity == NULL);

  memset(&dev, 0, sizeof(dev));
  surface.memory = (uint8_t *)(uintptr_t)0x01000000;
  generic_register_result = -EBUSY;
  assert(raspi4b_framebuffer_dev_register(&dev, "/dev/fb0") == -EBUSY);
  assert(dev.identity == NULL);

  memset(&dev, 0, sizeof(dev));
  generic_register_result = 0;
  assert(raspi4b_framebuffer_dev_register(&dev, "/dev/fb0") == 0);
  assert(dev.identity == &dev && dev.published && registered_surface == &surface &&
         registered_physical == 0x01000000 && registered_ops == &dev.control);
  blank_result = -EIO;
  assert(registered_ops->blank(registered_ops->context, true) == -EIO &&
         blank_calls == 1u && blank_argument);
  blank_result = 0;
  assert(registered_ops->blank(registered_ops->context, false) == 0 &&
         blank_calls == 2u && !blank_argument);
  assert(raspi4b_framebuffer_dev_register(&dev, "/dev/fb0") == -EBUSY);
  generic_unregister_result = -EBUSY;
  assert(raspi4b_framebuffer_dev_unregister(&dev) == -EBUSY);
  assert(dev.identity == &dev && dev.published);
  generic_unregister_result = 0;
  close_result = -EIO;
  assert(raspi4b_framebuffer_dev_unregister(&dev) == -EIO);
  assert(dev.identity == &dev && !dev.published);
  close_result = 0;
  assert(raspi4b_framebuffer_dev_unregister(&dev) == 0);
  assert(dev.identity == NULL && generic_unregister_calls == 2);
  assert(raspi4b_framebuffer_dev_unregister(&dev) == -ENODEV);

  memset(&session, 0, sizeof(session));
  assert(raspi4b_framebuffer_dev_attach(
    NULL, "/dev/fb0", &session) == -EINVAL);
  assert(raspi4b_framebuffer_dev_attach(
    &dev, NULL, &session) == -EINVAL);
  assert(raspi4b_framebuffer_dev_attach(
    &dev, "/dev/fb0", NULL) == -EINVAL);
  session.identity = &session;
  session.ready = true;
  memset(&dev, 0, sizeof(dev));
  generic_register_result = 0;
  {
    unsigned int before = session_close_calls;

  assert(raspi4b_framebuffer_dev_attach(
    &dev, "/dev/fb0", &session) == 0);
  assert(dev.identity == &dev && dev.published && dev.attached);
  assert(raspi4b_framebuffer_dev_unregister(&dev) == 0);
  assert(dev.identity == NULL && session.identity == &session &&
         session.ready && generic_unregister_calls == 3 &&
         session_close_calls == before);
  }

  memset(&dev, 0, sizeof(dev));
  generic_register_result = -EIO;
  assert(raspi4b_framebuffer_dev_attach(
    &dev, "/dev/fb0", &session) == -EIO);
  assert(dev.identity == NULL && !dev.published);

  puts("Raspberry Pi 4B framebuffer device composition tests passed.");
  return 0;
}
