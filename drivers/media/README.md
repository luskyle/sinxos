# BCM2711 RPiVid media driver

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
