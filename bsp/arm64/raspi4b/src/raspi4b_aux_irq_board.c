/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_irq_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"

#include "raspi4b_aux_irq_board.h"
#include "raspi4b_bus_dtb.h"

#define AUX_PATH "/soc/aux@7e215000"
#define AUX_OFFSET 0x215000u
#define AUX_SIZE 8u
#define AUX_IRQ_SPI 93u
#define AUX_IRQ_LINE 125u

static int aux_board_gic_attach(void *context, xcpt_t handler, void *argument)
{
  if (context != NULL || handler == NULL)
    {
      return -EINVAL;
    }
  return irq_attach_exclusive((int)AUX_IRQ_LINE, handler, argument);
}

static int aux_board_gic_detach(void *context, xcpt_t handler, void *argument)
{
  if (context != NULL || handler == NULL)
    {
      return -EINVAL;
    }
  return irq_detach_exclusive((int)AUX_IRQ_LINE, handler, argument);
}

static void aux_board_gic_enable(void *context)
{
  (void)context;
  up_enable_irq((int)AUX_IRQ_LINE);
}

static void aux_board_gic_disable(void *context)
{
  (void)context;
  up_disable_irq((int)AUX_IRQ_LINE);
}

static int aux_board_mmio_read(void *context, uintptr_t address,
                               uint32_t *value)
{
  (void)context;
  if (value == NULL || address != CONFIG_DEVICEIO_BASEADDR + AUX_OFFSET ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE)
    {
      return -EINVAL;
    }
  *value = getreg32(address);
  return 0;
}

static void aux_board_mmio_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static const struct raspi4b_aux_irq_gic_ops_s g_aux_gic_ops =
{
  .attach = aux_board_gic_attach,
  .detach = aux_board_gic_detach,
  .enable = aux_board_gic_enable,
  .disable = aux_board_gic_disable
};

static const struct raspi4b_aux_irq_mmio_ops_s g_aux_mmio_ops =
{
  .read = aux_board_mmio_read,
  .barrier = aux_board_mmio_barrier
};

int raspi4b_aux_irq_board_ops(struct raspi4b_aux_irq_config_s *config)
{
  if (config == NULL)
    {
      return -EINVAL;
    }
  config->aux_base = CONFIG_DEVICEIO_BASEADDR + AUX_OFFSET;
  config->aux_size = AUX_SIZE;
  config->gic = g_aux_gic_ops;
  config->mmio = g_aux_mmio_ops;
  return 0;
}

static int aux_board_validate(const void *fdt, unsigned int size,
                              uintptr_t *base)
{
  int aux;
  int soc;
  unsigned long long address, length;
  uint32_t cells;
  int ret;

  if (fdt == NULL || base == NULL || size == 0 || dtb_check(fdt, size) < 0)
    {
      return -EINVAL;
    }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  soc = dtb_path_offset(fdt, "/soc");
  aux = dtb_path_offset(fdt, AUX_PATH);
  if (soc < 0 || aux < 0 || dtb_parent(fdt, aux) != soc ||
      raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1 ||
      raspi4b_bus_dtb_compatible(fdt, aux, "brcm,bcm2835-aux") != 1)
    {
      return -ENODEV;
    }
  ret = raspi4b_bus_dtb_u32(fdt, aux, "#clock-cells", &cells);
  if (ret == 0 && cells != 1u)
    {
      return -EINVAL;
    }
  ret = dtb_translate_reg(fdt, aux, 0, &address, &length);
  if (ret < 0 || address != CONFIG_DEVICEIO_BASEADDR + AUX_OFFSET ||
      length != AUX_SIZE ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      length > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return ret < 0 ? ret : -EINVAL;
    }
  *base = (uintptr_t)address;
  return 0;
}

int raspi4b_aux_irq_initialize_board(struct raspi4b_aux_irq_s *owner)
{
  struct raspi4b_aux_irq_config_s config;
  uintptr_t base = 0;
  int ret;

  if (owner == NULL || owner->identity != NULL)
    {
      return -EINVAL;
    }
  ret = aux_board_validate(fdt_get(), fdt_get_size(), &base);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_aux_irq_board_ops(&config);
  if (ret < 0)
    {
      return ret;
    }
  config.aux_base = base;
  return raspi4b_aux_irq_initialize(owner, &config);
}
