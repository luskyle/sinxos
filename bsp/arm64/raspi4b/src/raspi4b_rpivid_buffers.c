/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_buffers.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/string.h"

#include "raspi4b_rpivid_buffers.h"

static void *rpivid_buffers_allocate(void *context, size_t alignment,
                                     size_t size)
{
  (void)context;
  return kmm_memalign(alignment, size);
}

static void rpivid_buffers_free(void *context, void *memory)
{
  (void)context;
  kmm_free(memory);
}

static uint64_t rpivid_buffers_address(void *context, const void *memory)
{
  (void)context;
  return (uint64_t)(uintptr_t)memory;
}

static int rpivid_buffers_discard(void *context, const void *memory,
                                  size_t size)
{
  uintptr_t start = (uintptr_t)memory;

  (void)context;
  if (memory == NULL || size == 0 || start > UINTPTR_MAX - size)
    {
      return -EINVAL;
    }
  up_clean_dcache(start, start + size);
  up_invalidate_dcache(start, start + size);
  return 0;
}

static int rpivid_buffers_invalidate(void *context, const void *memory,
                                     size_t size)
{
  uintptr_t start = (uintptr_t)memory;

  (void)context;
  if (memory == NULL || size == 0 || start > UINTPTR_MAX - size)
    {
      return -EINVAL;
    }
  up_invalidate_dcache(start, start + size);
  return 0;
}

static const struct bcm2711_rpivid_buffers_ops_s g_rpivid_buffer_ops =
{
  .allocate = rpivid_buffers_allocate,
  .free = rpivid_buffers_free,
  .device_address = rpivid_buffers_address,
  .cache_discard = rpivid_buffers_discard,
  .cache_invalidate = rpivid_buffers_invalidate
};

int raspi4b_rpivid_buffers_initialize(
  struct raspi4b_rpivid_buffers_s *workspace,
  const struct bcm2711_rpivid_buffers_config_s *config)
{
  if (workspace == NULL)
    {
      return -EINVAL;
    }
  if (workspace->buffers.identity != NULL)
    {
      return -EBUSY;
    }
  return bcm2711_rpivid_buffers_initialize(&workspace->buffers,
                                          &g_rpivid_buffer_ops, NULL,
                                          config);
}

void raspi4b_rpivid_buffers_release(
  struct raspi4b_rpivid_buffers_s *workspace)
{
  if (workspace != NULL)
    {
      bcm2711_rpivid_buffers_release(&workspace->buffers);
      memset(workspace, 0, sizeof(*workspace));
    }
}

int raspi4b_rpivid_buffers_invalidate_output(
  struct raspi4b_rpivid_buffers_s *workspace)
{
  return bcm2711_rpivid_buffers_invalidate_output(
    workspace == NULL ? NULL : &workspace->buffers);
}

int raspi4b_rpivid_buffers_invalidate_aux(
  struct raspi4b_rpivid_buffers_s *workspace)
{
  return bcm2711_rpivid_buffers_invalidate_aux(
    workspace == NULL ? NULL : &workspace->buffers);
}
