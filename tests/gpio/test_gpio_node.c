/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "bsp/arm64/raspi4b/src/raspi4b_gpio_node.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

struct vfs_node
{
  bool named;
  char path[32];
  const struct file_operations *ops;
  unsigned int mode;
  void *priv;
  struct inode inode;
  unsigned int crefs;
};

static struct vfs_node g_nodes[128];
static unsigned int g_node_count;
static int g_register_error;
static int g_unregister_error;
static unsigned int g_register_calls;
static unsigned int g_unregister_calls;
static unsigned int g_live_allocations;
static unsigned int g_total_allocations;
static unsigned int g_total_frees;
static int g_fail_allocation;
static int g_fail_mutex_init;
static int g_fail_mutex_lock;
static int g_fail_mutex_unlock;
static int g_fail_mutex_destroy;
static atomic_int g_blocked_lockers;
static atomic_uintptr_t g_last_mutex;
static char g_order[16];
static size_t g_order_size;

static struct vfs_node *find_node(const char *path)
{
  for (unsigned int i = 0; i < g_node_count; i++)
    {
      if (g_nodes[i].named && strcmp(g_nodes[i].path, path) == 0)
        {
          return &g_nodes[i];
        }
    }
  return NULL;
}

static unsigned int named_nodes(void)
{
  unsigned int count = 0;
  for (unsigned int i = 0; i < g_node_count; i++)
    {
      if (g_nodes[i].named)
        {
          count++;
        }
    }
  return count;
}

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  g_register_calls++;
  assert(path != NULL && ops != NULL);
  if (g_register_error != 0)
    {
      int ret = g_register_error;
      g_register_error = 0;
      return ret;
    }
  if (find_node(path) != NULL)
    {
      return -EEXIST;
    }
  assert(g_node_count < ARRAY_SIZE(g_nodes));
  struct vfs_node *node = &g_nodes[g_node_count++];
  memset(node, 0, sizeof(*node));
  node->named = true;
  strcpy(node->path, path);
  node->ops = ops;
  node->mode = mode;
  node->priv = priv;
  node->inode.i_private = priv;
  return 0;
}

int unregister_driver(const char *path)
{
  if (g_order_size + 1 < sizeof(g_order))
    {
      g_order[g_order_size++] = 'U';
      g_order[g_order_size] = 0;
    }
  g_unregister_calls++;
  struct vfs_node *node = find_node(path);
  if (node == NULL)
    {
      return -ENOENT;
    }
  if (g_unregister_error != 0)
    {
      int ret = g_unregister_error;
      g_unregister_error = 0;
      return ret;
    }
  int unlink_ret = -ENXIO;
  if (node->ops->unlink != NULL)
    {
      unlink_ret = node->ops->unlink(&node->inode);
    }
  node->named = false;
  if (unlink_ret >= 0)
    {
      /* nx_unlink treats inode_remove() returning -EBUSY as success. */
      return 0;
    }
  /* unregister_driver() falls back to inode_remove() after nx_unlink fails. */
  return node->crefs == 0 ? 0 : -EBUSY;
}

irqstate_t spin_lock_irqsave(volatile spinlock_t *lock)
{
  int ret = pthread_mutex_lock((spinlock_t *)lock);
  assert(ret == 0);
  return 0;
}

void spin_unlock_irqrestore(volatile spinlock_t *lock, irqstate_t flags)
{
  (void)flags;
  int ret = pthread_mutex_unlock((spinlock_t *)lock);
  assert(ret == 0);
}

int nxmutex_init(mutex_t *mutex)
{
  if (g_fail_mutex_init)
    {
      g_fail_mutex_init = 0;
      return -EIO;
    }
  int ret = pthread_mutex_init(&mutex->mutex, NULL);
  assert(ret == 0);
  mutex->initialized = true;
  return 0;
}

