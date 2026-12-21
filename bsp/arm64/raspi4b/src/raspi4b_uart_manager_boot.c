/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_manager_boot.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"

#include "raspi4b_uart_manager_boot.h"

static struct raspi4b_uart_manager_s g_uart_manager;

static int boot_notify(void *argument)
{
  return argument == &g_uart_manager ? 0 : -EINVAL;
}

int raspi4b_uart_manager_boot_start(void)
{
  if (g_uart_manager.identity != NULL)
    {
      return -EBUSY;
    }

  int ret = raspi4b_uart_manager_initialize_board(
    &g_uart_manager, RASPI4B_UART_MANAGER_BOOT_MAX_UART_HZ,
    RASPI4B_UART_MANAGER_BOOT_APB_MIN_HZ,
    RASPI4B_UART_MANAGER_BOOT_APB_MAX_HZ, boot_notify, &g_uart_manager);
  if (ret == 0 || g_uart_manager.identity == NULL)
    {
      return ret;
    }

  int cleanup = raspi4b_uart_manager_recover_close(&g_uart_manager);
  return cleanup < 0 ? -EUCLEAN : ret;
}

int raspi4b_uart_manager_boot_close(void)
{
  return raspi4b_uart_manager_close(&g_uart_manager);
}

int raspi4b_uart_manager_boot_recover_close(void)
{
  return raspi4b_uart_manager_recover_close(&g_uart_manager);
}

int raspi4b_uart_manager_boot_status(
  struct raspi4b_uart_manager_status_s *status)
{
  return raspi4b_uart_manager_status(&g_uart_manager, status);
}
