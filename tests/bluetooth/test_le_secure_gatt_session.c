/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_secure_gatt_session.h"

struct write_record_s
{
  uint8_t bytes[300];
  size_t length;
};

struct model_s
{
  uint8_t input[8192];
  size_t input_length, input_offset;
  struct write_record_s writes[40];
  unsigned int write_count;
  uint64_t now;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000);
  assert(model.write_count < sizeof(model.writes) / sizeof(model.writes[0]));
  assert(count <= sizeof(model.writes[0].bytes));
  memcpy(model.writes[model.write_count].bytes, bytes, count);
  model.writes[model.write_count].length = count;
  model.write_count++;
  return 0;
}

static int mread(void *context, uint8_t *bytes, size_t count,
                 unsigned int timeout_us)
{
  assert(context == &model && count == 1 && timeout_us >= 1 &&
         timeout_us <= 1000000);
  if (model.input_offset == model.input_length) return -ETIMEDOUT;
  *bytes = model.input[model.input_offset++];
  model.now++;
  return 0;
}

static uint64_t mnow(void *context)
{
  assert(context == &model);
  return model.now;
}

static const struct hci_transport_ops_s ops = {mwrite, mread, mnow, &model};

static void append(const uint8_t *bytes, size_t length)
{
  assert(model.input_length + length <= sizeof(model.input));
  memcpy(model.input + model.input_length, bytes, length);
  model.input_length += length;
}

