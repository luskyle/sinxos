/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_xhci.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"

struct raspi4b_xhci_identity_s
{
  unsigned int slot;
  unsigned int speed;
  unsigned int max_packet;
  unsigned int vendor;
  unsigned int product;
  unsigned int parent_slot;
  unsigned int parent_port;
  uint32_t route;
  unsigned int tt_slot;
  unsigned int tt_port;
};

struct raspi4b_xhci_result_s
{
  int error;
  int owner_error;
  unsigned int stage;
  uint32_t caplength;
  uint32_t version;
  uint32_t max_slots;
  uint32_t max_interrupters;
  uint32_t max_ports;
  uint32_t scratchpads;
  uint32_t usbcmd;
  uint32_t usbsts;
  unsigned int slot_id;
  unsigned int connected_port;
  unsigned int connected_speed;
  unsigned int ep0_max_packet;
  uint32_t connected_mask;
  uint32_t portsc[5];

  uint32_t device_descriptor_length;
  uint32_t device_descriptor_type;
  uint32_t usb_version;
  uint32_t device_class;
  uint32_t device_subclass;
  uint32_t device_protocol;
  uint32_t max_packet_size0;
  uint32_t vendor_id;
  uint32_t product_id;
  uint32_t num_configurations;

  uint32_t config_total_length;
  uint32_t config_value;
  uint32_t config_num_interfaces;
  uint32_t config_attributes;
  uint32_t config_max_power;
  uint32_t interface_class;
  uint32_t interface_subclass;
  uint32_t interface_protocol;
  uint32_t noop_commands;
  uint32_t hub_ports;
  uint32_t hub_characteristics;
  uint32_t hub_status;
  uint32_t hub_change;
  uint32_t hub_connected;
  uint32_t hub_status_reads;
  uint32_t hub_port_status[31];
  uint32_t hub_port_change[31];
  unsigned int root_devices;
  unsigned int slots_closed;
  struct raspi4b_xhci_identity_s root_identity[5];
  unsigned int child_devices;
  struct raspi4b_xhci_identity_s child_identity[4];
  uint32_t hub_power_before;
  uint32_t hub_power_added;
  uint32_t hub_reset_attempted;
  uint32_t hub_ports_disabled;
  unsigned int hub_cleanup_ok;
  int hub_cleanup_error;
  uint32_t stopped;

  uint32_t debug_usbcmd;
  uint32_t debug_usbsts;
  uint32_t debug_crcr_lo;
  uint32_t debug_crcr_hi;
  uint32_t debug_erdp_lo;
  uint32_t debug_dcbaap_lo;
  uint32_t debug_cmd_control;
  uint32_t debug_cmd_status;
  uint32_t debug_event_control;
  uint32_t debug_event_status;
  uint32_t debug_dcbaa_slot_lo;
  uint32_t debug_dcbaa_slot_hi;
  uint32_t debug_input0;
  uint32_t debug_input1;
  uint32_t debug_slot0;
  uint32_t debug_slot1;
  uint32_t debug_ep0_info2;
  uint32_t debug_ep0_deq_lo;
  uint32_t debug_ep0_deq_hi;
  uint32_t debug_event_index;
  uint32_t debug_event_cycle;
  uint32_t debug_event_next_control;
  uint32_t debug_event_next_status;
  uint32_t debug_cmd_param_lo;
  uint32_t debug_cmd_param_hi;
  uint32_t debug_input_bus_lo;
  uint32_t debug_input_bus_hi;
  uint32_t debug_event_bus_lo;
  uint32_t debug_event_bus_hi;
  uint32_t debug_command_bus_lo;
  uint32_t debug_command_bus_hi;
  int debug_probe_ret;
  uint32_t debug_probe_slot;
  uint32_t debug_last_event_type;
  uint32_t debug_last_event_slot;
  uint32_t debug_last_event_ep;
  uint32_t debug_last_event_comp;
  uint32_t debug_last_event_status;
  uint32_t debug_last_event_control;
};

int raspi4b_xhci_selftest(struct raspi4b_xhci_result_s *result);
/* Pure admission under the shared owner: no PCIe reset/probe may replace a
 * running or retained USB controller, including closed-but-draining input.
 */
int raspi4b_xhci_admit_pcie(void);

#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
struct raspi4b_xhci_target_result_s
{
  int error;
  int operation_error;
  int cleanup_error;
  int owner_error;
  unsigned int stage;
  unsigned int slots_closed;
  bool stopped;
  bool watchdog_stopped;
  bool guard_released;
  bool root_power_restored;
  bool hub_port_restored;
  bool session_retained;
  struct raspi4b_xhci_identity_s root;
  struct raspi4b_xhci_identity_s target;
};
#endif

#ifdef CONFIG_RASPI4B_USB_STORAGE_SELFTEST
#include "raspi4b_usb_storage.h"

struct raspi4b_xhci_storage_result_s
{
  int error;
  int operation_error;
  int cleanup_error;
  int owner_error;
  unsigned int stage;
  unsigned int slots_closed;
  bool stopped;
  bool watchdog_stopped;
  bool guard_released;
  bool root_power_restored;
  bool hub_port_restored;
  bool session_retained;
  struct raspi4b_xhci_identity_s root;
  struct raspi4b_xhci_identity_s target;
  struct raspi4b_usb_storage_result_s storage;
};

/* PCIe/VL805 bring-up must already have succeeded. Takes the shared owner.
 * Only the selected root/Hub child is powered/reset/addressed. Parent Hub
 * support is the identified onboard VIA 2109:3431 in its single-TT default.
 * No auto-selection, media writes, mount or retry. Cleanup uncertainty keeps the
 * watchdog and a resident fault; no further BSP diagnostic before reset.
 */
int raspi4b_xhci_storage_selftest(
  const struct raspi4b_usb_storage_selector_s *selector,
  struct raspi4b_xhci_storage_result_s *result);
#endif

#ifdef CONFIG_RASPI4B_USB_HID_SELFTEST
#include "raspi4b_usb_hid.h"

#define RASPI4B_HID_TEST_MAX_EVENTS 32u

struct raspi4b_xhci_hid_plan_s
{
  struct raspi4b_usb_hid_selector_s selector;
  unsigned int expected_events; /* Explicit1..32, not a received count. */
  uint32_t expected_crc; /* Independent expected event sequence; see below. */
  unsigned int timeout_ms; /* Explicit1..5000; NAK/empty reports cannot pass. */
};

struct raspi4b_xhci_hid_result_s
{
  struct raspi4b_xhci_target_result_s host;
  struct raspi4b_usb_hid_result_s hid;
  unsigned int reports;
  unsigned int events;
  unsigned int released;
  uint32_t crc;
  struct usb_hid_boot_event_s input[RASPI4B_HID_TEST_MAX_EVENTS];
};

/* Same explicit selected-port/watchdog lifecycle as storage. No broad probe.
 * CRC32/IEEE over each observed event's eight bytes: type, usage, value,
 * buttons, dx little-endian16, dy little-endian16. No struct padding or
 * synthesized cleanup release enters the expected sequence.
 * Only a nonempty exact event count/CRC passes; extra events, HID ERROR,
 * transport errors and deadline fail without replay/recovery.
 * After close/Halt, drain residual input/release held input before retire.
 * No OS input registration, persistent worker, layout, IRQ or hotplug.
 */
int raspi4b_xhci_hid_selftest(
  const struct raspi4b_xhci_hid_plan_s *plan,
  struct raspi4b_xhci_hid_result_s *result);
#endif
