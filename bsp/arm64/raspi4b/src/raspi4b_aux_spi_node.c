/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_node.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/spi/spi_master.h"
#include "sinxos/string.h"

#include "raspi4b_aux_spi_node.h"

struct plan_s
{
  struct spi_trans_s transfer;
  size_t offset;
};

static bool valid(const struct raspi4b_aux_spi_node_s *node)
{
  return node != NULL && node->identity == node;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *left, size_t left_size,
                     const void *right, size_t right_size)
{
  return (uintptr_t)left < (uintptr_t)right + right_size &&
         (uintptr_t)right < (uintptr_t)left + left_size;
}

static int plan_sequence(struct raspi4b_aux_spi_node_s *node,
                         const struct spi_sequence_s *sequence,
                         struct plan_s *plan, size_t *total,
                         unsigned int *chip_select)
{
  if (sequence == NULL || wraps(sequence, sizeof(*sequence)) ||
      overlaps(sequence, sizeof(*sequence), node, sizeof(*node)))
    {
      return -EINVAL;
    }
  if (sequence->ntrans == 0 || sequence->trans == NULL)
    {
      return -EINVAL;
    }
  if (sequence->ntrans > RASPI4B_AUX_SPI_NODE_MAX_TRANSFERS)
    {
      return -E2BIG;
    }
  if (sequence->nbits != 8 || (sequence->mode != 0 && sequence->mode != 2))
    {
      return -ENOTSUP;
    }
  if (sequence->frequency == 0)
    {
      return -EINVAL;
    }
  size_t descriptors = (size_t)sequence->ntrans * sizeof(*sequence->trans);
  if (wraps(sequence->trans, descriptors) ||
      overlaps(sequence->trans, descriptors, node, sizeof(*node)))
    {
      return -EOVERFLOW;
    }
#ifdef CONFIG_SPI_DELAY_CONTROL
  if (sequence->a != 0 || sequence->b != 0 || sequence->c != 0 ||
      sequence->i != 0)
    {
      return -ENOTSUP;
    }
#endif

  const struct raspi4b_aux_spi_resources_s *resources =
    &node->board.resources;
  unsigned int cs;
  for (cs = 0; cs < RASPI4B_AUX_SPI_MAX_CS; cs++)
    {
      if ((resources->device_mask & (1u << cs)) != 0 &&
          RASPI4B_AUX_SPI_NODE_DEVICE_ID(node->bus, cs) == sequence->dev)
        {
          break;
        }
    }
  if (cs == RASPI4B_AUX_SPI_MAX_CS)
    {
      return -ENODEV;
    }
  const struct raspi4b_aux_spi_device_s *device = &resources->devices[cs];
  if (sequence->mode != device->mode)
    {
      return -ENOTSUP;
    }
  if (sequence->frequency > device->maximum_frequency)
    {
      return -ERANGE;
    }

  size_t bytes = 0;
  for (unsigned int i = 0; i < sequence->ntrans; i++)
    {
      const struct spi_trans_s *transfer = &sequence->trans[i];
      plan[i].transfer = *transfer;
      plan[i].offset = bytes;
      if (transfer->nwords == 0)
        {
          return -EINVAL;
        }
      if (transfer->nwords > RASPI4B_AUX_SPI_NODE_MAX_BYTES - bytes)
        {
          return -E2BIG;
        }
      if (transfer->delay != 0)
        {
          return -ENOTSUP;
        }
#ifdef CONFIG_SPI_CMDDATA
      if (transfer->cmd)
        {
          return -ENOTSUP;
        }
#endif
#ifdef CONFIG_SPI_HWFEATURES
      if (transfer->hwfeat != 0)
        {
          return -ENOTSUP;
        }
#endif
      if ((transfer->txbuffer != NULL &&
           wraps(transfer->txbuffer, transfer->nwords)) ||
          (transfer->rxbuffer != NULL &&
           wraps(transfer->rxbuffer, transfer->nwords)))
        {
          return -EOVERFLOW;
        }
      if ((transfer->txbuffer != NULL &&
           (overlaps(transfer->txbuffer, transfer->nwords,
                     node, sizeof(*node)) ||
            overlaps(transfer->txbuffer, transfer->nwords,
                     sequence, sizeof(*sequence)) ||
            overlaps(transfer->txbuffer, transfer->nwords,
                     sequence->trans, descriptors))) ||
          (transfer->rxbuffer != NULL &&
           (overlaps(transfer->rxbuffer, transfer->nwords,
                     node, sizeof(*node)) ||
            overlaps(transfer->rxbuffer, transfer->nwords,
                     sequence, sizeof(*sequence)) ||
            overlaps(transfer->rxbuffer, transfer->nwords,
                     sequence->trans, descriptors))))
        {
          return -EINVAL;
        }
      bytes += transfer->nwords;
    }
  if (!plan[sequence->ntrans - 1u].transfer.deselect)
    {
      return -ENOTSUP;
    }
  *total = bytes;
  *chip_select = cs;
  return 0;
}

