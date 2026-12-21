/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_runtime.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_bt_firmware_resources.h"
#include "raspi4b_bt_runtime.h"
#include "raspi4b_clock.h"

static bool valid(const struct raspi4b_bt_runtime_s *runtime)
{
  return runtime != NULL && runtime->identity == runtime;
}

static void delay_us(void *context, uint32_t microseconds)
{
  (void)context;
  up_udelay(microseconds);
}

static int current_parent_hz(uint32_t *parent_hz)
{
  struct bcm2711_cprman_s *cprman;
  struct bcm2711_cprman_clock_info_s info;
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret == 0)
    {
      ret = bcm2711_cprman_get_clock(cprman, BCM2711_CPRMAN_CLOCK_VPU,
                                      &info);
    }
  if (ret == 0 && (!info.enabled || info.rate_hz == 0 ||
                   info.rate_hz > UINT32_MAX))
    {
      ret = -ENODATA;
    }
  if (ret == 0)
    {
      *parent_hz = (uint32_t)info.rate_hz;
    }
  return ret;
}

static bool config_valid(const struct raspi4b_bt_runtime_config_s *config)
{
  if (config == NULL || config->timeout_us == 0 ||
      config->timeout_us > 1000000u ||
      config->session.local_address.type > 3 ||
      config->session.io_capability > SMP_IO_KEYBOARD_DISPLAY ||
      (config->session.auth_req & SMP_AUTH_SC) == 0 ||
      (config->session.responder_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      (config->session.auth_req & (uint8_t)~SMP_AUTH_ALLOWED_MASK) != 0 ||
      (config->session.auth_req & SMP_AUTH_BONDING_MASK) > SMP_AUTH_BONDING ||
      (config->session.auth_req &
         (SMP_AUTH_KEYPRESS | SMP_AUTH_CT2)) != 0 ||
      (config->session.passkey_available &&
       config->session.passkey > 999999u) ||
      config->session.bond_store != NULL ||
      ((config->session.auth_req & SMP_AUTH_MITM) != 0 &&
       config->session.io_capability == SMP_IO_NO_INPUT_OUTPUT))
    {
      return false;
    }
#ifdef CONFIG_HCI_LE_BOND_VFS
  if (config->bond_directory != NULL)
    {
      if (config->bond_wrapping_key == NULL || config->bond_rng == NULL)
        {
          return false;
        }
    }
  else if (config->bond_wrapping_key != NULL || config->bond_rng != NULL ||
           config->bond_rng_argument != NULL)
    {
      return false;
    }
#endif
  return (config->le_event_mask[0] & 0x02u) != 0;
}

static void erase_runtime_memory(struct raspi4b_bt_runtime_s *runtime)
{
  volatile uint8_t *bytes = (volatile uint8_t *)runtime;
  for (size_t i = 0; i < sizeof(*runtime); i++)
    {
      bytes[i] = 0;
    }
}

static int recover_resources(struct raspi4b_bt_runtime_s *runtime)
{
  if (runtime->hci.identity != NULL)
    {
      return raspi4b_bt_hci_recover_close(&runtime->hci);
    }
  if (runtime->device.identity != NULL)
    {
      return raspi4b_bt_device_recover_close(&runtime->device);
    }
  return 0;
}

int raspi4b_bt_runtime_initialize(
  struct raspi4b_bt_runtime_s *runtime,
  const struct raspi4b_bt_runtime_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (runtime == NULL || config == NULL || !config_valid(config))
    {
      return -EINVAL;
    }
  if (runtime->identity != NULL)
    {
      return -EBUSY;
    }
  memset(runtime, 0, sizeof(*runtime));
  runtime->identity = runtime;
  runtime->timeout_us = config->timeout_us;
  runtime->event_callback = config->event_callback;
  runtime->event_argument = config->event_argument;
  int ret = hci_le_bond_store_initialize(&runtime->bonds);
  if (ret < 0)
    {
      erase_runtime_memory(runtime);
      return ret;
    }
#ifdef CONFIG_HCI_LE_BOND_VFS
  if (config->bond_directory != NULL)
    {
      ret = hci_le_bond_vfs_initialize(&runtime->bond_vfs,
                                       config->bond_directory);
      if (ret == 0)
        {
          const struct hci_le_bond_journal_ops_s *ops =
            hci_le_bond_vfs_ops(&runtime->bond_vfs);
          if (ops == NULL)
            {
              ret = -EINVAL;
            }
          else
            {
              const struct hci_le_bond_journal_config_s journal_config =
                {*ops, &runtime->bond_vfs, config->bond_wrapping_key,
                 config->bond_rng, config->bond_rng_argument};
              ret = hci_le_bond_journal_initialize(
                &runtime->bond_journal, &journal_config);
            }
        }
      if (ret == 0)
        {
          ret = hci_le_bond_journal_load(&runtime->bond_journal,
                                         &runtime->bonds);
          if (ret == -ENOENT)
            {
              ret = 0;
            }
        }
      if (ret < 0)
        {
          erase_runtime_memory(runtime);
          return ret;
        }
      runtime->bond_persistence = true;
    }
#endif
  ret = current_parent_hz(&runtime->parent_hz);
  if (ret == 0)
    {
      ret = raspi4b_bt_device_initialize_board(&runtime->device,
                                               runtime->parent_hz);
    }
  if (ret == 0)
    {
      ret = raspi4b_bt_hci_initialize(&runtime->hci, &runtime->device);
    }
  if (ret == 0)
    {
      struct hci_bcm_bringup_config_s bringup =
        {.patch = g_raspi4b_bt_firmware_resource.hcd,
         .patch_size = g_raspi4b_bt_firmware_resource.hcd_size,
         .patch_model = g_raspi4b_bt_firmware_resource.model,
         .max_commands = g_raspi4b_bt_firmware_resource.commands,
         .command_timeout_us = 1000000u,
         .delay_us = delay_us};
      ret = hci_bcm_bringup(&runtime->hci.transport, &bringup,
                            &runtime->bringup);
    }
  if (ret == 0)
    {
      uint8_t event_mask[8];
      uint8_t le_event_mask[8];
      memcpy(event_mask, config->event_mask, sizeof(event_mask));
      memcpy(le_event_mask, config->le_event_mask, sizeof(le_event_mask));
      const struct hci_controller_policy_s policy =
        {event_mask, le_event_mask, config->le_host_mode};
      struct hci_le_secure_gatt_config_s session = config->session;
      session.bond_store = &runtime->bonds;
      ret = hci_le_secure_gatt_session_initialize(
        &runtime->secure, &runtime->hci.transport, &policy,
        config->timeout_us, config->event_callback, config->event_argument,
        config->report_callback, config->report_argument,
        config->notification_callback, config->notification_argument,
        &session);
    }
  if (ret < 0)
    {
      int cleanup = recover_resources(runtime);
      int error = cleanup < 0 ? -EUCLEAN : ret;
      if (cleanup < 0)
        {
          runtime->state = RASPI4B_BT_RUNTIME_FAILED;
        }
      else
        {
          erase_runtime_memory(runtime);
        }
      return error;
    }
  runtime->state = RASPI4B_BT_RUNTIME_READY;
  return 0;
}

int raspi4b_bt_runtime_start(
  struct raspi4b_bt_runtime_s *runtime,
  const struct hci_le_gatt_session_request_s *request)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(runtime))
    {
      return -ENODEV;
    }
  if (runtime->state != RASPI4B_BT_RUNTIME_READY)
    {
      return -EBUSY;
    }
  int ret = hci_le_secure_gatt_session_start(
    &runtime->secure, request, runtime->timeout_us, runtime->event_callback,
    runtime->event_argument);
  if (ret == 0)
    {
      runtime->state = RASPI4B_BT_RUNTIME_ACTIVE;
    }
  return ret;
}

