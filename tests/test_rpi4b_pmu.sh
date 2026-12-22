#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_PMU_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-smp-pmu-test/sinxos-init}"
DTB="${SINXOS_PMU_DTB-${ROOT_DIR}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"
PMU_CPUS="${SINXOS_PMU_CPUS:-4}"

case "${PMU_CPUS}" in
  1) expected_cpu_mask='0x00000001' ;;
  4) expected_cpu_mask='0x0000000f' ;;
  *) printf 'SINXOS_PMU_CPUS must be 1 or 4.\n' >&2; exit 2 ;;
esac
expected_dispatches=$((PMU_CPUS * 2))
expected_injections=$((PMU_CPUS * 2))

printf 'QEMU PMU kernel: %s\n' "${KERNEL}"
printf 'QEMU Pi 4B DTB: %s\n' "${DTB}"
for file in "${KERNEL}" "${DTB}"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Required PMU test input not found: %s\n' "${file}" >&2
    exit 2
  fi
done
for tool in fdtget timeout "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing PMU test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

if ! fdtget -t s "${DTB}" /arm-pmu compatible |
     grep -Eq 'arm,cortex-a72-pmu.*arm,armv8-pmuv3' ||
   [[ "$(fdtget -t x "${DTB}" /arm-pmu interrupts)" != '0 10 4 0 11 4 0 12 4 0 13 4' ]] ||
   [[ "$(fdtget -t x "${DTB}" /arm-pmu interrupt-affinity | wc -w)" -ne 4 ]]; then
  printf 'Unexpected arm-pmu resources in %s\n' "${DTB}" >&2
  exit 1
fi

LOG="$(mktemp)"
trap 'rm -f -- "${LOG}"' EXIT
set +e
{
  sleep 2
  printf 'uptime\r'
  sleep 0.5
  printf 'echo pmu-smoke-complete\r'
  sleep 1
} | timeout 20s "${QEMU_BIN}" \
  -machine "raspi4b,dtb=${DTB}" \
  -kernel "${KERNEL}" \
  -device "loader,file=${DTB},addr=0x3ff00000" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot >"${LOG}" 2>&1
STATUS=$?
set -e

pattern="PMUTEST PASS cpus=${expected_cpu_mask} started=${expected_cpu_mask} configured=${PMU_CPUS} version=[1-3] counters=[0-9]+ implementer=0x41 min_cycles=[1-9][0-9]* max_cycles=[1-9][0-9]* min_events=[1-9][0-9]* max_events=[1-9][0-9]* min_group_events=[1-9][0-9]* max_group_events=[1-9][0-9]* overflows=${PMU_CPUS} group_cpus=${PMU_CPUS} interrupt_overflows=${PMU_CPUS} interrupt_dispatches=${expected_dispatches} gic_injected=${expected_injections} error=0"
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -aEq "${pattern}" "${LOG}" ||
   ! grep -aFq 'SinxOS Raspberry Pi 4B shell ready' "${LOG}" ||
   ! grep -aFq 'pmu-smoke-complete' "${LOG}" ||
   grep -aEq 'PMUTEST FAIL|ASSERT|PANIC' "${LOG}"; then
  cat "${LOG}" >&2
  printf 'Raspberry Pi 4B PMU QEMU self-test failed.\n' >&2
  exit 1
fi

grep -aE "${pattern}" "${LOG}"
printf 'Raspberry Pi 4B PMU QEMU self-test passed.\n'
