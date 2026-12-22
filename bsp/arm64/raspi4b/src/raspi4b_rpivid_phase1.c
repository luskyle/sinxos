/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_phase1.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_rpivid_phase1.h"
#include "raspi4b_rpivid_resources.h"

static bool rpivid_phase1_native_address(uintptr_t address, bool write)
{
  uint32_t offset;

  if (address < RASPI4B_RPIVID_HEVC_ADDRESS ||
      address < CONFIG_DEVICEIO_BASEADDR ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      address - CONFIG_DEVICEIO_BASEADDR >
        CONFIG_DEVICEIO_SIZE - sizeof(uint32_t) || (address & 3u) != 0)
    {
      return false;
    }
  offset = (uint32_t)(address - RASPI4B_RPIVID_HEVC_ADDRESS);
  if (write)
    {
      return offset == BCM2711_RPIVID_PHASE1_PUWBASE ||
             offset == BCM2711_RPIVID_PHASE1_PUWSTRIDE ||
             offset == BCM2711_RPIVID_PHASE1_COEFFWBASE ||
             offset == BCM2711_RPIVID_PHASE1_COEFFWSTRIDE ||
             offset == BCM2711_RPIVID_PHASE1_CFBASE ||
             offset == BCM2711_RPIVID_PHASE1_CFNUM;
    }
  return offset == BCM2711_RPIVID_PHASE1_CFSTATUS ||
         offset == BCM2711_RPIVID_PHASE1_CFNUM ||
         offset == BCM2711_RPIVID_PHASE1_STATUS;
}

static int rpivid_phase1_native_write32(void *context, uintptr_t address,
                                        uint32_t value)
{
  (void)context;
  if (!rpivid_phase1_native_address(address, true))
    {
      return -EINVAL;
    }
  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static int rpivid_phase1_native_read32(void *context, uintptr_t address,
                                       uint32_t *value)
{
  uint32_t observed;

  (void)context;
  if (value == NULL || !rpivid_phase1_native_address(address, false))
    {
      return -EINVAL;
    }
  observed = getreg32(address);
  if (observed == UINT32_MAX)
    {
      return -EIO;
    }
  *value = observed;
  return 0;
}

static const struct bcm2711_rpivid_phase1_ops_s g_rpivid_phase1_ops =
{
  .write32 = rpivid_phase1_native_write32,
  .read32 = rpivid_phase1_native_read32
};

int raspi4b_rpivid_phase1_initialize(
  struct raspi4b_rpivid_phase1_s *session)
{
  struct raspi4b_rpivid_resources_s resources;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->phase1.identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_rpivid_resources_discover(fdt_get(), fdt_get_size(),
                                          &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (resources.hevc_base != RASPI4B_RPIVID_HEVC_ADDRESS)
    {
      return -EINVAL;
    }
  return bcm2711_rpivid_phase1_initialize(&session->phase1,
                                          &g_rpivid_phase1_ops, NULL,
                                          resources.hevc_base);
}

int raspi4b_rpivid_phase1_start(
  struct raspi4b_rpivid_phase1_s *session,
  const struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_irq_s *irq,
  const struct bcm2711_rpivid_phase1_scratch_s *scratch)
{
  return bcm2711_rpivid_phase1_start(session == NULL ? NULL :
                                     &session->phase1,
                                     command, irq, scratch);
}

int raspi4b_rpivid_phase1_poll(struct raspi4b_rpivid_phase1_s *session)
{
  return bcm2711_rpivid_phase1_poll(session == NULL ? NULL :
                                    &session->phase1);
}

int raspi4b_rpivid_phase1_timeout(struct raspi4b_rpivid_phase1_s *session)
{
  return bcm2711_rpivid_phase1_timeout(session == NULL ? NULL :
                                       &session->phase1);
}

int raspi4b_rpivid_phase1_finish(struct raspi4b_rpivid_phase1_s *session)
{
  return bcm2711_rpivid_phase1_finish(session == NULL ? NULL :
                                      &session->phase1);
}

int raspi4b_rpivid_phase1_close(struct raspi4b_rpivid_phase1_s *session)
{
  int ret = bcm2711_rpivid_phase1_close(session == NULL ? NULL :
                                        &session->phase1);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_phase1_recover_close(
  struct raspi4b_rpivid_phase1_s *session)
{
  int ret = bcm2711_rpivid_phase1_recover_close(session == NULL ? NULL :
                                                &session->phase1);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}
