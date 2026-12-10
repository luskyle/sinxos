# Raspberry Pi 4B QEMU shell

The initial kernel-refactor target is QEMU's `raspi4b` machine. The shell is
started as the configured init entry and currently supports builtins such as
`help`, `version`, `echo`, `uname`, `uptime`, `meminfo`, and `clear`,
alongside filesystem utilities `cd`, `pwd`, `ls`, `cat`, `mkdir`, and `touch`.
The reusable shell engine uses an I/O callback interface; its input loop,
parser, I/O helpers, system commands, and filesystem commands are kept in
separate source files. The Pi 4B supplies a polled PL011 backend. QEMU mounts a
RAM-backed TMPFS root, so file changes are volatile and disappear on reboot.
Utility options, stdin for `cat`, pipelines, redirection, and external program
execution are not implemented yet.
The current TMPFS implementation does not update timestamps, so `touch` only
ensures that files exist.
Every built-in provides detailed help through `help COMMAND`, `COMMAND -h`,
or `COMMAND --help`. The command list aligns command names and descriptions;
detailed help wraps at 78 columns with aligned continuation lines. The
internal exit handler remains available to the program, but `exit` is not
exposed through command dispatch so serial input cannot terminate the shell.
The line editor keeps the 50 most recent non-empty commands in volatile
session history. Use the up/down arrow keys to browse; moving down past the
newest command restores the draft currently being edited. Left/right, Home/End,
Backspace, and Delete edit at the cursor; Ctrl+A and Ctrl+E move to the start
and end of the line. Consecutive duplicate history commands are not stored
twice.

## POSIX utility coverage

The Open Group POSIX.1-2024 publishes separate [Utilities](https://pubs.opengroup.org/onlinepubs/9799919799/idx/utilities.html)
and [System Interfaces](https://pubs.opengroup.org/onlinepubs/9799919799/idx/functions.html)
indexes. SinxOS is implementing a staged subset of the utility commands, not
claiming full POSIX conformance. The shell also supports `cp`, `mv`, `rm`,
`rmdir`, `basename`, and `dirname`.

The initial implementations are intentionally limited: `cp` copies one file
to one file, `mv` uses the filesystem's rename operation and cannot replace an
existing destination on TMPFS, `rm` does not recurse into directories, and
`rmdir` only removes empty directories. Options, pipelines, redirection,
standard-input utilities, and external utility execution remain future work.

The smoke test boots the image, sends shell commands over the serial console,
checks file and working-directory commands, exercises history navigation, and
verifies that uptime increases between two readings.

## Build and run

The build helper temporarily installs the shell defconfig as the source-tree
`.config`, then restores the previous file (or removes the temporary one).

```sh
./scripts/build_rpi4b_cli.sh
./scripts/run_rpi4b_cli.sh
```

To explicitly select a device tree blob:

```sh
./scripts/run_rpi4b_cli.sh \
  --dtb _build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb
```

Run the bounded, non-interactive shell check with:

```sh
./scripts/run_rpi4b_cli.sh --smoke \
  --dtb _build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb
```

Required tools are CMake, Ninja, the `aarch64-none-elf` GCC toolchain, and a
QEMU build that includes `qemu-system-aarch64 -machine raspi4b`.

The starter profile intentionally uses one Cortex-A72 CPU, the BCM2711
GIC-400/GICv2, the PL011 UART at `0xfe201000`, and the QEMU Pi 4B RAM layout.
The ARM64 entry point registers and validates the FDT address passed in `x0`
on hardware. QEMU's `raspi4b` machine accepts a DTB for machine setup but
starts the kernel with `x0` set to zero, so the run script also loads the blob
into guest RAM at `0x3ff00000`; the board config uses that address as its QEMU
fallback. The script uses `_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb`
when available; another blob can be selected with `--dtb <path>`. SinxOS
validates and copies the DTB into kernel memory before enabling the MMU, and
the shell reports whether registration succeeded and the blob size.
Device-node enumeration and SMP remain deferred.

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
