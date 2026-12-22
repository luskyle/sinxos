/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "raspi4b_csi_dsi_resources.h"

#define DSI0_PATH       "/soc/dsi@7e209000"
#define DSI1_PATH       "/soc/dsi@7e700000"
#define CSI0_PATH       "/soc/csi@7e800000"
#define CSI1_PATH       "/soc/csi@7e801000"
#define CPRMAN_PATH     "/soc/cprman@7e101000"
#define FIRMWARE_CLOCK  "/soc/firmware/clocks"
#define PM_PATH         "/soc/watchdog@7e100000"

enum dsi_clock_index_e
{
  DSI_CLOCK_PHY = 0,
  DSI_CLOCK_ESCAPE,
  DSI_CLOCK_PIXEL,
  DSI_CLOCK_COUNT
};

enum csi_clock_index_e
{
  CSI_CLOCK_LP = 0,
  CSI_CLOCK_VPU,
  CSI_CLOCK_COUNT
};

struct dsi_binding_s
{
  const char *path;
  const char *compatible;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint32_t clocks[DSI_CLOCK_COUNT];
  uint8_t power_domain;
};

struct csi_binding_s
{
  const char *path;
  const char *compatible;
  uintptr_t base;
  size_t size;
  uintptr_t control_base;
  size_t control_size;
  unsigned int irq;
  uint32_t lp_clock;
  uint8_t power_domain;
  unsigned int maximum_lanes;
};

static const struct dsi_binding_s g_dsi_bindings[2] =
{
  {
    DSI0_PATH, "brcm,bcm2835-dsi0", 0x7e209000u, 0x78u, 132u,
    { 0x22u, 0x2fu, 0x31u }, 0x11u
  },
  {
    DSI1_PATH, "brcm,bcm2711-dsi1", 0x7e700000u, 0x8cu, 140u,
    { 0x23u, 0x30u, 0x32u }, 0x12u
  }
};

static const struct csi_binding_s g_csi_bindings[2] =
{
  {
    CSI0_PATH, "brcm,bcm2835-unicam", 0x7e800000u, 0x800u,
    0x7e802000u, 0x4u, 134u, 0x2du, 0x0cu, 4u
  },
  {
    CSI1_PATH, "brcm,bcm2835-unicam", 0x7e801000u, 0x800u,
    0x7e802004u, 0x4u, 135u, 0x2eu, 0x0du, 2u
  }
};

static const unsigned char g_dsi_clock_names[] =
  "phy\0escape\0pixel";
static const unsigned char g_csi_clock_names[] = "lp\0vpu";

struct endpoint_lanes_s
{
  bool present;
  unsigned int count;
  uint8_t lanes[RASPI4B_VIDEO_MAX_LANES];
};

