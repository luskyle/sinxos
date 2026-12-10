#pragma once

#include "sinxos/libs/shell.h"

#define SHELL_LINE_SIZE       128
#define SHELL_MAX_ARGS        12
#define SHELL_PATH_SIZE       256
#define SHELL_IO_BUFFER_SIZE  128

struct shell_context_s
{
  const struct sinxos_shell_io_s *io;
  int running;
};

struct shell_command_s
{
  const char *name;
  const char *description;
  int (*handler)(int argc, char *argv[], struct shell_context_s *context);
};

void shell_write(struct shell_context_s *context, const char *data,
                 size_t length);
void shell_puts(struct shell_context_s *context, const char *text);
void shell_putc(struct shell_context_s *context, char ch);
void shell_put_uint(struct shell_context_s *context,
                    unsigned long long value);
void shell_error(struct shell_context_s *context, const char *command,
                 const char *path, int error);
void shell_print_commands(struct shell_context_s *context);
void shell_execute_line(char *line, struct shell_context_s *context);

int shell_cmd_help(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_version(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_echo(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_uname(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_uptime(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_meminfo(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_clear(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_exit(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_pwd(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_cd(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_ls(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_cat(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_mkdir(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_touch(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_cp(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_mv(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_rm(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_rmdir(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_basename(int argc, char *argv[],
                       struct shell_context_s *context);
int shell_cmd_dirname(int argc, char *argv[],
                      struct shell_context_s *context);
