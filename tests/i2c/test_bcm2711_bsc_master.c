/****************************************************************************
 * tests/i2c/test_bcm2711_bsc_master.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <stdlib.h>

#include "bsc_model.h"
#include "drivers/i2c/bcm2711_bsc_master.h"

struct master_fixture_s
{
  struct model_s model;
  struct bcm2711_bsc_ops_s hal;
  struct bcm2711_bsc_master_s master;
  struct bcm2711_bsc_master_config_s config;
};

static int init_error;
static int lock_error;
static int unlock_error;
static int destroy_error;
static unsigned int held;
static unsigned int allocations;
static unsigned int fail_allocation;
static unsigned int live_allocations;

int nxmutex_init(mutex_t *mutex)
{
  if (init_error != 0)
    {
      return init_error;
    }
  assert(!mutex->initialized);
  mutex->initialized = true;
  return 0;
}

int nxmutex_timedlock(mutex_t *mutex, unsigned int milliseconds)
{
  assert(mutex->initialized && milliseconds > 0 && milliseconds <= 1000);
  if (lock_error != 0)
    {
      return lock_error;
    }
  if (mutex->held)
    {
      return -ETIMEDOUT;
    }
  mutex->held = true;
  held++;
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(mutex->initialized && mutex->held && held == 1);
  if (unlock_error != 0)
    {
      return unlock_error; /* Actual lib_mutex.c retains holder on failure. */
    }
  mutex->held = false;
  held--;
  return 0;
}

int nxmutex_destroy(mutex_t *mutex)
{
  assert(mutex->initialized && !mutex->held);
  if (destroy_error != 0)
    {
      return destroy_error;
    }
  mutex->initialized = false;
  return 0;
}

void *kmm_malloc(size_t size)
{
  void *pointer;
  assert(held == 1 && size > 0 && size <= 65535);
  allocations++;
  if (allocations == fail_allocation)
    {
      return NULL;
    }
  pointer = malloc(size);
  assert(pointer != NULL);
  live_allocations++;
  return pointer;
}

void kmm_free(void *pointer)
{
  assert(held == 1 && pointer != NULL && live_allocations > 0);
  live_allocations--;
  free(pointer);
}

static int master_read(void *context, unsigned int offset, uint32_t *value)
{
  struct master_fixture_s *f = context;
  assert(!f->master.ready || f->master.mutex.held);
  return f->hal.read(f->hal.context, offset, value);
}

static int master_write(void *context, unsigned int offset, uint32_t value)
{
  struct master_fixture_s *f = context;
  assert(f->master.mutex.held);
  return f->hal.write(f->hal.context, offset, value);
}

static void master_barrier(void *context)
{
  struct master_fixture_s *f = context;
  f->hal.barrier(f->hal.context);
}

static uint64_t master_now(void *context)
{
  struct master_fixture_s *f = context;
  return f->hal.now_us(f->hal.context);
}

static void master_relax(void *context)
{
  struct master_fixture_s *f = context;
  f->hal.relax(f->hal.context);
}

static uintptr_t master_enter(void *context)
{
  struct master_fixture_s *f = context;
  assert(f->master.mutex.held);
  return f->hal.enter_transition(f->hal.context);
}

static void master_leave(void *context, uintptr_t token)
{
  struct master_fixture_s *f = context;
  f->hal.leave_transition(f->hal.context, token);
}

static void setup(struct master_fixture_s *f)
{
  assert(held == 0 && live_allocations == 0);
  init_error = lock_error = unlock_error = destroy_error = 0;
  allocations = fail_allocation = 0;
  memset(f, 0, sizeof(*f));
  model_initialize(&f->model);
  f->model.byte_period = 4;
  f->hal = model_ops(&f->model);
  f->config = (struct bcm2711_bsc_master_config_s)
  {
    .ops =
    {
      .read = master_read, .write = master_write, .barrier = master_barrier,
      .now_us = master_now, .relax = master_relax,
      .enter_transition = master_enter, .leave_transition = master_leave,
      .context = f
    },
    .parent_hz = 250000000, .poll_limit = 50000, .timeout_us = 100000,
    .mutex_timeout_ms = 100
  };
}

static void initialize(struct master_fixture_s *f)
{
  assert(bcm2711_bsc_master_initialize(&f->master, &f->config) == 0);
  assert(f->master.ready && f->master.device.ops != NULL && f->model.writes == 0);
}

static void restored(struct master_fixture_s *f)
{
  assert(!f->model.active && !f->model.queued && !f->model.critical &&
         f->model.count == 0 && f->model.events == 0 && held == 0 &&
         live_allocations == 0);
  assert(memcmp(f->model.registers, f->model.original,
                sizeof(f->model.original)) == 0);
}

