/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_buffers.h"

struct allocation_s
{
  void *cpu;
  size_t size;
  uint64_t device;
};

struct fake_s
{
  struct allocation_s allocations[8];
  unsigned int alloc_calls;
  unsigned int frees;
  unsigned int discard_calls;
  unsigned int invalidate_calls;
  int fail_allocate;
  int bad_address_index;
  int fail_discard;
  size_t last_invalidate_size;
};

static void *fake_allocate(void *context, size_t alignment, size_t size)
{
  struct fake_s *fake = context;
  unsigned int index = fake->alloc_calls++;
  void *memory = NULL;

  assert(index < 8 && alignment == 64 && size > 0 &&
         (size & 63u) == 0);
  if ((int)index == fake->fail_allocate)
    {
      return NULL;
    }
  memory = aligned_alloc(64, size);
  if (memory == NULL)
    {
      return NULL;
    }
  memset(memory, 0xaa, size);
  fake->allocations[index].cpu = memory;
  fake->allocations[index].size = size;
  fake->allocations[index].device =
    UINT64_C(0x01000000) + (uint64_t)index * UINT64_C(0x00100000);
  return memory;
}

static void fake_free(void *context, void *memory)
{
  struct fake_s *fake = context;

  free(memory);
  fake->frees++;
}

static uint64_t fake_address(void *context, const void *memory)
{
  struct fake_s *fake = context;

  for (unsigned int i = 0; i < fake->alloc_calls; i++)
    {
      if (fake->allocations[i].cpu == memory)
        {
          if ((int)i == fake->bad_address_index)
            {
              return fake->allocations[i].device + 1u;
            }
          return fake->allocations[i].device;
        }
    }
  assert(false);
  return 0;
}

static int fake_discard(void *context, const void *memory, size_t size)
{
  struct fake_s *fake = context;
  unsigned int index = fake->discard_calls++;

  assert(memory != NULL && size > 0);
  return (int)index == fake->fail_discard ? -EIO : 0;
}

static int fake_invalidate(void *context, const void *memory, size_t size)
{
  struct fake_s *fake = context;

  assert(memory != NULL && size > 0);
  fake->invalidate_calls++;
  fake->last_invalidate_size = size;
  return 0;
}

static const struct bcm2711_rpivid_buffers_ops_s g_ops =
{
  .allocate = fake_allocate,
  .free = fake_free,
  .device_address = fake_address,
  .cache_discard = fake_discard,
  .cache_invalidate = fake_invalidate
};

static void reset(struct fake_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->fail_allocate = -1;
  fake->bad_address_index = -1;
  fake->fail_discard = -1;
}

static void defaults(struct bcm2711_rpivid_buffers_config_s *config)
{
  config->command_size = 512;
  config->pu_size = 4096;
  config->coeff_size = 4096;
  config->bitstream_size = 4096;
  config->output_size = 12288;
  config->aux_size = 256;
  config->output_count = 1;
}

