# Phase 05: GUI integration

The existing ADC Monitor, DAC Scheduler and Signal Replay tabs use the same
Phase 2 APIs as the CLI. Legacy acquisition, short BRAM waveforms and recording
formats remain supported. No new firmware commands or automatic polling were
added.

## ADC Monitor

Open **ADC sampling rates** and set a target in samples/s per enabled channel
for any of ADC1 through ADC4. **Apply** uses the acquisition manager, which
computes the conversion period from the number of enabled pairs and preserves
the target as pairs are added or removed. For example, 10,000 S/s/channel with
all six pairs enabled uses approximately 1,667 ticks per conversion at 100 MHz.
This is a nominal configured rate, not a guarantee of lossless UDP reception.
An ADC shares one scheduler across its enabled pairs; independent rates for
individual channels within that ADC are not supported.

**Default** restores the firmware's reset period (1,000 ticks). **Read hardware**
requests the mask, period and dropped-conversion counters for all four ADCs once.
The dialog distinguishes queued settings from cached hardware replies, partial or
expired readback, FIFO level and drops. Editing requires verified V4 telemetry;
legacy signal selection and display downsampling continue working normally.

## DAC Scheduler

1. In Board Connection, set a fixed nonzero local UDP port (e.g. 5002) before
   opening the connection. Firmware retains the first extended DAC command's
   client endpoint until reboot. Use the same endpoint for recovery; do not
   use multiple clients concurrently.
2. Configure a waveform in the unified editor below the unchanged FPGA
   scheduler. Choose **Periodic**, **Raw codes**, or **Custom CSV**. Periodic
   supports BRAM (the default, up to 125 samples/cycle) or DDR playback via
   the Playback engine selector. Raw codes and Custom CSV always use DDR.
   The GUI uses a fixed DAC full scale of 1.8 V. Each DDR source remembers
   its rate, loop setting and file path. Select exactly one output per DDR upload.
   Raw-code files contain decimal codes from 0 to 65535 separated by commas
   or whitespace, no header. Generated waveforms span offset to offset +
   amplitude, within 0..1.8 V in the GUI. Raw codes are not adjusted
   by the offset. Verify the physical output range before starting.
3. Enter the sample rate and, for periodic DDR, the sample count. Cycle
   frequency is the quantized sample rate divided by count. The shared
   preview shows the selected mode's actual prepared waveform, even without
   an FPGA connection or selected output. Generated DDR cycles use the same
   cancellable background preparation and preview as imported files.
   DDR supports periods of at least 160 ticks and a shared pool of 512 MiB;
   available allocation capacity may be smaller.
   For **Custom CSV**, import a comma-separated file with this exact header:

   ```csv
   time_s,voltage_v
   0,0.45
   0.002,1.8
   0.0035,0.9
   ```

   Times are seconds relative to playback start, strictly increasing from zero;
   at least two rows are required. GUI values are absolute volts in 0..1.8 V
   (no generator amplitude or offset is applied). **Auto rate** preserves
   uniformly spaced input samples and quantizes their period to FPGA ticks.
   For irregular timestamps, the GUI falls back to the entered sample rate
   and indicates this in the preview. Uncheck Auto rate to force the entered
   rate for uniform files as well. Linear interpolation produces samples on
   the actual quantized FPGA grid;
   if the last timestamp is off that grid, the final voltage is held at the
   next grid point. A loop repeats all uploaded samples, including the last.
   Selecting a file or configuring a DDR cycle prepares it locally in a cancellable background task and
   displays the actual quantized playback samples (not an analog measurement).
   The preview summary reports the sample count, rate and duration. Drag on
   the plot to zoom X, pinch or Ctrl/Cmd+scroll to zoom, drag the voltage axis
   or Alt+scroll to zoom Y, and drag the replay timeline's interval or
   visible-window handles. Left/Right pans the focused plot by 10% of its
   window (Shift moves a whole window). Fit X restores the selected interval,
   Full range restores the whole file, and Fit Y resets the voltage view.
   Enable **Show sample dots** to mark actual samples: orange for the original
   CSV timestamps and voltages, blue for the quantized FPGA playback grid
   (including interpolated samples). Raw-code files and generated cycles use blue dots only.
   Dense intervals show a bounded subset of actual samples; zoom in to see every
   sample. Coincident orange markers retain a blue rim for the FPGA sample.
   Markers never represent the synthetic preview endpoint.
   Inspection never trims the upload: Upload & arm reuses the full validated
   sample buffer. Browse again to reload a file after editing it externally.
   The confirmed upload displays the actual nominal sample rate and duration.
   The same parser is available in the persistent CLI shell (auto rejects
   irregular timestamps; specify a rate for those files):

   ```text
   dac upload-volts 1 0 1000 1.8 waveform.csv once
   dac upload-volts 1 0 auto 1.8 uniform.csv loop
   ```

   Downsampling uses linear interpolation, not an anti-aliasing filter.
4. Choose one-shot (default) or loop, then **Upload & arm**. Uploads run in a
   single background task with acknowledged sample progress. Cancellation is
   cooperative during file parsing/generation and between firmware requests.
   An in-flight acknowledgement or CRC calculation may need to finish first.
   A successful upload is armed but does not automatically start.
5. Select confirmed armed DDR outputs and use **Start selected**. One START is
   sent per DAC bank; different banks are not guaranteed simultaneous.
   Mixed BRAM/DDR starts are not allowed. **Query channel** reads an individual
   channel's status, applied/remaining samples, faults and last valid LDAC tick.
6. **Recover / STOP** releases DDR allocations and stops/zeros the
   selected outputs using the extended STOP protocol (including BRAM outputs).
   The scheduler's existing Stop selected/Stop all automatically use coordinated
   STOP if a known DDR reservation is included. After a lost session or restart,
   explicitly query and/or use Recover / STOP to recover unknown reservations.
   An ambiguous or rejected reply requires inspection; nothing is blindly
   replayed. Disconnecting or closing the GUI is not a hardware STOP.

Other DAC commands and experiment starts are suspended during an outstanding
DDR operation. The existing session timer collects completed results on the
application thread, including when the scheduler tab is hidden. Generation,
file reading and upload do not run on the GUI thread. The GUI cannot reconnect
while the operation is pending. No new periodic hardware status reads were
introduced. Legacy BRAM loading and its existing plot/editor remain available.

## Replay and recordings

Open Signal Replay, select a recording and choose Settings > Synchronization
metadata to inspect the matching sidecar's Phase 2 synchronization section.
This read-only inspection uses the existing sidecar validation and preserves
64-bit tick strings. Old recordings without this metadata remain readable.

The manual recording workflow automatically stores available ADC and DDR
metadata through the shared API. More advanced experiment recipe integration
(e.g. hardware-timed multi-output workflows) is a separate roadmap step.
The existing experiment engine remains legacy BRAM-based and refuses to start
while a DDR reservation exists.

## Tests

Portable C++ tests cover generated waveform parity, raw source parsing,
quantized DAC sample periods, progress through retries, reservation/start
eligibility and the existing V4 and legacy regression tests. The Qt DDR UDP
loopback additionally exercises the asynchronous controller and recording
metadata; run it with the development suite:

```sh
cmake --preset development
cmake --build --preset development --parallel
ctest --preset development --output-on-failure
```

Qt and CMake are not installed in the integration environment. The full Qt
build, widget layout, loopback and physical board operation must still be
verified on the development machine before hardware use.
