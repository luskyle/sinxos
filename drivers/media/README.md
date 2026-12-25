# BCM2711 RPiVid media driver

## BCM2835/BCM2711 Unicam capture core

`bcm2835_unicam.c/.h` is the default-off `BCM2835_UNICAM` generic polling
capture core. Register offsets and field positions were independently written
after consulting the public Broadcom Unicam register definitions and the
Linux `rpi-5.15.y` `vc4-regs-unicam.h` (GPL-2.0); this source is Apache-2.0
and contains no copied GPL code.

Initialize reads and retains 21 configuration registers plus the separate
passworded lane clock gate, accepts only an idle receiver, and performs no
MMIO write. Start validates one 32-bit aligned DMA window, 32-byte stride
alignment, 1..maximum data lanes, a 1..63 CSI-2 data type, unpack/pack mode,
address/size overflow and the caller's bounded capture parameters. It enables
only the local Unicam lane clock gate, configures the documented CSI-2 lane,
analogue, receive, packing, image-ID, DMA, stride and status registers, then
verifies every programmed field before becoming active.

`wait_frame` performs a caller-bounded poll, distinguishes overflow from
packet/line errors, validates the image write pointer inside the supplied
window, clears only the observed status bits and publishes output only after
completion. Timeout or a reported packet error leaves ownership active for a
healthy stop; MMIO failure latches FAULT. Stop verifies external drift,
ensures lane-clock access, disables lanes and output, restores all original
registers while the gate is available, then restores the original gate last
and verifies it. `recover_close` repeats this cleanup without trusting a
drifted snapshot. Failure at any write retains FAULT and ownership.

The core does not configure CPRMAN VPU/CSI rates, PM domains, pinmux, GIC,
cache maintenance, sensor I2C/registers, a V4L2 queue or userspace ABI. The
caller supplies an already accessible controller, a continuous clock contract,
stopped/configured sensor and stable DMA buffer. Host ASan/UBSan runs 97
scenarios with every start/stop write fault tried both before and after a
possible hardware update; five compile-success source mutations are rejected.
The dedicated ARM64 build compiles 835 objects; default `libdrivers.a` and
`sinxos-init` contain no Unicam symbols, while a forced-API ELF retains all
seven public functions with zero unresolved symbols. Its ELF/raw SHA-256 are
`1543032486c04052a4d226a51352e5e5e888d2275a3662d20c4f624c57304f74` /
`9c0cf43773a5915b55ea354314af57df0cd73c0dfece1a4c39f582fbf3565058`.
No Pi 4B MMIO capture, sensor stream, interrupt or pixel test has run, so
`hardware_verified=false`.

### Platform-owned Unicam transaction

`bcm2835_unicam_device.c/.h` is the default-off `BCM2835_UNICAM_DEVICE` wrapper.
It validates the complete capture and CPU/DMA addresses before invoking the
platform `prepare` callback, then performs before-DMA cache preparation,
initializes and starts the core, and publishes a frame only after completion
and successful after-DMA cache maintenance. Partial failures roll back core
before platform in reverse order. A failed prepare or failed cleanup retains
ownership and FAULT for `recover_close`; healthy stop uses only the non-recovery
platform release so external drift is rejected.

Host ASan/UBSan runs 18 scenarios covering no-touch initialization, invalid
capture admission, two capture/stop/reuse cycles, prepare/before-DMA/core
initialization/core-start failures with applied and unapplied writes, cleanup
failure, cache failure, drift, IRQ-context rejection and full recovery retry.
Three compile-success source mutations are rejected. Its dedicated ARM64
configuration compiles 836 objects; default `libdrivers.a` and `sinxos-init`
contain no Unicam symbols, while a forced 14-API ELF has zero unresolved
symbols and ELF/raw SHA-256
`e04b4652040d57982aa1427f74a1034dfdd9e7d402d825f7e1270348243c4fd4` /
`2e4d41364beb5a5d32545f6bb71cc0ef4821015f27a2ff30f7ca557f5c6c288c`.
The generic wrapper still selects no hardware provider, so real power, clock,
pin, cache, sensor and frame behavior remain unverified (`hardware_verified=false`).

### Pi 4B native MMIO and resource controller

`RASPI4B_UNICAM_NATIVE` binds a validated active CSI0/1 description to strict
`getreg32/putreg32` callbacks. Reads and writes are allowlisted to the exact
Unicam/core and passworded lane-gate registers, IBWP is read-only, all-ones
reads fail, and every write includes an ARM64 DSB. Before/after DMA callbacks
validate the complete CPU and 32-bit physical window and invalidate the caller's
identity-mapped cache range twice. Twenty-five ASan/UBSan scenarios and three
compile-success mutations verify address, width, protection, gate and cache
behavior.

`RASPI4B_UNICAM` is the default-off explicit Pi 4B controller. Discovery binds
one operator-selected active CSI0/1 node and performs no hardware access.
Start initializes a single-domain firmware power session, owns firmware VPU
clock4, enables its original domain/clock, requires a measured VPU rate of at
least 250 MHz under the caller's continuous-clock contract, then acquires the
CAM0/1 gate from the oscillator at no more than 100 MHz. Native MMIO/cache and
the platform transaction wrapper then run the bounded polling capture. Stop
releases CAM, restores VPU and power in reverse acquisition order. If CPRMAN
retains a lease after its own failed automatic recovery, the controller tracks
that uncertain lease and retries it through the explicit recovery path.

Host models run 15 controller scenarios over injected firmware power/clock,
CPRMAN and MMIO behavior, checking exact start/release order, low VPU rejection,
partial prepare failure, retained CPRMAN lease, release failure and recovery
retry. Three compile-success controller mutations are rejected. The complete
ARM64 configuration compiles 855 objects and retains 25 Unicam core/device/native/
controller symbols in a forced ELF with zero unresolved symbols; default board,
driver and image builds contain no Unicam symbol. ELF/raw SHA-256 are
`c58477752be14ad3f40f15e63184c6f73719c3c83160372d18454eaa362934af` /
`09e65c8cc5f17d5d02ba3de5632e660321312f95c3bd45c775175b6f8049521e`.
No boot/shell/node calls, sensor register configuration, GIC/DMA queue, real
overlay run or physical frame has been verified (`hardware_verified=false`).

### IMX219/OV5647 identity and stream-select core

`bcm2835_camera_sensor.c/.h` is the default-off `BCM2835_CAMERA_SENSOR`
transport over the existing `i2c_master_s` contract. It fixes IMX219 at 0x10
and OV5647 at 0x36, uses 16-bit big-endian register addresses and validates
frequencies 100..400 kHz. Identification reads IMX219 chip ID 0x0219 at
0x0000 or OV5647 0x56/0x47 at 0x300a/0x300b without writing a reset register.
Only a matching ID publishes ready state.

After caller-provided power/reset/mode setup, `set_stream` reads mode register
0x0100, writes only the 0/1 standby/streaming transition, reads it back and
latches FAULT on any transfer/readback mismatch. Repeated state is idempotent.
`recover_stream_off` explicitly writes and verifies standby without trusting
prior state. The mode layer provides fixed 2-lane RAW10 modes: IMX219
1640x1232 with 3296-byte Unicam stride and OV5647 640x480 with 1280-byte
stride. Configure snapshots every target before writes, applies the tables,
requires OV5647's injected 5 ms reset delay, verifies key mode/lane/window
registers, and rolls back in reverse order if a write or verification fails.
Unverifiable rollback retains FAULT. Sensor regulators, XCLK/reset GPIOs and
I2C bus/pin ownership remain outside this transport.
Host ASan/UBSan runs 13 grouped scenarios over a strict fake i2c_master_s and
rejects four compile-success mutations. Current probe evidence includes the
updated eight-sensor-API chain (see below); the original sensor-only evidence
remains archived at `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-camera-sensor-20261223-arm64`.
No physical camera ID, mode image, stream transition or real frame is verified
(`hardware_verified=false`).

The read-only Pi 4B companion `RASPI4B_CAMERA_SENSOR_RESOURCES` validates an
enabled IMX219 or OV5647 overlay node under `i2c0mux` channel0/1: fixed address,
24/25 MHz fixed XCLK, three active fixed supplies, the firmware-expgpio primary
supply switch, and ancestry back from the active CSI0/1 remote endpoint to the
sensor. Disabled sensors are reported present/inactive without requiring a
complete graph. Its fixture exercises 18 mutations and three reverse controls;
the dedicated ARM64 configuration compiles 837 objects and retains one resource
API with zero unresolved symbols, while default builds remain symbol-free. No
GPIO/power transition or physical ID read is performed by this parser.

The explicit `RASPI4B_CAMERA_PROBE` board transaction composes that parser with
firmware-expgpio main-supply control and the validated `RASPI4B_I2C_BOARD` mux
lifecycle. Identify snapshots and verifies the active-high output, powers on
with readback, initializes I²C0mux channel using the caller's continuous VPU
range, and reads the transport identity. Close restores sensor/I²C/pins/clock
and then the original supply level. `configure` delegates the fixed mode table
with the board delay callback while the session remains powered; rollback
failure propagates into probe FAULT. Partial failures retain state for
`recover_close`; no stream, node or capture is started.

The updated Pi 4B probe configuration compiles 862 objects and its forced ELF
retains all 14 probe/resource/eight-sensor APIs with zero unresolved symbols:
ELF/raw SHA-256 are
`a16873f27ac00d5aac35cb567faa5f98dd0e3fdc01b1b29457b92a334452cbb3` /
`a55891b7a3e62bf27cab4d330714c97f208e7813985b0d7ab6c580cc1d57469e`.
Default driver and image builds contain no camera sensor/probe symbol.

The BSP `RASPI4B_CAMERA_CAPTURE` layer joins the configured sensor mode with an
idle Unicam controller: it derives the complete capture descriptor from the
fixed mode (including non-continuous clock), starts receiver before sensor
stream, and stops sensor stream before receiver. Sensor-start failure stops the
receiver and retains FAULT; recovery forces sensor standby before recovering
Unicam. Host models run nine capture scenarios and three mutations. The full
ARM64 composition compiles 873 objects with 45 probe/capture/sensor/Unicam APIs
and zero unresolved symbols; ELF/raw SHA-256 are
`3df8cc3240067e85ad82139c3d411925401f3861c1524b5c3095d20213afa758` /
`7a748cce0896b69bb31a227468b6be3a232b579d8a02fb572b5cfd69c6bc1190`.

`bcm2835_camera_buffers.c/.h` is the default-off `BCM2835_CAMERA_BUFFER_POOL`.
It partitions caller-owned aligned CPU/DMA workspace into 1–8 official-mode
frames without allocation or mapping. One frame may be CAPTURE; completion
pushes FIFO READY, USER ownership and release are explicit, generation skips
wrap zero, and healthy close rejects any retained ownership. The BSP capture
transaction reserves a pool frame, publishes it on completion, and aborts it
only after hardware recovery. ARM64 buffer/capture integration compiles 874
objects and retains 53 relevant APIs with zero unresolved symbols; ELF/raw
SHA-256 are
`5466e633bafa8701abd13fb795caa1829b6135cd16dbb317d5d811568157b160` /
`ef9380d052702fad8b90778bcdf26575bfd51131c880fc08322354e39344e179`.

`bcm2711_rpivid.c` is the default-off `BCM2711_RPIVID` read-only discovery
layer for the Raspberry Pi 4 RPiVid HEVC decoder. Register offsets and status
bits were independently implemented after checking Linux `rpi-6.6.y`
`drivers/staging/media/rpivid/rpivid_hw.h` and `rpivid_hw.c` (GPL-2.0); this
source is Apache-2.0 and contains no copied GPL code.

