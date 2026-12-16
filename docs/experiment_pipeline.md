# SpikeUlike experiment pipeline (CLI)

Run one complete experiment from a terminal on macOS or Linux, using the Mercury XU5 FPGA and SpikeUlike chip. This guide uses the `cleanup` branch and the shared JSON experiment format.

## 1. Connect the hardware

1. Power the carrier board and chip according to the laboratory setup. Boot the FPGA with a known-good firmware image supporting the Phase 1 monitor and DAC scheduler.
2. Connect the computer's Ethernet adapter directly to the FPGA and verify the link LEDs.
3. Configure the dedicated adapter with a static IPv4 address. Leave Wi-Fi and other network interfaces unchanged.
4. Confirm the DAC output is wired to the intended taxel input, the ADC debug jumpers are correct, and the chip supply, biases and stimulation amplitude are appropriate. Close the GUI and other FPGA clients before using the CLI.

| Setting | Computer Ethernet | FPGA |
| --- | --- | --- |
| IPv4 address | `192.168.1.10` (example) | `192.168.1.50` (default) |
| Subnet | `/24` (255.255.255.0) | `/24` |
| Gateway | None on dedicated adapter | Firmware default |
| UDP destination port | Automatic local port | `5001` |

On macOS, use System Settings > Network > Ethernet > Details > TCP/IP to set IPv4 manually. Identify the adapter and route with:

```sh
networksetup -listallhardwareports
route -n get 192.168.1.50
```

On Linux, use the existing NetworkManager Ethernet profile to set the static address. Inspect the interface and route with:

```sh
ip -br link
ip -br address
ip route get 192.168.1.50
```

On Windows, see [Windows Ethernet setup](windows-ethernet-setup.md). If another interface uses the same subnet, resolve the routing conflict first. The above address is a suggested host address, not a mandatory setting.

Check reachability:

```sh
ping -c 3 192.168.1.50
```

Ping checks ICMP only; the CLI status command below checks UDP command echo. A missing link or incorrect route must be resolved before programming.

## 2. Build the headless CLI

From the repository root, with CMake >= 3.21, a C++17 compiler, Qt >= 6.5 (Core and Network), and Boost >= 1.83 installed:

```sh
git switch feature/experiment-framework
git pull --ff-only
cmake -S . -B build-cli -DXU5_BUILD_GUI=OFF -DXU5_BUILD_CLI=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-cli --target spikeulike_cli --parallel
```

If CMake cannot locate Qt or Boost, provide their installed prefixes through `CMAKE_PREFIX_PATH`. The commands below assume a single-configuration macOS/Linux build; multi-configuration generators may place the executable in a configuration subdirectory.

```sh
CLI=./build-cli/bin/spikeulike_cli
FPGA_IP=192.168.1.50
FPGA_PORT=5001
"$CLI" --help
```

## 3. Verify FPGA communication

```sh
"$CLI" --ip "$FPGA_IP" --port "$FPGA_PORT" status
"$CLI" --ip "$FPGA_IP" --port "$FPGA_PORT" hpu-read 0xD0
"$CLI" --ip "$FPGA_IP" --port "$FPGA_PORT" hpu-read 0xC4
```

- `status` should report a verified matching FPGA UDP echo. It does not confirm chip programming.
- `0xD0` should return `value=0x534d0001 AXI=0x0` on the supported Phase 1 monitor.
- `0xC4` should return `value=0x0 AXI=0x0` when all DAC scheduler channels are inactive. If not, stop the active outputs using the existing GUI with exclusive connection or the laboratory hardware procedure, then close the GUI.

Each command opens its own connection; there is no separate persistent connect command. The experiment runner connects again and performs its own fresh safety checks.

## 4. Prepare the experiment configuration

For a self-contained version-2 recipe, use **Save config** in the GUI Experiment tab. This embeds the four working chip configuration structures in the JSON file. The CLI accepts that file directly without any sibling directory. The following manual example uses the still-supported version-1 directory-reference format.

