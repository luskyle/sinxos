/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/smp_basic.h"

static struct smp_pdu_s parse(const uint8_t *bytes, size_t length)
{
  struct smp_pdu_s pdu;
  assert(!smp_parse(bytes, length, &pdu));
  return pdu;
}

static void parser_bounds_and_aliases(void)
{
  uint8_t bytes[SMP_MAX_PDU + 1];
  for (unsigned int i = 0; i < sizeof(bytes); i++)
    {
      bytes[i] = (uint8_t)i;
    }
  struct smp_pdu_s pdu = {0, NULL, 0};
  assert(!smp_parse(bytes, 1, &pdu));
  assert(pdu.code == 0 && pdu.parameters == bytes + 1 && pdu.length == 0);
  assert(!smp_parse(bytes, SMP_MAX_PDU, &pdu));
  assert(pdu.code == 0 && pdu.parameters == bytes + 1 &&
         pdu.length == SMP_MAX_PDU - 1u);
  struct smp_pdu_s unchanged = pdu;
  assert(smp_parse(bytes, 0, &pdu) == -EPROTO);
  assert(smp_parse(bytes, SMP_MAX_PDU + 1u, &pdu) == -EPROTO);
  assert(smp_parse(NULL, 1, &pdu) == -EINVAL);
  assert(smp_parse(bytes, 1, NULL) == -EINVAL);
  const uint8_t *wrapped = (const uint8_t *)(UINTPTR_MAX - 1u);
  assert(smp_parse(wrapped, 4, &pdu) == -EINVAL);
  assert(smp_parse(bytes, 4, (struct smp_pdu_s *)bytes) == -EINVAL);
  assert(!memcmp(&pdu, &unchanged, sizeof(pdu)));
}

static void pairing_commands(void)
{
  struct smp_pairing_s pairing =
    {SMP_IO_DISPLAY_YES_NO, SMP_OOB_PRESENT,
     SMP_AUTH_BONDING | SMP_AUTH_MITM | SMP_AUTH_SC | SMP_AUTH_KEYPRESS |
       SMP_AUTH_CT2,
     SMP_MAX_ENCRYPTION_KEY_SIZE, SMP_DIST_ALLOWED_MASK,
     SMP_DIST_ALLOWED_MASK};
  uint8_t output[16];
  size_t length = 99;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                             sizeof(output), &length));
  const uint8_t request[] = {1, 1, 1, 0x3d, 16, 15, 15};
  assert(length == sizeof(request) && !memcmp(output, request, length));
  struct smp_pdu_s pdu = parse(output, length);
  struct smp_pairing_s decoded;
  assert(!smp_decode_pairing(&pdu, SMP_OP_PAIRING_REQUEST, &decoded));
  assert(!memcmp(&decoded, &pairing, sizeof(pairing)));
  struct smp_pairing_s old = decoded;
  assert(smp_decode_pairing(&pdu, SMP_OP_PAIRING_RESPONSE, &decoded) ==
         -ENOMSG && !memcmp(&decoded, &old, sizeof(old)));

  pairing.io_capability = SMP_IO_DISPLAY_ONLY;
  pairing.oob_flag = SMP_OOB_NOT_PRESENT;
  pairing.auth_req = SMP_AUTH_NONE;
  pairing.max_key_size = SMP_MIN_ENCRYPTION_KEY_SIZE;
  pairing.initiator_key_distribution = 0;
  pairing.responder_key_distribution = 0;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_RESPONSE, &pairing, output,
                             sizeof(output), &length));
  pdu = parse(output, length);
  assert(!smp_decode_pairing(&pdu, SMP_OP_PAIRING_RESPONSE, &decoded));
  assert(decoded.io_capability == 0 && decoded.max_key_size == 7);

  for (unsigned int io = 0; io < 5; io++)
    {
      pairing.io_capability = (uint8_t)io;
      assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                                 sizeof(output), &length));
      pdu = parse(output, length);
      assert(!smp_decode_pairing(&pdu, SMP_OP_PAIRING_REQUEST, &decoded));
    }
  pairing.io_capability = 5;
  assert(smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                            sizeof(output), &length) == -EINVAL);
  pairing.io_capability = 0;
  pairing.oob_flag = 2;
  assert(smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                            sizeof(output), &length) == -EINVAL);
  pairing.oob_flag = 0;
  const uint8_t valid_auth[] = {0, 1, 4, 8, 0x10, 0x20, 0x3d};
  for (unsigned int i = 0; i < sizeof(valid_auth); i++)
    {
      pairing.auth_req = valid_auth[i];
      assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                                 sizeof(output), &length));
    }
  const uint8_t invalid_auth[] = {2, 3, 0x40, 0x80, 0xff};
  for (unsigned int i = 0; i < sizeof(invalid_auth); i++)
    {
      pairing.auth_req = invalid_auth[i];
      assert(smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                                sizeof(output), &length) == -EINVAL);
    }
  pairing.auth_req = 0;
  pairing.max_key_size = 6;
  assert(smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                            sizeof(output), &length) == -EINVAL);
  pairing.max_key_size = 17;
  assert(smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                            sizeof(output), &length) == -EINVAL);
  pairing.max_key_size = 16;
  pairing.initiator_key_distribution = 0x10;
  assert(smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                            sizeof(output), &length) == -EINVAL);
  pairing.initiator_key_distribution = 0;
  assert(smp_encode_pairing(SMP_OP_PAIRING_CONFIRM, &pairing, output,
                            sizeof(output), &length) == -EINVAL);

  uint8_t invalid_request[] = {1, 0, 0, 0, 16, 0, 0};
  output[0] = 2;
  for (unsigned int i = 1; i < 7; i++) output[i] = 0;
  output[4] = 16;
  assert(smp_encode_pairing(SMP_OP_PAIRING_CONFIRM, &pairing, output,
                            sizeof(output), &length) == -EINVAL);
  invalid_request[3] = 2;
  pdu = parse(invalid_request, sizeof(invalid_request));
  assert(smp_decode_pairing(&pdu, SMP_OP_PAIRING_REQUEST, &decoded) ==
         -EPROTO);
  const uint8_t short_pairing[] = {1, 0, 0, 0, 0, 16};
  pdu = parse(short_pairing, sizeof(short_pairing));
  assert(smp_decode_pairing(&pdu, SMP_OP_PAIRING_REQUEST, &decoded) ==
         -EPROTO);
}

