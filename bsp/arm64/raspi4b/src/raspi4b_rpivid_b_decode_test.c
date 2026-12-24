/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_b_decode_test.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "drivers/watchdog/bcm2835_pm_wdt.h"
#include "drivers/media/bcm2711_rpivid_hevc_job_runner.h"

#include "raspi4b_rpivid_buffers.h"
#include "raspi4b_rpivid_device.h"
#include "raspi4b_rpivid_irq.h"
#include "raspi4b_rpivid_b_decode_test.h"
#include "raspi4b_rpivid_phase1.h"
#include "raspi4b_rpivid_phase2.h"

#define RPIVID_PM_BASE      (CONFIG_DEVICEIO_BASEADDR + 0x100000u)
#define RPIVID_PM_SIZE      0x114u
#define RPIVID_WDT_SECONDS  15u
#define RPIVID_POLL_COUNT   2000u
#define RPIVID_POLL_US      1000u

struct decode_nal_s
{
  const uint8_t *data;
  size_t size;
};

struct decode_nals_s
{
  struct decode_nal_s sps;
  struct decode_nal_s pps;
  struct decode_nal_s idr;
  struct decode_nal_s p;
  struct decode_nal_s b;
};

static const uint8_t g_rpivid_x265_three_frame_fixture[133] =
{
  0x00, 0x00, 0x00, 0x01, 0x40, 0x01, 0x0c, 0x01, 0xff, 0xff, 0x01, 0x60,
  0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00,
  0x1e, 0x91, 0x30, 0x24, 0x00, 0x00, 0x00, 0x01, 0x42, 0x01, 0x01, 0x01,
  0x60, 0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03,
  0x00, 0x1e, 0xa0, 0x20, 0x81, 0x05, 0x96, 0x44, 0xe4, 0x93, 0x2b, 0xc0,
  0x5a, 0x02, 0x00, 0x00, 0x03, 0x00, 0x02, 0x00, 0x00, 0x03, 0x00, 0x02,
  0x10, 0x00, 0x00, 0x00, 0x01, 0x44, 0x01, 0xc1, 0x72, 0xb6, 0x22, 0x40,
  0x00, 0x00, 0x01, 0x28, 0x01, 0xaf, 0x13, 0x80, 0xe6, 0x69, 0x1c, 0xff,
  0xff, 0x5e, 0xf3, 0xf1, 0xfd, 0xb3, 0xc0, 0x00, 0x00, 0x00, 0x01, 0x02,
  0x01, 0xd0, 0x11, 0x57, 0x84, 0x31, 0x89, 0x40, 0xf4, 0x3a, 0x00, 0x00,
  0x00, 0x01, 0x00, 0x01, 0xe0, 0x24, 0xbf, 0x81, 0x0c, 0x1b, 0xc0, 0xb6,
  0xb0,
};

static int rpivid_b_decode_nals(struct decode_nals_s *out)
{
  const uint8_t *data = g_rpivid_x265_three_frame_fixture;
  size_t size = sizeof(g_rpivid_x265_three_frame_fixture);
  size_t starts[8];
  size_t prefix[8];
  size_t count = 0;
  size_t position = 0;

  memset(out, 0, sizeof(*out));
  while (position + 3u <= size)
    {
      if (data[position] == 0 && data[position + 1u] == 0 &&
          data[position + 2u] == 1)
        {
          if (count >= 8u)
            {
              return -EOVERFLOW;
            }
          starts[count] = position + 3u;
          prefix[count++] = 3u;
          position += 3u;
        }
      else if (position + 4u <= size && data[position] == 0 &&
               data[position + 1u] == 0 && data[position + 2u] == 0 &&
               data[position + 3u] == 1)
        {
          if (count >= 8u)
            {
              return -EOVERFLOW;
            }
          starts[count] = position + 4u;
          prefix[count++] = 4u;
          position += 4u;
        }
      else
        {
          position++;
        }
    }
  for (size_t index = 0; index < count; index++)
    {
      size_t end = index + 1u < count ?
                   starts[index + 1u] - prefix[index + 1u] : size;
      size_t bytes;
      unsigned int type;

      if (end <= starts[index])
        {
          return -EINVAL;
        }
      bytes = end - starts[index];
      type = (data[starts[index]] >> 1) & 0x3fu;
      if (type == 33)
        {
          out->sps.data = data + starts[index];
          out->sps.size = bytes;
        }
      else if (type == 34)
        {
          out->pps.data = data + starts[index];
          out->pps.size = bytes;
        }
      else if (type == 19 || type == 20)
        {
          out->idr.data = data + starts[index];
          out->idr.size = bytes;
        }
      else if (type == 1)
        {
          out->p.data = data + starts[index];
          out->p.size = bytes;
        }
      else if (type == 0)
        {
          out->b.data = data + starts[index];
          out->b.size = bytes;
        }
    }
  return out->sps.data != NULL && out->pps.data != NULL &&
         out->idr.data != NULL && out->p.data != NULL &&
         out->b.data != NULL ? 0 : -ENODATA;
}

