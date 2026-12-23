# Phase 3 Snowball validation: RX decoder

Owner-supplied Windows Vivado 2025.1 simulation console, 2026-12-23.
Tested commit: `f35b8e8af535d3a9a7230cbc907ebb8298995893`.
Observed:
```text
Note: 254 addresses/polarities, timestamps and backpressure: PASS
Time: 153736 ns
Note: SNBL_RX_DECODER_TEST_PASS
Time: 154693 ns
PHASE3_SNBL_RX_SIMULATION_PASS
```
Compilation and elaboration completed. The testbench includes malformed token, address overflow and reset checks. This is a transcription of the reported console markers, not an independently rerun simulation or the original full log. No physical hardware, timing closure, CDC sign-off, or ASIC pad polarity verified.

Next gate: standalone buffered receiver. FIFO default 4096 records of 136 bits; testbench uses depth 4 to force backpressure and pointer wrap. The decoder pending register adds one completed event beyond advertised FIFO capacity. Runtime pin control, mapping, FIFO synthesis/resource verification, AXI and GUI integration are not yet implemented.