static void fixed_messages_and_errors(void)
{
  uint8_t value[16];
  for (unsigned int i = 0; i < sizeof(value); i++) value[i] = (uint8_t)(0x80 + i);
  uint8_t output[32];
  const uint8_t *aliased;
  size_t length;
  struct smp_pdu_s pdu;
  assert(!smp_encode_pairing_confirm(value, output, sizeof(output), &length));
  assert(length == 17 && output[0] == SMP_OP_PAIRING_CONFIRM &&
         !memcmp(output + 1, value, 16));
  pdu = parse(output, length);
  assert(!smp_decode_pairing_confirm(&pdu, &aliased) && aliased == output + 1);
  assert(smp_decode_pairing_random(&pdu, &aliased) == -ENOMSG);
  assert(!smp_encode_pairing_random(value, output, sizeof(output), &length));
  assert(length == 17 && output[0] == SMP_OP_PAIRING_RANDOM);
  pdu = parse(output, length);
  assert(!smp_decode_pairing_random(&pdu, &aliased) &&
         aliased == output + 1);

  assert(!smp_encode_encryption_information(value, output, sizeof(output),
                                            &length));
  assert(length == 17 && output[0] == SMP_OP_ENCRYPTION_INFORMATION);
  pdu = parse(output, length);
  uint8_t ltk[16];
  assert(!smp_decode_encryption_information(&pdu, &aliased));
  memcpy(ltk, aliased, sizeof(ltk));
  assert(!memcmp(ltk, value, sizeof(ltk)));
  assert(!smp_encode_identity_information(value, output, sizeof(output),
                                          &length));
  pdu = parse(output, length);
  assert(!smp_decode_identity_information(&pdu, &aliased) &&
         !memcmp(aliased, value, 16));
  assert(!smp_encode_signing_information(value, output, sizeof(output),
                                         &length));
  pdu = parse(output, length);
  assert(!smp_decode_signing_information(&pdu, &aliased) &&
         !memcmp(aliased, value, 16));
  assert(!smp_encode_dhkey_check(value, output, sizeof(output), &length));
  pdu = parse(output, length);
  assert(!smp_decode_dhkey_check(&pdu, &aliased) &&
         !memcmp(aliased, value, 16));

  uint8_t rand[8] = {8, 7, 6, 5, 4, 3, 2, 1};
  assert(!smp_encode_master_identification(0x1234, rand, output,
                                           sizeof(output), &length));
  const uint8_t master_wire[] =
    {SMP_OP_MASTER_IDENTIFICATION, 0x34, 0x12, 8, 7, 6, 5, 4, 3, 2, 1};
  assert(length == sizeof(master_wire) &&
         !memcmp(output, master_wire, length));
  pdu = parse(output, length);
  struct smp_master_identification_s master;
  assert(!smp_decode_master_identification(&pdu, &master));
  assert(master.ediv == 0x1234 && !memcmp(master.rand, rand, sizeof(rand)));

  uint8_t address[6] = {1, 2, 3, 4, 5, 6};
  for (uint8_t type = 0; type <= 1; type++)
    {
      assert(!smp_encode_identity_address(type, address, output,
                                          sizeof(output), &length));
      pdu = parse(output, length);
      struct smp_identity_address_s identity;
      assert(!smp_decode_identity_address(&pdu, &identity));
      assert(identity.type == type && identity.address == output + 2 &&
             !memcmp(identity.address, address, sizeof(address)));
    }
  assert(smp_encode_identity_address(2, address, output, sizeof(output),
                                     &length) == -EINVAL);
  output[0] = SMP_OP_IDENTITY_ADDRESS_INFORMATION;
  output[1] = 2;
  memcpy(output + 2, address, sizeof(address));
  pdu = parse(output, 8);
  struct smp_identity_address_s identity;
  assert(smp_decode_identity_address(&pdu, &identity) == -EPROTO);

  for (uint8_t reason = 1; reason <= 0x0f; reason++)
    {
      assert(!smp_encode_pairing_failed(reason, output, sizeof(output),
                                        &length));
      pdu = parse(output, length);
      struct smp_pairing_failed_s failed;
      assert(!smp_decode_pairing_failed(&pdu, &failed) &&
             failed.reason == reason);
    }
  assert(smp_encode_pairing_failed(0, output, sizeof(output), &length) ==
         -EINVAL);
  assert(smp_encode_pairing_failed(0x10, output, sizeof(output), &length) ==
         -EINVAL);
  const uint8_t bad_failed[] = {SMP_OP_PAIRING_FAILED, 0};
  pdu = parse(bad_failed, sizeof(bad_failed));
  struct smp_pairing_failed_s failed = {0x77};
  assert(smp_decode_pairing_failed(&pdu, &failed) == -EPROTO &&
         failed.reason == 0x77);
  const uint8_t high_failed[] = {SMP_OP_PAIRING_FAILED, 0x10};
  pdu = parse(high_failed, sizeof(high_failed));
  assert(smp_decode_pairing_failed(&pdu, &failed) == -EPROTO &&
         failed.reason == 0x77);
}

