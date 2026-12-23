/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi.h"
#include "drivers/video/raspberrypi_edid.h"

enum event_e { EV_CLOCK_INIT, EV_CLOCK_ACQUIRE, EV_CLOCK_SET, EV_CLOCK_RATE,
               EV_READ_REV, EV_READ_HPD, EV_CLOCK_RESTORE, EV_CLOCK_RECOVER };

static struct raspi4b_hdmi_resources_s g_resources;
static struct firmware_clock_s g_clock;
static uint32_t g_rev;
static uint32_t g_hotplug;
static uint32_t g_rate;
static uint32_t g_clock_maximum;
static uint32_t g_hd_control;
static uint32_t g_clock_stop;
static uint32_t g_timing_regs[8];
static uint32_t g_vid_ctl[2];
static bool g_scheduler_active;
static bool g_scheduler_fail_active;
static uint32_t g_phy_regs[15];
static uint32_t g_rm_regs[3];
static unsigned int g_phy_writes;
static bool g_fail_timing_read;
static bool g_enabled;
static bool g_interrupt;
static uint64_t g_now_us;
static bool g_fail_init;
static bool g_fail_acquire;
static bool g_fail_set;
static bool g_fail_rate;
static bool g_fail_restore;
static bool g_fail_recover;
static bool g_fail_read;
static unsigned int g_event_count;
static enum event_e g_events[64];
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_fail_put_at;
static uint32_t g_dma_regs[0x100u / 4u];
#define TEST_DMA_BASE UINT32_C(0xfeef0000)
static uint32_t g_ddc_regs[0x300 / 4u];
static uint32_t g_ddc_auto;
static uint32_t g_audio_regs[0x110 / 4u];
static uint32_t g_packet_regs[0x400 / 4u];
static uint32_t g_cec_regs[0x60 / 4u];
static uint32_t g_cec_mask = UINT32_C(0xc1);
static uint32_t g_cec_status = UINT32_C(1) << 6;
static uint32_t g_cec_reads;
static uint32_t g_cec_writes;
static bool g_cec_tx_complete;
static bool g_cec_tx_ack;
static bool g_packet_started;
static uint8_t g_ddc_edid[8][128];
static unsigned int g_ddc_block_limit;
static bool g_ddc_active;
static bool g_ddc_read_active;
static bool g_ddc_complete;
static bool g_ddc_complete_on_read;
static bool g_ddc_nack;
static bool g_ddc_fault_restore;
static uint32_t g_ddc_pointer;
static uint8_t g_ddc_segment;
static uint8_t g_ddc_address;
static uint32_t g_ddc_datain;
static bool g_ddc_fail_data;

static bool is_audio_reg(uint32_t off)
{
  return off == 0x10u || off == 0x14u || off == 0x18u ||
         off == 0x20u || off == 0x30u || off == 0x34u ||
         off == 0x38u || off == 0x40u || off == 0x9cu ||
         off == 0xa0u || off == 0xb8u || off == 0xbcu ||
         off == 0xc4u || off == 0xc8u || off == 0xccu || off == 0xd0u;
}

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

void up_udelay(unsigned int microseconds)
{
  g_now_us += microseconds;
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  (void)start;
  (void)end;
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  (void)start;
  (void)end;
}

const char *fdt_get(void)
{
  return (const char *)1;
}

uint32_t fdt_get_size(void)
{
  return 0u;
}

int bcm2835_mailbox_property(uintptr_t mailbox_base,
                             uint32_t mailbox_bus_address, uint32_t tag,
                             uint32_t *value, unsigned int value_words,
                             unsigned int *response_words)
{
  (void)mailbox_base;
  (void)mailbox_bus_address;
  (void)tag;
  (void)value;
  (void)value_words;
  if (response_words != NULL)
    {
      *response_words = 0u;
    }
  return -ENODEV;
}