The driver reads only `ARG_IC_ICTRL` and `RPI_VERSION`. It validates both
windows, publishes raw version/ICTRL and decoded active1/active2 status, and
rejects the all-ones bus-fault version without publishing partial output.
There is no write callback, clock toggle, reset, interrupt request, DMA, V4L2
queue, bitstream parser or decoder command encoder in this layer.

`RASPI4B_RPIVID_RESOURCES` validates the enabled `/scb/codec@7eb10000` node,
exact translated `intc` `0xfeb10000/0x1000` and `hevc` `0xfeb00000/0x10000`
windows, GIC IRQ130 level-high and the firmware HEVC clock11 provider.
`RASPI4B_RPIVID` requires that clock to be enabled before and after reads;
it never changes clock state. The stock Pi 4 DTBs node is enabled, so a
disabled or malformed node safely returns `-ENODEV`/`-EINVAL` without MMIO.

Host ASan/UBSan tests exercise invalid ranges/callbacks, both register-read
failures, clock absent/off/error, post-read clock drift, all-ones version and
active-status decoding. DTB tests cover the supplied fixture and current Pi
4B DTB plus duplicated/missing/disabled nodes, wrong windows, interrupt
number/flags/count, clock provider/cell/name and malformed cells. Five source
mutations are compiled and rejected by assertions.

The ARM64 `--rpivid-test` evidence image contains 854 unique source files.
Its ELF/raw SHA-256 values are
`7140dd9bbb1d2e8dbbc7d45b5bc7a57b2c267eeed64f74275746ecd12081dab5` and
`f676ead7e22a9ec81cf242b3975df92f6ed84801ec226fc17bb9fab5b6f226ba`;
the default hardware/QEMU ELF values are
`52a794835f2508f9d918be50b69c30ef6c4cb967a191eeedc16d58ce728bd78d` and
`68cb35b58ec60eda579734ec0d9470b0186f47aaf0e73cad955d68ef889fad2b`.
All three ELFs have zero unresolved symbols; default/QEMU contain no RPiVid
symbols or `RPIVIDTEST`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-probe-20261222-arm64`.
Real hardware reads, clock ownership, IRQs and HEVC decoding remain unverified,
so `hardware_verified=false`.

## Explicit HEVC clock transaction

`bcm2711_rpivid_device.c` composes injected clock state, acquire/set/restore/
recovery and read-only identity callbacks. Initialize snapshots the clock state
without claiming or writing it. Start claims ownership, rejects drift from the
initial snapshot, enables the clock only when originally disabled, reads the
identity, and rechecks that the clock stayed enabled. Any failure latches
FAULT with ownership retained for `recover_close`; a healthy restore verifies
the current state and returns the original enabled state before releasing the
clock owner.

The Pi 4B `RASPI4B_RPIVID_DEVICE` adapter binds this machine to
`firmware_clock_state_session_s` for clock11 and the exact native RPiVid
read-only callback. `--rpivid-session-test` prints `RPIVIDSESSIONTEST` with
whether clock11 had to be turned on, whether the explicit disable/re-enable
cycle completed, the read identity and recovery result. It submits no decoder
job and never writes an RPiVid register.

The clock-session evidence image contains 856 unique source files. ELF/raw
SHA-256 values are
`77bcd274312cc0d25ea371144c4bd9ed38c64595ecbd5ff1a23f4f873d2161fd` and
`bdce541229927e99c8175e56b5c6f3eae7e57f410d240636731c7e44df8ad8cc`;
all three ELFs have zero unresolved symbols and default/QEMU contain no
RPiVid symbols or `RPIVIDSESSIONTEST`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-clock-20261222-arm64`.
No real hardware transition, IRQ ownership or decode has been accepted yet.

## Exclusive IRQ130 ownership

`bcm2711_rpivid_irq.c` is the default-off `BCM2711_RPIVID_IRQ` interrupt
controller. Initialization reads `ARG_IC_ICTRL` once and publishes nothing.
Start first attaches GIC IRQ130 exclusively, then disables active1/active2
outputs, clears the owned active1/active2/H264/VP9 write-one-to-clear latches,
and verifies the readback. It enables only the two active outputs, verifies
both enables and a clear owned mask, and enables the GIC line last. Reserved
bits 11..19 are always written as zero and persistent non-owned configuration
is preserved.

The ISR accepts only an expected attached/active dispatch, reads ICTRL, rejects
an owned-empty (spurious) interrupt, clears the observed owned latches with a
readback check, and records active1, active2 and other owned dispatches. Any
MMIO, spurious dispatch or readback failure disables GIC first, makes a best
effort to mask active outputs and clear owned latches, then latches FAULT while
retaining the exclusive attachment for explicit recovery. Healthy restore and
close disable GIC before masking, clearing and detaching; `recover_close` uses
the same cleanup order and never re-enables GIC.

`RASPI4B_RPIVID_IRQ` accepts only the exact translated intc window
`0xfeb10000/0x1000`, the firmware HEVC clock11 precondition and IRQ130. Its
read/write callbacks accept only the ICTRL address, attach/detach use the
exclusive IRQ API, and enable/disable accept only IRQ130. The diagnostic
`--rpivid-irq-test` starts the clock/identity transaction, attaches and
configures IRQ130, verifies the readbacks, restores the IRQ and device state,
and prints `RPIVIDIRQTEST PASS/SKIP/FAIL`. It neither fabricates an interrupt
nor submits a decode job.

The IRQ host suite uses ASan/UBSan and compiles six source mutations (omitted
mask-before-GIC, omitted ISR clear, broken persistent configuration, omitted
disable-before-clear, ignored spurious interrupt, skipped GIC enable); all are
rejected. RPiVid now has 16 reverse controls in total. The evidence image
contains 858 unique source files; ELF/raw SHA-256 values are
`29c0ca36fdb9ac4fd3246adf06fc4cc9c7690469fa5ea2fd50d7fc044ddbc1d6` and
`b630957f6fd992e28b4cc0f2e59074d25356e197455ad8420aa064768956c2cd`.
All three ARM64 ELFs have zero unresolved symbols; default hardware and QEMU
contain no RPiVid symbols or `RPIVIDIRQTEST`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-irq-20261222-arm64`.
No interrupt delivery, W1C behavior, clock transition or HEVC decode has been
accepted on real hardware, so `hardware_verified=false`.

## Phase-1 command buffer and launch controller

`bcm2711_rpivid_command.c` builds RPiVid phase-1 commands as packed
little-endian `(offset,value)` pairs in caller-owned, 64-byte aligned DMA
memory. Accepted offsets are the 17 phase-1 registers used by the public Linux
command generator, the 156-byte probability window `0x1000..0x1264`, the
4064-byte scaling window `0x2000..0x2fdc`, and the 259-entry slice-message window
`0x4000..0x4408`. `CFBASE`, `CFNUM`, phase-2 registers and `RPI_VERSION` are
rejected, as are unaligned and out-of-window offsets. Appends validate before
writing, so failures do not publish partial commands.

Sealing requires at least one command, zero-pads the unused cache-line tail,
and calls the injected cache flush (the Pi 4B adapter uses
`up_clean_dcache` plus DSB) before marking the buffer immutable. Flush failure
latches FAULT. The builder never writes MMIO; reset reuses the caller's memory
only after its owner confirms that no device fetch remains.

`bcm2711_rpivid_phase1.c` validates the sealed command size, two disjoint PU and
coefficient scratch regions, 38-bit device-address bounds, height and 64-byte
encoded strides. It emits no data during preparation. Start snapshots the
current IRQ130 active1 dispatch, writes `PUWBASE`, `PUWSTRIDE`, `COEFFWBASE`,
`COEFFWSTRIDE`, then `CFNUM`, and writes `CFBASE` last. Poll never trusts a
stale IRQ: it requires a new active1 dispatch before reading `CFSTATUS`,
`CFNUM` and `STATUS`, and matching command count plus `CFSTATUS == CFNUM` marks
completion. PU/coefficient exhaustion returns `-ENOSPC`; count, read or status
failures latch FAULT.

Failure before the final `CFBASE` write is recoverable with `recover_close`
because no start was issued. Failure during or after `CFBASE`, timeout, or an
incomplete/overflowed completion retains `busy` and FAULT; recovery refuses to
clear it until an external owner can prove the decoder stopped. The Pi 4B
`RASPI4B_RPIVID_PHASE1` adapter independently restricts direct writes to the
six launch registers and reads to `CFSTATUS`, `CFNUM` and `STATUS` inside the
exact HEVC window.

Host ASan/UBSan adds seven command-buffer and seven phase-1 source mutations;
RPiVid now has 30 reverse controls. `--rpivid-command-test` prints
`RPIVIDCMDTEST` after building, rejecting privileged windows, sealing and
cleaning the memory buffer, verifying the encoded phase-1 plan and binding the
native adapter to the current DTB without any MMIO. It does not invoke
`phase1_start`. The evidence image uses 858 unique source files; ELF/raw
SHA-256 values are
`aa83d4eac5132d1e2143ad60906f56e8715158878d24bd9be8883a7303d0256b` and
`579501cab89e0415b109fd19b4f5ebfbcb7eabfe517df4886887be429edc3224`.
All three ARM64 ELFs have zero unresolved symbols; default hardware/QEMU
contain no RPiVid symbols or `RPIVIDCMDTEST`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-phase1-20261222-arm64`.
No hardware command was launched, so completion, interrupt delivery, buffer
exhaustion and HEVC decode remain unverified (`hardware_verified=false`).

## HEVC CABAC probability initialization

`bcm2711_rpivid_hevc_prob.c` implements the normative ITU-T H.265 9.3.2.2
context-initialization calculation for the 154 CABAC probability values. Slice
types B/P/I and `cabac_init_flag` select the three normative init tables using
the same hardware mapping as the public RPiVid driver: I always selects table
0, while P/B select table 1 or 2 according to CABAC init. Slice QP must be
0..51; invalid types and out-of-range QP fail without publishing a snapshot.

The negative probability pre-state uses an explicit two's-complement fold, and
values above the hardware ceiling are reduced to 124/125. The 154 bytes are
zero-padded to 156, packed as 39 little-endian words, and written to
`0x1000..0x1264`. The final command is `RPI_TRANSFER = PROB_BACKUP (0x14500)`.
`bcm2711_rpivid_command_append_batch` validates every address and remaining
capacity before writing; a full or invalid batch changes neither the existing
commands nor the output snapshot.

