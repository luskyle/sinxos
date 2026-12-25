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
cp "${ROOT_DIR}/scripts/prepare_bcm43455_resources.py" "${TEST_ROOT}/scripts/"
cp "${ROOT_DIR}/scripts/prepare_bcm_hcd_resources.py" "${TEST_ROOT}/scripts/"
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

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pl011-uart-dev-base.config"
printf '\nCONFIG_PL011_UART=y\nCONFIG_PL011_UART_DEV=y\n' \
  >>"${TMP_DIR}/pl011-uart-dev-base.config"
for missing in PL011_UART PSEUDO; do
  cp "${TMP_DIR}/pl011-uart-dev-base.config" \
    "${TMP_DIR}/pl011-uart-dev-invalid.config"
  if [[ "${missing}" == PSEUDO ]]; then
    printf '\nCONFIG_DISABLE_PSEUDOFS_OPERATIONS=y\n' \
      >>"${TMP_DIR}/pl011-uart-dev-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pl011-uart-dev-base.config" \
      >"${TMP_DIR}/pl011-uart-dev-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pl011-uart-dev-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pl011-uart-dev-invalid.config" \
       >"${TMP_DIR}/pl011-uart-dev-invalid.log" 2>&1 ||
     ! grep -Fq 'PL011_UART_DEV requires' \
       "${TMP_DIR}/pl011-uart-dev-invalid.log"; then
    printf 'PL011 UART device invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pl011-uart-dev-invalid.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/uart-rx-irq-base.config"
printf '\nCONFIG_RASPI4B_UART_RESOURCES=y\nCONFIG_PL011_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_UART_BUS=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_UART_CLOCK=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_RASPI4B_UART_BOARD=y\nCONFIG_RASPI4B_UART_IRQ=y\nCONFIG_PL011_RX=y\nCONFIG_RASPI4B_UART_RX_IRQ=y\n' \
  >>"${TMP_DIR}/uart-rx-irq-base.config"
for missing in RASPI4B_UART_BOARD RASPI4B_UART_IRQ PL011_RX ARCH_ARM64 \
  BUILD_FLAT RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/uart-rx-irq-base.config" \
      "${TMP_DIR}/uart-rx-irq-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/uart-rx-irq-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/uart-rx-irq-base.config" \
      >"${TMP_DIR}/uart-rx-irq-invalid.config"
  fi
  expected='UART RX IRQ requires|UART board provider requires|UART shared IRQ dispatcher requires|UART clock adapter requires|UART bus lifecycle requires|PL011_UART requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-rx-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-rx-irq-invalid.config" \
       >"${TMP_DIR}/uart-rx-irq-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" "${TMP_DIR}/uart-rx-irq-invalid.log"; then
    printf 'UART RX IRQ invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-rx-irq-invalid.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/uart-manager-base.config"
printf '\nCONFIG_RASPI4B_UART_RESOURCES=y\nCONFIG_PL011_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_UART_BUS=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_UART_CLOCK=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_RASPI4B_UART_BOARD=y\nCONFIG_RASPI4B_UART_IRQ=y\nCONFIG_PL011_RX=y\nCONFIG_RASPI4B_UART_RX_IRQ=y\nCONFIG_PL011_UART_DEV=y\nCONFIG_RASPI4B_UART_MANAGER=y\n' \
  >>"${TMP_DIR}/uart-manager-base.config"
for missing in RASPI4B_UART_BOARD RASPI4B_UART_RX_IRQ PL011_UART_DEV \
  RASPI4B_FIRMWARE RASPI4B_PINCTRL BCM2711_PINCTRL ARCH_ARM64 BUILD_FLAT \
  RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/uart-manager-base.config" \
      "${TMP_DIR}/uart-manager-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/uart-manager-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/uart-manager-base.config" \
      >"${TMP_DIR}/uart-manager-invalid.config"
  fi
  expected='UART manager requires|UART RX IRQ requires|UART board provider requires|UART shared IRQ dispatcher requires|UART clock adapter requires|UART bus lifecycle requires|PL011_UART requires|PL011_UART_DEV requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-manager-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-manager-invalid.config" \
       >"${TMP_DIR}/uart-manager-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" "${TMP_DIR}/uart-manager-invalid.log"; then
    printf 'UART manager invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-manager-invalid.log" >&2; exit 1
  fi
done

cp "${TMP_DIR}/uart-manager-base.config" \
  "${TMP_DIR}/uart-manager-boot-base.config"
printf '\nCONFIG_RASPI4B_UART_MANAGER_BOOT=y\n' \
  >>"${TMP_DIR}/uart-manager-boot-base.config"
for missing in RASPI4B_UART_MANAGER RASPI4B_FIRMWARE \
  RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/uart-manager-boot-base.config" \
      "${TMP_DIR}/uart-manager-boot-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/uart-manager-boot-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/uart-manager-boot-base.config" \
      >"${TMP_DIR}/uart-manager-boot-invalid.config"
  fi
  expected='UART manager boot requires|UART manager requires|UART clock adapter requires|UART board provider requires|UART bus lifecycle requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-manager-boot-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-manager-boot-invalid.config" \
       >"${TMP_DIR}/uart-manager-boot-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" "${TMP_DIR}/uart-manager-boot-invalid.log"; then
    printf 'UART manager boot invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-manager-boot-invalid.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/uart-board-base.config"
printf '\nCONFIG_RASPI4B_UART_RESOURCES=y\nCONFIG_PL011_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_UART_BUS=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_UART_CLOCK=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_RASPI4B_UART_BOARD=y\n' \
  >>"${TMP_DIR}/uart-board-base.config"
for missing in RASPI4B_UART_CLOCK RASPI4B_UART_BUS RASPI4B_PINCTRL \
  BCM2711_PINCTRL BCM2711_CPRMAN RASPI4B_FIRMWARE ARCH_ARM64 BUILD_FLAT \
  RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/uart-board-base.config" \
      "${TMP_DIR}/uart-board-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/uart-board-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/uart-board-base.config" \
      >"${TMP_DIR}/uart-board-invalid.config"
  fi
  expected='UART board provider requires|UART clock adapter requires|UART bus lifecycle requires|PL011_UART requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-board-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-board-invalid.config" \
       >"${TMP_DIR}/uart-board-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" "${TMP_DIR}/uart-board-invalid.log"; then
    printf 'UART board invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-board-invalid.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/uart-irq-base.config"
printf '\nCONFIG_RASPI4B_UART_RESOURCES=y\nCONFIG_RASPI4B_UART_IRQ=y\n' \
  >>"${TMP_DIR}/uart-irq-base.config"
for missing in RASPI4B_UART_RESOURCES ARCH_ARM64 BUILD_FLAT \
  RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/uart-irq-base.config" \
      "${TMP_DIR}/uart-irq-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/uart-irq-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/uart-irq-base.config" \
      >"${TMP_DIR}/uart-irq-invalid.config"
  fi
  expected='UART shared IRQ dispatcher requires|UART2\.\.5 resource validation requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-irq-invalid.config" \
       >"${TMP_DIR}/uart-irq-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" "${TMP_DIR}/uart-irq-invalid.log"; then
    printf 'UART shared IRQ invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-irq-invalid.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/uart-bus-base.config"
printf '\nCONFIG_RASPI4B_UART_RESOURCES=y\nCONFIG_PL011_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_UART_BUS=y\n' \
  >>"${TMP_DIR}/uart-bus-base.config"
for missing in RASPI4B_UART_RESOURCES PL011_UART RASPI4B_PINCTRL \
  BCM2711_PINCTRL ARCH_ARM64 BUILD_FLAT RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/uart-bus-base.config" \
      "${TMP_DIR}/uart-bus-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/uart-bus-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/uart-bus-base.config" \
      >"${TMP_DIR}/uart-bus-invalid.config"
  fi
  expected='UART bus lifecycle requires|PL011_UART requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-bus-invalid.config" \
       >"${TMP_DIR}/uart-bus-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" \
       "${TMP_DIR}/uart-bus-invalid.log"; then
    printf 'UART bus invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-bus-invalid.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/uart-clock-base.config"
printf '\nCONFIG_RASPI4B_UART_RESOURCES=y\nCONFIG_PL011_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_UART_BUS=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_UART_CLOCK=y\n' \
  >>"${TMP_DIR}/uart-clock-base.config"
for missing in RASPI4B_UART_BUS BCM2711_CPRMAN BUILD_FLAT \
  RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/uart-clock-base.config" \
      "${TMP_DIR}/uart-clock-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/uart-clock-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/uart-clock-base.config" \
      >"${TMP_DIR}/uart-clock-invalid.config"
  fi
  expected='UART clock adapter requires|UART bus lifecycle requires|PL011_UART requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-clock-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-clock-invalid.config" \
       >"${TMP_DIR}/uart-clock-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" \
       "${TMP_DIR}/uart-clock-invalid.log"; then
    printf 'UART clock invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-clock-invalid.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/rng200-session-base.config"
printf '\nCONFIG_RASPI4B_RNG200_SESSION=y\n' \
  >>"${TMP_DIR}/rng200-session-base.config"
printf '\nCONFIG_BCM_RNG200=y\n' \
  >>"${TMP_DIR}/rng200-session-base.config"
for missing in DEVICE_TREE LIBC_FDT BUILD_FLAT BCM_RNG200 ARCH_ARM64 SMP QEMU; do
  cp "${TMP_DIR}/rng200-session-base.config" \
    "${TMP_DIR}/rng200-session-invalid.config"
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/rng200-session-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/rng200-session-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/rng200-session-base.config" \
      >"${TMP_DIR}/rng200-session-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/rng200-session-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/rng200-session-invalid.config" \
       >"${TMP_DIR}/rng200-session-invalid.log" 2>&1 ||
     ! grep -Fq 'RNG200 session requires' \
       "${TMP_DIR}/rng200-session-invalid.log"; then
    printf 'RNG200 session invalid dependency/config %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/rng200-session-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/rng200-random-base.config"
printf '\nCONFIG_BCM_RNG200=y\nCONFIG_CHACHA20_RNG=y\nCONFIG_RASPI4B_RNG200_SESSION=y\nCONFIG_RASPI4B_RNG200_RANDOM=y\n' \
  >>"${TMP_DIR}/rng200-random-base.config"
for missing in RASPI4B_RNG200_SESSION CHACHA20_RNG PSEUDO; do
  cp "${TMP_DIR}/rng200-random-base.config" \
    "${TMP_DIR}/rng200-random-invalid.config"
  if [[ "${missing}" == PSEUDO ]]; then
    printf '\nCONFIG_DISABLE_PSEUDOFS_OPERATIONS=y\n' \
      >>"${TMP_DIR}/rng200-random-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/rng200-random-base.config" \
      >"${TMP_DIR}/rng200-random-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/rng200-random-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/rng200-random-invalid.config" \
       >"${TMP_DIR}/rng200-random-invalid.log" 2>&1 ||
     ! grep -Fq 'RNG200 random generator requires' \
       "${TMP_DIR}/rng200-random-invalid.log"; then
    printf 'RNG200 random invalid dependency/config %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/rng200-random-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/rng200-random-base.config" \
  "${TMP_DIR}/rng200-random-boot.config"
printf '\nCONFIG_RASPI4B_RNG200_RANDOM_BOOT=y\n' \
  >>"${TMP_DIR}/rng200-random-boot.config"
sed '/^CONFIG_RASPI4B_RNG200_RANDOM=y$/d' \
  "${TMP_DIR}/rng200-random-boot.config" \
  >"${TMP_DIR}/rng200-random-boot-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/rng200-random-boot-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/rng200-random-boot-invalid.config" \
     >"${TMP_DIR}/rng200-random-boot-invalid.log" 2>&1 ||
   ! grep -Fq 'RNG200 random boot requires' \
     "${TMP_DIR}/rng200-random-boot-invalid.log"; then
  printf 'RNG200 random boot without generator was not rejected.\n' >&2
  cat "${TMP_DIR}/rng200-random-boot-invalid.log" >&2
  exit 1
fi
export PATH="${BIN}:${PATH}"

if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/invalid-ticks" \
     -DSINXOS_PERIODIC_TICKS=invalid >"${TMP_DIR}/invalid-ticks.log" 2>&1 ||
   ! grep -Fq 'SINXOS_PERIODIC_TICKS must be batched or legacy' \
     "${TMP_DIR}/invalid-ticks.log"; then
  printf 'Invalid periodic tick selection was not rejected.\n' >&2
  cat "${TMP_DIR}/invalid-ticks.log" >&2
  exit 1
fi

if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/invalid-irq" \
     -DSINXOS_IRQ_STATE=invalid >"${TMP_DIR}/invalid-irq.log" 2>&1 ||
   ! grep -Fq 'SINXOS_IRQ_STATE must be legacy or sinxos' \
     "${TMP_DIR}/invalid-irq.log"; then
  printf 'Invalid IRQ state selection was not rejected.\n' >&2
  cat "${TMP_DIR}/invalid-irq.log" >&2
  exit 1
fi

if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/invalid-dispatch" \
     -DSINXOS_IRQ_DISPATCH=invalid >"${TMP_DIR}/invalid-dispatch.log" 2>&1 ||
   ! grep -Fq 'SINXOS_IRQ_DISPATCH must be legacy or sinxos' \
     "${TMP_DIR}/invalid-dispatch.log"; then
  printf 'Invalid IRQ dispatch selection was not rejected.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/smp.config"
printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/smp.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/smp-irq" \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/smp.config" -DSINXOS_IRQ_STATE=sinxos \
     >"${TMP_DIR}/smp-irq.log" 2>&1 ||
   ! grep -Fq 'SinxOS local IRQ state requires single-core Raspberry Pi 4B' \
     "${TMP_DIR}/smp-irq.log"; then
  printf 'SMP local IRQ selection was not rejected.\n' >&2
  cat "${TMP_DIR}/smp-irq.log" >&2
  exit 1
fi

for feature in SMP ARCH_MINIMAL_VECTORTABLE ARCH_MINIMAL_VECTORTABLE_DYNAMIC \
  IRQCHAIN SCHED_IRQMONITOR SCHED_INSTRUMENTATION_IRQHANDLER \
  CRYPTO_RANDOM_POOL_COLLECT_IRQ_RANDOMNESS DEBUG_MM; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/dispatch.config"
  printf '\nCONFIG_%s=y\n' "${feature}" >>"${TMP_DIR}/dispatch.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/dispatch-${feature}" \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/dispatch.config" \
       -DSINXOS_IRQ_DISPATCH=sinxos >"${TMP_DIR}/dispatch.log" 2>&1 ||
     ! grep -Fq 'SinxOS IRQ dispatch requires the supported single-core' \
       "${TMP_DIR}/dispatch.log"; then
    printf 'Unsupported IRQ dispatch configuration was not rejected: %s\n' "${feature}" >&2
    cat "${TMP_DIR}/dispatch.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pi4b-smp-valid.config"
printf '\nCONFIG_SMP=y\nCONFIG_SMP_NCPUS=4\nCONFIG_SMP_DEFAULT_CPUSET=0xf\nCONFIG_SPINLOCK=y\nCONFIG_IRQCOUNT=y\nCONFIG_ASSERT_PAUSE_CPU_TIMEOUT=2000\n' \
  >>"${TMP_DIR}/pi4b-smp-valid.config"
for missing in ARCH_HAVE_MULTICPU ARCH_HAVE_TESTSET SPINLOCK IRQCOUNT \
  SMP_DEFAULT_CPUSET ASSERT_PAUSE_CPU_TIMEOUT; do
  cp "${TMP_DIR}/pi4b-smp-valid.config" \
    "${TMP_DIR}/pi4b-smp-invalid.config"
  sed -i "/^CONFIG_${missing}=/d" \
    "${TMP_DIR}/pi4b-smp-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-smp-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-smp-invalid.config" \
       >"${TMP_DIR}/pi4b-smp-invalid.log" 2>&1 ||
     ! grep -Fq 'Pi 4B SMP requires spin-table' \
       "${TMP_DIR}/pi4b-smp-invalid.log"; then
    printf 'Pi 4B SMP invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-smp-invalid.log" >&2
    exit 1
  fi
done

for variant in NCPUS_LOW NCPUS_HIGH PSCI; do
  cp "${TMP_DIR}/pi4b-smp-valid.config" \
    "${TMP_DIR}/pi4b-smp-variant.config"
  case "${variant}" in
    NCPUS_LOW)
      sed -i 's/^CONFIG_SMP_NCPUS=4$/CONFIG_SMP_NCPUS=1/' \
        "${TMP_DIR}/pi4b-smp-variant.config" ;;
    NCPUS_HIGH)
      sed -i 's/^CONFIG_SMP_NCPUS=4$/CONFIG_SMP_NCPUS=5/' \
        "${TMP_DIR}/pi4b-smp-variant.config" ;;
    PSCI)
      printf '\nCONFIG_ARM64_PSCI=y\n' \
        >>"${TMP_DIR}/pi4b-smp-variant.config" ;;
  esac
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-smp-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-smp-variant.config" \
       >"${TMP_DIR}/pi4b-smp-variant.log" 2>&1 ||
     ! grep -Fq 'Pi 4B SMP requires spin-table' \
       "${TMP_DIR}/pi4b-smp-variant.log"; then
    printf 'Pi 4B SMP invalid variant %s was not rejected.\n' "${variant}" >&2
    cat "${TMP_DIR}/pi4b-smp-variant.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pi4b-pmu-base.config"
printf '\nCONFIG_ARM64_PMU=y\nCONFIG_RASPI4B_PMU=y\n' \
  >>"${TMP_DIR}/pi4b-pmu-base.config"
for missing in ARM64_PMU DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pi4b-pmu-base.config" \
    >"${TMP_DIR}/pi4b-pmu-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-pmu-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-pmu-invalid.config" \
       >"${TMP_DIR}/pi4b-pmu-invalid.log" 2>&1 ||
     ! grep -Fq 'Pi 4B PMU support requires' \
       "${TMP_DIR}/pi4b-pmu-invalid.log"; then
    printf 'Pi 4B PMU invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-pmu-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/pi4b-pmu-base.config" \
  "${TMP_DIR}/pi4b-pmu-irq-base.config"
printf '\nCONFIG_RASPI4B_PMU_IRQ=y\n' \
  >>"${TMP_DIR}/pi4b-pmu-irq-base.config"
for missing in RASPI4B_PMU ARM64_PMU ARCH_ARM64; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pi4b-pmu-irq-base.config" \
    >"${TMP_DIR}/pi4b-pmu-irq-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-pmu-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-pmu-irq-invalid.config" \
       >"${TMP_DIR}/pi4b-pmu-irq-invalid.log" 2>&1 ||
     ! grep -Eq 'Pi 4B PMU (IRQ )?support requires' \
       "${TMP_DIR}/pi4b-pmu-irq-invalid.log"; then
    printf 'Pi 4B PMU IRQ invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-pmu-irq-invalid.log" >&2
    exit 1
  fi
done

sed '/^CONFIG_RASPI4B_PMU=y$/d' "${TMP_DIR}/pi4b-pmu-base.config" \
  >"${TMP_DIR}/pi4b-pmu-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_PMU_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-pmu-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-pmu-selftest" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-pmu-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-pmu-selftest.log" 2>&1 ||
   ! grep -Fq 'Pi 4B PMU self-test requires the PMU driver' \
     "${TMP_DIR}/pi4b-pmu-selftest.log"; then
  printf 'Pi 4B PMU self-test without PMU was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-pmu-selftest.log" >&2
  exit 1
fi

sed '/^CONFIG_RASPI4B_PMU_IRQ=y$/d' "${TMP_DIR}/pi4b-pmu-irq-base.config" \
  >"${TMP_DIR}/pi4b-pmu-selftest-no-irq.config"
printf '\nCONFIG_RASPI4B_PMU_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-pmu-selftest-no-irq.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-pmu-selftest-no-irq" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-pmu-selftest-no-irq.config" \
     >"${TMP_DIR}/pi4b-pmu-selftest-no-irq.log" 2>&1 ||
   ! grep -Fq 'Pi 4B PMU self-test requires the PMU driver, PMU IRQ' \
     "${TMP_DIR}/pi4b-pmu-selftest-no-irq.log"; then
  printf 'Pi 4B PMU self-test without PMU IRQ was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-pmu-selftest-no-irq.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-pmu-irq-base.config" \
  "${TMP_DIR}/pi4b-pmu-selftest-suppressed.config"
printf '\nCONFIG_RASPI4B_PMU_SELFTEST=y\nCONFIG_SUPPRESS_INTERRUPTS=y\n' \
  >>"${TMP_DIR}/pi4b-pmu-selftest-suppressed.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-pmu-selftest-suppressed" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-pmu-selftest-suppressed.config" \
     >"${TMP_DIR}/pi4b-pmu-selftest-suppressed.log" 2>&1 ||
   ! grep -Fq 'Pi 4B PMU self-test requires the PMU driver, PMU IRQ' \
     "${TMP_DIR}/pi4b-pmu-selftest-suppressed.log"; then
  printf 'Pi 4B PMU self-test with suppressed interrupts was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-pmu-selftest-suppressed.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pi4b-v3d-resources-base.config"
printf '\nCONFIG_RASPI4B_V3D_RESOURCES=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-resources-base.config"
for missing in DEVICE_TREE LIBC_FDT ARCH_ARM64; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${TMP_DIR}/pi4b-v3d-resources-base.config" \
    >"${TMP_DIR}/pi4b-v3d-resources-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-resources-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-resources-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-resources-invalid.log" 2>&1 ||
     ! grep -Fq 'Pi 4B V3D resources require' \
       "${TMP_DIR}/pi4b-v3d-resources-invalid.log"; then
    printf 'Pi 4B V3D resources invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-resources-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pi4b-v3d-base.config"
printf '\nCONFIG_BCM2711_V3D=y\nCONFIG_RASPI4B_V3D_RESOURCES=y\nCONFIG_RASPI4B_V3D=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_GPIO_LED=y\nCONFIG_REGULATOR_GPIO=y\nCONFIG_FIRMWARE_CLOCK=y\nCONFIG_FIRMWARE_RESET=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_PM=y\nCONFIG_BCM2835_PM_WDT=y\nCONFIG_BCM2835_PM_WDT_DEV=y\nCONFIG_BCM2835_PM_WDT_GUARD=y\nCONFIG_RASPI_FIRMWARE_POWER=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pi4b-v3d-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-base.config" \
     >"${TMP_DIR}/pi4b-v3d-valid.log" 2>&1; then
  printf 'Valid Pi 4B V3D hardware configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_V3D_RESOURCES BCM2711_V3D RASPI4B_PM \
  RASPI4B_FIRMWARE FIRMWARE_CLOCK BCM2711_CPRMAN BUILD_FLAT SMP QEMU; do
  cp "${TMP_DIR}/pi4b-v3d-base.config" \
    "${TMP_DIR}/pi4b-v3d-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-v3d-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pi4b-v3d-base.config" \
      >"${TMP_DIR}/pi4b-v3d-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-invalid.log" 2>&1 ||
     ! grep -Fq 'Pi 4B V3D probe requires' \
       "${TMP_DIR}/pi4b-v3d-invalid.log"; then
    printf 'Pi 4B V3D probe invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-invalid.log" >&2
    exit 1
  fi
done

sed '/^CONFIG_RASPI4B_V3D=y$/d' "${TMP_DIR}/pi4b-v3d-base.config" \
  >"${TMP_DIR}/pi4b-v3d-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_V3D_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-v3d-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B V3D self-test requires the V3D probe' \
     "${TMP_DIR}/pi4b-v3d-selftest-invalid.log"; then
  printf 'Pi 4B V3D self-test without V3D probe was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-selftest-invalid.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-v3d-base.config" \
  "${TMP_DIR}/pi4b-v3d-reset-base.config"
printf '\nCONFIG_BCM2711_V3D_RESET=y\nCONFIG_RASPI4B_V3D_RESET=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-reset-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-reset-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-reset-base.config" \
     >"${TMP_DIR}/pi4b-v3d-reset-valid.log" 2>&1; then
  printf 'Valid Pi 4B V3D reset configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-reset-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_V3D BCM2711_V3D_RESET RASPI4B_PM FIRMWARE_CLOCK \
  BUILD_FLAT SMP QEMU; do
  cp "${TMP_DIR}/pi4b-v3d-reset-base.config" \
    "${TMP_DIR}/pi4b-v3d-reset-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-v3d-reset-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-reset-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pi4b-v3d-reset-base.config" \
      >"${TMP_DIR}/pi4b-v3d-reset-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-reset-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-reset-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-reset-invalid.log" 2>&1 ||
     ! grep -Eq 'Pi 4B V3D (probe|reset) requires' \
       "${TMP_DIR}/pi4b-v3d-reset-invalid.log"; then
    printf 'Pi 4B V3D reset invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-reset-invalid.log" >&2
    exit 1
  fi
done

sed '/^CONFIG_RASPI4B_V3D_RESET=y$/d' \
  "${TMP_DIR}/pi4b-v3d-reset-base.config" \
  >"${TMP_DIR}/pi4b-v3d-reset-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_V3D_RESET_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-reset-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-reset-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-reset-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-v3d-reset-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B V3D reset self-test requires' \
     "${TMP_DIR}/pi4b-v3d-reset-selftest-invalid.log"; then
  printf 'Pi 4B V3D reset self-test without controller was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-reset-selftest-invalid.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-v3d-reset-base.config" \
  "${TMP_DIR}/pi4b-v3d-device-base.config"
printf '\nCONFIG_BCM2711_V3D_DEVICE=y\nCONFIG_RASPI4B_V3D_DEVICE=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-device-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-device-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-device-base.config" \
     >"${TMP_DIR}/pi4b-v3d-device-valid.log" 2>&1; then
  printf 'Valid Pi 4B V3D device session configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-device-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_V3D RASPI4B_V3D_RESET BCM2711_V3D_DEVICE \
  RASPI4B_PM FIRMWARE_CLOCK BUILD_FLAT SMP QEMU; do
  cp "${TMP_DIR}/pi4b-v3d-device-base.config" \
    "${TMP_DIR}/pi4b-v3d-device-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-v3d-device-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-device-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pi4b-v3d-device-base.config" \
      >"${TMP_DIR}/pi4b-v3d-device-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-device-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-device-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-device-invalid.log" 2>&1 ||
     ! grep -Eq 'Pi 4B V3D (probe|reset|device) (requires|session requires)' \
       "${TMP_DIR}/pi4b-v3d-device-invalid.log"; then
    printf 'Pi 4B V3D device invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-device-invalid.log" >&2
    exit 1
  fi
done

sed '/^CONFIG_RASPI4B_V3D_DEVICE=y$/d' \
  "${TMP_DIR}/pi4b-v3d-device-base.config" \
  >"${TMP_DIR}/pi4b-v3d-device-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_V3D_DEVICE_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-device-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-device-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-device-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-v3d-device-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B V3D device self-test requires' \
     "${TMP_DIR}/pi4b-v3d-device-selftest-invalid.log"; then
  printf 'Pi 4B V3D device self-test without session was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-device-selftest-invalid.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-v3d-device-base.config" \
  "${TMP_DIR}/pi4b-v3d-irq-base.config"
printf '\nCONFIG_BCM2711_V3D_IRQ=y\nCONFIG_RASPI4B_V3D_IRQ=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-irq-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-irq-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-irq-base.config" \
     >"${TMP_DIR}/pi4b-v3d-irq-valid.log" 2>&1; then
  printf 'Valid Pi 4B V3D IRQ configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-irq-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_V3D_DEVICE RASPI4B_V3D_RESET BCM2711_V3D_IRQ \
  BUILD_FLAT SMP QEMU; do
  cp "${TMP_DIR}/pi4b-v3d-irq-base.config" \
    "${TMP_DIR}/pi4b-v3d-irq-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-v3d-irq-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-irq-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pi4b-v3d-irq-base.config" \
      >"${TMP_DIR}/pi4b-v3d-irq-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-irq-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-irq-invalid.log" 2>&1 ||
     ! grep -Eq 'Pi 4B V3D (probe|reset|device|IRQ).*requires' \
       "${TMP_DIR}/pi4b-v3d-irq-invalid.log"; then
    printf 'Pi 4B V3D IRQ invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-irq-invalid.log" >&2
    exit 1
  fi
done

sed '/^CONFIG_RASPI4B_V3D_IRQ=y$/d' "${TMP_DIR}/pi4b-v3d-irq-base.config" \
  >"${TMP_DIR}/pi4b-v3d-irq-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_V3D_IRQ_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-irq-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-irq-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-irq-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-v3d-irq-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B V3D IRQ self-test requires' \
     "${TMP_DIR}/pi4b-v3d-irq-selftest-invalid.log"; then
  printf 'Pi 4B V3D IRQ self-test without controller was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-irq-selftest-invalid.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-v3d-irq-base.config" \
  "${TMP_DIR}/pi4b-v3d-mmu-base.config"
printf '\nCONFIG_BCM2711_V3D_MMU=y\nCONFIG_RASPI4B_V3D_MMU=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-mmu-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-mmu-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-mmu-base.config" \
     >"${TMP_DIR}/pi4b-v3d-mmu-valid.log" 2>&1; then
  printf 'Valid Pi 4B V3D MMU configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-mmu-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_V3D_DEVICE BCM2711_V3D_MMU BUILD_FLAT SMP QEMU; do
  cp "${TMP_DIR}/pi4b-v3d-mmu-base.config" \
    "${TMP_DIR}/pi4b-v3d-mmu-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-v3d-mmu-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-mmu-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pi4b-v3d-mmu-base.config" \
      >"${TMP_DIR}/pi4b-v3d-mmu-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-mmu-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-mmu-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-mmu-invalid.log" 2>&1 ||
     ! grep -Eq 'Pi 4B V3D (probe|reset|device|IRQ|MMU).*requires' \
       "${TMP_DIR}/pi4b-v3d-mmu-invalid.log"; then
    printf 'Pi 4B V3D MMU invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-mmu-invalid.log" >&2
    exit 1
  fi