static void finish(struct master_fixture_s *f)
{
  restored(f);
  assert(bcm2711_bsc_master_uninitialize(&f->master) == 0);
  assert(f->master.identity == NULL && !f->master.mutex_ready);
}

static void flags_and_scatter(void)
{
  struct master_fixture_s f;
  uint8_t prefix[] = { 7, 19, 3 };
  uint8_t read_a[7];
  uint8_t read_b[10];
  struct i2c_msg_s messages[] =
  {
    { .frequency = 100000, .addr = 0x50, .buffer = prefix, .length = 1 },
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_NOSTART | I2C_M_NOSTOP,
      .buffer = prefix + 1, .length = 2 },
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_READ,
      .buffer = read_a, .length = sizeof(read_a) },
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_READ | I2C_M_NOSTART,
      .buffer = read_b, .length = sizeof(read_b) }
  };
  setup(&f);
  initialize(&f);
  assert(I2C_SETUP(&f.master.device) == 0);
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == 0);
  assert(f.model.starts == 2 && f.model.repeated_starts == 1 &&
         f.model.stops == 1 && f.model.phase_length[0] == 3 &&
         f.model.phase_length[1] == 17);
  assert(memcmp(f.model.received, prefix, sizeof(prefix)) == 0);
  assert(memcmp(read_a, f.model.source, sizeof(read_a)) == 0);
  assert(memcmp(read_b, f.model.source + sizeof(read_a), sizeof(read_b)) == 0);
  assert(allocations == 2 && f.master.completed_messages == 4);
  finish(&f);

  /* Default flags mean two separate STOP transactions in this tree's API. */
  setup(&f);
  initialize(&f);
  messages[1].flags = I2C_M_READ;
  messages[1].buffer = read_a;
  messages[1].length = sizeof(read_a);
  assert(I2C_TRANSFER(&f.master.device, messages, 2) == 0);
  assert(f.model.starts == 2 && f.model.stops == 2 &&
         f.model.repeated_starts == 0 && allocations == 0);
  assert(f.master.completed_messages == 2);
#ifdef CONFIG_I2C_RESET
  {
    unsigned int operations = f.model.operations;
    assert(I2C_RESET(&f.master.device) == -ENOTSUP);
    assert(f.model.operations == operations);
  }
#endif
  restored(&f);
  assert(I2C_SHUTDOWN(&f.master.device) == 0 && f.master.identity == NULL);
}

static void input_and_allocation_errors(void)
{
  struct master_fixture_s f;
  uint8_t buffers[4][8] = { { 1 }, { 2 }, { 3 }, { 4 } };
  struct i2c_msg_s messages[] =
  {
    { .frequency = 100000, .addr = 0x50, .buffer = buffers[0], .length = 8 },
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_NOSTART | I2C_M_NOSTOP,
      .buffer = buffers[1], .length = 8 },
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_READ,
      .buffer = buffers[2], .length = 8 },
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_READ | I2C_M_NOSTART,
      .buffer = buffers[3], .length = 8 }
  };
  unsigned int operations;
  unsigned int i;
  setup(&f);
  initialize(&f);
  operations = f.model.operations;
  messages[0].flags = I2C_M_NOSTART;
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == -EINVAL);
  messages[0].flags = I2C_M_TEN;
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == -ENOTSUP);
  messages[0].flags = 0;
  messages[3].addr++;
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == -EINVAL);
  messages[3].addr--;
  messages[3].flags |= I2C_M_NOSTOP;
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == -ENOTSUP);
  messages[3].flags &= ~I2C_M_NOSTOP;
  messages[0].length = -1;
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == -EINVAL);
  messages[0].length = 8;
  messages[3].frequency = 1; /* Incompatible continuation. */
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == -EINVAL);
  messages[3].frequency = 100000;
  messages[0].length = 65530;
  assert(I2C_TRANSFER(&f.master.device, messages, 4) == -E2BIG);
  messages[0].length = 8;
  messages[1].flags = 0; /* Now an independent, explicitly STOP-ended group. */
  messages[1].frequency = 1;
  assert(I2C_TRANSFER(&f.master.device, messages, 2) == -ERANGE);
  messages[1].frequency = 100000;
  messages[1].addr = 0;
  assert(I2C_TRANSFER(&f.master.device, messages, 2) == -EINVAL);
  messages[1].addr = 0x50;
  messages[1].flags = I2C_M_NOSTART | I2C_M_NOSTOP;
  assert(I2C_TRANSFER(&f.master.device, NULL, 1) == -EINVAL);
  assert(I2C_TRANSFER(&f.master.device, messages, 0) == -EINVAL);
  assert(I2C_TRANSFER(&f.master.device, messages, 17) == -E2BIG);
  assert(f.model.operations == operations && allocations == 0);
  for (i = 1; i <= 2; i++)
    {
      allocations = 0;
      fail_allocation = i;
      assert(I2C_TRANSFER(&f.master.device, messages, 4) == -ENOMEM);
      assert(f.model.operations == operations && live_allocations == 0 &&
             f.master.completed_messages == 0);
    }
  finish(&f);
}

