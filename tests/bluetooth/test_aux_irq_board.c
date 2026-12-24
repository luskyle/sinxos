/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <libfdt.h>

#include "sinxos/arch/irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_aux_irq_board.h"

static unsigned char fixture[262144];

const void *fdt_get(void)
{
  return fixture;
}

unsigned int fdt_get_size(void)
{
  return (unsigned int)fdt_totalsize(fixture);
}

bool up_interrupt_context(void)
{
  return false;
}

uint32_t getreg32(unsigned long address)
{
  (void)address;
  assert(0);
  return 0;
}

void putreg32(uint32_t value, unsigned long address)
{
  (void)value;
  (void)address;
  assert(0);
}

void up_enable_irq(int irq)
{
  (void)irq;
  assert(0);
}

void up_disable_irq(int irq)
{
  (void)irq;
  assert(0);
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *arg)
{
  (void)handler;
  (void)arg;
  assert(irq == 125);
  return -EBUSY;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *arg)
{
  (void)handler;
  (void)arg;
  assert(irq == 125);
  return 0;
}

int main(int argc, char **argv)
{
  FILE *file;
  long length;
  struct raspi4b_aux_irq_s owner;
  struct raspi4b_aux_irq_config_s config;

  assert(argc == 2);
  file = fopen(argv[1], "rb");
  assert(file != NULL && !fseek(file, 0, SEEK_END));
  length = ftell(file);
  assert(length > 0 && (size_t)length < sizeof(fixture));
  rewind(file);
  assert(fread(fixture, 1, (size_t)length, file) == (size_t)length);
  assert(!fclose(file));
  assert(!fdt_check_header(fixture));

  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_aux_irq_initialize_board(NULL) == -EINVAL);
  assert(raspi4b_aux_irq_initialize_board(&owner) == 0);
  assert(owner.ready && owner.identity == &owner && !owner.attached &&
         !owner.enabled);
  assert(owner.aux_base == 0xfe215000u && owner.aux_size == 8u);
  assert(owner.gic.attach != NULL && owner.gic.detach != NULL &&
         owner.gic.enable != NULL && owner.gic.disable != NULL);
  assert(owner.mmio.read != NULL && owner.mmio.barrier != NULL);
  /* Second initialize on an already-owned object is rejected. */
  assert(raspi4b_aux_irq_initialize_board(&owner) == -EINVAL);

  /* Board ops bind without any DTB or hardware access. */
  memset(&config, 0, sizeof(config));
  assert(raspi4b_aux_irq_board_ops(NULL) == -EINVAL);
  assert(raspi4b_aux_irq_board_ops(&config) == 0);
  assert(config.aux_base == 0xfe215000u && config.aux_size == 8u &&
         config.gic.attach != NULL && config.mmio.read != NULL);

  puts("Raspberry Pi 4B AUX IRQ board binding tests passed.");
  return 0;
}
