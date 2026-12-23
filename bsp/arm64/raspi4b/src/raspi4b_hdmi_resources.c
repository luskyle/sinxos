/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_resources.h"

#define HDMI_NODE_PATH0 "/soc/hdmi@7ef00700"
#define HDMI_NODE_PATH1 "/soc/hdmi@7ef05700"
#define HDMI_COMPAT0 "brcm,bcm2711-hdmi0"
#define HDMI_COMPAT1 "brcm,bcm2711-hdmi1"
#define DDC_PATH0 "/soc/i2c@7ef04500"
#define DDC_PATH1 "/soc/i2c@7ef09500"
#define DDC_COMPAT "brcm,bcm2711-hdmi-i2c"
#define DVP_PATH "/soc/clock@7ef00000"
#define DVP_COMPAT "brcm,brcm2711-dvp"
#define L2_PATH "/soc/interrupt-controller@7ef00100"
#define L2_COMPAT "brcm,bcm2711-l2-intc"
#define L2_COMPAT_ALT "brcm,l2-intc"
#define CLOCK_PATH "/soc/firmware/clocks"
#define CLOCK_COMPAT "raspberrypi,firmware-clocks"
#define DMA_PATH "/soc/dma-controller@7e007000"
#define DMA_COMPAT "brcm,bcm2835-dma"
#define FIXED27_PATH "/clk-27M"
#define FIXED108_PATH "/clk-108M"

struct window_binding_s
{
  uintptr_t base;
  uint32_t size;
};

struct hdmi_binding_s
{
  const char *path;
  const char *compatible;
  const char *ddc_path;
  struct window_binding_s window[RASPI4B_HDMI_WINDOW_COUNT];
  struct window_binding_s ddc_bsc;
  struct window_binding_s ddc_auto;
  uint8_t line[RASPI4B_HDMI_LINE_COUNT];
  uint32_t reset_id;
  uint32_t audio_dma;
};

static const struct hdmi_binding_s g_bindings[RASPI4B_HDMI_COUNT] =
{
  {
    HDMI_NODE_PATH0, HDMI_COMPAT0, DDC_PATH0,
    {
      { UINT32_C(0xfef00700), 0x300u },
      { UINT32_C(0xfef00300), 0x200u },
      { UINT32_C(0xfef00f00), 0x080u },
      { UINT32_C(0xfef00f80), 0x080u },
      { UINT32_C(0xfef01b00), 0x200u },
      { UINT32_C(0xfef01f00), 0x400u },
      { UINT32_C(0xfef00200), 0x080u },
      { UINT32_C(0xfef04300), 0x100u },
      { UINT32_C(0xfef20000), 0x100u },
      { UINT32_C(0xfef00100), 0x030u }
    },
    { UINT32_C(0xfef04500), 0x100u },
    { UINT32_C(0xfef00b00), 0x300u },
    { 0u, 1u, 2u, 3u, 4u, 5u }, 0u, UINT32_C(0x41fa000a)
  },
  {
    HDMI_NODE_PATH1, HDMI_COMPAT1, DDC_PATH1,
    {
      { UINT32_C(0xfef05700), 0x300u },
      { UINT32_C(0xfef05300), 0x200u },
      { UINT32_C(0xfef05f00), 0x080u },
      { UINT32_C(0xfef05f80), 0x080u },
      { UINT32_C(0xfef06b00), 0x200u },
      { UINT32_C(0xfef06f00), 0x400u },
      { UINT32_C(0xfef00280), 0x080u },
      { UINT32_C(0xfef09300), 0x100u },
      { UINT32_C(0xfef20000), 0x100u },
      { UINT32_C(0xfef00100), 0x030u }
    },
    { UINT32_C(0xfef09500), 0x100u },
    { UINT32_C(0xfef05b00), 0x300u },
    { 8u, 7u, 6u, 9u, 10u, 11u }, 1u, UINT32_C(0x41fa0011)
  }
};

static const unsigned char g_reg_names[] =
  "hdmi\0dvp\0phy\0rm\0packet\0metadata\0csc\0cec\0hd\0intr2";