uint32_t getreg32(unsigned long address)
{
  uintptr_t hdmi = g_resources.port[0].window[0].base;
  uintptr_t hd = g_resources.port[0].window[BCM2711_HDMI_WINDOW_HD].base;
  uintptr_t dvp = g_resources.port[0].window[BCM2711_HDMI_WINDOW_DVP].base;

  if (address >= TEST_DMA_BASE && address < TEST_DMA_BASE + 0x100u)
    {
      uint32_t off = (uint32_t)(address - TEST_DMA_BASE);
      if (off == 0x00u && g_dma_regs[0] == 1u)
        {
          g_dma_regs[0] = 0x0eu;
          g_dma_regs[1] = 0u;
        }
      return g_dma_regs[off / 4u];
    }
  if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base &&
      address <= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base + 0x44u)
    {
      uint32_t off = (uint32_t)(address -
        g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base);
      uint32_t value = g_cec_regs[off / 4u];

      g_cec_reads++;
      if (off == 0x10u && (value & (UINT32_C(1) << 20)) != 0u &&
          g_cec_tx_complete)
        {
          value &= ~(UINT32_C(1) << 20);
          value |= UINT32_C(1) << 31;
          value |= g_cec_tx_ack ? UINT32_C(1) << 30 : 0u;
        }
      return value;
    }
  if (address == hdmi + 0x340u)
    {
      return g_cec_status;
    }
  if (address == hdmi + 0x34cu)
    {
      g_cec_reads++;
      return g_cec_mask;
    }
  assert(address == hdmi || address == hdmi + 0x1a8u || address == hd ||
         address == dvp + 0xbcu ||
         address == hd + 0xe0u || address == hd + 0xe4u ||
         address == hd + 0xe8u || address == hd + 0xecu ||
         address == hd + 0xf0u || address == hd + 0xf4u ||
         address == hd + 0xf8u || address == hd + 0x100u ||
         address == hd + 0x44u || address == hd + 0x48u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x8u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0xcu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x10u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x14u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x1cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x20u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x28u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x34u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x44u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x50u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x54u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x5cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu ||
         (address >= g_resources.port[0].ddc_bsc.base &&
          address < g_resources.port[0].ddc_bsc.base + 0x54u) ||
         address == g_resources.port[0].ddc_auto.base + 0x26cu ||
         (address >= hd && address <= hd + 0x100u) ||
         (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base &&
          address <= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base + 0x44u) ||
         address == hdmi + 0x340u || address == hdmi + 0x348u ||
         address == hdmi + 0x34cu || address == hdmi + 0x350u ||
         address == hdmi + 0x354u ||
         (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base &&
          address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base + 0x400u));

  g_reads++;
  if (g_fail_read)
    {
      return UINT32_MAX;
    }
  if (address == g_resources.port[0].ddc_bsc.base + 0x2cu)
    {
      if (g_ddc_fail_data)
        {
          return 0u;
        }
      if (g_ddc_complete)
        {
          if (g_ddc_complete_on_read)
            {
              g_ddc_complete_on_read = false;
              return g_ddc_nack ? 6u : 2u;
            }
          g_ddc_complete_on_read = true;
        }
      return g_ddc_regs[0x2cu / 4u];
    }
  if (address >= g_resources.port[0].ddc_bsc.base &&
      address < g_resources.port[0].ddc_bsc.base + 0x54u)
    {
      uint32_t off = address - g_resources.port[0].ddc_bsc.base;
      if (g_ddc_fault_restore && off == 0x50u && !g_ddc_active)
        {
          return g_ddc_regs[off / 4u] ^ UINT32_C(0x40);
        }
      return g_ddc_regs[off / 4u];
    }
  if (address == g_resources.port[0].ddc_auto.base + 0x26cu)
    {
      return g_ddc_auto;
    }
  if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base &&
      address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base + 0x400u)
    {
      uint32_t off = address - g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base;
      uint32_t value = g_packet_regs[off / 4u];
      if (off == BCM2711_HDMI_AUDIO_RAM_PACKET_STATUS && g_packet_started)
        {
          value |= (UINT32_C(1) << BCM2711_HDMI_AUDIO_INFOFRAME_PACKET);
        }
      return value;
    }
  if (address >= hd && is_audio_reg((uint32_t)(address - hd)))
    {
      uint32_t off = address - hd;
      uint32_t value = g_audio_regs[off / 4u];
      if (off == BCM2711_HDMI_AUDIO_RAM_PACKET_STATUS && g_packet_started)
        {
          value |= (UINT32_C(1) << BCM2711_HDMI_AUDIO_INFOFRAME_PACKET);
        }
      return value;
    }
  if (address == hdmi)
    {
      event(EV_READ_REV);
      return g_rev;
    }
  if (address == hd)
    {
      return g_hd_control;
    }
  if (address == dvp + 0xbcu)
    {
      return g_clock_stop;
    }
  if (address >= hd + 0xe0u && address <= hd + 0xf8u)
    {
      if (g_fail_timing_read)
        {
          return UINT32_MAX;
        }
      return g_timing_regs[(address - (hd + 0xe0u)) / 4u];
    }
  if (address == hd + 0x100u)
    {
      return g_timing_regs[7];
    }
  if (address == hd + 0x44u || address == hd + 0x48u)
    {
      return g_vid_ctl[address == hd + 0x48u];
    }
  if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base &&
      address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x60u)
    {
      uint32_t off = address -
        g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base;
      switch (off)
        {
          case 0x00u: return g_phy_regs[0];
          case 0x04u: return g_phy_regs[1];
          case 0x08u: return g_phy_regs[2];
          case 0x0cu: return g_phy_regs[3];
          case 0x10u: return g_phy_regs[4];
          case 0x14u: return g_phy_regs[5];
          case 0x1cu: return g_phy_regs[6];
          case 0x20u: return g_phy_regs[7];
          case 0x28u: return g_phy_regs[8];
          case 0x34u: return g_phy_regs[9];
          case 0x44u: return g_phy_regs[10];
          case 0x4cu: return g_phy_regs[11];
          case 0x50u: return g_phy_regs[12];
          case 0x54u: return g_phy_regs[13];
          case 0x5cu: return g_phy_regs[14];
          default: break;
        }
    }
  if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base)
    {
      return g_rm_regs[0];
    }
  if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u)
    {
      return g_rm_regs[1];
    }
  if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu)
    {
      return g_rm_regs[2];
    }
  event(EV_READ_HPD);
  return g_hotplug;
}

