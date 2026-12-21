/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_boot.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_spi_boot.h"

static struct raspi4b_spi_boot_s g_spi_boot;

static bool valid(const struct raspi4b_spi_boot_s *boot)
{
  return boot != NULL && boot->identity == boot;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool node_faulted(const struct raspi4b_spi_node_s *node)
{
  struct raspi4b_spi_board_status_s status;
  bool registered;

  if (raspi4b_spi_node_status(node, &status, &registered) < 0)
    {
      return node->fault;
    }

  return node->fault || status.fault;
}

static int cleanup_nodes(struct raspi4b_spi_boot_s *boot, bool recover)
{
  int first = 0;
  for (unsigned int i = RASPI4B_SPI_BOOT_COUNT; i > 0; i--)
    {
      unsigned int index = i - 1u;
      if ((boot->mask & (1u << index)) == 0)
        {
          continue;
        }
      int ret = recover && node_faulted(&boot->nodes[index]) ?
                normal(raspi4b_spi_node_recover_close(
                         &boot->nodes[index])) :
                normal(raspi4b_spi_node_close(&boot->nodes[index]));
      if (ret < 0)
        {
          if (first == 0)
            {
              first = ret;
            }
          boot->last_error = ret;
          boot->fault = true;
        }
      else
        {
          boot->mask &= ~(1u << index);
        }
    }
  if (first == 0)
    {
      boot->fault = false;
      boot->last_error = 0;
    }
  return first;
}

int raspi4b_spi_boot_initialize(struct raspi4b_spi_boot_s *boot)
{
  if (boot == NULL)
    {
      return -EINVAL;
    }
  if (boot->identity != NULL)
    {
      return -EBUSY;
    }
  memset(boot, 0, sizeof(*boot));
  boot->identity = boot;

  for (unsigned int bus = 0; bus < RASPI4B_SPI_BOOT_COUNT; bus++)
    {
      if (bus == 2u)
        {
          continue;
        }
      int ret = normal(raspi4b_spi_node_initialize(
                         &boot->nodes[bus], bus,
                         RASPI4B_SPI_BOOT_PARENT_MIN_HZ,
                         RASPI4B_SPI_BOOT_PARENT_MAX_HZ));
      if (ret == -ENODEV)
        {
          continue;
        }
      if (ret == 0)
        {
          boot->mask |= 1u << bus;
          continue;
        }

      if (boot->nodes[bus].identity != NULL)
        {
          boot->mask |= 1u << bus;
          boot->fault = true;
        }
      int cleanup = cleanup_nodes(boot, boot->fault);
      if (cleanup < 0)
        {
          boot->ready = true;
          boot->fault = true;
          boot->last_error = cleanup;
          return -EUCLEAN;
        }
      memset(boot, 0, sizeof(*boot));
      return ret;
    }

  boot->ready = true;
  return 0;
}

int raspi4b_spi_boot_shutdown(struct raspi4b_spi_boot_s *boot, bool recover)
{
  if (!valid(boot) || !boot->ready)
    {
      return -ENODEV;
    }
  if (!recover && boot->fault)
    {
      return -EUCLEAN;
    }
  int ret = cleanup_nodes(boot, recover);
  if (ret < 0)
    {
      boot->fault = true;
      return ret;
    }
  memset(boot, 0, sizeof(*boot));
  return 0;
}

int raspi4b_spi_boot_start(void)
{
  return raspi4b_spi_boot_initialize(&g_spi_boot);
}

int raspi4b_spi_boot_close(void)
{
  return raspi4b_spi_boot_shutdown(&g_spi_boot, false);
}

int raspi4b_spi_boot_recover_close(void)
{
  return raspi4b_spi_boot_shutdown(&g_spi_boot, true);
}

int raspi4b_spi_boot_status(struct raspi4b_spi_boot_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(&g_spi_boot))
    {
      return -ENODEV;
    }
  *status = (struct raspi4b_spi_boot_status_s)
    { g_spi_boot.mask, g_spi_boot.last_error, g_spi_boot.ready,
      g_spi_boot.fault };
  return 0;
}
