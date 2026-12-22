/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/gpu/bcm2711_v3d_reset.h"

#define PM_BASE       ((uintptr_t)0x00100000u)
#define ASB_BASE      ((uintptr_t)0x00200000u)
#define RPIVID_BASE   ((uintptr_t)0x00300000u)
#define PM_GRAFX_ADDR (PM_BASE + 0x10cu)
#define BRIDGE_ADDR   (ASB_BASE + 0x20u)
#define SLAVE_ADDR    (RPIVID_BASE + 0x08u)
#define MASTER_ADDR   (RPIVID_BASE + 0x0cu)
#define PASSWORD      0x5a000000u
#define LOW_MASK      0x00ffffffu
#define REQ_STOP      (1u << 0)
#define ACK           (1u << 1)
#define V3DRSTN       (1u << 6)
#define MAX_WRITES    32u

struct logged_write_s
{
  uintptr_t address;
  uint32_t value;
};

struct fake_reset_s
{
  uint32_t bridge_id;
  uint32_t pm;
  uint32_t control[2];
  unsigned int ack_delay[2];
  unsigned int ack_delay_set;
  bool power_on;
  bool power_exists;
  bool clock_enabled;
  bool in_irq;
  int power_ret;
  int clock_ret;
  int fail_read_index;
  int fail_write_index;
  int silent_write_index;
  int drop_power_after_read;
  int drop_clock_after_read;
  int drop_power_after_write;
  int drop_clock_after_write;
  unsigned int read_calls;
  unsigned int write_calls;
  unsigned int power_calls;
  unsigned int clock_calls;
  unsigned int delay_calls;
  struct logged_write_s writes[MAX_WRITES];
};

static struct fake_reset_s *g_fake;

bool up_interrupt_context(void)
{
  return g_fake->in_irq;
}

static uint32_t fake_control(struct fake_reset_s *fake, unsigned int index)
{
  uint32_t value = fake->control[index] & ~ACK;
  bool want_ack = (value & REQ_STOP) != 0;
  bool ack = want_ack;

  if (fake->ack_delay[index] != 0)
    {
      fake->ack_delay[index]--;
      ack = !want_ack;
    }
  return value | (ack ? ACK : 0);
}

static int fake_read32(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_reset_s *fake = context;
  unsigned int index = fake->read_calls++;

  assert(value != NULL);
  if ((int)index == fake->fail_read_index)
    {
      return -EIO;
    }
  if (address == BRIDGE_ADDR)
    {
      *value = fake->bridge_id;
    }
  else if (address == PM_GRAFX_ADDR)
    {
      *value = fake->pm;
    }
  else if (address == SLAVE_ADDR)
    {
      *value = fake_control(fake, 0);
    }
  else if (address == MASTER_ADDR)
    {
      *value = fake_control(fake, 1);
    }
  else
    {
      return -EINVAL;
    }
  if (fake->drop_power_after_read >= 0 &&
      (int)(index + 1) == fake->drop_power_after_read)
    {
      fake->power_on = false;
    }
  if (fake->drop_clock_after_read >= 0 &&
      (int)(index + 1) == fake->drop_clock_after_read)
    {
      fake->clock_enabled = false;
    }
  return 0;
}

static int fake_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_reset_s *fake = context;
  unsigned int index = fake->write_calls++;

  if (index < MAX_WRITES)
    {
      fake->writes[index].address = address;
      fake->writes[index].value = value;
    }
  if ((int)index == fake->fail_write_index)
    {
      return -EIO;
    }
  if ((value & 0xff000000u) != PASSWORD)
    {
      return -EINVAL;
    }
  if ((int)index != fake->silent_write_index)
    {
      if (address == PM_GRAFX_ADDR)
        {
          fake->pm = value & LOW_MASK;
        }
      else if (address == SLAVE_ADDR)
        {
          fake->control[0] = value & (LOW_MASK & ~ACK);
          fake->ack_delay[0] = fake->ack_delay_set;
        }
      else if (address == MASTER_ADDR)
        {
          fake->control[1] = value & (LOW_MASK & ~ACK);
          fake->ack_delay[1] = fake->ack_delay_set;
        }
      else
        {
          return -EINVAL;
        }
    }

  if (fake->drop_power_after_write >= 0 &&
      (int)(index + 1) == fake->drop_power_after_write)
    {
      fake->power_on = false;
    }
  if (fake->drop_clock_after_write >= 0 &&
      (int)(index + 1) == fake->drop_clock_after_write)
    {
      fake->clock_enabled = false;
    }
  return 0;
}

