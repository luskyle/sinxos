/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_gpio_irq_resources.h"

#define GPIO "/soc/gpio@7e200000"
#define GIC "/soc/interrupt-controller@40041000"
#define SOC "/soc"

static unsigned char buffer[131072] __attribute__((aligned(8)));
static unsigned char before[sizeof(buffer)];
static void *fixture;
static unsigned int cases;

static int node(const char *path)
{
  int result = fdt_path_offset(buffer, path);
  assert(result >= 0);
  return result;
}

static void reset(void)
{
  memset(buffer, 0, sizeof(buffer));
  assert(fdt_open_into(fixture, buffer, sizeof(buffer)) == 0);
}

static void cells(const char *path, const char *name,
                  const uint32_t *values, unsigned int count)
{
  fdt32_t encoded[16];
  assert(count <= 16);
  for (unsigned int i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }
  assert(fdt_setprop(buffer, node(path), name, encoded, count * 4) == 0);
}

static void one(const char *path, const char *name, uint32_t value)
{
  cells(path, name, &value, 1);
}

static void string(const char *path, const char *name, const char *value)
{
  assert(fdt_setprop_string(buffer, node(path), name, value) == 0);
}

static struct raspi4b_gpio_irq_resources_s discover(int expected)
{
  struct raspi4b_gpio_irq_resources_s original;
  struct raspi4b_gpio_irq_resources_s result;
  memset(&result, 0xaa, sizeof(result));
  original = result;
  memcpy(before, buffer, sizeof(buffer));
  int ret = raspi4b_gpio_irq_resources(buffer, sizeof(buffer), &result);
  if (ret != expected)
    {
      fprintf(stderr, "case=%u expected=%d got=%d\n", cases, expected, ret);
    }
  assert(ret == expected);
  assert(memcmp(before, buffer, sizeof(buffer)) == 0);
  if (ret < 0)
    {
      assert(memcmp(&result, &original, sizeof(result)) == 0);
    }
  cases++;
  return result;
}

static void valid_and_arguments(void)
{
  struct raspi4b_gpio_irq_resources_s r;
  reset();
  r = discover(0);
  assert(r.base == 0xfe200000 && r.declared_size == 0xb4 &&
         r.access_size == 0xf4 && r.node == node(GPIO));
  assert(r.irq[0] == 145 && r.irq[1] == 146);
  assert(r.flags[0] == 4 && r.flags[1] == 4);

  assert(raspi4b_gpio_irq_resources(NULL, sizeof(buffer), &r) == -EINVAL);
  assert(raspi4b_gpio_irq_resources(buffer, sizeof(buffer), NULL) == -EINVAL);
  assert(raspi4b_gpio_irq_resources(buffer, 8, &r) == -EINVAL);
}

static void invalid_properties(void)
{
  for (unsigned int i = 0; i < 19; i++)
    {
      reset();
      int expected = -EINVAL;
      if (i == 0)
        {
          string("/", "compatible", "raspberrypi,4-compute-module");
          expected = -ENODEV;
        }
      else if (i == 1)
        {
          string(GPIO, "compatible", "brcm,bcm2835-gpio");
          expected = -ENODEV;
        }
      else if (i == 2)
        {
          string(GPIO, "status", "disabled");
          expected = -ENODEV;
        }
      else if (i == 3)
        {
          string(SOC, "status", "disabled");
          expected = -ENODEV;
        }
      else if (i == 4)
        {
          assert(fdt_delprop(buffer, node(GPIO),
                             "interrupt-controller") == 0);
        }
      else if (i == 5)
        {
          one(GPIO, "interrupt-controller", 1);
        }
      else if (i == 6)
        {
          assert(fdt_delprop(buffer, node(GPIO),
                             "#interrupt-cells") == 0);
        }
      else if (i == 7)
        {
          one(GPIO, "#interrupt-cells", 3);
        }
      else if (i == 8)
        {
          assert(fdt_delprop(buffer, node(GPIO), "interrupts") == 0);
        }
      else if (i == 9)
        {
          cells(GPIO, "interrupts", (uint32_t[]){0, 112, 4, 0, 114, 4}, 6);
        }
      else if (i == 10)
        {
          cells(GPIO, "interrupts", (uint32_t[]){0, 113, 4, 0, 115, 4}, 6);
        }
      else if (i == 11)
        {
          cells(GPIO, "interrupts", (uint32_t[]){0, 113, 4, 0, 114, 8}, 6);
        }
      else if (i == 12)
        {
          cells(GPIO, "interrupts",
                (uint32_t[]){0, 113, 4, 0, 114, 4, 0, 116, 4}, 9);
        }
      else if (i == 13)
        {
          cells(GPIO, "interrupts", (uint32_t[]){0, 114, 4, 0, 113, 4}, 6);
        }
      else if (i == 14)
        {
          string(GIC, "status", "disabled");
        }
      else if (i == 15)
        {
          cells(GPIO, "reg", (uint32_t[]){0x7e200000, 0x90}, 2);
          expected = -EINVAL;
        }
      else if (i == 16)
        {
          cells(GPIO, "interrupts-extended",
                (uint32_t[]){0x1, 0, 113, 4, 0x1, 0, 114, 4}, 8);
        }
      else if (i == 17)
        {
          one(GPIO, "#gpio-cells", 3);
        }
      else
        {
          /* An unrelated controller interrupt is not the GPIO bank pair. */
          cells(GPIO, "interrupts",
                (uint32_t[]){0, 113, 4, 1, 15, 4}, 6);
        }
      discover(expected);
    }

  reset();
  int duplicate = fdt_add_subnode(buffer, node(SOC), "gpio@7e200040");
  assert(duplicate >= 0);
  string("/soc/gpio@7e200040", "compatible", "brcm,bcm2711-gpio");
  discover(-ENODEV);
}

int main(int argc, char **argv)
{
  FILE *file;
  long length;
  (void)argc;
  assert(argv[1] != NULL);
  file = fopen(argv[1], "rb");
  assert(file != NULL);
  assert(fseek(file, 0, SEEK_END) == 0);
  length = ftell(file);
  assert(length > 0 && (size_t)length <= sizeof(buffer));
  assert(fseek(file, 0, SEEK_SET) == 0);
  assert(fread(buffer, 1, (size_t)length, file) == (size_t)length);
  assert(fclose(file) == 0);
  fixture = malloc((size_t)length);
  assert(fixture != NULL);
  memcpy(fixture, buffer, (size_t)length);
  valid_and_arguments();
  invalid_properties();
  free(fixture);
  printf("BCM2711 GPIO IRQ resource tests passed (%u cases).\n", cases);
  return 0;
}