static void stop_groups_and_deadline(void)
{
  struct master_fixture_s f;
  uint8_t bytes[17] = { 7, 9 };
  struct i2c_msg_s messages[] =
  {
    { .frequency = 100000, .addr = 0x50, .buffer = bytes, .length = 17 },
    { .frequency = 100000, .addr = 0x51, .buffer = bytes, .length = 17 },
    { .frequency = 100000, .addr = 0x52, .buffer = bytes, .length = 17 }
  };
  uint64_t began;
  unsigned int single_time;
  setup(&f);
  initialize(&f);
  began = f.model.time;
  assert(I2C_TRANSFER(&f.master.device, messages, 1) == 0);
  single_time = f.model.time - began;
  finish(&f);

  setup(&f);
  f.config.timeout_us = single_time + single_time / 2;
  initialize(&f);
  assert(I2C_TRANSFER(&f.master.device, messages, 3) == -ETIMEDOUT);
  assert(f.master.completed_messages == 1 && f.model.starts == 2 &&
         f.model.phase_address[0] == 0x51);
  finish(&f);

  /* Different rates are permitted across an explicit STOP. */
  setup(&f);
  initialize(&f);
  messages[1].frequency = 400000;
  assert(I2C_TRANSFER(&f.master.device, messages, 2) == 0);
  assert(f.model.stops == 2 && f.model.repeated_starts == 0 &&
         f.master.last.actual_frequency <= 400000);
  finish(&f);
}

static void hardware_quarantine(void)
{
  struct master_fixture_s f;
  uint8_t bytes[17];
  struct i2c_msg_s message =
  {
    .frequency = 100000, .addr = 0x50, .flags = I2C_M_READ,
    .buffer = bytes, .length = sizeof(bytes)
  };
  unsigned int operations;
  setup(&f);
  initialize(&f);
  f.model.hang = true;
  f.model.stuck_abort = true;
  assert(I2C_TRANSFER(&f.master.device, &message, 1) == -EUCLEAN);
  assert(f.master.core.fault && f.master.ready && held == 0 &&
         f.master.last.error == -ETIMEDOUT &&
         f.master.last.cleanup_error == -ETIMEDOUT);
  operations = f.model.operations;
  assert(I2C_SETUP(&f.master.device) == -EUCLEAN);
  assert(I2C_TRANSFER(&f.master.device, &message, 1) == -EUCLEAN);
  assert(bcm2711_bsc_master_uninitialize(&f.master) == -EBUSY);
  assert(f.master.identity == &f.master && f.master.ready &&
         f.model.operations == operations);
  assert(bcm2711_bsc_master_recover(&f.master) == -ETIMEDOUT);
  assert(f.master.core.fault && held == 0);
  f.model.hang = false;
  f.model.stuck_abort = false;
  assert(bcm2711_bsc_master_recover(&f.master) == 0);
  assert(!f.master.core.fault && f.master.ready && held == 0);
  assert(I2C_TRANSFER(&f.master.device, &message, 1) == 0);
  assert(memcmp(bytes, f.model.source, sizeof(bytes)) == 0);
  finish(&f);
}

static void partial_receive(void)
{
  struct master_fixture_s f;
  uint8_t a[7];
  uint8_t b[10];
  struct i2c_msg_s messages[] =
  {
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_READ,
      .buffer = a, .length = sizeof(a) },
    { .frequency = 100000, .addr = 0x50, .flags = I2C_M_READ | I2C_M_NOSTART,
      .buffer = b, .length = sizeof(b) }
  };
  setup(&f);
  initialize(&f);
  memset(a, 0xaa, sizeof(a));
  memset(b, 0xaa, sizeof(b));
  f.model.event = NACK;
  f.model.event_at = 9;
  assert(I2C_TRANSFER(&f.master.device, messages, 2) == -EREMOTEIO);
  assert(f.master.last.bytes == 9 && f.master.completed_messages == 0);
  assert(memcmp(a, f.model.source, 7) == 0 &&
         memcmp(b, f.model.source + 7, 2) == 0);
  assert(b[2] == 0xaa && b[9] == 0xaa && allocations == 1);
  finish(&f);
}

