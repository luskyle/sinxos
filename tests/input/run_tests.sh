#!/usr/bin/env bash
set -euo pipefail
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH
root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
for wheel in 0 1; do
  options=()
  if [[ "${wheel}" == 1 ]]; then options+=(-DCONFIG_INPUT_MOUSE_WHEEL); fi
  gcc -std=c11 -Wall -Wextra -Werror -g -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer "${options[@]}" \
    -I"${root}/tests/input/include" -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/input/test_input.c" "${root}/drivers/input/input_upper.c" \
    "${root}/drivers/input/usb_hid_input.c" -o "${binary}"
  "${binary}"
  gcc -std=c11 -Wall -Wextra -Werror -g -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer "${options[@]}" \
    -I"${root}/tests/input/include" -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/input/test_usb_hid_inputdev.c" \
    "${root}/drivers/input/usb_hid_inputdev.c" \
    "${root}/drivers/input/input_upper.c" \
    "${root}/drivers/input/usb_hid_input.c" -o "${binary}"
  "${binary}"
  gcc -std=c11 -Wall -Wextra -Werror -g -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer "${options[@]}" \
    -DCONFIG_RASPI4B_USB_HID_RUNTIME \
    -I"${root}/tests/input/include" -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/input/test_raspi4b_hid_command.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_hid_inputdev_shell.c" -o "${binary}"
  "${binary}"
done
bash "${root}/tests/input/run_usb_composition.sh"
python3 "${root}/tests/input/run_board_composition.py"
