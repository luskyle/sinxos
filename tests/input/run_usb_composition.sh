#!/usr/bin/env bash
set -euo pipefail
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH
root="$(cd "$(dirname "$0")/../.." && pwd)"
build="$(mktemp -d)"
trap 'rm -rf -- "${build}"' EXIT
flags=(-std=c11 -Wall -Wextra -Werror -g -pthread
       -fsanitize=address,undefined -fno-omit-frame-pointer)
for wheel in 0 1; do
  options=()
  if [[ "${wheel}" == 1 ]]; then options+=(-DCONFIG_INPUT_MOUSE_WHEEL); fi
  for source in tests/input/inputdev_fixture.c drivers/input/input_upper.c \
                drivers/input/usb_hid_input.c drivers/input/usb_hid_inputdev.c; do
    object="${build}/$(basename "${source}" .c).o"
    gcc "${flags[@]}" "${options[@]}" -I"${root}/tests/input/include" \
      -I"${root}/tests/genet/include" -I"${root}" \
      -c "${root}/${source}" -o "${object}"
  done
  gcc "${flags[@]}" -I"${root}/tests/usb/include" \
    -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/usb/test_raspi4b_hid_inputdev.c" \
    "${root}/tests/usb/owner_fixture.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_usb_hid.c" \
    "${root}/drivers/usb/usb_hid_boot.c" \
    "${root}/drivers/usb/usb_config.c" "${root}/drivers/usb/xhci.c" \
    "${build}"/*.o -o "${build}/composition"
  "${build}/composition"
done
