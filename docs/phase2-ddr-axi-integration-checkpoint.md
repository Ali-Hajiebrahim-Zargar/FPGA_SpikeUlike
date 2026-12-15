# Phase 2 - DDR AXI Integration Checkpoint

Date: 2026-12-15

## Scope

Tasks 51 through 57 integrate the previously simulated
32-channel waveform DDR subsystem into the canonical
Mercury XU5 FPGA project.

This is a dormant waveform implementation checkpoint.
It is not a functional playback or hardware release.

## AXI architecture

- Existing CMD DMA: SmartConnect S00_AXI.
- Existing TM DMA: SmartConnect S01_AXI.
- Waveform reader: SmartConnect S02_AXI.
- Shared output: PS S_AXI_HPC0_FPD.
- AXI4 read-only waveform master.
- Data width: 128 bits.
- Address width: 32 bits.
- ID width: 1 bit.
- Maximum burst: 16 beats.
- Outstanding reads: 1.
- PL clock: 100 MHz.
- PS DDR LOW mapping: 0x00000000 through 0x7FFFFFFF.
- Waveform RTL allocation window: 0x40000000 through
  0x5FFFFFFF (512 MiB).
- DDR HIGH, QSPI and OCM excluded from the waveform map.
- The allocation window is an RTL restriction, not a
  separate hardware memory firewall.

## Source integration

The subsystem top-level uses legacy VHDL for Vivado
Module Reference compatibility. Its seven internal
sources use VHDL-2008.

The canonical block design and both rebuild scripts
have been validated. Tcl line-ending normalization
was verified by rebuilding and comparing the design.

The four modified sources are:

- block_designs/Mercury_XU5.tcl
- rebuild_bd_from_repo.tcl
- rebuild_project_from_repo.tcl
- src/waveform_ddr_subsystem.vhd

## Block design validation

Trial and canonical topology comparison passed:

- Cells: 45.
- External ports: 75.
- External interfaces: 2.
- Scalar nets: 173.
- Interface nets: 27.
- Active master address spaces: 5.
- Active address mappings: 11.

Original DMA connections and address mappings preserved.
Full Vivado project rebuild passed.

## HPU and debug diagnostics

The pre-optimization dbg_hub black box was resolved
by opt_design. No unresolved black boxes remain.

Three Vivado 12-4739 warnings in HPU_Core_timing.xdc
refer to inactive GT receiver circuitry. All RX and
TX GTP interfaces are disabled. AUX PAER is enabled.

Exact constraint object queries returned zero matches
both before and after optimization. GCKRX named cells
were also absent from both netlists.

Inactive GT, SAER and legacy ZYNQ FIFO XDC warnings
were reviewed for this configuration. Active Zynq
UltraScale+ RX and TX FIFO clock XDC files were read.

No HPU constraint was removed or suppressed.
Classification must be revisited if interface
configuration changes.

## Routed implementation

Device: xczu5ev-sfvc784-2-i
Tool: Vivado 2025.1

| Metric | Result |
|---|---:|
| LUT | 41260 |
| Registers | 48861 |
| BRAM36 equivalents | 59 |
| DSP | 3 |
| URAM | 0 |
| Bonded IOB | 145 |
| WNS (ns) | 0.382 |
| TNS (ns) | 0 |
| WHS (ns) | 0.013 |
| THS (ns) | 0 |
| WPWS (ns) | 0.039 |
| TPWS (ns) | 0 |
| Setup failing endpoints | 0 |
| Hold failing endpoints | 0 |
| Pulse width failing endpoints | 0 |
| Routable nets | 87100 |
| Fully routed nets | 87100 |
| Unrouted nets | 0 |
| Routing error nets | 0 |
| Unresolved black boxes | 0 |
| DRC errors | 0 |
| DRC critical warnings | 0 |
| DRC warnings | 8 |
| Methodology findings | 91 |
| Internal unconstrained endpoints | 0 |
| Missing input delays | 38 |
| Missing output delays | 49 |

All four reported bus skew constraints are met.
Minimum reported bus skew slack: 12.522 ns.

Task 56 initially reported ROUTING_STATUS=REVIEW_REQUIRED
because its parser required a separate unrouted-net
row. Task 57 verified the actual report totals and
the final router counters without repeating implementation.

## Evidence locations

Task 51-D:
C:/w51d_1215_113704_021

Task 52-C:
C:/w52c_1215_114923_901

Task 53-D:
C:/w53d_1215_121400_727

Task 54:
C:/w54_1215_122147_795

Task 55-B:
C:/w55b_1215_125644_380

Task 55-C:
C:/w55c_1215_131134_746

Task 56:
C:/w56_1215_131725_111

Optimized checkpoint SHA256:
C1D4CFF461EC3645DD113046C8C387E7581B419A403221818EF4F71E152EDEEA

Routed checkpoint SHA256:
F33709E17AB40E25D26CF520422B8166A1B3F59D2FBBEBADD2DB18C289D08434

## Acceptance and remaining limitations

Dormant waveform integration: PASS.

The waveform load, pop and clear controls remain
disabled by constant tie-offs. Four waveform prefetch
BRAMs observed before optimization were removed from
the optimized implementation.

This implementation does not establish active waveform
resource utilization, DDR bandwidth or active playback
timing closure.

The following remain open:

- Waveform descriptor lifecycle and ownership safety.
- Safe FIFO clear and descriptor reuse.
- Stop and error recovery with outstanding AXI requests.
- Single-shot and loop playback.
- DAC scheduler and DDR sample integration.
- DAC physical update timestamps.
- Firmware reservation and allocation of PS DDR.
- Firmware cache maintenance and buffer publication.
- Concurrent DDR and DMA traffic validation.
- ADC and DAC external timing constraints.
- HPU asynchronous reset methodology warnings.
- PL DDR reset I/O standard warning MIG-69.
- Remaining DRC and methodology findings.
- Firmware protocol and GUI integration.
- Physical hardware validation.

No new bitstream, XSA, BOOT.BIN or firmware binary
is released by this checkpoint.
