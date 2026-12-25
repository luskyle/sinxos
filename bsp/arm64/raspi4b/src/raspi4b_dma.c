/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dma.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/dma/bcm2835_dma.h"
#include "raspi4b_dma.h"

#define RASPI4B_DMA_CONTROLLER_BASE 0xfe007000u
#define RASPI4B_DMA_CONTROLLER_SIZE 0xb00u
#define RASPI4B_DMA_SECOND_BASE     0xfe007b00u
#define RASPI4B_DMA_SECOND_SIZE     0x400u
#define RASPI4B_DMA_CHANNEL_BITS    0x7ffu
#define RASPI4B_DMA_SECOND_BITS     0x7800u

static uint32_t dma_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int dma_property_u32(const void *fdt, int node, const char *name,
                            uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }

  if (length != 4)
    {
      return -EINVAL;
    }

  *value = dma_be32(property);
  return 0;
}

static int dma_simple_bus(const void *fdt, int node)
{
  int match = -1;

  while ((match = dtb_next_compatible(fdt, match, "simple-bus")) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }

  return match == DTB_ERR_NOTFOUND ? 0 : match;
}

static int dma_no_iommu(const void *fdt, int node)
{
  int length;

  if (dtb_property(fdt, node, "iommus", &length) != NULL ||
      length != DTB_ERR_NOTFOUND ||
      dtb_property(fdt, node, "iommu-map", &length) != NULL ||
      length != DTB_ERR_NOTFOUND)
    {
      return -ENOTSUP;
    }

  return 0;
}

