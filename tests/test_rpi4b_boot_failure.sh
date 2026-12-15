#!/usr/bin/env bash
set -euo pipefail

unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

for tool in cmake ninja timeout sed awk aarch64-none-elf-nm "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

mkdir -p "${ROOT_DIR}/_build"
WORK_DIR="$(mktemp -d "${ROOT_DIR}/_build/boot-failure.XXXXXX")"
trap 'rm -rf -- "${WORK_DIR}"' EXIT

profile=(-DCMAKE_BUILD_TYPE= -DSINXOS_DEBUG_LIBS=ON)
if [[ "${1:-}" == --release ]]; then
  profile=(-DCMAKE_BUILD_TYPE=MinSizeRel -DSINXOS_DEBUG_LIBS=OFF)
  shift
fi

stages=("$@")
if [[ "${#stages[@]}" -eq 0 ]]; then
  stages=(healthy app-thread init-task faults)
fi

for stage in "${stages[@]}"; do
  case "${stage}" in
    healthy|app-thread|init-task|faults) ;;
    *) printf 'Unknown boot fixture: %s\n' "${stage}" >&2; exit 2 ;;
  esac
  build="${WORK_DIR}/${stage}"
  mkdir -p "${build}"
  cmake_options=()
  sed '/^CONFIG_DEBUG_ASSERTIONS=/d' \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" >"${build}/base.config"
  if [[ "${stage}" == app-thread ]]; then
    sed 's/^CONFIG_BOARD_INITTHREAD_PRIORITY=.*/CONFIG_BOARD_INITTHREAD_PRIORITY=0/' \
      "${build}/base.config" >"${build}/sinxos.config"
  elif [[ "${stage}" == init-task ]]; then
    cp "${build}/base.config" "${build}/sinxos.config"
    printf '\nCONFIG_INIT_PRIORITY=0\n' >>"${build}/sinxos.config"
  else
    cp "${build}/base.config" "${build}/sinxos.config"
  fi
  printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' >>"${build}/sinxos.config"

  if [[ "${stage}" == faults ]]; then
    cat >"${build}/boot-fault.c" <<'EOF'
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "sinxos/fs/fs.h"
#include "sinxos/sys/stat.h"
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_gic.h"

volatile uint32_t g_boot_fault_stage = UINT32_MAX;

int __real_irq_attach(int irq, xcpt_t handler, void *arg);
int __wrap_irq_attach(int irq, xcpt_t handler, void *arg)
{
  if (g_boot_fault_stage == 1 && irq == GIC_PPI_INT_BASE + 11)
    {
      up_puts("BOOTFAULT timer-irq injected\n");
      return -EIO;
    }

  return __real_irq_attach(irq, handler, arg);
}

int __real_nx_mount(const char *source, const char *target,
                    const char *type, unsigned long flags, const void *data);
int __wrap_nx_mount(const char *source, const char *target,
                    const char *type, unsigned long flags, const void *data)
{
  if (g_boot_fault_stage == 2 && strcmp(target, "/") == 0 &&
      strcmp(type, "tmpfs") == 0)
    {
      up_puts("BOOTFAULT root-mount injected\n");
      return -EIO;
    }

  return __real_nx_mount(source, target, type, flags, data);
}

int __real_mkdir(const char *path, mode_t mode);
int __wrap_mkdir(const char *path, mode_t mode)
{
  if (g_boot_fault_stage == 3 && strcmp(path, "/dev") == 0)
    {
      up_puts("BOOTFAULT dev-directory injected\n");
      set_errno(EIO);
      return -1;
    }

  return __real_mkdir(path, mode);
}

int __real_raspi4b_console_register(void);
int __wrap_raspi4b_console_register(void)
{
  if (g_boot_fault_stage == 4)
    {
      up_puts("BOOTFAULT console-register injected\n");
      return -EIO;
    }

  return __real_raspi4b_console_register();
}
EOF
    cat >"${build}/boot-fault.cmake" <<'EOF'
cmake_language(DEFER CALL target_sources sinxos-init PRIVATE
  "${CMAKE_BINARY_DIR}/boot-fault.c")