static void security_public_key_and_keypress(void)
{
  uint8_t output[80];
  size_t length;
  struct smp_security_request_s request = {SMP_AUTH_SC | SMP_AUTH_MITM};
  assert(!smp_encode_security_request(&request, output, sizeof(output),
                                      &length));
  assert(length == 2 && output[0] == SMP_OP_SECURITY_REQUEST &&
         output[1] == request.auth_req);
  struct smp_pdu_s pdu = parse(output, length);
  struct smp_security_request_s decoded;
  assert(!smp_decode_security_request(&pdu, &decoded) &&
         decoded.auth_req == request.auth_req);
  request.auth_req = 2;
  assert(smp_encode_security_request(&request, output, sizeof(output),
                                     &length) == -EINVAL);
  const uint8_t bad_security[] = {SMP_OP_SECURITY_REQUEST, 0x40};
  pdu = parse(bad_security, sizeof(bad_security));
  decoded.auth_req = 0x55;
  assert(smp_decode_security_request(&pdu, &decoded) == -EPROTO &&
         decoded.auth_req == 0x55);

  uint8_t x[32];
  uint8_t y[32];
  for (unsigned int i = 0; i < 32; i++)
    {
      x[i] = (uint8_t)i;
      y[i] = (uint8_t)(0xa0 + i);
    }
  struct smp_public_key_s key = {x, y};
  assert(!smp_encode_public_key(&key, output, sizeof(output), &length));
  assert(length == 65 && output[0] == SMP_OP_PAIRING_PUBLIC_KEY &&
         !memcmp(output + 1, x, 32) && !memcmp(output + 33, y, 32));
  pdu = parse(output, length);
  struct smp_public_key_s decoded_key;
  assert(!smp_decode_public_key(&pdu, &decoded_key) &&
         decoded_key.x == output + 1 && decoded_key.y == output + 33);
  uint8_t short_key[SMP_MAX_PDU] = {SMP_OP_PAIRING_PUBLIC_KEY};
  pdu = parse(short_key, sizeof(short_key) - 1u);
  struct smp_public_key_s old_key = decoded_key;
  assert(smp_decode_public_key(&pdu, &decoded_key) == -EPROTO &&
         !memcmp(&decoded_key, &old_key, sizeof(old_key)));
  assert(smp_decode_public_key(&pdu, NULL) == -EINVAL);
  length = 77;
  assert(smp_encode_public_key(&key, output, 64, &length) == -ENOSPC);
  assert(length == 77);
  assert(smp_encode_public_key(NULL, output, sizeof(output), &length) ==
         -EINVAL);

  for (uint8_t type = 0; type <= SMP_KEYPRESS_MAX; type++)
    {
      struct smp_keypress_notification_s notification = {type};
      assert(!smp_encode_keypress_notification(&notification, output,
                                                sizeof(output), &length));
      pdu = parse(output, length);
      struct smp_keypress_notification_s decoded_notification;
      assert(!smp_decode_keypress_notification(&pdu,
                                                &decoded_notification) &&
             decoded_notification.notification_type == type);
    }
  struct smp_keypress_notification_s bad_notification = {4};
  assert(smp_encode_keypress_notification(&bad_notification, output,
                                          sizeof(output), &length) ==
         -EINVAL);
  const uint8_t bad_keypress[] = {SMP_OP_KEYPRESS_NOTIFICATION, 4};
  pdu = parse(bad_keypress, sizeof(bad_keypress));
  struct smp_keypress_notification_s decoded_notification = {0x55};
  assert(smp_decode_keypress_notification(&pdu, &decoded_notification) ==
         -EPROTO && decoded_notification.notification_type == 0x55);
}

