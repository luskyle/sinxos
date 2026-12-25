/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "drivers/serial/bcm2835_aux_uart.h"
#include "bsp/arm64/raspi4b/src/raspi4b_aux_uart_irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_aux_irq.h"

#define IO 0x00u
#define IER 0x04u
#define IIR 0x08u
#define LCR 0x0cu
#define MCR 0x10u
#define LSR 0x14u
#define MSR 0x18u
#define CNTL 0x20u
#define BAUD 0x28u

struct aux_model_s
{
  uint32_t regs[0x30 / 4];
  uint32_t lsr, msr, iir;
  uint32_t rx[4];
  unsigned int rx_pos, rx_count;
};

struct gic_model_s
{
  int (*handler)(int irq, void *context, void *argument);
  void *argument;
  int attach_error;
  int detach_error;
  unsigned int attach_calls, detach_calls;
  bool attached, enabled;
};

struct dispatcher_model_s
{
  int pending, handle, quiesce;
  unsigned int pending_calls, handle_calls, quiesce_calls;
};

static struct aux_model_s aux;
static struct gic_model_s gic;
static struct dispatcher_model_s disp;
static struct raspi4b_aux_irq_s owner;
static struct raspi4b_aux_irq_handler_s slot_handler;
static bool interrupt_ctx;

bool up_interrupt_context(void) { return interrupt_ctx; }
irqstate_t up_irq_save(void) { return 0; }
void up_irq_restore(irqstate_t f) { (void)f; }
void up_enable_irq(int irq) { (void)irq; }
void up_disable_irq(int irq) { (void)irq; }
void up_udelay(unsigned int microseconds) { (void)microseconds; }

static int gic_attach(void *ctx, xcpt_t h, void *a)
{
  (void)ctx;
  gic.attach_calls++;
  if (gic.attach_error < 0) return gic.attach_error;
  gic.handler = h; gic.argument = a; gic.attached = true;
  return 0;
}
static int gic_detach(void *ctx, xcpt_t h, void *a)
{
  (void)ctx;
  assert(h == gic.handler && a == gic.argument);
  gic.detach_calls++;
  if (gic.detach_error < 0) return gic.detach_error;
  gic.attached = false;
  return 0;
}
static void gic_enable(void *ctx) { (void)ctx; gic.enabled = true; }
static void gic_disable(void *ctx) { (void)ctx; gic.enabled = false; }
static int mmio_read(void *c, uintptr_t addr, uint32_t *v)
{ (void)c; (void)addr; *v = 0; return 0; }
static void mmio_barrier(void *c) { (void)c; }

static int mread(void *c, unsigned o, uint32_t *v)
{
  assert(c == &aux && v != NULL && o < 0x30 && (o & 3u) == 0);
  if (o == IIR) { *v = aux.iir; return 0; }
  if (o == LSR) { *v = aux.lsr; return 0; }
  if (o == MSR) { *v = aux.msr; return 0; }
  if (o == IO)
    {
      assert(aux.rx_pos < aux.rx_count);
      *v = aux.rx[aux.rx_pos++];
      if (aux.rx_pos == aux.rx_count) { aux.rx_pos = 0; aux.rx_count = 0; aux.lsr &= ~1u; }
      return 0;
    }
  *v = aux.regs[o / 4];
  return 0;
}
static int mwrite(void *c, unsigned o, uint32_t v)
{
  assert(c == &aux && o < 0x30 && (o & 3u) == 0);
  aux.regs[o / 4] = v;
  return 0;
}
static void mbarrier(void *c) { assert(c == &aux); }
static uint64_t mnow(void *c) { assert(c == &aux); return 0; }
static void mrelax(void *c) { assert(c == &aux); }

static struct bcm2835_aux_uart_ops_s uops =
  { mread, mwrite, mbarrier, mnow, mrelax, &aux };

static int notify(void *arg) { (void)arg; return 0; }

static uint64_t now_us(void *context)
{
  static uint64_t now;
  (void)context;
  return now++;
}