static int rpivid_b_verify_black(const struct bcm2711_rpivid_buffers_s *ws,
                                 uint32_t slot, uint32_t *luma_checked,
                                 uint32_t *chroma_checked)
{
  const struct bcm2711_rpivid_buffer_s *buffer =
    bcm2711_rpivid_buffers_output(ws, slot);
  const uint8_t *output;
  uint32_t luma = 0;
  uint32_t chroma = 0;

  if (buffer == NULL || buffer->cpu == NULL || buffer->size < 12288u)
    {
      return -EINVAL;
    }
  output = buffer->cpu;
  for (unsigned int y = 0; y < 64u; y++)
    {
      for (unsigned int x = 0; x < 64u; x++)
        {
          if (output[y * 128u + x] != 16u)
            {
              return -EUCLEAN;
            }
          luma++;
        }
    }
  for (unsigned int y = 0; y < 32u; y++)
    {
      for (unsigned int x = 0; x < 64u; x++)
        {
          if (output[8192u + y * 128u + x] != 128u)
            {
              return -EUCLEAN;
            }
          chroma++;
        }
    }
  *luma_checked = luma;
  *chroma_checked = chroma;
  return 0;
}

static int rpivid_b_decode_run(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_irq_s *irq)
{
  unsigned int attempt;
  int ret = bcm2711_rpivid_hevc_job_submit(runner, irq);

  if (ret < 0)
    {
      return ret;
    }
  for (attempt = 0; attempt < RPIVID_POLL_COUNT; attempt++)
    {
      ret = bcm2711_rpivid_hevc_job_poll(runner);
      if (ret != -EAGAIN)
        {
          break;
        }
      up_udelay(RPIVID_POLL_US);
    }
  if (ret == -EAGAIN)
    {
      ret = bcm2711_rpivid_hevc_job_timeout(runner);
    }
  return ret == 1 ? 0 : ret;
}

static int rpivid_b_run_picture(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_buffers_s *buffers,
  struct raspi4b_rpivid_phase1_s *phase1,
  struct raspi4b_rpivid_phase2_s *phase2,
  struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, const struct bcm2711_rpivid_irq_s *irq,
  uint32_t *commands)
{
  int ret = bcm2711_rpivid_hevc_job_initialize_dpb(
    runner, buffers, &phase1->phase1, &phase2->phase2, dpb);

  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_job_prepare_frame(
        runner, sps, pps, slice, nal, 0, 96);
    }
  if (ret == 0)
    {
      *commands = runner->command.count;
      ret = rpivid_b_decode_run(runner, irq);
    }
  return ret;
}