int nxmutex_lock(mutex_t *mutex)
{
  assert(mutex->initialized);
  if (g_fail_mutex_lock)
    {
      g_fail_mutex_lock = 0;
      return -EIO;
    }
  int ret = pthread_mutex_trylock(&mutex->mutex);
  if (ret == EBUSY)
    {
      atomic_fetch_add(&g_blocked_lockers, 1);
      ret = pthread_mutex_lock(&mutex->mutex);
      atomic_fetch_sub(&g_blocked_lockers, 1);
    }
  assert(ret == 0);
  atomic_store(&g_last_mutex, (uintptr_t)mutex);
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(mutex->initialized);
  if (g_fail_mutex_unlock)
    {
      g_fail_mutex_unlock = 0;
      return -EIO;
    }
  int ret = pthread_mutex_unlock(&mutex->mutex);
  assert(ret == 0);
  if (atomic_load(&g_last_mutex) == (uintptr_t)mutex)
    {
      atomic_store(&g_last_mutex, 0);
    }
  return 0;
}

int nxmutex_destroy(mutex_t *mutex)
{
  assert(mutex->initialized);
  if (g_fail_mutex_destroy)
    {
      g_fail_mutex_destroy = 0;
      return -EIO;
    }
  int ret = pthread_mutex_destroy(&mutex->mutex);
  if (ret == EBUSY)
    {
      /* nxsem_destroy() releases holders and always succeeds for a mutex. */
      assert(pthread_mutex_unlock(&mutex->mutex) == 0);
      ret = pthread_mutex_destroy(&mutex->mutex);
    }
  assert(ret == 0);
  if (atomic_load(&g_last_mutex) == (uintptr_t)mutex)
    {
      atomic_store(&g_last_mutex, 0);
    }
  mutex->initialized = false;
  return 0;
}

void *kmm_zalloc(size_t size)
{
  assert(size > 0 && size <= 65535);
  if (g_fail_allocation)
    {
      g_fail_allocation = 0;
      return NULL;
    }
  void *memory = calloc(1, size);
  assert(memory != NULL);
  g_live_allocations++;
  g_total_allocations++;
  return memory;
}

void *kmm_malloc(size_t size)
{
  return kmm_zalloc(size);
}

void kmm_free(void *pointer)
{
  assert(pointer != NULL && g_live_allocations != 0);
  g_live_allocations--;
  g_total_frees++;
  free(pointer);
}

static struct bcm2711_pinctrl_s g_controller;
static struct bcm2711_pin_state_s g_original;
static struct bcm2711_pin_config_s g_last_desired;
static int g_enable_result;
static int g_controller_result;
static int g_read_result;
static int g_acquire_result;
static int g_apply_result;
static int g_check_result;
static int g_output_result;
static int g_restore_result;
static int g_release_result;
static int g_read_line_result;
static unsigned int g_enable_calls;
static unsigned int g_controller_calls;
static unsigned int g_read_pin_calls;
static unsigned int g_acquire_calls;
static unsigned int g_apply_calls;
static unsigned int g_check_calls;
static unsigned int g_output_calls;
static unsigned int g_restore_calls;
static unsigned int g_release_calls;
static unsigned int g_read_line_calls;
static bool g_level;

static void append_order(char value)
{
  if (g_order_size + 1 < sizeof(g_order))
    {
      g_order[g_order_size++] = value;
      g_order[g_order_size] = 0;
    }
}

int raspi4b_pinctrl_enable_writes(void)
{
  g_enable_calls++;
  return g_enable_result;
}

int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **controller)
{
  g_controller_calls++;
  if (g_controller_result < 0)
    {
      return g_controller_result;
    }
  *controller = &g_controller;
  return 0;
}

int raspi4b_pinctrl_read(unsigned int pin,
                         struct bcm2711_pin_state_s *state)
{
  g_read_pin_calls++;
  if (g_read_result < 0)
    {
      return g_read_result;
    }
  assert(pin == 2u || pin == 3u || pin == 4u);
  *state = g_original;
  return 0;
}