Host ASan/UBSan compares all 39 words against independent vectors for I QP26,
P QP22, P CABAC-init QP37, B QP0 and B CABAC-init QP51. Seven probability source
mutations are rejected, bringing the RPiVid total to 37 reverse controls.
`--rpivid-command-test` also computes the I QP26 vector before its no-MMIO
report. The 859-file evidence image has ELF/raw SHA-256 values
`71f86762d7c16cbb94b33f7e206b39feaa8f3f8cb3795cea4de99889eaecc967` and
`7e5022277e66dd0251336dd077c3a0ad3fe1f1cf4356346735810adfcfefce94`.
All three ARM64 ELFs have zero unresolved symbols; default/QEMU contain no
RPiVid symbols or `RPIVIDCMDTEST`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-hevc-prob-20261222-arm64`.
These values remain command-memory preparation only; no hardware probability
register was loaded or validated on a Pi 4B (`hardware_verified=false`).

## HEVC bitstream FIFO commands

`bcm2711_rpivid_hevc_bitstream.c` translates the slice-visible byte range into
the four RPiVid commands used by the public driver: `BFBASE=address>>6`,
`BFNUM=bytes`, `BFCONTROL=offset|STOP`, then `BFCONTROL=offset|USE_EMU`.
`address` includes the source byte offset; `offset` is its low six bits, so even
an unaligned direct DMA source maps to the matching FIFO offset. Direct DMA is
accepted only inside the 38-bit hardware range and validated against the CPU
source length. The bit count is rounded up to bytes before subtracting the
slice byte offset, matching retained start codes/trailing bits.

When no direct DMA address is supplied, the encoder copies into a caller-owned
64-byte aligned bounce region. Each slice consumes its cache-line-rounded
length, so subsequent slices advance deterministically by 64-byte units. The
unused tail is zeroed and cleaned through the command session's native cache
flush before any command is exposed. Capacity, command-state, source-range and
overflow checks occur before copy/flush. The command batch is atomic; flush
failure latches bounce FAULT, and reset can discard all copied data without
replaying a command.

Host ASan/UBSan verifies direct unaligned addressing, emulation-prevention on
and off, offset/bit-size rounding, bounce bytes and zero tails, consecutive
bounce addresses, command-capacity failure without copy, flush failure and
state transitions. Seven source mutations are rejected, bringing RPiVid to 44
reverse controls. `--rpivid-command-test` appends one four-byte direct packet
to its 23 sample commands, then verifies all 27 before sealing, for a 216-byte
payload padded to 256 bytes. The 860-file evidence image has ELF/raw SHA-256
`fe067d1f52a6cad0b3267369b7e4ad403b0d96c98073c68f88fea08e8a2e7bc8` and
`d3d313313d4630f83bb6dfabdee9e9d092b914b12e4004a71226d4ce56697dfb`.
All three ELFs have zero unresolved symbols; default/QEMU contain no RPiVid
symbols or `RPIVIDCMDTEST`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-bitstream-20261222-arm64`.
No device fetched a bitstream or produced pixels (`hardware_verified=false`).

## Strict baseline HEVC SPS parser

`bcm2711_rpivid_hevc_sps.c` parses a complete Annex-B-free SPS NAL unit without
allocating an RBSP copy. A streaming reader removes `00 00 03` emulation
prevention bytes, reads bitfields and Exp-Golomb values with overflow bounds,
and requires exact RBSP trailing bits with no residual bytes.

The baseline validates the two-byte NAL header, VPS/sub-layer counts, full
general and sub-layer profile/tier/level reserved bits and profile-specific
constraint layouts, SPS id, chroma format, dimensions and conformance crop,
bit depths, POC width, per-layer DPB/reorder/latency values, coding-block and
transform-block sizes, transform hierarchy depths, and AMP/SAO/temporal
MVP/strong-smoothing flags. Parsed output is published only after trailing-bit
validation. Truncation, forbidden/reserved/trailing violations and inconsistent
crop or block geometry leave output unchanged. Up to 16 explicit or predicted
short-term RPS are parsed into ordered negative/positive POC deltas and used
flags. An SPS predicted set references the preceding set, applies the signed
`delta_rps`, optional `use_delta_flag`, and derived current-picture delta, then
validates signed deltas and the 16-picture bound. Up to 32 long-term SPS
candidates are parsed after the short-term sets. Scaling-list data, PCM and
extensions return `-ENOTSUP` instead of being skipped heuristically.

Host ASan/UBSan parses a fixed 27-byte NAL containing real emulation-prevention
bytes and a generated profile-5/sub-layer/10-bit/1920x1080/crop vector. It
checks all published fields, invalid NAL/truncation/crop/range cases and atomic
unsupported-structure rejection. Ten source mutations are rejected, bringing
RPiVid to 151 reverse controls. Current evidence ELF/raw SHA-256 is
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` and
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`.
All three ARM64 ELFs have zero unresolved symbols; default/QEMU contain no
RPiVid symbols or `RPIVIDCMDTEST`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-sps-rps-20261222-arm64`.
The parser has not processed an on-device stream or produced HEVC output
(`hardware_verified=false`).

## Strict baseline HEVC PPS parser

`bcm2711_rpivid_hevc_pps.c` parses an Annex-B-free PPS NAL against its parsed
SPS. It validates PPS/SPS ids, slice-header flags, default L0/L1 refs, signed
QP offsets, CU-QP delta, weighted/transquant flags, tile/WPP, deblocking,
parallel merge and extension flags. Tile grids expand to actual CTB widths
and heights for uniform or explicit layouts; up to 16 columns and rows are
accepted. Scaling-list data and PPS extensions return `-ENOTSUP`; invalid
ranges, zero final tiles, mismatches, truncation and trailing violations do
not publish output.

ASan/UBSan verifies a complete no-tile PPS, explicit 2x2 tiles, uniform 2x3
tiles, range/association rejection and atomic unsupported-structure failure.
Seven PPS mutations are rejected, bringing RPiVid to 58 reverse controls. The
862-file evidence image has ELF/raw SHA-256
`b88b945b2439dcdba95823a64b08722909bc35dcd67e8f5eb289c0d28297ccfc` and
`315aaabae21b0ad51fa46d73491061946efbc8bb214ceb2b93775c56f37412bc`.
All three ELFs have zero unresolved symbols; default/QEMU contain no RPiVid
symbols or `RPIVIDCMDTEST`. Evidence: `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-pps-20261222-arm64`.
No device has consumed the PPS (`hardware_verified=false`).

## I-, P- and B-slice header parser

`bcm2711_rpivid_hevc_slice.c` parses the defined VCL NAL types in the current
subset against the parsed SPS/PPS. IDR_W_RADL and IDR_N_LP I-slices have no
POC or reference-picture-set syntax. Other I-slices, P-slices and B-slices parse
POC LSB, an SPS-selected or slice-local explicit/predicted short-term RPS,
bounded SPS/explicit long-term references with cumulative MSB cycles and
temporal-MVP state. A predicted slice-local set selects an earlier SPS set with
bounded `delta_idx_minus1`. P-slices further parse the L0 active-reference count,
fixed-width L0 reference-list modification, CABAC-init flag, collocated
reference, complete L0 weighted-prediction table and merge-candidate count.
B-slices add L1 active references and modification, `mvd_l1_zero_flag`,
collocated-list selection, the complete L1 weighted table and bidirectional
collocated-index rules. The parser validates
both active-reference counts against the used RPS entries and enforces the
H.265 weight, offset, denominator, collocated-index and merge ranges.

First slices record address zero; a later slice consumes the IRAP no-output
bit when applicable, optional dependent flag and fixed-width
`slice_segment_address`. Common validation covers NAL/PPS association,
reserved header bits, output/colour-plane syntax, SAO, slice QP offsets,
deblocking overrides, loop filter and WPP/tile entry points. Exactly aligned
header bits must be followed by slice data; output records its byte offset,
segment address and NAL bit size. Reserved NAL types and unsupported extensions
fail without publishing. The DPB-bound runner
accepts IDR, baseline P and baseline B and provides display-order output
through the DPB reorder API; the dedicated B hardware diagnostic is built but
has not yet run on a Pi 4B.

ASan/UBSan checks synthetic I/P/B headers, local and SPS-selected RPS, L0/L1
references, every P/B field, bidirectional weighted-prediction values, limits,
alignment, truncation and atomic rejection. A real 116-byte, 64x64 x265 two-frame stream
(`rpivid_x265_two_frame_black_64x64.h265`, SHA-256
`1f0e90e3d7ca04b585b1e37834a7a700cb7a3180495995be39e55ba26be116d3`)
exercises an IDR followed by a TRAIL_R P-slice with POC 1, a slice-local
negative RPS entry, temporal MVP, collocated L0 and weighted-prediction syntax.
A 133-byte x265 three-frame fixture
(`rpivid_x265_b_frame_black_64x64.h265`, SHA-256
`860762283ef88284d018900b7cef84bed313cbeb9efadca17eb9a81d4e0bc795`)
adds POC 2 P followed by POC 1 B with `-1/+1` used RPS entries, L1 collocated,
`mvd_l1_zero=0` and both weighted lists. Reorder/POC controls bring RPiVid to
205 reverse controls. The 870-file command
evidence ELF/raw SHA-256 values are
`0ed0994a902105d8ef56f9ee7ca5619d38333647e422500bb279f0d228f0d405` and
`ad3be5f305ecfbf2e56b63d97954e34a44767713b28ac7e6ed5fb19ce33e531e`;
decode evidence contains 875 files with
`654271f4413f7c6716648ea7e278103bc3ecc8e53116179d1698904bd34ab60f` and
`bdfc9e2f829d64a9411f4b7490eadd09f3bcab8c4207dc7e31813984d66e133c`.
The P diagnostic image has 875 files and 276 RPiVid symbols. Default
hardware/QEMU each contain 834 files, zero RPiVid symbols and no unresolved
symbols; all five ELFs have empty `nm -u`. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-reorder-20261222-arm64`.
No B picture has executed on hardware (`hardware_verified=false`).

## HEVC reference-list modification

P- and B-slice headers now consume the H.265 fixed-width `list_entry_lx`
values with `CeilLog2(NumPicTotalCurr)` bits after each present modification
flag. Every consumed entry must be below the number of used short-term RPS
pictures; truncation, mis-width encoding, out-of-range entries and omitted
B L1 entries remain atomic failures. Weighted-prediction tables are still
parsed by final list position after modification.

The DPB first builds the standard temporary L0 order (negative then positive)
and L1 order (positive then negative), then either takes the active prefix or
maps each explicit `list_entry_lx` into the final slot list. `no_backward_prediction`
and the collocated list/index use that final list. P/B job planning therefore
emits reordered DPB slots, full reference POCs and list-position weights together;
reordered entries may legally select the same reference more than once, matching
the parsed explicit mapping.

ASan/UBSan now covers P/B fixed-width parsing, 3-reference entry bounds,
independent L0/L1 flags, P and B reordering, collocated selection, invalid DPB
entries and a two-reference weighted B plan whose 92 commands carry slots,
POCs, weights and offsets in the requested order. Nine new mutations replaced
two obsolete refusal controls, bringing RPiVid to 212 reverse controls.
Six ARM64 evidence builds pass with no unresolved symbols: B diagnostic
875 files/279 RPiVid symbols, P diagnostic 875/278, command preview 870/230,
IDR diagnostic 875/277, default hardware and QEMU each 834/0. B diagnostic
ELF/raw SHA-256 values are
`f0c456d262e79c850f7bc2eefa3d2273c8c442e41b9c0c3ce4014c1742baa2ba` /
`7ed1c81f78b0d4c3b4365dd6ee4867878f57bcd28b9be24bf91849f31240426f`.
Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-list-modification-20261222-arm64`.
No real P/B frame has been produced, so `hardware_verified=false`.

## Predicted short-term RPS

SPS short-term RPS sets after the first now carry the H.265
`inter_ref_pic_set_prediction_flag`. Prediction reads the signed delta,
`used_by_curr_pic_flag` and optional `use_delta_flag` bits for every source
entry plus the shifted current-picture slot. The derived set preserves the
specified ordering of shifted positive, current and negative entries for S0,
and the reverse traversal for S1. Slice-local prediction first consumes
`delta_idx_minus1`, bounds it to an earlier SPS set and derives the same
negative/positive arrays before active-reference and DPB planning.

ASan/UBSan covers SPS prediction from the previous set, negative and positive
delta directions, skipped optional deltas, signed overflow and 16-entry bounds,
slice-local prediction from a selected SPS set, reference-index rejection and
atomic failure. Eight new source mutations bring RPiVid to 220 reverse
controls. Six ARM64 evidence builds pass with no unresolved symbols: B/P/
command/IDR diagnostics contain 875/875/870/875 sources and 284/283/235/282
RPiVid symbols, while default hardware/QEMU each contain 834 sources and zero
RPiVid symbols. B diagnostic ELF/raw SHA-256 values are
`f8a03239ead0e0d7739868174584fa64c02d632f89a8332611b926c7afd335d2` /
`96a1c43676c4e630147ac9d355d96f869698713c8d3e7d8412aa8bc32475f7a4`.
Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-predicted-rps-20261223-arm64`.
No camera or real encoded stream has exercised this path on hardware, so
`hardware_verified=false`.

