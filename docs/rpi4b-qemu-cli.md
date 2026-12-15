# Raspberry Pi 4B QEMU shell

The initial kernel-refactor target is QEMU's `raspi4b` machine. The shell is
started as the configured init entry and currently supports builtins such as
`help`, `version`, `echo`, `uname`, `uptime`, `meminfo`, and `clear`,
alongside filesystem utilities `cd`, `pwd`, `ls`, `tree`, `cat`, `mkdir`, and
`touch`.
The reusable shell engine uses an I/O callback interface; its input loop,
parser, I/O helpers, system commands, and filesystem commands are kept in
separate source files. The Pi 4B registers its polled PL011 driver as
`/dev/console`; the shell opens it through VFS for input and output. The
driver transfers raw bytes, while the shell converts output newlines to CRLF.
This is not yet an interrupt-driven UART or a full TTY implementation, and
standard input/output descriptors are not automatically connected to it.
The early diagnostic output uses `CONFIG_UART1_BASE`. When a DTB is
registered, the board selects `/soc/serial@7e201000`, verifies `arm,pl011`
and the status of the node and every ancestor, translates its first `reg`,
and checks that the full register range is within the existing flat-mapped
device region before registering `/dev/console`. The selected address is
reported on the early console. If no DTB was registered, the board explicitly
reports and uses the configured UART as a compatibility fallback. A registered
but invalid DTB, disabled node, failed translation, or invalid address
prevents console registration rather than silently using the configured UART.
The early boot DTB registration itself can reject a bad header before a DTB
is registered; this is reported during early boot and uses the same fallback.

This is a board-specific selection, not general driver binding: the supplied
Pi 4B DTB's `stdout-path` selects `serial0` (Mini UART), not the `serial1`
PL011 used here. The driver assumes firmware has configured the PL011, clocks
and pins; it does not initialize them from the DTB. Early diagnostics still
depend on the configured UART working. The polled console has also been
exercised on a physical Pi 4B; see the hardware support matrix for the
specific test and remaining limitations.
QEMU mounts a RAM-backed TMPFS root, so file changes are volatile and disappear
on reboot. This profile enables a VFS `/dev` pseudo-device overlay; the TMPFS
root has a `/dev` directory for root listings, while lookups under `/dev` use
the registered pseudo-device namespace instead of the underlying directory.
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

`tree [DIRECTORY]` displays the directory hierarchy with ASCII branches and
counts its descendants; the default directory is `.`. Like `ls`, it omits
hidden entries and uses filesystem order. Descendant symbolic links are shown
but not followed; an explicitly supplied directory path is resolved normally.
Sorting and options other than the shell's standard help are not implemented.
Failed operations are reported and mark the count as incomplete.

## Device tree inspection

`dtinfo` reads the DTB saved at boot and prints the complete tree in the DTS
format produced by `dtc -I dtb -O dts`, including memory reservations.
Use `--summary` for the board model, CPUs, memory ranges and root children,
or pass an absolute path to print a node and all its descendants:

```text
dtinfo
dtinfo --summary
dtinfo /cpus
dtinfo /soc/serial@7e201000
```

The DTS formatter uses dtc's value-encoding conventions for strings, cells,
and byte arrays. The full output is compared byte-for-byte against `dtc`
(tested with version 1.6.1 and the C locale); a subtree keeps its indentation
from the full tree. The displayed `reg` values remain in the parent bus's
address space; the summary also decodes directly connected GICv2 timer
interrupts, but does not bind or configure drivers.
Missing or malformed DTBs are reported. The parser uses libfdt
with structural bounds validation;
`sinxos/libs/dtb.h` provides read-only node and property access.

For kernel code, `dtb_parent()` and `dtb_next_compatible()` support node
lookup, and `dtb_node_available()` checks the node and its ancestors.
`dtb_reg()` reads an indexed register address and size in the parent bus
address space. `dtb_translate_reg()` translates the entire register interval
through each ancestor's `ranges` into a root physical address. For example,
the supplied Pi 4B DTB maps UART `0x7e201000` to `0xfe201000`.

