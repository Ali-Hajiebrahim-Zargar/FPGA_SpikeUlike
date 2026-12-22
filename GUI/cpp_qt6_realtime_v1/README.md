> **December 22, 2026 release**
>
> Updated Windows GUI with Waveform Designer, DDR integration, CSV tools and vector PDF export.
> All 29 automated tests passed. Physical operation confirmed by the operator.
> FPGA SPI 5 MHz and Cortex-A53 firmware are unchanged.

> Current Phase 2 release (December 22, 2026):
> Windows x64 GUI build and automated tests passed.
> The GUI uses UDP and the corrected 5 MHz ADC firmware.
> Minimum ADC conversion period: 338 ticks.
> See the root README and release GUI README for current
> validation and deployment instructions.
> The original development documentation follows.

# Mercury XU5 / Mercury+ PE1 — Native C++/Qt real-time TC/TM GUI

A **source-code C++17 port** of the Python `mercury_xu5_realtime_gui_v4.py` workflow, targeting **Windows x64** and Mercury XU5/PE1's bare-metal FPGA Ethernet application (`192.168.1.50:5001`). The maintained C++ host supports legacy firmware and Phase 2 V4 telemetry; see [integration status](../../docs/phase2-integration.md).

**Validation status**: the standard-library C++ protocol/capture core was built and tested on Linux with GCC; **the Qt6 GUI has not been compiled or hardware-tested in the author's environment because Qt developer libraries are unavailable there**. Build and validate the complete application on your Windows machine before using it as a replacement for the established Python GUI.

## Why native C++ helps

- Qt `QUdpSocket` / `QTcpSocket` network I/O and protocol decoding run in a **dedicated QThread** with its own event loop; there is no per-received-ADC-frame cross-thread UI signal.
- Thread-safe per-ADC sample rings retain up to **250,000 received values per channel**. ADC capture is independent of painting, so a slow UI redraw does not intentionally drop ADC data.
- Each 128-sample block creates a persistent **min/max envelope**. Full-history plots inspect roughly 4,000 extrema points per channel rather than scanning all 250,000 samples at each frame. Recent view uses actual raw samples.
- `QPainter` draws plots without matplotlib overhead; nominal UI update period is **50 ms** (target up to 20 FPS, not a real-time deadline).
- HPU rate uses persistent 0.5-second bins, avoiding a 250,000-event scan on every GUI repaint.
- Time axes use real **FPGA V3 32-bit / 1-us** or **V4 64-bit / 10-ns** timestamps, with wrap reconstruction for legacy counters, not synthetic time interpolation.

**Limits remain:** the FPGA timestamp quantization is 1 microsecond in V3 (default), 10 ns in V4; insufficient ADC sample rate causes aliasing; Ethernet/UDP/lwIP/kernel socket buffers can still lose packets; GUI frame rate is not the ADC sample rate; memory rings evict old samples when full. Running a C++ GUI cannot solve any of these fundamental constraints. **V3 has one time per received telemetry frame; samples carried by that frame share the same time.** For high-frequency verification, compare against an oscilloscope and check acquisition sample rate, timestamp gaps, and actual network traffic.

## Included functions

| Area | C++ implementation |
|---|---|
| Ethernet | UDP and TCP, configurable board/remote/local ports, background thread |
| TC V1 | `01 SEQ SOURCE (LEN-1) DATA`, 1–256 payload bytes |
| Spikeulike V2 | `02 SEQ 00 LEN_MSB LEN_LSB DATA`, 257–422 bytes |
| TM V1 | 16-bit legacy timestamp, 6-byte header |
| TM V3 | 32-bit timestamp, 8-byte header, source ID, actual ADC triples |
| TM V4 | 64-bit timestamp, 12-byte header, fixed 10 ns tick |
| DAC1–4 | Sine/Cosine/Pulse/Triangle, 1–125 samples/cycle, period ticks, channel flags, start/stop mask |
| ADC1–4 | Six pair-enable bits, 12 channels, grid and single live/full plots, zoom, VREF/RANGE |
| ADC3 model | Exact 64-entry LUT, active-pair phase advance, DOUTB 90-degree offset; phase-fitting overlay in recent view |
| HPU | 42-register table, raw reads/writes, project configuration, automatic polls, event table, histogram/rate, CSV/raw32 export |
| Diagnostics | RX packets/s, parse errors, filtered packets, 8-bit global V3/V4 hardware sequence observations, bounded logs |

