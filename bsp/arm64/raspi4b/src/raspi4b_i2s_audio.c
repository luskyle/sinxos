/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_audio.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_i2s_audio.h"

static int audio_configure(void *context,
                           const struct bcm2835_i2s_config_s *config)
{
  struct raspi4b_i2s_audio_s *audio = context;
  return raspi4b_i2s_device_apply(&audio->device, config);
}

static int audio_write(void *context, const uint32_t *words, size_t count,
                       unsigned int timeout_us)
{
  struct raspi4b_i2s_audio_s *audio = context;
  return raspi4b_i2s_device_write(&audio->device, words, count, timeout_us);
}

static int audio_read(void *context, uint32_t *words, size_t count,
                      unsigned int timeout_us)
{
  struct raspi4b_i2s_audio_s *audio = context;
  return raspi4b_i2s_device_read(&audio->device, words, count, timeout_us);
}

static int audio_restore(void *context)
{
  struct raspi4b_i2s_audio_s *audio = context;
  return raspi4b_i2s_device_restore(&audio->device);
}

static int audio_recover(void *context)
{
  struct raspi4b_i2s_audio_s *audio = context;
  if (audio->device.ready || audio->device.bus.identity != NULL)
    {
      int ret = raspi4b_i2s_device_recover_close(&audio->device);
      if (ret < 0)
        {
          return ret;
        }
    }
  return raspi4b_i2s_device_initialize_board(&audio->device, audio->source);
}

int raspi4b_i2s_audio_initialize(struct raspi4b_i2s_audio_s *audio,
                                 unsigned int source)
{
  if (audio == NULL || (source != 1u && source != 6u))
    {
      return -EINVAL;
    }
  if (audio->ready || audio->device.ready || audio->stream.identity != NULL)
    {
      return -EBUSY;
    }
  memset(audio, 0, sizeof(*audio));
  audio->source = source;
  int ret = raspi4b_i2s_device_initialize_board(&audio->device, source);
  if (ret < 0)
    {
      return ret;
    }
  struct bcm2835_i2s_dev_ops_s ops =
    {audio_configure, audio_write, audio_read, audio_restore,
     audio_recover, audio};
  ret = bcm2835_i2s_dev_register(&audio->stream, "/dev/i2s0", &ops);
  if (ret < 0)
    {
      int cleanup = raspi4b_i2s_device_close(&audio->device);
      if (cleanup < 0)
        {
          audio->ready = true;
          return -EUCLEAN;
        }
      memset(audio, 0, sizeof(*audio));
      return ret;
    }
  audio->registered = true;
  audio->ready = true;
  return 0;
}

static int close_audio(struct raspi4b_i2s_audio_s *audio, bool recover)
{
  if (audio == NULL || !audio->ready)
    {
      return -ENODEV;
    }
  if (audio->registered)
    {
      int ret = bcm2835_i2s_dev_unregister(&audio->stream);
      if (ret < 0)
        {
          return ret;
        }
      audio->registered = false;
    }
  int ret = recover ? raspi4b_i2s_device_recover_close(&audio->device) :
                      raspi4b_i2s_device_close(&audio->device);
  if (ret < 0)
    {
      return ret;
    }
  memset(audio, 0, sizeof(*audio));
  return 0;
}

int raspi4b_i2s_audio_close(struct raspi4b_i2s_audio_s *audio)
{
  return close_audio(audio, false);
}

int raspi4b_i2s_audio_recover_close(struct raspi4b_i2s_audio_s *audio)
{
  return close_audio(audio, true);
}
