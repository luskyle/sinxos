/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_node.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/string.h"

#include "raspi4b_i2c_node.h"

static bool valid(const struct raspi4b_i2c_node_s *node)
{
  return node != NULL && node->identity == node;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int initialize_common(
  struct raspi4b_i2c_node_s *node, unsigned int bus, bool muxed,
  unsigned int mux_channel,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  if (node == NULL ||
      (muxed ? (bus != 0u || mux_channel > 1u) : bus > 6u) ||
      parent_minimum_hz == 0 || parent_minimum_hz > parent_maximum_hz)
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
  node->muxed = muxed;
  node->mux_channel = mux_channel;
  int ret = muxed ?
        normal(raspi4b_i2c_board_initialize_mux(
                 &node->board, mux_channel, parent_minimum_hz,
                 parent_maximum_hz)) :
        normal(raspi4b_i2c_board_initialize_board(
                 &node->board, bus, parent_minimum_hz,
                 parent_maximum_hz));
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
  ret = normal(i2c_register(&node->board.bus.device, (int)bus));
  if (ret == 0)
    {
      node->registered = true;
      return 0;
    }

  int cleanup = normal(raspi4b_i2c_board_close(&node->board));
  if (cleanup < 0)
    {
      node->fault = true;
      node->last_error = cleanup;
      return -EUCLEAN;
    }
  memset(node, 0, sizeof(*node));
  return ret;
}

int raspi4b_i2c_node_initialize(
  struct raspi4b_i2c_node_s *node, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  return initialize_common(node, bus, false, 0, parent_minimum_hz,
                           parent_maximum_hz);
}

int raspi4b_i2c_node_initialize_mux(
  struct raspi4b_i2c_node_s *node, unsigned int channel,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  return initialize_common(node, 0u, true, channel, parent_minimum_hz,
                           parent_maximum_hz);
}

static int close_node(struct raspi4b_i2c_node_s *node, bool recover)
{
  if (!valid(node) || !node->ready)
    {
      return -ENODEV;
    }
  if (node->registered)
    {
      int ret = normal(i2c_unregister(&node->board.bus.device));
      if (ret != 0 && ret != -ENOENT)
        {
          return ret;
        }
      node->registered = false;
    }

  int ret = recover ?
            normal(raspi4b_i2c_board_recover_close(&node->board)) :
            normal(raspi4b_i2c_board_close(&node->board));
  if (ret < 0)
    {
      node->fault = true;
      node->last_error = ret;
      return ret;
    }
  memset(node, 0, sizeof(*node));
  return 0;
}

int raspi4b_i2c_node_close(struct raspi4b_i2c_node_s *node)
{
  return close_node(node, false);
}

int raspi4b_i2c_node_recover_close(struct raspi4b_i2c_node_s *node)
{
  return close_node(node, true);
}

int raspi4b_i2c_node_status(
  const struct raspi4b_i2c_node_s *node,
  struct raspi4b_i2c_board_status_s *status, bool *registered)
{
  if (status == NULL || registered == NULL)
    {
      return -EINVAL;
    }
  if (!valid(node))
    {
      return -ENODEV;
    }
  int ret = raspi4b_i2c_board_status(&node->board, status);
  if (ret == 0)
    {
      *registered = node->registered;
    }
  return ret;
}
