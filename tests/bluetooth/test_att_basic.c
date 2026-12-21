/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/att_basic.h"

static void parsing_and_decoding(void)
{
  uint8_t bytes[517];
  struct att_pdu_s pdu, sentinel;
  memset(bytes, 0, sizeof(bytes));
  bytes[0] = ATT_OP_ERROR_RESPONSE;
  bytes[1] = ATT_OP_READ_REQUEST;
  bytes[2] = 0x34; bytes[3] = 0x12;
  bytes[4] = 0x0a;
  assert(!att_parse(bytes, 5, &pdu) && pdu.opcode == 1 &&
         pdu.length == 4 && pdu.parameters == bytes + 1);
  struct att_error_response_s error, error_sentinel;
  memset(&error_sentinel, 0xa5, sizeof(error_sentinel));
  error = error_sentinel;
  assert(!att_decode_error_response(&pdu, &error) &&
         error.request_opcode == ATT_OP_READ_REQUEST &&
         error.handle == 0x1234 && error.error_code == 0x0a);
  bytes[0] = ATT_OP_READ_REQUEST;
  assert(!att_parse(bytes, 5, &pdu));
  error = error_sentinel;
  assert(att_decode_error_response(&pdu, &error) == -ENOMSG &&
         !memcmp(&error, &error_sentinel, sizeof(error)));
  bytes[0] = ATT_OP_ERROR_RESPONSE;
  assert(!att_parse(bytes, 4, &pdu) &&
         att_decode_error_response(&pdu, &error) == -EPROTO &&
         !memcmp(&error, &error_sentinel, sizeof(error)));

  bytes[0] = ATT_OP_EXCHANGE_MTU_REQUEST;
  bytes[1] = 0xf7; bytes[2] = 0x01;
  uint16_t mtu = 0;
  assert(!att_parse(bytes, 3, &pdu) &&
         !att_decode_exchange_mtu(&pdu, ATT_OP_EXCHANGE_MTU_REQUEST,
                                  &mtu) && mtu == 0x01f7);
  assert(att_decode_exchange_mtu(&pdu, ATT_OP_EXCHANGE_MTU_RESPONSE,
                                 &mtu) == -ENOMSG);
  bytes[1] = 22; bytes[2] = 0;
  assert(!att_parse(bytes, 3, &pdu) &&
         att_decode_exchange_mtu(&pdu, ATT_OP_EXCHANGE_MTU_REQUEST,
                                 &mtu) == -EPROTO && mtu == 0x01f7);
  bytes[0] = ATT_OP_EXCHANGE_MTU_RESPONSE;
  bytes[1] = 23; bytes[2] = 0;
  assert(!att_parse(bytes, 3, &pdu) &&
         !att_decode_exchange_mtu(&pdu, ATT_OP_EXCHANGE_MTU_RESPONSE,
                                  &mtu) && mtu == 23);

  bytes[0] = ATT_OP_READ_REQUEST;
  bytes[1] = 0x04; bytes[2] = 0x00;
  uint16_t handle = 9;
  assert(!att_parse(bytes, 3, &pdu) &&
         !att_decode_read_request(&pdu, &handle) && handle == 4);
  assert(!att_parse(bytes, 2, &pdu) &&
         att_decode_read_request(&pdu, &handle) == -EPROTO && handle == 4);

  bytes[0] = ATT_OP_READ_BLOB_REQUEST;
  bytes[1] = 0x22; bytes[2] = 0x00;
  bytes[3] = 0x80; bytes[4] = 0x01;
  struct att_read_blob_request_s blob, blob_sentinel;
  memset(&blob_sentinel, 0xa5, sizeof(blob_sentinel));
  blob = blob_sentinel;
  assert(!att_parse(bytes, 5, &pdu) &&
         !att_decode_read_blob_request(&pdu, &blob) &&
         blob.handle == 0x22 && blob.offset == 0x0180);
  blob = blob_sentinel;
  assert(!att_parse(bytes, 4, &pdu) &&
         att_decode_read_blob_request(&pdu, &blob) == -EPROTO &&
         !memcmp(&blob, &blob_sentinel, sizeof(blob)));
  bytes[0] = ATT_OP_READ_REQUEST;
  assert(!att_parse(bytes, 5, &pdu));
  blob = blob_sentinel;
  assert(att_decode_read_blob_request(&pdu, &blob) == -ENOMSG &&
         !memcmp(&blob, &blob_sentinel, sizeof(blob)));

  bytes[0] = ATT_OP_READ_RESPONSE;
  bytes[1] = 0xaa; bytes[2] = 0xbb;
  struct att_handle_value_s value, value_sentinel;
  memset(&value_sentinel, 0x5a, sizeof(value_sentinel));
  value = value_sentinel;
  assert(!att_parse(bytes, 3, &pdu) &&
         !att_decode_read_response(&pdu, &value) &&
         value.handle == 0 && value.value == bytes + 1 &&
         value.value_length == 2 && value.value[1] == 0xbb);
  bytes[0] = ATT_OP_READ_BLOB_RESPONSE;
  assert(!att_parse(bytes, 1, &pdu) &&
         !att_decode_read_response(&pdu, &value) &&
         value.value == bytes + 1 && value.value_length == 0);
  bytes[0] = ATT_OP_WRITE_RESPONSE;
  value = value_sentinel;
  assert(!att_parse(bytes, 1, &pdu) &&
         att_decode_read_response(&pdu, &value) == -ENOMSG &&
         !memcmp(&value, &value_sentinel, sizeof(value)));

  bytes[0] = ATT_OP_WRITE_REQUEST;
  bytes[1] = 0x10; bytes[2] = 0x00;
  bytes[3] = 0xcc;
  assert(!att_parse(bytes, 4, &pdu) &&
         !att_decode_write(&pdu, ATT_OP_WRITE_REQUEST, &value) &&
         value.handle == 0x10 && value.value == bytes + 3 &&
         value.value_length == 1 && value.value[0] == 0xcc);
  assert(att_decode_write(&pdu, ATT_OP_WRITE_COMMAND, &value) == -ENOMSG);
  assert(att_decode_write(&pdu, ATT_OP_READ_REQUEST, &value) == -EINVAL);
  bytes[0] = ATT_OP_WRITE_COMMAND;
  bytes[3] = 0xdd;
  assert(!att_parse(bytes, 4, &pdu) &&
         !att_decode_write(&pdu, ATT_OP_WRITE_COMMAND, &value) &&
         value.value[0] == 0xdd);
  assert(!att_parse(bytes, 2, &pdu) &&
         att_decode_write(&pdu, ATT_OP_WRITE_COMMAND, &value) == -EPROTO &&
         value.value[0] == 0xdd);

  bytes[0] = ATT_OP_INDICATION;
  bytes[1] = 0x20; bytes[2] = 0x00; bytes[3] = 0xee;
  assert(!att_parse(bytes, 4, &pdu) &&
         !att_decode_notification(&pdu, ATT_OP_INDICATION, &value) &&
         value.handle == 0x20 && value.value_length == 1 &&
         value.value[0] == 0xee);
  assert(att_decode_notification(&pdu, ATT_OP_NOTIFICATION, &value) ==
         -ENOMSG);
  assert(att_decode_notification(&pdu, ATT_OP_WRITE_COMMAND, &value) ==
         -EINVAL);

  bytes[0] = ATT_OP_WRITE_RESPONSE;
  assert(!att_parse(bytes, 1, &pdu) && !att_decode_write_response(&pdu));
  assert(!att_parse(bytes, 2, &pdu) &&
         att_decode_write_response(&pdu) == -EPROTO);
  bytes[0] = ATT_OP_ERROR_RESPONSE;
  assert(!att_parse(bytes, 1, &pdu) &&
         att_decode_write_response(&pdu) == -ENOMSG);
  bytes[0] = ATT_OP_CONFIRMATION;
  assert(!att_parse(bytes, 1, &pdu) && !att_decode_confirmation(&pdu));
  assert(!att_parse(bytes, 2, &pdu) &&
         att_decode_confirmation(&pdu) == -EPROTO);
  bytes[0] = ATT_OP_WRITE_RESPONSE;
  assert(!att_parse(bytes, 1, &pdu) &&
         att_decode_confirmation(&pdu) == -ENOMSG);
  assert(att_decode_write_response(NULL) == -EINVAL);
  assert(att_decode_confirmation(NULL) == -EINVAL);

  bytes[0] = 0xff;
  assert(!att_parse(bytes, 1, &pdu) && pdu.opcode == 0xff && pdu.length == 0);
  assert(att_parse(NULL, 1, &pdu) == -EINVAL);
  assert(att_parse(bytes, 1, NULL) == -EINVAL);
  assert(att_parse(bytes, 0, &pdu) == -EPROTO);
  assert(att_parse(bytes, sizeof(bytes) + 1, &pdu) == -EPROTO);
  assert(att_parse(bytes, 1, (struct att_pdu_s *)bytes) == -EINVAL);
  assert(att_decode_error_response(NULL, &error) == -EINVAL);
  assert(att_decode_error_response(&pdu, NULL) == -EINVAL);
  assert(att_decode_exchange_mtu(&pdu, ATT_OP_EXCHANGE_MTU_REQUEST, NULL) ==
         -EINVAL);
  assert(att_decode_write(&pdu, ATT_OP_WRITE_REQUEST, NULL) == -EINVAL);
  sentinel = pdu;
  assert(att_parse(bytes, sizeof(bytes) + 1, &pdu) == -EPROTO &&
         !memcmp(&pdu, &sentinel, sizeof(pdu)));
}

