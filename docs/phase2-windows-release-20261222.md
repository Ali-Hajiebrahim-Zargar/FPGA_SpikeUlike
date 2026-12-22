# SpikeUlike Phase 2 - Validated Windows GUI Release

Release date: December 22, 2026.

## Source provenance

- FPGA base: 95c91c859aaa9969f2998bbaf90414fd85f808b8
- Upstream repository: https://github.com/alfadi01/FPGA_SpikeUlike
- Upstream branch: phase2-integration
- Previous upstream commit: 2f2fbcdeaa52719b9fc103c3c2f22b9bc0e2c57a
- Integrated upstream commit: 7b6314997182edfcc7af7c4dae70d6a00f96c6d8
- Integrated changes: 14 commits, 52 files.
- Upstream repository and previous release branch preserved.

## Hardware configuration

| Parameter | Value |
|---|---|
| FPGA | Mercury XU5 / PE1 |
| FPGA clock | 100 MHz |
| ADC SPI clock | 5 MHz |
| ADC SPI divider | 10 |
| SPI half-period | 100 ns |
| Minimum ADC conversion period | 338 ticks |
| Default ADC conversion period | 1000 ticks |
| ADC devices | 4 AD7266 |
| ADC channels | 48 |
| DAC devices | 4 DAC8568A |
| DAC channels | 32 |
| GUI DAC range | 0-1.8 V |
| Timestamp resolution | 10 ns |
| Timestamp width | 64 bits |

The corrected ADC SPI timing and Cortex-A53 DMA
initialization are retained without rebuilding hardware
or firmware. The operator confirmed correct ADC waveform
measurement with the 5 MHz implementation.

## New GUI features

- Waveform Designer with editable control points.
- Linear and step interpolation.
- Analytical waveform expressions.
- Reusable stimulus presets.
- JSON waveform definition save and load.
- Timestamped CSV waveform import and export.
- Linear resampling of irregular samples.
- Direct immutable waveform transfer to the DDR scheduler.
- DAC amplitude and offset validation.
- Interactive waveform preview and sample markers.
- Vector PDF export from Signal Replay.
- DAC-compatible CSV export from Signal Replay.
- Improved ADC display controls.

## Windows integration corrections

- UDP-only GUI configuration.
- Default fixed local UDP port: 5002.
- ADC minimum period synchronized with FPGA RTL.
- Corrected waveform designer test CMake dependencies.
- No automated tests disabled.

## Ethernet configuration

| Parameter | Value |
|---|---|
| PC IPv4 example | 192.168.1.10 |
| Subnet mask | 255.255.255.0 |
| FPGA IPv4 | 192.168.1.50 |
| Remote UDP port | 5001 |
| Local UDP port | 5002 |
| Telemetry | V4 |

## Build environment

- Windows x64.
- Qt 6.12.0.
- MinGW GCC 13.1.0.
- Boost 1.87.0.
- CMake and Ninja.
- Release configuration.

## Build commands

```powershell
$Qt = "C:\Qt\6.12.0\mingw_64"
$MinGW = "C:\Qt\Tools\mingw1310_64\bin"
$Boost = "C:\SpikeUlike_GUI\Dependencies\Boost_Install"
$env:Path = "$Qt\bin;$MinGW;C:\Qt\Tools\Ninja;$env:Path"
cmake -S . -B build-windows -G Ninja "-DCMAKE_CXX_COMPILER=$MinGW\g++.exe" "-DCMAKE_PREFIX_PATH=$Qt;$Boost" -DCMAKE_BUILD_TYPE=Release -DXU5_BUILD_GUI=ON -DXU5_BUILD_CLI=ON -DXU5_WEB_CHIP_EDITOR=OFF -DXU5_BUILD_BENCHMARKS=OFF -DBUILD_TESTING=ON
cmake --build build-windows --parallel 4
ctest --test-dir build-windows --output-on-failure --no-tests=error
& "$Qt\bin\windeployqt.exe" --release --compiler-runtime .\build-windows\bin\Mercury_XU5_GUI.exe
```

## Validation results

| Validation | Result |
|---|---|
| ADC RTL simulation | PASS |
| FPGA implementation | PASS |
| FPGA setup slack | +0.319 ns |
| FPGA hold slack | +0.011 ns |
| Bootgen | PASS |
| Physical ADC measurement | Operator confirmed PASS |
| Windows GUI build | PASS |
| Automated tests | 29/29 PASS |
| Test duration | 27.23 seconds |
| Waveform designer test | PASS |
| Replay PDF test | PASS |
| DDR loopback | PASS |
| ADC acquisition loopback | PASS |
| Runtime deployment | PASS |
| Physical GUI operation | Operator confirmed PASS |

Compiler indentation and optional graphics dependency
warnings were observed but did not prevent successful
compilation or automated testing.

Exhaustive analog characterization, maximum sustained
throughput and long-duration reliability remain unverified.

## Installation

Back up the existing SD-card boot image before replacement.
Use the supplied BOOT.BIN and the Windows GUI executable.
Deploy matching Qt and MinGW runtime DLLs using windeployqt.
Load a known-good ASIC configuration and verify bias voltages.
Closing the GUI does not necessarily stop FPGA DDR playback.

## Release artifacts

- [BOOT.BIN](../release/phase2-20261215/BOOT.BIN)
- [Windows GUI](../release/phase2-20261215/GUI/Mercury_XU5_GUI.exe)
- [FPGA bitstream](../release/phase2-20261215/Mercury_XU5_Phase2.bit)
- [Hardware platform](../release/phase2-20261215/Mercury_XU5_Phase2.xsa)
- [Firmware ELF](../release/phase2-20261215/lwip_echo_server.elf)
- [Checksums](../release/phase2-20261215/SHA256SUMS.txt)

The release directory name is retained for compatibility.
Third-party runtime DLLs are not included in Git.

## GUI executable

- Size: 4098735 bytes.
- SHA256: 1EA50FDE2C10BEBE01C36D6706CC3157E84130F9A9DFF840BB86DA8769A98EFC

## Additional documentation

- [Waveform Designer](../GUI/cpp_qt6_realtime_v1/WAVEFORM_DESIGNER.md)
- [Signal Replay](../GUI/cpp_qt6_realtime_v1/SIGNAL_REPLAY.md)
- [GUI integration](phase2-gui-integration.md)
- [ADC acquisition](phase2-adc-acquisition.md)
- [DAC workflow](dac-channel-workflow.md)
- [Hardware API](../HARDWARE_API.md)
