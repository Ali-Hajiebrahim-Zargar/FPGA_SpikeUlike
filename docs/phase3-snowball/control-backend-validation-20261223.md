# Control backend validation and logical core integration

Owner-reported Vivado 2025.1 console, 2026-12-23, commit `687aef69e14d599406fafecbbeec2acbf67f1b2e`.
Observed:
```text
Pin commands, mapped manual outputs, rejection and readback: PASS (826 ns)
Map completion, epoch readback, abort and RX status: PASS (1826 ns)
SNBL_CONTROL_BACKEND_TEST_PASS (1936 ns)
PHASE3_SNBL_CONTROL_BACKEND_SIMULATION_PASS
```
Reported markers, not independent rerun or full log.

The new logical core integrates buffered RX, backend, command interface and event serializer, with frame-locked round-robin event/reply arbitration. Backend adds an optional active extra readback port. In automatic mode FIRST/T0/T1 are idle; no automatic injection yet. Automatic EXTRA derives from trusted committed map, LAST_EN from decoder. Mapping trust is a separate wrapper condition: manual mode, permit loss or external configuration trust loss clears freshness; a new successful map commit while trust/permit are asserted restores it. Untrusted events retain raw address and timestamps, class/epoch/taxel/upstream zero. Backend readback remains the last committed logical table, not a certificate of physical trust. Physical integration must expose actual trust status and coordinate configuration changes before ASIC traffic. 

Disarm, manual mode or permit loss holds RX in reset and discards queued and partial records; an already serialized frame finishes under backpressure. A sticky RX_SESSION_STOPPED flag marks any automatic session stop (not an exact lost-event count). Normal stop must be coordinated with upstream stop/drain; emergency stop is not lossless. Quiescence is externally certified and further gated by FIFO empty and serializer idle. This does not independently prove sender idle or partial decoder drain. In particular any change to EXTRA must be coordinated at ASIC idle; this candidate is not a hardware safety controller. External permit and configuration trust must never be tied high for physical operation without validating the board and sequencing. Testbench uses synthetic inputs and EXTRA=0. Physical pin isolation, voltage, safe idle/reset, mapping authenticity, I/O buffers, timeout and network replay protection, active BD wiring, full synthesis and hardware testing remain open. No automatic upstream injection or physical pin connection in this commit.