## Long-term reference pictures

The SPS stores up to 32 `lt_ref_pic_poc_lsb_sps` candidates and their used
flags. A non-IDR slice consumes the bounded candidates in SPS order followed by
explicit POC-LSB entries, accumulating `delta_poc_msb_cycle_lt` within each
group. The current set is limited to 16 entries and its combined short-term and
long-term picture count is bounded by the 16-slot hardware DPB. Used long-term
pictures contribute to the fixed-width reference-list modification domain.

DPB preparation calculates the full long-term POC from the current POC MSB and
cycle when the MSB-present flag is set, or uses the coded LSB directly. Every
current long-term entry is matched to an existing reference slot and protected
from removal. Commit records short-term and long-term marking separately.
`RefPicListTemp0` receives long-term used pictures after short-term before/after
entries; `RefPicListTemp1` does the same after its before/after order. Explicit
modification, `no_backward_prediction`, collocated selection and job messages
therefore all consume the same final list.

Host coverage includes the 32/33 SPS boundary, SPS and explicit slice entries,
cumulative MSB cycles, list-modification counts including long-term references,
POC-wrap matching, the no-MSB path, long-term marking and a 76-command P plan
with descriptors for short-term slot 3/POC 17 and long-term slot 0/POC 0.
Eight new mutations bring RPiVid to 228 reverse controls. Six ARM64 evidence
builds pass without unresolved symbols: B/P/command/IDR diagnostics contain
875/875/870/875 sources and 287/286/238/285 RPiVid symbols; default hardware
and QEMU each contain 834 sources and no RPiVid symbols. B diagnostic ELF/raw
SHA-256 values are
`bcdf7d84fa0bb01d1131b60b6b45391b017478605b2880667573e477d26da0c0` /
`7754ab2c3c49f002814328a7de50b0692fb744497c020f1e1b12226ed8dec63d`.
Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-long-term-refs-20261223-arm64`.
No real stream has exercised long-term references on hardware, so
`hardware_verified=false`.

Pi Linux `rpivid_h265.c` sets reference-descriptor bit 4 when the selected DPB
entry is long-term. `rpivid_pred_reference_messages` now matches each final
list slot against the current used long-term plan and includes that bit with
the existing weighted bits. The P verification plan therefore emits 0x0063
for weighted short-term slot 3/POC 17 and 0x0070 for weighted long-term slot
0/POC 0. One mutation that omits the flag is rejected, bringing RPiVid to 229
reverse controls. Current B diagnostic ELF/raw SHA-256 values are
`8e69fabcd4cd2d8cfbcbb39e6c8294e205a4c357ce04ffa5f013b4f34f9aeb14` /
`b472f04c3281a1f93c10db60a86b2d4f92c29988da7bb2ad2c181b133ff31267`.
Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-lt-descriptor-20261223-arm64`.
No real long-term reference stream has run on hardware (`hardware_verified=false`).

## DPB selection and P reference program

`bcm2711_rpivid_hevc_dpb.c` owns a fixed pool of one to 16 non-overlapping,
64-byte-aligned RPiVid output slots with optional auxiliary storage. Preparation
is side-effect free: it derives the full POC including MSB wrap, validates every
short-term and long-term RPS pictures by full POC, builds temporary lists with
long-term used references after short-term entries, applies optional P/B list
modifications, computes `no_backward_prediction`
across every final active list, resolves collocated
from the selected L0 or L1 list and its auxiliary surface, and reserves a reusable output slot. Commit validates the
plan generation, drops prior pictures according to an IDR reset, retains every
current RPS picture and marks the current picture reference/output state.
Releasing output keeps referenced pictures resident; stale plans and missing or
overlapping surfaces fail atomically.

The single-slice P/B path in `bcm2711_rpivid_hevc_job.c` accepts a first
independent prediction slice, either on one tile, a planar tile grid, or an
entropy-sync WPP picture. Tile and WPP flags remain mutually exclusive; the
entry-point count must match the tile count minus one or the WPP row count minus
one. It derives the Linux RPiVid command word, DPB-slot/POC reference
descriptors, `no_backward_prediction`, collocated flag, weighted-prediction
words and filter/QP words. The dynamic slice-message header is followed by the
optional 1016 scaling-factor writes and then the same tile/WPP geometry and
probability-pause sequence used by IDR jobs. For the real x265 P frame without
tiles this produces 11 slice messages and 68 phase-1 commands; weighted
prediction disabled produces five messages and 62 commands. A scaled four-tile
2x2 P picture with a partial final column produces 1102 commands, a four-tile
2x2 B picture produces 100, and a 4-by-2-CTB WPP P picture produces 78.
Dependent P/B slices are handled by the multi-slice prediction-picture API
below with the same bounded per-row/per-tile inheritance rules as IDR.

The B path consumes both DPB lists. Its Linux command word selects type 3,
encodes L0/L1 counts, merge candidates, bidirectional backward-prediction and
collocated-list state, then emits each list's slot/POC descriptors and weight
messages. For the real three-frame B fixture, L0 selects DPB slot 0 (POC 0),
L1 selects slot 1 (POC 2), `no_backward_prediction` is false, and the result is
19 slice messages and 76 phase-1 commands. The B slice register carries both
active counts and `mvd_l1_zero`; phase-2 keeps both referenced surfaces plus
the L1-selected collocated auxiliary address.

`bcm2711_rpivid_hevc_pred_picture_command_count()` and
`bcm2711_rpivid_hevc_pred_picture_append()` accept one to 17 independent P or
B slices in either planar-tile or WPP mode. Each slice derives its own Linux
prediction messages from the shared picture-level DPB state; the first scaling
block is inserted once after its dynamic header. Subsequent slices repeat
bitstream, probability, message, SPS/PPS and entry commands while row/tile
completion follows the existing multi-slice geometry. The append preflight
requires every slice to resolve to the same DPB generation, current slot, POC,
RPS, long-term state, reset/output flags, reference surfaces and collocated
selection. `bcm2711_rpivid_hevc_dpb_prepare_slice()` resolves non-first
independent slices without weakening the original first-slice-only
`bcm2711_rpivid_hevc_dpb_prepare()` API. The runner exposes the same path via
`bcm2711_rpivid_hevc_job_prepare_prediction_frame()` and still commits the DPB
only after hardware completion. Real x265 WPP `slices=2` P and B fixtures
exercise 11- and 9-message slices, scaling at 1184 commands, and a two-slice
2x2 tile P picture at 152 commands. A four-slice WPP chain (independent row
followed by three dependent rows) inherits the 11-message prediction state and
plans 168 commands; dependent WPP rows use PROB_RELOAD without BEGINTILEEND.
A tile vector with an independent section, an in-tile dependent section and a
later independent section plans 178 commands and omits probability/QP/
BEGINTILEEND for the dependent segment.

`bcm2711_rpivid_hevc_dpb_take_output()` holds pending outputs until their count
exceeds the active SPS `max_num_reorder_pics`; it then returns the oldest
display epoch and smallest POC. `flush_output()` provides the explicit
stream-end drain. Output consumption clears only the pending-output flag, so
referenced surfaces remain resident. The real three-frame sequence yields
display order IDR(0), B(1), P(2) even though decode order is IDR(0), P(2),
B(1). IDR commits increment the display epoch so an open prior sequence is
ordered before the reset sequence.

`bcm2711_rpivid_phase2_prepare_references()` and its start wrapper consume the
same 16-slot mapping. Valid reference slots fill REFBASE with their Y/C base
addresses, unused slots keep the current-output alias, CURRPOC receives the
full signed POC, and COLBASE receives the selected collocated auxiliary
address while MVBASE receives the current output auxiliary. The original
IDR-only prepare/start APIs remain compatible.

ASan/UBSan covers real IDR-to-P-to-B progression and display output order,
two-reference L0/L1 order and
collocated selection, POC wrap, output release/reuse, IDR no-output flushing,
stale plans, missing and overlapping surfaces, non-reference pictures,
weighted/unweighted P and B commands, capacity rejection and the complete
80-write phase-2 mapping. Reorder controls bring RPiVid to 205 reverse
controls. Command evidence contains 870 source files with ELF/raw SHA-256
`0ed0994a902105d8ef56f9ee7ca5619d38333647e422500bb279f0d228f0d405` and
`ad3be5f305ecfbf2e56b63d97954e34a44767713b28ac7e6ed5fb19ce33e531e`;
decode evidence contains 875 files with
`654271f4413f7c6716648ea7e278103bc3ecc8e53116179d1698904bd34ab60f` and
`bdfc9e2f829d64a9411f4b7490eadd09f3bcab8c4207dc7e31813984d66e133c`.
The command and decode ELFs contain 228 and 275 RPiVid symbols; default
hardware/QEMU each contain 834 files, zero RPiVid symbols and no unresolved
symbols. The archived record is
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-reorder-20261222-arm64`.
The legacy single-surface runner entry points remain IDR-only; the DPB-bound
runner supports IDR/P/B and display output order, while B hardware execution
remains unverified (`hardware_verified=false`).

## DPB-bound multi-surface runner

`bcm2711_rpivid_buffers.c` accepts `output_count` from one to sixteen. Slot
zero retains the original `output`/`aux` fields and single-surface behavior;
additional output and optional auxiliary regions are independently allocated,
zeroed, cache-discarded, invalidated and released. Accessors resolve any slot,
and an invalid slot or an extra-allocation/address failure cannot leave a
partially published workspace.

`bcm2711_rpivid_hevc_job_runner.c` adds a DPB-bound initialization and frame
preparation path while preserving the legacy IDR APIs. Preparation resolves
the DPB plan before choosing a hardware output slot, builds either the IDR or
P command stream, maps the selected references in phase-2, and retains the
plan without committing DPB state. Submission and phase-1 completion do not
change the DPB. Only after phase-2 completion does the runner invalidate that
specific output/auxiliary surface and atomically commit the pending plan;
builder failures, timeout, fault and close-before-completion leave the DPB
unchanged. The real x265 IDR→P sequence drives slot 0 then slot 1, validates
the 60/68-command phase-1 plans and both 80-write phase-2 plans, including the
slot-0 reference address, full POC, current MVBASE and collocated COLBASE.

ASan/UBSan covers two-surface allocation, extra allocation/address rollback,
accessor bounds, per-slot invalidation, full IDR→P completion, uncommitted
prepare close, capacity/alias faults and DPB reference masks. Four buffer and
four DPB-runner mutations bring RPiVid to 187 reverse controls. Command
evidence contains 870 files with ELF/raw SHA-256
`48174e1863d0fc5271ac6674eb192cd25706227c0a62551959f47a029915b820` and
`7a56d3ab1f00163fe999870399d697a7def8f94fc05b479ea5d4872cedfd52b4`;
decode evidence contains 875 files with
`9f535a6f653bab17081576067391618e98808073ab9c2b540826d2eda3c31947` and
`7675ae310db40d9dc0c052ebd5934aeb3ffccbc0c953b8e946d0f6b3bd26fc7f`.
The command/decode ELFs contain 218/265 RPiVid symbols; default hardware/QEMU
contain 834 files each with zero RPiVid symbols and no unresolved symbols.
Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-runner-20261222-arm64`.
No Pi 4B diagnostic yet initializes two surfaces or submits the P frame, so
real hardware P output, B pictures and display reordering remain unverified
(`hardware_verified=false`).

