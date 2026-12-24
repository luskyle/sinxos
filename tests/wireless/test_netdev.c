/****************************************************************************
 * tests/wireless/test_netdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Worker/netdev/station contract model, not an RF or IP-stack simulation.
 * Uses the real station controller; models work dequeue-before-call, async
 * netdev requests, callback borrowing, credits and BSP ownership recovery.
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "sinxos/libs/net/netdev.h"
#include "sinxos/libs/wqueue.h"
#include "drivers/wireless/bcmf_netdev.h"

struct kwork_wqueue_s { unsigned int id; };
static struct kwork_wqueue_s queue;
static struct work_s *job;
static struct work_s *wake_job;
static struct net_driver_s *device;
static struct bcmf_sdpcm_s session;
static struct bcmf_sdio_bus_s bus;
static struct sdhci_sdio_host_s host;
static uint8_t mask[16];
static const uint8_t mac[6] = { 2, 0x12, 0x34, 0x56, 0x78, 0x9a };
static int marker;
static bool locked;
static bool in_worker;
static bool carrier;
static bool resources;
static bool radio_up;
static bool joining;
static bool create_error;
static int register_error;
static int free_error;
static int queue_error;
static int close_error;
static int open_error;
static int lock_error;
static int send_error;
static int join_error;
static unsigned int opens;
static unsigned int closes;
static unsigned int feeds;
static unsigned int creates;
static unsigned int frees;
static unsigned int credits;
static unsigned int sends;
static uint8_t sent_ids[128];
static unsigned int ipv4_calls;
static unsigned int arp_calls;
static bool reply;
static bool cancel_join;
static bool request_restart;
static bool irq_pending;
static bool irq_drained;
static bool irq_can_clear;
static int irq_ack_error;
static int irq_pending_error;
static int irq_rearm_error;
static unsigned int irq_pending_calls;
static unsigned int irq_ack_calls;
static unsigned int irq_rearm_calls;
static unsigned int upper_head;
static unsigned int upper_count;
static uint8_t upper_ids[128];
static unsigned int fifo_head;
static unsigned int fifo_count;
static unsigned int fifo_type[128];
static uint8_t fifo_id[128];

static uint32_t u32(const uint8_t *p)
{
  return p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int net_lock(void)
{
  assert(!locked);
  if (lock_error)
    {
      lock_error--;
      return -EINTR;
    }
  locked = true;
  return 0;
}

void net_unlock(void)
{
  assert(locked);
  locked = false;
}

irqstate_t enter_critical_section(void) { return 0; }
void leave_critical_section(irqstate_t flags) { assert(flags == 0); }

struct kwork_wqueue_s *work_queue_create(const char *name, int priority,
                                         void *stack_addr, int stack_size,
                                         int nthreads)
{
  assert(!locked && strcmp(name, "bcmf") == 0 && priority == 96);
  assert(stack_addr == NULL && stack_size >= 8192 && nthreads == 1);
  creates++;
  return create_error ? NULL : &queue;
}

int work_queue_free(struct kwork_wqueue_s *q)
{
  assert(!locked && !in_worker && q == &queue && job == NULL &&
         wake_job == NULL);
  frees++;
  return free_error;
}

int work_queue_wq(struct kwork_wqueue_s *q, struct work_s *work,
                   worker_t worker, void *arg, unsigned long delay)
{
  assert(q == &queue && worker != NULL && arg != NULL);
  if (queue_error) return queue_error;
  assert(delay <= 10);
  if (job == work) job = NULL;
  if (wake_job == work) wake_job = NULL;
  assert(work_available(work) || job == NULL);
  work->worker = worker;
  work->arg = arg;
  if (wake_job == NULL)
    {
      wake_job = work;
    }
  else
    {
      assert(job == NULL);
      job = work;
    }
  return 0;
}

int work_cancel_sync_wq(struct kwork_wqueue_s *q, struct work_s *work)
{
  assert(!locked && !in_worker && q == &queue);
  if (job == work)
    {
      job = NULL;
    }
  else if (wake_job == work)
    {
      wake_job = NULL;
    }
  else
    {
      return -ENOENT;
    }
  work->worker = NULL;
  return 0;
}

static void run_one(void)
{
  struct work_s *work = job != NULL ? job : wake_job;
  worker_t callback;
  void *arg;

  assert(work != NULL && !in_worker && !locked);
  callback = work->worker;
  arg = work->arg;
  if (work == job) job = NULL;
  else wake_job = NULL;
  work->worker = NULL; /* The real worker marks dequeued before calling. */
  in_worker = true;
  callback(arg);
  in_worker = false;
}