static void append_controller_init(void)
{
  const uint8_t reset[] = {4, 0x0e, 4, 1, 3, 0x0c, 0};
  const uint8_t version[] =
    {4, 0x0e, 12, 1, 1, 0x10, 0, 9, 0x34, 0x12, 9, 0x0f, 0, 0x56, 0x78};
  uint8_t commands[71];
  memset(commands, 0, sizeof(commands));
  commands[0] = 4; commands[1] = 0x0e; commands[2] = 68;
  commands[3] = 1; commands[4] = 2; commands[5] = 0x10; commands[6] = 0;
  const uint8_t features[] =
    {4, 0x0e, 12, 1, 3, 0x10, 0, 0, 0, 0, 0, 0x40, 0, 0, 0};
  const uint8_t buffer[] =
    {4, 0x0e, 11, 1, 5, 0x10, 0, 0xfd, 3, 0, 8, 0, 0, 0};
  const uint8_t address[] =
    {4, 0x0e, 10, 1, 9, 0x10, 0, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  const uint8_t mask[] = {4, 0x0e, 4, 1, 1, 0x0c, 0};
  const uint8_t le_mask[] = {4, 0x0e, 4, 1, 1, 0x20, 0};
  const uint8_t le_host[] = {4, 0x0e, 4, 1, 0x6d, 0x0c, 0};
  append(reset, sizeof(reset));
  append(version, sizeof(version));
  append(commands, sizeof(commands));
  append(features, sizeof(features));
  append(buffer, sizeof(buffer));
  append(address, sizeof(address));
  append(mask, sizeof(mask));
  append(le_mask, sizeof(le_mask));
  append(le_host, sizeof(le_host));
}

static const uint8_t event_mask[8] = {0x14, 0, 4, 2, 0, 0, 0, 0x20};
static const uint8_t le_event_mask[8] = {0x02, 0, 0, 0, 0, 0, 0, 0};
static const struct hci_controller_policy_s policy =
  {event_mask, le_event_mask, HCI_LE_HOST_SIMULTANEOUS};

static const struct hci_le_gatt_session_request_s request =
{
  .scan_parameters =
  {.interval = 0x10, .window = 8, .scan_type = HCI_LE_SCAN_TYPE_ACTIVE,
   .address_type = HCI_LE_ADDRESS_PUBLIC,
   .filter_policy = HCI_LE_SCAN_FILTER_ACCEPT_ALL},
  .filter_duplicates = true,
  .connection_parameters =
  {.scan_interval = 0x10, .scan_window = 8,
   .interval_min = 0x18, .interval_max = 0x28,
   .latency = 0, .supervision_timeout = 0xfa,
   .minimum_ce_length = 0x10, .maximum_ce_length = 0x20,
   .filter_policy = HCI_LE_CONNECTION_FILTER_ACCEPT_ALL,
   .peer_address_type = HCI_LE_ADDRESS_RANDOM,
   .peer_address = {6, 5, 4, 3, 2, 1},
   .own_address_type = HCI_LE_OWN_ADDRESS_PUBLIC},
  .local_att_mtu = 64
};

static void append_rand(uint8_t status, uint8_t seed)
{
  uint8_t event[15] = {4, 0x0e, 12, 1, 0x18, 0x20, status};
  for (unsigned int i = 0; i < 8; i++)
    event[7 + i] = (uint8_t)(seed + i * 13u);
  append(event, sizeof(event));
}

static void append_completion(void)
{
  const uint8_t event[] = {4, 0x13, 5, 1, 0x45, 0x03, 1, 0};
  append(event, sizeof(event));
}

static void append_acl(uint16_t cid, const uint8_t *payload, size_t length)
{
  uint8_t packet[9 + 128];
  size_t l2cap = 4u + length;
  assert(length <= 128);
  packet[0] = 2; packet[1] = 0x45; packet[2] = 0x33;
  packet[3] = (uint8_t)l2cap; packet[4] = (uint8_t)(l2cap >> 8);
  packet[5] = (uint8_t)length; packet[6] = (uint8_t)(length >> 8);
  packet[7] = (uint8_t)cid; packet[8] = (uint8_t)(cid >> 8);
  memcpy(packet + 9, payload, length);
  append(packet, 9u + length);
}

static void append_command_status(uint16_t opcode)
{
  const uint8_t event[] =
    {4, 0x0f, 4, 0, 1, (uint8_t)opcode, (uint8_t)(opcode >> 8)};
  append(event, sizeof(event));
}

static void append_encryption_change(void)
{
  const uint8_t event[] = {4, 0x08, 4, 0, 0x45, 0x03, 1};
  append(event, sizeof(event));
}

static const uint8_t peer_private[32] =
  {0x8d, 0x4a, 0x62, 0x53, 0x18, 0x8c, 0xfb, 0x1c,
   0x8f, 0xb6, 0x43, 0x98, 0x90, 0x33, 0x55, 0x09,
   0xa6, 0x25, 0xea, 0xa3, 0xca, 0x45, 0xe5, 0xb8,
   0xe2, 0x5a, 0x05, 0x5d, 0xac, 0x30, 0x77, 0xed};
static const uint8_t peer_random[16] =
  {0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
   0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f};
static uint8_t peer_public[64];

static void swap_public(uint8_t output[64], const uint8_t input[64])
{
  for (unsigned int i = 0; i < 32; i++)
    {
      output[i] = input[31 - i];
      output[32 + i] = input[63 - i];
    }
}

static void setup_idle_store(
  struct hci_transport_s *transport,
  struct hci_le_secure_gatt_session_s *secure, uint8_t io, uint8_t auth,
  uint8_t distribution, struct hci_le_bond_store_s *bond_store)
{
  memset(&model, 0, sizeof(model));
  memset(transport, 0, sizeof(*transport));
  memset(secure, 0, sizeof(*secure));
  append_controller_init();
  assert(!hci_transport_initialize(transport, &ops));
  const struct hci_le_secure_gatt_config_s config =
    {{0, {1, 2, 3, 4, 5, 6}}, io, auth, distribution, bond_store, false, 0,
     0, NULL, NULL};
  assert(!hci_le_secure_gatt_session_initialize(
           secure, transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &config));
}

static void setup_idle(
  struct hci_transport_s *transport,
  struct hci_le_secure_gatt_session_s *secure, uint8_t io, uint8_t auth,
  uint8_t distribution)
{
  setup_idle_store(transport, secure, io, auth, distribution, NULL);
}

static void setup_connected_store(
  struct hci_transport_s *transport,
  struct hci_le_secure_gatt_session_s *secure, uint8_t io, uint8_t auth,
  uint8_t distribution, struct hci_le_bond_store_s *bond_store)
{
  setup_idle_store(transport, secure, io, auth, distribution, bond_store);
  secure->session.request = request;
  assert(!hci_acl_tx_initialize(&secure->session.acl_tx, transport, 128, 4));
  assert(!hci_gatt_client_initialize(&secure->session.gatt,
                                     &secure->session.acl_tx, 0x345, 64));
  assert(!hci_gatt_worker_initialize(&secure->session.worker,
                                     &secure->session.gatt, NULL, NULL));
  struct hci_le_connection_complete_s complete =
    {.status = 0, .handle = 0x345, .role = 0, .address_type = 1,
     .address = {6, 5, 4, 3, 2, 1}};
  assert(!hci_le_connections_add(&secure->session.connections, &complete));
  secure->session.connection_handle = 0x345;
  secure->session.state = HCI_LE_GATT_SESSION_CONNECTED;
  secure->phase = HCI_LE_SECURE_GATT_CONNECTING;
}

static void setup_connected(
  struct hci_transport_s *transport,
  struct hci_le_secure_gatt_session_s *secure, uint8_t io, uint8_t auth,
  uint8_t distribution)
{
  setup_connected_store(transport, secure, io, auth, distribution, NULL);
}

static void prepare_peer_public(void)
{
  uint8_t big[64];
  assert(!hci_smp_p256_public_from_private(peer_private, big));
  swap_public(peer_public, big);
}

static int secure_step(struct hci_le_secure_gatt_session_s *secure)
{
  return hci_le_secure_gatt_session_step(secure, 1000, NULL, NULL, NULL, NULL);
}

static bool bytes_zero(const uint8_t *bytes, size_t length)
{
  for (size_t i = 0; i < length; i++)
    if (bytes[i] != 0) return false;
  return true;
}

static void append_smp_pairing_response(void)
{
  append_completion();
  const uint8_t response[] =
    {2, 3, 0, SMP_AUTH_SC, 16, 0,
     SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY};
  append_acl(SMP_CID_FIXED, response, sizeof(response));
}

static void just_works_to_gatt_and_disconnect(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  struct hci_le_bond_store_s bonds;
  memset(&bonds, 0, sizeof(bonds));
  assert(!hci_le_bond_store_initialize(&bonds));
  setup_connected_store(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT,
                        SMP_AUTH_SC,
                        SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY, &bonds);
  for (unsigned int i = 0; i < 10; i++) append_rand(0, (uint8_t)(i + 1));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_PAIRING &&
         secure.smp.state == HCI_SMP_CLIENT_SENDING);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT &&
         secure.smp.state == HCI_SMP_CLIENT_WAITING);
  append_smp_pairing_response();
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.smp.state == HCI_SMP_CLIENT_SENDING);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);

  append_completion();
  struct smp_public_key_s peer_key = {peer_public, peer_public + 32};
  uint8_t encoded[65];
  size_t length;
  assert(!smp_encode_public_key(&peer_key, encoded, sizeof(encoded),
                                &length));
  append_acl(SMP_CID_FIXED, encoded, length);
  for (unsigned int i = 0; i < 4; i++) append_rand(0, (uint8_t)(i + 20));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  uint8_t confirm[16];
  assert(!hci_smp_f4(peer_public, secure.smp.initiator.local_public,
                     peer_random, 0, confirm));
  uint8_t pdu[17];
  assert(!smp_encode_pairing_confirm(confirm, pdu, sizeof(pdu), &length));
  append_completion();
  append_acl(SMP_CID_FIXED, pdu, length);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  append_completion();
  assert(!smp_encode_pairing_random(peer_random, pdu, sizeof(pdu), &length));
  append_acl(SMP_CID_FIXED, pdu, length);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);

  const struct hci_smp_address_s local = {0, {1, 2, 3, 4, 5, 6}};
  const struct hci_smp_address_s peer = {1, {6, 5, 4, 3, 2, 1}};
  const uint8_t peer_io[3] = {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_SC};
  const uint8_t zero[16] = {0};
  uint8_t check[16];
  assert(!hci_smp_f6(secure.smp.initiator.mac_key, peer_random,
                     secure.smp.initiator.local_random, zero, peer_io, &peer,
                     &local, check));
  assert(!smp_encode_dhkey_check(check, pdu, sizeof(pdu), &length));
  append_acl(SMP_CID_FIXED, pdu, length);
  append_completion();
  append_command_status(HCI_OP_LE_START_ENCRYPTION);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  append_encryption_change();
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT &&
         secure.smp.state == HCI_SMP_CLIENT_DISTRIBUTING);
  const uint8_t irk[16] =
    {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
     0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f};
  const uint8_t identity_address[] =
    {SMP_OP_IDENTITY_ADDRESS_INFORMATION, 1, 6, 5, 4, 3, 2, 1};
  const uint8_t csrk[16] =
    {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
     0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f};
  uint8_t distribution[17] = {SMP_OP_IDENTITY_INFORMATION};
  memcpy(distribution + 1, irk, 16);
  append_acl(SMP_CID_FIXED, distribution, sizeof(distribution));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  append_acl(SMP_CID_FIXED, identity_address, sizeof(identity_address));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  distribution[0] = SMP_OP_SIGNING_INFORMATION;
  memcpy(distribution + 1, csrk, 16);
  append_acl(SMP_CID_FIXED, distribution, sizeof(distribution));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PAIRED &&
         secure.phase == HCI_LE_SECURE_GATT_GATT &&
         secure.smp.identity == NULL && secure.keys_captured &&
         (secure.ltk[0] != 0 || secure.ltk[1] != 0 || secure.ltk[15] != 0) &&
         !memcmp(secure.peer_irk, irk, 16) &&
         !memcmp(secure.peer_csrk, csrk, 16) &&
         secure.peer_identity_address_type == 1 &&
         !memcmp(secure.peer_identity_address, identity_address + 2, 6) &&
         secure.encryption_key_size == 16 &&
         secure.pairing_method == HCI_SMP_INITIATOR_METHOD_JUST_WORKS &&
         secure.received_key_mask ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY));
  struct hci_le_bond_record_s saved;
  memset(&saved, 0, sizeof(saved));
  const uint8_t peer_address[6] = {6, 5, 4, 3, 2, 1};
  assert(!hci_le_bond_store_find(&bonds, 1, peer_address, &saved) &&
         saved.peer_address_type == 1 &&
         !memcmp(saved.peer_address, peer_address, 6) &&
         saved.identity_address_type == 1 &&
         !memcmp(saved.identity_address, identity_address + 2, 6) &&
         saved.pairing_method == HCI_LE_BOND_PAIRING_JUST_WORKS &&
         saved.encryption_key_size == 16 &&
         saved.received_key_mask ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) &&
         !memcmp(saved.ltk, secure.ltk, 16) &&
         !memcmp(saved.irk, irk, 16) && !memcmp(saved.csrk, csrk, 16));

  assert(!hci_le_gatt_session_enqueue_exchange_mtu(&secure.session, NULL));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  append_completion();
  const uint8_t gatt_response[] =
    {2, 0x45, 0x33, 7, 0, 3, 0, 4, 0, ATT_OP_EXCHANGE_MTU_RESPONSE,
     0x30, 0};
  append(gatt_response, sizeof(gatt_response));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.session.gatt.mtu == 48);

  const uint8_t just_works_disconnected[] =
    {4, 0x05, 4, 0, 0x45, 0x03, 0x13};
  append(just_works_disconnected, sizeof(just_works_disconnected));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_IDLE &&
         secure.session.state == HCI_LE_GATT_SESSION_IDLE &&
         secure.session.worker.identity == NULL);
  assert(secure.keys_captured);
  assert(!hci_le_bond_store_find(&bonds, 1, peer_address, &saved) &&
         !memcmp(saved.ltk, secure.ltk, 16));
  assert(!hci_le_secure_gatt_session_uninitialize(&secure) &&
         secure.identity == NULL);
  assert(!hci_le_bond_store_uninitialize(&bonds));
}