Copy the example and the four programming-chain JSON files into a dedicated directory (choose a new directory):

```sh
mkdir -p experiments/sa_characterization/chip_config
cp spikeulike_data_chain/configs/{global,biases,voltages,taxels}.json experiments/sa_characterization/chip_config/
```

Create `experiments/sa_characterization/experiment.json` with the following content, or adapt [the bundled example](../examples/experiment.json). The numbers below are an illustrative starting recipe, not validated chip operating settings. Edit the four configuration files to enable the intended taxels/circuits and debug buffers, and set the appropriate biases and voltages. Keep the existing array ordering.

```json
{
  "schema_version": 1,
  "name": "SA characterization",
  "programming": {
    "enabled": true,
    "configuration": "./chip_config",
    "settling_ms": 1000
  },
  "acquisition": {
    "adc_signals": [
      "voltage_generator.vb_dc",
      "input_stage.in_insulated",
      "sa.mem",
      "sa.in",
      "sa.adap",
      "sa.spike"
    ],
    "aer": [
      {
        "taxel": 12,
        "circuits": [
          "FA",
          "SA"
        ]
      }
    ],
    "adc_full_scale_v": 0
  },
  "stimulation": {
    "dac": 1,
    "channel": 0,
    "waveform": "triangle",
    "frequency_hz": 2,
    "amplitude_v": 0.5,
    "samples_per_cycle": 125,
    "full_scale_v": 1.8,
    "pulse_duty_pct": 50
  },
  "timing": {
    "baseline_ms": 2000,
    "stimulation_ms": 10000,
    "recovery_ms": 2000
  },
  "output": {
    "directory": "./results",
    "prefix": "sa_characterization"
  }
}
```

Set `adc_full_scale_v` to the actual measured/configured ADC full-scale calibration, either one number or four values in ADC order. The example uses zero to indicate unknown calibration. Confirm DAC full scale against the actual hardware as well.

| Example setting | Meaning |
| --- | --- |
| Programming | Generate 3371 bits from the four JSON files, program, verify latch/marker and settle for 1 s |
| DAC 1, channel 0 | DAC 1 output A, unipolar triangle from 0 to 0.5 V, 2 Hz |
| ADC signals | Six named debug signals from the software registry |
| AER | Taxel 12, FA Ebb, FA Flood and SA (software addresses 55, 56, 57) |
| Baseline / stimulation / recovery | 2 s / 10 s / 2 s |

ADC channels are numbered 1..12 and DAC channels 0..7. The software AER mapping and physical wiring must be verified. Recording AER addresses filters recorded events; it does not enable physical taxels or prevent other events from reaching the FPGA. The current CLI does not explicitly configure PAER on connection; use compatible firmware and check the receiver configuration if events are missing. Paths inside the recipe are relative to its location, not the current shell directory.

## 5. Validate and preview offline

```sh
CONFIG=experiments/sa_characterization/experiment.json
"$CLI" experiment validate "$CONFIG"
"$CLI" experiment preview "$CONFIG"
```

Validation checks the programming configuration, acquisition selection, waveform and timing. Preview prints the quantized DAC frequency, amplitude, acquisition selection and output directory. Neither command connects to the hardware. They cannot establish electrical safety or verify physical wiring.

## 6. Start the experiment

Once the recipe, hardware and calibration have been reviewed:

```sh
"$CLI" --ip "$FPGA_IP" --port "$FPGA_PORT" experiment run "$CONFIG"
```

The controller automatically checks the DAC idle mask, programs and verifies the chip, waits for stabilization, loads and arms the DAC, opens the unified recording, enables the selected ADC pairs, waits for their samples, records baseline, starts stimulation, verifies DAC activity, stops stimulation, verifies inactivity, records recovery and finalizes files. A separate `program` command is not necessary.

