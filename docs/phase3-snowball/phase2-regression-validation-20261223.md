# Phase 3: Phase 2 RTL regression acceptance

Owner-supplied Vivado 2025.1 console on 2026-12-23, FPGA commit e296cf733eea10459f7c7d9e68ab9f1fb6a6fbdd.
All seven existing release RTL simulations passed:
- tb_waveform_playback_progress
- tb_waveform_ddr_32ch_integration
- tb_waveform_atomic_start_controller
- tb_dac_atomic_start_integration
- tb_waveform_dac_subsystem_phase2
- tb_axis_cmd_packet_router
- tb_phase2_dac_board

Observed ALL_SEVEN_RTL_SIMULATIONS: PASS. Log directory C:\p2sim_1223_165750_304.
DDR integration reported 8241 FIFO writes and 8241 output samples, no missing/duplicated samples; integrated DAC subsystem reported exact timestamps for all 32 channels; legacy router reported V1, Spike V2 422 bytes and invalid V2 route pass. These are owner-reported simulation results, not an independent rerun or board test.

Next gate: six existing tests of global counter, independent ADC sampling, ADC status bridge, ADC V4 integration, HPU telemetry adapter and shared V4 manager, using the current source tree. No RTL changed. This does not cover the full patched HPU IP internals, PS firmware, physical I/O or routed timing. SNBL remains isolated.
