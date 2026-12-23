# SNBL standalone synthesis validation

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `57e7ddd0681888a0915bed44f4eb207d151fc37f`.
Target xczu5ev-sfvc784-2-i; out-of-context snbl_core; clock constraint 10 ns; G_FIFO_DEPTH=4096.

Observed synthesis: 0 errors, 0 critical warnings, 1 synthesis warning.
Final block RAM mapping: rx/fifo/mem_reg, 4096 x 136, 15 RAMB36E2 and 1 RAMB18E2.
Mapper lookup inferred distributed RAM (2 RAM64M8).

| Resource | Used | Available | Percent |
|---|---:|---:|---:|
| CLB LUTs | 1460 | 117120 | 1.25 |
| CLB registers | 1339 | 234240 | 0.57 |
| Block RAM tiles | 15.5 | 144 | 10.76 |
| DSPs | 0 | 1248 | 0.00 |

Logical FIFO bits: 557056. Allocated physical BRAM bits: 571392.
Observed markers: PHASE3_SNBL_OOC_SYNTHESIS_PASS; PHASE3_SNBL_SYNTHESIS_GATE_PASS.
Synthesis elapsed 92 seconds; generated checkpoint and reports confirmed by console.

Messages requiring review:
- Synth 8-7080: parallel synthesis criteria not met.
- Synth 8-7052 (INFO): optional output register could not be merged into one BRAM instance; timing may be suboptimal.
- Timing 38-242: HD.CLK_SRC not set for OOC CLK_I, preventing clock delay/skew estimation.

These are transcribed reported console results, not an independent synthesis rerun. WNS/TNS and path details were not printed in the console; obtain snbl_ooc_timing_summary.rpt next. No timing closure, full-project resource fit, CDC sign-off, placement/routing, electrical validation, bitstream or board programming established. No RTL changes.
