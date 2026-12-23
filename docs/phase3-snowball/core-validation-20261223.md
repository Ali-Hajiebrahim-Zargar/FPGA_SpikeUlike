# Logical SNBL core validation and standalone synthesis gate

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `c2c3c5e50d481b532ea898e2c177f8dbf87935b0`.
Observed:
```text
SNBL_CONTROL_BACKEND_TEST_PASS (1936 ns)
Command to backend, ASIC rail to mapped event, noninterleaved response: PASS (7106 ns)
Manual invalidation, raw event preservation and permission stop: PASS (14656 ns)
SNBL_CORE_TEST_PASS (14656 ns)
PHASE3_SNBL_CORE_SIMULATION_PASS
```
Both simulations passed. These are reported markers, not an independent rerun or full log. The core simulation uses FIFO depth 4 and synthetic signals, not physical hardware.

Next gate: standalone out-of-context synthesis of snbl_core, target xczu5ev-sfvc784-2-i, 100 MHz clock, FIFO depth 4096. The script generates utilization, hierarchical utilization, timing estimate and checkpoint, and checks inferred RAMB18/RAMB36 physical capacity against the 557056-bit logical FIFO. Capacity check is a necessary sanity check, not formal RAM functionality verification. No physical pin constraints, placement/routing, timing closure, CDC sign-off, full-project resource fit, bitstream, or board programming. Review synthesis warnings before integration; board isolation, pin mapping, VCCIO, coordinated ASIC idle/reset and safe control of EXTRA are still unresolved. No RTL or Phase 2 files changed in this commit.
