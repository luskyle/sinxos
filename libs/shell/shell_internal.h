#pragma once

#include "sinxos/libs/shell.h"

#define SHELL_LINE_SIZE       128
#define SHELL_MAX_ARGS        12
#define SHELL_PATH_SIZE       256
#define SHELL_IO_BUFFER_SIZE  128
#define SHELL_HISTORY_SIZE    50

struct shell_context_s
{
  const struct sinxos_shell_io_s *io;
  int running;
  int skip_lf;
};

struct shell_history_s
{
  char (*entries)[SHELL_LINE_SIZE];
  size_t count;
  size_t next;
  char draft[SHELL_LINE_SIZE];
  size_t offset;
  int browsing;
  int draft_overflow;
};

struct shell_line_editor_s
{
  char *buffer;
  size_t capacity;
  size_t length;
  size_t cursor;
  int overflow;
};

struct shell_command_s
{
  const char *name;
  const char *description;
  const char *usage;
  const char *details;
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
void shell_line_editor_init(struct shell_line_editor_s *editor, char *buffer,
                            size_t capacity);
void shell_line_editor_replace(struct shell_context_s *context,
                               struct shell_line_editor_s *editor,
                               const char *replacement);
void shell_line_editor_left(struct shell_context_s *context,
                            struct shell_line_editor_s *editor);
void shell_line_editor_right(struct shell_context_s *context,
                             struct shell_line_editor_s *editor);
void shell_line_editor_home(struct shell_context_s *context,
                            struct shell_line_editor_s *editor);
void shell_line_editor_end(struct shell_context_s *context,
                           struct shell_line_editor_s *editor);
int shell_line_editor_insert(struct shell_context_s *context,
                             struct shell_line_editor_s *editor, char ch);
void shell_line_editor_backspace(struct shell_context_s *context,
                                 struct shell_line_editor_s *editor);
void shell_line_editor_delete(struct shell_context_s *context,
                              struct shell_line_editor_s *editor);
int shell_history_init(struct shell_history_s *history);
void shell_history_destroy(struct shell_history_s *history);
void shell_history_add(struct shell_history_s *history, const char *line);
void shell_history_up(struct shell_context_s *context,
                      struct shell_history_s *history,
                      struct shell_line_editor_s *editor);
void shell_history_down(struct shell_context_s *context,
                        struct shell_history_s *history,
                        struct shell_line_editor_s *editor);
void shell_print_commands(struct shell_context_s *context);
int shell_validate_commands(const struct sinxos_shell_io_s *io);
int shell_print_command_help(struct shell_context_s *context,
                             const char *name);
void shell_execute_line(char *line, struct shell_context_s *context);

int shell_cmd_help(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_version(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_echo(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_uname(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_uptime(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_meminfo(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_reboot(int argc, char *argv[], struct shell_context_s *context);
#if defined(CONFIG_ARCH_ARM64) && defined(CONFIG_DEVICE_TREE) && \
    defined(CONFIG_LIBC_FDT)
int shell_cmd_dtinfo(int argc, char *argv[], struct shell_context_s *context);
#endif
int shell_cmd_clear(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_exit(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_pwd(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_cd(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_ls(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_tree(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_cat(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_mkdir(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_touch(int argc, char *argv[], struct shell_context_s *context);
#ifdef CONFIG_FS_FAT
int shell_cmd_writefile(int argc, char *argv[], struct shell_context_s *context);
#endif
int shell_cmd_cp(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_mv(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_rm(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_rmdir(int argc, char *argv[], struct shell_context_s *context);
int shell_cmd_basename(int argc, char *argv[],
                       struct shell_context_s *context);
int shell_cmd_dirname(int argc, char *argv[],
                      struct shell_context_s *context);
