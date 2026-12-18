/****************************************************************************
 * tests/i2c/test_bcm2711_bsc.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "bsc_model.h"

struct fixture_s
{
  struct model_s model;
  struct bcm2711_bsc_s controller;
  struct bcm2711_bsc_ops_s ops;
  struct bcm2711_bsc_message_s message;
  uint8_t bytes[256];
};

static void setup(struct fixture_s *f, bool reading, size_t length)
{
  unsigned int i;
  memset(f, 0, sizeof(*f));
  model_initialize(&f->model);
  f->ops = model_ops(&f->model);
  f->message = (struct bcm2711_bsc_message_s)
  {
    .address = 0x50, .read = reading, .buffer = f->bytes, .length = length,
    .frequency = 100000
  };
  for (i = 0; i < sizeof(f->bytes); i++)
    {
      f->bytes[i] = reading ? 0x66 : (i * 31 + 7) & 0xff;
    }
}

static void initialize(struct fixture_s *f)
{
  assert(bcm2711_bsc_initialize(&f->controller, &f->ops, 250000000, 1000) == 0);
  assert(f->model.writes == 0);
}

static void restored(struct fixture_s *f)
{
  assert(!f->model.active && f->model.count == 0 && f->model.events == 0 &&
         !f->model.queued && !f->model.critical);
  assert(memcmp(f->model.registers, f->model.original,
                sizeof(f->model.original)) == 0);
  assert(!f->controller.fault && !f->controller.active);
}

static void finish(struct fixture_s *f)
{
  restored(f);
  assert(bcm2711_bsc_uninitialize(&f->controller) == 0);
  assert(f->controller.identity == NULL);
  assert(f->model.writes == f->model.barriers);
}

static void normal(void)
{
  struct fixture_s f;
  struct bcm2711_bsc_result_s result;
  const size_t lengths[] = { 1, 15, 16, 17, 31, 32, 64, 129 };
  unsigned int reading;
  unsigned int n;
  for (reading = 0; reading < 2; reading++)
    {
      for (n = 0; n < sizeof(lengths) / sizeof(lengths[0]); n++)
        {
          setup(&f, reading, lengths[n]);
          initialize(&f);
          assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 100000,
                                      &result) == 0);
          assert(result.error == 0 && result.cleanup_error == 0 &&
                 result.restored && result.bytes == lengths[n] &&
                 result.actual_frequency == 100000);
          assert(f.model.starts == 1 && f.model.bus_bytes == lengths[n]);
          assert(memcmp(reading ? f.bytes : f.model.received,
                        reading ? f.model.source : f.bytes, lengths[n]) == 0);
          restored(&f);
          f.message.read = !reading;
          assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 100000,
                                      &result) == 0);
          assert(f.model.starts == 2);
          finish(&f);
        }
    }
  setup(&f, false, 1);
  initialize(&f);
  f.message.frequency = 399999; /* ceil divisor 626: never overclock. */
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 100000,
                              &result) == 0);
  assert(result.actual_frequency == 250000000 / 626 &&
         result.actual_frequency <= f.message.frequency);
  finish(&f);
}

