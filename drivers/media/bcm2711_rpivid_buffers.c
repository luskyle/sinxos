/****************************************************************************
 * drivers/media/bcm2711_rpivid_buffers.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_buffers.h"

struct rpivid_buffer_spec_s
{
  struct bcm2711_rpivid_buffer_s *buffer;
  size_t size;
  size_t minimum;
  size_t maximum;
  bool discard;
};

static bool rpivid_buffers_valid(const struct bcm2711_rpivid_buffers_s *ws)
{
  return ws != NULL && ws->identity == ws && ws->ops != NULL;
}

static int rpivid_buffers_acquire(
  struct bcm2711_rpivid_buffers_s *workspace,
  const struct rpivid_buffer_spec_s *spec)
{
  uint64_t address;
  uintptr_t start;
  int ret;

  spec->buffer->size = spec->size;
  if (spec->size == 0)
    {
      return 0;
    }
  spec->buffer->cpu = workspace->ops->allocate(
    workspace->context, BCM2711_RPIVID_COMMAND_ALIGNMENT, spec->size);
  if (spec->buffer->cpu == NULL)
    {
      return -ENOMEM;
    }
  address = workspace->ops->device_address(workspace->context,
                                             spec->buffer->cpu);
  spec->buffer->device_address = address;
  if (address == 0 ||
      (address & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0 ||
      address >= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT ||
      (uint64_t)spec->size >
        BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - address)
    {
      return -EOVERFLOW;
    }
  memset(spec->buffer->cpu, 0, spec->size);
  if (spec->discard)
    {
      ret = workspace->ops->cache_discard(workspace->context,
                                          spec->buffer->cpu,
                                          spec->buffer->size);
      if (ret < 0)
        {
          return ret;
        }
    }
  start = (uintptr_t)spec->buffer->cpu;
  if (start > UINTPTR_MAX - spec->size)
    {
      return -EOVERFLOW;
    }
  return 0;
}

int bcm2711_rpivid_buffers_initialize(
  struct bcm2711_rpivid_buffers_s *workspace,
  const struct bcm2711_rpivid_buffers_ops_s *ops, void *context,
  const struct bcm2711_rpivid_buffers_config_s *config)
{
  struct bcm2711_rpivid_buffers_s local;
  struct rpivid_buffer_spec_s specs[
    4u + 2u * BCM2711_RPIVID_BUFFERS_MAX_OUTPUTS];
  uint32_t output_count;
  unsigned int count = 0;
  unsigned int index;
  int ret;

  if (workspace == NULL || ops == NULL || ops->allocate == NULL ||
      ops->free == NULL || ops->device_address == NULL ||
      ops->cache_discard == NULL || ops->cache_invalidate == NULL ||
      config == NULL)
    {
      return -EINVAL;
    }
  if (workspace->identity != NULL)
    {
      return -EBUSY;
    }
  output_count = config->output_count == 0 ? 1u : config->output_count;
  if (output_count > BCM2711_RPIVID_BUFFERS_MAX_OUTPUTS)
    {
      return -ERANGE;
    }
  specs[count++] = (struct rpivid_buffer_spec_s)
    { &local.command, config->command_size, 512u,
      512u * 1024u, false };
  specs[count++] = (struct rpivid_buffer_spec_s)
    { &local.pu, config->pu_size, 64u,
      BCM2711_RPIVID_BUFFERS_LIMIT, true };
  specs[count++] = (struct rpivid_buffer_spec_s)
    { &local.coeff, config->coeff_size, 64u,
      BCM2711_RPIVID_BUFFERS_LIMIT, true };
  specs[count++] = (struct rpivid_buffer_spec_s)
    { &local.bitstream, config->bitstream_size, 64u,
      BCM2711_RPIVID_BITSTREAM_MAX_BYTES, false };
  specs[count++] = (struct rpivid_buffer_spec_s)
    { &local.output, config->output_size, 64u,
      BCM2711_RPIVID_BUFFERS_LIMIT, true };
  specs[count++] = (struct rpivid_buffer_spec_s)
    { &local.aux, config->aux_size, 0u,
      8u * 1024u * 1024u, true };
  for (uint32_t slot = 1; slot < output_count; slot++)
    {
      specs[count++] = (struct rpivid_buffer_spec_s)
        { &local.reference_output[slot - 1u], config->output_size, 64u,
          BCM2711_RPIVID_BUFFERS_LIMIT, true };
      specs[count++] = (struct rpivid_buffer_spec_s)
        { &local.reference_aux[slot - 1u], config->aux_size, 0u,
          8u * 1024u * 1024u, true };
    }
  for (index = 0; index < count; index++)
    {
      if (specs[index].size < specs[index].minimum ||
          specs[index].size > specs[index].maximum ||
          (specs[index].size & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0)
        {
          return -EINVAL;
        }
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  local.output_count = output_count;
  for (index = 0; index < count; index++)
    {
      ret = rpivid_buffers_acquire(&local, &specs[index]);
      if (ret < 0)
        {
          bcm2711_rpivid_buffers_release(&local);
          return ret;
        }
    }
  local.identity = workspace;
  *workspace = local;
  return 0;
}

void bcm2711_rpivid_buffers_release(struct bcm2711_rpivid_buffers_s *workspace)
{
  if (workspace == NULL || workspace->ops == NULL)
    {
      return;
    }
  if (workspace->command.cpu != NULL)
    workspace->ops->free(workspace->context, workspace->command.cpu);
  if (workspace->pu.cpu != NULL)
    workspace->ops->free(workspace->context, workspace->pu.cpu);
  if (workspace->coeff.cpu != NULL)
    workspace->ops->free(workspace->context, workspace->coeff.cpu);
  if (workspace->bitstream.cpu != NULL)
    workspace->ops->free(workspace->context, workspace->bitstream.cpu);
  if (workspace->output.cpu != NULL)
    workspace->ops->free(workspace->context, workspace->output.cpu);
  if (workspace->aux.cpu != NULL)
    workspace->ops->free(workspace->context, workspace->aux.cpu);
  for (uint32_t slot = 1; slot < workspace->output_count; slot++)
    {
      if (workspace->reference_output[slot - 1u].cpu != NULL)
        workspace->ops->free(workspace->context,
                             workspace->reference_output[slot - 1u].cpu);
      if (workspace->reference_aux[slot - 1u].cpu != NULL)
        workspace->ops->free(workspace->context,
                             workspace->reference_aux[slot - 1u].cpu);
    }
  memset(workspace, 0, sizeof(*workspace));
}

int bcm2711_rpivid_buffers_invalidate_output(
  struct bcm2711_rpivid_buffers_s *workspace)
{
  if (!rpivid_buffers_valid(workspace))
    {
      return -ENODEV;
    }
  return workspace->ops->cache_invalidate(workspace->context,
                                          workspace->output.cpu,
                                          workspace->output.size);
}

int bcm2711_rpivid_buffers_invalidate_aux(
  struct bcm2711_rpivid_buffers_s *workspace)
{
  if (!rpivid_buffers_valid(workspace))
    {
      return -ENODEV;
    }
  if (workspace->aux.cpu == NULL)
    {
      return 0;
    }
  return workspace->ops->cache_invalidate(workspace->context,
                                          workspace->aux.cpu,
                                          workspace->aux.size);
}

const struct bcm2711_rpivid_buffer_s *bcm2711_rpivid_buffers_output(
  const struct bcm2711_rpivid_buffers_s *workspace, uint32_t slot)
{
  if (!rpivid_buffers_valid(workspace) || slot >= workspace->output_count)
    {
      return NULL;
    }
  return slot == 0 ? &workspace->output :
                     &workspace->reference_output[slot - 1u];
}

const struct bcm2711_rpivid_buffer_s *bcm2711_rpivid_buffers_aux(
  const struct bcm2711_rpivid_buffers_s *workspace, uint32_t slot)
{
  if (!rpivid_buffers_valid(workspace) || slot >= workspace->output_count)
    {
      return NULL;
    }
  return slot == 0 ? &workspace->aux :
                     &workspace->reference_aux[slot - 1u];
}

int bcm2711_rpivid_buffers_invalidate_surface(
  struct bcm2711_rpivid_buffers_s *workspace, uint32_t slot)
{
  const struct bcm2711_rpivid_buffer_s *output;
  const struct bcm2711_rpivid_buffer_s *aux;

  if (!rpivid_buffers_valid(workspace) || slot >= workspace->output_count)
    {
      return -EINVAL;
    }
  output = bcm2711_rpivid_buffers_output(workspace, slot);
  aux = bcm2711_rpivid_buffers_aux(workspace, slot);
  if (output == NULL || output->cpu == NULL || output->size == 0)
    {
      return -EINVAL;
    }
  if (aux->cpu != NULL)
    {
      int ret = workspace->ops->cache_invalidate(workspace->context,
                                                 aux->cpu, aux->size);

      if (ret < 0)
        {
          return ret;
        }
    }
  return workspace->ops->cache_invalidate(workspace->context,
                                          output->cpu, output->size);
}