static void output_failure_atomicity_and_aliases(void)
{
  union
  {
    uint8_t bytes[16];
    size_t length;
  } alias;
  memset(&alias, 0x5a, sizeof(alias));
  uint8_t output[24];
  memset(output, 0xa5, sizeof(output));
  size_t length = 77;
  assert(smp_encode_pairing_failed(1, output, 1, &length) == -ENOSPC);
  assert(length == 77 && output[0] == 0xa5);
  assert(smp_encode_pairing_failed(1, NULL, sizeof(output), &length) ==
         -EINVAL);
  assert(smp_encode_pairing_failed(1, output, sizeof(output), NULL) ==
         -EINVAL);
  assert(smp_encode_pairing_failed(1, alias.bytes, sizeof(alias.bytes),
                                   &alias.length) == -EINVAL);
  assert(smp_encode_pairing_failed(1, (uint8_t *)UINTPTR_MAX, 8, &length) ==
         -EINVAL);
  const uint8_t *bad_value = (const uint8_t *)(UINTPTR_MAX - 1u);
  assert(smp_encode_pairing_confirm(bad_value, output, sizeof(output),
                                    &length) == -EINVAL);

  uint8_t source[16];
  for (unsigned int i = 0; i < sizeof(source); i++) source[i] = (uint8_t)i;
  uint8_t inplace[17];
  memcpy(inplace, source, sizeof(source));
  assert(!smp_encode_pairing_confirm(inplace, inplace, sizeof(inplace),
                                     &length));
  assert(length == 17 && inplace[0] == SMP_OP_PAIRING_CONFIRM &&
         !memcmp(inplace + 1, source, sizeof(source)));
  uint8_t overlap[17];
  memcpy(overlap + 1, source, sizeof(source));
  assert(!smp_encode_pairing_confirm(overlap + 1, overlap,
                                     sizeof(overlap), &length));
  assert(overlap[0] == SMP_OP_PAIRING_CONFIRM &&
         !memcmp(overlap + 1, source, 16));

  uint8_t x[32] = {1};
  uint8_t y[32] = {2};
  uint8_t combined[65];
  memcpy(combined + 1, x, 32);
  memcpy(combined + 33, y, 32);
  struct smp_public_key_s key = {combined + 1, combined + 33};
  assert(!smp_encode_public_key(&key, combined, sizeof(combined), &length));
  assert(combined[0] == SMP_OP_PAIRING_PUBLIC_KEY);

  const uint8_t malformed[] = {SMP_OP_PAIRING_CONFIRM, 1, 2, 3};
  struct smp_pdu_s pdu = parse(malformed, sizeof(malformed));
  const uint8_t *value = (const uint8_t *)(UINTPTR_MAX - 1u);
  assert(smp_decode_pairing_confirm(&pdu, &value) == -EPROTO &&
         value == (const uint8_t *)(UINTPTR_MAX - 1u));
  assert(smp_decode_pairing_confirm(NULL, &value) == -EINVAL);
  assert(smp_decode_pairing_confirm(&pdu, NULL) == -EINVAL);
}

int main(void)
{
  parser_bounds_and_aliases();
  pairing_commands();
  fixed_messages_and_errors();
  security_public_key_and_keypress();
  output_failure_atomicity_and_aliases();
  puts("SMP basic tests passed.");
  return 0;
}
