/****************************************************************************
 * include/sinxos/libs/shell.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __INCLUDE_SINXOS_LIBS_SHELL_H
#define __INCLUDE_SINXOS_LIBS_SHELL_H

#include "sinxos/sys/types.h"

struct sinxos_shell_io_s
{
  void *arg;
  int (*read_char)(void *arg, char *ch);
  void (*write)(void *arg, const char *data, size_t length);
  const char *prompt;
  /* Return a negative errno if the reset cannot be completed. */
  int (*reboot)(void *arg);
};

int sinxos_shell_run(const struct sinxos_shell_io_s *io);

#endif