static void synchronization_errors(void)
{
  struct master_fixture_s f;
  uint8_t byte = 3;
  struct i2c_msg_s message =
  {
    .frequency = 100000, .addr = 0x50, .buffer = &byte, .length = 1
  };
  unsigned int operations;
  setup(&f);
  init_error = -ENOMEM;
  assert(bcm2711_bsc_master_initialize(&f.master, &f.config) == -ENOMEM);
  assert(f.master.identity == NULL && f.model.operations == 0);
  init_error = 0;
  initialize(&f);
  operations = f.model.operations;
  lock_error = -ETIMEDOUT;
  assert(I2C_TRANSFER(&f.master.device, &message, 1) == -ETIMEDOUT);
  assert(f.model.operations == operations && held == 0);
  lock_error = 0;
  destroy_error = -EBUSY;
  assert(bcm2711_bsc_master_uninitialize(&f.master) == -EBUSY);
  assert(f.master.identity == &f.master && !f.master.ready &&
         f.master.core.identity == NULL);
  assert(I2C_TRANSFER(&f.master.device, &message, 1) == -ENODEV);
  destroy_error = 0;
  assert(bcm2711_bsc_master_uninitialize(&f.master) == 0);

  setup(&f);
  f.model.fail_at = 1;
  destroy_error = -EBUSY;
  assert(bcm2711_bsc_master_initialize(&f.master, &f.config) == -EIO);
  assert(f.master.identity == &f.master && !f.master.ready &&
         f.master.device.ops == NULL && f.master.sync_error == -EBUSY);
  f.model.fail_at = 0;
  destroy_error = 0;
  assert(bcm2711_bsc_master_uninitialize(&f.master) == 0);

  setup(&f);
  initialize(&f);
  unlock_error = -EIO;
  assert(I2C_TRANSFER(&f.master.device, &message, 1) == -EUCLEAN);
  assert(f.master.lock_fault && f.master.sync_error == -EIO && held == 1);
  operations = f.model.operations;
  unlock_error = 0; /* Removing the injection is not authorization to retry. */
  assert(I2C_TRANSFER(&f.master.device, &message, 1) == -EUCLEAN);
  assert(bcm2711_bsc_master_recover(&f.master) == -EUCLEAN);
  assert(bcm2711_bsc_master_uninitialize(&f.master) == -EUCLEAN);
  assert(f.model.operations == operations && held == 1);
  /* Simulated external OS/board reset discards the quarantined test object. */
  held = 0;
}

static void ceiling_master(void)
{
  struct master_fixture_s f;
  uint8_t bytes[4] = {1, 2, 3, 4};
  struct i2c_msg_s messages[] =
  {
    {.frequency = 123457, .addr = 0x50, .flags = I2C_M_NOSTOP,
     .buffer = bytes, .length = 1},
    {.frequency = 123457, .addr = 0x50, .flags = I2C_M_READ,
     .buffer = bytes + 1, .length = 3}
  };
  setup(&f);
  f.config.parent_hz = 500000000;
  assert(bcm2711_bsc_master_initialize_ceiling(&f.master, &f.config) == 0);
  assert(f.master.core.parent_is_ceiling && f.model.writes == 0);
  assert(I2C_TRANSFER(&f.master.device, messages, 2) == 0);
  assert(f.master.last.frequency_is_ceiling &&
         f.master.last.actual_frequency == 0 &&
         f.master.last.frequency_ceiling == 123457);
  assert(f.model.starts == 2 && f.model.stops == 1 &&
         f.model.repeated_starts == 1);
  finish(&f);

  setup(&f);
  f.config.parent_hz = 0;
  assert(bcm2711_bsc_master_initialize_ceiling(&f.master, &f.config) == -EINVAL);
  assert(f.master.identity == NULL && f.model.writes == 0);
}

int main(void)
{
  flags_and_scatter();
  input_and_allocation_errors();
  partial_receive();
  stop_groups_and_deadline();
  hardware_quarantine();
  synchronization_errors();
  ceiling_master();
  assert(held == 0 && live_allocations == 0);
  puts("BCM2711 OS I2C master: real core/MMIO, STOP/NOSTOP/NOSTART, scatter, "
       "partial RX, preflight, shared deadline, allocation and hardware/mutex "
       "quarantine passed.");
  return 0;
}
