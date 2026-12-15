# Phase 2 DAC Playback Checkpoint

Date: 2026-12-15

Tasks: 65-75

## Scope

This checkpoint preserves the validated digital RTL path
from DDR prefetch sample staging through four DAC playback
cores and their independent SPI and LDAC interfaces.

The legacy DAC driver and legacy scheduler are unchanged.
The new playback path is not yet activated in the board
block design.

## Architecture

- Four banks of eight DAC channels.
- Shared PS DDR4 waveform allocation.
- Per-channel staged DDR samples.
- Independent BRAM or DDR source selection.
- Ready/valid source request and response interfaces.
- Four independent Phase 2 schedulers.
- Four independent SPI masters.
- Coordinated channel stop and FIFO cleanup.
- Digital idle acknowledgement after committed SPI
  transactions and stop-to-zero LDAC completion.

Global channel = 8 * bank + local channel.

## New functional RTL

- dac_ddr_sample_interface.vhd
- dac_ddr_sample_interface_32ch.vhd
- dac_sample_source_selector.vhd
- dac8568_channel_scheduler_phase2.vhd
- dac8568_playback_core_phase2.vhd
- dac8568_playback_32ch_phase2.vhd

Ten accompanying testbenches are included.

## Simulation evidence

TASK 65: sample interface unit test.

TASK 66: four-bank FIFO and sample staging integration.

TASK 67: source selector unit test.

TASK 68: real BRAM and DDR sample source integration.

TASK 69: mixed-source scheduler, SPI serialization,
synchronized start and DDR starvation recovery.

TASK 70: coordinated scheduler quiescence.

TASK 71-B: single-DAC end-to-end lifecycle integration.

TASK 72: reusable eight-channel playback core.

TASK 73-B: parallel four-DAC integration.

TASK 74: reusable 32-channel wrapper.

The TASK 69 regression in later suites uses a staged
port-map-only adaptation for the new quiescence ports.
The original testbench is retained unchanged.

### TASK 74 accounting

| Metric | Reference | Wrapper |
|---|---:|---:|
| AXI requests | 32 | 32 |
| AXI response beats | 32 | 32 |
| FIFO pops | 32 | 32 |
| FIFO responses | 32 | 32 |
| Applied DDR samples | 32 | 32 |
| Zero updates | 32 | 32 |
| SPI frames | 64 | 64 |
| LDAC pulses | 8 | 8 |
| Stop completions | 32 | 32 |
| Matching timed events | 36 | 36 |
| Simulation duration (ns) | 48666 | 48666 |

Evidence directory:

C:/w74_1215_151050_571

The result establishes equivalence for the directed test
events, not formal equivalence across all possible inputs.

## TASK 75 out-of-context synthesis

Vivado: 2025.1

Part: xczu5ev-sfvc784-2-i

Top: dac8568_playback_32ch_phase2

PL clock: 100 MHz

SPI clock: 25 MHz

Hierarchy flattening: none

Four playback cores, four waveform memories, four source
selectors, four schedulers and four SPI masters preserved.

Unresolved black boxes: 0

Synthesis errors: 0

Critical warnings: 0

| Resource | Used | Available |
|---|---:|---:|
| CLB LUTs | 8968 | 117120 |
| CLB registers | 3316 | 234240 |
| RAMB18E2 | 4 | 288 |
| Block RAM tiles | 2 | 144 |
| URAM | 0 | 64 |
| DSP | 0 | 1248 |

LUT primitive count: 12740.

CLB LUT utilization is the report-based resource metric;
it is distinct from the raw LUT primitive count.

| Estimated internal timing | Result (ns) |
|---|---:|
| Clock period | 10.000 |
| WNS | 6.740 |
| WHS | 0.052 |
| WPWS | 4.458 |
| TNS | 0.000 |
| THS | 0.000 |

No failing constrained timing endpoints reported.

Evidence directory:

C:/w75_1215_151422_575

## Warning audit

Eight warning lines were reported, including timing
report generation:

- Six Synth 8-7129 warnings for LOAD_FLAGS_I bits 2-7.
- One Synth 8-7080 parallel synthesis warning.
- One Timing 38-242 missing HD.CLK_SRC warning.

The intended legacy semantics of LOAD_FLAGS_I bit 2
must be checked against the command protocol.

The missing clock source limits OOC clock delay and
skew estimation. No artificial clock location or
board-level delay constraints have been introduced.

BRAM output-register timing advisory also remains noted.

## Remaining work

- Full 32-bit DDR playback sample count.
- Single-shot waveform completion at actual LDAC update.
- Continuous loop playback without sample discontinuity.
- Independent sample-rate and deadline validation.
- Explicit underflow and AXI error handling policy.
- Common 64-bit DAC update timestamp.
- DAC initialization and command parser integration.
- Active block design and AXI integration.
- Full-system synthesis and routed timing closure.
- Firmware waveform allocation, publication and commands.
- GUI waveform upload and channel configuration.
- Physical ADC, HPU, DDR and DAC verification.