done
for missing in RASPI4B_V3D_MMU RASPI4B_V3D_IRQ; do
  cp "${TMP_DIR}/pi4b-v3d-mmu-base.config" \
    "${TMP_DIR}/pi4b-v3d-mmu-selftest-invalid.config"
  sed -i "/^CONFIG_${missing}=y$/d" \
    "${TMP_DIR}/pi4b-v3d-mmu-selftest-invalid.config"
  printf '\nCONFIG_RASPI4B_V3D_MMU_SELFTEST=y\n' \
    >>"${TMP_DIR}/pi4b-v3d-mmu-selftest-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-mmu-selftest-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-mmu-selftest-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-mmu-selftest-invalid.log" 2>&1 ||
     ! grep -Fq 'Pi 4B V3D MMU self-test requires MMU and IRQ controllers' \
       "${TMP_DIR}/pi4b-v3d-mmu-selftest-invalid.log"; then
    printf 'Pi 4B V3D MMU self-test without %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-mmu-selftest-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/pi4b-v3d-mmu-base.config" \
  "${TMP_DIR}/pi4b-v3d-queue-base.config"
printf '\nCONFIG_BCM2711_V3D_QUEUE=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-queue-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-queue-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-queue-base.config" \
     >"${TMP_DIR}/pi4b-v3d-queue-valid.log" 2>&1; then
  printf 'Valid BCM2711 V3D queue configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-queue-valid.log" >&2
  exit 1
fi
for missing in BCM2711_V3D_IRQ BCM2711_V3D_MMU; do
  if [[ "${missing}" == BCM2711_V3D_IRQ ]]; then
    sed -e '/^CONFIG_BCM2711_V3D_IRQ=y$/d' \
      -e '/^CONFIG_RASPI4B_V3D_IRQ=y$/d' \
      "${TMP_DIR}/pi4b-v3d-queue-base.config" \
      >"${TMP_DIR}/pi4b-v3d-queue-invalid.config"
  else
    sed -e '/^CONFIG_BCM2711_V3D_MMU=y$/d' \
      -e '/^CONFIG_RASPI4B_V3D_MMU=y$/d' \
      "${TMP_DIR}/pi4b-v3d-queue-base.config" \
      >"${TMP_DIR}/pi4b-v3d-queue-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-queue-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-queue-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-queue-invalid.log" 2>&1 ||
     ! grep -Fq 'BCM2711_V3D_QUEUE requires' \
       "${TMP_DIR}/pi4b-v3d-queue-invalid.log"; then
    printf 'V3D queue without %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-queue-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/pi4b-v3d-mmu-base.config" \
  "${TMP_DIR}/pi4b-v3d-cache-base.config"
printf '\nCONFIG_BCM2711_V3D_CACHE=y\nCONFIG_RASPI4B_V3D_CACHE=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-cache-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-cache-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-cache-base.config" \
     >"${TMP_DIR}/pi4b-v3d-cache-valid.log" 2>&1; then
  printf 'Valid Pi 4B V3D cache configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-cache-valid.log" >&2
  exit 1
fi
for missing in BCM2711_V3D_CACHE RASPI4B_V3D_DEVICE SMP QEMU; do
  cp "${TMP_DIR}/pi4b-v3d-cache-base.config" \
    "${TMP_DIR}/pi4b-v3d-cache-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-cache-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-cache-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pi4b-v3d-cache-base.config" \
      >"${TMP_DIR}/pi4b-v3d-cache-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-cache-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-cache-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-cache-invalid.log" 2>&1 ||
     ! grep -Eq 'Pi 4B V3D (probe|reset|device|IRQ|MMU|cache|queue).*requires' \
       "${TMP_DIR}/pi4b-v3d-cache-invalid.log"; then
    printf 'Pi 4B V3D cache invalid platform/dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-cache-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/pi4b-v3d-mmu-base.config" \
  "${TMP_DIR}/pi4b-v3d-queue-board-base.config"
printf '\nCONFIG_BCM2711_V3D_CACHE=y\nCONFIG_RASPI4B_V3D_CACHE=y\nCONFIG_BCM2711_V3D_QUEUE=y\nCONFIG_RASPI4B_V3D_QUEUE=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-queue-board-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-queue-board-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-queue-board-base.config" \
     >"${TMP_DIR}/pi4b-v3d-queue-board-valid.log" 2>&1; then
  printf 'Valid Pi 4B V3D queue provider configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-queue-board-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_V3D_IRQ RASPI4B_V3D_MMU RASPI4B_V3D_CACHE \
  BCM2711_V3D_CACHE BCM2711_V3D_QUEUE SMP QEMU; do
  cp "${TMP_DIR}/pi4b-v3d-queue-board-base.config" \
    "${TMP_DIR}/pi4b-v3d-queue-board-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-queue-board-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-v3d-queue-board-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pi4b-v3d-queue-board-base.config" \
      >"${TMP_DIR}/pi4b-v3d-queue-board-invalid.config"
  fi
  expected='Pi 4B V3D (probe|reset|device|IRQ|MMU|cache|queue).*requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-v3d-queue-board-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-queue-board-invalid.config" \
       >"${TMP_DIR}/pi4b-v3d-queue-board-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" \
       "${TMP_DIR}/pi4b-v3d-queue-board-invalid.log"; then
    printf 'Pi 4B V3D queue invalid platform/dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-v3d-queue-board-invalid.log" >&2
    exit 1
  fi
done
sed '/^CONFIG_RASPI4B_V3D_QUEUE=y$/d' \
  "${TMP_DIR}/pi4b-v3d-queue-board-base.config" \
  >"${TMP_DIR}/pi4b-v3d-queue-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_V3D_QUEUE_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-queue-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-queue-selftest-no-provider" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-queue-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-v3d-queue-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B V3D queue self-test requires the V3D queue provider' \
     "${TMP_DIR}/pi4b-v3d-queue-selftest-invalid.log"; then
  printf 'Pi 4B V3D queue self-test without provider was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-queue-selftest-invalid.log" >&2
  exit 1
fi
cp "${TMP_DIR}/pi4b-v3d-queue-board-base.config" \
  "${TMP_DIR}/pi4b-v3d-queue-mutual.config"
printf '\nCONFIG_RASPI4B_V3D_MMU_SELFTEST=y\nCONFIG_RASPI4B_V3D_QUEUE_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-v3d-queue-mutual.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-v3d-queue-mutual-test" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-v3d-queue-mutual.config" \
     >"${TMP_DIR}/pi4b-v3d-queue-mutual.log" 2>&1 ||
   ! grep -Fq 'Pi 4B V3D queue self-test requires exclusive V3D hardware ownership' \
     "${TMP_DIR}/pi4b-v3d-queue-mutual.log"; then
  printf 'Pi 4B V3D queue self-test ownership conflict was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-v3d-queue-mutual.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-v3d-base.config" \
  "${TMP_DIR}/pi4b-rpivid-base.config"
sed -i -e '/^CONFIG_BCM2711_V3D=y$/d' \
  -e '/^CONFIG_RASPI4B_V3D_RESOURCES=y$/d' \
  -e '/^CONFIG_RASPI4B_V3D=y$/d' \
  "${TMP_DIR}/pi4b-rpivid-base.config"
printf '\nCONFIG_BCM2711_RPIVID=y\nCONFIG_RASPI4B_RPIVID_RESOURCES=y\nCONFIG_RASPI4B_RPIVID=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-base.config" \
     >"${TMP_DIR}/pi4b-rpivid-valid.log" 2>&1; then
  printf 'Valid Pi 4B RPiVid configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_RPIVID_RESOURCES BCM2711_RPIVID RASPI4B_FIRMWARE \
  FIRMWARE_CLOCK RASPI4B_PM BCM2711_CPRMAN BCM2835_MAILBOX SMP QEMU; do
  cp "${TMP_DIR}/pi4b-rpivid-base.config" \
    "${TMP_DIR}/pi4b-rpivid-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-rpivid-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-rpivid-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pi4b-rpivid-base.config" \
      >"${TMP_DIR}/pi4b-rpivid-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-rpivid-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-invalid.config" \
       >"${TMP_DIR}/pi4b-rpivid-invalid.log" 2>&1 ||
     ! grep -Fq 'requires' "${TMP_DIR}/pi4b-rpivid-invalid.log"; then
    printf 'Pi 4B RPiVid invalid platform/dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-rpivid-invalid.log" >&2
    exit 1
  fi
done
sed '/^CONFIG_RASPI4B_RPIVID=y$/d' "${TMP_DIR}/pi4b-rpivid-base.config" \
  >"${TMP_DIR}/pi4b-rpivid-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_RPIVID_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-rpivid-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B RPiVid self-test requires the RPiVid probe' \
     "${TMP_DIR}/pi4b-rpivid-selftest-invalid.log"; then
  printf 'Pi 4B RPiVid self-test without probe was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-selftest-invalid.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-rpivid-base.config" \
  "${TMP_DIR}/pi4b-rpivid-device-base.config"
printf '\nCONFIG_BCM2711_RPIVID_DEVICE=y\nCONFIG_RASPI4B_RPIVID_DEVICE=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-device-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-device-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-device-base.config" \
     >"${TMP_DIR}/pi4b-rpivid-device-valid.log" 2>&1; then
  printf 'Valid Pi 4B RPiVid device configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-device-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_RPIVID BCM2711_RPIVID_DEVICE RASPI4B_FIRMWARE \
  FIRMWARE_CLOCK RASPI4B_PM BCM2711_CPRMAN BCM2835_MAILBOX SMP QEMU; do
  cp "${TMP_DIR}/pi4b-rpivid-device-base.config" \
    "${TMP_DIR}/pi4b-rpivid-device-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-rpivid-device-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-rpivid-device-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pi4b-rpivid-device-base.config" \
      >"${TMP_DIR}/pi4b-rpivid-device-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-rpivid-device-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-device-invalid.config" \
       >"${TMP_DIR}/pi4b-rpivid-device-invalid.log" 2>&1 ||
     ! grep -Fq 'requires' "${TMP_DIR}/pi4b-rpivid-device-invalid.log"; then
    printf 'Pi 4B RPiVid device invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-rpivid-device-invalid.log" >&2
    exit 1
  fi
done
sed '/^CONFIG_RASPI4B_RPIVID_DEVICE=y$/d' \
  "${TMP_DIR}/pi4b-rpivid-device-base.config" \
  >"${TMP_DIR}/pi4b-rpivid-device-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_RPIVID_DEVICE_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-device-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-device-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-device-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-rpivid-device-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B RPiVid device self-test requires the RPiVid device' \
     "${TMP_DIR}/pi4b-rpivid-device-selftest-invalid.log"; then
  printf 'Pi 4B RPiVid device self-test without device was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-device-selftest-invalid.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-rpivid-device-base.config" \
  "${TMP_DIR}/pi4b-rpivid-irq-base.config"
printf '\nCONFIG_BCM2711_RPIVID_IRQ=y\nCONFIG_RASPI4B_RPIVID_IRQ=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-irq-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-irq-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-irq-base.config" \
     >"${TMP_DIR}/pi4b-rpivid-irq-valid.log" 2>&1; then
  printf 'Valid Pi 4B RPiVid IRQ configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-irq-valid.log" >&2
  exit 1
fi
for missing in RASPI4B_RPIVID_DEVICE BCM2711_RPIVID_IRQ SMP QEMU; do
  cp "${TMP_DIR}/pi4b-rpivid-irq-base.config" \
    "${TMP_DIR}/pi4b-rpivid-irq-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-rpivid-irq-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-rpivid-irq-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pi4b-rpivid-irq-base.config" \
      >"${TMP_DIR}/pi4b-rpivid-irq-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-rpivid-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-irq-invalid.config" \
       >"${TMP_DIR}/pi4b-rpivid-irq-invalid.log" 2>&1 ||
     ! grep -Fq 'requires' "${TMP_DIR}/pi4b-rpivid-irq-invalid.log"; then
    printf 'Pi 4B RPiVid IRQ invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-rpivid-irq-invalid.log" >&2
    exit 1
  fi
done
sed '/^CONFIG_RASPI4B_RPIVID_IRQ=y$/d' \
  "${TMP_DIR}/pi4b-rpivid-irq-base.config" \
  >"${TMP_DIR}/pi4b-rpivid-irq-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_RPIVID_IRQ_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-irq-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-irq-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-irq-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-rpivid-irq-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B RPiVid IRQ self-test requires the RPiVid IRQ controller' \
     "${TMP_DIR}/pi4b-rpivid-irq-selftest-invalid.log"; then
  printf 'Pi 4B RPiVid IRQ self-test without controller was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-irq-selftest-invalid.log" >&2
  exit 1
fi

cp "${TMP_DIR}/pi4b-rpivid-device-base.config" \
  "${TMP_DIR}/pi4b-rpivid-command-base.config"
printf '\nCONFIG_BCM2711_RPIVID_COMMAND=y\nCONFIG_BCM2711_RPIVID_PHASE1=y\nCONFIG_BCM2711_RPIVID_HEVC_PROB=y\nCONFIG_BCM2711_RPIVID_HEVC_BITSTREAM=y\nCONFIG_BCM2711_RPIVID_HEVC_SPS=y\nCONFIG_BCM2711_RPIVID_HEVC_PPS=y\nCONFIG_BCM2711_RPIVID_HEVC_SLICE=y\nCONFIG_BCM2711_RPIVID_HEVC_IDR_JOB=y\nCONFIG_BCM2711_RPIVID_PHASE2=y\nCONFIG_BCM2711_RPIVID_BUFFERS=y\nCONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y\nCONFIG_RASPI4B_RPIVID_COMMAND=y\nCONFIG_RASPI4B_RPIVID_PHASE1=y\nCONFIG_RASPI4B_RPIVID_PHASE2=y\nCONFIG_RASPI4B_RPIVID_BUFFERS=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-command-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-command-valid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-command-base.config" \
     >"${TMP_DIR}/pi4b-rpivid-command-valid.log" 2>&1; then
  printf 'Valid Pi 4B RPiVid command configuration was rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-command-valid.log" >&2
  exit 1
fi
for missing in BCM2711_RPIVID_COMMAND SMP QEMU; do
  cp "${TMP_DIR}/pi4b-rpivid-command-base.config" \
    "${TMP_DIR}/pi4b-rpivid-command-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pi4b-rpivid-command-invalid.config"
  elif [[ "${missing}" == QEMU ]]; then
    printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
      >>"${TMP_DIR}/pi4b-rpivid-command-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pi4b-rpivid-command-base.config" \
      >"${TMP_DIR}/pi4b-rpivid-command-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
       -B "${TMP_DIR}/pi4b-rpivid-command-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-command-invalid.config" \
       >"${TMP_DIR}/pi4b-rpivid-command-invalid.log" 2>&1 ||
     ! grep -Fq 'requires' "${TMP_DIR}/pi4b-rpivid-command-invalid.log"; then
    printf 'Pi 4B RPiVid command invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pi4b-rpivid-command-invalid.log" >&2
    exit 1
  fi
done
sed -e '/^CONFIG_RASPI4B_RPIVID_COMMAND=y$/d' \
    -e '/^CONFIG_RASPI4B_RPIVID_PHASE1=y$/d' \
    -e '/^CONFIG_RASPI4B_RPIVID_PHASE2=y$/d' \
  "${TMP_DIR}/pi4b-rpivid-command-base.config" \
  >"${TMP_DIR}/pi4b-rpivid-command-selftest-invalid.config"
printf '\nCONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST=y\n' \
  >>"${TMP_DIR}/pi4b-rpivid-command-selftest-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pi4b-rpivid-command-selftest-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pi4b-rpivid-command-selftest-invalid.config" \
     >"${TMP_DIR}/pi4b-rpivid-command-selftest-invalid.log" 2>&1 ||
   ! grep -Fq 'Pi 4B RPiVid command self-test requires the command builder' \
     "${TMP_DIR}/pi4b-rpivid-command-selftest-invalid.log"; then
  printf 'Pi 4B RPiVid command self-test without builder was not rejected.\n' >&2
  cat "${TMP_DIR}/pi4b-rpivid-command-selftest-invalid.log" >&2
  exit 1
