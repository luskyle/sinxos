/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_phase2.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_rpivid_phase2.h"
#include "raspi4b_rpivid_resources.h"

static bool rpivid_phase2_native_address(uintptr_t address)
{
  uint32_t offset;

  if (address < RASPI4B_RPIVID_HEVC_ADDRESS ||
      address < CONFIG_DEVICEIO_BASEADDR ||
      address - CONFIG_DEVICEIO_BASEADDR >=
        CONFIG_DEVICEIO_SIZE - sizeof(uint32_t) || (address & 3u) != 0)
    {
      return false;
    }
  offset = (uint32_t)(address - RASPI4B_RPIVID_HEVC_ADDRESS);
  if (offset >= 0x9000u && offset <= 0x93fcu)
    {
      return true;
    }
  switch (offset)
    {
    case 0x8000u: case 0x8004u: case 0x8008u: case 0x800cu:
    case 0x8010u: case 0x8014u: case 0x8018u: case 0x801cu:
    case 0x8020u: case 0x8024u: case 0x802cu: case 0x8030u:
    case 0x8034u: case 0x8038u: case 0x803cu: case 0x8040u:
      return true;
    default:
      return false;
    }
}

static int rpivid_phase2_native_write32(void *context, uintptr_t address,
                                        uint32_t value)
{
  (void)context;
  if (!rpivid_phase2_native_address(address))
    {
      return -EINVAL;
    }
  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static const struct bcm2711_rpivid_phase2_ops_s g_rpivid_phase2_ops =
{
  .write32 = rpivid_phase2_native_write32
};

int raspi4b_rpivid_phase2_initialize(struct raspi4b_rpivid_phase2_s *session)
{
  struct raspi4b_rpivid_resources_s resources;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->phase2.identity != NULL)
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
  return bcm2711_rpivid_phase2_initialize(&session->phase2,
                                          &g_rpivid_phase2_ops, NULL,
                                          resources.hevc_base);
}

int raspi4b_rpivid_phase2_start(
  struct raspi4b_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_irq_s *irq)
{
  return bcm2711_rpivid_phase2_start(session == NULL ? NULL : &session->phase2,
                                     sps, pps, slice, phase1, output, aux, irq);
}

int raspi4b_rpivid_phase2_poll(struct raspi4b_rpivid_phase2_s *session)
{
  return bcm2711_rpivid_phase2_poll(session == NULL ? NULL : &session->phase2);
}

int raspi4b_rpivid_phase2_timeout(struct raspi4b_rpivid_phase2_s *session)
{
  return bcm2711_rpivid_phase2_timeout(session == NULL ? NULL :
                                       &session->phase2);
}

int raspi4b_rpivid_phase2_finish(struct raspi4b_rpivid_phase2_s *session)
{
  return bcm2711_rpivid_phase2_finish(session == NULL ? NULL :
                                      &session->phase2);
}

int raspi4b_rpivid_phase2_close(struct raspi4b_rpivid_phase2_s *session)
{
  int ret = bcm2711_rpivid_phase2_close(session == NULL ? NULL :
                                        &session->phase2);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_phase2_recover_close(
  struct raspi4b_rpivid_phase2_s *session)
{
  int ret = bcm2711_rpivid_phase2_recover_close(session == NULL ? NULL :
                                                &session->phase2);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}
