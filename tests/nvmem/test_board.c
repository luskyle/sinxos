/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_otp.h"
#include "bsp/arm64/raspi4b/src/raspi4b_otp_resources.h"
#include "drivers/mailbox/bcm2835_mailbox.h"

static unsigned char *g_fixture;
static int g_fixture_size;
static unsigned char g_buffer[16384] __attribute__((aligned(8)));
static unsigned int g_mailbox_calls;
static uint32_t g_last_tag;
static uint32_t g_last_value[32];
static unsigned int g_last_words;
static int g_property_error;

void *kmm_zalloc(size_t size)
{
  return calloc(1, size);
}

void kmm_free(void *pointer)
{
  free(pointer);
}

static int node(const char *path)
{
  int result = fdt_path_offset(g_buffer, path);
  assert(result >= 0);
  return result;
}

static void reset_blob(void)
{
  assert(fdt_open_into(g_fixture, g_buffer, sizeof(g_buffer)) == 0);
}

static void set_reg(const char *path, uint32_t block, uint32_t words)
{
  uint32_t value[] = { cpu_to_fdt32(block), cpu_to_fdt32(words) };
  assert(fdt_setprop(g_buffer, node(path), "reg", value, sizeof(value)) == 0);
}

const void *fdt_get(void)
{
  return g_buffer;
}

unsigned int fdt_get_size(void)
{
  return (unsigned int)fdt_totalsize(g_buffer);
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address)
{
  assert(base != NULL && bus_address != NULL);
  *base = 0xfe00b880u;
  *bus_address = 0xc0100000u;
  return 0;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u &&
         value != NULL && value_words == 26u && response_words != NULL);
  g_mailbox_calls++;
  g_last_tag = tag;
  g_last_words = value_words;
  memcpy(g_last_value, value, value_words * sizeof(uint32_t));
  if (g_property_error < 0)
    {
      return g_property_error;
    }
  uint32_t block = value[0];
  uint32_t index = value[1];
  uint32_t words = value[2];
  for (uint32_t i = 0; i < words; i++)
    {
      value[3 + i] = 0x51000000u ^ (block << 16) ^ (index + i);
    }
  *response_words = 3u + words;
  return 0;
}

static uint32_t pattern(uint32_t block, uint32_t index)
{
  return 0x51000000u ^ (block << 16) ^ index;
}

static void test_resources(void)
{
  struct raspi4b_otp_resources_s result;
  struct raspi4b_otp_resources_s sentinel;
  memset(&sentinel, 0x5a, sizeof(sentinel));
  reset_blob();
  assert(raspi4b_otp_resources(NULL, sizeof(g_buffer), &result) == -EINVAL);
  assert(raspi4b_otp_resources(g_buffer, sizeof(g_buffer), NULL) == -EINVAL);
  assert(raspi4b_otp_resources(g_buffer, 1, &result) == -EINVAL);
  result = sentinel;
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == 0);
  assert(result.nvmem_node == node("/soc/nvmem"));
  assert(result.firmware_node == node("/soc/firmware"));
  assert(result.region[RASPI4B_OTP_OTP].block == 0 &&
         result.region[RASPI4B_OTP_OTP].words == 0xa6);
  assert(result.region[RASPI4B_OTP_CUSTOMER].block == 1 &&
         result.region[RASPI4B_OTP_CUSTOMER].words == 8);
  assert(result.region[RASPI4B_OTP_PRIVATE].block == 3 &&
         result.region[RASPI4B_OTP_PRIVATE].words == 8);

  reset_blob();
  assert(fdt_setprop_string(g_buffer, node("/"), "compatible",
                            "example,not-pi4") == 0);
  result = sentinel;
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -EINVAL);
  assert(memcmp(&result, &sentinel, sizeof(result)) == 0);

  reset_blob();
  assert(fdt_setprop_string(g_buffer, node("/soc/nvmem"), "compatible",
                            "example,nvmem") == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -ENODEV);

  reset_blob();
  assert(fdt_setprop_string(g_buffer, node("/soc/nvmem"), "status",
                            "disabled") == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -ENODEV);

  reset_blob();
  assert(fdt_setprop_u32(g_buffer, node("/soc/nvmem"), "#address-cells",
                         2) == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -ENODEV);

  reset_blob();
  assert(fdt_setprop_string(g_buffer, node("/soc/firmware"), "status",
                            "disabled") == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -ENODEV);

  reset_blob();
  assert(fdt_setprop_string(g_buffer, node("/soc/nvmem/nvmem_cust"), "status",
                            "disabled") == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -ENODEV);

  reset_blob();
  uint32_t bad_reg = cpu_to_fdt32(4);
  assert(fdt_setprop(g_buffer, node("/soc/nvmem/nvmem_priv"), "reg",
                     &bad_reg, sizeof(bad_reg)) == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -EINVAL);

  reset_blob();
  set_reg("/soc/nvmem/nvmem_priv", 3, 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -EINVAL);
  set_reg("/soc/nvmem/nvmem_priv", 3, 193);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -EINVAL);

  reset_blob();
  set_reg("/soc/nvmem/nvmem_cust", 0, 8);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -EINVAL);

  reset_blob();
  uint32_t bad_phandle = 0;
  assert(fdt_setprop(g_buffer, node("/soc/nvmem/nvmem_cust"), "firmware",
                     &bad_phandle, sizeof(bad_phandle)) == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -EINVAL);

  reset_blob();
  assert(fdt_setprop(g_buffer, node("/soc/nvmem/nvmem_cust"), "rw",
                     &bad_reg, sizeof(bad_reg)) == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -EINVAL);
  assert(fdt_setprop(g_buffer, node("/soc/nvmem/nvmem_cust"), "rw",
                     NULL, 0) == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == 0);

  reset_blob();
  int extra = fdt_add_subnode(g_buffer, node("/soc/nvmem"), "extra");
  assert(extra >= 0);
  assert(fdt_setprop_string(g_buffer, extra, "compatible",
                            "raspberrypi,rpi-otp") == 0);
  uint32_t firmware = cpu_to_fdt32(
    (uint32_t)fdt_get_phandle(g_buffer, node("/soc/firmware")));
  assert(fdt_setprop(g_buffer, extra, "firmware", &firmware,
                     sizeof(firmware)) == 0);
  uint32_t extra_reg[] = { cpu_to_fdt32(4), cpu_to_fdt32(1) };
  assert(fdt_setprop(g_buffer, extra, "reg", extra_reg,
                     sizeof(extra_reg)) == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == -ENOTSUP);
  assert(fdt_setprop_string(g_buffer, extra, "status", "disabled") == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == 0);

  reset_blob();
  int ignored = fdt_add_subnode(g_buffer, node("/soc/nvmem"), "metadata");
  assert(ignored >= 0);
  assert(fdt_setprop_string(g_buffer, ignored, "compatible",
                            "example,metadata") == 0);
  assert(raspi4b_otp_resources(g_buffer, (unsigned int)fdt_totalsize(g_buffer),
                               &result) == 0);
}