Validate the blob with `dtb_check()` first and keep it unchanged while using
the returned offsets and property pointers. Query/translation functions
report negative libfdt errors, which can be described with `dtb_error()`.
An empty `ranges` means identity; a missing `ranges` or an unmatched interval
returns `DTB_ERR_NOTFOUND`. Numeric addresses support one or two cells and
sizes support zero, one or two cells. Callers must ensure that each bus uses
simple numeric addresses: bus-specific encodings such as ISA or PCI are
unsupported and may not be detected (PCI's usual three address cells are
rejected). Translation does not use `dma-ranges`, map memory, bind drivers,
or inspect ancestor status.

The output describes the supplied DTB, not hardware discovered at runtime,
the number of CPUs currently enabled by SinxOS, or necessarily usable RAM.
To compare with `dtc`, use the exact DTB the kernel received; firmware may
modify a DTB before boot, and the QEMU run script loads the selected file
into guest memory.
For example, the unmodified Pi 4B DTB used by the QEMU script can contain a
zero-sized memory node before firmware patches it.

This command currently requires ARM64's registered-DTB backend and
`CONFIG_LIBC_FDT`; the Pi 4B CLI profile enables both. The existing libfdt
build integration downloads its configured upstream version on the first
build when it is not already present.

Run the focused parser and QEMU fixture checks after building with:

```sh
./scripts/build_rpi4b_cli.sh
./scripts/build_rpi4b_cli.sh --qemu
./tests/test_rpi4b_dtinfo.sh
./tests/test_rpi4b_console_dtb.sh
./tests/test_rpi4b_reboot.sh
```

For the periodic timer and scheduler wakeup test, build and run the separate
diagnostic image:

```sh
./scripts/build_rpi4b_cli.sh --qemu --timer-test
./tests/test_rpi4b_timer.sh
```

The test checks that a higher-priority task sleeping for 300 ms preempts a
busy task on wakeup, using the architectural counter to bound the delay.
The diagnostic image is not the normal boot image; the QEMU build must not
be used on hardware. Passing in QEMU does not replace hardware testing.

GPIO and read-only eMMC2 discovery also use separate diagnostic builds:

```sh
./scripts/build_rpi4b_cli.sh --qemu --gpio-test
./tests/test_rpi4b_gpio.sh
./scripts/build_rpi4b_cli.sh --qemu --storage-test
./tests/test_rpi4b_emmc2.sh
```

The GPIO test changes a simulated pin only. The eMMC2 test attaches a
disposable SD image, reads controller state without sending card commands,
and verifies that the image was not modified. It does not test sector I/O or
filesystem persistence.

For experimental read-only SD block I/O, build the opt-in image and a
separate diagnostic image, then run the QEMU tests:

```sh
./scripts/build_rpi4b_cli.sh --qemu --sd-readonly
./scripts/build_rpi4b_cli.sh --qemu --sd-read-test
./tests/test_rpi4b_sd_read.sh
```

The opt-in image initializes `/dev/mmcsd0` at shell startup. The diagnostic
checks SDSC and SDHC sector data, boundaries, no-card timeout and disabled
DTB resources using disposable images. This configuration is read-only and
uses volatile TMPFS. The default CLI image does not enable the driver.

Experimental write and isolated FAT tests use disposable images only:

```sh
./scripts/build_rpi4b_cli.sh --qemu --sd-write-test
./tests/test_rpi4b_sd_write.sh
./scripts/build_rpi4b_cli.sh --qemu --sd-fat
./tests/test_rpi4b_sd_fat.sh
```

`--sd-fat` mounts only a validated second MBR FAT32 partition labelled
`SINXOSDATA` and restricts raw block writes to that partition. The tests
check rejection of invalid layouts, partition boundaries, write protection,
system partition integrity and persistence across a normal reboot. `--sd-write`
without `--sd-fat` permits unrestricted whole-card writes. Neither mode has
been validated for real-card writes, hotplug or power-loss recovery. These
QEMU-only builds must not be used on hardware; see the hardware guide for
the current physical-card layout and backup prerequisites.

复位测试检查无效看门狗配置不会触发复位，并验证有效配置下 QEMU
重新启动并再次进入 shell。真机复位行为须单独验证。

