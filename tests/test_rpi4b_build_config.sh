#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
REAL_CMAKE="$(command -v cmake)"
export SINXOS_TEST_REAL_CP="$(command -v cp)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf -- "${TMP_DIR}"' EXIT
TEST_ROOT="${TMP_DIR}/repo"
BIN="${TMP_DIR}/bin"
mkdir -p "${TEST_ROOT}/scripts" "${TEST_ROOT}/bsp/arm64/raspi4b/configs/cli" "${BIN}"
cp "${ROOT_DIR}/scripts/build_rpi4b_cli.sh" "${TEST_ROOT}/scripts/"
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TEST_ROOT}/bsp/arm64/raspi4b/configs/cli/defconfig"
printf 'original configuration\n' >"${TEST_ROOT}/.config"
cp "${TEST_ROOT}/.config" "${TMP_DIR}/original-config"

cat >"${BIN}/cmake" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
if [[ "$1" == -S ]]; then
  options=("$@")
  build=""
  config=""
  while [[ $# -gt 0 ]]; do
    case "$1" in
      -B) build="$2"; shift 2 ;;
      -DSINXOS_CONFIG_FILE=*) config="${1#*=}"; shift ;;
      *) shift ;;
    esac
  done
  [[ "${config}" == "${build}/sinxos.config" && -f "${config}" ]]
  barrier="$(dirname "${build}")/.test-barrier"
  mkdir -p "${barrier}"
  touch "${barrier}/$(basename "${build}")"
  for ((i = 0; i < 100; i++)); do
    if [[ -f "${barrier}/raspi4b-qemu-cli" &&
          -f "${barrier}/raspi4b-qemu-cli-timer-test" ]]; then
      break
    fi
    sleep 0.05
  done
  [[ -f "${barrier}/raspi4b-qemu-cli" &&
     -f "${barrier}/raspi4b-qemu-cli-timer-test" ]]
  cp "${config}" "${build}/seen.config"
  printf '%s\n' "${options[@]}" >"${build}/seen.cmake-options"
fi
EOF
cat >"${BIN}/tool" <<'EOF'
#!/usr/bin/env bash
exit 0
EOF
cat >"${BIN}/cp" <<'EOF'
#!/usr/bin/env bash
if [[ "${SINXOS_TEST_FAIL_COPY:-0}" == 1 && "$2" == */.sinxos.config.* ]]; then
  printf 'partial configuration\n' >"$2"
  exit 1
fi
exec "${SINXOS_TEST_REAL_CP}" "$@"
EOF
chmod +x "${BIN}/cmake" "${BIN}/tool" "${BIN}/cp"
for tool in ninja aarch64-none-elf-gcc aarch64-none-elf-g++ aarch64-none-elf-objcopy; do
  ln -s tool "${BIN}/${tool}"
done
export PATH="${BIN}:${PATH}"

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu >"${TMP_DIR}/qemu.log" 2>&1 &
qemu_pid=$!
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --timer-test >"${TMP_DIR}/timer.log" 2>&1 &
timer_pid=$!
status=0
wait "${qemu_pid}" || status=1
wait "${timer_pid}" || status=1
if [[ "${status}" -ne 0 ]]; then
  cat "${TMP_DIR}/qemu.log" "${TMP_DIR}/timer.log"
  printf 'Concurrent builds failed.\n' >&2
  exit 1
fi

qemu_config="${TEST_ROOT}/_build/raspi4b-qemu-cli/seen.config"
timer_config="${TEST_ROOT}/_build/raspi4b-qemu-cli-timer-test/seen.config"
if ! cmp -s "${TMP_DIR}/original-config" "${TEST_ROOT}/.config" ||
   ! grep -Fxq 'CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_TIMER_SELFTEST=y' "${qemu_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_TIMER_SELFTEST=y' "${timer_config}" ||
   ! grep -Fxq 'CONFIG_SCHED_CPULOAD_NONE=y' "${qemu_config}" ||
   ! grep -Fxq 'CONFIG_SCHED_CPULOAD_NONE=y' "${timer_config}"; then
  printf 'Build configurations were not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --release \
  >"${TMP_DIR}/release.log" 2>&1