int bcm2711_pinctrl_acquire(struct bcm2711_pinctrl_s *controller,
                            struct bcm2711_pin_lease_s *lease,
                            const struct bcm2711_pin_config_s *expected,
                            unsigned int count)
{
  assert(controller == &g_controller && lease != NULL && expected != NULL &&
         count == 1u);
  g_acquire_calls++;
  if (g_acquire_result < 0)
    {
      return g_acquire_result;
    }
  assert(lease->active == false && lease->controller == NULL);
  lease->controller = controller;
  lease->mask = UINT64_C(1) << expected->pin;
  lease->count = 1u;
  lease->active = true;
  lease->original[0] = expected[0];
  lease->current[0] = expected[0].state;
  return 0;
}

int bcm2711_pinctrl_apply(struct bcm2711_pin_lease_s *lease,
                          const struct bcm2711_pin_config_s *desired,
                          unsigned int count)
{
  assert(lease != NULL && lease->active && desired != NULL && count == 1u);
  g_apply_calls++;
  if (g_apply_result < 0)
    {
      lease->fault = true;
      return g_apply_result;
    }
  if (desired[0].state.function == BCM2711_PIN_OUTPUT &&
      (!lease->original[0].state.latch_known ||
       !desired[0].state.latch_known))
    {
      return -EINVAL;
    }
  struct bcm2711_pin_state_s state = desired[0].state;
  state.latch_known = lease->original[0].state.latch_known;
  if (state.function != BCM2711_PIN_OUTPUT)
    {
      state.latch_value = lease->current[0].latch_value;
    }
  lease->current[0] = state;
  lease->fault = false;
  g_last_desired = desired[0];
  return 0;
}

int bcm2711_pinctrl_check(struct bcm2711_pin_lease_s *lease)
{
  assert(lease != NULL && lease->active);
  g_check_calls++;
  return g_check_result;
}

int bcm2711_pinctrl_output(struct bcm2711_pin_lease_s *lease,
                           unsigned int pin, bool value)
{
  assert(lease != NULL && lease->active && pin == lease->original[0].pin);
  g_output_calls++;
  if (g_output_result < 0)
    {
      lease->fault = g_output_result == -EUCLEAN;
      return g_output_result;
    }
  if (lease->current[0].function != BCM2711_PIN_OUTPUT)
    {
      return -EPERM;
    }
  lease->current[0].latch_value = value;
  return 0;
}

int bcm2711_pinctrl_restore(struct bcm2711_pin_lease_s *lease)
{
  assert(lease != NULL && lease->active);
  append_order('R');
  g_restore_calls++;
  if (g_restore_result < 0)
    {
      lease->fault = true;
      return g_restore_result;
    }
  lease->current[0] = lease->original[0].state;
  lease->fault = false;
  return 0;
}

int bcm2711_pinctrl_release(struct bcm2711_pin_lease_s *lease)
{
  assert(lease != NULL && lease->active && !lease->fault);
  append_order('L');
  g_release_calls++;
  if (g_release_result < 0)
    {
      lease->fault = true;
      return g_release_result;
    }
  assert(lease->current[0].function == lease->original[0].state.function &&
         lease->current[0].pull == lease->original[0].state.pull);
  memset(lease, 0, sizeof(*lease));
  return 0;
}

int raspi4b_gpio_read_line(unsigned int pin, bool *value)
{
  assert(pin == 2u || pin == 3u || pin == 4u);
  g_read_line_calls++;
  if (g_read_line_result < 0)
    {
      return g_read_line_result;
    }
  *value = g_level;
  return 0;
}