static void new_session_clears_retained_bond(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  setup_idle(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  assert(secure.phase == HCI_LE_SECURE_GATT_IDLE);
  secure.pairing_method = HCI_SMP_INITIATOR_METHOD_JUST_WORKS;
  secure.encryption_key_size = 16;
  secure.received_key_mask = SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  secure.peer_identity_address_type = 1;
  memset(secure.peer_identity_address, 0xa5,
         sizeof(secure.peer_identity_address));
  memset(secure.ltk, 0xb6, sizeof(secure.ltk));
  memset(secure.peer_irk, 0xc7, sizeof(secure.peer_irk));
  memset(secure.peer_csrk, 0xd8, sizeof(secure.peer_csrk));
  secure.keys_captured = true;
  const uint8_t scan_parameters[] = {4, 0x0e, 4, 1, 0x0b, 0x20, 0};
  const uint8_t scan_enable[] = {4, 0x0e, 4, 1, 0x0c, 0x20, 0};
  append(scan_parameters, sizeof(scan_parameters));
  append(scan_enable, sizeof(scan_enable));
  assert(!hci_le_secure_gatt_session_start(&secure, &request, 1000, NULL,
                                           NULL));
  assert(secure.phase == HCI_LE_SECURE_GATT_CONNECTING &&
         !secure.keys_captured && secure.pairing_method == 0 &&
         secure.encryption_key_size == 0 && secure.received_key_mask == 0 &&
         secure.peer_identity_address_type == 0 &&
         bytes_zero(secure.peer_identity_address, 6) &&
         bytes_zero(secure.ltk, 16) && bytes_zero(secure.peer_irk, 16) &&
         bytes_zero(secure.peer_csrk, 16));
}

static void bonded_reconnect_uses_stored_ltk(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  struct hci_le_bond_store_s store;
  memset(&store, 0, sizeof(store));
  assert(!hci_le_bond_store_initialize(&store));
  struct hci_le_bond_record_s just_works;
  memset(&just_works, 0, sizeof(just_works));
  just_works.peer_address_type = 1;
  const uint8_t peer[6] = {6, 5, 4, 3, 2, 1};
  memcpy(just_works.peer_address, peer, 6);
  just_works.pairing_method = HCI_LE_BOND_PAIRING_JUST_WORKS;
  just_works.encryption_key_size = 16;
  for (unsigned int i = 0; i < 16; i++) just_works.ltk[i] = i + 1;
  assert(!hci_le_bond_store_put(&store, &just_works));
  setup_connected_store(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT,
                        SMP_AUTH_SC, 0, &store);
  append_command_status(HCI_OP_LE_START_ENCRYPTION);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_REENCRYPTING);
  append_encryption_change();
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_REENCRYPTED &&
         secure.phase == HCI_LE_SECURE_GATT_GATT &&
         secure.pairing_method == HCI_SMP_INITIATOR_METHOD_JUST_WORKS &&
         secure.encryption_key_size == 16 && secure.keys_captured &&
         !memcmp(secure.ltk, just_works.ltk, 16));
  const uint8_t just_works_disconnected[] =
    {4, 0x05, 4, 0, 0x45, 0x03, 0x13};
  append(just_works_disconnected, sizeof(just_works_disconnected));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_IDLE);
  assert(!hci_le_secure_gatt_session_uninitialize(&secure));
  assert(!hci_le_bond_store_uninitialize(&store));

  const uint8_t passkey_bonds[] =
    {HCI_LE_BOND_PAIRING_PASSKEY_DISPLAY,
     HCI_LE_BOND_PAIRING_PASSKEY_ENTRY};
  const uint8_t passkey_methods[] =
    {HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY,
     HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY};
  const uint8_t passkey_io[] = {SMP_IO_DISPLAY_ONLY, SMP_IO_KEYBOARD_ONLY};
  for (unsigned int case_index = 0; case_index < 2; case_index++)
    {
      memset(&store, 0, sizeof(store));
      assert(!hci_le_bond_store_initialize(&store));
      struct hci_le_bond_record_s passkey_bond;
      memset(&passkey_bond, 0, sizeof(passkey_bond));
      passkey_bond.peer_address_type = 1;
      memcpy(passkey_bond.peer_address, peer, 6);
      passkey_bond.pairing_method = passkey_bonds[case_index];
      passkey_bond.encryption_key_size = 16;
      for (unsigned int i = 0; i < 16; i++) passkey_bond.ltk[i] = i + 1;
      assert(!hci_le_bond_store_put(&store, &passkey_bond));
      setup_connected_store(&transport, &secure, passkey_io[case_index],
                            SMP_AUTH_SC | SMP_AUTH_MITM, 0, &store);
      append_command_status(HCI_OP_LE_START_ENCRYPTION);
      assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
             secure.phase == HCI_LE_SECURE_GATT_REENCRYPTING);
      append_encryption_change();
      assert(secure_step(&secure) == HCI_LE_SECURE_GATT_REENCRYPTED &&
             secure.phase == HCI_LE_SECURE_GATT_GATT &&
             secure.pairing_method == passkey_methods[case_index] &&
             secure.keys_captured &&
             !memcmp(secure.ltk, passkey_bond.ltk, 16));
      append(just_works_disconnected, sizeof(just_works_disconnected));
      assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
             secure.phase == HCI_LE_SECURE_GATT_IDLE);
      assert(!hci_le_secure_gatt_session_uninitialize(&secure));
      assert(!hci_le_bond_store_uninitialize(&store));
    }

  memset(&store, 0, sizeof(store));
  assert(!hci_le_bond_store_initialize(&store));
  struct hci_le_bond_record_s record;
  memset(&record, 0, sizeof(record));
  record.peer_address_type = 1;
  memcpy(record.peer_address, peer, 6);
  record.identity_address_type = 0;
  for (unsigned int i = 0; i < 6; i++) record.identity_address[i] = i + 1;
  record.pairing_method = HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON;
  record.encryption_key_size = 16;
  record.received_key_mask = SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  for (unsigned int i = 0; i < 16; i++)
    {
      record.ltk[i] = i + 1;
      record.irk[i] = i + 0x20;
      record.csrk[i] = i + 0x40;
    }
  assert(!hci_le_bond_store_put(&store, &record));
  setup_connected_store(&transport, &secure, SMP_IO_DISPLAY_YES_NO,
                        SMP_AUTH_SC | SMP_AUTH_MITM,
                        SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY, &store);
  append_command_status(HCI_OP_LE_START_ENCRYPTION);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_REENCRYPTING &&
         secure.smp.identity == NULL &&
         secure.reconnect.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION);
  const struct write_record_s *start = &model.writes[model.write_count - 1u];
  assert(start->length == 32 && start->bytes[0] == 1 &&
         start->bytes[1] == 0x19 && start->bytes[2] == 0x20 &&
         start->bytes[3] == 28 && start->bytes[4] == 0x45 &&
         start->bytes[5] == 0x03);
  for (unsigned int i = 0; i < 16; i++)
    assert(start->bytes[16 + i] == record.ltk[i]);
  append_encryption_change();
  const uint8_t irk[16] =
    {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
     0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f};
  const uint8_t csrk[16] =
    {0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
     0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f};
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_REENCRYPTED &&
         secure.phase == HCI_LE_SECURE_GATT_GATT &&
         secure.reconnect.identity == NULL && secure.keys_captured &&
         secure.pairing_method ==
           HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON &&
         secure.encryption_key_size == 16 &&
         !memcmp(secure.ltk, record.ltk, 16) &&
         !memcmp(secure.peer_irk, irk, 16) &&
         !memcmp(secure.peer_csrk, csrk, 16) &&
         secure.peer_identity_address_type == 0 &&
         !memcmp(secure.peer_identity_address, record.identity_address, 6) &&
         secure.received_key_mask ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY));
  assert(!hci_le_gatt_session_enqueue_exchange_mtu(&secure.session, NULL));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  append_completion();
  const uint8_t gatt_response[] =
    {2, 0x45, 0x33, 7, 0, 3, 0, 4, 0, ATT_OP_EXCHANGE_MTU_RESPONSE,
     0x30, 0};
  append(gatt_response, sizeof(gatt_response));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.session.gatt.mtu == 48);
  const uint8_t disconnected[] = {4, 0x05, 4, 0, 0x45, 0x03, 0x13};
  append(disconnected, sizeof(disconnected));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_IDLE);
  assert(!hci_le_secure_gatt_session_uninitialize(&secure));
  assert(!hci_le_bond_store_uninitialize(&store));
}

