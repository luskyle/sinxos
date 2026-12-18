/****************************************************************************
 * include/sinxos/libs/shell.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __INCLUDE_SINXOS_LIBS_SHELL_H
#define __INCLUDE_SINXOS_LIBS_SHELL_H

#include "sinxos/sys/types.h"

struct sinxos_shell_io_s;
struct sinxos_shell_command_s
{
  const char *name;
  const char *description;
  const char *usage;
  const char *details;
  int (*handler)(const struct sinxos_shell_io_s *io, int argc, char *argv[]);
};

struct sinxos_shell_io_s
{
  void *arg;
  int (*read_char)(void *arg, char *ch);
  void (*write)(void *arg, const char *data, size_t length);
  const char *prompt;
  /* Return a negative errno if the reset cannot be completed. */
  int (*reboot)(void *arg);
  /* Optional immutable board/application commands, at most 16. Names must
   * be unique and cannot replace a built-in. Keep the table alive for run().
   * The shell serializes handlers and uses this metadata for help.
   */
  const struct sinxos_shell_command_s *commands;
  size_t command_count;
};

int sinxos_shell_run(const struct sinxos_shell_io_s *io);

#endif
