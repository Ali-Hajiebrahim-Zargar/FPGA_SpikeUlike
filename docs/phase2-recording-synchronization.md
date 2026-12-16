# Phase 04: recording and synchronization metadata

All existing signal recording entry points (unified, group, per-channel, AER)
continue using XU5SIG2, the same writer and the same adjacent `.xu5sig.json`
sidecar. This step adds an optional `synchronization` object (version 1) to
sidecar schema 2. It does not change the 32-byte binary sample format, CSV
format, replay timebase, calibration or existing integrity fields. Old XU5SIG1
and XU5SIG2 recordings still work. No waveform samples or events are synthesized.

## Exact FPGA time reference

- `record_time_bounds`: first and last **accepted** records in file order,
  including raw timestamp, telemetry version, tick in ps, and PC receive time
  in ns. Also includes minimum/maximum V4 ticks when all accepted records are V4.
- `source_time_bounds`: the same summary for each recorded ADC source (5..8)
  and AER source (9). Unselected samples, HPU register responses and DAC
  acknowledgements do not contribute to these bounds.
- `v4_replay_origin_ticks`: the minimum accepted V4 timestamp, which corresponds
  to time zero in FPGA-based Signal Replay, even when an earlier timestamp
  arrives late. Present only for a finalized, complete, nonempty all-V4 recording
  without an observed clock/connection discontinuity or writer loss.
  `v4_alignment_available` is false otherwise; raw bounds are still preserved
  for diagnostics. V1/V3 use the existing replay clock reconstruction.
- `fpga_clock_epoch_id_at_start`, `fpga_clock_epoch_id_at_end`: host-generated
  UUIDs identifying the observed shared-counter epoch. A connection replacement,
  detected clock regression/format change, heartbeat loss or explicit capture
  timebase reset starts a new ID. These are not FPGA boot IDs. Equal IDs
  support alignment of separate files from the same observed epoch; they do
  not prove reset-free hardware operation.

The V4 counter runs at 100 MHz (10 ns/tick). Raw ticks, host nanoseconds and
64-bit counters are decimal **strings** in JSON to avoid precision loss.
ADC ticks describe conversion start and AER ticks describe event capture;
neither is PC receive time. A DAC QUERY with a valid LDAC timestamp reports
its last sample application event, not analog settling time or the first
edge of a waveform. START/STOP/COMMIT ACKs do not establish DAC edge time.

To align a valid per-channel DAC QUERY observation with Signal Replay:

```python
import json

with open("run.xu5sig.json") as f:
    sync = json.load(f)["synchronization"]

if sync["v4_alignment_available"]:
    origin = int(sync["v4_replay_origin_ticks"])
    for item in sync["control_observations"]:
        if item.get("type") == "ddr_dac" and item.get("operation") == "query":
            tick = item.get("last_ldac_fpga_ticks")
            if tick is not None:
                seconds = (int(tick) - origin) * 1e-8
                print(item["dac"], item["channel"], seconds)
```

Subtract integer ticks *before* converting to seconds. A negative result
can be valid if the last LDAC event preceded the recording. Only relate
files or experiment markers when their observed clock epochs match.
The experiment sidecar's existing host-monotonic markers also gain
`host_ns`, `fpga_clock_epoch_id` and `latest_shared_telemetry` with exact
raw reference ticks and receive time. These markers remain host observations,
not hardware-trigger timestamps.

## ADC configuration and readback

For each selected ADC, `hardware_at_start` and `hardware_at_end` store the
most recent host-side queued pair mask, explicitly queued conversion period,
requested samples/s per enabled channel, and nominal per-channel rate computed
from the actual queued pair count. All are nullable if unknown. A mask-only
command retains the previously queued period; it does not imply the
firmware reset default. Rate changes after a writer opens appear in
`control_observations` (important because opening the writer comes before
enabling acquisition). The final snapshot is taken when admission is sealed,
before automatic acquisition release can change masks.

Available hardware readbacks are stored separately: mask, busy/configuration
error, FIFO level, conversion period, dropped-conversion counter, raw
register value, response FPGA timestamp and host observation time. The
first/latest register responses received during recording are stored in
`adc_readback_windows`. A dropped-conversion counter delta is provided only
when two in-session observations are available, no discontinuity was detected,
and the counter did not visibly regress. It describes the interval between
those observations, not the entire recording or lost channel samples.
The three register replies are independent, possibly stale, and not an atomic
snapshot. Any inferred hardware rate requires both state and period readings.
`adc_socket_tx` reports cumulative-counter differences for queued, sent and
failed commands and pending commands at the seal boundary; a successful
host send still does not prove execution.

This phase introduces **no automatic polling, status requests or acquisition
commands**. Readback is passive: use the existing ADC hardware diagnostics or
`adc hardware ADC` in the same CLI session to collect observations, preferably
near both recording boundaries if available. Missing observations remain
null; no default rate or zero drops is assumed. The queued settings and
recorded signal samples remain available without readbacks.

## DDR waveform and playback observations

DDR uploads confirmed by PS COMMIT retain DAC/channel, sample count, period,
loop mode, nominal sample rate and the same CRC32 used for the upload, without
rehashing or copying the waveform. A waveform uploaded before recording is
included in the start snapshot. During recording, the bounded control journal
contains completed upload, grouped START, per-channel QUERY, STOP and failed
operation observations, with host request/observed times, token/status and
confirmed descriptor or query details as applicable. QUERY records include
running/armed/finished/stopped/fault flags, applied/remaining samples, and the
last valid LDAC timestamp. They can also describe BRAM channels on supported
V4 hardware. Group START/STOP acknowledgements do not provide per-channel
progress, so their misleading bank-first-channel fields are not saved as
per-channel state. Successful or ambiguous STOP invalidates the remembered
descriptor; current PS allocation state is not reconstructed from telemetry.

No extra DDR queries are issued by the recorder. Query explicitly when
meaningful; this avoids taking ownership of the firmware UDP endpoint or
interrupting playback. Upload metadata identifies sample contents by CRC32,
not a saved copy of the input waveform. Keep the original waveform file or
generation parameters alongside the recording when needed.

## Resource use and lifecycle

One small time summary is updated per accepted frame (not per sample or
event). ADC readbacks keep first/latest per selected ADC field. Control events
are capped at 512 per recording; additional observations increment
`omitted_control_observations`. Start/end snapshots are retained even if the
journal fills. The metadata is collected by the existing recording manager;
no extra writer, polling timer, unbounded telemetry log, or sample file pass.
Initial/final JSON writes remain atomic and existing incomplete-recording
handling is preserved. A crash before finalization can leave only the
initial sidecar, as before. Recording timestamps and these observations are
not a guarantee of complete telemetry or physical synchronization.

## Validation

```sh
cmake --preset development
cmake --build --preset development --parallel
ctest --preset development -R 'recording_sync_metadata|recording_manager|unified_recording|adc_acquisition_loopback|ddr_waveform_loopback' --output-on-failure
```

The portable test covers high unsigned timestamps, late arrivals, selected
source bounds, replay origin, preloaded DDR descriptors, recording admission
and seal boundaries, separate recording slots, mask-only commands, readback
windows, reset handling, and bounded history. Existing binary recording,
replay and DDR protocol tests continue to pass. The ADC and DDR Qt loopback
tests now also check real sidecar contents. Qt6/CMake and FPGA toolchains were
not available in the integration environment, so full builds, those loopback
tests and physical verification remain pending.