cmake_language(DEFER CALL target_link_options sinxos-init PRIVATE
  "-Wl,--wrap=irq_attach" "-Wl,--wrap=nx_mount" "-Wl,--wrap=mkdir"
  "-Wl,--wrap=raspi4b_console_register")
EOF
    cmake_options+=("-DCMAKE_PROJECT_INCLUDE=${build}/boot-fault.cmake")
  fi

  if ! cmake -S "${ROOT_DIR}" -B "${build}" -G Ninja \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${build}/sinxos.config" \
       "${profile[@]}" "${cmake_options[@]}" >"${build}/build.log" 2>&1 ||
     ! cmake --build "${build}" --target sinxos-init -j 2 >>"${build}/build.log" 2>&1; then
    tail -60 "${build}/build.log"
    printf 'Boot failure fixture build failed: %s\n' "${stage}" >&2
    exit 1
  fi

  scenarios=("${stage}")
  if [[ "${stage}" == faults ]]; then
    scenarios=(fault-healthy timer-irq root-mount dev-directory console-register)
  fi

  for scenario in "${scenarios[@]}"; do
    expected_state=07
    case "${scenario}" in
      healthy|fault-healthy) expected_state=06; fault=255 ;;
      timer-irq) fault=1; message='timer: tick IRQ attach failed' ;;
      root-mount) fault=2; message='console: mount / (-5)' ;;
      dev-directory) fault=3; message='console: create /dev (-5)' ;;
      console-register) fault=4; message='console: register /dev/console (-5)' ;;
      *) message="bringup: ${scenario} failed: -22" ;;
    esac

    if [[ "${stage}" == faults ]]; then
      sed -i "s/^volatile uint32_t g_boot_fault_stage = .*;/volatile uint32_t g_boot_fault_stage = ${fault};/" \
        "${build}/boot-fault.c"
      if ! cmake --build "${build}" --target sinxos-init -j 2 \
           >>"${build}/build.log" 2>&1; then
        tail -60 "${build}/build.log"
        printf 'Boot fault fixture rebuild failed: %s\n' "${scenario}" >&2
        exit 1
      fi
    fi

    state_address="$(aarch64-none-elf-nm --defined-only "${build}/sinxos-init" |
      awk '$3 == "g_nx_initstate" { print "0x" $1 }')"
    if [[ -z "${state_address}" ]]; then
      printf 'Boot state symbol was not found: %s\n' "${scenario}" >&2
      exit 1
    fi
    log="${build}/${scenario}.qemu.log"
    monitor="${build}/${scenario}.monitor.log"
    set +e
    {
      sleep 2
      printf 'xp /1bx %s\ninfo registers\nquit\n' "${state_address}"
    } | timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${build}/sinxos-init" \
      -smp 4 -display none -serial "file:${log}" \
      -monitor stdio -no-reboot >"${monitor}" 2>&1
    status=$?
    set -e

    if [[ "${status}" -ne 0 ]] ||
       ! grep -Eq ": 0x${expected_state}[[:space:]]*$" "${monitor}"; then
      cat "${log}" "${monitor}"
      printf 'Unexpected boot state: %s\n' "${scenario}" >&2
      exit 1
    fi

    if [[ "${expected_state}" == 06 ]]; then
      if ! grep -Fq 'SinxOS Raspberry Pi 4B shell ready' "${log}" ||
         grep -Eq 'bringup:|BOOTFAULT ' "${log}"; then
        cat "${log}"
        printf 'Healthy boot control failed: %s\n' "${scenario}" >&2
        exit 1
      fi
    elif ! grep -Fq "${message}" "${log}" ||
       grep -Fq 'SinxOS Raspberry Pi 4B shell ready' "${log}" ||
       { [[ "${stage}" == faults ]] &&
         ! grep -Fq "BOOTFAULT ${scenario} injected" "${log}"; }; then
      cat "${log}"
      printf 'Boot failure was not explicitly reported: %s\n' "${scenario}" >&2
      exit 1
    fi

    printf 'BOOTTEST PASS stage=%s state=0x%s\n' "${scenario}" "${expected_state}"
  done
done

printf 'Raspberry Pi 4B boot failure tests passed without debug assertions.\n'
