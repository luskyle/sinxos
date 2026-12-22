/****************************************************************************
 * drivers/media/bcm2711_rpivid_buffers.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_command.h"
#include "bcm2711_rpivid_hevc_bitstream.h"

#define BCM2711_RPIVID_BUFFERS_LIMIT (32u * 1024u * 1024u)
#define BCM2711_RPIVID_BUFFERS_MAX_OUTPUTS 16u

struct bcm2711_rpivid_buffers_ops_s
{
  void *(*allocate)(void *context, size_t alignment, size_t size);
  void (*free)(void *context, void *memory);
  uint64_t (*device_address)(void *context, const void *memory);
  int (*cache_discard)(void *context, const void *memory, size_t size);
  int (*cache_invalidate)(void *context, const void *memory, size_t size);
};

struct bcm2711_rpivid_buffer_s
{
  void *cpu;
  size_t size;
  uint64_t device_address;
};

struct bcm2711_rpivid_buffers_config_s
{
  size_t command_size;
  size_t pu_size;
  size_t coeff_size;
  size_t bitstream_size;
  size_t output_size;
  size_t aux_size;
  uint32_t output_count;
};

struct bcm2711_rpivid_buffers_s
{
  struct bcm2711_rpivid_buffers_s *identity;
  const struct bcm2711_rpivid_buffers_ops_s *ops;
  void *context;
  struct bcm2711_rpivid_buffer_s command;
  struct bcm2711_rpivid_buffer_s pu;
  struct bcm2711_rpivid_buffer_s coeff;
  struct bcm2711_rpivid_buffer_s bitstream;
  struct bcm2711_rpivid_buffer_s output;
  struct bcm2711_rpivid_buffer_s aux;
  uint32_t output_count;
  struct bcm2711_rpivid_buffer_s
    reference_output[BCM2711_RPIVID_BUFFERS_MAX_OUTPUTS - 1u];
  struct bcm2711_rpivid_buffer_s
    reference_aux[BCM2711_RPIVID_BUFFERS_MAX_OUTPUTS - 1u];
};

int bcm2711_rpivid_buffers_initialize(
  struct bcm2711_rpivid_buffers_s *workspace,
  const struct bcm2711_rpivid_buffers_ops_s *ops, void *context,
  const struct bcm2711_rpivid_buffers_config_s *config);
void bcm2711_rpivid_buffers_release(struct bcm2711_rpivid_buffers_s *workspace);
int bcm2711_rpivid_buffers_invalidate_output(
  struct bcm2711_rpivid_buffers_s *workspace);
int bcm2711_rpivid_buffers_invalidate_aux(
  struct bcm2711_rpivid_buffers_s *workspace);

/* Zero selects the legacy single-surface workspace. One through 16 select a
 * fixed reference surface pool; slot zero remains output/aux for compatibility. */
const struct bcm2711_rpivid_buffer_s *bcm2711_rpivid_buffers_output(
  const struct bcm2711_rpivid_buffers_s *workspace, uint32_t slot);
const struct bcm2711_rpivid_buffer_s *bcm2711_rpivid_buffers_aux(
  const struct bcm2711_rpivid_buffers_s *workspace, uint32_t slot);
int bcm2711_rpivid_buffers_invalidate_surface(
  struct bcm2711_rpivid_buffers_s *workspace, uint32_t slot);
