#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
uart_binary="$(mktemp)"
uart_irq_binary="$(mktemp)"
aux_irq_binary="$(mktemp)"
aux_irq_board_binary="$(mktemp)"
aux_uart_bound_binary="$(mktemp)"
bus_binary="$(mktemp)"
platform_binary="$(mktemp)"
device_binary="$(mktemp)"
hci_binary="$(mktemp)"
transport_binary="$(mktemp)"
controller_binary="$(mktemp)"
adapter_binary="$(mktemp)"
patch_binary="$(mktemp)"
bringup_binary="$(mktemp)"
bt_test_binary="$(mktemp)"
bt_runtime_binary="$(mktemp)"
bt_runtime_persist_binary="$(mktemp)"
bt_worker_binary="$(mktemp)"
bt_shell_binary="$(mktemp)"
reassembly_binary="$(mktemp)"
l2cap_binary="$(mktemp)"
flow_binary="$(mktemp)"
tx_binary="$(mktemp)"
events_binary="$(mktemp)"
scanner_binary="$(mktemp)"
advertiser_binary="$(mktemp)"
peripheral_session_binary="$(mktemp)"
initiator_binary="$(mktemp)"
connections_binary="$(mktemp)"
att_binary="$(mktemp)"
gatt_binary="$(mktemp)"
gatt_server_binary="$(mktemp)"
gatt_worker_binary="$(mktemp)"
session_binary="$(mktemp)"
smp_crypto_binary="$(mktemp)"
smp_ecc_binary="$(mktemp)"
smp_basic_binary="$(mktemp)"
le_security_binary="$(mktemp)"
smp_initiator_binary="$(mktemp)"
smp_responder_binary="$(mktemp)"
smp_responder_client_binary="$(mktemp)"
smp_client_binary="$(mktemp)"
secure_gatt_binary="$(mktemp)"
bond_store_binary="$(mktemp)"
bond_journal_binary="$(mktemp)"
bond_vfs_binary="$(mktemp)"
reconnect_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${uart_binary}" "${uart_irq_binary}" "${aux_irq_binary}" "${aux_irq_board_binary}" "${aux_uart_bound_binary}" "${bus_binary}" "${platform_binary}" "${device_binary}" "${hci_binary}" "${transport_binary}" "${controller_binary}" "${adapter_binary}" "${patch_binary}" "${bringup_binary}" "${bt_test_binary}" "${bt_runtime_binary}" "${bt_runtime_persist_binary}" "${bt_worker_binary}" "${bt_shell_binary}" "${reassembly_binary}" "${l2cap_binary}" "${flow_binary}" "${tx_binary}" "${events_binary}" "${scanner_binary}" "${advertiser_binary}" "${peripheral_session_binary}" "${initiator_binary}" "${connections_binary}" "${att_binary}" "${gatt_binary}" "${gatt_server_binary}" "${gatt_worker_binary}" "${session_binary}" "${smp_crypto_binary}" "${smp_ecc_binary}" "${smp_basic_binary}" "${le_security_binary}" "${smp_initiator_binary}" "${smp_responder_binary}" "${smp_responder_client_binary}" "${smp_client_binary}" "${secure_gatt_binary}" "${bond_store_binary}" "${bond_journal_binary}" "${bond_vfs_binary}" "${reconnect_binary}" "${fixture}"' EXIT

python3 "${root}/tests/test_bcm_hcd_resources_unit.py"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_hci_h4.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${hci_binary}"
"${hci_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_transport.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${transport_binary}"
"${transport_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_controller.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${controller_binary}"
"${controller_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/spi/include" \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_hci_adapter.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_hci.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${adapter_binary}"
"${adapter_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_bcm_patch.c" \
  "${root}/drivers/bluetooth/hci_bcm_patch.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${patch_binary}"
"${patch_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_bcm_bringup.c" \
  "${root}/drivers/bluetooth/hci_bcm_bringup.c" \
  "${root}/drivers/bluetooth/hci_bcm_patch.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${bringup_binary}"
"${bringup_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_bt_firmware_test.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_firmware_test.c" \
  -o "${bt_test_binary}"
"${bt_test_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/spi/include" \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_bt_runtime.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_runtime.c" \
  "${root}/drivers/bluetooth/hci_le_bond_store.c" -o "${bt_runtime_binary}"
"${bt_runtime_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_HCI_LE_BOND_VFS=1 \
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_bt_runtime.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_runtime.c" \
  "${root}/drivers/bluetooth/hci_le_bond_store.c" \
  -o "${bt_runtime_persist_binary}"
"${bt_runtime_persist_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/input/include" \
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_bt_runtime_worker.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_runtime_worker.c" \
  -o "${bt_worker_binary}"
"${bt_worker_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/input/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_bt_runtime_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_runtime_shell.c" \
  -o "${bt_shell_binary}"
