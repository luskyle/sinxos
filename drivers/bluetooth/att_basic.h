/****************************************************************************
 * drivers/bluetooth/att_basic.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define ATT_CID_FIXED 0x0004u
#define ATT_MAX_PDU 517u
#define ATT_MIN_MTU 23u

#define ATT_OP_ERROR_RESPONSE 0x01u
#define ATT_OP_EXCHANGE_MTU_REQUEST 0x02u
#define ATT_OP_EXCHANGE_MTU_RESPONSE 0x03u
#define ATT_OP_FIND_INFORMATION_REQUEST 0x04u
#define ATT_OP_FIND_INFORMATION_RESPONSE 0x05u
#define ATT_OP_FIND_BY_TYPE_VALUE_REQUEST 0x06u
#define ATT_OP_FIND_BY_TYPE_VALUE_RESPONSE 0x07u
#define ATT_OP_READ_BY_TYPE_REQUEST 0x08u
#define ATT_OP_READ_BY_TYPE_RESPONSE 0x09u
#define ATT_OP_READ_REQUEST 0x0au
#define ATT_OP_READ_RESPONSE 0x0bu
#define ATT_OP_READ_BLOB_REQUEST 0x0cu
#define ATT_OP_READ_BLOB_RESPONSE 0x0du
#define ATT_OP_READ_BY_GROUP_TYPE_REQUEST 0x10u
#define ATT_OP_READ_BY_GROUP_TYPE_RESPONSE 0x11u
#define ATT_OP_WRITE_REQUEST 0x12u
#define ATT_OP_WRITE_RESPONSE 0x13u
#define ATT_OP_PREPARE_WRITE_REQUEST 0x16u
#define ATT_OP_PREPARE_WRITE_RESPONSE 0x17u
#define ATT_OP_EXECUTE_WRITE_REQUEST 0x18u
#define ATT_OP_EXECUTE_WRITE_RESPONSE 0x19u
#define ATT_OP_NOTIFICATION 0x1bu
#define ATT_OP_INDICATION 0x1du
#define ATT_OP_CONFIRMATION 0x1eu
#define ATT_OP_WRITE_COMMAND 0x52u

#define ATT_ERROR_INVALID_HANDLE 0x01u
#define ATT_ERROR_READ_NOT_PERMITTED 0x02u
#define ATT_ERROR_WRITE_NOT_PERMITTED 0x03u
#define ATT_ERROR_INVALID_PDU 0x04u
#define ATT_ERROR_INSUFFICIENT_AUTHENTICATION 0x05u
#define ATT_ERROR_REQUEST_NOT_SUPPORTED 0x06u
#define ATT_ERROR_INVALID_OFFSET 0x07u
#define ATT_ERROR_INSUFFICIENT_AUTHORIZATION 0x08u
#define ATT_ERROR_PREPARE_QUEUE_FULL 0x09u
#define ATT_ERROR_ATTRIBUTE_NOT_FOUND 0x0au
#define ATT_ERROR_ATTRIBUTE_NOT_LONG 0x0bu
#define ATT_ERROR_INSUFFICIENT_ENCRYPTION_KEY_SIZE 0x0cu
#define ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH 0x0du
#define ATT_ERROR_UNLIKELY_ERROR 0x0eu
#define ATT_ERROR_INSUFFICIENT_ENCRYPTION 0x0fu
#define ATT_ERROR_UNSUPPORTED_GROUP_TYPE 0x10u
#define ATT_ERROR_INSUFFICIENT_RESOURCES 0x11u

struct att_pdu_s
{
  uint8_t opcode;
  const uint8_t *parameters; /* Aliases caller bytes. */
  uint16_t length;
};

struct att_error_response_s
{
  uint8_t request_opcode;
  uint16_t handle;
  uint8_t error_code;
};

struct att_handle_value_s
{
  uint16_t handle;
  const uint8_t *value; /* Aliases input PDU. */
  uint16_t value_length;
};

struct att_prepare_write_s
{
  uint16_t handle;
  uint16_t offset;
  const uint8_t *value; /* Aliases input PDU, 0..512 bytes. */
  uint16_t value_length;
};

struct att_read_blob_request_s
{
  uint16_t handle;
  uint16_t offset;
};

struct att_find_information_response_s
{
  uint8_t format; /* 1=handle+UUID16, 2=handle+UUID128. */
  uint16_t entry_size;
  uint16_t count;
  const uint8_t *entries; /* Aliases input response. */
};

struct att_find_by_type_value_request_s
{
  uint16_t start_handle;
  uint16_t end_handle;
  uint16_t attribute_type;
  const uint8_t *value; /* Aliases input request. */
  uint16_t value_length;
};

struct att_read_by_type_request_s
{
  uint16_t start_handle;
  uint16_t end_handle;
  uint8_t uuid_length; /* 2 or 16. */
  const uint8_t *uuid; /* Aliases input request. */
};

struct att_read_by_type_response_s
{
  uint8_t entry_length;
  uint16_t count;
  const uint8_t *entries; /* Equal-size records, aliases input response. */
};

/* Split one ATT PDU into opcode and parameter bytes. Length must be 1..517;
 * output changes only on success. Unknown opcodes remain available for typed
 * dispatchers to reject with -ENOMSG. */
int att_parse(const uint8_t *bytes, size_t length, struct att_pdu_s *pdu);

/* Typed decoders require exact opcodes and sizes. Error/Write response exact;
 * handle-value messages require at least the opcode plus little-endian handle.
 * Wrong opcode returns -ENOMSG, malformed input returns -EPROTO and failures
 * leave output unchanged. Value pointers alias the input buffer. */
