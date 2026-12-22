/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pmu.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_pmu.h"

static uint32_t pmu_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int pmu_unique_compatible(const void *fdt, int node,
                                 const char *compatible)
{
  int match = dtb_next_compatible(fdt, -1, compatible);

  if (match < 0)
    {
      return match == DTB_ERR_NOTFOUND ? -ENODEV : match;
    }

  if (match != node)
    {
      return -ENODEV;
    }

  match = dtb_next_compatible(fdt, node, compatible);
  return match == DTB_ERR_NOTFOUND ? 0 :
         (match < 0 ? match : -EINVAL);
}

int raspi4b_pmu_discover(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_pmu_resources_s *resources)
{
  static const char *const cpu_paths[RASPI4B_PMU_CPUS] =
  {
    "/cpus/cpu@0", "/cpus/cpu@1", "/cpus/cpu@2", "/cpus/cpu@3"
  };
  const unsigned char *property;
  struct raspi4b_pmu_resources_s result;
  int cpus;
  int node;
  int length;
  int ret;
  unsigned int i;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  memset(&result, 0, sizeof(result));
  result.node = -1;
  for (i = 0; i < RASPI4B_PMU_CPUS; i++)
    {
      result.cpu_nodes[i] = -1;
    }

  node = dtb_path_offset(fdt, "/arm-pmu");
  cpus = dtb_path_offset(fdt, "/cpus");
  if (node < 0 || cpus < 0 ||
      dtb_parent(fdt, node) != 0 ||
      dtb_node_available_recursive(fdt, node) != 1)
    {
      return -ENODEV;
    }

  ret = pmu_unique_compatible(fdt, node, "arm,cortex-a72-pmu");
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu_unique_compatible(fdt, node, "arm,armv8-pmuv3");
  if (ret < 0)
    {
      return ret;
    }

  property = dtb_property(fdt, node, "reg", &length);
  if (property != NULL || length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, node, "interrupt-affinity", &length);
  if (property == NULL || length !=
      (int)(RASPI4B_PMU_CPUS * sizeof(uint32_t)))
    {
      return -EINVAL;
    }

  for (i = 0; i < RASPI4B_PMU_CPUS; i++)
    {
      int cpu = dtb_path_offset(fdt, cpu_paths[i]);

      if (cpu < 0 || dtb_parent(fdt, cpu) != cpus ||
          dtb_node_available_recursive(fdt, cpu) != 1 ||
          dtb_phandle_node(fdt, pmu_be32(property + i * 4u)) != cpu)
        {
          return -EINVAL;
        }

      result.cpu_nodes[i] = cpu;
    }

  property = dtb_property(fdt, node, "interrupts", &length);
  if (property == NULL || length != (int)(RASPI4B_PMU_CPUS * 3u * 4u))
    {
      return -EINVAL;
    }

  for (i = 0; i < RASPI4B_PMU_CPUS; i++)
    {
      unsigned int interrupt;
      unsigned int flags;

      ret = dtb_gicv2_interrupt(fdt, node, i, &interrupt, &flags);
      if (ret < 0 || interrupt != RASPI4B_PMU_INTERRUPT_BASE + i ||
          flags != 4u)
        {
          return ret < 0 ? ret : -EINVAL;
        }

      result.interrupts[i] = interrupt;
      result.flags[i] = flags;
    }

  result.node = node;
  result.cpus = RASPI4B_PMU_CPUS;
  *resources = result;
  return 0;
}
