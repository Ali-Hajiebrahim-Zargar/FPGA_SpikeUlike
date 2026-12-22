# Local hardware APIs
The FPGA and SpikeUlike APIs are ordinary in-process C++17 libraries. No firmware, wire format or remote service has been changed. Host-side recording is supported.

```
Qt Widgets GUI / headless CLI
             |
       spikeulike_api
       |            |
   fpga_api     spikeulike_config (existing encoder)
       |
   Qt Core + Network
       |
   Ethernet / FPGA
```

- FPGA_API owns the socket worker, connection lifecycle, sequence allocation, packet encoding, receive parsing, and low-level counters. The worker is private to fpga_client.cpp. A fixed callback delivers decoded telemetry on the existing network thread.
- SpikeUlike_API owns ADC/HPU capture, waveform generation, programming-chain submission, PAER configuration, register polling and high-level queries. Capture algorithms and retained history sizes are unchanged.
- The GUI owns widget state and offline chip editing/undo history. It reads snapshots and calls SpikeUlike. No sockets or packet builders in the GUI. Packet previews are for diagnostics and don't consume sequence numbers.
- The standalone programming encoder remains usable without the FPGA. The high-level API accepts a configuration directory or a bit string.
- Command methods queue packets, not execution acknowledgements. `ConnectionStatus::linkUp` and `udp` still mean local transport readiness; `phase` and `health` expose verified UDP reachability. Status and counters are snapshots, not a transactional hardware state.
- By default opening UDP immediately sends a read-only HPU ID (0x5C) request. Exact command echoes from the configured IP/port verify the path; a separate HPU ID response/AXI diagnostic is observational because telemetry sequence numbers are independent. The worker sends a probe every 2 s, waits 500 ms, and marks Unresponsive after three consecutive misses; it keeps probing for recovery. No HPU Auto status dependency, firmware changes or automatic ADC/DAC restart. The GUI opts in to the separate PAER preset lifecycle below; the low-level heartbeat remains read-only. Optional heartbeat settings are on ConnectionSettings; disabling heartbeat exposes SocketOpen rather than verified Connected. TCP is unchanged.
- Probe sequences share the normal allocator, reserving the outstanding sequence until reply/timeout. UDP's 8-bit sequence cannot absolutely distinguish an arbitrarily delayed identical echo after wrap. Default logs suppress routine probe echoes and unsolicited ID responses; raw packet recording and total TX/RX include probes. NetworkStats::commandTx excludes probe sends. HPU ID diagnostics reflect observed ID responses, not a uniquely correlated read transaction. The heartbeat is a command and the firmware remembers the last sender: use a single client.
- On timeout the GUI and communication log flag potential acquisition/recording gaps; files and plot history are retained. No gap metadata is inserted into the existing recording format.
- Create/destroy SpikeUlike on the application thread with QCoreApplication (or QApplication). Polling settings belong to that thread; capture queries and FPGA command submission are thread-safe. Telemetry callbacks run on the network thread; they must never block or call back into FpgaClient. The network is joined before capture state is destroyed.
- A single application must own the FPGA connection: the firmware sends telemetry to the last UDP client. Do not run CLI and GUI simultaneously against the board.
- Disconnect/destruction closes communication, but does NOT stop all physical outputs or power down the board.

## Build
The root CMake entry point is recommended. The older GUI-directory entry point
uses the same central build configuration and remains supported for existing
native/Windows build directories.

```sh
cmake --preset development
cmake --build --preset development --parallel
ctest --preset development
```

For a headless build (Qt 6.5+ Core/Network, Boost 1.83+; no Qt Widgets):
```sh
cmake -S . -B build-headless -DXU5_BUILD_GUI=OFF -DXU5_BUILD_CLI=ON -DBUILD_TESTING=OFF -DXU5_BUILD_BENCHMARKS=OFF
cmake --build build-headless --parallel
```

Alternatively use the `cli` preset. The `core-tests` preset requires no Qt.
See [build and source organization](docs/cleanup-architecture.md) for all
presets, macOS dependency discovery and explicit test/benchmark builds.
The standalone encoder's Python/C++ equivalence test remains in
spikeulike_data_chain/cpp.