Illustrative terminal stages (some fast transitions may not be printed):

```text
Valid experiment: SA characterization | 3371 programming bits
Output: .../results/sa_characterization_TIMESTAMP.xu5sig
Checking DAC outputs are inactive
Programming chip and verifying latch/marker
Chip stabilization
Loading armed DAC waveform
Waiting for selected ADC samples
Recording baseline
Waiting for DAC activation
Stimulating and recording
Waiting for DAC deactivation
Recording recovery
Finalizing recording
Experiment saved
```

Press Ctrl+C once to request controlled cancellation and allow the stop/finalization procedure to finish. Do not forcibly terminate the process while stimulation is active. If the connection is lost or the DAC state is unknown, stop manually or reset the hardware according to laboratory procedure before another run. The CLI requests ADC stop on completion; this is not hardware-confirmed.

## 7. Check the results

```sh
ls -lh experiments/sa_characterization/results/
```

Each successful run writes:

```text
results/
  sa_characterization_TIMESTAMP.xu5sig
  sa_characterization_TIMESTAMP.xu5sig.json
  sa_characterization_TIMESTAMP.xu5sig.experiment.json
```

The binary recording contains ADC/AER samples. The recording sidecar contains acquisition and integrity metadata. The experiment sidecar stores status, requested protocol, chip configuration snapshot, exact programming bits and SHA-256, ADC calibration, DAC parameters and observed timing markers. Check `status` is `completed`, `dac_inactive_observed` is true, `dac_state_unknown` is false, and review recording integrity before analysis. Failed runs may produce only a subset of files.

Exit codes: 0 success, 1 failure, 2 invalid command usage, 130 interrupted. Open the `.xu5sig` file in the GUI Signal Replay tab after the CLI has disconnected.

Nominal acquisition duration is 14 s in this example, plus setup and confirmation delays. Stimulation is host-timed; register observations are not precise hardware timestamps of DAC analog transitions. The latch/marker check is not full readback of every programming bit.

## Minimal repeat-run commands

After the build and hardware preparation, the essential commands are:

```sh
CLI=./build-cli/bin/spikeulike_cli
CONFIG=experiments/sa_characterization/experiment.json
"$CLI" experiment validate "$CONFIG" &&
"$CLI" --ip 192.168.1.50 --port 5001 status &&
"$CLI" --ip 192.168.1.50 --port 5001 experiment run "$CONFIG"
```

See [phase1-experiment.md](phase1-experiment.md) for the full schema and controller limitations. This walkthrough is based on the branch source; it is not evidence of a successful hardware run.

## Persistent CLI and named ADC signals

The `cleanup` CLI supports an interactive session on macOS and Linux:

```sh
spikeulike_cli shell
```

```text
spikeulike> connect 192.168.1.50
spikeulike> adc signals voltage_generator
spikeulike> adc start voltage_generator.vb_dc sa.mem
spikeulike> adc status
spikeulike> adc stop voltage_generator.vb_dc
spikeulike> adc stop-all
spikeulike> disconnect
spikeulike> exit
```

Use canonical signal IDs from `adc signals`, physical `ADC1:6` tokens,
or a numeric ADC/channel pair (e.g. `adc start 1 6`). IDs can be combined
in one command and are all validated before any hardware request is made.
Start/stop changes only the requested channels; the shared acquisition
manager retains pairs required by other requested signals or recordings.
The physical ADC sends both channels of a pair. ADC requests are not
independently hardware-confirmed.

For a self-contained timed measurement outside the shell:

```sh
spikeulike_cli adc monitor voltage_generator.vb_dc 5000
spikeulike_cli adc monitor sa.mem fa.spike_flood 10000
spikeulike_cli adc-monitor 1 0x20 5000
```