Differences from the Python version: the UI has a different Qt layout, box zoom is native drag/scroll, the HPU histogram is represented by a line through 512 address counts rather than a bar chart, and there are no identical Tkinter widgets. The high-rate path does **not** produce a lossless file recording. The global 8-bit sequence diagnostic is observational and does not establish an exact UDP loss count.

## Build on Windows 10/11 (x64)

**Prerequisites:**

1. **Visual Studio 2022 with Desktop development with C++**, including the MSVC x64 compiler.
2. **Qt 6.5 or newer**, selecting the **MSVC 2022 64-bit** kit (Qt Widgets and Qt Network).
3. CMake (from Visual Studio, the Qt installer, or standalone), with `cmake.exe` and `ctest.exe` available in PowerShell.
4. Boost 1.83 or newer with Boost.JSON headers for the bundled programming chain encoder.

Download and extract the project ZIP to any directory that is **not** your Vitis workspace. In PowerShell, enter that directory and run:

```powershell
.\build-windows.ps1
```

If Qt is not under `C:\Qt`, specify its exact kit path:

```powershell
.\build-windows.ps1 -QtRoot "C:\Qt\6.12.0\msvc2022_64"
```

The script configures CMake for MSVC 2022 x64, builds the GUI and core tests, runs the tests, and calls `windeployqt` if available. Expected executable:

```text
build\bin\Release\Mercury_XU5_GUI.exe
```

Check the script's actual `GUI_EXE` output for the verified location. If CMake compilation reports an error, **do not use** the unverified GUI until corrected. The current Python GUI remains the tested operational fallback.

### Test the C++ core without Qt (Linux/macOS or Windows with CMake)

```sh
cmake -S . -B build-core -DXU5_BUILD_GUI=OFF -DXU5_BUILD_CLI=OFF -DBUILD_TESTING=ON -DXU5_BUILD_BENCHMARKS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-core
ctest --test-dir build-core --output-on-failure
./build-core/tests/xu5_core_benchmark 250000
```

This benchmark exercises the in-memory protocol decoder and ADC ring only, **not** UDP, Qt painting, disk storage, real-world packet timing, or hardware throughput. No end-to-end performance improvement is claimed until measured on the target machine.

## First board test — conservative procedure

1. Use the existing known-working, backed-up SD image; **no firmware or BOOT.BIN update is needed**.
2. Connect with **UDP** / board `192.168.1.50` / port `5001` / local UDP port `0`. Never run Python and C++ receivers simultaneously while comparing telemetry: their different local ports and board reply handling can complicate interpretation.
3. Select one ADC pair, send the ADC command, and open the corresponding single-channel recent plot. Compare to the Python GUI at the same FPGA conditions.
4. Repeat at increasing frequencies, confirming that **the actual ADC sample rate**, not just plot FPS, is high enough for the desired waveform. Observe if time stamps repeat or skip, and whether `parse errors` or OS-level UDP drops occur.
5. Compare DAC output against a physical oscilloscope and check HPU reads/writes before relying on the C++ version in a test or experiment.
6. Leave both **Log every telemetry frame** and **Log raw RX packets** disabled for high-rate tests. Enabling them has deliberately expensive per-packet string formatting and bounded logs.

## Technical files

- `src/protocol.hpp` — dependency-free C++ packet encoders/decoders and DAC sample generation.
- `src/capture.hpp` — thread-safe ADC/HPU acquisition, timestamp expansion, rings, persistent peak envelope, bounded logs and counters.
- `src/hpu_regs.hpp` — register map transcribed from the supplied Python GUI.
- `src/main.cpp` — application entry point; window and tab implementations are split into focused source files. See [source organization](../../docs/cleanup-architecture.md).
- `tests/test_protocol.cpp` — deterministic protocol/capture assertions.
- `tests/bench_core.cpp` — synthetic CPU benchmark.
- `build-windows.ps1`, `CMakeLists.txt` — Windows CMake/Qt build.