## CLI
```sh
./build-headless/bin/spikeulike_cli status
./build-headless/bin/spikeulike_cli --ip 192.168.1.50 hpu-read 0x48
./build-headless/bin/spikeulike_cli program spikeulike_data_chain/configs
./build-headless/bin/spikeulike_cli adc-monitor 1 0x01 1000
```
The last command monitors ADC1 pair 1 for 1000 ms, then sends a zero mask. Use only on an appropriate test setup; stopping is not hardware-confirmed. Status now waits for a matching FPGA UDP command echo. Program waits for socket transmission, not programming completion. HPU read waits for a response.

## API usage
```cpp
#include "spikeulike.hpp"
// Within a process with QCoreApplication:
xu5::SpikeUlike system;
system.connect({});
// Wait for system.status().phase == xu5::ConnectionPhase::Connected to verify the board.
system.enableAdcPairs(1, 0x01);
auto samples = system.recentAdc(1, 7, 2000);
system.stopAdc(1);
system.disconnect();
```
The headless loopback test is designed to exercise all ADC masks, sequence wrap, DAC preview/load, programming, HPU, ADC/AER reception and reconnect without physical hardware. Existing tests remain, and protocol assertions are active in Release. Hardware validation and actual throughput comparisons are separate.

Not implemented: experiment synchronization, Python bindings, power control, persistent service, SSH or browser GUI.

## Automatic PAER reception
The GUI enables Configure on connection by default (toggle for the current application run). SpikeUlike's API defaults to opt-out so CLI status and read commands remain read-only. Call `setAutoPaerOnConnect(true)` before connecting to opt in. On the first verified UDP connection it queues the selected RX_CNFG (0x48 = 0x140A0203 by default), AUX_CTRL (0x60 = 0x00000002) and CTRL (0x00 = 0x00002002) full-register writes, waits for fresh successful AXI write acknowledgements, then reads all three registers. Configured requires matching fresh readback with successful AXI status; each stage has a three-second timeout. HPU polling pauses during verification. Reapply explicitly overwrites the selected preset registers and verifies them. `setPaerProfileOverride(PaerProfile::Legacy)` selects 0x02000100 before connecting; `PaerProfile::Preserve` performs readback without preset writes. Firmware capability detection does not select the electrical preset. `configurePaer()` remains the immediate command-only method (read-only in Preserve); `applyPaerVerified()` is the verified application-thread operation. Auto status is disabled by default. See [Phase 1 hardware monitor](GUI/cpp_qt6_realtime_v1/PHASE1_HARDWARE_MONITOR.md) for capability and programming verification.

After heartbeat loss the state is unknown until readback. Matching registers require no writes. If the preset was previously verified and has changed, automatic recovery restores it only when the preference is enabled and no manual preset-register writes have occurred in this session. Manual edits mark the state custom and prevent recovery overwrite until explicit Reapply or a new connection. A heartbeat is not a boot identifier: external changes cannot be distinguished from reset, and a fast reboot that does not cause a detected heartbeat loss is not detected by this mechanism. Telemetry replies have independent sequence numbers; verification uses fresh per-address response counters, not transaction IDs, so avoid concurrent external register access. No ADC/DAC/chip programming commands are replayed.

## Programming feedback
The Spikeulike tab displays the latest programming request (queued, socket write accepted, matching firmware echo, failure or five-second echo timeout). The tracker compares the complete command bytes, including sequence number. It is independent of diagnostic log filtering and overflow. An echo confirms firmware receipt only, not DMA success or serial marker verification. No physical programming progress percentage is inferred. A new request replaces the tracked request.
Native Qt abstract buttons and tab clicks use a short visual pulse without changing layout or delaying the command. The optional embedded web editor uses CSS press feedback.

## Unified recording (backend, Phase 01)
`RecordingSelection` resolves named ADC signals or physical channels into four 12-bit masks, and AER taxels/circuits or raw addresses into a 512-bit mask. `aer_signals.hpp` centralizes the existing software mapping; addresses 330–511 remain available as raw addresses, and mapping is not hardware-verified. Selection is fixed per session.

```cpp
xu5::RecordingSelection selection;
selection.addAdcSignal("voltage_generator.vb_dc");
selection.addAdcSignal("sa.mem");
selection.addAerTaxel(1,{xu5::AerCircuit::SA,xu5::AerCircuit::FAEbb});
system.startUnifiedRecording("run.xu5sig",selection);
// Enable required pairs explicitly, preserving other owners' requests.
system.applySignalSelection({});
// ... collect data ...
system.stopUnifiedRecording();
auto result=system.unifiedRecordingStatus();
```