static void scatter(const struct plan_s *plan, unsigned int first,
                    unsigned int end, const uint8_t *rx, size_t received)
{
  for (unsigned int i = first; i <= end && received != 0; i++)
    {
      size_t count = received < plan[i].transfer.nwords ?
                     received : plan[i].transfer.nwords;
      if (plan[i].transfer.rxbuffer != NULL)
        {
          memcpy(plan[i].transfer.rxbuffer, rx, count);
        }
      rx += count;
      received -= count;
    }
}

static int master_transfer(struct spi_master_s *master,
                           const struct spi_sequence_s *sequence)
{
  struct raspi4b_aux_spi_node_s *node =
    (struct raspi4b_aux_spi_node_s *)master;

  if (!valid(node) || !node->ready)
    {
      return -ENODEV;
    }
  uint64_t began = node->board.bus.io.now_us(node->board.bus.io.context);
  struct plan_s plan[RASPI4B_AUX_SPI_NODE_MAX_TRANSFERS];
  size_t bytes = 0;
  unsigned int cs = 0;
  int ret = plan_sequence(node, sequence, plan, &bytes, &cs);
  if (ret < 0)
    {
      node->last_error = ret;
      return ret;
    }

  uint8_t *tx = kmm_malloc(bytes);
  uint8_t *rx = tx == NULL ? NULL : kmm_malloc(bytes);
  if (tx == NULL || rx == NULL)
    {
      if (rx != NULL)
        {
          kmm_free(rx);
        }
      if (tx != NULL)
        {
          kmm_free(tx);
        }
      node->last_error = -ENOMEM;
      return -ENOMEM;
    }
  for (unsigned int i = 0; i < sequence->ntrans; i++)
    {
      const struct spi_trans_s *transfer = &plan[i].transfer;
      if (transfer->txbuffer != NULL)
        {
          memcpy(tx + plan[i].offset, transfer->txbuffer,
                 transfer->nwords);
        }
      else
        {
          memset(tx + plan[i].offset, 0xff, transfer->nwords);
        }
    }

  unsigned int first = 0;
  while (ret == 0 && first < sequence->ntrans)
    {
      uint64_t now = node->board.bus.io.now_us(
        node->board.bus.io.context);
      if (now < began)
        {
          ret = -EIO;
          break;
        }
      uint64_t elapsed = now - began;
      if (elapsed >= RASPI4B_AUX_SPI_NODE_TIMEOUT_US)
        {
          ret = -ETIMEDOUT;
          break;
        }
      unsigned int end = first;
      while (!plan[end].transfer.deselect)
        {
          end++;
        }
      size_t offset = plan[first].offset;
      size_t length = plan[end].offset + plan[end].transfer.nwords - offset;
      struct bcm2711_aux_spi_transfer_s transfer =
        {
          .tx = tx + offset,
          .rx = rx + offset,
          .length = length,
          .frequency = sequence->frequency,
          .chip_select = cs,
          .mode = sequence->mode,
          .dout_hold_cycles = 0
        };
      struct bcm2711_aux_spi_result_s result;
      memset(&result, 0, sizeof(result));
      ret = normal(raspi4b_aux_spi_bus_transfer(
                     &node->board.bus, &transfer,
                     (unsigned int)(RASPI4B_AUX_SPI_NODE_TIMEOUT_US - elapsed),
                     &result));
      scatter(plan, first, end, rx + offset, result.rx_bytes);
      first = end + 1u;
    }
  kmm_free(rx);
  kmm_free(tx);
  if (ret < 0)
    {
      node->last_error = ret;
    }
  return ret;
}