These checks require `dtc`, `fdtput`, host GCC with address/undefined-behavior
sanitizers, and QEMU. They compare the fixture's full tree and subtree with
`dtc`, and, if present, compare the Pi 4B DTB's full tree. They also test
malformed blobs, memory ranges, node properties, and invalid paths. The
regular QEMU smoke test checks the summary with and without a DTB.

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
checks `/dev/console` visibility and a separate open/read, checks file and
working-directory commands, exercises history navigation, and verifies that
uptime increases between two readings.

## Build and run

The build helper writes the selected configuration to `sinxos.config` in each
build directory; it does not change the source-tree `.config`. Builds targeting
the same directory are locked against one another.

```sh
./scripts/build_rpi4b_cli.sh --qemu
./scripts/run_rpi4b_cli.sh
```

`--qemu` 将模拟器专用镜像放在 `_build/raspi4b-qemu-cli/`。该镜像允许
QEMU 的固定地址设备树和未验证内存回退，**不得用于真机**。不带 `--qemu`
的构建输出位于 `_build/raspi4b-cli/`，要求启动加载器传入有效 DTB。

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
The configured UART address is used for early output and the no-DTB fallback.
The ARM64 entry point registers and validates the FDT address passed in `x0`
on hardware. QEMU's `raspi4b` machine accepts a DTB for machine setup but
starts the kernel with `x0` set to zero, so the run script also loads the blob
into guest RAM at `0x3ff00000`; the board config uses that address as its QEMU
fallback. The script uses `_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb`
when available; another blob can be selected with `--dtb <path>`. SinxOS
validates and copies the DTB into kernel memory before enabling the MMU, and
the shell reports whether registration succeeded and the blob size.
DTB-based driver enumeration and SMP remain deferred.

## Raspberry Pi 4B SD card

The build helper also creates `_build/raspi4b-cli/sinxos-rpi4b.img`, a raw
AArch64 boot image linked at `0x80000`. The QEMU smoke check can validate this
format with:

```sh
./scripts/run_rpi4b_cli.sh \
  --kernel _build/raspi4b-qemu-cli/sinxos-rpi4b.img --smoke
```

### Creating a partitioned disk image

The raw kernel image above is **not** an SD card image. On Linux, use the
image CLI to create a new MBR disk image containing a FAT32 boot partition
and a FAT32 `SINXOSDATA` user partition:

```sh
./scripts/build_rpi4b_cli.sh --sd-fat
# Prepare boot-files/ with the Pi firmware, config.txt, DTB, and the kernel.
python3 scripts/create_rpi4b_sd_image.py \
  --boot-dir boot-files --output sinxos-disk.img --size 256MiB
```

Provide the boot files, their licenses, and a configuration appropriate to
the board yourself; the tool copies the directory as supplied and does not
verify that the firmware configuration boots. For the `--sd-fat` build, the
kernel image is `_build/raspi4b-cli-sd-write-fat/sinxos-rpi4b.img`.
Python 3, `dosfstools` (`mkfs.fat`, `fsck.fat`) and `mtools`
(`mcopy`, `mmd`, `mtype`) are required.

The system partition is sized automatically from the files with a minimum
48 MiB and additional free space. Override it with `--boot-size 50MB`;
the size is rounded up to a whole MiB and must then be at least 48 MiB.
The data partition uses the rest of the specified image, with at least 64 MiB. `--size` is the
**total image size**, not the advertised capacity of a card; use `B`, `KiB`,
`MiB`, `GiB`, `KB`, `MB`, or `GB`, and choose a size no greater than the
actual device size.
The image size must be divisible by 512 bytes. For example, a device with
31914983424 bytes can use `--size 31914983424B`.

The CLI only creates a new regular file, refuses existing destinations and
does not partition or write a device. Symbolic links and incompatible or
case-colliding FAT names in the source are rejected. The generated user
partition does **not** automatically grow when written to a larger card.
Writing the resulting whole-disk image with an image writer overwrites the
target's partition table and can destroy existing data; back up the target
and confirm its identity and capacity first.

Run the focused CLI and QEMU checks with:

```sh
python3 -m unittest discover -s tests -p test_rpi4b_sd_image.py -v
./scripts/build_rpi4b_cli.sh --qemu --sd-fat
./tests/test_rpi4b_sd_fat.sh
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

See the [hardware support matrix and safe board baseline](./rpi4b-hardware.md)
for the longer-term hardware roadmap and physical-test requirements.
