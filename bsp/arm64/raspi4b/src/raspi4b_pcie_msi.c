/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pcie_msi.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_pcie.h"
#include "raspi4b_pcie_msi.h"

static bool valid(const struct raspi4b_pcie_msi_board_s *board)
{
  return board != NULL && board->identity == board && board->ready;
}

static int board_gic_attach(void *context, unsigned int irq, xcpt_t handler,
                            void *argument)
{
  struct raspi4b_pcie_msi_board_s *board = context;

  if (!valid(board) || irq != board->gic_irq || handler == NULL ||
      argument == NULL)
    {
      return -EINVAL;
    }
  if (board->gic_attached)
    {
      return -EBUSY;
    }
  int ret = irq_attach_exclusive((int)irq, handler, argument);
  if (ret == 0)
    {
      board->gic_attached = 1u;
    }
  return ret < 0 ? ret : 0;
}

static int board_gic_detach(void *context, unsigned int irq, xcpt_t handler,
                            void *argument)
{
  struct raspi4b_pcie_msi_board_s *board = context;

  if (!valid(board) || irq != board->gic_irq || handler == NULL ||
      argument == NULL)
    {
      return -EINVAL;
    }
  int ret = irq_detach_exclusive((int)irq, handler, argument);
  if (ret == 0)
    {
      board->gic_attached = 0;
    }
  return ret;
}

static int board_gic_enable(void *context, unsigned int irq)
{
  struct raspi4b_pcie_msi_board_s *board = context;

  if (!valid(board) || irq != board->gic_irq)
    {
      return -EINVAL;
    }
  up_enable_irq((int)irq);
  board->gic_enabled = 1u;
  return 0;
}

static int board_gic_disable(void *context, unsigned int irq)
{
  struct raspi4b_pcie_msi_board_s *board = context;

  if (!valid(board) || irq != board->gic_irq)
    {
      return -EINVAL;
    }
  up_disable_irq((int)irq);
  board->gic_enabled = 0;
  return 0;
}

int raspi4b_pcie_msi_board_initialize(
  struct raspi4b_pcie_msi_board_s *board,
  struct pcie_brcmstb_s *pcie,
  const void *fdt, unsigned int fdt_size,
  unsigned int bus, unsigned int devfn,
  unsigned int capability_offset, unsigned int vector,
  bcm2711_pcie_msi_handler_t handler, void *handler_context)
{
  struct raspi4b_pcie_resources_s resources;
  int ret;

  if (board == NULL || board->identity != NULL || pcie == NULL ||
      handler == NULL || vector >= 32u)
    {
      return -EINVAL;
    }
  ret = raspi4b_pcie_resources(fdt, fdt_size, &resources);
  if (ret < 0)
    {
      return ret;
    }
  memset(board, 0, sizeof(*board));
  board->gic_irq = resources.irq[1];
  board->gic = (struct bcm2711_pcie_msi_gic_ops_s)
    {
      .attach = board_gic_attach,
      .detach = board_gic_detach,
      .enable = board_gic_enable,
      .disable = board_gic_disable,
    };
  board->gic_attached = 0;
  board->gic_enabled = 0;
  board->identity = board;
  ret = pcie_msi_session_initialize(&board->session, pcie, &board->gic,
                                    board, board->gic_irq, bus, devfn,
                                    capability_offset, vector, handler,
                                    handler_context);
  if (ret < 0)
    {
      memset(board, 0, sizeof(*board));
      return ret;
    }
  board->ready = true;
  return 0;
}

int raspi4b_pcie_msi_board_start(struct raspi4b_pcie_msi_board_s *board)
{
  int ret;

  if (!valid(board) || board->active || board->fault)
    {
      return -EINVAL;
    }
  ret = pcie_msi_session_start(&board->session);
  if (ret < 0)
    {
      board->last_error = ret;
      board->fault = true;
      return ret;
    }
  board->active = true;
  return 0;
}

int raspi4b_pcie_msi_board_stop(struct raspi4b_pcie_msi_board_s *board)
{
  int ret;

  if (!valid(board) || board->fault)
    {
      return -EINVAL;
    }
  if (!board->active)
    {
      return 0;
    }
  ret = pcie_msi_session_stop(&board->session);
  if (ret < 0)
    {
      board->last_error = ret;
      board->fault = true;
      return ret;
    }
  board->active = false;
  return 0;
}

int raspi4b_pcie_msi_board_recover(struct raspi4b_pcie_msi_board_s *board)
{
  int ret;

  if (!valid(board) || !board->fault)
    {
      return -EINVAL;
    }
  ret = pcie_msi_session_recover(&board->session);
  if (ret < 0)
    {
      board->last_error = ret;
      return ret;
    }
  board->active = false;
  board->fault = false;
  board->last_error = 0;
  return 0;
}

int raspi4b_pcie_msi_board_close(struct raspi4b_pcie_msi_board_s *board)
{
  int ret;

  if (!valid(board) || board->fault || board->active)
    {
      return -EINVAL;
    }
  ret = pcie_msi_session_close(&board->session);
  if (ret < 0)
    {
      board->last_error = ret;
      board->fault = true;
      return ret;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}
