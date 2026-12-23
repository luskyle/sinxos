#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp /tmp/rpivid-csi-resources-test.XXXXXX)"
fixture="$(mktemp /tmp/rpivid-csi-fixture.XXXXXX)"
camera_fixture="$(mktemp /tmp/rpivid-camera-fixture.XXXXXX)"
camera_binary="$(mktemp /tmp/rpivid-camera-resource-test.XXXXXX)"
unicam_binary="$(mktemp /tmp/rpivid-unicam-core-test.XXXXXX)"
device_binary="$(mktemp /tmp/rpivid-unicam-device-test.XXXXXX)"
native_binary="$(mktemp /tmp/rpivid-unicam-native-test.XXXXXX)"
controller_binary="$(mktemp /tmp/rpivid-unicam-controller-test.XXXXXX)"
irq_binary="$(mktemp /tmp/rpivid-unicam-irq-test.XXXXXX)"
irq_binding_binary="$(mktemp /tmp/rpivid-raspi4b-unicam-irq-test.XXXXXX)"
sensor_binary="$(mktemp /tmp/rpivid-camera-sensor-test.XXXXXX)"
probe_binary="$(mktemp /tmp/rpivid-camera-probe-test.XXXXXX)"
probe_object="$(mktemp /tmp/rpivid-camera-probe.XXXXXX.o)"
capture_binary="$(mktemp /tmp/rpivid-camera-capture-test.XXXXXX)"
buffers_binary="$(mktemp /tmp/rpivid-camera-buffers-test.XXXXXX)"
stream_binary="$(mktemp /tmp/rpivid-unicam-stream-test.XXXXXX)"
capture_dev_binary="$(mktemp /tmp/rpivid-camera-capture-dev-test.XXXXXX)"
binding_binary="$(mktemp /tmp/rpivid-camera-capture-binding-test.XXXXXX)"
stream_binding_binary="$(mktemp /tmp/rpivid-camera-stream-binding-test.XXXXXX)"
service_binary="$(mktemp /tmp/rpivid-camera-capture-service-test.XXXXXX)"
camera_shell_binary="$(mktemp /tmp/rpivid-camera-capture-shell-test.XXXXXX)"
native_object="$(mktemp /tmp/rpivid-unicam-native.XXXXXX.o)"
core_object="$(mktemp /tmp/rpivid-unicam-core.XXXXXX.o)"
device_object="$(mktemp /tmp/rpivid-unicam-device.XXXXXX.o)"
controller_object="$(mktemp /tmp/rpivid-unicam-controller.XXXXXX.o)"
mutation_dir="$(mktemp -d /tmp/rpivid-unicam-mutations.XXXXXX)"
trap 'rm -f -- "${binary}" "${fixture}" "${camera_fixture}" "${camera_binary}" "${unicam_binary}" "${device_binary}" "${native_binary}" "${controller_binary}" "${irq_binary}" "${irq_binding_binary}" "${sensor_binary}" "${probe_binary}" "${probe_object}" "${capture_binary}" "${buffers_binary}" "${stream_binary}" "${capture_dev_binary}" "${binding_binary}" "${stream_binding_binary}" "${service_binary}" "${camera_shell_binary}" "${native_object}" "${core_object}" "${device_object}" "${controller_object}"; rm -rf -- "${mutation_dir}"' EXIT

if [[ ${SINXOS_DTINFO_LIBFDT_DIR+x} ]]; then
  libfdt="${SINXOS_DTINFO_LIBFDT_DIR}"
elif [[ -f "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" ]]; then
  libfdt="${root}/libs/libc/fdt/dtc/libfdt"
else
  libfdt="${root}/_build/raspi4b-cli/_deps/dtc-src/libfdt"
fi
for file in "${libfdt}/libfdt.h" "${libfdt}/fdt.c"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing libfdt source: %s\n' "${file}" >&2
    exit 2
  fi
done

dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/csi/fixture.dts"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}" -I"${root}/tests/genet/include" -I"${libfdt}" \
  "${root}/tests/csi/test_csi_dsi_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" "${libfdt}/fdt_strerror.c" \
  "${libfdt}/fdt_empty_tree.c" "${libfdt}/fdt_addresses.c" \
  "${libfdt}/fdt_overlay.c" "${libfdt}/fdt_check.c" \
  -o "${binary}"

base_dtb="${1:-${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb}"
if [[ -f "${base_dtb}" ]]; then
  "${binary}" "${fixture}" "${base_dtb}"
else
  "${binary}" "${fixture}"
fi

dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -Wno-reg_format \
  -Wno-ranges_format -I dts -O dtb -o "${camera_fixture}" \
  "${root}/tests/csi/camera_fixture.dts"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}/tests/i2c/include" \
  -I"${root}" -I"${libfdt}" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_camera_sensor_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_sensor_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" "${libfdt}/fdt_strerror.c" \
  "${libfdt}/fdt_empty_tree.c" "${libfdt}/fdt_addresses.c" \
  "${libfdt}/fdt_overlay.c" "${libfdt}/fdt_check.c" \
  -o "${camera_binary}"
"${camera_binary}" "${camera_fixture}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/pmu/include" \
  -I"${root}/drivers/media" "${root}/tests/csi/test_bcm2835_unicam.c" \
  "${root}/drivers/media/bcm2835_unicam.c" -o "${unicam_binary}"
"${unicam_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/pmu/include" \
  -I"${root}/drivers/media" "${root}/tests/csi/test_bcm2835_unicam_device.c" \
  "${root}/drivers/media/bcm2835_unicam_device.c" \
  "${root}/drivers/media/bcm2835_unicam.c" -o "${device_binary}"