int raspi4b_bt_runtime_step(
  struct raspi4b_bt_runtime_s *runtime, unsigned int timeout_us,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(runtime))
    {
      return -ENODEV;
    }
  if (runtime->state == RASPI4B_BT_RUNTIME_FAILED)
    {
      return HCI_LE_SECURE_GATT_FAILED_ACTION;
    }
  if (runtime->state == RASPI4B_BT_RUNTIME_UNINITIALIZED)
    {
      return -ENODEV;
    }
  int ret = hci_le_secure_gatt_session_step(
    &runtime->secure, timeout_us, runtime->event_callback,
    runtime->event_argument, completion_callback, completion_argument);
#ifdef CONFIG_HCI_LE_BOND_VFS
  if (ret == HCI_LE_SECURE_GATT_PAIRED && runtime->bond_persistence)
    {
      int save_ret = hci_le_bond_journal_save(&runtime->bond_journal,
                                              &runtime->bonds);
      if (save_ret < 0)
        {
          runtime->state = RASPI4B_BT_RUNTIME_FAILED;
          return save_ret;
        }
    }
#endif
  if (runtime->secure.phase == HCI_LE_SECURE_GATT_FAILED)
    {
      runtime->state = RASPI4B_BT_RUNTIME_FAILED;
    }
  else if (runtime->secure.phase == HCI_LE_SECURE_GATT_IDLE)
    {
      runtime->state = RASPI4B_BT_RUNTIME_READY;
    }
  else
    {
      runtime->state = RASPI4B_BT_RUNTIME_ACTIVE;
    }
  return ret;
}

