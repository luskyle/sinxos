/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_tone.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_i2s_tone.h"
#include "raspi4b_i2s_device.h"

static struct raspi4b_i2s_device_s g_tone_device;

int raspi4b_i2s_tone_run(struct raspi4b_i2s_tone_result_s *result)
{
  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  result->error = raspi4b_i2s_device_initialize_board(&g_tone_device, 1);
  if (result->error < 0)
    {
      return result->error;
    }

  struct bcm2835_i2s_config_s config =
    {48000u, 16u, BCM2835_I2S_TX};
  result->error = raspi4b_i2s_device_apply(&g_tone_device, &config);
  uint32_t words[32];
  while (result->error == 0 &&
         result->frames_written < RASPI4B_I2S_TONE_FRAMES)
    {
      unsigned int chunk = RASPI4B_I2S_TONE_FRAMES - result->frames_written;
      if (chunk > 32u)
        {
          chunk = 32u;
        }
      for (unsigned int i = 0; i < chunk; i++)
        {
          unsigned int frame = result->frames_written + i;
          words[i] = ((frame / 100u) & 1u) != 0 ?
                     0x80008000u : 0x7fff7fffu;
        }
      result->error = raspi4b_i2s_device_write(
        &g_tone_device, words, chunk, 1000000u);
      if (result->error == 0)
        {
          result->frames_written += chunk;
          result->writes++;
        }
    }
  if (result->error == 0)
    {
      result->error = raspi4b_i2s_device_restore(&g_tone_device);
    }
  if (result->error == 0)
    {
      result->error = raspi4b_i2s_device_close(&g_tone_device);
    }
  else
    {
      int cleanup = raspi4b_i2s_device_recover_close(&g_tone_device);
      if (cleanup < 0)
        {
          result->error = -EUCLEAN;
        }
    }
  result->restored = result->error == 0 && !g_tone_device.ready &&
                     g_tone_device.bus.identity == NULL;
  return result->error;
}