"${bt_shell_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  -o "${reassembly_binary}"
"${reassembly_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_l2cap_basic.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" -o "${l2cap_binary}"
"${l2cap_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" -o "${flow_binary}"
"${flow_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${tx_binary}"
"${tx_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_hci_events.c" \
  "${root}/drivers/bluetooth/hci_events.c" -o "${events_binary}"
"${events_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_le_scanner.c" \
  "${root}/drivers/bluetooth/hci_le_scanner.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${scanner_binary}"
"${scanner_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_le_advertiser.c" \
  "${root}/drivers/bluetooth/hci_le_advertiser.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${advertiser_binary}"
"${advertiser_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_le_peripheral_session.c" \
  "${root}/drivers/bluetooth/hci_le_peripheral_session.c" \
  "${root}/drivers/bluetooth/hci_le_advertiser.c" \
  "${root}/drivers/bluetooth/hci_le_connections.c" \
  "${root}/drivers/bluetooth/smp_responder_client.c" \
  "${root}/drivers/bluetooth/smp_responder.c" \
  "${root}/drivers/bluetooth/smp_initiator.c" \
  "${root}/drivers/bluetooth/smp_basic.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/smp_ecc.c" \
  "${root}/drivers/bluetooth/gatt_server.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" \
  "${root}/drivers/bluetooth/att_basic.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc_dh.c" \
  -o "${peripheral_session_binary}"
"${peripheral_session_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_le_initiator.c" \
  "${root}/drivers/bluetooth/hci_le_initiator.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${initiator_binary}"
"${initiator_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_le_connections.c" \
  "${root}/drivers/bluetooth/hci_le_connections.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${connections_binary}"
"${connections_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_att_basic.c" \
  "${root}/drivers/bluetooth/att_basic.c" -o "${att_binary}"
"${att_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_gatt_client.c" \
  "${root}/drivers/bluetooth/gatt_client.c" \
  "${root}/drivers/bluetooth/att_basic.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${gatt_binary}"
"${gatt_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_gatt_server.c" \
  "${root}/drivers/bluetooth/gatt_server.c" \
  "${root}/drivers/bluetooth/att_basic.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${gatt_server_binary}"
"${gatt_server_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_gatt_worker.c" \
  "${root}/drivers/bluetooth/gatt_worker.c" \
  "${root}/drivers/bluetooth/gatt_client.c" \
  "${root}/drivers/bluetooth/att_basic.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${gatt_worker_binary}"
"${gatt_worker_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_le_gatt_session.c" \
  "${root}/drivers/bluetooth/hci_le_gatt_session.c" \
  "${root}/drivers/bluetooth/hci_le_connections.c" \
  "${root}/drivers/bluetooth/hci_le_initiator.c" \
  "${root}/drivers/bluetooth/hci_le_scanner.c" \
  "${root}/drivers/bluetooth/gatt_worker.c" \
  "${root}/drivers/bluetooth/gatt_client.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" \
  "${root}/drivers/bluetooth/att_basic.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" -o "${session_binary}"
"${session_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_smp_crypto.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  -o "${smp_crypto_binary}"
"${smp_crypto_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_smp_ecc.c" \
  "${root}/drivers/bluetooth/smp_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc_dh.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  -o "${smp_ecc_binary}"
"${smp_ecc_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_smp_basic.c" \
  "${root}/drivers/bluetooth/smp_basic.c" -o "${smp_basic_binary}"
"${smp_basic_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_le_security.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${le_security_binary}"
"${le_security_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_smp_initiator.c" \
  "${root}/drivers/bluetooth/smp_initiator.c" \
  "${root}/drivers/bluetooth/smp_basic.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/smp_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc_dh.c" \
  -o "${smp_initiator_binary}"
"${smp_initiator_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_smp_responder.c" \
  "${root}/drivers/bluetooth/smp_responder.c" \
  "${root}/drivers/bluetooth/smp_initiator.c" \
  "${root}/drivers/bluetooth/smp_basic.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/smp_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc_dh.c" \
  -o "${smp_responder_binary}"
"${smp_responder_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_smp_responder_client.c" \
  "${root}/drivers/bluetooth/smp_responder_client.c" \
  "${root}/drivers/bluetooth/smp_responder.c" \
  "${root}/drivers/bluetooth/smp_initiator.c" \
  "${root}/drivers/bluetooth/smp_basic.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/smp_ecc.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc_dh.c" \
  -o "${smp_responder_client_binary}"
"${smp_responder_client_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_smp_client.c" \
  "${root}/drivers/bluetooth/smp_client.c" \
  "${root}/drivers/bluetooth/smp_initiator.c" \
  "${root}/drivers/bluetooth/smp_basic.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/smp_ecc.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc_dh.c" \
  -o "${smp_client_binary}"