The new recorder accepts matching received ADC and HPU telemetry before plot processing. It retains receive order, full raw AER words, original packet timestamp and source/channel fields. New recordings use XU5SIG2 (32-byte records with a 64-bit raw timestamp); replay also reads legacy XU5SIG1 (28 bytes). ADC records are batched per frame; the shared BinaryRecorder coalesces bounded groups outside its queue lock and counts logical records rather than batches. The 8 MiB / 32,768 queued-entry limits remain; in-flight writes are additional bounded memory. Queue overflow and disk failures are terminal writer errors, not silent drops. Per-signal counters represent accepted records, not guaranteed durable writes; global writer counters report writes and detected drops. `bytesWritten` includes the header.

The API does not automatically start/stop physical acquisition; callers coordinate pair masks and PAER configuration. `requiredAdcPairs` and `applySignalSelection` retain the active unified recording's pair dependencies alongside legacy recorders. Direct low-level ADC stop/enable commands can still override those requirements. The synchronous stop method remains available; requestStopUnifiedRecording seals admission immediately and drains/finalizes on a worker. A .xu5sig.json sidecar is written atomically at start and end with selection, calibration (unknown if unspecified), exact decimal-string counters, and integrity status. A detected heartbeat loss, explicit disconnect/reconnect or writer failure ends the session as incomplete; no auto resume. GUI shared controls in Signal Monitor and HPU Core select any registered ADC signal and AER sources via taxels/subcircuits, raster snapshot, raw addresses or all events. The GUI opens the recording first, then requests required ADC pairs without changing manual logical acquisition requests. Normal session stop reconciles only touched ADCs against current manual and legacy recorder requirements; no masks are replayed after detected connection loss or explicit reconnect. Pair enable/disable commands are queued, not physically verified. The API startUnifiedRecording itself still does not send acquisition commands. Legacy controls remain available. Full-scale metadata is a start-time snapshot; no calibration verification. ADC sequence diagnostic deltas are observational, not proof of continuity. Async finalization can fall back to synchronous stop if thread creation fails. Signal Replay uses shared V3/V4 FPGA telemetry time by default; host receive time is an explicit fallback.

Run the Qt-free recording test using the headless build configuration below. The synthetic writer benchmark is available as `xu5_recording_benchmark [frames] [target_frames_per_second]` in the GUI CMake build directory (or its configuration subdirectory on multi-config generators). It writes to a unique temporary directory and removes its file on exit. A target of 0 requests unpaced throughput. This measures synthetic encoding and disk writing, not FPGA, network or actual acquisition throughput. A queue failure terminates the benchmark with a nonzero exit status. GUI full-scale and tick controls are locked while a session records/finalizes; the start-time voltage scale is still a user-entered assumption. Manual acquisition remains independent of the unified session. The GUI releases session-only ADC pair requirements on stop while retaining manual and legacy recording dependencies, provided the same verified connection remains available.

## ADC recording
Each ADC can have one group recording (fixed channel mask) and up to twelve separate individual channel files. The plot-level Record/Stop button operates on the individual session for that ADC and channel. Embedded grid, embedded single, detached grid and detached single views share the same session and counters. The group file is independent: overlapping channels may be written to both files intentionally. Stop all recordings stops the group and individual sessions for that ADC only. Changing acquisition masks, clearing plots, changing plot view or closing a detached window does not stop recording. A disabled acquisition pair supplies no new samples. Recording starts at the next received sample, not the retained plot history.

```cpp
system.startAdcChannelRecording(1, 1, "adc1_ch1.xu5sig");
system.startAdcChannelRecording(1, 7, "adc1_ch7.xu5sig");
auto status = system.adcChannelRecordingStatus(1, 1);
system.stopAdcChannelRecording(1, 1); // CH7 keeps recording
system.stopAllAdcRecordings(1);
```
Files use the XU5SIG2 header and 32-byte big-endian records: host Unix ns (u64), timestamp tick ps (u64), raw FPGA timestamp (u64), sequence/version/source/channel (four u8), raw ADC code (u32). Per-channel status includes elapsed milliseconds, written/queued/dropped records, path and error. The writer thread is created only for an active session; stopping drains and closes the file. A file with an overflow or write error is incomplete. Group and individual files preserve raw FPGA timestamps; replay reconstructs the epoch. Maximum concurrent recording throughput is not yet validated.

## Signal Monitor acquisition controls