## Dedicated two-surface IDR-to-P diagnostic

`--rpivid-p-decode-test` builds a Pi 4B-only image containing the fixed 116-byte
two-frame x265 fixture. The diagnostic allocates two real output and auxiliary
DMA surfaces, initializes a two-slot DPB, and runs the DPB-bound runner twice.
The IDR must settle in slot 0 with generation 1, 60 phase-1 commands and an
80-write phase-2 plan. The P picture then references slot 0, targets slot 1,
uses 68 phase-1 commands and the reference-aware phase-2 mapping, and must
commit generation 2. The diagnostic verifies both 64x64 black outputs and
rechecks slot 0 after P to prove the reference output was preserved.

A 15-second PM watchdog covers both jobs, each with the existing two-second
bounded poll. Healthy completion restores the runner, phase controllers,
buffers, IRQ, HEVC clock and watchdog. Any unconfirmed hardware stop retains
the DMA memory and watchdog for reset. QEMU and ordinary images reject the
option; the image has been built for ARM64 but has not run on a Pi 4B.
The five archived evidence images are the P diagnostic (875 source files,
266 RPiVid symbols, ELF/raw
`264f9122f9d95ea96806f37d785120c51067304004fcc8712732d42c6ca4a518` /
`957ea417a31a65a95d478dbe627f7b2fb15b7be1f06b3a38e53dd0538072bd30`),
command preview (870 files, 218 symbols,
`e4dbac1647ecd5e9971555c49781cde0fb475918a9c1a108df6cd71c21036cfe` /
`7024c92944a619b13bfeb53403f5f6d883c252b7851cbb08490fb2c880f44a63`),
IDR diagnostic (875 files, 265 symbols,
`30ec57d79e35903d4e445839a7acb3655b72402807cbcae895fe403bbd7a4dc8` /
`8a2ab567e16585209a6365207cd8702c7fd71a8ed407be1a12f0bb5094f3aed0`),
default hardware and default QEMU (834 files each, zero RPiVid symbols). All
five ELFs have no unresolved symbols. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-p-decode-20261222-arm64`.
No Pi 4B run has produced P-frame pixels, so `hardware_verified=false`.

## Dedicated three-surface IDR-to-P-to-B diagnostic

`--rpivid-b-decode-test` builds a Pi 4B-only image containing the fixed 133-byte
three-frame x265 fixture and allocates three output/auxiliary DMA surfaces.
Through one two-slot-initialized-into-three-slot DPB it submits IDR POC 0
(60 commands), P POC 2 (68 commands) and non-reference B POC 1 (76 commands),
each with an 80-write phase-2 plan. Reorder-delay checks require no output
after IDR, IDR output after P, B output before P, and a final flush of P.
After B the diagnostic rechecks all three black outputs so both referenced
surfaces and the new non-reference surface are proven intact.

The 15-second PM watchdog covers all three bounded jobs. Healthy completion
restores runner, phase controllers, three surfaces, IRQ, HEVC clock and
watchdog; unconfirmed hardware stop retains memory and watchdog for reset.
QEMU and ordinary images reject the option. The six archived evidence images
are B diagnostic (875 files, 277 RPiVid symbols, ELF/raw
`26aba8fbea363ed6e2e2ed379341a4ac9263c65f756c75e1f4807a15d4d27db9` /
`8380ace5d64a53186c75282f40af1848121a54c789f6e908fdf2f505b6513a6f`),
P diagnostic (875, 276,
`7a482fc80e493ef69108c6b458ccfe7a1afd67dc985008e83b4b195e63ed2499` /
`f411f0bb397f5e5c76d4fd982d19046275b03fc76b26db1b365238e7c598c05f`),
command preview (870, 228,
`19184c4ba5f5b969861d6703a55add42871e127d1fa61fde9095df7b32e747fc` /
`0a712206f543998645ee9b0ee541233abb7e2adf7c7fa08a7a2cabbb9cef4664`),
IDR diagnostic (875, 275,
`4dbcb13c5b18600fff340f3f607b6e44fb5430f845403c4c169e7a02d30e19cc` /
`c63fd4d330341485a6f450795c44565781d648a1e49cd8886f7eb430137f96db`),
and default hardware/QEMU (834 each, zero RPiVid symbols). All six ELFs have
no unresolved symbols. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-b-decode-20261222-arm64`.
The B diagnostic has not run on a Pi 4B, so `hardware_verified=false`.

## Executable baseline IDR phase-1 job

`bcm2711_rpivid_hevc_job.c` combines parsed SPS/PPS/slice with probability and
bitstream encoders to emit the 60 ordered commands for one 8/10-bit 4:2:0
IDR I-slice with one tile and WPP disabled: 4 bitstream, 40 CABAC
initialization/backup, 4 slice-message, 4 SPS/PPS/start, 7 tile/entry and one
final status. QP includes bit-depth offset; tile and status encoding use full
CTB width/height. Direct DMA or bounce is supported. Unsupported modes fail
before commands are written; bounce flush failure leaves zero commands.

ASan/UBSan compares all 60 commands against golden values, includes 8/10-bit
and 2-CTB cases, capacity rejection and flush rollback. Seven job mutations
are rejected, bringing RPiVid to 72 reverse controls. The 864-file evidence
ELF/raw SHA-256: `eeacf1462bf706126ff8ec153aad08ab0fa1f79e5e0fdbb296ffc93facb1cf99`
and `47e0ade2fe1af491c2cdc5a23b66486d1e1dfb50a00d42e071fa247b801c7387`.
Default/QEMU have no RPiVid symbols; all ELFs have zero unresolved symbols.
Evidence: `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-job-20261222-arm64`.
The job is not submitted to hardware (`hardware_verified=false`).

## Wavefront IDR phase-1 jobs

`bcm2711_rpivid_hevc_idr_command_count()` extends the same IDR job builder to
HEVC entropy-coding sync (WPP). A picture without WPP retains the 60-command
tile plan. With WPP, the up-to-17-row subset emits the 59 fixed bitstream,
probability and initial-entry commands, then for each additional CTB row a
status/PROB_RELOAD/TILESTART/TILEEND/SLICE/QP/MODE/CONTROL entry. Widths above
two CTBs add the Linux pause sequence before each row: STATUS, PROB_BACKUP,
MODE and CONTROL. The last row adds a final pause when required and completes
with one status command. Thus a 256x256, 64-CTB picture with four rows produces
100 commands, while the unbounded geometry is rejected with a zero count.

The row entries preserve Linux column/row ordering: TILEEND carries `row<<16`,
the initial entry has no row offset, row modes mark the last picture row, and
SLICE carries full CTB width plus the full or partial height for each row. The
final pause uses mode `0x70000`; other inter-row pauses use `0x30000`. Phase-2
needs no WPP-specific register because `NUMROWS` already describes the CTB
rows, so the phase-2 planner accepts WPP. Runner preparation sizes the command
buffer from the exact count instead of a fixed 60-command assumption.

`tests/media/fixtures/rpivid_x265_wpp_idr_256x256.h265` is a 139-byte x265
8-bit 4:2:0 IDR stream with WPP enabled, three entry-point offsets and SHA-256
`f961c51a118837ae4e81f4690e1368ac69156c93be9812a83a6387c6a6a3c888`.
The host ASan/UBSan test validates all 100 commands, non-aligned 200-pixel-high
partial-row height 8, the 17-row bound, malformed entry-point rejection and
the phase-1/phase-2 plans. Seven WPP source mutations are rejected, bringing
RPiVid to 103 reverse controls. The 869-file command evidence ELF/raw SHA-256
is `4b8a7bab3c1cadbea59cbb603cb8f4f117578854a9d9156fa1849c646893cb0d` /
`e666e38874763ab87367a68db3389d43668f554ff812e6be6504dd2fe92bb686`.
The 874-file decode evidence ELF/raw SHA-256 is
`f40e8eeb318a5f7c02f35d4b072031f017eba974a4cfcd5749e88800147b8af8` /
`49fd2258e0d520dae6bc6ee11c9534c9c9976bcfaf1c39ff1e83e979fdaf7dd4`.
Default hardware/QEMU images have no RPiVid symbols, and all four ELFs have zero
unresolved symbols. Evidence:
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-wpp-20261222-arm64`.
The 60-command decode diagnostic remains unchanged and WPP has not run on a Pi
4B (`hardware_verified=false`).

## Planar tile-grid phase-1 jobs

The same IDR job builder accepts the PPS tile grid expanded by the parser. It
validates that every tile column and row is nonzero and sums exactly to the
picture CTB dimensions, then plans a full-picture single slice in raster tile
order. One tile keeps the 60-command baseline; every extra tile adds eight
commands: STATUS for the previous tile end, PROB_RELOAD, TILESTART, TILEEND,
SLICE, QP, MODE and CONTROL for the next tile. A four-tile 2x2 picture therefore
emits 84 phase-1 commands.

The initial entry includes BEGINTILEEND and uses the first tile's end while
each later entry advances the column and row origin. TILEEND, TILESTART and
CONTROL carry inclusive CTB coordinates; MODE uses the tile pause value
`0xffff` and sets the picture-right/bottom bits from the individual tile end.
SLICE uses the full CTB size for interior boundaries and the exact partial
width or height only when a tile reaches the picture edge. Simultaneous tile
and WPP flags, malformed grids and a missing tile entry-point offset are
rejected before commands are written. Phase-2 accepts tiles because Linux does
not emit a separate tile register there; `NUMROWS` still describes the CTB
rows.

`tests/media/fixtures/rpivid_kvazaar_tiles_idr_512x256.h265` is a 351-byte
8-bit 4:2:0 IDR stream produced by Kvazaar 2.3.2 (upstream commit
`e5f407fb94639e54ad9be62013d692dd0445fbbf`). It is 512x256, CTB64, with a
uniform 2x2 grid (4+4 CTB columns, 2+2 CTB rows) and three entry-point offsets;
SHA-256 is
`c1dd21728792db406158bf860c3711b78b39c068f74655b8410e1d6712878386`.
The ASan/UBSan stream test checks all 84 commands, non-uniform tile dimensions,
a 500x200 picture with partial final tile width 52 and height 8, malformed
sums, missing entry points and the tile/WPP conflict. Eight tile source
mutations are rejected, bringing RPiVid to 111 reverse controls. The 869-file
command evidence ELF/raw SHA-256 is
`bbc05f3cff328f2e28457ce4ed18321f9684f4c24af0e339fbbe77eea02f2567` /
`324794e0ff57847ab356c6d047bb7fc5a99bed6daa6e586a1ae88c05241d7121`; the
874-file decode evidence is
`4d7435307a5905517af2af1a5a3798034572b31d77e631fcbed7ef3e8ba4a1c8` /
`ae667721d5b519844455bbd94d521c646875896f0d64800d588a6a2b7773b101`.
Default hardware/QEMU images have no RPiVid symbols and all four ELFs have no
unresolved symbols. Evidence:
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-20261222-arm64`.
The fixture and tile planner have not run on a Pi 4B (`hardware_verified=false`).

## Multi-slice WPP IDR pictures

