# Integration protocol (historical pre-build candidate)

The wire contract below was implemented in the December 15 build. The original validation section is historical; see [root README](../README.md) for subsequent PASS results and physical-test limitations.

# Phase 2 integration candidate (2026-12-15)

Base: 0780fb5f9db04d50fb895518ee6aa72c38385415.
This is a candidate, not an accepted hardware release. Existing Phase 1 artifacts must be preserved.

## Wire contract

The existing TC V1 envelope is used for DAC sources (01..04). Multi-byte fields are big-endian.
Channel numbers inside a DAC command are local 0..7. The PS memory pool is shared across all 32 channels.
Samples are unsigned 16-bit DAC codes. ADC five-byte payload: mask, period32 in 100 MHz clock ticks.
TM V4: 04, sequence, timestamp64 BE, source, payload-length-minus-one, payload.
The hardware timestamp unit is 10 ns; ADC timestamps mark conversion start, HPU timestamps mark event
capture, DAC status query timestamps mark the last waveform LDAC application (not analog settling).
Firmware-only upload replies use zero timestamp and their own sequence; they are not sampling events.

| Opcode | Payload after opcode |
|---|---|
| 30 | ch, token, loop (0/1), period32, count32, CRC32 |
| 31 | ch, token, offset32 (samples), 1..124 samples BE |
| 32 | ch, token |
| 33 | ch, token (abort incomplete upload) |
| 20 | ch, token, loop, period32, physical address32, count32 (PS internal only) |
| 21 | channel mask, token (start armed DDR channels) |
| 22 | ch, token (query) |
| 23 | channel mask, token (coordinated stop) |

CRC32 is IEEE over the original big-endian sample bytes. Upload in order; the last chunk may be
retried. DDR storage is little-endian, aligned and padded to 64 bytes. PS reserves
[0x40000000,0x60000000), flushes cache before publishing and retains ownership until a confirmed stop.
Lost/uncertain commit or stop acknowledgment can quarantine memory until reset. Do not retry with
a different payload/token expecting idempotence. One waveform upload client endpoint per boot.
The internal 20 command is rejected at the UDP interface. A0..A3 hardware replies have 20 bytes:
opcode|80, token, status, argument, flags, fault flags, two reserved bytes, total32, applied32, remaining32.
Flags: bit0 DDR, bit1 loop, bit2 armed, bit3 running, bit4 finished, bit5 stopped, bit6 fault,
bit7 last timestamp valid. Fault flags bit0 bank overrun, bit1 DDR deadline starvation.
Status zero is success; nonzero is rejection/fault. Loop counters represent current iteration, not
lifetime samples. Existing BRAM commands remain supported. An explicit stop drives zero; natural
completion holds the last DAC code. A single bank has a shared SPI bus, so requested periods
are not a guarantee of sustainable aggregate sample rate. Start atomicity is per command, not
simultaneous analog application across chips. Underflow is reported; playback may stretch.
Missing AXI termination, a fail-stop error or lost command response can require reset.

## Validation scope

Portable C allocator/CRC and C++ protocol tests were executed in the authoring environment.
Vivado XSim, full BD validation, full implementation, Qt application compilation, target BSP build,
and board tests require the local Windows tools. The supplied runner attempts the RTL regressions,
fresh FPGA implementation/XSA, existing-BSP firmware syntax check and GUI build independently.
It stages sources without changing the existing Git checkout or programming hardware. Firmware
syntax check against the Phase 1 BSP is not a new-XSA BSP/ELF build. A fresh Vitis platform with
the known PHY and UART-off patches, linking, boot generation and physical validation are still required.
The board simulation covers 257-sample single shot, 3-sample looping, a 4 KiB DDR crossing, status
timestamp, malformed load, stop, and legacy BRAM; it is not yet executed.
