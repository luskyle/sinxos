#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_FILE_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"
printf 'QEMU kernel: %s\n' "${KERNEL}"
LOG="$(mktemp)"
trap 'rm -f -- "${LOG}"' EXIT

if [[ ! -f "${KERNEL}" ]]; then
  printf 'Selected QEMU kernel not found: %s\n' "${KERNEL}" >&2
  exit 2
fi

set +e
{
  sleep 2
  printf 'touch rm-keep\rtouch -flag\rrm -f --invalid rm-keep\rls /\r'
  printf 'rm -f /no-such-file\rrm -f -- -flag\rls /\recho file-test-done\r'
  printf 'mkdir /paths\rmkdir /paths/dir\rtouch /paths/dir/leaf\r'
  printf 'ls /paths//dir///\rtouch /paths/dir///new\rcat /paths/dir/new\r'
  printf 'ls /paths/dir/leaf//\rls /paths/missing///\recho path-test-done\r'
  printf 'touch /copy-source\rtouch /copy-target\r'
  printf 'cp /copy-source /copy-target\rcat /copy-target\recho copy-test-done\r'
  printf 'cp /copy-source /copy-source\rcp /paths/dir/leaf /paths//dir///leaf\r'
  printf 'cp /copy-source /copy-created\rcat /copy-created\recho identity-test-done\r'
  printf 'ls /paths/dir/.\rls /paths/dir/..\r'
  printf 'touch /paths/dir/../parent-file\rcat /paths/parent-file\r'
  printf 'ls /paths/missing/../dir\rls /paths/dir/leaf/../\r'
  printf 'ls /dev/../paths/dir\rls /paths/../dev\recho dot-test-done\r'
  printf 'mkdir /dot-empty\rrmdir /dot-empty/.\rrmdir /dot-empty/..\r'
  printf 'rm /dot-empty/.\rmv /dot-empty/. /dot-moved\r'
  printf 'mv /paths/parent-file /dot-empty/.\rcat /paths/parent-file\rls /dot-empty\r'
  printf 'mkdir /paths/missing/../unexpected-dir\rtouch /paths/missing/../unexpected-file\r'
  printf 'mkdir /paths/dir/../removable\rrmdir /paths/dir/../removable\r'
  printf 'touch /paths/dir/../moving\rmv /paths/dir/../moving /paths/dir/../moved\r'
  printf 'cat /paths/moved\rrm /paths/dir/../moved\rls /paths/moved\r'
  printf 'ls /paths/dir/../parent-file/\rcd /paths/dir\rcat ../parent-file\rcd /\r'
  printf 'echo dot-mutation-test-done\r'
  sleep 4
} | timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot >"${LOG}" 2>&1
status=$?
set -e
output="$(<"${LOG}")"

if [[ "${status}" -ne 124 ]] ||
   [[ "${output}" != *$'rm -f --invalid rm-keep\r\nUsage: rm [-f] [--] file...\r\n'* ]] ||
   [[ "${output}" != *$'rm -f /no-such-file\r\nsinxos-rpi4b> rm -f -- -flag\r\nsinxos-rpi4b> ls /\r\n'* ]] ||
   [[ "${output}" != *$'\r\nfile-test-done\r\n'* ]]; then
  cat "${LOG}"
  printf 'File command option test failed.\n' >&2
  exit 1
fi

before="${output%%$'sinxos-rpi4b> rm -f /no-such-file'*}"
after="${output#*$'sinxos-rpi4b> rm -f -- -flag\r\nsinxos-rpi4b> ls /\r\n'}"
after="${after%%$'sinxos-rpi4b> echo file-test-done'*}"
if [[ "${before}" != *$'\r\nrm-keep\r\n'* ]] ||
   [[ "${before}" != *$'\r\n-flag\r\n'* ]] ||
   [[ "${after}" != *$'rm-keep\r\n'* ]] ||
   [[ "${after}" == *'-flag'* ]]; then
  cat "${LOG}"
  printf 'File command option test modified the wrong files.\n' >&2
  exit 1
fi

if [[ "${output}" != *$'ls /paths//dir///\r\nleaf\r\nsinxos-rpi4b> touch /paths/dir///new\r\nsinxos-rpi4b> cat /paths/dir/new\r\nsinxos-rpi4b> '* ]] ||
   [[ "${output}" != *$'ls: /paths/dir/leaf//: Not a directory (20)\r\n'* ]] ||
   [[ "${output}" != *$'ls: /paths/missing///: No such file or directory (2)\r\n'* ]] ||
   [[ "${output}" != *$'\r\npath-test-done\r\n'* ]]; then
  cat "${LOG}"
  printf 'TMPFS repeated separator path test failed.\n' >&2
  exit 1