static uint32_t video_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int video_node_compatible(const void *fdt, int node,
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

static int video_u32_property(const void *fdt, int node, const char *name,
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

  *value = video_be32(property);
  return 0;
}

static bool video_name_is(const void *fdt, int node, const char *name)
{
  const char *actual;
  size_t length;

  actual = dtb_node_name(fdt, node);
  if (actual == NULL)
    {
      return false;
    }
  length = strlen(name);
  return strncmp(actual, name, length) == 0 &&
         (actual[length] == '\0' ||
          (actual[length] == '@' && actual[length + 1] != '\0'));
}

static int video_validate_board(const void *fdt, int *soc)
{
  int node;
  int parent;

  node = dtb_next_compatible(fdt, -1, "raspberrypi,4-model-b");
  if (node != 0 ||
      dtb_next_compatible(fdt, node, "raspberrypi,4-model-b") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  parent = dtb_path_offset(fdt, "/soc");
  if (parent <= 0 || dtb_parent(fdt, parent) != 0 ||
      !video_name_is(fdt, parent, "soc") ||
      video_node_compatible(fdt, parent, "simple-bus") != 1 ||
      dtb_node_available_recursive(fdt, parent) != 1 ||
      dtb_address_cells(fdt, parent) != 1 ||
      dtb_size_cells(fdt, parent) != 1)
    {
      return -EINVAL;
    }

  *soc = parent;
  return 0;
}

static int video_provider(const void *fdt, const char *path,
                          const char *compatible, uint32_t cells, int *provider)
{
  uint32_t value;
  int first;
  int node;
  int ret;

  first = dtb_next_compatible(fdt, -1, compatible);
  if (first < 0)
    {
      return first == DTB_ERR_NOTFOUND ? -ENODEV : first;
    }
  if (dtb_next_compatible(fdt, first, compatible) != DTB_ERR_NOTFOUND ||
      first != dtb_path_offset(fdt, path))
    {
      return -EINVAL;
    }

  node = first;
  ret = dtb_node_available_recursive(fdt, node);
  if (ret != 1)
    {
      return ret < 0 ? ret : -ENODEV;
    }
  ret = video_u32_property(fdt, node, "#clock-cells", &value);
  if (cells == 1u && ret < 0)
    {
      return ret;
    }
  if (cells == 1u && value != 1u)
    {
      return -EINVAL;
    }

  *provider = node;
  return 0;
}

static int video_power_provider(const void *fdt, int *provider)
{
  uint32_t value;
  int first;
  int ret;

  first = dtb_next_compatible(fdt, -1, "brcm,bcm2711-pm");
  if (first < 0)
    {
      return first == DTB_ERR_NOTFOUND ? -ENODEV : first;
    }
  if (dtb_next_compatible(fdt, first, "brcm,bcm2711-pm") !=
        DTB_ERR_NOTFOUND ||
      first != dtb_path_offset(fdt, PM_PATH))
    {
      return -EINVAL;
    }
  ret = dtb_node_available_recursive(fdt, first);
  if (ret != 1)
    {
      return ret < 0 ? ret : -ENODEV;
    }
  ret = video_u32_property(fdt, first, "#power-domain-cells", &value);
  if (ret < 0)
    {
      return ret;
    }
  if (value != 1u)
    {
      return -EINVAL;
    }

  *provider = first;
  return 0;
}

static int video_clock_provider(const void *fdt, int *cprman,
                                int *firmware)
{
  int ret;

  ret = video_provider(fdt, CPRMAN_PATH, "brcm,bcm2711-cprman",
                       1u, cprman);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_provider(fdt, FIRMWARE_CLOCK,
                       "raspberrypi,firmware-clocks", 1u, firmware);
  if (ret < 0)
    {
      return ret;
    }
  return 0;
}

static int video_validate_power(const void *fdt, int node, int pm,
                                uint8_t domain)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, "power-domains", &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }
  if (length != 8 || dtb_phandle_node(fdt, video_be32(property)) != pm ||
      video_be32(property + 4) != domain)
    {
      return -EINVAL;
    }
  return 0;
}