The duration is in milliseconds. Monitor reports sample counts during the
measurement and restores the previous requested channels on completion.
Persistent start/stop requires the shell so the controller state is not
discarded between processes. Exit, EOF, disconnect, SIGINT and SIGTERM
attempt to release known manual ADC requests; hardware state is reported
as unknown after a lost connection rather than replaying old masks.
During experiments the shell waits while Qt continues servicing the
shared session. SIGINT requests experiment cancellation and exits after
shutdown. Piped shell input stops on the first command failure. Quoted
paths can contain spaces; there is no shell expansion or command execution.
One-shot commands remain available on Windows; the interactive input
implementation currently targets POSIX terminals. No GUI or external
CLI library is required.

### Connection and acquisition diagnostics

Single-configuration CMake builds default to Release if no build type is
specified; explicit Debug/RelWithDebInfo and multi-config builds are retained.
In a shell, `status`, `diagnostics` and `adc status` also work when the link
is unverified or disconnected. Heartbeat counters distinguish socket state
from verified connection. ADC TX counters and queue-to-write latency are
host-side observations; they do not prove FPGA execution. Manual ADC
requests wait up to 3 s for the relevant socket writes and mark affected
masks unknown on failure/timeout. No automatic command replay is introduced.
Repeated `adc status` reports frame and per-signal sample rates over the
elapsed observation window; a counter reset or telemetry-version change
invalidates that window. Sequence gaps are not a measured packet-loss rate.

The interactive shell uses the native Qt Core event loop, with descriptor
notifications for terminal/pipe input and bounded reads for redirected
regular files. Qt timers continue to run while waiting for input; commands
are dispatched serially even when a hardware operation pumps events.
SIGINT/SIGTERM still request cancellation and safe session cleanup.

The GUI Connection dashboard exposes the same ADC TX counters and last
queue-to-write latency as the CLI, plus total missed heartbeats, non-probe
command TX and timestamp discontinuities. All values use the existing
500 ms GUI statistics refresh; no extra FPGA commands are issued.
For a frontend comparison, use Release builds, close the other frontend,
match PAER initialization and ADC pair selection, and compare the same
acquisition duration without recording. A smooth plot is not evidence of
complete telemetry. Network-worker receive scheduling is unchanged.

### Global telemetry and ADC timing diagnostics

V3/V4 hardware telemetry uses one global 8-bit sequence across ADC,
DAC and HPU sources. The shared acquisition API now observes this sequence once,
before source routing. Command echoes and firmware-only waveform responses are excluded. V1 is not tracked because
its sequence scope has not been verified. Counters accumulate for the process;
a fresh baseline is taken on connect, heartbeat loss, clock discontinuity or
switch to/from unsupported telemetry. Forward modulo differences 2..127 count
skipped sequence slots; zero counts repeated values and 128..255 count ambiguous
jumps. None establishes exact packet loss. ADC frame/sample counters retain
their existing capture-epoch semantics. New XU5SIG2 recordings preserve full 64-bit timestamps;
metadata reports global V3/V4 hardware telemetry deltas (telemetry_shared_*),
baseline deltas and timestamp reset deltas.
The last shared timestamp discontinuity reason is shown in diagnostics (manual
clear/reconnect/tick changes are not counted as fault discontinuities).

Use `adc quality voltage_generator.vb_dc` in the CLI shell, or Signal Monitor >
Hardware diagnostics > select signal > Timing snapshot in the GUI. A snapshot
uses at most 4096 retained raw samples per selected channel, not the entire
recording. Statistics are calculated on demand outside the capture lock. Rates
are (received samples minus one) / observed timestamp span; positive intervals
are measured after sorting timestamps, with repeated times and backward
arrivals reported separately. These describe received telemetry timing, not
physical ADC conversion timing. No samples are synthesized or discarded.

Phase 04 sidecars add [recording synchronization metadata](phase2-recording-synchronization.md)
with exact V4 tick anchors, ADC configuration/readbacks and DDR DAC control
observations. Experiment markers include raw shared telemetry references,
not hardware DAC edge timestamps.
