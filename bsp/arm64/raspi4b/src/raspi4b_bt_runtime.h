/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_runtime.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/bluetooth/hci_bcm_bringup.h"
#include "drivers/bluetooth/hci_le_bond_store.h"
#include "drivers/bluetooth/hci_le_secure_gatt_session.h"
#ifdef CONFIG_HCI_LE_BOND_VFS
#  include "drivers/bluetooth/hci_le_bond_journal.h"
#  include "drivers/bluetooth/hci_le_bond_vfs.h"
#endif
#include "raspi4b_bt_device.h"
#include "raspi4b_bt_hci.h"

enum raspi4b_bt_runtime_state_e
{
  RASPI4B_BT_RUNTIME_UNINITIALIZED = 0,
  RASPI4B_BT_RUNTIME_READY,
  RASPI4B_BT_RUNTIME_ACTIVE,
  RASPI4B_BT_RUNTIME_FAILED
};

struct raspi4b_bt_runtime_config_s
{
  uint8_t event_mask[8];
  uint8_t le_event_mask[8];
  uint8_t le_host_mode;
  struct hci_le_secure_gatt_config_s session;
  unsigned int timeout_us;
  hci_transport_event_fn event_callback;
  void *event_argument;
  hci_le_gatt_session_report_fn report_callback;
  void *report_argument;
  hci_gatt_worker_notification_fn notification_callback;
  void *notification_argument;
#ifdef CONFIG_HCI_LE_BOND_VFS
  /* Optional durable bond persistence. NULL directory disables it and
   * requires the key/RNG fields to be NULL. The directory must already exist.
   */
  const char *bond_directory;
  const uint8_t *bond_wrapping_key; /* 16 bytes; derived keys are retained. */
  hci_le_bond_journal_rng_fn bond_rng;
  void *bond_rng_argument;
#endif
};

struct raspi4b_bt_runtime_s
{
  struct raspi4b_bt_runtime_s *identity;
  struct raspi4b_bt_device_s device;
  struct raspi4b_bt_hci_s hci;
  struct hci_le_bond_store_s bonds;
#ifdef CONFIG_HCI_LE_BOND_VFS
  struct hci_le_bond_vfs_s bond_vfs;
  struct hci_le_bond_journal_s bond_journal;
  bool bond_persistence;
#endif
  struct hci_le_secure_gatt_session_s secure;
  struct hci_bcm_bringup_result_s bringup;
  uint32_t parent_hz;
  unsigned int timeout_us;
  uint8_t state;
  hci_transport_event_fn event_callback;
  void *event_argument;
};

/* Explicitly power the radio, require a stable parent contract, initialize the
 * BSP UART/HCI stack, process the external BCM4345 patch resource and then run
 * full controller/scan/ACL/GATT/SMP initialization. The runtime owns its RAM
 * bond store, so config.session.bond_store must be NULL. With
 * HCI_LE_BOND_VFS enabled, an explicitly configured directory is loaded
 * through the authenticated journal before radio power-up; new bonds are
 * committed only after a successful PAIRED step. No boot path calls this
 * function and no background worker is created here. */
int raspi4b_bt_runtime_initialize(
  struct raspi4b_bt_runtime_s *runtime,
  const struct raspi4b_bt_runtime_config_s *config);

/* Start scanning only from READY. Event callbacks/timeout are the defaults
 * retained from initialize; later GATT operations use runtime.secure after the
 * session reaches HCI_LE_SECURE_GATT_GATT. */
int raspi4b_bt_runtime_start(
  struct raspi4b_bt_runtime_s *runtime,
  const struct hci_le_gatt_session_request_s *request);

/* Advance one bounded secure-session stage. READY/ACTIVE map from the composed
 * session; a newly paired bond must persist successfully when configured or
 * the runtime enters FAILED. FAILED is terminal until explicit recover_close.
 */
int raspi4b_bt_runtime_step(
  struct raspi4b_bt_runtime_s *runtime, unsigned int timeout_us,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument);

int raspi4b_bt_runtime_numeric_confirm(
  struct raspi4b_bt_runtime_s *runtime, bool accepted);

/* Healthy close requires READY/IDLE. It uninitializes the secure session,
 * closes HCI/device, erases bonds and clears the runtime. Failure after SMP
 * teardown retains hardware state as FAILED for explicit recover_close. */
int raspi4b_bt_runtime_close(struct raspi4b_bt_runtime_s *runtime);

/* Explicit cancellation for an initialized READY/ACTIVE session. It uses the
 * BSP recovery sequence immediately (restore device/power/UART/pins, discard
 * in-flight ACL, no HCI replay), then clears RAM secrets. Recovery failure
 * leaves FAILED for recover_close. */
int raspi4b_bt_runtime_abort(struct raspi4b_bt_runtime_s *runtime);

/* Explicit failure recovery only from FAILED. The BSP HCI/device recovery
 * restores power/UART/pins first without replaying HCI commands; only then are
 * RAM session and bond secrets erased. Recovery failure retains FAILED. */
int raspi4b_bt_runtime_recover_close(struct raspi4b_bt_runtime_s *runtime);