static void reset(void)
{
  memset(&aux, 0, sizeof(aux));
  memset(&gic, 0, sizeof(gic));
  memset(&disp, 0, sizeof(disp));
  memset(&owner, 0, sizeof(owner));
  memset(&slot_handler, 0, sizeof(slot_handler));
  gic.attach_error = 0;
  gic.detach_error = 0;
  interrupt_ctx = false;
  aux.regs[LCR / 4] = 3;
  aux.regs[BAUD / 4] = 0x1234;
  aux.lsr = 0x60; aux.msr = 0x10; aux.iir = 0xc1;
}

static void init_both(struct bcm2835_aux_uart_s *uart,
                      struct raspi4b_aux_uart_irq_s *session)
{
  struct raspi4b_aux_irq_config_s config =
    {
      .aux_base = 0xfe215000u,
      .aux_size = 8,
      .gic = { gic_attach, gic_detach, gic_enable, gic_disable, NULL },
      .mmio = { mmio_read, mmio_barrier, NULL }
    };
  assert(raspi4b_aux_irq_initialize(&owner, &config) == 0);
  memset(uart, 0, sizeof(*uart));
  memset(session, 0, sizeof(*session));
  assert(bcm2835_aux_uart_initialize(uart, &uops, 48000000) == 0);
  assert(bcm2835_aux_uart_configure(uart, 230400, false) == 0);
  assert(bcm2835_aux_uart_rx_prepare(uart, notify, NULL) == 0);
}