The circuit sidebar selects visibility only. Each card has a Start/Stop acquisition request independent of visibility, plot pause and recording. Start selected adds visible channels to existing requests; Clear view does not send hardware commands. The dashboard distinguishes visible, explicitly enabled, receiving (including paired/unsolicited channels), and recording signals. Starting/No data/Live reflect observed samples, not hardware execution acknowledgements.

The GUI retains a 12-bit logical request mask per ADC and uses `requiredAdcPairs(adc, channels)` to combine it with active individual/group recording dependencies. Only the affected ADC's complete six-bit pair mask is queued when it changes or was unknown. CH1/CH7 through CH6/CH12 share pairs. Stopping one request can leave its physical channel streaming; Paired live and REC only describe this explicitly. Stopping a recording reconciles known masks on explicit user action, releasing pairs no longer needed. Record enabled includes hidden enabled channels. Detached windows are views, not independent acquisition requests. Stop all acquisition explicitly overrides every pair and confirms active recording closure. Plot history is retained.

Explicit reconnect/disconnect resets local logical requests and queued-mask knowledge without replaying hardware settings. Unrequested RX can indicate acquisition remaining on the board; use Stop all to request a known zero mask. UDP command queuing is not execution confirmation. Existing firmware and recording format are unchanged.

## ADC live display

Each physical ADC channel has its own display settings (5 s live window, manual 100 bins/s by default, Auto Y enabled). Embedded grid, embedded single, detached grid and detached single views share the same channel settings: edits propagate in both directions, and closing/reopening a channel window or switching channels preserves its settings for the running application. Channels on different ADCs are independent. The grid shares the FPGA time reference but not the window duration or rate. Mode, units, reduction, Auto rate and Auto Y are also shared per channel; pause, manual zoom and restart baseline remain local to each view. Settings are not persisted across application restarts. Min / Max is the default and preserves actual extrema with up to two points per bin; Average uses rounded mean code and mean timestamp; Decimation keeps the earliest sample of each occupied bin and can alias. Empty bins are not interpolated. Auto targets plot width; manual display rate is capped at 2,000 bins per plot. Full raw history and the consecutive raw AD7266 reference mode bypass configurable downsampling. Drag/scroll zoom freezes that trace until Fit or double-click; Pause freezes the view only. Display settings do not change acquisition, files or retained raw data. The existing 50 ms refresh timer is unchanged.

`windowAdc(adc, channel, endSeconds, durationSeconds, displayRateHz, reduction, maxBins, baseline)` returns a display-only snapshot with raw sample count and extrema. Use `latestFpgaTime()` for the common V3/V4 live time anchor, or per-source `adcStatistics(adc).latestTimeSeconds` for legacy V1. Raw extrema drive autoscale even in Average/Decimation modes. Timestamp bins use received FPGA timestamps (V3 payload completion, V4 conversion start). The raw buffer remains 250,000 samples/channel. When a sample leaves that buffer, it is accumulated into a separate display-only 1 ms history bin, retaining first/last sample, extrema, sum, count and timestamp sum. The history is bounded to the last 60 s of channel FPGA time (raw history can last longer at low rates). Live windows automatically combine disjoint archived and raw samples, so old samples do not count twice. Archived bins cannot be split exactly: partially overlapping query/baseline edge bins are skipped and output bin boundaries can differ by up to 1 ms for historical data. When historical data is present, the display bin rate is limited to 1 kHz or the existing plot cap, whichever is lower. The plot marks the use of 1 ms history. A longer window cannot reconstruct evicted raw data; the raw export and AD7266 mode still use raw RAM. Ordered buffers use binary search and existing min/max blocks when a block fits inside one bin; unordered timestamps fall back to a scan. Average scans the visible raw samples. Actual GUI/recording throughput has not been benchmarked.

Both group and individual channel file recorders receive every matching valid ADC sample directly from incoming telemetry before capture/display processing. Neither raw eviction nor archived binning can change the file content or recording rate. Network packet loss, writer queue overflow and disk errors can still make a recording incomplete; monitor sequence gaps and recording dropped/error status. Raw codes and timestamps are preserved in XU5SIG2.

## Signal Replay and CSV export

