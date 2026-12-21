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

int main(void)
{
  parsing_and_decoding();
  encoders();
  puts("ATT basic codec tests passed.");
  return 0;
}
