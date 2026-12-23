/****************************************************************************
 * drivers/spi/bcm2711_spi_master.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spi/spi_transfer.h"
#include "bcm2711_spi.h"

#define BCM2711_SPI_MAX_TRANSFERS 16u
#define BCM2711_SPI_MAX_BYTES 65535u

struct bcm2711_spi_device_s
{
  uint32_t id; /* Exact OS device ID; never inferred from its low bits. */
  uint32_t maximum_frequency;
  unsigned int chip_select;
  unsigned int mode; /* Fixed board/peripheral mode 0..3. */
};

struct bcm2711_spi_master_config_s
{
  struct bcm2711_spi_ops_s ops;
  struct bcm2711_spi_device_s devices[2];
  unsigned int device_count; /* 1..2 explicit, distinct IDs and native CS. */
  uint32_t parent_hz; /* Continuously fixed, or ceiling for the explicit
                      * initialize_ceiling entry, under the BSP's lease.
                      */
  unsigned int poll_limit;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
};

struct bcm2711_spi_sequence_result_s
{
  struct bcm2711_spi_result_s group; /* Last attempted CS group. */
  size_t tx_bytes; /* Accepted FIFO bytes, not proof of peripheral receipt. */
  size_t rx_bytes; /* Complete input bytes, including discarded bytes. */
  unsigned int completed_transfers; /* Only whole successful CS groups. */
  unsigned int completed_groups;
};

struct bcm2711_spi_master_s
{
  struct bcm2711_spi_master_s *identity;
  struct bcm2711_spi_s core; /* Private: never publish/operate separately. */
  struct bcm2711_spi_ops_s io;
  struct bcm2711_spi_device_s devices[2];
  mutex_t mutex;
  struct bcm2711_spi_sequence_result_s last;
  uint64_t clock_last;
  unsigned int device_count;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
  int error;
  int sync_error;
  bool mutex_ready;
  bool ready;
  volatile bool lock_fault;
  bool clock_tracking;
  bool clock_fault;
};

/* Task-only, single-core flat build. Zero-initialize a resident, noncopyable
 * object. The BSP supplies exclusive/quiesced normal SPI ownership, mapping,
 * authorized wiring/pins and a continuously fixed parent clock, including
 * all failure/recovery paths. All callbacks are bounded and nonreentrant.
 * Initialize/uninitialize/recover only after ALL clients are quiesced.
 * Retain the object/resources after an error if identity remains non-NULL.
 * No node, generic spi_dev_s, DTB enable, probing or pin/clock change here.
 */
int bcm2711_spi_master_initialize(struct bcm2711_spi_master_s *master,
                                 const struct bcm2711_spi_master_config_s *config);
/* Same task, ownership and device contracts; config.parent_hz is a continuous
 * parent ceiling under bcm2711_spi_initialize_ceiling's timing contract.
 * All result groups report the bound with actual_frequency=0.
 */
int bcm2711_spi_master_initialize_ceiling(
                                 struct bcm2711_spi_master_s *master,
                                 const struct bcm2711_spi_master_config_s *config);
int bcm2711_spi_master_uninitialize(struct bcm2711_spi_master_s *master);

/* Uses the OS sequence description but returns errors directly, avoiding
 * spi_ops_s's void exchange/select methods. Explicit device ID, fixed mode,
 * eight bits, <=16 nonempty transfers and <=65535 TOTAL bytes. A nonzero
 * after-transfer delay is supported only on the CS-group final descriptor;
 * group-internal delay, hardware features and command/data GPIO requests
 * remain unsupported.
 * Every deselect=true ends a CS group; the final descriptor MUST deselect.
 * All descriptors/groups/capabilities/buffers are checked before MMIO.
 *
 * Snapshot all TX (NULL -> ff) before any bus operation, so exact/partial or
 * cross-transfer TX/RX aliases are safe. RX destinations must be disjoint
 * from master/sequence/descriptor storage. Overlapping RX buffers scatter in
 * descriptor order; later received bytes win. Two <=65535-byte CPU buffers
 * stage the entire request, allocated before all MMIO. No DMA retains them.
 * The caller keeps all descriptors and buffers valid/unchanged until return.
 *
 * One absolute wire deadline includes planning/allocation/gather and all CS
 * groups. Each core cleanup has its separate bounded stop/restore budget.
 * Scatter only complete received bytes, including an error prefix. Never
 * replay a transfer. last/error/sync_error are read only after client quiesce.
 * Mutex uncertainty quarantines all calls and requires external OS recovery;
 * clock rollback can retain a controller fault until explicit owner recovery.
 */
int bcm2711_spi_master_transfer(struct bcm2711_spi_master_s *master,
                               const struct spi_sequence_s *sequence);

/* Owner-only after verifying continued resource ownership and fixing cause.
 * Restore the stopped controller only; no replay, pin changes or electrical
 * recovery claim. Does not repair an uncertain mutex or reinitialize state.
 */
int bcm2711_spi_master_recover(struct bcm2711_spi_master_s *master);