static void reset_model(void)
{
  assert(named_nodes() == 0 && g_live_allocations == 0 &&
         g_total_allocations == g_total_frees &&
         atomic_load(&g_blocked_lockers) == 0 &&
         atomic_load(&g_last_mutex) == 0);
  g_node_count = 0;
  g_register_error = 0;
  g_unregister_error = 0;
  g_register_calls = 0;
  g_unregister_calls = 0;
  g_fail_allocation = 0;
  g_fail_mutex_init = 0;
  g_fail_mutex_lock = 0;
  g_fail_mutex_unlock = 0;
  g_fail_mutex_destroy = 0;
  memset(&g_controller, 0, sizeof(g_controller));
  g_original = (struct bcm2711_pin_state_s)
    { BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE, false, false };
  memset(&g_last_desired, 0, sizeof(g_last_desired));
  g_enable_result = 0;
  g_controller_result = 0;
  g_read_result = 0;
  g_acquire_result = 0;
  g_apply_result = 0;
  g_check_result = 0;
  g_output_result = 0;
  g_restore_result = 0;
  g_release_result = 0;
  g_read_line_result = 0;
  g_enable_calls = 0;
  g_controller_calls = 0;
  g_read_pin_calls = 0;
  g_acquire_calls = 0;
  g_apply_calls = 0;
  g_check_calls = 0;
  g_output_calls = 0;
  g_restore_calls = 0;
  g_release_calls = 0;
  g_read_line_calls = 0;
  g_level = false;
  memset(g_order, 0, sizeof(g_order));
  g_order_size = 0;
}

static struct file open_device(struct vfs_node *node)
{
  assert(node != NULL && node->ops != NULL && node->ops->open != NULL);
  struct file file = { .f_oflags = O_RDWR, .f_inode = &node->inode };
  assert(node->ops->open(&file) == 0);
  return file;
}

static void close_device(struct vfs_node *node, struct file *file)
{
  assert(node != NULL && node->ops != NULL && node->ops->close != NULL);
  assert(node->ops->close(file) == 0);
}

static void assert_clean(void)
{
  assert(named_nodes() == 0 && g_live_allocations == 0 &&
         g_total_allocations == g_total_frees &&
         atomic_load(&g_blocked_lockers) == 0 &&
         atomic_load(&g_last_mutex) == 0);
}

static void input_node_lifecycle(void)
{
  reset_model();
  struct raspi4b_gpio_node_s node;
  struct raspi4b_gpio_node_status_s status;
  enum gpio_pintype_e type;
  bool value = false;
  memset(&node, 0, sizeof(node));
  assert(raspi4b_gpio_node_initialize(NULL, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EINVAL);
  assert(raspi4b_gpio_node_initialize(&node, 1u, GPIO_INPUT_PIN, false,
                                       false, false) == -EINVAL);
  assert(raspi4b_gpio_node_initialize(&node, 28u, GPIO_INPUT_PIN, false,
                                       false, false) == -EINVAL);
  assert(raspi4b_gpio_node_initialize(&node, 2u,
           GPIO_OUTPUT_PIN_OPENDRAIN, false, true, false) == -EINVAL);
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_OUTPUT_PIN, false,
                                       false, false) == -EINVAL);
  assert(g_acquire_calls == 0 && g_read_pin_calls == 0);
  g_original.function = BCM2711_PIN_ALT4;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EINVAL &&
         g_acquire_calls == 0);
  g_original.function = BCM2711_PIN_OUTPUT;
  g_original.latch_known = false;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EINVAL &&
         g_acquire_calls == 0);
  g_original.function = BCM2711_PIN_INPUT;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == 0);
  assert(node.ready && node.registered && node.acquired &&
         node.pin == 2u && g_acquire_calls == 1 && g_apply_calls == 1 &&
         g_last_desired.state.function == BCM2711_PIN_INPUT &&
         g_last_desired.state.pull == BCM2711_PIN_PULL_NONE);
  assert(node.gpio.gp_ops->go_write(&node.gpio, true) == -EPERM &&
         g_output_calls == 0);
  struct vfs_node *vfs = find_node("/dev/gpio2");
  assert(vfs != NULL);
  struct file file = open_device(vfs);
  g_level = true;
  assert(vfs->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) == 0 &&
         value && g_check_calls == 1 && g_read_line_calls == 1);
  assert(vfs->ops->ioctl(&file, GPIOC_PINTYPE, (unsigned long)&type) == 0 &&
         type == GPIO_INPUT_PIN);
  assert(vfs->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_OUTPUT_PIN) == -EINVAL);
  assert(vfs->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_INPUT_PIN_PULLUP) == 0);
  assert(g_last_desired.state.function == BCM2711_PIN_INPUT &&
         g_last_desired.state.pull == BCM2711_PIN_PULL_UP);
  assert(vfs->ops->ioctl(&file, GPIOC_PINTYPE, (unsigned long)&type) == 0 &&
         type == GPIO_INPUT_PIN_PULLUP);
  assert(raspi4b_gpio_node_status(&node, &status) == 0 &&
         status.pin == 2u && status.type == GPIO_INPUT_PIN_PULLUP &&
         status.ready && status.registered && status.acquired &&
         !status.fault);
  assert(raspi4b_gpio_node_close(&node) == -EBUSY && g_restore_calls == 0);
  close_device(vfs, &file);
  g_order_size = 0;
  g_order[0] = '\0';
  assert(raspi4b_gpio_node_close(&node) == 0 && node.identity == NULL &&
         strcmp(g_order, "URL") == 0 && g_restore_calls == 1 &&
         g_release_calls == 1);
  assert(raspi4b_gpio_node_close(&node) == -ENODEV);
  assert_clean();
}

