# Phase 2 - Independent ADC Sampling Checkpoint

## Baseline

- FPGA branch: feature/phase2-adc-dac-ddr-timestamp
- Timestamp checkpoint: 4e06359
- FPGA: XCZU5EV-SFVC784-2-I
- Vivado: 2025.1
- HPU baseline: c4599a5f6c438788329e034e389e806f71ab9554
- HPU modifications preserved in hpu_phase2_timestamp.patch

## ADC architecture

- Four independent AD7266 ADC drivers.
- Six selectable channel pairs per ADC.
- Two 12-bit samples per conversion.
- PL clock: 100 MHz.
- SPI clock: 12.5 MHz.
- Default conversion period: 1000 PL clock cycles.
- Default conversion rate: 100000 conversions per second.
- Independent 32-bit programmable conversion periods.
- Legacy one-byte channel mask command retained.
- Extended command: MASK followed by a big-endian
  32-bit conversion period.
- Independent FIFO per ADC: 1024 x 96 bits.
- One additional output staging register per ADC.
- Drop-newest policy when FIFO is full.
- Saturating 32-bit dropped-conversion counter.
- Common 64-bit timestamp captured at conversion start.
- Timestamp resolution: 10 ns.

## ADC monitoring protocol

HPU control command:

    03 SELECTOR

Response payload:

    83 SELECTOR 00 00 DATA32_BE

Selector:

    ADC index (zero-based) * 3 + field

Fields:

- 0: active mask, busy, configuration error, FIFO level
- 1: configured sampling period
- 2: dropped conversion count

Status register layout:

- Bits 31:24: active mask
- Bits 23:18: reserved
- Bit 17: busy
- Bit 16: configuration error
- Bits 15:0: FIFO occupancy

FIFO occupancy excludes the output staging register.

## Telemetry protocol V4

Header:

    VERSION SEQ TIMESTAMP64_BE SOURCE LENGTH_MINUS_ONE

- Version: 04
- Header length: 12 bytes
- ADC payload length: 6 bytes
- Total ADC frame length: 18 bytes
- ADC source identifiers: 05 through 08
- Timestamp represents the conversion-start clock edge,
  not the time of Ethernet transmission.

## Validation

### Independent sampling

PASS.

Four distinct sampling periods tested.
FIFO saturation and loss accounting tested.
20 buffered records delivered correctly.
Invalid sampling period rejected atomically.

### ADC status bridge

PASS.

12 selectors tested.
20 responses delivered exactly once.
Backpressure stability verified.
Legacy local HPU registers and native AXI read tested.

### Block Design

PASS.

All four ADC timestamp connections verified.
All 24 ADC status connections verified.
Common clock and reset verified.
HPU timestamp and response paths preserved.

### Synthesis and implementation

PASS for the tested configuration.

- ADC FIFO mapping: 3 RAMB36 blocks per ADC.
- Total ADC FIFO mapping: 12 RAMB36 blocks.
- Total routed LUTs: 35867.
- Total routed registers: 45648.
- Total routed BRAM tiles: 59 of 144.
- Routed WNS: +0.475 ns.
- Routed WHS: +0.010 ns.
- Routed WPWS: +0.039 ns.
- Routing errors: 0.
- DRC errors: 0.

### Integrated ADC telemetry test

PASS.

Simulation duration: 49.87 us.

| ADC | Period cycles | Produced | Received |
| --- | ---: | ---: | ---: |
| ADC1 | 200 | 24 | 24 |
| ADC2 | 280 | 17 | 17 |
| ADC3 | 360 | 14 | 14 |
| ADC4 | 440 | 11 | 11 |
| Total | - | 66 | 66 |

Dropped conversions: 0.

Verified independent conversion timing, timestamps,
sample values, V4 packet format, packet sequence,
AXI backpressure stability and complete FIFO drain.

This integration test used synthetic serial ADC data
and a reduced FIFO depth of 32 records.

## Open issues

- External ADC, DAC and ASIC PAER timing constraints
  require electrical and PCB timing information.
- Actual ADC supply voltage and maximum safe SPI rate
  have not been independently verified.
- PL DDR4 reset voltage requires hardware confirmation.
- HPU asynchronous reset methodology warnings remain open.
- Inactive HPU FIFO constraint warnings remain documented.
- Full simultaneous HPU and ADC traffic validation pending.
- Integrated ADC status-query path requires further testing.
- Actual sustainable Ethernet throughput pending.
- Firmware and GUI integration pending.
- PS DDR4 waveform storage pending.
- Arbitrary DAC waveform playback pending.
- DAC update timestamp integration pending.
- Physical hardware validation pending.

No Phase 2 bitstream or BOOT.BIN is released by
this checkpoint.

Passing internal timing constraints does not establish
external electrical timing or hardware acceptance.