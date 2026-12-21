/****************************************************************************
 * drivers/bluetooth/hci_le_secure_gatt_session.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"
#include "hci_le_secure_gatt_session.h"

static bool valid(const struct hci_le_secure_gatt_session_s *secure)
{
  return secure != NULL && secure->identity == secure;
}

static void secure_zero(void *buffer, size_t length)
{
  volatile uint8_t *bytes = buffer;
  while (length-- != 0)
    {
      *bytes++ = 0;
    }
}

static bool config_valid(const struct hci_le_secure_gatt_config_s *config)
{
  if (config == NULL || config->local_address.type > 3 ||
      config->io_capability > SMP_IO_KEYBOARD_DISPLAY ||
      (config->auth_req & SMP_AUTH_SC) == 0 ||
      (config->passkey_available && config->passkey > 999999u) ||
      (config->responder_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      (config->initiator_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      ((config->initiator_key_distribution & SMP_DIST_IDENTITY_KEY) != 0 &&
       (config->local_irk == NULL || config->local_address.type > 1)) ||
      ((config->initiator_key_distribution & SMP_DIST_SIGNING_KEY) != 0 &&
       config->local_csrk == NULL) ||
      (config->bond_store != NULL &&
       config->bond_store->identity != config->bond_store) ||
      (config->auth_req & (uint8_t)~SMP_AUTH_ALLOWED_MASK) != 0 ||
      (config->auth_req & SMP_AUTH_BONDING_MASK) > SMP_AUTH_BONDING ||
      (config->auth_req & (SMP_AUTH_KEYPRESS | SMP_AUTH_CT2)) != 0)
    {
      return false;
    }
  return (config->auth_req & SMP_AUTH_MITM) == 0 ||
         config->io_capability != SMP_IO_NO_INPUT_OUTPUT;
}

static void clear_bond(struct hci_le_secure_gatt_session_s *secure)
{
  secure->pairing_method = 0;
  secure->encryption_key_size = 0;
  secure->received_key_mask = 0;
  secure->peer_identity_address_type = 0;
  memset(secure->peer_identity_address, 0,
         sizeof(secure->peer_identity_address));
  secure_zero(secure->ltk, sizeof(secure->ltk));
  secure_zero(secure->peer_irk, sizeof(secure->peer_irk));
  secure_zero(secure->peer_csrk, sizeof(secure->peer_csrk));
  secure->keys_captured = false;
}

int hci_le_secure_gatt_session_initialize(
  struct hci_le_secure_gatt_session_s *secure,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_le_gatt_session_report_fn report_callback, void *report_argument,
  hci_gatt_worker_notification_fn notification_callback,
  void *notification_argument,
  const struct hci_le_secure_gatt_config_s *smp_config)
{
  if (secure == NULL || secure->identity != NULL || !config_valid(smp_config))
    {
      return -EINVAL;
    }
  memset(secure, 0, sizeof(*secure));
  int ret = hci_le_gatt_session_initialize(
    &secure->session, transport, policy, timeout_us, event_callback,
    event_argument, report_callback, report_argument, notification_callback,
    notification_argument);
  if (ret < 0)
    {
      return ret;
    }
  secure->config = *smp_config;
  secure->phase = HCI_LE_SECURE_GATT_IDLE;
  secure->identity = secure;
  return 0;
}

int hci_le_secure_gatt_session_start(
  struct hci_le_secure_gatt_session_s *secure,
  const struct hci_le_gatt_session_request_s *request,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(secure))
    {
      return -ENODEV;
    }
  if (secure->phase != HCI_LE_SECURE_GATT_IDLE)
    {
      return -EBUSY;
    }
  int ret = hci_le_gatt_session_start(&secure->session, request, timeout_us,
                                      event_callback, event_argument);
  if (ret == 0)
    {
      clear_bond(secure);
      secure->phase = HCI_LE_SECURE_GATT_CONNECTING;
    }
  return ret;
}

static bool connection_active(
  const struct hci_le_secure_gatt_session_s *secure, uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_LE_CONNECTION_SLOTS; i++)
    {
      if (secure->session.connections.slots[i].active &&
          secure->session.connections.slots[i].handle == handle)
        {
          return true;
        }
    }
  return false;
}

struct secure_event_s
{
  struct hci_le_secure_gatt_session_s *secure;
  hci_transport_event_fn callback;
  void *argument;
};

static int pairing_event(void *argument,
                         const struct hci_h4_event_packet_s *event)
{
  struct secure_event_s *route = argument;
  bool handled;
  int ret = hci_le_connections_event(&route->secure->session.connections,
                                     event, &handled);
  if (ret < 0)
    {
      return ret;
    }
  if (handled)
    {
      return 0;
    }
  if (route->callback == NULL)
    {
      return -ENOMSG;
    }
  ret = route->callback(route->argument, event);
  return ret > 0 ? -EIO : ret;
}

static int start_pairing(
  struct hci_le_secure_gatt_session_s *secure, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  const struct hci_le_connection_parameters_s *connection =
    &secure->session.request.connection_parameters;
  struct hci_smp_client_config_s config =
    {secure->config.local_address,
     {connection->peer_address_type, {0}},
     secure->config.io_capability, secure->config.auth_req,
     secure->config.responder_key_distribution,
     secure->config.passkey_available, secure->config.passkey,
     secure->config.initiator_key_distribution, secure->config.local_irk,
     secure->config.local_csrk};
  memcpy(config.peer_address.address, connection->peer_address, 6);
  int ret = hci_smp_client_initialize(
    &secure->smp, &secure->session.acl_tx,
    secure->session.connection_handle, &config);
  if (ret < 0)
    {
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return ret;
    }
  ret = hci_smp_client_start(&secure->smp, timeout_us, event_callback,
                             event_argument);
  if (ret < 0)
    {
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return ret;
    }
  secure->phase = HCI_LE_SECURE_GATT_PAIRING;
  return HCI_LE_SECURE_GATT_PROGRESS;
}

static int save_pairing_bond(struct hci_le_secure_gatt_session_s *secure)
{
  if (secure->config.bond_store == NULL)
    {
      return 0;
    }
  const struct hci_le_connection_parameters_s *connection =
    &secure->session.request.connection_parameters;
  struct hci_le_bond_record_s record;
  memset(&record, 0, sizeof(record));
  int ret = 0;
  if (secure->smp.initiator.method == HCI_SMP_INITIATOR_METHOD_JUST_WORKS)
    {
      record.pairing_method = HCI_LE_BOND_PAIRING_JUST_WORKS;
    }
  else if (secure->smp.initiator.method ==
           HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON)
    {
      record.pairing_method = HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON;
    }
  else if (secure->smp.initiator.method ==
           HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY)
    {
      record.pairing_method = HCI_LE_BOND_PAIRING_PASSKEY_DISPLAY;
    }
  else if (secure->smp.initiator.method ==
           HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY)
    {
      record.pairing_method = HCI_LE_BOND_PAIRING_PASSKEY_ENTRY;
    }
  else
    {
      ret = -EPROTO;
    }
  record.peer_address_type = connection->peer_address_type;
  memcpy(record.peer_address, connection->peer_address, 6);
  record.identity_address_type = secure->smp.peer_identity_address_type;
  memcpy(record.identity_address, secure->smp.peer_identity_address, 6);
  record.encryption_key_size =
    secure->smp.initiator.encryption_key_size;
  record.received_key_mask = secure->smp.received_key_mask;
  memcpy(record.ltk, secure->smp.initiator.ltk, 16);
  memcpy(record.irk, secure->smp.peer_irk, 16);
  memcpy(record.csrk, secure->smp.peer_csrk, 16);
  if (ret == 0)
    {
      ret = hci_le_bond_store_put(secure->config.bond_store, &record);
    }
  secure_zero(&record, sizeof(record));
  return ret;
}

static int step_pairing(struct hci_le_secure_gatt_session_s *secure,
                        unsigned int timeout_us,
                        hci_transport_event_fn event_callback,
                        void *event_argument)
{
  struct secure_event_s route = {secure, event_callback, event_argument};
  int action = hci_smp_client_step(&secure->smp, timeout_us, pairing_event,
                                   &route);
  if (action < 0)
    {
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return action;
    }
  if (!connection_active(secure, secure->session.connection_handle))
    {
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return -ECONNRESET;
    }
  switch (action)
    {
      case HCI_SMP_CLIENT_CONFIRM_NUMERIC:
        return HCI_LE_SECURE_GATT_CONFIRM_NUMERIC;
      case HCI_SMP_CLIENT_ENCRYPTED_ACTION:
        {
          int ret = save_pairing_bond(secure);
          if (ret < 0)
            {
              (void)hci_smp_client_uninitialize(&secure->smp);
              clear_bond(secure);
              secure->phase = HCI_LE_SECURE_GATT_FAILED;
              return ret;
            }
        }
        secure->pairing_method = secure->smp.initiator.method;
        secure->encryption_key_size =
          secure->smp.initiator.encryption_key_size;
        secure->received_key_mask = secure->smp.received_key_mask;
        secure->peer_identity_address_type =
          secure->smp.peer_identity_address_type;
        memcpy(secure->peer_identity_address,
               secure->smp.peer_identity_address, 6);
        memcpy(secure->ltk, secure->smp.initiator.ltk, 16);
        memcpy(secure->peer_irk, secure->smp.peer_irk, 16);
        memcpy(secure->peer_csrk, secure->smp.peer_csrk, 16);
        secure->keys_captured = true;
        (void)hci_smp_client_uninitialize(&secure->smp);
        secure->phase = HCI_LE_SECURE_GATT_GATT;
        return HCI_LE_SECURE_GATT_PAIRED;
      case HCI_SMP_CLIENT_FAILED_ACTION:
        secure->phase = HCI_LE_SECURE_GATT_FAILED;
        return HCI_LE_SECURE_GATT_FAILED_ACTION;
      case HCI_SMP_CLIENT_SEND_PDU:
      case HCI_SMP_CLIENT_START_ENCRYPTION:
        return HCI_LE_SECURE_GATT_PROGRESS;
      case HCI_SMP_CLIENT_WAIT:
        return secure->smp.state == HCI_SMP_CLIENT_SENDING ?
          HCI_LE_SECURE_GATT_PROGRESS : HCI_LE_SECURE_GATT_WAIT;
      default:
        secure->phase = HCI_LE_SECURE_GATT_FAILED;
        return -EPROTO;
    }
}

static int step_reconnecting(struct hci_le_secure_gatt_session_s *secure,
                             unsigned int timeout_us,
                             hci_transport_event_fn event_callback,
                             void *event_argument)
{
  struct secure_event_s route = {secure, event_callback, event_argument};
  int action = hci_le_reconnect_client_step(
    &secure->reconnect, timeout_us, pairing_event, &route);
  if (action < 0)
    {
      (void)hci_le_reconnect_client_uninitialize(&secure->reconnect);
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return action;
    }
  if (!connection_active(secure, secure->session.connection_handle))
    {
      (void)hci_le_reconnect_client_uninitialize(&secure->reconnect);
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return -ECONNRESET;
    }
  switch (action)
    {
      case HCI_LE_RECONNECT_ENCRYPTED_ACTION:
        if (secure->reconnect.bond.pairing_method ==
            HCI_LE_BOND_PAIRING_JUST_WORKS)
          {
            secure->pairing_method = HCI_SMP_INITIATOR_METHOD_JUST_WORKS;
          }
        else if (secure->reconnect.bond.pairing_method ==
                 HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON)
          {
            secure->pairing_method =
              HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON;
          }
        else if (secure->reconnect.bond.pairing_method ==
                 HCI_LE_BOND_PAIRING_PASSKEY_DISPLAY)
          {
            secure->pairing_method =
              HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY;
          }
        else if (secure->reconnect.bond.pairing_method ==
                 HCI_LE_BOND_PAIRING_PASSKEY_ENTRY)
          {
            secure->pairing_method =
              HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY;
          }
        else
          {
            (void)hci_le_reconnect_client_uninitialize(&secure->reconnect);
            secure->phase = HCI_LE_SECURE_GATT_FAILED;
            return -EPROTO;
          }
        secure->encryption_key_size =
          secure->reconnect.bond.encryption_key_size;
        secure->received_key_mask =
          secure->reconnect.bond.received_key_mask;
        secure->peer_identity_address_type =
          secure->reconnect.bond.identity_address_type;
        memcpy(secure->peer_identity_address,
               secure->reconnect.bond.identity_address, 6);
        memcpy(secure->ltk, secure->reconnect.bond.ltk, 16);
        memcpy(secure->peer_irk, secure->reconnect.bond.irk, 16);
        memcpy(secure->peer_csrk, secure->reconnect.bond.csrk, 16);
        secure->keys_captured = true;
        (void)hci_le_reconnect_client_uninitialize(&secure->reconnect);
        secure->phase = HCI_LE_SECURE_GATT_GATT;
        return HCI_LE_SECURE_GATT_REENCRYPTED;
      case HCI_LE_RECONNECT_FAILED_ACTION:
        (void)hci_le_reconnect_client_uninitialize(&secure->reconnect);
        secure->phase = HCI_LE_SECURE_GATT_FAILED;
        return HCI_LE_SECURE_GATT_FAILED_ACTION;
      case HCI_LE_RECONNECT_WAIT:
        return HCI_LE_SECURE_GATT_WAIT;
      default:
        (void)hci_le_reconnect_client_uninitialize(&secure->reconnect);
        secure->phase = HCI_LE_SECURE_GATT_FAILED;
        return -EPROTO;
    }
}

static int begin_connection(struct hci_le_secure_gatt_session_s *secure,
                            unsigned int timeout_us,
                            hci_transport_event_fn event_callback,
                            void *event_argument)
{
  if (secure->config.bond_store == NULL)
    {
      return start_pairing(secure, timeout_us, event_callback, event_argument);
    }
  const struct hci_le_connection_parameters_s *connection =
    &secure->session.request.connection_parameters;
  bool require_mitm = (secure->config.auth_req & SMP_AUTH_MITM) != 0;
  int ret = hci_le_reconnect_client_initialize(
    &secure->reconnect, secure->session.transport,
    secure->config.bond_store, secure->session.connection_handle,
    connection->peer_address_type, connection->peer_address,
    SMP_MIN_ENCRYPTION_KEY_SIZE, require_mitm);
  if (ret < 0)
    {
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return ret;
    }
  ret = hci_le_reconnect_client_start(&secure->reconnect, timeout_us,
                                      event_callback, event_argument);
  if (ret == 0)
    {
      secure->phase = HCI_LE_SECURE_GATT_REENCRYPTING;
      return HCI_LE_SECURE_GATT_PROGRESS;
    }
  (void)hci_le_reconnect_client_uninitialize(&secure->reconnect);
  if (ret == -ENOENT || ret == -EACCES)
    {
      return start_pairing(secure, timeout_us, event_callback, event_argument);
    }
  secure->phase = HCI_LE_SECURE_GATT_FAILED;
  return ret;
}

int hci_le_secure_gatt_session_step(
  struct hci_le_secure_gatt_session_s *secure, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument)
{
  if (!valid(secure))
    {
      return -ENODEV;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (secure->phase == HCI_LE_SECURE_GATT_FAILED)
    {
      return HCI_LE_SECURE_GATT_FAILED_ACTION;
    }
  if (secure->phase == HCI_LE_SECURE_GATT_IDLE)
    {
      return HCI_LE_SECURE_GATT_WAIT;
    }
  if (secure->phase == HCI_LE_SECURE_GATT_PAIRING)
    {
      return step_pairing(secure, timeout_us, event_callback, event_argument);
    }
  if (secure->phase == HCI_LE_SECURE_GATT_REENCRYPTING)
    {
      return step_reconnecting(secure, timeout_us, event_callback,
                               event_argument);
    }
  if (secure->phase == HCI_LE_SECURE_GATT_GATT)
    {
      int ret = hci_le_gatt_session_step(
        &secure->session, timeout_us, event_callback, event_argument,
        completion_callback, completion_argument);
      if (secure->session.state == HCI_LE_GATT_SESSION_FAULT)
        {
          secure->phase = HCI_LE_SECURE_GATT_FAILED;
        }
      else if (secure->session.state == HCI_LE_GATT_SESSION_IDLE)
        {
          secure->phase = HCI_LE_SECURE_GATT_IDLE;
        }
      if (ret < 0)
        {
          return ret;
        }
      return ret > 0 ? HCI_LE_SECURE_GATT_PROGRESS : HCI_LE_SECURE_GATT_WAIT;
    }

  if (secure->session.state == HCI_LE_GATT_SESSION_CONNECTED)
    {
      return begin_connection(secure, timeout_us, event_callback,
                              event_argument);
    }

  int ret = hci_le_gatt_session_step(&secure->session, timeout_us,
                                     event_callback, event_argument,
                                     completion_callback, completion_argument);
  if (ret < 0)
    {
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return ret;
    }
  if (secure->session.state == HCI_LE_GATT_SESSION_CONNECTED)
    {
      return begin_connection(secure, timeout_us, event_callback,
                              event_argument);
    }
  if (secure->session.state == HCI_LE_GATT_SESSION_FAULT)
    {
      secure->phase = HCI_LE_SECURE_GATT_FAILED;
      return -EUCLEAN;
    }
  return ret > 0 ? HCI_LE_SECURE_GATT_PROGRESS : HCI_LE_SECURE_GATT_WAIT;
}

int hci_le_secure_gatt_session_numeric_confirm(
  struct hci_le_secure_gatt_session_s *secure, bool accepted)
{
  if (!valid(secure))
    {
      return -ENODEV;
    }
  if (secure->phase != HCI_LE_SECURE_GATT_PAIRING)
    {
      return -EINVAL;
    }
  return hci_smp_client_numeric_confirm(&secure->smp, accepted);
}

int hci_le_secure_gatt_session_uninitialize(
  struct hci_le_secure_gatt_session_s *secure)
{
  if (!valid(secure))
    {
      return -ENODEV;
    }
  if (secure->phase != HCI_LE_SECURE_GATT_IDLE)
    {
      return secure->phase == HCI_LE_SECURE_GATT_FAILED ? -EUCLEAN : -EBUSY;
    }
  int ret = hci_le_gatt_session_uninitialize(&secure->session);
  if (ret < 0)
    {
      return ret;
    }
  memset(secure, 0, sizeof(*secure));
  return 0;
}