void putreg32(uint32_t value, unsigned long address)
{
  uintptr_t hd = g_resources.port[0].window[BCM2711_HDMI_WINDOW_HD].base;
  uintptr_t dvp = g_resources.port[0].window[BCM2711_HDMI_WINDOW_DVP].base;

  if (address >= TEST_DMA_BASE && address < TEST_DMA_BASE + 0x100u)
    {
      uint32_t off = (uint32_t)(address - TEST_DMA_BASE);
      g_dma_regs[off / 4u] = value;
      return;
    }
  if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base &&
      address <= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base + 0x44u)
    {
      g_cec_writes++;
      g_cec_regs[(address -
        g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base) / 4u] =
        value;
      return;
    }
  if (address ==
      g_resources.port[0].window[BCM2711_HDMI_WINDOW_HDMI].base + 0x348u)
    {
      g_cec_status &= ~value;
      return;
    }
  if (address ==
      g_resources.port[0].window[BCM2711_HDMI_WINDOW_HDMI].base + 0x350u ||
      address ==
      g_resources.port[0].window[BCM2711_HDMI_WINDOW_HDMI].base + 0x354u)
    {
      g_cec_writes++;
      if ((address -
           g_resources.port[0].window[BCM2711_HDMI_WINDOW_HDMI].base) ==
          0x350u)
        {
          g_cec_mask |= value;
        }
      else
        {
          g_cec_mask &= ~value;
        }
      return;
    }
  assert(address == hd || address == dvp + 0xbcu ||
         address == hd + 0xe0u || address == hd + 0xe4u ||
         address == hd + 0xe8u || address == hd + 0xecu ||
         address == hd + 0xf0u || address == hd + 0xf4u ||
         address == hd + 0xf8u || address == hd + 0x100u ||
         address == hd + 0x44u || address == hd + 0x48u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x8u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0xcu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x10u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x14u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x1cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x20u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x28u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x34u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x44u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x50u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x54u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x5cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu ||
         (address >= g_resources.port[0].ddc_bsc.base &&
          address < g_resources.port[0].ddc_bsc.base + 0x54u) ||
         address == g_resources.port[0].ddc_auto.base + 0x26cu ||
         (address >= hd && address <= hd + 0x100u) ||
         (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base &&
          address <= g_resources.port[0].window[BCM2711_HDMI_WINDOW_CEC].base + 0x44u) ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_HDMI].base + 0x350u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_HDMI].base + 0x354u ||
         (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base &&
          address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base + 0x400u));
  g_writes++;
  if (g_fail_put_at != 0u && g_writes == g_fail_put_at)
    {
      return;
    }
  if (address >= g_resources.port[0].ddc_bsc.base &&
      address < g_resources.port[0].ddc_bsc.base + 0x54u)
    {
      uint32_t off = address - g_resources.port[0].ddc_bsc.base;
      g_ddc_regs[off / 4u] = value;
      if (off == 0x00u)
        {
          g_ddc_address = (uint8_t)value;
        }
      else if (off == 0x04u)
        {
          g_ddc_datain = value;
        }
      else if (off == 0x2cu && (value & 1u) != 0u)
        {
          g_ddc_active = true;
          g_ddc_read_active = (g_ddc_regs[0x28u / 4u] & 1u) != 0u;
          if (g_ddc_read_active)
            {
              g_ddc_nack = (g_ddc_pointer / 128u) >= g_ddc_block_limit &&
                           g_ddc_pointer >= 128u;
              for (unsigned int word = 0; word < 8u; word++)
                {
                  uint32_t packed = 0u;
                  for (unsigned int byte = 0; byte < 4u; byte++)
                    {
                      unsigned int pos = g_ddc_pointer + word * 4u + byte;
                      unsigned int block = pos / 128u;
                      if (block < g_ddc_block_limit)
                        {
                          packed |= (uint32_t)g_ddc_edid[block][pos % 128u] <<
                                    (byte * 8u);
                        }
                    }
                  g_ddc_regs[0x30u / 4u + word] = packed;
                }
              g_ddc_pointer += 32u;
            }
          else if (g_ddc_address == (0x30u << 1))
            {
              g_ddc_segment = (uint8_t)g_ddc_datain;
            }
          else if (g_ddc_address == (0x50u << 1) &&
                   g_ddc_regs[0x24u / 4u] == 1u)
            {
              g_ddc_pointer = ((uint32_t)g_ddc_segment << 8) |
                              (g_ddc_datain & 0xffu);
            }
          if (value == 0u)
            {
              g_ddc_complete = false;
              g_ddc_complete_on_read = false;
            }
          else
            {
              g_ddc_complete = true;
              g_ddc_complete_on_read = false;
            }
        }
      else if (off == 0x2cu)
        {
          g_ddc_active = false;
          g_ddc_complete = false;
          g_ddc_complete_on_read = false;
        }
    }
  else if (address == g_resources.port[0].ddc_auto.base + 0x26cu)
    {
      g_ddc_auto = value;
    }
  else if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base &&
           address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base + 0x400u)
    {
      uint32_t off = address - g_resources.port[0].window[BCM2711_HDMI_WINDOW_PACKET].base;
      g_packet_regs[off / 4u] = value;
      if (off == BCM2711_HDMI_AUDIO_RAM_PACKET_CONFIG)
        {
          g_packet_started = (value &
                              (UINT32_C(1) << BCM2711_HDMI_AUDIO_INFOFRAME_PACKET)) != 0u;
        }
    }
  else if (address >= hd && is_audio_reg((uint32_t)(address - hd)))
    {
      uint32_t off = address - hd;
      g_audio_regs[off / 4u] = value;
      if (off == BCM2711_HDMI_AUDIO_RAM_PACKET_CONFIG)
        {
          g_packet_started = (value &
                              (UINT32_C(1) << BCM2711_HDMI_AUDIO_INFOFRAME_PACKET)) != 0u;
        }
    }
  else if (address == hd)
    {
      g_hd_control = value;
    }
  else if (address == hd + 0xe0u)
    {
      g_scheduler_active = !g_scheduler_fail_active &&
                           (value & BCM2711_HDMI_SCHEDULER_MODE_HDMI) != 0u;
      g_timing_regs[0] = value |
        (g_scheduler_active ? BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE : 0u);
      g_timing_regs[0] &= ~(g_scheduler_active ?
                           0u : BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE);
    }
  else if (address >= hd + 0xe0u && address <= hd + 0xf8u)
    {
      g_timing_regs[(address - (hd + 0xe0u)) / 4u] = value;
    }
  else if (address == hd + 0x100u)
    {
      g_timing_regs[7] = value;
    }
  else if (address == hd + 0x44u || address == hd + 0x48u)
    {
      g_vid_ctl[address == hd + 0x48u] = value;
    }
  else if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base &&
           address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x60u)
    {
      uint32_t off = address -
        g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base;
      g_phy_writes++;
      switch (off)
        {
          case 0x00u: g_phy_regs[0] = value; break;
          case 0x04u: g_phy_regs[1] = value; break;
          case 0x08u: g_phy_regs[2] = value; break;
          case 0x0cu: g_phy_regs[3] = value; break;
          case 0x10u: g_phy_regs[4] = value; break;
          case 0x14u: g_phy_regs[5] = value; break;
          case 0x1cu: g_phy_regs[6] = value; break;
          case 0x20u: g_phy_regs[7] = value; break;
          case 0x28u: g_phy_regs[8] = value; break;
          case 0x34u: g_phy_regs[9] = value; break;
          case 0x44u: g_phy_regs[10] = value; break;
          case 0x4cu: g_phy_regs[11] = value; break;
          case 0x50u: g_phy_regs[12] = value; break;
          case 0x54u: g_phy_regs[13] = value; break;
          case 0x5cu: g_phy_regs[14] = value; break;
          default: break;
        }
    }
  else if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base)
    {
      g_rm_regs[0] = value;
    }
  else if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u)
    {
      g_rm_regs[1] = value;
    }
  else if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu)
    {
      g_rm_regs[2] = value;
    }
  else
    {
      g_clock_stop = value;
    }
}

