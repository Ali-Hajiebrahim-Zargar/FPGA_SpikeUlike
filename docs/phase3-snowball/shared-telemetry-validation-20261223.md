# Shared telemetry validation and command router gate

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `1d5fdcb4cfbf31acaf0601459517a6a39c1cd2c5`.
Observed:
```text
TELEMETRY_MANAGER_V4_TEST_PASS (2840 ns)
Four sources, exact V4 bytes, shared sequence, stalled output: PASS (3546 ns)
SNBL_SHARED_TELEMETRY_TEST_PASS (4186 ns)
PHASE3_SNBL_SHARED_TELEMETRY_SIMULATION_PASS
```
Both simulations passed after the testbench-only vector normalization. This records reported markers, not an independent rerun or full log.

Next gate: optional TC V1 command output M_SNBL, ID 0A, route code A. Existing IDs and V2 Spike-only policy are retained. For SNBL, header bytes with invalid TKEEP cause rejection; malformed payload beats are forwarded with TKEEP=0, including terminal beats on length mismatch. Surplus bytes are drained. The future command endpoint MUST buffer and validate the entire frame (including sticky invalid TKEEP and exact opcode-specific length) before any side effect. Router alone does not implement command execution, acknowledgments, replay protection, hardware permission, or pin control. Sequence byte remains ignored by the existing router, so later SNBL command payloads must carry an explicit transaction identifier if required. New output ports are optional for legacy VHDL instantiation; BD integration remains necessary. The regression and new router test are pending local execution. No hardware programming.
