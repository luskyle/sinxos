#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
WORK_DIR="$(mktemp -d)"
trap 'rm -f -- "${WORK_DIR}/qemu" "${WORK_DIR}/result.log"; rmdir -- "${WORK_DIR}"' EXIT

cat >"${WORK_DIR}/qemu" <<'EOF'
#!/usr/bin/env bash
if [[ -n "${GUARD_UART_FAIL:-}" ]]; then
  idle=0
  total=1000
  is_irq=0
  if [[ "$*" != *raspi4b-qemu-cli-uart-test/sinxos-init* ]]; then
    is_irq=1
    idle=1000
  fi
  case "${GUARD_UART_FAIL}" in
    poll) [[ "${is_irq}" == 0 ]] && idle=60 ;;
    short) [[ "${is_irq}" == 0 ]] && total=490 ;;
    irq) [[ "${is_irq}" == 1 ]] && idle=790 ;;
  esac
  printf 'console: no registered DTB; using configured UART\r\n'
  if [[ "${is_irq}" == 1 ]]; then
    printf 'UARTIDLETEST PASS\r\n'
  fi
  printf 'UARTLOADTEST idle=%s total=%s\r\n' "${idle}" "${total}"
  printf 'sinxos-rpi4b> echo irq-first\r\nirq-first\r\n'
  printf 'sinxos-rpi4b> echo irq-second\r\nirq-second\r\n'
  printf 'sinxos-rpi4b> long input\r\nshell: input line too long\r\n'
  printf 'sinxos-rpi4b> echo irq-after-long\r\nirq-after-long\r\nsinxos-rpi4b> '
  cat >/dev/null
  exit 124
fi

wake_ticks=25
if [[ "${GUARD_LOW_WAKE:-0}" == 1 ]]; then
  wake_ticks=19
fi
after=100
if [[ "${GUARD_TASK_GROWTH:-0}" == 1 ]]; then
  after=101
fi
fail_after=100
fail_errno=12
if [[ "${GUARD_FAILURE_GROWTH:-0}" == 1 ]]; then
  fail_after=101
fi
if [[ "${GUARD_FAILURE_ERRNO:-0}" == 1 ]]; then
  fail_errno=1
fi
args_after=100
if [[ "${GUARD_ARGS_GROWTH:-0}" == 1 ]]; then
  args_after=101
fi
irq_result='IRQSTATETEST PASS error=0'
if [[ "${GUARD_IRQ_FAILURE:-0}" == 1 ]]; then
  irq_result=$'IRQSTATETEST PASS error=0\r\nIRQSTATETEST FAIL error=-5'
fi
dispatch_result='IRQDISPATCHTEST PASS error=0'
if [[ "${GUARD_DISPATCH_FAILURE:-0}" == 1 ]]; then
  dispatch_result=$'IRQDISPATCHTEST PASS error=0\r\nIRQDISPATCHTEST FAIL error=-5'
fi
printf '%s\r\n' \
  'console: no registered DTB; using configured UART' \
  'reboot: No such device (19)' \
  'EMMC2TEST PASS present=0 ' \
  'SDREADTEST FAIL stage=cmd8 sectors=0 first=00000000 second=00000000 last=00000000 error=-110' \
  'SDWRITETEST FAIL stage=cmd8 sectors=0 error=-110' \
  "${irq_result}" \
  "${dispatch_result}" \
  'TIMERTEST PASS elapsed_us=300000 error=0' \
  "CATCHUPTEST PASS ticks=25 wake_ticks=${wake_ticks} error=0" \
  'SCHEDQTEST PASS counter_ticks=1000 error=0' \
  'FIFOTEST PASS error=0' \
  'HEAPALIGNTEST PASS error=0' \
  'TASKINPUTTEST PASS error=0' \
  "TASKARGTEST PASS errno=12 before=100 after=${args_after} error=0" \
  'USERSTACKTEST PASS result=-22 size=0 error=0' \
  'TASKSTACKTEST PASS result=-75 size=0 error=0' \
  "TASKFAILTEST PASS errno=${fail_errno} before=100 after=${fail_after} error=0" \
  "TASKLIFETEST PASS before=100 after=${after} error=0" \
  'Timer virtual interrupt: GIC ID 27 flags=0x00000f08'
for marker in console-dtb-test-ok reset-refused storage-test-ready \
  sd-read-test-ready sd-write-test-ready timer-test-ready; do
  printf 'sinxos-rpi4b> echo %s\r\n' "${marker}"
  if [[ "${GUARD_TIMER_RESPONSE:-0}" == 1 && "${marker}" == timer-test-ready ]]; then
    printf '%s\r\n' "${marker}"
    printf 'sinxos-rpi4b> '
  fi
done
cat >/dev/null
exit 124
EOF
chmod +x "${WORK_DIR}/qemu"