The Signal Replay tab opens completed XU5SIG1 or XU5SIG2 (.xu5sig) recordings. Choose FPGA time or host receive time before opening; select a recorded channel and start/end in seconds relative to the file start, then Load segment. The first 20 s or shorter file are loaded by default. The bottom timeline spans the complete recording: drag its left/right handles to change segment start/end, or drag the highlighted body to translate the selection without changing duration. Numeric fields update while dragging, and the segment reloads asynchronously on release. The lower playhead lane seeks within the loaded selection without moving its boundaries. Numeric boundary edits remain available for exact timing, followed by Load segment. CSV interval export uses the same start/end fields. Playback has play/pause, stop/rewind, seek, loop, 0.25x to 10x speed, an adjustable rolling time window (5 s), Auto Y and configurable preview rate (100 bins/s by default). File indexing, segment loading and CSV export run off the GUI thread with cancellation. The sparse index has a checkpoint every 4096 records. Preview is min/max reduced (up to 100,000 bins per segment, 4,000 plotted points), not reconstructed raw data. The original file is never edited. Choose a smaller interval/higher display bin rate for finer inspection. ADC only in this initial version; AER and raw packet captures are not supported.

Export CSV (raw samples) reads the original file independently of the preview, with scopes selected channel/interval, all channels/interval, or all channels/full recording. Each row represents one original recorded sample, with columns time_s, host_time_ns, fpga_timestamp, tick_ps, sequence, version, adc, channel, raw_code, voltage_v. The time basis is the one selected at file open. Voltage is computed from user-entered full scale times code/4096, because VREF/RANGE are not stored in the binary file. CSV is streamed in bounded chunks to an atomic QSaveFile; cancel/error does not commit a partial destination. Recording remains binary for throughput. CSV export never downsamples and does not send hardware commands. FPGA time extends rollover assuming gaps and reordering below half the counter period and preserves late timestamps. Detected ambiguity or changed format/tick requires host receive time. Both time bases are packet/receive timing, not individual conversion timestamps. Network loss or recording failures cannot be recovered by export.

**Save DAC waveform CSV** is a separate Signal Replay export for exactly one selected
ADC track over the selected segment (use Full to select the entire recording).
It writes only `time_s,voltage_v`, with the first chronological sample at zero
and original calibrated voltages in the GUI DAC range of 0..1.8 V. It uses the
active replay clock, retains irregular intervals and gaps, and performs no
resampling or clipping. It keeps the last original record at each duplicate
timestamp and reports the removed count. Chronological recordings stream in
bounded chunks; if the selected ADC segment actually has late
timestamps, it is sorted with a 4,194,304-sample memory bound (choose a shorter
segment if exceeded). Out-of-range voltages and fewer than two distinct
timestamps are rejected without committing a partial CSV. Import the file in
DAC > Custom CSV and choose the desired playback rate.


### Live recording monitor
The Recording tab opens automatically for new GUI unified sessions and reuses TraceWidget, AdcDisplayControls, ChannelCapture reduction and eventui::Raster. It displays only accepted selected records in a bounded preview (20,000 recent raw samples per selected ADC channel plus up to 60 s of 1 ms reduced ADC history, 100,000 AER events total). No growing-file reads or extra hardware commands. Shared FPGA telemetry time starts at the earliest accepted record; late timestamps retain their actual time. Manual history clears do not affect the preview. Plot pause and zoom are display-only; individual zoom freezes the corresponding view. The finalized preview is retained until a new session starts. Open in Signal Replay loads the saved file. Headless callers can opt in via the fourth startUnifiedRecording argument; default is off. Preview retention is not a recording completeness guarantee. Cross-source hardware synchronization and synchronized interactive zoom are not implemented.

Recording monitor uses the same min/max, average and decimation history reducer as Signal Monitor. Evicted raw samples are accumulated into bounded 1 ms history bins; reduced views can cover the requested window even after the 20,000-sample raw ring wraps. Raw mode remains limited to that ring. History-bin boundaries are approximate and the UI distinguishes raw eviction from expiration of reduced history. The shared FPGA telemetry clock and full-resolution binary recording are independent of reduction.

The Recording workspace has a compact shared session header, wrapping display toolbar, and a persistent Columns preference (Auto or 1–4). Auto uses available viewport width to choose up to three ADC columns. AER spans the full grid; existing plot widgets are rearranged without resetting zoom or pause. Rows expand into available space and scroll when their minimum sizes cannot fit. Long plot/status labels elide with full text in tooltips. Display control settings and acquisition/recording semantics are unchanged.

### Phase 2 ADC sampling periods