`bcm2711_rpivid_hevc_picture_command_count()` and
`bcm2711_rpivid_hevc_picture_append()` assemble a picture from one to 17
independent IDR I-slices whose raster segment addresses begin at successive
CTB rows. The first slice must start at row zero; every later slice must be
non-first, have a strictly increasing row-aligned address, and carry exactly
its row span minus one entry-point offset. NAL headers, all DMA/bounce ranges,
bounce capacity and total command capacity are preflighted before any command
or bounce cursor changes.

The command order follows Linux `wpp_end_previous_slice` and
`wpp_decode_slice`. Before a later slice, entries are filled through the final
row of the previous slice using that slice's QP and SAO state; widths above two
CTBs add the final pause and the boundary writes the previous-slice status.
Each slice then emits four bitstream commands, 40 probability commands, the
slice-message block with `slice-id<<8`, SPS0/SPS1/PPS/SLICESTART for its row, and
the 15-command initial WPP entry. The final slice fills remaining rows, pauses
when required and writes the picture-end status. A late flush or append
failure restores the published command count and bounce cursor.

The job runner exposes `bcm2711_rpivid_hevc_job_prepare_picture()` with the
same phase-1/phase-2 state machine.
`tests/media/fixtures/rpivid_x265_slices_wpp_idr_256x256.h265` is a 159-byte
x265 stream generated with WPP and `slices=2`; its two IDR_N_LP NALs start at
CTB addresses 0 and 8, each with one entry-point offset. The job contains 152
commands and has SHA-256
`dde8af419b3aaa7709753647070ba89de6202aa9dbc1638044934c77ece4c538`.

ASan/UBSan checks the exact cross-slice order, per-slice QP/SAO and slice-id,
both bitstreams and probability reloads, invalid row alignment/address/entry
point counts, direct and bounce range failures, late provider rollback and
runner phase-1→phase-2 completion. Thirteen new parser/builder mutations are
rejected, bringing RPiVid to 124 reverse controls. The 869-file command
evidence ELF/raw SHA-256 is
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` /
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`; the
874-file decode evidence is
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` /
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`.
Default hardware/QEMU images retain zero RPiVid symbols and all four ELFs have
zero unresolved symbols. Evidence:
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-multislice-20261222-arm64`.
Non-row-aligned WPP boundaries and non-IDR pictures remain unsupported
(`hardware_verified=false`).

## Dependent WPP slice segments

The slice parser now records `dependent_slice_segment`. A dependent segment
contains the IRAP no-output bit, PPS id, dependent flag, fixed-width segment
address, entry-point offsets and byte alignment; its slice QP, SAO, deblocking
and message state are inherited from the preceding independent segment. The
WPP picture planner accepts a dependent chain only when PPS dependent segments
are enabled, the first segment is independent, and each dependent segment
covers exactly one CTB row with zero entry-point offsets.

For dependent WPP rows wider than one CTB, the command stream omits the
40-word probability initialization and writes one `TRANSFER=PROB_RELOAD`.
`SLICESTART` repeats the preceding independent segment's registered start,
while the new WPP entry uses the dependent segment's row in `TILEEND` and
`CONTROL`, omits `BEGINTILEEND`, and reuses inherited QP/SAO/message state.
This gives 19 commands per dependent row instead of 59 for an independent row.

`tests/media/fixtures/rpivid_kvazaar_wpp_slices_idr_256x256.h265` is a
332-byte Kvazaar 2.3.2 `--slices wpp` stream. Its first IDR_W_RADL is
independent at address 0 with three global WPP entry offsets; the next three
IDR_W_RADL segments are dependent at addresses 4, 8 and 12 with zero entry
offsets. SHA-256 is
`302d36d8e3e5fe85ee75d094218caf7cdaa6951431b3c055b81bc9fe467bd7c3`.
The picture needs 136 commands. Eight dependent-source mutations are rejected,
bringing RPiVid to 141 reverse controls. The 869-file command evidence
ELF/raw SHA-256 is
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` /
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`; the
874-file decode evidence is
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` /
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`.
Default/QEMU retain zero RPiVid symbols and all ELFs have zero unresolved
symbols. Evidence:
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-dependent-wpp-20261222-arm64`.
The path has not run on a Pi 4B (`hardware_verified=false`).

## Multi-slice planar-tile IDR pictures

The picture API also accepts planar tile grids when tiles are enabled without
WPP. Each independent slice must begin at an ordered tile origin and covers one
or more whole tiles. Up to 17 slices are accepted, and each slice's tile count
must match its parsed entry-point count plus one. The validator maps the fixed
width raster `slice_segment_address` back to the PPS column/row grid and
rejects addresses inside a tile or slices that do not advance tile order.

For a picture with S slices and T tiles, phase-1 needs `60*S + 8*(T-S)`
commands. Every slice repeats four bitstream commands, 40 probability
commands, the slice-id message block, SPS0/SPS1/PPS/SLICESTART and the initial
tile entry. Extra tiles inside that slice add STATUS(2), PROB_RELOAD and the
next TILESTART/TILEEND/SLICE/QP/MODE/CONTROL entry. Before a later slice, the
boundary writes STATUS(1) for the previous tile end; the final boundary writes
the picture-end status. Tile QP, SAO and slice constants remain tied to the
slice that owns each tile. DMA/bounce/command preflight and late-failure
rollback use the same picture transaction as multi-slice WPP.

`tests/media/fixtures/rpivid_kvazaar_tile_slices_idr_512x256.h265` is a
372-byte Kvazaar 2.3.2 stream generated with `--tiles 2x2 --slices tiles`.
Its four IDR_W_RADL slices have segment addresses 0, 4, 16 and 20, each with
zero entry-point offsets, and SHA-256
`7c00b35eca4bcdfc0d52919ef131b0ec9e6fd77c9c808bb8c04ee9b3d6b8694d`.
The job contains 240 commands. A second planning vector groups two tiles per
slice and verifies the 136-command form, including multi-tile step status,
reload, coordinates and boundary status. Nine tile-picture source mutations
are rejected, bringing RPiVid to 133 reverse controls.

The 869-file command evidence ELF/raw SHA-256 is
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` /
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131`;
the 874-file decode evidence is
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` /
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`.
Default hardware/QEMU images retain zero RPiVid symbols and all four ELFs have
zero unresolved symbols. Evidence:
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-tile-multislice-20261222-arm64`.
The real tile stream has not run on a Pi 4B (`hardware_verified=false`).

## Dependent tile segments

Within a tile grid, a dependent slice segment may continue inside the same
tile. It inherits the previous segment's QP, SAO, messages and SLICESTART,
writes no probability or QP command, omits BEGINTILEEND, and uses the actual
CTB coordinate in CONTROL while TILESTART/TILEEND remain the containing tile
bounds. The boundary STATUS points to the CTB immediately before the dependent
segment. For one independent tile slice followed by one dependent segment,
three remaining tile entries and final status, the bounded test vector is 102
commands. A new independent segment must still begin at a later tile origin.
Seven dependent-tile mutations are rejected, bringing RPiVid to 148 reverse
controls. Command/decode evidence hashes are
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` /
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131` and
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` /
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`.
No dependent-tile stream has run on hardware (`hardware_verified=false`).

Independent tile slices may also start inside an existing tile at a later CTB
address. They fully reload probability and registers, emit BEGINTILEEND/QP,
use the actual CTB in SLICESTART and CONTROL, and set the boundary STATUS to
the preceding CTB. A later independent segment in the same tile is bounded to
one tile segment with zero entry offsets, while tile-step count uses distinct
independent start tiles. The two-independent same-tile vector produces 144
commands and is covered by the tile test and the same-tile reverse control.
Command/decode evidence ELF/raw hashes are
`728c2ea9b05a72a4b2758d8282e54cdd447078edec1b2bf159ecee9b60275bbd` /
`14a967844d154d8152202e9f5e67d9c2d1e58df56ed5c6e93778577edca5e131` and
`a4d94075c24157b4e85c74807b0ef632a56c411d723a90abaeb200021db0984c` /
`9bf45ac0009d1b90c076acc8961730c6975fa0a791b8859be7e4be7171df4153`.
No arbitrary-start tile stream has run on hardware
(`hardware_verified=false`).

## Bounded phase-2 output controller

`bcm2711_rpivid_phase2.c` validates NV12_COL128/NV12_10_COL128 output geometry,
64-byte aligned surfaces, column stride, 32 MiB bound, chroma offset and, when
SPS temporal MVP is enabled, the COL128 auxiliary size/address. It emits the
Linux-compatible 80-write order: PU/coefficient reads, Y/C/stride, 16 reference
slots, CONFIG2/FRAMESIZE/CURRPOC, COL/MV stride/base, and NUMROWS last. The
reference-aware entry point replaces the safe same-output reference aliases with
DPB slot addresses and supplies the full POC and collocated auxiliary address.
The native Pi 4B adapter whitelists exactly those output/reference/config offsets.
Start snapshots active2 IRQ; completion requires a new dispatch. Pre-start
failure can recover safely, while final-write failure, timeout or bad IRQ state
retain busy/FAULT.

ASan/UBSan verifies all 80 values/offsets, 8/10-bit CONFIG2, 2 CTBs, temporal
MVP aux validation, output errors, IRQ completion and pre/final-write rollback.
Seven mutations are rejected, bringing RPiVid to 79 reverse controls. The
866-file evidence ELF/raw SHA-256 values are
`93e32ff86dbbbd44adbaff6643873737f6380c2c672ec73832062de639c3417a` and
`07069817ec1319709b68ce31989ef6cd6a5427950a79d550894ddb6c89784b67`.
Default/QEMU contain no RPiVid symbols; all ELFs have zero unresolved symbols.
Evidence: `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-phase2-20261222-arm64`.
The diagnostic prepares plans without MMIO; real output is unverified.

## Owned DMA workspace

`bcm2711_rpivid_buffers.c` owns aligned command, PU, coefficient, bitstream,
output and optional auxiliary allocations through injected allocator/cache
operations. It validates all six sizes before allocation, checks 38-bit aligned
device addresses, zeroes buffers, discards dirty cache state for device-written
regions, and rolls back every partial allocation/cache failure. Release frees
all blocks; output/aux invalidation helpers make completed device writes visible
to the CPU. The Pi 4B adapter uses `kmm_memalign(64)`, identity physical
addresses and ARM64 clean/invalidate operations.

ASan/UBSan covers success, every allocation/discard/address rollback point,
zero/optional aux, invalidation and invalid sizes. Seven buffer mutations are
rejected, bringing RPiVid to 86 reverse controls. The 868-file evidence ELF/raw
SHA-256 values are `03106d742287d48b65ca95322a736f41b019a84504284e3665d27ab078eb8a69`
and `dca97fa33739a86e33c030ab80d55865769252bb3ec72052ed2f6d05811cb750`.
Default/QEMU contain no RPiVid symbols; all ELFs have zero unresolved symbols.
Evidence: `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-buffers-20261222-arm64`.
No allocated buffer has been submitted to hardware (`hardware_verified=false`).

## Phase-1 to phase-2 job runner

`bcm2711_rpivid_hevc_job_runner.c` binds the owned workspace to the phase-1 and
phase-2 controllers. Prepare initializes/seals the 60-command buffer, prepares
PU/coefficient scratch and validates output/aux plans without touching hardware.
Submit starts phase-1; polling advances to phase-2 only after a new active1
completion, then completes only after a new active2 dispatch and invalidates
output/aux. Errors and timeouts retain busy/FAULT until explicit recovery.

ASan/UBSan drives the complete phase1→phase2 flow, verifies exact write counts
6 then 80, inactive IRQ rejection, preparation rollback, submit failure and
overflow recovery refusal. Seven runner mutations are rejected, bringing
RPiVid to 93 reverse controls. The 869-file evidence ELF/raw SHA-256 values are
`48637ca293cbe96823b506f51c80e5a75c8cc5c04339ef625a1b4ae594e2b0f4` and
`13b396fccd45e9b18e6b447b382306d9b8e93d9615e2e11105ffc99fef38b341`.
Default/QEMU have no RPiVid symbols; all ELFs have zero unresolved symbols.
Evidence: `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-runner-20261222-arm64`.
No real job is submitted (`hardware_verified=false`).

## Real x265 IDR stream fixture

`tests/media/fixtures/rpivid_x265_idr_64x64.h265` is a 105-byte, 64x64,
8-bit 4:2:0 single-IDR stream generated by FFmpeg/libx265 with repeat headers,
closed GOP, one-keyframe GOP, no B-frames/WPP/tiles/weighted prediction and
nominal temporal latency. SHA-256 is
`0ce12ee7c78c838b4d695c55ea5e01e6b98c2fee69d226a8a4b456df7e57b84a`.

The SPS parser now consumes the complete VUI syntax including aspect ratio,
video signal, chroma location, default display window, timing and HRD
parameters plus bitstream restriction fields. The slice parser now applies
PPS deblocking override semantics correctly: beta/tc overrides are present
only when PPS override is enabled. This allows the real x265 VPS/SPS/PPS/IDR
NALS to parse and produce the exact 60-command phase-1 and 80-write phase-2
plans, including slice data offset 4 and 10 visible bitstream bytes.

The stream test reads the fixture, checks every relevant parsed field, validates
the bitstream BFBASE/BFNUM/control commands, PU/coefficient stride plans and
CONFIG2/NUMROWS output plan. Three VUI source mutations are rejected, bringing
RPiVid to 96 reverse controls. The 869-file evidence image has ELF/raw SHA-256
`b6c82bc8c2e5a9c43b7ccc78d263f4c7e7b8110b16e07017b55b6493eb36f089` and
`4debc3ab5bd89a214bd3bdb6fa2a326c855d3da57caeca033f7fc2e5872a9c95`.
Default/QEMU have no RPiVid symbols; all ELFs have zero unresolved symbols.
Evidence: `/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-x265-stream-20261222-arm64`.
The fixture has only been exercised in host planning; no real hardware output
has been verified (`hardware_verified=false`).

## Controlled real-hardware decode diagnostic

`raspi4b_rpivid_decode_selftest` embeds the fixed 105-byte x265 IDR fixture and
constructs the complete hardware stack: HEVC clock11 transaction, exclusive
IRQ130, owned kernel-heap DMA workspace, phase-1/phase-2 adapters and job
runner. Before submission it arms the 15-second PM watchdog. It polls for at
most two seconds through phase-1 and phase-2, verifies the decoded
NV12_COL128 black active samples (4096 luma bytes of 16 and 2048 chroma bytes
of 128), then restores runner, adapters, buffers, IRQ, device clock and stops
the watchdog. Any unconfirmed busy state deliberately leaves buffers and the
watchdog armed so reset occurs instead of releasing memory used by hardware.

`--rpivid-decode-test` builds the dedicated ARM64 image and prints
`RPIVIDDECODETEST PASS/SKIP/FAIL` when run on a Pi 4B. It is rejected for QEMU
and is linked only into the dedicated image. The decode evidence image contains
874 unique source files; ELF/raw SHA-256 values are
`d7aa3615677cc8999cf559736b1d702598a5ac0bb0c455829bda9090e3059adb` and
`6e8c5730919535796317d8d9349d27ffb9e077c8fb039c7f59c254a202aeea44`.
The matching command-preview image has 869 files and ELF/raw
`dc86380b763b4dba1b1ab2ab49060693a49ce5fd9b26d7785449a34d704e79ad` /
`7bd9d44be7d6183ee5102ebc18ef15525b616dfe567d414bb9486ace6c42e3d0`.
Default hardware/QEMU have no RPiVid symbols or decode strings; all ELFs have
zero unresolved symbols. Evidence is archived at
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-rpivid-decode-test-20261222-arm64`.
The diagnostic was built and host-modeled but has not been run on a Pi 4B
(`hardware_verified=false`).

