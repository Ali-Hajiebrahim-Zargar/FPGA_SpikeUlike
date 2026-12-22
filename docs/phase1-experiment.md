# Computer-only single experiment

Open the dedicated Experiment tab. Choose ADC/PAER sources using the shared recording selector, set the four timing fields, and use the current Programming Chain and DAC editor settings. Select exactly one channel in the DAC scheduler matrix for a single-channel experiment. The setup stays on the tab while navigating between editors; selections and durations are retained for subsequent runs in the same application session. Start experiment prompts for the output file. The Recording tab remains available for manual recordings and replay. The current unsaved bit sequence is captured at launch. Programming can be skipped explicitly. The DAC is always loaded arm-only with reset phase.

The controller requires verified UDP and a fresh Phase 1 DAC monitor readback (0xC4) showing no active channels. It verifies programming via the existing latch/marker API, waits for stabilization, loads the DAC, opens the unified recording, and waits for every selected ADC channel to contribute samples. It records baseline, starts the DAC, checks matching command echo and fresh active-mask readback, sends STOP at the host monotonic duration deadline, checks stop echo and inactive mask, and records recovery. The stimulation and recovery durations have a 100 ms minimum. There is no hardware timestamp of the DAC transition: the monitor is polled and the stop active bit can clear before the analog output settles. The recorded interval is host-controlled, not guaranteed exact.

The existing .xu5sig and .xu5sig.json are unchanged. A .xu5sig.experiment.json sidecar stores the exact programming bits, SHA-256, requested timing, waveform parameters and host-observed markers. On skip, the physical configuration is unknown. A connection loss or missing confirmation marks the experiment incomplete; the DAC may remain active and requires manual stop or hardware reset. START is never automatically retried; STOP is bounded to two attempts during normal execution. No FPGA changes.

The Experiment tab displays the run phase, accepted sample counts and output path; a modal progress dialog provides abort control and prevents competing manual commands during execution. Existing manually selected ADC monitor requests remain enabled. This first version uses one DAC channel, one stimulation interval and the current editor configuration; use the Programming Chain editor to load a saved configuration.

## Reusable experiment configuration (GUI and CLI)

The Experiment tab has **Load config** and **Save config**. Save creates a
single version-2 JSON recipe. When programming is enabled, the four working
configuration structures (global, biases, voltages and taxels), including unsaved
programming-chain edits, are embedded directly under programming.configuration.
The encoder verifies that the embedded snapshot reproduces the working bitstream.
Existing recipes are not overwritten. Version-1 recipes with a directory reference
remain readable; saving them again creates a version-2 file. No temporary or
sibling configuration directory is needed for version 2. Load validates the entire
recipe before applying settings; it does not program or stimulate hardware.
Loading asks before discarding unsaved chip edits. The Programming Chain editor
can still open and save standalone configuration directories. Reload restores
the originally imported embedded snapshot in memory. Import rejects DAC numbers
that cannot be represented by the GUI's field precision rather than silently rounding.

The CLI uses the same parser and ExperimentController as the GUI.
From the repository root, with the CLI built (XU5_BUILD_CLI enabled):

```sh
spikeulike_cli experiment validate examples/experiment.json
spikeulike_cli experiment preview examples/experiment.json
spikeulike_cli --ip YOUR_FPGA_IP --port YOUR_FPGA_PORT experiment run examples/experiment.json
```

Validation and preview are offline. Run requires exclusive access to the FPGA;
close the GUI or other FPGA clients first. Verify the physical DAC wiring,
voltage calibration and intended chip configuration before starting. The example
is a template, not a verified characterization setup. The CLI enables only
the ADC pairs required by the selected acquisition channels, and requests
their stop after the run. ADC stop is not hardware-confirmed. PAER recording
filters incoming events, not physical spike generation. Ctrl+C/SIGTERM requests
controller cancellation and lets the stop/recovery/finalization procedure finish;
do not forcibly kill the process while stimulation is active. Exit codes:
0 completed/valid, 1 failed, 2 command usage, 130 interrupted.

### Schema versions 1 and 2

See [legacy example recipe](../examples/experiment.json). A version-2 recipe uses the same fields, but sets schema_version to 2 and embeds the chip configuration object. Paths are interpreted relative
to the JSON file, or may be absolute. Unknown fields, unsupported schema versions,
invalid channel IDs, invalid waveform parameters and empty acquisition selections
are rejected. Required sections:

- `programming`: enabled (boolean), configuration (directory of the four existing
  JSON files in version 1, or an object with global, biases, voltages and taxels
  in version 2; required only when enabled), settling_ms (0..3600000).
- `acquisition`: union of adc (ADC 1..4 and channels 1..12), adc_signals (IDs from
  adc_signals.hpp), aer (taxel 1..66 and circuits), and aer_addresses (0..511).
  Circuit names: FA Ebb, FA Flood, SA, ACE High, ACE Low; FA expands to both FA
  channels. The address mapping is the existing unverified software mapping.
  adc_full_scale_v can be one number or four values in ADC order; zero or absent
  means unknown, not zero physical voltage. An imported recipe keeps its
  calibration for experiment runs rather than silently using GUI-global settings.
- `stimulation`: exactly one DAC 1..4, channel 0..7 (A..H), waveform sine,
  cosine, pulse or triangle, frequency_hz, amplitude_v, optional offset_v
  (default 0), samples_per_cycle (1..125), full_scale_v, optional pulse_duty_pct
  (default 50). The clock is fixed at 100 MHz. The waveform spans offset to
  offset + amplitude; both must be nonnegative and their sum must not exceed full_scale_v.
  The SpikeUlike GUI fixes the DAC full scale to 1.8 V; imported recipes with
  another DAC full scale are rejected. The CLI and hardware API remain configurable.
  The controller always arms before starting and resets phase.
- `timing`: baseline_ms (0..3600000), stimulation_ms and recovery_ms
  (100..3600000).
- `output`: directory, prefix (ASCII letters, digits, underscore or hyphen).
  The CLI creates the directory and uses a UTC timestamped .xu5sig filename;
  the GUI proposes the same location and lets the operator choose a filename.

The controller sidecar additionally captures the actual requested acquisition
masks, AER addresses, ADC calibration, complete ordered chip configuration
snapshot (when programming is enabled), requested protocol, bits and SHA-256.
The GUI run sidecar contains a version-2 requested protocol with the embedded
snapshot when programming is enabled. The complete sidecar is run metadata, not
itself a recipe; use Save config for a portable recipe.
The original binary and recording sidecar formats are unchanged. No multi-DAC,
sweep, repetition or arbitrary-waveform engine has been added.