static int video_validate_interrupt(const void *fdt, int node,
                                    unsigned int expected)
{
  const unsigned char *property;
  unsigned int flags;
  unsigned int irq;
  int length;
  int ret;

  property = dtb_property(fdt, node, "interrupts", &length);
  if (property == NULL || length != 12)
    {
      return -EINVAL;
    }
  ret = dtb_gicv2_interrupt(fdt, node, 0, &irq, &flags);
  if (ret < 0 || irq != expected || flags != 4u ||
      dtb_gicv2_interrupt(fdt, node, 1, &irq, &flags) !=
        DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  return 0;
}

static int video_endpoint_peer(const void *fdt, int endpoint, int *peer)
{
  const unsigned char *property;
  unsigned int phandle;
  int length;
  int remote;

  property = dtb_property(fdt, endpoint, "remote-endpoint", &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }
  if (length != 4)
    {
      return -EINVAL;
    }

  phandle = video_be32(property);
  remote = dtb_phandle_node(fdt, phandle);
  if (remote < 0)
    {
      return remote;
    }
  if (remote == endpoint || dtb_node_available_recursive(fdt, remote) != 1)
    {
      return -EINVAL;
    }

  *peer = remote;
  return 0;
}

static int video_remote_device(const void *fdt, int endpoint, int *device)
{
  int port;
  int top;

  if (!video_name_is(fdt, endpoint, "endpoint"))
    {
      return -EINVAL;
    }
  port = dtb_parent(fdt, endpoint);
  if (port <= 0 || !video_name_is(fdt, port, "port"))
    {
      return -EINVAL;
    }

  top = dtb_parent(fdt, port);
  if (top <= 0)
    {
      return -EINVAL;
    }
  if (video_name_is(fdt, top, "ports"))
    {
      top = dtb_parent(fdt, top);
    }
  if (top <= 0 || video_name_is(fdt, top, "port") ||
      video_name_is(fdt, top, "ports") ||
      video_name_is(fdt, top, "endpoint"))
    {
      return -EINVAL;
    }

  *device = top;
  return 0;
}

static bool video_is_controller(const void *fdt, int node)
{
  return video_node_compatible(fdt, node, "brcm,bcm2835-unicam") == 1 ||
         video_node_compatible(fdt, node, "brcm,bcm2835-dsi0") == 1 ||
         video_node_compatible(fdt, node, "brcm,bcm2711-dsi1") == 1;
}

static int video_local_endpoint(const void *fdt, int device, int *endpoint)
{
  int child;
  int port = -1;
  int ports = -1;
  int local = -1;

  for (child = dtb_first_child(fdt, device); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      if (video_name_is(fdt, child, "port"))
        {
          if (port >= 0 || ports >= 0)
            {
              return -EINVAL;
            }
          port = child;
        }
      else if (video_name_is(fdt, child, "ports"))
        {
          if (ports >= 0 || port >= 0)
            {
              return -EINVAL;
            }
          ports = child;
        }
      else if (video_name_is(fdt, child, "endpoint"))
        {
          return -EINVAL;
        }
    }

  if (port >= 0 && ports >= 0)
    {
      return -EINVAL;
    }
  if (ports >= 0)
    {
      for (child = dtb_first_child(fdt, ports); child >= 0;
           child = dtb_next_child(fdt, child))
        {
          if (!video_name_is(fdt, child, "port") || port >= 0)
            {
              return -EINVAL;
            }
          port = child;
        }
    }
  if (port < 0)
    {
      return -EINVAL;
    }

  for (child = dtb_first_child(fdt, port); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      if (!video_name_is(fdt, child, "endpoint") || local >= 0)
        {
          return -EINVAL;
        }
      local = child;
    }
  if (local < 0 || dtb_node_available_recursive(fdt, port) != 1 ||
      dtb_node_available_recursive(fdt, local) != 1)
    {
      return -EINVAL;
    }

  *endpoint = local;
  return 0;
}

static int video_endpoint_lanes(const void *fdt, int endpoint,
                                struct endpoint_lanes_s *lanes)
{
  const unsigned char *property;
  unsigned int index;
  int length;

  memset(lanes, 0, sizeof(*lanes));
  property = dtb_property(fdt, endpoint, "data-lanes", &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? 0 : length;
    }
  if (length <= 0 || length % 4 != 0 ||
      length / 4 > (int)RASPI4B_VIDEO_MAX_LANES)
    {
      return -EINVAL;
    }

  lanes->present = true;
  lanes->count = (unsigned int)length / 4u;
  for (index = 0; index < lanes->count; index++)
    {
      uint32_t lane = video_be32(property + index * 4u);

      if (lane < 1u || lane > RASPI4B_VIDEO_MAX_LANES ||
          (index != 0 && lane <= lanes->lanes[index - 1]))
        {
          return -EINVAL;
        }
      lanes->lanes[index] = (uint8_t)lane;
    }
  return 0;
}

static int video_endpoint_clock_lanes(const void *fdt, int endpoint,
                                      bool *present)
{
  const unsigned char *property;
  int length;

  *present = false;
  property = dtb_property(fdt, endpoint, "clock-lanes", &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? 0 : length;
    }
  if (length != 4 || video_be32(property) != 0u)
    {
      return -EINVAL;
    }
  *present = true;
  return 0;
}

static int video_endpoint_noncontinuous(const void *fdt, int endpoint,
                                        bool *noncontinuous)
{
  const unsigned char *property;
  int length;

  *noncontinuous = false;
  property = dtb_property(fdt, endpoint, "clock-noncontinuous", &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? 0 : length;
    }
  if (length != 0)
    {
      return -EINVAL;
    }
  *noncontinuous = true;
  return 0;
}

static int video_validate_graph(const void *fdt, int device, bool csi,
                                int *local_endpoint, int *remote_endpoint,
                                uint8_t lanes[RASPI4B_VIDEO_MAX_LANES],
                                unsigned int *lane_count,
                                bool *clock_noncontinuous)
{
  struct endpoint_lanes_s local_lanes;
  struct endpoint_lanes_s remote_lanes;
  bool local_clock_lanes;
  bool local_noncontinuous;
  bool remote_clock_lanes;
  bool remote_noncontinuous;
  int expected;
  int peer;
  int remote_device;
  int local;
  int ret;

  ret = video_local_endpoint(fdt, device, &local);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_endpoint_peer(fdt, local, &peer);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_remote_device(fdt, peer, &remote_device);
  if (ret < 0 || remote_device == device ||
      video_is_controller(fdt, remote_device))
    {
      return -EINVAL;
    }
  expected = local;
  ret = video_endpoint_peer(fdt, peer, &local);
  if (ret < 0 || local != expected)
    {
      return -EINVAL;
    }

  ret = video_endpoint_lanes(fdt, local, &local_lanes);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_endpoint_lanes(fdt, peer, &remote_lanes);
  if (ret < 0)
    {
      return ret;
    }
  if (csi && !local_lanes.present)
    {
      return -EINVAL;
    }
  if (local_lanes.present && remote_lanes.present &&
      (local_lanes.count != remote_lanes.count ||
       memcmp(local_lanes.lanes, remote_lanes.lanes,
              local_lanes.count) != 0))
    {
      return -EINVAL;
    }
  if (local_lanes.present)
    {
      remote_lanes = local_lanes;
    }

  ret = video_endpoint_clock_lanes(fdt, local, &local_clock_lanes);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_endpoint_clock_lanes(fdt, peer, &remote_clock_lanes);
  if (ret < 0)
    {
      return ret;
    }
  (void)local_clock_lanes;
  (void)remote_clock_lanes;

  ret = video_endpoint_noncontinuous(fdt, local, &local_noncontinuous);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_endpoint_noncontinuous(fdt, peer, &remote_noncontinuous);
  if (ret < 0)
    {
      return ret;
    }

  *local_endpoint = local;
  *remote_endpoint = peer;
  memset(lanes, 0, RASPI4B_VIDEO_MAX_LANES);
  if (remote_lanes.present)
    {
      memcpy(lanes, remote_lanes.lanes, remote_lanes.count);
    }
  *lane_count = remote_lanes.count;
  *clock_noncontinuous = local_noncontinuous || remote_noncontinuous;
  return 0;
}

static int video_locate(const void *fdt, const char *path,
                        const char *compatible, const char *sibling_path,
                        int *node, bool *active)
{
  int actual;
  int match = -1;
  int ret;
  bool found = false;

  actual = dtb_path_offset(fdt, path);
  while ((match = dtb_next_compatible(fdt, match, compatible)) >= 0)
    {
      if (match == actual)
        {
          found = true;
          continue;
        }
      if (sibling_path == NULL ||
          match != dtb_path_offset(fdt, sibling_path))
        {
          return -EINVAL;
        }
    }
  if (match != DTB_ERR_NOTFOUND)
    {
      return match;
    }
  if (actual != DTB_ERR_NOTFOUND && !found)
    {
      return -EINVAL;
    }
  if (!found)
    {
      *node = DTB_ERR_NOTFOUND;
      *active = false;
      return 0;
    }
  ret = dtb_node_available_recursive(fdt, actual);
  if (ret < 0)
    {
      return ret;
    }
  *node = actual;
  *active = ret == 1;
  return 0;
}

static int video_validate_dsi(const void *fdt, unsigned int index,
                              int node,
                              struct raspi4b_dsi_resources_s *result)
{
  const struct dsi_binding_s *binding = &g_dsi_bindings[index];
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  int cprman;
  int pm;
  int length;
  int ret;
  unsigned int clock;

  ret = video_provider(fdt, CPRMAN_PATH, "brcm,bcm2711-cprman",
                       1u, &cprman);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_power_provider(fdt, &pm);
  if (ret < 0)
    {
      return ret;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != binding->base || size != binding->size ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = video_validate_interrupt(fdt, node, binding->irq);
  if (ret < 0)
    {
      return ret;
    }

  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != (int)(DSI_CLOCK_COUNT * 8u))
    {
      return -EINVAL;
    }
  for (clock = 0; clock < DSI_CLOCK_COUNT; clock++)
    {
      if (dtb_phandle_node(fdt, video_be32(property + clock * 8u)) !=
            cprman ||
          video_be32(property + clock * 8u + 4u) != binding->clocks[clock])
        {
          return -EINVAL;
        }
    }
  property = dtb_property(fdt, node, "clock-names", &length);
  if (property == NULL || length != (int)sizeof(g_dsi_clock_names) ||
      memcmp(property, g_dsi_clock_names, sizeof(g_dsi_clock_names)) != 0)
    {
      return -EINVAL;
    }
  ret = video_validate_power(fdt, node, pm, binding->power_domain);
  if (ret < 0)
    {
      return ret;
    }

  memset(result, 0, sizeof(*result));
  result->present = true;
  result->active = true;
  result->node = node;
  result->base = binding->base;
  result->size = binding->size;
  result->irq = binding->irq;
  result->phy_clock = binding->clocks[DSI_CLOCK_PHY];
  result->escape_clock = binding->clocks[DSI_CLOCK_ESCAPE];
  result->pixel_clock = binding->clocks[DSI_CLOCK_PIXEL];
  result->power_domain = binding->power_domain;
  ret = video_validate_graph(fdt, node, false, &result->endpoint,
                             &result->remote_endpoint, result->data_lanes,
                             &result->lane_count,
                             &result->clock_noncontinuous);
  if (ret < 0)
    {
      return ret;
    }
  return 0;
}

static int video_validate_csi(const void *fdt, unsigned int index, int node,
                              struct raspi4b_csi_resources_s *result)
{
  const struct csi_binding_s *binding = &g_csi_bindings[index];
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  unsigned int maximum_lanes = binding->maximum_lanes;
  int cprman;
  int firmware;
  int pm;
  int length;
  int ret;

  ret = video_clock_provider(fdt, &cprman, &firmware);
  if (ret < 0)
    {
      return ret;
    }
  ret = video_power_provider(fdt, &pm);
  if (ret < 0)
    {
      return ret;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != binding->base || size != binding->size)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = dtb_translate_reg(fdt, node, 1, &address, &size);
  if (ret < 0 || address != binding->control_base ||
      size != binding->control_size ||
      dtb_reg(fdt, node, 2, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = video_validate_interrupt(fdt, node, binding->irq);
  if (ret < 0)
    {
      return ret;
    }

  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != (int)(CSI_CLOCK_COUNT * 8u))
    {
      return -EINVAL;
    }
  if (dtb_phandle_node(fdt, video_be32(property)) != cprman ||
      video_be32(property + 4u) != binding->lp_clock ||
      dtb_phandle_node(fdt, video_be32(property + 8u)) != firmware ||
      video_be32(property + 12u) != 4u)
    {
      return -EINVAL;
    }
  property = dtb_property(fdt, node, "clock-names", &length);
  if (property == NULL || length != (int)sizeof(g_csi_clock_names) ||
      memcmp(property, g_csi_clock_names, sizeof(g_csi_clock_names)) != 0)
    {
      return -EINVAL;
    }
  ret = video_validate_power(fdt, node, pm, binding->power_domain);
  if (ret < 0)
    {
      return ret;
    }

  property = dtb_property(fdt, node, "brcm,num-data-lanes", &length);
  if (property == NULL)
    {
      if (length != DTB_ERR_NOTFOUND)
        {
          return length;
        }
    }
  else
    {
      uint32_t declared;

      if (length != 4)
        {
          return -EINVAL;
        }
      declared = video_be32(property);
      if (declared < 1u || declared > binding->maximum_lanes)
        {
          return -EINVAL;
        }
      maximum_lanes = (unsigned int)declared;
    }

  memset(result, 0, sizeof(*result));
  result->present = true;
  result->active = true;
  result->node = node;
  result->base = binding->base;
  result->size = binding->size;
  result->control_base = binding->control_base;
  result->control_size = binding->control_size;
  result->irq = binding->irq;
  result->lp_clock = binding->lp_clock;
  result->vpu_clock = 4u;
  result->power_domain = binding->power_domain;
  ret = video_validate_graph(fdt, node, true, &result->endpoint,
                             &result->remote_endpoint, result->data_lanes,
                             &result->lane_count,
                             &result->clock_noncontinuous);
  if (ret < 0)
    {
      return ret;
    }
  if (result->lane_count > maximum_lanes)
    {
      return -EINVAL;
    }
  return 0;
}

int raspi4b_csi_dsi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_csi_dsi_resources_s *resources)
{
  struct raspi4b_csi_dsi_resources_s result;
  unsigned int index;
  int soc;
  int node;
  bool active;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  ret = video_validate_board(fdt, &soc);
  if (ret < 0)
    {
      return ret;
    }
  (void)soc;
  memset(&result, 0, sizeof(result));

  for (index = 0; index < 2u; index++)
    {
      ret = video_locate(fdt, g_csi_bindings[index].path,
                         g_csi_bindings[index].compatible,
                         g_csi_bindings[1u - index].path, &node, &active);
      if (ret < 0)
        {
          return ret;
        }
      if (node != DTB_ERR_NOTFOUND)
        {
          result.csi[index].present = true;
          result.csi[index].active = active;
          result.csi[index].node = node;
          if (active)
            {
              ret = video_validate_csi(fdt, index, node,
                                       &result.csi[index]);
              if (ret < 0)
                {
                  return ret;
                }
              result.active_count++;
            }
        }
    }

  for (index = 0; index < 2u; index++)
    {
      ret = video_locate(fdt, g_dsi_bindings[index].path,
                         g_dsi_bindings[index].compatible, NULL,
                         &node, &active);
      if (ret < 0)
        {
          return ret;
        }
      if (node != DTB_ERR_NOTFOUND)
        {
          result.dsi[index].present = true;
          result.dsi[index].active = active;
          result.dsi[index].node = node;
          if (active)
            {
              ret = video_validate_dsi(fdt, index, node,
                                       &result.dsi[index]);
              if (ret < 0)
                {
                  return ret;
                }
              result.active_count++;
            }
        }
    }

  *resources = result;
  return 0;
}