static void invalid(void)
{
  struct fixture_s f;
  struct bcm2711_bsc_s copy;
  struct bcm2711_bsc_result_s result;
  unsigned int n;
  setup(&f, false, 17);
  initialize(&f);
  copy = f.controller;
  n = f.model.operations;
  assert(bcm2711_bsc_transfer(&copy, &f.message, 1, 1000, &result) == -EINVAL);
  assert(bcm2711_bsc_transfer(NULL, &f.message, 1, 1000, &result) == -EINVAL);
  assert(bcm2711_bsc_transfer(&f.controller, NULL, 1, 1000, &result) == -EINVAL);
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 0, &result)
         == -EINVAL);
  assert(bcm2711_bsc_transfer(&f.controller, &f.message,
                              BCM2711_BSC_MAX_MESSAGES + 1, 1000, &result)
         == -E2BIG); /* Only one actual message, no out-of-bounds read. */
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 0, 1000, &result)
         == -EINVAL);
  f.message.length = 0;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EINVAL);
  f.message.length = 65536;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EINVAL);
  f.message.length = 17;
  f.message.address = 0x78;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EINVAL);
  f.message.address = 0;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EINVAL);
  f.message.address = 0x50;
  f.message.frequency = 400001;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EINVAL);
  f.message.frequency = 1;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -ERANGE);
  f.message.frequency = 100000;
  f.controller.active = true;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EBUSY);
  f.controller.active = false;
  assert(f.model.operations == n && f.model.writes == 0);
  f.model.registers[5]++;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EUCLEAN);
  assert(f.model.writes == 0 && f.controller.fault);
  assert(bcm2711_bsc_uninitialize(&f.controller) == -EBUSY);
  assert(bcm2711_bsc_recover(&f.controller) == 0);
  finish(&f);

  for (n = 0; n < 6; n++)
    {
      setup(&f, false, 17);
      if (n == 0)
        {
          f.model.registers[0] = ENABLE;
        }
      else if (n == 1)
        {
          f.model.active = true;
          f.model.hang = true;
        }
      else if (n == 2)
        {
          f.model.reading = true;
          f.model.count = 1;
        }
      else if (n == 3)
        {
          f.model.events = NACK;
        }
      else if (n == 4)
        {
          f.model.count = 1; /* Existing TX FIFO is also not disposable. */
        }
      else
        {
          f.model.registers[0] = 1u << 8; /* Other owner's IRQ enable. */
        }
      assert(bcm2711_bsc_initialize(&f.controller, &f.ops, 250000000, 1000)
             == -EBUSY);
      assert(f.model.writes == 0 && f.controller.identity == NULL);
    }

  for (n = 0; n < 2; n++)
    {
      setup(&f, false, 1);
      if (n == 0)
        {
          f.ops.enter_transition = NULL;
        }
      else
        {
          f.ops.leave_transition = NULL;
        }
      assert(bcm2711_bsc_initialize(&f.controller, &f.ops, 250000000, 1000)
             == -EINVAL);
      assert(f.model.operations == 0 && f.controller.identity == NULL);
    }

  setup(&f, false, 1);
  assert(bcm2711_bsc_initialize(&f.controller, &f.ops, 800000, 1000) == 0);
  n = f.model.operations;
  f.message.frequency = 400000; /* DIV=2 cannot fit nonzero DEL < DIV/2. */
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -ERANGE);
  assert(f.model.operations == n && f.model.writes == 0);
  f.message.frequency = 200000; /* Smallest supported divider, DIV=4. */
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result) == 0);
  assert(result.actual_frequency == 200000);
  finish(&f);
}

static void protocol_errors(void)
{
  struct fixture_s f;
  struct bcm2711_bsc_result_s result;
  unsigned int mode;
  for (mode = 0; mode < 7; mode++)
    {
      int expected = -EIO;
      setup(&f, true, 17);
      initialize(&f);
      if (mode == 0 || mode == 1)
        {
          f.model.event = mode == 0 ? NACK : CLOCK;
          f.model.event_at = 3;
          expected = mode == 0 ? -EREMOTEIO : -ETIMEDOUT;
        }
      else if (mode == 2)
        {
          f.model.short_read = true;
        }
      else if (mode == 3)
        {
          f.model.extra_read = true;
          expected = -EOVERFLOW;
        }
      else if (mode == 4 || mode == 5)
        {
          f.model.hang = true;
          f.model.freeze_clock = mode == 5;
          expected = -ETIMEDOUT;
        }
      else
        {
          f.model.bad_done = true;
        }
      assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 10000,
                                  &result) == expected);
      assert(result.error == expected && result.restored &&
             result.cleanup_error == 0);
      assert(result.bytes <= f.message.length && f.model.operations < 1100);
      if (mode == 0 || mode == 1)
        {
          assert((result.status & f.model.event) != 0);
        }
      if (mode == 4 || mode == 5 || mode == 6)
        {
          assert(f.model.abort_read_seen);
        }
      finish(&f);
    }
  setup(&f, true, 17);
  initialize(&f);
  f.model.hang = true;
  f.model.stuck_abort = true;
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EUCLEAN);
  assert(result.error == -ETIMEDOUT && result.cleanup_error == -ETIMEDOUT &&
         !result.restored && f.controller.fault && f.model.active);
  assert(bcm2711_bsc_uninitialize(&f.controller) == -EBUSY);
  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 1000, &result)
         == -EUCLEAN);
  f.model.stuck_abort = false;
  assert(bcm2711_bsc_recover(&f.controller) == 0);
  finish(&f);
}

