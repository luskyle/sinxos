/****************************************************************************
 * tests/shell/test_input.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/shell.h"

#include "shell_internal.h"

#define TEST_INPUT_SIZE   1024
#define TEST_OUTPUT_SIZE  4096
#define TEST_COMMANDS     8

struct shell_test_s
{
  const char *input;
  size_t input_offset;
  char output[TEST_OUTPUT_SIZE];
  size_t output_length;
  char commands[TEST_COMMANDS][SHELL_LINE_SIZE];
  size_t command_count;
};

static void copy_text(char *destination, size_t capacity,
                      const char *source)
{
  size_t i = 0;

  while (i + 1 < capacity && source[i] != '\0')
    {
      destination[i] = source[i];
      i++;
    }

  destination[i] = '\0';
}

static int text_equal(const char *left, const char *right)
{
  while (*left != '\0' && *left == *right)
    {
      left++;
      right++;
    }

  return *left == *right;
}

static int contains_text(const char *text, const char *needle)
{
  size_t i;
  size_t j;

  for (i = 0; text[i] != '\0'; i++)
    {
      for (j = 0; needle[j] != '\0' && text[i + j] == needle[j]; j++)
        {
        }

      if (needle[j] == '\0')
        {
          return 1;
        }
    }

  return 0;
}

static size_t count_text(const char *text, const char *needle)
{
  size_t count = 0;
  size_t i = 0;

  while (text[i] != '\0')
    {
      size_t j = 0;

      while (needle[j] != '\0' && text[i + j] == needle[j])
        {
          j++;
        }

      if (needle[j] == '\0')
        {
          count++;
          i += j;
        }
      else
        {
          i++;
        }
    }

  return count;
}

static void append_char(char *buffer, size_t capacity, size_t *length,
                        char ch)
{
  if (*length + 1 < capacity)
    {
      buffer[(*length)++] = ch;
      buffer[*length] = '\0';
    }
}

static void append_text(char *buffer, size_t capacity, size_t *length,
                        const char *text)
{
  while (*text != '\0')
    {
      append_char(buffer, capacity, length, *text++);
    }
}

static void append_repeat(char *buffer, size_t capacity, size_t *length,
                          char ch, size_t count)
{
  while (count-- > 0)
    {
      append_char(buffer, capacity, length, ch);
    }
}

static int test_read_char(void *arg, char *ch)
{
  struct shell_test_s *test = arg;

  if (test->input[test->input_offset] == '\0')
    {
      return -EIO;
    }

  *ch = test->input[test->input_offset++];
  return 0;
}

static void test_write(void *arg, const char *data, size_t length)
{
  struct shell_test_s *test = arg;
  size_t i;

  for (i = 0; i < length && test->output_length + 1 < TEST_OUTPUT_SIZE; i++)
    {
      test->output[test->output_length++] = data[i];
    }

  test->output[test->output_length] = '\0';
}

void shell_execute_line(char *line, struct shell_context_s *context)
{
  struct shell_test_s *test = context->io->arg;

  if (test->command_count < TEST_COMMANDS)
    {
      copy_text(test->commands[test->command_count], SHELL_LINE_SIZE, line);
      test->command_count++;
    }

  if (text_equal(line, "exit"))
    {
      context->running = 0;
    }
}

int *__errno(void)
{
  static int error;
  return &error;
}

int shell_validate_commands(const struct sinxos_shell_io_s *io)
{ (void)io; return 0; } /* This fixture replaces parsing; see command tests. */

static int run_shell(struct shell_test_s *test)
{
  struct sinxos_shell_io_s io =
  {
    test,
    test_read_char,
    test_write,
    "P>",
    NULL,
    NULL,
    0
  };

  return sinxos_shell_run(&io);
}

static int test_line_endings(void)
{
  struct shell_test_s test = { .input = "one\r\n\nsecond\rthird\nexit\n" };

  if (run_shell(&test) != 0 ||
      test.command_count != 5 ||
      !text_equal(test.commands[0], "one") ||
      !text_equal(test.commands[1], "") ||
      !text_equal(test.commands[2], "second") ||
      !text_equal(test.commands[3], "third") ||
      !text_equal(test.commands[4], "exit") ||
      count_text(test.output, "P>") != 5)
    {
      return __LINE__;
    }

  return 0;
}

static int test_maximum_line(void)
{
  struct shell_test_s test = { 0 };
  char input[TEST_INPUT_SIZE] = "";
  size_t length = 0;

  append_text(input, sizeof(input), &length, "echo ");
  append_repeat(input, sizeof(input), &length, 'x', SHELL_LINE_SIZE - 1 - 5);
  append_char(input, sizeof(input), &length, '\n');
  append_text(input, sizeof(input), &length, "exit\n");
  test.input = input;

  if (run_shell(&test) != 0 ||
      test.command_count != 2 ||
      !contains_text(test.commands[0], "echo ") ||
      count_text(test.commands[0], "x") != SHELL_LINE_SIZE - 1 - 5 ||
      !text_equal(test.commands[1], "exit") ||
      contains_text(test.output, "input line too long"))
    {
      return __LINE__;
    }

  return 0;
}