fi

if [[ "${output}" != *$'cp /copy-source /copy-target\r\nsinxos-rpi4b> cat /copy-target\r\nsinxos-rpi4b> '* ]] ||
   [[ "${output}" != *$'\r\ncopy-test-done\r\n'* ]]; then
  cat "${LOG}"
  printf 'Existing destination copy test failed.\n' >&2
  exit 1
fi

if [[ "${output}" != *$'cp /copy-source /copy-source\r\ncp: /copy-source: Invalid argument (22)\r\n'* ]] ||
   [[ "${output}" != *$'cp /paths/dir/leaf /paths//dir///leaf\r\ncp: /paths/dir/leaf: Invalid argument (22)\r\n'* ]] ||
   [[ "${output}" != *$'cp /copy-source /copy-created\r\nsinxos-rpi4b> cat /copy-created\r\nsinxos-rpi4b> '* ]] ||
   [[ "${output}" != *$'\r\nidentity-test-done\r\n'* ]]; then
  cat "${LOG}"
  printf 'Open file identity test failed.\n' >&2
  exit 1
fi

if [[ "${output}" != *$'ls /paths/dir/.\r\nnew\r\nleaf\r\n'* ]] ||
   [[ "${output}" != *$'ls /paths/dir/..\r\ndir\r\n'* ]] ||
   [[ "${output}" != *$'touch /paths/dir/../parent-file\r\nsinxos-rpi4b> cat /paths/parent-file\r\nsinxos-rpi4b> '* ]] ||
   [[ "${output}" != *$'ls: /paths/missing/../dir: No such file or directory (2)\r\n'* ]] ||
   [[ "${output}" != *$'ls: /paths/dir/leaf/../: Not a directory (20)\r\n'* ]] ||
   [[ "${output}" != *$'ls /dev/../paths/dir\r\nnew\r\nleaf\r\n'* ]] ||
   [[ "${output}" != *$'ls /paths/../dev\r\nconsole\r\n'* ]] ||
   [[ "${output}" != *$'\r\ndot-test-done\r\n'* ]]; then
  cat "${LOG}"
  printf 'VFS dot component and device overlay path test failed.\n' >&2
  exit 1
fi

if [[ "${output}" != *$'rmdir: /dot-empty/.: Invalid argument (22)\r\n'* ]] ||
   [[ "${output}" != *$'rmdir: /dot-empty/..: Directory not empty (39)\r\n'* ]] ||
   [[ "${output}" != *$'rm: /dot-empty/.: Is a directory (21)\r\n'* ]] ||
   [[ "${output}" != *$'mv: /dot-moved: Invalid argument (22)\r\n'* ]] ||
   [[ "${output}" != *$'mv: /dot-empty/.: Invalid argument (22)\r\n'* ]] ||
   [[ "${output}" != *$'cat /paths/parent-file\r\nsinxos-rpi4b> ls /dot-empty\r\nsinxos-rpi4b> '* ]] ||
   [[ "${output}" != *$'mkdir: /paths/missing/../unexpected-dir: No such file or directory (2)\r\n'* ]] ||
   [[ "${output}" != *$'touch: /paths/missing/../unexpected-file: No such file or directory (2)\r\n'* ]] ||
   [[ "${output}" != *$'mkdir /paths/dir/../removable\r\nsinxos-rpi4b> rmdir /paths/dir/../removable\r\nsinxos-rpi4b> '* ]] ||
   [[ "${output}" != *$'touch /paths/dir/../moving\r\nsinxos-rpi4b> mv /paths/dir/../moving /paths/dir/../moved\r\nsinxos-rpi4b> cat /paths/moved\r\nsinxos-rpi4b> '* ]] ||
   [[ "${output}" != *$'ls: /paths/moved: No such file or directory (2)\r\n'* ]] ||
   [[ "${output}" != *$'ls: /paths/dir/../parent-file/: Not a directory (20)\r\n'* ]] ||
   [[ "${output}" != *$'cd /paths/dir\r\nsinxos-rpi4b> cat ../parent-file\r\nsinxos-rpi4b> cd /\r\n'* ]] ||
   [[ "${output}" != *$'\r\ndot-mutation-test-done\r\n'* ]]; then
  cat "${LOG}"
  printf 'VFS dot mutation safety test failed.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B QEMU file command tests passed.\n'
