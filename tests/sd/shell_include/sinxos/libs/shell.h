#pragma once

#include <stddef.h>

struct sinxos_shell_io_s;
struct sinxos_shell_command_s
{
  const char *name;
  const char *description;
  const char *usage;
  const char *details;
  int (*handler)(const struct sinxos_shell_io_s *, int, char **);
};
struct sinxos_shell_io_s
{
  void *arg;
  void (*write)(void *, const char *, size_t);
  const char *prompt;
  int (*reboot)(void *);
  const struct sinxos_shell_command_s *commands;
  size_t command_count;
};
