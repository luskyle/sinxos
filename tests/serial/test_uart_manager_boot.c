/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_uart_manager_boot.h"

static struct raspi4b_uart_manager_s *g_manager;
static int (*g_notify)(void *argument);
static void *g_notify_argument;
static unsigned int g_initialize_calls;
static unsigned int g_close_calls;
static unsigned int g_recover_calls;
static unsigned int g_status_calls;
static int g_initialize_error;
static bool g_retain_failure;
static int g_close_error;
static int g_recover_error;

static void reset(void)
{
  g_notify = NULL;
  g_notify_argument = NULL;
  g_initialize_calls = 0;
  g_close_calls = 0;
  g_recover_calls = 0;
  g_status_calls = 0;
  g_initialize_error = 0;
  g_retain_failure = false;
  g_close_error = 0;
  g_recover_error = 0;
}

int raspi4b_uart_manager_initialize_board(
  struct raspi4b_uart_manager_s *manager, uint32_t maximum_uart_hz,
  uint32_t apb_minimum_hz, uint32_t apb_maximum_hz,
  int (*notify)(void *argument), void *notify_argument)
{
  assert(manager != NULL && notify != NULL && notify_argument != NULL);
  assert(maximum_uart_hz == RASPI4B_UART_MANAGER_BOOT_MAX_UART_HZ);
  assert(apb_minimum_hz == RASPI4B_UART_MANAGER_BOOT_APB_MIN_HZ);
  assert(apb_maximum_hz == RASPI4B_UART_MANAGER_BOOT_APB_MAX_HZ);
  assert(manager->identity == NULL);
  if (g_manager == NULL)
    {
      g_manager = manager;
    }
  assert(g_manager == manager);
  g_notify = notify;
  g_notify_argument = notify_argument;
  g_initialize_calls++;
  if (g_initialize_error < 0)
    {
      if (g_retain_failure)
        {
          memset(manager, 0, sizeof(*manager));
          manager->identity = manager;
          manager->ready = true;
          manager->fault = true;
          manager->last_error = g_initialize_error;
        }
      return g_initialize_error;
    }
  memset(manager, 0, sizeof(*manager));
  manager->identity = manager;
  manager->ready = true;
  manager->available = 0x0au;
  manager->board_mask = 0x0au;
  manager->rx_mask = 0x0au;
  manager->stream_mask = 0x0au;
  return 0;
}

int raspi4b_uart_manager_close(struct raspi4b_uart_manager_s *manager)
{
  assert(manager == g_manager);
  g_close_calls++;
  if (manager->identity != manager || !manager->ready)
    {
      return -ENODEV;
    }
  if (manager->fault || g_close_error < 0)
    {
      return g_close_error < 0 ? g_close_error : -EUCLEAN;
    }
  memset(manager, 0, sizeof(*manager));
  return 0;
}

int raspi4b_uart_manager_recover_close(
  struct raspi4b_uart_manager_s *manager)
{
  assert(manager == g_manager);
  g_recover_calls++;
  if (manager->identity != manager || !manager->ready)
    {
      return -ENODEV;
    }
  if (!manager->fault)
    {
      return -EINVAL;
    }
  if (g_recover_error < 0)
    {
      manager->last_error = g_recover_error;
      return g_recover_error;
    }
  memset(manager, 0, sizeof(*manager));
  return 0;
}

int raspi4b_uart_manager_status(
  const struct raspi4b_uart_manager_s *manager,
  struct raspi4b_uart_manager_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  assert(manager != NULL);
  if (g_manager == NULL)
    {
      g_manager = (struct raspi4b_uart_manager_s *)manager;
    }
  assert(manager == g_manager);
  g_status_calls++;
  if (manager->identity != manager)
    {
      return -ENODEV;
    }
  struct raspi4b_uart_manager_status_s result = { 0 };
  result.available = manager->available;
  result.boards = manager->board_mask;
  result.receivers = manager->rx_mask;
  result.streams = manager->stream_mask;
  result.last_error = manager->last_error;
  result.ready = manager->ready;
  result.fault = manager->fault;
  *status = result;
  return 0;
}

int main(void)
{
  struct raspi4b_uart_manager_status_s status;
  unsigned int dummy;

  assert(raspi4b_uart_manager_boot_status(&status) == -ENODEV);
  assert(raspi4b_uart_manager_boot_close() == -ENODEV);
  assert(raspi4b_uart_manager_boot_recover_close() == -ENODEV);

  reset();
  g_initialize_error = -EIO;
  assert(raspi4b_uart_manager_boot_start() == -EIO);
  assert(g_initialize_calls == 1 && g_recover_calls == 0 &&
         raspi4b_uart_manager_boot_status(&status) == -ENODEV);

  reset();
  g_initialize_error = -EIO;
  g_retain_failure = true;
  assert(raspi4b_uart_manager_boot_start() == -EIO);
  assert(g_initialize_calls == 1 && g_recover_calls == 1 &&
         raspi4b_uart_manager_boot_status(&status) == -ENODEV);

  reset();
  g_initialize_error = -EIO;
  g_retain_failure = true;
  g_recover_error = -EIO;
  assert(raspi4b_uart_manager_boot_start() == -EUCLEAN);
  assert(g_initialize_calls == 1 && g_recover_calls == 1 &&
         raspi4b_uart_manager_boot_status(&status) == 0 &&
         status.ready && status.fault && status.last_error == -EIO);
  assert(raspi4b_uart_manager_boot_start() == -EBUSY &&
         g_initialize_calls == 1 && g_recover_calls == 1);
  g_recover_error = 0;
  assert(raspi4b_uart_manager_boot_recover_close() == 0 &&
         g_recover_calls == 2 &&
         raspi4b_uart_manager_boot_status(&status) == -ENODEV);

  reset();
  assert(raspi4b_uart_manager_boot_start() == 0);
  assert(g_initialize_calls == 1 && g_notify != NULL &&
         g_notify_argument != NULL && g_notify(g_notify_argument) == 0 &&
         g_notify(&dummy) == -EINVAL);
  assert(raspi4b_uart_manager_boot_start() == -EBUSY &&
         g_initialize_calls == 1);
  assert(raspi4b_uart_manager_boot_status(NULL) == -EINVAL);
  assert(raspi4b_uart_manager_boot_status(&status) == 0 && status.ready &&
         !status.fault && status.available == 0x0au &&
         status.boards == 0x0au && status.receivers == 0x0au &&
         status.streams == 0x0au);
  assert(raspi4b_uart_manager_boot_recover_close() == -EINVAL &&
         g_recover_calls == 1);
  g_close_error = -EBUSY;
  assert(raspi4b_uart_manager_boot_close() == -EBUSY &&
         g_close_calls == 1 &&
         raspi4b_uart_manager_boot_status(&status) == 0 && status.ready);
  g_close_error = 0;
  assert(raspi4b_uart_manager_boot_close() == 0 &&
         g_close_calls == 2 &&
         raspi4b_uart_manager_boot_status(&status) == -ENODEV);

  puts("Pi 4B boot-managed multi-instance UART tests passed.");
  return 0;
}