static void missing_bond_falls_back_to_pairing(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  struct hci_le_bond_store_s store;
  memset(&store, 0, sizeof(store));
  assert(!hci_le_bond_store_initialize(&store));
  setup_connected_store(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT,
                        SMP_AUTH_SC, 0, &store);
  for (unsigned int i = 0; i < 10; i++) append_rand(0, (uint8_t)i);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_PAIRING &&
         secure.reconnect.identity == NULL &&
         secure.smp.identity == &secure.smp &&
         secure.smp.state == HCI_SMP_CLIENT_SENDING);
}

static void no_store_still_starts_pairing(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  setup_connected(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  secure.config.passkey_available = true;
  secure.config.passkey = 123456u;
  for (unsigned int i = 0; i < 10; i++) append_rand(0, (uint8_t)i);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
         secure.phase == HCI_LE_SECURE_GATT_PAIRING &&
         secure.reconnect.identity == NULL &&
         secure.smp.identity == &secure.smp &&
         secure.smp.initiator.config.passkey_available &&
         secure.smp.initiator.config.passkey == 123456u &&
         secure.smp.state == HCI_SMP_CLIENT_SENDING);
}

static void pairing_passkey_methods_are_stored(void)
{
  const uint8_t methods[] =
    {HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY,
     HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY};
  const uint8_t stored_methods[] =
    {HCI_LE_BOND_PAIRING_PASSKEY_DISPLAY,
     HCI_LE_BOND_PAIRING_PASSKEY_ENTRY};
  for (unsigned int i = 0; i < 2; i++)
    {
      struct hci_transport_s transport;
      struct hci_le_secure_gatt_session_s secure;
      struct hci_le_bond_store_s store;
      memset(&store, 0, sizeof(store));
      assert(!hci_le_bond_store_initialize(&store));
      setup_connected_store(&transport, &secure, SMP_IO_KEYBOARD_DISPLAY,
                            SMP_AUTH_SC | SMP_AUTH_MITM, 0, &store);
      const struct hci_smp_client_config_s config =
        {{0, {1, 2, 3, 4, 5, 6}}, {1, {6, 5, 4, 3, 2, 1}},
         SMP_IO_KEYBOARD_DISPLAY, SMP_AUTH_SC | SMP_AUTH_MITM, 0,
         false, 0, 0, NULL, NULL};
      assert(!hci_smp_client_initialize(&secure.smp,
                                        &secure.session.acl_tx, 0x345,
                                        &config));
      secure.phase = HCI_LE_SECURE_GATT_PAIRING;
      secure.smp.state = HCI_SMP_CLIENT_WAIT_ENCRYPTION;
      secure.smp.initiator.method = methods[i];
      secure.smp.initiator.encryption_key_size = 16;
      for (unsigned int j = 0; j < 16; j++)
        secure.smp.initiator.ltk[j] = (uint8_t)(i * 0x20u + j + 1u);
      append_encryption_change();
      assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PAIRED &&
             secure.phase == HCI_LE_SECURE_GATT_GATT &&
             secure.smp.identity == NULL &&
             secure.pairing_method == methods[i] &&
             secure.keys_captured);
      struct hci_le_bond_record_s saved;
      const uint8_t peer_address[6] = {6, 5, 4, 3, 2, 1};
      assert(!hci_le_bond_store_find(&store, 1, peer_address, &saved) &&
             saved.pairing_method == stored_methods[i] &&
             !memcmp(saved.ltk, secure.ltk, 16));
      const uint8_t disconnected[] = {4, 0x05, 4, 0, 0x45, 0x03, 0x13};
      append(disconnected, sizeof(disconnected));
      assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS &&
             secure.phase == HCI_LE_SECURE_GATT_IDLE);
      assert(!hci_le_secure_gatt_session_uninitialize(&secure));
      assert(!hci_le_bond_store_uninitialize(&store));
    }
}

