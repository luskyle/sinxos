# Raspberry Pi 4B QEMU shell

The initial kernel-refactor target is QEMU's `raspi4b` machine. The shell is
started as the configured init entry and currently supports `help`, `version`,
`echo`, `uname`, `uptime`, `meminfo`, `clear`, and `exit`. The QEMU ARM64
Generic Timer drives the periodic system tick, and `uptime` reports elapsed
monotonic time in milliseconds. It uses a small
command table and quoted argument parsing, with input/output polled directly
through the PL011 UART while the serial driver is being brought up. It does not
yet execute external programs or provide filesystem/network commands.

The smoke test boots the image, sends shell commands over the serial console,
verifies the prompt and system information output, and checks that uptime
increases between two readings.

## Build and run

The build helper temporarily installs the shell defconfig as the source-tree
`.config`, then restores the previous file (or removes the temporary one).

```sh
./scripts/build_rpi4b_cli.sh
./scripts/run_rpi4b_cli.sh
```

Run the bounded, non-interactive shell check with:

```sh
./scripts/run_rpi4b_cli.sh --smoke
```

Required tools are CMake, Ninja, the `aarch64-none-elf` GCC toolchain, and a
QEMU build that includes `qemu-system-aarch64 -machine raspi4b`.

The starter profile intentionally uses one Cortex-A72 CPU, the BCM2711
GIC-400/GICv2, the PL011 UART at `0xfe201000`, and the QEMU Pi 4B RAM layout.
Device-tree discovery and SMP are deferred until the single-core CLI milestone
is stable.

## Raspberry Pi 4B SD card

The build helper also creates `_build/raspi4b-cli/sinxos-rpi4b.img`, a raw
AArch64 boot image linked at `0x80000`. The QEMU smoke check can validate this
format with:

```sh
./scripts/run_rpi4b_cli.sh \
  --kernel _build/raspi4b-cli/sinxos-rpi4b.img --smoke
```

For a physical Pi 4B, the SD card needs Raspberry Pi 4 boot firmware and a
FAT32 boot partition. Its `config.txt` must select the raw image and enable
64-bit boot, the GIC, and UART. The current shell writes only to the PL011 UART;
it does not provide HDMI or Ethernet console output. Connect a 3.3 V USB-UART
adapter to GPIO14/TXD (physical pin 8), GPIO15/RXD (pin 10), and ground (pin 6)
at 115200 baud. Do not connect the adapter's 5 V pin.

The QEMU smoke test does not certify physical-board boot. Keep a backup of the
boot configuration so the previous OS can be restored if the board does not
start SinxOS.