static int dma_validate_interrupts(const void *fdt, int node,
                                   unsigned int count,
                                   const unsigned int *expected,
                                   unsigned int *irq)
{
  unsigned int id;
  unsigned int flags;
  unsigned int i;
  int ret;

  for (i = 0; i < count; i++)
    {
      ret = dtb_gicv2_interrupt(fdt, node, i, &id, &flags);
      if (ret < 0 || flags != 4u || id != expected[i])
        {
          return ret < 0 ? ret : -EINVAL;
        }

      irq[i] = id;
    }

  return dtb_gicv2_interrupt(fdt, node, count, &id, &flags) ==
         DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

int raspi4b_dma_discover(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_dma_resources_s *resources)
{
  static const unsigned int expected_irq[11] =
    {
      112, 113, 114, 115, 116, 117, 118, 119, 119, 120, 120
    };
  static const unsigned int expected_second_irq[4] =
    {
      121, 122, 123, 124
    };
  unsigned long long address;
  unsigned long long size;
  uint32_t cells;
  uint32_t mask;
  uint32_t second_mask;
  int first;
  int second;
  int soc;
  int scb;
  int ret;

  if (fdt == NULL || resources == NULL ||
      dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  memset(resources, 0, sizeof(*resources));
  soc = dtb_path_offset(fdt, "/soc");
  scb = dtb_path_offset(fdt, "/scb");
  first = dtb_next_compatible(fdt, -1, "brcm,bcm2835-dma");
  second = dtb_next_compatible(fdt, -1, "brcm,bcm2711-dma");
  if (soc < 0 || scb < 0 || first < 0 || second < 0 ||
      dtb_next_compatible(fdt, first, "brcm,bcm2835-dma") !=
        DTB_ERR_NOTFOUND ||
      dtb_next_compatible(fdt, second, "brcm,bcm2711-dma") !=
        DTB_ERR_NOTFOUND ||
      dtb_parent(fdt, first) != soc || dtb_parent(fdt, second) != scb ||
      dtb_parent(fdt, soc) != 0 || dtb_parent(fdt, scb) != 0 ||
      dma_simple_bus(fdt, soc) != 1 || dma_simple_bus(fdt, scb) != 1 ||
      dtb_node_available_recursive(fdt, first) != 1 ||
      dtb_node_available_recursive(fdt, second) != 1)
    {
      return -ENODEV;
    }

  ret = dma_no_iommu(fdt, first);
  if (ret < 0)
    {
      return ret;
    }

  ret = dma_no_iommu(fdt, second);
  if (ret < 0)
    {
      return ret;
    }

  ret = dma_property_u32(fdt, first, "#dma-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dma_property_u32(fdt, second, "#dma-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dma_property_u32(fdt, first, "brcm,dma-channel-mask", &mask);
  if (ret < 0 || mask == 0 ||
      (mask & ~RASPI4B_DMA_CHANNEL_BITS) != 0)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dma_property_u32(fdt, second, "brcm,dma-channel-mask",
                         &second_mask);
  if (ret < 0 || second_mask == 0 ||
      (second_mask & ~RASPI4B_DMA_SECOND_BITS) != 0)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dtb_translate_reg(fdt, first, 0, &address, &size);
  if (ret < 0 || address != RASPI4B_DMA_CONTROLLER_BASE ||
      size != RASPI4B_DMA_CONTROLLER_SIZE ||
      dtb_reg(fdt, first, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  resources->controller_base = (uintptr_t)RASPI4B_DMA_CONTROLLER_BASE;
  resources->controller_size = (size_t)RASPI4B_DMA_CONTROLLER_SIZE;
  resources->channel_mask = mask;

  ret = dtb_translate_reg(fdt, second, 0, &address, &size);
  if (ret < 0 || address != RASPI4B_DMA_SECOND_BASE ||
      size != RASPI4B_DMA_SECOND_SIZE ||
      dtb_reg(fdt, second, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  resources->second_base = (uintptr_t)RASPI4B_DMA_SECOND_BASE;
  resources->second_size = (size_t)RASPI4B_DMA_SECOND_SIZE;
  resources->second_mask = second_mask;
  resources->second_valid = true;

  ret = dma_validate_interrupts(fdt, first, 11, expected_irq,
                                resources->irq);
  if (ret < 0)
    {
      return ret;
    }

  ret = dma_validate_interrupts(fdt, second, 4, expected_second_irq,
                                &resources->irq[11]);
  if (ret < 0)
    {
      return ret;
    }

  return 0;
}

int raspi4b_dma_translate_ram(const void *fdt, unsigned int fdt_size,
                              uintptr_t physical, size_t length,
                              uint32_t *dma_address)
{
  static const unsigned char expected_ranges[] =
    {
      0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00,
      0x7c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0xfc, 0x00, 0x00, 0x00, 0x03, 0x80, 0x00, 0x00
    };
  const void *ranges;
  unsigned long long address;
  int soc;
  int length_prop;
  int ret;

  if (fdt == NULL || dma_address == NULL || length == 0 ||
      dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  if (physical < CONFIG_RAM_START ||
      physical > CONFIG_RAM_END ||
      length > CONFIG_RAM_END - physical)
    {
    return -ERANGE;
    }

  soc = dtb_path_offset(fdt, "/soc");
  if (soc < 0 || dtb_parent(fdt, soc) != 0 ||
      dma_simple_bus(fdt, soc) != 1 ||
      dtb_address_cells(fdt, soc) != 1 ||
      dtb_size_cells(fdt, soc) != 1 ||
      dtb_address_cells(fdt, 0) != 2)
    {
      return -ENODEV;
    }

  ret = dma_no_iommu(fdt, soc);
  if (ret < 0)
    {
      return ret;
    }

  ranges = dtb_property(fdt, soc, "dma-ranges", &length_prop);
  if (ranges == NULL || length_prop != (int)sizeof(expected_ranges) ||
      memcmp(ranges, expected_ranges, sizeof(expected_ranges)) != 0)
    {
      return -ENOTSUP;
    }

  address = 0xc0000000ull + (unsigned long long)physical;
  if (address + length - 1 > UINT32_MAX)
    {
      return -ERANGE;
    }

  *dma_address = (uint32_t)address;
  return 0;
}

int raspi4b_dma_selftest(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_dma_test_result_s *result)
{
  struct raspi4b_dma_resources_s resources;
  struct bcm2835_dma_channel_s channel;
  struct bcm2835_dma_cb_s *control_block;
  struct bcm2835_dma_cb_s *chain;
  struct bcm2835_dma_segment_s segments[3];
  unsigned char *source;
  unsigned char *destination;
  unsigned int i;
  unsigned int channel_id;
  unsigned int copies = 0;
  uint32_t source_dma;
  uint32_t destination_dma;
  uint32_t control_dma;
  uint32_t chain_dma;
  bool idle;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  result->stage = 1;
  ret = raspi4b_dma_discover(fdt, fdt_size, &resources);
  if (ret < 0)
    {
      return ret;
    }

  result->stage = 2;
  source = kmm_memalign(64, 1024);
  destination = kmm_memalign(64, 1024);
  control_block = kmm_memalign(64, sizeof(*control_block));
  chain = kmm_memalign(64, 3u * sizeof(*chain));
  if (source == NULL || destination == NULL || control_block == NULL ||
      chain == NULL)
    {
      kmm_free(source);
      kmm_free(destination);
      kmm_free(control_block);
      kmm_free(chain);
      return -ENOMEM;
    }

  result->stage = 3;
  ret = -ENODEV;
  channel_id = 15;
  for (i = 0; i < 11; i++)
    {
      if ((resources.channel_mask & (1u << i)) == 0)
        {
          continue;
        }

      ret = bcm2835_dma_channel_initialize(&channel,
                                           resources.controller_base,
                                           resources.controller_size, i,
                                           false);
      if (ret < 0)
        {
          goto out;
        }

      ret = bcm2835_dma_channel_is_idle(&channel, &idle);
      if (ret < 0)
        {
          goto out;
        }

      if (idle)
        {
          channel_id = i;
          break;
        }
    }

  if (channel_id == 15)
    {
      ret = -EBUSY;
      goto out;
    }

  ret = bcm2835_dma_channel_reset(&channel);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 4;
  ret = raspi4b_dma_translate_ram(fdt, fdt_size, (uintptr_t)source,
                                 1024, &source_dma);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 5;
  ret = raspi4b_dma_translate_ram(fdt, fdt_size, (uintptr_t)destination,
                                 1024, &destination_dma);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 6;
  ret = raspi4b_dma_translate_ram(fdt, fdt_size,
                                 (uintptr_t)control_block,
                                 sizeof(*control_block), &control_dma);
  if (ret < 0)
    {
      goto out;
    }

  ret = raspi4b_dma_translate_ram(fdt, fdt_size, (uintptr_t)chain,
                                 3u * sizeof(*chain), &chain_dma);
  if (ret < 0)
    {
      goto out;
    }

  for (i = 0; i < 1024; i++)
    {
      source[i] = (unsigned char)(i * 37u + copies * 11u + 0x5au);
    }

  result->source_dma = source_dma;
  result->destination_dma = destination_dma;
  result->control_dma = control_dma;
  result->controller_enable =
    *(volatile uint32_t *)(resources.controller_base + 0xff0u);
  result->controller_int_status =
    *(volatile uint32_t *)(resources.controller_base + 0xfe0u);
  result->stage = 7;
  memset(destination, 0, 1024);
  ret = bcm2835_dma_memcpy(&channel, destination, destination_dma,
                           source, source_dma, 1024, control_block,
                           control_dma, 100000u);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 8;
  for (i = 0; i < 1024; i++)
    {
      if (destination[i] != source[i])
        {
          result->mismatch_index = i;
          result->mismatch_actual = destination[i];
          result->mismatch_expected = source[i];
          ret = -EIO;
          goto out;
        }
    }

  copies++;

  for (i = 0; i < 256; i++)
    {
      source[i] = (unsigned char)(255u - i);
    }

  result->stage = 9;
  memset(destination, 0, 256);
  ret = bcm2835_dma_memcpy(&channel, destination, destination_dma,
                           source, source_dma, 256, control_block,
                           control_dma, 100000u);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 10;
  for (i = 0; i < 256; i++)
    {
      if (destination[i] != source[i])
        {
          result->mismatch_index = i;
          result->mismatch_actual = destination[i];
          result->mismatch_expected = source[i];
          ret = -EIO;
          goto out;
        }
    }

  copies++;

  for (i = 0; i < 3; i++)
    {
      size_t offset = (size_t)i * 32u;
      size_t length = i == 2 ? 16u : 32u;
      unsigned char *chain_source = source + 512u + offset;
      unsigned char *chain_destination = destination + 512u + offset;

      for (size_t j = 0; j < length; j++)
        {
          chain_source[j] = (unsigned char)(0x31u + i * 17u + j);
        }

      segments[i] = (struct bcm2835_dma_segment_s)
      {
        .destination = chain_destination,
        .destination_dma = destination_dma + (uint32_t)(chain_destination -
                                                        destination),
        .source = chain_source,
        .source_dma = source_dma + (uint32_t)(chain_source - source),
        .length = length
      };
    }

  result->stage = 11;
  memset(destination + 512u, 0, 80u);
  ret = bcm2835_dma_memcpy_sg(&channel, segments, 3u, chain, chain_dma,
                              100000u);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 12;
  for (i = 0; i < 3; i++)
    {
      size_t length = segments[i].length;
      for (size_t j = 0; j < length; j++)
        {
          if (((unsigned char *)segments[i].destination)[j] !=
              ((const unsigned char *)segments[i].source)[j])
            {
              result->mismatch_index =
                (uint32_t)((unsigned char *)segments[i].destination -
                           destination) + (uint32_t)j;
              result->mismatch_actual =
                ((unsigned char *)segments[i].destination)[j];
              result->mismatch_expected =
                ((const unsigned char *)segments[i].source)[j];
              ret = -EIO;
              goto out;
            }
        }
    }

  copies++;
  result->chain_blocks = 3u;
  result->chain_bytes = 80u;
  result->chain_next = chain[0].next;
  result->channel = channel_id;
  result->lite = channel.lite;
  result->copies = copies;
  result->bytes = 1024;
  result->source_dma = source_dma;
  result->destination_dma = destination_dma;
  ret = 0;

out:
  if (control_block != NULL)
    {
      result->cb_info = control_block->info;
      result->cb_source = control_block->source;
      result->cb_destination = control_block->destination;
      result->cb_length = control_block->length;
    }

  if (channel_id != 15)
    {
      int reset_ret;
      result->last_cs = channel.last_cs;
      result->last_addr = channel.last_addr;
      result->last_debug = channel.last_debug;
      reset_ret = bcm2835_dma_channel_reset(&channel);
      if (reset_ret < 0 && ret == 0)
        {
          ret = reset_ret;
        }
    }

  kmm_free(control_block);
  kmm_free(chain);
  kmm_free(destination);
  kmm_free(source);
  return ret;
}
