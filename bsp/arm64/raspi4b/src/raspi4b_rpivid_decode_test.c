/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_decode_test.c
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

static const uint8_t g_rpivid_x265_fixture[105] =
{
  0x00, 0x00, 0x00, 0x01, 0x46, 0x01, 0x10, 0x00, 0x00, 0x00, 0x01, 0x40,
  0x01, 0x0c, 0x01, 0xff, 0xff, 0x04, 0x08, 0x00, 0x00, 0x03, 0x00, 0x9f,
  0xa8, 0x00, 0x00, 0x03, 0x00, 0x00, 0x1e, 0xba, 0x02, 0x40, 0x00, 0x00,
  0x00, 0x01, 0x42, 0x01, 0x01, 0x04, 0x08, 0x00, 0x00, 0x03, 0x00, 0x9f,
  0xa8, 0x00, 0x00, 0x03, 0x00, 0x00, 0x1e, 0xa0, 0x20, 0x81, 0x05, 0x96,
  0xea, 0x49, 0x32, 0xbc, 0x05, 0xa0, 0x20, 0x00, 0x00, 0x03, 0x00, 0x20,
  0x00, 0x00, 0x03, 0x00, 0x21, 0x00, 0x00, 0x00, 0x01, 0x44, 0x01, 0xc1,
  0x72, 0xb0, 0x22, 0x40, 0x00, 0x00, 0x01, 0x28, 0x01, 0xaf, 0x78, 0xeb,
  0xae, 0xfb, 0xff, 0xfc, 0x5b, 0x65, 0x5f, 0x2d, 0x3c
};

static int rpivid_decode_nals(struct decode_nal_s *sps,
                              struct decode_nal_s *pps,
                              struct decode_nal_s *idr)
{
  const uint8_t *data = g_rpivid_x265_fixture;
  size_t size = sizeof(g_rpivid_x265_fixture);
  size_t starts[8];
  size_t prefix[8];
  size_t count = 0;
  size_t position = 0;

  while (position + 3u <= size)
    {
      if (data[position] == 0 && data[position + 1u] == 0 &&
          data[position + 2u] == 1)
        {
          if (count >= 8)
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
          if (count >= 8)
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
      unsigned int type = (data[starts[i]] >> 1) & 0x3fu;

      if (end <= starts[i])
        {
          return -EINVAL;
        }
      if (type == 33)
        {
          sps->data = data + starts[i];
          sps->size = end - starts[i];
        }
      else if (type == 34)
        {
          pps->data = data + starts[i];
          pps->size = end - starts[i];
        }
      else if (type == 19 || type == 20)
        {
          idr->data = data + starts[i];
          idr->size = end - starts[i];
        }
    }
  return sps->data != NULL && pps->data != NULL && idr->data != NULL ?
         0 : -ENODATA;
}

static int rpivid_decode_verify_black(const struct bcm2711_rpivid_buffers_s *ws,
                                      uint32_t *luma_checked,
                                      uint32_t *chroma_checked)
{
  const uint8_t *output = ws->output.cpu;
  uint32_t luma = 0;
  uint32_t chroma = 0;

  if (output == NULL || ws->output.size < 12288u)
    {
      return -EINVAL;
    }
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

int raspi4b_rpivid_decode_selftest(
  struct raspi4b_rpivid_decode_test_result_s *result)
{
  static struct raspi4b_rpivid_decode_test_result_s local;
  static struct raspi4b_rpivid_device_s device;
  static struct raspi4b_rpivid_irq_s irq;
  static struct raspi4b_rpivid_buffers_s buffers;
  struct bcm2711_rpivid_buffers_config_s buffer_config =
  {
    512, 4096, 4096, 4096, 12288, 256, 1
  };
  static struct raspi4b_rpivid_phase1_s phase1;
  static struct raspi4b_rpivid_phase2_s phase2;
  static struct bcm2711_rpivid_hevc_job_runner_s runner;
  static struct bcm2711_rpivid_hevc_sps_s sps;
  static struct bcm2711_rpivid_hevc_pps_s pps;
  static struct bcm2711_rpivid_hevc_slice_s slice;
  struct decode_nal_s sps_nal = { 0 };
  struct decode_nal_s pps_nal = { 0 };
  struct decode_nal_s idr_nal = { 0 };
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
      ret = rpivid_decode_nals(&sps_nal, &pps_nal, &idr_nal);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_sps_parse(sps_nal.data, sps_nal.size,
                                          &sps);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_pps_parse(pps_nal.data, pps_nal.size,
                                          &sps, &pps);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_slice_parse(idr_nal.data, idr_nal.size,
                                            &sps, &pps, &slice);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_job_prepare(
              &runner, &sps, &pps, &slice, idr_nal.data, 0, 96);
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
                              local.luma_checked == 4096u &&
                              local.chroma_checked == 2048u;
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
