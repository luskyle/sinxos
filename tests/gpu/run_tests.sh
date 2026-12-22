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
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src"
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

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d.c" \
  "${root}/drivers/gpu/bcm2711_v3d.c" -o "${tmp}/v3d-core"
"${tmp}/v3d-core"

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_reset.c" \
  "${root}/drivers/gpu/bcm2711_v3d_reset.c" -o "${tmp}/v3d-reset"
"${tmp}/v3d-reset"

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_device.c" \
  "${root}/drivers/gpu/bcm2711_v3d_device.c" -o "${tmp}/v3d-device"
"${tmp}/v3d-device"

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_irq.c" \
  "${root}/drivers/gpu/bcm2711_v3d_irq.c" -o "${tmp}/v3d-irq"
"${tmp}/v3d-irq"

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_mmu.c" \
  "${root}/drivers/gpu/bcm2711_v3d_mmu.c" -o "${tmp}/v3d-mmu"
"${tmp}/v3d-mmu"

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_cache.c" \
  "${root}/drivers/gpu/bcm2711_v3d_cache.c" -o "${tmp}/v3d-cache"
"${tmp}/v3d-cache"

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_queue.c" \
  "${root}/drivers/gpu/bcm2711_v3d_queue.c" \
  "${root}/drivers/gpu/bcm2711_v3d_irq.c" \
  "${root}/drivers/gpu/bcm2711_v3d_mmu.c" -o "${tmp}/v3d-queue"
"${tmp}/v3d-queue"

