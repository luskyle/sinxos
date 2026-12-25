#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf -- "${tmp}"' EXIT
ulimit -c 0

cc="${CC:-cc}"
common=(
  -std=c11 -Wall -Wextra -Werror -g
  -fsanitize=address,undefined -fno-omit-frame-pointer
  -I"${root}/tests/pmu/include" -I"${root}"
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/media"
)

expect_assert_failure()
{
  python3 - "$@" <<'PY'
import subprocess
import sys

with open(sys.argv[-1], "wb") as log:
    result = subprocess.run(sys.argv[1:-1], stdout=log,
                            stderr=subprocess.STDOUT)
sys.exit(1 if result.returncode == 0 else 0)
PY
}

"${cc}" -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/drivers/media" -I"${root}" \
  "${root}/tests/media/test_hdmi_cec_dev.c" \
  "${root}/drivers/media/bcm2711_hdmi_cec_dev.c" \
  -o "${tmp}/hdmi-cec-dev"
"${tmp}/hdmi-cec-dev"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid.c" \
  "${root}/drivers/media/bcm2711_rpivid.c" -o "${tmp}/rpivid-core"
"${tmp}/rpivid-core"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_device.c" \
  "${root}/drivers/media/bcm2711_rpivid_device.c" \
  -o "${tmp}/rpivid-device"
"${tmp}/rpivid-device"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_irq.c" \
  "${root}/drivers/media/bcm2711_rpivid_irq.c" \
  -o "${tmp}/rpivid-irq"
"${tmp}/rpivid-irq"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_command.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-command"
"${tmp}/rpivid-command"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  -o "${tmp}/rpivid-phase1"
"${tmp}/rpivid-phase1"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  -o "${tmp}/rpivid-hevc-prob"
"${tmp}/rpivid-hevc-prob"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  -o "${tmp}/rpivid-hevc-bitstream"
"${tmp}/rpivid-hevc-bitstream"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  -o "${tmp}/rpivid-hevc-sps"
"${tmp}/rpivid-hevc-sps"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  -o "${tmp}/rpivid-hevc-pps"
"${tmp}/rpivid-hevc-pps"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  -o "${tmp}/rpivid-hevc-slice"
"${tmp}/rpivid-hevc-slice"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_p_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  -o "${tmp}/rpivid-hevc-p-stream"
"${tmp}/rpivid-hevc-p-stream" \
  "${root}/tests/media/fixtures/rpivid_x265_two_frame_black_64x64.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_b_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  -o "${tmp}/rpivid-hevc-b-stream"
"${tmp}/rpivid-hevc-b-stream" \
  "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_b_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-b-dpb"
"${tmp}/rpivid-hevc-b-dpb" \
  "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  -o "${tmp}/rpivid-hevc-dpb"
"${tmp}/rpivid-hevc-dpb" \
  "${root}/tests/media/fixtures/rpivid_x265_two_frame_black_64x64.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_p_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-p-job"
"${tmp}/rpivid-hevc-p-job" \
  "${root}/tests/media/fixtures/rpivid_x265_two_frame_black_64x64.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_p_runner.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job_runner.c" \
  "${root}/drivers/media/bcm2711_rpivid_buffers.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-p-runner"
"${tmp}/rpivid-hevc-p-runner" \
  "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265" \
  "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_pred_picture.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-pred-picture"
"${tmp}/rpivid-hevc-pred-picture" \
  "${root}/tests/media/fixtures/rpivid_x265_pred_wpp_slices_256x256.h265" \
  "${root}/tests/media/fixtures/rpivid_x265_pred_b_wpp_slices_256x256.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_pred_picture_runner.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job_runner.c" \
  "${root}/drivers/media/bcm2711_rpivid_buffers.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-pred-picture-runner"