int main(void)
{
  struct bcm2835_aux_uart_s uart;
  struct raspi4b_aux_uart_irq_s session;
  struct raspi4b_bt_aux_irq_s bridge;
  struct raspi4b_bt_receive_s receive;

  /* The attach path validates its arguments. */
  reset();
  assert(raspi4b_aux_uart_irq_attach(NULL, &uart, &owner) == -EINVAL);
  assert(raspi4b_aux_uart_irq_attach(&session, NULL, &owner) == -EINVAL);
  assert(raspi4b_aux_uart_irq_attach(&session, &uart, NULL) == -EINVAL);
  assert(raspi4b_aux_uart_irq_detach(NULL) == -ENODEV);

  /* The BT bridge can retry detach after stop succeeded. */
  reset(); init_both(&uart, &session);
  memset(&bridge, 0, sizeof(bridge));
  memset(&receive, 0, sizeof(receive));
  assert(raspi4b_bt_aux_irq_initialize(
           &bridge, &owner, &session, now_us, NULL) == 0);
  assert(raspi4b_bt_aux_irq_receive(&bridge, &receive) == 0 &&
         receive.initialize != NULL && receive.start != NULL &&
         receive.read != NULL && receive.stop != NULL);
  assert(receive.initialize(receive.context, &uart) == 0);
  assert(receive.start(receive.context) == 0);
  gic.detach_error = -EIO;
  assert(receive.stop(receive.context) == -EIO && bridge.fault);
  gic.detach_error = 0;
  assert(raspi4b_bt_aux_irq_recover_close(&bridge) == -EUCLEAN);
  assert(raspi4b_aux_irq_recover_close(&owner) == 0);
  assert(raspi4b_bt_aux_irq_recover_close(&bridge) == 0 &&
         bridge.identity == NULL);

  /* A successful stop already clears the UART IRQ session; a later recover
   * must complete rather than returning ENODEV from the cleared session. */
  reset(); init_both(&uart, &session);
  memset(&bridge, 0, sizeof(bridge));
  memset(&receive, 0, sizeof(receive));
  assert(raspi4b_bt_aux_irq_initialize(
           &bridge, &owner, &session, now_us, NULL) == 0);
  assert(raspi4b_bt_aux_irq_receive(&bridge, &receive) == 0);
  assert(receive.initialize(receive.context, &uart) == 0);
  assert(receive.start(receive.context) == 0);
  assert(receive.stop(receive.context) == 0);
  assert(raspi4b_bt_aux_irq_recover_close(&bridge) == 0 &&
         bridge.identity == NULL);

  /* A running UART with RX interrupts enabled is rejected. */
  reset(); init_both(&uart, &session);
  assert(bcm2835_aux_uart_rx_enable(&uart) == 0);
  assert(raspi4b_aux_uart_irq_attach(&session, &uart, &owner) == -EBUSY);
  assert(bcm2835_aux_uart_rx_disable(&uart) == 0);

  /* Start arms the shared dispatcher before UART RX and stop masks UART
   * before releasing the shared line. */
  reset(); init_both(&uart, &session);
  assert(raspi4b_aux_uart_irq_start(&session) == -ENODEV);
  assert(raspi4b_aux_uart_irq_attach(&session, &uart, &owner) == 0);
  assert(raspi4b_aux_uart_irq_start(&session) == 0);
  assert(session.started && session.starts == 1 && gic.enabled &&
         uart.rx_enabled && aux.regs[IER / 4] == 1);
  assert(raspi4b_aux_uart_irq_start(&session) == -EBUSY);
  assert(raspi4b_aux_uart_irq_stop(&session) == 0);
  assert(!session.started && session.stops == 1 && !gic.enabled &&
         !uart.rx_enabled && aux.regs[IER / 4] == 0);
  assert(raspi4b_aux_uart_irq_stop(&session) == -EINVAL);

  assert(raspi4b_aux_uart_irq_detach(&session) == 0);
  assert(!owner.attached && !gic.attached && session.identity == NULL);

  /* The IRQ ring and its read helper preserve byte order and clear the
   * caller buffer on an empty timeout. */
  reset(); init_both(&uart, &session);
  assert(raspi4b_aux_uart_irq_attach(&session, &uart, &owner) == 0);
  assert(raspi4b_aux_uart_irq_start(&session) == 0);
  aux.iir = 0xc4;
  aux.lsr = 0x61;
  aux.rx[0] = 0x5a;
  aux.rx_count = 1;
  aux.rx_pos = 0;
  assert(owner.handlers[0].handle(owner.handlers[0].argument) == 0);
  unsigned char byte = 0;
  assert(raspi4b_aux_uart_irq_read(&session, &byte, 1, 100, now_us, NULL) == 0);
  assert(byte == 0x5a);
  memset(&byte, 0xaa, 1);
  assert(raspi4b_aux_uart_irq_read(&session, &byte, 1, 100, now_us, NULL) ==
         -ETIMEDOUT);
  assert(byte == 0);

  /* Attach succeeds and installs the UART slot with working callbacks. */
  reset(); init_both(&uart, &session);
  assert(raspi4b_aux_uart_irq_attach(&session, &uart, &owner) == 0);
  assert(session.identity == &session && session.attached && session.ready);
  assert((owner.active & 1u) != 0 && owner.handlers[0].pending != NULL &&
         owner.handlers[0].handle != NULL &&
         owner.handlers[0].quiesce != NULL);
  /* A second attach on the same session is rejected. */
  assert(raspi4b_aux_uart_irq_attach(&session, &uart, &owner) == -EINVAL);

  /* pending mirrors the UART IIR state; handle drains the FIFO. */
  assert(bcm2835_aux_uart_rx_enable(&uart) == 0);
  aux.iir = 0xc1;
  assert(owner.handlers[0].pending(owner.handlers[0].argument) == 0);
  aux.iir = 0xc4;
  aux.lsr = 0x61;
  aux.rx[0] = 0x5a; aux.rx_count = 1; aux.rx_pos = 0;
  assert(owner.handlers[0].pending(owner.handlers[0].argument) == 1);
  assert(owner.handlers[0].handle(owner.handlers[0].argument) == 0);
  assert(bcm2835_aux_uart_rx_ready(&uart) != 0);

  /* quiesce disables RX interrupts. */
  assert(owner.handlers[0].quiesce(owner.handlers[0].argument) == 0);
  assert(!uart.rx_enabled && aux.regs[IER / 4] == 0);

  /* Detach requires a quiet source and removes the slot. */
  aux.iir = 0xc1;
  assert(raspi4b_aux_uart_irq_detach(&session) == 0);
  assert((owner.active & 1u) == 0 && session.identity == NULL);
  assert(raspi4b_aux_uart_irq_detach(&session) == -ENODEV);

  puts("Raspberry Pi 4B AUX UART IRQ adapter tests passed.");
  return 0;
}