int att_decode_error_response(const struct att_pdu_s *pdu,
                              struct att_error_response_s *response);
int att_decode_exchange_mtu(const struct att_pdu_s *pdu, uint8_t opcode,
                            uint16_t *mtu);
int att_decode_read_request(const struct att_pdu_s *pdu, uint16_t *handle);
int att_decode_find_information_request(
  const struct att_pdu_s *pdu, uint16_t *start_handle,
  uint16_t *end_handle);
int att_decode_read_blob_request(const struct att_pdu_s *pdu,
                                 struct att_read_blob_request_s *request);
int att_decode_read_response(const struct att_pdu_s *pdu,
                             struct att_handle_value_s *response);
int att_decode_write(const struct att_pdu_s *pdu, uint8_t opcode,
                     struct att_handle_value_s *write);
int att_decode_notification(const struct att_pdu_s *pdu, uint8_t opcode,
                            struct att_handle_value_s *notification);
int att_decode_write_response(const struct att_pdu_s *pdu);
int att_decode_confirmation(const struct att_pdu_s *pdu);
int att_decode_prepare_write(const struct att_pdu_s *pdu, uint8_t opcode,
                             struct att_prepare_write_s *prepare);
int att_decode_execute_write_request(const struct att_pdu_s *pdu,
                                     uint8_t *flags);
int att_decode_execute_write_response(const struct att_pdu_s *pdu);
int att_decode_find_information_response(
  const struct att_pdu_s *pdu, struct att_find_information_response_s *response);
int att_decode_find_by_type_value_request(
  const struct att_pdu_s *pdu,
  struct att_find_by_type_value_request_s *request);
int att_decode_find_by_type_value_response(
  const struct att_pdu_s *pdu, const uint8_t **pairs,
  uint16_t *pair_count);
int att_decode_read_by_type_request(
  const struct att_pdu_s *pdu, struct att_read_by_type_request_s *request);
int att_decode_read_by_type_response(
  const struct att_pdu_s *pdu, struct att_read_by_type_response_s *response);
int att_decode_read_by_group_type_request(
  const struct att_pdu_s *pdu, struct att_read_by_type_request_s *request);
int att_decode_read_by_group_type_response(
  const struct att_pdu_s *pdu, struct att_read_by_type_response_s *response);

/* Encoders validate fixed/variable sizes, 0..516-byte parameters, ATT_MTU
 * minimum 23 for Exchange MTU, output capacity, wrap and output/length aliases
 * before writing. Values may overlap output and are moved safely. */
int att_encode_error_response(uint8_t request_opcode, uint16_t handle,
                              uint8_t error_code, uint8_t *output,
                              size_t capacity, size_t *output_length);
int att_encode_exchange_mtu(uint8_t opcode, uint16_t mtu, uint8_t *output,
                            size_t capacity, size_t *output_length);
int att_encode_read_request(uint16_t handle, uint8_t *output, size_t capacity,
                            size_t *output_length);
int att_encode_read_blob_request(uint16_t handle, uint16_t offset,
                                 uint8_t *output, size_t capacity,
                                 size_t *output_length);
int att_encode_read_response(const uint8_t *value, size_t value_length,
                             uint8_t *output, size_t capacity,
                             size_t *output_length);
int att_encode_write(uint8_t opcode, uint16_t handle, const uint8_t *value,
                     size_t value_length, uint8_t *output, size_t capacity,
                     size_t *output_length);
int att_encode_write_response(uint8_t *output, size_t capacity,
                              size_t *output_length);
int att_encode_notification(uint8_t opcode, uint16_t handle,
                            const uint8_t *value, size_t value_length,
                            uint8_t *output, size_t capacity,
                            size_t *output_length);
int att_encode_confirmation(uint8_t *output, size_t capacity,
                            size_t *output_length);
int att_encode_prepare_write(uint8_t opcode, uint16_t handle,
                             uint16_t offset, const uint8_t *value,
                             size_t value_length, uint8_t *output,
                             size_t capacity, size_t *output_length);
int att_encode_execute_write_request(uint8_t flags, uint8_t *output,
                                     size_t capacity, size_t *output_length);
int att_encode_execute_write_response(uint8_t *output, size_t capacity,
                                      size_t *output_length);
int att_encode_find_information_request(
  uint16_t start_handle, uint16_t end_handle, uint8_t *output,
  size_t capacity, size_t *output_length);
int att_encode_find_information_response(
  uint8_t format, const uint8_t *entries, size_t entries_length,
  uint8_t *output, size_t capacity, size_t *output_length);
int att_encode_find_by_type_value_request(
  uint16_t start_handle, uint16_t end_handle, uint16_t attribute_type,
  const uint8_t *value, size_t value_length, uint8_t *output,
  size_t capacity, size_t *output_length);
int att_encode_find_by_type_value_response(
  const uint8_t *pairs, size_t pairs_length, uint8_t *output,
  size_t capacity, size_t *output_length);
int att_encode_read_by_type_request(
  uint16_t start_handle, uint16_t end_handle, const uint8_t *uuid,
  size_t uuid_length, uint8_t *output, size_t capacity,
  size_t *output_length);
int att_encode_read_by_type_response(
  uint8_t entry_length, const uint8_t *entries, size_t entries_length,
  uint8_t *output, size_t capacity, size_t *output_length);
int att_encode_read_by_group_type_request(
  uint16_t start_handle, uint16_t end_handle, const uint8_t *uuid,
  size_t uuid_length, uint8_t *output, size_t capacity,
  size_t *output_length);
int att_encode_read_by_group_type_response(
  uint8_t entry_length, const uint8_t *entries, size_t entries_length,
  uint8_t *output, size_t capacity, size_t *output_length);