## Synchronous camera capture character device

`bcm2835_camera_capture_dev.c/.h` is the default-off
`BCM2835_CAMERA_CAPTURE_DEV` VFS adapter. Registration creates one read-only
0444 node backed by injected one-shot `frame`, `release` and `recover`
callbacks; it does not access hardware. Open accepts only `O_RDONLY` and one
file at a time. A bounded first read requests one completed, already-stopped
frame with the 100000-poll default budget. Short reads keep the same USER
frame, a final short read enters DRAINED, and the next read or close releases
it. IDLE, READING, DRAINED and FAULT remain observable through the private
`BCM2835_CAMERA_CAPTURE_IOCTL_STATUS` command.

Backend, invalid-frame and release failures latch FAULT and retain the last
error. Reads then return `-EUCLEAN`; the explicit RECOVER command is
idempotent while healthy and invokes the backend recovery exactly when
faulted. `bcm2835_camera_capture_dev_recover()` exposes the same recovery
without a file descriptor so an owning board service can unwind a retained
device before unregistering it. Close frees a healthy pending frame but leaves a faulted backend
available for reopen and recovery. Unregister refuses open files with
`-EBUSY`, faults with `-EUCLEAN` and pending frames with `-EBUSY`; a VFS
unregister error keeps the registered object. The host suite runs five
ASan/UBSan groups and rejects five compile-success source mutations. This is
not a complete V4L2 API, memory mapping, DMA queue or interrupt interface yet;
the private `_VIDIOC` command numbers are transitional and
`hardware_verified=false`.

## Exclusive Unicam interrupt ownership

`bcm2835_unicam_irq.c/.h` is the default-off `BCM2835_UNICAM_IRQ` layer used
only after the capture core is active and powered. It preserves the line-count
field in ICTL, masks the known FS/FE/IBOB/LIP enables, clears only stale
transaction-owned ISTA bits, verifies both masks and enables GIC last. Its ISR
acknowledges only the enabled status bits it actually observed, leaving
unrelated pending bits untouched, and accumulates them for `peek`/`take`.

Healthy stop disables GIC first, masks and clears the transaction status and
restores the exact core-programmed ICTL before the Unicam core performs its
drift-checked stop. Recovery never restores a possibly inconsistent armed
mask; it masks, clears and detaches after successful MMIO quiescence. PID
attach/detach and GIC enable/disable are injected. Host ASan/UBSan runs four
grouped scenarios covering lifecycle, ISR ownership, runtime re-arm, wrong
IRQ, readback ambiguity and start/stop/recovery failures; six source mutations
are rejected. The explicit hook is not yet consumed by the polling camera
capture path or a DMA frame queue, and `hardware_verified=false`.

## Non-polling Unicam completion and IRQ frame bridge

`bcm2835_unicam_complete_frame()` validates an already-signalled controller
without polling: one STA read maps overflow/error status, a missing PI0 or
BUF0_RDY returns EAGAIN without touching active ownership, and a completion
validates IBWP in the active DMA window before publishing and W1C-clearing the
observed STA value. The device wrapper performs after-DMA cache maintenance
before publication and the Pi 4B wrapper exposes the same operation.

`bcm2835_unicam_irq_capture.c` composes that completion with the exclusive
IRQ owner. Only observed FE/IBOB events trigger completion; EAGAIN consumes
the event and continues to the bounded deadline, while faults/timeouts retain
the active transaction for the existing stop/recovery path. Core tests now
cover ready, EAGAIN, error and bad-pointer completion; the device test covers
success and cache failure; the IRQ bridge covers event gating and EAGAIN.
The capture character path still uses the original polling transaction and
there is no continuous multi-buffer queue yet (`hardware_verified=false`).

## Double-buffered Unicam stream queue

`BCM2835_UNICAM_STREAM` adds the current/next role to the fixed frame pool.
At FRAME_START the queue reserves one FREE buffer as QUEUED and reprograms
IBSA0/IBEA0 for it while the currently latched frame continues; with no FREE
buffer it programs the caller-owned dummy DMA window. At FRAME_END the active
frame is validated and moved to READY, the queued buffer becomes CAPTURE, and
the core/device active configuration promotes to that next target. Combined
FE+FS is processed FE first, matching the reference BCM2835 double-buffer
ordering. Bounds, format equality, duplicate FS, IBOB, completion, cache and
IRQ failures retain the pool reservations and require IRQ recovery, hardware
stop and explicit abort.

The queue requires the core active and the first pool CAPTURE buffer already
programmed; it starts IRQ ownership before sensor streaming and stops IRQ
before core stop. Host ASan/UBSan covers validation, normal double buffering,
dummy fallback/recovery, combined FE+FS order and fault/abort paths. It is not
yet wired into an asynchronous character wakeup, and `hardware_verified=false`.
The Pi 4B capture binding/service now uses this queue for its first-read
start and subsequent READY-frame reads; see the BSP capture binding notes.

## Interrupt bottom halves and poll

The Unicam IRQ handler can call one optional short notification hook after it
acknowledges and accumulates owned status. The Pi 4B continuous binding uses
that hook only to enqueue one HPWORK item. The worker takes pending events in
an interrupt-disabled section, validates FRAME_END/FRAME_START through the
double-buffer queue, publishes READY frames and wakes a bounded semaphore
wait; frame completion and cache maintenance never run in the ISR.

`work_queued` remains set while the callback is running. The callback drains
events and clears the flag atomically against ISR arrival, so an event during
notification starts another pass without requeueing the currently executing
work object. Close and recovery detach the ISR hook in a critical section and
then synchronously cancel or wait for the worker. Read timeout preserves its
converted tick budget and service errors are retained for explicit recovery.

The capture character device implements one-waiter `poll`: READY/READ frames
report `POLLIN`, faults and backend readiness errors report `POLLERR`, and
notifications received while a frame is exclusively mapped do not claim the
descriptor is readable. Host tests cover ISR coalescing, worker cancellation,
semaphore init failure, queue/service failure, poll setup/teardown and wake
state. `BCM2835_UNICAM_STREAM` selects `SCHED_HPWORK`; the camera boot script
also supplies `SCHED_WORKQUEUE` because its manual config path does not expand
Kconfig selects. `hardware_verified=false` until real Pi 4B IRQ frames are
captured.

`RASPI4B_CAMERA_CAPTURE_CLI` registers `camera
status|open|capture|close|recover`. `open` performs the explicit overlay,
sensor power/I2C identification, mode configuration and fixed frame-pool
setup, then opens the read-only node without starting a frame. `capture`
drains one complete frame in 256-byte pieces and reports length, CRC32 and
the nonzero-byte count. `close` closes the file before stopping the binding,
pool, Unicam and sensor in reverse order; `recover` explicitly retries a
retained fault. Failures are not retried automatically and boot does not
register or access a camera.

## Read-only camera frame mapping

`/dev/camera0` exposes `mmap` only for an exact complete USER frame with
`PROT_READ` and `MAP_SHARED` at offset zero. It acquires the same single USER
frame as `read`, returns its identity-mapped CPU address and records a
`munmap` callback. `MAPPED` rejects read, reopen and unregister; closing the
file descriptor detaches the descriptor without releasing the pin. `munmap`
removes the mapping record, releases the frame through the backend and returns
to IDLE. A release failure removes the user mapping, retains FAULT and requires
explicit recovery before another frame. Mapping registration happens after
dropping the device mutex so unmap preserves mm-map-to-device lock ordering.

