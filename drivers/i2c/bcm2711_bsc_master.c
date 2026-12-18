/****************************************************************************
 * drivers/i2c/bcm2711_bsc_master.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/string.h"

#include "bcm2711_bsc_internal.h"
#include "bcm2711_bsc_master.h"

struct message_plan_s
{
  unsigned int first;
  unsigned int last;
  uint8_t *allocated;
  bool stop;
};

static bool valid(struct bcm2711_bsc_master_s *master)
{
  return master != NULL && master->identity == master && master->mutex_ready;
}

static int take(struct bcm2711_bsc_master_s *master)
{
  int ret;
  if (!valid(master))
    {
      return -ENODEV;
    }
  if (master->lock_fault)
    {
      return -EUCLEAN;
    }
  ret = nxmutex_timedlock(&master->mutex, master->mutex_timeout_ms);
  if (ret == 0 && master->lock_fault)
    {
      /* An earlier waiter can have observed the fault after entering the
       * mutex wait. Never admit it to the hardware after a failed unlock.
       */
      int unlock = nxmutex_unlock(&master->mutex);
      if (unlock < 0)
        {
          master->sync_error = unlock;
        }
      ret = -EUCLEAN;
    }
  return ret;
}

static int give(struct bcm2711_bsc_master_s *master, int error)
{
  int ret = nxmutex_unlock(&master->mutex);
  master->error = error;
  if (ret < 0)
    {
      master->sync_error = ret;
      master->lock_fault = true;
      return -EUCLEAN;
    }
  return error;
}

static int plan_messages(struct bcm2711_bsc_master_s *master,
                           const struct i2c_msg_s *messages, int count,
                           struct bcm2711_bsc_message_s *wire,
                           struct message_plan_s *plan, unsigned int *total)
{
  unsigned int n = 0;
  unsigned int start;
  unsigned int end;
  uint32_t divider;
  int i;
  int ret;
  if (messages == NULL || count <= 0)
    {
      return -EINVAL;
    }
  if ((unsigned int)count > BCM2711_BSC_MAX_MESSAGES)
    {
      return -E2BIG;
    }
  for (i = 0; i < count; i++)
    {
      const struct i2c_msg_s *msg = &messages[i];
      if ((msg->flags & ~(I2C_M_READ | I2C_M_NOSTOP | I2C_M_NOSTART)) != 0)
        {
          return -ENOTSUP;
        }
      if (msg->length <= 0 || msg->length > 65535 || msg->buffer == NULL)
        {
          return -EINVAL;
        }
      if ((msg->flags & I2C_M_NOSTART) != 0)
        {
          if (n == 0 || wire[n - 1].address != msg->addr ||
              wire[n - 1].read != ((msg->flags & I2C_M_READ) != 0) ||
              wire[n - 1].frequency != msg->frequency)
            {
              return -EINVAL;
            }
          if (wire[n - 1].length > 65535u - (size_t)msg->length)
            {
              return -E2BIG;
            }
          wire[n - 1].length += msg->length;
          plan[n - 1].last = i;
        }
      else
        {
          wire[n] = (struct bcm2711_bsc_message_s)
          {
            .address = msg->addr,
            .read = (msg->flags & I2C_M_READ) != 0,
            .buffer = msg->buffer,
            .length = msg->length,
            .frequency = msg->frequency
          };
          plan[n].first = i;
          plan[n].last = i;
          n++;
        }
      /* NOSTART implies continuation even when the previous descriptor did
       * not have NOSTOP. The final fragment decides the combined STOP.
       */
      plan[n - 1].stop = (msg->flags & I2C_M_NOSTOP) == 0;
    }
  if (!plan[n - 1].stop)
    {
      return -ENOTSUP; /* No bus ownership across separate API calls. */
    }
  for (start = 0; start < n; start = end + 1)
    {
      for (end = start; !plan[end].stop; end++)
        {
        }
      ret = bcm2711_bsc_validate(&master->core, &wire[start],
                                  end - start + 1, &divider);
      if (ret < 0)
        {
          return ret;
        }
    }
  *total = n;
  return 0;
}

static void release_buffers(struct message_plan_s *plan, unsigned int count)
{
  unsigned int i;
  for (i = 0; i < count; i++)
    {
      if (plan[i].allocated != NULL)
        {
          kmm_free(plan[i].allocated);
        }
    }
}

static int prepare_buffers(const struct i2c_msg_s *messages,
                             struct bcm2711_bsc_message_s *wire,
                             struct message_plan_s *plan, unsigned int count)
{
  unsigned int i;
  unsigned int j;
  for (i = 0; i < count; i++)
    {
      if (plan[i].first != plan[i].last)
        {
          size_t offset = 0;
          plan[i].allocated = kmm_malloc(wire[i].length);
          if (plan[i].allocated == NULL)
            {
              return -ENOMEM;
            }
          wire[i].buffer = plan[i].allocated;
          if (!wire[i].read)
            {
              for (j = plan[i].first; j <= plan[i].last; j++)
                {
                  memcpy(wire[i].buffer + offset, messages[j].buffer,
                           messages[j].length);
                  offset += messages[j].length;
                }
            }
        }
    }
  return 0;
}

static void scatter_read(const struct i2c_msg_s *messages,
                           const struct bcm2711_bsc_message_s *wire,
                           const struct message_plan_s *plan, size_t bytes)
{
  size_t offset = 0;
  unsigned int j;
  if (!wire->read || plan->allocated == NULL)
    {
      return;
    }
  for (j = plan->first; bytes != 0 && j <= plan->last; j++)
    {
      size_t take = (size_t)messages[j].length < bytes ?
                    (size_t)messages[j].length : bytes;
      memcpy(messages[j].buffer, wire->buffer + offset, take);
      offset += take;
      bytes -= take;
    }
}

