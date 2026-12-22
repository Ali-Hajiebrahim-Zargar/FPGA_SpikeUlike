> **December 22, 2026 release**
>
> Updated Windows GUI with Waveform Designer, DDR integration, CSV tools and vector PDF export.
> All 29 automated tests passed. Physical operation confirmed by the operator.
> FPGA SPI 5 MHz and Cortex-A53 firmware are unchanged.

# SpikeUlike Phase 2 - Windows x64 GUI

Updated: December 22, 2026

## Validation

- Windows x64 build: PASS
- Qt 6.12.0 / MinGW GCC 13.1.0
- Boost 1.87.0
- Automated tests: 29/29 PASS
- Ethernet command and telemetry: PASS
- SpikeUlike ASIC programming: operator confirmed PASS

## Firmware compatibility

Use the corrected BOOT.BIN from this release.
The command DMA initialization bug has been fixed.
The ADC SPI clock is now 5 MHz. The GUI/API enforces a minimum conversion period of 338 ticks. The FSBL and Cortex-A53 firmware are unchanged.

## Ethernet configuration

| Parameter | Value |
|---|---|
| Transport | UDP |
| FPGA IP | 192.168.1.50 |
| Remote port | 5001 |
| Local port | 5002 |
| Telemetry | V4 |
| Timestamp resolution | 10 ns |

## Supported features

- SpikeUlike ASIC configuration and programming
- Programming latch and marker verification
- HPU register monitoring and event acquisition
- Four ADC devices with independent acquisition periods
- Four DAC devices with 32 output channels
- DDR-based arbitrary waveform playback
- Legacy BRAM waveform playback
- Signal recording and replay
- Experiment configuration

## Running on Windows

The executable requires matching Qt and MinGW runtime DLLs.

Open PowerShell in a writable directory containing the EXE:

```powershell
$Qt = "C:\Qt\6.12.0\mingw_64"
$MinGW = "C:\Qt\Tools\mingw1310_64\bin"
$env:Path = "$Qt\bin;$MinGW;$env:Path"

& "$Qt\bin\windeployqt.exe" --release --compiler-runtime `
    .\Mercury_XU5_GUI.exe

Start-Process .\Mercury_XU5_GUI.exe
```

## ASIC configuration

Use Open configuration in the Spikeulike tab.
Select a directory containing:

- global.json
- biases.json
- voltages.json
- taxels.json

Use a known-good configuration and verify electrical settings
before programming the chip.

## Source and attribution

The updated host application incorporates code from:

https://github.com/alfadi01/FPGA_SpikeUlike

Reference commit:
7b6314997182edfcc7af7c4dae70d6a00f96c6d8

## Remaining validation

Full ADC/DAC analog validation, sustained throughput
and long-duration stability testing remain outstanding.

Third-party runtime DLLs are not included in this release.