int raspi4b_hdmi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_hdmi_resources_s *resources)
{
  (void)fdt;
  (void)fdt_size;
  assert(resources != NULL);
  *resources = g_resources;
  return 0;
}

int raspi4b_clock_firmware_provider(struct firmware_clock_s *provider)
{
  assert(provider != NULL);
  *provider = g_clock;
  return 0;
}

int firmware_clock_state_session_initialize(
  struct firmware_clock_state_session_s *session,
  const struct firmware_clock_s *clock, unsigned int clock_id)
{
  assert(session != NULL && clock != NULL && clock_id == 13u &&
         session->identity == NULL);
  event(EV_CLOCK_INIT);
  if (g_fail_init)
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->clock = *clock;
  session->clock_id = clock_id;
  session->ready = true;
  return 0;
}

int firmware_clock_state_session_acquire(
  struct firmware_clock_state_session_s *session)
{
  assert(session != NULL && session->identity == session);
  event(EV_CLOCK_ACQUIRE);
  if (g_fail_acquire)
    {
      return -EIO;
    }
  session->original_enabled = g_enabled;
  session->current_enabled = g_enabled;
  session->acquired = true;
  return 0;
}

int firmware_clock_state_session_set(
  struct firmware_clock_state_session_s *session, bool enabled)
{
  assert(session != NULL && session->acquired);
  event(EV_CLOCK_SET);
  if (g_fail_set)
    {
      session->fault = true;
      return -EIO;
    }
  session->current_enabled = enabled;
  g_enabled = enabled;
  return 0;
}

int firmware_clock_get_rate(struct firmware_clock_s *clock,
                            unsigned int clock_id, uint32_t *rate)
{
  assert(clock != NULL && clock_id == 13u && rate != NULL);
  event(EV_CLOCK_RATE);
  if (g_fail_rate)
    {
      return -EIO;
    }
  *rate = g_rate;
  return 0;
}

int firmware_clock_get_limits(struct firmware_clock_s *clock,
                              unsigned int clock_id,
                              struct firmware_clock_limits_s *limits)
{
  assert(clock != NULL && limits != NULL);
  assert(clock_id == RASPI4B_HDMI_CLOCK_ID ||
         clock_id == RASPI4B_HDMI_BVB_CLOCK_ID);
  limits->minimum_hz = UINT32_C(1000000);
  limits->configured_hz = g_rate;
  limits->maximum_hz = g_clock_maximum;
  return 0;
}

int firmware_clock_state_session_restore(
  struct firmware_clock_state_session_s *session)
{
  assert(session != NULL && session->acquired && !session->fault);
  event(EV_CLOCK_RESTORE);
  if (g_fail_restore)
    {
      g_fail_restore = false;
      session->fault = true;
      return -EIO;
    }
  g_enabled = session->original_enabled;
  session->current_enabled = session->original_enabled;
  session->acquired = false;
  return 0;
}

int firmware_clock_state_session_recover_close(
  struct firmware_clock_state_session_s *session)
{
  assert(session != NULL && session->acquired && session->fault);
  event(EV_CLOCK_RECOVER);
  if (g_fail_recover)
    {
      g_fail_recover = false;
      return -EIO;
    }
  g_enabled = session->original_enabled;
  session->current_enabled = session->original_enabled;
  session->acquired = false;
  session->fault = false;
  return 0;
}