fi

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
   ! grep -Fxq 'CONFIG_ARCH_DCACHE=y' "${qemu_config}" ||
   ! grep -Fxq 'CONFIG_ARCH_DCACHE=y' "${timer_config}" ||
   ! grep -Fxq 'CONFIG_ARCH_ICACHE=y' "${qemu_config}" ||
   ! grep -Fxq 'CONFIG_ARCH_ICACHE=y' "${timer_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_TIMER_SELFTEST=y' "${qemu_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_TIMER_SELFTEST=y' "${timer_config}" ||
   grep -Fxq 'CONFIG_ARCH_HAVE_IRQTRIGGER=y' "${qemu_config}" ||
   ! grep -Fxq 'CONFIG_ARCH_HAVE_IRQTRIGGER=y' "${timer_config}" ||
   ! grep -Fxq 'CONFIG_SCHED_CPULOAD_NONE=y' "${qemu_config}" ||
   ! grep -Fxq 'CONFIG_SCHED_CPULOAD_NONE=y' "${timer_config}"; then
  printf 'Build configurations were not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --smp-test \
  >"${TMP_DIR}/smp-test.log" 2>&1
smp_test_config="${TEST_ROOT}/_build/raspi4b-qemu-cli-smp-test/seen.config"
for option in CONFIG_SMP=y CONFIG_SMP_NCPUS=4 CONFIG_SPINLOCK=y \
              CONFIG_IRQCOUNT=y CONFIG_ARCH_HAVE_IRQTRIGGER=y \
              CONFIG_SMP_DEFAULT_CPUSET=0xf \
              CONFIG_ASSERT_PAUSE_CPU_TIMEOUT=2000 \
              CONFIG_RASPI4B_SMP_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${smp_test_config}" ||
     grep -Fxq "${option}" "${qemu_config}"; then
    printf 'SMP self-test dependency not isolated: %s\n' "${option}" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --smp --pmu-test \
  >"${TMP_DIR}/pmu-test.log" 2>&1
pmu_test_config="${TEST_ROOT}/_build/raspi4b-qemu-cli-smp-pmu-test/seen.config"
for option in CONFIG_ARM64_PMU=y CONFIG_RASPI4B_PMU=y \
              CONFIG_RASPI4B_PMU_IRQ=y \
              CONFIG_RASPI4B_PMU_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${pmu_test_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${smp_test_config}"; then
    printf 'PMU self-test dependency not isolated: %s\n' "${option}" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --v3d \
  >"${TMP_DIR}/v3d.log" 2>&1
v3d_config="${TEST_ROOT}/_build/raspi4b-cli-v3d/seen.config"
for option in CONFIG_BCM2711_V3D=y CONFIG_RASPI4B_V3D_RESOURCES=y \
              CONFIG_RASPI4B_V3D=y CONFIG_RASPI4B_FIRMWARE=y \
              CONFIG_RASPI_FIRMWARE_POWER=y; do
  if ! grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${pmu_test_config}"; then
    printf 'V3D probe dependency not isolated: %s\n' "${option}" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --v3d-test \
  >"${TMP_DIR}/v3d-test.log" 2>&1
v3d_test_config="${TEST_ROOT}/_build/raspi4b-cli-v3d-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_V3D_SELFTEST=y' "${v3d_test_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_V3D_SELFTEST=y' "${v3d_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_V3D_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --v3d \
     >"${TMP_DIR}/v3d-qemu.log" 2>&1 ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --v3d-test \
     >"${TMP_DIR}/v3d-test-qemu.log" 2>&1; then
  printf 'V3D boot diagnostic was not isolated to real hardware.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --v3d-reset-test \
  >"${TMP_DIR}/v3d-reset-test.log" 2>&1
v3d_reset_test_config="${TEST_ROOT}/_build/raspi4b-cli-v3d-reset-test/seen.config"
for option in CONFIG_BCM2711_V3D_RESET=y CONFIG_RASPI4B_V3D_RESET=y \
              CONFIG_RASPI4B_V3D_RESET_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${v3d_reset_test_config}" ||
     grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${v3d_test_config}"; then
    printf 'V3D reset diagnostic dependency not isolated: %s\n' \
      "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --v3d-reset-test \
     >"${TMP_DIR}/v3d-reset-test-qemu.log" 2>&1; then
  printf 'V3D reset diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --v3d-session-test \
  >"${TMP_DIR}/v3d-session-test.log" 2>&1
v3d_session_test_config="${TEST_ROOT}/_build/raspi4b-cli-v3d-session-test/seen.config"
for option in CONFIG_BCM2711_V3D_DEVICE=y CONFIG_BCM2711_V3D_RESET=y \
              CONFIG_RASPI4B_V3D_RESET=y CONFIG_RASPI4B_V3D_DEVICE=y \
              CONFIG_RASPI4B_V3D_DEVICE_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${v3d_session_test_config}"; then
    printf 'V3D device diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_V3D_RESET=y CONFIG_RASPI4B_V3D_RESET=y; do
  if ! grep -Fxq "${option}" "${v3d_session_test_config}" ||
     grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${v3d_test_config}"; then
    printf 'V3D reset baseline leaked into unrelated config: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_V3D_DEVICE=y CONFIG_RASPI4B_V3D_DEVICE=y \
              CONFIG_RASPI4B_V3D_DEVICE_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${v3d_test_config}" ||
     grep -Fxq "${option}" "${v3d_reset_test_config}"; then
    printf 'V3D device diagnostic leaked into unrelated config: %s\n' \
      "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --v3d-session-test \
     >"${TMP_DIR}/v3d-session-test-qemu.log" 2>&1; then
  printf 'V3D device diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --v3d-irq-test \
  >"${TMP_DIR}/v3d-irq-test.log" 2>&1
v3d_irq_test_config="${TEST_ROOT}/_build/raspi4b-cli-v3d-irq-test/seen.config"
for option in CONFIG_BCM2711_V3D_DEVICE=y CONFIG_BCM2711_V3D_RESET=y \
              CONFIG_BCM2711_V3D_IRQ=y CONFIG_RASPI4B_V3D_RESET=y \
              CONFIG_RASPI4B_V3D_DEVICE=y CONFIG_RASPI4B_V3D_IRQ=y \
              CONFIG_RASPI4B_V3D_IRQ_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${v3d_irq_test_config}"; then
    printf 'V3D IRQ diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_V3D_IRQ=y CONFIG_RASPI4B_V3D_IRQ=y \
              CONFIG_RASPI4B_V3D_IRQ_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${v3d_test_config}" ||
     grep -Fxq "${option}" "${v3d_reset_test_config}" ||
     grep -Fxq "${option}" "${v3d_session_test_config}"; then
    printf 'V3D IRQ diagnostic dependency leaked: %s\n' "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --v3d-irq-test \
     >"${TMP_DIR}/v3d-irq-test-qemu.log" 2>&1; then
  printf 'V3D IRQ diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --v3d-mmu-test \
  >"${TMP_DIR}/v3d-mmu-test.log" 2>&1
v3d_mmu_test_config="${TEST_ROOT}/_build/raspi4b-cli-v3d-mmu-test/seen.config"
for option in CONFIG_BCM2711_V3D_DEVICE=y CONFIG_BCM2711_V3D_RESET=y \
              CONFIG_BCM2711_V3D_IRQ=y CONFIG_BCM2711_V3D_MMU=y \
              CONFIG_RASPI4B_V3D_RESET=y CONFIG_RASPI4B_V3D_DEVICE=y \
              CONFIG_RASPI4B_V3D_IRQ=y CONFIG_RASPI4B_V3D_MMU=y \
              CONFIG_RASPI4B_V3D_MMU_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${v3d_mmu_test_config}"; then
    printf 'V3D MMU diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_V3D_MMU=y CONFIG_RASPI4B_V3D_MMU=y \
              CONFIG_RASPI4B_V3D_MMU_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${v3d_test_config}" ||
     grep -Fxq "${option}" "${v3d_reset_test_config}" ||
     grep -Fxq "${option}" "${v3d_session_test_config}" ||
     grep -Fxq "${option}" "${v3d_irq_test_config}"; then
    printf 'V3D MMU diagnostic dependency leaked: %s\n' "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --v3d-mmu-test \
     >"${TMP_DIR}/v3d-mmu-test-qemu.log" 2>&1; then
  printf 'V3D MMU diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --v3d-queue-test \
  >"${TMP_DIR}/v3d-queue-test.log" 2>&1
v3d_queue_test_config="${TEST_ROOT}/_build/raspi4b-cli-v3d-queue-test/seen.config"
for option in CONFIG_BCM2711_V3D_DEVICE=y CONFIG_BCM2711_V3D_RESET=y \
              CONFIG_BCM2711_V3D_IRQ=y CONFIG_BCM2711_V3D_MMU=y \
              CONFIG_BCM2711_V3D_CACHE=y CONFIG_BCM2711_V3D_QUEUE=y \
              CONFIG_RASPI4B_V3D_RESET=y \
              CONFIG_RASPI4B_V3D_DEVICE=y CONFIG_RASPI4B_V3D_IRQ=y \
              CONFIG_RASPI4B_V3D_MMU=y CONFIG_RASPI4B_V3D_CACHE=y \
              CONFIG_RASPI4B_V3D_QUEUE=y \
              CONFIG_RASPI4B_V3D_QUEUE_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${v3d_queue_test_config}"; then
    printf 'V3D queue diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_V3D_CACHE=y CONFIG_RASPI4B_V3D_CACHE=y \
              CONFIG_BCM2711_V3D_QUEUE=y CONFIG_RASPI4B_V3D_QUEUE=y \
              CONFIG_RASPI4B_V3D_QUEUE_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${v3d_test_config}" ||
     grep -Fxq "${option}" "${v3d_reset_test_config}" ||
     grep -Fxq "${option}" "${v3d_session_test_config}" ||
     grep -Fxq "${option}" "${v3d_irq_test_config}" ||
     grep -Fxq "${option}" "${v3d_mmu_test_config}"; then
    printf 'V3D queue diagnostic dependency leaked: %s\n' "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --v3d-queue-test \
     >"${TMP_DIR}/v3d-queue-test-qemu.log" 2>&1; then
  printf 'V3D queue diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-test \
  >"${TMP_DIR}/rpivid-test.log" 2>&1
rpivid_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-test/seen.config"
for option in CONFIG_BCM2711_RPIVID=y CONFIG_RASPI4B_RPIVID_RESOURCES=y \
              CONFIG_RASPI4B_RPIVID=y CONFIG_RASPI4B_RPIVID_SELFTEST=y \
              CONFIG_RASPI4B_FIRMWARE=y CONFIG_FIRMWARE_CLOCK=y \
              CONFIG_RASPI4B_PM=y CONFIG_BCM2711_CPRMAN=y \
              CONFIG_BCM2835_MAILBOX=y; do
  if ! grep -Fxq "${option}" "${rpivid_config}"; then
    printf 'RPiVid diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_RPIVID=y CONFIG_RASPI4B_RPIVID_RESOURCES=y \
              CONFIG_RASPI4B_RPIVID=y CONFIG_RASPI4B_RPIVID_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${v3d_test_config}" ||
     grep -Fxq "${option}" "${v3d_queue_test_config}"; then
    printf 'RPiVid diagnostic dependency leaked: %s\n' "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-test \
     >"${TMP_DIR}/rpivid-test-qemu.log" 2>&1; then
  printf 'RPiVid diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-session-test \
  >"${TMP_DIR}/rpivid-session-test.log" 2>&1
rpivid_session_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-session-test/seen.config"
for option in CONFIG_BCM2711_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_DEVICE_SELFTEST=y \
              CONFIG_RASPI4B_RPIVID=y CONFIG_FIRMWARE_CLOCK=y; do
  if ! grep -Fxq "${option}" "${rpivid_session_config}"; then
    printf 'RPiVid session diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_DEVICE_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${rpivid_config}"; then
    printf 'RPiVid session dependency leaked: %s\n' "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-session-test \
     >"${TMP_DIR}/rpivid-session-test-qemu.log" 2>&1; then
  printf 'RPiVid session diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-irq-test \
  >"${TMP_DIR}/rpivid-irq-test.log" 2>&1
rpivid_irq_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-irq-test/seen.config"
for option in CONFIG_BCM2711_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_BCM2711_RPIVID_IRQ=y CONFIG_RASPI4B_RPIVID_IRQ=y \
              CONFIG_RASPI4B_RPIVID_IRQ_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${rpivid_irq_config}"; then
    printf 'RPiVid IRQ diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_RPIVID_IRQ=y CONFIG_RASPI4B_RPIVID_IRQ=y \
              CONFIG_RASPI4B_RPIVID_IRQ_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${rpivid_config}" ||
     grep -Fxq "${option}" "${rpivid_session_config}"; then
    printf 'RPiVid IRQ diagnostic dependency leaked: %s\n' "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-irq-test \
     >"${TMP_DIR}/rpivid-irq-test-qemu.log" 2>&1; then
  printf 'RPiVid IRQ diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-command-test \
  >"${TMP_DIR}/rpivid-command-test.log" 2>&1
rpivid_command_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-command-test/seen.config"
for option in CONFIG_BCM2711_RPIVID=y CONFIG_RASPI4B_RPIVID=y \
              CONFIG_BCM2711_RPIVID_COMMAND=y \
              CONFIG_BCM2711_RPIVID_PHASE1=y \
              CONFIG_BCM2711_RPIVID_HEVC_PROB=y \
              CONFIG_BCM2711_RPIVID_HEVC_BITSTREAM=y \
              CONFIG_BCM2711_RPIVID_HEVC_SPS=y \
              CONFIG_BCM2711_RPIVID_HEVC_PPS=y \
              CONFIG_BCM2711_RPIVID_HEVC_SLICE=y \
              CONFIG_BCM2711_RPIVID_HEVC_IDR_JOB=y \
              CONFIG_BCM2711_RPIVID_PHASE2=y \
              CONFIG_BCM2711_RPIVID_BUFFERS=y \
              CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y \
              CONFIG_RASPI4B_RPIVID_COMMAND=y \
              CONFIG_RASPI4B_RPIVID_PHASE1=y \
              CONFIG_RASPI4B_RPIVID_PHASE2=y \
              CONFIG_RASPI4B_RPIVID_BUFFERS=y \
              CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${rpivid_command_config}"; then
    printf 'RPiVid command diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
for option in CONFIG_BCM2711_RPIVID_COMMAND=y \
              CONFIG_BCM2711_RPIVID_PHASE1=y \
              CONFIG_BCM2711_RPIVID_HEVC_PROB=y \
              CONFIG_BCM2711_RPIVID_HEVC_BITSTREAM=y \
              CONFIG_BCM2711_RPIVID_HEVC_SPS=y \
              CONFIG_BCM2711_RPIVID_HEVC_PPS=y \
              CONFIG_BCM2711_RPIVID_HEVC_SLICE=y \
              CONFIG_BCM2711_RPIVID_HEVC_IDR_JOB=y \
              CONFIG_BCM2711_RPIVID_PHASE2=y \
              CONFIG_BCM2711_RPIVID_BUFFERS=y \
              CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y \
              CONFIG_RASPI4B_RPIVID_COMMAND=y \
              CONFIG_RASPI4B_RPIVID_PHASE1=y \
              CONFIG_RASPI4B_RPIVID_PHASE2=y \
              CONFIG_RASPI4B_RPIVID_BUFFERS=y \
              CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST=y; do
  if grep -Fxq "${option}" "${v3d_config}" ||
     grep -Fxq "${option}" "${qemu_config}" ||
     grep -Fxq "${option}" "${rpivid_config}" ||
     grep -Fxq "${option}" "${rpivid_session_config}" ||
     grep -Fxq "${option}" "${rpivid_irq_config}"; then
    printf 'RPiVid command diagnostic dependency leaked: %s\n' "${option}" >&2
    exit 1
  fi
done
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-command-test \
     >"${TMP_DIR}/rpivid-command-test-qemu.log" 2>&1; then
  printf 'RPiVid command diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-decode-test \
  >"${TMP_DIR}/rpivid-decode-test.log" 2>&1
rpivid_decode_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-decode-test/seen.config"
for option in CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_IRQ=y CONFIG_RASPI4B_RPIVID_PHASE1=y \
              CONFIG_RASPI4B_RPIVID_PHASE2=y CONFIG_RASPI4B_RPIVID_BUFFERS=y \
              CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y \
              CONFIG_BCM2835_PM_WDT_GUARD=y \
              CONFIG_RASPI4B_RPIVID_DECODE_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${rpivid_decode_config}"; then
    printf 'RPiVid decode diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_RASPI4B_RPIVID_DECODE_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-decode-test \
     >"${TMP_DIR}/rpivid-decode-test-qemu.log" 2>&1; then
  printf 'RPiVid decode diagnostic accepted QEMU.\n' >&2
  exit 1
fi
for diagnostic in raspi4b_rpivid_decode_test.c \
                raspi4b_rpivid_dependent_decode_test.c \
                raspi4b_rpivid_tile_decode_test.c; do
  if ! grep -Fq 'else if (ret == 1)' \
       "${ROOT_DIR}/bsp/arm64/raspi4b/src/${diagnostic}"; then
    printf 'RPiVid decode diagnostic does not normalize job completion: %s\n' \
      "${diagnostic}" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-dependent-decode-test \
  >"${TMP_DIR}/rpivid-dependent-decode-test.log" 2>&1
rpivid_dependent_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-dependent-decode-test/seen.config"
for option in CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_IRQ=y CONFIG_RASPI4B_RPIVID_PHASE1=y \
              CONFIG_RASPI4B_RPIVID_PHASE2=y CONFIG_RASPI4B_RPIVID_BUFFERS=y \
              CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y \
              CONFIG_BCM2835_PM_WDT_GUARD=y \
              CONFIG_RASPI4B_RPIVID_DEPENDENT_DECODE_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${rpivid_dependent_config}"; then
    printf 'RPiVid dependent decode diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_RASPI4B_RPIVID_DEPENDENT_DECODE_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-dependent-decode-test \
     >"${TMP_DIR}/rpivid-dependent-decode-test-qemu.log" 2>&1; then
  printf 'RPiVid dependent decode diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-tile-decode-test \
  >"${TMP_DIR}/rpivid-tile-decode-test.log" 2>&1
rpivid_tile_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-tile-decode-test/seen.config"
for option in CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_IRQ=y CONFIG_RASPI4B_RPIVID_PHASE1=y \
              CONFIG_RASPI4B_RPIVID_PHASE2=y CONFIG_RASPI4B_RPIVID_BUFFERS=y \
              CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y \
              CONFIG_BCM2835_PM_WDT_GUARD=y \
              CONFIG_RASPI4B_RPIVID_TILE_DECODE_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${rpivid_tile_config}"; then
    printf 'RPiVid tile decode diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_RASPI4B_RPIVID_TILE_DECODE_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-tile-decode-test \
     >"${TMP_DIR}/rpivid-tile-decode-test-qemu.log" 2>&1; then
  printf 'RPiVid tile decode diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-p-decode-test \
  >"${TMP_DIR}/rpivid-p-decode-test.log" 2>&1
rpivid_p_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-p-decode-test/seen.config"
for option in CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_IRQ=y CONFIG_RASPI4B_RPIVID_PHASE1=y \
              CONFIG_RASPI4B_RPIVID_PHASE2=y CONFIG_RASPI4B_RPIVID_BUFFERS=y \
              CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y \
              CONFIG_BCM2835_PM_WDT_GUARD=y \
              CONFIG_RASPI4B_RPIVID_P_DECODE_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${rpivid_p_config}"; then
    printf 'RPiVid P decode diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_RASPI4B_RPIVID_P_DECODE_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-p-decode-test \
     >"${TMP_DIR}/rpivid-p-decode-test-qemu.log" 2>&1; then
  printf 'RPiVid P decode diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-b-decode-test \
  >"${TMP_DIR}/rpivid-b-decode-test.log" 2>&1
rpivid_b_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-b-decode-test/seen.config"
for option in CONFIG_RASPI4B_RPIVID_DEVICE=y \
              CONFIG_RASPI4B_RPIVID_IRQ=y CONFIG_RASPI4B_RPIVID_PHASE1=y \
              CONFIG_RASPI4B_RPIVID_PHASE2=y CONFIG_RASPI4B_RPIVID_BUFFERS=y \
              CONFIG_BCM2711_RPIVID_HEVC_JOB_RUNNER=y \
              CONFIG_BCM2835_PM_WDT_GUARD=y \
              CONFIG_RASPI4B_RPIVID_B_DECODE_SELFTEST=y; do
  if ! grep -Fxq "${option}" "${rpivid_b_config}"; then
    printf 'RPiVid B decode diagnostic missing dependency: %s\n' "${option}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_RASPI4B_RPIVID_B_DECODE_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-b-decode-test \
     >"${TMP_DIR}/rpivid-b-decode-test-qemu.log" 2>&1; then
  printf 'RPiVid B decode diagnostic accepted QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rpivid-dev \
  >"${TMP_DIR}/rpivid-dev.log" 2>&1
rpivid_dev_config="${TEST_ROOT}/_build/raspi4b-cli-rpivid-dev/seen.config"
if ! grep -Fxq 'CONFIG_BCM2711_RPIVID_DEV=y' "${rpivid_dev_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_RPIVID_DEV=y' "${rpivid_dev_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_RPIVID_DEV=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rpivid-dev \
     >"${TMP_DIR}/rpivid-dev-qemu.log" 2>&1; then
  printf 'RPiVid read-only device configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --i2c-boot \
  >"${TMP_DIR}/i2c-boot.log" 2>&1
i2c_boot_config="${TEST_ROOT}/_build/raspi4b-cli-i2c-boot/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_I2C_BOOT=y' "${i2c_boot_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_I2C_NODE=y' "${i2c_boot_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_I2C_BOOT=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --i2c-boot \
     >"${TMP_DIR}/i2c-boot-qemu.log" 2>&1; then
  printf 'I2C boot configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --i2c-cli \
  >"${TMP_DIR}/i2c-cli.log" 2>&1
i2c_cli_config="${TEST_ROOT}/_build/raspi4b-cli-i2c-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_I2C_BOOT=y' "${i2c_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_I2C_CLI=y' "${i2c_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_I2C_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --i2c-cli \
     >"${TMP_DIR}/i2c-cli-qemu.log" 2>&1; then
  printf 'I2C CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --spi-boot \
  >"${TMP_DIR}/spi-boot.log" 2>&1
spi_boot_config="${TEST_ROOT}/_build/raspi4b-cli-spi-boot/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SPI_BOOT=y' "${spi_boot_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SPI_NODE=y' "${spi_boot_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SPI_BOOT=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --spi-boot \
     >"${TMP_DIR}/spi-boot-qemu.log" 2>&1; then
  printf 'SPI boot configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --camera-cli \
  >"${TMP_DIR}/camera-cli.log" 2>&1
camera_cli_config="${TEST_ROOT}/_build/raspi4b-cli-camera-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_CAMERA_CAPTURE_SERVICE=y' \
     "${camera_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_CAMERA_CAPTURE_CLI=y' \
     "${camera_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_CAMERA_CAPTURE_BOOT=y' \
     "${camera_cli_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --camera-cli \
     >"${TMP_DIR}/camera-cli-qemu.log" 2>&1; then
  printf 'Camera CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --i2s-cli \
  >"${TMP_DIR}/i2s-cli.log" 2>&1
i2s_cli_config="${TEST_ROOT}/_build/raspi4b-cli-i2s-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_I2S_AUDIO_DEV=y' "${i2s_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_I2S_CLI=y' "${i2s_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_I2S_AUDIO_BOOT=y' "${i2s_cli_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --i2s-cli \
     >"${TMP_DIR}/i2s-cli-qemu.log" 2>&1; then
  printf 'I2S CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --uart-cli \
  >"${TMP_DIR}/uart-cli.log" 2>&1
uart_cli_config="${TEST_ROOT}/_build/raspi4b-cli-uart-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_UART_MANAGER=y' "${uart_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_UART_CLI=y' "${uart_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_UART_MANAGER_BOOT=y' "${uart_cli_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --uart-cli \
     >"${TMP_DIR}/uart-cli-qemu.log" 2>&1; then
  printf 'UART CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --watchdog-cli \
  >"${TMP_DIR}/watchdog-cli.log" 2>&1
watchdog_cli_config="${TEST_ROOT}/_build/raspi4b-cli-watchdog-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PM=y' "${watchdog_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_WATCHDOG_CLI=y' "${watchdog_cli_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --watchdog-cli \
     >"${TMP_DIR}/watchdog-cli-qemu.log" 2>&1; then
  printf 'Watchdog CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rng-cli \
  >"${TMP_DIR}/rng-cli.log" 2>&1
rng_cli_config="${TEST_ROOT}/_build/raspi4b-cli-rng-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_RNG200_RANDOM_BOOT=y' "${rng_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_RNG200_CLI=y' "${rng_cli_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rng-cli \
     >"${TMP_DIR}/rng-cli-qemu.log" 2>&1; then
  printf 'RNG CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --sd-cli \
  >"${TMP_DIR}/sd-cli.log" 2>&1
sd_cli_config="${TEST_ROOT}/_build/raspi4b-cli-sd-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SD_READONLY=y' "${sd_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SD_CLI=y' "${sd_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SD_WRITE=y' "${sd_cli_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sd-cli \
     >"${TMP_DIR}/sd-cli-qemu.log" 2>&1; then
  printf 'SD CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --spi-cli \
  >"${TMP_DIR}/spi-cli.log" 2>&1
spi_cli_config="${TEST_ROOT}/_build/raspi4b-cli-spi-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SPI_BOOT=y' "${spi_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SPI_CLI=y' "${spi_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SPI_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --spi-cli \
     >"${TMP_DIR}/spi-cli-qemu.log" 2>&1; then
  printf 'SPI CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --i2s-boot \
  >"${TMP_DIR}/i2s-boot.log" 2>&1
i2s_boot_config="${TEST_ROOT}/_build/raspi4b-cli-i2s-boot/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_I2S_AUDIO_BOOT=y' "${i2s_boot_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_I2S_AUDIO_DEV=y' "${i2s_boot_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_I2S_AUDIO_BOOT=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --i2s-boot \
     >"${TMP_DIR}/i2s-boot-qemu.log" 2>&1; then
  printf 'I2S boot configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --i2s-tone \
  >"${TMP_DIR}/i2s-tone.log" 2>&1
i2s_tone_config="${TEST_ROOT}/_build/raspi4b-cli-i2s-tone/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_I2S_TONE=y' "${i2s_tone_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_I2S_AUDIO_BOOT=y' "${i2s_tone_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_I2S_TONE=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --i2s-tone \
     >"${TMP_DIR}/i2s-tone-qemu.log" 2>&1; then
  printf 'I2S tone configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rng-boot \
  >"${TMP_DIR}/rng-boot.log" 2>&1
rng_boot_config="${TEST_ROOT}/_build/raspi4b-cli-rng-boot/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_RNG200_RANDOM_BOOT=y' "${rng_boot_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_RNG200_SESSION=y' "${rng_boot_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_RNG200_RANDOM_BOOT=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rng-boot \
     >"${TMP_DIR}/rng-boot-qemu.log" 2>&1; then
  printf 'RNG boot configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --thermal-boot \
  >"${TMP_DIR}/thermal-boot.log" 2>&1
thermal_boot_config="${TEST_ROOT}/_build/raspi4b-cli-thermal-boot/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT=y' "${thermal_boot_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_CPU_FREQUENCY=y' "${thermal_boot_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --thermal-boot \
     >"${TMP_DIR}/thermal-boot-qemu.log" 2>&1; then
  printf 'Thermal boot configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --uart-manager-boot \
  >"${TMP_DIR}/uart-manager-boot.log" 2>&1
uart_boot_config="${TEST_ROOT}/_build/raspi4b-cli-uart-manager-boot/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_UART_MANAGER_BOOT=y' "${uart_boot_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_UART_RX_IRQ=y' "${uart_boot_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_UART_MANAGER_BOOT=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --uart-manager-boot \
     >"${TMP_DIR}/uart-manager-boot-qemu.log" 2>&1; then
  printf 'UART manager boot configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --pwm-cli \
  >"${TMP_DIR}/pwm-cli.log" 2>&1
pwm_cli_config="${TEST_ROOT}/_build/raspi4b-cli-pwm-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PWM_CLI=y' "${pwm_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_PWM_SESSION=y' "${pwm_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_PWM_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --pwm-cli \
     >"${TMP_DIR}/pwm-cli-qemu.log" 2>&1; then
  printf 'PWM CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --edid-cli \
  >"${TMP_DIR}/edid-cli.log" 2>&1
edid_cli_config="${TEST_ROOT}/_build/raspi4b-cli-edid-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_EDID_CLI=y' "${edid_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPBERRYPI_EDID=y' "${edid_cli_config}" ||
   grep -Fxq 'CONFIG_RASPBERRYPI_EDID_TIMING=y' "${edid_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_EDID_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --edid-cli \
     >"${TMP_DIR}/edid-cli-qemu.log" 2>&1; then
  printf 'EDID CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --hdmi-pipeline \
  >"${TMP_DIR}/hdmi-pipeline.log" 2>&1
hdmi_pipeline_config="${TEST_ROOT}/_build/raspi4b-cli-hdmi-pipeline/sinxos.config"
if ! grep -Fxq 'CONFIG_RASPI4B_HDMI_PIPELINE=y' "${hdmi_pipeline_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_HDMI_DDC=y' "${hdmi_pipeline_config}" ||
   ! grep -Fxq 'CONFIG_RASPBERRYPI_EDID=y' "${hdmi_pipeline_config}" ||
   ! grep -Fxq 'CONFIG_RASPBERRYPI_EDID_TIMING=y' "${hdmi_pipeline_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_PIPELINE=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --hdmi-pipeline \
     >"${TMP_DIR}/hdmi-pipeline-qemu.log" 2>&1; then
  printf 'HDMI pipeline DDC/EDID configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --hdmi-display \
  >"${TMP_DIR}/hdmi-display.log" 2>&1
hdmi_display_config="${TEST_ROOT}/_build/raspi4b-cli-hdmi-display/sinxos.config"
if ! grep -Fxq 'CONFIG_RASPI4B_HDMI_DISPLAY=y' "${hdmi_display_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_HPD=y' "${hdmi_display_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_L2=y' "${hdmi_display_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_PIPELINE=y' "${hdmi_display_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_DISPLAY_CLI=y' "${hdmi_display_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_FRAMEBUFFER_PLATFORM=y' "${hdmi_display_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_DISPLAY=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_DISPLAY_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --hdmi-display \
     >"${TMP_DIR}/hdmi-display-qemu.log" 2>&1; then
  printf 'HDMI display configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --hdmi-audio \
  >"${TMP_DIR}/hdmi-audio.log" 2>&1
hdmi_audio_config="${TEST_ROOT}/_build/raspi4b-cli-hdmi-audio/sinxos.config"
if ! grep -Fxq 'CONFIG_BCM2711_HDMI_AUDIO=y' "${hdmi_audio_config}" ||
   grep -Fxq 'CONFIG_BCM2711_HDMI_AUDIO=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --hdmi-audio \
     >"${TMP_DIR}/hdmi-audio-qemu.log" 2>&1; then
  printf 'HDMI audio configuration was not isolated.\n' >&2
  exit 1
fi
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --hdmi-cec \
  >"${TMP_DIR}/hdmi-cec.log" 2>&1
hdmi_cec_config="${TEST_ROOT}/_build/raspi4b-cli-hdmi-cec/sinxos.config"
if ! grep -Fxq 'CONFIG_BCM2711_HDMI_CEC=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_HDMI_CEC_IRQ=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_IRQ=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_HDMI_CEC_PROTOCOL=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_PROTOCOL=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_HDMI_DDC=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_HDMI_AUDIO=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_DMA=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPBERRYPI_EDID=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_RUNTIME=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_HDMI_CEC_DEV=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_DEV=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_SERVICE=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_CLI=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_HDMI_L2=y' "${hdmi_cec_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_HDMI_L2=y' "${hdmi_cec_config}" ||
   grep -Fxq 'CONFIG_BCM2711_HDMI_CEC=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_BCM2711_HDMI_CEC_IRQ=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_IRQ=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_BCM2711_HDMI_CEC_PROTOCOL=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_PROTOCOL=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_RUNTIME=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_BCM2711_HDMI_CEC_DEV=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_DEV=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_SERVICE=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_HDMI_CEC_CLI=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_BCM2711_HDMI_DDC=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_BCM2711_HDMI_AUDIO=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_BCM2835_DMA=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPBERRYPI_EDID=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --hdmi-cec \
     >"${TMP_DIR}/hdmi-cec-qemu.log" 2>&1; then
  printf 'HDMI CEC configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --framebuffer-dev \
  >"${TMP_DIR}/framebuffer-dev.log" 2>&1
framebuffer_dev_config="${TEST_ROOT}/_build/raspi4b-cli-framebuffer-dev/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_FRAMEBUFFER_DEV=y' "${framebuffer_dev_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_FRAMEBUFFER_EARLY=y' "${framebuffer_dev_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_FRAMEBUFFER_DEV=y' "${framebuffer_dev_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_FRAMEBUFFER_DEV=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --framebuffer-dev \
     >"${TMP_DIR}/framebuffer-dev-qemu.log" 2>&1; then
  printf 'Firmware framebuffer device configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --framebuffer-cli \
  >"${TMP_DIR}/framebuffer-cli.log" 2>&1
framebuffer_cli_config="${TEST_ROOT}/_build/raspi4b-cli-framebuffer-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_FRAMEBUFFER_DEV=y' "${framebuffer_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_FRAMEBUFFER_CLI=y' "${framebuffer_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_FRAMEBUFFER_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --framebuffer-cli \
     >"${TMP_DIR}/framebuffer-cli-qemu.log" 2>&1; then
  printf 'Framebuffer CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --gpio-cli \
  >"${TMP_DIR}/gpio-cli.log" 2>&1
gpio_cli_config="${TEST_ROOT}/_build/raspi4b-cli-gpio-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GPIO_CLI=y' "${gpio_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GPIO_NODE_IRQ=y' "${gpio_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GPIO_IRQ=y' "${gpio_cli_config}" ||
   ! grep -Fxq 'CONFIG_DEV_GPIO=y' "${gpio_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GPIO_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --gpio-cli \
     >"${TMP_DIR}/gpio-cli-qemu.log" 2>&1; then
  printf 'GPIO CLI configuration was not isolated.\n' >&2
  exit 1
fi
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --gpio-cli --gpio-test \
     >"${TMP_DIR}/gpio-cli-test-conflict.log" 2>&1 ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --gpio-cli --smp \
     >"${TMP_DIR}/gpio-cli-smp-conflict.log" 2>&1; then
  printf 'GPIO CLI accepted a conflicting diagnostic or SMP configuration.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --led-cli \
  >"${TMP_DIR}/led-cli.log" 2>&1
led_cli_config="${TEST_ROOT}/_build/raspi4b-cli-led-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_LED_CLI=y' "${led_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_LED_CONTROL=y' "${led_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_LED_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --led-cli \
     >"${TMP_DIR}/led-cli-qemu.log" 2>&1; then
  printf 'LED CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --otp-cli \
  >"${TMP_DIR}/otp-cli.log" 2>&1
otp_cli_config="${TEST_ROOT}/_build/raspi4b-cli-otp-cli/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_OTP_CLI=y' "${otp_cli_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_OTP=y' "${otp_cli_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_OTP_CLI=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --otp-cli \
     >"${TMP_DIR}/otp-cli-qemu.log" 2>&1; then
  printf 'OTP CLI configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --mailbox-test \
  >"${TMP_DIR}/mailbox.log" 2>&1
mailbox_config="${TEST_ROOT}/_build/raspi4b-cli-mailbox-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_MAILBOX_SELFTEST=y' "${mailbox_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_MAILBOX=y' "${mailbox_config}" ||
   grep -Fxq 'CONFIG_BCM2835_MAILBOX=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --mailbox-test \
     >"${TMP_DIR}/mailbox-qemu.log" 2>&1; then
  printf 'Mailbox diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --pcie-test \
  >"${TMP_DIR}/pcie.log" 2>&1
pcie_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PCIE_SELFTEST=y' "${pcie_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_PCIE_SELFTEST=y' "${qemu_config}"; then
  printf 'PCIe resource diagnostic configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --pcie-bringup-test \
  >"${TMP_DIR}/pcie-bringup.log" 2>&1
pcie_bringup_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test-bringup/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PCIE_SELFTEST=y' "${pcie_bringup_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST=y' "${pcie_bringup_config}" ||
   ! grep -Fxq 'CONFIG_PCIE_BRCMSTB=y' "${pcie_bringup_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT=y' "${pcie_bringup_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT_GUARD=y' "${pcie_bringup_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_MAILBOX=y' "${pcie_bringup_config}" ||
   ! grep -Fxq 'CONFIG_FIRMWARE_RESET=y' "${pcie_bringup_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST=y' "${pcie_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --pcie-bringup-test \
     >"${TMP_DIR}/pcie-bringup-qemu.log" 2>&1; then
  printf 'PCIe bring-up diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pcie-msi-board.config"
printf '\nCONFIG_PCIE_BRCMSTB=y\nCONFIG_RASPI4B_PCIE_SELFTEST=y\nCONFIG_RASPI4B_PCIE_MSI_BOARD=y\n' \
  >>"${TMP_DIR}/pcie-msi-board.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pcie-msi-board" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pcie-msi-board.config" \
     >"${TMP_DIR}/pcie-msi-board.log" 2>&1 ||
   ! grep -Fq 'raspi4b_pcie_msi.c' \
       "${TMP_DIR}/pcie-msi-board/bsp/raspi4b/Makefile"; then
  printf 'PCIe MSI board diagnostic was not included in its hardware build.\n' >&2
  cat "${TMP_DIR}/pcie-msi-board.log" >&2
  exit 1
fi
sed '/^CONFIG_PCIE_BRCMSTB=y$/d' "${TMP_DIR}/pcie-msi-board.config" \
  >"${TMP_DIR}/pcie-msi-board-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" \
     -B "${TMP_DIR}/pcie-msi-board-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pcie-msi-board-invalid.config" \
     >"${TMP_DIR}/pcie-msi-board-invalid.log" 2>&1 ||
   ! grep -Fq 'PCIe MSI board adapter' \
       "${TMP_DIR}/pcie-msi-board-invalid.log"; then
  printf 'PCIe MSI board missing controller dependency was not rejected.\n' >&2
  cat "${TMP_DIR}/pcie-msi-board-invalid.log" >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --pcie-msi-test \
  >"${TMP_DIR}/pcie-msi-test.log" 2>&1
pcie_msi_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test-bringup-msi/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PCIE_SELFTEST=y' "${pcie_msi_config}" ||
   ! grep -Fxq 'CONFIG_PCIE_BRCMSTB=y' "${pcie_msi_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_PCIE_MSI_BOARD=y' "${pcie_msi_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_PCIE_MSI_BOARD=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --pcie-msi-test \
     >"${TMP_DIR}/pcie-msi-test-qemu.log" 2>&1; then
  printf 'PCIe MSI board adapter configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --xhci-test \
  >"${TMP_DIR}/xhci.log" 2>&1
xhci_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test-bringup-xhci/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PCIE_SELFTEST=y' "${xhci_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST=y' "${xhci_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_XHCI_SELFTEST=y' "${xhci_config}" ||
   ! grep -Fxq 'CONFIG_XHCI=y' "${xhci_config}" ||
   ! grep -Fxq 'CONFIG_USB_HUB=y' "${xhci_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_XHCI_SELFTEST=y' "${pcie_bringup_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --xhci-test \
     >"${TMP_DIR}/xhci-qemu.log" 2>&1; then
  printf 'xHCI diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --xhci-hub-test \
  >"${TMP_DIR}/xhci-hub.log" 2>&1
xhci_hub_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test-bringup-xhci-hub/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_XHCI_HUB_SELFTEST=y' "${xhci_hub_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_XHCI_SELFTEST=y' "${xhci_hub_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_XHCI_HUB_SELFTEST=y' "${xhci_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_XHCI_HUB_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --xhci-hub-test \
     >"${TMP_DIR}/xhci-hub-qemu.log" 2>&1; then
  printf 'Hub child diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

for variant in NO_BASE NO_DRIVER SMP QEMU NONFLAT NO_CACHE; do
  cp "${xhci_hub_config}" "${TMP_DIR}/hub-invalid.config"
  case "${variant}" in
    NO_BASE) setting=RASPI4B_XHCI_SELFTEST ;;
    NO_DRIVER) setting=XHCI ;;
    SMP) setting=SMP ;;
    QEMU) setting=RASPI4B_QEMU_UNVERIFIED_HEAP ;;
    NONFLAT) setting=BUILD_FLAT ;;
    NO_CACHE) setting=ARCH_DCACHE ;;
  esac
  sed -i "/^CONFIG_${setting}=/d" "${TMP_DIR}/hub-invalid.config"
  if [[ "${variant}" == SMP || "${variant}" == QEMU ]]; then
    printf '\nCONFIG_%s=y\n' "${setting}" >>"${TMP_DIR}/hub-invalid.config"
  else
    printf '\nCONFIG_%s=n\n' "${setting}" >>"${TMP_DIR}/hub-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/hub-invalid-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/hub-invalid.config" \
       >"${TMP_DIR}/hub-invalid.log" 2>&1 ||
     ! grep -Eq 'Hub child diagnostic requires the xHCI diagnostic|xHCI diagnostic requires|PCIe bring-up diagnostic requires|Mailbox/firmware support requires single-core real-hardware flat build' \
       "${TMP_DIR}/hub-invalid.log"; then
    printf 'Unsupported Hub child diagnostic configuration was not rejected: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/hub-invalid.log" >&2
    exit 1
  fi
done

# Normal SPI core remains a default-off library, with no board side effects.
for config in "${xhci_config}" "${qemu_config}"; do
  if grep -Fxq 'CONFIG_BCM2711_SPI=y' "${config}"; then
    printf 'SPI core unexpectedly enabled by default.\n' >&2; exit 1
  fi
done
for variant in SMP NONFLAT NO_ARM64; do
  spi_config="${TMP_DIR}/spi-${variant}.config"
  cp "${qemu_config}" "${spi_config}"
  setting=BUILD_FLAT; value=n
  case "${variant}" in
    SMP) setting=SMP; value=y ;;
    NO_ARM64) setting=ARCH_ARM64 ;;
  esac
  sed -i "/^CONFIG_${setting}=/d" "${spi_config}"
  printf '\nCONFIG_BCM2711_SPI=y\nCONFIG_%s=%s\n' "${setting}" "${value}" >>"${spi_config}"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${spi_config}" \
       >"${TMP_DIR}/spi-invalid.log" 2>&1 ||
     ! grep -Fq 'BCM2711_SPI requires single-core ARM64 flat build' \
       "${TMP_DIR}/spi-invalid.log"; then
    printf 'Unsupported SPI configuration accepted: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/spi-invalid.log" >&2; exit 1
  fi
done

# OS input queues and the HID event bridge remain explicit, default-off helpers.
for feature in INPUT_EVENT_DEV USB_HID_INPUT USB_HID_INPUTDEV RASPI4B_USB_HID_RUNTIME; do
  if grep -Fxq "CONFIG_${feature}=y" "${xhci_config}" "${qemu_config}"; then
    printf 'Input helper unexpectedly enabled by default: %s\n' "${feature}" >&2
    exit 1
  fi
done
for variant in SMP NONFLAT NO_PSEUDOFS NO_ARM64 NO_INPUT NO_XHCI; do
  input_config="${TMP_DIR}/input-${variant}.config"
  cp "${xhci_config}" "${input_config}"
  printf '\nCONFIG_INPUT_EVENT_DEV=y\nCONFIG_USB_HID_INPUT=y\n' >>"${input_config}"
  value=n
  case "${variant}" in
    SMP) setting=SMP; value=y ;;
    NONFLAT) setting=BUILD_FLAT ;;
    NO_PSEUDOFS) setting=DISABLE_PSEUDOFS_OPERATIONS; value=y ;;
    NO_ARM64) setting=ARCH_ARM64 ;;
    NO_INPUT) setting=INPUT_EVENT_DEV ;;
    NO_XHCI) setting=XHCI
      sed -i '/^CONFIG_RASPI4B_XHCI_SELFTEST=/d' "${input_config}"
      printf '\nCONFIG_RASPI4B_XHCI_SELFTEST=n\n' >>"${input_config}" ;;
  esac
  sed -i "/^CONFIG_${setting}=/d" "${input_config}"
  printf '\nCONFIG_%s=%s\n' "${setting}" "${value}" >>"${input_config}"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/input-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${input_config}" \
       >"${TMP_DIR}/input-invalid.log" 2>&1 ||
     ! grep -Eq 'INPUT_EVENT_DEV requires|USB_HID_INPUT requires|Mailbox/firmware support requires|PCIe bring-up diagnostic requires' \
       "${TMP_DIR}/input-invalid.log"; then
    printf 'Invalid input helper configuration accepted: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/input-invalid.log" >&2
    exit 1
  fi
done

# A resident input worker cannot silently compile without its adapter/queue.
for missing in USB_HID_INPUT SCHED_WORKQUEUE; do
  input_config="${TMP_DIR}/input-worker-${missing}.config"
  cp "${xhci_config}" "${input_config}"
  printf '\nCONFIG_INPUT_EVENT_DEV=y\nCONFIG_USB_HID_INPUT=y\nCONFIG_USB_HID_INPUTDEV=y\nCONFIG_SCHED_WORKQUEUE=y\n' >>"${input_config}"
  sed -i "/^CONFIG_${missing}=/d" "${input_config}"
  printf '\nCONFIG_%s=n\n' "${missing}" >>"${input_config}"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/input-worker-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${input_config}" \
       >"${TMP_DIR}/input-worker-invalid.log" 2>&1 ||
     ! grep -q 'USB_HID_INPUTDEV requires USB_HID_INPUT and SCHED_WORKQUEUE' \
       "${TMP_DIR}/input-worker-invalid.log"; then
    printf 'Invalid input worker configuration accepted: %s\n' "${missing}" >&2
    cat "${TMP_DIR}/input-worker-invalid.log" >&2
    exit 1
  fi
done

# Board registration cannot silently bypass its helper/worker/guard.
for missing in RASPI4B_USB_HID_SESSION USB_HID_INPUTDEV BCM2835_PM_WDT_GUARD; do
  input_config="${TMP_DIR}/board-input-${missing}.config"
  cp "${xhci_config}" "${input_config}"
  printf '\nCONFIG_RASPI4B_USB_HID_SESSION=y\nCONFIG_RASPI4B_USB_HID_RUNTIME=y\nCONFIG_INPUT_EVENT_DEV=y\nCONFIG_USB_HID_INPUT=y\nCONFIG_USB_HID_INPUTDEV=y\nCONFIG_SCHED_WORKQUEUE=y\n' >>"${input_config}"
  sed -i "/^CONFIG_${missing}=/d" "${input_config}"
  printf '\nCONFIG_%s=n\n' "${missing}" >>"${input_config}"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/board-input-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${input_config}" \
       >"${TMP_DIR}/board-input-invalid.log" 2>&1 ||
     ! grep -Eq 'USB HID runtime requires|PCIe bring-up diagnostic requires' \
       "${TMP_DIR}/board-input-invalid.log"; then
    printf 'Invalid board input configuration accepted: %s\n' "${missing}" >&2
    cat "${TMP_DIR}/board-input-invalid.log" >&2
    exit 1
  fi
done

# Runtime commands have no build-time target and must not run a boot diagnostic.
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --usb-hid-runtime \
  >"${TMP_DIR}/hid-runtime.log" 2>&1
runtime_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test-bringup-xhci-hid-runtime/seen.config"
for setting in RASPI4B_USB_HID_SESSION RASPI4B_USB_HID_RUNTIME INPUT_EVENT_DEV \
               USB_HID_INPUT USB_HID_INPUTDEV SCHED_WORKQUEUE BCM2835_PM_WDT_GUARD; do
  grep -Fxq "CONFIG_${setting}=y" "${runtime_config}"
done
if grep -Eq '^CONFIG_RASPI4B_USB_HID_(ROOT_PORT|HUB_PORT|VENDOR|PRODUCT|CONFIGURATION_INDEX|INTERFACE|PROTOCOL|POWER_MA|SELFTEST)=' "${runtime_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --usb-hid-runtime \
     >"${TMP_DIR}/runtime-qemu.log" 2>&1; then
  printf 'HID runtime gained a default target or QEMU hardware access.\n' >&2; exit 1
fi
for mixed in RASPI4B_XHCI_HUB_SELFTEST RASPI4B_USB_STORAGE_SELFTEST RASPI4B_USB_HID_SELFTEST; do
  cp "${runtime_config}" "${TMP_DIR}/runtime-mixed.config"
  printf '\nCONFIG_%s=y\n' "${mixed}" >>"${TMP_DIR}/runtime-mixed.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/runtime-mixed-${mixed}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/runtime-mixed.config" \
       >"${TMP_DIR}/runtime-mixed.log" 2>&1 ||
     ! grep -Fq 'USB HID runtime requires' "${TMP_DIR}/runtime-mixed.log"; then
    printf 'HID runtime accepted a mixed boot diagnostic: %s\n' "${mixed}" >&2
    cat "${TMP_DIR}/runtime-mixed.log" >&2; exit 1
  fi
done
for mixed in --xhci-hub-test --usb-storage-test --usb-hid-test; do
  options=(--usb-hid-runtime "${mixed}")
  case "${mixed}" in
    --usb-storage-test) options+=(--usb-storage-target 1,0,1,2,0,0,0,100) ;;
    --usb-hid-test) options+=(--usb-hid-target 1,0,1,2,0,0,1,100 --usb-hid-expect 2,0,5000) ;;
  esac
  if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" "${options[@]}" \
       >"${TMP_DIR}/runtime-cli-mixed.log" 2>&1; then
    printf 'HID runtime CLI accepted mixed diagnostics: %s\n' "${mixed}" >&2; exit 1
  fi
done

# Resident class helpers must not bypass hardware gates or become defaults.
for helper in STORAGE HID; do
  if grep -Fxq "CONFIG_RASPI4B_USB_${helper}_SESSION=y" "${xhci_config}" "${qemu_config}"; then
    printf 'USB %s session was unexpectedly enabled by default.\n' "${helper}" >&2
    exit 1
  fi
  for variant in NO_BASE NO_DRIVER SMP QEMU NONFLAT NO_CACHE; do
    helper_config="${TMP_DIR}/usb-${helper}-invalid.config"
    cp "${xhci_config}" "${helper_config}"
    printf '\nCONFIG_RASPI4B_USB_%s_SESSION=y\n' "${helper}" >>"${helper_config}"
    case "${variant}" in
      NO_BASE) setting=RASPI4B_XHCI_SELFTEST ;;
      NO_DRIVER) setting=XHCI ;;
      SMP) setting=SMP ;;
      QEMU) setting=RASPI4B_QEMU_UNVERIFIED_HEAP ;;
      NONFLAT) setting=BUILD_FLAT ;;
      NO_CACHE) setting=ARCH_DCACHE ;;
    esac
    sed -i "/^CONFIG_${setting}=/d" "${helper_config}"
    if [[ "${variant}" == SMP || "${variant}" == QEMU ]]; then
      printf '\nCONFIG_%s=y\n' "${setting}" >>"${helper_config}"
    else
      printf '\nCONFIG_%s=n\n' "${setting}" >>"${helper_config}"
    fi
    if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/usb-${helper}-invalid-${variant}" \
         -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${helper_config}" \
         >"${TMP_DIR}/usb-helper-invalid.log" 2>&1 ||
       ! grep -Eq 'USB (storage|HID) session requires|xHCI diagnostic requires|PCIe bring-up diagnostic requires|Mailbox/firmware support requires single-core real-hardware flat build' \
         "${TMP_DIR}/usb-helper-invalid.log"; then
      printf 'Unsupported USB %s session configuration was not rejected: %s\n' "${helper}" "${variant}" >&2
      cat "${TMP_DIR}/usb-helper-invalid.log" >&2
      exit 1
    fi
  done
done

for protocol in 1 2; do
  "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --usb-hid-test \
    --usb-hid-target "01,3,0X1234,0x5678,4,09,${protocol},100" \
    --usb-hid-expect 02,0X6d457a5c,05000 >"${TMP_DIR}/usb-hid.log" 2>&1
  hid_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test-bringup-xhci-hid/seen.config"
  for setting in SESSION=y SELFTEST=y ROOT_PORT=1 HUB_PORT=3 VENDOR=4660 \
    PRODUCT=22136 CONFIGURATION_INDEX=4 INTERFACE=9 PROTOCOL="${protocol}" POWER_MA=100 \
    EXPECT_EVENTS=2 EXPECT_CRC=1833269852 TIMEOUT_MS=5000; do
    grep -Fxq "CONFIG_RASPI4B_USB_HID_${setting}" "${hid_config}"
  done
done
if grep -Eq '^CONFIG_RASPI4B_USB_HID_.*=y$' "${xhci_config}" "${qemu_config}" ||
   grep -Eq '^CONFIG_RASPI4B_(XHCI_HUB_SELFTEST|USB_STORAGE_SELFTEST)=y$' "${hid_config}"; then
  printf 'HID diagnostic leaked between build configurations.\n' >&2; exit 1
fi

for target in '' '1,0,1,2,0,0,1' '1,0,1,2,0,0,1,100,' \
  '1,,1,2,0,0,1,100' '-1,0,1,2,0,0,1,100' '6,0,1,2,0,0,1,100' \
  '1,5,1,2,0,0,1,100' '1,0,0,2,0,0,1,100' '1,0,65536,2,0,0,1,100' \
  '1,0,1,65536,0,0,1,100' '1,0,1,2,256,0,1,100' '1,0,1,2,0,256,1,100' \
  '1,0,1,2,0,0,0,100' '1,0,1,2,0,0,3,100' '1,0,1,2,0,0,1,501' \
  '1,0,1,2,0,0,1,4294967296' '1,0,1,2,0,0,1,0x100000000' \
  '1,0,1,2,0,0,1, 100' '1,0,1,2,0,0,1,1+1' \
  '1,0,1,2,0,0,1,x[$(touch injected)]'; do
  if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --usb-hid-test \
       --usb-hid-target "${target}" --usb-hid-expect 2,0,5000 \
       >"${TMP_DIR}/usb-hid-reject.log" 2>&1; then
    printf 'Invalid HID target accepted: %s\n' "${target}" >&2; exit 1
  fi
done
hid_valid_target=1,0,1,2,0,0,1,100
for variant in MISSING_TARGET MISSING_EXPECT ORPHAN_TARGET ORPHAN_EXPECT \
  DUP_TARGET DUP_EXPECT QEMU HUB STORAGE EMPTY SINGLE EXTRA COUNT_ZERO COUNT_BIG \
  CRC_BIG DEADLINE_ZERO DEADLINE_BIG EXPRESSION DUP_EMPTY_TARGET DUP_EMPTY_EXPECT \
  ORPHAN_EMPTY_TARGET ORPHAN_EMPTY_EXPECT; do
  options=(--usb-hid-test --usb-hid-target "${hid_valid_target}" --usb-hid-expect 2,0,5000)
  case "${variant}" in
    MISSING_TARGET) options=(--usb-hid-test --usb-hid-expect 2,0,5000) ;;
    MISSING_EXPECT) options=(--usb-hid-test --usb-hid-target "${hid_valid_target}") ;;
    ORPHAN_TARGET) options=(--usb-hid-target "${hid_valid_target}") ;;
    ORPHAN_EXPECT) options=(--usb-hid-expect 2,0,5000) ;;
    DUP_TARGET) options+=(--usb-hid-target "${hid_valid_target}") ;;
    DUP_EXPECT) options+=(--usb-hid-expect 2,0,5000) ;;
    QEMU) options+=(--qemu) ;;
    HUB) options+=(--xhci-hub-test) ;;
    STORAGE) options+=(--usb-storage-test --usb-storage-target 1,0,1,2,0,0,0,100) ;;
    DUP_EMPTY_TARGET) options=(--usb-hid-test --usb-hid-target '' --usb-hid-target "${hid_valid_target}") ;;
    DUP_EMPTY_EXPECT) options=(--usb-hid-test --usb-hid-target "${hid_valid_target}" --usb-hid-expect '' --usb-hid-expect 2,0,5000) ;;
    ORPHAN_EMPTY_TARGET) options=(--usb-hid-target '') ;;
    ORPHAN_EMPTY_EXPECT) options=(--usb-hid-expect '') ;;
    *)
      case "${variant}" in
        EMPTY) expect="" ;; SINGLE) expect=2 ;; EXTRA) expect=2,0,5000,1 ;;
        COUNT_ZERO) expect=0,0,5000 ;; COUNT_BIG) expect=33,0,5000 ;;
        CRC_BIG) expect=2,4294967296,5000 ;;
        DEADLINE_ZERO) expect=2,0,0 ;; DEADLINE_BIG) expect=2,0,5001 ;;
        EXPRESSION) expect='2,x[$(touch injected)],5000' ;;
      esac
      options=(--usb-hid-test --usb-hid-target "${hid_valid_target}" --usb-hid-expect "${expect}") ;;
  esac
  if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" "${options[@]}" \
       >"${TMP_DIR}/usb-hid-reject.log" 2>&1; then
    printf 'Invalid HID options accepted: %s\n' "${variant}" >&2; exit 1
  fi
