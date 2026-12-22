/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_session.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_framebuffer_session.h"

static bool valid(const struct raspi4b_framebuffer_session_s *session)
{
  return session != NULL && session->identity == session;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

int raspi4b_framebuffer_session_initialize(
  struct raspi4b_framebuffer_session_s *session,
  const struct bcm2835_framebuffer_config_s *requested)
{
  struct raspi4b_framebuffer_bus_config_s config;
  struct bcm2835_framebuffer_config_s framebuffer;
  struct bcm2835_framebuffer_info_s existing;
  int ret;

  if (session == NULL ||
      overlaps(session, sizeof(*session), requested, sizeof(*requested)))
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  ret = raspi4b_framebuffer_provider_initialize_board(&session->provider);
  if (ret < 0)
    {
      return ret;
    }

  session->identity = session;
  if (session->provider.allocated_ready)
    {
      framebuffer = (struct bcm2835_framebuffer_config_s)
      {
        .physical_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
        .physical_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
        .virtual_width = RASPI4B_FRAMEBUFFER_EARLY_WIDTH,
        .virtual_height = RASPI4B_FRAMEBUFFER_EARLY_HEIGHT,
        .pixel_order = BCM2835_FRAMEBUFFER_RGB,
        .alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
        .alignment = 4096,
        .maximum_bytes = session->provider.allocated_info.size_bytes
      };
      ret = raspi4b_framebuffer_provider_prepare_existing_bus(
        &session->provider, &framebuffer, &config, &existing);
      if (ret == 0)
        {
          ret = raspi4b_framebuffer_adopt(&session->bus, &config, &existing);
        }
    }
  else
    {
      if (requested == NULL)
        {
          ret = -EINVAL;
        }
      else
        {
          ret = raspi4b_framebuffer_provider_prepare_bus(
            &session->provider, requested, &config);
          if (ret == 0)
            {
              ret = raspi4b_framebuffer_open(&session->bus, &config);
            }
        }
    }

  if (ret < 0)
    {
      if (session->bus.identity == NULL &&
          (!session->provider.allocated_ready ||
           session->provider.allocated_claimed))
        {
          int cleanup = raspi4b_framebuffer_provider_uninitialize(
            &session->provider);
          if (cleanup == 0)
            {
              memset(session, 0, sizeof(*session));
            }
        }
      return ret;
    }

  session->ready = true;
  return 0;
}

int raspi4b_framebuffer_session_get_surface(
  struct raspi4b_framebuffer_session_s *session,
  struct bcm2835_framebuffer_surface_s **surface)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!session->ready)
    {
      return session->bus.fault ? -EUCLEAN : -ENODEV;
    }
  return raspi4b_framebuffer_get_surface(&session->bus, surface);
}

int raspi4b_framebuffer_session_get_info(
  struct raspi4b_framebuffer_session_s *session,
  struct bcm2835_framebuffer_info_s *info)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!session->ready)
    {
      return session->bus.fault ? -EUCLEAN : -ENODEV;
    }
  return raspi4b_framebuffer_get_info(&session->bus, info);
}

int raspi4b_framebuffer_session_blank(
  struct raspi4b_framebuffer_session_s *session, bool blank)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!session->ready)
    {
      return session->bus.fault ? -EUCLEAN : -ENODEV;
    }
  return bcm2835_framebuffer_blank(session->bus.mailbox_base,
                                    session->bus.mailbox_bus_address, blank);
}

static int close_session(struct raspi4b_framebuffer_session_s *session,
                         bool recover)
{
  int ret;
  int cleanup;

  if (!valid(session))
    {
      return -ENODEV;
    }
  session->ready = false;
  if (session->bus.identity != NULL)
    {
      ret = recover ? raspi4b_framebuffer_recover_close(&session->bus) :
                      raspi4b_framebuffer_close(&session->bus);
      if (ret < 0)
        {
          return ret;
        }
    }
  cleanup = raspi4b_framebuffer_provider_uninitialize(&session->provider);
  if (cleanup < 0)
    {
      return cleanup;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_framebuffer_session_close(
  struct raspi4b_framebuffer_session_s *session)
{
  return close_session(session, false);
}

int raspi4b_framebuffer_session_recover_close(
  struct raspi4b_framebuffer_session_s *session)
{
  return close_session(session, true);
}
