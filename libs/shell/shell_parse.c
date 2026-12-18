/****************************************************************************
 * libs/shell/shell_parse.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "shell_internal.h"

#define SHELL_HELP_LINE_WIDTH 78
#define SHELL_HELP_VALUE_COLUMN 15

static const struct shell_command_s g_shell_commands[] =
{
  {
    "help",
    "List commands or show detailed command help",
    "help [COMMAND]",
    "Without COMMAND, list every built-in. With COMMAND, print its usage, "
    "description, and supported behavior. COMMAND --help and COMMAND -h are "
    "also supported.",
    shell_cmd_help
  },
  {
    "version",
    "Show the SinxOS shell banner",
    "version",
    "Print the SinxOS shell identification banner. This command accepts no "
    "operands.",
    shell_cmd_version
  },
  {
    "echo",
    "Print arguments separated by spaces",
    "echo [ARGUMENT...]",
    "Write each argument separated by one space, followed by a newline. "
    "Arguments may be quoted by the shell parser; escape sequences are not "
    "expanded.",
    shell_cmd_echo
  },
  {
    "uname",
    "Show system and machine information",
    "uname",
    "Print the system name, release, and machine architecture. Options such "
    "as -a are not implemented.",
    shell_cmd_uname
  },
  {
    "uptime",
    "Show time since system start",
    "uptime",
    "Print monotonic time since boot in milliseconds. This command accepts "
    "no operands.",
    shell_cmd_uptime
  },
  {
    "meminfo",
    "Show heap usage",
    "meminfo",
    "Print total heap, allocated bytes, free bytes, and largest free block. "
    "This command accepts no operands.",
    shell_cmd_meminfo
  },
  {
    "reboot",
    "Restart the system",
    "reboot",
    "Restart the system using the board's reset mechanism. Unsaved data "
    "will be lost. This command accepts no operands.",
    shell_cmd_reboot
  },
#if defined(CONFIG_ARCH_ARM64) && defined(CONFIG_DEVICE_TREE) && \
    defined(CONFIG_LIBC_FDT)
  {
    "dtinfo",
    "Show device tree hardware descriptions",
    "dtinfo [--summary | ABSOLUTE-PATH]",
    "Without arguments, print the full DTB as DTS, like dtc -I dtb -O dts. "
    "Use --summary for board, CPU and memory information, or provide an "
    "absolute path to print a node and its descendants. Values describe "
    "the supplied DTB, not detected hardware.",
    shell_cmd_dtinfo
  },
#endif
  {
    "clear",
    "Clear the terminal",
    "clear",
    "Send ANSI clear-screen and cursor-home escape sequences. The terminal "
    "must support ANSI control codes.",
    shell_cmd_clear
  },
  {
    "pwd",
    "Print the current directory",
    "pwd",
    "Print the shell's current working directory. This command accepts no "
    "operands.",
    shell_cmd_pwd
  },
  {
    "cd",
    "Change the current directory",
    "cd [DIRECTORY]",
    "Change the shell's working directory. With no operand, use HOME. A "
    "successful change also updates PWD.",
    shell_cmd_cd
  },
  {
    "ls",
    "List directory entries",
    "ls [DIRECTORY]",
    "List non-hidden entries in DIRECTORY, or in the current directory when "
    "omitted. Options, long format, and hidden-entry display are not "
    "implemented.",
    shell_cmd_ls
  },
  {
    "tree",
    "Show a directory tree",
    "tree [DIRECTORY]",
    "Display DIRECTORY and its descendants using ASCII branches; default to "
    "the current directory. Hidden entries are omitted, descendant symbolic "
    "links are not followed, and entries appear in filesystem order. Options and "
    "sorting are not implemented.",
    shell_cmd_tree
  },
  {
    "cat",
    "Write file contents to the terminal",
    "cat FILE...",
    "Write the contents of each named file to the terminal in order. At "
    "least one file is required; reading from standard input is not "
    "implemented.",
    shell_cmd_cat
  },
  {
    "mkdir",
    "Create directories",
    "mkdir DIRECTORY...",
    "Create one or more directories with mode 0777 subject to the filesystem "
    "and process umask. Parent creation (-p) is not implemented.",
    shell_cmd_mkdir
  },
  {
    "touch",
    "Ensure files exist",
    "touch FILE...",
    "Create each missing file, or leave an existing file unchanged. The "
    "current TMPFS does not support timestamp updates.",
    shell_cmd_touch
  },
#ifdef CONFIG_FS_FAT
  {
    "writefile",
    "Write text to a file",
    "writefile [--append] FILE TEXT...",
    "Replace FILE, or append with --append, using text arguments separated "
    "by spaces and a newline. Sync and close it; failure may leave partial "
    "contents.",
    shell_cmd_writefile
  },
#endif
  {
    "cp",
    "Copy a file",
    "cp [--] SOURCE DESTINATION",
    "Copy one non-directory file to one file destination, replacing the "
    "destination contents if it exists. Directory copies, multiple sources, "
    "and same-file copies are unsupported.",
    shell_cmd_cp
  },
  {
    "mv",
    "Rename a file or directory",
    "mv [--] SOURCE DESTINATION",
    "Rename one path using the filesystem rename operation. On TMPFS, the "
    "destination must not already exist.",
    shell_cmd_mv
  },
  {
    "rm",
    "Remove files",
    "rm [-f] [--] FILE...",
    "Remove one or more files. -f ignores missing files. Directories are not "
    "removed recursively; use rmdir for empty directories.",
    shell_cmd_rm
  },
  {
    "rmdir",
    "Remove empty directories",
    "rmdir [--] DIRECTORY...",
    "Remove one or more empty directories. Non-empty directories are "
    "rejected; parent removal options are not implemented.",
    shell_cmd_rmdir
  },
  {
    "basename",
    "Print a path's final component",
    "basename PATH [SUFFIX]",
    "Remove trailing slashes and print the final path component. If SUFFIX "
    "matches the end of a non-empty component, remove it.",
    shell_cmd_basename
  },
  {
    "dirname",
    "Print a path's parent directory",
    "dirname PATH",
    "Print the parent portion of PATH. A path without a directory component "
    "prints '.'; root paths print '/'.",
    shell_cmd_dirname
  },
};

static const struct shell_command_s *shell_find_command(const char *name)
{
  unsigned int i;

  for (i = 0; i < sizeof(g_shell_commands) / sizeof(g_shell_commands[0]); i++)
    {
      if (strcmp(name, g_shell_commands[i].name) == 0)
        {
          return &g_shell_commands[i];
        }
    }

  return NULL;
}

static const struct sinxos_shell_command_s *shell_find_extra(
  const struct sinxos_shell_io_s *io, const char *name)
{
  for (size_t i = 0; i < io->command_count; i++)
    {
      if (strcmp(io->commands[i].name, name) == 0) { return &io->commands[i]; }
    }
  return NULL;
}

int shell_validate_commands(const struct sinxos_shell_io_s *io)
{
  if (io->command_count > 16u ||
      (io->command_count != 0 && io->commands == NULL)) { return -EINVAL; }
  for (size_t i = 0; i < io->command_count; i++)
    {
      const struct sinxos_shell_command_s *c = &io->commands[i];
      if (c->name == NULL || c->description == NULL || c->usage == NULL ||
          c->details == NULL || c->handler == NULL || !c->name[0])
        { return -EINVAL; }
      size_t n = 0;
      while (c->name[n])
        {
          unsigned char ch = c->name[n++];
          if (n > 31u || ch <= ' ' || ch >= 0x7fu ||
              ch == '\'' || ch == '"' || ch == '\\') { return -EINVAL; }
        }
      if (shell_find_command(c->name) != NULL) { return -EEXIST; }
      for (size_t j = 0; j < i; j++)
        { if (!strcmp(c->name, io->commands[j].name)) { return -EEXIST; } }
    }
  return 0;
}

static int shell_is_space(char ch)
{
  return ch == ' ' || ch == '\t';
}

static int shell_parse(char *line, char *argv[], unsigned int maxargs)
{
  char *source = line;
  char *destination = line;
  unsigned int argc = 0;

  while (*source != '\0')
    {
      char quote = '\0';

      while (shell_is_space(*source))
        {
          source++;
        }

      if (*source == '\0')
        {
          break;
        }

      if (argc >= maxargs)
        {
          return -2;
        }

      argv[argc++] = destination;
      while (*source != '\0')
        {
          char ch = *source;

          if (quote != '\0')
            {
              if (ch == quote)
                {
                  quote = '\0';
                  source++;
                }
              else if (ch == '\\' && quote == '"' && source[1] != '\0')
                {
                  source++;
                  *destination++ = *source++;
                }
              else
                {
                  *destination++ = *source++;
                }

              continue;
            }

          if (shell_is_space(ch))
            {
              break;
            }

          if (ch == '"' || ch == '\'')
            {
              quote = ch;
              source++;
            }
          else if (ch == '\\' && source[1] != '\0')
            {
              source++;
              *destination++ = *source++;
            }
          else
            {
              *destination++ = *source++;
            }
        }

      if (quote != '\0')
        {
          return -1;
        }

      while (shell_is_space(*source))
        {
          source++;
        }

      *destination++ = '\0';
    }

  return (int)argc;
}

void shell_print_commands(struct shell_context_s *context)
{
  unsigned int i;
  size_t max_name_length = 0;

  for (i = 0; i < sizeof(g_shell_commands) / sizeof(g_shell_commands[0]); i++)
    {
      size_t name_length = strlen(g_shell_commands[i].name);

      if (name_length > max_name_length)
        {
          max_name_length = name_length;
        }
    }
  for (size_t n = 0; n < context->io->command_count; n++)
    {
      size_t length = strlen(context->io->commands[n].name);
      if (length > max_name_length) { max_name_length = length; }
    }

  shell_puts(context, "Available commands:\n");
  for (i = 0; i < sizeof(g_shell_commands) / sizeof(g_shell_commands[0]); i++)
    {
      size_t name_length = strlen(g_shell_commands[i].name);
      size_t column;

      shell_puts(context, "  ");
      shell_puts(context, g_shell_commands[i].name);

      for (column = name_length; column < max_name_length + 2; column++)
        {
          shell_putc(context, ' ');
        }

      shell_puts(context, g_shell_commands[i].description);
      shell_puts(context, "\n");
    }
  for (size_t n = 0; n < context->io->command_count; n++)
    {
      const struct sinxos_shell_command_s *c = &context->io->commands[n];
      shell_puts(context, "  ");
      shell_puts(context, c->name);
      for (size_t column = strlen(c->name); column < max_name_length + 2; column++)
        { shell_putc(context, ' '); }
      shell_puts(context, c->description);
      shell_putc(context, '\n');
    }

  shell_puts(context, "Use 'help COMMAND' or 'COMMAND --help' for details.\n");
}

static void shell_print_help_field(struct shell_context_s *context,
                                   const char *label, const char *text)
{
  const char *word;
  size_t column = 2 + strlen(label);

  shell_puts(context, "  ");
  shell_puts(context, label);
  while (column < SHELL_HELP_VALUE_COLUMN)
    {
      shell_putc(context, ' ');
      column++;
    }

  while (*text != '\0')
    {
      size_t word_length;

      while (*text == ' ')
        {
          text++;
        }

      if (*text == '\0')
        {
          break;
        }

      word = text;
      while (*text != '\0' && *text != ' ')
        {
          text++;
        }

      word_length = (size_t)(text - word);
      if (column > SHELL_HELP_VALUE_COLUMN &&
          column + 1 + word_length > SHELL_HELP_LINE_WIDTH)
        {
          shell_putc(context, '\n');
          for (column = 0; column < SHELL_HELP_VALUE_COLUMN; column++)
            {
              shell_putc(context, ' ');
            }
        }
      else if (column > SHELL_HELP_VALUE_COLUMN)
        {
          shell_putc(context, ' ');
          column++;
        }

      shell_write(context, word, word_length);
      column += word_length;
    }

  shell_putc(context, '\n');
}

int shell_print_command_help(struct shell_context_s *context,
                             const char *name)
{
  const struct shell_command_s *command = shell_find_command(name);
  const struct sinxos_shell_command_s *extra =
    shell_find_extra(context->io, name);

  if (command == NULL && extra == NULL)
    {
      shell_puts(context, "help: no help available for ");
      shell_puts(context, name);
      shell_puts(context, "\n");
      return -1;
    }

  shell_puts(context, "Command: ");
  shell_puts(context, command != NULL ? command->name : extra->name);
  shell_puts(context, "\n");
  shell_print_help_field(context, "Usage:",
                        command != NULL ? command->usage : extra->usage);
  shell_print_help_field(context, "Description:",
                        command != NULL ? command->description : extra->description);
  shell_print_help_field(context, "Details:",
                        command != NULL ? command->details : extra->details);
  return 0;
}

void shell_execute_line(char *line, struct shell_context_s *context)
{
  char *argv[SHELL_MAX_ARGS];
  const struct shell_command_s *command;
  int argc;

  argc = shell_parse(line, argv, SHELL_MAX_ARGS);
  if (argc == -1)
    {
      shell_puts(context, "Syntax error: unmatched quote\n");
      return;
    }

  if (argc == -2)
    {
      shell_puts(context, "Too many arguments\n");
      return;
    }

  if (argc == 0)
    {
      return;
    }

  command = shell_find_command(argv[0]);
  if (command == NULL)
    {
      const struct sinxos_shell_command_s *extra =
        shell_find_extra(context->io, argv[0]);
      if (extra != NULL)
        {
          if (argc == 2 &&
              (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")))
            { shell_print_command_help(context, extra->name); }
          else { extra->handler(context->io, argc, argv); }
          return;
        }
      shell_puts(context, "Unknown command: ");
      shell_puts(context, argv[0]);
      shell_puts(context, ". Type 'help'.\n");
      return;
    }

  if (argc == 2 &&
      (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0))
    {
      shell_print_command_help(context, command->name);
      return;
    }

  command->handler(argc, argv, context);
}