int raspi4b_bt_runtime_numeric_confirm(
  struct raspi4b_bt_runtime_s *runtime, bool accepted)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(runtime))
    {
      return -ENODEV;
    }
  if (runtime->state != RASPI4B_BT_RUNTIME_ACTIVE)
    {
      return -EINVAL;
    }
  return hci_le_secure_gatt_session_numeric_confirm(&runtime->secure,
                                                     accepted);
}

int raspi4b_bt_runtime_close(struct raspi4b_bt_runtime_s *runtime)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(runtime))
    {
      return -ENODEV;
    }
  if (runtime->state != RASPI4B_BT_RUNTIME_READY)
    {
      return runtime->state == RASPI4B_BT_RUNTIME_FAILED ? -EUCLEAN :
        -EBUSY;
    }
  int ret = hci_le_secure_gatt_session_uninitialize(&runtime->secure);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_bt_hci_close(&runtime->hci);
  if (ret < 0)
    {
      runtime->state = RASPI4B_BT_RUNTIME_FAILED;
      return ret;
    }
#ifdef CONFIG_HCI_LE_BOND_VFS
  if (runtime->bond_persistence)
    {
      (void)hci_le_bond_journal_uninitialize(&runtime->bond_journal);
      (void)hci_le_bond_vfs_uninitialize(&runtime->bond_vfs);
    }
#endif
  (void)hci_le_bond_store_uninitialize(&runtime->bonds);
  erase_runtime_memory(runtime);
  return 0;
}

int raspi4b_bt_runtime_abort(struct raspi4b_bt_runtime_s *runtime)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(runtime))
    {
      return -ENODEV;
    }
  if (runtime->state == RASPI4B_BT_RUNTIME_UNINITIALIZED)
    {
      return -EINVAL;
    }
  int ret = recover_resources(runtime);
  if (ret < 0)
    {
      runtime->state = RASPI4B_BT_RUNTIME_FAILED;
      return -EUCLEAN;
    }
  erase_runtime_memory(runtime);
  return 0;
}

int raspi4b_bt_runtime_recover_close(struct raspi4b_bt_runtime_s *runtime)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(runtime))
    {
      return -ENODEV;
    }
  if (runtime->state != RASPI4B_BT_RUNTIME_FAILED)
    {
      return -EBUSY;
    }
  int ret = recover_resources(runtime);
  if (ret < 0)
    {
      return ret;
    }
  erase_runtime_memory(runtime);
  return 0;
}