"${smp_client_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_le_secure_gatt_session.c" \
  "${root}/drivers/bluetooth/hci_le_secure_gatt_session.c" \
  "${root}/drivers/bluetooth/hci_le_reconnect_client.c" \
  "${root}/drivers/bluetooth/hci_le_bond_store.c" \
  "${root}/drivers/bluetooth/hci_le_gatt_session.c" \
  "${root}/drivers/bluetooth/smp_client.c" \
  "${root}/drivers/bluetooth/smp_initiator.c" \
  "${root}/drivers/bluetooth/smp_basic.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/smp_ecc.c" \
  "${root}/drivers/bluetooth/hci_le_connections.c" \
  "${root}/drivers/bluetooth/hci_le_initiator.c" \
  "${root}/drivers/bluetooth/hci_le_scanner.c" \
  "${root}/drivers/bluetooth/gatt_worker.c" \
  "${root}/drivers/bluetooth/gatt_client.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_acl_tx.c" \
  "${root}/drivers/bluetooth/hci_acl_reassembly.c" \
  "${root}/drivers/bluetooth/hci_flow_control.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" \
  "${root}/drivers/bluetooth/att_basic.c" \
  "${root}/drivers/bluetooth/l2cap_basic.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_ecc_dh.c" \
  -o "${secure_gatt_binary}"
"${secure_gatt_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" "${root}/tests/bluetooth/test_bond_store.c" \
  "${root}/drivers/bluetooth/hci_le_bond_store.c" -o "${bond_store_binary}"
"${bond_store_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_le_bond_journal.c" \
  "${root}/drivers/bluetooth/hci_le_bond_journal.c" \
  "${root}/drivers/bluetooth/hci_le_bond_store.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  -o "${bond_journal_binary}"
"${bond_journal_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/bluetooth/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_le_bond_vfs.c" \
  "${root}/drivers/bluetooth/hci_le_bond_vfs.c" \
  "${root}/drivers/bluetooth/hci_le_bond_journal.c" \
  "${root}/drivers/bluetooth/hci_le_bond_store.c" \
  "${root}/drivers/bluetooth/smp_crypto.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_aes_encrypt.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_cmac_mode.c" \
  "${root}/drivers/bluetooth/tinycrypt/tc_utils.c" \
  -o "${bond_vfs_binary}"
"${bond_vfs_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/bluetooth" \
  "${root}/tests/bluetooth/test_le_reconnect_client.c" \
  "${root}/drivers/bluetooth/hci_le_reconnect_client.c" \
  "${root}/drivers/bluetooth/hci_le_bond_store.c" \
  "${root}/drivers/bluetooth/hci_controller.c" \
  "${root}/drivers/bluetooth/hci_events.c" \
  "${root}/drivers/bluetooth/hci_transport.c" \
  "${root}/drivers/bluetooth/hci_h4.c" -o "${reconnect_binary}"
"${reconnect_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/serial" "${root}/tests/bluetooth/test_uart.c" \
  "${root}/drivers/serial/bcm2835_aux_uart.c" -o "${uart_binary}"
"${uart_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/serial" "${root}/tests/bluetooth/test_aux_uart_irq.c" \
  "${root}/drivers/serial/bcm2835_aux_uart.c" -o "${uart_irq_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/bluetooth/test_aux_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_irq.c" \
  -o "${aux_irq_binary}"
"${aux_irq_binary}"
"${uart_irq_binary}"

if [[ ${SINXOS_DTINFO_LIBFDT_DIR+x} ]]; then
  libfdt="${SINXOS_DTINFO_LIBFDT_DIR}"
elif [[ -f "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" ]]; then
  libfdt="${root}/libs/libc/fdt/dtc/libfdt"
else
  libfdt="${root}/_build/raspi4b-cli/_deps/dtc-src/libfdt"
fi
for file in "${libfdt}/libfdt.h" "${libfdt}/fdt.c"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing libfdt source: %s\n' "${file}" >&2; exit 2
  fi
done
dtc -Wno-unit_address_vs_reg -I dts -O dtb -o "${fixture}" \
  "${root}/tests/bluetooth/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/bluetooth/test_aux_irq_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_irq_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${aux_irq_board_binary}"
"${aux_irq_board_binary}" "${fixture}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/serial" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/bluetooth/test_aux_uart_irq_bound.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_uart_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_aux_irq.c" \
  "${root}/drivers/serial/bcm2835_aux_uart.c" \
  -o "${aux_uart_bound_binary}"
"${aux_uart_bound_binary}"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/bluetooth/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${binary}"
"${binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/bluetooth/test_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/serial/bcm2835_aux_uart.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${bus_binary}"
"${bus_binary}" "${fixture}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/spi/include" \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/bluetooth/test_platform.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_platform.c" \
  "${root}/drivers/clock/bcm2835_aux_gate.c" -o "${platform_binary}"
"${platform_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/spi/include" \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/bluetooth/test_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bt_platform.c" \
  "${root}/drivers/clock/bcm2835_aux_gate.c" -o "${device_binary}"
"${device_binary}"
