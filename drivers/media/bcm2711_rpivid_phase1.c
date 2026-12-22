/****************************************************************************
 * drivers/media/bcm2711_rpivid_phase1.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_phase1.h"

static bool rpivid_phase1_valid(const struct bcm2711_rpivid_phase1_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->ops != NULL && session->ops->read32 != NULL &&
         session->ops->write32 != NULL;
}

static bool rpivid_phase1_range(uint64_t address, size_t size)
{
  return address != 0 && size != 0 &&
         (address & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) == 0 &&
         address < BCM2711_RPIVID_COMMAND_DEVICE_LIMIT &&
         (uint64_t)size <=
           BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - address;
}

static bool rpivid_phase1_overlap(uint64_t first_address, uint64_t first_size,
                                  uint64_t second_address,
                                  uint64_t second_size)
{
  return first_address < second_address + second_size &&
         second_address < first_address + first_size;
}

static bool rpivid_phase1_command_ready(
  const struct bcm2711_rpivid_command_s *command)
{
  size_t used;
  size_t padded;

  if (command == NULL || command->identity != command || !command->ready ||
      !command->sealed || command->fault || command->buffer == NULL ||
      command->ops == NULL || command->ops->flush == NULL ||
      command->count == 0 ||
      command->count > BCM2711_RPIVID_COMMAND_MAX_COUNT ||
      command->device_address == 0 ||
      (command->device_address &
       (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0 ||
      command->device_address >= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT ||
      ((uintptr_t)command->buffer &
       (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0)
    {
      return false;
    }
  used = (size_t)command->count * BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
  padded = (used + BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u) &
           ~(size_t)(BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u);
  return padded <= command->capacity && command->padded_bytes == padded &&
         (uint64_t)padded <=
           BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - command->device_address;
}

int bcm2711_rpivid_phase1_prepare(
  const struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_phase1_scratch_s *scratch,
  struct bcm2711_rpivid_phase1_plan_s *plan)
{
  struct bcm2711_rpivid_phase1_plan_s local;
  uint64_t pu_stride;
  uint64_t coeff_stride;

  if (command == NULL || scratch == NULL || plan == NULL)
    {
      return -EINVAL;
    }
  if (!rpivid_phase1_command_ready(command))
    {
      return command->sealed ? -EUCLEAN : -EAGAIN;
    }
  if (!rpivid_phase1_range(scratch->pu_address, scratch->pu_size) ||
      !rpivid_phase1_range(scratch->coeff_address, scratch->coeff_size) ||
      scratch->pic_height_in_ctbs_y == 0 ||
      scratch->pic_height_in_ctbs_y > BCM2711_RPIVID_PHASE1_MAX_HEIGHT)
    {
      return -EINVAL;
    }

  pu_stride = (uint64_t)(scratch->pu_size /
                         scratch->pic_height_in_ctbs_y) &
              ~(uint64_t)(BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u);
  coeff_stride = (uint64_t)(scratch->coeff_size /
                            scratch->pic_height_in_ctbs_y) &
                 ~(uint64_t)(BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u);
  if (pu_stride < BCM2711_RPIVID_COMMAND_ALIGNMENT ||
      coeff_stride < BCM2711_RPIVID_COMMAND_ALIGNMENT ||
      rpivid_phase1_overlap(command->device_address,
                            command->padded_bytes,
                            scratch->pu_address, scratch->pu_size) ||
      rpivid_phase1_overlap(command->device_address,
                            command->padded_bytes,
                            scratch->coeff_address, scratch->coeff_size) ||
      rpivid_phase1_overlap(scratch->pu_address, scratch->pu_size,
                            scratch->coeff_address, scratch->coeff_size))
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  local.pu_base = (uint32_t)(scratch->pu_address >> 6);
  local.pu_stride = (uint32_t)(pu_stride >> 6);
  local.coeff_base = (uint32_t)(scratch->coeff_address >> 6);
  local.coeff_stride = (uint32_t)(coeff_stride >> 6);
  local.cmd_base = (uint32_t)(command->device_address >> 6);
  local.cmd_count = command->count;
  *plan = local;
  return 0;
}

int bcm2711_rpivid_phase1_initialize(
  struct bcm2711_rpivid_phase1_s *session,
  const struct bcm2711_rpivid_phase1_ops_s *ops, void *context,
  uintptr_t hevc_base)
{
  struct bcm2711_rpivid_phase1_s local;

  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || hevc_base == 0 || (hevc_base & 3u) != 0 ||
      hevc_base > UINTPTR_MAX - BCM2711_RPIVID_PHASE1_CFSTATUS)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  local.hevc_base = hevc_base;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

static int rpivid_phase1_write(struct bcm2711_rpivid_phase1_s *session,
                               uint32_t offset, uint32_t value)
{
  return session->ops->write32(session->context,
                               session->hevc_base + offset, value);
}

static int rpivid_phase1_fault(struct bcm2711_rpivid_phase1_s *session,
                               int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

int bcm2711_rpivid_phase1_start(
  struct bcm2711_rpivid_phase1_s *session,
  const struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_irq_s *irq,
  const struct bcm2711_rpivid_phase1_scratch_s *scratch)
{
  struct bcm2711_rpivid_phase1_plan_s plan;
  int ret;

  if (!rpivid_phase1_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->busy || session->completed)
    {
      return -EBUSY;
    }
  ret = bcm2711_rpivid_phase1_prepare(command, scratch, &plan);
  if (ret < 0)
    {
      return ret;
    }
  if (irq == NULL || irq->identity != irq || !irq->ready ||
      !irq->attached || !irq->active)
    {
      return -EAGAIN;
    }
  if (irq->fault)
    {
      return -EUCLEAN;
    }

  session->irq = irq;
  session->expected_count = plan.cmd_count;
  session->active1_base = irq->active1_dispatches;
  session->final_cfnum = 0;
  session->final_cfstatus = 0;
  session->final_status = 0;

  ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_PUWBASE,
                            plan.pu_base);
  if (ret == 0)
    {
      ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_PUWSTRIDE,
                                plan.pu_stride);
    }
  if (ret == 0)
    {
      ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_COEFFWBASE,
                                plan.coeff_base);
    }
  if (ret == 0)
    {
      ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_COEFFWSTRIDE,
                                plan.coeff_stride);
    }
  if (ret == 0)
    {
      ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_CFNUM,
                                plan.cmd_count);
    }
  if (ret < 0)
    {
      return rpivid_phase1_fault(session, ret);
    }

  /* CFBASE is the start write. A reported failure may still have launched. */
  session->busy = true;
  ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_CFBASE,
                            plan.cmd_base);
  if (ret < 0)
    {
      return rpivid_phase1_fault(session, ret);
    }
  return 0;
}