static void pairing_failure_never_opens_gatt(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  setup_connected(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  for (unsigned int i = 0; i < 10; i++) append_rand(0, (uint8_t)i);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  append_completion();
  const uint8_t failed[] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_REPEATED_ATTEMPTS};
  append_acl(SMP_CID_FIXED, failed, sizeof(failed));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_FAILED_ACTION &&
         secure.phase == HCI_LE_SECURE_GATT_FAILED &&
         secure.smp.failure_reason == SMP_ERROR_REPEATED_ATTEMPTS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_FAILED_ACTION);
  assert(hci_le_secure_gatt_session_numeric_confirm(&secure, true) ==
         -EINVAL);
  assert(hci_le_secure_gatt_session_start(&secure, &request, 1000, NULL,
                                          NULL) == -EBUSY);
  assert(hci_le_secure_gatt_session_uninitialize(&secure) == -EUCLEAN);
}

static void start_transition_and_pairing_disconnect(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  setup_idle(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  const uint8_t scan_parameters[] = {4, 0x0e, 4, 1, 0x0b, 0x20, 0};
  const uint8_t scan_enable[] = {4, 0x0e, 4, 1, 0x0c, 0x20, 0};
  append(scan_parameters, sizeof(scan_parameters));
  append(scan_enable, sizeof(scan_enable));
  assert(!hci_le_secure_gatt_session_start(&secure, &request, 1000, NULL,
                                           NULL));
  assert(secure.phase == HCI_LE_SECURE_GATT_CONNECTING &&
         secure.session.state == HCI_LE_GATT_SESSION_SCANNING);
  assert(hci_le_secure_gatt_session_start(&secure, &request, 1000, NULL,
                                          NULL) == -EBUSY);
  assert(hci_le_secure_gatt_session_uninitialize(&secure) == -EBUSY);

  setup_connected(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  for (unsigned int i = 0; i < 10; i++) append_rand(0, (uint8_t)i);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  append_completion();
  const uint8_t disconnected[] = {4, 0x05, 4, 0, 0x45, 0x03, 0x13};
  append(disconnected, sizeof(disconnected));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == -ECONNRESET &&
         secure.phase == HCI_LE_SECURE_GATT_FAILED);
  assert(hci_le_secure_gatt_session_uninitialize(&secure) == -EUCLEAN);
}

static void numeric_prompt_forwarding(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  setup_connected(&transport, &secure, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_SC | SMP_AUTH_MITM, 0);
  for (unsigned int i = 0; i < 10; i++) append_rand(0, (uint8_t)(i + 3));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  append_completion();
  const uint8_t response[] =
    {2, SMP_IO_DISPLAY_YES_NO, 0, SMP_AUTH_SC | SMP_AUTH_MITM, 16, 0, 0};
  append_acl(SMP_CID_FIXED, response, sizeof(response));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  append_completion();
  struct smp_public_key_s peer_key = {peer_public, peer_public + 32};
  uint8_t encoded[65];
  size_t length;
  assert(!smp_encode_public_key(&peer_key, encoded, sizeof(encoded),
                                &length));
  append_acl(SMP_CID_FIXED, encoded, length);
  for (unsigned int i = 0; i < 4; i++) append_rand(0, (uint8_t)i);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  uint8_t confirm[16];
  assert(!hci_smp_f4(peer_public, secure.smp.initiator.local_public,
                     peer_random, 0, confirm));
  uint8_t pdu[17];
  assert(!smp_encode_pairing_confirm(confirm, pdu, sizeof(pdu), &length));
  append_completion();
  append_acl(SMP_CID_FIXED, pdu, length);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  append_completion();
  assert(!smp_encode_pairing_random(peer_random, pdu, sizeof(pdu), &length));
  append_acl(SMP_CID_FIXED, pdu, length);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_WAIT);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_CONFIRM_NUMERIC &&
         secure.smp.state == HCI_SMP_CLIENT_WAIT_NUMERIC);
  assert(hci_le_secure_gatt_session_numeric_confirm(&secure, false) == 0);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_FAILED_ACTION &&
         secure.phase == HCI_LE_SECURE_GATT_FAILED);
}

