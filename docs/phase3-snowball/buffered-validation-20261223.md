# Phase 3 buffered receiver validation

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `2e246f0ec89e8ade9bb4910d3947e6e24832aa99`.
Observed:
```text
Note: FIFO full, pending event and stall: PASS
Time: 1233 ns
Note: 25 ordered records with exact dual timestamps: PASS
Time: 12395 ns
Note: SNBL_RX_BUFFERED_TEST_PASS
Time: 13313 ns
PHASE3_SNBL_BUFFERED_SIMULATION_PASS
```
The simulation used FIFO depth 4. Default depth 4096 has not undergone synthesis/resource verification. This records reported markers rather than reproducing the full original log or claiming an independent rerun.

Next gate: standalone pin controller. Runtime mapping is a direction-preserving permutation, with logical inversion, atomic configuration, explicit arm/disarm, manual output write, synchronized physical input monitor and active mapping readback. Manual rail patterns are restricted to zero/one-hot FIRST and mutually exclusive T0/T1. These checks do not implement a complete manual handshake.

The controller outputs separate value and output-enable vectors, not top-level pads. PERMIT and QUIESCENT are integration inputs, not hardware safety guarantees. No physical output enable, electrical isolation, ASIC reset/idle coordination, AXI/GUI command wiring or runtime safe map transition is yet validated. The eventual wrapper must establish these conditions, external idle bias when high-impedance, and synchronous control/CDC before hardware use.