static const struct spi_master_ops_s g_aux_spi_master_ops =
{
  .transfer = master_transfer
};

int raspi4b_aux_spi_node_initialize(
  struct raspi4b_aux_spi_node_s *node, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz,
  uint32_t cs_latch_known_mask, uint32_t cs_latch_value_mask,
  int (*select_timing)(void *context, unsigned int chip_select,
                       bool asserted),
  void *timing_context)
{
  if (node == NULL || bus != RASPI4B_AUX_SPI_NODE_BUS ||
      parent_minimum_hz == 0 ||
      parent_minimum_hz > parent_maximum_hz || select_timing == NULL)
    {
      return -EINVAL;
    }
  if (node->identity != NULL)
    {
      return -EBUSY;
    }
  memset(node, 0, sizeof(*node));
  node->identity = node;
  node->bus = bus;
  int ret = normal(raspi4b_aux_spi_board_initialize_board(
                     &node->board, parent_minimum_hz, parent_maximum_hz,
                     cs_latch_known_mask, cs_latch_value_mask,
                     select_timing, timing_context));
  if (ret < 0)
    {
      if (node->board.identity != NULL)
        {
          node->ready = true;
          node->fault = true;
          node->last_error = ret;
          return ret;
        }
      memset(node, 0, sizeof(*node));
      return ret;
    }

  node->ready = true;
  node->master.ops = &g_aux_spi_master_ops;
  ret = normal(spi_register(&node->master, (int)bus));
  if (ret == 0)
    {
      node->registered = true;
      return 0;
    }

  int cleanup = normal(raspi4b_aux_spi_board_close(&node->board));
  if (cleanup < 0)
    {
      node->fault = true;
      node->last_error = cleanup;
      return -EUCLEAN;
    }
  memset(node, 0, sizeof(*node));
  return ret;
}

static int close_node(struct raspi4b_aux_spi_node_s *node, bool recover)
{
  if (!valid(node) || !node->ready)
    {
      return -ENODEV;
    }
  if (node->registered)
    {
      int ret = normal(spi_unregister(&node->master));
      if (ret != 0 && ret != -ENOENT)
        {
          return ret;
        }
      node->registered = false;
    }

  int ret = recover ?
            normal(raspi4b_aux_spi_board_recover_close(&node->board)) :
            normal(raspi4b_aux_spi_board_close(&node->board));
  if (ret < 0)
    {
      node->fault = true;
      node->last_error = ret;
      return ret;
    }
  memset(node, 0, sizeof(*node));
  return 0;
}

int raspi4b_aux_spi_node_close(struct raspi4b_aux_spi_node_s *node)
{
  return close_node(node, false);
}

int raspi4b_aux_spi_node_recover_close(struct raspi4b_aux_spi_node_s *node)
{
  return close_node(node, true);
}

int raspi4b_aux_spi_node_status(
  const struct raspi4b_aux_spi_node_s *node,
  struct raspi4b_aux_spi_board_status_s *status, bool *registered)
{
  if (status == NULL || registered == NULL)
    {
      return -EINVAL;
    }
  if (!valid(node))
    {
      return -ENODEV;
    }
  int ret = raspi4b_aux_spi_board_status(&node->board, status);
  if (ret == 0)
    {
      *registered = node->registered;
    }
  return ret;
}
