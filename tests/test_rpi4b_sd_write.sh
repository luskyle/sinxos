#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_SD_WRITE_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-sd-write-test/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU SD write kernel: %s\n' "${KERNEL}"
if [[ ! -f "${KERNEL}" ]]; then
  printf 'SD write image not found: %s\n' "${KERNEL}" >&2
  exit 2
fi

for tool in dtc fdtput timeout truncate cmp python3 "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done
DTB="$(mktemp)"
LOG="$(mktemp)"
IMAGE="$(mktemp)"
EXPECTED="$(mktemp)"
trap 'rm -f -- "${DTB}" "${LOG}" "${IMAGE}" "${EXPECTED}"' EXIT
dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
fdtput -c "${DTB}" /emmc2bus
fdtput -t x "${DTB}" /emmc2bus '#address-cells' 2
fdtput -t x "${DTB}" /emmc2bus '#size-cells' 1
fdtput -t x "${DTB}" /emmc2bus ranges 0 7e000000 0 fe000000 1800000
fdtput -c "${DTB}" /emmc2bus/mmc@7e340000
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 compatible brcm,bcm2711-emmc2
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 reg 0 7e340000 100
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 interrupts 0 7e 4

run_case() {
  local expected="$1"
  shift
  set +e
  { sleep 3; printf 'echo sd-write-test-ready\r'; sleep 1; } |
    timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
      -smp 4 -display none -serial stdio -monitor none -no-reboot \
      -device "loader,file=${DTB},addr=0x3ff00000" "$@" >"${LOG}" 2>&1
  local status=$?
  set -e
  local output
  output="$(<"${LOG}")"
  if [[ "${status}" -ne 124 ]] ||
     ! grep -Fq "${expected}" "${LOG}" ||
     [[ "${output}" != *$'\r\nsd-write-test-ready\r\n'* ]]; then
    cat "${LOG}"
    printf 'SD write test failed: expected %s\n' "${expected}" >&2
    exit 1
  fi
}

run_case 'SDWRITETEST FAIL stage=cmd8 sectors=0 error=-110'
truncate -s 64M "${IMAGE}" "${EXPECTED}"
run_case 'SDWRITETEST FAIL stage=ready sectors=131072 error=-1' \
  -drive "if=none,id=sdtest,format=raw,file=${IMAGE}" \
  -device sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus
if ! cmp -s "${IMAGE}" "${EXPECTED}"; then
  printf 'Unmarked SD image was unexpectedly modified.\n' >&2
  exit 1
fi

for size in 64M 4G; do
  truncate -s 0 "${IMAGE}" "${EXPECTED}"
  truncate -s "${size}" "${IMAGE}" "${EXPECTED}"
  python3 - "${IMAGE}" "${EXPECTED}" <<'PY'
import sys

for path in sys.argv[1:]:
    with open(path, "r+b") as image:
        image.write(b"SINXOS QEMU DISPOSABLE SD WRITE TEST\x00")
with open(sys.argv[2], "r+b") as expected:
    expected.seek(-1024, 2)
    expected.write(bytes((i * 13 + (i // 512) * 41 + 17) % 256
                         for i in range(1024)))
PY
  sectors=131072
  if [[ "${size}" == 4G ]]; then
    sectors=8388608
  fi
  run_case "SDWRITETEST PASS stage=ready sectors=${sectors} error=0" \
    -drive "if=none,id=sdtest,format=raw,file=${IMAGE}" \
    -device sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus
  if ! cmp -s "${IMAGE}" "${EXPECTED}"; then
    printf 'SD %s write changed unexpected data or incorrect sectors.\n' "${size}" >&2
    exit 1
  fi
done

truncate -s 0 "${IMAGE}" "${EXPECTED}"
truncate -s 64M "${IMAGE}" "${EXPECTED}"
python3 - "${IMAGE}" "${EXPECTED}" <<'PY'
import sys

for path in sys.argv[1:]:
    with open(path, "r+b") as image:
        image.write(b"SINXOS QEMU DISPOSABLE SD WRITE TEST\x00")
PY
run_case 'SDWRITETEST PASS stage=ready sectors=131072 error=0' \
  -global generic-sdhci.wp-inverted=on \
  -drive "if=none,id=sdtest,format=raw,file=${IMAGE}" \
  -device sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus
if ! cmp -s "${IMAGE}" "${EXPECTED}"; then
  printf 'Write-protected SD image was modified.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B QEMU SD block-write tests passed.\n'
