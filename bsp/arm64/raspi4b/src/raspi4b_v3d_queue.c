/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_queue.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "drivers/clock/firmware_clock.h"
#include "drivers/power/raspi_firmware_power.h"

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_v3d_device.h"
#include "raspi4b_v3d_queue.h"

#define V3D_CORE0_BASE       (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x00c04000))
#define V3D_CLE_CT0QTS       0x15cu
#define V3D_CLE_CT0QBA       0x160u
#define V3D_CLE_CT1QBA       0x164u
#define V3D_CLE_CT0QEA       0x168u
#define V3D_CLE_CT1QEA       0x16cu
#define V3D_CLE_CT0QMA       0x170u
#define V3D_CLE_CT0QMS       0x174u
#define V3D_TFU_FIRST        0x408u
#define V3D_TFU_LAST         0x430u
#define V3D_CSD_CFG0         0x904u
#define V3D_CSD_CFG6         0x91cu

/* V3D 4.2 command-list packet opcodes from the public Mesa cle XML:
 * NOP is code 1 and End of Rendering is code 13. Both are one-byte packets
 * with no payload. Independent Apache-2.0 diagnostic encoding. */
#define V3D_PACKET_NOP               UINT8_C(0x01)
#define V3D_PACKET_END_OF_RENDERING  UINT8_C(0x0d)
#define V3D_TFU_TEX_FORMAT_R32F      29u
#define V3D_TFU_IOA_FORMAT_LINEARTILE (3u << 3)
#define V3D_QUEUE_TFU_WORDS          16u
#define V3D_QUEUE_CSD_SHADER_OFFSET  UINT32_C(128)
#define V3D_QUEUE_CSD_CFG5_FLAGS     ((UINT32_C(1) << 2) | (UINT32_C(1) << 1))

/* V3D 4.2 QPU no-op with a THRSW signal. Public Mesa qpu_pack encodes
 * add/mul NOP at bits 24/58, signal 1 at bit53, and mul-B mux 4 at bit21. */
#define V3D_QPU_NOP_THRSW_LOW  UINT32_C(0xbb800000)
#define V3D_QPU_NOP_THRSW_HIGH UINT32_C(0x3c200000)

#ifdef CONFIG_RASPI4B_V3D_QUEUE_SELFTEST
static uint32_t g_v3d_queue_table[BCM2711_V3D_MMU_TABLE_ENTRIES]
  __attribute__((aligned(BCM2711_V3D_MMU_PAGE_SIZE)));
static uint32_t g_v3d_queue_scratch[BCM2711_V3D_MMU_PAGE_SIZE /
                                    sizeof(uint32_t)]
  __attribute__((aligned(BCM2711_V3D_MMU_PAGE_SIZE)));
static uint8_t g_v3d_queue_job[BCM2711_V3D_MMU_PAGE_SIZE]
  __attribute__((aligned(BCM2711_V3D_MMU_PAGE_SIZE)));
static uint32_t g_v3d_queue_tfu_output[BCM2711_V3D_MMU_PAGE_SIZE /
                                       sizeof(uint32_t)]
  __attribute__((aligned(BCM2711_V3D_MMU_PAGE_SIZE)));
#endif

static bool v3d_queue_address(uintptr_t address)
{
  uint32_t offset;

  if (address < V3D_CORE0_BASE ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      (address & 3u) != 0)
    {
      return false;
    }
  offset = (uint32_t)(address - V3D_CORE0_BASE);
  if (offset >= V3D_TFU_FIRST && offset <= V3D_TFU_LAST)
    {
      return true;
    }
  return offset == V3D_CLE_CT0QTS || offset == V3D_CLE_CT0QBA ||
         offset == V3D_CLE_CT1QBA || offset == V3D_CLE_CT0QEA ||
         offset == V3D_CLE_CT1QEA || offset == V3D_CLE_CT0QMA ||
         offset == V3D_CLE_CT0QMS ||
         (offset >= V3D_CSD_CFG0 && offset <= V3D_CSD_CFG6);
}