static void encoders(void)
{
  uint8_t output[32], sentinel[32];
  size_t length = 99;
  const uint8_t value[] = {0xaa, 0xbb, 0xcc};
  assert(!att_encode_error_response(0x0a, 0x1234, 0x0c, output,
                                    sizeof(output), &length) && length == 5);
  const uint8_t error[] = {1, 0x0a, 0x34, 0x12, 0x0c};
  assert(!memcmp(output, error, sizeof(error)));
  assert(!att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_REQUEST, 23, output,
                                  sizeof(output), &length) && length == 3);
  const uint8_t exchange[] = {2, 23, 0};
  assert(!memcmp(output, exchange, sizeof(exchange)));
  assert(!att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_RESPONSE, 517, output,
                                  sizeof(output), &length) && length == 3 &&
         output[0] == 3 && output[1] == 0x05 && output[2] == 2);
  assert(att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_REQUEST, 22, output,
                                 sizeof(output), &length) == -EINVAL);
  assert(att_encode_exchange_mtu(ATT_OP_WRITE_REQUEST, 23, output,
                                 sizeof(output), &length) == -EINVAL);

  assert(!att_encode_read_request(0x1234, output, sizeof(output), &length) &&
         length == 3 && output[0] == 0x0a && output[1] == 0x34 &&
         output[2] == 0x12);
  assert(!att_encode_read_blob_request(0x0203, 0x0180, output,
                                       sizeof(output), &length) && length == 5);
  const uint8_t blob[] = {0x0c, 0x03, 0x02, 0x80, 0x01};
  assert(!memcmp(output, blob, sizeof(blob)));

  assert(!att_encode_read_response(value, sizeof(value), output,
                                   sizeof(output), &length) && length == 4 &&
         output[0] == 0x0b && !memcmp(output + 1, value, 3));
  assert(!att_encode_write(ATT_OP_WRITE_REQUEST, 0x1234, value, 3, output,
                           sizeof(output), &length) && length == 6 &&
         output[0] == 0x12 && output[1] == 0x34 && output[2] == 0x12 &&
         output[3] == 0xaa);
  assert(!att_encode_write(ATT_OP_WRITE_COMMAND, 0x1234, NULL, 0, output,
                           sizeof(output), &length) && length == 3 &&
         output[0] == 0x52);
  assert(att_encode_write(ATT_OP_READ_REQUEST, 1, value, 3, output,
                          sizeof(output), &length) == -EINVAL);
  assert(!att_encode_write_response(output, sizeof(output), &length) &&
         length == 1 && output[0] == 0x13);
  assert(!att_encode_notification(ATT_OP_NOTIFICATION, 0x20, value, 3,
                                  output, sizeof(output), &length) &&
         length == 6 && output[0] == 0x1b && output[1] == 0x20 &&
         output[3] == 0xaa);
  assert(!att_encode_notification(ATT_OP_INDICATION, 0x20, NULL, 0,
                                  output, sizeof(output), &length) &&
         length == 3 && output[0] == 0x1d);
  assert(att_encode_notification(ATT_OP_WRITE_REQUEST, 1, value, 3, output,
                                 sizeof(output), &length) == -EINVAL);
  assert(!att_encode_confirmation(output, sizeof(output), &length) &&
         length == 1 && output[0] == 0x1e);

  output[0] = 0x11; output[1] = 0x22; output[2] = 0x33;
  assert(!att_encode_read_response(output, 3, output, sizeof(output),
                                   &length) && length == 4 &&
         output[0] == 0x0b && output[1] == 0x11 && output[3] == 0x33);
  output[0] = 0x44; output[1] = 0x55; output[2] = 0x66;
  assert(!att_encode_write(ATT_OP_WRITE_REQUEST, 1, output, 3, output,
                           sizeof(output), &length) && output[3] == 0x44 &&
         output[5] == 0x66);

  memset(output, 0x5a, sizeof(output));
  memcpy(sentinel, output, sizeof(output));
  assert(att_encode_read_request(1, output, 2, &length) == -ENOSPC &&
         !memcmp(output, sentinel, sizeof(output)) && length == 6);
  assert(att_encode_write_response(output, 0, &length) == -ENOSPC);
  assert(att_encode_confirmation(output, sizeof(output), NULL) == -EINVAL);
  assert(att_encode_confirmation(output, sizeof(output),
                                 (size_t *)output) == -EINVAL);
  assert(att_encode_read_request(1, NULL, 3, &length) == -EINVAL);
  assert(att_encode_read_response(NULL, 1, output, sizeof(output),
                                  &length) == -EINVAL);
  assert(att_encode_read_response(value, ATT_MAX_PDU, output,
                                  sizeof(output), &length) == -EINVAL);
  assert(!memcmp(output, sentinel, sizeof(output)));

  uint8_t large_value[ATT_MAX_PDU - 1] = {0};
  uint8_t large_output[ATT_MAX_PDU];
  assert(!att_encode_read_response(large_value, sizeof(large_value),
                                   large_output, sizeof(large_output), &length) &&
         length == ATT_MAX_PDU);
  assert(att_encode_read_response(large_value, sizeof(large_value) + 1,
                                  large_output, sizeof(large_output), &length) ==
         -EINVAL);
  assert(!att_encode_write(ATT_OP_WRITE_REQUEST, 1, large_value,
                           ATT_MAX_PDU - 3, large_output,
                           sizeof(large_output), &length) &&
         length == ATT_MAX_PDU);
  assert(att_encode_write(ATT_OP_WRITE_REQUEST, 1, large_value,
                          ATT_MAX_PDU - 2, large_output,
                          sizeof(large_output), &length) == -EINVAL);
}