static void validation_and_numeric_forwarding(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  memset(&secure, 0, sizeof(secure));
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  const struct hci_le_secure_gatt_config_s valid =
    {{0, {1, 2, 3, 4, 5, 6}}, SMP_IO_DISPLAY_YES_NO,
     SMP_AUTH_SC | SMP_AUTH_MITM, 0, NULL, false, 0, 0, NULL, NULL};
  assert(hci_le_secure_gatt_session_initialize(
           NULL, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &valid) == -EINVAL);
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, NULL) == -EINVAL);
  struct hci_le_secure_gatt_config_s invalid = valid;
  invalid.auth_req = SMP_AUTH_MITM;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL);
  invalid.io_capability = SMP_IO_NO_INPUT_OUTPUT;
  invalid.auth_req = SMP_AUTH_SC | SMP_AUTH_MITM;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  invalid = valid;
  struct hci_le_bond_store_s uninitialized_store;
  memset(&uninitialized_store, 0, sizeof(uninitialized_store));
  invalid.bond_store = &uninitialized_store;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  invalid = valid;
  invalid.responder_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  invalid = valid;
  invalid.initiator_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  invalid = valid;
  invalid.initiator_key_distribution = SMP_DIST_IDENTITY_KEY;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  const uint8_t local_irk[16] = {1};
  const uint8_t local_csrk[16] = {2};
  invalid.local_irk = local_irk;
  invalid.local_address.type = 2;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  invalid = valid;
  invalid.initiator_key_distribution = SMP_DIST_SIGNING_KEY;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  invalid = valid;
  invalid.passkey_available = true;
  invalid.passkey = 1000000u;
  assert(hci_le_secure_gatt_session_initialize(
           &secure, &transport, &policy, 1000, NULL, NULL, NULL, NULL, NULL,
           NULL, &invalid) == -EINVAL && model.write_count == 0);
  struct hci_le_secure_gatt_session_s accepted;
  memset(&accepted, 0, sizeof(accepted));
  invalid = valid;
  invalid.initiator_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  invalid.local_irk = local_irk;
  invalid.local_csrk = local_csrk;
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  append_controller_init();
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_le_secure_gatt_session_initialize(
            &accepted, &transport, &policy, 1000, NULL, NULL, NULL, NULL,
            NULL, NULL, &invalid));
  assert(!hci_le_secure_gatt_session_uninitialize(&accepted));
  setup_connected(&transport, &secure, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_SC | SMP_AUTH_MITM, 0);
  const struct hci_smp_client_config_s smp_config =
    {{0, {1, 2, 3, 4, 5, 6}}, {1, {6, 5, 4, 3, 2, 1}},
     SMP_IO_DISPLAY_YES_NO, SMP_AUTH_SC | SMP_AUTH_MITM, 0, false, 0,
     0, NULL, NULL};
  assert(!hci_smp_client_initialize(&secure.smp, &secure.session.acl_tx,
                                    0x345, &smp_config));
  secure.phase = HCI_LE_SECURE_GATT_CONNECTING;
  secure.smp.state = HCI_SMP_CLIENT_WAIT_NUMERIC;
  secure.smp.initiator.state = HCI_SMP_INITIATOR_WAIT_NUMERIC;
  secure.smp.initiator.numeric_requested = true;
  assert(hci_le_secure_gatt_session_numeric_confirm(&secure, true) ==
         -EINVAL);
  secure.phase = HCI_LE_SECURE_GATT_PAIRING;
  assert(hci_le_secure_gatt_session_numeric_confirm(&secure, true) == 0);
  assert(secure.smp.initiator.numeric_decided &&
         secure.smp.initiator.numeric_accepted);
  assert(hci_le_secure_gatt_session_numeric_confirm(&secure, false) ==
         -EBUSY);
  assert(hci_le_secure_gatt_session_step(&secure, 0, NULL, NULL, NULL, NULL) ==
         -EINVAL);
  assert(hci_le_secure_gatt_session_step(NULL, 1000, NULL, NULL, NULL, NULL) ==
         -ENODEV);
  assert(hci_le_secure_gatt_session_uninitialize(&secure) == -EBUSY);
}