static int v3d_queue_native_write32(void *context, uintptr_t address,
                                    uint32_t value)
{
  (void)context;
  if (!v3d_queue_address(address))
    {
      return -EINVAL;
    }
  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static void v3d_queue_native_delay(void *context, unsigned int microseconds)
{
  (void)context;
  if (microseconds != 0)
    {
      up_udelay(microseconds);
    }
}

static int v3d_queue_native_clean(void *context)
{
  struct raspi4b_v3d_queue_s *session = context;

  if (session == NULL || session->cache == NULL)
    {
      return -EINVAL;
    }
  return raspi4b_v3d_cache_clean(session->cache);
}

static int v3d_queue_native_invalidate(void *context)
{
  struct raspi4b_v3d_queue_s *session = context;

  if (session == NULL || session->cache == NULL)
    {
      return -EINVAL;
    }
  return raspi4b_v3d_cache_invalidate(session->cache);
}

static const struct bcm2711_v3d_queue_ops_s g_v3d_queue_ops =
{
  .write32 = v3d_queue_native_write32,
  .delay_us = v3d_queue_native_delay,
  .invalidate_caches = v3d_queue_native_invalidate,
  .clean_caches = v3d_queue_native_clean
};

static int v3d_queue_precondition(void)
{
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s clock;
  bool on = false;
  bool exists = false;
  bool enabled = false;
  int ret;

  power = raspi4b_pm_firmware_power();
  if (power == NULL)
    {
      return -ENODEV;
    }
  ret = raspi_firmware_power_get_state(power, RASPI4B_V3D_POWER_DOMAIN,
                                       &on, &exists);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (!exists)
    {
      return -ENODEV;
    }
  if (!on)
    {
      return -EAGAIN;
    }
  ret = raspi4b_clock_firmware_provider(&clock);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_get_state(&clock, RASPI4B_V3D_CLOCK_ID, &enabled);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  return enabled ? 0 : -EAGAIN;
}

int raspi4b_v3d_queue_initialize(struct raspi4b_v3d_queue_s *session,
                                 struct raspi4b_v3d_mmu_s *mmu,
                                 struct raspi4b_v3d_irq_s *irq,
                                 struct raspi4b_v3d_cache_s *cache)
{
  struct raspi4b_v3d_resources_s resources;
  int ret;

  if (session == NULL || mmu == NULL || irq == NULL || cache == NULL ||
      mmu->mmu.identity != &mmu->mmu ||
      irq->irq.identity != &irq->irq ||
      cache->cache.identity != &cache->cache)
    {
      return -EINVAL;
    }
  if (session->queue.identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_v3d_resources_discover(fdt_get(), fdt_get_size(),
                                       &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (resources.core_base != V3D_CORE0_BASE)
    {
      return -EINVAL;
    }
  ret = v3d_queue_precondition();
  if (ret < 0)
    {
      return ret;
    }

  memset(session, 0, sizeof(*session));
  session->cache = cache;
  ret = bcm2711_v3d_queue_initialize(&session->queue, &g_v3d_queue_ops,
                                     session, resources.core_base,
                                     &mmu->mmu, &irq->irq);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_queue_submit(
  struct raspi4b_v3d_queue_s *session,
  const struct bcm2711_v3d_queue_submit_s *submit)
{
  return bcm2711_v3d_queue_submit(session == NULL ? NULL : &session->queue,
                                  submit);
}

int raspi4b_v3d_queue_wait(struct raspi4b_v3d_queue_s *session,
                           unsigned int timeout_us)
{
  return bcm2711_v3d_queue_wait(session == NULL ? NULL : &session->queue,
                                timeout_us);
}

int raspi4b_v3d_queue_acknowledge_reset(
  struct raspi4b_v3d_queue_s *session)
{
  return bcm2711_v3d_queue_acknowledge_reset(session == NULL ? NULL :
                                             &session->queue);
}

int raspi4b_v3d_queue_close(struct raspi4b_v3d_queue_s *session)
{
  int ret = bcm2711_v3d_queue_close(session == NULL ? NULL :
                                    &session->queue);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_queue_recover_close(struct raspi4b_v3d_queue_s *session)
{
  int ret = bcm2711_v3d_queue_recover_close(session == NULL ? NULL :
                                            &session->queue);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

#ifdef CONFIG_RASPI4B_V3D_QUEUE_SELFTEST
static void v3d_queue_prepare_job(void)
{
  uintptr_t start;

  memset(g_v3d_queue_job, V3D_PACKET_NOP, sizeof(g_v3d_queue_job));
  g_v3d_queue_job[0] = V3D_PACKET_NOP;
  g_v3d_queue_job[1] = V3D_PACKET_NOP;
  g_v3d_queue_job[2] = V3D_PACKET_NOP;
  g_v3d_queue_job[3] = V3D_PACKET_END_OF_RENDERING;
  start = (uintptr_t)g_v3d_queue_job;
  up_clean_dcache(start, start + sizeof(g_v3d_queue_job));
  ARM64_DSB();
}

static void v3d_queue_prepare_tfu(void)
{
  volatile uint32_t *input = (volatile uint32_t *)g_v3d_queue_job;
  uintptr_t input_start = (uintptr_t)g_v3d_queue_job;
  uintptr_t output_start = (uintptr_t)g_v3d_queue_tfu_output;
  unsigned int i;

  for (i = 0; i < V3D_QUEUE_TFU_WORDS; i++)
    {
      input[i] = UINT32_C(0x3f000000) + i * UINT32_C(0x1000);
    }
  memset(g_v3d_queue_tfu_output, 0, sizeof(g_v3d_queue_tfu_output));
  up_clean_dcache(input_start, input_start + V3D_QUEUE_TFU_WORDS * 4u);
  up_clean_dcache(output_start, output_start + sizeof(g_v3d_queue_tfu_output));
  up_invalidate_dcache(output_start,
                       output_start + sizeof(g_v3d_queue_tfu_output));
  ARM64_DSB();
}

static void v3d_queue_prepare_csd(void)
{
  volatile uint32_t *shader =
    (volatile uint32_t *)(g_v3d_queue_job + V3D_QUEUE_CSD_SHADER_OFFSET);
  uintptr_t start = (uintptr_t)g_v3d_queue_job;

  shader[0] = V3D_QPU_NOP_THRSW_LOW;
  shader[1] = V3D_QPU_NOP_THRSW_HIGH;
  up_clean_dcache(start, start + sizeof(g_v3d_queue_job));
  ARM64_DSB();
}
#endif

int raspi4b_v3d_queue_selftest(
  struct raspi4b_v3d_queue_test_result_s *result)
{
#ifdef CONFIG_RASPI4B_V3D_QUEUE_SELFTEST
  struct raspi4b_v3d_queue_test_result_s local;
  struct raspi4b_v3d_device_s device;
  struct raspi4b_v3d_irq_s irq;
  struct raspi4b_v3d_mmu_s mmu;
  struct raspi4b_v3d_cache_s cache;
  struct raspi4b_v3d_queue_s queue;
  struct bcm2711_v3d_queue_submit_s submit;
  uint64_t table_phys;
  uint64_t scratch_phys;
  uint64_t job_phys;
  uint64_t tfu_output_phys;
  int recovery = 0;
  int ret;
  bool reset_attempted = false;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&device, 0, sizeof(device));
  memset(&irq, 0, sizeof(irq));
  memset(&mmu, 0, sizeof(mmu));
  memset(&cache, 0, sizeof(cache));
  memset(&queue, 0, sizeof(queue));
  table_phys = (uint64_t)(uintptr_t)g_v3d_queue_table;
  scratch_phys = (uint64_t)(uintptr_t)g_v3d_queue_scratch;
  job_phys = (uint64_t)(uintptr_t)g_v3d_queue_job;
  tfu_output_phys = (uint64_t)(uintptr_t)g_v3d_queue_tfu_output;

  ret = raspi4b_v3d_device_initialize(&device);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_v3d_device_start(&device);
  if (ret == 0)
    {
      ret = raspi4b_v3d_irq_initialize(&irq);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_irq_start(&irq);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_cache_initialize(&cache);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_cache_start(&cache);
    }
  if (ret == 0)
    {
      memset(g_v3d_queue_table, 0, sizeof(g_v3d_queue_table));
      memset(g_v3d_queue_scratch, 0, sizeof(g_v3d_queue_scratch));
      v3d_queue_prepare_job();
      ret = raspi4b_v3d_mmu_initialize(&mmu, g_v3d_queue_table, table_phys,
                                       g_v3d_queue_scratch, scratch_phys);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_map(&mmu, 1u, job_phys, 1u, false);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_map(&mmu, 2u, tfu_output_phys, 1u, true);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_start(&mmu);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_queue_initialize(&queue, &mmu, &irq, &cache);
    }
  if (ret == 0)
    {
      memset(&submit, 0, sizeof(submit));
      submit.kind = BCM2711_V3D_QUEUE_RENDER;
      submit.start = BCM2711_V3D_MMU_PAGE_SIZE;
      submit.end = submit.start + 4u;
      local.start = submit.start;
      local.end = submit.end;
      ret = raspi4b_v3d_queue_submit(&queue, &submit);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_queue_wait(&queue, 1000000u);
    }
  if (ret == 0)
    {
      v3d_queue_prepare_tfu();
      memset(&submit, 0, sizeof(submit));
      submit.kind = BCM2711_V3D_QUEUE_TFU;
      submit.args.tfu.icfg = V3D_TFU_TEX_FORMAT_R32F << 9;
      submit.args.tfu.iia = BCM2711_V3D_MMU_PAGE_SIZE;
      submit.args.tfu.iia_bytes = V3D_QUEUE_TFU_WORDS * 4u;
      submit.args.tfu.iis = 4u;
      submit.args.tfu.ioa = 2u * BCM2711_V3D_MMU_PAGE_SIZE |
                            V3D_TFU_IOA_FORMAT_LINEARTILE;
      submit.args.tfu.ioa_bytes = V3D_QUEUE_TFU_WORDS * 4u;
      submit.args.tfu.ios = (4u << 16) | 4u;
      ret = raspi4b_v3d_queue_submit(&queue, &submit);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_queue_wait(&queue, 1000000u);
    }
  if (ret == 0)
    {
      const volatile uint32_t *output =
        (const volatile uint32_t *)g_v3d_queue_tfu_output;
      uintptr_t output_start = (uintptr_t)g_v3d_queue_tfu_output;
      unsigned int i;

      up_invalidate_dcache(output_start,
                           output_start + sizeof(g_v3d_queue_tfu_output));
      ARM64_DSB();
      local.tfu_words = V3D_QUEUE_TFU_WORDS;
      for (i = 0; i < V3D_QUEUE_TFU_WORDS; i++)
        {
          if (output[i] !=
              UINT32_C(0x3f000000) + i * UINT32_C(0x1000))
            {
              ret = -EUCLEAN;
              break;
            }
        }
      local.tfu_verified = ret == 0;
    }
  if (ret == 0)
    {
      v3d_queue_prepare_csd();
      memset(&submit, 0, sizeof(submit));
      submit.kind = BCM2711_V3D_QUEUE_CSD;
      submit.args.csd.cfg[0] = 1u << 16;
      submit.args.csd.cfg[1] = 1u << 16;
      submit.args.csd.cfg[2] = 1u << 16;
      submit.args.csd.cfg[3] = (1u << 8) | 1u;
      submit.args.csd.cfg[4] = 0;
      submit.args.csd.cfg[5] =
        (BCM2711_V3D_MMU_PAGE_SIZE + V3D_QUEUE_CSD_SHADER_OFFSET) |
        V3D_QUEUE_CSD_CFG5_FLAGS;
      submit.args.csd.cfg[6] = BCM2711_V3D_MMU_PAGE_SIZE;
      submit.args.csd.shader_bytes = 8u;
      submit.args.csd.uniforms_bytes = 4u;
      ret = raspi4b_v3d_queue_submit(&queue, &submit);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_queue_wait(&queue, 1000000u);
      local.csd_verified = ret == 0;
    }
  if (queue.queue.identity != NULL)
    {
      local.submitted = queue.queue.submitted;
      local.completed = queue.queue.completed;
      local.completion_observed = queue.queue.completion_observed;
      local.timeouts = queue.queue.timeouts;
    }
  if (irq.irq.identity != NULL)
    {
      local.irq_dispatches = irq.irq.dispatches;
    }
  if (cache.cache.identity != NULL)
    {
      local.cache_invalidations = cache.cache.invalidations;
      local.cache_cleans = cache.cache.cleans;
    }

  /* A latched queue failure may still leave the GPU active. Disable and mask
   * IRQ106 first, execute a verified GRAFX/ASB reset, then acknowledge the
   * queue before restoring the now-reset MMU and device snapshots. */
  if (queue.queue.identity != NULL && queue.queue.fault)
    {
      if (irq.irq.identity != NULL)
        {
          recovery = raspi4b_v3d_irq_recover_close(&irq);
          if (recovery < 0)
            {
              local.recovery_error = recovery;
            }
        }
      recovery = raspi4b_v3d_reset_execute(&device.reset);
      reset_attempted = true;
      if (recovery == 0)
        {
          recovery = raspi4b_v3d_queue_acknowledge_reset(&queue);
          if (recovery == 0)
            {
              recovery = raspi4b_v3d_queue_recover_close(&queue);
            }
          if (recovery < 0 && local.recovery_error == 0)
            {
              local.recovery_error = recovery;
            }
          if (mmu.mmu.identity != NULL)
            {
              recovery = raspi4b_v3d_mmu_recover_close(&mmu);
              if (recovery < 0 && local.recovery_error == 0)
                {
                  local.recovery_error = recovery;
                }
            }
          if (cache.cache.identity != NULL)
            {
              recovery = raspi4b_v3d_cache_recover_close(&cache);
              if (recovery < 0 && local.recovery_error == 0)
                {
                  local.recovery_error = recovery;
                }
            }
        }
      else if (local.recovery_error == 0)
        {
          local.recovery_error = recovery;
        }
    }
  else
    {
      if (queue.queue.identity != NULL)
        {
          recovery = raspi4b_v3d_queue_close(&queue);
          if (recovery < 0 && local.recovery_error == 0)
            {
              local.recovery_error = recovery;
            }
        }
      if (mmu.mmu.identity != NULL)
        {
          recovery = mmu.mmu.fault ?
                       raspi4b_v3d_mmu_recover_close(&mmu) :
                       raspi4b_v3d_mmu_close(&mmu);
          if (recovery < 0 && local.recovery_error == 0)
            {
              local.recovery_error = recovery;
            }
        }
      if (irq.irq.identity != NULL)
        {
          recovery = irq.irq.fault ?
                       raspi4b_v3d_irq_recover_close(&irq) :
                       raspi4b_v3d_irq_close(&irq);
          if (recovery < 0 && local.recovery_error == 0)
            {
              local.recovery_error = recovery;
            }
        }
      if (cache.cache.identity != NULL)
        {
          recovery = cache.cache.fault ?
                       raspi4b_v3d_cache_recover_close(&cache) :
                       raspi4b_v3d_cache_close(&cache);
          if (recovery < 0 && local.recovery_error == 0)
            {
              local.recovery_error = recovery;
            }
        }
    }

  if (device.device.identity != NULL)
    {
      recovery = reset_attempted ?
                   raspi4b_v3d_device_recover_close(&device) :
                   (device.device.fault ?
                    raspi4b_v3d_device_recover_close(&device) :
                    raspi4b_v3d_device_close(&device));
      if (recovery < 0 && local.recovery_error == 0)
        {
          local.recovery_error = recovery;
        }
    }
  local.restored = local.recovery_error == 0 &&
                   queue.queue.identity == NULL &&
                   mmu.mmu.identity == NULL && irq.irq.identity == NULL &&
                   cache.cache.identity == NULL &&
                   device.device.identity == NULL;
  if (ret == 0 && local.recovery_error < 0)
    {
      ret = local.recovery_error;
    }
  *result = local;
  return ret;
#else
  (void)result;
  return -ENOSYS;
#endif
}
