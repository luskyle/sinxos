/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_pmu.h"

static unsigned char *fixture;
static unsigned char buffer[32768] __attribute__((aligned(8)));

static int node(const char *path)
{
  int result = fdt_path_offset(buffer, path);
  assert(result >= 0);
  return result;
}

static void reset_blob(void)
{
  assert(fdt_open_into(fixture, buffer, sizeof(buffer)) == 0);
}

static void expect_failure(const char *name, int expected)
{
  struct raspi4b_pmu_resources_s result;

  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_pmu_discover(buffer, sizeof(buffer), &result) == expected);
  for (unsigned int i = 0; i < sizeof(result); i++)
    {
      assert(((unsigned char *)&result)[i] == 0xa5);
    }
  (void)name;
  reset_blob();
}

static void expect_rejected(const char *name)
{
  struct raspi4b_pmu_resources_s result;

  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_pmu_discover(buffer, sizeof(buffer), &result) < 0);
  for (unsigned int i = 0; i < sizeof(result); i++)
    {
      assert(((unsigned char *)&result)[i] == 0xa5);
    }
  (void)name;
  reset_blob();
}

static void load_fixture(const char *path, unsigned char **output,
                         size_t *size)
{
  FILE *input = fopen(path, "rb");
  long length;

  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  length = ftell(input);
  assert(length > 0 && length <= 65536);
  rewind(input);
  *output = malloc((size_t)length);
  assert(*output != NULL);
  assert(fread(*output, 1, (size_t)length, input) == (size_t)length);
  assert(fclose(input) == 0);
  *size = (size_t)length;
  assert(fdt_check_header(*output) == 0);
}

int main(int argc, char **argv)
{
  static const unsigned char both_compat[] =
    "arm,cortex-a72-pmu\0arm,armv8-pmuv3\0";
  static const uint32_t expected_interrupts[] =
    { 48, 49, 50, 51 };
  struct raspi4b_pmu_resources_s result;
  uint32_t cells[12];
  uint32_t affinity[4];
  const uint32_t *original_affinity;
  size_t fixture_size;
  int length;

  assert(argc == 2 || argc == 3);
  load_fixture(argv[1], &fixture, &fixture_size);
  reset_blob();

  assert(raspi4b_pmu_discover(NULL, sizeof(buffer), &result) == -EINVAL);
  assert(raspi4b_pmu_discover(buffer, sizeof(buffer), NULL) == -EINVAL);
  assert(raspi4b_pmu_discover(buffer, 4, &result) == -EINVAL);

  assert(raspi4b_pmu_discover(buffer, sizeof(buffer), &result) == 0);
  assert(result.node == node("/arm-pmu"));
  assert(result.cpus == RASPI4B_PMU_CPUS);
  for (unsigned int i = 0; i < RASPI4B_PMU_CPUS; i++)
    {
      char path[32];
      snprintf(path, sizeof(path), "/cpus/cpu@%u", i);
      assert(result.interrupts[i] == expected_interrupts[i]);
      assert(result.flags[i] == 4u);
      assert(result.cpu_nodes[i] == node(path));
    }

  assert(fdt_setprop_string(buffer, node("/arm-pmu"), "compatible",
                            "arm,cortex-a72-pmu") == 0);
  expect_failure("missing-pmuv3", -ENODEV);

  assert(fdt_setprop(buffer, node("/arm-pmu"), "compatible",
                     both_compat, sizeof(both_compat)) == 0);
  assert(fdt_setprop_string(buffer, node("/arm-pmu"), "status",
                            "disabled") == 0);
  expect_failure("disabled", -ENODEV);

  assert(fdt_setprop_string(buffer, node("/arm-pmu"), "compatible",
                            "arm,armv8-pmuv3") == 0);
  expect_failure("missing-a72", -ENODEV);

  cells[0] = cpu_to_fdt32(1);
  assert(fdt_setprop(buffer, node("/arm-pmu"), "reg", cells, 4) == 0);
  expect_failure("reg", -EINVAL);

  assert(fdt_setprop(buffer, node("/arm-pmu"), "interrupt-affinity",
                     (const uint32_t[3]){0, 0, 0}, 12) == 0);
  expect_failure("affinity-length", -EINVAL);

  original_affinity = fdt_getprop(buffer, node("/arm-pmu"),
                                  "interrupt-affinity", &length);
  assert(original_affinity != NULL && length == 16);
  memcpy(affinity, original_affinity, sizeof(affinity));
  affinity[3] = affinity[0];
  assert(fdt_setprop(buffer, node("/arm-pmu"), "interrupt-affinity",
                     affinity, sizeof(affinity)) == 0);
  expect_failure("affinity-duplicate", -EINVAL);

  affinity[3] = fdt_get_phandle(buffer, node("/interrupt-controller@40041000"));
  assert(affinity[3] != 0);
  assert(fdt_setprop(buffer, node("/arm-pmu"), "interrupt-affinity",
                     affinity, sizeof(affinity)) == 0);
  expect_failure("affinity-wrong-node", -EINVAL);

  for (unsigned int i = 0; i < 4; i++)
    {
      cells[3 * i] = cpu_to_fdt32(0);
      cells[3 * i + 1] = cpu_to_fdt32(16 + i);
      cells[3 * i + 2] = cpu_to_fdt32(4);
    }
  assert(fdt_setprop(buffer, node("/arm-pmu"), "interrupts",
                     cells, 9u * sizeof(uint32_t)) == 0);
  expect_failure("interrupt-count", -EINVAL);

  cells[2] = cpu_to_fdt32(1);
  assert(fdt_setprop(buffer, node("/arm-pmu"), "interrupts",
                     cells, sizeof(cells)) == 0);
  expect_failure("interrupt-flags", -EINVAL);

  cells[2] = cpu_to_fdt32(4);
  cells[4] = cpu_to_fdt32(18);
  assert(fdt_setprop(buffer, node("/arm-pmu"), "interrupts",
                     cells, sizeof(cells)) == 0);
  expect_failure("interrupt-id", -EINVAL);

  {
    int duplicate = fdt_add_subnode(buffer, 0, "arm-pmu-duplicate");
    assert(duplicate >= 0);
    assert(fdt_setprop(buffer, duplicate, "compatible",
                       both_compat, sizeof(both_compat)) == 0);
    expect_rejected("duplicate-node");
  }

  free(fixture);

  if (argc == 3)
    {
      size_t fdt_size;

      load_fixture(argv[2], &fixture, &fdt_size);
      assert(raspi4b_pmu_discover(fixture, (unsigned int)fdt_size,
                                  &result) == 0);
      assert(result.cpus == RASPI4B_PMU_CPUS);
      for (unsigned int i = 0; i < 4; i++)
        {
          assert(result.interrupts[i] == expected_interrupts[i]);
          assert(result.flags[i] == 4u);
        }
      free(fixture);
    }

  return 0;
}
