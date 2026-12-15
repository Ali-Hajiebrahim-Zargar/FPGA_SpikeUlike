# Phase 2 DDR Waveform Subsystem Checkpoint

Date: 2026-12-15

## Scope

This checkpoint preserves the validated waveform read
subsystem developed in Tasks 37 through 49.

Parent ADC checkpoint:

79b30a4bfa89b73297a0cb7ced40df6f3d6a11e4

The existing ADC, HPU, global timestamp and Phase 1
sources remain unchanged.

## PS DDR4 memory contract

- Memory: PS DDR4 low-address region.
- Waveform pool base: 0x40000000.
- Exclusive limit: 0x60000000.
- Provisional reserved capacity: 512 MiB.
- Application linker low region limited to 1 GiB.
- Sample format: unsigned 16-bit, little-endian.
- Allocation alignment: 64 bytes.
- AXI address width: 32 bits.
- AXI data width: 128 bits.
- Maximum burst: 16 beats, 256 bytes.
- Bursts cannot cross 4 KiB boundaries.
- Planned PS connection: S_AXI_HPC0_FPD.
- ARM must flush published waveform buffers before use.
- Published buffers must remain immutable until safe reuse.

The linker reservation was verified using a standalone
linker probe. The production firmware has not yet been
rebuilt with this linker script.

Physical DDR access and the complete boot-time memory
reservation remain unverified.

## RTL architecture

waveform_descriptor_manager:
32 independent waveform descriptors, address and remaining
sample tracking, publication protection and error status.

waveform_ddr_controller:
Round-robin arbitration, FIFO capacity admission and
exclusive channel ownership until all burst samples
have been delivered.

waveform_axi_read_engine:
One outstanding AXI read burst, complete burst validation
before releasing samples, failed-burst discard.

waveform_sample_unpacker:
128-bit to 16-bit conversion and final-beat padding removal.

waveform_prefetch_bank:
Eight logical channel FIFOs in one physical memory bank.

waveform_prefetch_32ch:
Four independent banks, 32 logical FIFOs, depth 256
samples per channel, 8192 total samples.

waveform_ddr_subsystem:
Synthesizable wrapper connecting all validated modules.

## Validation history

Task 37:
PS DDR and AXI topology audit.

Task 38-B:
Memory contract, linker probe and range reservation.

Task 39:
65792 burst-planning test cases passed.

Task 40:
AXI reader simulation passed, including errors and
backpressure.

Task 41:
291 valid output samples, invalid count rejection,
padding removal and sample order verified.

Task 42-C:
Integrated DDR reader and unpacker passed.
5020 valid samples and 42 AXI requests.

Task 43:
Eight-channel FIFO bank verified.
418 writes, 369 outputs, 49 intentional clears.

Task 44:
Production-depth 32-channel FIFO verified.
8208 writes, 8200 outputs, 8 intentional clears.

Task 45:
DDR controller verified.
6 reader requests, 386 FIFO writes, 7 completions.

Task 46:
Descriptor manager verified across all 32 channels.

Task 47:
Complete DDR-to-FIFO integration passed.
A blocked channel did not prevent the remaining
31 channels from completing.

Task 48:
Out-of-context synthesis passed.

Task 49:
Production wrapper cycle-by-cycle comparison passed.

## Final integrated simulation

- Primary waveform samples: 8224.
- Recovery samples: 17.
- Total valid output samples: 8241.
- AXI requests: 98.
- AXI read beats: 1063.
- Successful completions: 97.
- Injected failed completions: 1.
- Missing or duplicated valid samples: 0.
- Compared wrapper cycles: 11064.
- Wrapper mismatches: 0.
- Simulation duration: 110.75 us.

These results use a behavioral AXI memory model and
simulated DAC consumers. They do not measure physical
DDR bandwidth or analog DAC performance.

## Out-of-context synthesis

Vivado: 2025.1

Device: xczu5ev-sfvc784-2-i

Clock: 100 MHz

| Module | LUTs | Flip-flops | RAMB36 |
|---|---:|---:|---:|
| Descriptor manager | 4077 | 4259 | 0 |
| DDR controller | 952 | 115 | 0 |
| Prefetch | 1183 | 816 | 4 |
| AXI reader | 290 | 61 | 0 |
| Sample unpacker | 126 | 134 | 0 |
| Total | 6628 | 5385 | 4 |

- RAMB18: 0.
- URAM: 0.
- DSP: 0.
- Setup WNS: +3.646 ns.
- Hold WHS: +0.046 ns.
- Pulse width WPWS: +4.458 ns.
- Critical warnings: 0.
- Internal unconstrained endpoints: 0.

Each DAC memory bank uses exactly one RAMB36E2.

The descriptor manager contains the largest share
of the subsystem logic.

OOC timing does not establish final routed timing.
There are 273 inputs and 4746 outputs without
interface delay constraints in the standalone model.
The OOC clock source location is unspecified.

## Validated wrapper SHA256

18C963491F48EA70D432246DE7062A5106A3777EB21D96308F0FFFA445900723

## OOC synthesis checkpoint SHA256

CC5FCDF035CC83FA17F785335F5451D5C507C2E8C2C66D65F0B4A5351D723ED4

The synthesized DCP and raw tool outputs are retained
locally and are not included in this source checkpoint.

## Remaining work

- AXI4 interface metadata and Block Design integration.
- SmartConnect and HPC0 address mapping verification.
- Existing command and telemetry DMA preservation.
- Hardware DDR access and cache maintenance validation.
- Production firmware linker integration.
- Waveform memory allocator and upload protocol.
- DAC scheduler with independent per-channel rates.
- Single-shot and loop playback.
- Controlled stop, safe clear and buffer reuse.
- Underflow detection and handling.
- AXI timeout and coordinated reset recovery.
- Fault handling for malformed internal sample streams.
- DAC actual-update global timestamps.
- ADC and HPU simultaneous traffic regression.
- Firmware and GUI integration.
- Full system synthesis, placement and routing.
- External timing and electrical validation.
- Physical hardware acceptance.

No Phase 2 bitstream or BOOT.BIN is generated here.

## Acceptance

The waveform read subsystem has passed RTL simulation
and independent synthesis.

The production wrapper has passed the tested
cycle-by-cycle comparison scenarios.

This is not final hardware acceptance.