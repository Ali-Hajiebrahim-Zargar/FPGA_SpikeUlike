# Phase 3 command interface validation and backend contract

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `194f86d8f1463898410f4661a8ee0002fee632b1`.
Observed:
```text
Eight valid commands, exact arguments and correlated responses: PASS (8906 ns)
Malformed, oversized, unknown and reserved-bit commands never dispatched: PASS (19196 ns)
SNBL_COMMAND_INTERFACE_TEST_PASS (20356 ns)
PHASE3_SNBL_COMMAND_INTERFACE_SIMULATION_PASS
```
Reported console markers, not an independent rerun or complete log.

## Backend
The backend instantiates the tested pin controller and address mapper and uses the validated opcode/argument handshake. Command interface wiring to this backend is a subsequent integration gate. Status 10 hex = rejected, 11 = map rebuild aborted. Pin writes return the post-operation pin snapshot; map writes return only after completion, rejection or abort. Map rebuild is prohibited while armed. Result bytes are big endian, unused bytes zero.

| Command | Result layout (24 bytes) |
|---|---|
| 01..05 | byte 0 flags: armed bit0, manual bit1, permit bit2, quiescent bit3; 1..2 synchronized physical inputs; 3 physical output value; 4 output enable; 5..10 input map; 11..14 output map; 15..16 input inversion; 17 output inversion; 18..23 zero |
| 06..07 | byte 0 flags: valid bit0, busy bit1, extra bit2; byte 1 enabled count; 2..5 epoch; 6..14 effective mask; 15..23 zero |
| 08 | bytes 0..1 FIFO level; byte 2 full bit0, RX fault bit1; byte 3 fault code; 4..23 zero |

The snapshot on an abort can retain the previous active mask/epoch; valid=0 means it must not be interpreted as a valid current mapping. No actual ASIC readback is claimed. Permission and quiescence are external synchronous conditions; physical isolation, voltage, actual I/O enable and ASIC idle/reset sequencing remain unverified. No physical output connection or bitstream is added. No automatic upstream injection or full manual handshake implementation yet. No independent timeout or replay protection; the command interface is single outstanding, and physical safety cannot depend on network delivery of DISARM. Future integration must gate/coordinate operation and reset across the full path and invalidate mapping on configuration changes.
