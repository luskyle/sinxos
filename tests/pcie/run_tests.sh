#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_brcmstb.c" \
  "${root}/drivers/pci/pcie_brcmstb.c" \
  "${root}/drivers/pci/pcie_capabilities.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_msi_session.c" \
  "${root}/drivers/pci/pcie_msi_session.c" \
  "${root}/drivers/pci/pcie_brcmstb.c" \
  "${root}/drivers/pci/pcie_capabilities.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" \
  "${root}/drivers/pci/bcm2711_pcie_msi_irq.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_bcm2711_pcie_msi_irq.c" \
  "${root}/drivers/pci/bcm2711_pcie_msi_irq.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_msi_endpoint.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_capabilities.c" \
  "${root}/drivers/pci/pcie_capabilities.c" -o "${binary}"
"${binary}"