static unsigned int faults(void)
{
  struct fixture_s f;
  struct bcm2711_bsc_result_s result;
  unsigned int n;
  unsigned int mode;
  unsigned int reading;
  unsigned int operations;
  unsigned int total = 0;

  for (n = 1; n <= 7; n++)
    {
      setup(&f, false, 17);
      f.model.fail_at = n;
      assert(bcm2711_bsc_initialize(&f.controller, &f.ops, 250000000, 1000)
             == -EIO);
      assert(f.controller.identity == NULL && f.model.writes == 0);
      total++;
    }
  for (reading = 0; reading < 2; reading++)
    {
      setup(&f, reading, 17);
      initialize(&f);
      f.model.operations = 0;
      assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1, 100000,
                                  &result) == 0);
      operations = f.model.operations;
      finish(&f);
      for (mode = 0; mode < 4; mode++)
        {
          for (n = 1; n <= operations; n++)
            {
              int ret;
              unsigned int writes;
              setup(&f, reading, 17);
              initialize(&f);
              f.model.operations = 0;
              f.model.fail_at = n;
              f.model.after = mode != 0;
              f.model.persistent = mode == 2;
              f.model.drop_write = mode == 3;
              ret = bcm2711_bsc_transfer(&f.controller, &f.message, 1, 100000,
                                          &result);
              assert(ret == 0 || ret == -EIO || ret == -EUCLEAN ||
                     ret == -ETIMEDOUT);
              if (ret == 0)
                {
                  assert(mode == 3);
                }
              assert(f.model.starts <= 1); /* Never retry a bus operation. */
              if (f.controller.fault)
                {
                  writes = f.model.writes;
                  assert(bcm2711_bsc_uninitialize(&f.controller) == -EBUSY);
                  assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1,
                                              100000, &result) == -EUCLEAN);
                  assert(f.model.writes == writes);
                  f.model.fail_at = 0;
                  assert(bcm2711_bsc_recover(&f.controller) == 0);
                }
              else
                {
                  /* Automatic cleanup, before any explicit recovery. */
                  assert(result.restored);
                  restored(&f);
                  f.model.fail_at = 0;
                }
              finish(&f);
              total++;
            }
        }
    }
  return total;
}

struct combined_s
{
  struct fixture_s f;
  struct bcm2711_bsc_message_s messages[BCM2711_BSC_MAX_MESSAGES];
  uint8_t buffers[BCM2711_BSC_MAX_MESSAGES][131];
  unsigned int count;
};

static void combined_setup(struct combined_s *c, unsigned int count,
                            const size_t *lengths, bool read_last)
{
  unsigned int i;
  unsigned int j;
  memset(c, 0, sizeof(*c));
  setup(&c->f, false, lengths[0]);
  c->f.model.byte_period = 4;
  c->count = count;
  for (i = 0; i < count; i++)
    {
      assert(lengths[i] <= 129);
      memset(c->buffers[i], 0xaa, sizeof(c->buffers[i]));
      c->messages[i] = (struct bcm2711_bsc_message_s)
      {
        .address = 0x40 + i, .read = read_last && i + 1 == count,
        .buffer = &c->buffers[i][1], .length = lengths[i], .frequency = 100000
      };
      for (j = 0; j < lengths[i]; j++)
        {
          c->messages[i].buffer[j] = (i * 37 + j * 13 + 19) & 0xff;
        }
    }
  assert(bcm2711_bsc_initialize(&c->f.controller, &c->f.ops,
                                250000000, 50000) == 0);
  assert(c->f.model.writes == 0);
}

static void combined_good(struct combined_s *c,
                           const struct bcm2711_bsc_result_s *result)
{
  unsigned int i;
  size_t tx = 0;
  size_t prefix = 0;
  struct model_s *m = &c->f.model;
  assert(result->error == 0 && result->cleanup_error == 0 && result->restored);
  assert(m->phases == c->count && m->starts == c->count &&
         m->repeated_starts == c->count - 1 && m->stops == 1);
  assert(m->transitions > 0 && !m->critical);
  assert(m->fifo_carries == 0);
  assert(result->bytes == c->messages[c->count - 1].length);
  for (i = 0; i < c->count; i++)
    {
      const struct bcm2711_bsc_message_s *msg = &c->messages[i];
      assert(m->phase_address[i] == msg->address &&
             m->phase_length[i] == msg->length &&
             m->phase_read[i] == msg->read);
      assert(c->buffers[i][0] == 0xaa && c->buffers[i][msg->length + 1] == 0xaa);
      if (i + 1 != c->count)
        {
          prefix += msg->length;
        }
      if (msg->read)
        {
          assert(memcmp(msg->buffer, m->source, msg->length) == 0);
        }
      else
        {
          assert(memcmp(msg->buffer, &m->received[tx], msg->length) == 0);
          tx += msg->length;
        }
    }
  assert(m->tx_bytes == tx && result->prefix_bytes == prefix);
  restored(&c->f);
}