static bool work_pending(void)
{
  return job != NULL || wake_job != NULL;
}

int netdev_register(struct net_driver_s *dev, int type)
{
  assert(type == NET_LL_IEEE80211 && !locked && device == NULL);
  if (register_error) return register_error;
  device = dev;
  return 0;
}

int netdev_unregister(struct net_driver_s *dev)
{
  assert(!locked && dev == device && !resources && !carrier);
  device = NULL;
  return 0;
}

void netdev_carrier_on(struct net_driver_s *dev)
{
  assert(locked && dev == device && resources && radio_up);
  carrier = true;
}

void netdev_carrier_off(struct net_driver_s *dev)
{
  assert(locked && dev == device);
  carrier = false;
}

int ipv4_input(struct net_driver_s *dev)
{
  assert(locked && dev == device && dev->d_len >= 15);
  ipv4_calls++;
  if (!reply) dev->d_len = 0;
  else dev->d_buf[14] |= 0x80;
  return 0;
}

void arp_input(struct net_driver_s *dev)
{
  assert(locked && dev == device && dev->d_len >= 15);
  arp_calls++;
  if (!reply) dev->d_len = 0;
  else dev->d_buf[14] |= 0x80;
}

int devif_poll(struct net_driver_s *dev, int (*callback)(struct net_driver_s *))
{
  assert(locked && dev == device && callback != NULL);
  while (upper_count != 0)
    {
      memset(dev->d_buf, 0, 60);
      dev->d_buf[12] = 8;
      dev->d_buf[14] = upper_ids[upper_head++];
      upper_count--;
      dev->d_len = 60;
      if (callback(dev) != 0) break;
    }
  return 0;
}

static int ask(bool up)
{
  int ret;
  assert(net_lock() == 0);
  ret = up ? device->d_ifup(device) : device->d_ifdown(device);
  net_unlock();
  return ret;
}

static int feed(void *context)
{
  assert(context == &marker && !locked && in_worker);
  feeds++;
  return 0;
}

static void delay(void *context, unsigned int us)
{
  assert(context == &marker && us == 10000 && !locked);
}

static int board_open(void *context, struct bcmf_sdpcm_s **s, uint8_t result[6])
{
  assert(context == &marker && in_worker && !locked && !resources);
  resources = true; /* An error can still leave partially acquired state. */
  opens++;
  memset(&session, 0, sizeof(session));
  memset(&bus, 0, sizeof(bus));
  memset(&host, 0, sizeof(host));
  session.bus = &bus;
  session.ops.keepalive = feed;
  session.ops.context = &marker;
  bus.host = &host;
  bus.active = true;
  host.ops.delay_us = delay;
  host.ops.context = &marker;
  memset(mask, 0x5a, sizeof(mask));
  *s = &session;
  memcpy(result, mac, 6);
  if (request_restart)
    {
      request_restart = false;
      assert(ask(false) == 0 && ask(true) == 0);
    }
  return open_error;
}

static int board_close(void *context)
{
  assert(context == &marker && in_worker && !locked && resources);
  closes++;
  if (close_error) return close_error;
  resources = false;
  radio_up = joining = false;
  return 0;
}

static int board_irq_pending(void *context, bool *pending)
{
  assert(context == &marker && in_worker && resources && !locked);
  irq_pending_calls++;
  *pending = irq_pending;
  return irq_pending_error != 0 && irq_pending ? irq_pending_error : 0;
}

static int board_irq_ack(void *context)
{
  assert(context == &marker && in_worker && resources && !locked);
  irq_ack_calls++;
  if (irq_ack_error != 0)
    {
      return irq_ack_error;
    }
  assert(irq_can_clear && fifo_count == 0);
  irq_pending = false;
  irq_drained = true;
  return 0;
}

