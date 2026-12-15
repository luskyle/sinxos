#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_GPIO_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-gpio-test/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU GPIO kernel: %s\n' "${KERNEL}"
if [[ ! -f "${KERNEL}" ]]; then
  printf 'GPIO image not found: %s\n' "${KERNEL}" >&2
  exit 2
fi

for tool in dtc fdtput timeout "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

DTB="$(mktemp)"
LOG="$(mktemp)"
trap 'rm -f -- "${DTB}" "${LOG}"' EXIT
dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
fdtput -t x "${DTB}" /soc ranges \
  1000 0 fe201000 1000 3000 0 fd000000 100 \
  7e201000 0 fe201000 200 7e200000 0 fe200000 1000
fdtput -c "${DTB}" /soc/gpio@7e200000
fdtput -t s "${DTB}" /soc/gpio@7e200000 compatible brcm,bcm2711-gpio
fdtput -t x "${DTB}" /soc/gpio@7e200000 reg 7e200000 b4
fdtput "${DTB}" /soc/gpio@7e200000 gpio-controller
fdtput -t x "${DTB}" /soc/gpio@7e200000 '#gpio-cells' 2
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
  local emmc="${2:-eMMC2: CPU address=0x00000000fe340000 size=0x0000000000000100 GIC ID 158 flags=0x00000004}"
  set +e
  { sleep 2; printf 'dtinfo --summary\r'; sleep 1; } |
    timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
      -smp 4 -display none -serial stdio -monitor none -no-reboot \
      -device "loader,file=${DTB},addr=0x3ff00000" >"${LOG}" 2>&1
  local status=$?
  set -e
  if [[ "${status}" -ne 124 ]] ||
     ! grep -Fq "${expected}" "${LOG}" ||
     ! grep -Fq "${emmc}" "${LOG}"; then
    cat "${LOG}"
    printf 'GPIO/eMMC2 test failed: expected %s\n' "${expected}" >&2
    exit 1
  fi
}

run_case 'GPIOTEST PASS mode=qemu-output error=0'
fdtput -t s "${DTB}" /soc/gpio@7e200000 status disabled
run_case 'GPIOTEST FAIL mode=qemu-output error=-19'
fdtput -t s "${DTB}" /soc/gpio@7e200000 status okay
fdtput -t x "${DTB}" /soc/gpio@7e200000 reg 7e200004 b0
run_case 'GPIOTEST FAIL mode=qemu-output error=-22'
fdtput -t x "${DTB}" /soc/gpio@7e200000 reg 7e200000 b4
fdtput -t x "${DTB}" /soc/gpio@7e200000 '#gpio-cells' 1
run_case 'GPIOTEST FAIL mode=qemu-output error=-22'
fdtput -t x "${DTB}" /soc/gpio@7e200000 '#gpio-cells' 2
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 status disabled
run_case 'GPIOTEST PASS mode=qemu-output error=0' 'eMMC2: disabled'

printf 'Raspberry Pi 4B QEMU GPIO and eMMC2 discovery tests passed.\n'
