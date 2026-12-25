#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
surface_binary="$(mktemp)"
bus_binary="$(mktemp)"
platform_binary="$(mktemp)"
dev_binary="$(mktemp)"
dsi_binary="$(mktemp)"
hvs_binary="$(mktemp)"
vec_binary="$(mktemp)"
vec_resource_binary="$(mktemp)"
vec_session_binary="$(mktemp)"
vec_pipeline_binary="$(mktemp)"
hdmi_resource_binary="$(mktemp)"
hdmi_core_binary="$(mktemp)"
raspi4b_hdmi_binary="$(mktemp)"
raspi4b_hdmi_pipeline_binary="$(mktemp)"
hdmi_clocks_binary="$(mktemp)"
hdmi_dvp_binary="$(mktemp)"
hdmi_l2_binary="$(mktemp)"
hdmi_l2_bsp_binary="$(mktemp)"
hdmi_hpd_binary="$(mktemp)"
hdmi_hpd_bsp_binary="$(mktemp)"
hdmi_timing_binary="$(mktemp)"
hdmi_phy_binary="$(mktemp)"
hdmi_ddc_binary="$(mktemp)"
hdmi_audio_binary="$(mktemp)"
hdmi_audio_infoframe_binary="$(mktemp)"
hdmi_audio_dma_binary="$(mktemp)"
hdmi_cec_binary="$(mktemp)"
hdmi_cec_irq_binary="$(mktemp)"
hdmi_cec_protocol_binary="$(mktemp)"
raspi4b_hdmi_cec_irq_binary="$(mktemp)"
raspi4b_hdmi_cec_protocol_binary="$(mktemp)"
raspi4b_hdmi_cec_runtime_binary="$(mktemp)"
raspi4b_hdmi_cec_dev_binary="$(mktemp)"
raspi4b_hdmi_cec_board_dev_binary="$(mktemp)"
raspi4b_hdmi_cec_service_binary="$(mktemp)"
raspi4b_hdmi_cec_shell_binary="$(mktemp)"
raspi4b_hdmi_display_binary="$(mktemp)"
raspi4b_hdmi_flip_binary="$(mktemp)"
raspi4b_hdmi_display_shell_binary="$(mktemp)"
edid_timing_binary="$(mktemp)"
hvs_resource_binary="$(mktemp)"
pixelvalve_resource_binary="$(mktemp)"
pixelvalve_session_binary="$(mktemp)"
dsi_pipeline_binary="$(mktemp)"
hvs_session_binary="$(mktemp)"
pixelvalve_binary="$(mktemp)"
pixelvalve_events_binary="$(mktemp)"
pixelvalve_irq_binary="$(mktemp)"
raspi4b_pixelvalve_irq_binary="$(mktemp)"
dsi_native_binary="$(mktemp)"
dsi_session_binary="$(mktemp)"
dsi_panel_binary="$(mktemp)"
dsi_irq_binary="$(mktemp)"
raspi4b_dsi_irq_binary="$(mktemp)"
raspi4b_dsi_panel_binary="$(mktemp)"
dsi_panel_resource_binary="$(mktemp)"
dsi_panel_gpio_binary="$(mktemp)"
raspi4b_dsi_display_binary="$(mktemp)"
dsi_panel_backlight_binary="$(mktemp)"
board_dev_binary="$(mktemp)"
edid_binary="$(mktemp)"
edid_shell_binary="$(mktemp)"
fb_shell_binary="$(mktemp)"
fixture="$(mktemp)"
panel_fixture="$(mktemp)"
hvs_fixture="$(mktemp)"
vec_fixture="$(mktemp)"
hdmi_fixture="$(mktemp)"
pixelvalve_fixture="$(mktemp)"
mutation_dir="$(mktemp -d)"
trap 'rm -f -- "${binary}" "${surface_binary}" "${bus_binary}" \
  "${platform_binary}" "${dev_binary}" "${board_dev_binary}" \
  "${dsi_binary}" \
  "${hvs_binary}" \
  "${vec_binary}" \
  "${vec_resource_binary}" \
  "${vec_session_binary}" \
  "${vec_pipeline_binary}" \
  "${hdmi_resource_binary}" \
  "${hdmi_core_binary}" \
  "${raspi4b_hdmi_binary}" \
  "${raspi4b_hdmi_pipeline_binary}" \
  "${hdmi_clocks_binary}" \
  "${hdmi_dvp_binary}" \
  "${hdmi_l2_binary}" \
  "${hdmi_l2_bsp_binary}" \
  "${hdmi_hpd_binary}" \
  "${hdmi_hpd_bsp_binary}" \
  "${hdmi_timing_binary}" \
  "${hdmi_phy_binary}" \
  "${hdmi_ddc_binary}" \
  "${hdmi_audio_binary}" \
  "${hdmi_audio_infoframe_binary}" \
  "${hdmi_audio_dma_binary}" \
  "${hdmi_cec_binary}" \
  "${hdmi_cec_irq_binary}" \
  "${hdmi_cec_protocol_binary}" \
  "${raspi4b_hdmi_cec_irq_binary}" \
  "${raspi4b_hdmi_cec_protocol_binary}" \
  "${raspi4b_hdmi_cec_runtime_binary}" \
  "${raspi4b_hdmi_cec_dev_binary}" \
  "${raspi4b_hdmi_cec_board_dev_binary}" \
  "${raspi4b_hdmi_cec_service_binary}" \
  "${raspi4b_hdmi_cec_shell_binary}" \
  "${raspi4b_hdmi_display_binary}" \
  "${raspi4b_hdmi_flip_binary}" \
  "${raspi4b_hdmi_display_shell_binary}" \
  "${edid_timing_binary}" \
  "${hvs_resource_binary}" \
  "${pixelvalve_resource_binary}" \
  "${pixelvalve_session_binary}" \
  "${dsi_pipeline_binary}" \
  "${hvs_session_binary}" \
  "${pixelvalve_binary}" \
  "${pixelvalve_events_binary}" \
  "${pixelvalve_irq_binary}" \
  "${raspi4b_pixelvalve_irq_binary}" \
  "${dsi_native_binary}" \
  "${dsi_session_binary}" \
  "${dsi_panel_binary}" \
  "${dsi_irq_binary}" \
  "${raspi4b_dsi_irq_binary}" \
  "${raspi4b_dsi_panel_binary}" \
  "${dsi_panel_resource_binary}" \
  "${dsi_panel_gpio_binary}" \
  "${raspi4b_dsi_display_binary}" \
  "${dsi_panel_backlight_binary}" \
  "${edid_binary}" "${edid_shell_binary}" \
  "${fb_shell_binary}" \
  "${fixture}" "${panel_fixture}" "${hvs_fixture}" "${vec_fixture}" "${hdmi_fixture}" \
  "${pixelvalve_fixture}"; \
  rm -rf -- "${mutation_dir}"' EXIT
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_ARCH_DCACHE \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/video/test_framebuffer.c" \
  "${root}/drivers/mailbox/bcm2835_mailbox.c" \
  "${root}/drivers/video/bcm2835_framebuffer.c" -o "${binary}"
for mode in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
  "${binary}" "${mode}"
done
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/video" -I"${root}/drivers/mailbox" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_edid.c" \
  "${root}/drivers/video/raspberrypi_edid.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_edid.c" \
  -o "${edid_binary}"
"${edid_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/firmware/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/video" -I"${root}/drivers/mailbox" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_edid_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_edid_shell.c" \
  -o "${edid_shell_binary}"
"${edid_shell_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/video/test_surface.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" -o "${surface_binary}"
"${surface_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_ARCH_DCACHE \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/mailbox" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.c" \
  "${root}/drivers/video/bcm2835_framebuffer.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" \
  "${root}/drivers/mailbox/bcm2835_mailbox.c" -o "${bus_binary}"
"${bus_binary}"
if [[ ${SINXOS_DTINFO_LIBFDT_DIR+x} ]]; then
  libfdt="${SINXOS_DTINFO_LIBFDT_DIR}"
elif [[ -f "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" ]]; then
  libfdt="${root}/libs/libc/fdt/dtc/libfdt"
else
  libfdt="${root}/_build/raspi4b-cli/_deps/dtc-src/libfdt"
fi
for file in "${libfdt}/libfdt.h" "${libfdt}/fdt.c"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing libfdt source: %s\n' "${file}" >&2; exit 2
  fi
done
dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${panel_fixture}" "${root}/tests/video/dsi_panel_fixture.dts"
dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${hvs_fixture}" "${root}/tests/video/hvs_fixture.dts"
dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${vec_fixture}" "${root}/tests/video/vec_fixture.dts"
dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${hdmi_fixture}" "${root}/tests/video/hdmi_fixture.dts"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/video/test_raspi4b_hvs_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hvs_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${hvs_resource_binary}"
base_dtb="${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
if [[ -f "${base_dtb}" ]]; then
  "${hvs_resource_binary}" "${hvs_fixture}" "${base_dtb}"
else
  "${hvs_resource_binary}" "${hvs_fixture}"
fi
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/video/test_raspi4b_vec_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vec_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${vec_resource_binary}"
if [[ -f "${base_dtb}" ]]; then
  "${vec_resource_binary}" "${vec_fixture}" "${base_dtb}"
else
  "${vec_resource_binary}" "${vec_fixture}"
fi
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/video/test_raspi4b_hdmi_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${hdmi_resource_binary}"
if [[ -f "${base_dtb}" ]]; then
  "${hdmi_resource_binary}" "${hdmi_fixture}" "${base_dtb}"
else
  "${hdmi_resource_binary}" "${hdmi_fixture}"
fi
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/drivers/gpu" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hvs.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hvs.c" \
  "${root}/drivers/gpu/bcm2711_hvs.c" -o "${hvs_session_binary}"
"${hvs_session_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/drivers/gpu" \
  -I"${root}/drivers/power" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_vec.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vec.c" \
  "${root}/drivers/gpu/bcm2711_vec.c" -o "${vec_session_binary}"
"${vec_session_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/drivers/gpu" \
  -I"${root}/drivers/power" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_vec_pipeline.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vec_pipeline.c" \
  "${root}/drivers/gpu/bcm2711_hvs.c" \
  "${root}/drivers/gpu/bcm2711_pixelvalve.c" \
  "${root}/drivers/gpu/bcm2711_vec.c" -o "${vec_pipeline_binary}"
"${vec_pipeline_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_pixelvalve.c" \
  "${root}/drivers/gpu/bcm2711_pixelvalve.c" -o "${pixelvalve_binary}"
"${pixelvalve_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_pixelvalve_events.c" \
  "${root}/drivers/gpu/bcm2711_pixelvalve_events.c" \
  -o "${pixelvalve_events_binary}"
"${pixelvalve_events_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_pixelvalve_irq.c" \
  "${root}/drivers/gpu/bcm2711_pixelvalve_irq.c" \
  "${root}/drivers/gpu/bcm2711_pixelvalve_events.c" \
  -o "${pixelvalve_irq_binary}"
"${pixelvalve_irq_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_pixelvalve_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pixelvalve_irq.c" \
  -o "${raspi4b_pixelvalve_irq_binary}"
"${raspi4b_pixelvalve_irq_binary}"
dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${pixelvalve_fixture}" "${root}/tests/video/pixelvalve_fixture.dts"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/video/test_raspi4b_pixelvalve_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pixelvalve_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${pixelvalve_resource_binary}"
base_dtb="${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
if [[ -f "${base_dtb}" ]]; then
  "${pixelvalve_resource_binary}" "${pixelvalve_fixture}" "${base_dtb}"
else
  "${pixelvalve_resource_binary}" "${pixelvalve_fixture}"
fi
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_pixelvalve.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pixelvalve.c" \
  "${root}/drivers/gpu/bcm2711_pixelvalve.c" \
  -o "${pixelvalve_session_binary}"
"${pixelvalve_session_binary}"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_dsi_panel_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_panel_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" "${libfdt}/fdt_strerror.c" \
  "${libfdt}/fdt_empty_tree.c" "${libfdt}/fdt_addresses.c" \
  "${libfdt}/fdt_overlay.c" "${libfdt}/fdt_check.c" \
  -o "${dsi_panel_resource_binary}"
"${dsi_panel_resource_binary}" "${panel_fixture}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/pinctrl" -I"${root}/drivers/gpio" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_dsi_panel_gpio.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_panel_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  -o "${dsi_panel_gpio_binary}"
"${dsi_panel_gpio_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/pinctrl" \
  -I"${root}/drivers/gpio" -I"${root}/drivers/pwm" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_dsi_display.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_display.c" \
  -o "${raspi4b_dsi_display_binary}"
"${raspi4b_dsi_display_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/clock" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_dsi_pipeline.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_pipeline.c" \
  "${root}/drivers/gpu/bcm2711_hvs.c" \
  "${root}/drivers/gpu/bcm2711_pixelvalve.c" \
  -o "${dsi_pipeline_binary}"
"${dsi_pipeline_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/pinctrl" \
  -I"${root}/drivers/gpio" -I"${root}/drivers/pwm" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_dsi_panel_backlight.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_panel_backlight.c" \
  -o "${dsi_panel_backlight_binary}"
"${dsi_panel_backlight_binary}"
dtc -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/video/fixture.dts"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer -DCONFIG_ARCH_DCACHE \
  -DCONFIG_RASPI4B_FRAMEBUFFER_EARLY \
  -DCONFIG_RAM_START=0u -DCONFIG_RAM_END=0x30000000u \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  -I"${root}/drivers/mailbox" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_platform.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_early.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_session.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_selftest.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_mailbox.c" \
  "${root}/kernel/arch/arm64/qemu/qemu_raspi4b_memory.c" \
  "${root}/drivers/video/bcm2835_framebuffer.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" \
  "${root}/drivers/mailbox/bcm2835_mailbox.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${platform_binary}"
"${platform_binary}" "${fixture}"
"${platform_binary}" "${fixture}" session
"${platform_binary}" "${fixture}" selftest
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  -I"${root}/drivers/video" \
  "${root}/tests/video/test_dev.c" \
  "${root}/drivers/video/bcm2835_framebuffer_dev.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" -o "${dev_binary}"
"${dev_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_dsi.c" \
  "${root}/drivers/gpu/bcm2711_dsi.c" -o "${dsi_binary}"
"${dsi_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hvs.c" \
  "${root}/drivers/gpu/bcm2711_hvs.c" -o "${hvs_binary}"
"${hvs_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_core.c" \
  "${root}/drivers/gpu/bcm2711_hdmi.c" -o "${hdmi_core_binary}"
"${hdmi_core_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/drivers/gpu" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  -DCONFIG_BCM2711_HDMI_CEC=1 -DCONFIG_RASPI4B_HDMI_CEC=1 \
  -DCONFIG_BCM2711_HDMI_CEC_IRQ=1 -DCONFIG_RASPI4B_HDMI_CEC_IRQ=1 \
  -DCONFIG_BCM2711_HDMI_AUDIO=1 \
  "${root}/tests/video/test_raspi4b_hdmi.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi.c" \
  "${root}/drivers/gpu/bcm2711_hdmi.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_timing.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_phy.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_ddc.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_audio.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_audio_infoframe.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_audio_dma.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec.c" \
  "${root}/drivers/dma/bcm2835_dma.c" \
  "${root}/drivers/video/raspberrypi_edid.c" \
  -o "${raspi4b_hdmi_binary}"
"${raspi4b_hdmi_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/drivers/gpu" \
  -I"${root}/drivers/video" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_pipeline.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_pipeline.c" \
  -o "${raspi4b_hdmi_pipeline_binary}"