static int board_irq_rearm(void *context)
{
  assert(context == &marker && in_worker && resources && !locked);
  irq_rearm_calls++;
  return irq_rearm_error;
}

int bcmf_sdpcm_set_receive(struct bcmf_sdpcm_s *s,
                           const struct bcmf_sdpcm_rx_ops_s *receive)
{
  assert(s == &session && !locked && in_worker);
  if (s->busy) return -EBUSY;
  s->receive = *receive;
  return 0;
}

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *s, const char *name, void *output,
                    size_t capacity, size_t *length)
{
  int ret;
  assert(s == &session && !locked && in_worker && strcmp(name, "event_msgs") == 0);
  if (s->failed) return -EINVAL;
  ret = s->ops.keepalive(s->ops.context);
  if (ret < 0) return ret;
  assert(capacity == 32);
  memset(output, 0, capacity);
  memcpy(output, mask, 16);
  *length = capacity;
  return 0;
}

int bcmf_cdc_setvar(struct bcmf_sdpcm_s *s, const char *name,
                    const void *input, size_t length)
{
  int ret;
  assert(s == &session && !locked && in_worker);
  if (s->failed) return -EINVAL;
  ret = s->ops.keepalive(s->ops.context);
  if (ret < 0) return ret;
  if (strcmp(name, "event_msgs") == 0)
    {
      assert(length == 16);
      memcpy(mask, input, length);
    }
  else
    {
      assert(strcmp(name, "wpa_auth") == 0 || strcmp(name, "sup_wpa") == 0);
      assert(length == 4 && u32(input) == 0);
    }
  return 0;
}

int bcmf_cdc_ioctl(struct bcmf_sdpcm_s *s, uint32_t command, bool set,
                   const void *input, size_t input_length,
                   void *output, size_t capacity, size_t *length)
{
  int ret;
  assert(s == &session && !locked && in_worker);
  if (s->failed) return -EINVAL;
  ret = s->ops.keepalive(s->ops.context);
  if (ret < 0) return ret;
  if (command == 20 || command == 22 || command == 134)
    {
      assert(set && input_length == 4 && u32(input) == (command == 20 ? 1u : 0u));
    }
  else if (command == 2 || command == 3 || command == 52)
    {
      assert(set && input == NULL && input_length == 0);
      if (command == 2) radio_up = true;
      if (command == 3) radio_up = false;
    }
  else if (command == 26)
    {
      assert(set && input_length == 48 && u32(input) == 3);
      assert(memcmp((const uint8_t *)input + 4, "lab", 3) == 0);
      joining = true;
    }
  else if (command == 23)
    {
      assert(!set && capacity == 32);
      memset(output, 0, capacity);
      memcpy(output, mac, 6);
      *length = 32;
    }
  else
    {
      assert(command == 25 && !set && capacity == 64);
      memset(output, 0, capacity);
      ((uint8_t *)output)[0] = 3;
      memcpy((uint8_t *)output + 4, "lab", 3);
      *length = 36;
    }
  return 0;
}

int bcmf_sdpcm_send_data(struct bcmf_sdpcm_s *s, const void *frame,
                         size_t length, unsigned int priority)
{
  assert(s == &session && !locked && in_worker && !s->busy && radio_up);
  assert(length >= 14 && length <= 1518 && priority == 0);
  if (send_error) return send_error;
  if (credits == 0) return -EAGAIN;
  credits--;
  assert(sends < sizeof(sent_ids));
  sent_ids[sends++] = ((const uint8_t *)frame)[14];
  return 0;
}

