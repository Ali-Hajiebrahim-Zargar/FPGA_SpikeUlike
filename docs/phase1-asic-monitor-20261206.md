# Phase 1 — ASIC monitor and bias power (build-validated candidate)

Base: 709e0efcd397f14ee6b9b09d371aa2500daf53ea, branch feature/asic-monitor-bias-powerup-20261206.
Status: the December 6 source candidate was built and simulated locally; December 10 UART-off BOOT.BIN produced. See [latest validation](2026-12-10-modified-hardware-validation.md). Physical acceptance pending. Stable and external upstream branches unchanged.

## Policy and register map

- Preserve latch idle HIGH and 1 ms LOW pulse. Bias W10 starts LOW after PL configuration and rises at the end of the first **valid C5 marker** latch pulse. Marker mismatch still pulses latch per existing policy, but cannot activate bias. Once HIGH, stays HIGH through subsequent attempts, abort, clear-status and AXI reset; PL reconfiguration/power cycle clears it. A completed latch pulse count includes marker failures. This success-only activation policy is a conservative design choice; confirm with owner if activation after any complete pulse is desired instead.
- Payload length must be exactly ceil(CHIP_BITS/8) (422 bytes at 3371 bits). Invalid length rejected without shift/latch; the C5 marker is not a full data integrity check. AXI programmable chain length and marker remain configurable as before. en_aer/en_taxel/en_data remain HIGH. No changes to SNBL.
- Preconfiguration electrical level cannot be guaranteed by FPGA RTL. Confirm PCB pull-down if bias must be OFF during initial power-up/bitstream loading.
- DBG_DIG_BUF[0..18] follows the 19 user-supplied balls; 2-flop ASYNC_REG synchronizer, LVCMOS18. AH13 direction changes from output Rst_N to input DBG_DIG_BUF[8]. Internal reset preserved. **Confirm PCB routing, voltage levels and that external Rst_N is not needed before setting XU5_AH13_DEBUG_CONFIRMED=1.** Static source audit found exactly one explicit assignment per debug ball in the seven checked active XDCs. Routed pin and synchronizer audits subsequently completed; physical validation still required.
- Local read-only registers intercepted in AXIS_HPU_CONTROL_BRIDGE; native HPU addresses unchanged. HPU pinned read mux uses words 0..47, then default BAB0BAB0, so offsets C0..D0 are not implemented native registers. Source 09, request bytes 02,address; response 82,address,00,00,32-bit big-endian data. Local writes return AXI SLVERR via response 81,address,02,00. No telemetry format/size change. Each reply is 8 payload bytes (16 including V3 header).
- 0xC0 ASIC_DEBUG_STATUS: bits 0..18 = dbg_dig_buf<1..19>; bits 19..31 zero.
- 0xC4 DAC_ACTIVE_STATUS: DAC1 low byte, DAC4 high byte, A low bit, H high bit. This is scheduler state, not measured voltage.
- 0xC8 ASIC_PROGRAM_STATUS: bits 0 busy, 1 done, 2 marker success, 3 error, 4 overflow, 5 readback valid, 6 bias power, 7 first full latch completed (even mismatch), 8 latch level, 9 physical enable, 23:16 marker; other bits zero. DONE can also mean a rejected packet.
- 0xCC ASIC_PROGRAM_COUNT: modulo-2^32 completed latch pulses since PL configuration.
- 0xD0 MONITOR_ID: 0x534D0001 (capability signature). Prevents old HPU fallback word from appearing as real hardware status.
- Native Qt GUI polls all five status addresses each Auto status interval and one original HPU register round-robin. Separate reads are not an atomic snapshot. Values older than 3 intervals + 1 second, error responses, disconnected state or missing capability signature show "--" in Hardware monitor tab. No edge counters or full traces: this is periodic level sampling.
- RX_CNFG 0x48 reset and native GUI preset 0x140A0203, WSTRB 0x0F. Req/Ack active HIGH (previously LOW); ack release/set/sample fields 20/10/2. Confirm ASIC PAER polarity physically. Other HPU defaults unchanged. Patch the pinned HPU checkout using separate worktree only.

