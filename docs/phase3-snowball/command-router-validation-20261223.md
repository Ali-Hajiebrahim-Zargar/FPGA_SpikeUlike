# Phase 3 command router validation and command-interface contract

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `f578018aec99461d12dab63d206b63c95ebe99e3`.
Observed:
```text
TB_PASS_ROUTER: legacy v1, Spike v2 422 bytes, invalid v2 route (4500 ns)
SNBL valid, stalls, malformed frames, invalid headers, V2 reject and recovery: PASS (866 ns)
SNBL_CMD_ROUTER_TEST_PASS
PHASE3_SNBL_COMMAND_ROUTER_SIMULATION_PASS
```
Reported console markers, not an independent rerun or full log.

## Candidate command payload (TC V1 source 0A)

Opcode byte, transaction ID32 big endian, arguments:

| Opcode | Args | Description |
|---|---|---|
| 01 | none | read pin status |
| 02 | in-map6, out-map4, in-invert2, out-invert1 | configure pin mapping |
| 03 | mode1 (0 auto, 1 manual) | arm |
| 04 | none | disarm |
| 05 | value1 | manual logical outputs |
| 06 | mask9, extra-enable1 | configure effective Taxel map |
| 07 | none | read Taxel mapping |
| 08 | none | read RX status |

All multi-byte values big endian. Map entries retain the nibble ordering of snbl_pin_controller. Input-map top 4 bits, input inversion top 5 bits, Taxel mask top 6 bits must be zero. Extra and mode accept only 0 or 1. Pin-map permutation, quiescence, manual one-hot and hardware permission are backend checks. Commands are not executed until full frame validation and backend handshake. Arguments are left aligned in 128-bit vector with unused bytes zero.

Response payload: type 51 hex, echoed opcode, transaction ID32 BE, status1, 24 result bytes; 31 bytes total, V4 header time is response capture time. Status 00 success, 01 malformed, 02 unsupported opcode, 03 invalid argument/reserved bits, backend errors >=10 hex. Result field semantics will be defined with backend. Invalid frames produce zero result; transaction ID is zero if fewer than five bytes or unknown bits. Header errors discarded by router may have no reply.

This commit is a standalone command interface, not an executor or connected GUI. No replay suppression, timeout, or out-of-band emergency disarm yet. A missing backend reply or TLAST may stall until coordinated reset. A full command must be consumed before output reply; downstream control/telemetry arbitration and reset coordination remain open. No physical output or build manifest is changed. Existing Phase 2 release remains pinned.