static void gatt_phase_fault_is_exposed(void)
{
  struct hci_transport_s transport;
  struct hci_le_secure_gatt_session_s secure;
  setup_connected(&transport, &secure, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  secure.phase = HCI_LE_SECURE_GATT_GATT;
  assert(!hci_le_gatt_session_enqueue_exchange_mtu(&secure.session, NULL));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  append_completion();
  const uint8_t bad[] =
    {2, 0x45, 0x33, 5, 0, 1, 0, 4, 0, ATT_OP_WRITE_RESPONSE};
  append(bad, sizeof(bad));
  assert(secure_step(&secure) == HCI_LE_SECURE_GATT_PROGRESS);
  assert(secure_step(&secure) == -EPROTO &&
         secure.phase == HCI_LE_SECURE_GATT_FAILED &&
         secure.session.state == HCI_LE_GATT_SESSION_FAULT);
}

int main(void)
{
  prepare_peer_public();
  just_works_to_gatt_and_disconnect();
  new_session_clears_retained_bond();
  bonded_reconnect_uses_stored_ltk();
  missing_bond_falls_back_to_pairing();
  no_store_still_starts_pairing();
  pairing_passkey_methods_are_stored();
  pairing_failure_never_opens_gatt();
  start_transition_and_pairing_disconnect();
  numeric_prompt_forwarding();
  validation_and_numeric_forwarding();
  gatt_phase_fault_is_exposed();
  puts("LE secure GATT session tests passed.");
  return 0;
}
