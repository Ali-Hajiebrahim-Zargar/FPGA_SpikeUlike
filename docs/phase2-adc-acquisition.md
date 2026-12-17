# Phase 2 integration, step 02: configurable ADC acquisition

Uses the existing Phase 2 Vivado/Vitis sources imported in step 01. No firmware
changes or new FPGA image are needed for this host-side change.

## Sampling rate

Each of the four AD7266 ADCs has an independent 100 MHz conversion-period
counter and six selectable pairs. A conversion produces two simultaneous
12-bit samples, one per channel in the selected pair. Enabled pairs are
visited in round-robin order. All enabled channels on an ADC therefore share
the same nominal rate, but different ADCs may use different rates.

For N enabled pairs, a requested per-channel rate f gives:
period = round(100,000,000 / (N * f)) in 10 ns ticks.
The supported conversion period range is 338..4,294,967,295 ticks (from
the corrected 5 MHz ADC driver's generics). Impossible rates are rejected, not clamped.

| Enabled pairs | Physical channels | Period for 10 kS/s/channel | Nominal samples/s/channel |
|---:|---:|---:|---:|
| 1 | 2 | 10000 | 10000 |
| 2 | 4 | 5000 | 10000 |
| 3 | 6 | 3333 | 10001.0 |
| 4 | 8 | 2500 | 10000 |
| 5 | 10 | 2000 | 10000 |
| 6 | 12 | 1667 | 9998.0 |

The requested conversion period is not a guarantee of received sample rate:
FPGA FIFO overflow, Ethernet drops, competing sources, and device timing can
affect observed results. Use the existing timing diagnostics and hardware
readback to verify acquisition quality. Four ADCs with all six pairs enabled
at 10 kS/s/channel generate 240,000 conversion packets/s (480,000 samples/s)
before any competing HPU or DAC telemetry. Sustainable aggregate throughput
has not been verified on the board.

## API

- `FPGA_API/protocol.hpp`: `adcPeriodForChannelRate(mask,hz)`,
  `adcChannelRate(mask,period)`, extended `adcCommand(source,seq,mask,period)`.
  The mask is the existing internal six-bit mask, reversed on the wire.
- `FpgaClient::adcEnable(adc,mask,period)` and
  `SpikeUlike::enableAdcPairs(adc,mask,period)`: queue a V1 command with
  five-byte payload (mask and big-endian period). The original mask-only
  overload is unchanged.
- `AdcAcquisitionManager::setChannelRate(adc,hz)`: store a target on the ADC.
  If active, calculate and queue the period for the effective pair mask.
  If idle, save the target for the next acquisition without starting it.
  When the pair count changes (including recording dependencies), the
  manager recalculates the period. Redundant commands remain suppressed.
  Explicit STOP preserves the session's target without starting a conversion.
  An explicit `resetChannelRate(adc)` queues the firmware reset period
  (1000 ticks / 100 kconversions/s) and clears the per-channel target.
- `SpikeUlike::readAdcStatus(adc)` queues the three HPU status selectors.
  `adcHardwareStatus(adc,maxAgeMs)` returns independently received, fresh
  values: active pair mask, busy, sticky configuration-error bit, FIFO
  occupancy (0..1024, excluding staging register), configured period and
  saturating dropped-conversion count since FPGA reset.

Extended commands require a verified UDP connection with observed V4
telemetry. Legacy devices retain the mask-only behavior; no new background
polling or automatic retries were added. Hardware status is asynchronous:
a command echo or socket write is not proof of execution. A status read
contains three separate register replies; the wire protocol has no
request token. The hardware drop counter tracks FIFO overflow, not UDP
loss. A lost connection clears the host targets/cache and does not replay
settings; a mask-only command leaves the FPGA's existing period unchanged.

## CLI validation workflow

Build the Phase 2 integration branch and connect to a board running the
matched Phase 2 firmware:

```sh
cmake --preset development
cmake --build --preset development --parallel
ctest --preset development -R 'protocol_compatibility|adc_acquisition_loopback'
./build/development/bin/spikeulike_cli shell
```

(Use the CLI executable from your selected build directory.)

```text
connect 192.168.1.50
adc rate 3 10000
adc start ADC3:2 ADC3:8
adc hardware 3
adc status
adc quality ADC3:2 ADC3:8
adc stop-all
```

Both requested channels share pair 2, so the period readback should be
10000 ticks while acquiring. Adding a channel from another pair should
cause a 5000-tick period. `adc rate 3 default` restores the reset period.
`adc hardware 3` reads the three status fields on demand. `adc status` shows
the host's target/queued nominal rate and observed receive rate separately.
With no target, legacy masks are sent without modifying the existing
hardware period. A configured rate is session-local. Recording sidecars now capture the
queued configuration and readbacks through [Phase 04 metadata](phase2-recording-synchronization.md).
The [GUI rate controls](phase2-gui-integration.md) are now integrated; experiment configuration fields remain a separate roadmap step.

## Validation

All ten standalone C++ tests passed. Portable C++ tests cover all 63 nonempty masks, period calculation,
invalid bounds, command bytes and all 12 status selectors, status field
decoding, stale reads and malformed replies. The Qt loopback test also
covers independent ADC rates, recording dependencies, no redundant sends,
readback, STOP/default restoration and legacy reconnection; it requires Qt6
and has not been run in the integration environment. Vivado/Vitis builds,
physical ADC rates and sustained throughput remain to be verified.