static const unsigned char g_clock_names[] = "hdmi\0bvb\0audio\0cec";
static const unsigned char g_irq_names[] =
  "cec-tx\0cec-rx\0cec-low\0wakeup\0hpd-connected\0hpd-removed";
static const unsigned char g_ddc_reg_names[] = "bsc\0auto-i2c";

static uint32_t hdmi_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) | (uint32_t)data[3];
}

static int hdmi_node_compatible(const void *fdt, int node,
                                const char *compatible)
{
  int match = -1;

  while ((match = dtb_next_compatible(fdt, match, compatible)) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }
  return match == DTB_ERR_NOTFOUND ? 0 : match;
}

static int hdmi_u32(const void *fdt, int node, const char *name,
                    uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }
  if (length != 4)
    {
      return -EINVAL;
    }
  *value = hdmi_be32(property);
  return 0;
}

static bool hdmi_name_is(const void *fdt, int node, const char *name)
{
  const char *actual = dtb_node_name(fdt, node);
  size_t length;

  if (actual == NULL)
    {
      return false;
    }
  length = strlen(name);
  return strncmp(actual, name, length) == 0 &&
         (actual[length] == '\0' ||
          (actual[length] == '@' && actual[length + 1] != '\0'));
}

static int hdmi_validate_board(const void *fdt)
{
  int node = dtb_next_compatible(fdt, -1, "raspi4b");
  int soc;

  node = dtb_next_compatible(fdt, -1, "raspberrypi,4-model-b");
  if (node != 0 ||
      dtb_next_compatible(fdt, node, "raspberrypi,4-model-b") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  soc = dtb_path_offset(fdt, "/soc");
  if (soc <= 0 || dtb_parent(fdt, soc) != 0 ||
      !hdmi_name_is(fdt, soc, "soc") ||
      hdmi_node_compatible(fdt, soc, "simple-bus") != 1 ||
      dtb_node_available_recursive(fdt, soc) != 1 ||
      dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1)
    {
      return -EINVAL;
    }
  return 0;
}

static int hdmi_unique_provider(const void *fdt, const char *path,
                                const char *compatible,
                                const char *cells_name, uint32_t cells)
{
  int first = dtb_next_compatible(fdt, -1, compatible);
  int ret;

  if (first < 0)
    {
      return first == DTB_ERR_NOTFOUND ? -ENODEV : first;
    }
  if (dtb_next_compatible(fdt, first, compatible) != DTB_ERR_NOTFOUND ||
      first != dtb_path_offset(fdt, path))
    {
      return -EINVAL;
    }
  ret = dtb_node_available_recursive(fdt, first);
  if (ret != 1)
    {
      return ret < 0 ? ret : -ENODEV;
    }
  if (cells_name != NULL)
    {
      uint32_t value;

      ret = hdmi_u32(fdt, first, cells_name, &value);
      if (ret < 0 || value != cells)
        {
          return ret < 0 ? ret : -EINVAL;
        }
    }
  return first;
}

static int hdmi_validate_fixed(const void *fdt, const char *path,
                               uint32_t frequency)
{
  int node = dtb_path_offset(fdt, path);
  uint32_t value;
  int ret;

  if (node <= 0 || hdmi_node_compatible(fdt, node, "fixed-clock") != 1 ||
      dtb_node_available_recursive(fdt, node) != 1)
    {
      return -EINVAL;
    }
  ret = hdmi_u32(fdt, node, "#clock-cells", &value);
  if (ret < 0 || value != 0u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = hdmi_u32(fdt, node, "clock-frequency", &value);
  return ret < 0 ? ret : value == frequency ? 0 : -EINVAL;
}

static int hdmi_validate_dvp(const void *fdt, int *dvp)
{
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  int fixed;
  int node;
  int length;
  int ret;

  node = hdmi_unique_provider(fdt, DVP_PATH, DVP_COMPAT, NULL, 0u);
  if (node < 0)
    {
      return node;
    }
  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != UINT32_C(0xfef00000) || size != UINT32_C(0x10) ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  {
    uint32_t cells;

    ret = hdmi_u32(fdt, node, "#clock-cells", &cells);
    if (ret < 0 || cells != 1u)
      {
        return ret < 0 ? ret : -EINVAL;
      }
    ret = hdmi_u32(fdt, node, "#reset-cells", &cells);
    if (ret < 0 || cells != 1u)
      {
        return ret < 0 ? ret : -EINVAL;
      }
  }
  fixed = dtb_path_offset(fdt, FIXED108_PATH);
  if (fixed <= 0 || hdmi_validate_fixed(fdt, FIXED108_PATH,
                                        UINT32_C(108000000)) < 0)
    {
      return -EINVAL;
    }
  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, hdmi_be32(property)) != fixed)
    {
      return -EINVAL;
    }
  *dvp = node;
  return 0;
}