static void reset_model(void)
{
  static const uint32_t sizes[BCM2711_HDMI_WINDOW_COUNT] =
  {
    0x300u, 0x200u, 0x80u, 0x80u, 0x200u, 0x400u, 0x80u, 0x100u,
    0x100u, 0x30u
  };
  unsigned int index;

  memset(&g_resources, 0, sizeof(g_resources));
  g_resources.port[0].present = true;
  g_resources.port[0].active = true;
  for (index = 0; index < BCM2711_HDMI_WINDOW_COUNT; index++)
    {
      g_resources.port[0].window[index].base =
        UINT32_C(0xfef00700) + index * 0x1000u;
      g_resources.port[0].window[index].size = sizes[index];
    }
  g_resources.port[0].window[0].base = UINT32_C(0xfef00700);
  g_resources.port[0].window[0].size = 0x300u;
  g_resources.port[0].ddc_bsc.base = UINT32_C(0xfef20500);
  g_resources.port[0].ddc_bsc.size = 0x54u;
  g_resources.port[0].ddc_auto.base = UINT32_C(0xfef21500);
  g_resources.port[0].ddc_auto.size = 0x270u;
  g_clock.mailbox_base = UINT32_C(0xfe00b880);
  g_clock.mailbox_bus_address = UINT32_C(0xfe00b880);
  g_rev = UINT32_C(0x27110001);
  g_hotplug = 1u;
  g_rate = UINT32_C(27000000);
  g_clock_maximum = UINT32_C(700000000);
  g_hd_control = UINT32_C(0xdeadbeef);
  g_clock_stop = 4u;
  memset(g_timing_regs, 0, sizeof(g_timing_regs));
  memset(g_vid_ctl, 0, sizeof(g_vid_ctl));
  g_scheduler_active = false;
  g_scheduler_fail_active = false;
  memset(g_phy_regs, 0, sizeof(g_phy_regs));
  memset(g_rm_regs, 0, sizeof(g_rm_regs));
  g_phy_writes = 0u;
  g_enabled = false;
  g_interrupt = false;
  g_fail_init = false;
  g_fail_acquire = false;
  g_fail_set = false;
  g_fail_rate = false;
  g_fail_restore = false;
  g_fail_recover = false;
  g_fail_read = false;
  g_fail_timing_read = false;
  g_event_count = 0u;
  g_reads = 0u;
  g_writes = 0u;
  g_fail_put_at = 0u;
  memset(g_ddc_regs, 0, sizeof(g_ddc_regs));
  g_ddc_auto = 2u;
  memset(g_audio_regs, 0, sizeof(g_audio_regs));
  memset(g_packet_regs, 0, sizeof(g_packet_regs));
  memset(g_cec_regs, 0, sizeof(g_cec_regs));
  g_cec_regs[0x10u / 4u] = UINT32_C(0x85a50000);
  g_cec_regs[0x20u / 4u] = UINT32_C(0x12000000);
  g_cec_mask = UINT32_C(0xc1);
  g_cec_status = UINT32_C(1) << 6;
  g_cec_reads = 0u;
  g_cec_writes = 0u;
  g_cec_tx_complete = true;
  g_cec_tx_ack = true;
  g_packet_started = false;
  memset(g_ddc_edid, 0, sizeof(g_ddc_edid));
  g_ddc_edid[0][0] = 0x00u;
  for (unsigned int i = 1u; i < 7u; i++)
    {
      g_ddc_edid[0][i] = 0xffu;
    }
  g_ddc_edid[0][7] = 0x00u;
  g_ddc_edid[0][8] = 0x4cu;
  g_ddc_edid[0][9] = 0x2du;
  g_ddc_edid[0][10] = 0x34u;
  g_ddc_edid[0][11] = 0x12u;
  g_ddc_edid[0][12] = 0x44u;
  g_ddc_edid[0][13] = 0x33u;
  g_ddc_edid[0][14] = 0x22u;
  g_ddc_edid[0][15] = 0x11u;
  g_ddc_edid[0][18] = 1u;
  g_ddc_edid[0][19] = 4u;
  g_ddc_edid[0][20] = 0xa5u;
  g_ddc_edid[0][21] = 52u;
  g_ddc_edid[0][22] = 30u;
  for (unsigned int block = 1u; block < 8u; block++)
    {
      g_ddc_edid[block][0] = 0x02u;
      g_ddc_edid[block][1] = (uint8_t)block;
    }
  for (unsigned int block = 0; block < 8u; block++)
    {
      uint8_t sum = 0u;
      for (unsigned int i = 0; i < 127u; i++)
        {
          sum = (uint8_t)(sum + g_ddc_edid[block][i]);
        }
      g_ddc_edid[block][127] = (uint8_t)(0u - sum);
    }
  g_ddc_block_limit = 1u;
  g_ddc_active = false;
  g_ddc_read_active = false;
  g_ddc_pointer = 0u;
  g_ddc_segment = 0u;
  g_ddc_address = 0u;
  g_ddc_datain = 0u;
  g_ddc_fail_data = false;
  g_ddc_complete = false;
  g_ddc_complete_on_read = false;
  g_ddc_nack = false;
  g_ddc_fault_restore = false;
  memset(g_dma_regs, 0, sizeof(g_dma_regs));
}

static void bind_ok(struct raspi4b_hdmi_s *session)
{
  memset(session, 0, sizeof(*session));
  assert(raspi4b_hdmi_bind(session, &g_resources, 0u, &g_clock) == 0);
  assert(session->identity == session && session->ready &&
         !session->clock_initialized && !session->clock_acquired &&
         !session->fault && g_event_count == 0u && g_reads == 0u);
}

