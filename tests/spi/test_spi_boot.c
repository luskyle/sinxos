/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_spi_boot.h"

static unsigned int g_available;
static int g_init_error[RASPI4B_SPI_BOOT_COUNT];
static bool g_init_retain[RASPI4B_SPI_BOOT_COUNT];
static int g_close_error;
static int g_recover_error;
static int g_status_error;
static unsigned int g_init_calls;
static unsigned int g_close_calls;
static unsigned int g_recover_calls;
static unsigned int g_mask;
static char g_log[128];
static size_t g_log_size;

static void reset(void)
{
  g_available = 0;
  memset(g_init_error, 0, sizeof(g_init_error));
  memset(g_init_retain, 0, sizeof(g_init_retain));
  g_close_error = 0;
  g_recover_error = 0;
  g_status_error = 0;
  g_init_calls = 0;
  g_close_calls = 0;
  g_recover_calls = 0;
  g_mask = 0;
  memset(g_log, 0, sizeof(g_log));
  g_log_size = 0;
}

static unsigned int index_of(const struct raspi4b_spi_node_s *node)
{
  assert(node != NULL && node->bus < RASPI4B_SPI_BOOT_COUNT);
  return node->bus;
}

int raspi4b_spi_node_initialize(
  struct raspi4b_spi_node_s *node, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  assert(node != NULL && bus < RASPI4B_SPI_BOOT_COUNT && bus != 2u &&
         node->identity == NULL);
  assert(parent_minimum_hz == RASPI4B_SPI_BOOT_PARENT_MIN_HZ &&
         parent_maximum_hz == RASPI4B_SPI_BOOT_PARENT_MAX_HZ);
  g_init_calls++;
  if ((g_available & (1u << bus)) == 0)
    {
      return -ENODEV;
    }
  node->bus = bus;
  if (g_init_error[bus] != 0)
    {
      if (g_init_error[bus] < 0 && g_init_retain[bus])
        {
          node->identity = node;
          node->ready = true;
          node->fault = true;
          g_mask |= 1u << bus;
        }
      return g_init_error[bus];
    }
  node->identity = node;
  node->ready = true;
  node->registered = true;
  g_mask |= 1u << bus;
  return 0;
}

int raspi4b_spi_node_close(struct raspi4b_spi_node_s *node)
{
  unsigned int index = index_of(node);
  g_close_calls++;
  if (g_close_error != 0)
    {
      node->fault = g_close_error < 0;
      return g_close_error;
    }
  g_log[g_log_size++] = (char)('0' + index);
  g_log[g_log_size] = 0;
  g_mask &= ~(1u << index);
  memset(node, 0, sizeof(*node));
  return 0;
}

int raspi4b_spi_node_recover_close(struct raspi4b_spi_node_s *node)
{
  unsigned int index = index_of(node);
  g_recover_calls++;
  if (g_recover_error != 0)
    {
      node->fault = g_recover_error < 0;
      return g_recover_error;
    }
  g_log[g_log_size++] = (char)('a' + index);
  g_log[g_log_size] = 0;
  g_mask &= ~(1u << index);
  memset(node, 0, sizeof(*node));
  return 0;
}

int raspi4b_spi_node_status(
  const struct raspi4b_spi_node_s *node,
  struct raspi4b_spi_board_status_s *status, bool *registered)
{
  assert(node != NULL && status != NULL && registered != NULL);
  if (node->identity != node || !node->ready)
    {
      return -ENODEV;
    }
  if (g_status_error != 0)
    {
      return g_status_error;
    }
  memset(status, 0, sizeof(*status));
  status->bus = node->bus;
  status->ready = node->ready;
  status->fault = node->fault || node->board.fault;
  *registered = node->registered;
  return 0;
}

