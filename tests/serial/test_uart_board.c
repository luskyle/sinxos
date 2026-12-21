/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_uart_resources.h"

#define TREE_SIZE 131072u

static unsigned char g_source[TREE_SIZE];
static unsigned char g_tree[TREE_SIZE];
static unsigned int g_source_size;

static void fresh(void)
{
  memset(g_tree, 0, sizeof(g_tree));
  assert(fdt_open_into(g_source, g_tree, sizeof(g_tree)) == 0);
}

static int node(const char *path)
{
  int result = fdt_path_offset(g_tree, path);
  assert(result >= 0);
  return result;
}

static uint32_t get_u32(int offset, const char *name)
{
  int length = 0;
  const fdt32_t *p = fdt_getprop(g_tree, offset, name, &length);
  assert(p != NULL && length == 4);
  return fdt32_to_cpu(*p);
}

static void set_u32(int offset, const char *name, uint32_t value)
{
  fdt32_t encoded = cpu_to_fdt32(value);
  assert(fdt_setprop(g_tree, offset, name, &encoded, sizeof(encoded)) == 0);
}

static void set_cells(int offset, const char *name, const uint32_t *values,
                      unsigned int count)
{
  fdt32_t encoded[8];
  assert(count <= 8);
  for (unsigned int i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }
  assert(fdt_setprop(g_tree, offset, name, encoded,
                     count * sizeof(encoded[0])) == 0);
}

static void valid_uart(unsigned int uart)
{
  struct raspi4b_uart_resources_s r;
  memset(&r, 0xaa, sizeof(r));
  assert(raspi4b_uart_resources(g_tree, fdt_totalsize(g_tree), uart, &r) ==
         0);
  assert(r.uart == uart && r.base == 0xfe201400u + (uart - 2u) * 0x200u &&
         r.size == 0x200u && r.irq == 153u && r.clock_id == 19u &&
         r.apb_clock_id == 20u && r.gpio_base == 0xfe200000u &&
         r.gpio_size == 0xb4u && r.pin_count == 2u && !r.flow_control);
  unsigned int tx = (uart - 2u) * 4u;
  assert(r.pins[0].pin == tx && r.pins[1].pin == tx + 1u);
  assert(r.pins[0].function == 3u && r.pins[1].function == 3u);
  assert((!r.pins[0].pull_present || r.pins[0].pull == 0u) &&
         (!r.pins[1].pull_present || r.pins[1].pull == 1u));
}

static void reject(unsigned int uart, int expected)
{
  struct raspi4b_uart_resources_s r;
  const struct raspi4b_uart_resources_s sentinel =
    { .base = 0x1234u, .uart = 99u, .pin_count = 99u };
  r = sentinel;
  int ret = raspi4b_uart_resources(g_tree, fdt_totalsize(g_tree), uart, &r);
  assert(ret == expected);
  assert(memcmp(&r, &sentinel, sizeof(r)) == 0);
}