static void discovery_pdus(void)
{
  uint8_t bytes[520], output[32];
  struct att_pdu_s pdu;
  size_t length = 99;
  memset(bytes, 0, sizeof(bytes));

  const uint8_t find_info[] =
    {0x05, 1, 0x01, 0, 0x03, 0x28, 0x02, 0, 0x00, 0x2a};
  memcpy(bytes, find_info, sizeof(find_info));
  struct att_find_information_response_s info, info_sentinel;
  memset(&info_sentinel, 0xa5, sizeof(info_sentinel));
  info = info_sentinel;
  assert(!att_parse(bytes, sizeof(find_info), &pdu) &&
         !att_decode_find_information_response(&pdu, &info) &&
         info.format == 1 && info.entry_size == 4 && info.count == 2 &&
         info.entries == bytes + 2 && info.entries[4] == 2);
  bytes[1] = 2;
  info = info_sentinel;
  assert(!att_parse(bytes, sizeof(find_info), &pdu) &&
         att_decode_find_information_response(&pdu, &info) == -EPROTO &&
         !memcmp(&info, &info_sentinel, sizeof(info)));
  bytes[1] = 0;
  assert(!att_parse(bytes, sizeof(find_info), &pdu) &&
         att_decode_find_information_response(&pdu, &info) == -EPROTO);
  bytes[1] = 1;
  assert(!att_parse(bytes, sizeof(find_info) - 1, &pdu) &&
         att_decode_find_information_response(&pdu, &info) == -EPROTO);

  uint8_t format2[20] = {0x05, 2};
  for (unsigned int i = 0; i < 18; i++) format2[2 + i] = (uint8_t)i;
  assert(!att_parse(format2, sizeof(format2), &pdu) &&
         !att_decode_find_information_response(&pdu, &info) &&
         info.entry_size == 18 && info.count == 1 && info.entries[17] == 17);

  assert(!att_encode_find_information_request(1, 0xffff, output,
                                               sizeof(output), &length) &&
         length == 5 && output[0] == 0x04 && output[1] == 1 &&
         output[2] == 0 && output[3] == 0xff && output[4] == 0xff);
  assert(att_encode_find_information_request(0, 1, output, sizeof(output),
                                              &length) == -EINVAL);
  assert(att_encode_find_information_request(2, 1, output, sizeof(output),
                                              &length) == -EINVAL);
  const uint8_t info_entries[] = {1, 0, 3, 0x28};
  assert(!att_encode_find_information_response(1, info_entries,
                                                sizeof(info_entries), output,
                                                sizeof(output), &length) &&
         length == 6 && output[0] == 0x05 && output[1] == 1 &&
         !memcmp(output + 2, info_entries, 4));
  assert(att_encode_find_information_response(3, info_entries, 4, output,
                                               sizeof(output), &length) ==
         -EINVAL);
  assert(att_encode_find_information_response(1, info_entries, 3, output,
                                               sizeof(output), &length) ==
         -EINVAL);
  uint8_t overlap[8] = {1, 2, 3, 4, 0, 0, 0, 0};
  assert(!att_encode_find_information_response(1, overlap, 4, overlap,
                                                sizeof(overlap), &length) &&
         length == 6 && overlap[0] == 5 && overlap[1] == 1 &&
         overlap[2] == 1 && overlap[5] == 4);

  const uint8_t find_type[] =
    {6, 1, 0, 5, 0, 3, 0x28, 0xaa, 0xbb};
  memcpy(bytes, find_type, sizeof(find_type));
  struct att_find_by_type_value_request_s typed, typed_sentinel;
  memset(&typed_sentinel, 0x5a, sizeof(typed_sentinel));
  typed = typed_sentinel;
  assert(!att_parse(bytes, sizeof(find_type), &pdu) &&
         !att_decode_find_by_type_value_request(&pdu, &typed) &&
         typed.start_handle == 1 && typed.end_handle == 5 &&
         typed.attribute_type == 0x2803 && typed.value == bytes + 7 &&
         typed.value_length == 2 && typed.value[1] == 0xbb);
  bytes[2] = 6;
  typed = typed_sentinel;
  assert(!att_parse(bytes, sizeof(find_type), &pdu) &&
         att_decode_find_by_type_value_request(&pdu, &typed) == -EPROTO &&
         !memcmp(&typed, &typed_sentinel, sizeof(typed)));
  bytes[1] = 0;
  assert(!att_parse(bytes, sizeof(find_type), &pdu) &&
         att_decode_find_by_type_value_request(&pdu, &typed) == -EPROTO);
  bytes[1] = 1;
  bytes[2] = 0;
  assert(!att_parse(bytes, 5, &pdu) &&
         att_decode_find_by_type_value_request(&pdu, &typed) == -EPROTO);

  const uint8_t type_value[] = {0xaa, 0xbb};
  assert(!att_encode_find_by_type_value_request(1, 5, 0x2803, type_value,
                                                 2, output, sizeof(output),
                                                 &length) &&
         length == 9 && !memcmp(output, find_type, sizeof(find_type)));
  assert(!att_encode_find_by_type_value_request(1, 5, 0x2803, NULL, 0,
                                                 output, sizeof(output),
                                                 &length) && length == 7);
  assert(att_encode_find_by_type_value_request(0, 5, 0x2803, NULL, 0,
                                                output, sizeof(output),
                                                &length) == -EINVAL);

  const uint8_t pairs[] =
    {7, 1, 0, 2, 0, 3, 0, 4, 0};
  const uint8_t *pair_data = NULL;
  uint16_t pair_count = 0;
  assert(!att_parse((uint8_t *)pairs, sizeof(pairs), &pdu) &&
         !att_decode_find_by_type_value_response(&pdu, &pair_data,
                                                 &pair_count) &&
         pair_data == pairs + 1 && pair_count == 2);
  assert(!att_parse((uint8_t *)pairs, 6, &pdu) &&
         att_decode_find_by_type_value_response(&pdu, &pair_data,
                                                &pair_count) == -EPROTO);
  assert(!att_encode_find_by_type_value_response(pairs + 1, 8, output,
                                                   sizeof(output), &length) &&
         length == 9 && !memcmp(output, pairs, sizeof(pairs)));
  assert(att_encode_find_by_type_value_response(pairs + 1, 6, output,
                                                 sizeof(output), &length) ==
         -EINVAL);

  const uint8_t read_type16[] = {8, 1, 0, 5, 0, 3, 0x28};
  memcpy(bytes, read_type16, sizeof(read_type16));
  struct att_read_by_type_request_s read_type;
  assert(!att_parse(bytes, sizeof(read_type16), &pdu) &&
         !att_decode_read_by_type_request(&pdu, &read_type) &&
         read_type.start_handle == 1 && read_type.end_handle == 5 &&
         read_type.uuid_length == 2 && read_type.uuid == bytes + 5);
  assert(!att_encode_read_by_type_request(1, 5, read_type.uuid, 2, output,
                                           sizeof(output), &length) &&
         length == 7 && !memcmp(output, read_type16, 7));
  uint8_t uuid128[16];
  for (unsigned int i = 0; i < 16; i++) uuid128[i] = (uint8_t)i;
  assert(!att_encode_read_by_type_request(1, 5, uuid128, 16, output,
                                           sizeof(output), &length) &&
         length == 21 && output[5] == 0 && output[20] == 15);
  assert(att_encode_read_by_type_request(1, 5, uuid128, 3, output,
                                         sizeof(output), &length) == -EINVAL);

  const uint8_t read_type_response[] =
    {9, 5, 1, 0, 2, 3, 4, 2, 0, 5, 6, 7};
  struct att_read_by_type_response_s response, response_sentinel;
  memset(&response_sentinel, 0xa5, sizeof(response_sentinel));
  response = response_sentinel;
  assert(!att_parse((uint8_t *)read_type_response,
                    sizeof(read_type_response), &pdu) &&
         !att_decode_read_by_type_response(&pdu, &response) &&
         response.entry_length == 5 && response.count == 2 &&
         response.entries == read_type_response + 2 &&
         response.entries[9] == 7);
  uint8_t bad_response[12];
  memcpy(bad_response, read_type_response, sizeof(bad_response));
  bad_response[1] = 0;
  response = response_sentinel;
  assert(!att_parse(bad_response, sizeof(bad_response), &pdu) &&
         att_decode_read_by_type_response(&pdu, &response) == -EPROTO &&
         !memcmp(&response, &response_sentinel, sizeof(response)));
  bad_response[1] = 4;
  assert(!att_parse(bad_response, sizeof(bad_response), &pdu) &&
         att_decode_read_by_type_response(&pdu, &response) == -EPROTO);

  const uint8_t entries[] = {1, 0, 2, 3, 4, 2, 0, 5, 6, 7};
  assert(!att_encode_read_by_type_response(5, entries, sizeof(entries),
                                            output, sizeof(output), &length) &&
         length == 12 && !memcmp(output, read_type_response, 12));
  assert(att_encode_read_by_type_response(0, entries, sizeof(entries),
                                          output, sizeof(output), &length) ==
         -EINVAL);
  assert(att_encode_read_by_type_response(4, entries, sizeof(entries),
                                          output, sizeof(output), &length) ==
         -EINVAL);

  uint8_t max_entries[ATT_MAX_PDU - 2] = {0};
  uint8_t max_output[ATT_MAX_PDU];
  assert(!att_encode_read_by_type_response(1, max_entries,
                                            sizeof(max_entries), max_output,
                                            sizeof(max_output), &length) &&
         length == ATT_MAX_PDU);
  assert(att_encode_read_by_type_response(1, max_entries,
                                          sizeof(max_entries) + 1,
                                          max_output, sizeof(max_output),
                                          &length) == -EINVAL);

  const uint8_t find_request[] = {4, 1, 0, 5, 0};
  uint16_t find_start = 0, find_end = 0;
  memcpy(bytes, find_request, sizeof(find_request));
  assert(!att_parse(bytes, sizeof(find_request), &pdu) &&
         !att_decode_find_information_request(&pdu, &find_start, &find_end) &&
         find_start == 1 && find_end == 5);
  bytes[1] = 0;
  assert(!att_parse(bytes, sizeof(find_request), &pdu) &&
         att_decode_find_information_request(&pdu, &find_start, &find_end) ==
         -EPROTO && find_start == 1 && find_end == 5);
  bytes[1] = 1;
  assert(!att_parse(bytes, sizeof(find_request) - 1, &pdu) &&
         att_decode_find_information_request(&pdu, &find_start, &find_end) ==
         -EPROTO);
  assert(att_decode_find_information_request(NULL, &find_start, &find_end) ==
         -EINVAL);

  const uint8_t group_request[] =
    {ATT_OP_READ_BY_GROUP_TYPE_REQUEST, 1, 0, 5, 0, 0, 0x28};
  memcpy(bytes, group_request, sizeof(group_request));
  struct att_read_by_type_request_s group, group_sentinel;
  memset(&group_sentinel, 0xa5, sizeof(group_sentinel));
  group = group_sentinel;
  assert(!att_parse(bytes, sizeof(group_request), &pdu) &&
         !att_decode_read_by_group_type_request(&pdu, &group) &&
         group.start_handle == 1 && group.end_handle == 5 &&
         group.uuid_length == 2 && group.uuid == bytes + 5);
  bytes[0] = ATT_OP_READ_BY_TYPE_REQUEST;
  group = group_sentinel;
  assert(!att_parse(bytes, sizeof(group_request), &pdu) &&
         att_decode_read_by_group_type_request(&pdu, &group) == -ENOMSG &&
         !memcmp(&group, &group_sentinel, sizeof(group)));
  bytes[0] = ATT_OP_READ_BY_GROUP_TYPE_REQUEST;
  assert(!att_encode_read_by_group_type_request(1, 5, uuid128, 16,
                                                output, sizeof(output),
                                                &length) && length == 21 &&
         output[0] == ATT_OP_READ_BY_GROUP_TYPE_REQUEST &&
         output[5] == 0 && output[20] == 15);
  assert(att_encode_read_by_group_type_request(1, 5, uuid128, 3, output,
                                               sizeof(output), &length) ==
         -EINVAL);
  group = group_sentinel;
  assert(!att_parse(bytes, sizeof(group_request) - 1, &pdu) &&
         att_decode_read_by_group_type_request(&pdu, &group) == -EPROTO &&
         !memcmp(&group, &group_sentinel, sizeof(group)));
  bytes[1] = 0;
  assert(!att_parse(bytes, sizeof(group_request), &pdu) &&
         att_decode_read_by_group_type_request(&pdu, &group) == -EPROTO);
  bytes[1] = 1;

  const uint8_t group_response[] =
    {ATT_OP_READ_BY_GROUP_TYPE_RESPONSE, 6,
     1, 0, 5, 0, 0, 0x28};
  struct att_read_by_type_response_s grouped, grouped_sentinel;
  memset(&grouped_sentinel, 0x5a, sizeof(grouped_sentinel));
  grouped = grouped_sentinel;
  assert(!att_parse((uint8_t *)group_response, sizeof(group_response),
                    &pdu) &&
         !att_decode_read_by_group_type_response(&pdu, &grouped) &&
         grouped.entry_length == 6 && grouped.count == 1 &&
         grouped.entries == group_response + 2 && grouped.entries[5] == 0x28);
  uint8_t bad_group[sizeof(group_response)];
  memcpy(bad_group, group_response, sizeof(bad_group));
  bad_group[0] = ATT_OP_READ_BY_TYPE_RESPONSE;
  grouped = grouped_sentinel;
  assert(!att_parse(bad_group, sizeof(bad_group), &pdu) &&
         att_decode_read_by_group_type_response(&pdu, &grouped) == -ENOMSG &&
         !memcmp(&grouped, &grouped_sentinel, sizeof(grouped)));
  bad_group[0] = ATT_OP_READ_BY_GROUP_TYPE_RESPONSE;
  bad_group[1] = 1;
  grouped = grouped_sentinel;
  assert(!att_parse(bad_group, sizeof(bad_group), &pdu) &&
         att_decode_read_by_group_type_response(&pdu, &grouped) == -EPROTO &&
         !memcmp(&grouped, &grouped_sentinel, sizeof(grouped)));
  bad_group[1] = 5;
  assert(!att_parse(bad_group, sizeof(bad_group), &pdu) &&
         att_decode_read_by_group_type_response(&pdu, &grouped) == -EPROTO);
  assert(!att_encode_read_by_group_type_response(6, group_response + 2, 6,
                                                 output, sizeof(output),
                                                 &length) && length == 8 &&
         !memcmp(output, group_response, 8));
  assert(att_encode_read_by_group_type_response(1, group_response + 2, 6,
                                                output, sizeof(output),
                                                &length) == -EINVAL);
}