"${raspi4b_hdmi_pipeline_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/drivers/gpu" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_clocks.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_clocks.c" \
  "${root}/drivers/gpu/bcm2711_hdmi.c" -o "${hdmi_clocks_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/clock" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_dvp.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_dvp.c" \
  "${root}/drivers/clock/bcm2711_dvp.c" -o "${hdmi_dvp_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_l2.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_l2.c" -o "${hdmi_l2_binary}"
"${hdmi_l2_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/gpu" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_l2.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_l2.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_l2.c" -o "${hdmi_l2_bsp_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_hpd.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_hpd.c" -o "${hdmi_hpd_binary}"
"${hdmi_hpd_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/gpu" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_hpd.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_hpd.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_hpd.c" -o "${hdmi_hpd_bsp_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_timing.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_timing.c" -o "${hdmi_timing_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_phy.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_phy.c" -o "${hdmi_phy_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_ddc.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_ddc.c" -o "${hdmi_ddc_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_audio.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_audio.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_audio_infoframe.c" -o "${hdmi_audio_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_audio_infoframe.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_audio_infoframe.c" \
  -o "${hdmi_audio_infoframe_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/dma" \
  "${root}/tests/video/test_hdmi_audio_dma.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_audio_dma.c" \
  "${root}/drivers/dma/bcm2835_dma.c" -o "${hdmi_audio_dma_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_cec.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec.c" -o "${hdmi_cec_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_cec_irq.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_irq.c" \
  -o "${hdmi_cec_irq_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_hdmi_cec_protocol.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_protocol.c" \
  -o "${hdmi_cec_protocol_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_cec_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_irq.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_irq.c" \
  -o "${raspi4b_hdmi_cec_irq_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_cec_protocol.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_protocol.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_irq.c" \
  -o "${raspi4b_hdmi_cec_protocol_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_cec_runtime.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_runtime.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_irq.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_protocol.c" \
  -o "${raspi4b_hdmi_cec_runtime_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_cec_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_runtime.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.c" \
  "${root}/drivers/media/bcm2711_hdmi_cec_dev.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_irq.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_protocol.c" \
  -o "${raspi4b_hdmi_cec_dev_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_cec_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_runtime.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.c" \
  "${root}/drivers/media/bcm2711_hdmi_cec_dev.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_irq.c" \
  "${root}/drivers/gpu/bcm2711_hdmi_cec_protocol.c" \
  -o "${raspi4b_hdmi_cec_board_dev_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/media" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_cec_service.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_service.c" \
  -o "${raspi4b_hdmi_cec_service_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/cec/shell_include" \
  -I"${root}/tests/firmware/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}" \
  "${root}/tests/video/test_raspi4b_hdmi_cec_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_shell.c" \
  -o "${raspi4b_hdmi_cec_shell_binary}"
"${raspi4b_hdmi_cec_service_binary}"
"${raspi4b_hdmi_cec_shell_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_display.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_display.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_flip.c" \
  -o "${raspi4b_hdmi_display_binary}"
"${raspi4b_hdmi_display_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_flip.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_flip.c" \
  -o "${raspi4b_hdmi_flip_binary}"
"${raspi4b_hdmi_flip_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/cec/shell_include" \
  -I"${root}/tests/firmware/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}" \
  "${root}/tests/video/test_raspi4b_hdmi_display_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_display_shell.c" \
  -o "${raspi4b_hdmi_display_shell_binary}"
"${raspi4b_hdmi_display_shell_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/drivers/video" \
  "${root}/tests/video/test_edid_timing.c" \
  "${root}/drivers/video/edid_timing.c" -o "${edid_timing_binary}"
"${hdmi_phy_binary}"
"${hdmi_ddc_binary}"
"${hdmi_audio_binary}"
"${hdmi_audio_infoframe_binary}"
"${hdmi_audio_dma_binary}"
"${hdmi_cec_binary}"
"${hdmi_cec_irq_binary}"
"${hdmi_cec_protocol_binary}"
"${raspi4b_hdmi_cec_irq_binary}"
"${raspi4b_hdmi_cec_protocol_binary}"
"${raspi4b_hdmi_cec_runtime_binary}"
"${raspi4b_hdmi_cec_dev_binary}"
"${raspi4b_hdmi_cec_board_dev_binary}"
"${edid_timing_binary}"
"${hdmi_timing_binary}"
"${hdmi_hpd_bsp_binary}"
"${hdmi_l2_bsp_binary}"
"${hdmi_dvp_binary}"
"${hdmi_clocks_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/clock" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_hdmi_dvp.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_hdmi_dvp.c" \
  "${root}/drivers/clock/bcm2711_dvp.c" -o "${hdmi_dvp_binary}"
"${hdmi_dvp_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_vec.c" \
  "${root}/drivers/gpu/bcm2711_vec.c" -o "${vec_binary}"
"${vec_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/gpu" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_dsi_native.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_native.c" \
  "${root}/drivers/gpu/bcm2711_dsi.c" -o "${dsi_native_binary}"
"${dsi_native_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/gpu" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_dsi.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_native.c" \
  "${root}/drivers/gpu/bcm2711_dsi.c" -o "${dsi_session_binary}"
"${dsi_session_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_dsi_panel.c" \
  "${root}/drivers/gpu/bcm2711_dsi_panel.c" -o "${dsi_panel_binary}"
"${dsi_panel_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/gpu" \
  "${root}/tests/video/test_dsi_irq.c" \
  "${root}/drivers/gpu/bcm2711_dsi_irq.c" \
  "${root}/drivers/gpu/bcm2711_dsi.c" -o "${dsi_irq_binary}"
"${dsi_irq_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_dsi_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_irq.c" \
  "${root}/drivers/gpu/bcm2711_dsi_irq.c" \
  "${root}/drivers/gpu/bcm2711_dsi.c" -o "${raspi4b_dsi_irq_binary}"
"${raspi4b_dsi_irq_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_raspi4b_dsi_panel.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_dsi_panel.c" \
  "${root}/drivers/gpu/bcm2711_dsi_panel.c" \
  -o "${raspi4b_dsi_panel_binary}"
"${raspi4b_dsi_panel_binary}"
python3 - "${root}" "${mutation_dir}" "${libfdt}" "${panel_fixture}" \
  "${hvs_fixture}" "${pixelvalve_fixture}" "${vec_fixture}" \
  "${hdmi_fixture}" <<'PY'
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
out = Path(sys.argv[2])
source = (root / 'drivers/video/bcm2835_framebuffer_dev.c').read_text()
mutations = {
    'allow-readonly-write-mmap': (
        '(map->prot & PROT_WRITE) != 0 && access == O_RDONLY',
        'false',
    ),
    'skip-msync-flush': (
        'dev->surface->io.flush(dev->surface->io.context, address, length);',
        '(void)address;',
    ),
    'keep-mapping-count-after-munmap': (
        '          dev->mappings--;',
        '          (void)dev;',
    ),
    'unregister-with-active-mapping': (
        'if (dev->opens != 0 || dev->mappings != 0)',
        'if (dev->opens != 0)',
    ),
    'ignore-mmap-registration-failure': (
        'ret = mm_map_add(mm, map);\n  if (ret < 0)',
        'ret = mm_map_add(mm, map);\n  if (false)',
    ),
    'accept-unsupported-blank-mode': (
        'if (arg > FB_BLANK_POWERDOWN)',
        'if (false)',
    ),
    'ignore-blank-transition-failure': (
        'ret = dev->ops->blank(dev->ops->context,\n'
        '                                arg != FB_BLANK_UNBLANK);',
        'ret = 0;',
    ),
    'accept-incomplete-blank-ops': (
        '(ops != NULL && ops->blank == NULL)',
        'false',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) < 1:
        raise SystemExit(f'missing framebuffer mmap mutation anchor: {name}')
    mutated = out / f'framebuffer-dev-{name}.c'
    binary = out / f'framebuffer-dev-{name}'
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'),
            '-I', str(root), '-I', str(root / 'drivers/video'),
            str(root / 'tests/video/test_dev.c'),
            str(mutated),
            str(root / 'drivers/video/bcm2835_framebuffer_surface.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'framebuffer mmap mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'framebuffer mmap mutation was not rejected: {name}')
print(f'Framebuffer mmap reverse controls rejected: {len(mutations)}')

core_source = (root / 'drivers/video/bcm2835_framebuffer.c').read_text()
core_mutations = {
    'ignore-blank-response': (
        'return ret < 0 ? ret :\n'
        '         response_words == 1u && state == (blank ? 1u : 0u) ? 0 : -EIO;',
        'return ret;',
    ),
    'always-request-blank': (
        'uint32_t state = blank ? 1u : 0u;',
        'uint32_t state = 1u;',
    ),
}
for name, (old, new) in core_mutations.items():
    if core_source.count(old) != 1:
        raise SystemExit(f'missing framebuffer blank mutation anchor: {name}')
    mutated = out / f'framebuffer-core-{name}.c'
    binary = out / f'framebuffer-core-{name}'
    mutated.write_text(core_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-DCONFIG_ARCH_DCACHE', '-I', str(root / 'tests/genet/include'),
            '-I', str(root), '-I', str(root / 'drivers/video'),
            str(root / 'tests/video/test_framebuffer.c'),
            str(root / 'drivers/mailbox/bcm2835_mailbox.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'framebuffer blank mutation compile failed: {name}')
    rejected = False
    for mode in ('16', '17'):
        result = subprocess.run(
            [str(binary), mode], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL
        )
        if result.returncode != 0:
            rejected = True
            break
    if not rejected:
        raise SystemExit(f'framebuffer blank mutation was not rejected: {name}')
print(f'Framebuffer blank reverse controls rejected: {len(core_mutations)}')

dsi_source = (root / 'drivers/gpu/bcm2711_dsi.c').read_text()
dsi_mutations = {
    'accept-wrong-dsi-id': (
        'if (identity != BCM2711_DSI_ID_VALUE)',
        'if (false)',
    ),
    'skip-dsi-write-readback': (
        'ret = dsi_read_verify(dsi, offset, value);',
        '(void)dsi_read_verify(dsi, offset, value);\n      ret = 0;',
    ),
    'omit-dsi-display-enable': (
        '(((uint32_t)dsi->config.format << DISP0_FORMAT_SHIFT) &\n'
        '           DISP0_FORMAT_MASK) |\n'
        '          DISP0_ENABLE;',
        '(((uint32_t)dsi->config.format << DISP0_FORMAT_SHIFT) &\n'
        '           DISP0_FORMAT_MASK);',
    ),
    'omit-dsi-data-lane-enable': (
        'phyc = PHYC_DLANE0_ENABLE;',
        'phyc = 0;',
    ),
    'misencode-dsi-channel': (
        'pkth = ((uint32_t)channel << 6) | data_type;',
        'pkth = channel | data_type;',
    ),
    'omit-dsi-long-packet-mode': (
        'pktc |= TXPKTC_LONG;',
        '(void)pktc;',
    ),
    'publish-dsi-long-read-response': (
        '          (header & RXPKT_LONG) != 0u ||',
        '          false ||',
    ),
    'skip-dsi-transfer-quiesce': (
        '    int cleanup = dsi_transfer_quiesce(dsi);',
        '    (void)dsi_transfer_quiesce;\n    int cleanup = 0;',
    ),
}
for name, (old, new) in dsi_mutations.items():
    if dsi_source.count(old) != 1:
        raise SystemExit(f'missing DSI mutation anchor: {name}')
    mutated = out / f'dsi-{name}.c'
    binary = out / f'dsi-{name}'
    mutated.write_text(dsi_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_dsi.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI mutation was not rejected: {name}')
print(f'DSI controller reverse controls rejected: {len(dsi_mutations)}')

native_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_native.c'
).read_text()
native_mutations = {
    'allow-dsi-id-write': (
        'return !((index == 0u && offset == 0x74u) ||\n'
        '           (index == 1u && offset == 0x8cu)) &&\n'
        '         native_read_offset(index, offset);',
        'return native_read_offset(index, offset);',
    ),
    'reject-real-dsi1-id': (
        '    offset == native->size;',
        '    false;',
    ),
    'accept-wrong-dsi-phy-clock': (
        'dsi->phy_clock != expected_phy ||',
        '((void)expected_phy, false) ||',
    ),
    'accept-inactive-dsi-resource': (
        'if (!dsi->present || !dsi->active || dsi->base != expected_base ||',
        'if (!dsi->present || false || dsi->base != expected_base ||',
    ),
}
for name, (old, new) in native_mutations.items():
    if native_source.count(old) != 1:
        raise SystemExit(f'missing DSI native mutation anchor: {name}')
    mutated = out / f'dsi-native-{name}.c'
    binary = out / f'dsi-native-{name}'
    mutated.write_text(native_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_dsi_native.c'), str(mutated),
            str(root / 'drivers/gpu/bcm2711_dsi.c'), '-o', str(binary),
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI native mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI native mutation was not rejected: {name}')
print(f'DSI native reverse controls rejected: {len(native_mutations)}')

session_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi.c'
).read_text()
session_mutations = {
    'skip-requested-dsi-video': (
        'if (enable_video)',
        'if (enable_video && false)',
    ),
    'enable-dsi-video-unconditionally': (
        'if (enable_video)',
        'if (enable_video || true)',
    ),
    'use-fixed-dsi-video-rate': (
        'bcm2711_dsi_start(&session->native.controller,\n'
        '                              session->phy_clock_hz)',
        'bcm2711_dsi_start(&session->native.controller, 500000000u)',
    ),
    'drop-retained-dsi-clock': (
        '        {\n'
        '          session->clocks_acquired = true;\n'
        '        }\n'
        '      return dsi_fault(session, ret);',
        '        {\n'
        '          session->clocks_acquired = false;\n'
        '        }\n'
        '      return dsi_fault(session, ret);',
    ),
    'skip-dsi-clock-release': (
        'if (session->clock_initialized)\n'
        '    {\n'
        '      if (session->clocks_acquired)',
        'if (session->clock_initialized)\n'
        '    {\n'
        '      if (false)',
    ),
    'skip-stop-dsi-power-restore': (
        '  if (session->power_initialized)\n'
        '    {\n'
        '      ret = raspi_firmware_power_session_close(&session->power_session);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi_firmware_power_session_close(&session->power_session);',
    ),
    'skip-dsi-controller-recovery': (
        'if (session->video_enabled || session->native.controller.active ||\n'
        '      session->native.controller.fault)',
        'if (false)',
    ),
}
for name, (old, new) in session_mutations.items():
    matches = session_source.count(old)
    if name == 'skip-dsi-clock-release' and matches != 2:
        raise SystemExit(f'missing DSI session mutation anchor: {name}')
    elif name != 'skip-dsi-clock-release' and matches != 1:
        raise SystemExit(f'missing DSI session mutation anchor: {name}')
    mutated = out / f'dsi-session-{name}.c'
    binary = out / f'dsi-session-{name}'
    mutated.write_text(session_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi.c'), str(mutated),
            str(root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_native.c'),
            str(root / 'drivers/gpu/bcm2711_dsi.c'), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI session mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI session mutation was not rejected: {name}')
print(f'DSI session reverse controls rejected: {len(session_mutations)}')

panel_source = (root / 'drivers/gpu/bcm2711_dsi_panel.c').read_text()
panel_mutations = {
    'omit-panel-supply-enable': (
        'ret = panel_normal(panel->ops.supply(panel->ops.context, true));',
        'ret = 0;',
    ),
    'omit-panel-reset-release': (
        'ret = panel_normal(panel->ops.reset(panel->ops.context, false));',
        'ret = 0;',
    ),
    'omit-panel-backlight-enable': (
        'ret = panel_normal(panel->ops.backlight(panel->ops.context, true));',
        'ret = 0;',
    ),
    'skip-panel-command-delay': (
        'ret = panel_delay(panel, command->delay_after_us);',
        '(void)command->delay_after_us;\n      ret = 0;',
    ),
    'allow-overlong-panel-command': (
        'command->length > BCM2711_DSI_DCS_MAX_PARAMETERS ||',
        'false ||',
    ),
    'stop-panel-supply-in-backwards-direction': (
        'if (panel->ops.supply != NULL && panel->supply_touched)\n'
        '    {\n'
        '      ret = panel_normal(panel->ops.supply(panel->ops.context, false));',
        'if (panel->ops.supply != NULL && panel->supply_touched)\n'
        '    {\n'
        '      ret = panel_normal(panel->ops.supply(panel->ops.context, true));',
    ),
    'skip-recovery-reset': (
        'if (panel->reset_touched && panel->ops.reset != NULL)',
        'if (false)',
    ),
}
for name, (old, new) in panel_mutations.items():
    if panel_source.count(old) != 1:
        raise SystemExit(f'missing DSI panel mutation anchor: {name}')
    mutated = out / f'dsi-panel-{name}.c'
    binary = out / f'dsi-panel-{name}'
    mutated.write_text(panel_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_dsi_panel.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI panel mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI panel mutation was not rejected: {name}')
print(f'DSI panel reverse controls rejected: {len(panel_mutations)}')

irq_source = (root / 'drivers/gpu/bcm2711_dsi_irq.c').read_text()
irq_mutations = {
    'accept-spurious-dsi-irq': (
        'if (observed == 0u)',
        'if (false)',
    ),
    'skip-dsi-irq-ack': (
        '  if (observed == 0u)\n'
        '    {\n'
        '      return dsi_irq_fault(session, -ENOENT);\n'
        '    }\n'
        '  ret = dsi_irq_write(session, stat_offset, observed);',
        '  if (observed == 0u)\n'
        '    {\n'
        '      return dsi_irq_fault(session, -ENOENT);\n'
        '    }\n'
        '  ret = 0;',
    ),
    'leave-gic-enabled-on-error': (
        '  if (session->attached)\n'
        '    {\n'
        '      (void)session->gic->disable(session->gic_context, session->irq);\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      (void)session->gic->disable(session->gic_context, session->irq);\n'
        '    }',
    ),
    'restore-wrong-dsi-inten': (
        'ret = dsi_irq_write_verify(session, enable_offset,\n'
        '                                 session->saved_inten);',
        'ret = dsi_irq_write_verify(session, enable_offset,\n'
        '                                 session->owned_errors);',
    ),
    'ignore-dsi-inten-drift': (
        'if (ret == 0 && verify != session->owned_errors)',
        'if (false)',
    ),
    'map-all-dsi-errors-to-timeout': (
        'error = (observed & ~session->timeout_errors) != 0u ? -EIO : -ETIMEDOUT;',
        'error = -ETIMEDOUT;',
    ),
    'leave-dsi-irq-owner-locked': (
        '  session->dsi->interrupt_owner = NULL;\n'
        '  memset(session, 0, sizeof(*session));',
        '  if (false)\n'
        '    session->dsi->interrupt_owner = NULL;\n'
        '  memset(session, 0, sizeof(*session));',
    ),
}
for name, (old, new) in irq_mutations.items():
    if irq_source.count(old) != 1:
        raise SystemExit(f'missing DSI IRQ mutation anchor: {name}')
    mutated = out / f'dsi-irq-{name}.c'
    binary = out / f'dsi-irq-{name}'
    mutated.write_text(irq_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_dsi_irq.c'), str(mutated),
            str(root / 'drivers/gpu/bcm2711_dsi.c'), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI IRQ mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI IRQ mutation was not rejected: {name}')
print(f'DSI IRQ reverse controls rejected: {len(irq_mutations)}')

core_source = (root / 'drivers/gpu/bcm2711_dsi.c').read_text()
core_mutations = {
    'allow-dcs-while-dsi-irq-owned': (
        '  if (dsi->interrupt_owner != NULL)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }\n'
        '  if (receive)',
        '  if (false)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }\n'
        '  if (receive)',
    ),
    'allow-core-recovery-while-dsi-irq-owned': (
        '  if (dsi->interrupt_owner != NULL)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }\n'
        '  if (!dsi->fault)',
        '  if (false)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }\n'
        '  if (!dsi->fault)',
    ),
}
for name, (old, new) in core_mutations.items():
    if core_source.count(old) != 1:
        raise SystemExit(f'missing DSI core IRQ mutation anchor: {name}')
    mutated = out / f'dsi-core-irq-{name}.c'
    binary = out / f'dsi-core-irq-{name}'
    mutated.write_text(core_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_dsi_irq.c'),
            str(root / 'drivers/gpu/bcm2711_dsi_irq.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI core IRQ mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI core IRQ mutation was not rejected: {name}')
print(f'DSI core IRQ reverse controls rejected: {len(core_mutations)}')

binding_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_irq.c'
).read_text()
binding_mutations = {
    'accept-wrong-dsi-irq': (
        'if (session->irq != expected || session->native.irq != expected)',
        'if (session->native.irq != expected && session->irq == expected)',
    ),
    'accept-wrong-dsi-controller-base': (
        '      session->native.controller.base != session->native.base)',
        '      false)',
    ),
}
for name, (old, new) in binding_mutations.items():
    if binding_source.count(old) != 1:
        raise SystemExit(f'missing DSI IRQ binding mutation anchor: {name}')
    mutated = out / f'dsi-irq-binding-{name}.c'
    binary = out / f'dsi-irq-binding-{name}'
    mutated.write_text(binding_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi_irq.c'), str(mutated),
            str(root / 'drivers/gpu/bcm2711_dsi_irq.c'),
            str(root / 'drivers/gpu/bcm2711_dsi.c'), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI IRQ binding mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI IRQ binding mutation was not rejected: {name}')
print(f'DSI IRQ binding reverse controls rejected: {len(binding_mutations)}')

lifecycle_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_panel.c'
).read_text()
lifecycle_mutations = {
    'omit-board-dsi-start': (
        '  binding->video_touched = true;\n'
        '  ret = raspi4b_dsi_start(binding->dsi, limits, true);',
        '  binding->video_touched = true;\n'
        '  (void)limits;\n'
        '  ret = 0;',
    ),
    'skip-optional-dsi-irq-arm': (
        'if (enable_irq)',
        'if (enable_irq && false)',
    ),
    'skip-board-irq-stop': (
        '  if (binding->irq_touched)\n'
        '    {\n'
        '      ret = raspi4b_dsi_irq_stop(binding->irq);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_dsi_irq_stop(binding->irq);',
    ),
    'skip-board-dsi-stop': (
        '  if (binding->video_touched)\n'
        '    {\n'
        '      ret = raspi4b_dsi_stop(binding->dsi);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_dsi_stop(binding->dsi);',
    ),
    'skip-board-irq-recovery': (
        '  if (binding->irq_touched)\n'
        '    {\n'
        '      ret = raspi4b_dsi_irq_recover_close(binding->irq);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_dsi_irq_recover_close(binding->irq);',
    ),
    'ignore-dsi-irq-binding-mismatch': (
        'irq->irq.dsi != &dsi->native.controller ||',
        'false ||',
    ),
    'skip-board-dsi-recovery': (
        'ret = raspi4b_dsi_recover_close(binding->dsi);',
        'ret = 0;',
    ),
    'break-board-panel-self-pointer': (
        'binding->panel.identity = &binding->panel;',
        'binding->panel.identity = NULL;',
    ),
}
for name, (old, new) in lifecycle_mutations.items():
    if lifecycle_source.count(old) != 1:
        raise SystemExit(f'missing DSI panel lifecycle mutation anchor: {name}')
    mutated = out / f'dsi-panel-lifecycle-{name}.c'
    binary = out / f'dsi-panel-lifecycle-{name}'
    mutated.write_text(lifecycle_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi_panel.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_dsi_panel.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI panel lifecycle mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI panel lifecycle mutation was not rejected: {name}')
print(f'DSI panel lifecycle reverse controls rejected: {len(lifecycle_mutations)}')

libfdt = Path(sys.argv[3])
panel_fixture = Path(sys.argv[4])
hvs_fixture = Path(sys.argv[5])
pixelvalve_fixture = Path(sys.argv[6])
vec_fixture = Path(sys.argv[7])
hdmi_fixture = Path(sys.argv[8])
resource_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_panel_resources.c'
).read_text()
resource_mutations = {
    'allow-invalid-panel-gpio-flags': (
        'line < 2u || line > 27u || flags > 1u)',
        'line < 2u || line > 27u)',
    ),
    'allow-panel-gpio-outside-header': (
        'line < 2u || line > 27u || flags > 1u)',
        'false || flags > 1u)',
    ),
    'allow-shared-reset-enable-pin': (
        'if (local.reset.present && local.enable.present &&\n'
        '      local.reset.pin == local.enable.pin)',
        'if (false)',
    ),
    'accept-disabled-panel-gpio-controller': (
        '  ret = dtb_node_available_recursive(fdt, match);\n'
        '  if (ret != 1)\n'
        '    {\n'
        '      return ret < 0 ? ret : -ENODEV;\n'
        '    }',
        '  ret = dtb_node_available_recursive(fdt, match);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }',
    ),
    'accept-disabled-backlight-node': (
        '  if (node < 0 || dtb_node_available_recursive(fdt, node) != 1 ||\n'
        '      panel_compatible(fdt, node, "pwm-backlight") != 1)',
        '  if (node < 0 ||\n'
        '      panel_compatible(fdt, node, "pwm-backlight") != 1)',
    ),
    'ignore-panel-endpoint-link': (
        'if (device == active_panel)',
        'if (device == active_panel && false)',
    ),
    'accept-multiple-active-panels': (
        'if (active_matches != 1)',
        'if (active_matches == 0)',
    ),
}
for name, (old, new) in resource_mutations.items():
    if resource_source.count(old) != 1:
        raise SystemExit(f'missing DSI panel resource mutation anchor: {name}')
    mutated = out / f'dsi-panel-resource-{name}.c'
    binary = out / f'dsi-panel-resource-{name}'
    mutated.write_text(resource_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-D_GNU_SOURCE', '-g', '-Wall',
            '-Wextra', '-Werror', '-fsanitize=address,undefined',
            '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(libfdt),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_dsi_panel_resources.c'),
            str(mutated),
            str(root / 'bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.c'),
            str(root / 'libs/libc/fdt/dt_access.c'),
            str(libfdt / 'fdt.c'), str(libfdt / 'fdt_ro.c'),
            str(libfdt / 'fdt_wip.c'), str(libfdt / 'fdt_sw.c'),
            str(libfdt / 'fdt_rw.c'), str(libfdt / 'fdt_strerror.c'),
            str(libfdt / 'fdt_empty_tree.c'),
            str(libfdt / 'fdt_addresses.c'),
            str(libfdt / 'fdt_overlay.c'),
            str(libfdt / 'fdt_check.c'), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI panel resource mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary), str(panel_fixture)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'DSI panel resource mutation was not rejected: {name}'
        )
print(f'DSI panel resource reverse controls rejected: {len(resource_mutations)}')

gpio_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_panel_gpio.c'
).read_text()
gpio_mutations = {
    'ignore-panel-gpio-polarity': (
        'return active_high ? logical : !logical;',
        'return active_high ? logical : logical;',
    ),
    'drop-caller-latch-assertion': (
        'original->state.latch_known = latch->known;',
        'original->state.latch_known = false;',
    ),
    'preload-supply-enabled': (
        'electrical(binding->resources.enable.active_high, false) }',
        'electrical(binding->resources.enable.active_high, true) }',
    ),
    'skip-panel-gpio-restore': (
        'ret = gpio_normal(bcm2711_pinctrl_restore(&binding->pins));',
        'ret = 0;',
    ),
    'ignore-panel-output-fault': (
        'binding->fault |= ret == -EUCLEAN || binding->pins.fault;',
        'binding->fault = false;',
    ),
    'swap-panel-reset-sideband': (
        'return raspi4b_dsi_panel_gpio_set_reset(context, asserted);',
        'return raspi4b_dsi_panel_gpio_set_enable(context, asserted);',
    ),
    'skip-acquire-failure-cleanup': (
        '      int cleanup = gpio_restore_release(binding);\n'
        '      return cleanup < 0 ? cleanup : ret;',
        '      return ret;',
    ),
}
for name, (old, new) in gpio_mutations.items():
    if gpio_source.count(old) != 1:
        raise SystemExit(f'missing DSI panel GPIO mutation anchor: {name}')
    mutated = out / f'dsi-panel-gpio-{name}.c'
    binary = out / f'dsi-panel-gpio-{name}'
    mutated.write_text(gpio_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/gpio/include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/pinctrl'),
            '-I', str(root / 'drivers/gpio'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi_panel_gpio.c'),
            str(mutated),
            str(root / 'drivers/pinctrl/bcm2711_pinctrl.c'),
            str(root / 'drivers/gpio/bcm2711_gpio.c'), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI panel GPIO mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI panel GPIO mutation was not rejected: {name}')
print(f'DSI panel GPIO reverse controls rejected: {len(gpio_mutations)}')

display_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_display.c'
).read_text()
display_mutations = {
    'accept-inactive-display-resource': (
        'if (!resources.present || !resources.active)',
        'if (!resources.present)',
    ),
    'skip-display-gpio-acquire': (
        'ret = raspi4b_dsi_panel_gpio_acquire(&display->gpio);',
        'ret = 0;',
    ),
    'drop-display-panel-ownership': (
        'display->panel_owned = true;',
        'display->panel_owned = false;',
    ),
    'ignore-display-panel-stop-failure': (
        '      ret = raspi4b_dsi_panel_stop(&display->panel);\n'
        '      if (ret < 0)',
        '      ret = raspi4b_dsi_panel_stop(&display->panel);\n'
        '      if (false)',
    ),
    'skip-display-panel-recovery': (
        '  if (display->panel_owned)\n'
        '    {\n'
        '      ret = raspi4b_dsi_panel_recover_close(&display->panel);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_dsi_panel_recover_close(&display->panel);',
    ),
    'skip-display-dsi-close': (
        'ret = raspi4b_dsi_close(&display->dsi);',
        'ret = 0;',
    ),
    'stop-display-with-panel-active': (
        '  if (display->panel_owned)\n'
        '    {\n'
        '      ret = raspi4b_dsi_panel_stop(&display->panel);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_dsi_panel_stop(&display->panel);',
    ),
    'skip-display-backlight-acquire': (
        '      ret = raspi4b_dsi_panel_backlight_acquire(&display->backlight);',
        '      ret = 0;',
    ),
    'skip-display-backlight-release': (
        '      ret = raspi4b_dsi_panel_backlight_release(&display->backlight);',
        '      ret = 0;',
    ),
    'skip-display-backlight-recovery': (
        '  if (display->backlight_owned)\n'
        '    {\n'
        '      ret = raspi4b_dsi_panel_backlight_recover_close(&display->backlight);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_dsi_panel_backlight_recover_close(&display->backlight);',
    ),
    'skip-display-backlight-close': (
        '      ret = raspi4b_dsi_panel_backlight_close(&display->backlight);',
        '      ret = 0;',
    ),
}
for name, (old, new) in display_mutations.items():
    if display_source.count(old) != 1:
        raise SystemExit(f'missing DSI display mutation anchor: {name}')
    mutated = out / f'dsi-display-{name}.c'
    binary = out / f'dsi-display-{name}'
    mutated.write_text(display_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'drivers/pinctrl'),
            '-I', str(root / 'drivers/gpio'),
            '-I', str(root / 'drivers/pwm'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi_display.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI display mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI display mutation was not rejected: {name}')
print(f'DSI display reverse controls rejected: {len(display_mutations)}')

backlight_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_panel_backlight.c'
).read_text()
backlight_mutations = {
    'ignore-backlight-polarity': (
        'binding->inverted = resources->backlight_inverted;',
        'binding->inverted = false;',
    ),
    'select-wrong-backlight-channel': (
        'binding->channel = resources->backlight_channel;',
        'binding->channel = 0u;',
    ),
    'leave-backlight-on-when-off': (
        'duty = on ? binding->range : 0u;',
        'duty = on ? binding->range : binding->range;',
    ),
    'accept-zero-backlight-range': (
        'if (cycles < 2u || cycles > UINT32_MAX)',
        'if (cycles > UINT32_MAX)',
    ),
    'skip-backlight-pwm-restore': (
        'ret = raspi4b_pwm_session_restore(&binding->pwm);',
        'ret = 0;',
    ),
    'use-close-instead-of-recover': (
        '      ret = status.fault ?\n'
        '            raspi4b_pwm_session_recover_close(&binding->pwm) :\n'
        '            raspi4b_pwm_session_close(&binding->pwm);',
        '      ret = raspi4b_pwm_session_close(&binding->pwm);',
    ),
    'ignore-backlight-apply-failure': (
        '    binding->inverted, false, true);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return backlight_fault(binding, ret);',
        '    binding->inverted, false, true);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;',
    ),
}
for name, (old, new) in backlight_mutations.items():
    if backlight_source.count(old) != 1:
        raise SystemExit(f'missing DSI backlight mutation anchor: {name}')
    mutated = out / f'dsi-backlight-{name}.c'
    binary = out / f'dsi-backlight-{name}'
    mutated.write_text(backlight_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'drivers/pinctrl'),
            '-I', str(root / 'drivers/gpio'),
            '-I', str(root / 'drivers/pwm'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi_panel_backlight.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'DSI backlight mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'DSI backlight mutation was not rejected: {name}')
print(f'DSI backlight reverse controls rejected: {len(backlight_mutations)}')

hvs_source = (root / 'drivers/gpu/bcm2711_hvs.c').read_text()
hvs_mutations = {
    'accept-oversized-plane': (
        'framebuffer->width > HVS5_FRAMEBUFFER_MAX_WIDTH ||',
        'false ||',
    ),
    'reuse-active-hvs-channel': (
        'if ((control & (HVS5_DISPCTRLX_ENABLE | HVS5_DISPCTRLX_RESET)) != 0u)',
        'if (false)',
    ),
    'include-end-in-dlist-size': (
        '((BCM2711_HVS_PLANE_WORDS & HVS5_CTL0_SIZE_MASK) <<',
        '((BCM2711_HVS_PLANE_DLIST_DWORDS & HVS5_CTL0_SIZE_MASK) <<',
    ),
    'use-wrong-hvs5-pixel-order': (
        '(HVS5_CTL0_ORDER_ARGB << HVS5_CTL0_ORDER_SHIFT) |',
        '(0u << HVS5_CTL0_ORDER_SHIFT) |',
    ),
    'omit-pitch-word': (
        'words[7] = framebuffer->stride;',
        'words[7] = 0u;',
    ),
    'omit-final-channel-enable': (
        'control | HVS5_DISPCTRLX_ENABLE);',
        'control);',
    ),
    'omit-channel-reset-command': (
        'ret = hvs_write(hvs, control_offset, HVS5_DISPCTRLX_RESET);',
        'ret = hvs_write(hvs, control_offset, 0u);',
    ),
    'enable-channel-before-plane': (
        'ret = hvs_write_verify(hvs, control_offset, control);',
        'ret = hvs_write_verify(hvs, control_offset,\n'
        '                        control | HVS5_DISPCTRLX_ENABLE);',
    ),
    'ignore-mmio-readback-mismatch': (
        'return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;',
        'return ret < 0 ? ret : 0;',
    ),
    'omit-global-control-restore': (
        '      ret = hvs_write_verify(hvs, HVS5_DISPCTRL,\n'
        '                             hvs->saved_global_control);',
        '      ret = 0;',
    ),
    'omit-dsp3-output-route': (
        '  global_control |= (hvs->config.output == BCM2711_HVS_OUTPUT_3 ?\n'
        '                     hvs->config.channel : 3u) << HVS5_DSP3_MUX_SHIFT;',
        '  global_control |= 3u << HVS5_DSP3_MUX_SHIFT;',
    ),
    'omit-dsp4-output-route': (
        '  eoln = hvs->config.output == BCM2711_HVS_OUTPUT_4 ?\n'
        '         hvs->config.channel : 3u;',
        '  eoln = 3u;',
    ),
    'omit-dsp5-output-route': (
        '  dither = hvs->config.output == BCM2711_HVS_OUTPUT_5 ?\n'
        '           hvs->config.channel : 3u;',
        '  dither = 3u;',
    ),
    'accept-channel-wrong-fixed-output': (
        '      case BCM2711_HVS_OUTPUT_0:\n'
        '        return config->channel == 0u;',
        '      case BCM2711_HVS_OUTPUT_0:\n'
        '        return true;',
    ),
    'overlap-active-flip-dlist': (
        '      (dlist_dword < hvs->active_dlist_dword +\n'
        '                       BCM2711_HVS_PLANE_DLIST_DWORDS &&\n'
        '       hvs->active_dlist_dword <\n'
        '         dlist_dword + BCM2711_HVS_PLANE_DLIST_DWORDS)',
        '      (false)',
    ),
    'allow-flip-geometry-change': (
        '  if (framebuffer->width != hvs->framebuffer.width ||\n'
        '      framebuffer->height != hvs->framebuffer.height ||\n'
        '      framebuffer->stride != hvs->framebuffer.stride ||\n'
        '      framebuffer->format != hvs->framebuffer.format)',
        '  if (false)',
    ),
    'allow-abort-after-flip-commit': (
        '  if (hvs->flip_committed)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
    ),
    'complete-flip-without-displact-confirm': (
        '  if (active != hvs->flip_to_dlist_dword)\n'
        '    {\n'
        '      return -EAGAIN;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return -EAGAIN;\n'
        '    }',
    ),
}
for name, (old, new) in hvs_mutations.items():
    if hvs_source.count(old) != 1:
        raise SystemExit(f'missing HVS mutation anchor: {name}')
    mutated = out / f'hvs-{name}.c'
    binary = out / f'hvs-{name}'
    mutated.write_text(hvs_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hvs.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HVS mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HVS mutation was not rejected: {name}')
print(f'HVS reverse controls rejected: {len(hvs_mutations)}')

vec_source = (root / 'drivers/gpu/bcm2711_vec.c').read_text()
vec_mutations = {
    'accept-mode-with-wrong-htotal': (
        'timing->htotal != g_modes[(unsigned int)mode].htotal ||',
        'false ||',
    ),
    'use-wrong-bcm2711-dac-config': (
        'ret = vec_write_verify(vec, VEC_DAC_CONFIG,\n'
        '                             VEC_DAC_CONFIG_BCM2711);',
        'ret = vec_write_verify(vec, VEC_DAC_CONFIG, 0u);',
    ),
    'omit-custom-subcarrier-high-word': (
        '(profile->custom_freq >> 16) & 0xffffu);',
        '0u);',
    ),
    'omit-final-vec-enable': (
        'ret = vec_write_verify(vec, VEC_CFG, VEC_CFG_VEC_EN);',
        'ret = vec_write_verify(vec, VEC_CFG, 0u);',
    ),
    'use-wrong-vec-enable-bit': (
        '#define VEC_CFG_VEC_EN                (UINT32_C(1) << 3)',
        '#define VEC_CFG_VEC_EN                (UINT32_C(1) << 1)',
    ),
    'omit-dac-powerdown': (
        '      ret = vec_write_verify(vec, VEC_DAC_MISC, VEC_DAC_MISC_POWERDOWN);',
        '      ret = vec_write_verify(vec, VEC_DAC_MISC, 0u);',
    ),
    'omit-healthy-stop-restore': (
        '  if (vec->fault)\n'
        '    {\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  ret = vec_disable_output(vec);\n'
        '  if (ret == 0)\n'
        '    {\n'
        '      ret = vec_restore(vec);\n'
        '    }\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return vec_fault(vec, ret);\n'
        '    }\n'
        '  vec->active = false;',
        '  if (vec->fault)\n'
        '    {\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  ret = vec_disable_output(vec);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return vec_fault(vec, ret);\n'
        '    }\n'
        '  vec->active = false;',
    ),
    'accept-busy-vec-controller': (
        '(*values[index] & (VEC_CFG_VEC_EN | VEC_CFG_ENABLE)) != 0u)',
        'false)',
    ),
    'ignore-vec-readback-mismatch': (
        'return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;',
        'return ret < 0 ? ret : 0;',
    ),
}
for name, (old, new) in vec_mutations.items():
    if vec_source.count(old) != 1:
        raise SystemExit(f'missing VEC mutation anchor: {name}')
    mutated = out / f'vec-{name}.c'
    binary = out / f'vec-{name}'
    mutated.write_text(vec_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_vec.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'VEC mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'VEC mutation was not rejected: {name}')
print(f'VEC reverse controls rejected: {len(vec_mutations)}')

vec_resource_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_vec_resources.c'
).read_text()
vec_resource_mutations = {
    'accept-foreign-vec-compatible': (
        '      if (match != actual)\n'
        '        {\n'
        '          return -EINVAL;\n'
        '        }',
        '      if (false)\n'
        '        {\n'
        '          return -EINVAL;\n'
        '        }',
    ),
    'validate-disabled-vec-as-active': (
        '      if (active)\n'
        '        {\n'
        '          ret = vec_validate(fdt, node, &result);',
        '      if (true)\n'
        '        {\n'
        '          ret = vec_validate(fdt, node, &result);',
    ),
    'ignore-translated-vec-window': (
        'if (ret < 0 || address != RASPI4B_VEC_CPU_BASE ||',
        'if (ret < 0 || false ||',
    ),
    'ignore-vec-window-size': (
        'size != RASPI4B_VEC_WINDOW_SIZE ||',
        'false ||',
    ),
    'skip-vec-interrupt-validation': (
        'ret = vec_validate_interrupt(fdt, node);',
        'ret = vec_validate_interrupt(fdt, node);\n'
        '  if (ret == -EINVAL)\n'
        '    {\n'
        '      ret = 0;\n'
        '    }',
    ),
    'accept-wrong-vec-clock-id': (
        'vec_be32(property + 4u) != RASPI4B_VEC_CLOCK_ID)',
        'false)',
    ),
    'accept-clock-names-on-vec': (
        '  property = dtb_property(fdt, node, "clock-names", &length);\n'
        '  if (property != NULL || length != DTB_ERR_NOTFOUND)',
        '  property = dtb_property(fdt, node, "clock-names", &length);\n'
        '  if (false)',
    ),
    'accept-wrong-vec-power-domain': (
        'vec_be32(property + 4u) != RASPI4B_VEC_POWER_DOMAIN)',
        'false)',
    ),
    'accept-wrong-vec-power-provider': (
        '  property = dtb_property(fdt, node, "power-domains", &length);\n'
        '  if (property == NULL || length != 8 ||\n'
        '      dtb_phandle_node(fdt, vec_be32(property)) != provider ||',
        '  property = dtb_property(fdt, node, "power-domains", &length);\n'
        '  if (property == NULL || length != 8 ||\n'
        '      false ||',
    ),
}
for name, (old, new) in vec_resource_mutations.items():
    if vec_resource_source.count(old) != 1:
        raise SystemExit(f'missing VEC resource mutation anchor: {name}')
    mutated = out / f'vec-resource-{name}.c'
    binary = out / f'vec-resource-{name}'
    mutated.write_text(vec_resource_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-D_GNU_SOURCE', '-g', '-Wall', '-Wextra',
            '-Werror', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(libfdt),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_vec_resources.c'),
            str(mutated), str(root / 'libs/libc/fdt/dt_access.c'),
            str(libfdt / 'fdt.c'), str(libfdt / 'fdt_ro.c'),
            str(libfdt / 'fdt_wip.c'), str(libfdt / 'fdt_sw.c'),
            str(libfdt / 'fdt_rw.c'), str(libfdt / 'fdt_strerror.c'),
            str(libfdt / 'fdt_empty_tree.c'), str(libfdt / 'fdt_addresses.c'),
            str(libfdt / 'fdt_overlay.c'), str(libfdt / 'fdt_check.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'VEC resource mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary), str(vec_fixture)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    if result.returncode == 0:
        raise SystemExit(
            f'VEC resource mutation was not rejected: {name}'
        )
print(
    f'VEC resource reverse controls rejected: '
    f'{len(vec_resource_mutations)}'
)

vec_session_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_vec.c'
).read_text()
vec_session_mutations = {
    'bind-inactive-vec-resource': (
        'if (!resources->present || !resources->active ||',
        'if (!resources->present || false ||',
    ),
    'allow-unlisted-vec-dac-test': (
        '      case 0x214u:\n'
        '        return true;',
        '      case 0x214u:\n'
        '      case 0x20cu:\n'
        '        return true;',
    ),
    'use-wrong-vec-clock-target': (
        'session->clock_target_hz = RASPI4B_VEC_CLOCK_HZ;',
        'session->clock_target_hz = UINT32_C(100000000);',
    ),
    'use-unbounded-clock-range': (
        '  minimum = limits.configured_hz < session->clock_target_hz ?\n'
        '            limits.configured_hz : session->clock_target_hz;',
        '  minimum = limits.minimum_hz;',
    ),
    'skip-clock-session-acquire': (
        'ret = firmware_clock_session_acquire(&session->clock_session);',
        'ret = 0;',
    ),
    'skip-power-on-before-vec': (
        '  ret = raspi_firmware_power_session_set(&session->power_session, true);',
        '  ret = 0;',
    ),
    'skip-vec-core-start': (
        'ret = bcm2711_vec_start(&session->controller, session->mode,\n'
        '                          &session->timing);',
        'ret = 0;',
    ),
    'skip-vec-core-stop': (
        'ret = bcm2711_vec_stop(&session->controller);',
        'ret = 0;',
    ),
    'ignore-clock-state-drift': (
        'if (healthy && enabled != session->clock_enabled)',
        'if (false && healthy && enabled != session->clock_enabled)',
    ),
    'skip-clock-disable-write': (
        '  if (enabled)\n'
        '    {\n'
        '      ret = firmware_clock_set_state(&session->firmware_clock,\n'
        '                                     session->clock_id, false, &enabled);',
        '  if (false && enabled)\n'
        '    {\n'
        '      ret = firmware_clock_set_state(&session->firmware_clock,\n'
        '                                     session->clock_id, false, &enabled);',
    ),
    'skip-power-restore-on-stop': (
        'ret = raspi_firmware_power_session_close(&session->power_session);',
        'ret = 0;',
    ),
    'skip-vec-core-recovery': (
        'ret = bcm2711_vec_recover_close(&session->controller);',
        'ret = 0;',
    ),
}
for name, (old, new) in vec_session_mutations.items():
    if vec_session_source.count(old) != 1:
        raise SystemExit(f'missing VEC session mutation anchor: {name}')
    mutated = out / f'vec-session-{name}.c'
    binary = out / f'vec-session-{name}'
    mutated.write_text(vec_session_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'drivers/power'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_vec.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_vec.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'VEC session mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'VEC session mutation was not rejected: {name}'
        )
print(
    f'VEC session reverse controls rejected: '
    f'{len(vec_session_mutations)}'
)

vec_pipeline_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_vec_pipeline.c'
).read_text()
vec_pipeline_mutations = {
    'accept-wrong-pipeline-hvs-channel': (
        'config->hvs_channel != VEC_PIPELINE_HVS_CHANNEL)',
        'false)',
    ),
    'bind-pipeline-to-wrong-hvs-output': (
        'raspi4b_hvs_initialize(&local.hvs, BCM2711_HVS_OUTPUT_1,',
        'raspi4b_hvs_initialize(&local.hvs, BCM2711_HVS_OUTPUT_0,',
    ),
    'bind-pipeline-to-wrong-pixelvalve': (
        '&local.pixelvalve, RASPI4B_PIXELVALVE_PORT3, false);',
        '&local.pixelvalve, RASPI4B_PIXELVALVE_PORT2, false);',
    ),
    'allow-wrong-surface-byte-order': (
        'if (surface->pixel_order != BCM2835_FRAMEBUFFER_BGR)',
        'if (false && surface->pixel_order != BCM2835_FRAMEBUFFER_BGR)',
    ),
    'allow-reversed-surface-alpha': (
        'if (surface->alpha_mode == BCM2835_FRAMEBUFFER_ALPHA_REVERSED)',
        'if (false && surface->alpha_mode == BCM2835_FRAMEBUFFER_ALPHA_REVERSED)',
    ),
    'skip-vec-surface-flush': (
        'ret = bcm2835_framebuffer_surface_flush_all(surface);',
        'ret = 0;',
    ),
    'enable-vec-before-timing-prepare': (
        'ret = raspi4b_vec_prepare(&pipeline->vec, mode, timing);',
        'ret = raspi4b_vec_enable(&pipeline->vec);',
    ),
    'omit-final-vec-enable': (
        '  pipeline->vec_enabled = true;\n'
        '  ret = raspi4b_vec_enable(&pipeline->vec);',
        '  pipeline->vec_enabled = true;\n'
        '  ret = 0;',
    ),
    'stop-pixelvalve-before-vec': (
        '  if (pipeline->vec_enabled)\n'
        '    {\n'
        '      ret = raspi4b_vec_disable(&pipeline->vec);',
        '  if (false && pipeline->vec_enabled)\n'
        '    {\n'
        '      ret = raspi4b_vec_disable(&pipeline->vec);',
    ),
    'skip-vec-output-recovery': (
        '  if (pipeline->vec_enabled || pipeline->vec.controller.active ||\n'
        '      pipeline->vec.controller.fault)',
        '  if (false && (pipeline->vec_enabled ||\n'
        '                pipeline->vec.controller.active ||\n'
        '                pipeline->vec.controller.fault))',
    ),
    'skip-hvs-stop-in-pipeline': (
        '  if (pipeline->hvs_started)\n'
        '    {\n'
        '      ret = raspi4b_hvs_stop(&pipeline->hvs);',
        '  if (false && pipeline->hvs_started)\n'
        '    {\n'
        '      ret = raspi4b_hvs_stop(&pipeline->hvs);',
    ),
    'arm-vsync-before-pipeline-active': (
        'if (pipeline->vsync_armed || !pipeline->hvs_started ||\n'
        '      !pipeline->pixelvalve_started || !pipeline->vec_enabled)',
        'if (pipeline->vsync_armed || false)',
    ),
    'omit-vsync-gic-enable': (
        'ret = raspi4b_pixelvalve_irq_enable(&pipeline->vsync_irq);',
        'ret = 0;',
    ),
    'disarm-vsync-with-pending-event': (
        'if (pipeline->vsync_events.pending != 0u)',
        'if (false && pipeline->vsync_events.pending != 0u)',
    ),
    'omit-vsync-gic-disable': (
        'ret = raspi4b_pixelvalve_irq_disable(&pipeline->vsync_irq);',
        'ret = 0;',
    ),
    'omit-vsync-fault-recovery': (
        'if (pipeline->vsync_armed || pipeline->vsync_irq.router.fault)',
        'if (false && (pipeline->vsync_armed ||\n'
        '                  pipeline->vsync_irq.router.fault))',
    ),
    'stop-without-vsync-disarm': (
        '  if (pipeline->vsync_armed)\n'
        '    {\n'
        '      ret = raspi4b_vec_pipeline_disarm_vsync(pipeline);',
        '  if (false && pipeline->vsync_armed)\n'
        '    {\n'
        '      ret = raspi4b_vec_pipeline_disarm_vsync(pipeline);',
    ),
    'take-vsync-always-empty': (
        '  value = raspi4b_pixelvalve_irq_take(\n'
        '    &pipeline->vsync_irq, pipeline->pixelvalve.port, mask);',
        '  value = mask & 0u;',
    ),
}
for name, (old, new) in vec_pipeline_mutations.items():
    if vec_pipeline_source.count(old) != 1:
        raise SystemExit(f'missing VEC pipeline mutation anchor: {name}')
    mutated = out / f'vec-pipeline-{name}.c'
    binary = out / f'vec-pipeline-{name}'
    mutated.write_text(vec_pipeline_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'drivers/power'),
            '-I', str(root / 'drivers/video'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_vec_pipeline.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_hvs.c'),
            str(root / 'drivers/gpu/bcm2711_pixelvalve.c'),
            str(root / 'drivers/gpu/bcm2711_vec.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'VEC pipeline mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'VEC pipeline mutation was not rejected: {name}'
        )
print(
    f'VEC pipeline reverse controls rejected: '
    f'{len(vec_pipeline_mutations)}'
)

hdmi_pipeline_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_pipeline.c'
).read_text()
hdmi_pipeline_mutations = {
    'skip-hdmi-pipeline-hvs-start': (
        'ret = raspi4b_hvs_start(&pipeline->hvs, framebuffer);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-clock-start': (
        'ret = raspi4b_hdmi_clocks_start(&pipeline->clocks, pixel_hz);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-timing': (
        'ret = raspi4b_hdmi_apply_timing_owned(\n'
        '    &pipeline->hdmi, timing, &pipeline->clocks);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-phy': (
        'ret = raspi4b_hdmi_apply_phy_owned(\n'
        '    &pipeline->hdmi, pixel_hz, &pipeline->clocks);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-pv-start': (
        'ret = raspi4b_pixelvalve_start(&pipeline->pixelvalve, &pv_timing);',
        'ret = pv_timing.htotal == 0u ? 0 : 0;',
    ),
    'skip-hdmi-pipeline-scheduler': (
        'ret = raspi4b_hdmi_start_scheduler_owned(\n'
        '    &pipeline->hdmi, timing->hsync_positive, timing->vsync_positive,\n'
        '    &pipeline->clocks);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-pv-stop': (
        'ret = raspi4b_pixelvalve_stop(&pipeline->pixelvalve);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-clock-stop': (
        'ret = raspi4b_hdmi_clocks_stop(&pipeline->clocks);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-clock-recovery': (
        'ret = raspi4b_hdmi_clocks_recover_close(&pipeline->clocks);',
        'ret = 0;',
    ),
    'skip-hdmi-pipeline-hvs-recovery': (
        'ret = raspi4b_hvs_recover_close(&pipeline->hvs);',
        'ret = 0;',
    ),
    'accept-rgb-hdmi-surface': (
        '  if (surface->pixel_order != BCM2835_FRAMEBUFFER_BGR)',
        '  if (false)',
    ),
    'flush-hdmi-flip-before-stage': (
        '  ret = bcm2835_framebuffer_surface_flush_all(surface);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  return raspi4b_hdmi_pipeline_prepare_flip(',
        '  ret = 0;\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  return raspi4b_hdmi_pipeline_prepare_flip(',
    ),
    'arm-hdmi-vsync-before-pipeline-active': (
        '  if (pipeline->vsync_armed || !pipeline->hvs_started ||\n'
        '      !pipeline->pixelvalve_started || !pipeline->scheduler_started)\n',
        '  if (pipeline->vsync_armed || false)\n',
    ),
    'ignore-hdmi-shared-vsync-irq': (
        'if (pipeline->pixelvalve.port == 4u && !confirm_shared_quiet)\n'
        '    {\n'
        '      return -EPERM;\n'
        '    }',
        'if (false && pipeline->pixelvalve.port == 4u &&\n'
        '      !confirm_shared_quiet)\n'
        '    {\n'
        '      return -EPERM;\n'
        '    }',
    ),
    'stop-hdmi-pipeline-without-vsync-disarm': (
        '  if (pipeline->vsync_armed)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_pipeline_disarm_vsync(pipeline);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_pipeline_disarm_vsync(pipeline);',
    ),
    'poll-hdmi-flip-without-flip-state': (
        '  if (!pipeline_flip_ready(pipeline) ||\n'
        '      !pipeline->hvs.controller.flip_pending ||\n'
        '      !pipeline->hvs.controller.flip_committed)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
    ),
    'poll-hdmi-flip-without-new-vsync-service': (
        '  if (services == pipeline->flip_vsync_service)\n'
        '    {\n'
        '      return -EAGAIN;\n'
        '    }\n'
        '  events = raspi4b_hdmi_pipeline_take_vsync(\n'
        '    pipeline, BCM2711_PIXELVALVE_EVENT_VFP_START);',
        '  if (services == pipeline->flip_vsync_service && false)\n'
        '    {\n'
        '      return -EAGAIN;\n'
        '    }\n'
        '  events = raspi4b_hdmi_pipeline_take_vsync(\n'
        '    pipeline, BCM2711_PIXELVALVE_EVENT_VFP_START);',
    ),
    'skip-hdmi-flip-displact-readback': (
        '  ret = raspi4b_hvs_complete_flip(&pipeline->hvs);',
        '  ret = 0;',
    ),
}
for name, (old, new) in hdmi_pipeline_mutations.items():
    if hdmi_pipeline_source.count(old) != 1:
        raise SystemExit(f'missing HDMI pipeline mutation anchor: {name}')
    mutated = out / f'hdmi-pipeline-{name}.c'
    binary = out / f'hdmi-pipeline-{name}'
    mutated.write_text(hdmi_pipeline_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'drivers/video'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_pipeline.c'),
            str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI pipeline mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI pipeline mutation was not rejected: {name}')
print(f'HDMI pipeline reverse controls rejected: {len(hdmi_pipeline_mutations)}')

hdmi_resource_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_resources.c'
).read_text()
hdmi_resource_mutations = {
    'accept-wrong-hdmi-clock-id': (
        'hdmi_be32(property + 4u) != RASPI4B_HDMI_CLOCK_ID ||',
        'false ||',
    ),
    'accept-wrong-hdmi-fixed-clock': (
        'return ret < 0 ? ret : value == frequency ? 0 : -EINVAL;',
        'return ret < 0 ? ret : frequency == 0u ? -EINVAL : 0;',
    ),
    'accept-wrong-hdmi-l2-irq': (
        'if (ret < 0 || irq != RASPI4B_HDMI_L2_IRQ ||',
        'if (ret < 0 || false ||',
    ),
    'accept-wrong-hdmi-ddc-frequency': (
        'if (ret < 0 || frequency != 97500u)',
        'if (ret < 0)',
    ),
    'accept-wrong-hdmi-dma-channel': (
        'if (result->audio_dma != binding->audio_dma)',
        'if (false && result->audio_dma != binding->audio_dma)',
    ),
    'ignore-hdmi-window-translation': (
        'if (ret < 0 || address != binding->window[index].base ||',
        'if (ret < 0 || false ||',
    ),
}
for name, (old, new) in hdmi_resource_mutations.items():
    if hdmi_resource_source.count(old) != 1:
        raise SystemExit(f'missing HDMI resource mutation anchor: {name}')
    mutated = out / f'hdmi-resource-{name}.c'
    binary = out / f'hdmi-resource-{name}'
    mutated.write_text(hdmi_resource_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-D_GNU_SOURCE', '-g', '-Wall', '-Wextra',
            '-Werror', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(libfdt),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_resources.c'),
            str(mutated), str(root / 'libs/libc/fdt/dt_access.c'),
            str(libfdt / 'fdt.c'), str(libfdt / 'fdt_ro.c'),
            str(libfdt / 'fdt_wip.c'), str(libfdt / 'fdt_sw.c'),
            str(libfdt / 'fdt_rw.c'), str(libfdt / 'fdt_strerror.c'),
            str(libfdt / 'fdt_empty_tree.c'), str(libfdt / 'fdt_addresses.c'),
            str(libfdt / 'fdt_overlay.c'), str(libfdt / 'fdt_check.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI resource mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary), str(hdmi_fixture)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    if result.returncode == 0:
        raise SystemExit(
            f'HDMI resource mutation was not rejected: {name}'
        )
print(
    f'HDMI resource reverse controls rejected: '
    f'{len(hdmi_resource_mutations)}'
)

hdmi_core_source = (root / 'drivers/gpu/bcm2711_hdmi.c').read_text()
hdmi_core_mutations = {
    'accept-invalid-hdmi-port': (
        '      (ops->write32 == NULL) != (ops->barrier == NULL) || port >= 2u ||',
        '      (ops->write32 == NULL) != (ops->barrier == NULL) || false ||',
    ),
    'accept-all-ones-hdmi-register': (
        'if (ret == 0 && observed == UINT32_MAX)',
        'if (false && ret == 0 && observed == UINT32_MAX)',
    ),
    'infer-hotplug-from-unowned-bit': (
        'local.connected = (local.hotplug & HDMI_HOTPLUG_CONNECTED) != 0u;',
        'local.connected = local.hotplug != 0u;',
    ),
    'accept-positive-hdmi-read-status': (
        '  ret = hdmi->ops.read32(hdmi->ops.context, window,\n'
        '                         hdmi->base[window], offset, &observed);\n'
        '  if (ret > 0)',
        '  ret = hdmi->ops.read32(hdmi->ops.context, window,\n'
        '                         hdmi->base[window], offset, &observed);\n'
        '  if (false && ret > 0)',
    ),
    'omit-hdmi-dvp-control-write': (
        'ret = hdmi_write_verify(hdmi, BCM2711_HDMI_WINDOW_HD, HDMI_DVP_CTL, 0u);',
        'ret = 0;',
    ),
    'omit-hdmi-clock-stop-bit': (
        'clock_stop | HDMI_CLOCK_STOP_PIXEL);',
        'clock_stop);',
    ),
    'ignore-hdmi-writeback-mismatch': (
        'return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;',
        'return ret < 0 ? ret : 0;',
    ),
    'omit-hdmi-hsm-minimum': (
        'if (hsm < HDMI_HSM_MIN_HZ)',
        'if (false && hsm < HDMI_HSM_MIN_HZ)',
    ),
    'use-wrong-hdmi-hsm-margin': (
        'hsm = (pixel_hz / 100u) * 101u;',
        'hsm = (pixel_hz / 100u) * 100u;',
    ),
    'use-wrong-hdmi-bvb-threshold': (
        'pixel_hz > UINT32_C(297000000) ? UINT32_C(300000000) :',
        'pixel_hz >= UINT32_C(297000000) ? UINT32_C(300000000) :',
    ),
    'allow-hdmi1-clock-above-340mhz': (
        '#define HDMI1_MAX_CLOCK_HZ UINT32_C(340000000)',
        '#define HDMI1_MAX_CLOCK_HZ UINT32_C(600000000)',
    ),
}
for name, (old, new) in hdmi_core_mutations.items():
    if hdmi_core_source.count(old) != 1:
        raise SystemExit(f'missing HDMI core mutation anchor: {name}')
    mutated = out / f'hdmi-core-{name}.c'
    binary = out / f'hdmi-core-{name}'
    mutated.write_text(hdmi_core_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_core.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI core mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI core mutation was not rejected: {name}')
print(f'HDMI core reverse controls rejected: {len(hdmi_core_mutations)}')

raspi4b_hdmi_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi.c'
).read_text()
raspi4b_hdmi_mutations = {
    'bind-inactive-hdmi-resource': (
        'if (!resource->present || !resource->active)',
        'if (!resource->present || false)',
    ),
    'bypass-cec-window-whitelist': (
        '  if (window == BCM2711_HDMI_WINDOW_CEC)\n'
        '    {\n'
        '      (void)write;\n'
        '      return offset == 0x010u || offset == 0x014u || offset == 0x018u ||',
        '  if (window == BCM2711_HDMI_WINDOW_CEC)\n'
        '    {\n'
        '      (void)write;\n'
        '      return true || offset == 0x010u || offset == 0x014u || offset == 0x018u ||',
    ),
    'allow-unlisted-hdmi-offset': (
        'if (!hdmi_session_valid(session) || !allowed ||\n'
        '      (window == HDMI_DDC_BSC_WINDOW ?\n'
        '       (base != session->ddc_bsc_base ||\n'
        '        session->ddc_bsc_size < 0x54u) :\n'
        '       window == HDMI_DDC_AUTO_WINDOW ?\n'
        '       (base != session->ddc_auto_base ||\n'
        '        session->ddc_auto_size < 0x270u) :\n'
        '       base != session->base[window]) ||\n'
        '      value == NULL)',
        'if (!hdmi_session_valid(session) ||\n'
        '      (window == HDMI_DDC_BSC_WINDOW ?\n'
        '       (base != session->ddc_bsc_base ||\n'
        '        session->ddc_bsc_size < 0x54u) :\n'
        '       window == HDMI_DDC_AUTO_WINDOW ?\n'
        '       (base != session->ddc_auto_base ||\n'
        '        session->ddc_auto_size < 0x270u) :\n'
        '       base != session->base[window]) ||\n'
        '      value == NULL)',
    ),
    'skip-hdmi-clock-enable': (
        'ret = firmware_clock_state_session_set(&session->clock_session, true);',
        'ret = 0;',
    ),
    'ignore-zero-hdmi-clock-rate': (
        '  if (rate == 0u)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }',
        'return 0;',
    ),
    'skip-hdmi-clock-restore': (
        'ret = firmware_clock_state_session_restore(\n'
        '            &session->clock_session);',
        'ret = 0;',
    ),
    'skip-hdmi-clock-recovery': (
        'ret = firmware_clock_state_session_recover_close(\n'
        '            &session->clock_session);',
        'ret = 0;',
    ),
    'skip-hdmi-core-reset': (
        'reset_error = bcm2711_hdmi_reset(&session->controller);',
        'reset_error = 0;',
    ),
    'ignore-hsm-advertised-maximum': (
        '  if (limits.maximum_hz < local.hsm_hz)\n'
        '    {\n'
        '      return -ERANGE;\n'
        '    }\n'
        '  ret = firmware_clock_get_limits(&session->firmware_clock,\n'
        '                                  RASPI4B_HDMI_BVB_CLOCK_ID, &limits);',
        '  if (false && limits.maximum_hz < local.hsm_hz)\n'
        '    {\n'
        '      return -ERANGE;\n'
        '    }\n'
        '  ret = firmware_clock_get_limits(&session->firmware_clock,\n'
        '                                  RASPI4B_HDMI_BVB_CLOCK_ID, &limits);',
    ),
    'start-hdmi-scheduler-without-timing': (
        'if (!session->timing.applied || !session->phy.applied ||\n'
        '      session->scheduler.enabled || session->scheduler.fault)',
        'if (session->scheduler.enabled || session->scheduler.fault)',
    ),
    'close-active-hdmi-session': (
        '  if (session->timing.applied || session->phy.applied ||\n'
        '      session->scheduler.enabled || session->audio.applied ||\n'
        '      session->cec.enabled || session->cec.snapshot_valid)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
    ),
    'skip-hdmi-scheduler-recovery': (
        '  if (ret == 0 && session->scheduler.fault)\n'
        '    {\n'
        '      ret = bcm2711_hdmi_scheduler_recover_close(&session->scheduler);\n'
        '    }',
        '  if (false && session->scheduler.fault)\n'
        '    {\n'
        '      ret = bcm2711_hdmi_scheduler_recover_close(&session->scheduler);\n'
        '    }',
    ),
}
for name, (old, new) in raspi4b_hdmi_mutations.items():
    if raspi4b_hdmi_source.count(old) != 1:
        raise SystemExit(f'missing Pi 4B HDMI mutation anchor: {name}')
    mutated = out / f'raspi4b-hdmi-{name}.c'
    binary = out / f'raspi4b-hdmi-{name}'
    mutated.write_text(raspi4b_hdmi_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            '-DCONFIG_BCM2711_HDMI_CEC=1',
            '-DCONFIG_RASPI4B_HDMI_CEC=1',
            '-DCONFIG_BCM2711_HDMI_CEC_IRQ=1',
            '-DCONFIG_RASPI4B_HDMI_CEC_IRQ=1',
            str(root / 'tests/video/test_raspi4b_hdmi.c'), str(mutated),
            str(root / 'drivers/gpu/bcm2711_hdmi.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_timing.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_phy.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_ddc.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_audio.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_audio_infoframe.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_audio_dma.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_cec.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_cec_irq.c'),
            str(root / 'drivers/dma/bcm2835_dma.c'),
            str(root / 'drivers/video/raspberrypi_edid.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'Pi 4B HDMI mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'Pi 4B HDMI mutation was not rejected: {name}')
print(
    f'Pi 4B HDMI reverse controls rejected: '
    f'{len(raspi4b_hdmi_mutations)}'
)

hdmi_clocks_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_clocks.c'
).read_text()
hdmi_clocks_mutations = {
    'accept-zero-configured-hdmi-clock': (
        'if (limits.configured_hz == 0u ||',
        'if (false ||',
    ),
    'ignore-hdmi-clock-advertised-maximum': (
        'limits.maximum_hz < target)',
        'false)',
    ),
    'accept-clamped-hdmi-clock-rate': (
        'if (actual != clocks->target_hz[index])',
        'if (false && actual != clocks->target_hz[index])',
    ),
    'skip-hdmi-original-rate-restore': (
        'if (clocks->rate[slot].current_hz != clocks->original_hz[slot])',
        'if (false && clocks->rate[slot].current_hz != clocks->original_hz[slot])',
    ),
    'skip-hdmi-original-state-restore': (
        'if (clocks->current_enabled[slot] != clocks->original_enabled[slot])',
        'if (false && clocks->current_enabled[slot] != clocks->original_enabled[slot])',
    ),
    'skip-hdmi-rate-session-release': (
        'ret = firmware_clock_session_release(&clocks->rate[slot]);',
        'ret = 0;',
    ),
}
for name, (old, new) in hdmi_clocks_mutations.items():
    if hdmi_clocks_source.count(old) != 1:
        raise SystemExit(f'missing HDMI clocks mutation anchor: {name}')
    mutated = out / f'hdmi-clocks-{name}.c'
    binary = out / f'hdmi-clocks-{name}'
    mutated.write_text(hdmi_clocks_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_clocks.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_hdmi.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI clocks mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI clocks mutation was not rejected: {name}')
print(f'HDMI clocks reverse controls rejected: {len(hdmi_clocks_mutations)}')


hdmi_dvp_source = (root / 'drivers/clock/bcm2711_dvp.c').read_text()
hdmi_dvp_mutations = {
    'treat-dvp-gate-as-active-high': (
        'lease->enabled = (actual & DVP_GATE(port)) == 0u;',
        'lease->enabled = (actual & DVP_GATE(port)) != 0u;',
    ),
    'overwrite-other-dvp-gate': (
        'desired = lease->controller->current & ~DVP_GATE(lease->port);',
        'desired = ~DVP_GATE(lease->port);',
    ),
    'skip-dvp-readback-verification': (
        'ret = verify(dvp, desired);',
        'ret = 0;',
    ),
    'release-dvp-before-restoring-gate': (
        'if (((dvp->current ^ dvp->original) & bit) != 0u)',
        'if (((dvp->current ^ dvp->original) & bit) != 0u && false)',
    ),
    'recover-dvp-after-other-bit-drift': (
        'if (((actual ^ dvp->current) & ~(DVP_GATE_MASK | bit)) != 0u)',
        'if (((actual ^ dvp->current) & ~(DVP_GATE_MASK | bit)) != 0u && false)',
    ),
    'claim-dvp-reset-success': (
        'return -ENOTSUP;',
        'return 0;',
    ),
}
for name, (old, new) in hdmi_dvp_mutations.items():
    if hdmi_dvp_source.count(old) != 1:
        raise SystemExit(f'missing HDMI DVP mutation anchor: {name}')
    mutated = out / f'hdmi-dvp-{name}.c'
    binary = out / f'hdmi-dvp-{name}'
    mutated.write_text(hdmi_dvp_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            str(root / 'tests/clock/test_bcm2711_dvp.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI DVP mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI DVP mutation was not rejected: {name}')
print(f'HDMI DVP reverse controls rejected: {len(hdmi_dvp_mutations)}')


hdmi_l2_source = (root / 'drivers/gpu/bcm2711_hdmi_l2.c').read_text()
hdmi_l2_mutations = {
    'allow-hdmi-l2-unmasked-acquire': (
        '  if ((l2->current_mask & owned) != owned)\n'
        '    {\n'
        '      return -EBUSY;',
        '  if (false)\n'
        '    {\n'
        '      return -EBUSY;',
    ),
    'clear-other-hdmi-l2-lines': (
        'pending &= owned;',
        'pending = pending | port_mask(session);',
    ),
    'ignore-hdmi-l2-mask-readback': (
        '      ret = write_register(l2, BCM2711_HDMI_L2_MASK_SET, owned);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return fault(l2, session, ret);\n'
        '        }\n'
        '    }\n'
        '  ret = verify_mask(l2, target);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return fault(l2, session, ret);\n'
        '    }',
        '      ret = write_register(l2, BCM2711_HDMI_L2_MASK_SET, owned);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return fault(l2, session, ret);\n'
        '        }\n'
        '    }\n'
        '  ret = 0;',
    ),
    'skip-hdmi-l2-clear-before-release': (
        '  ret = set_mask(session, false);\n'
        '  if (ret == 0)\n'
        '    {\n'
        '      ret = clear_masked(session);\n'
        '    }',
        '  ret = set_mask(session, false);\n'
        '  if (ret == 0)\n'
        '    {\n'
        '      ret = 0;\n'
        '    }',
    ),
    'ignore-hdmi-l2-other-port-drift': (
        '  if (((value ^ l2->current_mask) & ~owned) != 0u ||\n'
        '      (!recover && value != l2->current_mask))',
        '  if ((((value ^ l2->current_mask) & ~owned) != 0u && recover) ||\n'
        '      (!recover && value != l2->current_mask && false))',
    ),
    'clear-unmasked-hdmi-l2': (
        '  if ((l2->current_mask & owned) != owned)\n'
        '    {\n'
        '      return -EPERM;',
        '  if (false)\n'
        '    {\n'
        '      return -EPERM;',
    ),
}
for name, (old, new) in hdmi_l2_mutations.items():
    if hdmi_l2_source.count(old) != 1:
        raise SystemExit(f'missing HDMI L2 mutation anchor: {name}')
    mutated = out / f'hdmi-l2-{name}.c'
    binary = out / f'hdmi-l2-{name}'
    mutated.write_text(hdmi_l2_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_l2.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI L2 mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI L2 mutation was not rejected: {name}')
print(f'HDMI L2 reverse controls rejected: {len(hdmi_l2_mutations)}')


hdmi_l2_parent_source = (root / 'drivers/gpu/bcm2711_hdmi_l2.c').read_text()
hdmi_l2_parent_mutations = {
    'attach-l2-parent-without-all-masked': (
        'if (mask != UINT32_MAX)',
        'if (false)',
    ),
    'enable-l2-parent-without-active-tenant': (
        'if (active == 0u)',
        'if (false)',
    ),
    'dispatch-masked-l2-tenant': (
        '      if (session == NULL || session->unmasked == 0u)\n'
        '        {\n'
        '          continue;\n'
        '        }\n'
        '      if (spurious_port == 0u)\n'
        '        {\n'
        '          spurious_port = port + 1u;\n'
        '        }\n'
        '      pending = status & session->unmasked;',
        '      if (session == NULL)\n'
        '        {\n'
        '          continue;\n'
        '        }\n'
        '      if (spurious_port == 0u)\n'
        '        {\n'
        '          spurious_port = port + 1u;\n'
        '        }\n'
        '      pending = status & g_port_mask[port];',
    ),
    'ignore-l2-parent-mask-drift': (
        'if (mask != l2->current_mask)',
        'if (false && mask != l2->current_mask)',
    ),
    'detach-enabled-l2-parent': (
        '  if (!l2->parent_attached || l2->parent_enabled)\n'
        '    {\n'
        '      return l2->parent_enabled ? -EBUSY : -EINVAL;\n'
        '    }\n'
        '  (void)port;',
        '  if (!l2->parent_attached)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }\n'
        '  (void)port;',
    ),
    'clear-l2-pending-without-parent-disable': (
        'int bcm2711_hdmi_l2_clear(struct bcm2711_hdmi_l2_session_s *session)\n'
        '{\n'
        '  if (!session_valid(session))\n'
        '    {\n'
        '      return -ENOENT;\n'
        '    }\n'
        '  if (session->controller->fault)\n'
        '    {\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  if (session->controller->parent_enabled)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
        'int bcm2711_hdmi_l2_clear(struct bcm2711_hdmi_l2_session_s *session)\n'
        '{\n'
        '  if (!session_valid(session))\n'
        '    {\n'
        '      return -ENOENT;\n'
        '    }\n'
        '  if (session->controller->fault)\n'
        '    {\n'
        '      return -EUCLEAN;\n'
        '    }',
    ),
}
for name, (old, new) in hdmi_l2_parent_mutations.items():
    if hdmi_l2_parent_source.count(old) != 1:
        raise SystemExit(f'missing HDMI L2 parent mutation anchor: {name}')
    mutated = out / f'hdmi-l2-parent-{name}.c'
    binary = out / f'hdmi-l2-parent-{name}'
    mutated.write_text(hdmi_l2_parent_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_l2.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI L2 parent mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'HDMI L2 parent mutation was not rejected: {name}'
        )
print(
    f'HDMI L2 parent reverse controls rejected: '
    f'{len(hdmi_l2_parent_mutations)}'
)
hdmi_l2_lease_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_l2.c'
).read_text()
hdmi_l2_lease_mutations = {
    'forget-l2-parent-lease-count': (
        '      controller->parent_users--;\n'
        '      return 0;',
        '      return 0;',
    ),
    'allow-legacy-disable-while-managed': (
        '  if (controller->parent_users != 0u)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }\n'
        '  return bcm2711_hdmi_l2_parent_disable(&controller->controller);',
        '  return bcm2711_hdmi_l2_parent_disable(&controller->controller);',
    ),
}
for name, (old, new) in hdmi_l2_lease_mutations.items():
    if hdmi_l2_lease_source.count(old) != 1:
        raise SystemExit(f'missing HDMI L2 lease mutation anchor: {name}')
    mutated = out / f'hdmi-l2-lease-{name}.c'
    binary = out / f'hdmi-l2-lease-{name}'
    mutated.write_text(hdmi_l2_lease_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_l2.c'), str(mutated),
            str(root / 'drivers/gpu/bcm2711_hdmi_l2.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI L2 lease mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI L2 lease mutation not rejected: {name}')
print(f'HDMI L2 lease reverse controls rejected: {len(hdmi_l2_lease_mutations)}')
hdmi_l2_managed_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_hpd.c'
).read_text()
hdmi_l2_managed_mutations = {
    'skip-hpd-parent-acquire': (
        '  ret = raspi4b_hdmi_l2_controller_parent_acquire(hpd->l2->controller);',
        '  ret = 0;',
    ),
    'skip-hpd-parent-release': (
        '  ret = raspi4b_hdmi_l2_controller_parent_release(hpd->l2->controller);',
        '  ret = 0;',
    ),
    'skip-hpd-parent-disarm': (
        '  ret = raspi4b_hdmi_l2_controller_parent_disarm(hpd->l2->controller);',
        '  ret = 0;',
    ),
}
for name, (old, new) in hdmi_l2_managed_mutations.items():
    if hdmi_l2_managed_source.count(old) < 1:
        raise SystemExit(f'missing HDMI managed parent mutation anchor: {name}')
    mutated = out / f'hdmi-managed-parent-{name}.c'
    binary = out / f'hdmi-managed-parent-{name}'
    mutated.write_text(hdmi_l2_managed_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_hpd.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_hdmi_hpd.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI managed parent mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI managed parent mutation not rejected: {name}')
print(f'HDMI managed parent reverse controls rejected: {len(hdmi_l2_managed_mutations)}')


hdmi_hpd_source = (root / 'drivers/gpu/bcm2711_hdmi_hpd.c').read_text()
hdmi_hpd_mutations = {
    'accept-unknown-hpd-event': (
        'if (events == 0u || (events & ~BCM2711_HDMI_HPD_EVENT_ALL) != 0u)',
        'if (events == 0u)',
    ),
    'service-hpd-from-interrupt-context': (
        '  if (up_interrupt_context())\n'
        '    {\n'
        '      return -EPERM;\n'
        '    }\n'
        '  if (hpd->fault)\n'
        '    {\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  consume = (events == 0u ? hpd->pending : events) & hpd->pending;',
        '  if (false)\n'
        '    {\n'
        '      return -EPERM;\n'
        '    }\n'
        '  if (hpd->fault)\n'
        '    {\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  consume = (events == 0u ? hpd->pending : events) & hpd->pending;',
    ),
    'consume-hpd-before-observe': (
        '  consume = (events == 0u ? hpd->pending : events) & hpd->pending;\n'
        '  if (consume == 0u)\n'
        '    {\n'
        '      return -ENOENT;\n'
        '    }\n'
        '  ret = hpd->ops.observe(hpd->ops.context, &local_hotplug, &local_connected);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      hpd_fault(hpd, ret);\n'
        '      return ret;\n'
        '    }',
        '  consume = (events == 0u ? hpd->pending : events) & hpd->pending;\n'
        '  if (consume == 0u)\n'
        '    {\n'
        '      return -ENOENT;\n'
        '    }\n'
        '  hpd->pending &= ~consume;\n'
        '  ret = hpd->ops.observe(hpd->ops.context, &local_hotplug, &local_connected);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      hpd_fault(hpd, ret);\n'
        '      return ret;\n'
        '    }',
    ),
    'publish-all-ones-hpd': (
        '  ret = hpd->ops.observe(hpd->ops.context, &local_hotplug, &local_connected);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      hpd_fault(hpd, ret);\n'
        '      return ret;\n'
        '    }\n'
        '  if (local_hotplug == UINT32_MAX)\n'
        '    {\n'
        '      hpd_fault(hpd, -EUCLEAN);\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  hpd->pending &= ~consume;\n'
        '  hpd->hotplug = local_hotplug;\n'
        '  hpd->connected = local_connected;\n'
        '  hpd->status_valid = true;\n'
        '  hpd->last_error = 0;\n'
        '  *connected = local_connected;\n'
        '  *hotplug = local_hotplug;\n'
        '  return 0;',
        '  ret = hpd->ops.observe(hpd->ops.context, &local_hotplug, &local_connected);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      hpd_fault(hpd, ret);\n'
        '      return ret;\n'
        '    }\n'
        '  if (false)\n'
        '    {\n'
        '      hpd_fault(hpd, -EUCLEAN);\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  hpd->pending &= ~consume;\n'
        '  hpd->hotplug = local_hotplug;\n'
        '  hpd->connected = local_connected;\n'
        '  hpd->status_valid = true;\n'
        '  hpd->last_error = 0;\n'
        '  *connected = local_connected;\n'
        '  *hotplug = local_hotplug;\n'
        '  return 0;',
    ),
    'clear-hpd-pending-on-recovery-before-clock': (
        'hpd->pending = 0u;\n'
        '  hpd->observed = 0u;',
        'hpd->observed = 0u;',
    ),
    'accept-hpd-uninitialized-pending': (
        'if (hpd->pending != 0u || hpd->fault)',
        'if (hpd->fault)',
    ),
}
for name, (old, new) in hdmi_hpd_mutations.items():
    if hdmi_hpd_source.count(old) != 1:
        raise SystemExit(f'missing HDMI HPD mutation anchor: {name}')
    mutated = out / f'hdmi-hpd-{name}.c'
    binary = out / f'hdmi-hpd-{name}'
    mutated.write_text(hdmi_hpd_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_hpd.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI HPD mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI HPD mutation was not rejected: {name}')
print(f'HDMI HPD reverse controls rejected: {len(hdmi_hpd_mutations)}')


hdmi_timing_source = (root / 'drivers/gpu/bcm2711_hdmi_timing.c').read_text()
hdmi_timing_mutations = {
    'use-vc4-hdmi-horza-layout': (
        '#define HDMI_HORZA_HFP_SHIFT          16u',
        '#define HDMI_HORZA_HFP_SHIFT          0u',
    ),
    'use-vc4-hdmi-verta-layout': (
        '#define HDMI_VERTA_VSP_SHIFT          24u',
        '#define HDMI_VERTA_VSP_SHIFT          20u',
    ),
    'swap-hdmi-vertb-odd-even': (
        '      result.vertb_odd = (uint32_t)vspo << HDMI_VERTB_VSPO_SHIFT;',
        '      result.vertb_odd = result.vertb_even;',
    ),
    'ignore-hdmi-double-clock': (
        '  repeat = timing->double_clock ? 2u : 1u;',
        '  repeat = 1u;',
    ),
    'skip-hdmi-field-limit-check': (
        '  if (value > maximum)\n'
        '    {\n'
        '      return -ERANGE;\n'
        '    }',
        '  if (value > maximum && false)\n'
        '    {\n'
        '      return -ERANGE;\n'
        '    }',
    ),
    'swap-hdmi-sync-polarity': (
        '(timing->vsync_positive ? 0u : HDMI_VID_CTL_VSYNC_LOW) |\n'
        '                       (timing->hsync_positive ? 0u : HDMI_VID_CTL_HSYNC_LOW);',
        '(timing->vsync_positive ? HDMI_VID_CTL_VSYNC_LOW : 0u) |\n'
        '                       (timing->hsync_positive ? HDMI_VID_CTL_HSYNC_LOW : 0u);',
    ),
}
for name, (old, new) in hdmi_timing_mutations.items():
    if hdmi_timing_source.count(old) != 1:
        raise SystemExit(f'missing HDMI timing mutation anchor: {name}')
    mutated = out / f'hdmi-timing-{name}.c'
    binary = out / f'hdmi-timing-{name}'
    mutated.write_text(hdmi_timing_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_timing.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI timing mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI timing mutation was not rejected: {name}')
print(f'HDMI timing reverse controls rejected: {len(hdmi_timing_mutations)}')


hdmi_timing_session_source = hdmi_timing_source
hdmi_timing_session_mutations = {
    'skip-hdmi-timing-restore': (
        '  if (!session->applied)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }\n'
        '  saved[0] = &session->saved.scheduler;\n'
        '  saved[1] = &session->saved.horza;\n'
        '  saved[2] = &session->saved.horzb;\n'
        '  saved[3] = &session->saved.verta0;\n'
        '  saved[4] = &session->saved.vertb0;\n'
        '  saved[5] = &session->saved.verta1;\n'
        '  saved[6] = &session->saved.vertb1;\n'
        '  saved[7] = &session->saved.misc;\n'
        '  for (index = 0; index < 8u; index++)',
        '  if (!session->applied)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }\n'
        '  saved[0] = &session->saved.scheduler;\n'
        '  saved[1] = &session->saved.horza;\n'
        '  saved[2] = &session->saved.horzb;\n'
        '  saved[3] = &session->saved.verta0;\n'
        '  saved[4] = &session->saved.vertb0;\n'
        '  saved[5] = &session->saved.verta1;\n'
        '  saved[6] = &session->saved.vertb1;\n'
        '  saved[7] = &session->saved.misc;\n'
        '  for (index = 0; index < 1u; index++)',
    ),
    'accept-incomplete-timing-snapshot': (
        'if (!session->snapshot_valid)\n'
        '    {\n'
        '      session->applied = false;',
        'if (false)\n'
        '    {\n'
        '      session->applied = false;',
    ),
    'ignore-hdmi-timing-scheduler': (
        'session->target.scheduler = scheduler | plan.scheduler_prepare;',
        'session->target.scheduler = scheduler;',
    ),
    'skip-hdmi-timing-misc-preserve': (
        '(session->saved.misc & ~UINT32_C(0x0f)) | plan.misc_control;',
        'plan.misc_control;',
    ),
}
for name, (old, new) in hdmi_timing_session_mutations.items():
    if hdmi_timing_session_source.count(old) != 1:
        raise SystemExit(f'missing HDMI timing session mutation anchor: {name}')
    mutated = out / f'hdmi-timing-session-{name}.c'
    binary = out / f'hdmi-timing-session-{name}'
    mutated.write_text(hdmi_timing_session_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_timing.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI timing session mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI timing session mutation was not rejected: {name}')
print(f'HDMI timing session reverse controls rejected: {len(hdmi_timing_session_mutations)}')

hdmi_scheduler_mutations = {
    'accept-preexisting-hdmi-mode': (
        'if ((scheduler_control &\n'
        '       (BCM2711_HDMI_SCHEDULER_MODE_HDMI |\n'
        '        BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE)) != 0u)',
        'if (false)',
    ),
    'ignore-hdmi-scheduler-polarity': (
        '(vsync_positive ? 0u : BCM2711_HDMI_VID_CTL_VSYNC_LOW) |\n'
        '            (hsync_positive ? 0u : BCM2711_HDMI_VID_CTL_HSYNC_LOW);',
        '(hsync_positive && false ? BCM2711_HDMI_VID_CTL_HSYNC_LOW : 0u) |\n'
        '            (vsync_positive && false ? BCM2711_HDMI_VID_CTL_VSYNC_LOW : 0u);',
    ),
    'accept-missing-hdmi-active': (
        '          if (ret < 0 || (active &\n'
        '                          BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE) != 0u)\n'
        '            {\n'
        '              break;\n'
        '            }\n'
        '        }\n'
        '      if (ret == 0 && tries == 1024u)',
        '          if (true)\n'
        '            {\n'
        '              break;\n'
        '            }\n'
        '        }\n'
        '      if (ret == 0 && tries == 1024u)',
    ),
    'skip-hdmi-scheduler-vid-recovery': (
        'if (ret == 0 && scheduler->vid_ctl_owned)',
        'if (false && scheduler->vid_ctl_owned)',
    ),
    'accept-incomplete-hdmi-scheduler-snapshot': (
        '  if (!scheduler->snapshot_valid)\n'
        '    {\n'
        '      scheduler->enabled = false;',
        '  if (false)\n'
        '    {\n'
        '      scheduler->enabled = false;',
    ),
}
for name, (old, new) in hdmi_scheduler_mutations.items():
    if hdmi_timing_source.count(old) != 1:
        raise SystemExit(f'missing HDMI scheduler mutation anchor: {name}')
    mutated = out / f'hdmi-scheduler-{name}.c'
    binary = out / f'hdmi-scheduler-{name}'
    mutated.write_text(hdmi_timing_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_timing.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI scheduler mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI scheduler mutation was not rejected: {name}')
print(f'HDMI scheduler reverse controls rejected: {len(hdmi_scheduler_mutations)}')

hdmi_ddc_source = (root / 'drivers/gpu/bcm2711_hdmi_ddc.c').read_text()
hdmi_ddc_mutations = {
    'skip-hdmi-ddc-auto-release': (
        'ret = ddc_write(ddc, DDC_AUTO_CTRL0, DDC_AUTO_RELEASE);',
        'ret = 0;',
    ),
    'skip-hdmi-ddc-noack-check': (
        'if ((value & DDC_EN_NOACK) != 0u)\n'
        '            {\n'
        '              return -EREMOTEIO;\n'
        '            }',
        'if (false && (value & DDC_EN_NOACK) != 0u)\n'
        '            {\n'
        '              return -EREMOTEIO;\n'
        '            }',
    ),
    'skip-hdmi-ddc-timeout': (
        'static int ddc_wait_idle(struct bcm2711_hdmi_ddc_s *ddc)\n'
        '{\n'
        '  uint64_t start = ddc->ops.now_us(ddc->ops.context);\n'
        '  unsigned int polls;\n'
        '\n'
        '  for (polls = 0; polls < ddc->poll_limit; polls++)\n'
        '    {\n'
        '      uint32_t value;\n'
        '      int ret = ddc_read(ddc, DDC_ENABLE, &value);\n'
        '\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return ret;\n'
        '        }\n'
        '      if ((value & DDC_EN_DONE) == 0u)\n'
        '        {\n'
        '          return 0;\n'
        '        }\n'
        '      if (ddc->ops.now_us(ddc->ops.context) - start >= DDC_TIMEOUT_US)\n'
        '        {\n'
        '          return -ETIMEDOUT;\n'
        '        }\n'
        '      ddc->ops.relax(ddc->ops.context);\n'
        '    }\n'
        '  return -ETIMEDOUT;\n'
        '}\n'
        '\n'
        'static int ddc_complete',
        'static int ddc_wait_idle(struct bcm2711_hdmi_ddc_s *ddc)\n'
        '{\n'
        '  uint64_t start = ddc->ops.now_us(ddc->ops.context);\n'
        '  unsigned int polls;\n'
        '\n'
        '  for (polls = 0; polls < ddc->poll_limit; polls++)\n'
        '    {\n'
        '      uint32_t value;\n'
        '      int ret = ddc_read(ddc, DDC_ENABLE, &value);\n'
        '\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return ret;\n'
        '        }\n'
        '      if ((value & DDC_EN_DONE) == 0u)\n'
        '        {\n'
        '          return 0;\n'
        '        }\n'
        '      if (start >= UINT64_MAX)\n'
        '        {\n'
        '          return -ETIMEDOUT;\n'
        '        }\n'
        '      ddc->ops.relax(ddc->ops.context);\n'
        '    }\n'
        '  return 0;\n'
        '}\n'
        '\n'
        'static int ddc_complete',
    ),
    'use-wrong-hdmi-ddc-address': (
        '(uint32_t)command->address << 1 |\n'
        '                      (command->read ? 1u : 0u)',
        '((uint32_t)command->address << 1) | 1u |\n'
        '                      (command->read ? 1u : 0u)',
    ),
}
for name, (old, new) in hdmi_ddc_mutations.items():
    if hdmi_ddc_source.count(old) != 1:
        raise SystemExit(f'missing HDMI DDC mutation anchor: {name}')
    mutated = out / f'hdmi-ddc-{name}.c'
    binary = out / f'hdmi-ddc-{name}'
    mutated.write_text(hdmi_ddc_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_ddc.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI DDC mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI DDC mutation was not rejected: {name}')
print(f'HDMI DDC reverse controls rejected: {len(hdmi_ddc_mutations)}')
hdmi_audio_infoframe_source = (
    root / 'drivers/gpu/bcm2711_hdmi_audio_infoframe.c'
).read_text()
hdmi_audio_infoframe_mutations = {
    'skip-hdmi-audio-infoframe-checksum': (
        'result.bytes[9] = checksum(result.bytes, 9u);',
        'result.bytes[9] = checksum(result.bytes, 9u) ^ 1u;',
    ),
    'skip-hdmi-audio-infoframe-length': (
        'result.bytes[2] = INFOFRAME_LENGTH;',
        'result.bytes[2] = 0u;',
    ),
    'accept-hdmi-audio-infoframe-bad-version': (
        'frame->bytes[1] != INFOFRAME_VERSION ||',
        '(frame->bytes[1] != INFOFRAME_VERSION && false) ||',
    ),
}
for name, (old, new) in hdmi_audio_infoframe_mutations.items():
    if hdmi_audio_infoframe_source.count(old) != 1:
        raise SystemExit(f'missing HDMI audio infoframe mutation anchor: {name}')
    mutated = out / f'hdmi-audio-infoframe-{name}.c'
    binary = out / f'hdmi-audio-infoframe-{name}'
    mutated.write_text(hdmi_audio_infoframe_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_audio_infoframe.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI audio infoframe mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI audio infoframe mutation was not rejected: {name}')
print(
    f'HDMI audio infoframe reverse controls rejected: '
    f'{len(hdmi_audio_infoframe_mutations)}'
)


hdmi_phy_source = (root / 'drivers/gpu/bcm2711_hdmi_phy.c').read_text()
hdmi_phy_mutations = {
    'accept-hdmi1-over-340mhz': (
        '(port == 1u && tmds_hz > UINT32_C(340000000))',
        'false',
    ),
    'use-vc4-hdmi0-lane-map': (
        '{ BCM2711_HDMI_PHY_LANE_0, BCM2711_HDMI_PHY_LANE_1,\n'
        '      BCM2711_HDMI_PHY_LANE_2, BCM2711_HDMI_PHY_LANE_CK },',
        '{ BCM2711_HDMI_PHY_LANE_1, BCM2711_HDMI_PHY_LANE_0,\n'
        '      BCM2711_HDMI_PHY_LANE_CK, BCM2711_HDMI_PHY_LANE_2 },',
    ),
    'skip-hdmi-phy-rate-band': (
        '      if (rate >= g_bands[index].minimum && rate <= g_bands[index].maximum)',
        '      if (rate >= g_bands[index].minimum)',
    ),
    'ignore-hdmi-phy-word-sel': (
        'result.word_sel = tmds_hz >= UINT32_C(340000000) ? 3u : 0u;',
        'result.word_sel = 0u;',
    ),
    'ignore-hdmi-phy-cp-current': (
        'return vco < UINT64_C(3700000000) ? 0x1c : 0x18;',
        'return vco < UINT64_C(3700000000) ? 0x1c : 0x1c;',
    ),
    'skip-hdmi-phy-vco-selector': (
        'return vco > UINT64_C(4500000000) ? 1u : 0u;',
        'return vco > UINT64_C(4500000000) ? 0u : 0u;',
    ),
}
for name, (old, new) in hdmi_phy_mutations.items():
    if hdmi_phy_source.count(old) != 1:
        raise SystemExit(f'missing HDMI PHY mutation anchor: {name}')
    mutated = out / f'hdmi-phy-{name}.c'
    binary = out / f'hdmi-phy-{name}'
    mutated.write_text(hdmi_phy_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_phy.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI PHY mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI PHY mutation was not rejected: {name}')
print(f'HDMI PHY reverse controls rejected: {len(hdmi_phy_mutations)}')


hdmi_phy_session_mutations = {
    'skip-hdmi-phy-snapshot': (
        '  session->snapshot_valid = true;',
        '  session->snapshot_valid = false;',
    ),
    'skip-hdmi-phy-write-readback': (
        '      ret = phy_register_read(session, index, &actual);',
        '      actual = value;',
    ),
    'skip-hdmi-phy-reset-sequence': (
        '  ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_RESET,\n'
        '                           PHY_RESET_TX_ALL);',
        '  ret = 0;',
    ),
    'skip-hdmi-phy-lane-map': (
        '      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CHANNEL_SWAP,\n'
        '                               value);',
        '      ret = 0;',
    ),
    'skip-hdmi-phy-restore-reset': (
        '  return phy_register_write_verify(session, BCM2711_HDMI_PHY_REG_RESET,\n'
        '                                   session->saved[BCM2711_HDMI_PHY_REG_RESET]);',
        '  return 0;',
    ),
    'ignore-hdmi-phy-interrupt-context': (
        '  if (up_interrupt_context())\n'
        '    {\n'
        '      return -EPERM;\n'
        '    }\n'
        '  if (session->fault || session->applied)\n'
        '    {\n'
        '      return session->fault ? -EUCLEAN : -EBUSY;\n'
        '    }\n'
        '  ret = bcm2711_hdmi_phy_plan(session->port, tmds_hz, &plan);',
        '  if (false)\n'
        '    {\n'
        '      return -EPERM;\n'
        '    }\n'
        '  if (session->fault || session->applied)\n'
        '    {\n'
        '      return session->fault ? -EUCLEAN : -EBUSY;\n'
        '    }\n'
        '  ret = bcm2711_hdmi_phy_plan(session->port, tmds_hz, &plan);',
    ),
}
for name, (old, new) in hdmi_phy_session_mutations.items():
    if hdmi_phy_source.count(old) != 1:
        raise SystemExit(f'missing HDMI PHY session mutation anchor: {name}')
    mutated = out / f'hdmi-phy-session-{name}.c'
    binary = out / f'hdmi-phy-session-{name}'
    mutated.write_text(hdmi_phy_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_phy.c'), str(mutated),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI PHY session mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI PHY session mutation was not rejected: {name}')
print(f'HDMI PHY session reverse controls rejected: {len(hdmi_phy_session_mutations)}')

hvs_resource_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hvs_resources.c'
).read_text()
hvs_resource_mutations = {
    'accept-foreign-hvs-compatible': (
        '      if (match != actual)\n'
        '        {\n'
        '          return -EINVAL;\n'
        '        }',
        '      if (false)\n'
        '        {\n'
        '          return -EINVAL;\n'
        '        }',
    ),
    'validate-disabled-hvs-as-active': (
        '      if (active)\n'
        '        {\n'
        '          ret = hvs_validate(fdt, node, &result);',
        '      if (true)\n'
        '        {\n'
        '          ret = hvs_validate(fdt, node, &result);',
    ),
    'ignore-translated-cpu-window': (
        'if (ret < 0 || address != HVS_CPU_BASE || size != HVS_WINDOW_SIZE ||',
        'if (ret < 0 || false || size != HVS_WINDOW_SIZE ||',
    ),
    'ignore-hvs-window-size': (
        'address != HVS_CPU_BASE || size != HVS_WINDOW_SIZE ||',
        'address != HVS_CPU_BASE || false ||',
    ),
    'skip-hvs-interrupt-validation': (
        'ret = hvs_validate_interrupt(fdt, node);',
        'ret = hvs_validate_interrupt(fdt, node);\n'
        '  if (ret == -EINVAL)\n'
        '    {\n'
        '      ret = 0;\n'
        '    }',
    ),
    'accept-wrong-core-clock-id': (
        'hvs_be32(property + 4u) != RASPI4B_HVS_CORE_CLOCK)',
        'false)',
    ),
    'accept-clock-names-property': (
        '  property = dtb_property(fdt, node, "clock-names", &length);\n'
        '  if (property != NULL || length != DTB_ERR_NOTFOUND)',
        '  property = dtb_property(fdt, node, "clock-names", &length);\n'
        '  if (false)',
    ),
    'accept-unowned-power-domain': (
        '  property = dtb_property(fdt, node, "power-domains", &length);\n'
        '  if (property != NULL || length != DTB_ERR_NOTFOUND)',
        '  property = dtb_property(fdt, node, "power-domains", &length);\n'
        '  if (false)',
    ),
    'accept-invalid-clock-cell-count': (
        'if (cells != 1u)',
        'if (false)',
    ),
}
for name, (old, new) in hvs_resource_mutations.items():
    if hvs_resource_source.count(old) != 1:
        raise SystemExit(f'missing HVS resource mutation anchor: {name}')
    mutated = out / f'hvs-resource-{name}.c'
    binary = out / f'hvs-resource-{name}'
    mutated.write_text(hvs_resource_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-D_GNU_SOURCE', '-g', '-Wall', '-Wextra',
            '-Werror', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(libfdt),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hvs_resources.c'),
            str(mutated), str(root / 'libs/libc/fdt/dt_access.c'),
            str(libfdt / 'fdt.c'), str(libfdt / 'fdt_ro.c'),
            str(libfdt / 'fdt_wip.c'), str(libfdt / 'fdt_sw.c'),
            str(libfdt / 'fdt_rw.c'), str(libfdt / 'fdt_strerror.c'),
            str(libfdt / 'fdt_empty_tree.c'), str(libfdt / 'fdt_addresses.c'),
            str(libfdt / 'fdt_overlay.c'), str(libfdt / 'fdt_check.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HVS resource mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary), str(hvs_fixture)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    if result.returncode == 0:
        raise SystemExit(
            f'HVS resource mutation was not rejected: {name}'
        )
print(
    f'HVS resource reverse controls rejected: '
    f'{len(hvs_resource_mutations)}'
)

hvs_session_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hvs.c'
).read_text()
hvs_session_mutations = {
    'bind-inactive-hvs-resource': (
        'if (!resources->present || !resources->active ||',
        'if (!resources->present || false ||',
    ),
    'allow-unlisted-hvs-mmio': (
        'if (offset >= UINT32_C(0x4000))',
        'if (offset >= UINT32_C(0x0004))',
    ),
    'skip-hvs-clock-session-init': (
        '  ret = firmware_clock_state_session_initialize(\n'
        '    &session->clock_session, &session->firmware_clock,\n'
        '    session->core_clock);',
        '  ret = 0;',
    ),
    'skip-hvs-clock-session-acquire': (
        'ret = firmware_clock_state_session_acquire(&session->clock_session);',
        'ret = 0;',
    ),
    'claim-hardware-before-framebuffer-check': (
        '  ret = bcm2711_hvs_validate_framebuffer(&session->controller.config,\n'
        '                                         framebuffer);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }',
        '  (void)framebuffer;',
    ),
    'skip-hvs-stop-before-clock-restore': (
        'ret = bcm2711_hvs_stop(&session->controller);',
        'ret = 0;',
    ),
    'skip-firmware-clock-restore': (
        'ret = firmware_clock_state_session_restore(&session->clock_session);',
        'ret = 0;',
    ),
    'skip-hvs-fault-recovery': (
        'ret = bcm2711_hvs_recover_close(&session->controller);',
        'ret = 0;',
    ),
    'skip-firmware-clock-recovery': (
        'ret = firmware_clock_state_session_recover_close(\n'
        '        &session->clock_session);',
        'ret = 0;',
    ),
}
for name, (old, new) in hvs_session_mutations.items():
    if hvs_session_source.count(old) != 1:
        raise SystemExit(f'missing HVS session mutation anchor: {name}')
    mutated = out / f'hvs-session-{name}.c'
    binary = out / f'hvs-session-{name}'
    mutated.write_text(hvs_session_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hvs.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_hvs.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HVS session mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'HVS session mutation was not rejected: {name}'
        )
print(
    f'HVS session reverse controls rejected: '
    f'{len(hvs_session_mutations)}'
)

pixelvalve_source = (root / 'drivers/gpu/bcm2711_pixelvalve.c').read_text()
pixelvalve_mutations = {
    'reuse-active-pixelvalve': (
        'if (index == 0u && (*values[index] & PV_CONTROL_EN) != 0u)',
        'if (false)',
    ),
    'use-24bpp-for-dsi1': (
        '    { 1u, 64u, 0u, PV_CONTROL_FORMAT_DSIV_24, true, false },',
        '    { 1u, 64u, 0u, PV_CONTROL_FORMAT_24, true, false },',
    ),
    'use-wrong-fifo-level': (
        '    profile->fifo_depth - 18u;',
        '    profile->fifo_depth - 19u;',
    ),
    'select-non-dsi-pv-clock': (
        '         (profile->clock_select << PV_CONTROL_CLK_SELECT_SHIFT) |',
        '         (UINT32_C(1) << PV_CONTROL_CLK_SELECT_SHIFT) |',
    ),
    'omit-pixelvalve-disable-delay': (
        '#define PV_DISABLE_SETTLE_US            20000u',
        '#define PV_DISABLE_SETTLE_US            0u',
    ),
    'omit-final-viden-enable': (
        '                            resolved.vcontrol | PV_VCONTROL_VIDEN);',
        '                            resolved.vcontrol);',
    ),
    'accept-timing-field-overflow': (
        'if (scaled[index] > PV_TIMING_FIELD_MAX ||',
        'if (false ||',
    ),
    'ignore-readback-mismatch': (
        'return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;',
        'return ret < 0 ? ret : 0;',
    ),
    'omit-saved-control-restore': (
        '      ret = pv_write_verify(pixelvalve, PV_CONTROL,\n'
        '                            pixelvalve->saved_control);',
        '      ret = 0;',
    ),
    'use-wrong-hdmi-pixels-per-clock': (
        '    { 2u, 256u, 1u, PV_CONTROL_FORMAT_24, false, true },',
        '    { 1u, 256u, 1u, PV_CONTROL_FORMAT_24, false, true },',
    ),
    'ignore-vec-odd-field-first': (
        '      odd_first = config->variant == BCM2711_PIXELVALVE_VEC &&\n'
        '                  timing->htotal == 858u;',
        '      odd_first = false;',
    ),
    'accept-double-clock-hdmi': (
        'return profile != NULL && !(profile->hdmi && config->double_clock);',
        'return profile != NULL;',
    ),
}
for name, (old, new) in pixelvalve_mutations.items():
    if pixelvalve_source.count(old) != 1:
        raise SystemExit(f'missing PixelValve mutation anchor: {name}')
    mutated = out / f'pixelvalve-{name}.c'
    binary = out / f'pixelvalve-{name}'
    mutated.write_text(pixelvalve_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_pixelvalve.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'PixelValve mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'PixelValve mutation was not rejected: {name}'
        )
print(
    f'PixelValve reverse controls rejected: '
    f'{len(pixelvalve_mutations)}'
)

pv_resource_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_pixelvalve_resources.c'
).read_text()
pv_resource_mutations = {
    'accept-foreign-pixelvalve-node': (
        '      if (match != actual)\n'
        '        {\n'
        '          return -EINVAL;\n'
        '        }',
        '      if (false)\n'
        '        {\n'
        '          return -EINVAL;\n'
        '        }',
    ),
    'validate-disabled-pixelvalve': (
        '          if (active)\n'
        '            {\n'
        '              ret = pv_validate(fdt, node,',
        '          if (true)\n'
        '            {\n'
        '              ret = pv_validate(fdt, node,',
    ),
    'ignore-translated-pixelvalve-base': (
        'if (ret < 0 || address != binding->base || size != binding->size ||',
        'if (ret < 0 || false || size != binding->size ||',
    ),
    'ignore-pixelvalve-window-size': (
        'address != binding->base || size != binding->size ||',
        'address != binding->base || false ||',
    ),
    'skip-pixelvalve-irq-check': (
        'ret = pv_validate_interrupt(fdt, node, binding->irq);',
        'ret = pv_validate_interrupt(fdt, node, binding->irq);\n'
        '  if (ret == -EINVAL)\n'
        '    {\n'
        '      ret = 0;\n'
        '    }',
    ),
    'accept-unowned-pixelvalve-clock': (
        'ret = pv_require_absent(fdt, node, "clocks");',
        'ret = 0;',
    ),
    'accept-unowned-pixelvalve-power': (
        'ret = pv_require_absent(fdt, node, "power-domains");',
        'ret = 0;',
    ),
}
for name, (old, new) in pv_resource_mutations.items():
    if pv_resource_source.count(old) != 1:
        raise SystemExit(
            f'missing PixelValve resource mutation anchor: {name}'
        )
    mutated = out / f'pv-resource-{name}.c'
    binary = out / f'pv-resource-{name}'
    mutated.write_text(pv_resource_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-D_GNU_SOURCE', '-g', '-Wall', '-Wextra',
            '-Werror', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(libfdt),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_pixelvalve_resources.c'),
            str(mutated), str(root / 'libs/libc/fdt/dt_access.c'),
            str(libfdt / 'fdt.c'), str(libfdt / 'fdt_ro.c'),
            str(libfdt / 'fdt_wip.c'), str(libfdt / 'fdt_sw.c'),
            str(libfdt / 'fdt_rw.c'), str(libfdt / 'fdt_strerror.c'),
            str(libfdt / 'fdt_empty_tree.c'), str(libfdt / 'fdt_addresses.c'),
            str(libfdt / 'fdt_overlay.c'), str(libfdt / 'fdt_check.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(
            f'PixelValve resource mutation compile failed: {name}'
        )
    result = subprocess.run(
        [str(binary), str(pixelvalve_fixture)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    if result.returncode == 0:
        raise SystemExit(
            f'PixelValve resource mutation was not rejected: {name}'
        )
print(
    f'PixelValve resource reverse controls rejected: '
    f'{len(pv_resource_mutations)}'
)

pv_session_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_pixelvalve.c'
).read_text()
pv_session_mutations = {
    'bind-inactive-pixelvalve': (
        'if (!resource->present || !resource->active ||',
        'if (!resource->present || false ||',
    ),
    'accept-wrong-pixelvalve-channels': (
        '      resource->hvs_channels != profile->hvs_channels ||',
        '      ((resource->hvs_channels != profile->hvs_channels) &&\n'
        '       (profile->hvs_channels == 0u)) ||',
    ),
    'allow-unlisted-pixelvalve-mmio': (
        '      default:\n'
        '        return false;\n'
        '    }\n'
        '}',
        '      default:\n'
        '        return true;\n'
        '    }\n'
        '}',
    ),
    'allow-pv-start-in-interrupt': (
        'int raspi4b_pixelvalve_start(\n'
        '  struct raspi4b_pixelvalve_s *session,\n'
        '  const struct bcm2711_pixelvalve_timing_s *timing)\n'
        '{\n'
        '  if (!pv_session_valid(session))\n'
        '    {\n'
        '      return -ENODEV;\n'
        '    }\n'
        '  if (up_interrupt_context())',
        'int raspi4b_pixelvalve_start(\n'
        '  struct raspi4b_pixelvalve_s *session,\n'
        '  const struct bcm2711_pixelvalve_timing_s *timing)\n'
        '{\n'
        '  if (!pv_session_valid(session))\n'
        '    {\n'
        '      return -ENODEV;\n'
        '    }\n'
        '  if (false)',
    ),
    'close-without-stopping-pixelvalve': (
        'ret = bcm2711_pixelvalve_stop(&session->controller);',
        'ret = 0;',
    ),
    'bind-wrong-pixelvalve-variant': (
        '  config.variant = profile->variant;',
        '  config.variant = BCM2711_PIXELVALVE_DSI0;',
    ),
    'accept-all-ones-pixelvalve-read': (
        '  if (result == UINT32_MAX)\n'
        '    {\n'
        '      return -EIO;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return -EIO;\n'
        '    }',
    ),
}
for name, (old, new) in pv_session_mutations.items():
    if pv_session_source.count(old) != 1:
        raise SystemExit(f'missing PixelValve session mutation anchor: {name}')
    mutated = out / f'pv-session-{name}.c'
    binary = out / f'pv-session-{name}'
    mutated.write_text(pv_session_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_pixelvalve.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_pixelvalve.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(
            f'PixelValve session mutation compile failed: {name}'
        )
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'PixelValve session mutation was not rejected: {name}'
        )
print(
    f'PixelValve session reverse controls rejected: '
    f'{len(pv_session_mutations)}'
)

pipeline_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_dsi_pipeline.c'
).read_text()
pipeline_mutations = {
    'skip-pipeline-hvs-start': (
        'ret = raspi4b_hvs_start(&pipeline->hvs, framebuffer);',
        'ret = 0;',
    ),
    'skip-pipeline-display-start': (
        'ret = raspi4b_dsi_display_start(&pipeline->display, limits, enable_irq);',
        '(void)enable_irq;\n  ret = 0;',
    ),
    'skip-pipeline-pixelvalve-start': (
        'ret = raspi4b_pixelvalve_start(&pipeline->pixelvalve, timing);',
        'ret = 0;',
    ),
    'ignore-pipeline-size-mismatch': (
        'if (ret == 0 && (framebuffer->width != timing->hdisplay ||\n'
        '                   framebuffer->height != timing->vdisplay))',
        'if (false)',
    ),
    'skip-pipeline-pixelvalve-stop': (
        'ret = raspi4b_pixelvalve_stop(&pipeline->pixelvalve);',
        'ret = 0;',
    ),
    'skip-pipeline-pixelvalve-recovery': (
        'ret = raspi4b_pixelvalve_recover_close(&pipeline->pixelvalve);',
        'ret = 0;',
    ),
    'skip-pipeline-hvs-recovery': (
        'ret = raspi4b_hvs_recover_close(&pipeline->hvs);',
        'ret = 0;',
    ),
    'skip-pipeline-display-close': (
        'ret = raspi4b_dsi_display_close(&pipeline->display);',
        'ret = 0;',
    ),
    'accept-rgb-surface-order': (
        'if (surface->pixel_order != BCM2835_FRAMEBUFFER_BGR)',
        'if (false)',
    ),
    'accept-reversed-surface-alpha': (
        'if (surface->alpha_mode == BCM2835_FRAMEBUFFER_ALPHA_REVERSED)',
        'if (false)',
    ),
    'skip-surface-cache-flush': (
        'ret = bcm2835_framebuffer_surface_flush_all(surface);',
        'ret = 0;',
    ),
    'ignore-surface-flush-failure': (
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  return raspi4b_dsi_pipeline_start(pipeline, &framebuffer, timing, limits,',
        '  if (false)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  return raspi4b_dsi_pipeline_start(pipeline, &framebuffer, timing, limits,',
    ),
}
for name, (old, new) in pipeline_mutations.items():
    if pipeline_source.count(old) != 1:
        raise SystemExit(f'missing pipeline mutation anchor: {name}')
    mutated = out / f'pipeline-{name}.c'
    binary = out / f'pipeline-{name}'
    mutated.write_text(pipeline_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi_pipeline.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_hvs.c'),
            str(root / 'drivers/gpu/bcm2711_pixelvalve.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'Pipeline mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'Pipeline mutation was not rejected: {name}')
print(f'DSI pipeline reverse controls rejected: {len(pipeline_mutations)}')

pve_source = (root / 'drivers/gpu/bcm2711_pixelvalve_events.c').read_text()
pve_mutations = {
    'accept-unowned-pixelvalve-inten': (
        'if ((inten & ~events->owned_events) != 0u)',
        'if (false)',
    ),
    'drop-pixelvalve-inten-snapshot': (
        'events->saved_inten = inten;',
        'events->saved_inten = 0u;',
    ),
    'service-unowned-pixelvalve-status': (
        'observed = status & events->owned_events;',
        'observed = status;',
    ),
    'skip-disarm-inten-restore': (
        'ret = events_write_verify(events, PV_INTEN, events->saved_inten);',
        'ret = 0;',
    ),
    'recover-without-masking-inten': (
        '                                inten & ~events->owned_events);',
        '                                inten);',
    ),
    'accept-empty-pixelvalve-event-mask': (
        'owned_events == 0u ||',
        'false ||',
    ),
    'disarm-with-pending-pixelvalve-event': (
        'if (ret == 0 && (status & events->owned_events) != 0u)',
        'if (false)',
    ),
}
for name, (old, new) in pve_mutations.items():
    if pve_source.count(old) != 1:
        raise SystemExit(f'missing PV events mutation anchor: {name}')
    mutated = out / f'pve-{name}.c'
    binary = out / f'pve-{name}'
    mutated.write_text(pve_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_pixelvalve_events.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'PV events mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'PV events mutation was not rejected: {name}')
print(f'PixelValve events reverse controls rejected: {len(pve_mutations)}')

pvirq_source = (root / 'drivers/gpu/bcm2711_pixelvalve_irq.c').read_text()
pvirq_mutations = {
    'enable-uncovered-shared-pixelvalve': (
        'if (((router->active_ports | router->quiet_ports) & ports) != ports)',
        'if (false)',
    ),
    'ignore-spurious-pixelvalve-irq': (
        'if (!handled)\n'
        '    {\n'
        '      (void)router->gic->disable(router->gic_context, irq);',
        'if (!handled && false)\n'
        '    {\n'
        '      (void)router->gic->disable(router->gic_context, irq);',
    ),
    'keep-pixelvalve-handler-after-last-detach': (
        '  if (last)\n'
        '    {\n'
        '      ret = router->gic->detach(router->gic_context, line_irq(line),',
        '  if (false)\n'
        '    {\n'
        '      ret = router->gic->detach(router->gic_context, line_irq(line),',
    ),
    'attach-shared-pixelvalve-twice': (
        '  if ((router->attached_lines & (UINT32_C(1) << line)) == 0u)',
        '  if (true)',
    ),
    'leave-gic-enabled-on-pixelvalve-fault': (
        '          (void)router->gic->disable(router->gic_context, irq);\n'
        '          router->enabled_lines &= ~(UINT32_C(1) << line);\n'
        '          return router_fault(router, ret);',
        '          router->enabled_lines &= ~(UINT32_C(1) << line);\n'
        '          return router_fault(router, ret);',
    ),
    'skip-pixelvalve-event-recovery': (
        'ret = bcm2711_pixelvalve_events_recover_close(router->events[port]);',
        'ret = 0;',
    ),
}
for name, (old, new) in pvirq_mutations.items():
    if pvirq_source.count(old) != 1:
        raise SystemExit(f'missing PV IRQ mutation anchor: {name}')
    mutated = out / f'pvirq-{name}.c'
    binary = out / f'pvirq-{name}'
    mutated.write_text(pvirq_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_pixelvalve_irq.c'),
            str(mutated),
            str(root / 'drivers/gpu/bcm2711_pixelvalve_events.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'PV IRQ mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'PV IRQ mutation was not rejected: {name}')
print(f'PixelValve IRQ reverse controls rejected: {len(pvirq_mutations)}')

raspi4b_pvirq_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_pixelvalve_irq.c'
).read_text()
raspi4b_pvirq_mutations = {
    'accept-unlisted-pixelvalve-gic-irq': (
        'return irq == 141u || irq == 142u || irq == 133u || irq == 138u;',
        '(void)irq;\n  return true;',
    ),
    'accept-null-pixelvalve-handler': (
        'static int pv_irq_gic_attach(void *context, unsigned int irq, xcpt_t handler,\n'
        '                             void *argument)\n'
        '{\n'
        '  (void)context;\n'
        '  if (!pv_irq_number(irq) || handler == NULL)',
        'static int pv_irq_gic_attach(void *context, unsigned int irq, xcpt_t handler,\n'
        '                             void *argument)\n'
        '{\n'
        '  (void)context;\n'
        '  if (!pv_irq_number(irq))',
    ),
    'accept-mismatched-pixelvalve-events': (
        '      events->pixelvalve != &session->controller)',
        '      false)',
    ),
    'accept-unsupported-pixelvalve-board-port': (
        '         session->port < 5u &&',
        '         true &&',
    ),
    'retain-native-pixelvalve-irq-owner-on-close': (
        '  owner->identity = NULL;\n  owner->ready = false;',
        '  owner->ready = false;',
    ),
    'ignore-native-pixelvalve-gic-detach': (
        '  return irq_detach_exclusive((int)irq, handler, argument);',
        '  (void)argument;\n  return 0;',
    ),
}
for name, (old, new) in raspi4b_pvirq_mutations.items():
    if raspi4b_pvirq_source.count(old) != 1:
        raise SystemExit(f'missing Pi 4B PV IRQ mutation anchor: {name}')
    mutated = out / f'raspi4b-pvirq-{name}.c'
    binary = out / f'raspi4b-pvirq-{name}'
    mutated.write_text(raspi4b_pvirq_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_pixelvalve_irq.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'Pi 4B PV IRQ mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'Pi 4B PV IRQ mutation was not rejected: {name}')
print(
    f'Pi 4B PV IRQ reverse controls rejected: '
    f'{len(raspi4b_pvirq_mutations)}'
)

vsync_mutations = {
    'arm-shared-pv4-irq-without-quiet-proof': (
        'if (pipeline->pixelvalve.port == 1u && !confirm_shared_quiet)',
        'if (false && confirm_shared_quiet)',
    ),
    'stop-pipeline-before-disarming-vsync': (
        '  if (pipeline->vsync_armed)\n'
        '    {\n'
        '      ret = raspi4b_dsi_pipeline_disarm_vsync(pipeline);',
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_dsi_pipeline_disarm_vsync(pipeline);',
    ),
    'disarm-pipeline-with-pending-vsync': (
        'if (pipeline->vsync_events.pending != 0u)',
        'if (false)',
    ),
    'recover-pipeline-without-vsync-cleanup': (
        'if (pipeline->vsync_armed || pipeline->vsync_irq.router.fault)',
        'if (false)',
    ),
}
for name, (old, new) in vsync_mutations.items():
    if pipeline_source.count(old) != 1:
        raise SystemExit(f'missing pipeline VSync mutation anchor: {name}')
    mutated = out / f'pipeline-vsync-{name}.c'
    binary = out / f'pipeline-vsync-{name}'
    mutated.write_text(pipeline_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'drivers/clock'),
            '-I', str(root / 'drivers/video'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_dsi_pipeline.c'),
            str(mutated), str(root / 'drivers/gpu/bcm2711_hvs.c'),
            str(root / 'drivers/gpu/bcm2711_pixelvalve.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'Pipeline VSync mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'Pipeline VSync mutation was not rejected: {name}'
        )
print(
    f'Pipeline VSync reverse controls rejected: {len(vsync_mutations)}'
)
hdmi_cec_source = (root / 'drivers/gpu/bcm2711_hdmi_cec.c').read_text()
hdmi_cec_mutations = {
    'skip-cec-tx-good-check': (
        'return (value & CEC_TX_STATUS_GOOD) != 0u ? 0 : -EREMOTEIO;',
        'return 0;',
    ),
    'skip-cec-readback-check': (
        'return ret < 0 ? ret :\n         ((actual ^ value) & ~status_mask) == 0u ? 0 : -EUCLEAN;',
        '(void)status_mask;\n  return ret;',
    ),
    'accept-zero-poll-cec-transmit': (
        '  if (!cec_valid(session) || message == NULL || length == 0u ||\n'
        '      length > BCM2711_HDMI_CEC_MAX_MESSAGE || poll_limit == 0u)\n',
        '  if (!cec_valid(session) || message == NULL || length == 0u ||\n'
        '      length > BCM2711_HDMI_CEC_MAX_MESSAGE)\n',
    ),
}
for name, (old, new) in hdmi_cec_mutations.items():
    if hdmi_cec_source.count(old) != 1:
        raise SystemExit(f'missing HDMI CEC mutation anchor: {name}')
    mutated = out / f'hdmi-cec-{name}.c'
    binary = out / f'hdmi-cec-{name}'
    mutated.write_text(hdmi_cec_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_cec.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI CEC mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI CEC mutation was not rejected: {name}')
print(f'HDMI CEC reverse controls rejected: {len(hdmi_cec_mutations)}')
hdmi_cec_irq_source = (root / 'drivers/gpu/bcm2711_hdmi_cec_irq.c').read_text()
hdmi_cec_irq_mutations = {
    'accept-unknown-cec-irq-event': (
        'if (events == 0u || (events & ~BCM2711_HDMI_CEC_EVENT_ALL) != 0u)',
        'if (events == 0u)',
    ),
    'skip-cec-rx-good-check': (
        '      if (irq->rx_ready && !irq->rx_good)\n'
        '        {\n'
        '          return irq_fault(irq, -EBADMSG);\n'
        '        }',
        '      if (false)\n'
        '        {\n'
        '          return irq_fault(irq, -EBADMSG);\n'
        '        }',
    ),
    'skip-cec-rx-latch-clear': (
        '      control |= CEC_CLEAR_RECEIVE_OFF;\n'
        '      ret = irq_write_control(irq, control);',
        '      ret = 0;',
    ),
    'lose-cec-irq-pending-on-service': (
        '    irq->pending &= ~consume;\n'
        '    leave_critical_section(flags);',
        '    leave_critical_section(flags);',
    ),
}
for name, (old, new) in hdmi_cec_irq_mutations.items():
    if hdmi_cec_irq_source.count(old) != 1:
        raise SystemExit(f'missing HDMI CEC IRQ mutation anchor: {name}')
    mutated = out / f'hdmi-cec-irq-{name}.c'
    binary = out / f'hdmi-cec-irq-{name}'
    mutated.write_text(hdmi_cec_irq_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_cec_irq.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI CEC IRQ mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI CEC IRQ mutation not rejected: {name}')
print(f'HDMI CEC IRQ reverse controls rejected: {len(hdmi_cec_irq_mutations)}')
hdmi_cec_protocol_source = (
    root / 'drivers/gpu/bcm2711_hdmi_cec_protocol.c'
).read_text()
hdmi_cec_protocol_mutations = {
    'accept-unregistered-cec-initiator': (
        'return initiator != BCM2711_HDMI_CEC_ADDR_UNREGISTERED;',
        'return initiator != 15u || true;',
    ),
    'skip-cec-nack-retry': (
        'if (result == BCM2711_HDMI_CEC_TX_NACK && message->attempts > 1u)',
        'if (false && result == BCM2711_HDMI_CEC_TX_NACK && message->attempts > 1u)',
    ),
    'discard-cec-queue-on-success': (
        '      if (result == BCM2711_HDMI_CEC_TX_OK)\n'
        '        {\n'
        '          protocol->completed++;\n',
        '      if (result == BCM2711_HDMI_CEC_TX_OK)\n'
        '        {\n'
        '          protocol->count = 0u;\n'
        '          protocol->completed++;\n',
    ),
    'overwrite-unread-cec-rx': (
        '  if (protocol->rx_pending)\n'
        '    {\n'
        '      leave_critical_section(flags);\n'
        '      return -EBUSY;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      leave_critical_section(flags);\n'
        '      return -EBUSY;\n'
        '    }',
    ),
    'ignore-cec-tx-timeout-fault': (
        '  protocol->failed++;\n'
        '  protocol_fault(protocol, -ETIMEDOUT);\n',
        '  protocol->failed++;\n'
        '  protocol->last_error = -ETIMEDOUT;\n',
    ),
}
for name, (old, new) in hdmi_cec_protocol_mutations.items():
    if hdmi_cec_protocol_source.count(old) != 1:
        raise SystemExit(
            f'missing HDMI CEC protocol mutation anchor: {name}'
        )
    mutated = out / f'hdmi-cec-protocol-{name}-mutated.c'
    binary = out / f'hdmi-cec-protocol-{name}-mutated'
    mutated.write_text(hdmi_cec_protocol_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            str(root / 'tests/video/test_hdmi_cec_protocol.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(
            f'HDMI CEC protocol mutation compile failed: {name}'
        )
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'HDMI CEC protocol mutation not rejected: {name}'
        )
print(
    f'HDMI CEC protocol reverse controls rejected: '
    f'{len(hdmi_cec_protocol_mutations)}'
)
hdmi_cec_protocol_owner_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.c'
).read_text()
hdmi_cec_protocol_owner_mutations = {
    'skip-cec-owner-tx-completion': (
        '      ret = bcm2711_hdmi_cec_protocol_tx_complete(&owner->protocol, result);',
        '      (void)result; ret = 0;',
    ),
    'skip-cec-owner-stop-quiesce': (
        '  ret = raspi4b_hdmi_cec_irq_stop(owner->irq);',
        '  ret = 0;',
    ),
    'skip-cec-owner-recovery-stop': (
        '      ret = owner->irq->fault ?\n'
        '            raspi4b_hdmi_cec_irq_recover_close(owner->irq) :\n'
        '            raspi4b_hdmi_cec_irq_stop(owner->irq);',
        '      ret = 0;',
    ),
}
for name, (old, new) in hdmi_cec_protocol_owner_mutations.items():
    if hdmi_cec_protocol_owner_source.count(old) != 1:
        raise SystemExit(
            f'missing Pi 4B CEC protocol mutation anchor: {name}'
        )
    mutated = out / f'raspi4b-cec-protocol-{name}-mutated.c'
    binary = out / f'raspi4b-cec-protocol-{name}-mutated'
    mutated.write_text(hdmi_cec_protocol_owner_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_cec_protocol.c'),
            str(mutated),
            str(root / 'drivers/gpu/bcm2711_hdmi_cec_protocol.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_cec_irq.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(
            f'Pi 4B CEC protocol mutation compile failed: {name}'
        )
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(
            f'Pi 4B CEC protocol mutation not rejected: {name}'
        )
print(
    f'Pi 4B CEC protocol reverse controls rejected: '
    f'{len(hdmi_cec_protocol_owner_mutations)}'
)
hdmi_cec_runtime_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_runtime.c'
).read_text()
hdmi_cec_runtime_mutations = {
    'skip-cec-runtime-protocol-start': (
        '      ret = raspi4b_hdmi_cec_protocol_start(&runtime->protocol);',
        '      ret = 0;',
    ),
    'skip-cec-runtime-protocol-stop': (
        '  ret = raspi4b_hdmi_cec_protocol_stop(&runtime->protocol);\n'
        '  if (ret < 0)',
        '  ret = 0;\n'
        '  if (ret < 0)',
    ),
    'accept-cec-runtime-mismatched-originator': (
        '  if (!runtime->logical_address_set ||\n'
        '      ((message[0] >> 4u) & 0x0fu) != runtime->logical_address)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }',
    ),
}
for name, (old, new) in hdmi_cec_runtime_mutations.items():
    if hdmi_cec_runtime_source.count(old) != 1:
        raise SystemExit(f'missing HDMI CEC runtime mutation anchor: {name}')
    mutated = out / f'hdmi-cec-runtime-{name}.c'
    binary = out / f'hdmi-cec-runtime-{name}'
    mutated.write_text(hdmi_cec_runtime_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_cec_runtime.c'),
            str(mutated),
            str(root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_irq.c'),
            str(root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_cec_irq.c'),
            str(root / 'drivers/gpu/bcm2711_hdmi_cec_protocol.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI CEC runtime mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI CEC runtime mutation not rejected: {name}')
print(f'HDMI CEC runtime reverse controls rejected: {len(hdmi_cec_runtime_mutations)}')

hdmi_cec_service_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_service.c'
).read_text()
hdmi_cec_service_mutations = {
    'skip-cec-service-runtime-close': (
        '  if (service->runtime.identity != NULL)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_cec_runtime_close(&service->runtime);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return service_fail(service, ret);\n'
        '        }',
        '  if (service->runtime.identity != NULL)\n'
        '    {\n'
        '      ret = 0;\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return service_fail(service, ret);\n'
        '        }',
    ),
    'accept-cec-service-close-in-irq': (
        'int raspi4b_hdmi_cec_service_close(\n'
        '  struct raspi4b_hdmi_cec_service_s *service)\n'
        '{\n'
        '  int ret;\n'
        '\n'
        '  if (!service_valid(service))\n'
        '    {\n'
        '      return -ENODEV;\n'
        '    }\n'
        '  if (up_interrupt_context())\n'
        '    {\n'
        '      return -EPERM;\n'
        '    }\n'
        '  if (service->device.identity != NULL)',
        'int raspi4b_hdmi_cec_service_close(\n'
        '  struct raspi4b_hdmi_cec_service_s *service)\n'
        '{\n'
        '  int ret;\n'
        '\n'
        '  if (!service_valid(service))\n'
        '    {\n'
        '      return -ENODEV;\n'
        '    }\n'
        '  if (up_interrupt_context())\n'
        '    {\n'
        '      (void)-EPERM;\n'
        '    }\n'
        '  if (service->device.identity != NULL)',
    ),
}
for name, (old, new) in hdmi_cec_service_mutations.items():
    if hdmi_cec_service_source.count(old) != 1:
        raise SystemExit(f'missing HDMI CEC service mutation anchor: {name}')
    mutated = out / f'hdmi-cec-service-{name}.c'
    binary = out / f'hdmi-cec-service-{name}'
    mutated.write_text(hdmi_cec_service_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'), '-I', str(root / 'drivers/media'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_cec_service.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI CEC service mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI CEC service mutation was not rejected: {name}')
print(
    f'HDMI CEC service reverse controls rejected: '
    f'{len(hdmi_cec_service_mutations)}'
)

hdmi_cec_shell_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_shell.c'
).read_text()
hdmi_cec_shell_mutations = {
    'skip-cec-shell-open-cleanup': (
        '      int cleanup = cec_close();\n\n'
        '      if (cleanup < 0)\n'
        '        {\n'
        '          ret = cleanup;\n'
        '        }',
        '      (void)cec_close();',
    ),
    'skip-cec-shell-recover-close': (
        '          int cleanup = cec_close();\n\n'
        '          if (ret == 0)\n'
        '            {\n'
        '              ret = cleanup;\n'
        '            }\n'
        '          else if (cleanup < 0)\n'
        '            {\n'
        '              ret = cleanup;\n'
        '            }',
        '          if (ret == 0)\n'
        '            {\n'
        '              ret = 0;\n'
        '            }',
    ),
}
for name, (old, new) in hdmi_cec_shell_mutations.items():
    if hdmi_cec_shell_source.count(old) != 1:
        raise SystemExit(f'missing HDMI CEC shell mutation anchor: {name}')
    mutated = out / f'hdmi-cec-shell-{name}.c'
    binary = out / f'hdmi-cec-shell-{name}'
    mutated.write_text(hdmi_cec_shell_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/cec/shell_include'),
            '-I', str(root / 'tests/firmware/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_cec_shell.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI CEC shell mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI CEC shell mutation was not rejected: {name}')
print(
    f'HDMI CEC shell reverse controls rejected: '
    f'{len(hdmi_cec_shell_mutations)}'
)

hdmi_display_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_display.c'
).read_text()
hdmi_display_mutations = {
    'skip-hdmi-display-stop-before-hpd': (
        '  /* Observe the hotplug edge without a video clock lease active. */\n'
        '  ret = display_stop_video(display);\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  ret = raspi4b_hdmi_hpd_service',
        '  /* Observe the hotplug edge without a video clock lease active. */\n'
        '  ret = 0;\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  ret = raspi4b_hdmi_hpd_service',
    ),
    'skip-hdmi-display-hpd-stop-cleanup': (
        '      int cleanup = raspi4b_hdmi_hpd_stop(&display->hpd);',
        '      int cleanup = 0;',
    ),
    'skip-hdmi-display-l2-stop': (
        '  if (display->l2.identity != NULL && display->l2.session.active)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_l2_stop(&display->l2);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }',
        '  if (display->l2.identity != NULL && display->l2.session.active)\n'
        '    {\n'
        '      ret = 0;\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }',
    ),
    'keep-hdmi-display-framebuffer-after-unplug': (
        'static int display_stop_video(struct raspi4b_hdmi_display_s *display)\n'
        '{\n'
        '  int ret;\n'
        '\n'
        '  if (display->video_started)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_pipeline_stop(&display->pipeline);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->video_started = false;\n'
        '    }\n'
        '  if (display->flip_started)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_flip_release_stopped(&display->flip);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->flip_started = false;\n'
        '      display->flip_committed = false;\n'
        '    }\n'
        '  if (display->framebuffer_published)\n'
        '    {\n'
        '      ret = raspi4b_framebuffer_dev_unregister(&display->fbdev);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->framebuffer_published = false;\n'
        '    }\n'
        '  if (display->framebuffer_started)\n'
        '    {\n'
        '      ret = raspi4b_framebuffer_session_close(&display->framebuffer);',
        'static int display_stop_video(struct raspi4b_hdmi_display_s *display)\n'
        '{\n'
        '  int ret;\n'
        '\n'
        '  if (display->video_started)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_pipeline_stop(&display->pipeline);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->video_started = false;\n'
        '    }\n'
        '  if (display->flip_started)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_flip_release_stopped(&display->flip);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->flip_started = false;\n'
        '      display->flip_committed = false;\n'
        '    }\n'
        '  if (display->framebuffer_published)\n'
        '    {\n'
        '      ret = raspi4b_framebuffer_dev_unregister(&display->fbdev);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->framebuffer_published = false;\n'
        '    }\n'
        '  if (false)\n'
        '    {\n'
        '      ret = raspi4b_framebuffer_session_close(&display->framebuffer);',
    ),
    'allow-hdmi-flip-without-vsync': (
        '  if (!display->video_started || !display->framebuffer_started ||\n'
        '      !display->pipeline.vsync_armed || display->flip_committed)',
        '  if (!display->video_started || !display->framebuffer_started ||\n'
        '      display->flip_committed)',
    ),
    'complete-hdmi-flip-without-displact': (
        '      ret = raspi4b_hdmi_flip_complete(&display->flip);',
        '      ret = 0;',
    ),
    'release-hdmi-flip-without-pipeline-stop': (
        'static int display_stop_video(struct raspi4b_hdmi_display_s *display)\n'
        '{\n'
        '  int ret;\n'
        '\n'
        '  if (display->video_started)\n'
        '    {\n'
        '      ret = raspi4b_hdmi_pipeline_stop(&display->pipeline);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->video_started = false;\n'
        '    }\n'
        '  if (display->flip_started)',
        'static int display_stop_video(struct raspi4b_hdmi_display_s *display)\n'
        '{\n'
        '  int ret;\n'
        '\n'
        '  if (display->video_started)\n'
        '    {\n'
        '      ret = 0;\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return display_fault(display, ret);\n'
        '        }\n'
        '      display->video_started = false;\n'
        '    }\n'
        '  if (display->flip_started)',
    ),
}
for name, (old, new) in hdmi_display_mutations.items():
    if hdmi_display_source.count(old) != 1:
        raise SystemExit(f'missing HDMI display mutation anchor: {name}')
    mutated = out / f'hdmi-display-{name}.c'
    binary = out / f'hdmi-display-{name}'
    mutated.write_text(hdmi_display_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/gpu'), '-I', str(root / 'drivers/video'),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_display.c'),
            str(mutated),
            str(root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_flip.c'),
            '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI display mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI display mutation was not rejected: {name}')
print(
    f'HDMI display reverse controls rejected: '
    f'{len(hdmi_display_mutations)}'
)

hdmi_display_shell_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_display_shell.c'
).read_text()
hdmi_display_shell_mutations = {
    'allow-hdmi-start-before-open': (
        '  if (!g_open)\n'
        '    {\n'
        '      return reply(io, "start", -EBUSY);\n'
        '    }\n'
        '  ret = raspi4b_hdmi_display_start_edid',
        '  if (false)\n'
        '    {\n'
        '      return reply(io, "start", -EBUSY);\n'
        '    }\n'
        '  ret = raspi4b_hdmi_display_start_edid',
    ),
    'skip-hdmi-shell-close': (
        '  ret = raspi4b_hdmi_display_close(&g_display);',
        '  ret = 0;',
    ),
}
for name, (old, new) in hdmi_display_shell_mutations.items():
    if hdmi_display_shell_source.count(old) != 1:
        raise SystemExit(f'missing HDMI display shell mutation anchor: {name}')
    mutated = out / f'hdmi-display-shell-{name}.c'
    binary = out / f'hdmi-display-shell-{name}'
    mutated.write_text(hdmi_display_shell_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/cec/shell_include'),
            '-I', str(root / 'tests/firmware/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_display_shell.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI display shell mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI display shell mutation not rejected: {name}')
print(
    f'HDMI display shell reverse controls rejected: '
    f'{len(hdmi_display_shell_mutations)}'
)

hdmi_flip_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_hdmi_flip.c'
).read_text()
hdmi_flip_mutations = {
    'allow-hdmi-flip-dma-overlap': (
        '      ((uint64_t)dma < front_end && front->bus_address < end))',
        '      ((uint64_t)dma < front_end && front->bus_address < end && false))',
    ),
    'accept-hdmi-flip-dma-below-alias': (
        '      dma < RASPI4B_FRAMEBUFFER_DMA_BASE ||',
        '      false ||',
    ),
    'allow-hdmi-flip-complete-before-commit': (
        '  if (!flip->committed)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }',
    ),
    'allow-reuse-committed-hdmi-flip': (
        '  if (!flip_valid(flip) || flip->committed)',
        '  if (!flip_valid(flip))',
    ),
    'swap-wrong-hdmi-flip-owner': (
        '  flip->front_owner = flip->front_owner == RASPI4B_HDMI_FLIP_FRONT ?\n'
        '                      RASPI4B_HDMI_FLIP_BACK : RASPI4B_HDMI_FLIP_FRONT;',
        '  flip->front_owner = RASPI4B_HDMI_FLIP_FRONT;',
    ),
}
for name, (old, new) in hdmi_flip_mutations.items():
    if hdmi_flip_source.count(old) != 1:
        raise SystemExit(f'missing HDMI flip mutation anchor: {name}')
    mutated = out / f'hdmi-flip-{name}.c'
    binary = out / f'hdmi-flip-{name}'
    mutated.write_text(hdmi_flip_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_raspi4b_hdmi_flip.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'HDMI flip mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'HDMI flip mutation not rejected: {name}')
print(f'HDMI flip reverse controls rejected: {len(hdmi_flip_mutations)}')

board_dev_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_framebuffer_dev.c'
).read_text()
board_dev_mutations = {
    'close-attached-framebuffer-session': (
        '  if (dev->attached)\n'
        '    {\n'
        '      memset(dev, 0, sizeof(*dev));\n'
        '      return 0;\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      memset(dev, 0, sizeof(*dev));\n'
        '      return 0;\n'
        '    }',
    ),
}
for name, (old, new) in board_dev_mutations.items():
    if board_dev_source.count(old) != 1:
        raise SystemExit(f'missing framebuffer device mutation anchor: {name}')
    mutated = out / f'fbdev-{name}.c'
    binary = out / f'fbdev-{name}'
    mutated.write_text(board_dev_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/cec/shell_include'),
            '-I', str(root / 'tests/firmware/dev_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_board_dev.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'framebuffer device mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'framebuffer device mutation not rejected: {name}')
print(
    f'framebuffer device reverse controls rejected: '
    f'{len(board_dev_mutations)}'
)

fb_shell_source = (
    root / 'bsp/arm64/raspi4b/src/raspi4b_fb_shell.c'
).read_text()
fb_shell_mutations = {
    'accept-fill-while-closed': (
        '  if (argc != 3 || !g_opened)\n'
        '    {\n'
        '      return reply(io, "fill", !g_opened ? -EBUSY : -EINVAL);\n'
        '    }',
        '  if (argc != 3)\n'
        '    {\n'
        '      return reply(io, "fill", -EINVAL);\n'
        '    }',
    ),
    'accept-invalid-blank-mode': (
        '  if (ret < 0 || mode > FB_BLANK_POWERDOWN)\n',
        '  if (ret < 0)\n',
    ),
    'remove-fill-chunk-bound': (
        '      if (chunk > sizeof(bytes))\n'
        '        {\n'
        '          chunk = sizeof(bytes);\n'
        '        }',
        '      if (false)\n'
        '        {\n'
        '          chunk = sizeof(bytes);\n'
        '        }',
    ),
    'accept-oversized-framebuffer': (
        '  if (g_plane.fblen > (size_t)UINT32_MAX)\n'
        '    {\n'
        '      return reply(io, "fill", -EOVERFLOW);\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return reply(io, "fill", -EOVERFLOW);\n'
        '    }',
    ),
    'overwrite-geometry-error': (
        '      (void)file_close(&g_file);\n'
        '      return reply(io, "open", g_last_error);',
        '      g_last_error = -EIO;\n'
        '      (void)file_close(&g_file);\n'
        '      return reply(io, "open", -EIO);',
    ),
    'skip-geometry-failure-close': (
        '      (void)file_close(&g_file);\n'
        '      return reply(io, "open", g_last_error);',
        '      return reply(io, "open", g_last_error);',
    ),
    'accept-reversed-colour-fields': (
        '         g_var.blue.length == 8u && g_var.red.msb_right == 0u &&\n',
        '         true &&\n',
    ),
    'accept-partial-alpha-field': (
        '         (g_var.transp.length == 0u || g_var.transp.length == 8u) &&\n',
        '         true &&\n',
    ),
    'ignore-component-range': (
        '  if (digits == 0u || result > 255u ||\n'
        '      (final ? *text != \'\\0\' : *text != \',\'))\n'
        '    {\n'
        '      return result > 255u ? -ERANGE : -EINVAL;\n'
        '    }',
        '  if (digits == 0u ||\n'
        '      (final ? *text != \'\\0\' : *text != \',\'))\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }',
    ),
    'hardcode-red-bitfield': (
        '  colour = (components[0] << g_var.red.offset) |\n',
        '  colour = (components[0] << 16u) |\n',
    ),
    'require-alpha-when-absent': (
        '  has_alpha = g_var.transp.length == 8u;\n',
        '  has_alpha = true;\n',
    ),
    'skip-alpha-offset-range': (
        '         (g_var.transp.length == 0u || g_var.transp.offset <= 24u);\n',
        '         true;\n',
    ),
}
for name, (old, new) in fb_shell_mutations.items():
    if fb_shell_source.count(old) != 1:
        raise SystemExit(f'missing framebuffer shell mutation anchor: {name}')
    mutated = out / f'fb-shell-{name}.c'
    binary = out / f'fb-shell-{name}'
    mutated.write_text(fb_shell_source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/video/fb_shell_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/video/test_fb_shell.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'framebuffer shell mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'framebuffer shell mutation was not rejected: {name}')
print(
    f'framebuffer shell reverse controls rejected: '
    f'{len(fb_shell_mutations)}'
)
PY
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_board_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_dev.c" \
  -o "${board_dev_binary}"
"${board_dev_binary}"
echo "BCM2835 firmware framebuffer tests passed."
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/fb_shell_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_fb_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_fb_shell.c" \
  -o "${fb_shell_binary}"
"${fb_shell_binary}"