int raspi4b_rpivid_b_decode_selftest(
  struct raspi4b_rpivid_b_decode_test_result_s *result)
{
  static struct raspi4b_rpivid_b_decode_test_result_s local;
  static struct raspi4b_rpivid_device_s device;
  static struct raspi4b_rpivid_irq_s irq;
  static struct raspi4b_rpivid_buffers_s buffers;
  struct bcm2711_rpivid_buffers_config_s buffer_config =
  {
    1024, 4096, 4096, 4096, 12288, 256, 3
  };
  static struct raspi4b_rpivid_phase1_s phase1;
  static struct raspi4b_rpivid_phase2_s phase2;
  static struct bcm2711_rpivid_hevc_job_runner_s runner;
  static struct bcm2711_rpivid_hevc_sps_s sps;
  static struct bcm2711_rpivid_hevc_pps_s pps;
  static struct bcm2711_rpivid_hevc_slice_s idr;
  static struct bcm2711_rpivid_hevc_slice_s p;
  static struct bcm2711_rpivid_hevc_slice_s b;
  static struct bcm2711_rpivid_hevc_dpb_config_s dpb_config;
  static struct bcm2711_rpivid_hevc_dpb_s dpb;
  static struct decode_nals_s nals;
  static struct bcm2835_pm_wdt_s wdt;
  uint8_t order[3] = { 0xffu, 0xffu, 0xffu };
  bool unsafe;
  int cleanup = 0;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&device, 0, sizeof(device));
  memset(&irq, 0, sizeof(irq));
  memset(&buffers, 0, sizeof(buffers));
  memset(&phase1, 0, sizeof(phase1));
  memset(&phase2, 0, sizeof(phase2));
  memset(&runner, 0, sizeof(runner));
  memset(&dpb, 0, sizeof(dpb));
  memset(&wdt, 0, sizeof(wdt));

  ret = raspi4b_rpivid_device_initialize(&device);
  if (ret == 0)
    {
      ret = raspi4b_rpivid_device_start(&device);
    }
  if (ret == 0)
    {
      ret = raspi4b_rpivid_irq_initialize(&irq);
    }
  if (ret == 0)
    {
      ret = raspi4b_rpivid_irq_start(&irq);
    }
  if (ret == 0)
    {
      ret = raspi4b_rpivid_buffers_initialize(&buffers, &buffer_config);
    }
  if (ret == 0)
    {
      ret = raspi4b_rpivid_phase1_initialize(&phase1);
    }
  if (ret == 0)
    {
      ret = raspi4b_rpivid_phase2_initialize(&phase2);
    }
  if (ret == 0)
    {
      memset(&dpb_config, 0, sizeof(dpb_config));
      dpb_config.surface_count = 3;
      for (uint32_t slot = 0; slot < 3u; slot++)
        {
          const struct bcm2711_rpivid_buffer_s *output =
            bcm2711_rpivid_buffers_output(&buffers.buffers, slot);
          const struct bcm2711_rpivid_buffer_s *aux =
            bcm2711_rpivid_buffers_aux(&buffers.buffers, slot);

          if (output == NULL || aux == NULL)
            {
              ret = -EUCLEAN;
              break;
            }
          dpb_config.surface[slot].address = output->device_address;
          dpb_config.surface[slot].size = output->size;
          dpb_config.surface[slot].aux_address = aux->device_address;
          dpb_config.surface[slot].aux_size = aux->size;
        }
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_dpb_initialize(&dpb, &dpb_config);
    }
  if (ret == 0)
    {
      ret = rpivid_b_decode_nals(&nals);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_sps_parse(nals.sps.data, nals.sps.size,
                                          &sps);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_pps_parse(nals.pps.data, nals.pps.size,
                                          &sps, &pps);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_slice_parse(nals.idr.data, nals.idr.size,
                                            &sps, &pps, &idr);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_slice_parse(nals.p.data, nals.p.size,
                                            &sps, &pps, &p);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_slice_parse(nals.b.data, nals.b.size,
                                            &sps, &pps, &b);
    }
  if (ret == 0)
    {
      ret = bcm2835_pm_wdt_initialize(&wdt, RPIVID_PM_BASE,
                                      RPIVID_PM_SIZE);
    }
  if (ret == 0)
    {
      ret = bcm2835_pm_wdt_start(&wdt, RPIVID_WDT_SECONDS);
      if (ret == 0)
        {
          local.watchdog_armed = true;
        }
    }

  if (ret == 0)
    {
      ret = rpivid_b_run_picture(&runner, &buffers.buffers, &phase1, &phase2,
                                 &dpb, &sps, &pps, &idr, nals.idr.data,
                                 &irq.irq,
                                 &local.idr_commands);
    }
  if (ret == 0)
    {
      local.idr_decoded = dpb.generation == 1u && dpb.slot[0].present &&
                          dpb.slot[0].reference;
      ret = rpivid_b_verify_black(&buffers.buffers, 0,
                                  &local.idr_luma_checked,
                                  &local.idr_chroma_checked);
      if (ret == 0 && (local.idr_luma_checked != 4096u ||
                       local.idr_chroma_checked != 2048u))
        {
          ret = -EUCLEAN;
        }
      if (ret == 0 && dpb.reorder_delay != 1u)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0)
        {
          uint8_t unused;

          if (bcm2711_rpivid_hevc_dpb_take_output(&dpb, &unused) !=
              -EAGAIN)
            {
              local.reordered = false;
              ret = -EUCLEAN;
            }
        }
    }
  if (runner.identity != NULL && !phase1.phase1.busy &&
      !phase2.phase2.busy)
    {
      cleanup = runner.state == BCM2711_RPIVID_JOB_FAULT ?
                bcm2711_rpivid_hevc_job_recover_close(&runner) :
                bcm2711_rpivid_hevc_job_close(&runner);
      if (ret == 0 && cleanup < 0)
        {
          ret = cleanup;
        }
    }

  if (ret == 0)
    {
      ret = rpivid_b_run_picture(&runner, &buffers.buffers, &phase1, &phase2,
                                 &dpb, &sps, &pps, &p, nals.p.data,
                                 &irq.irq,
                                 &local.p_commands);
    }
  if (ret == 0)
    {
      local.p_decoded = dpb.generation == 2u && dpb.slot[1].present &&
                        dpb.slot[1].reference &&
                        dpb.slot[1].pic_order_cnt == 2;
      local.phase2_writes = runner.phase2_plan.count;
      ret = rpivid_b_verify_black(&buffers.buffers, 1,
                                  &local.p_luma_checked,
                                  &local.p_chroma_checked);
      if (ret == 0 && (local.p_luma_checked != 4096u ||
                       local.p_chroma_checked != 2048u))
        {
          ret = -EUCLEAN;
        }
      if (ret == 0 &&
          bcm2711_rpivid_hevc_dpb_take_output(&dpb, &order[0]) != 0)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0)
        {
          uint8_t unused;

          if (bcm2711_rpivid_hevc_dpb_take_output(&dpb, &unused) !=
              -EAGAIN)
            {
              ret = -EUCLEAN;
            }
        }
    }
  if (runner.identity != NULL && !phase1.phase1.busy &&
      !phase2.phase2.busy)
    {
      cleanup = runner.state == BCM2711_RPIVID_JOB_FAULT ?
                bcm2711_rpivid_hevc_job_recover_close(&runner) :
                bcm2711_rpivid_hevc_job_close(&runner);
      if (ret == 0 && cleanup < 0)
        {
          ret = cleanup;
        }
    }

  if (ret == 0)
    {
      ret = rpivid_b_run_picture(&runner, &buffers.buffers, &phase1, &phase2,
                                 &dpb, &sps, &pps, &b, nals.b.data,
                                 &irq.irq,
                                 &local.b_commands);
    }
  if (ret == 0)
    {
      local.dpb_generation = dpb.generation;
      local.b_decoded = dpb.generation == 4u && dpb.slot[2].present &&
                        !dpb.slot[2].reference &&
                        dpb.slot[2].pic_order_cnt == 1;
      ret = rpivid_b_verify_black(&buffers.buffers, 2,
                                  &local.b_luma_checked,
                                  &local.b_chroma_checked);
      if (ret == 0)
        {
          ret = rpivid_b_verify_black(&buffers.buffers, 0,
                                      &local.idr_luma_checked,
                                      &local.idr_chroma_checked);
        }
      if (ret == 0)
        {
          ret = rpivid_b_verify_black(&buffers.buffers, 1,
                                      &local.p_luma_checked,
                                      &local.p_chroma_checked);
        }
      if (ret == 0 &&
          (local.b_luma_checked != 4096u ||
           local.b_chroma_checked != 2048u ||
           local.idr_luma_checked != 4096u ||
           local.idr_chroma_checked != 2048u ||
           local.p_luma_checked != 4096u ||
           local.p_chroma_checked != 2048u))
        {
          ret = -EUCLEAN;
        }
      if (ret == 0 &&
          bcm2711_rpivid_hevc_dpb_take_output(&dpb, &order[1]) != 0)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0)
        {
          uint8_t unused;

          if (bcm2711_rpivid_hevc_dpb_take_output(&dpb, &unused) !=
              -EAGAIN)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret == 0 &&
          bcm2711_rpivid_hevc_dpb_flush_output(&dpb, &order[2]) != 0)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0)
        {
          uint8_t unused;

          if (bcm2711_rpivid_hevc_dpb_flush_output(&dpb, &unused) !=
              -ENODATA)
            {
              ret = -EUCLEAN;
            }
        }
      local.reordered = ret == 0 && order[0] == 0u && order[1] == 2u &&
                        order[2] == 1u;
      if (!local.reordered && ret == 0)
        {
          ret = -EUCLEAN;
        }
    }
  if (runner.identity != NULL && !phase1.phase1.busy &&
      !phase2.phase2.busy)
    {
      cleanup = runner.state == BCM2711_RPIVID_JOB_FAULT ?
                bcm2711_rpivid_hevc_job_recover_close(&runner) :
                bcm2711_rpivid_hevc_job_close(&runner);
      if (ret == 0 && cleanup < 0)
        {
          ret = cleanup;
        }
    }

  unsafe = phase1.phase1.busy || phase2.phase2.busy;
  if (local.dpb_generation == 0)
    {
      local.dpb_generation = dpb.generation;
    }
  local.active1_dispatches = irq.irq.active1_dispatches;
  local.active2_dispatches = irq.irq.active2_dispatches;
  if (!unsafe && phase1.phase1.identity != NULL)
    {
      cleanup = raspi4b_rpivid_phase1_close(&phase1);
      if (cleanup < 0 && local.recovery_error == 0)
        {
          local.recovery_error = cleanup;
        }
    }
  if (!unsafe && phase2.phase2.identity != NULL)
    {
      cleanup = raspi4b_rpivid_phase2_close(&phase2);
      if (cleanup < 0 && local.recovery_error == 0)
        {
          local.recovery_error = cleanup;
        }
    }
  if (!unsafe)
    {
      raspi4b_rpivid_buffers_release(&buffers);
    }
  if (irq.irq.identity != NULL)
    {
      cleanup = irq.irq.fault ? raspi4b_rpivid_irq_recover_close(&irq) :
                                raspi4b_rpivid_irq_close(&irq);
      if (cleanup < 0 && local.recovery_error == 0)
        {
          local.recovery_error = cleanup;
        }
    }
  if (!unsafe && device.device.identity != NULL)
    {
      cleanup = device.device.fault ?
                raspi4b_rpivid_device_recover_close(&device) :
                raspi4b_rpivid_device_close(&device);
      if (cleanup < 0 && local.recovery_error == 0)
        {
          local.recovery_error = cleanup;
        }
    }
  if (local.watchdog_armed && !unsafe)
    {
      cleanup = bcm2835_pm_wdt_stop(&wdt);
      if (cleanup < 0 && local.recovery_error == 0)
        {
          local.recovery_error = cleanup;
        }
    }
  else if (local.watchdog_armed)
    {
      local.watchdog_left_armed = true;
    }
  local.restored = !unsafe && local.recovery_error == 0 &&
                   device.device.identity == NULL && irq.irq.identity == NULL;
  *result = local;
  if (ret == 0 && local.recovery_error < 0)
    {
      ret = local.recovery_error;
    }
  return ret;
}