The DDR fetch-finished flag must not be interpreted as
waveform playback completion.

DAC digital quiescence is not evidence of analog settling.

The current OOC synthesis excludes the shared DDR
subsystem, ADC and HPU. No complete Phase 2 bitstream,
boot image or hardware acceptance is claimed.

## Verified source SHA256 inventory

- Vivado/current_timestamp_v3/src/dac_ddr_sample_interface.vhd
  SHA256: 174D93FFF61FC6FEF14C1C94AEB32177E0543B03A1F09B8E3935ECC575014B8C
- Vivado/current_timestamp_v3/sim/tb_dac_ddr_sample_interface.vhd
  SHA256: DDDB50A84C7F99F8C6733E4335EF5BF582A303CCAC697BFE7DD1E52C736FAA76
- Vivado/current_timestamp_v3/src/dac_ddr_sample_interface_32ch.vhd
  SHA256: 847F50B0CC012AA9009899B477E50191B61F240FCD65B0B11BB81F6B00B73F6E
- Vivado/current_timestamp_v3/sim/tb_dac_ddr_fifo_integration.vhd
  SHA256: 042F6E7AFBD8646712B93EB22ADE11188341305024DAB8941BDD606176721E9F
- Vivado/current_timestamp_v3/src/dac_sample_source_selector.vhd
  SHA256: 8EDAC98650A8AE50F79B269DF06E15083920603D010F9D5821FC83FA30AE051F
- Vivado/current_timestamp_v3/sim/tb_dac_sample_source_selector.vhd
  SHA256: 0F1DCB23A4DF28F95BCADB42AB957CA8CD36EAFF410E73ECCBC7AB3B36B94CFA
- Vivado/current_timestamp_v3/sim/tb_dac_real_sample_sources.vhd
  SHA256: 4220724B53367E15DBD6FDA873D2DA073F33A500BFDFE1A92351FF8E97387285
- Vivado/current_timestamp_v3/src/dac8568_channel_scheduler_phase2.vhd
  SHA256: 6D258BDCF8B4C8E7E642D6367692B57FF2A43A5FCE61C913D861C34DE4C5C784
- Vivado/current_timestamp_v3/sim/tb_dac_phase2_scheduler.vhd
  SHA256: D3575C23B63E89E660300A8705007EF840A258C72E16FF7844CF6011019753D2
- Vivado/current_timestamp_v3/sim/tb_dac_scheduler_quiescence.vhd
  SHA256: 2F2C2DBBC17C4DE023173B346CA08ABC451F4D56D8748C83258B23AFA069860E
- Vivado/current_timestamp_v3/sim/tb_dac_ddr_lifecycle_end_to_end.vhd
  SHA256: 55031A4A4B094335195AF38A50E7F02D251C6998565799A806BE98A61765C5A4
- Vivado/current_timestamp_v3/src/dac8568_playback_core_phase2.vhd
  SHA256: C8F55023E0ACEF76963D13BBB481FB86032FFB49317E5AA30CCC9FE6CF188074
- Vivado/current_timestamp_v3/sim/tb_dac_playback_core_phase2.vhd
  SHA256: AA595EECF7FC08DE0E110FD374F095D1AE5D6D09415A5AA9A0A7653B1ED8206D
- Vivado/current_timestamp_v3/sim/tb_dac_four_core_integration.vhd
  SHA256: 51C0386EB02477E62B89B960FF92F3EB79A9F78B4B1E306C7E413830A3898B18
- Vivado/current_timestamp_v3/src/dac8568_playback_32ch_phase2.vhd
  SHA256: DCC21ACBA98857A9B6D4678F4557A3622F595795DDF8BB84DDC04C496D627C55
- Vivado/current_timestamp_v3/sim/tb_dac_playback_32ch_phase2.vhd
  SHA256: 1B7E7EC0BF91E3F717E25AE149CD044BF55122EEA522FB9A3681E0945C02F1A1

## Verified synthesis artifact SHA256

- dac_playback_32ch_synth.dcp
  SHA256: 055B9B5CD1BF7B43F20813186BFEA3B05CCB4A7317413BEA2993CA0692FAA583
- dac_utilization.rpt
  SHA256: 4CA63CBB8B06C2B0BA8650FCC8DFA663B76A5208D9100F325E6971A3BF759661
- dac_timing_summary.rpt
  SHA256: 5A59ADDB05E815B9C5AFE31A0C89F00A24DD1FDE6C6BDFBA9287C1ED86F5DC32

## Baseline

Parent commit: 636f6d7f1bf3c7cba8de6455c3eaaa4c73f78421
Branch: feature/phase2-adc-dac-ddr-timestamp
HPU upstream: c4599a5f6c438788329e034e389e806f71ab9554
HPU timestamp patch SHA256: 85C1EFA21FF766B9C9BC92A29A722F31D0FD9E36F504C238ED230ADEA2295076
