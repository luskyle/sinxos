/****************************************************************************
 * drivers/gpu/bcm2711_pixelvalve_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/arch/irq.h"

#include "bcm2711_pixelvalve_events.h"

#define BCM2711_PIXELVALVE_IRQ_PORTS 5u

struct bcm2711_pixelvalve_irq_gic_ops_s
{
  int (*attach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*detach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*enable)(void *context, unsigned int irq);
  int (*disable)(void *context, unsigned int irq);
};

struct bcm2711_pixelvalve_irq_s
{
  struct bcm2711_pixelvalve_irq_s *identity;
  const struct bcm2711_pixelvalve_irq_gic_ops_s *gic;
  void *gic_context;
  struct bcm2711_pixelvalve_events_s *events[BCM2711_PIXELVALVE_IRQ_PORTS];
  uint32_t active_ports;
  uint32_t quiet_ports;
  uint32_t attached_lines;
  uint32_t enabled_lines;
  uint64_t dispatches;
  uint64_t handled;
  uint64_t errors;
  int last_error;
  bool ready;
  bool fault;
};

/* Bind the five Pi 4B port routes: PV0=141, PV1=142, PV2=133, PV3=138,
 * PV4=142. No GIC or MMIO operation occurs here. */
int bcm2711_pixelvalve_irq_initialize(
  struct bcm2711_pixelvalve_irq_s *router,
  const struct bcm2711_pixelvalve_irq_gic_ops_s *gic, void *gic_context);

/* Subscribe an armed event owner. PV1/PV4 share one exclusive GIC142 handler.
 * If a line is already enabled it is masked only around subscription. */
int bcm2711_pixelvalve_irq_attach(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port,
  struct bcm2711_pixelvalve_events_s *events);

/* Caller asserts an inactive companion port on the same shared line has INTEN
 * and pending status cleared and cannot assert it. This enables safe shared
 * PV1 or PV4 operation while the other controller is not yet bound. */
int bcm2711_pixelvalve_irq_cover_quiet(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port);

/* Enable every attached line only after each line's complete slot set is
 * active or explicitly quiet. Any failure masks previous lines and faults. */
int bcm2711_pixelvalve_irq_enable(struct bcm2711_pixelvalve_irq_s *router);
int bcm2711_pixelvalve_irq_disable(struct bcm2711_pixelvalve_irq_s *router);

/* The owner must first disarm its event core and drain pending events. The
 * last active slot on a line detaches the exclusive GIC handler. */
int bcm2711_pixelvalve_irq_detach(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port);

int bcm2711_pixelvalve_irq_close(struct bcm2711_pixelvalve_irq_s *router);
int bcm2711_pixelvalve_irq_recover_close(
  struct bcm2711_pixelvalve_irq_s *router);

uint32_t bcm2711_pixelvalve_irq_take(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port, uint32_t mask);
