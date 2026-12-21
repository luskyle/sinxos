/****************************************************************************
 * drivers/bluetooth/hci_le_gatt_session.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_gatt_session.h"

static bool valid(const struct hci_le_gatt_session_s *session)
{
  return session != NULL && session->identity == session &&
         session->transport != NULL &&
         session->transport->identity == session->transport;
}

static bool healthy(const struct hci_le_gatt_session_s *session)
{
  return valid(session) && session->state != HCI_LE_GATT_SESSION_FAULT &&
         !session->transport->fault;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int enter_fault(struct hci_le_gatt_session_s *session, int error)
{
  session->state = HCI_LE_GATT_SESSION_FAULT;
  return normal(error);
}

static bool request_valid(const struct hci_le_gatt_session_request_s *request)
{
  if (request == NULL)
    {
      return false;
    }
  const struct hci_le_connection_parameters_s *parameters =
    &request->connection_parameters;
  if ((parameters->peer_address_type != HCI_LE_ADDRESS_PUBLIC &&
       parameters->peer_address_type != HCI_LE_ADDRESS_RANDOM) ||
      parameters->scan_interval < 4u || parameters->scan_interval > 0x4000u ||
      parameters->scan_window < 4u ||
      parameters->scan_window > parameters->scan_interval ||
      (parameters->filter_policy !=
         HCI_LE_CONNECTION_FILTER_ACCEPT_ALL &&
       parameters->filter_policy !=
         HCI_LE_CONNECTION_FILTER_WHITELIST) ||
      parameters->own_address_type > HCI_LE_OWN_ADDRESS_RANDOM_IDENTITY ||
      parameters->interval_min < 0x0006u ||
      parameters->interval_min > 0x0c80u ||
      parameters->interval_max < parameters->interval_min ||
      parameters->interval_max > 0x0c80u ||
      parameters->latency > 0x01f3u ||
      parameters->supervision_timeout < 0x000au ||
      parameters->supervision_timeout > 0x0c80u ||
      parameters->minimum_ce_length > parameters->maximum_ce_length ||
      (uint64_t)parameters->supervision_timeout * 4u <=
        (uint64_t)(parameters->latency + 1u) * parameters->interval_max ||
      request->local_att_mtu < ATT_MIN_MTU ||
      request->local_att_mtu > ATT_MAX_PDU)
    {
      return false;
    }
  return true;
}

int hci_le_gatt_session_initialize(
  struct hci_le_gatt_session_s *session,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_le_gatt_session_report_fn report_callback, void *report_argument,
  hci_gatt_worker_notification_fn notification_callback,
  void *notification_argument)
{
  if (session == NULL || transport == NULL || policy == NULL ||
      transport->identity != transport || session->identity != NULL)
    {
      return -EINVAL;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  memset(session, 0, sizeof(*session));
  int ret = hci_le_scanner_initialize(&session->scanner, transport, policy,
                                      timeout_us, event_callback,
                                      event_argument);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_le_initiator_initialize(&session->initiator, transport);
  if (ret < 0)
    {
      (void)hci_le_scanner_uninitialize(&session->scanner);
      return ret;
    }
  ret = hci_le_connections_initialize(&session->connections, transport);
  if (ret < 0)
    {
      (void)hci_le_initiator_uninitialize(&session->initiator);
      (void)hci_le_scanner_uninitialize(&session->scanner);
      return ret;
    }
  session->transport = transport;
  session->report_callback = report_callback;
  session->report_argument = report_argument;
  session->notification_callback = notification_callback;
  session->notification_argument = notification_argument;
  session->state = HCI_LE_GATT_SESSION_IDLE;
  session->identity = session;
  return 0;
}

int hci_le_gatt_session_start(
  struct hci_le_gatt_session_s *session,
  const struct hci_le_gatt_session_request_s *request,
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
  if (!healthy(session))
    {
      return -EUCLEAN;
    }
  if (session->state != HCI_LE_GATT_SESSION_IDLE ||
      session->scanner.scanning)
    {
      return -EBUSY;
    }
  if (!request_valid(request))
    {
      return -EINVAL;
    }
  int ret = hci_le_scanner_start(
    &session->scanner, &request->scan_parameters,
    request->filter_duplicates, timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  session->request = *request;
  session->target_found = false;
  session->connection_handle = 0;
  session->state = HCI_LE_GATT_SESSION_SCANNING;
  return 0;
}

struct session_scan_s
{
  struct hci_le_gatt_session_s *session;
};

static int scan_reports(
  void *argument, const struct hci_le_advertising_report_s *reports,
  unsigned int report_count)
{
  struct session_scan_s *route = argument;
  struct hci_le_gatt_session_s *session = route->session;
  if (session->report_callback != NULL)
    {
      int ret = normal(session->report_callback(
        session->report_argument, reports, report_count));
      if (ret < 0)
        {
          return ret;
        }
    }
  for (unsigned int i = 0; i < report_count; i++)
    {
      if (reports[i].address_type ==
            session->request.connection_parameters.peer_address_type &&
          !memcmp(reports[i].address,
                  session->request.connection_parameters.peer_address,
                  sizeof(reports[i].address)))
        {
          session->target_found = true;
        }
    }
  return 0;
}

static bool connection_active(
  const struct hci_le_gatt_session_s *session, uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_LE_CONNECTION_SLOTS; i++)
    {
      if (session->connections.slots[i].active &&
          session->connections.slots[i].handle == handle)
        {
          return true;
        }
    }
  return false;
}

static bool gatt_idle(const struct hci_le_gatt_session_s *session)
{
  return session->worker.count == 0 && !session->worker.started &&
         !session->worker.confirmation_due &&
         !session->worker.confirmation_inflight &&
         session->gatt.state == HCI_GATT_CLIENT_IDLE &&
         !session->gatt.notification_valid;
}

static bool acl_idle(const struct hci_le_gatt_session_s *session)
{
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (session->acl_tx.slots[i].active)
        {
          return false;
        }
    }
  return true;
}

static int finish_connection(struct hci_le_gatt_session_s *session)
{
  if (!gatt_idle(session) || !acl_idle(session))
    {
      return enter_fault(session, -ECONNRESET);
    }
  int ret = hci_gatt_worker_uninitialize(&session->worker);
  if (ret < 0)
    {
      return enter_fault(session, ret);
    }
  ret = hci_gatt_client_uninitialize(&session->gatt);
  if (ret < 0)
    {
      return enter_fault(session, ret);
    }
  ret = hci_acl_tx_uninitialize(&session->acl_tx);
  if (ret < 0)
    {
      return enter_fault(session, ret);
    }
  session->connection_handle = 0;
  session->state = HCI_LE_GATT_SESSION_IDLE;
  return 0;
}

static int establish_gatt(struct hci_le_gatt_session_s *session)
{
  const struct hci_le_connection_complete_s *result =
    &session->initiator.result;
  int ret = hci_le_connections_add(&session->connections, result);
  if (ret < 0)
    {
      return enter_fault(session, ret);
    }
  ret = hci_acl_tx_initialize(
    &session->acl_tx, session->transport,
    session->scanner.controller.buffer.acl_mtu,
    session->scanner.controller.buffer.acl_max_packets);
  if (ret < 0)
    {
      return enter_fault(session, ret);
    }
  ret = hci_gatt_client_initialize(
    &session->gatt, &session->acl_tx, result->handle,
    session->request.local_att_mtu);
  if (ret < 0)
    {
      (void)hci_acl_tx_uninitialize(&session->acl_tx);
      return enter_fault(session, ret);
    }
  ret = hci_gatt_worker_initialize(
    &session->worker, &session->gatt,
    session->notification_callback, session->notification_argument);
  if (ret < 0)
    {
      (void)hci_gatt_client_uninitialize(&session->gatt);
      (void)hci_acl_tx_uninitialize(&session->acl_tx);
      return enter_fault(session, ret);
    }
  session->connection_handle = result->handle;
  session->state = HCI_LE_GATT_SESSION_CONNECTED;
  return 0;
}

struct session_event_s
{
  struct hci_le_gatt_session_s *session;
  hci_transport_event_fn callback;
  void *argument;
};

static int connected_event(void *argument,
                           const struct hci_h4_event_packet_s *event)
{
  struct session_event_s *route = argument;
  bool handled;
  int ret = hci_le_connections_event(&route->session->connections, event,
                                     &handled);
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
  return normal(route->callback(route->argument, event));
}

int hci_le_gatt_session_step(
  struct hci_le_gatt_session_s *session, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (!healthy(session))
    {
      return -EUCLEAN;
    }
  bool received = false;
  int ret;
  switch (session->state)
    {
      case HCI_LE_GATT_SESSION_IDLE:
        return 0;

      case HCI_LE_GATT_SESSION_SCANNING:
        {
          struct session_scan_s route = {session};
          ret = hci_le_scanner_receive(
            &session->scanner, timeout_us, scan_reports, &route,
            event_callback, event_argument, &received);
          if (ret < 0 && ret != -ETIMEDOUT)
            {
              return enter_fault(session, ret);
            }
          if (session->target_found)
            {
              ret = hci_le_scanner_stop(&session->scanner, timeout_us,
                                        event_callback, event_argument);
              if (ret < 0)
                {
                  return enter_fault(session, ret);
                }
              session->target_found = false;
              session->state =
                HCI_LE_GATT_SESSION_CONNECTION_START;
              return 1;
            }
          return received ? 1 : 0;
        }

      case HCI_LE_GATT_SESSION_CONNECTION_START:
        ret = hci_le_initiator_start(
          &session->initiator,
          &session->request.connection_parameters, timeout_us,
          event_callback, event_argument);
        if (ret < 0)
          {
            return enter_fault(session, ret);
          }
        session->state = HCI_LE_GATT_SESSION_CONNECTING;
        return 1;

      case HCI_LE_GATT_SESSION_CONNECTING:
        ret = hci_le_initiator_receive(
          &session->initiator, timeout_us, event_callback, event_argument,
          &received);
        if (ret < 0 && ret != -ETIMEDOUT)
          {
            return enter_fault(session, ret);
          }
        if (session->initiator.result_valid)
          {
            if (!session->initiator.connected)
              {
                session->state = HCI_LE_GATT_SESSION_IDLE;
                return 1;
              }
            ret = establish_gatt(session);
            return ret < 0 ? ret : 1;
          }
        return received ? 1 : 0;

      case HCI_LE_GATT_SESSION_CONNECTED:
        {
          struct session_event_s route =
            {session, event_callback, event_argument};
          ret = hci_gatt_worker_step(
            &session->worker, timeout_us, connected_event, &route,
            completion_callback, completion_argument);
          if (!connection_active(session, session->connection_handle))
            {
              int finish = finish_connection(session);
              if (finish < 0)
                {
                  return finish;
                }
              return ret < 0 ? ret : 1;
            }
          if (ret < 0 &&
              (session->worker.fault ||
               session->gatt.state == HCI_GATT_CLIENT_FAULT ||
               session->acl_tx.fault || session->transport->fault))
            {
              session->state = HCI_LE_GATT_SESSION_FAULT;
            }
          return ret;
        }

      default:
        return enter_fault(session, -EPROTO);
    }
}

static int connected_ready(const struct hci_le_gatt_session_s *session)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!healthy(session))
    {
      return -EUCLEAN;
    }
  return session->state == HCI_LE_GATT_SESSION_CONNECTED ? 0 : -EBUSY;
}

int hci_le_gatt_session_enqueue_exchange_mtu(
  struct hci_le_gatt_session_s *session, uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret :
    hci_gatt_worker_enqueue_exchange_mtu(&session->worker, sequence);
}

int hci_le_gatt_session_enqueue_discover_services(
  struct hci_le_gatt_session_s *session, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_discover_services(
    &session->worker, start_handle, end_handle, sequence);
}

int hci_le_gatt_session_enqueue_discover_characteristics(
  struct hci_le_gatt_session_s *session, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_discover_characteristics(
    &session->worker, start_handle, end_handle, sequence);
}

int hci_le_gatt_session_enqueue_discover_descriptors(
  struct hci_le_gatt_session_s *session, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_discover_descriptors(
    &session->worker, start_handle, end_handle, sequence);
}

int hci_le_gatt_session_enqueue_read_attribute(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_read_attribute(
    &session->worker, handle, sequence);
}

int hci_le_gatt_session_enqueue_read_blob(
  struct hci_le_gatt_session_s *session, uint16_t handle, uint16_t offset,
  uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_read_blob(
    &session->worker, handle, offset, sequence);
}

int hci_le_gatt_session_enqueue_write_attribute(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_write_attribute(
    &session->worker, handle, value, value_length, sequence);
}

int hci_le_gatt_session_enqueue_subscribe(
  struct hci_le_gatt_session_s *session, uint16_t descriptor_handle,
  bool notifications, bool indications, uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_subscribe(
    &session->worker, descriptor_handle, notifications, indications,
    sequence);
}

int hci_le_gatt_session_enqueue_read_long(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_read_long(
    &session->worker, handle, sequence);
}

int hci_le_gatt_session_enqueue_write_long(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *sequence)
{
  int ret = connected_ready(session);
  return ret < 0 ? ret : hci_gatt_worker_enqueue_write_long(
    &session->worker, handle, value, value_length, sequence);
}

int hci_le_gatt_session_disconnect(
  struct hci_le_gatt_session_s *session, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  int ret = connected_ready(session);
  if (ret < 0)
    {
      return ret;
    }
  if (!gatt_idle(session) || !acl_idle(session))
    {
      return -EBUSY;
    }
  return hci_le_connections_disconnect(
    &session->connections, session->connection_handle, reason, timeout_us,
    event_callback, event_argument);
}

int hci_le_gatt_session_uninitialize(
  struct hci_le_gatt_session_s *session)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!healthy(session))
    {
      return -EUCLEAN;
    }
  if (session->state != HCI_LE_GATT_SESSION_IDLE ||
      session->scanner.scanning ||
      session->initiator.state != HCI_LE_INITIATOR_IDLE ||
      session->connection_handle != 0)
    {
      return -EBUSY;
    }
  for (unsigned int i = 0; i < HCI_LE_CONNECTION_SLOTS; i++)
    {
      if (session->connections.slots[i].active)
        {
          return -EBUSY;
        }
    }
  int ret = hci_le_initiator_uninitialize(&session->initiator);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_le_connections_uninitialize(&session->connections);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_le_scanner_uninitialize(&session->scanner);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
