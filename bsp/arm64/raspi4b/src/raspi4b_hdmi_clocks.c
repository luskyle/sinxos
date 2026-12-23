/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_clocks.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_clocks.h"

static const unsigned int g_clock_id[2] =
{
  RASPI4B_HDMI_CLOCK_ID, RASPI4B_HDMI_BVB_CLOCK_ID
};

static bool clocks_valid(const struct raspi4b_hdmi_clocks_s *clocks)
{
  return clocks != NULL && clocks->identity == clocks && clocks->ready &&
         clocks->port < RASPI4B_HDMI_COUNT;
}

static bool clocks_owned_internal(
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  return clocks->rate_initialized[0] || clocks->rate_initialized[1] ||
         clocks->rate_acquired[0] || clocks->rate_acquired[1] ||
         clocks->enabled_known[0] || clocks->enabled_known[1];
}

bool raspi4b_hdmi_clocks_owned(
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  return clocks_valid(clocks) && clocks_owned_internal(clocks);
}

static int clocks_fault(struct raspi4b_hdmi_clocks_s *clocks, int error)
{
  clocks->fault = true;
  clocks->last_error = error;
  return error;
}

static int clocks_get_state(struct raspi4b_hdmi_clocks_s *clocks,
                            unsigned int index, bool *enabled)
{
  return firmware_clock_get_state(&clocks->firmware_clock,
                                  g_clock_id[index], enabled);
}

static int clocks_set_state(struct raspi4b_hdmi_clocks_s *clocks,
                            unsigned int index, bool enabled)
{
  bool observed = !enabled;
  int ret = firmware_clock_set_state(&clocks->firmware_clock,
                                     g_clock_id[index], enabled,
                                     &observed);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (observed != enabled)
    {
      return -EUCLEAN;
    }
  clocks->current_enabled[index] = enabled;
  return 0;
}

int raspi4b_hdmi_clocks_initialize(
  struct raspi4b_hdmi_clocks_s *clocks, unsigned int port,
  const struct firmware_clock_s *firmware_clock)
{
  if (clocks == NULL || firmware_clock == NULL ||
      port >= RASPI4B_HDMI_COUNT)
    {
      return -EINVAL;
    }
  if (clocks->identity != NULL)
    {
      return -EBUSY;
    }
  memset(clocks, 0, sizeof(*clocks));
  clocks->firmware_clock = *firmware_clock;
  clocks->port = port;
  clocks->identity = clocks;
  clocks->ready = true;
  return 0;
}

static int clocks_prepare_bounds(struct raspi4b_hdmi_clocks_s *clocks,
                                 unsigned int index, uint32_t target)
{
  struct firmware_clock_limits_s limits;
  int ret;

  ret = firmware_clock_get_limits(&clocks->firmware_clock,
                                  g_clock_id[index], &limits);
  if (ret < 0)
    {
      return ret;
    }
  if (limits.configured_hz == 0u ||
      limits.minimum_hz > limits.configured_hz ||
      limits.maximum_hz < limits.configured_hz ||
      limits.maximum_hz < target)
    {
      return -ERANGE;
    }
  clocks->minimum_hz[index] = limits.configured_hz < target ?
                              limits.configured_hz : target;
  clocks->maximum_hz[index] = limits.configured_hz > target ?
                              limits.configured_hz : target;
  return 0;
}

int raspi4b_hdmi_clocks_start(struct raspi4b_hdmi_clocks_s *clocks,
                              uint32_t pixel_hz)
{
  struct bcm2711_hdmi_clock_plan_s plan;
  unsigned int index;
  uint32_t actual;
  bool enabled;
  int ret;

  if (!clocks_valid(clocks))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (clocks->fault)
    {
      return -EUCLEAN;
    }
  if (clocks_owned_internal(clocks))
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_clock_plan(clocks->port, pixel_hz, &plan);
  if (ret < 0)
    {
      return ret;
    }
  clocks->target_hz[0] = plan.hsm_hz;
  clocks->target_hz[1] = plan.bvb_hz;
  for (index = 0; index < 2u; index++)
    {
      ret = clocks_prepare_bounds(clocks, index, clocks->target_hz[index]);
      if (ret < 0)
        {
          return ret;
        }
    }
  for (index = 0; index < 2u; index++)
    {
      ret = firmware_clock_session_initialize(
        &clocks->rate[index], &clocks->firmware_clock,
        g_clock_id[index], clocks->minimum_hz[index],
        clocks->maximum_hz[index]);
      if (ret < 0)
        {
          memset(&clocks->rate[0], 0, sizeof(clocks->rate[0]));
          clocks->rate_initialized[0] = false;
          return ret;
        }
      clocks->rate_initialized[index] = true;
    }
  for (index = 0; index < 2u; index++)
    {
      ret = firmware_clock_session_acquire(&clocks->rate[index]);
      if (ret < 0)
        {
          return clocks_fault(clocks, ret);
        }
      clocks->rate_acquired[index] = true;
      clocks->original_hz[index] = clocks->rate[index].original_hz;
      ret = clocks_get_state(clocks, index, &enabled);
      if (ret < 0)
        {
          return clocks_fault(clocks, ret);
        }
      clocks->original_enabled[index] = enabled;
      clocks->current_enabled[index] = enabled;
      clocks->enabled_known[index] = true;
    }
  for (index = 0; index < 2u; index++)
    {
      ret = firmware_clock_session_set_rate(&clocks->rate[index],
                                            clocks->target_hz[index],
                                            &actual);
      if (ret < 0)
        {
          return clocks_fault(clocks, ret);
        }
      if (actual != clocks->target_hz[index])
        {
          return clocks_fault(clocks, -EUCLEAN);
        }
    }
  for (index = 0; index < 2u; index++)
    {
      ret = clocks_set_state(clocks, index, true);
      if (ret < 0)
        {
          return clocks_fault(clocks, ret);
        }
    }
  clocks->last_error = 0;
  return 0;
}

