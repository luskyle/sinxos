#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_TIMER_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-timer-test/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU timer kernel: %s\n' "${KERNEL}"
if [[ ! -f "${KERNEL}" ]]; then
  printf 'Timer image not found: %s\n' "${KERNEL}" >&2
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
fdtput -t x "${DTB}" /soc/serial@7e201000 interrupts 0 79 4

set +e
{
  sleep 2
  printf 'dtinfo --summary\r'
  sleep 1
  printf 'echo timer-test-ready\r'
  sleep 1
} | timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${DTB},addr=0x3ff00000" >"${LOG}" 2>&1
STATUS=$?
set -e
OUTPUT="$(<"${LOG}")"

if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Eq $'^IRQSTATETEST PASS error=0\r?$' "${LOG}" ||
   ! grep -Eq $'^IRQDISPATCHTEST PASS error=0\r?$' "${LOG}" ||
   ! grep -Eq '^TIMERTEST PASS elapsed_us=[0-9]+ error=0' "${LOG}" ||
   ! grep -Eq '^CATCHUPTEST PASS ticks=[0-9]+ wake_ticks=[0-9]+ error=0' "${LOG}" ||
   ! awk '/^CATCHUPTEST PASS / {
     split($3, ticks, "="); split($4, wake, "=");
     if (ticks[2] >= 20 && wake[2] >= 20) valid = 1
   } END { exit !valid }' "${LOG}" ||
   ! grep -Eq '^SCHEDQTEST PASS counter_ticks=[0-9]+ error=0' "${LOG}" ||
   ! grep -Eq '^FIFOTEST PASS error=0' "${LOG}" ||
   ! grep -Eq '^HEAPALIGNTEST PASS error=0' "${LOG}" ||
   ! grep -Eq '^TASKINPUTTEST PASS error=0' "${LOG}" ||
   ! grep -Eq '^TASKARGTEST PASS errno=12 before=[0-9]+ after=[0-9]+ error=0' "${LOG}" ||
   ! awk '/^TASKARGTEST PASS / {
     split($4, before, "="); split($5, after, "=");
     if (before[2] + 0 >= after[2] + 0) valid = 1
   } END { exit !valid }' "${LOG}" ||
   ! grep -Eq '^USERSTACKTEST PASS result=-22 size=0 error=0' "${LOG}" ||
   ! grep -Eq '^TASKSTACKTEST PASS result=-75 size=0 error=0' "${LOG}" ||
   ! grep -Eq '^TASKFAILTEST PASS errno=12 before=[0-9]+ after=[0-9]+ error=0' "${LOG}" ||
   ! awk '/^TASKFAILTEST PASS / {
     split($4, before, "="); split($5, after, "=");
     if (before[2] + 0 >= after[2] + 0) valid = 1
   } END { exit !valid }' "${LOG}" ||
   ! grep -Eq '^TASKLIFETEST PASS before=[0-9]+ after=[0-9]+ error=0' "${LOG}" ||
   ! awk '/^TASKLIFETEST PASS / {
     split($3, before, "="); split($4, after, "=");
     if (before[2] + 0 >= after[2] + 0) valid = 1
   } END { exit !valid }' "${LOG}" ||
   ! grep -Fq 'Timer virtual interrupt: GIC ID 27 flags=0x00000f08' "${LOG}" ||
   [[ "${OUTPUT}" != *$'\r\ntimer-test-ready\r\n'* ]] ||
   grep -Eq '^(IRQSTATETEST|IRQDISPATCHTEST|TIMERTEST|CATCHUPTEST|SCHEDQTEST|FIFOTEST|TASKLIFETEST|TASKFAILTEST|TASKSTACKTEST|USERSTACKTEST|TASKARGTEST|TASKINPUTTEST|HEAPALIGNTEST) FAIL' "${LOG}"; then
  cat "${LOG}"
  printf 'QEMU timer and scheduling test failed.\n' >&2
  exit 1
fi

grep -E '^(IRQSTATETEST|IRQDISPATCHTEST|TIMERTEST|CATCHUPTEST|SCHEDQTEST|FIFOTEST|TASKLIFETEST|TASKFAILTEST|TASKSTACKTEST|USERSTACKTEST|TASKARGTEST|TASKINPUTTEST|HEAPALIGNTEST) PASS ' "${LOG}"
printf 'Raspberry Pi 4B QEMU timer and scheduling test passed.\n'
