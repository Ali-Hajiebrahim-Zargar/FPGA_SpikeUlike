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
2. Select exactly one DAC output and expand **DDR waveform playback**. Choose
   a generator shape (one cycle, using the existing editor's shape, amplitude,
   full scale and duty) or import a raw unsigned 16-bit code file. Files contain
   decimal codes from 0 to 65535 separated by commas or whitespace, no header.
   Verify the amplitude/scale and physical output range before starting.
3. Enter the sample rate and, for generation, the sample count. The panel
   displays the quantized period and nominal rate; generated cycle frequency
   is rate divided by count. The legacy preview is still a BRAM preview.
   DDR supports periods of at least 160 ticks and a shared pool of 512 MiB;
   available allocation capacity may be smaller.
4. Choose one-shot (default) or loop, then **Upload & arm**. Uploads run in a
   single background task with acknowledged sample progress. Cancellation is
   cooperative during file parsing/generation and between firmware requests.
   An in-flight acknowledgement or CRC calculation may need to finish first.
   A successful upload is armed but does not automatically start.
5. Select confirmed armed DDR outputs and use **Start selected**. One START is
   sent per DAC bank; different banks are not guaranteed simultaneous.
   Mixed BRAM/DDR starts are not allowed. **Query channel** reads an individual
   channel's status, applied/remaining samples, faults and last valid LDAC tick.
6. **Coordinated STOP selected** releases DDR allocations and stops/zeros the
   selected outputs using the extended STOP protocol (including BRAM outputs).
   The scheduler's existing Stop selected/Stop all automatically use coordinated
   STOP if a known DDR reservation is included. After a lost session or restart,
   explicitly query and/or use coordinated STOP to recover unknown reservations.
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