static void output_node_lifecycle(void)
{
  reset_model();
  g_original = (struct bcm2711_pin_state_s)
    { BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE, false, false };
  struct raspi4b_gpio_node_s node;
  struct raspi4b_gpio_node_status_s status;
  enum gpio_pintype_e type;
  memset(&node, 0, sizeof(node));
  assert(raspi4b_gpio_node_initialize(&node, 3u, GPIO_OUTPUT_PIN, true,
                                       true, false) == 0);
  assert(g_last_desired.state.function == BCM2711_PIN_OUTPUT &&
         g_last_desired.state.latch_value &&
         node.pins.original[0].state.latch_known &&
         !node.pins.original[0].state.latch_value);
  struct vfs_node *vfs = find_node("/dev/gpio3");
  assert(vfs != NULL);
  struct file file = open_device(vfs);
  assert(vfs->ops->ioctl(&file, GPIOC_PINTYPE, (unsigned long)&type) == 0 &&
         type == GPIO_OUTPUT_PIN);
  assert(vfs->ops->ioctl(&file, GPIOC_WRITE, 0) == 0 &&
         g_output_calls == 1 && !node.output_value);
  assert(raspi4b_gpio_node_status(&node, &status) == 0 &&
         !status.output_value);
  assert(vfs->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_INPUT_PIN_PULLDOWN) == 0);
  assert(g_last_desired.state.function == BCM2711_PIN_INPUT &&
         g_last_desired.state.pull == BCM2711_PIN_PULL_DOWN);
  assert(vfs->ops->ioctl(&file, GPIOC_WRITE, 1) == -EPERM);
  assert(vfs->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_OUTPUT_PIN_OPENDRAIN) == -ENOTSUP);
  assert(vfs->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_OUTPUT_PIN) == 0);
  assert(g_last_desired.state.function == BCM2711_PIN_OUTPUT &&
         !g_last_desired.state.latch_value);
  assert(vfs->ops->ioctl(&file, GPIOC_WRITE, 1) == 0 &&
         node.output_value);
  close_device(vfs, &file);
  g_order_size = 0;
  g_order[0] = '\0';
  assert(raspi4b_gpio_node_close(&node) == 0 &&
         strcmp(g_order, "URL") == 0);
  assert_clean();
}