"${device_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/genet/include" \
  -I"${root}/drivers/media" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_unicam_native.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_unicam_native.c" \
  -o "${native_binary}"
"${native_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/genet/include" \
  -I"${root}/drivers/media" -I"${root}/bsp/arm64/raspi4b/src" \
  -c "${root}/bsp/arm64/raspi4b/src/raspi4b_unicam_native.c" \
  -o "${native_object}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/pmu/include" \
  -I"${root}/drivers/media" -I"${root}/bsp/arm64/raspi4b/src" \
  -c "${root}/drivers/media/bcm2835_unicam.c" -o "${core_object}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/pmu/include" \
  -I"${root}/drivers/media" -I"${root}/bsp/arm64/raspi4b/src" \
  -c "${root}/drivers/media/bcm2835_unicam_device.c" -o "${device_object}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/pmu/include" \
  -I"${root}/drivers/media" -I"${root}/bsp/arm64/raspi4b/src" \
  -c "${root}/bsp/arm64/raspi4b/src/raspi4b_unicam.c" \
  -o "${controller_object}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/pmu/include" \
  -I"${root}/drivers/media" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_unicam_controller.c" \
  "${native_object}" "${core_object}" "${device_object}" \
  "${controller_object}" -o "${controller_binary}"
"${controller_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/csi/dev_include" \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/media" \
  "${root}/tests/csi/test_bcm2835_unicam_irq.c" \
  "${root}/drivers/media/bcm2835_unicam_irq.c" \
  "${root}/drivers/media/bcm2835_unicam_irq_capture.c" \
  -o "${irq_binary}"
"${irq_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/csi/dev_include" \
  -I"${root}/tests/i2c/include" -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_unicam_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_unicam_irq.c" \
  "${root}/drivers/media/bcm2835_unicam_irq.c" \
  -o "${irq_binding_binary}"
"${irq_binding_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/media" \
  "${root}/tests/csi/test_bcm2835_camera_sensor.c" \
  "${root}/drivers/media/bcm2835_camera_sensor.c" -o "${sensor_binary}"
"${sensor_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_RASPI4B_I2C_BOARD \
  -include "${root}/tests/pmu/include/sinxos/arch/arch.h" \
  -I"${root}" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}/drivers/media" \
  -I"${root}/drivers/gpio" -I"${root}/drivers/i2c" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  -c "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_probe.c" \
  -o "${probe_object}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}/drivers/media" \
  -I"${root}/drivers/gpio" -I"${root}/drivers/i2c" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_camera_probe.c" \
  "${root}/drivers/media/bcm2835_camera_sensor.c" "${probe_object}" \
  -o "${probe_binary}"
"${probe_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}/drivers/media" \
  -I"${root}/drivers/gpio" -I"${root}/drivers/i2c" \
  -I"${root}/drivers/clock" -I"${root}/drivers/power" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_camera_capture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_capture.c" \
  "${root}/drivers/media/bcm2835_camera_buffers.c" \
  -o "${capture_binary}"
"${capture_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}/drivers/media" \
  "${root}/tests/csi/test_bcm2835_camera_buffers.c" \
  "${root}/drivers/media/bcm2835_camera_buffers.c" \
  -o "${buffers_binary}"
"${buffers_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/csi/dev_include" \
  -I"${root}/tests/i2c/include" -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/media" \
  "${root}/tests/csi/test_bcm2835_unicam_stream.c" \
  "${root}/drivers/media/bcm2835_unicam_stream.c" \
  "${root}/drivers/media/bcm2835_camera_buffers.c" \
  -o "${stream_binary}"
"${stream_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/csi/dev_include" \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/media" \
  "${root}/tests/csi/test_bcm2835_camera_capture_dev.c" \
  "${root}/drivers/media/bcm2835_camera_capture_dev.c" \
  -o "${capture_dev_binary}"
"${capture_dev_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/csi/dev_include" \
  -I"${root}/tests/i2c/include" -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_camera_capture_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_capture.c" \
  "${root}/drivers/media/bcm2835_camera_buffers.c" \
  -o "${binding_binary}"
"${binding_binary}"

gcc -std=c11 -DCONFIG_BCM2835_UNICAM_STREAM=1 -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/csi/dev_include" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_camera_capture_dev_stream.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.c" \
  "${root}/drivers/media/bcm2835_camera_buffers.c" \
  -o "${stream_binding_binary}"
"${stream_binding_binary}"

gcc -std=c11 -DCONFIG_BCM2835_UNICAM_STREAM=1 -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/csi/dev_include" \
  -I"${root}/tests/i2c/include" -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_raspi4b_camera_capture_service.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_capture_service.c" \
  -o "${service_binary}"
"${service_binary}"

gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/csi/camera_shell_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/csi/test_camera_capture_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_camera_capture_shell.c" \
  -o "${camera_shell_binary}"
"${camera_shell_binary}"

python3 - "${root}" "${camera_shell_binary}.mutations" <<'PY'
import subprocess
import sys
from pathlib import Path

root = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
source = (root / 'bsp/arm64/raspi4b/src/raspi4b_camera_capture_shell.c').read_text()
mutations = {
    'capture-before-open': (
        '  if (!g_opened)\n    {\n      return reply(io, "capture", -EBUSY);',
        '  if (false)\n    {\n      return reply(io, "capture", -EBUSY);',
    ),
    'accept-camera-close-when-idle': (
        '  if (!g_opened && g_camera.identity == NULL)\n'
        '    {\n      return reply(io, "close", -ENODEV);',
        '  if (false)\n    {\n      return reply(io, "close", -ENODEV);',
    ),
    'omit-camera-service-close': (
        '      ret = recover ?\n'
        '            raspi4b_camera_capture_service_recover_close(&g_camera) :\n'
        '            raspi4b_camera_capture_service_close(&g_camera);',
        '      ret = recover ? 0 : 0;',
    ),
    'skip-camera-file-close': (
        '      ret = file_close(&g_file);',
        '      return -EIO;',
    ),
    'capture-return-before-read': (
        '      ret = file_read(&g_file, (char *)buffer, sizeof(buffer));',
        '      ret = 0;',
    ),

}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing camera shell mutation anchor: {name}')
    mutated = out / f'{name}.c'
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-D_GNU_SOURCE', '-g', '-Wall', '-Wextra',
            '-Werror', '-fsanitize=address,undefined',
            '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/csi/camera_shell_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/csi/test_camera_capture_shell.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'camera shell mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'camera shell mutation was not rejected: {name}')
print(f'Camera shell reverse controls rejected: {len(mutations)}')
PY

python3 - "${root}" "${mutation_dir}" "${camera_fixture}" <<'PY'
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
out = Path(sys.argv[2])
camera_fixture = Path(sys.argv[3])
source = (root / "drivers/media/bcm2835_unicam.c").read_text()
mutations = {
    "ignore-gate-verify": (
        "return (ctrl & UNICAM_GATE_MASK) == expected_gate ? 0 : -EUCLEAN;",
        "return 0;",
    ),
    "allow-excess-lanes": (
        "c->data_lanes > maximum_lanes",
        "false",
    ),
    "ignore-overflow": (
        "return (status & UNICAM_STA_OVERFLOW) != 0 ? -ENOSPC : -EIO;",
        "return -EIO;",
    ),
    "drop-misc-preserve": (
        "misc = (session->programmed[SNAP_MISC] & ~UNICAM_MISC_FLAGS) |\n"
        "             UNICAM_MISC_FLAGS;",
        "misc = UNICAM_MISC_FLAGS;",
    ),
    "skip-start-drift": (
        "ret = unicam_matching(session, session->original);\n"
        "  if (ret < 0)",
        "ret = 0;\n  if (ret < 0)",
    ),
    "complete-without-ready": (
        "if ((status & (UNICAM_STA_PI0 | UNICAM_STA_BUF0_RDY)) == 0)",
        "if (false)",
    ),
    "complete-without-status-clear": (
        "ret = unicam_write_plain(session, UNICAM_STA, local.status);",
        "ret = 0;",
    ),
    "rearm-without-address-check": (
        "if (ret == 0 && expected != session->programmed[SNAP_IBSA0])",
        "if (false)",
    ),
}
for name, (old, new) in mutations.items():
    if old not in source:
        raise SystemExit(f"missing mutation anchor: {name}")
    mutated = out / f"{name}.c"
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/pmu/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_unicam.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"mutation was not rejected: {name}")
print(f"Unicam reverse controls rejected: {len(mutations)}")