static int test_overflow_rejection(void)
{
  struct shell_test_s test = { 0 };
  char input[TEST_INPUT_SIZE] = "";
  size_t length = 0;

  append_text(input, sizeof(input), &length, "echo ");
  append_repeat(input, sizeof(input), &length, ' ',
                SHELL_LINE_SIZE - 5);
  append_char(input, sizeof(input), &length, '\n');
  append_text(input, sizeof(input), &length, "echo ");
  append_repeat(input, sizeof(input), &length, ' ',
                SHELL_LINE_SIZE + 1 - 5);
  append_char(input, sizeof(input), &length, '\n');
  append_text(input, sizeof(input), &length, "exit\n");
  test.input = input;

  if (run_shell(&test) != 0 ||
      test.command_count != 1 ||
      !text_equal(test.commands[0], "exit") ||
      count_text(test.output, "shell: input line too long\n") != 2)
    {
      return __LINE__;
    }

  return 0;
}

static int test_overflow_editing(void)
{
  struct shell_test_s test = { 0 };
  char input[TEST_INPUT_SIZE] = "";
  size_t length = 0;

  append_repeat(input, sizeof(input), &length, 'x', SHELL_LINE_SIZE - 1);
  append_char(input, sizeof(input), &length, 'y');
  append_char(input, sizeof(input), &length, '\b');
  append_char(input, sizeof(input), &length, 'z');
  append_char(input, sizeof(input), &length, '\n');
  append_text(input, sizeof(input), &length, "exit\n");
  test.input = input;

  if (run_shell(&test) != 0 ||
      test.command_count != 2 ||
      test.commands[0][SHELL_LINE_SIZE - 2] != 'z' ||
      test.commands[0][SHELL_LINE_SIZE - 1] != '\0' ||
      !text_equal(test.commands[1], "exit") ||
      contains_text(test.output, "input line too long"))
    {
      return __LINE__;
    }

  test = (struct shell_test_s){ 0 };
  input[0] = '\0';
  length = 0;
  append_repeat(input, sizeof(input), &length, 'x', SHELL_LINE_SIZE - 1);
  append_char(input, sizeof(input), &length, 'y');
  append_char(input, sizeof(input), &length, 0x01);
  append_text(input, sizeof(input), &length, "\033[3~z\nexit\n");
  test.input = input;

  if (run_shell(&test) != 0 ||
      test.command_count != 2 ||
      test.commands[0][0] != 'z' ||
      test.commands[0][SHELL_LINE_SIZE - 2] != 'x' ||
      test.commands[0][SHELL_LINE_SIZE - 1] != '\0' ||
      !text_equal(test.commands[1], "exit") ||
      contains_text(test.output, "input line too long"))
    {
      return __LINE__;
    }

  return 0;
}

static int test_overflow_noop_and_history(void)
{
  struct shell_test_s test = { 0 };
  char input[TEST_INPUT_SIZE] = "";
  size_t length = 0;

  append_repeat(input, sizeof(input), &length, 'x', SHELL_LINE_SIZE);
  append_text(input, sizeof(input), &length, "\033[3~");
  append_char(input, sizeof(input), &length, 0x01);
  append_char(input, sizeof(input), &length, '\b');
  append_char(input, sizeof(input), &length, '\n');
  append_text(input, sizeof(input), &length, "exit\n");
  test.input = input;

  if (run_shell(&test) != 0 ||
      test.command_count != 1 ||
      !text_equal(test.commands[0], "exit") ||
      !contains_text(test.output, "shell: input line too long\n"))
    {
      return __LINE__;
    }

  test = (struct shell_test_s){ 0 };
  input[0] = '\0';
  length = 0;
  append_text(input, sizeof(input), &length, "echo old\n");
  append_repeat(input, sizeof(input), &length, 'x', SHELL_LINE_SIZE);
  append_text(input, sizeof(input), &length, "\033[A\033[B\nexit\n");
  test.input = input;

  if (run_shell(&test) != 0 ||
      test.command_count != 2 ||
      !text_equal(test.commands[0], "echo old") ||
      !text_equal(test.commands[1], "exit") ||
      !contains_text(test.output, "shell: input line too long\n"))
    {
      return __LINE__;
    }

  test = (struct shell_test_s){ 0 };
  input[0] = '\0';
  length = 0;
  append_text(input, sizeof(input), &length, "echo old\n");
  append_repeat(input, sizeof(input), &length, 'x', SHELL_LINE_SIZE);
  append_text(input, sizeof(input), &length, "\033[A\nexit\n");
  test.input = input;

  if (run_shell(&test) != 0 ||
      test.command_count != 3 ||
      !text_equal(test.commands[0], "echo old") ||
      !text_equal(test.commands[1], "echo old") ||
      !text_equal(test.commands[2], "exit") ||
      contains_text(test.output, "shell: input line too long\n"))
    {
      return __LINE__;
    }

  return 0;
}

int main(void)
{
  int ret;

  ret = test_line_endings();
  if (ret != 0)
    {
      return 1;
    }

  ret = test_maximum_line();
  if (ret != 0)
    {
      return 1;
    }

  ret = test_overflow_rejection();
  if (ret != 0)
    {
      return 1;
    }

  ret = test_overflow_editing();
  if (ret != 0)
    {
      return 1;
    }

  return test_overflow_noop_and_history() != 0;
}