int main(void)
{
  struct raspi4b_spi_boot_s boot;
  struct raspi4b_spi_boot_status_s status;

  reset();
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(NULL) == -EINVAL);
  assert(raspi4b_spi_boot_shutdown(NULL, false) == -ENODEV);
  assert(raspi4b_spi_boot_shutdown(&boot, false) == -ENODEV);
  assert(raspi4b_spi_boot_status(NULL) == -EINVAL);
  assert(g_init_calls == 0);

  reset();
  g_available = (1u << 0) | (1u << 6);
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0);
  assert(boot.identity == &boot && boot.ready && !boot.fault &&
         boot.mask == ((1u << 0) | (1u << 6)) && g_init_calls == 6 &&
         g_mask == boot.mask);
  assert(raspi4b_spi_boot_initialize(&boot) == -EBUSY);
  assert(raspi4b_spi_boot_shutdown(&boot, false) == 0 &&
         strcmp(g_log, "60") == 0 && g_close_calls == 2 &&
         boot.identity == NULL);

  reset();
  g_available = (1u << 0) | (1u << 3);
  g_init_error[3] = -EIO;
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == -EIO);
  assert(boot.identity == NULL && g_close_calls == 1 &&
         strcmp(g_log, "0") == 0 && g_mask == 0);

  reset();
  g_available = (1u << 0) | (1u << 3);
  g_init_error[3] = 1;
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == -EIO);
  assert(boot.identity == NULL && g_close_calls == 1 &&
         strcmp(g_log, "0") == 0 && g_mask == 0);

  reset();
  g_available = (1u << 0) | (1u << 3);
  g_init_error[3] = -EUCLEAN;
  g_init_retain[3] = true;
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == -EUCLEAN);
  assert(boot.identity == NULL && g_close_calls == 1 &&
         g_recover_calls == 1 && strcmp(g_log, "d0") == 0);

  reset();
  g_available = (1u << 0) | (1u << 3);
  g_init_error[3] = -EUCLEAN;
  g_init_retain[3] = true;
  g_recover_error = -EIO;
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == -EUCLEAN);
  assert(boot.ready && boot.fault && boot.mask == (1u << 3) &&
         boot.last_error == -EIO && g_close_calls == 1 &&
         g_recover_calls == 1);
  g_recover_error = 0;
  assert(raspi4b_spi_boot_shutdown(&boot, true) == 0 &&
         boot.identity == NULL && g_mask == 0 && g_recover_calls == 2);

  reset();
  g_available = (1u << 0) | (1u << 3);
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0);
  boot.nodes[0].board.fault = true;
  assert(raspi4b_spi_boot_shutdown(&boot, true) == 0 &&
         boot.identity == NULL && g_close_calls == 1 &&
         g_recover_calls == 1 && strcmp(g_log, "3a") == 0);

  reset();
  g_available = (1u << 0);
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0);
  boot.nodes[0].fault = true;
  g_status_error = -EIO;
  assert(raspi4b_spi_boot_shutdown(&boot, true) == 0 &&
         boot.identity == NULL && g_close_calls == 0 &&
         g_recover_calls == 1 && strcmp(g_log, "a") == 0);

  reset();
  g_available = (1u << 0) | (1u << 3);
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0);
  assert(raspi4b_spi_boot_shutdown(&boot, true) == 0 &&
         boot.identity == NULL && g_close_calls == 2 &&
         g_recover_calls == 0 && strcmp(g_log, "30") == 0);

  reset();
  g_available = (1u << 3);
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0);
  g_close_error = -EIO;
  assert(raspi4b_spi_boot_shutdown(&boot, false) == -EIO &&
         boot.ready && boot.fault && boot.mask == (1u << 3));
  assert(raspi4b_spi_boot_shutdown(&boot, false) == -EUCLEAN &&
         g_close_calls == 1);
  g_close_error = 0;
  assert(raspi4b_spi_boot_shutdown(&boot, true) == 0 &&
         boot.identity == NULL && g_close_calls == 1 &&
         g_recover_calls == 1);

  reset();
  g_available = (1u << 4);
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0);
  g_close_error = 1;
  assert(raspi4b_spi_boot_shutdown(&boot, false) == -EIO &&
         boot.ready && boot.fault && boot.mask == (1u << 4));
  g_close_error = 0;
  assert(raspi4b_spi_boot_shutdown(&boot, true) == 0 &&
         boot.identity == NULL && g_close_calls == 2);

  reset();
  g_available = 0;
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0 && boot.ready &&
         boot.mask == 0);
  assert(raspi4b_spi_boot_shutdown(&boot, false) == 0);

  reset();
  g_available = (1u << 3) | (1u << 6);
  memset(&boot, 0, sizeof(boot));
  assert(raspi4b_spi_boot_initialize(&boot) == 0 &&
         boot.mask == ((1u << 3) | (1u << 6)) && g_init_calls == 6 &&
         strcmp(g_log, "") == 0);
  assert(raspi4b_spi_boot_shutdown(&boot, false) == 0 &&
         strcmp(g_log, "63") == 0 && g_close_calls == 2);

  reset();
  g_available = (1u << 5);
  assert(raspi4b_spi_boot_status(&status) == -ENODEV);
  assert(raspi4b_spi_boot_start() == 0);
  assert(raspi4b_spi_boot_status(&status) == 0 && status.ready &&
         !status.fault && status.buses == (1u << 5));
  assert(raspi4b_spi_boot_close() == 0 &&
         raspi4b_spi_boot_status(&status) == -ENODEV);

  reset();
  g_available = (1u << 0) | (1u << 3);
  g_init_error[3] = -EUCLEAN;
  g_init_retain[3] = true;
  g_recover_error = -EIO;
  assert(raspi4b_spi_boot_start() == -EUCLEAN);
  assert(raspi4b_spi_boot_status(&status) == 0 && status.ready &&
         status.fault && status.buses == (1u << 3) &&
         status.last_error == -EIO);
  g_recover_error = 0;
  assert(raspi4b_spi_boot_recover_close() == 0 &&
         raspi4b_spi_boot_status(&status) == -ENODEV);

  puts("Pi 4B SPI boot registration tests passed.");
  return 0;
}