int bcmf_sdpcm_poll(struct bcmf_sdpcm_s *s)
{
  struct bcmf_event_s event = { .version = 2, .code = 16, .flags = 1 };
  uint8_t frame[1600] = { 0 };
  struct bcmf_bdc_view_s view = { .frame = frame, .length = 60 };
  unsigned int type;
  int ret;

  assert(s == &session && !locked && in_worker && !s->busy);
  if (joining)
    {
      if (cancel_join)
        {
          cancel_join = false;
          assert(ask(false) == 0);
          return -EAGAIN;
        }
      joining = false;
      if (join_error) event.code = 0, event.status = 3;
      s->busy = true;
      ret = s->receive.event(s->receive.context, &event);
      s->busy = false;
      return ret;
    }
  if (fifo_count == 0) return -EAGAIN;
  type = fifo_type[fifo_head];
  frame[12] = type == 4 ? 0x88 : 8;
  frame[13] = type == 2 ? 6 : 0;
  frame[14] = fifo_id[fifo_head++];
  fifo_count--;
  if (type == 5) return -EPROTO; /* Consumed bad body, valid transport. */
  if (type == 6) { s->failed = true; return -EIO; }
  if (type == 7) { credits++; return 0; }
  if (type == 8) view.length = 1600;
  s->busy = true;
  if (type == 3)
    {
      event.flags = 0;
      ret = s->receive.event(s->receive.context, &event);
    }
  else
    {
      ret = s->receive.data(s->receive.context, &view);
    }
  s->busy = false;
  return ret;
}

static void inject(unsigned int type, uint8_t id)
{
  unsigned int index = fifo_head + fifo_count;
  assert(index < 128);
  fifo_type[index] = type;
  fifo_id[index] = id;
  fifo_count++;
}

static void upper(uint8_t id)
{
  assert(upper_head + upper_count < 128);
  upper_ids[upper_head + upper_count++] = id;
}

static struct bcmf_netdev_config_s configuration(void)
{
  struct bcmf_netdev_config_s config = { 0 };
  memcpy(config.station.ssid, "lab", 3);
  config.station.ssid_length = 3;
  config.open = board_open;
  config.close = board_close;
  config.irq.pending = board_irq_pending;
  config.irq.ack = board_irq_ack;
  config.irq.rearm = board_irq_rearm;
  config.irq.context = &marker;
  config.context = &marker;
  return config;
}

static struct bcmf_netdev_stats_s stats(void)
{
  struct bcmf_netdev_stats_s result;
  assert(bcmf_netdev_statistics(&result) == 0);
  return result;
}

static void seed(void)
{
  assert(device == NULL && job == NULL && wake_job == NULL &&
         !resources && !locked);
  create_error = false;
  register_error = free_error = queue_error = close_error = open_error = 0;
  lock_error = send_error = join_error = 0;
  opens = closes = feeds = sends = ipv4_calls = arp_calls = 0;
  upper_head = upper_count = fifo_head = fifo_count = 0;
  credits = 128;
  reply = cancel_join = request_restart = carrier = radio_up = joining = false;
  irq_pending = irq_drained = false;
  irq_can_clear = true;
  irq_ack_error = irq_pending_error = irq_rearm_error = 0;
  irq_pending_calls = irq_ack_calls = irq_rearm_calls = 0;
}

static void registered(void)
{
  struct bcmf_netdev_config_s config = configuration();
  struct net_driver_s *result = NULL;
  assert(bcmf_netdev_register(&config, &result) == 0 && result == device);
  assert(stats().state == BCMF_NETDEV_DOWN && stats().closed);
}

static void up(void)
{
  registered();
  assert(ask(true) == 0 && opens == 0 && !carrier);
  run_one();
  assert(stats().state == BCMF_NETDEV_UP && carrier && resources);
  assert(opens == 1 && memcmp(device->d_mac.ether.ether_addr_octet, mac, 6) == 0);
}

static void finish(void)
{
  assert(ask(false) == 0 && !carrier);
  while (job != NULL || wake_job != NULL)
    {
      run_one();
    }
  assert(stats().state == BCMF_NETDEV_DOWN && stats().closed && !resources);
  assert(bcmf_netdev_unregister() == 0 && device == NULL && job == NULL &&
         wake_job == NULL);
}

static void test_lifecycle(void)
{
  seed();
  up();
  assert(bcmf_netdev_unregister() == -EBUSY);
  finish();
  assert(closes == 1 && feeds > 0);

  seed();
  registered();
  request_restart = true;
  assert(ask(true) == 0);
  run_one();
  assert(opens == 1 && closes == 1 && stats().closed && work_pending());
  run_one();
  assert(opens == 2 && stats().state == BCMF_NETDEV_UP);
  finish();

  seed();
  registered();
  cancel_join = true;
  assert(ask(true) == 0);
  run_one();
  assert(stats().state == BCMF_NETDEV_DOWN && stats().fault == 0);
  assert(stats().closed && mask[0] == 0x5a && closes == 1);
  assert(bcmf_netdev_unregister() == 0);
}