done

hid_fields=(ROOT_PORT HUB_PORT VENDOR PRODUCT CONFIGURATION_INDEX INTERFACE
            PROTOCOL POWER_MA EXPECT_EVENTS EXPECT_CRC TIMEOUT_MS)
hid_invalid=(6 5 0 65536 256 256 3 501 0 4294967296 5001)
for i in "${!hid_fields[@]}"; do
  for variant in MISSING RANGE; do
    cp "${hid_config}" "${TMP_DIR}/usb-hid-invalid.config"
    setting="${hid_fields[i]}"
    sed -i "/^CONFIG_RASPI4B_USB_HID_${setting}=/d" "${TMP_DIR}/usb-hid-invalid.config"
    if [[ "${variant}" == RANGE ]]; then
      printf '\nCONFIG_RASPI4B_USB_HID_%s=%s\n' "${setting}" "${hid_invalid[i]}" >>"${TMP_DIR}/usb-hid-invalid.config"
    fi
    if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/usb-hid-invalid-${setting}-${variant}" \
         -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/usb-hid-invalid.config" \
         >"${TMP_DIR}/usb-hid-invalid.log" 2>&1 ||
       ! grep -Fq 'USB HID diagnostic' "${TMP_DIR}/usb-hid-invalid.log"; then
      printf 'Invalid HID CMake field accepted: %s/%s\n' "${setting}" "${variant}" >&2
      cat "${TMP_DIR}/usb-hid-invalid.log" >&2; exit 1
    fi
  done
done
for setting in USB_HID_SESSION XHCI_HUB_SELFTEST USB_STORAGE_SELFTEST; do
  cp "${hid_config}" "${TMP_DIR}/usb-hid-invalid.config"
  sed -i "/^CONFIG_RASPI4B_${setting}=/d" "${TMP_DIR}/usb-hid-invalid.config"
  value=y
  if [[ "${setting}" == USB_HID_SESSION ]]; then value=n; fi
  printf '\nCONFIG_RASPI4B_%s=%s\n' "${setting}" "${value}" >>"${TMP_DIR}/usb-hid-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/usb-hid-invalid-${setting}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/usb-hid-invalid.config" \
       >"${TMP_DIR}/usb-hid-invalid.log" 2>&1 ||
     ! grep -Fq 'USB HID diagnostic' "${TMP_DIR}/usb-hid-invalid.log"; then
    printf 'Invalid HID session/diagnostic combination accepted: %s\n' "${setting}" >&2; exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --usb-storage-test \
  --usb-storage-target 01,3,0X1234,0x5678,4,09,7,100 \
  --usb-storage-crc32 0,0xffffffff >"${TMP_DIR}/usb-storage.log" 2>&1
usb_storage_config="${TEST_ROOT}/_build/raspi4b-cli-pcie-test-bringup-xhci-storage/seen.config"
for setting in SESSION=y SELFTEST=y ROOT_PORT=1 HUB_PORT=3 VENDOR=4660 \
  PRODUCT=22136 CONFIGURATION_INDEX=4 INTERFACE=9 LUN=7 POWER_MA=100 \
  VERIFY_CRC=y FIRST_CRC=0 LAST_CRC=4294967295; do
  grep -Fxq "CONFIG_RASPI4B_USB_STORAGE_${setting}" "${usb_storage_config}"
done
if grep -Eq '^CONFIG_RASPI4B_USB_STORAGE_.*=y$' "${xhci_config}" "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_XHCI_HUB_SELFTEST=y' "${usb_storage_config}"; then
  printf 'Storage diagnostic leaked between build configurations.\n' >&2
  exit 1
fi

for target in '' '1,0,1,2,0,0,0' '1,0,1,2,0,0,0,100,' \
  '1,,1,2,0,0,0,100' '-1,0,1,2,0,0,0,100' '6,0,1,2,0,0,0,100' \
  '1,5,1,2,0,0,0,100' '1,0,0,2,0,0,0,100' '1,0,65536,2,0,0,0,100' \
  '1,0,1,65536,0,0,0,100' '1,0,1,2,256,0,0,100' '1,0,1,2,0,256,0,100' \
  '1,0,1,2,0,0,16,100' '1,0,1,2,0,0,0,501' '1,0,1,2,0,0,0,4294967296' \
  '1,0,1,2,0,0,0,0x100000000' '1,0,1,2,0,0,0, 100' \
  '1,0,1,2,0,0,0,1+1' '1,0,1,2,0,0,0,x[$(touch injected)]'; do
  if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --usb-storage-test \
    --usb-storage-target "${target}" >"${TMP_DIR}/usb-storage-reject.log" 2>&1; then
    printf 'Invalid storage target accepted: %s\n' "${target}" >&2; exit 1
  fi
done
valid_target=1,0,1,2,0,0,0,100
for variant in MISSING ORPHAN_TARGET ORPHAN_CRC DUP_TARGET DUP_CRC QEMU HUB \
  CRC_SINGLE CRC_EXTRA CRC_OVERFLOW CRC_EXPRESSION CRC_EMPTY DUP_TARGET_EMPTY \
  DUP_CRC_EMPTY ORPHAN_TARGET_EMPTY ORPHAN_CRC_EMPTY; do
  options=(--usb-storage-test --usb-storage-target "${valid_target}")
  case "${variant}" in
    MISSING) options=(--usb-storage-test) ;;
    ORPHAN_TARGET) options=(--usb-storage-target "${valid_target}") ;;
    ORPHAN_CRC) options=(--usb-storage-crc32 0,0) ;;
    DUP_TARGET) options+=(--usb-storage-target "${valid_target}") ;;
    DUP_CRC) options+=(--usb-storage-crc32 0,0 --usb-storage-crc32 0,0) ;;
    QEMU) options+=(--qemu) ;;
    HUB) options+=(--xhci-hub-test) ;;
    CRC_SINGLE) options+=(--usb-storage-crc32 1) ;;
    CRC_EXTRA) options+=(--usb-storage-crc32 1,2,3) ;;
    CRC_OVERFLOW) options+=(--usb-storage-crc32 1,4294967296) ;;
    CRC_EXPRESSION) options+=(--usb-storage-crc32 '0,x[$(touch injected)]') ;;
    CRC_EMPTY) options+=(--usb-storage-crc32 '') ;;
    DUP_TARGET_EMPTY) options=(--usb-storage-test --usb-storage-target '' --usb-storage-target "${valid_target}") ;;
    DUP_CRC_EMPTY) options+=(--usb-storage-crc32 '' --usb-storage-crc32 0,0) ;;
    ORPHAN_TARGET_EMPTY) options=(--usb-storage-target '') ;;
    ORPHAN_CRC_EMPTY) options=(--usb-storage-crc32 '') ;;
  esac
  if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" "${options[@]}" \
    >"${TMP_DIR}/usb-storage-reject.log" 2>&1; then
    printf 'Invalid storage options accepted: %s\n' "${variant}" >&2; exit 1
  fi
done
[[ ! -e injected ]]

for variant in NO_SESSION HUB MISSING ROOT_RANGE HUB_RANGE VID_ZERO PID_RANGE \
  CONFIG_RANGE INTERFACE_RANGE LUN_RANGE POWER_RANGE EXPRESSION HUGE CRC_MISSING CRC_RANGE; do
  cp "${usb_storage_config}" "${TMP_DIR}/usb-diagnostic-invalid.config"
  replacement=""
  case "${variant}" in
    NO_SESSION) setting=SESSION; replacement=n ;;
    HUB) setting=SELFTEST; printf '\nCONFIG_RASPI4B_XHCI_HUB_SELFTEST=y\n' >>"${TMP_DIR}/usb-diagnostic-invalid.config"; replacement=y ;;
    MISSING) setting=PRODUCT ;;
    ROOT_RANGE) setting=ROOT_PORT; replacement=6 ;;
    HUB_RANGE) setting=HUB_PORT; replacement=5 ;;
    VID_ZERO) setting=VENDOR; replacement=0 ;;
    PID_RANGE) setting=PRODUCT; replacement=65536 ;;
    CONFIG_RANGE) setting=CONFIGURATION_INDEX; replacement=256 ;;
    INTERFACE_RANGE) setting=INTERFACE; replacement=256 ;;
    LUN_RANGE) setting=LUN; replacement=16 ;;
    POWER_RANGE) setting=POWER_MA; replacement=501 ;;
    EXPRESSION) setting=POWER_MA; replacement='1+1' ;;
    HUGE) setting=POWER_MA; replacement=184467440737095516160 ;;
    CRC_MISSING) setting=LAST_CRC ;;
    CRC_RANGE) setting=LAST_CRC; replacement=4294967296 ;;
  esac
  sed -i "/^CONFIG_RASPI4B_USB_STORAGE_${setting}=/d" "${TMP_DIR}/usb-diagnostic-invalid.config"
  if [[ -n "${replacement}" ]]; then
    printf '\nCONFIG_RASPI4B_USB_STORAGE_%s=%s\n' "${setting}" "${replacement}" >>"${TMP_DIR}/usb-diagnostic-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/usb-diagnostic-invalid-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/usb-diagnostic-invalid.config" \
       >"${TMP_DIR}/usb-diagnostic-invalid.log" 2>&1 ||
     ! grep -Eq 'USB storage diagnostic|USB storage CRC' "${TMP_DIR}/usb-diagnostic-invalid.log"; then
    printf 'Invalid storage diagnostic CMake configuration accepted: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/usb-diagnostic-invalid.log" >&2; exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --el2-test \
  >"${TMP_DIR}/el2.log" 2>&1
el2_config="${TEST_ROOT}/_build/raspi4b-cli-el2-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_EL2_SELFTEST=y' "${el2_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_EL2_SELFTEST=y' "${qemu_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_EL2_AMO_SELFTEST=y' "${el2_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --el2-test \
     >"${TMP_DIR}/el2-qemu.log" 2>&1; then
  printf 'EL2 diagnostic configuration was not isolated to hardware.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --el2-amo-test \
  >"${TMP_DIR}/el2-amo.log" 2>&1
el2_amo_config="${TEST_ROOT}/_build/raspi4b-cli-el2-test-amo/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_EL2_SELFTEST=y' "${el2_amo_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_EL2_AMO_SELFTEST=y' "${el2_amo_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --el2-amo-test \
     >"${TMP_DIR}/el2-amo-qemu.log" 2>&1; then
  printf 'EL2 AMO diagnostic configuration was not isolated to hardware.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/el2-amo-alone.config"
printf '\nCONFIG_RASPI4B_EL2_AMO_SELFTEST=y\n' >>"${TMP_DIR}/el2-amo-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/el2-amo-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/el2-amo-alone.config" \
     >"${TMP_DIR}/el2-amo-alone.log" 2>&1 ||
   ! grep -Fq 'EL2 AMO diagnostic requires the EL2 diagnostic' "${TMP_DIR}/el2-amo-alone.log"; then
  printf 'EL2 AMO diagnostic without EL2 state capture was not rejected.\n' >&2
  cat "${TMP_DIR}/el2-amo-alone.log" >&2
  exit 1
fi

for variant in SMP QEMU EL3 NONFLAT; do
  sed -e '/^CONFIG_ARCH_ARM64_EXCEPTION_LEVEL=/d' -e '/^CONFIG_BUILD_FLAT=/d' \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" >"${TMP_DIR}/el2-invalid.config"
  printf '\nCONFIG_RASPI4B_EL2_SELFTEST=y\n' >>"${TMP_DIR}/el2-invalid.config"
  case "${variant}" in
    SMP) printf 'CONFIG_SMP=y\n' >>"${TMP_DIR}/el2-invalid.config" ;;
    QEMU) printf 'CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' >>"${TMP_DIR}/el2-invalid.config" ;;
  esac
  if [[ "${variant}" == EL3 ]]; then
    printf 'CONFIG_ARCH_ARM64_EXCEPTION_LEVEL=3\n' >>"${TMP_DIR}/el2-invalid.config"
  else
    printf 'CONFIG_ARCH_ARM64_EXCEPTION_LEVEL=1\n' >>"${TMP_DIR}/el2-invalid.config"
  fi
  if [[ "${variant}" != NONFLAT ]]; then
    printf 'CONFIG_BUILD_FLAT=y\n' >>"${TMP_DIR}/el2-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/el2-invalid-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/el2-invalid.config" \
       >"${TMP_DIR}/el2-invalid.log" 2>&1 ||
     ! grep -Fq 'EL2 diagnostic requires single-core real-hardware flat build running at EL1' \
       "${TMP_DIR}/el2-invalid.log"; then
    printf 'Unsupported EL2 diagnostic configuration was not rejected: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/el2-invalid.log" >&2
    exit 1
  fi
  sed 's/CONFIG_RASPI4B_EL2_SELFTEST/CONFIG_RASPI4B_EXCEPTION_SELFTEST/' \
    "${TMP_DIR}/el2-invalid.config" >"${TMP_DIR}/exception-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/exception-invalid-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/exception-invalid.config" \
       >"${TMP_DIR}/exception-invalid.log" 2>&1 ||
     ! grep -Fq 'Exception diagnostic requires single-core real-hardware flat build running' \
       "${TMP_DIR}/exception-invalid.log"; then
    printf 'Unsupported exception diagnostic configuration was not rejected: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/exception-invalid.log" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --exception-test \
  >"${TMP_DIR}/exception.log" 2>&1