int bcm2711_rpivid_phase1_poll(struct bcm2711_rpivid_phase1_s *session)
{
  const struct bcm2711_rpivid_irq_s *irq;
  uint32_t cfstatus;
  uint32_t cfnum;
  uint32_t status;
  int ret;

  if (!rpivid_phase1_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->busy)
    {
      return session->completed ? 1 : -ENODATA;
    }
  irq = session->irq;
  if (irq == NULL || irq->identity != irq || !irq->ready ||
      !irq->attached || !irq->active)
    {
      return rpivid_phase1_fault(session, -EUCLEAN);
    }
  if (irq->fault)
    {
      return rpivid_phase1_fault(session,
                                 irq->last_error < 0 ? irq->last_error : -EIO);
    }
  if (irq->active1_dispatches == session->active1_base)
    {
      return -EAGAIN;
    }

  ret = session->ops->read32(session->context,
                             session->hevc_base +
                               BCM2711_RPIVID_PHASE1_CFSTATUS, &cfstatus);
  if (ret == 0)
    {
      ret = session->ops->read32(session->context,
                                 session->hevc_base +
                                   BCM2711_RPIVID_PHASE1_CFNUM, &cfnum);
    }
  if (ret == 0)
    {
      ret = session->ops->read32(session->context,
                                 session->hevc_base +
                                   BCM2711_RPIVID_PHASE1_STATUS, &status);
    }
  if (ret < 0)
    {
      return rpivid_phase1_fault(session, ret);
    }

  session->final_cfstatus = cfstatus;
  session->final_cfnum = cfnum;
  session->final_status = status;
  if (cfnum != session->expected_count)
    {
      return rpivid_phase1_fault(session, -EUCLEAN);
    }
  if (cfstatus == session->expected_count)
    {
      session->busy = false;
      session->completed = true;
      return 1;
    }
  if ((status & (BCM2711_RPIVID_PHASE1_PU_EXHAUSTED |
                 BCM2711_RPIVID_PHASE1_COEFF_EXHAUSTED)) != 0)
    {
      return rpivid_phase1_fault(session, -ENOSPC);
    }
  return rpivid_phase1_fault(session, -EIO);
}

int bcm2711_rpivid_phase1_timeout(struct bcm2711_rpivid_phase1_s *session)
{
  if (!rpivid_phase1_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->busy)
    {
      return session->completed ? 1 : -ENODATA;
    }
  return rpivid_phase1_fault(session, -ETIMEDOUT);
}

int bcm2711_rpivid_phase1_finish(struct bcm2711_rpivid_phase1_s *session)
{
  if (!rpivid_phase1_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->busy)
    {
      return -EBUSY;
    }
  if (!session->completed)
    {
      return -ENODATA;
    }
  session->irq = NULL;
  session->expected_count = 0;
  session->active1_base = 0;
  session->final_cfnum = 0;
  session->final_cfstatus = 0;
  session->final_status = 0;
  session->last_error = 0;
  session->completed = false;
  return 0;
}

int bcm2711_rpivid_phase1_close(struct bcm2711_rpivid_phase1_s *session)
{
  if (!rpivid_phase1_valid(session))
    {
      return -ENODEV;
    }
  if (session->busy || session->completed)
    {
      return -EBUSY;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_rpivid_phase1_recover_close(
  struct bcm2711_rpivid_phase1_s *session)
{
  if (!rpivid_phase1_valid(session))
    {
      return -ENODEV;
    }
  if (session->busy || session->completed)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