static void fake_delay_us(void *context, unsigned int microseconds)
{
  struct fake_reset_s *fake = context;

  assert(microseconds == 1u);
  fake->delay_calls++;
}

static int fake_power_state(void *context, bool *on, bool *exists)
{
  struct fake_reset_s *fake = context;

  fake->power_calls++;
  if (fake->power_ret != 0)
    {
      return fake->power_ret;
    }
  *on = fake->power_on;
  *exists = fake->power_exists;
  return 0;
}

static int fake_clock_state(void *context, bool *enabled)
{
  struct fake_reset_s *fake = context;

  fake->clock_calls++;
  if (fake->clock_ret != 0)
    {
      return fake->clock_ret;
    }
  *enabled = fake->clock_enabled;
  return 0;
}

static const struct bcm2711_v3d_reset_ops_s g_ops =
{
  .read32 = fake_read32,
  .write32 = fake_write32,
  .delay_us = fake_delay_us,
  .power_state = fake_power_state,
  .clock_state = fake_clock_state
};

static void reset_fake(struct fake_reset_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->bridge_id = BCM2711_V3D_ASB_BRIDGE_ID;
  fake->pm = 0x00120040u;
  fake->control[0] = 0x00001000u;
  fake->control[1] = 0x00002000u;
  fake->ack_delay_set = 2u;
  fake->power_on = true;
  fake->power_exists = true;
  fake->clock_enabled = true;
  fake->fail_read_index = -1;
  fake->fail_write_index = -1;
  fake->silent_write_index = -1;
  fake->drop_power_after_read = -1;
  fake->drop_clock_after_read = -1;
  fake->drop_power_after_write = -1;
  fake->drop_clock_after_write = -1;
  g_fake = fake;
}

static void assert_unpublished(const struct bcm2711_v3d_reset_s *session)
{
  assert(session->identity == NULL);
  for (unsigned int i = sizeof(session->identity); i < sizeof(*session); i++)
    {
      assert(((const uint8_t *)session)[i] == 0xa5);
    }
}

static void poison_session(struct bcm2711_v3d_reset_s *session)
{
  memset(session, 0xa5, sizeof(*session));
  session->identity = NULL;
}

static int init_session(struct bcm2711_v3d_reset_s *session,
                        struct fake_reset_s *fake)
{
  reset_fake(fake);
  memset(session, 0, sizeof(*session));
  return bcm2711_v3d_reset_initialize(session, &g_ops, fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE);
}

static void assert_write(const struct fake_reset_s *fake, unsigned int index,
                         uintptr_t address, uint32_t value)
{
  assert(index < fake->write_calls);
  assert(fake->writes[index].address == address);
  assert(fake->writes[index].value == (PASSWORD | value));
}