static void test_network_and_credits(void)
{
  seed();
  up();
  assert(irq_rearm_calls == 0);
  credits = 0;
  upper(1); upper(2);
  run_one();
  assert(stats().tx_pending == 2 && sends == 0 && stats().tx_backpressure > 0);
  inject(7, 0);
  run_one();
  assert(sends == 1 && sent_ids[0] == 1 && stats().tx_pending == 1);
  inject(7, 0);
  run_one();
  assert(sends == 2 && sent_ids[1] == 2 && stats().tx_pending == 0);
  credits = 128;
  reply = true;
  inject(1, 3); inject(2, 4); inject(4, 5); inject(5, 0); inject(8, 0);
  run_one();
  assert(ipv4_calls == 1 && arp_calls == 1);
  assert(sends == 4 && sent_ids[2] == 0x83 && sent_ids[3] == 0x84);
  assert(stats().fault == 0 && stats().rx_dropped == 3);
  finish();

  seed();
  up();
  credits = 0;
  for (uint8_t i = 0; i < 20; i++) upper(i);
  run_one();
  assert(stats().tx_pending == 6 && upper_count == 14);
  credits = 128;
  run_one();
  assert(sends == 6 && stats().tx_pending == 0);
  for (unsigned int i = 0; i < 5 && upper_count != 0; i++) run_one();
  run_one();
  assert(sends == 20);
  for (unsigned int i = 0; i < 20; i++) assert(sent_ids[i] == i);
  finish();

  seed();
  up();
  for (unsigned int i = 0; i < 40; i++) inject(1, i);
  run_one();
  assert(fifo_count != 0 && work_pending());
  run_one();
  assert(fifo_count == 0 && ipv4_calls == 40);
  finish();
}

static void test_generations_and_failures(void)
{
  seed();
  up();
  credits = 0;
  upper(9);
  run_one();
  assert(stats().tx_pending == 1);
  assert(ask(false) == 0 && ask(true) == 0);
  credits = 128;
  upper(10);
  run_one();
  assert(opens == 2 && closes == 1 && stats().tx_dropped == 1);
  assert(sends == 1 && sent_ids[0] == 10);
  finish();

  for (unsigned int failure = 0; failure < 5; failure++)
    {
      seed();
      registered();
      if (failure == 0) open_error = -EIO;
      if (failure == 1) join_error = 1;
      assert(ask(true) == 0);
      if (failure == 2) lock_error = 1; /* Fail worker finalization, not ioctl. */
      run_one();
      if (failure >= 3)
        {
          assert(stats().state == BCMF_NETDEV_UP);
          if (failure == 3) inject(6, 0);
          else inject(3, 0);
          run_one();
        }
      assert(stats().state == BCMF_NETDEV_DOWN && stats().fault != 0);
      assert(stats().closed && !resources && !carrier && closes == 1);
      assert(bcmf_netdev_unregister() == 0);
    }

  seed();
  up();
  send_error = -EMSGSIZE;
  upper(1);
  run_one();
  assert(stats().state == BCMF_NETDEV_DOWN && stats().fault == -EMSGSIZE);
  assert(stats().tx_dropped == 1 && sends == 0 && closes == 1);
  assert(bcmf_netdev_unregister() == 0);

  seed();
  up();
  queue_error = -EIO;
  run_one();
  assert(stats().state == BCMF_NETDEV_DOWN && stats().queue_errors == 1);
  assert(stats().closed && closes == 1);
  queue_error = 0;
  assert(bcmf_netdev_unregister() == 0);
}