release="${TEST_ROOT}/_build/raspi4b-qemu-cli-release"
if ! cmp -s "${qemu_config}" "${release}/seen.config" ||
   ! grep -Fxq -- '-DCMAKE_BUILD_TYPE=MinSizeRel' "${release}/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_DEBUG_LIBS=OFF' "${release}/seen.cmake-options" ||
   ! grep -Fxq -- '-DCMAKE_BUILD_TYPE=' \
     "${TEST_ROOT}/_build/raspi4b-qemu-cli/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_DEBUG_LIBS=ON' \
     "${TEST_ROOT}/_build/raspi4b-qemu-cli/seen.cmake-options"; then
  printf 'Release profile did not preserve isolated debug defaults.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --uart-test \
  >"${TMP_DIR}/uart.log" 2>&1
uart_config="${TEST_ROOT}/_build/raspi4b-qemu-cli-uart-test/seen.config"
if grep -Fxq 'CONFIG_SCHED_CPULOAD_NONE=y' "${uart_config}" ||
   ! grep -Fxq 'CONFIG_SCHED_CPULOAD_SYSCLK=y' "${uart_config}" ||
   ! grep -Fxq 'CONFIG_SCHED_CPULOAD_TICKSPERSEC=100' "${uart_config}"; then
  printf 'UART diagnostic did not select system-clock CPU load sampling.\n' >&2
  exit 1
fi

cp "${TEST_ROOT}/_build/raspi4b-qemu-cli/sinxos.config" "${TMP_DIR}/previous-config"
if SINXOS_TEST_FAIL_COPY=1 "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu \
     >"${TMP_DIR}/copy-failure.log" 2>&1 ||
   ! cmp -s "${TMP_DIR}/previous-config" \
     "${TEST_ROOT}/_build/raspi4b-qemu-cli/sinxos.config" ||
   [[ -n "$(find "${TEST_ROOT}/_build/raspi4b-qemu-cli" -maxdepth 1 \
               -name '.sinxos.config.*' -print -quit)" ]]; then
  printf 'Failed configuration creation changed the previous configuration.\n' >&2
  exit 1
fi

lock="${TEST_ROOT}/_build/.locks/raspi4b-qemu-cli.lock"
if flock -n "${lock}" "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu \
     >"${TMP_DIR}/locked.log" 2>&1 ||
   ! grep -Fq 'Another build is using ' "${TMP_DIR}/locked.log"; then
  cat "${TMP_DIR}/locked.log"
  printf 'A simultaneous build of the same target was not rejected.\n' >&2
  exit 1
fi

fixture="${TMP_DIR}/fdt-fixture"
external="${TMP_DIR}/fdt-source"
mkdir -p "${fixture}/fdt" "${external}/libfdt"
cp "${ROOT_DIR}/libs/libc/fdt/CMakeLists.txt" "${fixture}/fdt/"
: >"${fixture}/placeholder.c"
: >"${fixture}/fdt/dt_access.c"
for source in fdt fdt_ro fdt_wip fdt_sw fdt_rw fdt_strerror \
  fdt_empty_tree fdt_addresses fdt_overlay fdt_check; do
  : >"${external}/libfdt/${source}.c"
done
cat >"${fixture}/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.22)
project(fdt_source_test C)
include(FetchContent)
set(CONFIG_LIBC_FDT 1)
set(CONFIG_LIBC_FDT_DTC_VERSION "1.7.0")
add_library(c STATIC placeholder.c)
add_subdirectory(fdt)
get_target_property(sources c SOURCES)
file(WRITE "${CMAKE_BINARY_DIR}/sources.txt" "${sources}")
EOF
for name in first second; do
  build="${TMP_DIR}/fdt-${name}"
  mkdir -p "${build}/_deps"
  ln -s "${external}" "${build}/_deps/dtc-src"
  if ! "${REAL_CMAKE}" -S "${fixture}" -B "${build}" \
       -DFETCHCONTENT_FULLY_DISCONNECTED=ON >"${TMP_DIR}/fdt.log" 2>&1 ||
     ! grep -Fq "${build}/_deps/dtc-src/libfdt/fdt.c" "${build}/sources.txt" ||
     [[ -e "${fixture}/fdt/dtc" ]] ||
     ! "${REAL_CMAKE}" --build "${build}" >>"${TMP_DIR}/fdt.log" 2>&1; then
    cat "${TMP_DIR}/fdt.log"
    printf 'Fetched FDT source was not isolated to the build directory.\n' >&2
    exit 1
  fi
done

printf 'Raspberry Pi 4B build configuration isolation tests passed.\n'
