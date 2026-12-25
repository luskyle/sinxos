/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_aux_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_aux_uart_irq.h"
#include "raspi4b_bt_bus.h"

struct raspi4b_bt_aux_irq_s
{
  struct raspi4b_bt_aux_irq_s *identity;
  struct raspi4b_aux_uart_irq_s *uart_irq;
  struct raspi4b_aux_irq_s *dispatcher;
  uint64_t (*now_us)(void *context);
  void *now_context;
  bool ready;
  bool initialized;
  bool started;
  bool stopped;
  bool detached;
  bool fault;
  int last_error;
};

/* Build the optional receive callbacks consumed by raspi4b_bt_bus_config_s.
 * The caller supplies an already initialized AUX IRQ dispatcher; this bridge
 * prepares the BT UART RX path, attaches UART slot 0, starts the shared line,
 * and reads only from the interrupt ring. The dispatcher remains owned by the
 * caller and is never closed by this adapter.
 */
int raspi4b_bt_aux_irq_initialize(
  struct raspi4b_bt_aux_irq_s *bridge,
  struct raspi4b_aux_irq_s *dispatcher,
  struct raspi4b_aux_uart_irq_s *uart_irq,
  uint64_t (*now_us)(void *context), void *now_context);
int raspi4b_bt_aux_irq_receive(
  struct raspi4b_bt_aux_irq_s *bridge,
  struct raspi4b_bt_receive_s *receive);
int raspi4b_bt_aux_irq_close(struct raspi4b_bt_aux_irq_s *bridge);
int raspi4b_bt_aux_irq_recover_close(struct raspi4b_bt_aux_irq_s *bridge);