static void test_board_runtime(void)
{
  struct raspi4b_otp_s otp;
  uint32_t word;
  memset(&otp, 0, sizeof(otp));
  reset_blob();
  g_mailbox_calls = 0;
  g_property_error = 0;
  assert(raspi4b_otp_uninitialize(&otp) == -ENODEV);
  assert(raspi4b_otp_read(&otp, RASPI4B_OTP_OTP, 0, &word, 4) == -ENODEV);
  assert(raspi4b_otp_initialize(&otp) == 0 && otp.ready &&
         g_mailbox_calls == 0);
  for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
    {
      assert(otp.region[i].identity == &otp.region[i]);
    }
  assert(raspi4b_otp_initialize(&otp) == -EBUSY);
  assert(raspi4b_otp_read(&otp, RASPI4B_OTP_OTP, 4, &word, 4) == 0);
  assert(g_last_tag == 0x00030024u && g_last_words == 26u &&
         g_last_value[0] == 0 && g_last_value[1] == 1 &&
         g_last_value[2] == 1 && word == pattern(0, 1));
  assert(raspi4b_otp_read(&otp, RASPI4B_OTP_CUSTOMER, 0, &word, 4) == 0 &&
         g_last_value[0] == 1 && word == pattern(1, 0));
  assert(raspi4b_otp_read(&otp, RASPI4B_OTP_PRIVATE, 0, &word, 4) == 0 &&
         g_last_value[0] == 3 && word == pattern(3, 0));
  assert(raspi4b_otp_read(&otp, RASPI4B_OTP_COUNT, 0, &word, 4) == -EINVAL);
  word = 0x5a5a5a5au;
  g_property_error = -EACCES;
  assert(raspi4b_otp_read(&otp, RASPI4B_OTP_OTP, 0, &word, 4) == -EACCES &&
         word == 0x5a5a5a5au);
  g_property_error = 0;
  assert(raspi4b_otp_uninitialize(&otp) == 0 && !otp.ready);
  assert(raspi4b_otp_read(&otp, RASPI4B_OTP_OTP, 0, &word, 4) == -ENODEV);
  assert(raspi4b_otp_initialize(&otp) == 0);
  assert(raspi4b_otp_uninitialize(&otp) == 0);
}

int main(int argc, char **argv)
{
  assert(argc == 2);
  FILE *input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  long size = ftell(input);
  assert(size > 0 && size <= 4096);
  rewind(input);
  g_fixture = malloc((size_t)size);
  assert(g_fixture != NULL &&
         fread(g_fixture, 1, (size_t)size, input) == (size_t)size &&
         fclose(input) == 0);
  g_fixture_size = (int)size;
  assert(fdt_check_header(g_fixture) == 0);
  test_resources();
  test_board_runtime();
  free(g_fixture);
  puts("Raspberry Pi OTP resource and board tests passed.");
  return 0;
}