static void combined_normal(void)
{
  struct combined_s c;
  struct bcm2711_bsc_result_s result;
  const size_t prefixes[] = { 1, 15, 16, 17, 31, 64, 129 };
  const size_t tails[] = { 1, 16, 17, 129 };
  size_t lengths[BCM2711_BSC_MAX_MESSAGES];
  unsigned int reading;
  unsigned int p;
  unsigned int t;
  unsigned int i;
  for (reading = 0; reading < 2; reading++)
    {
      for (p = 0; p < sizeof(prefixes) / sizeof(prefixes[0]); p++)
        {
          for (t = 0; t < sizeof(tails) / sizeof(tails[0]); t++)
            {
              lengths[0] = prefixes[p];
              lengths[1] = tails[t];
              combined_setup(&c, 2, lengths, reading);
              assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 2,
                                          100000, &result) == 0);
              combined_good(&c, &result);
              c.f.model.starts = 0;
              c.f.model.repeated_starts = 0;
              c.f.model.stops = 0;
              assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 2,
                                          100000, &result) == 0);
              combined_good(&c, &result);
              finish(&c.f);
            }
        }
    }
  for (i = 0; i < BCM2711_BSC_MAX_MESSAGES; i++)
    {
      lengths[i] = 1;
    }
  combined_setup(&c, BCM2711_BSC_MAX_MESSAGES, lengths, true);
  assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, c.count,
                              100000, &result) == 0);
  combined_good(&c, &result);
  finish(&c.f);
}

static void combined_errors(void)
{
  struct combined_s c;
  struct bcm2711_bsc_result_s result;
  size_t lengths[] = { 17, 31, 19 };
  unsigned int n;
  unsigned int operations;
  for (n = 1; n <= 2; n++)
    {
      combined_setup(&c, 2, lengths, true);
      c.f.model.split_stage = n;
      assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 2,
                                  100000, &result) == -EIO);
      assert(result.error == -EIO && result.restored &&
             c.f.model.repeated_starts == 0 && c.f.model.stops >= 1);
      assert(c.f.model.starts == (n == 1 ? 1u : 2u));
      finish(&c.f);
    }
  combined_setup(&c, 3, lengths, true);
  operations = c.f.model.operations;
  c.messages[0].read = true;
  assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100000,
                              &result) == -ENOTSUP);
  c.messages[0].read = false;
  c.messages[1].frequency++;
  assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100000,
                              &result) == -ENOTSUP);
  c.messages[1].frequency--;
  c.messages[2].address = 0;
  assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100000,
                              &result) == -EINVAL);
  assert(c.f.model.operations == operations && c.f.model.writes == 0);
  finish(&c.f);

  combined_setup(&c, 3, lengths, true);
  c.f.controller.ops.enter_transition = NULL;
  c.f.controller.ops.leave_transition = NULL;
  operations = c.f.model.operations;
  assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100000,
                              &result) == -ENOTSUP);
  assert(c.f.model.operations == operations && c.f.model.writes == 0);
  finish(&c.f);

  /* Actual errors may occur on a prefix or the final receive phase. */
  for (n = 0; n < 3; n++)
    {
      combined_setup(&c, 3, lengths, true);
      c.f.model.event = NACK;
      c.f.model.event_at = 3;
      c.f.model.event_phase = n;
      assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100000,
                                  &result) == -EREMOTEIO);
      assert((result.status & NACK) != 0 && result.restored);
      finish(&c.f);
    }
  for (n = 0; n < 2; n++)
    {
      combined_setup(&c, 3, lengths, true);
      c.f.model.hang = true;
      c.f.model.freeze_clock = n != 0;
      assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100,
                                  &result) == -ETIMEDOUT);
      assert(result.error == -ETIMEDOUT && result.restored &&
             !c.f.model.critical && c.f.model.operations < 50100);
      finish(&c.f);
    }
}