device_source = (root / "drivers/media/bcm2835_unicam_device.c").read_text()
device_mutations = {
    "healthy-release-as-recover": (
        "release(device->platform_context, false)",
        "release(device->platform_context, true)",
    ),
    "omit-before-cleanup": (
        "ret = device->platform_ops->before_dma(device->platform_context,\n"
        "                                         config->cpu_address,\n"
        "                                         config->dma_address, bytes);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return device_rollback(device, ret);",
        "ret = device->platform_ops->before_dma(device->platform_context,\n"
        "                                         config->cpu_address,\n"
        "                                         config->dma_address, bytes);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;",
    ),
    "publish-after-cache-failure": (
        "if (ret < 0)\n"
        "    {\n"
        "      device->fault = true;\n"
        "      return ret;\n"
        "    }\n"
        "  *frame = local;",
        "(void)ret;\n  *frame = local;",
    ),
    "skip-core-complete": (
        "ret = bcm2835_unicam_complete_frame(&device->core, &local);",
        "ret = 0;",
    ),
    "skip-next-before-dma": (
        "ret = bcm2835_unicam_config_validate(device->maximum_lanes, config,\n"
        "                                       &bytes);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;\n"
        "    }\n"
        "  ret = device->platform_ops->before_dma(device->platform_context,\n"
        "                                        config->cpu_address,\n"
        "                                        config->dma_address, bytes);",
        "ret = bcm2835_unicam_config_validate(device->maximum_lanes, config,\n"
        "                                       &bytes);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;\n"
        "    }\n"
        "  ret = 0;",
    ),
    "keep-old-active-config": (
        "device->active_config = device->pending_config;",
        "(void)device->pending_config;",
    ),
}
for name, (old, new) in device_mutations.items():
    if old not in device_source:
        raise SystemExit(f"missing device mutation anchor: {name}")
    mutated = out / f"device-{name}.c"
    binary = out / f"device-{name}"
    mutated.write_text(device_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/pmu/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_unicam_device.c"),
            str(mutated), str(root / "drivers/media/bcm2835_unicam.c"),
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"device mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"device mutation was not rejected: {name}")
print(f"Unicam device reverse controls rejected: {len(device_mutations)}")

native_source = (root / "bsp/arm64/raspi4b/src/raspi4b_unicam_native.c").read_text()
native_mutations = {
    "allow-ibwp-write": (
        "case 0x11cu: /* IBWP is observation-only. */\n      return !write;",
        "case 0x11cu: /* IBWP is observation-only. */\n      return true;",
    ),
    "omit-gate-base": (
        "if (base == native->control_base && offset == 0 &&\n"
        "      native->control_size >= sizeof(uint32_t))\n"
        "    {\n"
        "      result = getreg32((unsigned long)base);",
        "if (false)\n    {\n      result = getreg32((unsigned long)base);",
    ),
    "omit-cache-invalidation": (
        "  up_invalidate_dcache(cpu, cpu + size);\n"
        "  ARM64_DSB();\n"
        "  return 0;",
        "  return 0;",
    ),
}
for name, (old, new) in native_mutations.items():
    if old not in native_source:
        raise SystemExit(f"missing native mutation anchor: {name}")
    mutated = out / f"native-{name}.c"
    binary = out / f"native-{name}"
    mutated.write_text(native_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_unicam_native.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"native mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"native mutation was not rejected: {name}")
print(f"Unicam native reverse controls rejected: {len(native_mutations)}")

controller_source = (root / "bsp/arm64/raspi4b/src/raspi4b_unicam.c").read_text()
controller_mutations = {
    "accept-low-vpu": (
        "if (rate < UNICAM_VPU_MIN_HZ)",
        "if (false)",
    ),
    "skip-cam-release": (
        "if (session->csi_clock_acquired)\n"
        "    {\n"
        "      ret = bcm2711_cprman_release_clock(session->cprman);",
        "if (false)\n    {\n      ret = bcm2711_cprman_release_clock(session->cprman);",
    ),
    "healthy-power-in-recovery": (
        "ret = recover ? raspi_firmware_power_session_recover_close(\n"
        "                        &session->power_session) :\n"
        "                      raspi_firmware_power_session_close(\n"
        "                        &session->power_session);",
        "ret = raspi_firmware_power_session_close(\n"
        "                        &session->power_session);",
    ),
}
for name, (old, new) in controller_mutations.items():
    if old not in controller_source:
        raise SystemExit(f"missing controller mutation anchor: {name}")
    mutated = out / f"controller-{name}.c"
    binary = out / f"controller-{name}"
    mutated.write_text(controller_source.replace(old, new, 1))
    native_object = out / f"controller-{name}-native.o"
    native_result = subprocess.run(
        [
            "gcc", "-std=c11", "-g", "-I", str(root),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            "-c", str(root / "bsp/arm64/raspi4b/src/raspi4b_unicam_native.c"),
            "-o", str(native_object),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if native_result.returncode != 0:
        sys.stdout.buffer.write(native_result.stdout)
        raise SystemExit(f"controller mutation compile failed: {name}")
    link_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/pmu/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_unicam_controller.c"),
            str(mutated), str(root / "drivers/media/bcm2835_unicam.c"),
            str(root / "drivers/media/bcm2835_unicam_device.c"),
            str(native_object), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if link_result.returncode != 0:
        sys.stdout.buffer.write(link_result.stdout)
        raise SystemExit(f"controller mutation link failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"controller mutation was not rejected: {name}")
print(f"Unicam controller reverse controls rejected: {len(controller_mutations)}")

sensor_source = (root / "drivers/media/bcm2835_camera_sensor.c").read_text()
sensor_mutations = {
    "accept-wrong-id": (
        "if (ret == 0 && (((uint16_t)id[0] << 8) | id[1]) != IMX219_CHIP_ID)",
        "if (ret == 0 && false)",
    ),
    "repeat-idempotent-write": (
        "if (sensor->streaming == enabled)\n    {\n      return 0;\n    }",
        "if (false)\n    {\n      return 0;\n    }",
    ),
    "omit-ov-reset-delay": (
        "sensor->delay_us(sensor->delay_context, SENSOR_OV5647_RESET_US);",
        "(void)0;",
    ),
    "omit-mode-rollback": (
        "ret = sensor_rollback(sensor, sequence, count);",
        "ret = 0;",
    ),
}
for name, (old, new) in sensor_mutations.items():
    if old not in sensor_source:
        raise SystemExit(f"missing sensor mutation anchor: {name}")
    mutated = out / f"sensor-{name}.c"
    binary = out / f"sensor-{name}"
    mutated.write_text(sensor_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_camera_sensor.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"sensor mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"sensor mutation was not rejected: {name}")
print(f"Camera sensor reverse controls rejected: {len(sensor_mutations)}")

probe_source = (root / "bsp/arm64/raspi4b/src/raspi4b_camera_probe.c").read_text()
probe_mutations = {
    "skip-gpio-config": (
        "if (config.direction != FIRMWARE_GPIO_OUTPUT_DIRECTION ||\n"
        "      config.polarity != FIRMWARE_GPIO_ACTIVE_HIGH)",
        "if (false)",
    ),
    "skip-board-recovery": (
        "ret = raspi4b_i2c_board_recover_close(&probe->board);",
        "ret = 0;",
    ),
    "skip-power-drift": (
        "if (!recover && state != probe->power_current)",
        "if (false)",
    ),
}
for name, (old, new) in probe_mutations.items():
    if old not in probe_source:
        raise SystemExit(f"missing probe mutation anchor: {name}")
    mutated = out / f"probe-{name}.c"
    object_file = out / f"probe-{name}.o"
    binary = out / f"probe-{name}"
    mutated.write_text(probe_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-DCONFIG_RASPI4B_I2C_BOARD",
            "-include", str(root / "tests/pmu/include/sinxos/arch/arch.h"),
            "-I", str(root), "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "drivers/gpio"),
            "-I", str(root / "drivers/i2c"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            "-c", str(mutated), "-o", str(object_file),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"probe mutation compile failed: {name}")
    link_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "drivers/gpio"),
            "-I", str(root / "drivers/i2c"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_camera_probe.c"),
            str(root / "drivers/media/bcm2835_camera_sensor.c"),
            str(object_file), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if link_result.returncode != 0:
        sys.stdout.buffer.write(link_result.stdout)
        raise SystemExit(f"probe mutation link failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"probe mutation was not rejected: {name}")
print(f"Camera probe reverse controls rejected: {len(probe_mutations)}")

capture_source = (root / "bsp/arm64/raspi4b/src/raspi4b_camera_capture.c").read_text()
capture_mutations = {
    "omit-start-failure-stop": (
        "int stop = raspi4b_unicam_stop(capture->unicam);",
        "int stop = 0;",
    ),
    "omit-stop-sensor-off": (
        "ret = bcm2835_camera_sensor_set_stream(&capture->camera->sensor, false);",
        "ret = 0;",
    ),
    "omit-recovery-sensor-off": (
        "ret = bcm2835_camera_sensor_recover_stream_off(\n"
        "        &capture->camera->sensor);",
        "ret = 0;",
    ),
}
for name, (old, new) in capture_mutations.items():
    if old not in capture_source:
        raise SystemExit(f"missing capture mutation anchor: {name}")
    mutated = out / f"capture-{name}.c"
    binary = out / f"capture-{name}"
    mutated.write_text(capture_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "drivers/gpio"),
            "-I", str(root / "drivers/i2c"),
            "-I", str(root / "drivers/clock"),
            "-I", str(root / "drivers/power"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_camera_capture.c"),
            str(mutated),
            str(root / "drivers/media/bcm2835_camera_buffers.c"),
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"capture mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"capture mutation was not rejected: {name}")
print(f"Camera capture reverse controls rejected: {len(capture_mutations)}")

buffer_source = (root / "drivers/media/bcm2835_camera_buffers.c").read_text()
buffer_mutations = {
    "allow-concurrent-capture": (
        "if (pool->capturing >= 0 || pool->queued >= 0)",
        "if (pool->queued >= 0)",
    ),
    "allow-misaligned-cpu": (
        "(config->cpu_base % CAMERA_BUFFER_ALIGNMENT) != 0",
        "false",
    ),
    "ignore-user-close": (
        "if (pool->buffers[index].state != BCM2835_CAMERA_BUFFER_FREE)",
        "if (false)",
    ),
    "allow-duplicate-queued": (
        "if (pool->queued >= 0)\n"
        "    {\n"
        "      return -EBUSY;\n"
        "    }\n"
        "  for (candidate = 0; candidate < pool->count; candidate++)",
        "if (false)\n"
        "    {\n"
        "      return -EBUSY;\n"
        "    }\n"
        "  for (candidate = 0; candidate < pool->count; candidate++)",
    ),
    "promote-without-generation": (
        "pool->buffers[selected].generation = ++pool->next_generation;",
        "pool->buffers[selected].generation = 0u;",
    ),
}
for name, (old, new) in buffer_mutations.items():
    if old not in buffer_source:
        raise SystemExit(f"missing buffer mutation anchor: {name}")
    mutated = out / f"buffer-{name}.c"
    binary = out / f"buffer-{name}"
    mutated.write_text(buffer_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_camera_buffers.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"buffer mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"buffer mutation was not rejected: {name}")
print(f"Camera buffer reverse controls rejected: {len(buffer_mutations)}")

stream_source = (root / "drivers/media/bcm2835_unicam_stream.c").read_text()
stream_mutations = {
    "skip-dummy-fallback": (
        "if (ret != -ENOSPC)\n"
        "    {\n"
        "      return ret;\n"
        "    }",
        "return ret;",
    ),
    "allow-nested-rearm": (
        "if (stream->device->pending_rearm)\n"
        "    {\n"
        "      return -EUCLEAN;\n"
        "    }\n"
        "  if (stream->current_real)",
        "if (false)\n"
        "    {\n"
        "      return -EUCLEAN;\n"
        "    }\n"
        "  if (stream->current_real)",
    ),
    "ignore-combined-fs": (
        "if ((events & BCM2835_UNICAM_IRQ_FS) != 0)",
        "if ((events & BCM2835_UNICAM_IRQ_FS) != 0 &&\n"
        "      (events & BCM2835_UNICAM_IRQ_FE) == 0)",
    ),
    "retain-current-after-fe": (
        "stream->current_real = stream->pending_real;",
        "stream->current_real = true;",
    ),
    "abort-active-device": (
        "if (stream->irq->active || stream->irq->attached || stream->device->active)",
        "if (stream->irq->active || stream->irq->attached)",
    ),
}
for name, (old, new) in stream_mutations.items():
    if old not in stream_source:
        raise SystemExit(f"missing Unicam stream mutation anchor: {name}")
    mutated = out / f"unicam-stream-{name}.c"
    binary = out / f"unicam-stream-{name}"
    mutated.write_text(stream_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_unicam_stream.c"),
            str(mutated),
            str(root / "drivers/media/bcm2835_camera_buffers.c"),
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"Unicam stream mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"Unicam stream mutation was not rejected: {name}")
print(f"Unicam stream reverse controls rejected: {len(stream_mutations)}")

capture_dev_source = (
    root / "drivers/media/bcm2835_camera_capture_dev.c"
).read_text()
capture_dev_mutations = {
    "reacquire-before-drain": (
        "dev->state == BCM2835_CAMERA_CAPTURE_DEV_DRAINED)",
        "false)",
    ),
    "underflow-bad-close": (
        "if (dev->opens != 1)\n    {\n      ret = -EUCLEAN;\n    }\n  else\n    {\n      if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_FAULT &&\n          dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED)\n        {\n          ret = capture_dev_release_frame(dev);\n        }\n      dev->opens = 0;\n      filep->f_pos = 0;\n    }",
        "if (dev->opens != 1)\n    {\n      ret = -EUCLEAN;\n    }\n  else if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_FAULT &&\n           dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED)\n    {\n      ret = capture_dev_release_frame(dev);\n    }\n  dev->opens--;\n  filep->f_pos = 0;",
    ),
    "accept-empty-frame": (
        "frame.size_bytes == 0 ||",
        "false ||",
    ),
    "ignore-recover-failure": (
        "ret = dev->ops->recover(dev->context);",
        "ret = 0;",
    ),
    "drop-capture-fault": (
        "dev->state = BCM2835_CAMERA_CAPTURE_DEV_FAULT;\n      return ret;",
        "return ret;",
    ),
    "ignore-ready-query-for-poll": (
        "if (ready > 0)",
        "if (false)",
    ),
    "drop-signal-poll-notify": (
        "if (poll_events != 0 && dev->poll != NULL)",
        "if (poll_events == 0 && dev->poll != NULL)",
    ),
    "report-poll-fault-as-ready": (
        "poll_events |= POLLERR;",
        "poll_events |= POLLIN;",
    ),
    "keep-notify-after-unregister": (
        "      dev->ops->set_notify(dev->context, NULL, NULL);",
        "      (void)dev->context;",
    ),
    "allow-writable-camera-mmap": (
        "map->prot != PROT_READ ||",
        "false ||",
    ),
    "release-frame-before-munmap": (
        "dev->state != BCM2835_CAMERA_CAPTURE_DEV_FAULT &&\n"
        "          dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED",
        "dev->state != BCM2835_CAMERA_CAPTURE_DEV_FAULT",
    ),
    "skip-camera-munmap-release": (
        "          ret = capture_dev_release_frame(dev);\n"
        "          dev->map_address = 0;",
        "          ret = 0;\n"
        "          dev->map_address = 0;",
    ),
    "accept-partial-camera-munmap": (
        "entry == NULL || entry->priv.p == NULL || start != entry->vaddr ||\n"
        "      length != entry->length",
        "entry == NULL || entry->priv.p == NULL",
    ),
    "ignore-camera-mm-map-add-failure": (
        "ret = mm_map_add(mm, map);\n  if (ret < 0)",
        "ret = mm_map_add(mm, map);\n  if (false)",
    ),
    "notify-mapped-camera-as-readable": (
        "if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED)",
        "if (true)",
    ),
}
for name, (old, new) in capture_dev_mutations.items():
    if old not in capture_dev_source:
        raise SystemExit(f"missing capture device mutation anchor: {name}")
    mutated = out / f"capture-dev-{name}.c"
    binary = out / f"capture-dev-{name}"
    mutated.write_text(capture_dev_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_camera_capture_dev.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"capture device mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"capture device mutation was not rejected: {name}")
print(
    f"Camera capture device reverse controls rejected: "
    f"{len(capture_dev_mutations)}"
)

binding_source = (
    root / "bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.c"
).read_text()
binding_mutations = {
    "publish-before-stop": (
        "ret = raspi4b_camera_capture_stop(&binding->capture);",
        "ret = 0;",
    ),
    "skip-user-release": (
        "  if (binding->user_index >= 0)\n"
        "    {\n"
        "      ret = bcm2835_camera_buffer_pool_release(\n"
        "        binding->pool, (unsigned int)binding->user_index);",
        "  if (false)\n"
        "    {\n"
        "      ret = bcm2835_camera_buffer_pool_release(\n"
        "        binding->pool, (unsigned int)binding->user_index);",
    ),
    "retry-cleared-unicam": (
        "if (binding->unicam->ready)",
        "if (true)",
    ),
    "skip-unicam-reinit": (
        "if (!binding->unicam->ready)",
        "if (false)",
    ),
    "skip-sensor-reconfigure": (
        "if (!binding->camera->sensor.configured)",
        "if (false)",
    ),
}
for name, (old, new) in binding_mutations.items():
    if old not in binding_source:
        raise SystemExit(f"missing capture binding mutation anchor: {name}")
    mutated = out / f"capture-binding-{name}.c"
    binary = out / f"capture-binding-{name}"
    if name in {"skip-unicam-reinit", "skip-sensor-reconfigure"}:
        position = binding_source.rfind(old)
        assert position >= 0
        changed = (binding_source[:position] + new +
                   binding_source[position + len(old):])
    else:
        changed = binding_source.replace(old, new, 1)
    mutated.write_text(changed)
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_camera_capture_dev.c"),
            str(mutated),
            str(root / "bsp/arm64/raspi4b/src/raspi4b_camera_capture.c"),
            str(root / "drivers/media/bcm2835_camera_buffers.c"),
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"capture binding mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"capture binding mutation was not rejected: {name}")
print(
    f"Camera capture binding reverse controls rejected: "
    f"{len(binding_mutations)}"
)

stream_binding_source = (
    root / "bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.c"
).read_text()
stream_binding_mutations = {
    "restart-running-stream": (
        "if (!binding->stream_started)",
        "if (true)",
    ),
    "reject-release-while-streaming": (
        "|| (!binding->continuous && binding->capture.active)",
        "|| true",
    ),
    "skip-stream-sensor-start": (
        "ret = raspi4b_camera_capture_start_sensor(&binding->capture);",
        "ret = 0;",
    ),
    "skip-stream-irq-stop": (
        "ret = bcm2835_unicam_stream_stop_irq(&binding->stream);",
        "ret = 0;",
    ),
    "skip-stream-irq-recover": (
        "ret = bcm2835_unicam_irq_recover_close(&binding->irq.irq);",
        "ret = 0;",
    ),
    "skip-stream-irq-notify": (
        "bcm2835_unicam_irq_set_notify(&binding->irq.irq,\n"
        "                                    capture_dev_irq_notify, binding);",
        "(void)binding;",
    ),
    "skip-stream-work-cancel": (
        "ret = work_cancel_sync(HPWORK, &binding->stream_work);",
        "ret = -ENOENT;",
    ),
    "ignore-stream-service-failure": (
        "if (ret < 0)\n            {\n              goto fault;\n            }",
        "if (false)\n            {\n              goto fault;\n            }",
    ),
    "ignore-stream-sem-init-failure": (
        "ret = nxsem_init(&binding->stream_wait, 0, 0);",
        "ret = 0;",
    ),
    "ignore-stream-work-queue-failure": (
        "ret = work_queue(HPWORK, &binding->stream_work,\n"
        "                   capture_dev_stream_work, binding, 0);\n"
        "  if (ret < 0)",
        "ret = work_queue(HPWORK, &binding->stream_work,\n"
        "                   capture_dev_stream_work, binding, 0);\n"
        "  if (false)",
    ),
}
for name, (old, new) in stream_binding_mutations.items():
    if old not in stream_binding_source:
        raise SystemExit(f"missing stream binding mutation anchor: {name}")
    mutated = out / f"stream-binding-{name}.c"
    binary = out / f"stream-binding-{name}"
    mutated.write_text(stream_binding_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-DCONFIG_BCM2835_UNICAM_STREAM=1",
            "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_camera_capture_dev_stream.c"),
            str(mutated),
            str(root / "drivers/media/bcm2835_camera_buffers.c"),
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(
            f"stream binding mutation compile failed: {name}"
        )
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(
            f"stream binding mutation was not rejected: {name}"
        )
print(
    f"Camera stream binding reverse controls rejected: "
    f"{len(stream_binding_mutations)}"
)

service_source = (
    root / "bsp/arm64/raspi4b/src/raspi4b_camera_capture_service.c"
).read_text()
service_mutations = {
    "free-before-hardware-closed": (
        "if (service->workspace != NULL)",
        "if (false)",
    ),
    "accept-unaligned-workspace": (
        "(address % CAMERA_WORKSPACE_ALIGNMENT) != 0 ||",
        "false ||",
    ),
    "skip-registered-recovery": (
        "if (service->device.registered)",
        "if (false)",
    ),
    "accept-address-above-4g": (
        "(uint64_t)address + size > UINT32_MAX",
        "false",
    ),
    "skip-capture-close-recovery": (
        "ret = raspi4b_camera_capture_dev_close(&service->binding);",
        "ret = 0;",
    ),
    "accept-wrong-csi-index": (
        "if (service->camera.resources.csi_index != service->csi_index)",
        "if (false)",
    ),
    "accept-invalid-auto-csi": (
        "if (service->camera.resources.csi_index >= 2u)",
        "if (false)",
    ),
}
for name, (old, new) in service_mutations.items():
    if old not in service_source:
        raise SystemExit(f"missing capture service mutation anchor: {name}")
    mutated = out / f"capture-service-{name}.c"
    binary = out / f"capture-service-{name}"
    mutated.write_text(service_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-DCONFIG_BCM2835_UNICAM_STREAM=1",
            "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_camera_capture_service.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"capture service mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"capture service mutation was not rejected: {name}")
print(
    f"Camera capture service reverse controls rejected: "
    f"{len(service_mutations)}"
)

unicam_irq_source = (root / "drivers/media/bcm2835_unicam_irq.c").read_text()
unicam_irq_mutations = {
    "clear-all-events-in-isr": (
        "  observed = status & session->event_mask;\n"
        "  if (observed == 0)\n"
        "    {\n"
        "      return unicam_irq_fault(session, -ENOENT);\n"
        "    }\n"
        "  ret = unicam_irq_write(session, UNICAM_IRQ_ISTA_OFFSET, observed);",
        "  observed = status & session->event_mask;\n"
        "  if (observed == 0)\n"
        "    {\n"
        "      return unicam_irq_fault(session, -ENOENT);\n"
        "    }\n"
        "  ret = unicam_irq_write(session, UNICAM_IRQ_ISTA_OFFSET,"
        " BCM2835_UNICAM_IRQ_EVENTS);",
    ),
    "ignore-isr-clear-readback": (
        "  if ((verify & observed) != 0)\n"
        "    {\n"
        "      return unicam_irq_fault(session, -EUCLEAN);\n"
        "    }",
        "  (void)verify;",
    ),
    "skip-irq-number-check": (
        "if ((unsigned int)irq != session->irq || !session->active)",
        "if (!session->active)",
    ),
    "skip-stop-gic-disable": (
        "ret = session->gic->disable(session->gic_context, session->irq);\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = unicam_irq_mask(session, 0, NULL);\n"
        "    }\n"
        "  clear_mask",
        "ret = 0;\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = unicam_irq_mask(session, 0, NULL);\n"
        "    }\n"
        "  clear_mask",
    ),
    "skip-core-ictl-restore": (
        "ret = unicam_irq_write(session, UNICAM_IRQ_ICTL_OFFSET,\n"
        "                            session->saved_ictl);",
        "ret = 0;",
    ),
    "skip-stale-status-clear": (
        "observed = status & mask;\n  if (observed == 0)",
        "observed = status & mask;\n  if (true)",
    ),
    "drop-isr-notify": (
        "  if (session->notify != NULL)\n"
        "    {\n"
        "      session->notify(session->notify_context, observed);\n"
        "    }",
        "  (void)observed;",
    ),
}
for name, (old, new) in unicam_irq_mutations.items():
    if old not in unicam_irq_source:
        raise SystemExit(f"missing Unicam IRQ mutation anchor: {name}")
    mutated = out / f"unicam-irq-{name}.c"
    binary = out / f"unicam-irq-{name}"
    mutated.write_text(unicam_irq_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_unicam_irq.c"),
            str(mutated),
            str(root / "drivers/media/bcm2835_unicam_irq_capture.c"),
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"Unicam IRQ mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"Unicam IRQ mutation was not rejected: {name}")
print(
    f"Unicam IRQ reverse controls rejected: "
    f"{len(unicam_irq_mutations)}"
)

irq_capture_source = (
    root / "drivers/media/bcm2835_unicam_irq_capture.c"
).read_text()
irq_capture_mutations = {
    "ignore-device-fault": (
        "if (irq->fault || device->fault)",
        "if (false)",
    ),
    "return-eagain": (
        "if (ret != -EAGAIN)",
        "if (true)",
    ),
}
for name, (old, new) in irq_capture_mutations.items():
    if old not in irq_capture_source:
        raise SystemExit(f"missing Unicam IRQ capture mutation anchor: {name}")
    mutated = out / f"unicam-irq-capture-{name}.c"
    binary = out / f"unicam-irq-capture-{name}"
    replace_count = -1 if name == "ignore-device-fault" else 1
    mutated.write_text(irq_capture_source.replace(old, new, replace_count))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_unicam_irq.c"),
            str(root / "drivers/media/bcm2835_unicam_irq.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(
            f"Unicam IRQ capture mutation compile failed: {name}"
        )
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(
            f"Unicam IRQ capture mutation was not rejected: {name}"
        )
print(
    f"Unicam IRQ capture reverse controls rejected: "
    f"{len(irq_capture_mutations)}"
)

uncam_irq_binding_source = (
    root / "bsp/arm64/raspi4b/src/raspi4b_unicam_irq.c"
).read_text()
unicam_irq_binding_mutations = {
    "allow-wrong-irq": (
        "if (unicam->irq != expected)",
        "if (false)",
    ),
    "skip-gic-attach": (
        "return irq_attach_exclusive((int)irq, handler, argument);",
        "return 0;",
    ),
    "ignore-recovery-wrapper": (
        "return bcm2835_unicam_irq_recover_close(\n"
        "    binding == NULL ? NULL : &binding->irq);",
        "return 0;",
    ),
}
for name, (old, new) in unicam_irq_binding_mutations.items():
    if old not in uncam_irq_binding_source:
        raise SystemExit(f"missing Unicam IRQ binding mutation anchor: {name}")
    mutated = out / f"unicam-irq-binding-{name}.c"
    binary = out / f"unicam-irq-binding-{name}"
    mutated.write_text(uncam_irq_binding_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/csi/dev_include"),
            "-I", str(root / "tests/i2c/include"),
            "-I", str(root / "tests/video/dev_include"),
            "-I", str(root / "tests/genet/include"),
            "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_raspi4b_unicam_irq.c"),
            str(mutated),
            str(root / "drivers/media/bcm2835_unicam_irq.c"),
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(
            f"Unicam IRQ binding mutation compile failed: {name}"
        )
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"Unicam IRQ binding mutation was not rejected: {name}")
print(
    f"Unicam IRQ binding reverse controls rejected: "
    f"{len(unicam_irq_binding_mutations)}"
)

camera_resource_source = (
    root / "bsp/arm64/raspi4b/src/raspi4b_camera_sensor_resources.c"
).read_text()
camera_resource_mutations = {
    "accept-wrong-address": (
        "if (ret < 0 || value != binding->address)",
        "if (ret < 0 || false)",
    ),
    "accept-wrong-xclk": (
        "if (ret < 0 || value != binding->xclk_hz)",
        "if (ret < 0 || false)",
    ),
    "allow-bad-gpio-line": (
        "if (controller != gpio || line >= 8u || flags != 0u ||",
        "if (controller != gpio || false || flags != 0u ||",
    ),
}
camera_libfdt = root / "libs/libc/fdt/dtc/libfdt"
for name, (old, new) in camera_resource_mutations.items():
    if old not in camera_resource_source:
        raise SystemExit(f"missing camera resource mutation anchor: {name}")
    mutated = out / f"camera-resource-{name}.c"
    binary = out / f"camera-resource-{name}"
    mutated.write_text(camera_resource_source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-D_GNU_SOURCE", "-I", str(root / "tests/genet/include"),
            "-I", str(root / "tests/i2c/include"), "-I", str(root),
            "-I", str(camera_libfdt), "-I", str(root / "drivers/media"),
            "-I", str(root / "bsp/arm64/raspi4b/src"),
            str(root / "tests/csi/test_camera_sensor_resources.c"),
            str(mutated),
            str(root / "bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.c"),
            str(root / "libs/libc/fdt/dt_access.c"),
            *[str(camera_libfdt / source) for source in (
                "fdt.c", "fdt_ro.c", "fdt_wip.c", "fdt_sw.c", "fdt_rw.c",
                "fdt_strerror.c", "fdt_empty_tree.c", "fdt_addresses.c",
                "fdt_overlay.c", "fdt_check.c")],
            "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"camera resource mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary), str(camera_fixture)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"camera resource mutation was not rejected: {name}")
print(f"Camera resource reverse controls rejected: {len(camera_resource_mutations)}")
PY

echo "CSI/DSI resource validation tests passed."