static int hdmi_validate_l2(const void *fdt, int *l2)
{
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  unsigned int flags;
  unsigned int irq;
  uint32_t cells;
  int node;
  int length;
  int ret;

  node = hdmi_unique_provider(fdt, L2_PATH, L2_COMPAT, NULL, 0u);
  if (node < 0)
    {
      return node;
    }
  if (hdmi_node_compatible(fdt, node, L2_COMPAT_ALT) != 1 ||
      dtb_property(fdt, node, "interrupt-controller", &length) == NULL ||
      length != 0)
    {
      return -EINVAL;
    }
  ret = hdmi_u32(fdt, node, "#interrupt-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != UINT32_C(0xfef00100) ||
      size != UINT32_C(0x30) ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  property = dtb_property(fdt, node, "interrupts", &length);
  if (property == NULL || length != 12)
    {
      return -EINVAL;
    }
  ret = dtb_gicv2_interrupt(fdt, node, 0, &irq, &flags);
  if (ret < 0 || irq != RASPI4B_HDMI_L2_IRQ ||
      (flags != 1u && flags != 4u) ||
      dtb_gicv2_interrupt(fdt, node, 1, &irq, &flags) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  *l2 = node;
  return 0;
}

static int hdmi_validate_windows(const void *fdt, int node,
                                 const struct hdmi_binding_s *binding,
                                 struct raspi4b_hdmi_resource_s *result)
{
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  int length;
  unsigned int index;
  int ret;

  property = dtb_property(fdt, node, "reg-names", &length);
  if (property == NULL || length != (int)sizeof(g_reg_names) ||
      memcmp(property, g_reg_names, sizeof(g_reg_names)) != 0)
    {
      return -EINVAL;
    }
  for (index = 0; index < RASPI4B_HDMI_WINDOW_COUNT; index++)
    {
      ret = dtb_translate_reg(fdt, node, index, &address, &size);
      if (ret < 0 || address != binding->window[index].base ||
          size != binding->window[index].size)
        {
          return ret < 0 ? ret : -EINVAL;
        }
      result->window[index].base = (uintptr_t)address;
      result->window[index].size = (size_t)size;
    }
  if (dtb_reg(fdt, node, index, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  return 0;
}

static int hdmi_validate_clocks(const void *fdt, int node, const int *dvp,
                                int fixed, uint32_t dvp_cell)
{
  const unsigned char *property;
  int firmware;
  int length;

  firmware = hdmi_unique_provider(fdt, CLOCK_PATH, CLOCK_COMPAT,
                                  "#clock-cells", 1u);
  if (firmware < 0)
    {
      return firmware;
    }
  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != 28 ||
      dtb_phandle_node(fdt, hdmi_be32(property)) != firmware ||
      hdmi_be32(property + 4u) != RASPI4B_HDMI_CLOCK_ID ||
      dtb_phandle_node(fdt, hdmi_be32(property + 8u)) != firmware ||
      hdmi_be32(property + 12u) != RASPI4B_HDMI_BVB_CLOCK_ID ||
      dtb_phandle_node(fdt, hdmi_be32(property + 16u)) != *dvp ||
      hdmi_be32(property + 20u) != dvp_cell ||
      dtb_phandle_node(fdt, hdmi_be32(property + 24u)) != fixed)
    {
      return -EINVAL;
    }
  property = dtb_property(fdt, node, "clock-names", &length);
  if (property == NULL || length != (int)sizeof(g_clock_names) ||
      memcmp(property, g_clock_names, sizeof(g_clock_names)) != 0)
    {
      return -EINVAL;
    }
  return 0;
}

static int hdmi_validate_irqs(const void *fdt, int node, int l2,
                              const struct hdmi_binding_s *binding,
                              struct raspi4b_hdmi_resource_s *result)
{
  const unsigned char *property;
  unsigned int index;
  int length;

  property = dtb_property(fdt, node, "interrupt-parent", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, hdmi_be32(property)) != l2)
    {
      return -EINVAL;
    }
  property = dtb_property(fdt, node, "interrupts", &length);
  if (property == NULL ||
      length != RASPI4B_HDMI_LINE_COUNT * (int)sizeof(uint32_t))
    {
      return -EINVAL;
    }
  for (index = 0; index < RASPI4B_HDMI_LINE_COUNT; index++)
    {
      if (hdmi_be32(property + index * 4u) != binding->line[index])
        {
          return -EINVAL;
        }
      result->l2_line[index] = binding->line[index];
    }
  property = dtb_property(fdt, node, "interrupt-names", &length);
  if (property == NULL || length != (int)sizeof(g_irq_names) ||
      memcmp(property, g_irq_names, sizeof(g_irq_names)) != 0)
    {
      return -EINVAL;
    }
  return 0;
}

static int hdmi_validate_ddc(const void *fdt, int node, int ddc,
                             const struct hdmi_binding_s *binding,
                             struct raspi4b_hdmi_resource_s *result)
{
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  uint32_t frequency;
  int length;
  int ret;

  property = dtb_property(fdt, node, "ddc", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, hdmi_be32(property)) != ddc)
    {
      return -EINVAL;
    }
  if (hdmi_node_compatible(fdt, ddc, DDC_COMPAT) != 1 ||
      dtb_node_available_recursive(fdt, ddc) != 1)
    {
      return -ENODEV;
    }
  property = dtb_property(fdt, ddc, "reg-names", &length);
  if (property == NULL || length != (int)sizeof(g_ddc_reg_names) ||
      memcmp(property, g_ddc_reg_names, sizeof(g_ddc_reg_names)) != 0)
    {
      return -EINVAL;
    }
  ret = dtb_translate_reg(fdt, ddc, 0, &address, &size);
  if (ret < 0 || address != binding->ddc_bsc.base ||
      size != binding->ddc_bsc.size)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  result->ddc_bsc.base = (uintptr_t)address;
  result->ddc_bsc.size = (size_t)size;
  ret = dtb_translate_reg(fdt, ddc, 1, &address, &size);
  if (ret < 0 || address != binding->ddc_auto.base ||
      size != binding->ddc_auto.size ||
      dtb_reg(fdt, ddc, 2, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  result->ddc_auto.base = (uintptr_t)address;
  result->ddc_auto.size = (size_t)size;
  ret = hdmi_u32(fdt, ddc, "clock-frequency", &frequency);
  if (ret < 0 || frequency != 97500u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  return 0;
}

static int hdmi_validate_dma(const void *fdt, int node,
                             const struct hdmi_binding_s *binding,
                             struct raspi4b_hdmi_resource_s *result)
{
  const unsigned char *property;
  int dma;
  int length;

  dma = hdmi_unique_provider(fdt, DMA_PATH, DMA_COMPAT,
                             "#dma-cells", 1u);
  if (dma < 0)
    {
      return dma;
    }
  property = dtb_property(fdt, node, "dmas", &length);
  if (property == NULL || length != 8 ||
      dtb_phandle_node(fdt, hdmi_be32(property)) != dma)
    {
      return -EINVAL;
    }
  result->audio_dma = hdmi_be32(property + 4u);
  if (result->audio_dma != binding->audio_dma)
    {
      return -EINVAL;
    }
  /* The BCM2835 DMA specifier is the DREQ number. Linux's DT binding uses
   * the historical 0x41fa000a form where the low bits are the DREQ; retain
   * the raw value while exposing the decoded hardware selector. */
  result->audio_dma_dreq = result->audio_dma & 0x1fu;
  result->audio_dma_channel = 0u;
  property = dtb_property(fdt, node, "dma-names", &length);
  if (property == NULL || length != 9 ||
      memcmp(property, "audio-rx", 9u) != 0)
    {
      return -EINVAL;
    }
  return 0;
}

static int hdmi_validate(const void *fdt, unsigned int index, int node,
                         struct raspi4b_hdmi_resource_s *result)
{
  const struct hdmi_binding_s *binding = &g_bindings[index];
  const unsigned char *property;
  int fixed;
  int dvp;
  int l2;
  int ddc;
  int length;
  int ret;

  if (hdmi_node_compatible(fdt, node, binding->compatible) != 1)
    {
      return -EINVAL;
    }
  ret = hdmi_validate_dvp(fdt, &dvp);
  if (ret == 0)
    {
      fixed = dtb_path_offset(fdt, FIXED27_PATH);
      if (fixed <= 0 || hdmi_validate_fixed(
            fdt, FIXED27_PATH, RASPI4B_HDMI_FIXED_CLOCK_HZ) < 0)
        {
          ret = -EINVAL;
        }
    }
  if (ret == 0)
    {
      ret = hdmi_validate_windows(fdt, node, binding, result);
    }
  if (ret == 0)
    {
      ret = hdmi_validate_clocks(fdt, node, &dvp, fixed,
                                 binding->reset_id);
    }
  if (ret == 0)
    {
      property = dtb_property(fdt, node, "resets", &length);
      if (property == NULL || length != 8 ||
          dtb_phandle_node(fdt, hdmi_be32(property)) != dvp ||
          hdmi_be32(property + 4u) != binding->reset_id)
        {
          ret = -EINVAL;
        }
    }
  if (ret == 0)
    {
      ret = hdmi_validate_l2(fdt, &l2);
    }
  if (ret == 0)
    {
      ret = hdmi_validate_irqs(fdt, node, l2, binding, result);
    }
  if (ret == 0)
    {
      ddc = dtb_path_offset(fdt, binding->ddc_path);
      if (ddc <= 0)
        {
          ret = -ENODEV;
        }
      else
        {
          ret = hdmi_validate_ddc(fdt, node, ddc, binding, result);
        }
    }
  if (ret == 0)
    {
      ret = hdmi_validate_dma(fdt, node, binding, result);
    }
  if (ret == 0)
    {
      property = dtb_property(fdt, node, "wifi-2.4ghz-coexistence", &length);
      if (property != NULL && length != 0)
        {
          ret = -EINVAL;
        }
      else
        {
          result->wifi_coexistence = property != NULL;
        }
    }
  return ret;
}

int raspi4b_hdmi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_hdmi_resources_s *resources)
{
  struct raspi4b_hdmi_resources_s result;
  unsigned int index;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  ret = hdmi_validate_board(fdt);
  if (ret < 0)
    {
      return ret;
    }
  memset(&result, 0, sizeof(result));
  for (index = 0; index < RASPI4B_HDMI_COUNT; index++)
    {
      const struct hdmi_binding_s *binding = &g_bindings[index];
      int actual = dtb_path_offset(fdt, binding->path);
      int match = -1;
      int found = 0;

      while ((match = dtb_next_compatible(fdt, match, binding->compatible))
             >= 0)
        {
          if (match != actual)
            {
              return -EINVAL;
            }
          found++;
        }
      if (match != DTB_ERR_NOTFOUND ||
          (actual != DTB_ERR_NOTFOUND && !found))
        {
          return -EINVAL;
        }
      if (!found)
        {
          continue;
        }
      result.port[index].present = true;
      result.port[index].node = actual;
      ret = dtb_node_available_recursive(fdt, actual);
      if (ret < 0)
        {
          return ret;
        }
      result.port[index].active = ret == 1;
      if (result.port[index].active)
        {
          ret = hdmi_validate(fdt, index, actual, &result.port[index]);
          if (ret < 0)
            {
              return ret;
            }
          result.port[index].ddc_node = dtb_path_offset(fdt,
                                                        binding->ddc_path);
        }
    }
  *resources = result;
  return 0;
}
