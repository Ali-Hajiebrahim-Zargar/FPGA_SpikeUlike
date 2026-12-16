# Phase 2 integration, step 01

Base: `cleanup` at `7423e32693bcb4fb3ba56740626c6a568b511bd7`.
Firmware source: [Ali-Hajiebrahim-Zargar/FPGA_SpikeUlike release commit 0391325](https://github.com/Ali-Hajiebrahim-Zargar/FPGA_SpikeUlike/commit/03913258bce34f888bc9ee96a4b4cbc2fa361886).

Step 02 adds [configurable ADC acquisition](phase2-adc-acquisition.md).

## Firmware

Imported the changed Vivado sources, HPU overlay, block design, rebuild
scripts, simulation benches, Vitis application sources, DDR waveform helpers,
and Phase 2 documentation. The upstream paths retain the historical
`current_timestamp_v3` / `timestamp_v3_uart_off` names but contain Phase 2
source on this branch. Existing Phase 1 boot images, platform and historical
hardware artifacts are untouched. Do not mix the retained Phase 1 XSA/ELF
with the new RTL/firmware. Build a matched Phase 2 XSA, BSP, ELF and BOOT.BIN,
or obtain the matched [upstream release artifacts](https://github.com/Ali-Hajiebrahim-Zargar/FPGA_SpikeUlike/tree/03913258bce34f888bc9ee96a4b4cbc2fa361886/release/phase2-20261215).
The upstream build/validation reports refer to that release, not to an
independent build of this integration branch. See the upstream README
at the pinned commit for build instructions and validation scope. In particular,
apply `Vivado/current_timestamp_v3/patches/hpu_phase2_timestamp.patch` to the
pinned HPU source `c4599a5f6c438788329e034e389e806f71ab9554` (it includes
the required HPU changes), and use Enclustra reference
`e0be68be701cb4f48b0fc043bb6f7fcc881499e3`. Rebuild with Vivado/Vitis 2025.1
and the existing PHY/UART patches plus the Phase 2 UART input patch.
The imported overlay manifest and its release scripts document the original
release process, not an overlay to reapply to this branch's different host code.
For Phase 1 source reconstruction use the original cleanup commit.

See [wire contract](phase2-candidate-protocol.md). Host commands were unchanged
in step 01. Per-ADC periods and ADC FIFO/status queries are implemented in
[step 02](phase2-adc-acquisition.md); DDR waveform transaction controls remain deferred. The imported firmware supports
DDR waveforms, but the host does not yet expose these controls.

## Host protocol and clocks

| Telemetry | Header | Timestamp | Tick |
|---|---:|---|---|
| V1 | 6 bytes | 16-bit legacy | 1 ms |
| V3 | 8 bytes | 32-bit big endian | configurable, default 1 us |
| V4 | 12 bytes | 64-bit big endian | fixed 10 ns |

V4 wire header: version, sequence, timestamp (8 bytes), source, payload
length minus one. The existing decoder handles all three formats and V1/V2
command echoes, including TCP stream parsing (the board uses UDP).

Raw timestamps remain unsigned 64-bit end to end. V4 live time is relative
to the first accepted shared hardware timestamp of the connection/capture
epoch; raw ticks remain intact. No short-counter wrap or host-gap ambiguity
is applied to V4. The existing conservative regression heuristic (over 1 s)
and reconnect/heartbeat handling remain; no boot identifier is available.
V4 ADC timestamps mark conversion start and HPU timestamps mark event
capture. V3 marks telemetry payload completion, not conversion start.
Firmware-only waveform acknowledgements are identified by their source,
20-byte payload, zero timestamp, opcode and zero flags, and excluded from
the PL clock/sequence observations. Extended DAC hardware replies still count
toward global hardware sequence observations but do not advance the capture
clock because their timestamp can refer to an older LDAC application.
The wire format does not have an explicit PS/PL origin flag.

## Recording compatibility

New signal files have magic `XU5SIG2\0` and 32-byte big-endian records:
host ns (u64), tick ps (u64), raw FPGA timestamp (u64), sequence, version,
source, channel (four u8), value (u32). Sidecars use schema 2 with format
XU5SIG2 and shared telemetry diagnostic counters. Signal Replay can still
read XU5SIG1 (28-byte records with a u32 timestamp) and its schema 1 sidecar.
Existing recordings are never migrated or edited. Raw packet recording
(XU5RAW1) remains unchanged. External tools that only read XU5SIG1 need
updating for newly created signal files, even when using legacy firmware.

## Validation

Standalone C++17 core tests were run using GCC: protocol, unified recording,
recording manager, signal replay, phase1 monitor, programming progress and
bits, register polling scheduler, DAC channel selection and plot zoom. The
portable Vitis allocator/CRC helper test also passed.
New tests cover V4 fragmented stream parsing, malformed packets, the full
unsigned timestamp range, cross-source sequence tracking, old DAC status
and PS replies, late arrivals, and V4 record/replay above the 32-bit boundary.
The Qt UDP loopback adds a V4 scenario, to run with the full development suite.

Qt6/CMake, Vivado and Vitis are not available in the integration environment.
The complete Qt build, full development CTest suite, RTL simulation, FPGA
implementation, firmware rebuild and physical board verification remain
to be performed. No new firmware image was generated or programmed.

On a development machine:

```sh
cmake --preset development
cmake --build --preset development --parallel
ctest --preset development --output-on-failure
```

Do not merge into cleanup until the relevant target build and board tests
have passed. Test existing firmware first, then Phase 2 ADC/HPU reception,
clock continuity and signal recording before enabling new hardware controls.

## Follow-up host integration

- [Configurable ADC acquisition](phase2-adc-acquisition.md)
- [DDR-backed DAC waveform playback](phase2-ddr-playback.md)
- [Recording and synchronization metadata](phase2-recording-synchronization.md)

- [GUI integration](phase2-gui-integration.md)
