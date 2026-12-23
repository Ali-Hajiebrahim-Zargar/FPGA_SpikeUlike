# Phase 3 address mapper validation and telemetry candidate

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `a0d012c5a8c411d57ebf9f2860f1e34ba4844957`.
Observed:
```text
Note: 640 relative-address classifications across five masks: PASS
Time: 9836 ns
Note: SNBL_ADDRESS_MAPPER_TEST_PASS
Time: 10656 ns
PHASE3_SNBL_MAPPING_SIMULATION_PASS
```
Compilation and elaboration completed. These are reported markers, not an independent rerun or the complete original log. No physical configuration readback was demonstrated.

## Candidate V4 SNBL event format

Existing V4 manager uses 12-byte header: version=04, sequence, timestamp64 BE, source, length-minus-one. Reserve candidate source 0A for SNBL, subject to complete PS/API/GUI integration review. Use start acceptance timestamp in the header and end acceptance timestamp in payload. One event per packet, 17 payload bytes, header length-minus-one=10 hex, total 29 bytes before network framing.

| Payload offset | Field |
|---|---|
| 0 | event type 50 hex |
| 1 | bit 7 polarity, bits 6:0 raw address |
| 2 | class (0 unknown, 1 taxel, 2 extra, 3 upstream) |
| 3 | physical taxel 1..66, zero if not local |
| 4 | positive upstream address, zero otherwise |
| 5..8 | configuration epoch32 BE |
| 9..16 | end timestamp64 BE |

Timestamp unit 10 ns; unsigned modulo subtraction for duration, only within a continuous counter session. Buffered historical timestamps must not be used as evidence of a current clock reset. Adapter captures all fields in one handshake and holds output and timestamp stable under stalls. Test vectors include a local event and an upstream event, exact bytes and reset. An adapter reset mid-frame requires coordinated downstream reset.

This commit implements only the standalone serializer. Shared telemetry manager still has nine sources, host protocol currently rejects 0A, and PS routing, command/response types, GUI and end-to-end testing remain open. No existing source IDs, Phase 2 files, physical pins or active build manifest are changed.
