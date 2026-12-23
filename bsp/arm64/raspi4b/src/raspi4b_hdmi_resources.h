/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_HDMI_COUNT 2u
#define RASPI4B_HDMI_WINDOW_COUNT 10u
#define RASPI4B_HDMI_LINE_COUNT 6u
#define RASPI4B_HDMI_L2_IRQ 128u
#define RASPI4B_HDMI_CLOCK_ID 13u
#define RASPI4B_HDMI_BVB_CLOCK_ID 14u
#define RASPI4B_HDMI_FIXED_CLOCK_HZ UINT32_C(27000000)

struct raspi4b_hdmi_window_s
{
  uintptr_t base;
  size_t size;
};

struct raspi4b_hdmi_resource_s
{
  bool present;
  bool active;
  bool wifi_coexistence;
  int node;
  int ddc_node;
  struct raspi4b_hdmi_window_s window[RASPI4B_HDMI_WINDOW_COUNT];
  struct raspi4b_hdmi_window_s ddc_bsc;
  struct raspi4b_hdmi_window_s ddc_auto;
  uint8_t l2_line[RASPI4B_HDMI_LINE_COUNT];
  uint32_t audio_dma; /* Raw one-cell DREQ value from the HDMI DT binding. */
  unsigned int audio_dma_channel;
  unsigned int audio_dma_dreq;
};

struct raspi4b_hdmi_resources_s
{
  struct raspi4b_hdmi_resource_s port[RASPI4B_HDMI_COUNT];
};

/* Validate both Pi 4B HDMI0/HDMI1 DTB bindings, their ten exact translated
 * register windows, L2 interrupt lines, DVP reset/clock provider, firmware
 * clocks 13/14, 27 MHz fixed clock, audio DMA descriptor and DDC windows.
 * Disabled nodes are published as present/inactive without resource checks.
 * No MMIO, clock, reset, DMA, IRQ or power operation is performed. */
int raspi4b_hdmi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_hdmi_resources_s *resources);