Official Qt references: [Qt6 QUdpSocket](https://doc.qt.io/qt-6/qudpsocket.html), [Qt thread-affinity rules](https://doc.qt.io/qt-6/threads-qobject.html), [Qt6 CMake CLI](https://doc.qt.io/qt-6/cmake-build-on-cmdline.html).

## SpikeUlike programming chain

The native GUI builds with the C++ encoder bundled in this repository. The Spikeulike tab provides an interactive configuration editor, individual bit-cell inspection, multi-taxel edits, history, and direct programming through the existing protocol. See [PROGRAMMING_CHAIN.md](PROGRAMMING_CHAIN.md) for macOS and Windows build instructions and validation details.

The default SpikeUlike tab reproduces the original layout using native Qt Widgets and QPainter. Use `-DXU5_WEB_CHIP_EDITOR=ON` only to compare with the optional WebEngine frontend. See PROGRAMMING_CHAIN.md for dependencies.

## Unified native theme

The main window offers Auto, Light and Dark themes. The native SpikeUlike, DAC, ADC, HPU tabs, tables, logs and standalone trace windows share the original explorer palette. The update changes layout and presentation only; packet generation, networking, capture, timers, plotting geometry and hardware commands are unchanged.

### Embedded ADC plots

Each ADC tab provides a compact grid of selected channels and a single-channel view, with full retained history or recent samples (including the existing ADC3 reference model). Use Open window on a card, Open selected in window, or Open grid in window for detached plots. Opening a window does not restart capture or transmit a command; the existing explicit Restart capture button retains its behavior. The telemetry log can be expanded below the plots. Only visible embedded tabs and visible detached windows prepare traces, using the same capture buffer and the existing 50 ms refresh target. Shared full-history reads and recent reads with the same zero baseline are reused within a refresh. The detached grid retains full-history mode.

### Board Connection tab

Board Connection is the first tab. Ethernet settings, acquisition scaling and timestamp settings, logging controls and all communication counters are located there. The header indicator links back to this tab and follows the existing 500 ms status refresh. TCP connected indicates the socket connection; UDP open / awaiting RX distinguishes an open socket from valid received board packets. RX seen means a valid packet was received since the current open request, not continuous board reachability. No additional polling traffic is generated.

### Application branding

The global header reads SPIKEULIKE CHARACTERIZATION / IIT EDPR. To bundle the original colored logo, place `colored_spikeulike.png` in `src/` or configure with `-DXU5_LOGO_FILE=/absolute/path/to/colored_spikeulike.png`. Alternatively place the PNG alongside the executable; this requires no rebuild. If neither source is available, the application displays the text without a placeholder logo. The native programming editor combines all configuration, export and programming actions in one toolbar.

## macOS Finder launchers

The two executable `.command` files at the repository root can be opened directly from Finder:

- **Build_and_Launch.command**: configures the native Release build using the active macOS SDK, builds the GUI and CLI incrementally, and launches only if the build succeeds.
- **Launch_SpikeUlike.command**: opens the existing executable immediately, without compiling.

For a fresh installation, install the Xcode command line tools (`xcode-select --install`) and Homebrew dependencies (`brew install cmake qt@6 boost`). The launchers include standard Apple Silicon and Intel Homebrew paths for Finder launches. An existing `build-native` CMake cache is preserved. Both scripts also work from Terminal and do not pull updates, install dependencies, or change FPGA settings automatically. If Finder permissions have been lost after copying the files, run `chmod +x *.command` at the repository root. Normal launch builds omit tests and benchmarks. Use the root `development` preset for the full regression suite; see [build profiles](../../docs/cleanup-architecture.md).

The top-level navigation is a compact tab bar in the application header, beside the logo, title, connection indicator and theme selector. It controls a stacked widget containing the existing pages; nested ADC and diagnostic tabs are unchanged. The navigation bar scrolls horizontally on narrower windows.

## Hardware API extraction

The GUI now consumes `SpikeUlike_API/spikeulike.hpp`. The lower-level `FPGA_API/fpga_client.hpp` owns the communication thread, sockets and command sequence. See the root `HARDWARE_API.md` for headless builds and the API contract. `protocol.hpp`, `capture.hpp`, `hpu_regs.hpp` and `programming_bits.hpp` have moved to the API directories. The existing GUI build directory and launch scripts remain supported.