static void test_interrupt_service(void)
{
  seed();
  up();
  irq_pending = true;
  run_one();
  assert(irq_pending_calls == 2 && irq_ack_calls == 1 && irq_drained);
  assert(irq_rearm_calls == 0);
  assert(stats().interrupt_polls == 2 && stats().interrupt_pending == 1 &&
         stats().interrupt_acks == 1 && stats().fault == 0);
  finish();

  seed();
  up();
  irq_pending = true;
  irq_ack_error = -EIO;
  run_one();
  assert(irq_ack_calls == 1 && stats().fault == -EIO &&
         stats().state == BCMF_NETDEV_DOWN && closes == 1);
  irq_ack_error = 0;
  assert(bcmf_netdev_unregister() == 0);

  seed();
  up();
  assert(bcmf_netdev_notify() == 0);
  run_one();
  run_one();
  assert(irq_pending_calls == 2 && irq_rearm_calls == 1 &&
         irq_ack_calls == 0 && stats().fault == 0);
  finish();

  seed();
  up();
  assert(bcmf_netdev_notify() == 0);
  irq_rearm_error = -EIO;
  run_one();
  run_one();
  assert(irq_rearm_calls == 1 && stats().fault == -EIO &&
         stats().state == BCMF_NETDEV_DOWN && closes == 1);
  irq_rearm_error = 0;
  assert(bcmf_netdev_unregister() == 0);

  seed();
  up();
  irq_pending = true;
  irq_pending_error = -EIO;
  run_one();
  assert(irq_pending_calls == 2 && irq_ack_calls == 0 &&
         stats().fault == -EIO && stats().state == BCMF_NETDEV_DOWN &&
         closes == 1);
  irq_pending_error = 0;
  assert(bcmf_netdev_unregister() == 0);

  seed();
  up();
  assert(bcmf_netdev_notify() == 0);
  assert(wake_job != NULL && stats().interrupt_wakes == 0);
  assert(bcmf_netdev_notify() == 0);
  assert(wake_job != NULL);
  run_one();
  assert(work_pending());
  run_one();
  assert(stats().interrupt_wakes == 1);
  finish();

  seed();
  up();
  assert(bcmf_netdev_notify() == 0);
  assert(work_pending());
  assert(ask(false) == 0);
  while (work_pending()) run_one();
  assert(stats().state == BCMF_NETDEV_DOWN && stats().closed);
  assert(bcmf_netdev_unregister() == 0);

  seed();
  up();
  queue_error = -EIO;
  assert(bcmf_netdev_notify() == -EIO);
  assert(stats().queue_errors == 1 && stats().state == BCMF_NETDEV_UP);
  queue_error = 0;
  finish();
}

static void test_registration(void)
{
  struct bcmf_netdev_config_s config;
  struct net_driver_s *result = (void *)1;

  seed();
  config = configuration();
  config.station.ssid_length = 0;
  assert(bcmf_netdev_register(&config, &result) == -EINVAL && result == (void *)1);
  config = configuration();
  config.irq.ack = NULL;
  assert(bcmf_netdev_register(&config, &result) == -EINVAL);
  config = configuration();
  config.irq.context = NULL;
  assert(bcmf_netdev_register(&config, &result) == -EINVAL);
  config = configuration();
  config.irq.rearm = NULL;
  assert(bcmf_netdev_register(&config, &result) == 0);
  assert(bcmf_netdev_unregister() == 0);
  config = configuration();
  create_error = true;
  assert(bcmf_netdev_register(&config, &result) == -ENOMEM);
  create_error = false;
  register_error = -EIO;
  assert(bcmf_netdev_register(&config, &result) == -EIO);
  register_error = 0;
  registered();
  assert(bcmf_netdev_register(&config, &result) == -EALREADY);
  queue_error = -EIO;
  assert(ask(true) == -EIO && !resources && stats().closed);
  queue_error = 0;
  assert(bcmf_netdev_unregister() == 0);
}

static void test_quarantine(void)
{
  seed();
  up();
  close_error = -EIO;
  assert(ask(false) == 0);
  lock_error = 1; /* Retry carrier-off, never the failed BSP close. */
  run_one();
  assert(stats().state == BCMF_NETDEV_FAULT && !stats().closed);
  assert(resources && closes == 1 && work_pending());
  run_one();
  assert(closes == 1 && !work_pending() &&
         stats().state == BCMF_NETDEV_FAULT);
  assert(ask(true) == -EUCLEAN && bcmf_netdev_unregister() == -EBUSY);
}

int main(void)
{
  test_registration();
  test_lifecycle();
  test_network_and_credits();
  test_generations_and_failures();
  test_interrupt_service();
  test_quarantine(); /* Deliberately retains all quarantined objects. */
  puts("WLAN worker, station, RX/TX credits, generations and closure tests passed");
  return 0;
}