"${tmp}/rpivid-hevc-pred-picture-runner" \
  "${root}/tests/media/fixtures/rpivid_x265_pred_wpp_slices_256x256.h265"

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "ignore-poc-wrap-forward": (
        "      msb += maximum_lsb;",
        "      msb += 0;",
    ),
    "accept-dependent-slice": (
        "  if ((require_first && !slice->first_slice_segment_in_pic) ||\n"
        "      slice->dependent_slice_segment)",
        "  if ((require_first && !slice->first_slice_segment_in_pic) ||\n"
        "      false)",
    ),
    "omit-current-reference": (
        "  return (type & ~0x0eu) != 0u;",
        "  return type == UINT32_MAX;",
    ),
    "wrong-p-l0-order": (
        "          if (local.rps[index].delta_poc < 0 &&",
        "          if (local.rps[index].delta_poc > 0 &&",
    ),
    "ignore-collocated-aux-missing": (
        "          if (dpb->slot[local.collocated_slot].surface.aux_address == 0 ||\n"
        "              dpb->slot[local.collocated_slot].surface.aux_size == 0)",
        "          if (false)",
    ),
    "ignore-no-output-flush": (
        "    (slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_CRA &&\n"
        "     slice->no_output_of_prior_pics);",
        "    (false);",
    ),
    "accept-stale-plan": (
        "  if (plan->generation != dpb->generation)",
        "  if (false)",
    ),
    "retain-released-output": (
        "  if (!local.slot[slot].reference)",
        "  if (false)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-dpb-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in ignore-poc-wrap-forward accept-dependent-slice \
  omit-current-reference wrong-p-l0-order \
  ignore-collocated-aux-missing ignore-no-output-flush accept-stale-plan \
  retain-released-output; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_dpb.c" \
    "${tmp}/rpivid-hevc-dpb-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    -o "${tmp}/rpivid-hevc-dpb-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-dpb-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_two_frame_black_64x64.h265" \
       "${tmp}/rpivid-hevc-dpb-${mutation}.log"; then
    printf 'RPiVid HEVC DPB reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "swap-b-l1-order": (
        "          temporary_l1[index] = after[index];",
        "          temporary_l1[index] = temporary_l1[after_count + index];",
    ),
    "omit-b-l1-backward-check": (
        "          if (dpb->slot[local.l1[index]].pic_order_cnt > current_poc)",
        "          if (false)",
    ),
    "ignore-b-collocated-list": (
        "          const uint8_t *list = slice->collocated_from_l0_flag ?\n"
        "                                local.l0 : local.l1;",
        "          const uint8_t *list = local.l0;",
    ),
    "wrong-reorder-threshold": (
        "  if (!flush && pending <= dpb->reorder_delay)",
        "  if (!flush && pending < dpb->reorder_delay)",
    ),
    "ignore-reorder-flush": (
        "  if (!flush && pending <= dpb->reorder_delay)",
        "  if ((!flush || flush) && pending <= dpb->reorder_delay)",
    ),
    "wrong-reorder-poc-order": (
        "           candidate->pic_order_cnt < dpb->slot[selected].pic_order_cnt))",
        "           candidate->pic_order_cnt > dpb->slot[selected].pic_order_cnt))",
    ),
    "ignore-reference-list-modification": (
        "  bool modified = list1 ? slice->ref_pic_list_modification_l1_flag :\n"
        "                          slice->ref_pic_list_modification_l0_flag;",
        "  bool modified = false;",
    ),
    "wrong-l1-modification-flag": (
        "  bool modified = list1 ? slice->ref_pic_list_modification_l1_flag :\n"
        "                          slice->ref_pic_list_modification_l0_flag;",
        "  bool modified = slice->ref_pic_list_modification_l0_flag;",
    ),
    "accept-bad-reference-list-entry": (
        "      if (entry >= temporary_count)\n"
        "        {\n"
        "          return -EINVAL;\n"
        "        }",
        "      if (false)\n"
        "        {\n"
        "          return -EINVAL;\n"
        "        }",
    ),
    "wrong-lt-msb-cycle": (
        "          target = current_msb -\n"
        "            (int64_t)entry->delta_poc_msb_cycle * maximum_lsb +\n"
        "            entry->poc_lsb;",
        "          target = current_msb +\n"
        "            (int64_t)entry->delta_poc_msb_cycle * maximum_lsb +\n"
        "            entry->poc_lsb;",
    ),
    "ignore-lt-list-order": (
        "          if (local.lt[index].used_by_current)",
        "          if (false)",
    ),
    "omit-lt-marking": (
        "      local.slot[plan->lt[index].slot].long_term = true;",
        "      local.slot[plan->lt[index].slot].long_term = false;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-b-dpb-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in swap-b-l1-order omit-b-l1-backward-check \
  ignore-b-collocated-list wrong-reorder-threshold ignore-reorder-flush \
  wrong-reorder-poc-order ignore-reference-list-modification \
  wrong-l1-modification-flag accept-bad-reference-list-entry \
  wrong-lt-msb-cycle ignore-lt-list-order omit-lt-marking; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_b_dpb.c" \
    "${tmp}/rpivid-hevc-b-dpb-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-hevc-b-dpb-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-b-dpb-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265" \
       "${tmp}/rpivid-hevc-b-dpb-${mutation}.log"; then
    printf 'RPiVid HEVC B DPB reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "wrong-b-slice-code": (
        "  command_slice = (uint16_t)(bipred ? 3u : 2u) |",
        "  command_slice = (uint16_t)(bipred ? 2u : 2u) |",
    ),
    "wrong-b-l1-count-command": (
        "                  (uint16_t)(l0_refs << 2) | (uint16_t)(l1_refs << 6) |",
        "                  (uint16_t)(l0_refs << 2) |",
    ),
    "omit-b-l1-reference-messages": (
        "  if (ret == 0 && bipred)\n"
        "    {\n"
        "      ret = rpivid_pred_reference_messages(",
        "  if (false)\n"
        "    {\n"
        "      ret = rpivid_pred_reference_messages(",
    ),
    "ignore-reference-list-position": (
        "      uint8_t slot = list[index];",
        "      uint8_t slot = list[0];",
    ),
    "omit-lt-reference-message-flag": (
        "              long_term = true;",
        "              long_term = false;",
    ),
    "omit-b-l1-slice-register": (
        "    (slice_type == 0u ?\n"
        "      (((uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u) << 8) |\n"
        "      ((uint32_t)slice->mvd_l1_zero_flag << 16) : 0u) |",
        "    (slice_type == 0u ? 0u : 0u) |",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-b-job-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in wrong-b-slice-code wrong-b-l1-count-command \
  omit-b-l1-reference-messages ignore-reference-list-position \
  omit-lt-reference-message-flag omit-b-l1-slice-register; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_b_dpb.c" \
    "${tmp}/rpivid-hevc-b-job-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-hevc-b-job-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-b-job-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265" \
       "${tmp}/rpivid-hevc-b-job-${mutation}.log"; then
    printf 'RPiVid HEVC B job reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "pred-picture-omit-slice-id": (
        "  struct bcm2711_rpivid_command_entry_s entries[32];\n"
        "  uint32_t message = 0u;\n"
        "  int ret;\n"
        "\n"
        "  if (message_count > BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES ||\n"
        "      (message_count != 0u && messages == NULL))\n"
        "    {\n"
        "      return -EINVAL;\n"
        "    }\n"
        "  ret = bcm2711_rpivid_command_append(\n"
        "    command, BCM2711_RPIVID_CMD_REG_SLICECMDS,\n"
        "    message_count | (slice_index << 8));",
        "  struct bcm2711_rpivid_command_entry_s entries[32];\n"
        "  uint32_t message = 0u;\n"
        "  int ret;\n"
        "\n"
        "  if (message_count > BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES ||\n"
        "      (message_count != 0u && messages == NULL))\n"
        "    {\n"
        "      return -EINVAL;\n"
        "    }\n"
        "  ret = bcm2711_rpivid_command_append(\n"
        "    command, BCM2711_RPIVID_CMD_REG_SLICECMDS,\n"
        "    message_count);",
    ),
    "pred-picture-ignore-dpb-consistency": (
        "      else if (!rpivid_pred_dpb_picture_matches(&first, &current))",
        "      else if (false && rpivid_pred_dpb_picture_matches(&first, &current))",
    ),
    "pred-picture-accept-entry-mismatch": (
        "          if (packets[index].slice->num_entry_point_offsets !=\n"
        "                states[index].row_count - 1u &&",
        "          if (packets[index].slice->num_entry_point_offsets >\n"
        "                states[index].row_count - 1u &&",
    ),
    "pred-picture-wrong-wpp-begintile": (
        "      rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,\n"
        "                     end_x | (state->start_row << 16));",
        "      rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,\n"
        "                     (end_x + 1u) | (state->start_row << 16));",
    ),
    "pred-picture-ignore-nal-type": (
        "      if (index != 0u &&\n"
        "          slice->nal_unit_type != packets[0].slice->nal_unit_type)",
        "      if (false)",
    ),
    "pred-picture-dependency-without-pps": (
        "      if (index == 0u || !pps->dependent_slice_segments_enabled)",
        "      if (index == 0u)",
    ),
    "pred-picture-reset-inherited-count": (
        "          inherited_messages = messages;\n"
        "          independent_tiles++;",
        "          inherited_messages = 0u;\n"
        "          independent_tiles++;",
    ),
    "pred-picture-dependent-add-begintileend": (
        "  if (!state->dependent)\n"
        "    {\n"
        "      rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,\n"
        "                     end_x | (state->start_row << 16));\n"
        "    }",
        "  if (true)\n"
        "    {\n"
        "      rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,\n"
        "                     end_x | (state->start_row << 16));\n"
        "    }",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in pred-picture-omit-slice-id \
  pred-picture-ignore-dpb-consistency pred-picture-accept-entry-mismatch \
  pred-picture-wrong-wpp-begintile pred-picture-ignore-nal-type \
  pred-picture-dependency-without-pps pred-picture-reset-inherited-count \
  pred-picture-dependent-add-begintileend; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_pred_picture.c" \
    "${tmp}/rpivid-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_pred_wpp_slices_256x256.h265" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid HEVC prediction picture reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_phase2.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
old = ("           (slice->slice_type == 0u || slice->slice_type == 1u ||\n"
       "            slice->slice_type == 2u) &&\n")
new = ("           (slice->slice_type == 1u ||\n"
       "            slice->slice_type == 2u) &&\n")
assert source.count(old) == 1
(out / "rpivid-phase2-b-reject.c").write_text(source.replace(old, new, 1))
PY
"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_b_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${tmp}/rpivid-phase2-b-reject.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-phase2-b-reject"
if ! expect_assert_failure "${tmp}/rpivid-phase2-b-reject" \
     "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265" \
     "${tmp}/rpivid-phase2-b-reject.log"; then
  printf 'RPiVid phase-2 B acceptance was not required.\n' >&2
  exit 1
fi

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "wrong-p-command-count": (
        "  return 57u + messages + extra +\n"
        "         (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);",
        "  return 58u + messages + extra +\n"
        "         (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);",
    ),
    "wrong-p-slice-type-message": (
        "  command_slice = (uint16_t)(bipred ? 3u : 2u) |",
        "  command_slice = (uint16_t)(bipred ? 3u : 1u) |",
    ),
    "omit-no-backward-message": (
        "                  (uint16_t)(dpb->no_backward_prediction << 10) |",
        "                  (uint16_t)(0u << 10) |",
    ),
    "omit-weighted-reference-flag": (
        "(uint16_t)(weighted ? UINT16_C(3 << 5) :",
        "(uint16_t)(false ? UINT16_C(3 << 5) :",
    ),
    "wrong-p-luma-weight": (
        "          int32_t luma_weight = (INT32_C(1) << luma_denom) +",
        "          int32_t luma_weight = (INT32_C(1) << (luma_denom - 1u)) +",
    ),
    "wrong-p-slice-register": (
        "  slice_base =\n"
        "    ((5u - slice->five_minus_max_num_merge_cand) << 0) |\n"
        "    (((uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u) << 4) |\n"
        "    (slice_type == 0u ?\n"
        "      (((uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u) << 8) |\n"
        "      ((uint32_t)slice->mvd_l1_zero_flag << 16) : 0u) |\n"
        "    (slice_type << 12) | ((uint32_t)slice->sao_luma << 14) |\n"
        "    ((uint32_t)slice->sao_chroma << 15);",
        "  slice_base =\n"
        "    ((5u - slice->five_minus_max_num_merge_cand) << 0) |\n"
        "    (((uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u) << 4) |\n"
        "    (slice_type == 0u ?\n"
        "      (((uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u) << 8) |\n"
        "      ((uint32_t)slice->mvd_l1_zero_flag << 16) : 0u) |\n"
        "    (2u << 12) | ((uint32_t)slice->sao_luma << 14) |\n"
        "    ((uint32_t)slice->sao_chroma << 15);",
    ),
    "pred-tile-ignore-extra-count": (
        "      extra = 8u * (tiles - 1u);",
        "      extra = 0u;",
    ),
    "pred-tile-wrong-following-slice": (
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,\n"
        "                     rpivid_idr_tile_slice_const(\n"
        "                       sps, frame, slice_base, end_x, end_y));",
        "      (void)slice_base;\n"
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,\n"
        "                     rpivid_idr_tile_slice_const(\n"
        "                       sps, frame, frame->slice_const, end_x, end_y));",
    ),
    "pred-wpp-omit-width-pause": (
        "      if (frame->ctb_width > 2u)",
        "      if (false)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-hevc-p-job-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in wrong-p-command-count wrong-p-slice-type-message \
  omit-no-backward-message omit-weighted-reference-flag wrong-p-luma-weight \
  wrong-p-slice-register pred-tile-ignore-extra-count \
  pred-tile-wrong-following-slice pred-wpp-omit-width-pause; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_p_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${tmp}/rpivid-hevc-p-job-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-hevc-p-job-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-p-job-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_two_frame_black_64x64.h265" \
       "${tmp}/rpivid-hevc-p-job-${mutation}.log"; then
    printf 'RPiVid HEVC P job reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_phase2.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "alias-reference-base": (
        "          reference_address = references->reference[reference].address;",
        "          reference_address = output->address;",
    ),
    "omit-full-poc": (
        "                    references == NULL ? 0u :\n"
        "                    (uint32_t)references->current_poc);",
        "                    0u);",
    ),
    "ignore-collocated-base": (
        "  if (collocated_aux != 0)",
        "  if (false)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-phase2-ref-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in alias-reference-base omit-full-poc ignore-collocated-base; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_p_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${tmp}/rpivid-phase2-ref-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-phase2-ref-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-phase2-ref-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_two_frame_black_64x64.h265" \
       "${tmp}/rpivid-phase2-ref-${mutation}.log"; then
    printf 'RPiVid phase-2 reference reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-job"
"${tmp}/rpivid-hevc-job"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_wpp_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-wpp"
"${tmp}/rpivid-hevc-wpp" \
  "${root}/tests/media/fixtures/rpivid_x265_wpp_idr_256x256.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_multislice_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-multislice"
"${tmp}/rpivid-hevc-multislice" \
  "${root}/tests/media/fixtures/rpivid_x265_slices_wpp_idr_256x256.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_dependent_wpp_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-dependent-wpp"
"${tmp}/rpivid-hevc-dependent-wpp" \
  "${root}/tests/media/fixtures/rpivid_kvazaar_wpp_slices_idr_256x256.h265"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_tile_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-tile"
"${tmp}/rpivid-hevc-tile" \
  "${root}/tests/media/fixtures/rpivid_kvazaar_tiles_idr_512x256.h265"

"${cc}" "${common[@]}" \
  "${root}/tests/media/test_bcm2711_rpivid_hevc_tile_multislice_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-tile-multislice"
"${tmp}/rpivid-hevc-tile-multislice" \
  "${root}/tests/media/fixtures/rpivid_kvazaar_tile_slices_idr_512x256.h265"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-phase2"
"${tmp}/rpivid-phase2"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_buffers.c" \
  "${root}/drivers/media/bcm2711_rpivid_buffers.c" \
  -o "${tmp}/rpivid-buffers"
"${tmp}/rpivid-buffers"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_job_runner.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job_runner.c" \
  "${root}/drivers/media/bcm2711_rpivid_buffers.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-job-runner"
"${tmp}/rpivid-job-runner"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_stream.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
  "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
  "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
  "${root}/drivers/media/bcm2711_rpivid_command.c" \
  -o "${tmp}/rpivid-hevc-stream"
"${tmp}/rpivid-hevc-stream" \
  "${root}/tests/media/fixtures/rpivid_x265_idr_64x64.h265"

"${cc}" "${common[@]}" "${root}/tests/media/test_raspi4b_rpivid.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid.c" \
  "${root}/drivers/media/bcm2711_rpivid.c" \
  -o "${tmp}/rpivid-board"
"${tmp}/rpivid-board"

python3 - "${root}/drivers/media/bcm2711_rpivid.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-all-ones-version": (
        "if (local.version == UINT32_MAX)",
        "if (false)",
    ),
    "drop-active2-status": (
        "(local.ictrl & RPIVID_ICTRL_ACTIVE2_STS) != 0;",
        "false;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-all-ones-version drop-active2-status; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid.c" \
    "${tmp}/rpivid-${mutation}.c" -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_irq.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "omit-mask-before-gic": (
        "  ret = rpivid_irq_quiesce(session);\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = rpivid_irq_enable_active(session);\n"
        "    }",
        "  ret = rpivid_irq_enable_active(session);",
    ),
    "omit-clear-on-handler": (
        "  ret = rpivid_irq_write(session, value & ~RPIVID_ICTRL_RESERVED_ZERO);",
        "  ret = 0;",
    ),
    "clear-preserved-config": (
        "value & ~RPIVID_ICTRL_RESERVED_ZERO);",
        "value & UINT32_C(0x22000077));",
    ),
    "omit-disable-before-clear": (
        "  ret = session->ops->disable(session->context, session->irq);\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = rpivid_irq_quiesce(session);\n"
        "    }",
        "  ret = rpivid_irq_quiesce(session);",
    ),
    "ignore-spurious": (
        "  if (observed == 0)",
        "  if (false)",
    ),
    "skip-gic-enable": (
        "      ret = session->ops->enable(session->context, session->irq);",
        "      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-irq-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in omit-mask-before-gic omit-clear-on-handler \
  clear-preserved-config omit-disable-before-clear ignore-spurious \
  skip-gic-enable; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_irq.c" \
    "${tmp}/rpivid-irq-${mutation}.c" -o "${tmp}/rpivid-irq-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-irq-${mutation}" \
       "${tmp}/rpivid-irq-${mutation}.log"; then
    printf 'RPiVid IRQ reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_command.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "swap-command-words": (
        "  rpivid_command_store_word(session->buffer + entry, offset);\n"
        "  rpivid_command_store_word(session->buffer + entry + 4u, value);",
        "  rpivid_command_store_word(session->buffer + entry, value);\n"
        "  rpivid_command_store_word(session->buffer + entry + 4u, offset);",
    ),
    "allow-start-register": (
        "    case BCM2711_RPIVID_CMD_REG_TRANSFER:\n"
        "      return true;",
        "    case BCM2711_RPIVID_CMD_REG_TRANSFER:\n"
        "    case UINT32_C(0x006c):\n"
        "      return true;",
    ),
    "double-count-on-append": (
        "  session->count++;",
        "  session->count += 2;",
    ),
    "omit-tail-zero": (
        "      memset(session->buffer + used, 0, padded - used);",
        "      (void)padded;",
    ),
    "skip-cache-clean": (
        "  ret = session->ops->flush(session->context, session->buffer, padded);",
        "  (void)padded;\n  ret = 0;",
    ),
    "accept-empty-seal": (
        "  if (session->count == 0)",
        "  if (false)",
    ),
    "retain-sealed-on-reset": (
        "  session->sealed = false;",
        "  session->sealed = true;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-command-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in swap-command-words allow-start-register double-count-on-append \
  omit-tail-zero skip-cache-clean accept-empty-seal retain-sealed-on-reset; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_command.c" \
    "${tmp}/rpivid-command-${mutation}.c" -o "${tmp}/rpivid-command-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-command-${mutation}" \
       "${tmp}/rpivid-command-${mutation}.log"; then
    printf 'RPiVid command reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_phase1.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-overlap": (
        "  return first_address < second_address + second_size &&\n"
        "         second_address < first_address + first_size;",
        "  return first_address < second_address + second_size &&\n"
        "         first_size != 0;",
    ),
    "skip-irq-generation": (
        "  if (irq->active1_dispatches == session->active1_base)",
        "  if (false)",
    ),
    "accept-cfnum-mismatch": (
        "  if (cfnum != session->expected_count)",
        "  if (false)",
    ),
    "unsafe-final-write-failure": (
        "  session->busy = true;\n"
        "  ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_CFBASE,",
        "  session->busy = false;\n"
        "  ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_CFBASE,",
    ),
    "omit-final-start-write": (
        "  ret = rpivid_phase1_write(session, BCM2711_RPIVID_PHASE1_CFBASE,\n"
        "                            plan.cmd_base);",
        "  ret = 0;",
    ),
    "ignore-overflow-status": (
        "  if ((status & (BCM2711_RPIVID_PHASE1_PU_EXHAUSTED |\n"
        "                 BCM2711_RPIVID_PHASE1_COEFF_EXHAUSTED)) != 0)",
        "  if (false)",
    ),
    "omit-stride-encoding": (
        "  local.pu_stride = (uint32_t)(pu_stride >> 6);",
        "  local.pu_stride = (uint32_t)pu_stride;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-phase1-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-overlap skip-irq-generation accept-cfnum-mismatch \
  unsafe-final-write-failure omit-final-start-write ignore-overflow-status \
  omit-stride-encoding; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    "${tmp}/rpivid-phase1-${mutation}.c" \
    -o "${tmp}/rpivid-phase1-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-phase1-${mutation}" \
       "${tmp}/rpivid-phase1-${mutation}.log"; then
    printf 'RPiVid phase1 reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "ignore-cabac-init": (
        "  else if (request->cabac_init_flag)",
        "  else if (false)",
    ),
    "wrong-negative-fold": (
        "      pre = -pre - 1;",
        "      pre = -pre;",
    ),
    "wrong-upper-clip-value": (
        "      pre = 124 + (pre & 1);",
        "      pre = 125;",
    ),
    "wrong-probability-offset": (
        "      entries[index].offset = BCM2711_RPIVID_CMD_PROB_FIRST + index * 4u;",
        "      entries[index].offset = BCM2711_RPIVID_CMD_PROB_FIRST + index * 8u;",
    ),
    "accept-invalid-qp": (
        "  if (request->slice_qp > 51)",
        "  if (false)",
    ),
    "omit-backup-value": (
        "  entries[BCM2711_RPIVID_HEVC_PROB_WORDS].value =\n"
        "    BCM2711_RPIVID_HEVC_PROB_BACKUP;",
        "  entries[BCM2711_RPIVID_HEVC_PROB_WORDS].value = 0;",
    ),
    "publish-before-append": (
        "  ret = bcm2711_rpivid_command_append_batch(command, entries,\n"
        "                                             BCM2711_RPIVID_HEVC_PROB_COMMANDS);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;\n"
        "    }\n"
        "  if (snapshot != NULL)\n"
        "    {\n"
        "      *snapshot = local;\n"
        "    }",
        "  if (snapshot != NULL)\n"
        "    {\n"
        "      *snapshot = local;\n"
        "    }\n"
        "  ret = bcm2711_rpivid_command_append_batch(command, entries,\n"
        "                                             BCM2711_RPIVID_HEVC_PROB_COMMANDS);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;\n"
        "    }",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-prob-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in ignore-cabac-init wrong-negative-fold wrong-upper-clip-value \
  wrong-probability-offset accept-invalid-qp omit-backup-value \
  publish-before-append; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    "${tmp}/rpivid-hevc-prob-${mutation}.c" \
    -o "${tmp}/rpivid-hevc-prob-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-prob-${mutation}" \
       "${tmp}/rpivid-hevc-prob-${mutation}.log"; then
    printf 'RPiVid HEVC probability reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "wrong-bfbase-shift": (
        "  local.bfbase = (uint32_t)(address >> 6);",
        "  local.bfbase = (uint32_t)(address >> 7);",
    ),
    "wrong-bfnum": (
        "  local.bfnum = (uint32_t)length;",
        "  local.bfnum = (uint32_t)(length + 1u);",
    ),
    "omit-stop-control": (
        "  local.bfcontrol_stop = offset | BCM2711_RPIVID_BITSTREAM_STOP;",
        "  local.bfcontrol_stop = offset;",
    ),
    "wrong-emulation-bit": (
        "              BCM2711_RPIVID_BITSTREAM_USE_EMU : 0u);",
        "              BCM2711_RPIVID_BITSTREAM_STOP : 0u);",
    ),
    "omit-source-byte-offset": (
        "      address = request->dma_address + request->byte_offset;",
        "      address = request->dma_address;",
    ),
    "copy-from-source-base": (
        "             request->data + request->byte_offset, length);",
        "             request->data, length);",
    ),
    "skip-bounce-cache-clean": (
        "      ret = command->ops->flush(command->context, bounce->buffer + bounce->used,\n"
        "                                padded);",
        "      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-bitstream-{name}.c").write_text(
        source.replace(old, new, 1))
PY
for mutation in wrong-bfbase-shift wrong-bfnum omit-stop-control \
  wrong-emulation-bit omit-source-byte-offset copy-from-source-base \
  skip-bounce-cache-clean; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    "${tmp}/rpivid-hevc-bitstream-${mutation}.c" \
    -o "${tmp}/rpivid-hevc-bitstream-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-bitstream-${mutation}" \
       "${tmp}/rpivid-hevc-bitstream-${mutation}.log"; then
    printf 'RPiVid HEVC bitstream reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "ignore-emulation-prevention": (
        "      if (reader->zero_run >= 2 && value == 3u)",
        "      if (false)",
    ),
    "wrong-ue-suffix": (
        "  result = ((UINT64_C(1) << leading) - 1u) + suffix;",
        "  result = ((UINT64_C(1) << leading) - 1u) - suffix;",
    ),
    "swap-profile-reserved-counts": (
        "      reserved = rpivid_sps_profile_has_14bit(*profile_idc) ? 33u : 34u;",
        "      reserved = rpivid_sps_profile_has_14bit(*profile_idc) ? 34u : 33u;",
    ),
    "skip-profile-reserved-check": (
        "      ret = rpivid_sps_zero_bits(reader, reserved);",
        "      (void)flags;\n      (void)reserved;\n      ret = 0;",
    ),
    "wrong-ctb-log-size": (
        "      uint32_t total = sps->log2_min_luma_coding_block_size_minus3 + 3u + ue;",
        "      uint32_t total = sps->log2_min_luma_coding_block_size_minus3 + 2u + ue;",
    ),
    "ignore-rps-prediction": (
        "      ret = rpivid_sps_bit(reader, &predicted);",
        "      ret = rpivid_sps_bit(reader, &predicted);\n"
        "      predicted = false;",
    ),
    "wrong-rps-prediction-sign": (
        "  delta_rps = delta_sign ? -(int32_t)(ue + 1u) : (int32_t)(ue + 1u);",
        "  delta_rps = (int32_t)(ue + 1u);",
    ),
    "omit-rps-prediction-frame": (
        "  if (delta_rps < 0 && include[source_count])",
        "  if (false && include[source_count])",
    ),
    "ignore-rps-use-delta": (
        "      if (ret == 0 && !used[index])\n"
        "        {\n"
        "          ret = rpivid_sps_bit(reader, &include[index]);\n"
        "        }",
        "      if (false)\n"
        "        {\n"
        "          ret = rpivid_sps_bit(reader, &include[index]);\n"
        "        }",
    ),
    "accept-too-many-lt-sps": (
        "      if (ret == 0 && ue > BCM2711_RPIVID_HEVC_MAX_LT_REFS)",
        "      if (false)",
    ),
    "wrong-lt-sps-poc-width": (
        "          ret = rpivid_sps_bits(&reader,\n"
        "                                sps->log2_max_pic_order_cnt_lsb, &value);",
        "          ret = rpivid_sps_bits(&reader,\n"
        "                                sps->log2_max_pic_order_cnt_lsb + 1u, &value);",
    ),
    "ignore-lt-sps-used-flag": (
        "              ret = rpivid_sps_bit(\n"
        "                &reader, &sps->used_by_curr_pic_lt_sps_flag[index]);",
        "              sps->used_by_curr_pic_lt_sps_flag[index] = true;\n"
        "              ret = 0;",
    ),
    "wrong-scaling-explicit-start": (
        "              int32_t next = 8;",
        "              int32_t next = 4;",
    ),
    "wrong-rps-negative-poc": (
        "      poc -= (int32_t)ue + 1;",
        "      poc -= (int32_t)ue;",
    ),
    "wrong-rps-positive-poc": (
        "      poc += (int32_t)ue + 1;",
        "      poc += (int32_t)ue;",
    ),
    "ignore-trailing-bits": (
        "  return rpivid_sps_trailing_bits(&reader);",
        "  (void)rpivid_sps_trailing_bits(&reader);\n  return 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-sps-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in ignore-emulation-prevention wrong-ue-suffix \
  swap-profile-reserved-counts skip-profile-reserved-check wrong-ctb-log-size \
  ignore-rps-prediction wrong-rps-prediction-sign \
  omit-rps-prediction-frame ignore-rps-use-delta accept-too-many-lt-sps \
  wrong-lt-sps-poc-width ignore-lt-sps-used-flag \
  wrong-scaling-explicit-start wrong-rps-negative-poc \
  wrong-rps-positive-poc ignore-trailing-bits; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_sps.c" \
    "${tmp}/rpivid-hevc-sps-${mutation}.c" \
    -o "${tmp}/rpivid-hevc-sps-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-sps-${mutation}" \
       "${tmp}/rpivid-hevc-sps-${mutation}.log"; then
    printf 'RPiVid HEVC SPS reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "ignore-vui-aspect": (
        "  if (ret == 0 && sps->aspect_ratio_info_present)",
        "  if (false)",
    ),
    "ignore-vui-timing": (
        "  if (ret == 0 && sps->timing_info_present)",
        "  if (false)",
    ),
    "skip-vui-parameters": (
        "      ret = rpivid_sps_vui_parameters(&reader,\n"
        "                                      sps->max_sub_layers_minus1, sps);",
        "      if (false)\n"
        "        {\n"
        "          (void)rpivid_sps_vui_parameters(&reader,\n"
        "                                          sps->max_sub_layers_minus1, sps);\n"
        "        }\n"
        "      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-vui-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in ignore-vui-aspect ignore-vui-timing skip-vui-parameters; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_stream.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${tmp}/rpivid-vui-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-vui-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-vui-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_idr_64x64.h265" \
       "${tmp}/rpivid-vui-${mutation}.log"; then
    printf 'RPiVid VUI reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "parse-tiles-when-disabled": (
        "  if (!pps->tiles_enabled)",
        "  if (false)",
    ),
    "wrong-signed-exp-golomb": (
        "      *value = (int32_t)((code + 1u) / 2u);",
        "      *value = (int32_t)(code / 2u);",
    ),
    "accept-sps-mismatch": (
        "  if (ue != sps->sps_id)",
        "  if (false)",
    ),
    "wrong-qp-lower-bound": (
        "                   se < -(26 + 6 * (int32_t)sps->bit_depth_luma_minus8)))",
        "                   se < -(27 + 6 * (int32_t)sps->bit_depth_luma_minus8)))",
    ),
    "accept-zero-last-tile": (
        "          if (ue + 1u >= remaining)\n"
        "            {\n"
        "              return -EINVAL;\n"
        "            }\n"
        "          pps->tile_column_width[index]",
        "          if (ue + 1u > remaining)\n"
        "            {\n"
        "              return -EINVAL;\n"
        "            }\n"
        "          pps->tile_column_width[index]",
    ),
    "accept-scaling-list": (
        "  if (ret == 0 && pps->scaling_list_data_present)",
        "  if (false)",
    ),
    "ignore-trailing-bits": (
        "  return rpivid_pps_trailing_bits(&reader);",
        "  (void)rpivid_pps_trailing_bits(&reader);\n  return 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-pps-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in parse-tiles-when-disabled wrong-signed-exp-golomb \
  accept-sps-mismatch wrong-qp-lower-bound accept-zero-last-tile \
  accept-scaling-list ignore-trailing-bits; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_pps.c" \
    "${tmp}/rpivid-hevc-pps-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    -o "${tmp}/rpivid-hevc-pps-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-pps-${mutation}" \
       "${tmp}/rpivid-hevc-pps-${mutation}.log"; then
    printf 'RPiVid HEVC PPS reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "ignore-sao-chroma": (
        "      if (ret == 0 && sps->chroma_format_idc != 0)",
        "      if (false)",
    ),
    "accept-pps-mismatch": (
        "  if (ue != pps->pps_id)",
        "  if (false)",
    ),
    "wrong-slice-se": (
        "  decoded = (code & 1u) != 0 ? (int64_t)(code / 2u) + 1 :",
        "  decoded = (code & 1u) != 0 ? (int64_t)(code / 2u) :",
    ),
    "accept-invalid-slice-type": (
        "      if (ue > 2u)",
        "      if (false)",
    ),
    "accept-idr-p-slice": (
        "      if (rpivid_slice_irap(slice->nal_unit_type) && ue != 2u)",
        "      if (false)",
    ),
    "publish-wrong-rps-source": (
        "  slice->short_term_ref_pic_set_sps_flag = from_sps;",
        "  slice->short_term_ref_pic_set_sps_flag = false;",
    ),
    "ignore-slice-rps-prediction": (
        "          ret = rpivid_slice_bit(reader, &predicted);",
        "          ret = rpivid_slice_bit(reader, &predicted);\n"
        "          predicted = false;",
    ),
    "wrong-slice-rps-delta-sign": (
        "  delta_rps = delta_sign ? -(int32_t)(ue + 1u) : (int32_t)(ue + 1u);",
        "  delta_rps = (int32_t)(ue + 1u);",
    ),
    "omit-slice-rps-frame": (
        "  if (delta_rps < 0 && include[source_count])",
        "  if (false && include[source_count])",
    ),
    "ignore-slice-rps-use-delta": (
        "      if (ret == 0 && !used[index])\n"
        "        {\n"
        "          ret = rpivid_slice_bit(reader, &include[index]);\n"
        "        }",
        "      if (false)\n"
        "        {\n"
        "          ret = rpivid_slice_bit(reader, &include[index]);\n"
        "        }",
    ),
    "accept-bad-slice-rps-reference": (
        "          if (ret == 0 && ue >= sps->num_short_term_ref_pic_sets)",
        "          if (false)",
    ),
    "accept-p-ref-overdraft": (
        "          if (used_refs == 0 || l0_minus1 + 1u > used_refs ||\n"
        "              (bipred && l1_minus1 + 1u > used_refs))",
        "          if (false)",
    ),
    "accept-bad-collocated-ref": (
        "                  if (ret == 0 && ue > selected_minus1)",
        "                  if (false)",
    ),
    "ignore-weighted-table": (
        "          if ((!bipred && pps->weighted_pred) ||\n"
        "              (bipred && pps->weighted_bipred))",
        "          if (false)",
    ),
    "accept-bad-merge-candidate": (
        "          if (ret == 0 && ue > 4u)",
        "          if (false)",
    ),
    "omit-b-l1-active-override": (
        "              if (ret == 0 && bipred)\n"
        "                {\n"
        "                  ret = rpivid_slice_ue(&reader, &ue);",
        "              if (false)\n"
        "                {\n"
        "                  ret = rpivid_slice_ue(&reader, &ue);",
    ),
    "omit-b-mvd-l1-zero": (
        "          if (bipred)\n"
        "            {\n"
        "              ret = rpivid_slice_bit(&reader, &slice->mvd_l1_zero_flag);",
        "          if (false)\n"
        "            {\n"
        "              ret = rpivid_slice_bit(&reader, &slice->mvd_l1_zero_flag);",
    ),
    "invert-b-collocated-list": (
        "                  ret = rpivid_slice_bit(\n"
        "                    &reader, &slice->collocated_from_l0_flag);",
        "                  ret = rpivid_slice_bit(\n"
        "                    &reader, &bit);\n"
        "                  slice->collocated_from_l0_flag = !bit;",
    ),
    "omit-b-l1-weight-table": (
        "  if (ret < 0 || l1_refs == 0u)",
        "  if (true)",
    ),
    "ignore-b-l1-weight-denom": (
        "  slice->pred_weight_l1.luma_log2_weight_denom = luma_log2;",
        "  slice->pred_weight_l1.luma_log2_weight_denom = 0u;",
    ),
    "wrong-list-modification-width": (
        "              uint32_t entry_bits = rpivid_slice_ceil_log2(used_refs);",
        "              uint32_t entry_bits = rpivid_slice_ceil_log2(used_refs) + 1u;",
    ),
    "omit-p-list-modification-flag": (
        "              ret = rpivid_slice_bit(\n"
        "                &reader, &slice->ref_pic_list_modification_l0_flag);",
        "              ret = rpivid_slice_bit(&reader, &bit);\n"
        "              (void)bit;",
    ),
    "accept-bad-p-list-entry": (
        "                      if (ret == 0 && value >= used_refs)\n"
        "                        {\n"
        "                          ret = -ERANGE;\n"
        "                        }",
        "                      if (false)\n"
        "                        {\n"
        "                          ret = -ERANGE;\n"
        "                        }",
    ),
    "ignore-b-l1-list-modification": (
        "                  if (ret == 0 &&\n"
        "                      slice->ref_pic_list_modification_l1_flag)",
        "                  if (false)",
    ),
    "accept-bad-b-list-entry": (
        "                          if (ret == 0 && value >= used_refs)\n"
        "                            {\n"
        "                              ret = -ERANGE;\n"
        "                            }",
        "                          if (false)\n"
        "                            {\n"
        "                              ret = -ERANGE;\n"
        "                            }",
    ),
    "ignore-slice-long-term-rps": (
        "              ret = rpivid_slice_long_term_rps(&reader, sps, slice);",
        "              if (false)\n"
        "                {\n"
        "                  ret = rpivid_slice_long_term_rps(&reader, sps, slice);\n"
        "                }\n"
        "              ret = 0;",
    ),
    "wrong-lt-msb-cumulative": (
        "          cumulative_cycle += delta_cycle;",
        "          cumulative_cycle = delta_cycle;",
    ),
    "ignore-lt-used-flag": (
        "              ret = rpivid_slice_bit(reader,\n"
        "                                     &entry->used_by_current);",
        "              entry->used_by_current = false;\n"
        "              ret = 0;",
    ),
    "accept-bad-rps-index": (
        "  if (value >= sps->num_short_term_ref_pic_sets)",
        "  if (false)",
    ),
    "accept-oversized-p-weight": (
        "  if (se < INT8_MIN || se > INT8_MAX)",
        "  if (false)",
    ),
    "accept-too-many-entry-points": (
        "      if (ret == 0 && ue > BCM2711_RPIVID_HEVC_MAX_ENTRY_POINTS)",
        "      if (false)",
    ),
    "ignore-alignment-stop": (
        "  if (ret < 0 || !bit)",
        "  if (ret < 0)",
    ),
    "accept-empty-slice-data": (
        "  if (reader.position >= reader.size)",
        "  if (reader.position > reader.size)",
    ),
    "ignore-dependent-flag": (
        "              slice->dependent_slice_segment = true;",
        "              slice->dependent_slice_segment = false;",
    ),
    "accept-zero-slice-address": (
        "      if (value == 0 || value >= ctb_count)",
        "      if (value >= ctb_count)",
    ),
    "accept-overflow-slice-address": (
        "      if (value == 0 || value >= ctb_count)",
        "      if (value == 0)",
    ),
    "wrong-slice-address-width": (
        "          address_bits++;",
        "          address_bits += 2u;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-hevc-slice-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in ignore-sao-chroma accept-pps-mismatch wrong-slice-se \
  accept-invalid-slice-type accept-idr-p-slice publish-wrong-rps-source \
  ignore-slice-rps-prediction wrong-slice-rps-delta-sign \
  omit-slice-rps-frame ignore-slice-rps-use-delta \
  accept-bad-slice-rps-reference \
  accept-p-ref-overdraft accept-bad-collocated-ref ignore-weighted-table \
  accept-bad-merge-candidate ignore-slice-long-term-rps \
  wrong-lt-msb-cumulative ignore-lt-used-flag \
  omit-b-l1-active-override omit-b-mvd-l1-zero invert-b-collocated-list \
  omit-b-l1-weight-table ignore-b-l1-weight-denom \
  wrong-list-modification-width omit-p-list-modification-flag \
  accept-bad-p-list-entry ignore-b-l1-list-modification \
  accept-bad-b-list-entry \
  accept-bad-rps-index accept-oversized-p-weight \
  accept-too-many-entry-points ignore-alignment-stop \
  accept-empty-slice-data ignore-dependent-flag \
  accept-zero-slice-address accept-overflow-slice-address \
  wrong-slice-address-width; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_slice.c" \
    "${tmp}/rpivid-hevc-slice-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    -o "${tmp}/rpivid-hevc-slice-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-slice-${mutation}" \
       "${tmp}/rpivid-hevc-slice-${mutation}.log"; then
    printf 'RPiVid HEVC slice reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "tile-dep-wrong-boundary": (
        "                1u | ((previous % width) << 5) |",
        "                2u | ((previous % width) << 5) |",
    ),
    "tile-dep-load-prob": (
        "  if (!state->dependent)\n"
        "    {\n"
        "      probability.slice_type",
        "  if (true)\n"
        "    {\n"
        "      probability.slice_type",
    ),
    "tile-dep-add-begintileend": (
        "  if (!state->dependent)\n"
        "    {\n"
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,",
        "  if (true)\n"
        "    {\n"
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,",
    ),
    "tile-dep-wrong-control": (
        "                 state->start_x | (state->start_y << 16));",
        "                 start_x | (start_y << 16));",
    ),
    "tile-dep-wrong-count": (
        "          count += 17u;",
        "          count += 59u;",
    ),
    "tile-dep-accept-other-tile": (
        "          if (ret < 0 || tile_index != states[index - 1u].start_tile ||\n"
        "              slice->slice_segment_address <= states[index - 1u].start_address)",
        "          if (ret < 0 ||\n"
        "              slice->slice_segment_address <= states[index - 1u].start_address)",
    ),
    "tile-dep-ignore-pps-flag": (
        "          if (index == 0 || !pps->dependent_slice_segments_enabled)",
        "          if (index == 0 || false)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new))
PY
for mutation in tile-dep-wrong-boundary tile-dep-load-prob \
  tile-dep-add-begintileend tile-dep-wrong-control tile-dep-wrong-count \
  tile-dep-accept-other-tile tile-dep-ignore-pps-flag; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_tile_multislice_stream.c" \
    "${tmp}/rpivid-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_kvazaar_tile_slices_idr_512x256.h265" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid HEVC dependent tile reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "dependent-wrong-prob-transfer": (
        "                                          BCM2711_RPIVID_HEVC_PROB_RELOAD);",
        "                                          BCM2711_RPIVID_HEVC_PROB_BACKUP);",
    ),
    "dependent-wrong-slicestart": (
        "                 state->slicestart);",
        "                 state->start_row << 16);",
    ),
    "dependent-add-begintileend": (
        "  if (!state->dependent)",
        "  if (true)",
    ),
    "dependent-use-full-prob": (
        "  if (!state->dependent || frame->ctb_width == 1u)",
        "  if (true)",
    ),
    "dependent-wrong-count": (
        "      count += states[index].dependent ? (width == 1u ? 58u : 19u) : 59u;",
        "      count += states[index].dependent ? (width == 1u ? 58u : 59u) : 59u;",
    ),
    "dependent-accept-first": (
        "          if (index == 0 || !pps->dependent_slice_segments_enabled)",
        "          if (!pps->dependent_slice_segments_enabled)",
    ),
    "dependent-accept-entry-points": (
        "          if (states[index].row_count != 1u ||\n"
        "              slice->num_entry_point_offsets != 0)",
        "          if (states[index].row_count != 1u)",
    ),
    "dependent-ignore-pps-flag": (
        "          if (index == 0 || !pps->dependent_slice_segments_enabled)",
        "          if (index == 0 || false)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new))
PY
for mutation in dependent-wrong-prob-transfer dependent-wrong-slicestart \
  dependent-add-begintileend dependent-use-full-prob dependent-wrong-count \
  dependent-accept-first dependent-accept-entry-points \
  dependent-ignore-pps-flag; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_dependent_wpp_stream.c" \
    "${tmp}/rpivid-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_kvazaar_wpp_slices_idr_256x256.h265" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid HEVC dependent WPP reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "multi-wrong-slice-id": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS,\n"
        "                 3u | (slice_index << 8));",
        "  (void)slice_index;\n"
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS,\n"
        "                 3u);",
    ),
    "multi-wrong-slicestart": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART,\n"
        "                 state->slicestart);",
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART,\n"
        "                 0u);",
    ),
    "multi-wrong-tileend": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,\n"
        "                 end_x | (state->start_row << 16));",
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,\n"
        "                 end_x);",
    ),
    "multi-wrong-control": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,\n"
        "                 state->start_row << 16);",
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,\n"
        "                 0u);",
    ),
    "multi-accept-nonrow-slice": (
        "      if (slice->first_slice_segment_in_pic ||\n"
        "              address >= ctb_count || (address % width) != 0)",
        "      if (slice->first_slice_segment_in_pic || address >= ctb_count)",
    ),
    "multi-accept-missing-entry-points": (
        "          if (slice->num_entry_point_offsets !=\n"
        "                states[index].row_count - 1u &&",
        "          if (slice->num_entry_point_offsets >\n"
        "                states[index].row_count - 1u &&",
    ),
    "multi-wrong-final-status": (
        "  entry.value = 1u | ((frame->ctb_width - 1u) << 5) |\n"
        "                ((frame->ctb_height - 1u) << 18);",
        "  entry.value = 1u | ((frame->ctb_height - 1u) << 18);",
    ),
    "multi-drop-rollback": (
        "  command->count = original_count;",
        "  (void)original_count;",
    ),
    "multi-wrong-boundary-status": (
        "  entries[count++].value = 1u | (end_x << 5) | (end_row << 18);",
        "  entries[count++].value = 2u | (end_x << 5) | (end_row << 18);",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new))