static int clocks_restore(struct raspi4b_hdmi_clocks_s *clocks,
                          bool recover)
{
  unsigned int order[2] = { 1u, 0u };
  unsigned int index;
  uint32_t actual;
  bool enabled = true;
  int ret;

  for (index = 0; index < 2u; index++)
    {
      unsigned int slot = order[index];

      if (!clocks->enabled_known[slot])
        {
          continue;
        }
      ret = clocks_get_state(clocks, slot, &enabled);
      if (ret < 0)
        {
          return ret;
        }
      if (!recover && enabled != clocks->current_enabled[slot])
        {
          return -EUCLEAN;
        }
      if (enabled)
        {
          ret = clocks_set_state(clocks, slot, false);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  for (index = 0; index < 2u; index++)
    {
      unsigned int slot = order[index];

      if (!clocks->rate_acquired[slot])
        {
          continue;
        }
      if (clocks->rate[slot].fault)
        {
          ret = firmware_clock_session_recover_close(&clocks->rate[slot]);
          if (ret < 0)
            {
              return ret;
            }
          clocks->rate_acquired[slot] = false;
        }
      else
        {
          if (clocks->rate[slot].current_hz != clocks->original_hz[slot])
            {
              ret = firmware_clock_session_set_rate(
                &clocks->rate[slot], clocks->original_hz[slot], &actual);
              if (ret < 0)
                {
                  return ret;
                }
              if (actual != clocks->original_hz[slot])
                {
                  return -EUCLEAN;
                }
            }
        }
    }
  for (index = 0; index < 2u; index++)
    {
      unsigned int slot = order[index];

      if (!clocks->enabled_known[slot])
        {
          continue;
        }
      if (clocks->current_enabled[slot] != clocks->original_enabled[slot])
        {
          ret = clocks_set_state(clocks, slot,
                                 clocks->original_enabled[slot]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  for (index = 0; index < 2u; index++)
    {
      unsigned int slot = order[index];

      if (!clocks->rate_acquired[slot])
        {
          continue;
        }
      ret = firmware_clock_session_release(&clocks->rate[slot]);
      if (ret < 0)
        {
          return ret;
        }
      clocks->rate_acquired[slot] = false;
    }
  return 0;
}

static void clocks_clear(struct raspi4b_hdmi_clocks_s *clocks)
{
  memset(clocks->rate, 0, sizeof(clocks->rate));
  memset(clocks->original_hz, 0, sizeof(clocks->original_hz));
  memset(clocks->target_hz, 0, sizeof(clocks->target_hz));
  memset(clocks->minimum_hz, 0, sizeof(clocks->minimum_hz));
  memset(clocks->maximum_hz, 0, sizeof(clocks->maximum_hz));
  memset(clocks->rate_initialized, 0, sizeof(clocks->rate_initialized));
  memset(clocks->rate_acquired, 0, sizeof(clocks->rate_acquired));
  memset(clocks->original_enabled, 0, sizeof(clocks->original_enabled));
  memset(clocks->current_enabled, 0, sizeof(clocks->current_enabled));
  memset(clocks->enabled_known, 0, sizeof(clocks->enabled_known));
}

int raspi4b_hdmi_clocks_stop(struct raspi4b_hdmi_clocks_s *clocks)
{
  int ret;

  if (!clocks_valid(clocks))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (clocks->fault)
    {
      return -EUCLEAN;
    }
  if (!clocks_owned_internal(clocks))
    {
      return -EINVAL;
    }
  ret = clocks_restore(clocks, false);
  if (ret < 0)
    {
      return clocks_fault(clocks, ret);
    }
  clocks_clear(clocks);
  clocks->last_error = 0;
  return 0;
}

int raspi4b_hdmi_clocks_recover_close(
  struct raspi4b_hdmi_clocks_s *clocks)
{
  int ret;

  if (!clocks_valid(clocks))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!clocks->fault)
    {
      return 0;
    }
  ret = clocks_restore(clocks, true);
  if (ret < 0)
    {
      return clocks_fault(clocks, ret);
    }
  clocks_clear(clocks);
  clocks->fault = false;
  clocks->last_error = 0;
  return 0;
}

int raspi4b_hdmi_clocks_close(struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!clocks_valid(clocks))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (clocks->fault || clocks_owned_internal(clocks))
    {
      return clocks->fault ? -EUCLEAN : -EBUSY;
    }
  memset(clocks, 0, sizeof(*clocks));
  return 0;
}
