# Phase 03: DDR-backed DAC waveform playback

This phase integrates the existing Phase 2 FPGA/PS waveform protocol into the
FPGA API, SpikeUlike API, DAC controller and CLI. No additional RTL, Vitis
firmware or legacy BRAM wire-format changes are needed. [GUI controls](phase2-gui-integration.md)
are now integrated; experiment recipes remain a separate roadmap item.

## Usage (headless)

Use a fixed local UDP port, not the FPGA's destination port. The firmware
locks the source IP and port on the first extended DAC command (including
QUERY), and ignores other client endpoints until FPGA reboot. Do not run
another client concurrently. The CLI requires an explicit local port for DDR
commands; the API accepts ConnectionSettings.localPort (strongly recommended).

```sh
./build-cli/bin/spikeulike_cli --local-port 5002 shell
```

```text
connect 192.168.1.50
dac upload 1 0 10000 waveform.csv loop
dac status 1 0
dac start 1 0x01
dac status 1 0
dac stop 1 0x01
disconnect
```

The sample file contains unsigned decimal 16-bit DAC codes (0..65535),
separated by commas and/or whitespace, no header. For example:
`0, 16384, 32768, 49152, 65535, 49152, 32768, 16384`.
These are raw codes, not voltages. Choose codes appropriate to the
connected ASIC and DAC range. The default playback mode is `once`;
`loop` repeats until STOP. DACs are numbered 1..4 and channels 0..7.
START and STOP use an 8-bit channel mask for one DAC bank.

The 100 MHz clock gives 10 ns per period tick: 10000 ticks = 10 kS/s.
Waveform length and playback period are independent. Minimum period is
160 ticks (the protocol limit, not a measured achievable rate under
concurrent DDR, ADC, DAC and Ethernet traffic). The 512 MiB DDR waveform
pool is shared by all 32 channels; each descriptor is 64-byte aligned.
The theoretical maximum is 268435456 16-bit samples in the entire pool,
subject to allocator fragmentation and concurrent reservations. Huge
uploads may take a long time: UDP uses one acknowledged request at a time,
not a high-throughput bulk-transfer protocol.

## API

```cpp
// Existing verified UDP connection with V4 telemetry.
std::vector<std::uint16_t> codes = /* user waveform */;
auto commit = system.uploadDdrWaveform(1, 0, 10000, codes, true);
system.startDdrWaveforms(1, 0x01);
auto status = system.queryDdrWaveform(1, 0);
system.stopDdrWaveforms(1, 0x01);
```

SpikeUlike wraps FpgaClient::ddrUpload, ddrStart, ddrQuery and ddrStop.
DacController offers uploadDdr, startDdr, queryDdr and stopDdr; this
invalidates any legacy manual load acknowledgement on the affected
channels. The application session rejects legacy experiments while a
locally remembered DDR reservation exists. All DDR methods block on the
existing network worker for acknowledgement, with a two-second timeout per
attempt; the optional upload cancellation callback is checked between
chunks and before COMMIT. Call from headless/application code, not the
network telemetry callback. GUI integration should not block the UI thread.
Use the same application session/controller for manual operations.

V4 telemetry on a verified UDP link is a prerequisite, not a negotiated
firmware feature ID. The extended commands are explicit, not sent during
connection probing. Non-V4 firmware keeps its existing BRAM command path
and rejects DDR requests before sending them. No automatic DDR fallback,
command replay, waveform restart or auto-start is performed.

## Upload and playback semantics

- BEGIN declares channel, token, loop, period, count and IEEE CRC32 over
  big-endian wire sample bytes. CHUNK sends at most 124 samples, with an
  explicit sample offset. ACKs must match source, operation, token and
  channel and report correct cumulative progress. A late successful CHUNK
  ACK with an older offset is ignored.
- BEGIN, CHUNK and COMMIT may be retried once with identical payloads.
  COMMIT waits for PS B2 success, which means CRC validation and real PL
  descriptor acceptance. An echoed command or internal PL A0 reply cannot
  confirm upload. COMMIT arms playback without starting it.
- START is sent once, and requires a confirmed COMMIT in this connection
  session. After START, query the channel before any repeat START.
  QUERY reports DDR/loop/armed/running/finished/stopped/fault flags,
  fault bits, total, applied and remaining counts, and the 64-bit LDAC
  timestamp when valid. Bank-mask START/STOP responses are accepted as
  grouped acknowledgements; their sample counters and flags describe the
  bank's first channel, not all selected channels.
- Successful coordinated STOP releases PS memory and requests zero output.
  A one-shot waveform naturally holds its last code, and its DDR allocation
  remains reserved until explicit STOP. Explicit STOP may also stop a
  selected BRAM output, so choose the mask intentionally.
- Pre-COMMIT failure/cancellation attempts an acknowledged ABORT of the
  partial upload. A rejected BEGIN is not aborted; a busy slot may already
  belong to an existing waveform. A lost or rejected COMMIT, failed ABORT,
  or lost STOP leaves the reservation uncertain. Use explicit STOP
  (or reboot if firmware cannot recover); never guess a memory address,
  reuse a potentially published descriptor, or retry START/STOP blindly.
- Locally known or uncertain DDR reservations block legacy LOAD/START/STOP
  for those channels. Reservations are retained conservatively on loss;
  new connection epochs require new COMMIT for START. QUERY and STOP are
  available for recovery, including after process restart using the same
  endpoint. A newly started process cannot reconstruct the PS allocator
  from QUERY; do not assume a stopped/non-DDR PL status proves the slot
  is free. If the endpoint is lost, firmware reboot may be necessary.
  Disconnect/exit does not stop or release DDR waveforms automatically.
  Explicitly STOP before leaving a session.

No status constitutes analog voltage readback. Hardware faults, UDP loss,
fast reboots without heartbeat loss, token wrap and measured sustained
bandwidth remain hardware-validation concerns.

## Validation

Portable C++17 tests cover CRC, chunk boundaries, exact retry, stale and
wrong-token acknowledgement matching, 64-bit status timestamp, mailbox
cancellation, unsupported firmware, safe abort and uncertain reservation
handling, non-replayed START/STOP, and legacy command reservation guards.
A separate Qt UDP mock checks the actual FpgaClient network-worker path,
legacy compatibility, transaction ACK routing and BRAM echo after DDR STOP.

```sh
cmake --preset development
cmake --build --preset development --parallel
ctest --preset development -R 'ddr_waveform|dac_controller|hardware_api|protocol_compatibility' --output-on-failure
```

Qt6/CMake and FPGA toolchains were not available during this integration;
the new Qt loopback and full builds must be run on the development machine.
Verify a small one-shot and looping waveform with an oscilloscope, then
longer waveforms, multiple DAC channels and simultaneous ADC acquisition.

Phase 04 adds [recording synchronization metadata](phase2-recording-synchronization.md)
for confirmed uploads, explicit playback acknowledgements and per-channel LDAC queries.