static void test_bind_and_native_offsets(void)
{
  struct bcm2711_hdmi_ops_s ops;
  struct raspi4b_hdmi_resources_s bad;
  struct raspi4b_hdmi_s session;
  uint32_t value;

  reset_model();
  memset(&session, 0, sizeof(session));
  assert(raspi4b_hdmi_bind(NULL, &g_resources, 0u, &g_clock) == -EINVAL);
  assert(raspi4b_hdmi_bind(&session, NULL, 0u, &g_clock) == -EINVAL);
  assert(raspi4b_hdmi_bind(&session, &g_resources, 0u, NULL) == -EINVAL);
  assert(raspi4b_hdmi_bind(&session, &g_resources, 2u, &g_clock) == -EINVAL);
  bad = g_resources;
  bad.port[0].active = false;
  assert(raspi4b_hdmi_bind(&session, &bad, 0u, &g_clock) == -ENODEV);
  bad = g_resources;
  bad.port[0].window[3].base = 0u;
  assert(raspi4b_hdmi_bind(&session, &bad, 0u, &g_clock) == -ENODEV);
  bind_ok(&session);
  assert(raspi4b_hdmi_bind(&session, &g_resources, 0u, &g_clock) ==
         -EBUSY);
  ops = session.controller.ops;
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                    session.base[0], 0u, &value) == 0);
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_DVP,
                    session.base[0], 0u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                    session.base[0], 0x10u, &value) == -EINVAL);
  assert(ops.write32(ops.context, BCM2711_HDMI_WINDOW_HD,
                     session.base[BCM2711_HDMI_WINDOW_HD], 0u, 0u) == 0);
  assert(ops.write32(ops.context, BCM2711_HDMI_WINDOW_DVP,
                     session.base[BCM2711_HDMI_WINDOW_DVP],
                     0xbcu, 2u) == 0);
  assert(ops.write32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                     session.base[0], 0u, 0u) == -EINVAL);
  g_fail_read = true;
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                    session.base[0], 0u, &value) == -EIO);
  g_fail_read = false;
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  memset(&session, 0, sizeof(session));
  g_resources.port[0].active = false;
  assert(raspi4b_hdmi_initialize(&session, 0u) == -ENODEV);
  assert(g_event_count == 0u && g_reads == 0u);
  g_resources.port[0].active = true;
  assert(raspi4b_hdmi_initialize(&session, 0u) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_observe_and_clock_restore(void)
{
  struct bcm2711_hdmi_status_s status;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_observe(&session, &status) == 0);
  assert(status.observed && status.core_revision == g_rev &&
         status.connected && g_event_count == 7u);
  assert(g_events[0] == EV_CLOCK_INIT && g_events[1] == EV_CLOCK_ACQUIRE &&
         g_events[2] == EV_CLOCK_SET && g_events[3] == EV_CLOCK_RATE &&
         g_events[4] == EV_READ_REV && g_events[5] == EV_READ_HPD &&
         g_events[6] == EV_CLOCK_RESTORE);
  assert(!session.clock_initialized && !session.clock_acquired &&
         !g_enabled && !session.fault);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  g_enabled = true;
  g_hotplug = 0u;
  bind_ok(&session);
  assert(raspi4b_hdmi_observe(&session, &status) == 0);
  assert(!status.connected && g_enabled);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_clock_and_read_failures(void)
{
  struct bcm2711_hdmi_status_s status;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  g_rate = 0u;
  assert(raspi4b_hdmi_observe(&session, &status) == -EINVAL);
  assert(g_reads == 0u && !session.clock_acquired && !g_enabled &&
         !session.fault);

  reset_model();
  bind_ok(&session);
  g_fail_read = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  assert(!session.clock_acquired && !g_enabled && !session.fault);

  reset_model();
  bind_ok(&session);
  g_fail_set = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  assert(!session.fault && !session.clock_acquired &&
         g_events[g_event_count - 1u] == EV_CLOCK_RECOVER);
  g_fail_set = false;
  assert(raspi4b_hdmi_observe(&session, &status) == 0);

  reset_model();
  bind_ok(&session);
  g_fail_restore = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  assert(session.fault && session.clock_acquired);
  assert(raspi4b_hdmi_close(&session) == -EUCLEAN);
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.clock_acquired && !g_enabled);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_fail_restore = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  g_fail_recover = true;
  assert(raspi4b_hdmi_recover_close(&session) == -EIO);
  assert(session.fault && session.clock_acquired);
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_interrupt_rejection(void)
{
  struct bcm2711_hdmi_status_s status;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  g_interrupt = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EPERM);
  assert(raspi4b_hdmi_recover_close(&session) == -EPERM);
  assert(raspi4b_hdmi_close(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_reset_and_recovery(void)
{
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_reset(&session) == 0);
  assert(g_hd_control == 0u && g_clock_stop == 6u && g_writes == 2u &&
         !session.fault && !session.clock_acquired && !g_enabled);
  assert(g_events[g_event_count - 1u] == EV_CLOCK_RESTORE);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_fail_put_at = 2u;
  assert(raspi4b_hdmi_reset(&session) == -EUCLEAN);
  assert(session.fault && session.controller.fault &&
         session.clock_acquired && g_clock_stop == 4u);
  assert(raspi4b_hdmi_close(&session) == -EUCLEAN);
  g_fail_put_at = 0u;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.controller.fault &&
         !session.clock_acquired && g_hd_control == 0u &&
         g_clock_stop == 6u && !g_enabled);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_timing_apply_and_restore(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    false, false, false, false
  };
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_timing_regs[7] = 0xa5u;
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == 0);
  assert(g_events[g_event_count - 1u] == EV_CLOCK_RESTORE);
  assert(g_timing_regs[0] == (0x10u | 0x8020u));
  assert(g_timing_regs[1] == UINT32_C(0x00100280));
  assert(g_timing_regs[2] == UINT32_C(0x00300060));
  assert(g_timing_regs[3] == UINT32_C(0x020a01e0));
  assert(g_timing_regs[4] == UINT32_C(0x01900021));
  assert(g_timing_regs[5] == UINT32_C(0x020a01e0));
  assert(g_timing_regs[6] == UINT32_C(0x01900021));
  assert(g_timing_regs[7] == 0xa0u);
  assert(!session.clock_acquired && !session.fault);
  assert(raspi4b_hdmi_restore_timing(&session) == 0);
  assert(g_timing_regs[0] == 0x10u && g_timing_regs[7] == 0xa5u);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_fail_put_at = 1u;
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == -EUCLEAN);
  assert(session.fault && session.timing.fault);
  g_fail_put_at = 0u;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.timing.fault);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_fail_timing_read = true;
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == -EIO);
  assert(session.fault && session.timing.fault &&
         !session.timing.snapshot_valid);
  g_fail_timing_read = false;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_phy_apply_and_restore(void)
{
  struct raspi4b_hdmi_s session;
  uint32_t phy = g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base;
  uint32_t rm = g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base;

  reset_model();
  bind_ok(&session);
  g_phy_regs[0] = 0x10u;
  g_phy_regs[14] = 0x100u;
  g_rm_regs[0] = 0x200u;
  (void)phy;
  (void)rm;
  assert(raspi4b_hdmi_apply_phy(&session, 25000000u) == 0);
  assert(g_events[g_event_count - 1u] == EV_CLOCK_RESTORE);
  assert(g_phy_writes > 0u);
  assert(g_phy_regs[0] == 0x30u);
  assert(g_rm_regs[2] == (session.phy.saved[BCM2711_HDMI_PHY_REG_RM_FORMAT] |
                          (UINT32_C(2) << 24)));
  assert(!session.clock_acquired && !session.fault);
  assert(raspi4b_hdmi_restore_phy(&session) == 0);
  assert(g_phy_regs[0] == 0x10u && g_phy_regs[14] == 0x100u &&
         g_rm_regs[0] == 0x200u);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_scheduler_start_and_stop(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    true, true, false, false
  };
  struct raspi4b_hdmi_s session;
  unsigned int writes;

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_vid_ctl[0] = 0x20u;
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -EINVAL);

  assert(raspi4b_hdmi_apply_timing(&session, &timing) == 0);
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -EINVAL);
  assert(raspi4b_hdmi_apply_phy(&session, 25000000u) == 0);
  assert(g_timing_regs[0] == (0x10u | 0x8020u));
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == 0);
  assert(session.scheduler.enabled && g_scheduler_active);
  assert(g_timing_regs[0] == (0x10u | 0x8021u | 0x2u));
  assert(g_vid_ctl[0] == UINT32_C(0xe0800000));
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -EBUSY);
  assert(raspi4b_hdmi_restore_timing(&session) == -EBUSY);
  assert(raspi4b_hdmi_restore_phy(&session) == -EBUSY);
  assert(raspi4b_hdmi_recover_close(&session) == -EBUSY);
  assert(raspi4b_hdmi_close(&session) == -EBUSY);
  g_interrupt = true;
  assert(raspi4b_hdmi_stop_scheduler(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_stop_scheduler(&session) == 0);
  assert(!session.scheduler.enabled && !g_scheduler_active);
  assert((g_timing_regs[0] &
          ~BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE) == (0x10u | 0x8020u) &&
         g_vid_ctl[0] == 0x20u);
  assert(raspi4b_hdmi_restore_phy(&session) == 0);
  assert(raspi4b_hdmi_restore_timing(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == 0);
  assert(raspi4b_hdmi_apply_phy(&session, 25000000u) == 0);
  g_scheduler_fail_active = true;
  writes = g_writes;
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -ETIMEDOUT);
  assert(session.fault && session.scheduler.fault);
  assert(g_writes > writes);
  g_scheduler_fail_active = false;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.scheduler.fault &&
         !session.scheduler.enabled && !g_scheduler_active);
  assert(raspi4b_hdmi_restore_phy(&session) == 0);
  assert(raspi4b_hdmi_restore_timing(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_ddc_edid_read(void)
{
  struct raspi4b_hdmi_s session;
  struct raspberrypi_edid_s edid;
  uint8_t block[128];
  unsigned int writes;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_read_edid_block(&session, 0u, block) == 0);
  assert(memcmp(block, g_ddc_edid[0], sizeof(block)) == 0);
  assert(g_ddc_pointer == 128u && !g_ddc_active && !session.fault);
  assert(g_ddc_auto == 2u && g_ddc_regs[0x28u / 4u] == 0u);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  g_ddc_block_limit = 2u;
  g_ddc_edid[0][126] = 1u;
  g_ddc_edid[1][0] = 0x02u;
  g_ddc_edid[1][1] = 0x01u;
  for (unsigned int block_index = 0; block_index < 2u; block_index++)
    {
      uint8_t sum = 0u;
      for (unsigned int i = 0; i < 127u; i++)
        {
          sum = (uint8_t)(sum + g_ddc_edid[block_index][i]);
        }
      g_ddc_edid[block_index][127] = (uint8_t)(0u - sum);
    }
  bind_ok(&session);
  memset(&edid, 0, sizeof(edid));
  assert(raspi4b_hdmi_read_edid(&session, &edid) == 0);
  assert(edid.blocks == 2u &&
         memcmp(edid.data, g_ddc_edid[0], 128u) == 0 &&
         memcmp(&edid.data[128], g_ddc_edid[1], 128u) == 0);
  assert(edid.info.manufacturer_id == 0x4c2du &&
         edid.info.product_code == 0x1234u &&
         edid.info.serial_number == 0x11223344u &&
         edid.info.version_major == 1u && edid.info.version_minor == 4u &&
         edid.info.extension_count == 1u && edid.info.input_type == 0xa5u &&
         edid.info.digital_input && edid.info.width_cm == 52u &&
         edid.info.height_cm == 30u);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  g_ddc_block_limit = 1u;
  g_ddc_edid[0][126] = 1u;
  g_ddc_edid[1][0] = 0x02u;
  {
    uint8_t sum = 0u;
    for (unsigned int i = 0; i < 127u; i++)
      {
        sum = (uint8_t)(sum + g_ddc_edid[0][i]);
      }
    g_ddc_edid[0][127] = (uint8_t)(0u - sum);
  }
  bind_ok(&session);
  assert(raspi4b_hdmi_read_edid(&session, &edid) == -EREMOTEIO);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  g_ddc_block_limit = 2u;
  g_ddc_edid[0][126] = 0u;
  bind_ok(&session);
  assert(raspi4b_hdmi_read_edid(&session, &edid) == -E2BIG);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  g_ddc_edid[0][0] = 1u;
  {
    uint8_t sum = 0u;
    for (unsigned int i = 0; i < 127u; i++)
      {
        sum = (uint8_t)(sum + g_ddc_edid[0][i]);
      }
    g_ddc_edid[0][127] = (uint8_t)(0u - sum);
  }
  bind_ok(&session);
  assert(raspi4b_hdmi_read_edid(&session, &edid) == -EBADMSG);
  assert(raspi4b_hdmi_stop_audio(&session) == 0);
  assert(!session.audio.applied);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_interrupt = true;
  assert(raspi4b_hdmi_read_edid_block(&session, 0u, block) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_ddc_fail_data = true;
  assert(raspi4b_hdmi_read_edid_block(&session, 0u, block) ==
         -ETIMEDOUT);
  assert(!session.fault);
  g_ddc_fail_data = false;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  writes = g_writes;
  g_fail_put_at = writes + 3u;
  assert(raspi4b_hdmi_read_edid_block(&session, 0u, block) == -EUCLEAN);
  assert(!session.fault);
  g_fail_put_at = 0u;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_ddc_fail_data = true;
  g_ddc_fault_restore = true;
  assert(raspi4b_hdmi_read_edid_block(&session, 0u, block) ==
         -EUCLEAN);
  assert(session.fault && session.last_error == -EUCLEAN);
  g_ddc_fail_data = false;
  g_ddc_fault_restore = false;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && raspi4b_hdmi_close(&session) == 0);
}

static void test_hdmi_audio_apply(void)
{
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_apply_audio(&session, 148500000u, 48000u, 2u) == 0);
  assert(!session.fault && session.audio.applied);
  assert(g_audio_regs[0x10u / 4u] != 0u);
  assert(raspi4b_hdmi_apply_audio(&session, 148500000u, 48000u, 2u) ==
         -EBUSY);
  {
    struct bcm2711_hdmi_audio_infoframe_s frame;
    assert(bcm2711_hdmi_audio_infoframe_build(2u, 0u, 1u, 1u, 2u,
                                              false, &frame) == 0);
    assert(raspi4b_hdmi_apply_audio_infoframe(&session, &frame, 4u) == 0);
    assert(g_packet_started);
  }
  {
    struct bcm2835_dma_channel_s dma_channel;
    struct bcm2835_dma_cb_s dma_cb __attribute__((aligned(32)));
    uint8_t dma_source[64] __attribute__((aligned(64)));
    memset(dma_source, 0, sizeof(dma_source));
    memset(g_dma_regs, 0, sizeof(g_dma_regs));
    assert(bcm2835_dma_channel_initialize(&dma_channel, TEST_DMA_BASE,
                                          0x100u, 0u, false) == 0);
    assert(raspi4b_hdmi_submit_audio_dma(
      &session, &dma_channel, &dma_cb, UINT32_C(0xc0000300),
      dma_source, UINT32_C(0xc0000200), sizeof(dma_source), 1000u) == 0);
    assert(dma_cb.destination == session.base[BCM2711_HDMI_WINDOW_HD] + 0x1cu);
    assert((dma_cb.info & UINT32_C(0x001f0000)) == (10u << 16u));
    g_interrupt = true;
    assert(raspi4b_hdmi_submit_audio_dma(
      &session, &dma_channel, &dma_cb, UINT32_C(0xc0000300),
      dma_source, UINT32_C(0xc0000200), sizeof(dma_source), 1000u) ==
      -EPERM);
    g_interrupt = false;
  }
  assert(raspi4b_hdmi_stop_audio(&session) == 0);
  assert(!session.audio.applied);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_interrupt = true;
  assert(raspi4b_hdmi_apply_audio(&session, 148500000u, 48000u, 2u) ==
         -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_close(&session) == 0);
}

