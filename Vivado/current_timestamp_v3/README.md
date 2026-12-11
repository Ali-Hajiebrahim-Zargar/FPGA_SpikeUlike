# Mercury XU5 Phase 1 — Vivado 2025.1

Current tested RTL baseline b1f3a891c2af1f244490c1e88b65c441653a07b6. See [latest build record](../../docs/2026-12-10-modified-hardware-validation.md) and [Phase 1 guide](../../docs/phase1-asic-monitor-20261206.md).

- Top Mercury_XU5_wrapper, part xczu5ev-sfvc784-2-i. Use rebuild_project_from_repo.tcl and rebuild_bd_from_repo.tcl, not historical project_rebuild.tcl.
- Pin W10 is dynamic bias output, not a constant. AF10, AG10 and Y9 remain high. AH13 is debug input index 8 (ASIC debug 9), internal reset preserved.
- 19 debug signals have two-stage ASYNC_REG synchronizers; monitor bridge exposes C0/C4/C8/CC/D0 through existing HPU source 09.
- Prepare-HPU-Phase1.ps1 applies RX_CNFG reset 0x140A0203 to the pinned external HPU worktree. AH13 confirmation required by build script.
- All three benches passed manually on Windows. The simulation runner path fix in this branch is not yet rerun.
- Source-first project preparation, output products, synthesis, implementation, bitgen and XSA succeeded on the developer's PC. Keep missing external timing constraints and HPU variant warnings visible; board acceptance pending.
- Physical ADC3 is used; 32-bit 1 us telemetry remains unchanged. Keep old exports and binaries as historical records only.
- Vitis PHY and UART patches must be applied to the generated BSP after final regeneration; see [Vitis guide](../../Vitis/timestamp_v3_uart_off/README.md).