int main(void)
{
  struct bcm2711_rpivid_buffers_config_s config;
  struct bcm2711_rpivid_buffers_s workspace;
  struct fake_s fake;

  defaults(&config);
  reset(&fake);
  memset(&workspace, 0, sizeof(workspace));
  assert(bcm2711_rpivid_buffers_initialize(
           NULL, &g_ops, &fake, &config) == -EINVAL);
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, NULL, &fake, &config) == -EINVAL);
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, NULL) == -EINVAL);
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == 0);
  assert(fake.alloc_calls == 6 && fake.frees == 0 &&
         fake.discard_calls == 4 && workspace.identity == &workspace &&
         workspace.command.cpu != NULL && workspace.command.size == 512 &&
         workspace.command.device_address == UINT64_C(0x01000000) &&
         workspace.aux.cpu != NULL && workspace.aux.device_address ==
           UINT64_C(0x01500000));
  assert(((uint8_t *)workspace.command.cpu)[0] == 0 &&
         ((uint8_t *)workspace.output.cpu)[12287] == 0);
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == -EBUSY);
  assert(bcm2711_rpivid_buffers_invalidate_output(&workspace) == 0 &&
         fake.invalidate_calls == 1 &&
         fake.last_invalidate_size == 12288);
  assert(bcm2711_rpivid_buffers_invalidate_aux(&workspace) == 0 &&
         fake.invalidate_calls == 2 && fake.last_invalidate_size == 256);
  bcm2711_rpivid_buffers_release(&workspace);
  assert(fake.frees == 6 && workspace.identity == NULL &&
         workspace.command.cpu == NULL);
  assert(bcm2711_rpivid_buffers_invalidate_output(NULL) == -ENODEV);

  reset(&fake);
  config.command_size = 448;
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == -EINVAL &&
         fake.alloc_calls == 0);
  defaults(&config);
  config.pu_size = 65;
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == -EINVAL);
  defaults(&config);
  config.output_size = BCM2711_RPIVID_BUFFERS_LIMIT + 64u;
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == -EINVAL);

  for (unsigned int fail = 0; fail < 6; fail++)
    {
      defaults(&config);
      reset(&fake);
      fake.fail_allocate = (int)fail;
      memset(&workspace, 0, sizeof(workspace));
      assert(bcm2711_rpivid_buffers_initialize(
               &workspace, &g_ops, &fake, &config) == -ENOMEM);
      assert(fake.frees == fail && workspace.identity == NULL);
    }
  for (unsigned int fail = 0; fail < 4; fail++)
    {
      defaults(&config);
      reset(&fake);
      fake.fail_discard = (int)fail;
      memset(&workspace, 0, sizeof(workspace));
      assert(bcm2711_rpivid_buffers_initialize(
               &workspace, &g_ops, &fake, &config) == -EIO);
      {
        unsigned int allocated = fail == 0 ? 2u : fail == 1 ? 3u :
                                 fail == 2 ? 5u : 6u;

        assert(fake.alloc_calls == allocated && fake.frees == allocated &&
             workspace.identity == NULL);
      }
    }
  for (unsigned int bad = 0; bad < 6; bad++)
    {
      defaults(&config);
      reset(&fake);
      fake.bad_address_index = (int)bad;
      memset(&workspace, 0, sizeof(workspace));
      assert(bcm2711_rpivid_buffers_initialize(
               &workspace, &g_ops, &fake, &config) == -EOVERFLOW);
      assert(fake.frees == bad + 1u && workspace.identity == NULL);
    }

  defaults(&config);
  config.aux_size = 0;
  reset(&fake);
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == 0);
  assert(fake.alloc_calls == 5 && fake.discard_calls == 3 &&
         workspace.aux.cpu == NULL &&
         bcm2711_rpivid_buffers_invalidate_aux(&workspace) == 0 &&
         fake.invalidate_calls == 0);
  bcm2711_rpivid_buffers_release(&workspace);
  assert(fake.frees == 5);

  defaults(&config);
  config.output_count = 2;
  reset(&fake);
  memset(&workspace, 0, sizeof(workspace));
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == 0);
  assert(workspace.output_count == 2 && fake.alloc_calls == 8 &&
         fake.discard_calls == 6 &&
         bcm2711_rpivid_buffers_output(&workspace, 1) ==
           &workspace.reference_output[0] &&
         bcm2711_rpivid_buffers_aux(&workspace, 1) ==
           &workspace.reference_aux[0] &&
         workspace.reference_output[0].device_address ==
           UINT64_C(0x01600000) &&
         workspace.reference_aux[0].device_address ==
           UINT64_C(0x01700000) &&
         bcm2711_rpivid_buffers_output(&workspace, 2) == NULL &&
         bcm2711_rpivid_buffers_aux(&workspace, 2) == NULL &&
         bcm2711_rpivid_buffers_invalidate_surface(&workspace, 1) == 0 &&
         fake.invalidate_calls == 2 && fake.last_invalidate_size == 12288 &&
         bcm2711_rpivid_buffers_invalidate_surface(&workspace, 2) ==
           -EINVAL);
  bcm2711_rpivid_buffers_release(&workspace);
  assert(fake.frees == 8 && workspace.identity == NULL);

  defaults(&config);
  config.output_count = BCM2711_RPIVID_BUFFERS_MAX_OUTPUTS + 1u;
  reset(&fake);
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == -ERANGE &&
         fake.alloc_calls == 0);
  config.output_count = 2;
  reset(&fake);
  fake.fail_allocate = 7;
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == -ENOMEM &&
         fake.alloc_calls == 8 && fake.frees == 7);
  reset(&fake);
  fake.bad_address_index = 6;
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == -EOVERFLOW &&
         fake.alloc_calls == 7 && fake.frees == 7);
  config.aux_size = 0;
  reset(&fake);
  assert(bcm2711_rpivid_buffers_initialize(
           &workspace, &g_ops, &fake, &config) == 0 &&
         fake.alloc_calls == 6 &&
         bcm2711_rpivid_buffers_aux(&workspace, 1)->cpu == NULL);
  bcm2711_rpivid_buffers_release(&workspace);
  assert(fake.frees == 6);
  return 0;
}
