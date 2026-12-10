# Raspberry Pi 4B QEMU CLI target

The initial kernel-refactor target is QEMU's `raspi4b` machine. A successful
smoke test means the `sinxos-rpi4b>` bring-up CLI prompt appears on the serial
console; compilation or early boot output alone does not count. The current CLI
is a small board-local shell with `help`, `version`, `echo`, and `exit`
commands, polled directly through the PL011 UART while the serial driver is
being brought up.

## Build and run

The build helper temporarily installs the CLI defconfig as the source-tree
`.config`, then restores the previous file (or removes the temporary one).

```sh
./scripts/build_rpi4b_cli.sh
./scripts/run_rpi4b_cli.sh
```

Run the bounded, non-interactive acceptance check with:

```sh
./scripts/run_rpi4b_cli.sh --smoke
```

Required tools are CMake, Ninja, the `aarch64-none-elf` GCC toolchain, and a
QEMU build that includes `qemu-system-aarch64 -machine raspi4b`.

The starter profile intentionally uses one Cortex-A72 CPU, the BCM2711
GIC-400/GICv2, the PL011 UART at `0xfe201000`, and the QEMU Pi 4B RAM layout.
Device-tree discovery and SMP are deferred until the single-core CLI milestone
is stable.