static int master_transfer(struct i2c_master_s *device,
                             struct i2c_msg_s *messages, int count)
{
  struct bcm2711_bsc_master_s *master = (struct bcm2711_bsc_master_s *)device;
  struct bcm2711_bsc_message_s wire[BCM2711_BSC_MAX_MESSAGES];
  struct message_plan_s plan[BCM2711_BSC_MAX_MESSAGES] = { 0 };
  unsigned int total = 0;
  unsigned int start;
  unsigned int end;
  uint64_t began;
  int ret = take(master);
  if (ret < 0)
    {
      return ret;
    }
  if (!master->ready || master->core.fault)
    {
      return give(master, master->ready ? -EUCLEAN : -ENODEV);
    }
  memset(&master->last, 0, sizeof(master->last));
  master->completed_messages = 0;
  began = master->core.ops.now_us(master->core.ops.context);
  ret = plan_messages(master, messages, count, wire, plan, &total);
  if (ret == 0)
    {
      ret = prepare_buffers(messages, wire, plan, total);
    }
  for (start = 0; ret == 0 && start < total; start = end + 1)
    {
      uint64_t elapsed = master->core.ops.now_us(master->core.ops.context) -
                         began;
      if (elapsed >= master->timeout_us)
        {
          ret = -ETIMEDOUT;
          break;
        }
      for (end = start; !plan[end].stop; end++)
        {
        }
      ret = bcm2711_bsc_transfer(&master->core, &wire[start], end - start + 1,
                                  master->timeout_us - (unsigned int)elapsed,
                                  &master->last);
      scatter_read(messages, &wire[end], &plan[end], master->last.bytes);
      if (ret == 0)
        {
          master->completed_messages = plan[end].last + 1;
        }
    }
  /* The core is polled and never DMA-references these buffers after return,
   * including FAULT. Controller/pin/clock ownership is retained separately.
   */
  release_buffers(plan, total);
  return give(master, ret);
}

static int master_setup(struct i2c_master_s *device)
{
  struct bcm2711_bsc_master_s *master = (struct bcm2711_bsc_master_s *)device;
  int ret = take(master);
  if (ret == 0)
    {
      ret = give(master, !master->ready ? -ENODEV :
                          master->core.fault ? -EUCLEAN : 0);
    }
  return ret;
}

#ifdef CONFIG_I2C_RESET
static int master_reset(struct i2c_master_s *device)
{
  return valid((struct bcm2711_bsc_master_s *)device) ? -ENOTSUP : -ENODEV;
}
#endif

static int master_shutdown(struct i2c_master_s *device)
{
  return bcm2711_bsc_master_uninitialize((struct bcm2711_bsc_master_s *)device);
}

static const struct i2c_ops_s g_master_ops =
{
  .transfer = master_transfer,
#ifdef CONFIG_I2C_RESET
  .reset = master_reset,
#endif
  .setup = master_setup,
  .shutdown = master_shutdown
};

static int master_initialize(struct bcm2711_bsc_master_s *master,
                              const struct bcm2711_bsc_master_config_s *config,
                              bool ceiling)
{
  int ret;
  if (master == NULL || config == NULL || config->timeout_us == 0 ||
      config->timeout_us > 1000000 || config->mutex_timeout_ms == 0 ||
      config->mutex_timeout_ms > 1000)
    {
      return -EINVAL;
    }
  if (master->identity != NULL)
    {
      return -EBUSY;
    }
  ret = nxmutex_init(&master->mutex);
  if (ret < 0)
    {
      return ret;
    }
  master->identity = master;
  master->mutex_ready = true;
  master->timeout_us = config->timeout_us;
  master->mutex_timeout_ms = config->mutex_timeout_ms;
  ret = ceiling ?
        bcm2711_bsc_initialize_ceiling(&master->core, &config->ops,
                                       config->parent_hz, config->poll_limit) :
        bcm2711_bsc_initialize(&master->core, &config->ops,
                               config->parent_hz, config->poll_limit);
  if (ret < 0)
    {
      master->error = ret;
      master->sync_error = nxmutex_destroy(&master->mutex);
      if (master->sync_error == 0)
        {
          memset(master, 0, sizeof(*master));
        }
      return ret;
    }
  master->ready = true;
  master->device.ops = &g_master_ops;
  return 0;
}

int bcm2711_bsc_master_initialize(struct bcm2711_bsc_master_s *master,
                                  const struct bcm2711_bsc_master_config_s *config)
{
  return master_initialize(master, config, false);
}

int bcm2711_bsc_master_initialize_ceiling(
  struct bcm2711_bsc_master_s *master,
  const struct bcm2711_bsc_master_config_s *config)
{
  return master_initialize(master, config, true);
}

int bcm2711_bsc_master_uninitialize(struct bcm2711_bsc_master_s *master)
{
  int ret = take(master);
  if (ret < 0)
    {
      return ret;
    }
  ret = master->core.identity == NULL ? 0 :
        bcm2711_bsc_uninitialize(&master->core);
  if (ret == 0)
    {
      master->ready = false;
    }
  ret = give(master, ret);
  if (ret == 0)
    {
      ret = nxmutex_destroy(&master->mutex);
      if (ret == 0)
        {
          memset(master, 0, sizeof(*master));
        }
      else
        {
          master->sync_error = ret;
        }
    }
  return ret;
}

int bcm2711_bsc_master_recover(struct bcm2711_bsc_master_s *master)
{
  int ret = take(master);
  if (ret == 0)
    {
      ret = give(master, master->ready ?
                          bcm2711_bsc_recover(&master->core) : -ENODEV);
    }
  return ret;
}