The OS flat address space has no per-mapping MMU protection: `PROT_READ` is a
checked API contract, not hardware write protection for a hostile caller.
Likewise removing the map record cannot revoke an already retained CPU pointer.
Host tests cover format/flags/length/offset rejection, descriptor close while
mapped, duplicate open/unregister rejection, registration rollback, partial
unmap rejection and release failure. This is a native camera mapping contract,
not yet the V4L2 ioctl/queue ABI, and `hardware_verified=false`.

HDMI CEC字符设备阶段（2026-12-23）：新增默认关闭的`BCM2711_HDMI_CEC_DEV`，提供
独占CEC字符设备适配器：open建立句柄，START设置逻辑地址并启动，ioctl支持地址
设置/查询、状态与显式恢复，write提交1..16字节帧，read取走一帧；使用互斥锁
串行化设备状态，拒绝中断上下文、未启动、空帧、溢出、错误访问模式和未授权
注销。完整media回归（含2项设备反向控制）、配置隔离、清洁`--hdmi-cec`与默认
ARM64构建、强制设备API ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-dev-20261223-arm64`。
尚无真实`/dev/cec`节点执行、CEC framework适配器、物理总线电气、源/接收端
协议互操作或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级设备绑定阶段（2026-12-23）：新增默认关闭的`RASPI4B_HDMI_CEC_DEV`，
把显式CEC运行时绑定到独占`/dev/cec0`字符设备。设备open不启动硬件，START
经运行时完成逻辑地址与L2/GIC/协议启动，write最多16字节帧，read一次取一帧；
已启动时地址切换要求发送队列空闲且必须经过HDMI寄存器更新，设备故障保留
所有权并由显式recover_close清理。完整video回归、配置隔离、清洁`--hdmi-cec`
与默认ARM64构建、强制3 API绑定ELF零未解析和默认镜像符号隔离通过；证据位于
`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-board-dev-20261223-arm64`。
尚无真实`/dev/cec0`执行、自动启动注册、CEC framework适配器、物理总线电气、
源/接收端互操作或真机验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI CEC板级服务与显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_CEC_SERVICE`与`RASPI4B_HDMI_CEC_CLI`。服务组合器解析当前Pi 4B活动HDMI0 DTB，按HDMI→L2控制器→L2会话→CEC runtime→独占字符设备的顺序绑定，初始化不访问硬件；`cec open`只绑定资源与`/dev/cec0`，`cec start ADDR`才启用clock13、CEC、L2/GIC128和协议队列。runtime现显式启动/停止L2 session，服务按device→runtime→L2→控制器→HDMI逐层关闭，初始化失败和恢复路径逐层恢复后关闭并保留首个错误。完整video回归（新增服务2项、shell2项反向控制）、配置隔离、清洁`--hdmi-cec`877步和默认844步ARM64构建、CEC对象30个未解析引用零缺失及默认镜像符号隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-cec-cli-20261224-arm64`。尚无真实`/dev/cec0`执行、GIC128投递、物理CEC总线电气、CEC framework适配器、适配显示的KMS/OS节点或源/接收端真机互操作验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI热插拔显示服务阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_DISPLAY`，组合活动HDMI0/1的HPD、共享L2、EDID读取和HVS/PixelValve/HDMI pipeline；新增不消费pending边沿的HPD只读观察接口、pipeline的surface+EDID启动入口和`--hdmi-display`专用配置。显式start依次启动L2/HPD、观察当前连接状态，仅在connected时读EDID并启动显示；HPD service先停止视频释放clock13，再消费connected/removed边沿，connected需显式重新start，removed保持HPD并断开视频。stop按video→HPD→L2释放，失败恢复按video→HPD→L2逐层清理；初始化无硬件访问。完整video回归（含3项display反向控制、HPD observe回归）、配置隔离、清洁`--hdmi-display`877步和默认844步ARM64构建、显示服务对象未解析引用零缺失及默认镜像符号隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-20261224-arm64`。尚无显式shell/boot调用入口、真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示显式入口与EDID协商阶段（2026-12-24）：新增默认关闭的`RASPI4B_HDMI_DISPLAY_CLI`，提供显式`hdmi open|start|service|status|stop|close|recover`命令；显示服务现持有framebuffer session，`hdmi start`在确认连接后先读EDID、按首选时序分配匹配的RGB/BGR framebuffer，再启动HVS/PixelValve/HDMI pipeline。service先停止视频释放clock13再消费HPD边沿，connected要求再次显式start，removed保持HPD并关闭视频；stop按video→framebuffer→HPD→L2释放，恢复路径逐层推进。`--hdmi-display`启用pipeline、HPD、L2、framebuffer bus/platform和CLI，且HDMI音频代码按`BCM2711_HDMI_AUDIO`条件隔离以保持视频专用镜像可链接。完整video回归（含display 3项、display shell2项反向控制）、配置隔离、清洁`--hdmi-display`883步和默认844步ARM64构建、启用镜像含`hdmi`命令与全部display入口、默认镜像无display符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-cli-20261224-arm64`。尚无真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI热插拔重协商修复阶段（2026-12-24）：显示服务在HPD service消费边沿前通过统一`display_stop_video`释放pipeline与EDID匹配的framebuffer，确保断线后释放clock13与framebuffer资源、重插后显式`hdmi start`可重新读取EDID并创建新framebuffer；同时修正无故障recover路径识别framebuffer并清理、`hdmi start`成功后清除reconnect状态。完整video回归（新增断线不释放framebuffer反向控制，共display4项、display shell2项反向控制）、配置隔离、清洁`--hdmi-display`883步与默认844步ARM64构建、启用镜像符号存在及默认镜像隔离通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-reconnect-20261224-arm64`。尚无真实HPD/DDC/EDID/Sr/clock-stretch/热插拔、GIC128投递、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示framebuffer节点阶段（2026-12-24）：`RASPI4B_HDMI_DISPLAY`与`RASPI4B_HDMI_DISPLAY_CLI`在EDID匹配framebuffer注册成功后，通过新增的附加式framebuffer设备接口发布`/dev/fb0`。该接口不重复分配、不拥有显示服务的session；停止或断线时先注销节点再释放surface，重插后重新attach新节点。保留既有`RASPI4B_FRAMEBUFFER_DEV`早期预留约束不变，HDMI显示配置可在无early配置下独立编译动态fbdev桥接源。完整video回归（含framebuffer设备1项反向控制、display4项和display shell2项反向控制）、配置隔离、清洁`--hdmi-display`885步与默认844步ARM64构建、启用镜像包含`hdmi`命令/显示服务/fbdev attach入口、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-fbdev-20261224-arm64`。尚无真实`/dev/fb0`挂载、HPD/DDC/EDID、KMS/OS显示节点、page flip或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示VSync事件阶段（2026-12-24）：HDMI pipeline新增PV2/PV4 VFP_START事件所有权、PixelValve IRQ attach/arm/enable/disarm/stop/recover生命周期，HDMI1共享IRQ142时要求显式确认DSI1静默，stop/recover先释放VSync IRQ再停PixelValve。显示服务与显式`hdmi`命令新增`vsync`查询入口，视频活动时按需arm并取走`VFP_START`事件（0x80），停止前自动disarm；`--hdmi-display`补齐generic PixelValve IRQ/event依赖。完整video回归（HDMI pipeline反向控制增至14项、display4项、display shell2项、framebuffer device1项）、配置隔离、清洁`--hdmi-display`888步和默认844步ARM64构建、启用镜像包含vsync/display/command符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-vsync-20261224-arm64`。尚无真实GIC133/142投递、HPD/DDC/EDID、VSync/页翻转锁相、KMS/OS显示节点或真机像素验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI页翻转生命周期阶段（2026-12-24）：HVS5核心新增prepare→commit→complete/abort页翻转状态机，只在非重叠的调用者保留槽位写入同尺寸、格式和stride的备用DList；commit在关中断区间内写入`DISPLIST`、丢弃旧VFP_START并记录事件服务计数，complete只在新的`VFP_START`服务后读取`DISPLACT`等于目标槽位时提交新framebuffer，否则保留pending；commit后禁止abort，读写错误锁存FAULT并走recover。板级HVS会话保留时钟/MMIO所有权，HDMI pipeline公开页翻转入口并要求先拥有活动VSync；PixelValve事件服务计数只在真正清除并记录自有事件时递增。完整video回归（HVS反向控制18项、HDMI pipeline反向控制17项，display4项、display shell2项、framebuffer device1项，PixelValve events7项）、配置隔离、清洁`--hdmi-display`888步和默认844步ARM64构建、启用镜像包含核心/会话/pipeline页翻转符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-page-flip-20261224-arm64`。尚无真实GIC133/142投递、HPD/DDC/EDID、真实VSync/页翻转锁相、显示服务双缓冲/CLI或KMS/OS显示节点，无真机像素或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

HDMI显示服务双缓冲与显式换页阶段（2026-12-24）：显示服务新增与framebuffer session分离的HVS换页缓冲对象：前缓冲仍由firmware framebuffer session和`/dev/fb0`持有，后缓冲使用板级`kmm_memalign`、identity物理映射、`0xc0000000` DMA别名和整面cache clean，并校验P4B RAM窗口、32位上限、完整前后区间不重叠及同尺寸/格式/stride。`hdmi flip prepare|commit|poll`分别完成备用DList写入与VSync武装、关中断提交、新VFP_START后读`DISPLACT`确认；`hdmi abort`只撤销未提交显示列表。完成后交换前后缓冲所有权但保留内部缓冲对，停止和失败恢复严格在pipeline stop/recover之后释放私有后缓冲；`/dev/fb0`继续绑定原始framebuffer，后缓冲不通过该节点暴露。完整video回归（显示服务反向控制7项、display shell2项、HDMI flip buffer5项，HVS反向控制18项、HDMI pipeline反向控制18项）、配置隔离、清洁`--hdmi-display`890步和默认844步ARM64构建、启用镜像包含display/flip/pipeline/command符号、默认镜像无相关符号通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-hdmi-display-page-flip-20261224-arm64`。尚无真实HPD/DDC/EDID、GIC133/142投递、真实VSync/页翻转锁相、显示节点双缓冲页翻转语义、KMS/OS显示节点、物理像素或热插拔验收，`hardware_verified=false`，全部20类硬件目标仍未完成。

CSI摄像头显式shell阶段（2026-12-24）：新增默认关闭的`RASPI4B_CAMERA_CAPTURE_CLI`与`--camera-cli`专用构建。`camera status|open|capture|close|recover`在当前DTB/overlay下显式建立传感器供电与I²C识别、程序配置和固定帧池，`open`不启动采集；`capture`按256字节分块读完一帧并报告长度、CRC32与非零字节数，第一读启动stream，`close`先停采集再按帧池/Unicam/传感器恢复释放，`recover`只重试显式故障。完整CSI回归（新增shell单元及5项反向控制，原有Unicam、传感器probe、帧池、IRQ/stream、采集设备与服务反向控制）、配置隔离、清洁`--camera-cli`893步和默认844步ARM64构建、启用镜像含摄像头命令与服务入口、默认镜像无相关符号及不启用启动注册通过；证据位于`/media/luskyle/DATA/sinxos-evidence-archive/sinxos-camera-cli-20261224-arm64`。尚无真实CSI排线/摄像头供电与I²C识别、IMX219/OV5647模式配置、帧数据/CRC、GIC134/135 IRQ、热插拔或长期恢复验收，`hardware_verified=false`，全部20类硬件目标仍未完成。
