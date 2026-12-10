/****************************************************************************
 * libs/shell/shell_parse.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/string.h"

#include "shell_internal.h"

static const struct shell_command_s g_shell_commands[] =
{
  { "help",    "List available commands",        shell_cmd_help },
  { "version", "Show SinxOS version",            shell_cmd_version },
  { "echo",    "Print arguments",                shell_cmd_echo },
  { "uname",   "Show system and board details",   shell_cmd_uname },
  { "uptime",  "Show time since system start",    shell_cmd_uptime },
  { "meminfo", "Show heap usage",                 shell_cmd_meminfo },
  { "clear",   "Clear the terminal",              shell_cmd_clear },
  { "exit",    "Stop the shell",                  shell_cmd_exit },
  { "pwd",     "Print the current directory",     shell_cmd_pwd },
  { "cd",      "Change the current directory",    shell_cmd_cd },
  { "ls",      "List directory entries",          shell_cmd_ls },
  { "cat",     "Write file contents to terminal", shell_cmd_cat },
  { "mkdir",   "Create directories",              shell_cmd_mkdir },
  { "touch",   "Ensure files exist",              shell_cmd_touch },
  { "cp",      "Copy a file",                     shell_cmd_cp },
  { "mv",      "Rename a file or directory",       shell_cmd_mv },
  { "rm",      "Remove files",                    shell_cmd_rm },
  { "rmdir",   "Remove empty directories",         shell_cmd_rmdir },
  { "basename", "Print a path's final component",  shell_cmd_basename },
  { "dirname",  "Print a path's parent directory", shell_cmd_dirname },
};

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

  shell_puts(context, "Available commands:\n");
  for (i = 0; i < sizeof(g_shell_commands) / sizeof(g_shell_commands[0]); i++)
    {
      shell_puts(context, "  ");
      shell_puts(context, g_shell_commands[i].name);
      shell_puts(context, " - ");
      shell_puts(context, g_shell_commands[i].description);
      shell_puts(context, "\n");
    }
}

void shell_execute_line(char *line, struct shell_context_s *context)
{
  char *argv[SHELL_MAX_ARGS];
  unsigned int i;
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

  for (i = 0; i < sizeof(g_shell_commands) / sizeof(g_shell_commands[0]); i++)
    {
      if (strcmp(argv[0], g_shell_commands[i].name) == 0)
        {
          g_shell_commands[i].handler(argc, argv, context);
          return;
        }
    }

  shell_puts(context, "Unknown command: ");
  shell_puts(context, argv[0]);
  shell_puts(context, ". Type 'help'.\n");
}
