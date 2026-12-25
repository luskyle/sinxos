/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_tile_decode_test.c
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
#include "raspi4b_rpivid_decode_test.h"
#include "raspi4b_rpivid_device.h"
#include "raspi4b_rpivid_irq.h"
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

static const uint8_t g_rpivid_x265_fixture[372] =
{
  0x00, 0x00, 0x00, 0x01, 0x40, 0x01, 0x0c, 0x02, 0xff, 0xff, 0x01, 0x60,
  0x00, 0x00, 0x03, 0x00, 0x80, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00,
  0x5a, 0x00, 0x00, 0x17, 0x02, 0x40, 0x00, 0x00, 0x00, 0x01, 0x42, 0x01,
  0x02, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0x80, 0x00, 0x00, 0x03, 0x00,
  0x00, 0x03, 0x00, 0x5a, 0x00, 0x00, 0xa0, 0x04, 0x02, 0x01, 0x01, 0x71,
  0x79, 0x24, 0xca, 0x20, 0x10, 0x00, 0x00, 0x03, 0x00, 0x10, 0x00, 0x00,
  0x03, 0x01, 0x90, 0x80, 0x00, 0x00, 0x00, 0x01, 0x44, 0x01, 0xc0, 0x71,
  0x84, 0x94, 0x99, 0x20, 0x00, 0x00, 0x01, 0x4e, 0x01, 0x05, 0x9e, 0x32,
  0xfe, 0x46, 0x6c, 0x98, 0x41, 0x42, 0x69, 0xae, 0x35, 0x6a, 0x91, 0x54,
  0x9e, 0xf3, 0xf1, 0x4b, 0x76, 0x61, 0x7a, 0x61, 0x61, 0x72, 0x20, 0x48,
  0x45, 0x56, 0x43, 0x20, 0x45, 0x6e, 0x63, 0x6f, 0x64, 0x65, 0x72, 0x20,
  0x76, 0x2e, 0x20, 0x32, 0x2e, 0x33, 0x2e, 0x32, 0x20, 0x2d, 0x20, 0x43,
  0x6f, 0x70, 0x79, 0x6c, 0x65, 0x66, 0x74, 0x20, 0x32, 0x30, 0x31, 0x32,
  0x2d, 0x32, 0x30, 0x32, 0x36, 0x20, 0x2d, 0x20, 0x68, 0x74, 0x74, 0x70,
  0x73, 0x3a, 0x2f, 0x2f, 0x75, 0x6c, 0x74, 0x72, 0x61, 0x76, 0x69, 0x64,
  0x65, 0x6f, 0x2e, 0x66, 0x69, 0x2f, 0x20, 0x2d, 0x20, 0x6f, 0x70, 0x74,
  0x69, 0x6f, 0x6e, 0x73, 0x3a, 0x20, 0x35, 0x31, 0x32, 0x78, 0x32, 0x35,
  0x36, 0x20, 0x64, 0x65, 0x62, 0x6c, 0x6f, 0x63, 0x6b, 0x3d, 0x31, 0x3a,
  0x30, 0x3a, 0x30, 0x20, 0x73, 0x61, 0x6f, 0x3d, 0x33, 0x20, 0x69, 0x6e,
  0x74, 0x72, 0x61, 0x5f, 0x70, 0x65, 0x72, 0x69, 0x6f, 0x64, 0x3d, 0x31,
  0x20, 0x71, 0x70, 0x3d, 0x32, 0x32, 0x20, 0x72, 0x65, 0x66, 0x3d, 0x34,
  0x00, 0x80, 0x00, 0x00, 0x01, 0x26, 0x01, 0xaf, 0x13, 0x80, 0xf7, 0xf5,
  0x7f, 0xfc, 0x8a, 0x0f, 0x97, 0xf8, 0x84, 0x55, 0x28, 0x07, 0xaf, 0x7e,
  0xbc, 0xc0, 0x00, 0x00, 0x01, 0x26, 0x01, 0x24, 0x78, 0x9c, 0xf7, 0xf5,
  0x7f, 0xfc, 0x8a, 0x0f, 0x97, 0xf8, 0x84, 0x55, 0x28, 0x07, 0xaf, 0x7e,
  0xbc, 0xc0, 0x00, 0x00, 0x01, 0x26, 0x01, 0x30, 0x78, 0x9c, 0xf7, 0xf5,
  0x7f, 0xfc, 0x8a, 0x0f, 0x97, 0xf8, 0x84, 0x55, 0x28, 0x07, 0xaf, 0x7e,
  0xbc, 0xc0, 0x00, 0x00, 0x01, 0x26, 0x01, 0x34, 0x78, 0x9c, 0xf7, 0xf5,
  0x7f, 0xfc, 0x8a, 0x0f, 0x97, 0xf8, 0x84, 0x55, 0x28, 0x07, 0xaf, 0x7e,
  0xbc, 0xc0, 0x00, 0x00, 0x01, 0x50, 0x01, 0x84, 0x0d, 0x02, 0x00, 0xff,
  0x00, 0x00, 0x03, 0x00, 0x3f, 0xc0, 0x00, 0x00, 0x3f, 0xc0, 0x00, 0x80,
};

