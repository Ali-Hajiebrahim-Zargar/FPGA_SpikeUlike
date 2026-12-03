# Mercury XU5 Timestamp V3 — Vivado 2025.1

**December 3, 2026:** source-first rebuild, synthesis, implementation, selected routed pins/constant connectivity, timing, DRC, bitstream and XSA completed locally for hardware baseline 3985082ef63e1cb5fd448845f54581374806ccff. Physical board verification still pending. See [architecture](../../docs/v3-architecture.md), [rebuild procedure](../../docs/v3-rebuild.md) and [validation](../../docs/2026-12-03-build-validation.md).

- Top: generated Mercury_XU5_wrapper; part xczu5ev-sfvc784-2-i.
- Current BD entry: rebuild_project_from_repo.tcl with fresh short output path, pinned HPU and Enclustra repo directories. This invokes rebuild_bd_from_repo.tcl, registers 16 VHDL files before BD creation, resolves nine unique module references, registers constraints, settings hook, wrapper and upstream EDN. Preparation only; separately generate IP output products, synthesize, implement, verify and export.
- Current block_designs/Mercury_XU5.tcl includes spike_en_const output high for AF10, AG10, W10; current axis_spike_programmer.vhd uses constant-high ENABLE and active-low 1 ms LATCH. Source-level pin mapping in constraints/spike_programmer_pins.xdc; verified routed OBUF inputs are VCC for all four constant outputs.
- Historical timer entity name FPGA_TIMESTAMP_TIMER_16 is retained, but its output is 32 bits and tick divider 100 gives 1 us at 100 MHz. TM G_VERSION=03, HPU=09, max payload=256. ADC3 physically connected, earlier sine model retained as source.
- sim/ contains router and programmer testbenches. Dec2 active-low programmer behavioral simulation passed.
- project_rebuild.tcl and Vivado/Mercury_XU5_export.tcl are historical exports with machine-specific references/older BD; not the portable V3 entry point. Do not use legacy ADC3 model or older pin maps.
- The script derives board_safety.xdc and a cleaned ADC XDC excluding four stale debug hub commands. The Enclustra board timing Tcl and EDN are registered; PHY delay for live GEM0 is a [Vitis BSP patch](../../Vitis/timestamp_v3_uart_off/phy/README.md), not PL GMII timing.
- Generated project containers, checkpoints, logs and intermediate products remain out of Git. The exact December binary files are on the developer's PC; source plus validation manifest are versioned.

On new projects verify settings hook registration in utils_1 before runs. Missing module references generally mean source registration/order or missing pinned HPU IP. Keep Windows paths short, ample disk and use sequential jobs if OOC synthesis fails. See detailed build guide for staged commands and warnings.