check_failure() {
  local script="$1"
  local expected="$2"

  if QEMU_BIN="${WORK_DIR}/qemu" "${ROOT_DIR}/tests/${script}" \
      >"${WORK_DIR}/result.log" 2>&1; then
    printf '%s accepted echoed commands without responses.\n' "${script}" >&2
    exit 1
  fi

  if ! grep -Fq "${expected}" "${WORK_DIR}/result.log"; then
    cat "${WORK_DIR}/result.log"
    printf '%s failed for an unexpected reason.\n' "${script}" >&2
    exit 1
  fi
}

check_failure test_rpi4b_console_dtb.sh 'Console test did not reach an interactive shell'
check_failure test_rpi4b_reboot.sh 'Disabled watchdog was not rejected.'
check_failure test_rpi4b_emmc2.sh 'eMMC2 probe test failed:'
check_failure test_rpi4b_sd_read.sh 'SD read test failed:'
check_failure test_rpi4b_sd_write.sh 'SD write test failed:'
check_failure test_rpi4b_timer.sh 'QEMU timer and scheduling test failed.'

if ! GUARD_TIMER_RESPONSE=1 QEMU_BIN="${WORK_DIR}/qemu" \
     "${ROOT_DIR}/tests/test_rpi4b_timer.sh" >"${WORK_DIR}/result.log" 2>&1; then
  cat "${WORK_DIR}/result.log"
  printf 'Timer guard positive control failed.\n' >&2
  exit 1
fi
if GUARD_TIMER_RESPONSE=1 GUARD_IRQ_FAILURE=1 QEMU_BIN="${WORK_DIR}/qemu" \
     "${ROOT_DIR}/tests/test_rpi4b_timer.sh" >"${WORK_DIR}/result.log" 2>&1 ||
   ! grep -Fq 'QEMU timer and scheduling test failed.' "${WORK_DIR}/result.log"; then
  cat "${WORK_DIR}/result.log"
  printf 'Timer test accepted a failed IRQ state diagnostic.\n' >&2
  exit 1
fi
if GUARD_TIMER_RESPONSE=1 GUARD_DISPATCH_FAILURE=1 QEMU_BIN="${WORK_DIR}/qemu" \
     "${ROOT_DIR}/tests/test_rpi4b_timer.sh" >"${WORK_DIR}/result.log" 2>&1 ||
   ! grep -Fq 'QEMU timer and scheduling test failed.' "${WORK_DIR}/result.log"; then
  cat "${WORK_DIR}/result.log"
  printf 'Timer test accepted a failed IRQ dispatch diagnostic.\n' >&2
  exit 1
fi
if GUARD_TIMER_RESPONSE=1 GUARD_LOW_WAKE=1 QEMU_BIN="${WORK_DIR}/qemu" \
     "${ROOT_DIR}/tests/test_rpi4b_timer.sh" >"${WORK_DIR}/result.log" 2>&1 ||
   ! grep -Fq 'QEMU timer and scheduling test failed.' "${WORK_DIR}/result.log"; then
  cat "${WORK_DIR}/result.log"
  printf 'Timer test accepted a wakeup below the expected tick threshold.\n' >&2
  exit 1
fi
if GUARD_TIMER_RESPONSE=1 GUARD_TASK_GROWTH=1 QEMU_BIN="${WORK_DIR}/qemu" \
     "${ROOT_DIR}/tests/test_rpi4b_timer.sh" >"${WORK_DIR}/result.log" 2>&1 ||
   ! grep -Fq 'QEMU timer and scheduling test failed.' "${WORK_DIR}/result.log"; then
  cat "${WORK_DIR}/result.log"
  printf 'Timer test accepted growing task lifecycle heap usage.\n' >&2
  exit 1
fi
for fault in GUARD_FAILURE_GROWTH GUARD_FAILURE_ERRNO GUARD_ARGS_GROWTH; do
  if env "${fault}=1" GUARD_TIMER_RESPONSE=1 QEMU_BIN="${WORK_DIR}/qemu" \
       "${ROOT_DIR}/tests/test_rpi4b_timer.sh" >"${WORK_DIR}/result.log" 2>&1 ||
     ! grep -Fq 'QEMU timer and scheduling test failed.' "${WORK_DIR}/result.log"; then
    cat "${WORK_DIR}/result.log"
    printf 'Timer test accepted invalid task allocation failure: %s.\n' "${fault}" >&2
    exit 1
  fi
done

for case_name in poll short irq; do
  expected_mode=poll
  [[ "${case_name}" == irq ]] && expected_mode=irq
  if GUARD_UART_FAIL="${case_name}" QEMU_BIN="${WORK_DIR}/qemu" \
       "${ROOT_DIR}/tests/test_rpi4b_uart_irq.sh" >"${WORK_DIR}/result.log" 2>&1 ||
     ! grep -Fq "UART test failed: ${expected_mode} idle sampling" \
       "${WORK_DIR}/result.log"; then
    cat "${WORK_DIR}/result.log"
    printf 'UART test accepted invalid %s idle samples.\n' "${case_name}" >&2
    exit 1
  fi
done

printf 'Raspberry Pi 4B QEMU output guard tests passed.\n'
