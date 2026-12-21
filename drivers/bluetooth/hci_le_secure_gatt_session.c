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

static bool numeric_io(uint8_t io)
{
  return io == SMP_IO_DISPLAY_YES_NO || io == SMP_IO_KEYBOARD_DISPLAY;
}

static bool config_valid(const struct hci_le_secure_gatt_config_s *config)
{
  if (config == NULL || config->local_address.type > 3 ||
      config->io_capability > SMP_IO_KEYBOARD_DISPLAY ||
      (config->auth_req & SMP_AUTH_SC) == 0 ||
      (config->responder_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      (config->auth_req & (uint8_t)~SMP_AUTH_ALLOWED_MASK) != 0 ||
      (config->auth_req & SMP_AUTH_BONDING_MASK) > SMP_AUTH_BONDING ||
      (config->auth_req & (SMP_AUTH_KEYPRESS | SMP_AUTH_CT2)) != 0)
    {
      return false;
    }
  return (config->auth_req & SMP_AUTH_MITM) == 0 ||
         numeric_io(config->io_capability);
}

static void clear_bond(struct hci_le_secure_gatt_session_s *secure)
{
  secure->pairing_method = 0;
  secure->encryption_key_size = 0;
  secure->received_key_mask = 0;
  secure->peer_identity_address_type = 0;
  memset(secure->peer_identity_address, 0,
         sizeof(secure->peer_identity_address));
  memset(secure->ltk, 0, sizeof(secure->ltk));
  memset(secure->peer_irk, 0, sizeof(secure->peer_irk));
  memset(secure->peer_csrk, 0, sizeof(secure->peer_csrk));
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
     secure->config.responder_key_distribution};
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
      return start_pairing(secure, timeout_us, event_callback,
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
      return start_pairing(secure, timeout_us, event_callback,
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