PY
for mutation in multi-wrong-slice-id multi-wrong-slicestart \
  multi-wrong-tileend multi-wrong-control multi-accept-nonrow-slice \
  multi-accept-missing-entry-points multi-wrong-final-status \
  multi-drop-rollback multi-wrong-boundary-status; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_multislice_stream.c" \
    "${tmp}/rpivid-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_slices_wpp_idr_256x256.h265" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid HEVC multi-slice reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "wrong-sps0-min-cb": (
        "    ((uint32_t)(sps->log2_min_luma_coding_block_size_minus3 + 3u) << 0) |",
        "    ((uint32_t)(sps->log2_min_luma_coding_block_size_minus3 + 2u) << 0) |",
    ),
    "wrong-i-slice-message": (
        "  local.slice_messages[0] = UINT32_C(1) | (UINT32_C(1) << 14);",
        "  local.slice_messages[0] = UINT32_C(2) | (UINT32_C(1) << 14);",
    ),
    "omit-bitdepth-qp-offset": (
        "  local.qp_register = 6u * sps->bit_depth_luma_minus8 + slice_qp;",
        "  local.qp_register = slice_qp;",
    ),
    "wrong-tile-end": (
        "  else\n"
        "    {\n"
        "      local.tile_end = end_x | (end_y << 16);",
        "  else\n"
        "    {\n"
        "      local.tile_end = (end_x + 1u) | (end_y << 16);",
    ),
    "wrong-mode-bottom-bit": (
        "      local.mode = UINT32_C(0x0000ffff) | (UINT32_C(1) << 17) |\n"
        "                   (UINT32_C(1) << 18);",
        "      local.mode = UINT32_C(0x0000ffff) | (UINT32_C(1) << 17);",
    ),
    "wrong-final-status-width": (
        "  local.final_status = UINT32_C(1) |\n"
        "                       ((local.ctb_width - 1u) << 5) |\n"
        "                       ((local.ctb_height - 1u) << 18);",
        "  local.final_status = UINT32_C(1) |\n"
        "                       ((local.ctb_height - 1u) << 18);",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-hevc-job-{name}.c").write_text(source.replace(old, new))
PY
for mutation in wrong-sps0-min-cb wrong-i-slice-message \
  omit-bitdepth-qp-offset wrong-tile-end wrong-mode-bottom-bit \
  wrong-final-status-width; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_job.c" \
    "${tmp}/rpivid-hevc-job-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-hevc-job-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-hevc-job-${mutation}" \
       "${tmp}/rpivid-hevc-job-${mutation}.log"; then
    printf 'RPiVid HEVC IDR job reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "wpp-wrong-pause-mode": (
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,\n"
        "                         UINT32_C(0x30000));",
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,\n"
        "                         UINT32_C(0x50000));",
    ),
    "wpp-wrong-pause-transfer": (
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,\n"
        "                         ((row - 1u) << 18) | UINT32_C(0x25));\n"
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,\n"
        "                         BCM2711_RPIVID_HEVC_PROB_BACKUP);",
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,\n"
        "                         ((row - 1u) << 18) | UINT32_C(0x25));\n"
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,\n"
        "                         BCM2711_RPIVID_HEVC_PROB_RELOAD);",
    ),
    "wpp-omit-width-pause": (
        "      if (plan->ctb_width > 2u)\n"
        "        {\n"
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,\n"
        "                         ((row - 1u) << 18) | UINT32_C(0x25));",
        "      if (false)\n"
        "        {\n"
        "          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,\n"
        "                         ((row - 1u) << 18) | UINT32_C(0x25));",
    ),
    "wpp-omit-row-shift": (
        "                     end_x | (row << 16));",
        "                     end_x);",
    ),
    "wpp-wrong-row-mode": (
        "                     1u | (UINT32_C(1) << 17) |",
        "                     3u | (UINT32_C(1) << 17) |",
    ),
    "wpp-omit-final-pause": (
        "  if (plan->ctb_width > 2u)\n"
        "    {\n"
        "      index = 0;\n"
        "      row = plan->ctb_height - 1u;",
        "  if (false)\n"
        "    {\n"
        "      index = 0;\n"
        "      row = plan->ctb_height - 1u;",
    ),
    "wpp-accept-missing-entry-points": (
        "      if (slice->num_entry_point_offsets != local.ctb_height - 1u)",
        "      if (slice->num_entry_point_offsets > local.ctb_height - 1u)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in wpp-wrong-pause-mode wpp-wrong-pause-transfer \
  wpp-omit-width-pause wpp-omit-row-shift wpp-wrong-row-mode \
  wpp-omit-final-pause wpp-accept-missing-entry-points; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_wpp_stream.c" \
    "${tmp}/rpivid-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_wpp_idr_256x256.h265" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid HEVC WPP reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "tile-wrong-prob-transfer": (
        "                     BCM2711_RPIVID_HEVC_PROB_RELOAD);\n"
        "      tile_x++;",
        "                     BCM2711_RPIVID_HEVC_PROB_BACKUP);\n"
        "      tile_x++;",
    ),
    "tile-wrong-status-end": (
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,\n"
        "                     (end_x << 5) | (end_y << 18) | 2u);",
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,\n"
        "                     (start_x << 5) | (start_y << 18) | 2u);",
    ),
    "tile-wrong-tilestart": (
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART,\n"
        "                     start_x | (start_y << 16));",
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART,\n"
        "                     0u);",
    ),
    "tile-wrong-tileend": (
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,\n"
        "                     end_x | (end_y << 16));",
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,\n"
        "                     start_x | (end_y << 16));",
    ),
    "tile-wrong-bottom-mode": (
        "                     ((end_y == plan->ctb_height - 1u ?\n"
        "                       UINT32_C(1) : 0u) << 18));",
        "                     ((end_y == plan->ctb_height - 1u ?\n"
        "                       UINT32_C(0) : 0u) << 18));",
    ),
    "tile-ignore-partial-slice": (
        "  return slice_base | (width_value << 17) | (height_value << 24);",
        "  (void)width_value;\n"
        "  (void)height_value;\n"
        "  (void)end_x;\n"
        "  (void)end_y;\n"
        "  return slice_base | (ctb_size << 17) | (ctb_size << 24);",
    ),
    "tile-accept-missing-entry-points": (
        "      if (slice->num_entry_point_offsets != tiles - 1u)",
        "      if (slice->num_entry_point_offsets > tiles - 1u)",
    ),
    "tile-wrong-control": (
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,\n"
        "                     start_x | (start_y << 16));",
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,\n"
        "                     0u);",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in tile-wrong-prob-transfer tile-wrong-status-end \
  tile-wrong-tilestart tile-wrong-tileend tile-wrong-bottom-mode \
  tile-ignore-partial-slice tile-accept-missing-entry-points \
  tile-wrong-control; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_tile_stream.c" \
    "${tmp}/rpivid-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_kvazaar_tiles_idr_512x256.h265" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid HEVC tile reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "tile-picture-wrong-slice-id": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS,\n"
        "                 3u | (slice_index << 8));",
        "  (void)slice_index;\n"
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS,\n"
        "                 3u);",
    ),
    "tile-picture-wrong-tilestart": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART,\n"
        "                 start_x | (start_y << 16));",
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART,\n"
        "                 0u);",
    ),
    "tile-picture-wrong-begintileend": (
        "  if (!state->dependent)\n"
        "    {\n"
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,\n"
        "                     end_x | (end_y << 16));\n"
        "    }",
        "  if (!state->dependent)\n"
        "    {\n"
        "      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,\n"
        "                     start_x | (start_y << 16));\n"
        "    }",
    ),
    "tile-picture-wrong-boundary-status": (
        "  entry.value = 1u | (end_x << 5) | (end_y << 18);",
        "  entry.value = 2u | (end_x << 5) | (end_y << 18);",
    ),
    "tile-picture-wrong-step-status": (
        "                 (end_x << 5) | (end_y << 18) | 2u);",
        "                 (end_x << 5) | (end_y << 18) | 1u);",
    ),
    "tile-picture-wrong-step-transfer": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,\n"
        "                 BCM2711_RPIVID_HEVC_PROB_RELOAD);",
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,\n"
        "                 BCM2711_RPIVID_HEVC_PROB_BACKUP);",
    ),
    "tile-picture-wrong-step-control": (
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,\n"
        "                 start_x | (start_y << 16));",
        "  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,\n"
        "                 0u);",
    ),
    "tile-picture-reject-same-tile": (
        "               (tile_index < states[index - 1u].start_tile ||",
        "               (tile_index <= states[index - 1u].start_tile ||",
    ),
    "tile-picture-accept-missing-entry-points": (
        "      if (slice->num_entry_point_offsets != states[index].tile_count - 1u)",
        "      if (slice->num_entry_point_offsets > states[index].tile_count - 1u)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new))
PY
for mutation in tile-picture-wrong-slice-id tile-picture-wrong-tilestart \
  tile-picture-wrong-begintileend tile-picture-wrong-boundary-status \
  tile-picture-wrong-step-status tile-picture-wrong-step-transfer \
  tile-picture-wrong-step-control tile-picture-reject-same-tile \
  tile-picture-accept-missing-entry-points; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_tile_multislice_stream.c" \
    "${tmp}/rpivid-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_kvazaar_tile_slices_idr_512x256.h265" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid HEVC tile multi-slice reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_phase2.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "wrong-config2-mvp-bit": (
        "            ((uint32_t)sps->temporal_mvp_enabled << 15) |",
        "            ((uint32_t)sps->temporal_mvp_enabled << 16) |",
    ),
    "wrong-chroma-offset": (
        "  chroma_offset = (uint64_t)aligned_height * 128u;",
        "  chroma_offset = (uint64_t)aligned_height * 64u;",
    ),
    "wrong-frame-stride": (
        "  local.frame_stride_encoded = (uint32_t)(frame_stride >> 6);",
        "  local.frame_stride_encoded = (uint32_t)(frame_stride >> 7);",
    ),
    "omit-last-reference-slot": (
        "  for (reference = 0; reference < 16; reference++)",
        "  for (reference = 0; reference < 15; reference++)",
    ),
    "wrong-numrows": (
        "  rpivid_phase2_add(&local, NUMROWS, local.num_rows);",
        "  rpivid_phase2_add(&local, NUMROWS, local.num_rows + 1u);",
    ),
    "wrong-aux-size": (
        "      aux_size = aux_stride * (aligned_aux_height >> 4);",
        "      aux_size = aux_stride * (aligned_aux_height >> 6);",
    ),
    "drop-busy-before-final-write": (
        "          session->busy = true;",
        "          session->busy = false;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-phase2-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in wrong-config2-mvp-bit wrong-chroma-offset wrong-frame-stride \
  omit-last-reference-slot wrong-numrows wrong-aux-size \
  drop-busy-before-final-write; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_phase2.c" \
    "${tmp}/rpivid-phase2-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-phase2-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-phase2-${mutation}" \
       "${tmp}/rpivid-phase2-${mutation}.log"; then
    printf 'RPiVid phase2 reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_buffers.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "wrong-allocation-alignment": (
        "  spec->buffer->cpu = workspace->ops->allocate(\n"
        "    workspace->context, BCM2711_RPIVID_COMMAND_ALIGNMENT, spec->size);",
        "  spec->buffer->cpu = workspace->ops->allocate(\n"
        "    workspace->context, 32u, spec->size);",
    ),
    "omit-partial-release": (
        "          bcm2711_rpivid_buffers_release(&local);\n"
        "          return ret;",
        "          return ret;",
    ),
    "omit-buffer-zero": (
        "  memset(spec->buffer->cpu, 0, spec->size);",
        "  (void)spec;",
    ),
    "skip-cache-discard": (
        "  if (spec->discard)",
        "  if (false)",
    ),
    "accept-small-command": (
        "    { &local.command, config->command_size, 512u,",
        "    { &local.command, config->command_size, 64u,",
    ),
    "accept-misaligned-device": (
        "      (address & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0 ||",
        "      false ||",
    ),
    "skip-output-invalidate": (
        "  return workspace->ops->cache_invalidate(workspace->context,\n"
        "                                          workspace->output.cpu,\n"
        "                                          workspace->output.size);",
        "  return 0;",
    ),
    "accept-too-many-surfaces": (
        "  if (output_count > BCM2711_RPIVID_BUFFERS_MAX_OUTPUTS)",
        "  if (false)",
    ),
    "skip-extra-surface-release": (
        "  for (uint32_t slot = 1; slot < workspace->output_count; slot++)",
        "  for (uint32_t slot = 1; slot < 1u; slot++)",
    ),
    "wrong-reference-slot-accessor": (
        "                     &workspace->reference_output[slot - 1u];",
        "                     &workspace->reference_output[slot];",
    ),
    "skip-surface-output-invalidate": (
        "  return workspace->ops->cache_invalidate(workspace->context,\n"
        "                                          output->cpu, output->size);",
        "  return 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-buffers-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in wrong-allocation-alignment omit-partial-release omit-buffer-zero \
  skip-cache-discard accept-small-command accept-misaligned-device \
  skip-output-invalidate accept-too-many-surfaces skip-extra-surface-release \
  wrong-reference-slot-accessor skip-surface-output-invalidate; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_buffers.c" \
    "${tmp}/rpivid-buffers-${mutation}.c" -o "${tmp}/rpivid-buffers-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-buffers-${mutation}" \
       "${tmp}/rpivid-buffers-${mutation}.log"; then
    printf 'RPiVid buffer reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job_runner.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-phase1-state": (
        "  runner->state = BCM2711_RPIVID_JOB_PHASE1;",
        "  runner->state = BCM2711_RPIVID_JOB_PHASE2;",
    ),
    "drop-poll-fault-latch": (
        "          return ret == -EAGAIN ? ret : rpivid_job_fault(runner, ret);",
        "          return ret;",
    ),
    "skip-output-invalidate": (
        "  ret = bcm2711_rpivid_buffers_invalidate_output(runner->buffers);",
        "  ret = 0;",
    ),
    "wrong-done-state": (
        "  runner->state = BCM2711_RPIVID_JOB_DONE;",
        "  runner->state = BCM2711_RPIVID_JOB_PHASE2;",
    ),
    "omit-phase1-finish": (
        "      ret = bcm2711_rpivid_phase1_finish(runner->phase1);",
        "      ret = 0;",
    ),
    "omit-failed-prepare-cleanup": (
        "      rpivid_job_cleanup_builders(runner);\n"
        "      runner->last_error = ret;",
        "      runner->last_error = ret;",
    ),
    "omit-submit-fault-latch": (
        "  if (ret < 0)\n"
        "    {\n"
        "      return rpivid_job_fault(runner, ret);\n"
        "    }\n"
        "  runner->irq = irq;",
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;\n"
        "    }\n"
        "  runner->irq = irq;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-runner-{name}.c").write_text(source.replace(old, new))
