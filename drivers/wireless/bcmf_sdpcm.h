/****************************************************************************
 * drivers/wireless/bcmf_sdpcm.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcmf_firmware.h"
#include "bcmf_bdc.h"

#define BCMF_SDPCM_FRAME_MAX 9216u
#define BCMF_CDC_DATA_MAX    8192u
/* Includes the 16-byte CDC header, excludes the SDPCM header/padding. */
#define BCMF_CDC_TX_MAX      1518u

/* Serialized polling transport for a caller-owned, running Function 2.
 * Uses SDPCM v4 control/data frames. Optional synchronous receive callbacks
 * borrow validated BDC/event views until they return. They must not reenter
 * the session. A transfer/header
 * error poisons the session: discard it and reset the chip before reuse.
 * Buffers belong to the session, so do not allocate it on a small task stack.
 */

struct bcmf_sdpcm_rx_ops_s
{
  int (*event)(void *context, const struct bcmf_event_s *event);
  int (*data)(void *context, const struct bcmf_bdc_view_s *view);
  void *context;
};

struct bcmf_sdpcm_s
{
  struct bcmf_sdio_bus_s *bus;
  struct bcmf_firmware_ops_s ops;
  struct bcmf_sdpcm_rx_ops_s receive;
  uint8_t rx[BCMF_SDPCM_FRAME_MAX + 512u];
  uint8_t tx[BCMF_SDPCM_FRAME_MAX];
  uint16_t request_id;
  uint8_t tx_sequence;
  uint8_t rx_sequence;
  uint8_t credit;
  uint8_t flow;
  uint32_t firmware_status;
  uint32_t reply_size;
  uint32_t reply_command;
  uint32_t reply_flags;
  size_t reply_payload;
  unsigned int tx_frames;
  unsigned int rx_frames;
  unsigned int event_frames;
  unsigned int data_frames;
  unsigned int tx_data_frames;
  unsigned int rx_body_errors;
  unsigned int stale_frames;
  unsigned int stage;
  bool failed;
  bool busy;
};

int bcmf_sdpcm_initialize(struct bcmf_sdpcm_s *session,
                          struct bcmf_sdio_bus_s *bus,
                          const struct bcmf_firmware_ops_s *ops);

/* Query one interface-0 iovar. Output stays unchanged on error; *length is
 * zero on error. A response must match command, request ID and interface,
 * fit the declared SDPCM and CDC lengths, and report successful status.
 * The transaction is bounded to 200 receive attempts with 10 ms pauses.
 */

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *session, const char *name,
                    void *output, size_t capacity, size_t *length);

/* SET_VAR has no caller output. Match its command/ID/interface and
 * status; the echoed CDC buffer length need not describe an ACK payload.
 * The SET flag selects the request operation; replies may clear it.
 * Input plus its NUL-terminated name must fit BCMF_CDC_DATA_MAX.
 */
int bcmf_cdc_setvar(struct bcmf_sdpcm_s *session, const char *name,
                    const void *input, size_t length);

/* Raw interface-0 CDC command, including GET commands carrying an input
 * argument. GET returns only a validated reply; SET has no caller output.
 * Use separate caller buffers, not the session's internal rx/tx arrays.
 */
int bcmf_cdc_ioctl(struct bcmf_sdpcm_s *session, uint32_t command, bool set,
                   const void *input, size_t input_length,
                   void *output, size_t capacity, size_t *length);

int bcmf_sdpcm_set_receive(struct bcmf_sdpcm_s *session,
                           const struct bcmf_sdpcm_rx_ops_s *ops);

/* Poll one frame. 0 means a frame/credit/control reply was consumed; EAGAIN
 * means empty FIFO. A bad BDC/event body is consumed and reported without
 * poisoning the transport. SDPCM/FIFO errors still require chip reset.
 */
int bcmf_sdpcm_poll(struct bcmf_sdpcm_s *session);

/* Nonblocking enqueue to Function 2: EAGAIN means no credit or priority flow
 * control, and performs no write. Completion means FIFO submission, not
 * RF delivery. The caller must establish association and run the RX pump.
 */
int bcmf_sdpcm_send_data(struct bcmf_sdpcm_s *session, const void *frame,
                         size_t length, unsigned int priority);
