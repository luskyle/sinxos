/****************************************************************************
 * drivers/usb/usb_config.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

/* Deliberately bounded synchronous USB 2.0 configuration profile. */
#define USB_CONFIG_MAX_LENGTH 4096u
#define USB_CONFIG_ANY_INTERFACE 256u

struct usb_config_control_s
{
  int (*transfer)(void *context, uint8_t request_type, uint8_t request,
                  uint16_t value, uint16_t index, void *buffer, size_t length,
                  size_t *transferred);
  void *context;
};

struct usb_bulk_match_s
{
  unsigned int interface_number; /* 0..255, or ANY; never pick an ambiguity. */
  uint8_t class_code;
  uint8_t subclass;
  uint8_t protocol;
};

struct usb_bulk_interface_s
{
  uint8_t configuration_value; /* USB value, not descriptor index. */
  uint8_t interface_number;
  uint8_t alternate_setting;   /* This profile only selects alternate zero. */
  uint8_t in_address;
  uint8_t out_address;
  uint16_t in_max_packet;
  uint16_t out_max_packet;
  uint16_t max_power_ma;       /* Advertised demand, not a power grant. */
  uint8_t attributes;
};

/* Validate the complete, immutable descriptor set before selecting exactly
 * one matching alternate-zero interface with one bulk IN and one bulk OUT.
 * speed uses xHCI default IDs (FS=1, HS=3); no xHCI objects are required.
 * No endpoint configuration, alternate switch or power decision is made.
 * Output changes only on success. Unsupported size/speed/profile is explicit.
 */
int usb_config_select_bulk(const void *descriptors, size_t length,
                            unsigned int speed,
                            const struct usb_bulk_match_s *match,
                            struct usb_bulk_interface_s *selected);

/* Caller selects an index below the validated device bNumConfigurations.
 * Read header then full configuration at descriptor_index (0..255), require
 * exact transfer lengths and an unchanged header, then select as above.
 * Only GET_DESCRIPTOR is issued. Callback must handle its own DMA/copies;
 * buffer is caller-owned storage, untrusted on any failure. No request retry.
 * Output changes only on success; callback nonzero positives become -EIO.
 */
int usb_config_read_bulk(const struct usb_config_control_s *control,
                          unsigned int descriptor_index, void *buffer,
                          size_t capacity, unsigned int speed,
                          const struct usb_bulk_match_s *match,
                          struct usb_bulk_interface_s *selected);

#define USB_HID_BOOT_KEYBOARD 1u
#define USB_HID_BOOT_MOUSE    2u

struct usb_hid_boot_match_s
{
  unsigned int interface_number; /* 0..255 or ANY; ambiguity is an error. */
  unsigned int protocol;         /* Explicit KEYBOARD or MOUSE. */
};

struct usb_hid_boot_interface_s
{
  uint8_t configuration_value;
  uint8_t interface_number;
  uint8_t protocol;
  uint8_t in_address;
  uint8_t out_address;           /* Optional; zero if absent. */
  uint8_t in_interval;
  uint8_t out_interval;
  uint16_t in_max_packet;        /* Full wMaxPacketSize, including HS burst. */
  uint16_t out_max_packet;
  uint16_t report_descriptor_length; /* Metadata; boot mode does not parse it. */
  uint16_t max_power_ma;         /* Advertised demand, not a power grant. */
  uint8_t attributes;
};

/* USB2 LS/FS/HS, class03/subclass01, alternate zero; exactly one interrupt IN
 * and optionally one interrupt OUT. Validate the entire configuration and
 * HID descriptor placement/entries before selecting a unique match.
 * No endpoint, configuration, protocol or power changes. Output only on
 * success. Non-boot/report-protocol HID needs a separate report parser.
 */
int usb_config_select_hid_boot(const void *descriptors, size_t length,
                                unsigned int speed,
                                const struct usb_hid_boot_match_s *match,
                                struct usb_hid_boot_interface_s *selected);
int usb_config_read_hid_boot(const struct usb_config_control_s *control,
                              unsigned int descriptor_index, void *buffer,
                              size_t capacity, unsigned int speed,
                              const struct usb_hid_boot_match_s *match,
                              struct usb_hid_boot_interface_s *selected);