exception_config="${TEST_ROOT}/_build/raspi4b-cli-exception-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_EXCEPTION_SELFTEST=y' "${exception_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_EXCEPTION_SELFTEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --exception-test \
     >"${TMP_DIR}/exception-qemu.log" 2>&1; then
  printf 'Exception diagnostic configuration was not isolated to hardware.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-phy-test \
  >"${TMP_DIR}/genet-phy.log" 2>&1
genet_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_SELFTEST=y' "${genet_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_SELFTEST=y' "${genet_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST=y' "${genet_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_MDIO=y' "${genet_config}" ||
   ! grep -Fxq 'CONFIG_MII_PHY_LINK=y' "${genet_config}" ||
   grep -Fxq 'CONFIG_BCMGENET_MDIO=y' "${qemu_config}"; then
  printf 'GENET PHY build did not isolate its common MDIO dependency.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-phy-restart-test \
  >"${TMP_DIR}/genet-restart.log" 2>&1
restart_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-restart/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST=y' "${restart_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_SELFTEST=y' "${restart_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-phy-restart-test \
     >"${TMP_DIR}/genet-restart-qemu.log" 2>&1; then
  printf 'GENET PHY restart was not isolated to its hardware diagnostic.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-phy-init-test \
  >"${TMP_DIR}/genet-init.log" 2>&1
genet_init_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-init/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_INIT_SELFTEST=y' "${genet_init_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_SELFTEST=y' "${genet_init_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST=y' "${genet_init_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_INIT_SELFTEST=y' "${genet_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-phy-init-test \
     >"${TMP_DIR}/genet-init-qemu.log" 2>&1; then
  printf 'GENET PHY initialization was not isolated to its hardware diagnostic.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-mac-write-test \
  >"${TMP_DIR}/genet-mac.log" 2>&1
mac_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-mac-write/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_MAC_SELFTEST=y' "${mac_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_MAC=y' "${mac_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_MAC_SELFTEST=y' "${genet_config}" ||
   grep -Fxq 'CONFIG_BCMGENET_MAC=y' "${genet_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-mac-write-test \
     >"${TMP_DIR}/genet-mac-qemu.log" 2>&1; then
  printf 'GENET MAC write was not isolated to its hardware diagnostic.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-rgmii-test \
  >"${TMP_DIR}/genet-rgmii.log" 2>&1
rgmii_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-rgmii/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_RGMII_SELFTEST=y' "${rgmii_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_MAC=y' "${rgmii_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_RGMII_SELFTEST=y' "${genet_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_RGMII_SELFTEST=y' "${mac_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-rgmii-test \
     >"${TMP_DIR}/genet-rgmii-qemu.log" 2>&1; then
  printf 'GENET RGMII was not isolated to its hardware diagnostic.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-dma-stop-test \
  >"${TMP_DIR}/genet-dma-stop.log" 2>&1
dma_stop_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-dma-stop/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_DMA_STOP_SELFTEST=y' "${dma_stop_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_DMA=y' "${dma_stop_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_DMA_STOP_SELFTEST=y' "${genet_config}" ||
   grep -Fxq 'CONFIG_BCMGENET_DMA=y' "${genet_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-dma-stop-test \
     >"${TMP_DIR}/genet-dma-stop-qemu.log" 2>&1; then
  printf 'GENET DMA stop was not isolated to its hardware diagnostic.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-dma-loopback-test \
  >"${TMP_DIR}/genet-dma-loopback.log" 2>&1
dma_loopback_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-loopback/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST=y' "${dma_loopback_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_SELFTEST=y' "${dma_loopback_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_DMA=y' "${dma_loopback_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_MAC=y' "${dma_loopback_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST=y' "${genet_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST=y' "${dma_stop_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST=y' "${mac_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-dma-loopback-test \
     >"${TMP_DIR}/genet-dma-loopback-qemu.log" 2>&1; then
  printf 'GENET DMA loopback was not isolated to its hardware diagnostic.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-physical-test \
  >"${TMP_DIR}/genet-physical.log" 2>&1
physical_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-physical/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST=y' "${physical_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHY_SELFTEST=y' "${physical_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_DMA=y' "${physical_config}" ||
   ! grep -Fxq 'CONFIG_BCMGENET_MAC=y' "${physical_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST=y' "${genet_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST=y' "${dma_loopback_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-physical-test \
     >"${TMP_DIR}/genet-physical-qemu.log" 2>&1; then
  printf 'GENET physical diagnostic was not isolated to its hardware diagnostic.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-irq-test \
  >"${TMP_DIR}/genet-irq.log" 2>&1
genet_irq_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-physical-irq-pm/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_IRQ_SELFTEST=y' "${genet_irq_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST=y' "${genet_irq_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_PM=y' "${genet_irq_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT_DEV=y' "${genet_irq_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_GENET_IRQ_SELFTEST=y' "${physical_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-irq-test \
     >"${TMP_DIR}/genet-irq-qemu.log" 2>&1; then
  printf 'GENET IRQ diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --uart-irq-test \
  >"${TMP_DIR}/uart-hardware.log" 2>&1
uart_hardware_config="${TEST_ROOT}/_build/raspi4b-cli-uart-irq-test-pm/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_UART_IRQ_RX=y' "${uart_hardware_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_UART_IRQ_SELFTEST=y' "${uart_hardware_config}" ||
   ! grep -Fxq 'CONFIG_PL011_RX=y' "${uart_hardware_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT_DEV=y' "${uart_hardware_config}" ||
   grep -Fq 'CONFIG_RASPI4B_QEMU_UART_IRQ_RX=y' "${uart_hardware_config}" ||
   grep -Fq 'CONFIG_PL011_RX=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --uart-irq-test \
     >"${TMP_DIR}/uart-hardware-qemu.log" 2>&1; then
  printf 'Hardware UART IRQ diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/edid-cli-alone.config"
printf '\nCONFIG_RASPI4B_EDID_CLI=y\n' >>"${TMP_DIR}/edid-cli-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/edid-cli-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/edid-cli-alone.config" \
     >"${TMP_DIR}/edid-cli-alone.log" 2>&1 ||
   ! grep -Fq 'Pi 4B EDID shell command requires RASPI4B_EDID' \
     "${TMP_DIR}/edid-cli-alone.log"; then
  printf 'Pi 4B EDID shell command without EDID core was not rejected.\n' >&2
  cat "${TMP_DIR}/edid-cli-alone.log" >&2; exit 1
fi

for missing in DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/uart-resources-missing.config"
  printf '\nCONFIG_RASPI4B_UART_RESOURCES=y\n' \
    >>"${TMP_DIR}/uart-resources-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/uart-resources-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/uart-resources-missing.config" \
       >"${TMP_DIR}/uart-resources-missing.log" 2>&1 ||
     ! grep -Fq 'UART2..5 resource validation requires' \
       "${TMP_DIR}/uart-resources-missing.log"; then
    printf 'UART resource validation missing %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/uart-resources-missing.log" >&2; exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/genet-irq-alone.config"
printf '\nCONFIG_RASPI4B_GENET_IRQ_SELFTEST=y\n' \
  >>"${TMP_DIR}/genet-irq-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/genet-irq-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/genet-irq-alone.config" \
     >"${TMP_DIR}/genet-irq-alone.log" 2>&1 ||
   ! grep -Fq 'GENET IRQ diagnostic requires physical diagnostic and PM watchdog device' \
     "${TMP_DIR}/genet-irq-alone.log"; then
  printf 'Incomplete GENET IRQ diagnostic configuration was not rejected.\n' >&2
  cat "${TMP_DIR}/genet-irq-alone.log" >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-net-test \
  >"${TMP_DIR}/genet-net.log" 2>&1
genet_net_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-pm-net-test-genet/seen.config"
for line in CONFIG_RASPI4B_GENET_NET_SELFTEST=y CONFIG_BCMGENET_NETDEV=y \
  CONFIG_BCMGENET_DMA=y CONFIG_BCMGENET_MAC=y CONFIG_NET_ARP_SEND=y \
  CONFIG_NET_IPV4_CHECKSUMS=y CONFIG_NET_UDP_CHECKSUMS=y \
  CONFIG_IOB_NBUFFERS=64 CONFIG_NET_RECV_BUFSIZE=8192 \
  CONFIG_NET_ETH_PKTSIZE=1514 CONFIG_BCM2835_PM_WDT_DEV=y; do
  if ! grep -Fxq "${line}" "${genet_net_config}"; then
    printf 'GENET network diagnostic configuration missing: %s\n' "${line}" >&2
    exit 1
  fi
done
if grep -Fq 'CONFIG_BCMGENET_NETDEV=y' "${genet_config}" ||
   grep -Fq 'CONFIG_BCMGENET_NETDEV=y' "${genet_irq_config}" ||
   grep -Fq 'CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST=y' "${genet_net_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-net-test \
     >"${TMP_DIR}/genet-net-qemu.log" 2>&1; then
  printf 'GENET network diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi
for option in --genet-irq-test --genet-dma-loopback-test --genet-mac-write-test \
  --genet-rgmii-test --genet-dma-stop-test --genet-phy-init-test \
  --genet-phy-restart-test --loopback-test; do
  if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-net-test "${option}" \
       >"${TMP_DIR}/genet-net-conflict.log" 2>&1; then
    printf 'GENET controller ownership conflict was accepted: %s\n' "${option}" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --genet-net-100m-test \
  >"${TMP_DIR}/genet-net-100m.log" 2>&1
genet_100m_config="${TEST_ROOT}/_build/raspi4b-cli-genet-test-phy-pm-net-test-genet-100m/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_GENET_NET_100M_SELFTEST=y' "${genet_100m_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_GENET_NET_SELFTEST=y' "${genet_100m_config}" ||
   grep -Fq 'CONFIG_RASPI4B_GENET_NET_100M_SELFTEST=y' "${genet_net_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --genet-net-100m-test \
     >"${TMP_DIR}/genet-net-100m-qemu.log" 2>&1; then
  printf 'GENET 100M diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

for entry in 'BCMGENET_NETDEV' 'RASPI4B_GENET_NET_SELFTEST'; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/genet-net-alone.config"
  printf '\nCONFIG_%s=y\n' "${entry}" >>"${TMP_DIR}/genet-net-alone.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/genet-net-alone-${entry}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/genet-net-alone.config" \
       >"${TMP_DIR}/genet-net-alone.log" 2>&1 ||
     ! grep -Eq 'BCMGENET_NETDEV requires|GENET network diagnostic requires' \
       "${TMP_DIR}/genet-net-alone.log"; then
    printf 'Incomplete GENET network configuration was not rejected: %s\n' "${entry}" >&2
    cat "${TMP_DIR}/genet-net-alone.log" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --thermal-test \
  >"${TMP_DIR}/thermal.log" 2>&1
thermal_config="${TEST_ROOT}/_build/raspi4b-cli-thermal-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_THERMAL_SELFTEST=y' "${thermal_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_THERMAL=y' "${thermal_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_THERMAL=y' "${thermal_config}" ||
   grep -Fxq 'CONFIG_BCM2711_THERMAL=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --thermal-test \
     >"${TMP_DIR}/thermal-qemu.log" 2>&1; then
  printf 'Thermal diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --thermal \
  >"${TMP_DIR}/thermal-device.log" 2>&1
thermal_device_config="${TEST_ROOT}/_build/raspi4b-cli-thermal/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_THERMAL=y' "${thermal_device_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_THERMAL=y' "${thermal_device_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_THERMAL_SELFTEST=y' "${thermal_device_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --thermal \
     >"${TMP_DIR}/thermal-device-qemu.log" 2>&1; then
  printf 'Thermal device build was not isolated from its self-test or QEMU.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --firmware-test \
  >"${TMP_DIR}/firmware.log" 2>&1
firmware_config="${TEST_ROOT}/_build/raspi4b-cli-firmware-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_FIRMWARE=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_FIRMWARE_SELFTEST=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_MAILBOX=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_FIRMWARE_GPIO=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_GPIO_LED=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_REGULATOR_GPIO=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_FIRMWARE_CLOCK=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_FIRMWARE_RESET=y' "${firmware_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_CPRMAN=y' "${firmware_config}" ||
   grep -Fxq 'CONFIG_BCM2835_MAILBOX=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --firmware-test \
     >"${TMP_DIR}/firmware-qemu.log" 2>&1; then
  printf 'Firmware diagnostic configuration was not isolated to hardware builds.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --firmware \
  >"${TMP_DIR}/firmware-device.log" 2>&1
firmware_device_config="${TEST_ROOT}/_build/raspi4b-cli-firmware/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_FIRMWARE=y' "${firmware_device_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_FIRMWARE_SELFTEST=y' "${firmware_device_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --firmware \
     >"${TMP_DIR}/firmware-device-qemu.log" 2>&1; then
  printf 'Firmware discovery build was not isolated from its self-test or QEMU.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/firmware-alone.config"
printf '\nCONFIG_RASPI4B_FIRMWARE_SELFTEST=y\n' >>"${TMP_DIR}/firmware-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/firmware-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/firmware-alone.config" \
     >"${TMP_DIR}/firmware-alone.log" 2>&1 ||
   ! grep -Fq 'Firmware self-test requires RASPI4B_FIRMWARE' \
     "${TMP_DIR}/firmware-alone.log"; then
  printf 'Firmware self-test without firmware discovery was not rejected.\n' >&2
  cat "${TMP_DIR}/firmware-alone.log" >&2
  exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/led-control-alone.config"
printf '\nCONFIG_RASPI4B_LED_CONTROL=y\n' >>"${TMP_DIR}/led-control-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/led-control-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/led-control-alone.config" \
     >"${TMP_DIR}/led-control-alone.log" 2>&1 ||
   ! grep -Fq 'LED control requires RASPI4B_FIRMWARE' \
     "${TMP_DIR}/led-control-alone.log"; then
  printf 'LED control without firmware discovery was not rejected.\n' >&2
  cat "${TMP_DIR}/led-control-alone.log" >&2
  exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/led-cli-alone.config"
printf '\nCONFIG_RASPI4B_LED_CLI=y\n' >>"${TMP_DIR}/led-cli-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/led-cli-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/led-cli-alone.config" \
     >"${TMP_DIR}/led-cli-alone.log" 2>&1 ||
   ! grep -Fq 'LED shell command requires RASPI4B_LED_CONTROL' \
     "${TMP_DIR}/led-cli-alone.log"; then
  printf 'LED shell command without LED control was not rejected.\n' >&2
  cat "${TMP_DIR}/led-cli-alone.log" >&2
  exit 1
fi

for missing in DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/otp-resources-missing.config"
  printf '\nCONFIG_RASPI4B_OTP_RESOURCES=y\n' \
    >>"${TMP_DIR}/otp-resources-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/otp-resources-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/otp-resources-missing.config" \
       >"${TMP_DIR}/otp-resources-missing.log" 2>&1 ||
     ! grep -Fq 'OTP resource validation requires' \
       "${TMP_DIR}/otp-resources-missing.log"; then
    printf 'OTP resource validation missing dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/otp-resources-missing.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/gpio-irq-base.config"
printf '\nCONFIG_BCM2711_GPIO_IRQ=y\nCONFIG_RASPI4B_GPIO_IRQ_RESOURCES=y\n' \
  >>"${TMP_DIR}/gpio-irq-base.config"
for missing in ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${TMP_DIR}/gpio-irq-base.config" "${TMP_DIR}/gpio-irq-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/gpio-irq-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/gpio-irq-base.config" \
      >"${TMP_DIR}/gpio-irq-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/gpio-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/gpio-irq-invalid.config" \
       >"${TMP_DIR}/gpio-irq-invalid.log" 2>&1 ||
     ! grep -Fq 'BCM2711_GPIO_IRQ requires' \
       "${TMP_DIR}/gpio-irq-invalid.log"; then
    printf 'GPIO IRQ invalid dependency/config %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/gpio-irq-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/gpio-irq-base.config" "${TMP_DIR}/gpio-irq-lifecycle.config"
printf '\nCONFIG_RASPI4B_GPIO_IRQ=y\n' >>"${TMP_DIR}/gpio-irq-lifecycle.config"
for missing in RASPI4B_GPIO_IRQ_RESOURCES BCM2711_GPIO_IRQ ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${TMP_DIR}/gpio-irq-lifecycle.config" "${TMP_DIR}/gpio-irq-lifecycle-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/gpio-irq-lifecycle-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/gpio-irq-lifecycle.config" \
      >"${TMP_DIR}/gpio-irq-lifecycle-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/gpio-irq-lifecycle-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/gpio-irq-lifecycle-invalid.config" \
       >"${TMP_DIR}/gpio-irq-lifecycle-invalid.log" 2>&1 ||
     ! grep -Fq 'GPIO IRQ lifecycle requires' \
       "${TMP_DIR}/gpio-irq-lifecycle-invalid.log"; then
    printf 'GPIO IRQ lifecycle invalid dependency/config %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/gpio-irq-lifecycle-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/otp-runtime-base.config"
printf '\nCONFIG_RASPI4B_OTP_RESOURCES=y\nCONFIG_RPI_OTP=y\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_RASPI4B_OTP=y\n' \
  >>"${TMP_DIR}/otp-runtime-base.config"
for missing in RASPI4B_OTP_RESOURCES RPI_OTP BCM2835_MAILBOX BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/otp-runtime-base.config" "${TMP_DIR}/otp-runtime-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/otp-runtime-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/otp-runtime-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/otp-runtime-base.config" \
      >"${TMP_DIR}/otp-runtime-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/otp-runtime-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/otp-runtime-invalid.config" \
       >"${TMP_DIR}/otp-runtime-invalid.log" 2>&1 ||
     ! grep -Fq 'OTP runtime requires' \
       "${TMP_DIR}/otp-runtime-invalid.log"; then
    printf 'OTP runtime invalid dependency/config %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/otp-runtime-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/otp-cli-alone.config"
printf '\nCONFIG_RASPI4B_OTP_CLI=y\n' >>"${TMP_DIR}/otp-cli-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/otp-cli-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/otp-cli-alone.config" \
     >"${TMP_DIR}/otp-cli-alone.log" 2>&1 ||
   ! grep -Fq 'OTP shell command requires RASPI4B_OTP' \
     "${TMP_DIR}/otp-cli-alone.log"; then
  printf 'OTP shell command without OTP runtime was not rejected.\n' >&2
  cat "${TMP_DIR}/otp-cli-alone.log" >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --dma-test \
  >"${TMP_DIR}/dma.log" 2>&1
dma_config="${TEST_ROOT}/_build/raspi4b-cli-dma-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_DMA=y' "${dma_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_DMA_SELFTEST=y' "${dma_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_DMA=y' "${dma_config}" ||
   grep -Fxq 'CONFIG_BCM2835_DMA=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --dma-test \
     >"${TMP_DIR}/dma-qemu.log" 2>&1; then
  printf 'DMA diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/dma-alone.config"
printf '\nCONFIG_RASPI4B_DMA_SELFTEST=y\n' >>"${TMP_DIR}/dma-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/dma-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/dma-alone.config" \
     >"${TMP_DIR}/dma-alone.log" 2>&1 ||
   ! grep -Fq 'DMA self-test requires RASPI4B_DMA' "${TMP_DIR}/dma-alone.log"; then
  printf 'DMA self-test without DMA discovery was not rejected.\n' >&2
  cat "${TMP_DIR}/dma-alone.log" >&2
  exit 1
fi
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --dma-irq-test \
  >"${TMP_DIR}/dma-irq.log" 2>&1
dma_irq_config="${TEST_ROOT}/_build/raspi4b-cli-dma-test-pm/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_DMA_IRQ_SELFTEST=y' "${dma_irq_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_DMA_SELFTEST=y' "${dma_irq_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT_DEV=y' "${dma_irq_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_DMA_IRQ_SELFTEST=y' "${dma_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --dma-irq-test \
     >"${TMP_DIR}/dma-irq-qemu.log" 2>&1; then
  printf 'DMA IRQ diagnostic was not isolated.\n' >&2
  exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/dma-irq-alone.config"
printf '\nCONFIG_RASPI4B_DMA=y\nCONFIG_BCM2835_DMA=y\nCONFIG_RASPI4B_DMA_IRQ_SELFTEST=y\n' \
  >>"${TMP_DIR}/dma-irq-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/dma-irq-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/dma-irq-alone.config" \
     >"${TMP_DIR}/dma-irq-alone.log" 2>&1 ||
   ! grep -Fq 'DMA IRQ self-test requires DMA self-test, PM watchdog and interrupts' "${TMP_DIR}/dma-irq-alone.log"; then
  printf 'DMA IRQ self-test without DMA self-test was not rejected.\n' >&2
  cat "${TMP_DIR}/dma-irq-alone.log" >&2
  exit 1
fi
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --dma-shared-irq-test \
  >"${TMP_DIR}/dma-shared-irq.log" 2>&1
dma_shared_config="${TEST_ROOT}/_build/raspi4b-cli-dma-test-shared-pm/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST=y' "${dma_shared_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_DMA_IRQ_SELFTEST=y' "${dma_shared_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST=y' "${dma_irq_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST=y' "${dma_shared_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --dma-shared-irq-test \
     >"${TMP_DIR}/dma-shared-irq-qemu.log" 2>&1; then
  printf 'DMA shared IRQ diagnostic was not isolated.\n' >&2
  exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/dma-shared-alone.config"
printf '\nCONFIG_RASPI4B_DMA=y\nCONFIG_BCM2835_DMA=y\nCONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST=y\n' \
  >>"${TMP_DIR}/dma-shared-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/dma-shared-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/dma-shared-alone.config" \
     >"${TMP_DIR}/dma-shared-alone.log" 2>&1 ||
   ! grep -Fq 'DMA shared IRQ self-test requires DMA IRQ self-test' "${TMP_DIR}/dma-shared-alone.log"; then
  printf 'DMA shared IRQ self-test without DMA IRQ self-test was not rejected.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --pm-test \
  >"${TMP_DIR}/pm.log" 2>&1
pm_config="${TEST_ROOT}/_build/raspi4b-cli-pm-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PM=y' "${pm_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_PM_SELFTEST=y' "${pm_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT=y' "${pm_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT_DEV=y' "${pm_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT_GUARD=y' "${pm_config}" ||
   ! grep -Fxq 'CONFIG_RASPI_FIRMWARE_POWER=y' "${pm_config}" ||
   grep -Fxq 'CONFIG_BCM2835_PM_WDT=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --pm-test \
     >"${TMP_DIR}/pm-qemu.log" 2>&1; then
  printf 'PM diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

for variant in NO_BASE SMP NONFLAT NO_ARM64; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/guard-invalid.config"
  printf '\nCONFIG_BCM2835_PM_WDT=y\nCONFIG_BCM2835_PM_WDT_GUARD=y\n' \
    >>"${TMP_DIR}/guard-invalid.config"
  case "${variant}" in
    NO_BASE) setting=BCM2835_PM_WDT; value=n ;;
    SMP) setting=SMP; value=y ;;
    NONFLAT) setting=BUILD_FLAT; value=n ;;
    NO_ARM64) setting=ARCH_ARM64; value=n ;;
  esac
  expected='BCM2835_PM_WDT_GUARD requires'
  if [[ "${variant}" == NO_ARM64 ]]; then expected='BCM2835_PM_WDT requires ARM64'; fi
  sed -i "/^CONFIG_${setting}=/d" "${TMP_DIR}/guard-invalid.config"
  printf 'CONFIG_%s=%s\n' "${setting}" "${value}" >>"${TMP_DIR}/guard-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/guard-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/guard-invalid.config" \
       >"${TMP_DIR}/guard-invalid.log" 2>&1 ||
     ! grep -Fq "${expected}" "${TMP_DIR}/guard-invalid.log"; then
    printf 'PM coordinator invalid configuration accepted: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/guard-invalid.log" >&2
    exit 1
  fi
done

for variant in device pcie; do
  if [[ "${variant}" == device ]]; then source_config="${pm_config}"
  else source_config="${pcie_bringup_config}"; fi
  sed '/^CONFIG_BCM2835_PM_WDT_GUARD=y$/d' "${source_config}" \
    >"${TMP_DIR}/guard-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/guard-missing-${variant}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/guard-missing.config" \
       >"${TMP_DIR}/guard-missing.log" 2>&1 ||
     ! grep -Eq 'BCM2835_PM_WDT_DEV requires|PCIe bring-up diagnostic requires' \
       "${TMP_DIR}/guard-missing.log"; then
    printf 'Missing PM coordinator accepted: %s\n' "${variant}" >&2
    cat "${TMP_DIR}/guard-missing.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/pm-alone.config"
printf '\nCONFIG_RASPI4B_PM_SELFTEST=y\n' >>"${TMP_DIR}/pm-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pm-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/pm-alone.config" \
     >"${TMP_DIR}/pm-alone.log" 2>&1 ||
   ! grep -Fq 'PM self-test requires RASPI4B_PM' "${TMP_DIR}/pm-alone.log"; then
  printf 'PM self-test without PM discovery was not rejected.\n' >&2
  cat "${TMP_DIR}/pm-alone.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pm-power-session-alone.config"
printf '\nCONFIG_RASPI4B_PM_POWER_SESSION=y\n' \
  >>"${TMP_DIR}/pm-power-session-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pm-power-session-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pm-power-session-alone.config" \
     >"${TMP_DIR}/pm-power-session-alone.log" 2>&1 ||
   ! grep -Fq 'PM power session requires RASPI4B_PM' \
     "${TMP_DIR}/pm-power-session-alone.log"; then
  printf 'PM power session without PM was not rejected.\n' >&2
  cat "${TMP_DIR}/pm-power-session-alone.log" >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --watchdog-test \
  >"${TMP_DIR}/watchdog.log" 2>&1
watchdog_config="${TEST_ROOT}/_build/raspi4b-cli-pm-test-watchdog/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_PM_SELFTEST=y' "${watchdog_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_WATCHDOG_SELFTEST=y' "${watchdog_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_WATCHDOG_RESET_SELFTEST=y' "${watchdog_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_WATCHDOG_SELFTEST=y' "${pm_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --watchdog-test \
     >"${TMP_DIR}/watchdog-qemu.log" 2>&1; then
  printf 'Watchdog diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --watchdog-reset-test \
  >"${TMP_DIR}/watchdog-reset.log" 2>&1
watchdog_reset_config="${TEST_ROOT}/_build/raspi4b-cli-pm-test-watchdog-reset/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_WATCHDOG_SELFTEST=y' "${watchdog_reset_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_WATCHDOG_RESET_SELFTEST=y' "${watchdog_reset_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --watchdog-reset-test \
     >"${TMP_DIR}/watchdog-reset-qemu.log" 2>&1; then
  printf 'Watchdog reset diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/watchdog-alone.config"
printf '\nCONFIG_RASPI4B_WATCHDOG_SELFTEST=y\n' >>"${TMP_DIR}/watchdog-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/watchdog-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/watchdog-alone.config" \
     >"${TMP_DIR}/watchdog-alone.log" 2>&1 ||
   ! grep -Fq 'Watchdog self-test requires RASPI4B_PM_SELFTEST' \
     "${TMP_DIR}/watchdog-alone.log"; then
  printf 'Watchdog self-test without PM self-test was not rejected.\n' >&2
  cat "${TMP_DIR}/watchdog-alone.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/watchdog-reset-alone.config"
printf '\nCONFIG_RASPI4B_WATCHDOG_RESET_SELFTEST=y\n' \
  >>"${TMP_DIR}/watchdog-reset-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/watchdog-reset-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/watchdog-reset-alone.config" \
     >"${TMP_DIR}/watchdog-reset-alone.log" 2>&1 ||
   ! grep -Fq 'Watchdog reset self-test requires RASPI4B_WATCHDOG_SELFTEST' \
     "${TMP_DIR}/watchdog-reset-alone.log"; then
  printf 'Watchdog reset diagnostic without watchdog self-test was not rejected.\n' >&2
  cat "${TMP_DIR}/watchdog-reset-alone.log" >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --sdio-test \
  >"${TMP_DIR}/sdio.log" 2>&1
sdio_config="${TEST_ROOT}/_build/raspi4b-cli-sdio-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SDIO=y' "${sdio_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SDIO_SELFTEST=y' "${sdio_config}" ||
   ! grep -Fxq 'CONFIG_SDHCI_SDIO=y' "${sdio_config}" ||
   ! grep -Fxq 'CONFIG_BCM2711_CPRMAN=y' "${sdio_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SDIO_CMD53_SELFTEST=y' "${sdio_config}" ||
   grep -Fxq 'CONFIG_SDHCI_SDIO=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sdio-test \
     >"${TMP_DIR}/sdio-qemu.log" 2>&1; then
  printf 'SDIO diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --sdio-cmd53-test \
  >"${TMP_DIR}/sdio-cmd53.log" 2>&1
sdio_cmd53_config="${TEST_ROOT}/_build/raspi4b-cli-sdio-cmd53-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SDIO=y' "${sdio_cmd53_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SDIO_SELFTEST=y' "${sdio_cmd53_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SDIO_CMD53_SELFTEST=y' "${sdio_cmd53_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SDIO_CMD53_SELFTEST=y' "${sdio_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sdio-cmd53-test \
     >"${TMP_DIR}/sdio-cmd53-qemu.log" 2>&1; then
  printf 'SDIO CMD53 diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --sdio-data-test \
  >"${TMP_DIR}/sdio-data.log" 2>&1
sdio_data_config="${TEST_ROOT}/_build/raspi4b-cli-sdio-data-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SDIO_CMD53_SELFTEST=y' "${sdio_data_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SDIO_DATA_SELFTEST=y' "${sdio_data_config}" ||
   ! grep -Fxq 'CONFIG_SDHCI_SDIO=y' "${sdio_data_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SDIO_DATA_SELFTEST=y' "${sdio_cmd53_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sdio-data-test \
     >"${TMP_DIR}/sdio-data-qemu.log" 2>&1; then
  printf 'SDIO data diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --sdio-irq-test \
  >"${TMP_DIR}/sdio-irq.log" 2>&1
sdio_irq_config="${TEST_ROOT}/_build/raspi4b-cli-pm-sdio-irq-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SDIO_IRQ_SELFTEST=y' "${sdio_irq_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SDIO_DATA_SELFTEST=y' "${sdio_irq_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_PM=y' "${sdio_irq_config}" ||
   ! grep -Fxq 'CONFIG_BCM2835_PM_WDT_DEV=y' "${sdio_irq_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SDIO_IRQ_SELFTEST=y' "${sdio_data_config}" ||
   [[ "$(grep -c '^CONFIG_BCM2835_MAILBOX=' "${sdio_irq_config}")" != 1 ]] ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sdio-irq-test \
     >"${TMP_DIR}/sdio-irq-qemu.log" 2>&1; then
  printf 'SDIO IRQ diagnostic was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --sdio-irq-test --sd-dma-test \
  >"${TMP_DIR}/sdio-irq-shared.log" 2>&1
sdio_shared_config="${TEST_ROOT}/_build/raspi4b-cli-pm-sdio-irq-test-sd-readonly-sd-dma-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SDIO_IRQ_SELFTEST=y' "${sdio_shared_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SD_DMA_SELFTEST=y' "${sdio_shared_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SD_DMA=y' "${sdio_shared_config}"; then
  printf 'SDIO and SD DMA shared IRQ configuration is incomplete.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-bus-test --sd-dma-test \
  >"${TMP_DIR}/wifi-bus.log" 2>&1
wifi_bus_config="${TEST_ROOT}/_build/raspi4b-cli-pm-wifi-bus-test-sd-readonly-sd-dma-test/seen.config"
for line in CONFIG_RASPI4B_WIFI_BUS_SELFTEST=y CONFIG_BCMF_SDIO_BUS=y \
  CONFIG_RASPI4B_SDIO_IRQ_SELFTEST=y CONFIG_RASPI4B_SDIO_DATA_SELFTEST=y \
  CONFIG_BCM2835_PM_WDT_DEV=y CONFIG_RASPI4B_SD_DMA=y; do
  if ! grep -Fxq "${line}" "${wifi_bus_config}"; then
    printf 'Wi-Fi bus diagnostic dependency missing: %s\n' "${line}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_BCMF_SDIO_BUS=y' "${sdio_irq_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --wifi-bus-test \
     >"${TMP_DIR}/wifi-bus-qemu.log" 2>&1; then
  printf 'Wi-Fi bus diagnostic was not isolated to its hardware build.\n' >&2
  exit 1
fi
for missing in RASPI4B_SDIO_IRQ_SELFTEST BCMF_SDIO_BUS; do
  sed "/^CONFIG_${missing}=y$/d" "${wifi_bus_config}" \
    >"${TMP_DIR}/wifi-bus-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-bus-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/wifi-bus-missing.config" \
       >"${TMP_DIR}/wifi-bus-missing.log" 2>&1 ||
     ! grep -Fq 'Wi-Fi bus self-test requires' "${TMP_DIR}/wifi-bus-missing.log"; then
    printf 'Wi-Fi bus missing dependency was not rejected: %s\n' "${missing}" >&2
    cat "${TMP_DIR}/wifi-bus-missing.log" >&2
    exit 1
  fi
done

mkdir -p "${TMP_DIR}/wifi-inputs"
printf '\230\361\076\270test firmware' >"${TMP_DIR}/wifi-inputs/fw.bin"
printf '# test notice\nboardtype=0x6e4\ndevid=0x43ab\nsromrev=11\n' \
  >"${TMP_DIR}/wifi-inputs/nvram.txt"
printf 'test clm' >"${TMP_DIR}/wifi-inputs/clm"
printf 'test license' >"${TMP_DIR}/wifi-inputs/license"
wifi_inputs=(--wifi-fw "${TMP_DIR}/wifi-inputs/fw.bin"
             --wifi-nvram "${TMP_DIR}/wifi-inputs/nvram.txt"
             --wifi-clm "${TMP_DIR}/wifi-inputs/clm"
             --wifi-license "${TMP_DIR}/wifi-inputs/license")
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-firmware-test --sd-dma-test \
  "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-firmware.log" 2>&1
wifi_fw_build="${TEST_ROOT}/_build/raspi4b-cli-pm-wifi-firmware-test-sd-readonly-sd-dma-test"
wifi_fw_config="${wifi_fw_build}/seen.config"
for line in CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST=y \
  CONFIG_BCMF43455_FIRMWARE=y CONFIG_RASPI4B_WIFI_BUS_SELFTEST=y \
  CONFIG_BCMF_SDIO_BUS=y CONFIG_RASPI4B_SDIO_IRQ_SELFTEST=y \
  CONFIG_BCM2835_PM_WDT_DEV=y CONFIG_RASPI4B_SD_DMA=y; do
  if ! grep -Fxq "${line}" "${wifi_fw_config}"; then
    printf 'Wi-Fi firmware diagnostic dependency missing: %s\n' "${line}" >&2
    exit 1
  fi
done
if ! grep -Fxq -- "-DSINXOS_WIFI_RESOURCE_SOURCE=${wifi_fw_build}/wifi-resources/resources.c" \
     "${wifi_fw_build}/seen.cmake-options" ||
   [[ ! -s "${wifi_fw_build}/wifi-resources/manifest.json" ]] ||
   ! cmp -s "${TMP_DIR}/wifi-inputs/fw.bin" \
     "${wifi_fw_build}/wifi-resources/firmware.bin" ||
   ! cmp -s "${TMP_DIR}/wifi-inputs/license" \
     "${wifi_fw_build}/wifi-resources/firmware-license.txt" ||
   grep -Fxq 'CONFIG_BCMF43455_FIRMWARE=y' "${wifi_bus_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --wifi-firmware-test \
     "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-firmware-qemu.log" 2>&1; then
  printf 'Wi-Fi external resources were not isolated to the hardware build.\n' >&2
  exit 1
fi
mkdir -p "${TMP_DIR}/bt-inputs"
printf '\001\374\000' >"${TMP_DIR}/bt-inputs/BCM4345C0.hcd"
printf 'BCM firmware version 2.16\nBlueZ project has permission from Broadcom Corporation.\nCypress license applies.\n' \
  >"${TMP_DIR}/bt-inputs/license.txt"
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --bt-firmware-test \
  --bt-hcd "${TMP_DIR}/bt-inputs/BCM4345C0.hcd" \
  --bt-license "${TMP_DIR}/bt-inputs/license.txt" \
  >"${TMP_DIR}/bt-firmware-test.log" 2>&1
bt_fw_build="${TEST_ROOT}/_build/raspi4b-cli-bt-firmware-test"
bt_fw_config="${bt_fw_build}/seen.config"
for line in CONFIG_RASPI4B_FIRMWARE=y CONFIG_RASPI4B_BT_FIRMWARE_TEST=y \
  CONFIG_RASPI4B_BT_FIRMWARE_RESOURCE=y CONFIG_RASPI4B_BT_HCI=y \
  CONFIG_HCI_FLOW_CONTROL=y CONFIG_HCI_ACL_TX=y \
  CONFIG_HCI_BCM_BRINGUP=y CONFIG_RASPI4B_PINCTRL=y \
  CONFIG_BCM2835_AUX_GATE=y CONFIG_BCM2835_AUX_UART=y \
  CONFIG_BCM2711_CPRMAN=y CONFIG_BCM2835_FIRMWARE_GPIO=y; do
  if ! grep -Fxq "${line}" "${bt_fw_config}"; then
    printf 'Bluetooth firmware diagnostic dependency missing: %s\n' "${line}" >&2
    exit 1
  fi
done
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --bt-cli \
  --bt-hcd "${TMP_DIR}/bt-inputs/BCM4345C0.hcd" \
  --bt-license "${TMP_DIR}/bt-inputs/license.txt" \
  >"${TMP_DIR}/bt-cli.log" 2>&1
bt_cli_build="${TEST_ROOT}/_build/raspi4b-cli-bt-cli"
bt_cli_config="${bt_cli_build}/seen.config"
for line in CONFIG_RASPI4B_BT_RUNTIME=y CONFIG_RASPI4B_BT_WORKER=y \
  CONFIG_RASPI4B_BT_CLI=y CONFIG_HCI_LE_SECURE_GATT_SESSION=y \
  CONFIG_HCI_LE_BOND_STORE=y CONFIG_HCI_LE_RECONNECT_CLIENT=y; do
  if ! grep -Fxq "${line}" "${bt_cli_config}"; then
    printf 'Bluetooth CLI dependency missing: %s\n' "${line}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_RASPI4B_BT_FIRMWARE_TEST=y' "${bt_cli_config}" ||
   [[ ! -s "${bt_cli_build}/bt-firmware-resources/manifest.json" ]] ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --bt-cli \
     --bt-hcd "${TMP_DIR}/bt-inputs/BCM4345C0.hcd" \
     --bt-license "${TMP_DIR}/bt-inputs/license.txt" \
     >"${TMP_DIR}/bt-cli-qemu.log" 2>&1 ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --bt-cli \
     >"${TMP_DIR}/bt-cli-no-input.log" 2>&1; then
  printf 'Bluetooth CLI profile was not isolated or did not require inputs.\n' >&2
  exit 1
fi
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --bt-firmware-test --bt-cli \
     --bt-hcd "${TMP_DIR}/bt-inputs/BCM4345C0.hcd" \
     --bt-license "${TMP_DIR}/bt-inputs/license.txt" \
     >"${TMP_DIR}/bt-cli-conflict.log" 2>&1; then
  printf 'Conflicting Bluetooth builds were not rejected.\n' >&2
  exit 1
fi
if ! grep -Fxq -- "-DSINXOS_BT_FIRMWARE_RESOURCE_SOURCE=${bt_fw_build}/bt-firmware-resources/resources.c" \
     "${bt_fw_build}/seen.cmake-options" ||
   [[ ! -s "${bt_fw_build}/bt-firmware-resources/manifest.json" ]] ||
   ! cmp -s "${TMP_DIR}/bt-inputs/BCM4345C0.hcd" \
     "${bt_fw_build}/bt-firmware-resources/hcd.bin" ||
   ! cmp -s "${TMP_DIR}/bt-inputs/license.txt" \
     "${bt_fw_build}/bt-firmware-resources/firmware-license.txt" ||
   grep -Fxq 'CONFIG_RASPI4B_BT_FIRMWARE_TEST=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --bt-firmware-test \
     --bt-hcd "${TMP_DIR}/bt-inputs/BCM4345C0.hcd" \
     --bt-license "${TMP_DIR}/bt-inputs/license.txt" \
     >"${TMP_DIR}/bt-firmware-qemu.log" 2>&1 ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --bt-firmware-test \
     >"${TMP_DIR}/bt-firmware-no-input.log" 2>&1; then
  printf 'Bluetooth firmware inputs/resources were not isolated or required.\n' >&2
  exit 1
fi
for missing in RASPI4B_WIFI_BUS_SELFTEST BCMF43455_FIRMWARE; do
  sed "/^CONFIG_${missing}=y$/d" "${wifi_fw_config}" \
    >"${TMP_DIR}/wifi-firmware-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-fw-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/wifi-firmware-missing.config" \
       "-DSINXOS_WIFI_RESOURCE_SOURCE=${wifi_fw_build}/wifi-resources/resources.c" \
       >"${TMP_DIR}/wifi-firmware-missing.log" 2>&1 ||
     ! grep -Fq 'Wi-Fi firmware self-test requires' \
       "${TMP_DIR}/wifi-firmware-missing.log"; then
    printf 'Wi-Fi firmware missing dependency was not rejected: %s\n' "${missing}" >&2
    cat "${TMP_DIR}/wifi-firmware-missing.log" >&2
    exit 1
  fi
done
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-fw-no-resources" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${wifi_fw_config}" \
     >"${TMP_DIR}/wifi-fw-no-resources.log" 2>&1 ||
   ! grep -Fq 'Wi-Fi firmware self-test requires' "${TMP_DIR}/wifi-fw-no-resources.log"; then
  printf 'Wi-Fi firmware without external resources was not rejected.\n' >&2
  exit 1
fi
if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-firmware-test \
     "${wifi_inputs[@]}" --wifi-fw "${TMP_DIR}/absent.bin" \
     >"${TMP_DIR}/wifi-fw-absent.log" 2>&1; then
  printf 'Missing Wi-Fi resource was not rejected.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-control-test --sd-dma-test \
  "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-control.log" 2>&1
wifi_control_build="${TEST_ROOT}/_build/raspi4b-cli-pm-wifi-control-test-sd-readonly-sd-dma-test"
wifi_control_config="${wifi_control_build}/seen.config"
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-control-irq-test --sd-dma-test \
  "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-control-irq.log" 2>&1
wifi_control_irq_build="${TEST_ROOT}/_build/raspi4b-cli-pm-wifi-control-irq-test-sd-readonly-sd-dma-test"
wifi_control_irq_config="${wifi_control_irq_build}/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST=y' "${wifi_control_irq_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST=y' "${wifi_control_build}/seen.config" ||
   ! grep -Fxq 'CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST=y' "${wifi_control_irq_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --wifi-control-irq-test \
     "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-control-irq-qemu.log" 2>&1; then
  printf 'Wi-Fi control IRQ diagnostic was not isolated.\n' >&2
  exit 1
fi
sed '/^CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST=y$/d' "${wifi_control_irq_config}" \
  >"${TMP_DIR}/wifi-control-irq-missing.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-control-irq-missing" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/wifi-control-irq-missing.config" \
     "-DSINXOS_WIFI_RESOURCE_SOURCE=${wifi_control_irq_build}/wifi-resources/resources.c" \
     >"${TMP_DIR}/wifi-control-irq-missing.log" 2>&1 ||
   ! grep -Fq 'Wi-Fi control IRQ self-test requires control self-test' \
     "${TMP_DIR}/wifi-control-irq-missing.log"; then
  printf 'Wi-Fi control IRQ missing dependency was not rejected.\n' >&2
  exit 1
fi
for line in CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST=y CONFIG_BCMF_SDPCM=y \
  CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST=y CONFIG_BCMF43455_FIRMWARE=y; do
  if ! grep -Fxq "${line}" "${wifi_control_config}"; then
    printf 'Wi-Fi control dependency missing: %s\n' "${line}" >&2
    exit 1
  fi
done
if grep -Fxq 'CONFIG_BCMF_SDPCM=y' "${wifi_fw_config}" ||
   [[ ! -s "${wifi_control_build}/wifi-resources/resources.c" ]] ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --wifi-control-test \
     "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-control-qemu.log" 2>&1; then
  printf 'Wi-Fi control diagnostic was not isolated.\n' >&2
  exit 1
fi
for missing in RASPI4B_WIFI_FIRMWARE_SELFTEST BCMF_SDPCM; do
  sed "/^CONFIG_${missing}=y$/d" "${wifi_control_config}" \
    >"${TMP_DIR}/wifi-control-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-control-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/wifi-control-missing.config" \
       "-DSINXOS_WIFI_RESOURCE_SOURCE=${wifi_control_build}/wifi-resources/resources.c" \
       >"${TMP_DIR}/wifi-control-missing.log" 2>&1 ||
     ! grep -Fq 'Wi-Fi control self-test requires' "${TMP_DIR}/wifi-control-missing.log"; then
    printf 'Wi-Fi control missing dependency was not rejected: %s\n' "${missing}" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-clm-test --sd-dma-test \
  "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-clm.log" 2>&1
wifi_clm_config="${TEST_ROOT}/_build/raspi4b-cli-pm-wifi-clm-test-sd-readonly-sd-dma-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_WIFI_CLM_SELFTEST=y' "${wifi_clm_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST=y' "${wifi_clm_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_WIFI_CLM_SELFTEST=y' "${wifi_control_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --wifi-clm-test \
     "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-clm-qemu.log" 2>&1; then
  printf 'Wi-Fi CLM diagnostic was not isolated.\n' >&2
  exit 1
fi
sed '/^CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST=y$/d' "${wifi_clm_config}" \
  >"${TMP_DIR}/wifi-clm-missing.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-clm-missing" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/wifi-clm-missing.config" \
     "-DSINXOS_WIFI_RESOURCE_SOURCE=${wifi_control_build}/wifi-resources/resources.c" \
     >"${TMP_DIR}/wifi-clm-missing.log" 2>&1 ||
   ! grep -Fq 'Wi-Fi CLM self-test requires control self-test' \
     "${TMP_DIR}/wifi-clm-missing.log"; then
  printf 'Wi-Fi CLM missing control test was not rejected.\n' >&2
  exit 1
fi

previous_wifi_config="${wifi_clm_config}"
for diagnostic in caps scan; do
  "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" "--wifi-${diagnostic}-test" \
    --sd-dma-test "${wifi_inputs[@]}" \
    >"${TMP_DIR}/wifi-${diagnostic}.log" 2>&1
  wifi_build="${TEST_ROOT}/_build/raspi4b-cli-pm-wifi-${diagnostic}-test-sd-readonly-sd-dma-test"
  wifi_config="${wifi_build}/seen.config"
  if [[ "${diagnostic}" == caps ]]; then
    option=RASPI4B_WIFI_CAPS_SELFTEST
    dependency=RASPI4B_WIFI_CLM_SELFTEST
    error='Wi-Fi capabilities self-test requires CLM self-test'
  else
    option=RASPI4B_WIFI_SCAN_SELFTEST
    dependency=RASPI4B_WIFI_CAPS_SELFTEST
    error='Wi-Fi scan self-test requires capabilities self-test'
  fi
  if ! grep -Fxq "CONFIG_${option}=y" "${wifi_config}" ||
     ! grep -Fxq "CONFIG_${dependency}=y" "${wifi_config}" ||
     grep -Fxq "CONFIG_${option}=y" "${previous_wifi_config}" ||
     [[ ! -s "${wifi_build}/wifi-resources/resources.c" ]] ||
     "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu "--wifi-${diagnostic}-test" \
       "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-${diagnostic}-qemu.log" 2>&1; then
    printf 'Wi-Fi %s diagnostic was not isolated.\n' "${diagnostic}" >&2
    exit 1
  fi
  sed "/^CONFIG_${dependency}=y$/d" "${wifi_config}" \
    >"${TMP_DIR}/wifi-${diagnostic}-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-${diagnostic}-missing" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/wifi-${diagnostic}-missing.config" \
       "-DSINXOS_WIFI_RESOURCE_SOURCE=${wifi_build}/wifi-resources/resources.c" \
       >"${TMP_DIR}/wifi-${diagnostic}-missing.log" 2>&1 ||
     ! grep -Fq "${error}" "${TMP_DIR}/wifi-${diagnostic}-missing.log"; then
    printf 'Wi-Fi %s missing dependency was not rejected.\n' "${diagnostic}" >&2
    exit 1
  fi
  previous_wifi_config="${wifi_config}"
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-runtime-test --sd-dma-test \
  "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-runtime.log" 2>&1
wifi_runtime_build="${TEST_ROOT}/_build/raspi4b-cli-pm-wifi-runtime-test-sd-readonly-sd-dma-test"
wifi_runtime_config="${wifi_runtime_build}/seen.config"
for feature in RASPI4B_WIFI_RUNTIME RASPI4B_WIFI_NETDEV \
  RASPI4B_WIFI_RUNTIME_SELFTEST BCMF_NETDEV DRIVERS_IEEE80211 \
  RASPI4B_WIFI_CLM_SELFTEST NET_ARP MM_IOB SCHED_WORKQUEUE; do
  if ! grep -Fxq "CONFIG_${feature}=y" "${wifi_runtime_config}" ||
     grep -Fxq "CONFIG_${feature}=y" "${wifi_clm_config}"; then
    if ! grep -Fxq "CONFIG_${feature}=y" "${wifi_runtime_config}" ||
       [[ "${feature}" != RASPI4B_WIFI_CLM_SELFTEST ]]; then
        printf 'WLAN runtime feature was not isolated: %s\n' "${feature}" >&2
        exit 1
    fi
  fi
done
if grep -Fxq 'CONFIG_RASPI4B_WIFI_SCAN_SELFTEST=y' "${wifi_runtime_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_NET_SELFTEST=y' "${wifi_runtime_config}" ||
   ! grep -Fxq 'CONFIG_NET_RECV_BUFSIZE=8192' "${wifi_runtime_config}" ||
   ! grep -Fxq 'CONFIG_IOB_NBUFFERS=64' "${wifi_runtime_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --wifi-runtime-test \
     "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-runtime-qemu.log" 2>&1 ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-runtime-test --wifi-scan-test \
     "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-runtime-scan.log" 2>&1 ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --wifi-runtime-test --net-test \
     "${wifi_inputs[@]}" >"${TMP_DIR}/wifi-runtime-net.log" 2>&1; then
  printf 'WLAN runtime dependencies or incompatible profiles were not isolated.\n' >&2
  exit 1
fi
for missing in RASPI4B_WIFI_RUNTIME BCMF_NETDEV NET_IPv4 NET_ARP \
  SCHED_WORKQUEUE DRIVERS_IEEE80211; do
  sed "/^CONFIG_${missing}=y$/d" "${wifi_runtime_config}" \
    >"${TMP_DIR}/wifi-runtime-missing.config"
  if [[ "${missing}" == RASPI4B_WIFI_RUNTIME || "${missing}" == BCMF_NETDEV ]]; then
    expected='WLAN board adapter requires runtime and BCMF_NETDEV'
  else
    expected='BCMF_NETDEV requires ARM64'
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/wifi-runtime-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/wifi-runtime-missing.config" \
       "-DSINXOS_WIFI_RESOURCE_SOURCE=${wifi_runtime_build}/wifi-resources/resources.c" \
       >"${TMP_DIR}/wifi-runtime-missing.log" 2>&1 ||
     ! grep -Fq "${expected}" "${TMP_DIR}/wifi-runtime-missing.log"; then
    printf 'WLAN runtime missing dependency was not rejected: %s\n' "${missing}" >&2
    cat "${TMP_DIR}/wifi-runtime-missing.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bcmf-bus-alone.config"
printf '\nCONFIG_BCMF_SDIO_BUS=y\n' >>"${TMP_DIR}/bcmf-bus-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bcmf-bus-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/bcmf-bus-alone.config" \
     >"${TMP_DIR}/bcmf-bus-alone.log" 2>&1 ||
   ! grep -Fq 'BCMF_SDIO_BUS requires SDHCI_SDIO' "${TMP_DIR}/bcmf-bus-alone.log"; then
  printf 'BCMF bus without an SDIO host was not rejected.\n' >&2
  cat "${TMP_DIR}/bcmf-bus-alone.log" >&2
  exit 1
fi

for conflict in SUPPRESS_INTERRUPTS; do
  cp "${sdio_irq_config}" "${TMP_DIR}/sdio-irq-conflict.config"
  printf '\nCONFIG_%s=y\n' "${conflict}" >>"${TMP_DIR}/sdio-irq-conflict.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/sdio-irq-${conflict}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/sdio-irq-conflict.config" \
       >"${TMP_DIR}/sdio-irq-cmake.log" 2>&1 ||
     ! grep -Fq 'SDIO IRQ self-test requires' "${TMP_DIR}/sdio-irq-cmake.log"; then
    printf 'SDIO IRQ incompatible option was not rejected: %s\n' "${conflict}" >&2
    cat "${TMP_DIR}/sdio-irq-cmake.log" >&2
    exit 1
  fi
done

for missing in RASPI4B_SDIO_DATA_SELFTEST RASPI4B_PM BCM2835_PM_WDT_DEV; do
  sed "/^CONFIG_${missing}=y$/d" "${sdio_irq_config}" \
    >"${TMP_DIR}/sdio-irq-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/sdio-irq-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/sdio-irq-missing.config" \
       >"${TMP_DIR}/sdio-irq-missing.log" 2>&1 ||
     ! grep -Fq 'SDIO IRQ self-test requires' "${TMP_DIR}/sdio-irq-missing.log"; then
    printf 'SDIO IRQ missing dependency was not rejected: %s\n' "${missing}" >&2
    cat "${TMP_DIR}/sdio-irq-missing.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/sdio-data-alone.config"
printf '\nCONFIG_RASPI4B_SDIO_DATA_SELFTEST=y\n' \
  >>"${TMP_DIR}/sdio-data-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/sdio-data-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/sdio-data-alone.config" \
     >"${TMP_DIR}/sdio-data-alone.log" 2>&1 ||
   ! grep -Fq 'SDIO data self-test requires RASPI4B_SDIO_CMD53_SELFTEST' \
     "${TMP_DIR}/sdio-data-alone.log"; then
  printf 'SDIO data self-test without CMD53 self-test was not rejected.\n' >&2
  cat "${TMP_DIR}/sdio-data-alone.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/sdio-alone.config"
printf '\nCONFIG_RASPI4B_SDIO_SELFTEST=y\n' >>"${TMP_DIR}/sdio-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/sdio-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/sdio-alone.config" \
     >"${TMP_DIR}/sdio-alone.log" 2>&1 ||
   ! grep -Fq 'SDIO self-test requires RASPI4B_SDIO' "${TMP_DIR}/sdio-alone.log"; then
  printf 'SDIO self-test without SDIO discovery was not rejected.\n' >&2
  cat "${TMP_DIR}/sdio-alone.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/sdio-cmd53-alone.config"
printf '\nCONFIG_RASPI4B_SDIO_CMD53_SELFTEST=y\n' \
  >>"${TMP_DIR}/sdio-cmd53-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/sdio-cmd53-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/sdio-cmd53-alone.config" \
     >"${TMP_DIR}/sdio-cmd53-alone.log" 2>&1 ||
   ! grep -Fq 'SDIO CMD53 self-test requires RASPI4B_SDIO_SELFTEST' \
     "${TMP_DIR}/sdio-cmd53-alone.log"; then
  printf 'SDIO CMD53 self-test without the SDIO self-test was not rejected.\n' >&2
  cat "${TMP_DIR}/sdio-cmd53-alone.log" >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --sd-dma-test \
  >"${TMP_DIR}/sd-dma.log" 2>&1
sd_dma_config="${TEST_ROOT}/_build/raspi4b-cli-sd-readonly-sd-dma-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_SD_READONLY=y' "${sd_dma_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SD_DMA=y' "${sd_dma_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_SD_DMA_SELFTEST=y' "${sd_dma_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_SD_DMA=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sd-dma-test \
     >"${TMP_DIR}/sd-dma-qemu.log" 2>&1; then
  printf 'eMMC2 SD DMA diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" "${TMP_DIR}/sd-dma-alone.config"
printf '\nCONFIG_RASPI4B_SD_DMA_SELFTEST=y\n' >>"${TMP_DIR}/sd-dma-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/sd-dma-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON -DSINXOS_CONFIG_FILE="${TMP_DIR}/sd-dma-alone.config" \
     >"${TMP_DIR}/sd-dma-alone.log" 2>&1 ||
   ! grep -Fq 'SD DMA self-test requires RASPI4B_SD_DMA' "${TMP_DIR}/sd-dma-alone.log"; then
  printf 'SD DMA self-test without SD DMA was not rejected.\n' >&2
  cat "${TMP_DIR}/sd-dma-alone.log" >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --pinctrl-test \
  >"${TMP_DIR}/pinctrl.log" 2>&1
pinctrl_config="${TEST_ROOT}/_build/raspi4b-cli-pinctrl-test/seen.config"
for feature in RASPI4B_PINCTRL BCM2711_PINCTRL RASPI4B_PINCTRL_SELFTEST; do
  if ! grep -Fxq "CONFIG_${feature}=y" "${pinctrl_config}" ||
     grep -Fxq "CONFIG_${feature}=y" "${qemu_config}"; then
    printf 'Pinctrl diagnostic configuration was not isolated: %s\n' "${feature}" >&2
    exit 1
  fi
done
for option in --pinctrl --pinctrl-test; do
  if "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu "${option}" \
       >"${TMP_DIR}/pinctrl-qemu.log" 2>&1; then
    printf 'Pinctrl hardware option was admitted in QEMU: %s\n' "${option}" >&2
    exit 1
  fi
done
"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --pinctrl \
  >"${TMP_DIR}/pinctrl-device.log" 2>&1
if ! grep -Fxq 'CONFIG_RASPI4B_PINCTRL=y' \
     "${TEST_ROOT}/_build/raspi4b-cli-pinctrl/seen.config" ||
   grep -Fxq 'CONFIG_RASPI4B_PINCTRL_SELFTEST=y' \
     "${TEST_ROOT}/_build/raspi4b-cli-pinctrl/seen.config"; then
  printf 'Pinctrl device configuration enabled its startup diagnostic.\n' >&2
  exit 1
fi

for missing in DEVICE_TREE LIBC_FDT BCM2711_PINCTRL RASPI4B_PINCTRL; do
  sed "/^CONFIG_${missing}=y$/d" "${pinctrl_config}" \
    >"${TMP_DIR}/pinctrl-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pinctrl-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pinctrl-missing.config" \
       >"${TMP_DIR}/pinctrl-missing.log" 2>&1 ||
     ! grep -Fq 'Pinctrl' "${TMP_DIR}/pinctrl-missing.log"; then
    printf 'Pinctrl missing dependency was not rejected: %s\n' "${missing}" >&2
    cat "${TMP_DIR}/pinctrl-missing.log" >&2
    exit 1
  fi
done
for conflict in SMP RASPI4B_QEMU_UNVERIFIED_HEAP; do
  cp "${pinctrl_config}" "${TMP_DIR}/pinctrl-conflict.config"
  printf '\nCONFIG_%s=y\n' "${conflict}" >>"${TMP_DIR}/pinctrl-conflict.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pinctrl-conflict-${conflict}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pinctrl-conflict.config" \
       >"${TMP_DIR}/pinctrl-conflict.log" 2>&1 ||
     ! grep -Fq 'Pinctrl' "${TMP_DIR}/pinctrl-conflict.log"; then
    printf 'Pinctrl conflict was not rejected: %s\n' "${conflict}" >&2
    cat "${TMP_DIR}/pinctrl-conflict.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pinctrl-common-smp.config"
printf '\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_SMP=y\n' \
  >>"${TMP_DIR}/pinctrl-common-smp.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pinctrl-common-smp" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pinctrl-common-smp.config" \
     >"${TMP_DIR}/pinctrl-common-smp.log" 2>&1 ||
   ! grep -Fq 'BCM2711_PINCTRL requires' "${TMP_DIR}/pinctrl-common-smp.log"; then
  printf 'Common pinctrl unsupported SMP configuration was not rejected.\n' >&2
  cat "${TMP_DIR}/pinctrl-common-smp.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bsc-common-smp.config"
printf '\nCONFIG_BCM2711_BSC=y\nCONFIG_SMP=y\n' \
  >>"${TMP_DIR}/bsc-common-smp.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bsc-common-smp" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/bsc-common-smp.config" \
     >"${TMP_DIR}/bsc-common-smp.log" 2>&1 ||
   ! grep -Fq 'BCM2711_BSC requires' "${TMP_DIR}/bsc-common-smp.log"; then
  printf 'Common BSC unsupported SMP configuration was not rejected.\n' >&2
  cat "${TMP_DIR}/bsc-common-smp.log" >&2
  exit 1
fi
for missing in ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/aux-spi-invalid.config"
  printf '\nCONFIG_BCM2711_AUX_SPI=y\n' >>"${TMP_DIR}/aux-spi-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/aux-spi-invalid.config"
  else
    sed -i "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/aux-spi-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/aux-spi-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/aux-spi-invalid.config" \
       >"${TMP_DIR}/aux-spi-invalid.log" 2>&1 ||
     ! grep -Fq 'BCM2711_AUX_SPI requires' "${TMP_DIR}/aux-spi-invalid.log"; then
    printf 'AUX SPI invalid platform %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/aux-spi-invalid.log" >&2; exit 1
  fi
done
for missing in ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/i2s-invalid.config"
  printf '\nCONFIG_BCM2835_I2S=y\n' >>"${TMP_DIR}/i2s-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/i2s-invalid.config"
  else
    sed -i "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2s-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2s-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2s-invalid.config" \
       >"${TMP_DIR}/i2s-invalid.log" 2>&1 ||
     ! grep -Fq 'BCM2835_I2S requires' "${TMP_DIR}/i2s-invalid.log"; then
    printf 'I2S invalid platform %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2s-invalid.log" >&2; exit 1
  fi
done
for missing in ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/pwm-invalid.config"
  printf '\nCONFIG_BCM2711_PWM=y\n' >>"${TMP_DIR}/pwm-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pwm-invalid.config"
  else
    sed -i "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pwm-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pwm-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pwm-invalid.config" \
       >"${TMP_DIR}/pwm-invalid.log" 2>&1 ||
     ! grep -Fq 'BCM2711_PWM requires' "${TMP_DIR}/pwm-invalid.log"; then
    printf 'PWM invalid platform %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/pwm-invalid.log" >&2; exit 1
  fi
done
for missing in ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/pl011-uart-invalid.config"
  printf '\nCONFIG_PL011_UART=y\n' >>"${TMP_DIR}/pl011-uart-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pl011-uart-invalid.config"
  else
    sed -i "/^CONFIG_${missing}=y$/d" \
      "${TMP_DIR}/pl011-uart-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pl011-uart-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pl011-uart-invalid.config" \
       >"${TMP_DIR}/pl011-uart-invalid.log" 2>&1 ||
     ! grep -Fq 'PL011_UART requires' \
       "${TMP_DIR}/pl011-uart-invalid.log"; then
    printf 'PL011 UART invalid platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/pl011-uart-invalid.log" >&2; exit 1
  fi
done
for missing in BCM2835_AUX_UART ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/aux-irq-invalid.config"
  printf '\nCONFIG_RASPI4B_AUX_IRQ=y\n' \
    >>"${TMP_DIR}/aux-irq-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/aux-irq-invalid.config"
  else
    sed -i "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/aux-irq-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/aux-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/aux-irq-invalid.config" \
       >"${TMP_DIR}/aux-irq-invalid.log" 2>&1 ||
     ! grep -Fq 'AUX shared IRQ dispatcher requires' \
       "${TMP_DIR}/aux-irq-invalid.log"; then
    printf 'AUX shared IRQ invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/aux-irq-invalid.log" >&2; exit 1
  fi
done
for missing in BCM2711_SPI SPI_EXCHANGE ARCH_ARM64 BUILD_FLAT SMP; do
  cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    "${TMP_DIR}/spi-master-invalid.config"
  printf '\nCONFIG_BCM2711_SPI=y\nCONFIG_SPI_EXCHANGE=y\nCONFIG_BCM2711_SPI_MASTER=y\n' \
    >>"${TMP_DIR}/spi-master-invalid.config"
  if [[ "${missing}" == SMP ]]; then
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/spi-master-invalid.config"
  else
    sed -i "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/spi-master-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-master-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-master-invalid.config" \
       >"${TMP_DIR}/spi-master-invalid.log" 2>&1 ||
     ! grep -Fq 'BCM2711_SPI_MASTER requires' "${TMP_DIR}/spi-master-invalid.log"; then
    printf 'SPI task adapter invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/spi-master-invalid.log" >&2
    exit 1
  fi
done
for feature in BCM2711_V3D BCM2711_V3D_RESET BCM2711_V3D_DEVICE BCM2711_V3D_IRQ BCM2711_V3D_MMU BCM2711_V3D_CACHE BCM2711_V3D_QUEUE BCM2711_RPIVID BCM2711_RPIVID_DEVICE BCM2711_RPIVID_IRQ BCM2711_RPIVID_COMMAND BCM2711_RPIVID_PHASE1 BCM2711_RPIVID_HEVC_PROB BCM2711_RPIVID_HEVC_BITSTREAM BCM2711_RPIVID_HEVC_SPS BCM2711_RPIVID_HEVC_PPS BCM2711_RPIVID_HEVC_SLICE BCM2711_RPIVID_HEVC_IDR_JOB BCM2711_RPIVID_PHASE2 BCM2711_RPIVID_BUFFERS BCM2711_RPIVID_HEVC_JOB_RUNNER RASPI4B_V3D_RESOURCES RASPI4B_V3D RASPI4B_V3D_SELFTEST RASPI4B_V3D_RESET RASPI4B_V3D_RESET_SELFTEST RASPI4B_V3D_DEVICE RASPI4B_V3D_DEVICE_SELFTEST RASPI4B_V3D_IRQ RASPI4B_V3D_IRQ_SELFTEST RASPI4B_V3D_MMU RASPI4B_V3D_MMU_SELFTEST RASPI4B_V3D_CACHE RASPI4B_V3D_QUEUE RASPI4B_V3D_QUEUE_SELFTEST RASPI4B_RPIVID_RESOURCES RASPI4B_RPIVID RASPI4B_RPIVID_SELFTEST RASPI4B_RPIVID_DEVICE RASPI4B_RPIVID_DEVICE_SELFTEST RASPI4B_RPIVID_IRQ RASPI4B_RPIVID_IRQ_SELFTEST RASPI4B_RPIVID_COMMAND RASPI4B_RPIVID_PHASE1 RASPI4B_RPIVID_PHASE2 RASPI4B_RPIVID_BUFFERS RASPI4B_RPIVID_COMMAND_SELFTEST RASPI4B_RPIVID_DECODE_SELFTEST RASPI4B_RPIVID_DEPENDENT_DECODE_SELFTEST RASPI4B_RPIVID_TILE_DECODE_SELFTEST RASPI4B_RPIVID_P_DECODE_SELFTEST RASPI4B_RPIVID_B_DECODE_SELFTEST BCM2835_I2S BCM2835_I2S_DEV RASPI4B_I2S_RESOURCES RASPI4B_I2S_BUS RASPI4B_I2S_CLOCK_ADAPTER RASPI4B_I2S_DEVICE RASPI4B_I2S_PROBE RASPI4B_I2S_AUDIO_DEV RASPI4B_I2S_AUDIO_BOOT RASPI4B_I2S_TONE RASPI4B_CPU_FREQUENCY RASPI4B_THERMAL_FREQUENCY RASPI4B_THERMAL_FREQUENCY_BOOT RASPI4B_BT_RESOURCES RASPI4B_BT_BUS RASPI4B_BT_PLATFORM RASPI4B_BT_DEVICE RASPI4B_BT_HCI RASPI4B_BT_FIRMWARE_RESOURCE RASPI4B_BT_FIRMWARE_TEST RASPI4B_BT_RUNTIME RASPI4B_BT_WORKER RASPI4B_BT_CLI BCM2835_AUX_UART BCM2835_AUX_GATE HCI_H4 HCI_FLOW_CONTROL HCI_EVENTS HCI_LE_SCANNER HCI_LE_ADVERTISER HCI_LE_INITIATOR HCI_LE_CONNECTIONS HCI_LE_PERIPHERAL_SESSION HCI_ACL_TX HCI_TRANSPORT HCI_ACL_REASSEMBLY L2CAP_BASIC ATT_BASIC GATT_CLIENT GATT_SERVER GATT_WORKER HCI_LE_GATT_SESSION HCI_SMP_CRYPTO HCI_SMP_ECC HCI_SMP_BASIC HCI_SMP_INITIATOR HCI_SMP_RESPONDER HCI_SMP_RESPONDER_CLIENT HCI_SMP_CLIENT HCI_LE_SECURE_GATT_SESSION HCI_LE_BOND_STORE HCI_LE_BOND_JOURNAL HCI_LE_BOND_VFS HCI_LE_RECONNECT_CLIENT HCI_CONTROLLER HCI_BCM_PATCH HCI_BCM_BRINGUP BCM2711_THERMAL_MONITOR RASPI4B_THERMAL_WORKER RASPI4B_THERMAL_GUARD RASPI4B_THERMAL_GUARD_BOOT RASPI4B_THERMAL_CLI BCM2711_BSC BCM2711_BSC_MASTER RASPI4B_I2C_RESOURCES RASPI4B_I2C_BUS RASPI4B_I2C_DEVICE RASPI4B_I2C_BOARD RASPI4B_I2C_NODE RASPI4B_I2C_BOOT I2C_DRIVER RASPI4B_LED_CONTROL RASPI4B_LED_CLI RASPI4B_PM_POWER_SESSION RPI_OTP RASPI4B_OTP_RESOURCES RASPI4B_OTP RASPI4B_OTP_CLI BCM2711_GPIO_IRQ RASPI4B_GPIO_IRQ_RESOURCES RASPI4B_GPIO_IRQ RASPI4B_GPIO_EVENT RASPI4B_GPIO_NODE RASPI4B_GPIO_NODE_IRQ RASPI4B_GPIO_CLI CHACHA20_RNG RASPI4B_RNG200_SESSION RASPI4B_RNG200_RANDOM RASPI4B_RNG200_RANDOM_BOOT RASPI4B_SPI_RESOURCES BCM2711_SPI_MASTER SPI_EXCHANGE SPI_DRIVER DEV_GPIO RASPI4B_SPI_BUS RASPI4B_SPI_BOARD RASPI4B_SPI_NODE RASPI4B_SPI_BOOT BCM2711_AUX_SPI RASPI4B_AUX_SPI_RESOURCES RASPI4B_AUX_SPI_BUS RASPI4B_AUX_SPI_BOARD RASPI4B_AUX_SPI_NODE BCM2711_PWM RASPI4B_PWM_RESOURCES RASPI4B_PWM_BUS RASPI4B_PWM_CLOCK RASPI4B_PWM_DEVICE RASPI4B_PWM_BOARD RASPI4B_PWM_SESSION RASPI4B_PWM_CLI PL011_UART PL011_UART_DEV BCM2835_FRAMEBUFFER BCM2835_FRAMEBUFFER_SURFACE BCM2835_FRAMEBUFFER_DEV RASPBERRYPI_EDID RASPI4B_EDID RASPI4B_EDID_CLI RASPI4B_UART_RESOURCES RASPI4B_UART_BUS RASPI4B_UART_CLOCK RASPI4B_UART_BOARD RASPI4B_UART_IRQ RASPI4B_UART_RX_IRQ RASPI4B_UART_MANAGER RASPI4B_UART_MANAGER_BOOT RASPI4B_FRAMEBUFFER_BUS RASPI4B_FRAMEBUFFER_EARLY RASPI4B_FRAMEBUFFER_PLATFORM RASPI4B_FRAMEBUFFER_SELFTEST RASPI4B_FRAMEBUFFER_DEV; do
  if grep -Fxq "CONFIG_${feature}=y" "${pinctrl_config}" ||
     grep -Fxq "CONFIG_${feature}=y" "${qemu_config}"; then
    printf 'Bus helper was enabled by an unrelated build option: %s\n' "${feature}" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/cpu-frequency-invalid.config"
printf '\nCONFIG_RASPI4B_CPU_FREQUENCY=y\n' \
  >>"${TMP_DIR}/cpu-frequency-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/cpu-frequency-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/cpu-frequency-invalid.config" \
     >"${TMP_DIR}/cpu-frequency-invalid.log" 2>&1 ||
   ! grep -Fq 'CPU frequency actuator requires' \
     "${TMP_DIR}/cpu-frequency-invalid.log"; then
  printf 'CPU frequency actuator without firmware clock was not rejected.\n' >&2
  cat "${TMP_DIR}/cpu-frequency-invalid.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/thermal-frequency-boot-invalid.config"
printf '\nCONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT=y\n' \
  >>"${TMP_DIR}/thermal-frequency-boot-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/thermal-frequency-boot-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/thermal-frequency-boot-invalid.config" \
     >"${TMP_DIR}/thermal-frequency-boot-invalid.log" 2>&1 ||
   ! grep -Fq 'Thermal frequency boot requires' \
     "${TMP_DIR}/thermal-frequency-boot-invalid.log"; then
  printf 'Thermal frequency boot without combined policy was not rejected.\n' >&2
  cat "${TMP_DIR}/thermal-frequency-boot-invalid.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/thermal-frequency-invalid.config"
printf '\nCONFIG_RASPI4B_THERMAL_FREQUENCY=y\n' \
  >>"${TMP_DIR}/thermal-frequency-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/thermal-frequency-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/thermal-frequency-invalid.config" \
     >"${TMP_DIR}/thermal-frequency-invalid.log" 2>&1 ||
   ! grep -Fq 'Thermal frequency adapter requires' \
     "${TMP_DIR}/thermal-frequency-invalid.log"; then
  printf 'Thermal frequency adapter without dependencies was not rejected.\n' >&2
  cat "${TMP_DIR}/thermal-frequency-invalid.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/edid-alone.config"
printf '\nCONFIG_RASPI4B_EDID=y\n' >>"${TMP_DIR}/edid-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/edid-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/edid-alone.config" \
     >"${TMP_DIR}/edid-alone.log" 2>&1 ||
   ! grep -Fq 'Pi 4B EDID requires' "${TMP_DIR}/edid-alone.log"; then
  printf 'Pi 4B EDID without its core/mailbox was not rejected.\n' >&2
  cat "${TMP_DIR}/edid-alone.log" >&2; exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/aux-spi-board-base.config"
printf '\nCONFIG_RASPI4B_AUX_SPI_RESOURCES=y\nCONFIG_BCM2711_AUX_SPI=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_AUX_SPI_BUS=y\nCONFIG_BCM2835_AUX_GATE=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_GPIO_LED=y\nCONFIG_REGULATOR_GPIO=y\nCONFIG_FIRMWARE_CLOCK=y\nCONFIG_FIRMWARE_RESET=y\nCONFIG_RASPI4B_AUX_SPI_BOARD=y\n' \
  >>"${TMP_DIR}/aux-spi-board-base.config"
for missing in RASPI4B_AUX_SPI_BUS BCM2835_AUX_GATE BCM2711_CPRMAN \
  RASPI4B_FIRMWARE RASPI4B_PINCTRL; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/aux-spi-board-base.config" \
    >"${TMP_DIR}/aux-spi-board-invalid.config"
  expected='AUX SPI board provider requires'
  if [[ "${missing}" == RASPI4B_PINCTRL ]]; then
    expected='AUX SPI bus lifecycle requires'
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/aux-spi-board-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/aux-spi-board-invalid.config" \
       >"${TMP_DIR}/aux-spi-board-invalid.log" 2>&1 ||
     ! grep -Fq "${expected}" "${TMP_DIR}/aux-spi-board-invalid.log"; then
    printf 'AUX SPI board provider invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/aux-spi-board-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/aux-spi-board-base.config" \
  "${TMP_DIR}/aux-spi-node-base.config"
printf '\nCONFIG_SPI_EXCHANGE=y\nCONFIG_SPI_DRIVER=y\nCONFIG_RASPI4B_AUX_SPI_NODE=y\n' \
  >>"${TMP_DIR}/aux-spi-node-base.config"
for missing in RASPI4B_AUX_SPI_BOARD SPI_DRIVER; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/aux-spi-node-base.config" \
    >"${TMP_DIR}/aux-spi-node-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/aux-spi-node-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/aux-spi-node-invalid.config" \
       >"${TMP_DIR}/aux-spi-node-invalid.log" 2>&1 ||
     ! grep -Fq 'AUX SPI node requires' \
       "${TMP_DIR}/aux-spi-node-invalid.log"; then
    printf 'AUX SPI node invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/aux-spi-node-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/spi-board-base.config"
printf '\nCONFIG_RASPI4B_SPI_RESOURCES=y\nCONFIG_BCM2711_SPI=y\nCONFIG_SPI_EXCHANGE=y\nCONFIG_BCM2711_SPI_MASTER=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_SPI_BUS=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_GPIO_LED=y\nCONFIG_REGULATOR_GPIO=y\nCONFIG_FIRMWARE_CLOCK=y\nCONFIG_FIRMWARE_RESET=y\nCONFIG_RASPI4B_SPI_BOARD=y\n' \
  >>"${TMP_DIR}/spi-board-base.config"
for missing in RASPI4B_SPI_BUS BCM2711_CPRMAN RASPI4B_PINCTRL RASPI4B_FIRMWARE; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/spi-board-base.config" \
    >"${TMP_DIR}/spi-board-invalid.config"
  expected='SPI board provider requires'
  if [[ "${missing}" == RASPI4B_PINCTRL ]]; then
    expected='SPI bus lifecycle requires'
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-board-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-board-invalid.config" \
       >"${TMP_DIR}/spi-board-invalid.log" 2>&1 ||
     ! grep -Fq "${expected}" "${TMP_DIR}/spi-board-invalid.log"; then
    printf 'SPI board provider invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/spi-board-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/spi-board-base.config" \
  "${TMP_DIR}/spi-node-base.config"
printf '\nCONFIG_SPI_DRIVER=y\nCONFIG_RASPI4B_SPI_NODE=y\n' \
  >>"${TMP_DIR}/spi-node-base.config"
for missing in RASPI4B_SPI_BOARD SPI_DRIVER; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/spi-node-base.config" \
    >"${TMP_DIR}/spi-node-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-node-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-node-invalid.config" \
       >"${TMP_DIR}/spi-node-invalid.log" 2>&1 ||
     ! grep -Fq 'SPI node requires' "${TMP_DIR}/spi-node-invalid.log"; then
    printf 'SPI node invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/spi-node-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/spi-node-base.config" \
  "${TMP_DIR}/spi-boot-base.config"
printf '\nCONFIG_RASPI4B_SPI_BOOT=y\n' \
  >>"${TMP_DIR}/spi-boot-base.config"
for missing in RASPI4B_SPI_NODE RASPI4B_FIRMWARE BUILD_FLAT \
  RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/spi-boot-base.config" \
      "${TMP_DIR}/spi-boot-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/spi-boot-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/spi-boot-base.config" \
      >"${TMP_DIR}/spi-boot-invalid.config"
  fi
  expected='SPI boot registration requires|SPI node requires|SPI board provider requires|SPI bus lifecycle requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-boot-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-boot-invalid.config" \
       >"${TMP_DIR}/spi-boot-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" "${TMP_DIR}/spi-boot-invalid.log"; then
    printf 'SPI boot invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/spi-boot-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/i2c-board-base.config"
printf '\nCONFIG_RASPI4B_I2C_RESOURCES=y\nCONFIG_BCM2711_BSC=y\nCONFIG_BCM2711_BSC_MASTER=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_I2C_BUS=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_GPIO_LED=y\nCONFIG_REGULATOR_GPIO=y\nCONFIG_FIRMWARE_CLOCK=y\nCONFIG_FIRMWARE_RESET=y\nCONFIG_RASPI4B_I2C_BOARD=y\n' \
  >>"${TMP_DIR}/i2c-board-base.config"
for missing in RASPI4B_I2C_BUS BCM2711_CPRMAN RASPI4B_PINCTRL RASPI4B_FIRMWARE; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2c-board-base.config" \
    >"${TMP_DIR}/i2c-board-invalid.config"
  expected='I2C board provider requires'
  if [[ "${missing}" == RASPI4B_PINCTRL ]]; then
    expected='I2C bus lifecycle requires'
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2c-board-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2c-board-invalid.config" \
       >"${TMP_DIR}/i2c-board-invalid.log" 2>&1 ||
     ! grep -Fq "${expected}" \
       "${TMP_DIR}/i2c-board-invalid.log"; then
    printf 'I2C board provider invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/i2c-board-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/i2c-board-base.config" \
  "${TMP_DIR}/i2c-node-base.config"
printf '\nCONFIG_I2C_DRIVER=y\nCONFIG_RASPI4B_I2C_NODE=y\n' \
  >>"${TMP_DIR}/i2c-node-base.config"
for missing in RASPI4B_I2C_BOARD I2C_DRIVER; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2c-node-base.config" \
    >"${TMP_DIR}/i2c-node-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2c-node-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2c-node-invalid.config" \
       >"${TMP_DIR}/i2c-node-invalid.log" 2>&1 ||
     ! grep -Fq 'I2C node requires' "${TMP_DIR}/i2c-node-invalid.log"; then
    printf 'I2C node invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/i2c-node-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/i2c-node-base.config" \
  "${TMP_DIR}/i2c-boot-base.config"
printf '\nCONFIG_RASPI4B_I2C_BOOT=y\n' \
  >>"${TMP_DIR}/i2c-boot-base.config"
for missing in RASPI4B_I2C_NODE RASPI4B_FIRMWARE BUILD_FLAT \
  RASPI4B_QEMU_UNVERIFIED_HEAP SMP; do
  if [[ "${missing}" == RASPI4B_QEMU_UNVERIFIED_HEAP ||
        "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/i2c-boot-base.config" \
      "${TMP_DIR}/i2c-boot-invalid.config"
    printf '\nCONFIG_%s=y\n' "${missing}" \
      >>"${TMP_DIR}/i2c-boot-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2c-boot-base.config" \
      >"${TMP_DIR}/i2c-boot-invalid.config"
  fi
  expected='I2C boot registration requires|I2C node requires|I2C board provider requires|I2C bus lifecycle requires'
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2c-boot-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2c-boot-invalid.config" \
       >"${TMP_DIR}/i2c-boot-invalid.log" 2>&1 ||
     ! grep -Eq "${expected}" "${TMP_DIR}/i2c-boot-invalid.log"; then
    printf 'I2C boot invalid dependency/platform %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/i2c-boot-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/spi-driver-missing.config"
printf '\nCONFIG_SPI_DRIVER=y\n' >>"${TMP_DIR}/spi-driver-missing.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-driver-missing" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-driver-missing.config" \
     >"${TMP_DIR}/spi-driver-missing.log" 2>&1 ||
   ! grep -Fq 'SPI_DRIVER requires SPI_EXCHANGE' \
     "${TMP_DIR}/spi-driver-missing.log"; then
  printf 'SPI driver without SPI_EXCHANGE was not rejected.\n' >&2
  cat "${TMP_DIR}/spi-driver-missing.log" >&2
  exit 1
fi
cp "${TMP_DIR}/spi-driver-missing.config" \
  "${TMP_DIR}/spi-driver-base.config"
printf '\nCONFIG_SPI_EXCHANGE=y\n' >>"${TMP_DIR}/spi-driver-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-driver" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-driver-base.config" \
       >"${TMP_DIR}/spi-driver.log" 2>&1; then
  printf 'SPI driver with SPI_EXCHANGE was rejected.\n' >&2
  cat "${TMP_DIR}/spi-driver.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/dev-gpio-base.config"
printf '\nCONFIG_DEV_GPIO=y\n' >>"${TMP_DIR}/dev-gpio-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/dev-gpio" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/dev-gpio-base.config" \
       >"${TMP_DIR}/dev-gpio.log" 2>&1; then
  printf 'GPIO character driver was rejected with pseudo operations enabled.\n' >&2
  cat "${TMP_DIR}/dev-gpio.log" >&2
  exit 1
fi
printf '\nCONFIG_DISABLE_PSEUDOFS_OPERATIONS=y\n' \
  >>"${TMP_DIR}/dev-gpio-base.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/dev-gpio-disabled" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/dev-gpio-base.config" \
     >"${TMP_DIR}/dev-gpio-disabled.log" 2>&1 ||
   ! grep -Fq 'DEV_GPIO requires pseudo filesystem' \
     "${TMP_DIR}/dev-gpio-disabled.log"; then
  printf 'GPIO character driver without pseudo unlink was not rejected.\n' >&2
  cat "${TMP_DIR}/dev-gpio-disabled.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/gpio-node-base.config"
printf '\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_DEV_GPIO=y\nCONFIG_RASPI4B_GPIO_NODE=y\n' \
  >>"${TMP_DIR}/gpio-node-base.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/gpio-node" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/gpio-node-base.config" \
       >"${TMP_DIR}/gpio-node.log" 2>&1; then
  printf 'GPIO node positive configuration was rejected.\n' >&2
  cat "${TMP_DIR}/gpio-node.log" >&2
  exit 1
fi
for missing in DEV_GPIO RASPI4B_PINCTRL; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/gpio-node-base.config" \
    >"${TMP_DIR}/gpio-node-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/gpio-node-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/gpio-node-invalid.config" \
       >"${TMP_DIR}/gpio-node-invalid.log" 2>&1 ||
     ! grep -Fq 'GPIO node requires' "${TMP_DIR}/gpio-node-invalid.log"; then
    printf 'GPIO node invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/gpio-node-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/gpio-node-base.config" "${TMP_DIR}/gpio-node-irq.config"
printf '\nCONFIG_BCM2711_GPIO_IRQ=y\nCONFIG_RASPI4B_GPIO_IRQ_RESOURCES=y\nCONFIG_RASPI4B_GPIO_IRQ=y\nCONFIG_DEV_GPIO_NSIGNALS=4\nCONFIG_RASPI4B_GPIO_NODE_IRQ=y\n' \
  >>"${TMP_DIR}/gpio-node-irq.config"
if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/gpio-node-irq" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/gpio-node-irq.config" \
       >"${TMP_DIR}/gpio-node-irq.log" 2>&1; then
  printf 'GPIO node IRQ positive configuration was rejected.\n' >&2
  cat "${TMP_DIR}/gpio-node-irq.log" >&2
  exit 1
fi
for missing in RASPI4B_GPIO_NODE RASPI4B_GPIO_IRQ DEV_GPIO_NSIGNALS; do
  if [[ "${missing}" == DEV_GPIO_NSIGNALS ]]; then
    sed 's/^CONFIG_DEV_GPIO_NSIGNALS=.*/CONFIG_DEV_GPIO_NSIGNALS=0/' \
      "${TMP_DIR}/gpio-node-irq.config" \
      >"${TMP_DIR}/gpio-node-irq-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/gpio-node-irq.config" \
      >"${TMP_DIR}/gpio-node-irq-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/gpio-node-irq-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/gpio-node-irq-invalid.config" \
       >"${TMP_DIR}/gpio-node-irq-invalid.log" 2>&1 ||
     ! grep -Fq 'GPIO node IRQ requires' \
       "${TMP_DIR}/gpio-node-irq-invalid.log"; then
    printf 'GPIO node IRQ invalid dependency %s was not rejected.\n' \
      "${missing}" >&2
    cat "${TMP_DIR}/gpio-node-irq-invalid.log" >&2
    exit 1
  fi
done

cp "${TMP_DIR}/gpio-node-base.config" "${TMP_DIR}/gpio-cli.config"
printf '\nCONFIG_RASPI4B_GPIO_CLI=y\n' >>"${TMP_DIR}/gpio-cli.config"
cp "${TMP_DIR}/gpio-node-irq.config" "${TMP_DIR}/gpio-cli-irq.config"
printf '\nCONFIG_RASPI4B_GPIO_CLI=y\n' >>"${TMP_DIR}/gpio-cli-irq.config"
for variant in gpio-cli gpio-cli-irq; do
  if ! "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/${variant}" \
         -DSINXOS_TRUE_KERNEL_DEBUG=ON \
         -DSINXOS_CONFIG_FILE="${TMP_DIR}/${variant}.config" \
         >"${TMP_DIR}/${variant}.log" 2>&1; then
    printf 'GPIO shell positive configuration %s was rejected.\n' \
      "${variant}" >&2
    cat "${TMP_DIR}/${variant}.log" >&2
    exit 1
  fi
done
sed '/^CONFIG_RASPI4B_GPIO_NODE=y$/d' "${TMP_DIR}/gpio-cli.config" \
  >"${TMP_DIR}/gpio-cli-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/gpio-cli-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/gpio-cli-invalid.config" \
     >"${TMP_DIR}/gpio-cli-invalid.log" 2>&1 ||
   ! grep -Fq 'GPIO shell command requires' \
     "${TMP_DIR}/gpio-cli-invalid.log"; then
  printf 'GPIO shell command without GPIO node was not rejected.\n' >&2
  cat "${TMP_DIR}/gpio-cli-invalid.log" >&2
  exit 1
fi

sed '/^CONFIG_BCM2835_FRAMEBUFFER=y$/d' \
  "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  >"${TMP_DIR}/framebuffer-surface-missing.config"
printf '\nCONFIG_BCM2835_FRAMEBUFFER_SURFACE=y\n' \
  >>"${TMP_DIR}/framebuffer-surface-missing.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-surface-missing" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-surface-missing.config" \
     >"${TMP_DIR}/framebuffer-surface-missing.log" 2>&1 ||
   ! grep -Fq 'BCM2835_FRAMEBUFFER_SURFACE requires' "${TMP_DIR}/framebuffer-surface-missing.log"; then
  printf 'Framebuffer surface missing dependency was not rejected.\n' >&2
  cat "${TMP_DIR}/framebuffer-surface-missing.log" >&2; exit 1
fi
for missing in BCM2835_MAILBOX ARCH_DCACHE; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/framebuffer-missing.config"
  printf '\nCONFIG_BCM2835_FRAMEBUFFER=y\n' \
    >>"${TMP_DIR}/framebuffer-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-missing.config" \
       >"${TMP_DIR}/framebuffer-missing.log" 2>&1 ||
     ! grep -Fq 'BCM2835_FRAMEBUFFER requires' "${TMP_DIR}/framebuffer-missing.log"; then
    printf 'Framebuffer missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/framebuffer-missing.log" >&2; exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/framebuffer-bus-base.config"
printf '\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FRAMEBUFFER=y\nCONFIG_BCM2835_FRAMEBUFFER_SURFACE=y\nCONFIG_RASPI4B_FRAMEBUFFER_BUS=y\n' \
  >>"${TMP_DIR}/framebuffer-bus-base.config"
for missing in BCM2835_FRAMEBUFFER_SURFACE BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/framebuffer-bus-base.config" \
      "${TMP_DIR}/framebuffer-bus-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/framebuffer-bus-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/framebuffer-bus-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/framebuffer-bus-base.config" \
      >"${TMP_DIR}/framebuffer-bus-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-bus-invalid.config" \
       >"${TMP_DIR}/framebuffer-bus-invalid.log" 2>&1 ||
     ! grep -Fq 'Framebuffer bus lifecycle requires' "${TMP_DIR}/framebuffer-bus-invalid.log"; then
    printf 'Framebuffer bus lifecycle invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/framebuffer-bus-invalid.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/framebuffer-platform-base.config"
printf '\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FRAMEBUFFER=y\nCONFIG_BCM2835_FRAMEBUFFER_SURFACE=y\nCONFIG_RASPI4B_FRAMEBUFFER_BUS=y\nCONFIG_RASPI4B_FRAMEBUFFER_PLATFORM=y\n' \
  >>"${TMP_DIR}/framebuffer-platform-base.config"
for missing in RASPI4B_FRAMEBUFFER_BUS DEVICE_TREE LIBC_FDT BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/framebuffer-platform-base.config" \
      "${TMP_DIR}/framebuffer-platform-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/framebuffer-platform-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/framebuffer-platform-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/framebuffer-platform-base.config" \
      >"${TMP_DIR}/framebuffer-platform-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-platform-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-platform-invalid.config" \
       >"${TMP_DIR}/framebuffer-platform-invalid.log" 2>&1 ||
     ! grep -Fq 'Framebuffer platform requires' "${TMP_DIR}/framebuffer-platform-invalid.log"; then
    printf 'Framebuffer platform invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/framebuffer-platform-invalid.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/framebuffer-early-base.config"
printf '\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FRAMEBUFFER=y\nCONFIG_RASPI4B_FRAMEBUFFER_EARLY=y\n' \
  >>"${TMP_DIR}/framebuffer-early-base.config"
for missing in BCM2835_FRAMEBUFFER DEVICE_TREE LIBC_FDT BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/framebuffer-early-base.config" \
      "${TMP_DIR}/framebuffer-early-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/framebuffer-early-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/framebuffer-early-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/framebuffer-early-base.config" \
      >"${TMP_DIR}/framebuffer-early-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-early-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-early-invalid.config" \
       >"${TMP_DIR}/framebuffer-early-invalid.log" 2>&1 ||
     ! grep -Fq 'Early framebuffer reservation requires' "${TMP_DIR}/framebuffer-early-invalid.log"; then
    printf 'Early framebuffer reservation invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/framebuffer-early-invalid.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/framebuffer-selftest-base.config"
printf '\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FRAMEBUFFER=y\nCONFIG_BCM2835_FRAMEBUFFER_SURFACE=y\nCONFIG_RASPI4B_FRAMEBUFFER_BUS=y\nCONFIG_RASPI4B_FRAMEBUFFER_PLATFORM=y\nCONFIG_RASPI4B_FRAMEBUFFER_EARLY=y\nCONFIG_RASPI4B_FRAMEBUFFER_SELFTEST=y\n' \
  >>"${TMP_DIR}/framebuffer-selftest-base.config"
for missing in RASPI4B_FRAMEBUFFER_EARLY RASPI4B_FRAMEBUFFER_PLATFORM; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/framebuffer-selftest-base.config" \
    >"${TMP_DIR}/framebuffer-selftest-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-selftest-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-selftest-invalid.config" \
       >"${TMP_DIR}/framebuffer-selftest-invalid.log" 2>&1 ||
     ! grep -Fq 'Framebuffer diagnostic requires' "${TMP_DIR}/framebuffer-selftest-invalid.log"; then
    printf 'Framebuffer diagnostic invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/framebuffer-selftest-invalid.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/framebuffer-dev-missing.config"
printf '\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FRAMEBUFFER=y\nCONFIG_BCM2835_FRAMEBUFFER_DEV=y\n' \
  >>"${TMP_DIR}/framebuffer-dev-missing.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-dev-missing" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-dev-missing.config" \
     >"${TMP_DIR}/framebuffer-dev-missing.log" 2>&1 ||
   ! grep -Fq 'BCM2835_FRAMEBUFFER_DEV requires' "${TMP_DIR}/framebuffer-dev-missing.log"; then
  printf 'Framebuffer device missing surface dependency was not rejected.\n' >&2
  cat "${TMP_DIR}/framebuffer-dev-missing.log" >&2; exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/framebuffer-board-dev-base.config"
printf '\nCONFIG_BCM2835_MAILBOX=y\nCONFIG_BCM2835_FRAMEBUFFER=y\nCONFIG_BCM2835_FRAMEBUFFER_SURFACE=y\nCONFIG_BCM2835_FRAMEBUFFER_DEV=y\nCONFIG_RASPI4B_FRAMEBUFFER_BUS=y\nCONFIG_RASPI4B_FRAMEBUFFER_PLATFORM=y\nCONFIG_RASPI4B_FRAMEBUFFER_EARLY=y\nCONFIG_RASPI4B_FRAMEBUFFER_DEV=y\n' \
  >>"${TMP_DIR}/framebuffer-board-dev-base.config"
for missing in RASPI4B_FRAMEBUFFER_EARLY RASPI4B_FRAMEBUFFER_PLATFORM BCM2835_FRAMEBUFFER_DEV SELFTEST; do
  if [[ "${missing}" == SELFTEST ]]; then
    cp "${TMP_DIR}/framebuffer-board-dev-base.config" \
      "${TMP_DIR}/framebuffer-board-dev-invalid.config"
    printf '\nCONFIG_RASPI4B_FRAMEBUFFER_SELFTEST=y\n' \
      >>"${TMP_DIR}/framebuffer-board-dev-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/framebuffer-board-dev-base.config" \
      >"${TMP_DIR}/framebuffer-board-dev-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/framebuffer-board-dev-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/framebuffer-board-dev-invalid.config" \
       >"${TMP_DIR}/framebuffer-board-dev-invalid.log" 2>&1 ||
     ! grep -Fq 'Framebuffer device requires' "${TMP_DIR}/framebuffer-board-dev-invalid.log"; then
    printf 'Framebuffer board device invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/framebuffer-board-dev-invalid.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/i2s-bus-base.config"
printf '\nCONFIG_RASPI4B_I2S_RESOURCES=y\nCONFIG_BCM2835_I2S=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_I2S_BUS=y\n' \
  >>"${TMP_DIR}/i2s-bus-base.config"
for missing in RASPI4B_I2S_RESOURCES BCM2835_I2S RASPI4B_PINCTRL \
  BCM2711_PINCTRL BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/i2s-bus-base.config" \
      "${TMP_DIR}/i2s-bus-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/i2s-bus-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/i2s-bus-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2s-bus-base.config" \
      >"${TMP_DIR}/i2s-bus-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2s-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2s-bus-invalid.config" \
       >"${TMP_DIR}/i2s-bus-invalid.log" 2>&1 ||
     ! grep -Fq 'I2S bus lifecycle requires' "${TMP_DIR}/i2s-bus-invalid.log"; then
    printf 'I2S bus lifecycle invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2s-bus-invalid.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/i2s-clock-base.config"
printf '\nCONFIG_RASPI4B_I2S_RESOURCES=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_I2S_CLOCK_ADAPTER=y\n' \
  >>"${TMP_DIR}/i2s-clock-base.config"
for missing in RASPI4B_I2S_RESOURCES BCM2711_CPRMAN BUILD_FLAT SMP; do
  if [[ "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/i2s-clock-base.config" \
      "${TMP_DIR}/i2s-clock-invalid.config"
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/i2s-clock-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2s-clock-base.config" \
      >"${TMP_DIR}/i2s-clock-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2s-clock-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2s-clock-invalid.config" \
       >"${TMP_DIR}/i2s-clock-invalid.log" 2>&1 ||
     ! grep -Fq 'I2S clock adapter requires' "${TMP_DIR}/i2s-clock-invalid.log"; then
    printf 'I2S clock adapter invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2s-clock-invalid.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/i2s-device-base.config"
printf '\nCONFIG_RASPI4B_I2S_RESOURCES=y\nCONFIG_BCM2835_I2S=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_RASPI4B_I2S_BUS=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_I2S_CLOCK_ADAPTER=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_GPIO_LED=y\nCONFIG_REGULATOR_GPIO=y\nCONFIG_FIRMWARE_CLOCK=y\nCONFIG_FIRMWARE_RESET=y\nCONFIG_RASPI4B_I2S_DEVICE=y\n' \
  >>"${TMP_DIR}/i2s-device-base.config"
for missing in RASPI4B_I2S_BUS RASPI4B_I2S_CLOCK_ADAPTER BCM2711_CPRMAN RASPI4B_PINCTRL BCM2711_PINCTRL RASPI4B_FIRMWARE BUILD_FLAT SMP; do
  if [[ "${missing}" == SMP ]]; then
    cp "${TMP_DIR}/i2s-device-base.config" "${TMP_DIR}/i2s-device-invalid.config"
    printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/i2s-device-invalid.config"
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2s-device-base.config" \
      >"${TMP_DIR}/i2s-device-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2s-device-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2s-device-invalid.config" \
       >"${TMP_DIR}/i2s-device-invalid.log" 2>&1 ||
     ! grep -Fq 'I2S device composition requires' "${TMP_DIR}/i2s-device-invalid.log"; then
    printf 'I2S device invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2s-device-invalid.log" >&2; exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pwm-bus-base.config"
printf '\nCONFIG_RASPI4B_PWM_RESOURCES=y\nCONFIG_BCM2711_PWM=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_PWM_BUS=y\n' \
  >>"${TMP_DIR}/pwm-bus-base.config"
for missing in RASPI4B_PWM_RESOURCES BCM2711_PWM RASPI4B_PINCTRL \
  BCM2711_PINCTRL BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/pwm-bus-base.config" "${TMP_DIR}/pwm-bus-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/pwm-bus-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/pwm-bus-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/pwm-bus-base.config" \
      >"${TMP_DIR}/pwm-bus-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pwm-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pwm-bus-invalid.config" \
       >"${TMP_DIR}/pwm-bus-invalid.log" 2>&1 ||
     ! grep -Fq 'PWM bus lifecycle requires' "${TMP_DIR}/pwm-bus-invalid.log"; then
    printf 'PWM bus lifecycle invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/pwm-bus-invalid.log" >&2; exit 1
  fi
done
cp "${TMP_DIR}/pwm-bus-base.config" "${TMP_DIR}/pwm-clock-base.config"
printf '\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_RASPI4B_PWM_CLOCK=y\n' \
  >>"${TMP_DIR}/pwm-clock-base.config"
sed '/^CONFIG_BCM2711_CPRMAN=y$/d' "${TMP_DIR}/pwm-clock-base.config" \
  >"${TMP_DIR}/pwm-clock-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pwm-clock-invalid" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pwm-clock-invalid.config" \
     >"${TMP_DIR}/pwm-clock-invalid.log" 2>&1 ||
   ! grep -Fq 'PWM clock adapter requires' \
     "${TMP_DIR}/pwm-clock-invalid.log"; then
  printf 'PWM clock adapter without CPRMAN was not rejected.\n' >&2
  cat "${TMP_DIR}/pwm-clock-invalid.log" >&2; exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pwm-session-alone.config"
printf '\nCONFIG_RASPI4B_PWM_SESSION=y\n' \
  >>"${TMP_DIR}/pwm-session-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pwm-session-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pwm-session-alone.config" \
     >"${TMP_DIR}/pwm-session-alone.log" 2>&1 ||
   ! grep -Fq 'PWM session requires RASPI4B_PWM_BOARD' \
     "${TMP_DIR}/pwm-session-alone.log"; then
  printf 'PWM session without board provider was not rejected.\n' >&2
  cat "${TMP_DIR}/pwm-session-alone.log" >&2; exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/pwm-cli-alone.config"
printf '\nCONFIG_RASPI4B_PWM_CLI=y\n' \
  >>"${TMP_DIR}/pwm-cli-alone.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pwm-cli-alone" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/pwm-cli-alone.config" \
     >"${TMP_DIR}/pwm-cli-alone.log" 2>&1 ||
   ! grep -Fq 'PWM shell command requires RASPI4B_PWM_SESSION' \
     "${TMP_DIR}/pwm-cli-alone.log"; then
  printf 'PWM shell command without session was not rejected.\n' >&2
  cat "${TMP_DIR}/pwm-cli-alone.log" >&2; exit 1
fi
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bt-platform-base.config"
printf '\nCONFIG_RASPI4B_BT_RESOURCES=y\nCONFIG_BCM2835_AUX_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_BT_BUS=y\nCONFIG_BCM2835_AUX_GATE=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_RASPI4B_BT_PLATFORM=y\n' \
  >>"${TMP_DIR}/bt-platform-base.config"
for missing in RASPI4B_BT_BUS BCM2835_AUX_GATE BCM2711_CPRMAN \
  BCM2835_FIRMWARE_GPIO; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/bt-platform-base.config" \
    >"${TMP_DIR}/bt-platform-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bt-platform-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/bt-platform-invalid.config" \
       >"${TMP_DIR}/bt-platform-invalid.log" 2>&1 ||
     ! grep -Fq 'Bluetooth platform provider requires' "${TMP_DIR}/bt-platform-invalid.log"; then
    printf 'Bluetooth platform invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/bt-platform-invalid.log" >&2; exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bt-device-base.config"
printf '\nCONFIG_RASPI4B_BT_RESOURCES=y\nCONFIG_BCM2835_AUX_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_BT_BUS=y\nCONFIG_BCM2835_AUX_GATE=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_RASPI4B_BT_PLATFORM=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_RASPI4B_BT_DEVICE=y\n' \
  >>"${TMP_DIR}/bt-device-base.config"
for missing in RASPI4B_FIRMWARE; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/bt-device-base.config" \
    >"${TMP_DIR}/bt-device-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bt-device-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/bt-device-invalid.config" \
       >"${TMP_DIR}/bt-device-invalid.log" 2>&1 ||
     ! grep -Fq 'Bluetooth device requires' "${TMP_DIR}/bt-device-invalid.log"; then
    printf 'Bluetooth device invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/bt-device-invalid.log" >&2; exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bt-hci-base.config"
printf '\nCONFIG_RASPI4B_BT_RESOURCES=y\nCONFIG_BCM2835_AUX_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_BT_BUS=y\nCONFIG_BCM2835_AUX_GATE=y\nCONFIG_BCM2711_CPRMAN=y\nCONFIG_BCM2835_FIRMWARE_GPIO=y\nCONFIG_RASPI4B_BT_PLATFORM=y\nCONFIG_RASPI4B_FIRMWARE=y\nCONFIG_RASPI4B_BT_DEVICE=y\nCONFIG_HCI_H4=y\nCONFIG_HCI_FLOW_CONTROL=y\nCONFIG_HCI_TRANSPORT=y\nCONFIG_HCI_ACL_TX=y\nCONFIG_HCI_CONTROLLER=y\nCONFIG_RASPI4B_BT_HCI=y\n' \
  >>"${TMP_DIR}/bt-hci-base.config"
for missing in RASPI4B_BT_DEVICE HCI_CONTROLLER HCI_ACL_TX; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/bt-hci-base.config" \
    >"${TMP_DIR}/bt-hci-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bt-hci-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/bt-hci-invalid.config" \
       >"${TMP_DIR}/bt-hci-invalid.log" 2>&1 ||
     ! grep -Eq 'Bluetooth (HCI adapter|device) requires' "${TMP_DIR}/bt-hci-invalid.log"; then
    printf 'Bluetooth HCI adapter invalid dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/bt-hci-invalid.log" >&2; exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bt-firmware-resource-invalid.config"
printf '\nCONFIG_HCI_H4=y\nCONFIG_HCI_TRANSPORT=y\nCONFIG_HCI_CONTROLLER=y\nCONFIG_HCI_BCM_PATCH=y\nCONFIG_HCI_BCM_BRINGUP=y\nCONFIG_RASPI4B_BT_FIRMWARE_RESOURCE=y\n' \
  >>"${TMP_DIR}/bt-firmware-resource-invalid.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bt-firmware-no-source" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/bt-firmware-resource-invalid.config" \
     >"${TMP_DIR}/bt-firmware-invalid.log" 2>&1 ||
   ! grep -Fq 'Bluetooth firmware resource requires' "${TMP_DIR}/bt-firmware-invalid.log"; then
  printf 'Bluetooth firmware resource without generated source was not rejected.\n' >&2
  cat "${TMP_DIR}/bt-firmware-invalid.log" >&2; exit 1
fi
for missing in DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/pwm-resources-missing.config"
  printf '\nCONFIG_RASPI4B_PWM_RESOURCES=y\n' \
    >>"${TMP_DIR}/pwm-resources-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/pwm-resources-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/pwm-resources-missing.config" \
       >"${TMP_DIR}/pwm-resources-missing.log" 2>&1 ||
     ! grep -Fq 'PWM resource validation requires' "${TMP_DIR}/pwm-resources-missing.log"; then
    printf 'PWM resource validation missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/pwm-resources-missing.log" >&2; exit 1
  fi
done
for missing in DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/i2s-resources-missing.config"
  printf '\nCONFIG_RASPI4B_I2S_RESOURCES=y\n' \
    >>"${TMP_DIR}/i2s-resources-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2s-resources-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2s-resources-missing.config" \
       >"${TMP_DIR}/i2s-resources-missing.log" 2>&1 ||
     ! grep -Fq 'I2S resource validation requires' "${TMP_DIR}/i2s-resources-missing.log"; then
    printf 'I2S resource validation missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2s-resources-missing.log" >&2; exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/aux-spi-bus-base.config"
printf '\nCONFIG_RASPI4B_AUX_SPI_RESOURCES=y\nCONFIG_BCM2711_AUX_SPI=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_AUX_SPI_BUS=y\n' \
  >>"${TMP_DIR}/aux-spi-bus-base.config"
for missing in RASPI4B_AUX_SPI_RESOURCES BCM2711_AUX_SPI RASPI4B_PINCTRL \
  BCM2711_PINCTRL BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/aux-spi-bus-base.config" "${TMP_DIR}/aux-spi-bus-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/aux-spi-bus-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/aux-spi-bus-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/aux-spi-bus-base.config" \
      >"${TMP_DIR}/aux-spi-bus-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/aux-spi-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/aux-spi-bus-invalid.config" \
       >"${TMP_DIR}/aux-spi-bus-invalid.log" 2>&1 ||
     ! grep -Fq 'AUX SPI bus lifecycle requires' "${TMP_DIR}/aux-spi-bus-invalid.log"; then
    printf 'AUX SPI bus lifecycle invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/aux-spi-bus-invalid.log" >&2; exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bt-bus-base.config"
printf '\nCONFIG_RASPI4B_BT_RESOURCES=y\nCONFIG_BCM2835_AUX_UART=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_BT_BUS=y\n' \
  >>"${TMP_DIR}/bt-bus-base.config"
for missing in RASPI4B_BT_RESOURCES BCM2835_AUX_UART RASPI4B_PINCTRL \
  BCM2711_PINCTRL BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/bt-bus-base.config" "${TMP_DIR}/bt-bus-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/bt-bus-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/bt-bus-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/bt-bus-base.config" \
      >"${TMP_DIR}/bt-bus-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bt-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/bt-bus-invalid.config" \
       >"${TMP_DIR}/bt-bus-invalid.log" 2>&1 ||
     ! grep -Fq 'Bluetooth bus lifecycle requires' "${TMP_DIR}/bt-bus-invalid.log"; then
    printf 'Bluetooth bus lifecycle invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/bt-bus-invalid.log" >&2; exit 1
  fi
done
for missing in DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/spi-resources-missing.config"
  printf '\nCONFIG_RASPI4B_SPI_RESOURCES=y\n' \
    >>"${TMP_DIR}/spi-resources-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-resources-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-resources-missing.config" \
       >"${TMP_DIR}/spi-resources-missing.log" 2>&1 ||
     ! grep -Fq 'SPI resource validation requires' "${TMP_DIR}/spi-resources-missing.log"; then
    printf 'SPI resource validation missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/spi-resources-missing.log" >&2; exit 1
  fi
done
for missing in DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/aux-spi-resources-missing.config"
  printf '\nCONFIG_RASPI4B_AUX_SPI_RESOURCES=y\n' \
    >>"${TMP_DIR}/aux-spi-resources-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/aux-spi-resources-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/aux-spi-resources-missing.config" \
       >"${TMP_DIR}/aux-spi-resources-missing.log" 2>&1 ||
     ! grep -Fq 'AUX SPI resource validation requires' "${TMP_DIR}/aux-spi-resources-missing.log"; then
    printf 'AUX SPI resource validation missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/aux-spi-resources-missing.log" >&2; exit 1
  fi
done
for missing in DEVICE_TREE LIBC_FDT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/i2c-resources-missing.config"
  printf '\nCONFIG_RASPI4B_I2C_RESOURCES=y\n' \
    >>"${TMP_DIR}/i2c-resources-missing.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2c-resources-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2c-resources-missing.config" \
       >"${TMP_DIR}/i2c-resources-missing.log" 2>&1 ||
     ! grep -Fq 'I2C resource validation requires' "${TMP_DIR}/i2c-resources-missing.log"; then
    printf 'I2C resource validation missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2c-resources-missing.log" >&2
    exit 1
  fi
done
for missing in BCM2711_BSC ARCH_ARM64 BUILD_FLAT; do
  sed "/^CONFIG_${missing}=y$/d" \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
    >"${TMP_DIR}/bsc-master-missing.config"
  printf '\nCONFIG_BCM2711_BSC_MASTER=y\n' >>"${TMP_DIR}/bsc-master-missing.config"
  if [[ "${missing}" != BCM2711_BSC ]]; then
    printf 'CONFIG_BCM2711_BSC=y\n' >>"${TMP_DIR}/bsc-master-missing.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bsc-master-missing-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/bsc-master-missing.config" \
       >"${TMP_DIR}/bsc-master-missing.log" 2>&1 ||
     ! grep -Fq 'BCM2711_BSC_MASTER requires' "${TMP_DIR}/bsc-master-missing.log"; then
    printf 'BSC master missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/bsc-master-missing.log" >&2
    exit 1
  fi
done
cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/bsc-master-smp.config"
printf '\nCONFIG_BCM2711_BSC=y\nCONFIG_BCM2711_BSC_MASTER=y\nCONFIG_SMP=y\n' \
  >>"${TMP_DIR}/bsc-master-smp.config"
if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/bsc-master-smp" \
     -DSINXOS_TRUE_KERNEL_DEBUG=ON \
     -DSINXOS_CONFIG_FILE="${TMP_DIR}/bsc-master-smp.config" \
     >"${TMP_DIR}/bsc-master-smp.log" 2>&1 ||
   ! grep -Fq 'BCM2711_BSC_MASTER requires' "${TMP_DIR}/bsc-master-smp.log"; then
  printf 'BSC master unsupported SMP configuration was not rejected.\n' >&2
  cat "${TMP_DIR}/bsc-master-smp.log" >&2
  exit 1
fi

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/i2c-bus-base.config"
printf '\nCONFIG_RASPI4B_I2C_RESOURCES=y\nCONFIG_BCM2711_BSC=y\nCONFIG_BCM2711_BSC_MASTER=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_I2C_BUS=y\n' \
  >>"${TMP_DIR}/i2c-bus-base.config"
for missing in RASPI4B_I2C_RESOURCES BCM2711_BSC_MASTER RASPI4B_PINCTRL \
  BCM2711_PINCTRL BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/i2c-bus-base.config" "${TMP_DIR}/i2c-bus-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/i2c-bus-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/i2c-bus-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2c-bus-base.config" \
      >"${TMP_DIR}/i2c-bus-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2c-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2c-bus-invalid.config" \
       >"${TMP_DIR}/i2c-bus-invalid.log" 2>&1 ||
     ! grep -Fq 'I2C bus lifecycle requires' "${TMP_DIR}/i2c-bus-invalid.log"; then
    printf 'I2C bus lifecycle invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2c-bus-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/i2c-device-base.config"
printf '\nCONFIG_RASPI4B_I2C_RESOURCES=y\nCONFIG_BCM2711_BSC=y\nCONFIG_BCM2711_BSC_MASTER=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_I2C_DRIVER=y\nCONFIG_RASPI4B_I2C_BUS=y\nCONFIG_RASPI4B_I2C_DEVICE=y\n' \
  >>"${TMP_DIR}/i2c-device-base.config"
for missing in RASPI4B_I2C_BUS I2C_DRIVER; do
  sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/i2c-device-base.config" \
    >"${TMP_DIR}/i2c-device-invalid.config"
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/i2c-device-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/i2c-device-invalid.config" \
       >"${TMP_DIR}/i2c-device-invalid.log" 2>&1 ||
     ! grep -Fq 'I2C device requires' "${TMP_DIR}/i2c-device-invalid.log"; then
    printf 'I2C device missing dependency %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/i2c-device-invalid.log" >&2
    exit 1
  fi
done

cp "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" \
  "${TMP_DIR}/spi-bus-base.config"
printf '\nCONFIG_RASPI4B_SPI_RESOURCES=y\nCONFIG_BCM2711_SPI=y\nCONFIG_SPI_EXCHANGE=y\nCONFIG_BCM2711_SPI_MASTER=y\nCONFIG_RASPI4B_PINCTRL=y\nCONFIG_BCM2711_PINCTRL=y\nCONFIG_RASPI4B_SPI_BUS=y\n' \
  >>"${TMP_DIR}/spi-bus-base.config"
for missing in RASPI4B_SPI_RESOURCES BCM2711_SPI_MASTER RASPI4B_PINCTRL \
  BCM2711_PINCTRL BUILD_FLAT SMP QEMU; do
  if [[ "${missing}" == SMP || "${missing}" == QEMU ]]; then
    cp "${TMP_DIR}/spi-bus-base.config" "${TMP_DIR}/spi-bus-invalid.config"
    if [[ "${missing}" == SMP ]]; then
      printf '\nCONFIG_SMP=y\n' >>"${TMP_DIR}/spi-bus-invalid.config"
    else
      printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' \
        >>"${TMP_DIR}/spi-bus-invalid.config"
    fi
  else
    sed "/^CONFIG_${missing}=y$/d" "${TMP_DIR}/spi-bus-base.config" \
      >"${TMP_DIR}/spi-bus-invalid.config"
  fi
  if "${REAL_CMAKE}" -S "${ROOT_DIR}" -B "${TMP_DIR}/spi-bus-${missing}" \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${TMP_DIR}/spi-bus-invalid.config" \
       >"${TMP_DIR}/spi-bus-invalid.log" 2>&1 ||
     ! grep -Fq 'SPI bus lifecycle requires' "${TMP_DIR}/spi-bus-invalid.log"; then
    printf 'SPI bus lifecycle invalid dependency/config %s was not rejected.\n' "${missing}" >&2
    cat "${TMP_DIR}/spi-bus-invalid.log" >&2
    exit 1
  fi
done

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rng200-test \
  >"${TMP_DIR}/rng200.log" 2>&1
rng_config="${TEST_ROOT}/_build/raspi4b-cli-rng200-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_RNG200_SELFTEST=y' "${rng_config}" ||
   ! grep -Fxq 'CONFIG_RASPI4B_RNG200=y' "${rng_config}" ||
   ! grep -Fxq 'CONFIG_BCM_RNG200=y' "${rng_config}" ||
   grep -Fxq 'CONFIG_BCM_RNG200=y' "${qemu_config}" ||
   "${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --rng200-test \
     >"${TMP_DIR}/rng200-qemu.log" 2>&1; then
  printf 'RNG200 diagnostic was not isolated to hardware builds.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --rng200 \
  >"${TMP_DIR}/rng200-device.log" 2>&1
rng_device_config="${TEST_ROOT}/_build/raspi4b-cli-rng200/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_RNG200=y' "${rng_device_config}" ||
   ! grep -Fxq 'CONFIG_BCM_RNG200=y' "${rng_device_config}" ||
   grep -Fxq 'CONFIG_RASPI4B_RNG200_SELFTEST=y' "${rng_device_config}"; then
  printf 'RNG200 device configuration was not isolated from its self-test.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --net-test \
  >"${TMP_DIR}/net.log" 2>&1
net_config="${TEST_ROOT}/_build/raspi4b-qemu-cli-net-test/seen.config"
if ! grep -Fxq 'CONFIG_RASPI4B_NET_SELFTEST=y' "${net_config}" ||
   ! grep -Fxq 'CONFIG_NET=y' "${net_config}" ||
   ! grep -Fxq 'CONFIG_NETDEV_LATEINIT=y' "${net_config}" ||
   ! grep -Fxq 'CONFIG_NET_IPv4=y' "${net_config}" ||
   ! grep -Fxq 'CONFIG_NET_UDP=y' "${net_config}" ||
   ! grep -Fxq 'CONFIG_MM_IOB=y' "${net_config}" ||
   grep -Fxq 'CONFIG_NET=y' "${qemu_config}"; then
  printf 'Network self-test configuration was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --loopback-test \
  >"${TMP_DIR}/loopback.log" 2>&1
loopback_config="${TEST_ROOT}/_build/raspi4b-cli-net-test-loopback/seen.config"
for option in CONFIG_NET_LOOPBACK=y CONFIG_RASPI4B_LOOPBACK_SELFTEST=y \
              CONFIG_NET_SOCKOPTS=y CONFIG_SCHED_WORKQUEUE=y \
              CONFIG_SCHED_HPNTHREADS=1 CONFIG_SCHED_HPWORKSTACKSIZE=8192; do
  if ! grep -Fxq "${option}" "${loopback_config}" ||
     grep -Fxq "${option}" "${net_config}"; then
    printf 'Loopback self-test dependency not isolated: %s\n' "${option}" >&2
    exit 1
  fi
done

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

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --legacy-ticks --evidence \
  >"${TMP_DIR}/evidence.log" 2>&1
evidence="${TEST_ROOT}/_build/raspi4b-qemu-cli-legacy-ticks-evidence"
if ! cmp -s "${qemu_config}" "${evidence}/seen.config" ||
   ! grep -Fxq -- '-DSINXOS_PERIODIC_TICKS=legacy' "${evidence}/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_LINK_EVIDENCE=1' "${evidence}/seen.cmake-options" ||
   ! grep -Fxq -- '-DCMAKE_EXPORT_COMPILE_COMMANDS=1' "${evidence}/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_PERIODIC_TICKS=batched' \
     "${TEST_ROOT}/_build/raspi4b-qemu-cli/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_LINK_EVIDENCE=0' \
     "${TEST_ROOT}/_build/raspi4b-qemu-cli/seen.cmake-options" ||
   ! cmp -s "${TMP_DIR}/original-config" "${TEST_ROOT}/.config"; then
  printf 'Tick comparison or evidence build was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sinxos-irq --evidence \
  >"${TMP_DIR}/irq-evidence.log" 2>&1
irq_evidence="${TEST_ROOT}/_build/raspi4b-qemu-cli-sinxos-irq-evidence"
if ! cmp -s "${qemu_config}" "${irq_evidence}/seen.config" ||
   ! grep -Fxq -- '-DSINXOS_IRQ_STATE=sinxos' "${irq_evidence}/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_IRQ_STATE=legacy' \
     "${TEST_ROOT}/_build/raspi4b-qemu-cli/seen.cmake-options" ||
   ! cmp -s "${TMP_DIR}/original-config" "${TEST_ROOT}/.config"; then
  printf 'IRQ state selection was not isolated.\n' >&2
  exit 1
fi

"${TEST_ROOT}/scripts/build_rpi4b_cli.sh" --qemu --sinxos-irq --sinxos-dispatch \
  >"${TMP_DIR}/dispatch-evidence.log" 2>&1
dispatch="${TEST_ROOT}/_build/raspi4b-qemu-cli-sinxos-irq-sinxos-dispatch"
if ! cmp -s "${qemu_config}" "${dispatch}/seen.config" ||
   ! grep -Fxq -- '-DSINXOS_IRQ_DISPATCH=sinxos' "${dispatch}/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_IRQ_STATE=sinxos' "${dispatch}/seen.cmake-options" ||
   ! grep -Fxq -- '-DSINXOS_IRQ_DISPATCH=legacy' \
     "${TEST_ROOT}/_build/raspi4b-qemu-cli/seen.cmake-options"; then
  printf 'IRQ dispatch selection was not isolated.\n' >&2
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
set(CONFIG_LIBC_FDT_DTC_SHA256
    "248e2fb5ca10023001256170207475f0ebf10a2952b542e0f8d5f3a7ea6148dc"
    CACHE STRING "DTC archive digest")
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

(
  cd "${TMP_DIR}"
  "${REAL_CMAKE}" -E tar cf "${TMP_DIR}/dtc.zip" --format=zip fdt-source
)
fixture_hash="$(sha256sum "${TMP_DIR}/dtc.zip" | cut -d ' ' -f 1)"
sed -i "s|https://codeload.github.com/dgibson/dtc/zip/refs/tags/v\${VERSION}|file://${TMP_DIR}/dtc.zip|" \
  "${fixture}/fdt/CMakeLists.txt"
if ! "${REAL_CMAKE}" -S "${fixture}" -B "${TMP_DIR}/fdt-verified" \
     -DCONFIG_LIBC_FDT_DTC_SHA256="${fixture_hash}" \
     >"${TMP_DIR}/fdt-verified.log" 2>&1 ||
   ! "${REAL_CMAKE}" --build "${TMP_DIR}/fdt-verified" \
     >>"${TMP_DIR}/fdt-verified.log" 2>&1; then
  cat "${TMP_DIR}/fdt-verified.log"
  printf 'DTC archive with correct SHA-256 was not accepted.\n' >&2
  exit 1
fi

if "${REAL_CMAKE}" -S "${fixture}" -B "${TMP_DIR}/fdt-tampered" \
     -DCONFIG_LIBC_FDT_DTC_SHA256=0000000000000000000000000000000000000000000000000000000000000000 \
     >"${TMP_DIR}/fdt-tampered.log" 2>&1 ||
   ! grep -Fq 'does not match expected value' "${TMP_DIR}/fdt-tampered.log"; then
  cat "${TMP_DIR}/fdt-tampered.log"
  printf 'DTC archive with incorrect SHA-256 was not rejected.\n' >&2
  exit 1
fi

for invalid in "" "not-a-sha256"; do
  if "${REAL_CMAKE}" -S "${fixture}" -B "${TMP_DIR}/fdt-invalid" \
       -DCONFIG_LIBC_FDT_DTC_SHA256="${invalid}" \
       >"${TMP_DIR}/fdt-invalid.log" 2>&1 ||
     ! grep -Fq 'CONFIG_LIBC_FDT_DTC_SHA256 must be' "${TMP_DIR}/fdt-invalid.log"; then
    cat "${TMP_DIR}/fdt-invalid.log"
    printf 'Missing or malformed DTC archive digest was not rejected.\n' >&2
    exit 1
  fi
done

printf 'Raspberry Pi 4B build configuration isolation tests passed.\n'