PY
for mutation in skip-phase1-state drop-poll-fault-latch skip-output-invalidate \
  wrong-done-state omit-phase1-finish omit-failed-prepare-cleanup \
  omit-submit-fault-latch; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_hevc_job_runner.c" \
    "${tmp}/rpivid-runner-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_buffers.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-runner-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-runner-${mutation}" \
       "${tmp}/rpivid-runner-${mutation}.log"; then
    printf 'RPiVid job runner reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_hevc_job_runner.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "omit-dpb-reference-mask": (
        "  references->valid_mask = runner->dpb_plan.rps_mask;",
        "  references->valid_mask = 0;",
    ),
    "use-legacy-phase2-for-p": (
        "      if (runner->dpb_pending)\n"
        "        {\n"
        "          rpivid_job_dpb_references(runner, &references);",
        "      if (false)\n"
        "        {\n"
        "          rpivid_job_dpb_references(runner, &references);",
    ),
    "invalidate-wrong-output-slot": (
        "      ret = bcm2711_rpivid_buffers_invalidate_surface(\n"
        "        runner->buffers, runner->dpb_plan.current_slot);",
        "      ret = bcm2711_rpivid_buffers_invalidate_surface(\n"
        "        runner->buffers, 0u);",
    ),
    "omit-dpb-commit": (
        "          ret = bcm2711_rpivid_hevc_dpb_commit(\n"
        "            runner->dpb, &runner->dpb_plan);",
        "          ret = 0;",
    ),
    "omit-b-job-route": (
        "  else if (slice->slice_type == 0u)",
        "  else if (false)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-p-runner-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in omit-dpb-reference-mask use-legacy-phase2-for-p \
  invalidate-wrong-output-slot omit-dpb-commit omit-b-job-route; do
  "${cc}" "${common[@]}" \
    "${root}/tests/media/test_bcm2711_rpivid_hevc_p_runner.c" \
    "${tmp}/rpivid-p-runner-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid_buffers.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase1.c" \
    "${root}/drivers/media/bcm2711_rpivid_phase2.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_job.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_dpb.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_bitstream.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_prob.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_slice.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_pps.c" \
    "${root}/drivers/media/bcm2711_rpivid_hevc_sps.c" \
    "${root}/drivers/media/bcm2711_rpivid_command.c" \
    -o "${tmp}/rpivid-p-runner-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-p-runner-${mutation}" \
       "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265" \
       "${root}/tests/media/fixtures/rpivid_x265_b_frame_black_64x64.h265" \
       "${tmp}/rpivid-p-runner-${mutation}.log"; then
    printf 'RPiVid P runner reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_device.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-clock-enable": (
        "      ret = session->ops->clock_set(session->context, true);\n"
        "      if (ret == 0)\n"
        "        {\n"
        "          ret = rpivid_device_read_clock(session, &enabled);\n"
        "        }",
        "      ret = 0;\n"
        "      enabled = true;",
    ),
    "skip-restore-drift": (
        "if (ret == 0 && enabled != session->clock_current_enabled)",
        "if (false)",
    ),
    "drop-owner-on-set-failure": (
        "  if (ret < 0)\n"
        "    {\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->started = true;",
        "  if (ret < 0)\n"
        "    {\n"
        "      session->clock_owned = false;\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->started = true;",
    ),
    "skip-post-read-clock": (
        "      ret = session->ops->read_identity(session->context,\n"
        "                                        &session->hardware);\n"
        "    }\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = rpivid_device_read_clock(session, &enabled);\n"
        "      if (ret == 0 && !enabled)\n"
        "        {\n"
        "          ret = -EUCLEAN;\n"
        "        }\n"
        "    }\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->started = true;",
        "      ret = session->ops->read_identity(session->context,\n"
        "                                        &session->hardware);\n"
        "    }\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->started = true;",
    ),
    "omit-clock-restore": (
        "      ret = session->ops->clock_restore(session->context);",
        "      ret = 0;",
    ),
    "skip-cycle-disable": (
        "      ret = rpivid_device_set_clock(session, false);",
        "      ret = 0;",
    ),
    "skip-cycle-enable": (
        "      ret = rpivid_device_set_clock(session, true);",
        "      ret = 0;",
    ),
    "skip-cycle-identity": (
        "      ret = rpivid_device_set_clock(session, true);\n"
        "    }\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = session->ops->read_identity(session->context,\n"
        "                                        &session->hardware);\n"
        "    }\n"
        "  if (ret == 0)",
        "      ret = rpivid_device_set_clock(session, true);\n"
        "    }\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = 0;\n"
        "    }\n"
        "  if (ret == 0)",
    ),
    "skip-cycle-final-check": (
        "      ret = rpivid_device_read_clock(session, &enabled);\n"
        "      if (ret == 0 && !enabled)\n"
        "        {\n"
        "          ret = -EUCLEAN;\n"
        "        }\n"
        "    }\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  return 0;",
        "      ret = 0;\n"
        "    }\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  return 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-device-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in skip-clock-enable skip-restore-drift drop-owner-on-set-failure \
  skip-post-read-clock omit-clock-restore skip-cycle-disable \
  skip-cycle-enable skip-cycle-identity skip-cycle-final-check; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_device.c" \
    "${tmp}/rpivid-device-${mutation}.c" -o "${tmp}/rpivid-device-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-device-${mutation}" \
       "${tmp}/rpivid-device-${mutation}.log"; then
    printf 'RPiVid device reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-post-clock-check": (
        "ret = rpivid_clock_snapshot(ops, context, &local.clock_enabled_after);",
        "ret = 0;\n  local.clock_enabled_after = true;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-board-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in skip-post-clock-check; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_raspi4b_rpivid.c" \
    "${tmp}/rpivid-board-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid.c" \
    -o "${tmp}/rpivid-board-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-board-${mutation}" \
       "${tmp}/rpivid-board-${mutation}.log"; then
    printf 'RPiVid board reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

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
dtc -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${tmp}/rpivid-fixture.dtb" "${root}/tests/media/rpivid_fixture.dts"

fdt_common=(
  -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g
  -fsanitize=address,undefined -fno-omit-frame-pointer
  -I"${root}/tests/pmu/include" -I"${root}"
  -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}"
)
fdt_support=(
  "${root}/libs/libc/fdt/dt_access.c"
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c"
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" "${libfdt}/fdt_strerror.c"
  "${libfdt}/fdt_empty_tree.c" "${libfdt}/fdt_addresses.c"
  "${libfdt}/fdt_overlay.c" "${libfdt}/fdt_check.c"
)
"${cc}" "${fdt_common[@]}" \
  "${root}/tests/media/test_raspi4b_rpivid_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid_resources.c" \
  "${fdt_support[@]}" -o "${tmp}/rpivid-resources"
