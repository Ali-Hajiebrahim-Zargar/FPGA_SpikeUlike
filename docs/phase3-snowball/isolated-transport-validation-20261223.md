# Isolated SNBL end-to-end transport acceptance

Owner-supplied Vivado 2025.1 console on 2026-12-23 17:02:40--17:02:42, FPGA commit b6eda3e5df7356c80a73f746e893c5a5c89d9df3. Compilation and elaboration succeeded. At 14056 ns the testbench reported:
- Isolated commands, ARM rejection, malformed recovery, HPU coexistence and exact V4 frames: PASS
- SNBL_ISOLATED_TRANSPORT_TEST_PASS
- PHASE3_SNBL_ISOLATED_TRANSPORT_SIMULATION_PASS

The test covered six correlated SNBL command replies and one synthetic HPU telemetry frame, exact V4 bytes, shared sequence, reply timestamp association, stalled output, denied automatic and manual ARM, pin status, malformed frame rejection and recovery. No physical SNBL input stimulus, board programming, or full PS/UDP path tested. The isolated wrapper is still deliberately unable to drive ASIC pins. This is an evidence-only commit.

Before physical integration: verify the five FMC connections independently against connector/module pin tables; confirm actual I/O voltage, isolation of shared PE1 switch/button/SC nets, and wiring. Review permission/quiescence and configuration trust lifetime, EXTRA_EN stability, and host-visible stop/trust status before enabling outputs. Do not treat logical mapping validity as ASIC configuration readback. The Phase 2 release remains unchanged.