#ifdef CONFIG_BCM2711_HDMI_CEC
static void test_hdmi_cec_session(void)
{
  struct raspi4b_hdmi_s session;
  uint8_t message[2] = { 0x04u, 0x82u };
  uint8_t received[16];
  size_t length = sizeof(received);

  reset_model();
  bind_ok(&session);
  {
    struct bcm2711_hdmi_ops_s native = session.controller.ops;
    uint32_t value;

    assert(native.read32(native.context, BCM2711_HDMI_WINDOW_CEC,
                         session.base[BCM2711_HDMI_WINDOW_CEC],
                         0x048u, &value) == -EINVAL);
    assert(native.write32(native.context, BCM2711_HDMI_WINDOW_HDMI,
                          session.base[BCM2711_HDMI_WINDOW_HDMI],
                          0x34cu, 0u) == -EINVAL);
  }
  assert(raspi4b_hdmi_cec_transmit(&session, message, sizeof(message),
                                   4u) == -EBUSY);
  assert(raspi4b_hdmi_cec_set_logical_address(&session, 4u) == -EBUSY);
  assert(raspi4b_hdmi_cec_receive(&session, received, &length) == -EBUSY);
  assert(raspi4b_hdmi_cec_stop(&session) == 0);
  assert(raspi4b_hdmi_cec_enable(&session) == 0);
  assert(session.cec.enabled && session.cec.snapshot_valid);
  assert(session.clock_acquired && g_enabled);
  assert(raspi4b_hdmi_cec_set_logical_address(&session, 4u) == 0);
  assert((g_cec_regs[0x10u / 4u] & 0x0000f000u) == 0x4000u);
  assert(raspi4b_hdmi_cec_transmit(&session, message, sizeof(message),
                                   4u) == 0);
  assert(g_cec_regs[0x28u / 4u] == UINT32_C(0x00008204));
  g_cec_regs[0x10u / 4u] |= (UINT32_C(1) << 29) |
                             (UINT32_C(1) << 28);
  g_cec_regs[0x38u / 4u] = UINT32_C(0x00008204);
  length = sizeof(received);
  assert(raspi4b_hdmi_cec_receive(&session, received, &length) == 0);
  assert(length == 1u && received[0] == 0x04u);
  assert(raspi4b_hdmi_cec_stop(&session) == 0);
  assert(!session.clock_acquired && !g_enabled);
  assert(g_cec_regs[0x10u / 4u] == UINT32_C(0x850000));
  assert(g_cec_mask == UINT32_C(0xc1));
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_cec_tx_ack = false;
  assert(raspi4b_hdmi_cec_enable(&session) == 0);
  assert(raspi4b_hdmi_cec_transmit(&session, message, sizeof(message),
                                   4u) == -EREMOTEIO);
  assert(!session.fault && session.clock_acquired);
  assert(raspi4b_hdmi_cec_stop(&session) == 0);
  assert(!session.clock_acquired && !g_enabled);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_cec_enable(&session) == 0);
  g_cec_tx_complete = false;
  assert(raspi4b_hdmi_cec_transmit(&session, message, sizeof(message),
                                   1u) == -ETIMEDOUT);
  assert(session.fault && session.cec.fault && session.clock_acquired);
  assert(raspi4b_hdmi_close(&session) == -EUCLEAN);
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}
#endif

