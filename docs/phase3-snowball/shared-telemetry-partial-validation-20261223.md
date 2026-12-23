# Shared telemetry validation: partial pass and testbench correction

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `9f25ab33ba0f421538d2b56f9253c676457c4d3a`.

- Legacy TELEMETRY_MANAGER_V4_TEST_PASS at 2840 ns.
- Four sources, exact V4 bytes, shared sequence, stalled output: PASS at 3546 ns.
- At 3556 ns XSim reported slice range direction mismatch at the final expect_frame call (line 115).
- Final shared telemetry marker absent; overall gate not passed.

The unconstrained frame argument may inherit ascending indices from a direct hexadecimal literal. Normalize positionally into a descending local vector before extracting bytes. The expected bytes, checks, stimulus, and all RTL are unchanged. Rerun both simulations; do not mark the gate PASS until the final marker is observed. No hardware testing or implementation was performed.
