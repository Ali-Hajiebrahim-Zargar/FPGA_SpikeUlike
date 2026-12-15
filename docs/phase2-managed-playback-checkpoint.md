# Phase 2 - Managed DAC Playback Checkpoint

Date: 2026-12-15

Tasks: 77 through 85-A

Parent commit: b56f4b74b533c9248c2eb560aeea3805615a32b1

## Scope

- Independent 32-bit playback progress counters for 32 DAC channels.
- Real scheduler request acceptance and LDAC application events.
- DDR-only sample admission feedback.
- Natural single-shot scheduler retirement.
- Final digital DAC code preservation on natural completion.
- Explicit coordinated stop-to-zero behavior.
- Functional managed playback wrapper.
- Out-of-context synthesis at 100 MHz.

## Simulation evidence

Nine positive regression simulations passed in TASK 84-B.

The managed wrapper reproduced all 96 reference events
with identical recorded timing.

The eight existing regression tests preserved 369
recorded reference events.

The four-DAC directed integration test demonstrated:

- 32 descriptor publications.
- 32 accepted samples.
- 32 applied samples.
- 32 natural completions.
- Zero extra accepted or applied samples.
- Zero natural-completion stop-to-zero frames.
- 32 explicit stop-to-zero frames.
- Zero progress protocol errors.
- 64 SPI frames and 8 LDAC pulses.
- Independent completion of three DAC banks while the
  fourth bank waited for DDR data.

The TASK 77/78 counter tests also covered a length of
65,539 samples using synthetic acceptance/application events.

The TASK 82 negative control detected forbidden extra
sample acceptance when the admission gate was bypassed.

Simulation evidence directory:

C:\w84b_1215_155644_646

Negative-control evidence:

C:\w82_1215_154605_028\negative_control.log

## OOC synthesis

Vivado 2025.1

Device: xczu5ev-sfvc784-2-i

Top: dac8568_playback_managed_32ch_phase2

Clock: 100 MHz, 10 ns

| Metric | Result |
|---|---:|
| CLB LUTs | 12396 / 117120 |
| LUT primitives | 16519 |
| Flip-flops | 6596 / 234240 |
| RAMB18 | 4 |
| Block RAM tiles | 2 / 144 |
| DSP | 0 |
| UltraRAM | 0 |
| Setup WNS | +6.970 ns |
| Hold WHS | +0.052 ns |
| Pulse width slack | +4.458 ns |
| Failing constrained timing endpoints | 0 |
| Unconstrained internal endpoints | 0 |
| Black boxes | 0 |
| Critical warning lines | 0 |
| Warning lines | 9 |
| OOC DRC checks found | 0 |

Hierarchical resource breakdown:

- Playback: 9071 LUTs, 3332 FFs, 4 RAMB18.
- Progress controllers: 3325 LUTs, 3264 FFs.

Synthesis evidence directory:

C:\w85a_1215_160146_529

## Interface contract and remaining limitations

- Descriptor publication, mode changes, scheduler
  arm-only configuration and start must be coordinated
  by an external command controller.
- DDR stop must use the coordinated quiescence interface.
- Completion alone does not grant DDR buffer reuse.
- Previously accepted samples must drain on explicit stop.
- Long end-to-end single-shot playback remains unverified.
- Mixed BRAM/DDR managed playback remains to be tested.
- Stop during an in-flight managed playback transaction
  requires dedicated integration testing.
- Continuous DDR loop playback is not implemented.
- Independent DAC sample-rate limits and underflow
  reporting remain to be validated.
- Global DAC timestamps remain pending.
- Active block design, firmware and GUI integration
  remain pending.
- OOC synthesis does not establish post-route timing.
- The OOC reports contain 2213 inputs and 5080 outputs
  without interface delay constraints.
- HD.CLK_SRC is unspecified in this OOC run.
- Physical analog output behavior is not yet verified.

No generated checkpoint, bitstream, simulation log or
synthesis report is committed by this task.

HPU timestamp patch and existing ADC sources are preserved.

## SHA256 source manifest

