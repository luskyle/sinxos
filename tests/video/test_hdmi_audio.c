/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static uint32_t g_regs[0x500/4u];
static unsigned g_writes;
static int g_fail_at;
static bool g_packet_started;

static int mock_read(void *c,uint32_t o,uint32_t *v){(void)c; if(o>=0x500u||(o&3u)) return -EIO; *v=g_regs[o/4u]; if(o==0x0c4u && g_packet_started) *v |= 16u; return 0;}
static int mock_write(void *c,uint32_t o,uint32_t v){(void)c; if(o>=0x500u||(o&3u)) return -EIO; g_writes++; if((int)g_writes==g_fail_at) return -EIO; g_regs[o/4u]=v; if(o==0x0bcu && (v&16u)) g_packet_started=true; if(o==0x0bcu && !(v&16u)) g_packet_started=false; return 0;}
static int mock_packet_read(void *c,uint32_t o,uint32_t *v){return mock_read(c,o+0x400u,v);}
static int mock_packet_write(void *c,uint32_t o,uint32_t v){return mock_write(c,o+0x400u,v);}
static void mock_barrier(void *c){(void)c;}

#include "drivers/gpu/bcm2711_hdmi_audio.h"

int main(void)
{
  struct bcm2711_hdmi_audio_plan_s plan;
  unsigned int i;

  assert(bcm2711_hdmi_audio_plan(0u, UINT32_C(148500000), UINT32_C(108000000), 48000u, 2u,
                                 &plan) == 0);
  assert(plan.sample_rate == 48000u && plan.channels == 2u &&
         plan.channel_mask == 3u && plan.cts_n == 6144u &&
         plan.cts == 148500u && plan.mai_n == 2250u && plan.mai_m == 1u);
  assert((plan.mai_ctl & 0x70u) == 0x20u &&
         (plan.mai_ctl & (1u << 13)) != 0u &&
         (plan.mai_ctl & (1u << 12)) != 0u &&
         (plan.mai_ctl & (1u << 3)) != 0u);
  assert(plan.mai_fmt == 0x00020900u && plan.mai_thr == 0x08080608u);
  assert(plan.mai_config == 0x0c000003u &&
         plan.mai_channel_map == 0x00000010u);
  assert(plan.audio_packet_config == 0x21002003u &&
         plan.crp_cfg == 0x01001800u && plan.cts0 == 148500u &&
         plan.cts1 == 148500u);

  assert(bcm2711_hdmi_audio_plan(1u, UINT32_C(148500000), UINT32_C(108000000), 44100u, 8u,
                                 &plan) == 0);
  assert(plan.channel_mask == 0xffu && plan.mai_n == 120000u &&
         plan.mai_m == 49u && plan.cts_n == 5644u);
  for (i = 0u; i < 8u; i++)
    {
      assert(((plan.mai_channel_map >> (4u * i)) & 0xfu) == i);
    }

  assert(bcm2711_hdmi_audio_plan(2u, UINT32_C(148500000), UINT32_C(108000000), 48000u, 2u,
                                 &plan) == -EINVAL);
  assert(bcm2711_hdmi_audio_plan(0u, 0u, UINT32_C(108000000), 48000u, 2u, &plan) == -EINVAL);
  assert(bcm2711_hdmi_audio_plan(0u, UINT32_C(148500000), UINT32_C(108000000), 0u, 2u,
                                 &plan) == -EINVAL);
  assert(bcm2711_hdmi_audio_plan(0u, UINT32_C(148500000), UINT32_C(108000000), 48000u, 0u,
                                 &plan) == -EINVAL);
  assert(bcm2711_hdmi_audio_plan(0u, UINT32_C(148500000), UINT32_C(108000000), 48000u, 9u,
                                 &plan) == -EINVAL);
  assert(bcm2711_hdmi_audio_plan(0u, UINT32_C(148500000), UINT32_C(108000000), 1u, 2u,
                                 &plan) == -EINVAL);
  assert(bcm2711_hdmi_audio_plan(0u, UINT32_C(148500000), UINT32_C(108000000), 48000u, 2u,
                                 NULL) == -EINVAL);
  assert(bcm2711_hdmi_audio_plan(0u, UINT32_C(148500000), UINT32_C(108000000), 48000u, 5u,
                                 &plan) == 0 &&
         plan.channel_mask == 0x1fu);

  {
    struct bcm2711_hdmi_audio_session_s session;
    struct bcm2711_hdmi_audio_ops_s ops = {mock_read, mock_write, mock_barrier, NULL, mock_packet_read, mock_packet_write};
    assert(bcm2711_hdmi_audio_session_initialize(NULL, &ops, 0u) == -EINVAL);
    assert(bcm2711_hdmi_audio_session_initialize(&session, NULL, 0u) == -EINVAL);
    assert(bcm2711_hdmi_audio_session_initialize(&session, &ops, 2u) == -EINVAL);
    memset(&session, 0, sizeof(session));
    assert(bcm2711_hdmi_audio_session_initialize(&session, &ops, 0u) == 0);
    memset(g_regs, 0, sizeof(g_regs));
    g_regs[0x10u / 4u] = 0x11u; g_regs[0x14u / 4u] = 0x22u;
    g_regs[0x18u / 4u] = 0x33u; g_regs[0x20u / 4u] = 0x44u;
    g_regs[0x9cu / 4u] = 0x55u; g_regs[0xa0u / 4u] = 0x66u;
    g_regs[0xb8u / 4u] = 0x77u; g_regs[0xc8u / 4u] = 0x88u;
    g_regs[0xccu / 4u] = 0x99u; g_regs[0xd0u / 4u] = 0xaau;
    bcm2711_hdmi_audio_plan(0u, 148500000u, 108000000u, 48000u, 2u, &plan);
    g_writes = 0u; g_fail_at = 0;
    assert(bcm2711_hdmi_audio_session_apply(&session, 148500000u, 108000000u, 48000u, 2u) == 0);
    assert(g_writes == 10u && session.applied);
    assert(g_regs[0x10u / 4u] == plan.mai_ctl);
    assert(bcm2711_hdmi_audio_session_apply(&session, 148500000u, 108000000u, 48000u, 2u) == -EBUSY);
    assert(bcm2711_hdmi_audio_session_stop(&session) == 0);
    assert(g_regs[0x10u / 4u] == 0x11u && g_regs[0xd0u / 4u] == 0xaau);
    assert(bcm2711_hdmi_audio_session_uninitialize(&session) == 0);

    memset(&session, 0, sizeof(session));
    assert(bcm2711_hdmi_audio_session_initialize(&session, &ops, 1u) == 0);
    memset(g_regs, 0, sizeof(g_regs)); g_writes = 0u; g_fail_at = 3;
    assert(bcm2711_hdmi_audio_session_apply(&session, 148500000u, 108000000u, 48000u, 2u) == -EIO);
    assert(session.fault && !session.applied);
    g_fail_at = 0;
    assert(bcm2711_hdmi_audio_session_recover_close(&session) == 0);
    assert(bcm2711_hdmi_audio_session_uninitialize(&session) == 0);

    {
      struct bcm2711_hdmi_audio_infoframe_s frame;
      struct bcm2711_hdmi_audio_ops_s packet_ops = {mock_read, mock_write, mock_barrier, NULL, mock_packet_read, mock_packet_write};
      assert(bcm2711_hdmi_audio_session_initialize(&session, &packet_ops, 0u) == 0);
      memset(g_regs, 0, sizeof(g_regs)); g_packet_started = false; g_writes = 0u; g_fail_at = 0;
      assert(bcm2711_hdmi_audio_infoframe_build(2u, 0u, 1u, 1u, 2u,
                                                false, &frame) == 0);
      assert(bcm2711_hdmi_audio_infoframe_write_ram(&session, &frame, 4u) == 0);
      assert(bcm2711_hdmi_audio_infoframe_write_ram(&session, &frame, 0u) == -EINVAL);
      frame.bytes[9] ^= 1u;
      assert(bcm2711_hdmi_audio_infoframe_write_ram(&session, &frame, 4u) == -EBADMSG);
      frame.bytes[9] ^= 1u;
      assert(g_writes > 0u);
      assert(g_regs[0x0bcu / 4u] == (UINT32_C(1) << 4));
      assert(g_regs[0x490u / 4u] == UINT32_C(0x11050184));
      assert(bcm2711_hdmi_audio_session_uninitialize(&session) == 0);
    }
  }
  puts("BCM2711 HDMI MAI audio planning tests passed.");
  return 0;
}