int main(void)
{
  struct bcm2711_v3d_reset_s session;
  struct bcm2711_v3d_reset_s copy;
  struct fake_reset_s fake;

  reset_fake(&fake);
  poison_session(&session);
  assert(bcm2711_v3d_reset_initialize(NULL, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EINVAL);
  assert(bcm2711_v3d_reset_initialize(&session, NULL, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EINVAL);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, 0,
                                      ASB_BASE, RPIVID_BASE) == -EINVAL);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE + 2,
                                      ASB_BASE, RPIVID_BASE) == -EINVAL);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      PM_BASE, RPIVID_BASE) == -EINVAL);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake,
                                      UINTPTR_MAX - 3u, ASB_BASE,
                                      RPIVID_BASE) == -EINVAL);
  assert(fake.read_calls == 0 && fake.write_calls == 0 &&
         fake.power_calls == 0 && fake.clock_calls == 0);

  reset_fake(&fake);
  fake.power_exists = false;
  poison_session(&session);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -ENODEV);
  assert_unpublished(&session);
  assert(fake.read_calls == 0 && fake.write_calls == 0);

  reset_fake(&fake);
  fake.power_on = false;
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EAGAIN);
  assert_unpublished(&session);
  reset_fake(&fake);
  fake.power_ret = 7;
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EIO);
  reset_fake(&fake);
  fake.clock_enabled = false;
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EAGAIN);
  reset_fake(&fake);
  fake.clock_ret = -ETIMEDOUT;
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -ETIMEDOUT);

  for (unsigned int index = 0; index < 4; index++)
    {
      reset_fake(&fake);
      fake.fail_read_index = (int)index;
      poison_session(&session);
      assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake,
                                          PM_BASE, ASB_BASE,
                                          RPIVID_BASE) == -EIO);
      assert_unpublished(&session);
    }

  reset_fake(&fake);
  fake.bridge_id++;
  poison_session(&session);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -ENODEV);
  assert_unpublished(&session);
  reset_fake(&fake);
  fake.pm = UINT32_MAX;
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EIO);
  reset_fake(&fake);
  fake.drop_power_after_read = 4;
  poison_session(&session);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EUCLEAN);
  assert_unpublished(&session);
  assert(fake.write_calls == 0);
  reset_fake(&fake);
  fake.drop_clock_after_read = 4;
  poison_session(&session);
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == -EUCLEAN);
  assert_unpublished(&session);
  assert(fake.write_calls == 0);
  reset_fake(&fake);
  fake.power_on = false;
  {
    /* The first precheck must see power on; switch it off through MMIO drift
     * only after reads complete. */
    reset_fake(&fake);
    fake.ack_delay_set = 0;
    fake.in_irq = false;
    assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake,
                                        PM_BASE, ASB_BASE,
                                        RPIVID_BASE) == 0);
    assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake,
                                        PM_BASE, ASB_BASE,
                                        RPIVID_BASE) == -EBUSY);
    assert(bcm2711_v3d_reset_close(&session) == 0);
  }

  assert(init_session(&session, &fake) == 0);
  assert(session.pm_original == fake.pm &&
         session.slave_original == fake.control[0] &&
         session.master_original == fake.control[1] &&
         session.bridge_id == BCM2711_V3D_ASB_BRIDGE_ID &&
         fake.write_calls == 0 &&
         fake.power_calls == 2 && fake.clock_calls == 2);

  assert(bcm2711_v3d_reset_execute(&session) == 0);
  assert(fake.write_calls == 6);
  assert_write(&fake, 0, SLAVE_ADDR, 0x00001001u);
  assert_write(&fake, 1, MASTER_ADDR, 0x00002001u);
  assert_write(&fake, 2, PM_GRAFX_ADDR, 0x00120000u);
  assert_write(&fake, 3, PM_GRAFX_ADDR, 0x00120040u);
  assert_write(&fake, 4, MASTER_ADDR, 0x00002000u);
  assert_write(&fake, 5, SLAVE_ADDR, 0x00001000u);
  assert(fake.delay_calls >= 10u &&
         (fake.pm & V3DRSTN) != 0 &&
         (fake.control[0] & REQ_STOP) == 0 &&
         (fake.control[1] & REQ_STOP) == 0);

  assert(bcm2711_v3d_reset_execute(&session) == 0);
  assert(bcm2711_v3d_reset_close(&session) == 0 &&
         session.identity == NULL && session.ready == false);

  /* Restore an originally stopped/reset state in safe reverse order. */
  reset_fake(&fake);
  fake.pm = 0x00120000u;
  fake.control[0] = 0x00001001u;
  fake.control[1] = 0x00002001u;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_reset_initialize(&session, &g_ops, &fake, PM_BASE,
                                      ASB_BASE, RPIVID_BASE) == 0);
  assert(bcm2711_v3d_reset_execute(&session) == 0);
  assert(bcm2711_v3d_reset_restore(&session) == 0);
  assert(fake.write_calls == 9);
  assert_write(&fake, 6, SLAVE_ADDR, 0x00001001u);
  assert_write(&fake, 7, MASTER_ADDR, 0x00002001u);
  assert_write(&fake, 8, PM_GRAFX_ADDR, 0x00120000u);
  assert(session.identity == &session && session.ready && !session.fault);
  assert(bcm2711_v3d_reset_execute(&session) == 0);
  assert(bcm2711_v3d_reset_close(&session) == 0);
  assert(fake.pm == 0x00120000u &&
         (fake.control[0] & REQ_STOP) != 0 &&
         (fake.control[1] & REQ_STOP) != 0);

  for (unsigned int index = 0; index < 6; index++)
    {
      assert(init_session(&session, &fake) == 0);
      fake.fail_write_index = (int)index;
      assert(bcm2711_v3d_reset_execute(&session) == -EIO);
      assert(session.fault && session.identity == &session);
      assert(bcm2711_v3d_reset_execute(&session) == -EUCLEAN);
      assert(bcm2711_v3d_reset_close(&session) == -EUCLEAN);
      fake.fail_write_index = -1;
      assert(bcm2711_v3d_reset_recover_close(&session) == 0 &&
             session.identity == NULL);
      assert(fake.pm == 0x00120040u &&
             fake.control[0] == 0x00001000u &&
             fake.control[1] == 0x00002000u);
    }

  assert(init_session(&session, &fake) == 0);
  fake.silent_write_index = 3;
  assert(bcm2711_v3d_reset_execute(&session) == -EUCLEAN && session.fault);
  fake.silent_write_index = -1;
  assert(bcm2711_v3d_reset_recover_close(&session) == 0);

  assert(init_session(&session, &fake) == 0);
  fake.ack_delay_set = 2000u;
  assert(bcm2711_v3d_reset_execute(&session) == -ETIMEDOUT && session.fault);
  assert(fake.delay_calls >= 1000u);
  fake.ack_delay_set = 0;
  assert(bcm2711_v3d_reset_recover_close(&session) == 0);

  for (unsigned int write = 1; write <= 6; write++)
    {
      assert(init_session(&session, &fake) == 0);
      fake.drop_power_after_write = (int)write;
      assert(bcm2711_v3d_reset_execute(&session) == -EUCLEAN);
      fake.power_on = true;
      fake.drop_power_after_write = -1;
      assert(bcm2711_v3d_reset_recover_close(&session) == 0);
    }

  for (unsigned int write = 1; write <= 6; write++)
    {
      assert(init_session(&session, &fake) == 0);
      fake.drop_clock_after_write = (int)write;
      assert(bcm2711_v3d_reset_execute(&session) == -EUCLEAN);
      fake.clock_enabled = true;
      fake.drop_clock_after_write = -1;
      assert(bcm2711_v3d_reset_recover_close(&session) == 0);
    }

  assert(init_session(&session, &fake) == 0);
  assert(bcm2711_v3d_reset_execute(&session) == 0);
  fake.pm ^= V3DRSTN;
  assert(bcm2711_v3d_reset_close(&session) == -EUCLEAN && session.fault);
  fake.pm ^= V3DRSTN;
  assert(bcm2711_v3d_reset_recover_close(&session) == 0);

  assert(init_session(&session, &fake) == 0);
  assert(bcm2711_v3d_reset_execute(&session) == 0);
  fake.in_irq = true;
  assert(bcm2711_v3d_reset_execute(&session) == -EPERM);
  assert(bcm2711_v3d_reset_restore(&session) == -EPERM);
  assert(bcm2711_v3d_reset_close(&session) == -EPERM);
  assert(bcm2711_v3d_reset_recover_close(&session) == -EPERM);
  fake.in_irq = false;
  assert(bcm2711_v3d_reset_close(&session) == 0);

  assert(init_session(&session, &fake) == 0);
  assert(bcm2711_v3d_reset_execute(&session) == 0);
  copy = session;
  assert(bcm2711_v3d_reset_execute(&copy) == -ENODEV);
  assert(bcm2711_v3d_reset_close(&session) == 0);
  fake.power_on = false;
  assert(bcm2711_v3d_reset_execute(&session) == -ENODEV);

  return 0;
}
