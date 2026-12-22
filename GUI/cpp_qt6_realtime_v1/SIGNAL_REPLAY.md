# Signal Replay workspace
Open a recorded ADC or mixed ADC/AER .xu5sig or select **Load demo** (no hardware required).
The demo is synthetic ADC1 + AER, 12 s, 12 ADC channels at 2 kHz/channel, 287012 ADC records and 2140 AER records (289152 total). HPU records use source 0x09, channel 0, and a raw 32-bit event word containing the 9-bit address. Auto clock selects FPGA telemetry time; synthetic clock origins match by construction, not evidence of physical synchronization.

| AER source | Address | Pattern | Events |
|---|---:|---|---:|
| Taxel 1 FA Ebb | 0 | Four spikes every 200 ms, 2 ms apart | 240 |
| Taxel 1 FA Flood | 1 | Same burst delayed 100 ms | 240 |
| Taxel 1 SA | 2 | 20 Hz, CH11 ramp resets | 240 |
| Taxel 1 ACE Low | 4 | 2 kHz from 8 to 8.5 s, end excluded | 1000 |
| Taxel 2 SA | 7 | 5 / 20 / 80 Hz in successive 4 s epochs | 420 |

The demo preselects CH1, CH6, CH11, Taxel 1 FA Ebb and SA. Select ACE Low for dense-bin zoom tests. The original ADC-only fixture remains available with `writeReplayDemo(path,false)`.
It sets the conversion full scale to 2.5 V; nominal plot bounds remain -0.05 to 1.85 V.
Use the colored circuit cards to select channels. Inspect is the default mode.
Wheel or drag horizontally to zoom; double-click/Fit segment restores the selected segment.
Click for cursor A, Shift-click for cursor B. The table shows original-sample statistics for
the loaded interval; gap detection is heuristic, not evidence of packet loss.
Playback uses a bounded segment preview; zoom inspection reloads original samples asynchronously.
The existing timeline selects the segment separately from the playhead.
CSV export remains full resolution, independent of display reduction.
 
Demo checks: CH1/2 5 Hz quadrature, CH3 steps, CH4 ramp, CH5 constant .9 V,
CH6 bias dips (3-6 s to .15 V, 6-9 s to .85 V), CH7 exponential rise,
CH8 missing [8,8.5) s, CH9 one sample peak at 5.25 s, CH10 noise,
CH11 20 Hz membrane-like ramp, CH12 10 Hz pulses of 5 ms.
The V3 timestamp wraps at 1 s. The fixture is generated locally by replay_demo.hpp.
Run the existing signal_replay CTest target for numerical checks.
 
Mixed-source support: track IDs distinguish ADC number/channel and raw AER address. Replay accepts XU5SIG1 (legacy 28-byte records) and XU5SIG2 (32-byte records, full 64-bit timestamp). Auto clock prefers shared FPGA telemetry time for V3/V4 and single-source V1; it falls back to host receive time if reconstruction is ambiguous. V3 assumes the shared counter in the repository firmware. Host time includes network and buffering latency. Late FPGA records preserve their timestamps; host time still clamps backwards host clock steps. Each 4096-record checkpoint stores its own minimum and maximum times, so late records are not missed at seek boundaries. The time origin is the earliest reconstructed timestamp. CSV retains original receive order (FPGA time can be nonmonotonic). Resets cannot be detected reliably without hardware markers.

ADC tracks use the existing bounded min/max envelopes. AER tracks use bounded occupied time bins with count and first/last timestamps; single events draw as ticks, multiple events as occupied spans. Zoom reloads the original records at finer resolution. AER rows force stacked layout; grouped raster and exact event timing display for dense bins are follow-ups. Cursors, segment selection, zoom and playback share a time axis. Playback bins are clipped to the visible window, so event occupancy at bin boundaries is approximate. Raw CSV exports selected or all tracks with source/type, physical channel or address, original timestamps, raw code or full event word; it is not reduced. Existing API single-ADC CSV remains supported. The GUI uses the mixed-source CSV schema for all files.

If a complete matching-format .xu5sig.json sidecar supplies consistent scales for every recorded ADC, replay uses those configured values; otherwise it falls back to one manual scale. Calibration values are not physical measurements. Metadata identity checks, independent fallback scales, experiment markers, grouped raster, FFT, cross-file alignment and exact cursor-voltage measurement remain follow-up work.

## Compact workspace
The recording header replaces the metric cards. Settings, exact segment boundaries and CSV export are in menus. Signals and Analysis independently toggle the left and right panels; the workspace selector offers Standard, Analysis, Immersive and Both panels. The application stores panel visibility, widths and plot layout. Stacked, Overlay and Grid share the same time range. In Stacked, drag horizontal separators to resize adjacent plots. Click [+] in an individual plot header to focus it, and [-] or Reset plots to restore. Full screen hides application navigation; Escape or Exit full screen restores it. Cursor measurements and per-channel original-sample statistics appear in Analysis. The compact timeline retains separate range and seek lanes. No binary or hardware changes.