## Build and verification on Windows

Use fresh output directories. Do not overwrite the validated December 3 project or golden boot image.

```powershell
$repo = 'C:/FPGA/FPGA_SpikeUlike_V3'
git -C $repo fetch origin feature/asic-monitor-bias-powerup-20261206
git -C $repo switch -c phase1-asic-monitor --track origin/feature/asic-monitor-bias-powerup-20261206
$rtl = Join-Path $repo 'Vivado/current_timestamp_v3'
& "$rtl/Run-Phase1-Simulations.ps1" -Output C:/v3p1sim
& "$rtl/Prepare-HPU-Phase1.ps1" -Upstream C:/FPGA/HPU_Core -Output C:/v3p1hpu
# Only after physical verification of AH13 and external reset dependencies:
# $env:XU5_AH13_DEBUG_CONFIRMED = '1'
$vivado = 'C:/Xilinx/2025.1/Vivado/bin/vivado.bat'
& $vivado -mode batch -source "$rtl/rebuild_project_from_repo.tcl" -tclargs C:/v3p1 C:/v3p1hpu C:/FPGA/Mercury_XU5_PE1_Reference_Design
if ($LASTEXITCODE -ne 0) { throw 'Phase1 project preparation failed' }
```

Set the AH13 environment variable only after verification; otherwise the script intentionally refuses to build. Use pinned Enclustra e0be68be701cb4f48b0fc043bb6f7fcc881499e3; HPU worktree uses c4599a5f6c438788329e034e389e806f71ab9554 with one local patch. Keep the upstream checkout intact. See v3-rebuild.md for the baseline synth/implementation sequence, but run the new simulations for 18 ms, 11 us and 25 us respectively, and use the new project paths. Build native GUI via its own README, test against old and new hardware. Do not reuse the Dec3 four-constant-pin checklist for W10 (now dynamic). Reassess XSA/PS/ELF compatibility; retain verified PHY patch and do not claim new BOOT.BIN before new build and review.

## Acceptance gates

1. Simulation: check pass markers for router, programmer and status bridge; add directed abort/clear-status during latch and repeat test if necessary. Programmer bench covers short payload, mismatch first, successful marker, reset retention, later mismatch and overflow. Bridge bench covers 5 reads, bit order, local write rejection, backpressure and native HPU reads/writes. All three pass markers were subsequently observed in manual XSIM runs; see latest validation.
2. Synthesis and implementation: no duplicate package balls, 19 inputs at 1.8 V, AH13 input (not OBUF), W10 dynamic (not VCC), other enables unchanged, two-flop CDC attributes, routed timing and DRC.
3. Board: verify old external reset is unused, PCB 1.8 V, bias starts low, failed first marker remains low, successful full latch sets high, later attempt/soft reset leaves high, power cycle/reconfiguration resets. Measure vb_dc with high impedance probe and confirm PAER REQ/ACK polarity and real events.
4. GUI: valid 0xD0, all 19 levels and all 32 DAC masks, no stale display on old image/disconnect, readback 0x48 after hardware reset, poll period under HPU event load. Check missed packets and throughput. No claim that digital mask proves analog output.
5. Produce new XSA and BOOT.BIN only after hardware build checks; compare PS init/address map before reusing verified FSBL/app ELF. Keep old images separate.

## Phase 2 — not implemented in this branch

Retain short periodic waveform path. Add DDR-backed arbitrary waveform upload with sequence/offset/integrity, hardware-timed playback with independent channel descriptors, buffering/underrun detection and end-state policy. 60 s at 10 kS/s and 32 channels requires 38.4 MB raw; sample rate is an example, not acceptance target. Need user-selected rates, synchronization, available DDR bandwidth and measured SPI/analog settling. No streaming implementation, GUI long waveform editor or phase 2 BOOT.BIN yet. Collaborator hardware-api branch is unmodified; the monitor was ported to a separate collaborator branch and passed Windows tests. Linux integration remains pending.