static void reliable_write_pdus(void)
{
  uint8_t bytes[517], output[32];
  struct att_pdu_s pdu;
  const uint8_t prepare[] =
    {ATT_OP_PREPARE_WRITE_REQUEST, 0x34, 0x12, 0x78, 0x56, 0xaa, 0xbb};
  memcpy(bytes, prepare, sizeof(prepare));
  struct att_prepare_write_s value, sentinel;
  memset(&sentinel, 0xa5, sizeof(sentinel));
  value = sentinel;
  assert(!att_parse(bytes, sizeof(prepare), &pdu) &&
         !att_decode_prepare_write(&pdu, ATT_OP_PREPARE_WRITE_REQUEST,
                                   &value) &&
         value.handle == 0x1234 && value.offset == 0x5678 &&
         value.value == bytes + 5 && value.value_length == 2 &&
         value.value[1] == 0xbb);
  assert(att_decode_prepare_write(&pdu, ATT_OP_PREPARE_WRITE_RESPONSE,
                                  &value) == -ENOMSG);
  assert(att_decode_prepare_write(&pdu, ATT_OP_WRITE_REQUEST, &value) ==
         -EINVAL);
  bytes[0] = ATT_OP_PREPARE_WRITE_RESPONSE;
  value = sentinel;
  assert(!att_parse(bytes, sizeof(prepare), &pdu) &&
         att_decode_prepare_write(&pdu, ATT_OP_PREPARE_WRITE_REQUEST,
                                  &value) == -ENOMSG &&
         !memcmp(&value, &sentinel, sizeof(value)));
  bytes[0] = ATT_OP_PREPARE_WRITE_REQUEST;
  assert(!att_parse(bytes, 4, &pdu) &&
         att_decode_prepare_write(&pdu, ATT_OP_PREPARE_WRITE_REQUEST,
                                  &value) == -EPROTO);
  assert(att_decode_prepare_write(NULL, ATT_OP_PREPARE_WRITE_REQUEST,
                                 &value) == -EINVAL);
  assert(att_decode_prepare_write(&pdu, ATT_OP_PREPARE_WRITE_REQUEST,
                                  NULL) == -EINVAL);

  size_t length;
  const uint8_t part[] = {0xaa, 0xbb};
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 0x1234,
                                   0x5678, part, sizeof(part), output,
                                   sizeof(output), &length) && length == 7 &&
         !memcmp(output, prepare, sizeof(prepare)));
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x1234,
                                   0x5678, NULL, 0, output, sizeof(output),
                                   &length) && length == 5 && output[0] == 0x17);
  assert(att_encode_prepare_write(ATT_OP_WRITE_REQUEST, 1, 0, part, 2,
                                  output, sizeof(output), &length) == -EINVAL);
  uint8_t overlap[8] = {0xaa, 0xbb, 0, 0, 0, 0, 0, 0};
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 1, 0,
                                   overlap, 2, overlap, sizeof(overlap),
                                   &length) && overlap[5] == 0xaa &&
         overlap[6] == 0xbb);
  uint8_t maximum[ATT_MAX_PDU];
  memset(bytes, 0x5a, sizeof(bytes));
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 1, 0,
                                   bytes, 512, maximum, sizeof(maximum),
                                   &length) && length == ATT_MAX_PDU &&
         maximum[516] == 0x5a);
  assert(att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 1, 0,
                                  bytes, 513, maximum, sizeof(maximum),
                                  &length) == -EINVAL);

  const uint8_t execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 1};
  uint8_t flags = 9;
  assert(!att_parse((uint8_t *)execute, sizeof(execute), &pdu) &&
         !att_decode_execute_write_request(&pdu, &flags) && flags == 1);
  uint8_t bad_execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 2};
  assert(!att_parse(bad_execute, 2, &pdu) &&
         att_decode_execute_write_request(&pdu, &flags) == -EPROTO &&
         flags == 1);
  bad_execute[1] = 0;
  assert(!att_parse(bad_execute, 1, &pdu) &&
         att_decode_execute_write_request(&pdu, &flags) == -EPROTO);
  assert(!att_parse(bad_execute, 2, &pdu) &&
         !att_decode_execute_write_request(&pdu, &flags) && flags == 0);
  bytes[0] = ATT_OP_EXECUTE_WRITE_RESPONSE;
  assert(!att_parse(bytes, 1, &pdu) && !att_decode_execute_write_response(&pdu));
  assert(!att_parse(bytes, 2, &pdu) &&
         att_decode_execute_write_response(&pdu) == -EPROTO);
  bytes[0] = ATT_OP_EXECUTE_WRITE_REQUEST;
  assert(!att_parse(bytes, 1, &pdu) &&
         att_decode_execute_write_response(&pdu) == -ENOMSG);
  assert(att_decode_execute_write_request(NULL, &flags) == -EINVAL);
  assert(att_decode_execute_write_request(&pdu, NULL) == -EINVAL);
  assert(att_decode_execute_write_response(NULL) == -EINVAL);

  assert(!att_encode_execute_write_request(0, output, sizeof(output),
                                           &length) && length == 2 &&
         output[0] == 0x18 && output[1] == 0);
  assert(!att_encode_execute_write_request(1, output, sizeof(output),
                                           &length) && output[1] == 1);
  assert(att_encode_execute_write_request(2, output, sizeof(output),
                                          &length) == -EINVAL);
  assert(att_encode_execute_write_request(0, output, 1, &length) ==
         -ENOSPC);
  assert(!att_encode_execute_write_response(output, sizeof(output),
                                            &length) && length == 1 &&
         output[0] == 0x19);
  assert(att_encode_execute_write_response(output, 0, &length) == -ENOSPC);
  assert(att_encode_execute_write_response(NULL, 1, &length) == -EINVAL);
}

int main(void)
{
  parsing_and_decoding();
  encoders();
  discovery_pdus();
  reliable_write_pdus();
  puts("ATT basic codec tests passed.");
  return 0;
}