static void test_clock_plan_preflight(void)
{
  struct bcm2711_hdmi_clock_plan_s plan;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_plan_clocks(&session, UINT32_C(148500000),
                                  &plan) == 0);
  assert(plan.hsm_hz == UINT32_C(149985000) &&
         plan.bvb_hz == UINT32_C(75000000) && g_event_count == 0u);
  g_clock_maximum = UINT32_C(500000000);
  assert(raspi4b_hdmi_plan_clocks(&session, UINT32_C(600000000),
                                  &plan) == -ERANGE);
  assert(g_event_count == 0u);
  g_clock_maximum = UINT32_C(700000000);
  g_interrupt = true;
  assert(raspi4b_hdmi_plan_clocks(&session, UINT32_C(25000000),
                                  &plan) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_close(&session) == 0);
}

int main(void)
{
  reset_model();
  test_bind_and_native_offsets();
  test_observe_and_clock_restore();
  test_clock_and_read_failures();
  test_interrupt_rejection();
  test_reset_and_recovery();
  test_timing_apply_and_restore();
  test_phy_apply_and_restore();
  test_scheduler_start_and_stop();
  test_ddc_edid_read();
  test_hdmi_audio_apply();
#ifdef CONFIG_BCM2711_HDMI_CEC
  test_hdmi_cec_session();
#endif
  test_clock_plan_preflight();
  puts("Pi 4B HDMI observation/clock session tests passed.");
  return 0;
}