python3 - "${root}/drivers/gpu/bcm2711_v3d_mmu.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "omit-pte-valid": (
        "return V3D_PTE_VALID | (writable ? V3D_PTE_WRITEABLE : 0) |",
        "return (writable ? V3D_PTE_WRITEABLE : 0) |",
    ),
    "ignore-writable": (
        "(writable ? V3D_PTE_WRITEABLE : 0)",
        "(writable || !writable ? 0u : 0u)",
    ),
    "allow-overlap": (
        "if (current != 0)",
        "if (false)",
    ),
    "omit-table-sync": (
        "ret = session->ops->table_sync(session->context);\n"
        "    }\n"
        "  if (ret == 0 && session->active)\n"
        "    {\n"
        "      ret = mmu_flush_common(session);\n"
        "    }\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      for (uint32_t j = 0; j < pages; j++)",
        "ret = 0;\n"
        "    }\n"
        "  if (ret == 0 && session->active)\n"
        "    {\n"
        "      ret = mmu_flush_common(session);\n"
        "    }\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      for (uint32_t j = 0; j < pages; j++)",
    ),
    "omit-tlb-clear": (
        "ret = mmu_write(session, V3D_MMU_CTL, control |\n"
        "                      V3D_MMU_CTL_TLB_CLEAR);",
        "ret = 0;",
    ),
    "omit-restore-table": (
        "ret = mmu_write(session, V3D_MMU_PT_PA_BASE,\n"
        "                      session->original_table);",
        "ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"mmu-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in omit-pte-valid ignore-writable allow-overlap \
  omit-table-sync omit-tlb-clear omit-restore-table; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_mmu.c" \
    "${tmp}/mmu-${mutation}.c" -o "${tmp}/mmu-${mutation}"
  if ! expect_assert_failure "${tmp}/mmu-${mutation}" \
       "${tmp}/mmu-${mutation}.log"; then
    printf 'V3D MMU reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/gpu/bcm2711_v3d_irq.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "clear-unowned-status": (
        "core_owned = core & BCM2711_V3D_CORE_IRQ_OWNED;\n"
        "  hub_owned = hub & BCM2711_V3D_HUB_IRQ_OWNED;",
        "core_owned = core;\n  hub_owned = hub;",
    ),
    "ignore-spurious": (
        "if ((core_owned | hub_owned) == 0)",
        "if (false)",
    ),
    "skip-device-mask-clear": (
        "ret = irq_mask_and_clear(session);\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = irq_unmask_owned(session);",
        "ret = 0;\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = irq_unmask_owned(session);",
    ),
    "skip-core-unmask": (
        "int ret = irq_write(session, session->core_base, V3D_INT_MSK_CLR,\n"
        "                      BCM2711_V3D_CORE_IRQ_OWNED);",
        "int ret = 0;",
    ),
    "omit-gic-disable": (
        "  if (!session->attached)\n"
        "    {\n"
        "      return 0;\n"
        "    }\n"
        "  ret = session->ops->disable(session->context, session->irq);",
        "  if (!session->attached)\n"
        "    {\n"
        "      return 0;\n"
        "    }\n"
        "  ret = 0;",
    ),
    "omit-detach": (
        "  ret = session->ops->detach(session->context, session->irq,\n"
        "                             v3d_irq_handler, session);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return irq_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->attached = false;",
        "  ret = 0;\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return irq_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->attached = false;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"irq-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in clear-unowned-status ignore-spurious \
  skip-device-mask-clear skip-core-unmask omit-gic-disable omit-detach; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_irq.c" \
    "${tmp}/irq-${mutation}.c" -o "${tmp}/irq-${mutation}"
  if ! expect_assert_failure "${tmp}/irq-${mutation}" \
       "${tmp}/irq-${mutation}.log"; then
    printf 'V3D IRQ reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/gpu/bcm2711_v3d_cache.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "omit-l2t-flush": (
        "ret = cache_write(session, V3D_CTL_L2TCACTL,\n"
        "                        V3D_L2TCACTL_L2TFLS |\n"
        "                        (V3D_L2TCACTL_FLM_FLUSH << 1));",
        "ret = 0;",
    ),
    "omit-slice": (
        "ret = cache_write(session, V3D_CTL_SLCACTL, V3D_SLCACTL_ALL);",
        "ret = 0;",
    ),
    "omit-pre-idle": (
        "ret = cache_wait_clear(session, V3D_L2TCACTL_BUSY_MASK);\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = cache_write(session, V3D_CTL_L2TCACTL,",
        "ret = 0;\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = cache_write(session, V3D_CTL_L2TCACTL,",
    ),
    "ignore-read-error": (
        "      if (ret < 0)\n"
        "        {\n"
        "          return cache_fault(session, ret);\n"
        "        }\n"
        "      if ((value & mask) == 0)",
        "      if (ret < 0)\n"
        "        {\n"
        "          continue;\n"
        "        }\n"
        "      if ((value & mask) == 0)",
    ),
    "accept-busy-init": (
        "  if ((value & V3D_L2TCACTL_BUSY_MASK) != 0)\n"
        "    {\n"
        "      return -EBUSY;\n"
        "    }",
        "  if ((value & V3D_L2TCACTL_BUSY_MASK) != 0)\n"
        "    {\n"
        "      return 0;\n"
        "    }",
    ),
    "omit-close-drain": (
        "  if (session->active)\n"
        "    {\n"
        "      ret = cache_wait_clear(session, V3D_L2TCACTL_BUSY_MASK);\n"
        "      if (ret < 0)\n"
        "        {\n"
        "          return ret;\n"
        "        }\n"
        "    }\n"
        "  memset(session, 0, sizeof(*session));",
        "  if (session->active)\n"
        "    {\n"
        "      ret = 0;\n"
        "      if (ret < 0)\n"
        "        {\n"
        "          return ret;\n"
        "        }\n"
        "    }\n"
        "  memset(session, 0, sizeof(*session));",
    ),
    "wrong-clean-mode": (
        "#define V3D_L2TCACTL_FLM_CLEAN    UINT32_C(2)",
        "#define V3D_L2TCACTL_FLM_CLEAN    UINT32_C(0)",
    ),
    "omit-tmuwcf": (
        "ret = cache_write(session, V3D_CTL_L2TCACTL, V3D_L2TCACTL_TMUWCF);",
        "ret = 0;",
    ),
    "omit-clean-wait": (
        "      ret = cache_wait_clear(session, V3D_L2TCACTL_L2TFLS);",
        "      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"cache-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in omit-l2t-flush omit-slice omit-pre-idle ignore-read-error \
  accept-busy-init omit-close-drain wrong-clean-mode omit-tmuwcf \
  omit-clean-wait; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_cache.c" \
    "${tmp}/cache-${mutation}.c" -o "${tmp}/cache-${mutation}"
  if ! expect_assert_failure "${tmp}/cache-${mutation}" \
       "${tmp}/cache-${mutation}.log"; then
    printf 'V3D cache reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/gpu/bcm2711_v3d_queue.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-unmapped-list": (
        "ret = bcm2711_v3d_mmu_lookup(session->mmu, submit->start,\n"
        "                               length + BCM2711_V3D_CLE_READAHEAD_BYTES,\n"
        "                               false);",
        "ret = 0;",
    ),
    "ignore-readahead": (
        "length + BCM2711_V3D_CLE_READAHEAD_BYTES,",
        "length,",
    ),
    "accept-unmapped-qma": (
        "ret = bcm2711_v3d_mmu_lookup(session->mmu, submit->qma,\n"
        "                               submit->qms, true);",
        "ret = 0;",
    ),
    "ignore-old-irq": (
        "if (bcm2711_v3d_irq_peek_core(session->irq,\n"
        "                                BCM2711_V3D_CORE_IRQ_OWNED) != 0 ||\n"
        "      ",
        "if (",
    ),
    "wrong-bin-completion": (
        "expected_core = V3D_INT_FLDONE;",
        "expected_core = V3D_INT_FRDONE;",
    ),
    "ignore-hub-irq": (
        "if ((hub & ~(session->completion_hub_mask | fatal_hub)) != 0)",
        "hub = 0;\n      if ((hub & ~(session->completion_hub_mask | fatal_hub)) != 0)",
    ),
    "clear-busy-on-timeout": (
        "session->timeouts++;\n"
        "  return queue_fault(session, -ETIMEDOUT);",
        "session->timeouts++;\n"
        "  session->busy = false;\n"
        "  return queue_fault(session, -ETIMEDOUT);",
    ),
    "drop-busy-on-write-error": (
        "if (ret < 0)\n"
        "    {\n"
        "      return queue_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->submitted++;",
        "if (ret < 0)\n"
        "    {\n"
        "      session->busy = false;\n"
        "      return queue_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->submitted++;",
    ),
    "ignore-cache-failure": (
        "  ret = session->ops->invalidate_caches(session->context);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return queue_fault(session, ret);\n"
        "    }",
        "  ret = 0;\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return queue_fault(session, ret);\n"
        "    }",
    ),
    "omit-tfu-coefs": (
        "  if (ret == 0 &&\n"
        "      (tfu->coef[0] & BCM2711_V3D_TFU_COEF0_USECOEF) != 0)",
        "  if (ret == 0 && tfu->coef[0] == 0 &&\n"
        "      (tfu->coef[0] & BCM2711_V3D_TFU_COEF0_USECOEF) != 0)",
    ),
    "omit-csd-clean": (
        "              ret = session->ops->clean_caches(session->context);",
        "              ret = 0;",
    ),
    "ignore-tfu-hub": (
        "        expected_hub = V3D_HUB_INT_TFUC;",
        "        expected_hub = 0;",
    ),
    "wrong-csd-completion": (
        "        expected_core = V3D_INT_CSDDONE;",
        "        expected_core = V3D_INT_FLDONE;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"queue-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-unmapped-list ignore-readahead accept-unmapped-qma \
  ignore-old-irq wrong-bin-completion ignore-hub-irq clear-busy-on-timeout \
  drop-busy-on-write-error ignore-cache-failure omit-tfu-coefs \
  omit-csd-clean ignore-tfu-hub wrong-csd-completion; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_queue.c" \
    "${tmp}/queue-${mutation}.c" \
    "${root}/drivers/gpu/bcm2711_v3d_irq.c" \
    "${root}/drivers/gpu/bcm2711_v3d_mmu.c" \
    -o "${tmp}/queue-${mutation}"
  if ! expect_assert_failure "${tmp}/queue-${mutation}" \
       "${tmp}/queue-${mutation}.log"; then
    printf 'V3D queue reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/gpu/bcm2711_v3d_reset.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-wrong-bridge-id": (
        "if (ret == 0 && bridge != BCM2711_V3D_ASB_BRIDGE_ID)",
        "if (false)",
    ),
    "omit-asb-password": (
        "V3D_PM_PASSWORD | desired);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;\n"
        "    }\n"
        "\n"
        "  for (i = 0; i < V3D_POLL_LIMIT; i++)",
        "desired);\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      return ret;\n"
        "    }\n"
        "\n"
        "  for (i = 0; i < V3D_POLL_LIMIT; i++)",
    ),
    "ignore-asb-ack": (
        "if (((observed & V3D_ASB_ACK) != 0) == want_ack)",
        "if (want_ack || !want_ack)",
    ),
    "skip-reset-assert": (
        "ret = reset_set_released(session, false, &session->pm_current);",
        "ret = 0;\n"
        "      session->pm_current |= V3D_PM_V3DRSTN;",
    ),
    "skip-final-power-check": (
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = reset_power_clock(session);\n"
        "      if (ret == -EAGAIN)\n"
        "        {\n"
        "          ret = -EUCLEAN;\n"
        "        }\n"
        "    }\n"
        "  if (ret < 0)\n"
        "    {\n"
        "      session->fault = true;",
        "  if (ret < 0)\n"
        "    {\n"
        "      session->fault = true;",
    ),
    "skip-healthy-drift-check": (
        "ret = reset_expected_now(session);",
        "ret = reset_expected_now(session);\n      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"reset-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-wrong-bridge-id omit-asb-password ignore-asb-ack \
  skip-reset-assert skip-final-power-check skip-healthy-drift-check; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_reset.c" \
    "${tmp}/reset-${mutation}.c" -o "${tmp}/reset-${mutation}"
  if ! expect_assert_failure "${tmp}/reset-${mutation}" \
       "${tmp}/reset-${mutation}.log"; then
    printf 'V3D reset reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/gpu/bcm2711_v3d_device.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-power-on": (
        "ret = device_normal(session->ops->power_set(session->context, true));",
        "ret = 0;",
    ),
    "skip-clock-on": (
        "  if (!clock_enabled)\n"
        "    {\n"
        "      session->clock_owned = true;\n"
        "      ret = device_normal(session->ops->clock_set(session->context, true));",
        "  if (!clock_enabled)\n"
        "    {\n"
        "      session->clock_owned = true;\n"
        "      ret = 0;",
    ),
    "skip-power-restore": (
        "ret = device_normal(session->ops->power_set(session->context,\n"
        "                                              session->power_original_on));",
        "ret = 0;",
    ),
    "skip-clock-restore": (
        "  session->clock_owned = true;\n"
        "  ret = device_normal(session->ops->clock_set(session->context,\n"
        "                                              session->clock_original_enabled));",
        "  session->clock_owned = true;\n"
        "  ret = 0;",
    ),
    "skip-post-read-settle": (
        "ret = session->ops->read_identity(session->context,\n"
        "                                        &session->hardware);\n"
        "    }\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = device_settle(session, true);",
        "ret = session->ops->read_identity(session->context,\n"
        "                                        &session->hardware);\n"
        "    }\n"
        "  if (false)\n"
        "    {\n"
        "      ret = device_settle(session, true);",
    ),
    "skip-reset-recovery": (
        "ret = recover ? session->ops->reset_recover_close(session->context) :",
        "ret = recover ? 0 :",
    ),
    "ignore-restore-power-loss": (
        "      if (!on)\n"
        "        {\n"
        "          if (!recover)",
        "      if (false)\n"
        "        {\n"
        "          if (!recover)",
    ),
    "skip-recovery-clock-on": (
        "          session->clock_owned = true;\n"
        "          ret = device_normal(session->ops->clock_set(session->context,\n"
        "                                                      true));",
        "          session->clock_owned = true;\n"
        "          ret = 0;",
    ),
    "ignore-identity-error": (
        "ret = session->ops->read_identity(session->context,\n"
        "                                        &session->hardware);",
        "ret = session->ops->read_identity(session->context,\n"
        "                                        &session->hardware);\n"
        "      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"device-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in skip-power-on skip-clock-on skip-power-restore \
  skip-clock-restore skip-post-read-settle skip-reset-recovery \
  ignore-restore-power-loss skip-recovery-clock-on ignore-identity-error; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d_device.c" \
    "${tmp}/device-${mutation}.c" -o "${tmp}/device-${mutation}"
  if ! expect_assert_failure "${tmp}/device-${mutation}" \
       "${tmp}/device-${mutation}.log"; then
    printf 'V3D device reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

"${cc}" "${common[@]}" "${root}/tests/gpu/test_raspi4b_v3d.c" \
  "${root}/drivers/gpu/bcm2711_v3d.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d.c" \
  -o "${tmp}/v3d-probe"
"${tmp}/v3d-probe"

python3 - "${root}/drivers/gpu/bcm2711_v3d.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-wrong-version": (
        "if (result.technology_version != BCM2711_V3D_TECH_VERSION)",
        "if (false)",
    ),
    "accept-invalid-core": (
        "if (result.cores != 1 || !result.has_mmu ||",
        "if (false ||",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, name
    (out / f"{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-wrong-version accept-invalid-core; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d.c" \
    "${tmp}/${mutation}.c" -o "${tmp}/${mutation}"
  if ! expect_assert_failure "${tmp}/${mutation}" \
       "${tmp}/${mutation}.log"; then
    printf 'V3D identity reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-power-recheck": (
        "ret = v3d_power_snapshot(ops, context, &local.power_on_after);",
        "ret = 0;\n  local.power_on_after = true;",
    ),
    "skip-clock-recheck": (
        "ret = v3d_clock_snapshot(ops, context,\n"
        "                           &local.clock_enabled_after);",
        "ret = 0;\n  local.clock_enabled_after = true;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, name
    (out / f"{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in skip-power-recheck skip-clock-recheck; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_raspi4b_v3d.c" \
    "${root}/drivers/gpu/bcm2711_v3d.c" "${tmp}/${mutation}.c" \
    -o "${tmp}/${mutation}"
  if ! expect_assert_failure "${tmp}/${mutation}" \
       "${tmp}/${mutation}.log"; then
    printf 'V3D probe reverse control was not rejected: %s\n' \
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
dtc -q -I dts -O dtb -o "${tmp}/fixture.dtb" \
  "${root}/tests/gpu/v3d_fixture.dts"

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
  "${root}/tests/gpu/test_raspi4b_v3d_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d_resources.c" \
  "${fdt_support[@]}" -o "${tmp}/v3d-resources"
args=("${tmp}/fixture.dtb")
actual="${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
if [[ -f "${actual}" ]]; then
  args+=("${actual}")
fi
"${tmp}/v3d-resources" "${args[@]}"

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d_resources.c" \
  "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-disabled-node": (
        "dtb_node_available_recursive(fdt, node) != 1",
        "dtb_node_available_recursive(fdt, node) < 0",
    ),
    "ignore-spec-cell": (
        "v3d_be32(property + 4) != cell",
        "(cell & 0u) != 0",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, name
    (out / f"{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-disabled-node ignore-spec-cell; do
  "${cc}" "${fdt_common[@]}" \
    "${root}/tests/gpu/test_raspi4b_v3d_resources.c" \
    "${tmp}/${mutation}.c" "${fdt_support[@]}" \
    -o "${tmp}/${mutation}"
  if ! expect_assert_failure "${tmp}/${mutation}" "${args[@]}" \
       "${tmp}/${mutation}.log"; then
    printf 'V3D resource reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

printf 'BCM2711 V3D identification and Pi 4B resource host tests passed.\n'
