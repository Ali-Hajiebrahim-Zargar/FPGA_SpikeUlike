# Phase 3 serializer validation and shared manager gate

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `02c96b69a8d3327efa239b03d9b8ba38f0873918`.
Observed:
```text
Note: Two exact frames, all byte stalls and queued input: PASS
Time: 1206 ns
Note: SNBL_TELEMETRY_ADAPTER_TEST_PASS
Time: 1836 ns
PHASE3_SNBL_TELEMETRY_SIMULATION_PASS
```
Reported console markers, not an independently rerun simulation or the complete log.

This commit extends the existing manager with optional tenth source 0A. Original nine source identifiers and V4 framing are unchanged; round-robin modulo now covers ten sources. The same global sequence and first-accepted-byte timestamp capture are used. HPU source override 0A is rejected. Optional ports are defaulted for legacy VHDL instantiations, but the eventual BD must explicitly wire or tie off the new inputs. The existing manager regression is unmodified. New test connects the actual SNBL serializer and queues synthetic DAC/ADC one-byte payloads plus a five-byte HPU event while output is stalled. It checks full frames, shared sequence, TLAST, exact timestamp and source IDs, completion count, arbitration wrap. It is not a full DAC/ADC acquisition regression.

This changes the manager source on the Phase 3 branch only. BD wiring, command router, PS routing, host parser, physical I/O, full implementation and board validation remain open. No new bitstream has been produced.
