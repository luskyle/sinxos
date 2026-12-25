/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pcie.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_pcie_resources_s
{
  unsigned long long address;
  unsigned long long size;
  unsigned long long pci_address;
  unsigned long long cpu_address;
  unsigned long long window_size;
  unsigned long long dma_address;
  unsigned long long dma_cpu_address;
  unsigned long long dma_size;
  unsigned int irq[2];
  unsigned int irq_flags[2];
  bool msi_controller;
};

struct raspi4b_pcie_bringup_result_s
{
  int error;
  unsigned int stage;
  bool link_up;
  bool firmware_reset_done;
  int reset_error;
  uint32_t revision;
  uint32_t status;
  uint32_t misc_ctrl;
  uint32_t sw_init;
  uint32_t hard_debug;
  uint32_t rc_id;
  uint32_t rc_class;
  uint32_t dev_id;
  uint32_t dev_class;
  uint32_t dev_bar0_before;
  uint32_t dev_bar0_mask;
  uint32_t dev_bar0_size;
  uint32_t dev_bar0_assigned;
  uint32_t dev_command;
  uint32_t capability_error;
  uint32_t capability_count;
  uint32_t capability_msi;
  uint32_t capability_msix;
  uint32_t capability_pcie;
  uint32_t capability_interrupt_line;
  uint32_t capability_interrupt_pin;
  uint32_t intx_error;
  uint32_t intx_ready;
  uint32_t msi_error;
  uint32_t msi_receiver_enabled;
  uint32_t msi_target_lo;
  uint32_t msi_target_hi;
  uint32_t msi_data;
  uint32_t msi_status;
  int msi_board_error;
  uint32_t msi_board_ready;
  uint32_t msi_board_irq;
  uint32_t msi_board_vector;
  uint32_t xhci_cap0;
  uint32_t xhci_hcsparams1;
  uint32_t xhci_hccparams1;
  uint32_t xhci_dboff;
  uint32_t xhci_rtsoff;
  uint32_t xhci_hccparams2;
  uint32_t xhci_usbcmd;
  uint32_t xhci_usbsts;
  uint32_t outbound_lo;
  uint32_t outbound_hi;
  uint32_t outbound_base_limit;
  uint32_t outbound_base_hi;
  uint32_t outbound_limit_hi;
  uint64_t window_pte;
  uint32_t bridge_bus;
  uint32_t bridge_mem;
};

int raspi4b_pcie_resources(const void *fdt, unsigned int fdt_size,
                            struct raspi4b_pcie_resources_s *resources);
int raspi4b_pcie_bringup_selftest(
  struct raspi4b_pcie_bringup_result_s *result);
int raspi4b_pcie_xhci_selftest(
  struct raspi4b_pcie_bringup_result_s *result);