static unsigned int combined_faults(void)
{
  struct combined_s c;
  struct bcm2711_bsc_result_s result;
  const size_t lengths[] = { 17, 31, 19 };
  unsigned int operations;
  unsigned int n;
  unsigned int mode;
  unsigned int total = 0;
  combined_setup(&c, 3, lengths, true);
  c.f.model.operations = 0;
  assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100000,
                              &result) == 0);
  operations = c.f.model.operations;
  combined_good(&c, &result);
  finish(&c.f);
  for (mode = 0; mode < 4; mode++)
    {
      for (n = 1; n <= operations; n++)
        {
          int ret;
          unsigned int writes;
          combined_setup(&c, 3, lengths, true);
          c.f.model.operations = 0;
          c.f.model.fail_at = n;
          c.f.model.after = mode != 0;
          c.f.model.persistent = mode == 2;
          c.f.model.drop_write = mode == 3;
          ret = bcm2711_bsc_transfer(&c.f.controller, c.messages, 3,
                                      100000, &result);
          assert(ret == 0 || ret == -EIO || ret == -EUCLEAN ||
                 ret == -ETIMEDOUT || ret == -EOVERFLOW);
          if (ret == 0)
            {
              assert(mode == 3);
              combined_good(&c, &result); /* Includes actual target addresses. */
            }
          assert(!c.f.model.critical && c.f.model.starts <= 3);
          if (c.f.controller.fault)
            {
              writes = c.f.model.writes;
              assert(bcm2711_bsc_uninitialize(&c.f.controller) == -EBUSY);
              assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3,
                                          100000, &result) == -EUCLEAN);
              assert(c.f.model.writes == writes);
              c.f.model.fail_at = 0;
              assert(bcm2711_bsc_recover(&c.f.controller) == 0);
            }
          else
            {
              restored(&c.f); /* Automatic restoration, before recovery. */
              c.f.model.fail_at = 0;
            }
          finish(&c.f);
          total++;
        }
    }
  return total;
}

static void ceiling_clock(void)
{
  static const uint32_t parents[] =
    {19200000, 54000000, 250000000, 500000000, 600000000, UINT32_MAX};
  static const uint32_t rates[] = {10000, 100000, 123457, 399999, 400000};
  struct fixture_s f;
  struct bcm2711_bsc_result_s result;
  unsigned int i;
  unsigned int j;
  unsigned int n;
  unsigned int cases = 0;
  for (i = 0; i < sizeof(parents) / sizeof(parents[0]); i++)
    {
      for (j = 0; j < sizeof(rates) / sizeof(rates[0]); j++)
        {
          uint64_t division = ((uint64_t)parents[i] + rates[j] - 1) / rates[j];
          division = (division + 1) & ~UINT64_C(1);
          setup(&f, j & 1, 17);
          assert(bcm2711_bsc_initialize_ceiling(&f.controller, &f.ops,
                                               parents[i], 1000) == 0);
          assert(f.model.writes == 0 && f.controller.parent_is_ceiling);
          f.message.frequency = rates[j];
          n = f.model.operations;
          if (division < 4 || division > 65534)
            {
              assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1,
                                          100000, &result) == -ERANGE);
              assert(f.model.operations == n);
            }
          else
            {
              uint64_t observed;
              assert(bcm2711_bsc_transfer(&f.controller, &f.message, 1,
                                          100000, &result) == 0);
              assert(result.actual_frequency == 0 &&
                     result.frequency_is_ceiling);
              assert(result.frequency_ceiling <= rates[j] &&
                     (uint64_t)result.frequency_ceiling * division >= parents[i] &&
                     (uint64_t)(result.frequency_ceiling - 1) * division <
                       parents[i]);
              /* Independent range check: every possible lower parent rate
               * yields an SCL frequency no higher than the requested cap.
               */
              for (observed = parents[i] / 8; observed <= parents[i];
                   observed += parents[i] / 8 + 1)
                {
                  assert(observed <= (uint64_t)rates[j] * division);
                }
            }
          finish(&f);
          cases++;
        }
    }
  {
    struct combined_s c;
    const size_t lengths[] = {17, 3, 32};
    combined_setup(&c, 3, lengths, true);
    assert(bcm2711_bsc_uninitialize(&c.f.controller) == 0);
    assert(bcm2711_bsc_initialize_ceiling(&c.f.controller, &c.f.ops,
                                         500000000, 50000) == 0);
    assert(bcm2711_bsc_transfer(&c.f.controller, c.messages, 3, 100000,
                                &result) == 0);
    combined_good(&c, &result);
    assert(result.actual_frequency == 0 && result.frequency_is_ceiling &&
           result.frequency_ceiling == 100000);
    finish(&c.f);
  }
  printf("BSC ceiling clock: %u parent/rate cases, bounded result reporting "
         "and repeated START passed.\n", cases);
}

int main(void)
{
  unsigned int cases;
  unsigned int combined_cases;
  normal();
  invalid();
  protocol_errors();
  cases = faults();
  combined_normal();
  combined_errors();
  combined_cases = combined_faults();
  ceiling_clock();
  printf("BCM2711 BSC: %u standalone / %u repeated-START MMIO fault cases, "
         "FIFO boundaries, deadlines, protocol errors, STOP races and "
         "recovery quarantine passed.\n", cases, combined_cases);
  return 0;
}
