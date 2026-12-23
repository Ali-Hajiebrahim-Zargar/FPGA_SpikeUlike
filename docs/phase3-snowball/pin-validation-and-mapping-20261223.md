# Phase 3 pin-controller validation and mapping gate

Owner-supplied Vivado 2025.1 console, 2026-12-23.
Tested commit: `c30d4bf1c6e60ff7b3e413a9e56e7c5f94a772f4`.
Observed:
```text
Note: SNBL_PIN_CONTROLLER_TEST_PASS
Time: 236 ns
PHASE3_SNBL_PIN_SIMULATION_PASS
```
Compilation and elaboration completed. This is a transcription of the reported console markers, not an independent rerun or original complete log.

## Relative address mapping contract

Reference ACT encoder: event-driven-robotics/snowball at 285a8aff82c4cb3d73506019f5669a37e21c2fba, encoder/enc.act and encoder/inc.act. The encoder increments the upstream event and merges its local event. The SpikeUlike chain has physical Taxels 1 through 66, with disabled stages bypassed, as established in schematic review. Current programming_chain.cpp serializes SNBL enable in the reverse taxel order; the GUI's aer_enabled field is the inverse of SNBL.disable. The mapper must receive the effective enable mask (including shared enable conditions), not an unverified GUI edit or merely a proposed programming payload.

For an enabled taxel T, relative address A is the count of enabled taxels from T through 66 inclusive. With all enabled, A=67-T. With N enabled, the enabled extra encoder has local address N+1; an upstream input's original positive address is A-N-extra_enable. These classifications are model-derived and require a correct effective chip configuration and valid upstream protocol. Address zero or absent mapping is unknown, never a physical taxel.

The standalone mapper builds a lookup in 66 clock cycles and publishes a 32-bit epoch on completion; epoch zero means no valid map in event metadata. Epoch restarts on reset and wraps from FFFFFFFF to 1; host sessions must distinguish resets. Events preserve all original 136 bits. A configuration is accepted only with no presented input event and externally certified quiescence. Traffic or loss of quiescence during build aborts and invalidates the map. The integration must stop ASIC traffic, drain decoder/FIFO/transport, coordinate programming/latch and map commit, and keep metadata paired with the event. This standalone block does not yet enforce ASIC-level quiescence, observe actual programming success, or implement Ethernet/GUI wiring.

Physical pin direction/voltage/isolation, IOBUF and safe reset transitions, hardware validation, synthesis and timing remain open. No Phase 2 files are modified.