struct decode_nals_s
{
  struct decode_nal_s sps;
  struct decode_nal_s pps;
  struct decode_nal_s idr[4];
  size_t count;
};

static int rpivid_decode_nals(struct decode_nals_s *out)
{
  const uint8_t *data = g_rpivid_x265_fixture;
  size_t size = sizeof(g_rpivid_x265_fixture);
  size_t starts[16];
  size_t prefix[16];
  size_t count = 0;
  size_t position = 0;

  memset(out, 0, sizeof(*out));
  while (position + 3u <= size)
    {
      if (data[position] == 0 && data[position + 1u] == 0 &&
          data[position + 2u] == 1)
        {
          if (count >= 16u)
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
          if (count >= 16u)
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
  for (size_t i = 0; i < count; i++)
    {
      size_t end = i + 1u < count ? starts[i + 1u] - prefix[i + 1u] : size;
      unsigned int type;
      size_t bytes;

      if (end <= starts[i])
        {
          return -EINVAL;
        }
      bytes = end - starts[i];
      type = (data[starts[i]] >> 1) & 0x3fu;
      if (type == 33)
        {
          out->sps.data = data + starts[i];
          out->sps.size = bytes;
        }
      else if (type == 34)
        {
          out->pps.data = data + starts[i];
          out->pps.size = bytes;
        }
      else if (type == 19 || type == 20)
        {
          if (out->count >= 4u)
            {
              return -EOVERFLOW;
            }
          out->idr[out->count].data = data + starts[i];
          out->idr[out->count++].size = bytes;
        }
    }
  return out->sps.data != NULL && out->pps.data != NULL &&
         out->count == 4u ? 0 : -ENODATA;
}

static int rpivid_decode_verify_black(const struct bcm2711_rpivid_buffers_s *ws,
                                      uint32_t *luma_checked,
                                      uint32_t *chroma_checked)
{
  const uint8_t *output = ws->output.cpu;
  uint32_t luma = 0;
  uint32_t chroma = 0;

  if (output == NULL || ws->output.size < 49152u)
    {
      return -EINVAL;
    }
  for (unsigned int y = 0; y < 256u; y++)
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
  for (unsigned int y = 0; y < 128u; y++)
    {
      for (unsigned int x = 0; x < 64u; x++)
        {
          if (output[32768u + y * 128u + x] != 128u)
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

int raspi4b_rpivid_tile_decode_selftest(
  struct raspi4b_rpivid_decode_test_result_s *result)
{
  static struct raspi4b_rpivid_decode_test_result_s local;
  static struct raspi4b_rpivid_device_s device;
  static struct raspi4b_rpivid_irq_s irq;
  static struct raspi4b_rpivid_buffers_s buffers;
  struct bcm2711_rpivid_buffers_config_s buffer_config =
  {
    2048, 4096, 4096, 4096, 196608, 4096, 1
  };
  static struct raspi4b_rpivid_phase1_s phase1;
  static struct raspi4b_rpivid_phase2_s phase2;
  static struct bcm2711_rpivid_hevc_job_runner_s runner;
  static struct bcm2711_rpivid_hevc_sps_s sps;
  static struct bcm2711_rpivid_hevc_pps_s pps;
  static struct bcm2711_rpivid_hevc_slice_s slices[4];
  static struct bcm2711_rpivid_hevc_slice_packet_s packets[4];
  static struct decode_nals_s nals;
  static struct bcm2835_pm_wdt_s wdt;
  bool unsafe = false;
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
      ret = bcm2711_rpivid_hevc_job_initialize(
              &runner, &buffers.buffers, &phase1.phase1, &phase2.phase2);
    }
  if (ret == 0)
    {
      ret = rpivid_decode_nals(&nals);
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
      for (unsigned int i = 0; i < 4u; i++)
        {
          ret = bcm2711_rpivid_hevc_slice_parse(
                  nals.idr[i].data, nals.idr[i].size, &sps, &pps,
                  &slices[i]);
          if (ret < 0)
            {
              break;
            }
          packets[i].slice = &slices[i];
          packets[i].nal = nals.idr[i].data;
          packets[i].dma_address = 0;
        }
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_job_prepare_picture(
              &runner, &sps, &pps, packets, 4u, 384);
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
      ret = bcm2711_rpivid_hevc_job_submit(&runner, &irq.irq);
    }
  if (ret == 0)
    {
      unsigned int attempt;

      for (attempt = 0; attempt < RPIVID_POLL_COUNT; attempt++)
        {
          ret = bcm2711_rpivid_hevc_job_poll(&runner);
          if (ret != -EAGAIN)
            {
              break;
            }
          up_udelay(RPIVID_POLL_US);
        }
      if (ret == -EAGAIN)
        {
          ret = bcm2711_rpivid_hevc_job_timeout(&runner);
        }
      else if (ret == 1)
        {
          ret = 0;
        }
    }

  if (runner.identity != NULL)
    {
      local.commands = runner.command.count;
      local.phase2_writes = runner.phase2_plan.count;
      local.active1_dispatches = irq.irq.active1_dispatches;
      local.active2_dispatches = irq.irq.active2_dispatches;
      unsafe = runner.phase1->busy || runner.phase2->busy;
    }
  if (ret == 0)
    {
      ret = rpivid_decode_verify_black(&buffers.buffers,
                                       &local.luma_checked,
                                       &local.chroma_checked);
      local.decoded = ret == 0;
      local.pixels_verified = ret == 0 &&
                              local.luma_checked == 16384u &&
                              local.chroma_checked == 8192u;
    }

  if (runner.identity != NULL && !unsafe)
    {
      cleanup = runner.state == BCM2711_RPIVID_JOB_FAULT ?
                bcm2711_rpivid_hevc_job_recover_close(&runner) :
                bcm2711_rpivid_hevc_job_close(&runner);
      if (cleanup < 0)
        {
          local.recovery_error = cleanup;
        }
    }
  if (!unsafe && phase1.phase1.identity != NULL)
    {
      cleanup = raspi4b_rpivid_phase1_close(&phase1);
      if (cleanup < 0 && local.recovery_error == 0)
        local.recovery_error = cleanup;
    }
  if (!unsafe && phase2.phase2.identity != NULL)
    {
      cleanup = raspi4b_rpivid_phase2_close(&phase2);
      if (cleanup < 0 && local.recovery_error == 0)
        local.recovery_error = cleanup;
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
        local.recovery_error = cleanup;
    }
  if (!unsafe && device.device.identity != NULL)
    {
      cleanup = device.device.fault ?
                raspi4b_rpivid_device_recover_close(&device) :
                raspi4b_rpivid_device_close(&device);
      if (cleanup < 0 && local.recovery_error == 0)
        local.recovery_error = cleanup;
    }

  if (local.watchdog_armed && !unsafe)
    {
      cleanup = bcm2835_pm_wdt_stop(&wdt);
      if (cleanup < 0 && local.recovery_error == 0)
        local.recovery_error = cleanup;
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
