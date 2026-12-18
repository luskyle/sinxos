/****************************************************************************
 * drivers/storage/scsi.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define SCSI_SENSE_MAX 252u
#define SCSI_READ_MAX 65536u

struct scsi_command_result_s
{
  unsigned int status; /* 0 command passed, 1 command failed. */
  size_t relevant;
};

struct scsi_io_s
{
  /* Synchronous, serialized Data-In/no-data commands only. CPU memory,
   * never an assumed DMA address. Nonzero positive returns are errors.
   * On return 0, report only validated wire data in result.relevant.
   */
  int (*command)(void *context, const uint8_t *cdb, size_t cdb_length,
                  void *data, size_t length, struct scsi_command_result_s *result);
  void *context;
  size_t max_transfer; /* 252..65536, at most caller CPU staging capacity. */
};

struct scsi_sense_s
{
  bool valid;
  bool deferred;
  bool descriptor;
  uint8_t key;
  uint8_t asc;
  uint8_t ascq;
};

struct scsi_info_s
{
  uint64_t blocks;
  uint32_t block_size;
  bool removable;
  bool capacity16;
  bool protection_enabled;
  uint8_t protection_type;
  uint8_t capacity_basis;
  uint8_t version;
  char vendor[9];
  char product[17];
  char revision[5];
};

struct scsi_error_s
{
  uint8_t opcode; /* Original command, even when REQUEST SENSE fails. */
  int command_error;
  int sense_error;
  struct scsi_sense_s sense;
};

struct scsi_device_s
{
  struct scsi_device_s *self;
  struct scsi_io_s io;
  void *staging; /* Independent CPU storage; never use a small kernel stack. */
  size_t staging_size;
  struct scsi_info_s info;
  struct scsi_error_s last_error;
  uint64_t generation;
  bool ready;
  bool busy;
};

/* Parse complete fixed70/71 (>=18) or descriptor72/73 (>=8) sense data.
 * Validate declared lengths and the whole descriptor walk; ignore padding.
 * Output changes only on success. No sense command or retry is issued.
 */
int scsi_parse_sense(const void *data, size_t length, struct scsi_sense_s *sense);
/* Zero-initialize, keep this exact object and independent staging alive,
 * serialize all calls with the underlying transport/controller owner.
 * Initialization does no I/O. Copied objects are not handles.
 */
int scsi_initialize(struct scsi_device_s *device, const struct scsi_io_s *io,
                      void *staging, size_t staging_size);
/* INQUIRY -> TEST UNIT READY -> CAPACITY10 -> CAPACITY16 if required.
 * Only publish new geometry after all checks. Any command/protocol failure
 * invalidates ready. Known command failure requests sense ONCE, never
 * recursively, and never replays the original command. Transient/changed
 * media requires a new explicit probe; transport recovery belongs to owner.
 */
int scsi_probe(struct scsi_device_s *device);
/* Read whole logical blocks, using READ10 and READ16 with bounded chunks.
 * No writes, mode changes, media locks, START/STOP or implicit probing.
 * On failure earlier validated chunks remain in output and *completed
 * counts exactly those blocks; the failed chunk stays private in staging.
 * Any I/O/protocol error invalidates ready until an explicit new probe.
 * Whole-request range/capacity/overflow/alias preflight precedes any I/O.
 * A preflight rejection leaves buffer and *completed unchanged; after
 * preflight, *completed starts at zero (including a zero-block request).
 */
int scsi_read(struct scsi_device_s *device, uint64_t lba, size_t blocks,
                void *buffer, size_t capacity, size_t *completed);