| Source | SHA256 |
|---|---|
| Vivado/current_timestamp_v3/src/dac8568_channel_scheduler_phase2.vhd | 57628C28963C4EA20E3EA51939746BFDACF97E38BF51D84CB1EFF61F689304FC |
| Vivado/current_timestamp_v3/src/dac8568_playback_core_phase2.vhd | E647715E43A099D149C1B61140C95C3E9A35A0BD4FFDA24BA601BCCD64FA95B6 |
| Vivado/current_timestamp_v3/src/dac8568_playback_32ch_phase2.vhd | AA77EEF29B1B0375BD12AE931565EB7C67E151B88D6D4BDC67CCE0A1CB8C6BCD |
| Vivado/current_timestamp_v3/src/waveform_playback_progress.vhd | 4E604AA8BC399ABEC9898B14CFCEE11042FE4C0FB2FCB066835D657DCA127281 |
| Vivado/current_timestamp_v3/src/waveform_playback_progress_32ch.vhd | 9C5011EDB4575AEC64B88596F3F2A12A4D6908AEE04CC7490A7FC11C6A64B7CE |
| Vivado/current_timestamp_v3/src/dac8568_playback_managed_32ch_phase2.vhd | 4C24F7232AC7FA027D8BCE602E18B1E17D03298D5888B5A59700127360C05D12 |
| Vivado/current_timestamp_v3/sim/tb_waveform_playback_progress.vhd | 3A11C2D34F9891EDE7C0E5770A2DCED1CBB76F580A5ADCC2DCC5B0E37F2E470D |
| Vivado/current_timestamp_v3/sim/tb_waveform_playback_progress_32ch.vhd | 4B7449DA72F8F3CF6C6864EA7E512593C21147E502C0984191CF23A479D7F3F8 |
| Vivado/current_timestamp_v3/sim/tb_dac_playback_events_phase2.vhd | BB73850EA8ECDF4AD4A5E2A6D9C39F29532E5913EB25FA0132A53861A9ED4C1E |
| Vivado/current_timestamp_v3/sim/tb_dac_playback_progress_integration.vhd | 57E8923235D3F48E7884719E0A040D3AE1EB9F16FE2647DEED898860263CAAAF |
| Vivado/current_timestamp_v3/sim/tb_dac_playback_admission_phase2.vhd | E630BFBC64A9400DF90FAFBA0388878B475A37DFE71E658DCA63E68CB5FA2C21 |
| Vivado/current_timestamp_v3/sim/tb_dac_playback_retirement_phase2.vhd | 5CFFFF39AD7F5CB1F93B5F2F3E13D87C14E9E8456A6BD028B75AD5AABF5E223B |
| Vivado/current_timestamp_v3/sim/tb_dac_playback_managed_32ch_phase2.vhd | 034A45B8B61E0D1774A0D269A0AE2A1BE7A154C541BA599C43CF4ED90C5536EC |

## Simulation log SHA256 manifest

| Log | SHA256 |
|---|---|
| tb_waveform_playback_progress.log | 8C33BD291C6D693026989908C4AA856DD4066E20C254AE88B66C1153068457BB |
| tb_waveform_playback_progress_32ch.log | 88286D8EC37EEF41FA409478A4109B30057171C3BE4D186AE0217B53C1FCDF95 |
| tb_dac_playback_events_phase2.log | DBCB491149F067D5A0075A6C5F52ED8B3FB5DE795193CF5A77F9048449E3C4FA |
| tb_dac_playback_progress_integration.log | 825DF5BF8FD50CD67218EB6B17462F6963B1D63DBC99921B724C182DF9EC36FA |
| tb_dac_playback_core_phase2.log | 382F8DF583675EBFA9CB7C790F65F5448527CED0CD71388CC3B35084D294F560 |
| tb_dac_scheduler_quiescence.log | 7AB32E4633E58B82133FFDE6A6EDD98124DD954068E569C115698AB4A0E5C9AA |
| tb_dac_playback_admission_phase2.log | 094587D2C3F2EF66DB8C037122B1233005825FC25504ECAA337E54508E2A07CD |
| tb_dac_playback_retirement_phase2.log | E38F2C371EE2374321602B42390DE952EBA283AD8231415BF1C7FF40C8AF854D |
| tb_dac_playback_managed_32ch_phase2.log | 77C5D65B0F42EF10A2560CC8E920B85D53514E5DA63D61A7AB85B934E9DA9EB7 |

Negative control SHA256: C8864160A641FE5603DF0A253DE518884536C980BEF38DC49BEA5BBFFDECE7E7

## Synthesis artifact SHA256 manifest

| Artifact | SHA256 |
|---|---|
| managed_playback_ooc.dcp | 611D1A414F0D1D13B0209622DB84E7D49B2234F415D34E36D31534903B601EA4 |
| utilization.rpt | 2359B09504DCE570AFC9FA6AFC47BED7ED9A0F52309770AB08727D508E3D9352 |
| timing_summary.rpt | 49051975002212E9A487D6C67B2DEB8374B6702DBD270CB5192F456E081B070D |
