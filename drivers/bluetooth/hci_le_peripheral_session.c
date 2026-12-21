/****************************************************************************
 * drivers/bluetooth/hci_le_peripheral_session.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_peripheral_session.h"

static bool valid(const struct hci_le_peripheral_session_s *session)
{
  return session != NULL && session->identity == session &&
         session->transport != NULL &&
         session->transport->identity == session->transport;
}

static bool config_valid(
  const struct hci_le_peripheral_session_config_s *config)
{
  if (config == NULL || config->io_capability > SMP_IO_KEYBOARD_DISPLAY ||
      (config->auth_req & SMP_AUTH_SC) == 0 ||
      (config->auth_req & (uint8_t)~SMP_AUTH_ALLOWED_MASK) != 0 ||
      (config->auth_req & SMP_AUTH_BONDING_MASK) > SMP_AUTH_BONDING ||
      (config->auth_req & (SMP_AUTH_KEYPRESS | SMP_AUTH_CT2)) != 0 ||
      (config->initiator_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      (config->responder_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      ((config->responder_key_distribution & SMP_DIST_IDENTITY_KEY) != 0 &&
       config->local_irk == NULL) ||
      ((config->responder_key_distribution & SMP_DIST_SIGNING_KEY) != 0 &&
       config->local_csrk == NULL) ||
      (config->passkey_available && config->passkey > 999999u))
    {
      return false;
    }
  return (config->auth_req & SMP_AUTH_MITM) == 0 ||
         config->io_capability != SMP_IO_NO_INPUT_OUTPUT;
}

int hci_le_peripheral_session_initialize(
  struct hci_le_peripheral_session_s *session,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy,
  const struct hci_le_peripheral_session_config_s *config,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (session == NULL || transport == NULL || policy == NULL ||
      !config_valid(config) || session->identity != NULL)
    {
      return -EINVAL;
    }
  memset(session, 0, sizeof(*session));
  session->config = *config;
  int ret = hci_le_advertiser_initialize(
    &session->advertiser, transport, policy, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  ret = hci_le_connections_initialize(&session->connections, transport);
  if (ret < 0)
    {
      (void)hci_le_advertiser_uninitialize(&session->advertiser);
      memset(session, 0, sizeof(*session));
      return ret;
    }
  session->transport = transport;
  session->identity = session;
  session->state = HCI_LE_PERIPHERAL_SESSION_IDLE;
  return 0;
}

int hci_le_peripheral_session_start(
  struct hci_le_peripheral_session_s *session,
  const struct hci_le_advertising_parameters_s *parameters,
  const uint8_t *advertising_data, size_t advertising_length,
  const uint8_t *scan_response_data, size_t scan_response_length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  session->event_callback = event_callback;
  session->event_argument = event_argument;
  if (session->state == HCI_LE_PERIPHERAL_SESSION_FAILED)
    {
      return -EUCLEAN;
    }
  if (session->state != HCI_LE_PERIPHERAL_SESSION_IDLE ||
      parameters == NULL ||
      parameters->own_address_type != HCI_LE_OWN_ADDRESS_PUBLIC)
    {
      return session->state != HCI_LE_PERIPHERAL_SESSION_IDLE ?
        -EBUSY : -EINVAL;
    }
  int ret = hci_le_advertiser_start(
    &session->advertiser, parameters, advertising_data, advertising_length,
    scan_response_data, scan_response_length, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      return ret;
    }
  session->state = HCI_LE_PERIPHERAL_SESSION_ADVERTISING;
  return 0;
}

static int route_event(void *argument,
                       const struct hci_h4_event_packet_s *event)
{
  struct hci_le_peripheral_session_s *session = argument;
  bool handled;
  int ret = hci_le_connections_event(&session->connections, event,
                                     &handled);
  if (ret < 0)
    {
      return ret;
    }
  if (handled)
    {
      struct hci_le_connections_s *connections =
        &session->connections;
      if (connections->last_disconnection_valid &&
          connections->last_disconnection.handle == session->handle)
        {
          session->disconnection = connections->last_disconnection;
          if (connections->last_disconnection.status == 0)
            {
              session->disconnected = true;
            }
        }
      return 0;
    }
  if (session->event_callback == NULL)
    {
      return -ENOMSG;
    }
  ret = session->event_callback(session->event_argument, event);
  return ret > 0 ? -EIO : ret;
}

static int connection_complete(void *argument,
                               const struct hci_le_connection_complete_s *value)
{
  struct hci_le_peripheral_session_s *session = argument;
  session->connection = *value;
  session->connection_pending = true;
  return 0;
}

static int finish_disconnect(struct hci_le_peripheral_session_s *session)
{
  session->disconnected = false;
  int ret = 0;
  if (session->gatt.identity != NULL)
    {
      session->gatt.pending_input = false;
      if (session->gatt.indication_pending)
        {
          ret = hci_gatt_server_clear_indication(&session->gatt);
        }
      if (ret == 0)
        {
          ret = hci_gatt_server_uninitialize(&session->gatt);
        }
    }
  if (ret == 0 && session->smp.identity != NULL)
    {
      (void)hci_smp_responder_client_uninitialize(&session->smp);
    }
  if (ret == 0 && session->acl_tx.identity != NULL)
    {
      ret = hci_acl_tx_uninitialize(&session->acl_tx);
    }
  session->handle = 0;
  if (ret < 0)
    {
      session->cleanup_error = ret;
      session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
      return HCI_LE_PERIPHERAL_SESSION_FAILED_ACTION;
    }
  session->cleanup_error = 0;
  session->state = HCI_LE_PERIPHERAL_SESSION_IDLE;
  return HCI_LE_PERIPHERAL_SESSION_DISCONNECTED_ACTION;
}

static int connect_from_advertisement(
  struct hci_le_peripheral_session_s *session, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  session->connection_pending = false;
  session->connection_status = session->connection.status;
  if (session->connection.status != 0)
    {
      session->state = HCI_LE_PERIPHERAL_SESSION_IDLE;
      return HCI_LE_PERIPHERAL_SESSION_CONNECTION_FAILED_ACTION;
    }
  int ret = hci_acl_tx_initialize(
    &session->acl_tx, session->transport,
    session->advertiser.controller.buffer.acl_mtu,
    session->advertiser.controller.buffer.acl_max_packets);
  if (ret < 0)
    {
      session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
      return ret;
    }
  ret = hci_le_connections_add(&session->connections, &session->connection);
  if (ret < 0)
    {
      (void)hci_acl_tx_uninitialize(&session->acl_tx);
      session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
      return ret;
    }
  struct hci_smp_responder_client_config_s config;
  memset(&config, 0, sizeof(config));
  config.local_address.type = HCI_LE_ADDRESS_PUBLIC;
  memcpy(config.local_address.address,
         session->advertiser.controller.address.bytes, 6);
  config.peer_address.type = session->connection.address_type;
  memcpy(config.peer_address.address, session->connection.address, 6);
  config.io_capability = session->config.io_capability;
  config.auth_req = session->config.auth_req;
  config.initiator_key_distribution =
    session->config.initiator_key_distribution;
  config.passkey_available = session->config.passkey_available;
  config.passkey = session->config.passkey;
  config.responder_key_distribution =
    session->config.responder_key_distribution;
  config.local_irk = session->config.local_irk;
  config.local_csrk = session->config.local_csrk;
  session->handle = session->connection.handle;
  ret = hci_smp_responder_client_initialize(
    &session->smp, &session->acl_tx, session->handle, &config);
  if (ret < 0)
    {
      session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
      return ret;
    }
  session->event_callback = event_callback;
  session->event_argument = event_argument;
  ret = hci_smp_responder_client_start(
    &session->smp, timeout_us, route_event, session);
  if (ret < 0)
    {
      session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
      return ret;
    }
  session->state = HCI_LE_PERIPHERAL_SESSION_PAIRING;
  return HCI_LE_PERIPHERAL_SESSION_CONNECTED_ACTION;
}

static int pairing_step(struct hci_le_peripheral_session_s *session,
                        unsigned int timeout_us,
                        hci_transport_event_fn event_callback,
                        void *event_argument)
{
  session->event_callback = event_callback;
  session->event_argument = event_argument;
  int ret = hci_smp_responder_client_step(
    &session->smp, timeout_us, route_event, session);
  if (session->disconnected)
    {
      return finish_disconnect(session);
    }
  if (ret < 0)
    {
      session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
      return ret;
    }
  switch (ret)
    {
      case HCI_SMP_RESPONDER_CLIENT_WAIT:
        return HCI_LE_PERIPHERAL_SESSION_WAIT;
      case HCI_SMP_RESPONDER_CLIENT_SEND_PDU:
        return HCI_LE_PERIPHERAL_SESSION_SEND_PDU;
      case HCI_SMP_RESPONDER_CLIENT_CONFIRM_NUMERIC:
        return HCI_LE_PERIPHERAL_SESSION_CONFIRM_NUMERIC;
      case HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION:
        session->state = HCI_LE_PERIPHERAL_SESSION_ENCRYPTED;
        return HCI_LE_PERIPHERAL_SESSION_PAIRED_ACTION;
      case HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION:
        session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
        return HCI_LE_PERIPHERAL_SESSION_FAILED_ACTION;
      default:
        session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
        return -EPROTO;
    }
}

static int encrypted_step(struct hci_le_peripheral_session_s *session,
                          unsigned int timeout_us,
                          hci_transport_event_fn event_callback,
                          void *event_argument)
{
  session->event_callback = event_callback;
  session->event_argument = event_argument;
  if (session->gatt.identity != NULL)
    {
      if (session->gatt.state == HCI_GATT_SERVER_SENDING)
        {
          int ret = hci_gatt_server_pump(&session->gatt, timeout_us);
          if (ret < 0)
            {
              session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
              return ret;
            }
          return ret > 0 ? HCI_LE_PERIPHERAL_SESSION_GATT_ACTION :
            HCI_LE_PERIPHERAL_SESSION_WAIT;
        }
      uint8_t previous_result = session->gatt.result;
      bool received;
      int ret = hci_gatt_server_receive(
        &session->gatt, timeout_us, route_event, session, &received);
      if (session->disconnected)
        {
          return finish_disconnect(session);
        }
      if (ret < 0 && ret != -ETIMEDOUT)
        {
          session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
          return ret;
        }
      if (ret == 0 && (received ||
                       session->gatt.result != previous_result ||
                       session->gatt.state == HCI_GATT_SERVER_SENDING))
        {
          return HCI_LE_PERIPHERAL_SESSION_GATT_ACTION;
        }
      return HCI_LE_PERIPHERAL_SESSION_WAIT;
    }
  bool received;
  int ret = hci_acl_tx_receive(&session->acl_tx, timeout_us, route_event,
                               session, NULL, NULL, &received);
  if (session->disconnected)
    {
      return finish_disconnect(session);
    }
  if (ret < 0 && ret != -ETIMEDOUT)
    {
      session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
      return ret;
    }
  return HCI_LE_PERIPHERAL_SESSION_WAIT;
}

int hci_le_peripheral_session_step(
  struct hci_le_peripheral_session_s *session, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  session->event_callback = event_callback;
  session->event_argument = event_argument;
  if (session->state == HCI_LE_PERIPHERAL_SESSION_FAILED)
    {
      return HCI_LE_PERIPHERAL_SESSION_FAILED_ACTION;
    }
  if (session->state == HCI_LE_PERIPHERAL_SESSION_IDLE)
    {
      return HCI_LE_PERIPHERAL_SESSION_WAIT;
    }
  if (session->state == HCI_LE_PERIPHERAL_SESSION_ADVERTISING)
    {
      bool received;
      int ret = hci_le_advertiser_receive(
        &session->advertiser, timeout_us, connection_complete, session,
        route_event, session, &received);
      if (ret < 0 && ret != -ETIMEDOUT)
        {
          session->state = HCI_LE_PERIPHERAL_SESSION_FAILED;
          return ret;
        }
      if (!session->connection_pending)
        {
          return HCI_LE_PERIPHERAL_SESSION_WAIT;
        }
      return connect_from_advertisement(session, timeout_us, event_callback,
                                        event_argument);
    }
  if (session->state == HCI_LE_PERIPHERAL_SESSION_PAIRING)
    {
      return pairing_step(session, timeout_us, event_callback,
                          event_argument);
    }
  return encrypted_step(session, timeout_us, event_callback,
                        event_argument);
}

int hci_le_peripheral_session_numeric_confirm(
  struct hci_le_peripheral_session_s *session, bool accepted)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (session->state != HCI_LE_PERIPHERAL_SESSION_PAIRING)
    {
      return -EINVAL;
    }
  return hci_smp_responder_client_numeric_confirm(&session->smp, accepted);
}

int hci_le_peripheral_session_gatt_initialize(
  struct hci_le_peripheral_session_s *session, uint16_t local_mtu,
  const struct hci_gatt_server_attribute_s *attributes,
  unsigned int attribute_count)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (session->state != HCI_LE_PERIPHERAL_SESSION_ENCRYPTED ||
      session->gatt.identity != NULL)
    {
      return -EBUSY;
    }
  int ret = hci_gatt_server_initialize(
    &session->gatt, &session->acl_tx, session->handle, local_mtu,
    attributes, attribute_count);
  if (ret == 0)
    {
      uint8_t security_level;
      if (session->smp.responder.method ==
          HCI_SMP_RESPONDER_METHOD_JUST_WORKS)
        {
          security_level = HCI_GATT_SERVER_SECURITY_ENCRYPTED;
        }
      else if (session->smp.responder.method >=
                 HCI_SMP_RESPONDER_METHOD_NUMERIC_COMPARISON &&
               session->smp.responder.method <=
                 HCI_SMP_RESPONDER_METHOD_PASSKEY_ENTRY)
        {
          security_level = HCI_GATT_SERVER_SECURITY_AUTHENTICATED;
        }
      else
        {
          ret = -EPROTO;
          security_level = HCI_GATT_SERVER_SECURITY_NONE;
        }
      if (ret == 0)
        {
          ret = hci_gatt_server_set_security(
            &session->gatt, security_level,
            session->smp.responder.encryption_key_size);
        }
      if (ret < 0)
        {
          (void)hci_gatt_server_uninitialize(&session->gatt);
        }
    }
  return ret;
}

int hci_le_peripheral_session_notify(
  struct hci_le_peripheral_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, bool indication)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (session->state != HCI_LE_PERIPHERAL_SESSION_ENCRYPTED ||
      session->gatt.identity == NULL)
    {
      return -EINVAL;
    }
  return hci_gatt_server_notify(&session->gatt, handle, value,
                                value_length, indication);
}

int hci_le_peripheral_session_disconnect(
  struct hci_le_peripheral_session_s *session, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (session->state != HCI_LE_PERIPHERAL_SESSION_ENCRYPTED)
    {
      return -EINVAL;
    }
  session->event_callback = event_callback;
  session->event_argument = event_argument;
  return hci_le_connections_disconnect(
    &session->connections, session->handle, reason, timeout_us,
    route_event, session);
}

int hci_le_peripheral_session_stop(
  struct hci_le_peripheral_session_s *session, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (session->state != HCI_LE_PERIPHERAL_SESSION_ADVERTISING)
    {
      return session->state == HCI_LE_PERIPHERAL_SESSION_IDLE ? 0 : -EBUSY;
    }
  session->event_callback = event_callback;
  session->event_argument = event_argument;
  int ret = hci_le_advertiser_stop(&session->advertiser, timeout_us,
                                   event_callback, event_argument);
  if (ret == 0)
    {
      session->state = HCI_LE_PERIPHERAL_SESSION_IDLE;
    }
  return ret;
}

int hci_le_peripheral_session_uninitialize(
  struct hci_le_peripheral_session_s *session)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (session->state != HCI_LE_PERIPHERAL_SESSION_IDLE ||
      session->acl_tx.identity != NULL || session->smp.identity != NULL ||
      session->gatt.identity != NULL)
    {
      return -EBUSY;
    }
  int ret = hci_le_connections_uninitialize(&session->connections);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_le_advertiser_uninitialize(&session->advertiser);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
