/****************************************************************************
 * tests/shell/test_commands.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual parser, metadata/help and dispatcher. Built-in implementations are
 * outside this test; their handlers only record dispatch.
 ****************************************************************************/
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "shell_internal.h"

static char output[8192], argument[128];
static size_t used;
static unsigned int calls, builtins;
static unsigned int input_reads;
static int arguments;
static const char *input;
static int read_input(void *arg,char *ch)
{
  assert(arg==output);input_reads++;
  if(!*input)return -ENODATA;
  *ch=*input++;return 0;
}
static void write_output(void *arg,const char *data,size_t size)
{
  assert(arg==output && used+size<sizeof(output));
  memcpy(output+used,data,size);used+=size;output[used]=0;
}
static int extra(const struct sinxos_shell_io_s *io,int argc,char *argv[])
{
  assert(io->arg==output && !strcmp(argv[0],"board-input"));
  calls++;arguments=argc;strcpy(argument,argc>1?argv[1]:"");return -EIO;
}
#define BUILTIN(name) int name(int argc,char *argv[],struct shell_context_s *ctx) \
{ (void)argc;(void)argv;assert(ctx->io->arg==output);builtins++;return 0; }
BUILTIN(shell_cmd_basename) BUILTIN(shell_cmd_cat) BUILTIN(shell_cmd_cd)
BUILTIN(shell_cmd_clear) BUILTIN(shell_cmd_cp) BUILTIN(shell_cmd_dirname)
BUILTIN(shell_cmd_echo) BUILTIN(shell_cmd_help) BUILTIN(shell_cmd_ls)
BUILTIN(shell_cmd_meminfo) BUILTIN(shell_cmd_mkdir) BUILTIN(shell_cmd_mv)
BUILTIN(shell_cmd_pwd) BUILTIN(shell_cmd_reboot) BUILTIN(shell_cmd_rm)
BUILTIN(shell_cmd_rmdir) BUILTIN(shell_cmd_touch) BUILTIN(shell_cmd_tree)
BUILTIN(shell_cmd_uname) BUILTIN(shell_cmd_uptime) BUILTIN(shell_cmd_version)
BUILTIN(shell_cmd_writefile)
static void execute(const char *text,struct shell_context_s *ctx)
{
  char line[256];assert(strlen(text)<sizeof(line));strcpy(line,text);
  used=0;output[0]=0;shell_execute_line(line,ctx);
}
int main(void)
{
  struct sinxos_shell_command_s commands[2]=
    {{"board-input","Explicit input control","board-input OP PATH",
      "No implicit target or start.",extra}};
  struct sinxos_shell_io_s io={.arg=output,.write=write_output,
                             .commands=commands,.command_count=1};
  struct shell_context_s ctx={.io=&io};
  assert(!shell_validate_commands(&io));
  execute("board-input 'two words'",&ctx);
  assert(calls==1 && arguments==2 && !strcmp(argument,"two words"));
  execute("board-input \"\" tail",&ctx);
  assert(calls==2 && arguments==3 && !argument[0]);
  execute("board-input --help",&ctx);
  assert(calls==2 && strstr(output,"Command: board-input") &&
         strstr(output,"board-input OP PATH") && strstr(output,"No implicit"));
  execute("board-input -h",&ctx);assert(calls==2 && strstr(output,"Usage:"));
  execute("board-input --help extra",&ctx);assert(calls==3 && arguments==3);
  execute("echo built-in",&ctx);assert(builtins==1 && calls==3);
  execute("missing-command",&ctx);assert(strstr(output,"Unknown command:"));
  execute("board-input 'unclosed",&ctx);assert(calls==3 && strstr(output,"Syntax error:"));
  execute("board-input a b c d e f g h i j k l",&ctx);
  assert(calls==3 && strstr(output,"Too many arguments"));
  used=0;output[0]=0;shell_print_commands(&ctx);
  assert(strstr(output,"board-input") && strstr(output,"Explicit input control") &&
         strstr(output,"reboot") && strstr(output,"help COMMAND"));
  used=0;output[0]=0;assert(!shell_print_command_help(&ctx,"board-input"));
  assert(strstr(output,"No implicit target or start."));
  io.command_count=0;assert(!shell_validate_commands(&io));
  execute("board-input",&ctx);assert(calls==3 && strstr(output,"Unknown command:"));
  io.command_count=1;io.commands=NULL;assert(shell_validate_commands(&io)==-EINVAL);
  io.commands=commands;io.command_count=17;assert(shell_validate_commands(&io)==-EINVAL);
  io.command_count=2;commands[1]=commands[0];assert(shell_validate_commands(&io)==-EEXIST);
  io.command_count=1;
  const char *invalid[]={"", "two words", "tab\tname", "quote'", "quote\"", "back\\slash",
                         "longer-than-thirty-one-characters-in-this-command", "\x7f"};
  for(size_t n=0;n<sizeof(invalid)/sizeof(invalid[0]);n++)
    {commands[0].name=invalid[n];assert(shell_validate_commands(&io)==-EINVAL);}
  commands[0].name="reboot";assert(shell_validate_commands(&io)==-EEXIST);
  commands[0].name="board-input";
  commands[0].handler=NULL;assert(shell_validate_commands(&io)==-EINVAL);
  commands[0].handler=extra;
  const char **fields[]={&commands[0].name,&commands[0].description,
                         &commands[0].usage,&commands[0].details};
  for(size_t i=0;i<4;i++)
    {const char *old=*fields[i];*fields[i]=NULL;assert(shell_validate_commands(&io)==-EINVAL);*fields[i]=old;}
  assert(!shell_validate_commands(&io));
  io.read_char=read_input;io.prompt="P>";
  input="board-input 'from run'\nboard-input --help\n";
  unsigned int previous=calls;used=0;output[0]=0;
  assert(sinxos_shell_run(&io)==-ENODATA && calls==previous+1 &&
         !strcmp(argument,"from run") && strstr(output,"Command: board-input"));
  unsigned int reads_before=input_reads;
  io.command_count=17;
  assert(sinxos_shell_run(&io)==-EINVAL && input_reads==reads_before);
  io.command_count=1;
  puts("Shell extension commands passed: metadata admission, parser/quoting, built-in isolation, help/discovery and disabled table.");
  return 0;
}
