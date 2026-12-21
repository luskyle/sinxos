/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_node.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/spi/spi_master.h"
#include "sinxos/string.h"

#include "raspi4b_spi_node.h"

static bool valid(const struct raspi4b_spi_node_s *node)
{
  return node != NULL && node->identity == node;
}

static bool supported_bus(unsigned int bus)
{
  return bus == 0u || (bus >= 3u && bus <= 6u);
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int master_transfer(struct spi_master_s *master,
                           const struct spi_sequence_s *sequence)
{
  struct raspi4b_spi_node_s *node = (struct raspi4b_spi_node_s *)master;

  if (!valid(node) || !node->ready)
    {
      return -ENODEV;
    }

  int ret = normal(raspi4b_spi_bus_transfer(&node->board.bus, sequence));
  if (ret < 0)
    {
      node->last_error = ret;
    }
  return ret;
}

static const struct spi_master_ops_s g_spi_master_ops =
{
  .transfer = master_transfer
};

int raspi4b_spi_node_initialize(
  struct raspi4b_spi_node_s *node, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  if (node == NULL || !supported_bus(bus) || parent_minimum_hz == 0 ||
      parent_minimum_hz > parent_maximum_hz)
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
  const uint32_t device_ids[2] =
    {
      RASPI4B_SPI_NODE_DEVICE_ID(bus, 0u),
      RASPI4B_SPI_NODE_DEVICE_ID(bus, 1u)
    };
  int ret = normal(raspi4b_spi_board_initialize_board(
                     &node->board, bus, device_ids,
                     parent_minimum_hz, parent_maximum_hz));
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
  node->master.ops = &g_spi_master_ops;
  ret = normal(spi_register(&node->master, (int)bus));
  if (ret == 0)
    {
      node->registered = true;
      return 0;
    }

  int cleanup = normal(raspi4b_spi_board_close(&node->board));
  if (cleanup < 0)
    {
      node->fault = true;
      node->last_error = cleanup;
      return -EUCLEAN;
    }
  memset(node, 0, sizeof(*node));
  return ret;
}

static int close_node(struct raspi4b_spi_node_s *node, bool recover)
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
            normal(raspi4b_spi_board_recover_close(&node->board)) :
            normal(raspi4b_spi_board_close(&node->board));
  if (ret < 0)
    {
      node->fault = true;
      node->last_error = ret;
      return ret;
    }
  memset(node, 0, sizeof(*node));
  return 0;
}

int raspi4b_spi_node_close(struct raspi4b_spi_node_s *node)
{
  return close_node(node, false);
}

int raspi4b_spi_node_recover_close(struct raspi4b_spi_node_s *node)
{
  return close_node(node, true);
}

int raspi4b_spi_node_status(
  const struct raspi4b_spi_node_s *node,
  struct raspi4b_spi_board_status_s *status, bool *registered)
{
  if (status == NULL || registered == NULL)
    {
      return -EINVAL;
    }
  if (!valid(node))
    {
      return -ENODEV;
    }
  int ret = raspi4b_spi_board_status(&node->board, status);
  if (ret == 0)
    {
      *registered = node->registered;
    }
  return ret;
}
