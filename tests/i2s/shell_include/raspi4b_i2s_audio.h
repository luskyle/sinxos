#pragma once

struct raspi4b_i2s_audio_s
{
  int ready;
};

int raspi4b_i2s_audio_initialize(
  struct raspi4b_i2s_audio_s *audio, unsigned int source);
int raspi4b_i2s_audio_close(struct raspi4b_i2s_audio_s *audio);
int raspi4b_i2s_audio_recover_close(struct raspi4b_i2s_audio_s *audio);