Toolbars wrap at narrow widths using each control's natural Qt size. Popup numeric fields have reserved widths and spacing. In Inspect mode, dragging a time range shows a translucent dashed rectangle in every synchronized plot; the selection clears on release, fit or loss of the mouse grab. Timeline labels elide instead of colliding.

The replay header and transport use native Qt layouts, with separated recording and playback controls, consistent minimum control heights, explicit menu arrows, and an independently wrapping view toolbar grouped into Panels, View, and Plots. Workspace presets live under Settings; Signals and Analysis toggles remain on the main toolbar.

Playback now keeps a constant-width trailing time axis from the first sample; time before the selected segment stays empty. The Window field in the transport bar accepts a custom duration (0.001 to 10000 s), remembered across launches. Playback reads bounded indexed chunks with look-ahead and window-dependent resolution; the clock pauses for buffer refills. Statistics in playback describe the loaded buffer, not the exact trailing window. Inspect is unchanged. No presets.

### Selected sources with no records
The sidebar merges observed binary tracks with the original selected ADC channels and AER addresses from the adjacent `.xu5sig.json` manifest. Selected silent sources are labeled `0 events` or `0 samples` and can be plotted as empty rows; no artificial events are created. A completed header-only recording can use its matching manifest's start/end host timestamps for replay duration in Auto or Host mode. A header-only legacy file without suitable metadata is still rejected. Keep the binary and sidecar together with matching original basenames. For nonempty recordings, replay uses the earliest-to-latest reconstructed timestamp span. Zero received events do not prove that the physical circuit was silent.

### Predictive playback buffering
Playback uses an active reduced preview and one asynchronous overlapping look-ahead buffer. The prefetch threshold and horizon adapt to observed read latency and playback speed; the grid width is fixed per playback configuration, anchored to time zero, and sized to respect the existing preview bin cap. Overlapping interior bins retain their original extrema/events; partial boundary bins can differ. The canvas keeps displaying the active buffer while the background read runs and swaps only when the replacement covers the viewport. An underrun holds the last covered position. Seek/selection/window/speed changes invalidate pending work. Playback targets 30 FPS; position labels update at 5 Hz while playing, recording headers on file open, statistics update in place at buffer swaps (statistics describe the active buffer, not the visible slice). Open/export are disabled during playback; pause first. No on-disk format changes. Actual refresh rate and read latency depend on the machine and recording.

### Inspection cache and Fit
Inspect mode retains reduced ADC/AER previews in an in-memory LRU cache (up to 8 intervals and approximately 32 MiB of cached preview payloads, in addition to the displayed preview and playback buffers). The selected segment overview for the current track selection is protected from eviction. Fit and revisiting an identical interval reuse a sufficiently resolved cached result without disk reads. For a new zoom, a covering cached preview is shown immediately while the indexed reader computes finer detail asynchronously; statistics are cleared until the exact interval is ready. Auto Y uses visible cached extrema during provisional display. If no covering preview exists, the selected interval is read normally. Cache entries are keyed by interval, track selection and effective bin count; changing selection may require a new read, while opening a file or changing the clock clears the cache. Cancellation discards superseded worker results. Playback prefetch, raw export, timestamps and recording format are unchanged. Cache is not persisted to disk.

## Vector PDF plot export

Pause playback and open **Export → Plot PDF**. Choose selected sidebar signals or a focused plot (use its [+] button), and either the selected segment or the visible time window. Optionally include measurement cursors. **Save plots as PDF** writes a compact white-background vector figure with calibrated voltage, rounded tick labels and a shared elapsed-time axis (zero at the exported interval start, with automatic s/ms/µs units). The PDF is 180 mm wide, with page height adjusted to the signals present. No recording header, clock/interval text, page numbers or report footer are printed. Analog plots retain stacked, grid or overlay layouts; mixed ADC/AER exports put the analog plots first, followed by short color-coded event raster rows with event counts. Pages accommodate up to four analog tracks (six in grid layout), or up to twelve event rows within the available plot height. Measurement cursor annotations, when selected, use the same elapsed-time units. Manual Y limits are preserved; Auto Y uses the exported interval. A paused playback window before the segment remains blank there.

The export independently reads the requested interval from the indexed recording in the existing worker lifecycle; it does not depend on cached or on-screen samples. It uses a bounded min/max ADC envelope, heuristic gap markers and AER event occupancy, not a full-resolution numerical dump. Use raw CSV for original records. The PDF is atomically saved and cancellation leaves any existing destination unchanged. No recording format, hardware, CLI or extra library changes.