static void failures_and_recovery(void)
{
  reset_model();
  struct raspi4b_gpio_node_s node;
  memset(&node, 0, sizeof(node));
  g_enable_result = -EIO;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EIO &&
         node.identity == NULL && g_acquire_calls == 0);

  reset_model();
  g_controller_result = -ENODEV;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -ENODEV &&
         node.identity == NULL);

  reset_model();
  g_read_result = -EINVAL;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EINVAL &&
         g_acquire_calls == 0);

  reset_model();
  g_acquire_result = -EBUSY;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EBUSY &&
         node.identity == NULL && g_apply_calls == 0);

  reset_model();
  g_apply_result = -EIO;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EIO &&
         node.identity == NULL && g_restore_calls == 1 &&
         g_release_calls == 1);

  reset_model();
  g_apply_result = -EIO;
  g_restore_result = -EIO;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EUCLEAN);
  assert(node.ready && node.fault && node.acquired && !node.registered);
  g_restore_result = 0;
  assert(raspi4b_gpio_node_recover_close(&node) == 0 &&
         node.identity == NULL && strcmp(g_order, "RRL") == 0);

  reset_model();
  g_register_error = -ENOMEM;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -ENOMEM &&
         node.identity == NULL && g_restore_calls == 1 &&
         g_release_calls == 1);

  reset_model();
  g_register_error = -ENOMEM;
  g_restore_result = -EIO;
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == -EUCLEAN);
  assert(node.ready && node.fault && node.acquired && !node.registered);
  g_restore_result = 0;
  assert(raspi4b_gpio_node_recover_close(&node) == 0);

  reset_model();
  g_restore_result = -EIO;
  assert(raspi4b_gpio_node_initialize(&node, 4u, GPIO_INPUT_PIN, false,
                                       false, false) == 0);
  struct vfs_node *vfs = find_node("/dev/gpio4");
  struct file file = open_device(vfs);
  close_device(vfs, &file);
  g_order_size = 0;
  g_order[0] = '\0';
  assert(raspi4b_gpio_node_close(&node) == -EIO && node.ready &&
         node.fault && node.acquired && !node.registered);
  assert(strcmp(g_order, "UR") == 0);
  g_restore_result = 0;
  assert(raspi4b_gpio_node_recover_close(&node) == 0 &&
         strcmp(g_order, "URRL") == 0);

  reset_model();
  g_release_result = -EIO;
  assert(raspi4b_gpio_node_initialize(&node, 4u, GPIO_INPUT_PIN, false,
                                       false, false) == 0);
  vfs = find_node("/dev/gpio4");
  file = open_device(vfs);
  close_device(vfs, &file);
  assert(raspi4b_gpio_node_close(&node) == -EIO && node.acquired &&
         node.fault);
  g_release_result = 0;
  assert(raspi4b_gpio_node_recover_close(&node) == 0);

  reset_model();
  assert(raspi4b_gpio_node_initialize(&node, 2u, GPIO_INPUT_PIN, false,
                                       false, false) == 0);
  vfs = find_node("/dev/gpio2");
  file = open_device(vfs);
  g_check_result = -EUCLEAN;
  bool value;
  assert(vfs->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) ==
         -EUCLEAN && node.fault);
  struct raspi4b_gpio_node_status_s drift_status;
  assert(raspi4b_gpio_node_status(&node, &drift_status) == 0 &&
         drift_status.fault);
  close_device(vfs, &file);
  assert(raspi4b_gpio_node_close(&node) == 0);

  struct raspi4b_gpio_node_status_s status;
  assert(raspi4b_gpio_node_status(NULL, &status) == -EINVAL);
  assert(raspi4b_gpio_node_status(&node, NULL) == -EINVAL);
  assert(raspi4b_gpio_node_status(&node, &status) == -ENODEV);
  assert_clean();
}

int main(void)
{
  input_node_lifecycle();
  output_node_lifecycle();
  failures_and_recovery();
  puts("Pi 4B GPIO node lifecycle tests passed.");
  return 0;
}