The shared acquisition manager supports independent per-ADC channel-rate targets,
with automatic conversion-period recalculation when the effective pair mask
changes. See [configurable ADC acquisition](docs/phase2-adc-acquisition.md)
for API signatures, CLI examples, asynchronous hardware readback and limitations.
Legacy mask-only commands and display-only downsampling remain unchanged.

### Shared FPGA telemetry time
`TimestampManager` is shared by the hardware API, recording preview and replay. V3 assumes the repository's 100 MHz clock / divider 100 shared 32-bit telemetry counter (1 us, rollover 4294.967296 s); the configured tick is stored in each record. Live ADC and HPU capture share one extended clock per connection; active ADC windows and the HPU raster/rate use its latest timestamp. Inactive manual ADC plots retain their last sample. Legacy V1 capture remains per-source; mixed V1 replay requires Host. Unified previews and replay reconstruct relative time from selected records, normalized to the earliest FPGA timestamp, including late arrivals. Preview advances only on accepted records; no artificial host extrapolation. Manual windows advance with received FPGA telemetry, not wall-clock time. Host timestamps remain available for receive diagnostics and raw export. V4 uses a fixed 10 ns tick, with a connection-relative clock computed from the full unsigned 64-bit counter; SIG2 files retain the original raw timestamp.

For V1/V3 the manager selects the nearest modulo epoch to its high-water tick; a half-period ambiguity or receive gap of at least half the counter period is suspect. V4 does not need wrap reconstruction. For all versions, format/tick changes and backward steps over 1 s are treated as suspect. Live discontinuities reset capture history/statistics rather than joining unrelated epochs; explicit reconnect and tick changes also reset live capture. HPU register replies are retained. The recorder preserves raw records and marks detected timing discontinuities incomplete, disabling the preview; the sidecar records `fpga_time_error`. Auto replay falls back to Host if ambiguity is detected or metadata reports it; explicit FPGA replay rejects that condition. These are conservative heuristics, not complete reset detection: no boot ID, and small resets or large forward jumps can look valid. V3 timestamps are assigned at payload completion. V4 ADC timestamps mark conversion start and HPU timestamps mark event capture. DAC status replies can contain historical LDAC times, not analog settling times; firmware-only waveform responses lack hardware timestamps. These are not measurements of physical latency. See [Phase 2 integration](docs/phase2-integration.md).

Recording plot navigation: normal two-finger trackpad scrolling and unmodified mouse-wheel events scroll the page instead of zooming ADC or AER plots. Native trackpad pinch zooms at the gesture position; Command/Control + scroll also zooms, as does drag selection. Double-click or Fit / Live restores the view. Instructional plot hover tooltips are removed from ADC traces, AER raster and Signal Replay canvas; empty-state and data-integrity notices remain. Other live monitor wheel behavior is unchanged.

## Shared application lifecycle

The GUI and CLI instantiate the same `ApplicationSession` with an existing
`SpikeUlike` on the Qt application thread. The session owns
`AdcAcquisitionManager`, `DacController` and the active
`ExperimentController`. Its Qt Core timers service manual DAC commands (25 ms),
acquisition reconciliation (500 ms) and active experiments (10 ms).
Optional DAC monitor visibility only controls idle polling; busy commands still
progress with the DAC tab hidden. During an experiment the manual DAC timer
does not run the controller, avoiding competing verification. Experiment
recording uses the same acquisition manager and selection as manual unified
recording. Start restrictions, cancellation and release are shared; the GUI's
modal progress dialog remains a presentation and interaction guard. Headless
callers need a running QCoreApplication event loop. The low-level controller
interfaces are retained for manual operations; callers must not bypass
experiment ownership with direct hardware mutations. No additional application
thread, telemetry buffers, wire changes or recording-format changes.

## Phase 2 DDR DAC waveform playback

Explicit DDR upload/START/QUERY/STOP methods are available alongside the
legacy BRAM API. They validate firmware acknowledgements rather than relying
on UDP command echoes. See [DDR waveform playback](docs/phase2-ddr-playback.md)
for API and CLI examples, endpoint ownership, recovery and verification.

## Phase 2 recording and synchronization metadata

XU5SIG2 sidecars now retain exact V4 time references, observed clock epoch,
ADC configuration and readbacks, DDR descriptor and playback observations.
No raw format or acquisition/polling behavior changes. See
[recording synchronization metadata](docs/phase2-recording-synchronization.md)
for fields, alignment examples and limitations.