args=("${tmp}/rpivid-fixture.dtb")
actual="${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
if [[ -f "${actual}" ]]; then
  args+=("${actual}")
fi
"${tmp}/rpivid-resources" "${args[@]}"

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid_resources.c" \
  "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-disabled-node": (
        "dtb_node_available_recursive(fdt, node) != 1)",
        "dtb_node_available_recursive(fdt, node) < 0)",
    ),
    "ignore-clock-cell": (
        "rpivid_be32(property + 4) != RASPI4B_RPIVID_CLOCK_ID)",
        "rpivid_be32(property + 4) == UINT32_MAX)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-resources-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-disabled-node ignore-clock-cell; do
  "${cc}" "${fdt_common[@]}" \
    "${root}/tests/media/test_raspi4b_rpivid_resources.c" \
    "${tmp}/rpivid-resources-${mutation}.c" "${fdt_support[@]}" \
    -o "${tmp}/rpivid-resources-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-resources-${mutation}" \
       "${args[@]}" "${tmp}/rpivid-resources-${mutation}.log"; then
    printf 'RPiVid resource reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

"${cc}" -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/media" \
  "${root}/tests/media/test_bcm2711_rpivid_dev.c" \
  "${root}/drivers/media/bcm2711_rpivid_dev.c" \
  -o "${tmp}/rpivid-dev"
"${tmp}/rpivid-dev"

printf 'BCM2711 RPiVid HEVC identification, clock/IRQ/command/buffers/phase1/phase2/probability/bitstream/SPS-VUI-PPS-I-P-B-slice/DPB/reorder/P-job/B-job/reference/P-runner/surfaces/IDR-job/WPP/DEPENDENT-WPP/MULTISLICE/TILE/TILE-MULTISLICE/DEPENDENT-TILE/TILE-INNER-START/runner/real-stream and resource host tests passed.\n'
python3 - "$root" "$tmp" <<'PY2'
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
out = Path(sys.argv[2])
source = (root / 'drivers/media/bcm2711_hdmi_cec_dev.c').read_text()
mutations = {
    'ignore-cec-dev-transmit-error': (
        '      ret = dev->ops.transmit(dev->ops.context, message, length, 3u);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          sync_fault(dev);\n'
        '        }',
        '      ret = 0;',
    ),
    'allow-cec-dev-start-with-invalid-address': (
        '        if (address >= BCM2711_HDMI_CEC_ADDR_UNREGISTERED)\n'
        '          {\n'
        '            ret = -EINVAL;\n'
        '          }\n'
        '        else if (dev->started)',
        '        if (false)\n'
        '          {\n'
        '            ret = -EINVAL;\n'
        '          }\n'
        '        else if (dev->started)',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing CEC dev mutation anchor: {name}')
    mutated = out / f'cec-dev-{name}.c'
    binary = out / f'cec-dev-{name}'
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        ['cc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
         '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
         '-I', str(root / 'tests/video/dev_include'),
         '-I', str(root / 'tests/genet/include'),
         '-I', str(root / 'drivers/media'), '-I', str(root),
         str(root / 'tests/media/test_hdmi_cec_dev.c'), str(mutated),
         '-o', str(binary)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'CEC dev mutation compile failed: {name}')
    if subprocess.run([str(binary)], stdout=subprocess.DEVNULL,
                      stderr=subprocess.DEVNULL).returncode == 0:
        raise SystemExit(f'CEC dev mutation not rejected: {name}')
print('HDMI CEC device reverse controls rejected: 2')
PY2
