/****************************************************************************
 * drivers/mmc/sdhci_sdio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define SDHCI_SDIO_STAGE_IDLE     0u
#define SDHCI_SDIO_STAGE_COMMAND  1u
#define SDHCI_SDIO_STAGE_DATA     2u
#define SDHCI_SDIO_STAGE_COMPLETE 3u
#define SDHCI_SDIO_STAGE_RECOVER  4u
#define SDHCI_SDIO_STAGE_DONE     5u

struct sdhci_sdio_ops_s
{
  uint32_t (*read)(void *context, unsigned int offset);
  void (*write)(void *context, unsigned int offset, uint32_t value);
  void (*delay_us)(void *context, unsigned int microseconds);
  void *context;
};

struct sdhci_sdio_config_s
{
  uint32_t capabilities;
  uint32_t base_clock_hz;
};

/* Optional blocking event transport. The caller serializes host operations,
 * attaches sdhci_sdio_interrupt() to the validated controller IRQ, and keeps
 * the host and callbacks alive until the IRQ is disabled and detached.
 * lock/unlock exclude that IRQ; wait must retain notifications sent before
 * sleeping, return 0 on wake or a negative errno, and have a bounded timeout.
 * notify is IRQ-safe. time_us is a monotonic unsigned microsecond counter.
 * The event transport must be fresh or drained each time IRQs are enabled.
 */

struct sdhci_sdio_event_ops_s
{
  unsigned long (*lock)(void *context);
  void (*unlock)(void *context, unsigned long flags);
  int (*wait)(void *context, unsigned int timeout_us);
  int (*notify)(void *context);
  uint64_t (*time_us)(void *context);
  /* Optional IRQ-safe notification when CARD_INT becomes pending. This is
   * independent of the command/PIO notify token and must not access SDIO
   * registers. Do not initialize or edit it while the IRQ is enabled. */
  int (*function_notify)(void *context);
  void *context;
};

struct sdhci_sdio_host_s
{
  struct sdhci_sdio_ops_s ops;
  uint32_t version;
  uint32_t capabilities;
  uint32_t base_clock_hz;
  uint32_t last_status;
  uint32_t last_response;
  unsigned int last_data_stage;
  struct sdhci_sdio_event_ops_s event;
  bool irq_enabled;
  bool irq_notified;
  int irq_error;
  unsigned int irq_count;
  unsigned int irq_waits;
  unsigned int card_irq_count;
  bool card_irq_pending;
  uint32_t card_irq_signal;
  bool function_irq_enabled;
};

/* Enable after polled initialization, with controller signals masked and
 * no operation in flight. No SDIO function/card IRQ is enabled by this API.
 * Disable before reinitializing or releasing any callback/IRQ resources.
 */

int sdhci_sdio_enable_irq(struct sdhci_sdio_host_s *host,
                          const struct sdhci_sdio_event_ops_s *event);
void sdhci_sdio_disable_irq(struct sdhci_sdio_host_s *host);
/* Retry-safe shutdown for controller owners. Unlike disable_irq(), this
 * returns an error and keeps irq_enabled plus the callback context until a
 * fresh CCCR.IENx readback is zero and both CARD_INT mask bits read back
 * clear. A failed hardware write/readback is not treated as detach consent. */
int sdhci_sdio_recover_close(struct sdhci_sdio_host_s *host);
int sdhci_sdio_interrupt(struct sdhci_sdio_host_s *host);

/* Enable one CCCR function interrupt only while the host event channel is
 * active. CCCR.IENx bit 0 is the master enable; function bits 1..7 are
 * independent. The host CARD_INT bit is kept in both Status Enable and
 * Signal Enable and survives command waits. Function disable clears the
 * master and host bits only when the last enabled function is removed.
 * Per-function device registers and the pending acknowledge remain the
 * function driver's responsibility. */
int sdhci_sdio_enable_function_irq(struct sdhci_sdio_host_s *host,
                                   unsigned int function);
int sdhci_sdio_disable_function_irq(struct sdhci_sdio_host_s *host,
                                    unsigned int function);
int sdhci_sdio_function_irq_pending(struct sdhci_sdio_host_s *host,
                                    uint8_t *pending);
/* Wait for a host CARD_INT notification. The ISR masks the host CARD_INT
 * signal and leaves the device pending source for the serialized caller.
 * Zero means a source is pending and must be consumed before ACK. Timeout
 * keeps the configured function interrupt armed for a later call. */
int sdhci_sdio_wait_function_irq(struct sdhci_sdio_host_s *host,
                                 unsigned int timeout_us);
/* Re-arm CARD_INT after a serialized caller has confirmed that the device
 * interrupt source is no longer pending. This is idempotent when no host
 * CARD_INT is pending and does not acknowledge a device register. It closes
 * the stale/spurious CARD_INT window that otherwise leaves the host signal
 * masked after the source deasserted before CCCR.INTx was read. */
int sdhci_sdio_rearm_function_irq(struct sdhci_sdio_host_s *host);
int sdhci_sdio_function_irq_ack(struct sdhci_sdio_host_s *host);

struct sdhci_sdio_info_s
{
  uint32_t ocr;
  uint32_t rca;
  unsigned int function_count;
  uint8_t cccr[16];
  uint32_t cis_pointer;
  uint8_t cis[8];
  uint8_t fbr[8];
  unsigned int stage;
};

int sdhci_sdio_initialize(struct sdhci_sdio_host_s *host,
                          const struct sdhci_sdio_ops_s *ops,
                          const struct sdhci_sdio_config_s *config,
                          struct sdhci_sdio_info_s *info);
int sdhci_sdio_read_byte(struct sdhci_sdio_host_s *host,
                         unsigned int function, uint32_t address,
                         uint8_t *value, uint8_t *flags);
int sdhci_sdio_write_byte(struct sdhci_sdio_host_s *host,
                          unsigned int function, uint32_t address,
                          uint8_t value, uint8_t *flags);
int sdhci_sdio_set_bus_width(struct sdhci_sdio_host_s *host,
                              unsigned int width);

/* CMD53 data transfers.  A zero block_size selects SDIO byte mode and
 * length must be 1..512.  A nonzero block_size selects block mode and
 * length must be an exact multiple of block_size, with at most 511 blocks.
 * Output flags is updated when an R5 response is available.  Buffer contents
 * are undefined after a data-phase error.
 */

int sdhci_sdio_read_extended(struct sdhci_sdio_host_s *host,
                             unsigned int function, uint32_t address,
                             void *buffer, size_t length, size_t block_size,
                             bool increment_address, uint8_t *flags);
int sdhci_sdio_write_extended(struct sdhci_sdio_host_s *host,
                              unsigned int function, uint32_t address,
                              const void *buffer, size_t length,
                              size_t block_size, bool increment_address,
                              uint8_t *flags);
