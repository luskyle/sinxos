/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stddef.h>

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
  int (*reboot)(void *arg);
  const struct sinxos_shell_command_s *commands;
  size_t command_count;
};
