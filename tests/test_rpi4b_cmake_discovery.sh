#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf -- "${TMP_DIR}"' EXIT
SOURCE="${TMP_DIR}/source"
BUILD="${TMP_DIR}/build"
mkdir -p "${SOURCE}"

for path in "${ROOT_DIR}"/*; do
  name="$(basename "${path}")"
  case "${name}" in
    _build|cmake-env|CMakeLists.txt) continue ;;
  esac
  ln -s "${path}" "${SOURCE}/${name}"
done
cp "${ROOT_DIR}/CMakeLists.txt" "${SOURCE}/CMakeLists.txt"
cp -R "${ROOT_DIR}/cmake-env" "${SOURCE}/cmake-env"
sed '/^CONFIG_LIBC_FDT=/d' \
  "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" >"${TMP_DIR}/config"

if ! cmake -S "${SOURCE}" -B "${BUILD}" -G Ninja \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/config" \
     >"${TMP_DIR}/configure.log" 2>&1; then
  tail -40 "${TMP_DIR}/configure.log"
  printf 'Discovery test configuration failed.\n' >&2
  exit 1
fi

module="${SOURCE}/cmake-env/zz_sinxos_discovery_test.cmake"
printf 'file(WRITE "${CMAKE_BINARY_DIR}/discovery-marker" "included")\n' >"${module}"
if ! cmake --build "${BUILD}" --target help >"${TMP_DIR}/add.log" 2>&1 ||
   [[ ! -f "${BUILD}/discovery-marker" ]]; then
  tail -40 "${TMP_DIR}/add.log"
  printf 'New CMake module was not discovered incrementally.\n' >&2
  exit 1
fi

rm -f -- "${module}" "${BUILD}/discovery-marker"
if ! cmake --build "${BUILD}" --target help >"${TMP_DIR}/remove.log" 2>&1 ||
   ! grep -Fq 'Re-running CMake' "${TMP_DIR}/remove.log" ||
   [[ -e "${BUILD}/discovery-marker" ]]; then
  tail -40 "${TMP_DIR}/remove.log"
  printf 'Removed CMake module did not trigger reconfiguration.\n' >&2
  exit 1
fi

cp "${TMP_DIR}/config" "${SOURCE}/.config"
if ! cmake -S "${SOURCE}" -B "${TMP_DIR}/default-build" -G Ninja \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON >"${TMP_DIR}/default.log" 2>&1 ||
   ! grep -Fxq "SINXOS_CONFIG_FILE:FILEPATH=${SOURCE}/.config" \
     "${TMP_DIR}/default-build/CMakeCache.txt"; then
  tail -40 "${TMP_DIR}/default.log"
  printf 'Default source-tree configuration was not selected.\n' >&2
  exit 1
fi

if cmake -S "${SOURCE}" -B "${TMP_DIR}/missing-build" -G Ninja \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/missing-config" \
     >"${TMP_DIR}/missing.log" 2>&1 ||
   ! grep -Fq 'SinxOS configuration not found:' "${TMP_DIR}/missing.log"; then
  tail -40 "${TMP_DIR}/missing.log"
  printf 'Missing configuration was not reported.\n' >&2
  exit 1
fi

parser_fixture="${TMP_DIR}/parser"
mkdir -p "${parser_fixture}"
cat >"${parser_fixture}/config" <<'EOF'
CONFIG_PARSER_ENABLED=y
CONFIG_PARSER_DISABLED=n
# CONFIG_PARSER_COMMENTED=y
CONFIG_PARSER_ZERO=0
CONFIG_PARSER_NEGATIVE=-1
CONFIG_PARSER_STRING="hello"
EOF
cat >"${parser_fixture}/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.22)
project(config_parser_test C)
set(SINXOS_CONFIG_FILE "${CMAKE_SOURCE_DIR}/config")
include("${PARSER_FILE}")
sinxos_read_config()
if(NOT CONFIG_PARSER_ENABLED OR DEFINED CONFIG_PARSER_DISABLED OR
   DEFINED CONFIG_PARSER_COMMENTED OR NOT DEFINED CONFIG_PARSER_ZERO OR
   NOT CONFIG_PARSER_NEGATIVE STREQUAL "-1" OR
   NOT CONFIG_PARSER_STRING STREQUAL "hello")
  message(FATAL_ERROR "Incorrect parsed configuration values")
endif()
add_executable(config_parser_test main.c)
EOF
cat >"${parser_fixture}/main.c" <<'EOF'
#ifndef CONFIG_PARSER_ENABLED
#error "enabled option missing"
#endif
#ifdef CONFIG_PARSER_DISABLED
#error "disabled option defined"
#endif
#ifdef CONFIG_PARSER_COMMENTED
#error "commented option defined"
#endif
#if !defined(CONFIG_PARSER_ZERO) || CONFIG_PARSER_ZERO != 0
#error "numeric zero option missing or wrong"
#endif
#if !defined(CONFIG_PARSER_NEGATIVE) || CONFIG_PARSER_NEGATIVE != -1
#error "negative option missing or wrong"
#endif
static const char message[] = CONFIG_PARSER_STRING;
int main(void) { return message[0] != 'h'; }
EOF
if ! cmake -S "${parser_fixture}" -B "${parser_fixture}/build" -G Ninja \
     -DPARSER_FILE="${ROOT_DIR}/cmake-env/sinxos_read_config.cmake" \
     >"${TMP_DIR}/parser.log" 2>&1 ||
   ! cmake --build "${parser_fixture}/build" >>"${TMP_DIR}/parser.log" 2>&1; then
  tail -40 "${TMP_DIR}/parser.log"
  printf 'Configuration parser fixture failed.\n' >&2
  exit 1
fi

printf 'CONFIG_PARSER_ENABLED=n\n' >>"${parser_fixture}/config"
if cmake -S "${parser_fixture}" -B "${parser_fixture}/duplicate-build" -G Ninja \
     -DPARSER_FILE="${ROOT_DIR}/cmake-env/sinxos_read_config.cmake" \
     >"${TMP_DIR}/duplicate.log" 2>&1 ||
   ! grep -Fq 'Duplicate configuration entry: CONFIG_PARSER_ENABLED' \
     "${TMP_DIR}/duplicate.log"; then
  tail -40 "${TMP_DIR}/duplicate.log"
  printf 'Duplicate configuration entry was not rejected.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B CMake module discovery tests passed.\n'
