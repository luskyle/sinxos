/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sdio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_sdio_resources_s
{
  unsigned long long address;
  unsigned long long size;
  unsigned int irq;
  unsigned int irq_flags;
  unsigned int clock_id;
  unsigned int dma_channel;
};

struct raspi4b_sdio_test_result_s
{
  uint32_t clock_ctl_before;
  uint32_t clock_div_before;
  uint32_t clock_rate_after;
  uint32_t version;
  uint32_t capabilities;
  uint32_t ocr;
  uint32_t rca;
  uint32_t cis_pointer;
  uint32_t last_status;
  uint32_t last_response;
  unsigned int stage;
  uint8_t cccr[8];
  uint8_t cis[8];
  uint8_t fbr[4];
  unsigned int function_count;
  bool clock_was_enabled;
  bool clock_enabled;
  bool wl_before;
  bool wl_during;
  bool wl_restored;
  bool cmd53_attempted;
  bool cmd53_verified;
  bool function1_was_enabled;
  unsigned int cmd53_stage;
  unsigned int cmd53_data_stage;
  uint32_t cmd53_host_status;
  uint32_t cmd53_host_response;
  uint8_t cmd53_flags;
  uint8_t chipclock_before;
  uint8_t chipclock_after;
  uint32_t cmd53_value;
  uint8_t cmd53_fixed_value;
  bool cmd53_block_verified;
  bool cmd53_write_rejected;
  bool cmd53_recovery_verified;
  bool cmd53_wide_verified;
  bool bus_width_restored;
  unsigned int irq_count;
  unsigned int irq_waits;
  unsigned int irq_reads;
  bool irq_detached;
  unsigned int shared_sd_reads;
  bool shared_sd_after;
  uint32_t wifi_chip_id;
  uint32_t wifi_ram_base;
  uint32_t wifi_ram_size;
  uint32_t wifi_ioctl_before;
  uint32_t wifi_reset_before;
  unsigned int wifi_stage;
  unsigned int wifi_bytes_written;
  unsigned int wifi_checks;
  bool wifi_touched;
  bool wifi_ram_restored;
  bool wifi_core_reset;
  bool wifi_core_restored;
  bool wifi_power_restored;
  int wifi_error;
  uint8_t wifi_flags;
  uint32_t wifi_status;
  uint32_t wifi_response;
  unsigned int wifi_fw_stage;
  unsigned int wifi_fw_uploaded;
  unsigned int wifi_fw_verified;
  unsigned int wifi_fw_size;
  unsigned int wifi_nvram_size;
  uint32_t wifi_nvram_address;
  uint32_t wifi_nvram_token;
  uint32_t wifi_mailbox;
  uint8_t wifi_ht_clock;
  uint8_t wifi_f2_ready;
  bool wifi_fw_loaded;
  bool wifi_fw_running;
  bool wifi_protocol_ready;
  bool wifi_fw_stopped;
  unsigned int wifi_control_stage;
  unsigned int wifi_control_tx;
  unsigned int wifi_control_rx;
  unsigned int wifi_control_events;
  unsigned int wifi_control_stale;
  uint32_t wifi_control_status;
  uint32_t wifi_control_reply_size;
  uint32_t wifi_control_reply_command;
  uint32_t wifi_control_reply_flags;
  unsigned int wifi_control_reply_payload;
  unsigned int wifi_control_irq_stage;
  unsigned int wifi_control_card_irq;
  unsigned int wifi_control_irq_polls;
  unsigned int wifi_control_irq_pending;
  unsigned int wifi_control_irq_acks;
  unsigned int wifi_control_reads;
  unsigned int wifi_control_clears;
  uint8_t wifi_control_cccr_pending;
  uint32_t wifi_control_status_bits;
  uint32_t wifi_control_mask_bits;
  int wifi_control_irq_start_error;
  bool wifi_control_irq_stopped;
  bool wifi_control_irq_detached;
  unsigned int wifi_mac_reply_length;
  uint8_t wifi_mac[6];
  char wifi_version[256];
  bool wifi_version_valid;
  bool wifi_mac_valid;
  unsigned int wifi_clm_size;
  unsigned int wifi_clm_acknowledged;
  unsigned int wifi_clm_chunks;
  unsigned int wifi_clm_stage;
  uint32_t wifi_clm_status;
  bool wifi_clm_complete;
  bool wifi_clm_version_valid;
  char wifi_clm_version[256];
  unsigned int wifi_caps_stage;
  uint32_t wifi_ioctl_version;
  unsigned int wifi_channel_count;
  uint16_t wifi_channels[64];
  unsigned int wifi_channels_2g;
  unsigned int wifi_channels_5g;
  unsigned int wifi_band_mask;
  uint32_t wifi_country_revision;
  char wifi_country[5];
  bool wifi_event_mask_verified;
  bool wifi_event_mask_restored;
  unsigned int wifi_events_delivered;
  uint32_t wifi_last_event;
  unsigned int wifi_scan_stage;
  unsigned int wifi_scan_polls;
  unsigned int wifi_scan_count;
  unsigned int wifi_scan_2g;
  unsigned int wifi_scan_5g;
  uint32_t wifi_scan_status;
  uint32_t wifi_scan_reason;
  bool wifi_scan_event;
  bool wifi_scan_event_late;
  bool wifi_scan_up;
  bool wifi_scan_down;
  bool wifi_scan_mask_restored;
  bool wifi_scan_complete;
};

int raspi4b_sdio_discover(const void *fdt, unsigned int fdt_size,
                          struct raspi4b_sdio_resources_s *resources);
int raspi4b_sdio_selftest(struct raspi4b_sdio_test_result_s *result);
int raspi4b_sdio_cmd53_selftest(struct raspi4b_sdio_test_result_s *result);
int raspi4b_sdio_data_selftest(struct raspi4b_sdio_test_result_s *result);
int raspi4b_sdio_irq_selftest(struct raspi4b_sdio_test_result_s *result);

struct bcmf_sdpcm_s;

struct raspi4b_wifi_runtime_result_s
{
  unsigned int stage;
  unsigned int rounds;
  unsigned int irq_count;
  unsigned int irq_waits;
  unsigned int uploaded;
  unsigned int verified;
  unsigned int conflicts;
  unsigned int sd_reads;
  unsigned int init_stage;
  uint32_t host_status;
  uint32_t host_response;
  bool closed;
  int cleanup_error;
};

/* Resident, exclusively owned session. No RF operation is performed here.
 * Caller must verify deployment country before any association. open reports
 * whether it acquired ownership; call close only when acquired=true, including
 * after failed open. Failed close retains ownership, memory
 * and reset guard; no automatic retry or diagnostic may reuse the controller.
 */
int raspi4b_sdio_wifi_open(struct bcmf_sdpcm_s **session, uint8_t mac[6],
                          bool *acquired);
int raspi4b_sdio_wifi_close(void);
int raspi4b_sdio_wifi_irq_start(void);
int raspi4b_sdio_wifi_irq_pending(bool *pending);
int raspi4b_sdio_wifi_irq_ack(void);
int raspi4b_sdio_wifi_irq_rearm(void);
int raspi4b_sdio_wifi_irq_stop(void);
int raspi4b_sdio_wifi_runtime_selftest(
  struct raspi4b_wifi_runtime_result_s *result);