int main(int argc, char **argv)
{
  assert(argc >= 2);
  FILE *input = fopen(argv[1], "rb");
  assert(input != NULL);
  g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source), input);
  assert(g_source_size > 0 && fclose(input) == 0 &&
         fdt_check_full(g_source, g_source_size) == 0);

  for (unsigned int uart = 2u; uart <= 5u; uart++)
    {
      fresh();
      valid_uart(uart);
    }
  fresh();
  reject(1u, -ENOTSUP);
  reject(6u, -ENOTSUP);
  assert(raspi4b_uart_resources(NULL, g_source_size, 2u, NULL) == -EINVAL);

  const char *path = "/soc/serial@7e201400";
  int serial = -1;
  fresh(); serial=node(path);
  assert(fdt_setprop_string(g_tree,serial,"status","disabled")==0);
  reject(2u,-ENODEV);

  fresh(); serial=node(path);
  assert(fdt_setprop_string(g_tree,serial,"compatible","arm,primecell")==0);
  reject(2u,-ENODEV);

  fresh(); serial=node(path);
  set_cells(serial,"reg",(uint32_t[]){0x7e201408u,0x200u},2u);
  reject(2u,-EINVAL);
  fresh(); serial=node(path);
  set_cells(serial,"reg",(uint32_t[]){0x7e201400u,0x201u},2u);
  reject(2u,-EINVAL);

  fresh(); serial=node(path);
  set_cells(serial,"interrupts",(uint32_t[]){0,0x7au,4},3u);
  reject(2u,-EINVAL);
  fresh(); serial=node(path);
  set_cells(serial,"interrupts",(uint32_t[]){0,0x79u,0},3u);
  reject(2u,-EINVAL);
  fresh(); serial=node(path);
  set_cells(serial,"interrupts",(uint32_t[]){0,0x79u,4,0,0x79u,4},6u);
  reject(2u,-EINVAL);

  fresh(); serial=node(path);
  uint32_t clock_phandle = get_u32(node("/soc/cprman@7e101000"),"phandle");
  set_cells(serial,"clocks",(uint32_t[]){clock_phandle,18u,clock_phandle,20u},4u);
  reject(2u,-EINVAL);
  fresh(); serial=node(path);
  set_cells(serial,"clocks",(uint32_t[]){clock_phandle,19u,clock_phandle,21u},4u);
  reject(2u,-EINVAL);
  fresh(); serial=node(path);
  assert(fdt_setprop_string(g_tree,serial,"clock-names","wrong")==0);
  reject(2u,-EINVAL);
  fresh(); serial=node(path);
  set_u32(serial,"arm,primecell-periphid",0x241012u);
  reject(2u,-EINVAL);
  fresh(); serial=node(path);
  set_cells(serial,"dmas",(uint32_t[]){1,2,3,4},4u);
  reject(2u,-ENOTSUP);

  int group = -1;
  fresh(); group=node("/soc/gpio@7e200000/uart2-pins");
  set_u32(group,"brcm,function",2u);
  reject(2u,-ENOTSUP);
  fresh(); group=node("/soc/gpio@7e200000/uart2-pins");
  set_cells(group,"brcm,pull",(uint32_t[]){2u,0u},2u);
  reject(2u,-ENOTSUP);
  fresh(); group=node("/soc/gpio@7e200000/uart2-pins");
  set_cells(group,"brcm,pins",(uint32_t[]){0u,2u},2u);
  reject(2u,-ENOTSUP);
  fresh(); group=node("/soc/gpio@7e200000/uart2-pins");
  set_cells(group,"brcm,pins",(uint32_t[]){0u,1u,2u},3u);
  set_cells(group,"brcm,pull",(uint32_t[]){0u,2u,2u},3u);
  reject(2u,-ENOTSUP);

  fresh(); serial=node(path);
  int flow=node("/soc/gpio@7e200000/uart2-flow");
  set_u32(serial,"pinctrl-0",get_u32(flow,"phandle"));
  struct raspi4b_uart_resources_s r;
  assert(raspi4b_uart_resources(g_tree,fdt_totalsize(g_tree),2u,&r)==0);
  assert(r.pin_count==4u && r.flow_control);
  for (unsigned int i=0;i<4u;i++)
    assert(r.pins[i].pin==i && r.pins[i].function==3u &&
           r.pins[i].pull==(i==1u||i==2u?1u:0u));

  fresh();
  int other=fdt_add_subnode(g_tree,node("/soc"),"other");
  assert(other>=0);
  assert(fdt_setprop_string(g_tree,other,"compatible","test,consumer")==0);
  group=node("/soc/gpio@7e200000/uart2-pins");
  set_u32(other,"pinctrl-0",get_u32(group,"phandle"));
  reject(2u,-EBUSY);

  if (argc == 3)
    {
      input=fopen(argv[2],"rb");
      assert(input!=NULL);
      g_source_size=(unsigned int)fread(g_source,1,sizeof(g_source),input);
      assert(g_source_size>0 && fclose(input)==0 &&
             fdt_check_full(g_source,g_source_size)==0);
      fresh();
      for (unsigned int uart=2u;uart<=5u;uart++) reject(uart,-ENODEV);
    }

  puts("Pi 4B PL011 UART2..5 resource tests passed.");
  return 0;
}
