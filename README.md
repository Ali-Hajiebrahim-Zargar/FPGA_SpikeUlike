> **December 22, 2026 release**
>
> Updated Windows GUI with Waveform Designer, DDR integration, CSV tools and vector PDF export.
> All 29 automated tests passed. Physical operation confirmed by the operator.
> FPGA SPI 5 MHz and Cortex-A53 firmware are unchanged.

# SpikeUlike FPGA - Phase 2 Updated Release

**December 22, 2026**

## Release status

- FPGA implementation: PASS
- Firmware compilation: PASS
- Windows GUI compilation: PASS
- Automated GUI and API tests: 29/29 PASS
- Physical Ethernet communication: PASS
- Command and telemetry DMA: PASS
- ASIC programming: operator confirmed PASS

## ADC SPI timing correction (December 22, 2026)

- AD7266 SPI clock reduced from 12.5 MHz to 5 MHz.
- SPI half-period increased from 40 ns to 100 ns.
- FPGA system clock remains 100 MHz.
- Minimum conversion period increased from 146 to 338 ticks.
- All four ADC drivers use the new divider.
- Independent ADC RTL simulation: PASS.
- FPGA synthesis, implementation, timing and DRC: PASS.
- Setup slack: +0.319 ns; hold slack: +0.011 ns.
- Physical sinusoidal ADC measurement: operator confirmed PASS.
- GUI/API minimum-period validation updated to match the FPGA.
- Updated GUI compilation and automated tests: PASS.
- FSBL, Cortex-A53 firmware and V4 telemetry format unchanged.
- Timestamp resolution remains 10 ns.

The previous 12.5 MHz implementation is superseded by this
hardware-tested correction. Full analog-channel coverage,
maximum sustained throughput and long-duration stability
remain to be validated.

The minimum period corresponds to a theoretical conversion
rate of approximately 295.86 kconversions/s per ADC.
This is not a measured sustained Ethernet throughput.

## Firmware correction

Fixed the command DMA startup guard in echo.c.

The previous implementation incorrectly rejected the
initial DMA transfer when the channel was halted.

The corrected implementation distinguishes halted and
busy states and checks DMA error flags before transmission.

The DMA correction remains active. The ADC SPI timing correction updates the bitstream and XSA. The FSBL and application firmware are unchanged.

## Physical validation

The following results were obtained on the physical board:

- Ethernet ping: 4/4 successful.
- PS-generated UDP response: PASS.
- Command DMA and PL register access: PASS.
- Hardware monitor ID: 0x534D0001.
- AXI response status: 0.
- Telemetry V4 reception: PASS.
- PS communication after PL access: PASS.
- SpikeUlike ASIC programming: operator confirmed PASS.

## Download

| Artifact | Link |
|---|---|
| SD card boot image | [BOOT.BIN](release/phase2-20261215/BOOT.BIN) |
| Windows x64 GUI | [Mercury_XU5_GUI.exe](release/phase2-20261215/GUI/Mercury_XU5_GUI.exe) |
| GUI documentation | [GUI README](release/phase2-20261215/GUI/README.md) |
| Application firmware | [ELF](release/phase2-20261215/lwip_echo_server.elf) |
| FPGA bitstream | [BIT](release/phase2-20261215/Mercury_XU5_Phase2.bit) |
| Hardware platform | [XSA](release/phase2-20261215/Mercury_XU5_Phase2.xsa) |
| Artifact checksums | [SHA256SUMS](release/phase2-20261215/SHA256SUMS.txt) |

## Ethernet settings

| Parameter | Value |
|---|---|
| Transport | UDP |
| Board IP | 192.168.1.50 |
| Remote port | 5001 |
| Local port | 5002 |
| Telemetry | V4 |
| Timestamp resolution | 10 ns |

## Updated Windows GUI

The updated application includes ASIC programming,
HPU monitoring, ADC acquisition, DDR waveform playback,
DAC control, experiment configuration, recording and replay.

Built with Qt 6.12.0, MinGW GCC 13.1.0 and Boost 1.87.0.

Host software integration reference:

https://github.com/alfadi01/FPGA_SpikeUlike

Commit: 7b6314997182edfcc7af7c4dae70d6a00f96c6d8

The upstream repository was not modified.

The executable requires matching Qt and MinGW runtime DLLs.
See the GUI documentation for deployment instructions.

## Remaining validation

Full analog ADC/DAC validation, maximum sustained throughput
and long-duration stability testing remain outstanding.

## Historical development documentation

The following sections preserve the original development
record. The December 22 update takes precedence where
earlier release information differs.

---

# SpikeUlike FPGA — Phase 2 integration release candidate (2026-12-15)

**Build and simulation accepted; physical board validation pending.** This branch preserves the entire local Phase 2 development history, the exact source integration used for the routed FPGA, the final Ethernet-only Vitis application, the Windows GUI, and the corresponding build artifacts. It does not claim that the new firmware has been booted on a physical board. The prior README follows this release record for historical reference.

## 1. Scope and hardware

- Enclustra Mercury XU5 (ME-XU5-5EV-2I-D12E) on Mercury+ PE1; Zynq UltraScale+ `xczu5ev-sfvc784-2-i`.
- Vivado/Vitis 2025.1; PL clock 100 MHz (10 ns timestamp ticks).
- Four AD7266 ADCs, six selectable A/B pairs per chip (12 channel labels per ADC, 48 total); four DAC8568A devices, eight outputs per chip (32 total).
- Existing SpikeUlike ASIC programming and HPU event readout remain supported. Phase 2 introduces independently configured ADC acquisition periods, buffered ADC telemetry, a shared 64-bit time base, PS-DDR-backed arbitrary waveform playback, upload/control/status commands and updated GUI.
- Ethernet is the PC/board transport. No application UART I/O is intended. Existing UART hardware is not removed from the FPGA/XSA.

## 2. Preserved Phase 1 functions

ASIC configuration retains 3371 chip bits (422 payload bytes), inserted C5 marker, 3379 serial clocks, 1 MHz programming clock and active-low 1 ms LATCH. Marker-qualified W10 bias power is sticky; 19 digital debug inputs and 32 DAC activity signals are retained. The AH13 debug input confirmation is required for rebuild. HPU monitoring uses registers C0/C4/C8/CC/D0 (signature 0x534D0001); HPU RX configuration 0x140A0203, active-high REQ/ACK, release/set/sample fields 20/10/2. Existing BRAM DAC commands, legacy TC V1 and extended ASIC TC V2 remain supported. No new physical validation of these features is implied.

## 3. Shared global timestamp

The 64-bit `global_timestamp_64` increments every 100 MHz PL cycle. HPU PAER event capture carries global time through its timestamped FIFO and arbitration/AXI-stream sideband while preserving the original native timestamp. The HPU asynchronous FIFO transports global64/native32/event32; adapter FIFO buffers 4096 records. ADC timestamp marks conversion start (CS falling); DAC status time marks actual normal sample LDAC application, excluding stop-zero operations. It is not analog settling time. TM V4 captures timestamp at the packet boundary, with a fallback timestamp when no real-event sideband is available. Firmware-only waveform upload acknowledgments use zero time, not a physical event timestamp. The GUI parses V4 as a 64-bit time and retains legacy formats.

## 4. ADC configuration and buffering

Each ADC has an independent mask and period (32-bit number of 100 MHz ticks). The default period is 1000 ticks (100 k conversions/s, two samples per conversion). Minimum implemented period is 146 ticks; the theoretical scheduler limit is about 684.9 k conversions/s per chip, not a demonstrated board or network throughput. Divide the conversion rate by the number of enabled pairs to obtain per-channel sample rate. Each driver has a 1024-record FIFO with timestamp, pair identity and two 12-bit samples, independent AXI-stream serialization, occupancy, saturating dropped-record counter, active mask, busy and config-error status. Acquisition does not wait on telemetry; full FIFO drops newest records. Commands apply at safe acquisition boundaries. A one-byte mask is backward-compatible; five bytes set mask and big-endian period32. Valid mask bits are 7..2. ADC status is queried through HPU source 09: payload `03 selector`, selector=chip*3+field (0..11); reply `83 selector 00 00 data32`. Field 0 includes mask[31:24], busy[17], config-error[16], occupancy[15:0]; field 1 is period; field 2 is dropped count. Invalid selector/length returns a typed error.

## 5. DAC and PS DDR4 waveform architecture

The waveform pool is PS DDR, **not** the separate PL DDR controller. Linker symbols reserve `[0x40000000, 0x60000000)` (512 MiB) shared by 32 channels; application low-memory region is limited below the pool. The pool holds up to 268,435,456 unsigned 16-bit samples before alignment/fragmentation overhead. PS allocates aligned/padded 64-byte blocks, stores samples little-endian, flushes cache and publishes an immutable descriptor. Memory is retained until confirmed coordinated stop; ambiguous commit/stop can quarantine memory until reset. The FPGA DDR reader uses a 128-bit AXI read path via PS HPC0, a single outstanding validated burst, max 16 beats, no 4 KiB boundary crossing, response/ID/last validation, unpacking and four banks of eight 256-sample per-channel prefetch FIFOs. Lifecycle logic blocks new reads on stop, drains the owner and accepted DAC work, then clears FIFO before reuse.

Per-bank sample interface and source selector arbitrate BRAM or DDR with one pop owner; DDR/BRAM switching is guarded by quiescence. Scheduler, SPI and LDAC manage actual DAC application; progress tracks total/accepted/applied/remaining, finite completion after the last physical application, grouped start eligibility and fault/status. Natural single-shot completion holds last code; explicit stop drives zero. Loop counters represent the current iteration. Atomic start means all eligible channels in a command start or none; not simultaneous analog outputs across shared SPI buses. Deadline starvation/overrun are reported; periods may stretch. A missing AXI termination or fail-stop may require reset. The previous combinational feedback through `dac_safe -> f_mode_safe -> mode_ready -> mode_fire -> DDR_FETCH_WANT -> dac_safe` was eliminated in `dac_sample_source_selector.vhd`; the six-file Task 89 checkpoint is `0780fb5f9db04d50fb895518ee6aa72c38385415`.

Legacy DAC BRAM storage and control are retained: local channel 0..7, load opcode 00..07 with flags and period32 and 16-bit samples, stop 08..0F, group start 10, group stop 11. New DDR operations are described below. Each DAC chip shares a SPI bus, and neither analog settling nor maximum aggregate sustained waveform bandwidth has been measured on hardware.

## 6. Transport protocol

All multi-byte wire fields are big-endian. TC V1: `01 SEQ SOURCE LEN_MINUS_1 DATA` (1..256 bytes). Extended TC V2: `02 SEQ 00 LEN_HI LEN_LO DATA` (257..422 bytes, ASIC only). TM V4: `04 SEQ TIME64 SOURCE LEN_MINUS_1 DATA` (12-byte header); legacy TM V1/V3 parsing is retained. DAC source IDs 01..04. ADC legacy payload consists of two three-byte labeled samples. Firmware forwards existing HPU and ADC traffic. See [the detailed integration protocol](docs/phase2-candidate-protocol.md) for precise flags and limitations.

| Hex opcode | Payload after opcode | Purpose |
|---|---|---|
| 30 | ch, token, loop, period32, count32, CRC32 | begin upload |
| 31 | ch, token, offset32, 1..124 samples | chunk |
| 32 | ch, token | commit |
| 33 | ch, token | abort incomplete upload |
| 20 | ch, token, loop, period32, physical address32, count32 | internal PS-to-PL descriptor only; blocked at UDP ingress |
| 21 | mask, token | start armed DDR channels |
| 22 | ch, token | query |
| 23 | mask, token | coordinated stop |

CRC32 IEEE covers original big-endian sample bytes; chunks are ordered, last chunk can be retried. Upload status/ack uses 20-byte payloads, opcode OR 0x80, token, status, argument, flags, fault flags, two reserved bytes and three 32-bit fields. Flags: DDR, loop, armed, running, finished, stopped, fault, last timestamp valid (bits 0..7); fault bits 0/1 are bank overrun/deadline starvation. Hardware query fields are total/applied/remaining; upload replies use upload progress. Zero status is success. One waveform upload client endpoint per boot; do not assume arbitrary replays are idempotent. Eight-bit tokens and UDP are not a full session/replay-protection protocol. The system is for a trusted isolated lab network, not an authenticated Internet service.

## 7. Ethernet and UART

PS GEM0, RGMII MIO 26..37, MDIO MIO 76..77, KSZ9031RNX PHY address 3, GEM1 disabled. Static IP `192.168.1.50`, UDP port `5001`, lwIP220 v1.2 raw API, IPv4, DHCP/IPv6 disabled, link-speed auto-negotiation. The final BSP imported the working Phase 1 `lib_info` and `lib_config` sections, regenerated from the **new** XSA and registered lwIP. The library settings are archived in `docs/phase2-release/bsp-library-sections.yaml` (not a substitute for XSA-generated hardware configuration).

Enclustra's [Gigabit Ethernet Application Note, chapter 2](https://github.com/enclustra/GigabitEthernetAppNote/blob/master/Chapter-2-PHY_configuration.md) and [chapter 6](https://github.com/enclustra/GigabitEthernetAppNote/blob/master/Chapter-6-PS-Ethernet.md), and Mercury XU5 User Manual V09 table 31, are the basis of the board-specific PHY patch. MMD device 2: reg 04 = 0077 (mask 00FF); 05 = 7777; 06 = 7777; 08 = 03CF (mask 03FF, RX clock code 15/TX code 30). Patch adds Micrel identification, checks exact GEM/PHY/model, bounded reset/negotiation, MDIO return codes and masked skew readback. It adapts the 2025.1 driver rather than replacing it with an older generic example. See `Vitis/timestamp_v3_uart_off/phy/README.md` and the licensed patch. Patched driver SHA256: `8258C184250C98F576E69EEA9148F89DD34B356BF48A8C3E097266716CD32648`. This proves the patch contents, not physical MDIO readback. The existing MAC configuration is retained; unique EEPROM-derived MAC provisioning was not newly implemented.

Application and FSBL BSP `outbyte(char c)` becomes a no-op; `inbyte(void)` returns zero, not a blocking hardware receive. Application direct diagnostic output calls are compiled out with `PHASE2_NO_LOG`, and conditional UART16550 setup removed. The final application source is imported from the actually compiled workspace, not the earlier candidate `echo.c`. The successful ELF disassembly gate found no direct `b`/`bl` to `XUartPs_SendByte` or `XUartPs_RecvByte`. UART driver files remain for BSP compatibility; hardware UART init in generated PS startup and electrical silence are not proven by this gate. No global installation was changed.

## 8. GUI

Qt 6.12.0 MinGW x64, GCC 13.1.0, CMake Release. GUI supports independent ADC rate configuration/readback, 64-bit capture times, DAC channel selection, arbitrary/non-periodic waveform sample import from CSV (decimal unsigned codes 0..65535), requested sample rate, single-shot/loop, upload progress, query/stop, legacy controls. CSV import is implemented; an interactive waveform drawing editor is not implemented. Stop-and-wait UDP upload retries use 600 ms intervals and a maximum of 30 retries. Protocol tests were compiled with `-UNDEBUG`, not default disabled Release assertions. Deployed Windows executable and Qt runtime were generated using `windeployqt`; the repository publishes the project executable, not the third-party Qt/MinGW DLLs. Recreate the runtime locally as in section 10; copying the executable alone to another PC is insufficient.

## 9. Development and validation chronology (December 10–15, 2026)

- Phase 1 checkpoint: HPU/ASIC programmer, monitor, timestamp and Ethernet/UART baseline. Global timestamp and HPU event FIFO integration followed by independent ADC driver and status tests (four distinct periods, stalls, drop-newest accounting; 47 conversions, 27 dropped, 20 retained in depth-4 test).
- ADC full implementation checkpoint: WNS +0.475 ns, WHS +0.010 ns; earlier checkpoints are not final implementation evidence. DDR pool/linker probe, descriptor/AXI reader/unpacker/prefetch and lifecycle added in commits 006b924 and 636f6d7; dormant DDR full build c3e2d3c. DAC scheduler/sample arbitration b56f4b7, progress controller 6c1f23b3, atomic start and integrated timestamp checkpoint 0780fb5. The latter removed the feedback loop; OOC synth WNS +3.629 ns, WHS +0.046 ns, 20,148 LUTs, 14,881 FFs and six BRAM36 equivalents. These are OOC figures, not the final board totals.
- Integration candidate: 24-file overlay of RTL, block design, firmware, GUI and tests. Portable allocator/CRC and C++ protocol helper tests passed during preparation. Original source repository was untouched while Windows build ran in an isolated stage.
- Initial Windows runner failed because a PowerShell function parameter shadowed the simulation work directory. The Router test then reported PASS but did not terminate with `-runall`; bounded 21 us Tcl simulation resolved it. Tcl uses forward slash/relative paths, not unescaped Windows backslashes. No RTL change was needed for these runner issues.
- Final XSim results: seven tests passed (table below). Full Vivado BD, synthesis, implementation, bitstream and XSA completed. Final routed timing WNS +0.198 ns, WHS +0.010 ns; gate required zero timing loops/latch loops/no-clock/unconstrained internal endpoints, no DRC errors or critical warnings and all specified constraints met. See actual archived reports for complete utilization, timing, route, DRC and methodology. External timing constraints and board electrical verification remain incomplete.
- Vitis: new workspace creation initially failed because it was pre-created with scripts and lacked metadata; fixed by letting Vitis initialize it. `update_path` alone did not add lwIP. Importing the Phase 1 library settings and regenerating succeeded. PHY patch installed and UART TX/RX suppressed in both domains. A workspace lock between separate Vitis sessions was resolved by a single-session build. Platform and application returned 0, lwIP configuration matched, PHY/UART patches survived, ELF DDR reservation and direct UART call checks passed. Bootgen created and read the three-partition boot image.
- GUI: Qt SDK discovery initially required MSVC only; existing `C:\Qt\6.12.0\mingw_64` was located. MinGW Release build passed; CTest `protocol_compatibility` 1/1 PASS; Qt deployment succeeded. Warnings include two misleading-indentation warnings, optional Vulkan headers missing and optional D3D12/TLS deployment components missing. BSP warning includes `S1GDiv0` initializer; warnings are not evidence of physical network failure or success.

| Final XSim test | Result |
|---|---|
| tb_waveform_playback_progress | PASS |
| tb_waveform_ddr_32ch_integration | PASS |
| tb_waveform_atomic_start_controller | PASS |
| tb_dac_atomic_start_integration | PASS |
| tb_waveform_dac_subsystem_phase2 | PASS |
| tb_axis_cmd_packet_router | PASS (legacy V1, ASIC V2 422 bytes, invalid route) |
| tb_phase2_dac_board | PASS (malformed load, 257-sample single shot/4 KiB crossing, loop/stop, legacy BRAM/init) |

| Final release gate | Result |
|---|---|
| Vivado implementation, bitstream and XSA | PASS |
| Vitis new-XSA BSP/FSBL/application | PASS |
| Enclustra patch SHA and UART source/direct-call checks | PASS |
| DDR linker reservation | PASS |
| BOOT.BIN generation and header read | PASS |
| GUI compilation, CTest, deployment | PASS |
| Physical board boot, Ethernet, ADC/DAC analog, HPU and UART electrical behavior | NOT TESTED |

## 10. Repository layout, build and deployment

- `Vivado/current_timestamp_v3/`: canonical RTL, block design, constraints, HPU patch, rebuild Tcl and simulations.
- `Vitis/timestamp_v3_uart_off/`: canonical final firmware and PHY/UART patch installers. `Vitis/phase2_waveform/`: waveform helpers and tests.
- `GUI/cpp_qt6_realtime_v1/`: updated Qt GUI and tests.
- `docs/phase2-release/`: source integration manifest, library settings, successful build helper scripts and selected validation evidence. These preserve the actual workflow and are not a claim of a fully automated clean-machine build.
- `release/phase2-20261215/`: project-generated bitstream, XSA, FSBL, application ELF, BOOT.BIN, GUI executable, original BIF, relative SHA256 manifest and Vivado reports. Generated caches, routed DCP, full vendor SDK/BSP and Qt runtime DLLs are intentionally excluded.

**FPGA:** Vivado 2025.1; prepare the pinned HPU source `c4599a5f6c438788329e034e389e806f71ab9554` with `hpu_phase2_timestamp.patch` (SHA256 `85C1EFA21FF766B9C9BC92A29A722F31D0FD9E36F504C238ED230ADEA2295076`) and Enclustra reference design `e0be68be701cb4f48b0fc043bb6f7fcc881499e3`. Follow the existing Vivado README; set `XU5_AH13_DEBUG_CONFIRMED=1` only for confirmed board wiring. Run `rebuild_project_from_repo.tcl` with fresh project directory, patched HPU and Enclustra paths. Then use `docs/phase2-release/build_fpga.tcl` with generated XPR and output directory. Simulation compilation uses VHDL-2008 in dependency order; use the archived simulation helper, with finite router run. Avoid rebuilding for deployment of the archived binaries.

**Vitis:** fresh, nonexistent short workspace directory; standalone 64-bit gcc platform `platform`, `psu_cortexa53_0`, domain `standalone_psu_cortexa53_0` and FSBL. Use Vitis CLI 2025.1; create platform from new XSA. Merge archived library sections into the newly generated app-domain `bsp.yaml` only (adapt installed tool paths as needed), then regenerate the BSP. Apply `phy/Apply-XU5-PHY-Patch.ps1 -Workspace <workspace> -Install`, `Disable-XU5-UART-Output.ps1 -Workspace <workspace> -Install` and `docs/phase2-release/Disable-Phase2-UART-Input.ps1 -Workspace <workspace>`. Build platform and app in one session, preserving generated component metadata and importing canonical source files except `app.yaml` and `.clangd`. The archived `finish_phase2.py` documents the successful session; it uses workspace/source/Phase1 environment variables and a Phase1 lwIP comparison, not a standalone fresh-workspace installer. Do not regenerate BSP after installing patches without verifying/reapplying them. Bootgen `-arch zynqmp -image phase2.bif -o BOOT.BIN -w on`; BIF includes FSBL, PL bitstream, app A53-0 EL3. Inspect `bootgen -arch zynqmp -read BOOT.BIN` and validate ELF load ranges before deployment.

**GUI:** from PowerShell, with the matching compiler and Qt kit on PATH:

```powershell
$Qt = 'C:\Qt\6.12.0\mingw_64'
$Mingw = 'C:\Qt\Tools\mingw1310_64\bin'
$env:PATH = "$Mingw;$Qt\bin;$env:PATH"
cmake -S GUI/cpp_qt6_realtime_v1 -B C:/phase2_gui_build -G 'MinGW Makefiles' -DXU5_BUILD_GUI=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$Qt" "-DCMAKE_CXX_COMPILER=$Mingw/g++.exe" "-DCMAKE_MAKE_PROGRAM=$Mingw/mingw32-make.exe" '-DCMAKE_CXX_FLAGS_RELEASE=-O2 -UNDEBUG'
cmake --build C:/phase2_gui_build --parallel
ctest --test-dir C:/phase2_gui_build --output-on-failure
& "$Qt\bin\windeployqt.exe" --release --compiler-runtime C:/phase2_gui_build/bin/Mercury_XU5_GUI.exe
```

## 11. Exact build artifacts and local provenance

Successful Windows hardware stage `C:\p2f_1215_170439_362`; Vitis workspace `C:\p2v_1215_181605_995`; GUI build `C:\p2gui_1215_183206_230`. Original Phase 1 and prior local checkpoint preserved. Actual deployment folder `C:\p2f_1215_170439_362\release\Ethernet_UART_OFF`.

| Artifact | SHA256 |
|---|---|
| Mercury_XU5_Phase2.bit | 483345953010C0EB203AEB7CD3CF38BD092D2E87874CC0EC90BE1E7260E1E284 |
| Mercury_XU5_Phase2.xsa | E8F2F740AD86CCA36F7751DA08875067BE86BAF4623D912B127245DCE7687A30 |
| fsbl.elf | 152EACAE58A1C81617A97050BC82B6B82522CDA5BE317518CA01C1F8E1132614 |
| lwip_echo_server.elf | 7D333624DFD1AB691D7C37F8723E942F3C67C8DF46C244EA48E2D3CA23AD926D |
| BOOT.BIN | 916CBB677837998626F5A61255AAA7568293D1EE9D4F079F055A5FFFBC320948 |

GUI executable hash and all published artifact hashes are recorded in `release/phase2-20261215/SHA256SUMS.txt`. Hashes describe the built candidate, not independently reproduced builds. Prior source snapshot SHA256 `95E4260C1B366B75557349ABDBE3F4F076E3B73C02B9022A7609F0BE3AE0E768`; original overlay package SHA256 `FF7D9E1E6C146608841C484697E198205372F226C147D7B9630F1989E20CC82C`. The overlay manifest describes the *pre-UART-application-finalization* source; exact compiled application sources are included separately as canonical final files.

## 12. Physical validation and remaining limitations

Back up existing SD card boot files. Use the archived BOOT.BIN for first boot and a directly connected isolated Ethernet interface (PC static IP e.g. 192.168.1.10/24). Confirm link, ping 192.168.1.50, UDP command/response on port 5001, then GUI. Keep DAC outputs disconnected from sensitive circuits for initial tests. Verify independent ADC periods and drop counters, DDR upload integrity, single shot/loop/stop, all channels, actual analog outputs, HPU event capture and timestamp correlation, ASIC programming and bias power, Ethernet negotiation/link recovery and UART silence with appropriate instrumentation. Verify actual sustained throughput, MDIO skew readback and external board timing; current simulation/build status does not establish these. Do not call this a physical-board-validated release until those tests pass. No hardware programming or Git history rewrite was performed by publication.

---

## Historical README (before the Phase 2 release)
# FPGA SpikeUlike — Mercury XU5 / PE1 Ethernet control and telemetry

## Modified hardware — current Phase 1 candidate (December 10, 2026)

**Branch: modified-hardware.** Vivado/Vitis 2025.1, 3371-bit programmer, active-low 1 ms LATCH, sticky marker-qualified W10 bias power, 19 debug inputs, 32 DAC activity bits, HPU PAER 0x140A0203, Ethernet PHY delay patch and application UART output suppressed.

- [Latest build validation and exact artifact hashes](docs/2026-12-10-modified-hardware-validation.md)
- [Phase 1 hardware behavior, register map and preparation](docs/phase1-asic-monitor-20261206.md)
- [Current Vivado sources](Vivado/current_timestamp_v3/README.md)
- [Current Vitis source and BSP patches](Vitis/timestamp_v3_uart_off/README.md)
- [December 3 baseline architecture](docs/v3-architecture.md) and [baseline rebuild guide](docs/v3-rebuild.md) (historical; Phase 1 notes supersede changed details)
- [Ethernet PHY patch](Vitis/timestamp_v3_uart_off/phy/README.md)
- [Windows Ethernet setup](docs/windows-ethernet-setup.md)

Latest local BOOT.BIN SHA256: 88EC9D9CA9569A371AF3CF082CBFF8D8F2589B620ED6AD862D539264B497E5A9. Build and header checks passed; physical board acceptance pending. Generated bitstream, XSA, ELF, BOOT.BIN and BSP trees are not uploaded. See validation record for GUI collaborator commit. The previous stable branch is unchanged.

---

# Historical October / early November snapshot (reference only)

**All values, pin maps, build paths and validation claims below refer to the historical design, unless explicitly identified as V3.** In particular, do NOT use the 1024-bit packet, old pin map, falling-ENABLE trigger, 16-bit TM or ADC3 model as instructions for the December image. The current docs above supersede them.


This repository is a source snapshot of the current FPGA + Vitis + Python GUI system used on an **Enclustra Mercury XU5 (ME-XU5-5EV-2I-D12E)** mounted on a **Mercury+ PE1** carrier.

The system provides a PC-to-FPGA Ethernet command path and an FPGA-to-PC telemetry path for:

- SpikeUlike serial programming
- 4 x DAC8568 control paths
- 4 x AD7266 acquisition paths
- ADC3 behavioral sine-wave test model
- HPU Core register control and Auxiliary PAER event reception
- Live Python GUI plotting, logging, export, and HPU control

The validated development tool version is **AMD Vivado/Vitis 2025.1** and the FPGA part is:

```text
xczu5ev-sfvc784-2-i
```

## Upstream designs pinned for this project

The work was developed on top of these exact upstream revisions:

- Enclustra Mercury XU5 PE1 reference design:  
  https://github.com/enclustra/Mercury_XU5_PE1_Reference_Design/tree/e0be68be701cb4f48b0fc043bb6f7fcc881499e3
- IIT HPU Core:  
  https://github.com/event-driven-robotics/HPU_Core/tree/c4599a5f6c438788329e034e389e806f71ab9554

Use those revisions when reproducing the design.

---

# Repository layout

```text
FPGA_SpikeUlike/
|
|-- GUI/
|   `-- ethernet_tc_tm_gui.py
|
|-- Vivado/
|   |-- Mercury_XU5_export.tcl
|   |-- src_snapshot.rar
|   |-- src_snapshot_manifest.txt
|   |-- src/
|   |   |-- axis_cmd_packet_router.vhd
|   |   |-- axis_spike_programmer.vhd
|   |   |-- axis_hpu_control_bridge.vhd
|   |   `-- axis_hpu_telemetry_adapter.vhd
|   |-- constraints/
|   |   |-- spike_programmer_pins.xdc
|   |   `-- hpu_aux_paer.xdc
|   `-- reports/
|       `-- all_constraints_dump.xdc
|
|-- Vitis/
|   |-- boot_image.bif
|   |-- platform-vitis-comp.json
|   `-- lwip_echo_server/
|       |-- vitis-comp.json
|       `-- src/
|           |-- echo.c
|           |-- main.c
|           |-- platform*.c/.h
|           |-- CMakeLists.txt
|           |-- UserConfig.cmake
|           |-- app.yaml
|           |-- lscript.ld
|           `-- other lwIP example support sources
|
`-- README.md
```

`Vivado/src_snapshot.rar.b64` is a Base64-encoded copy of the full captured custom `src` archive. Decode it back to `src_snapshot.rar` before extracting it. Its content is listed in `Vivado/src_snapshot_manifest.txt`. The most important integration modules are additionally present as normal text files under `Vivado/src/` so that they can be reviewed directly on GitHub.

## Current Timestamp V3 and repository policy

For the November Timestamp V3 design, start with [Vivado/current_timestamp_v3/README.md](Vivado/current_timestamp_v3/README.md) and the source-first [Block Design rebuild script](Vivado/current_timestamp_v3/rebuild_bd_from_repo.tcl). The October export below is historical and does not describe an independently verified V3 bitstream rebuild.

Vivado project containers (`.xpr`, generated `.srcs/`, `.runs/`, `.gen/`, `.cache/`, etc.), checkpoints, logs, and routine FPGA/Vitis build outputs are excluded by `.gitignore`. Keep canonical HDL, constraints, Tcl rebuild scripts, and any essential redistributable IP inputs in source-controlled directories outside generated projects. The exported Block Design Tcl is an intentional rebuild input, not disposable tool output. Do not ignore or delete the only copy of a required source file. Use a fresh output directory outside the checkout or under an ignored `build/` directory.

The explicitly published [Timestamp V3 test BOOT.BIN](Boot/TIMESTAMP_V3_UART_OFF_20261114/BOOT.BIN) and [Qt Windows distribution](GUI/cpp_qt6_realtime_v1/dist/) are intentional distribution artifacts, not required inputs for reconstructing the Vivado project. Retained historical reports are reference/validation records, not build inputs. Full independent bitstream and BOOT.BIN regeneration remains unverified; see the V3 README for missing dependencies.

---

# 1. System architecture

The command path is:

```text
Python GUI
   |
   | UDP / Ethernet
   v
Zynq MPSoC / lwIP application
   |
   | AXI DMA MM2S
   v
axis_cmd_packet_router
   |
   +--> 0x00  axis_spike_programmer
   +--> 0x01  DAC1
   +--> 0x02  DAC2
   +--> 0x03  DAC3
   +--> 0x04  DAC4
   +--> 0x05  ADC1
   +--> 0x06  ADC2
   +--> 0x07  ADC3
   +--> 0x08  ADC4
   `--> 0x09  axis_hpu_control_bridge --> HPU Core AXI-Lite
```

The telemetry path is:

```text
ADC telemetry / HPU events and responses
   |
   v
axis_telemetry_data_manager
   |
   | AXI Stream
   v
Telemetry AXI DMA S2MM
   |
   v
Vitis lwIP application
   |
   | UDP
   v
Python GUI
```

The design uses a **100 MHz PL clock** for the custom logic.

---

# 2. Ethernet protocol

The FPGA command router expects one AXI4-Stream frame per command packet.

## 2.1 Command packet format

```text
BYTE 0 : VERSION
BYTE 1 : PACKET_SEQ
BYTE 2 : SOURCE_ID
BYTE 3 : DATA_LENGTH_MINUS_ONE
BYTE 4.. : DATA
```

Current version:

```text
VERSION = 0x01
```

The length field is encoded as:

```text
payload length = DATA_LENGTH_MINUS_ONE + 1
```

Therefore the maximum payload supported by the current command format is 256 bytes and the largest complete packet is 260 bytes.

## 2.2 Source IDs

| Source | ID |
|---|---:|
| SpikeUlike | `0x00` |
| DAC1 | `0x01` |
| DAC2 | `0x02` |
| DAC3 | `0x03` |
| DAC4 | `0x04` |
| ADC1 | `0x05` |
| ADC2 | `0x06` |
| ADC3 | `0x07` |
| ADC4 | `0x08` |
| HPU Core | `0x09` |

The router removes the four-byte outer header. Only the `DATA` bytes are presented to the selected peripheral module.

---

# 3. Telemetry format

Telemetry frames use a six-byte header:

```text
BYTE 0 : VERSION
BYTE 1 : TELEMETRY_SEQUENCE
BYTE 2 : TIMESTAMP_MSB
BYTE 3 : TIMESTAMP_LSB
BYTE 4 : SOURCE_ID
BYTE 5 : DATA_LENGTH_MINUS_ONE
BYTE 6.. : DATA
```

The timestamp is a 16-bit FPGA frame timestamp. The GUI unwraps it and reconstructs a monotonic time axis for plotting.

The Vitis telemetry DMA is armed with a maximum-size receive buffer and uses `TLAST` to terminate each variable-length telemetry frame.

The firmware remembers the most recent UDP client IP address and source port. Telemetry is sent to that endpoint.

---

# 4. SpikeUlike programmer

The SpikeUlike path is implemented by:

```text
Vivado/src/axis_spike_programmer.vhd
```

The router selects this block with:

```text
SOURCE_ID = 0x00
```

## 4.1 Default SpikeUlike configuration

```text
Input clock             = 100 MHz
Serial clock            = 1 MHz
Serial half-divider     = 50
Default chip bits       = 1024 bits
Marker byte             = 0xC5
Maximum payload bytes   = 1024
Maximum chip bits       = 65536
```

The default serial clock is generated as:

```text
100 MHz / (2 * 50) = 1 MHz
```

## 4.2 Programming data order

The programmer automatically inserts the marker byte. Do **not** add `0xC5` to the GUI payload.

Transmission order is:

```text
0xC5 marker
payload byte 0
payload byte 1
...
payload byte N-1
```

Bits inside every byte are shifted **LSB first**.

For marker `0xC5`, the physical bit sequence is:

```text
1 0 1 0 0 0 1 1
```

For the default 1024-bit chip configuration, use exactly 128 payload bytes.

The complete Ethernet command is therefore:

```text
01 <SEQ> 00 7F <128 payload bytes>
```

because:

```text
128 - 1 = 127 = 0x7F
```

A useful logic-analyzer test payload is 128 bytes alternating between `AA` and `55`.

## 4.3 Serial control signals

Idle state:

```text
ENABLE = 1
LATCH  = 1
CLK    = 0
DATA   = 0
```

During programming:

```text
ENABLE = 0
LATCH  = 0
CLK    = 1 MHz serial clock
DATA   = marker followed by payload bits
```

At 128 payload bytes, the transfer contains:

```text
8 marker bits + 1024 payload bits = 1032 clock cycles
```

At 1 MHz this takes approximately:

```text
1.032 ms
```

The programmer samples `CHIP_Q` for eight bits beginning at chip bit index 1024. Successful readback requires the returned byte to equal the marker `0xC5`.

## 4.4 SpikeUlike AXI-Lite register map

| Offset | Register | Notes |
|---:|---|---|
| `0x00` | CONTROL | bit0 enable, bit1 clear status pulse, bit2 abort pulse |
| `0x04` | STATUS | busy/done/success/error/overflow/readback-valid |
| `0x08` | SERIAL_DIV_HALF | serial clock half-period divider |
| `0x0C` | CHIP_BITS | chip shift-register length |
| `0x10` | MARKER_BYTE | default `0xC5` |
| `0x14` | READBACK_BYTE | last eight readback bits |
| `0x18` | PAYLOAD_BYTES | received payload byte count |
| `0x1C` | TOTAL_SHIFT_BITS | total serial shift count |

STATUS bits:

```text
bit 0 = BUSY
bit 1 = DONE
bit 2 = SUCCESS
bit 3 = ERROR
bit 4 = PAYLOAD_OVERFLOW
bit 5 = READBACK_VALID
```

## 4.5 SpikeUlike FPGA pins

All SpikeUlike pins use `LVCMOS18`.

| Signal | FPGA package pin |
|---|---|
| `SPIKE_CHIP_CLK` | `AF13` |
| `SPIKE_CHIP_DATA` | `AE15` |
| `SPIKE_CHIP_LATCH` | `W12` |
| `SPIKE_CHIP_ENABLE` | `AE14` |
| `SPIKE_CHIP_Q` | `L7` |
| `SPIKE_SUCCESS_LED` | `P9` |

For oscilloscope/logic-analyzer debugging, probe at least:

```text
CH1 = SPIKE_CHIP_CLK
CH2 = SPIKE_CHIP_DATA
CH3 = SPIKE_CHIP_LATCH
CH4 = SPIKE_CHIP_ENABLE
CH5 = SPIKE_CHIP_Q       (when available)
```

A useful trigger is the falling edge of `SPIKE_CHIP_ENABLE`.

---

# 5. HPU Core integration

The HPU Core is used only for event reception and register control in the current architecture.

The intended command path is:

```text
GUI
 -> SOURCE_ID 0x09
 -> axis_cmd_packet_router
 -> axis_hpu_control_bridge
 -> HPU Core S_AXI
```

The HPU AXI-Stream command input is not used. GUI-generated events are not injected into the HPU.

Auxiliary PAER reception is enabled and HPU events are returned through the common telemetry path.

## 5.1 HPU command payloads

### AXI-Lite write request

```text
0x01 | ADDRESS | WSTRB | RESERVED | DATA[31:24] | DATA[23:16] | DATA[15:8] | DATA[7:0]
```

### AXI-Lite read request

```text
0x02 | ADDRESS
```

The outer command packet still uses source ID `0x09`.

## 5.2 HPU responses

```text
0x81 = write response
0x82 = read response
0xE0 = protocol/error response
0x40 = HPU event payload type
```

An HPU event telemetry payload is:

```text
0x40 + 4-byte event word
```

With the six-byte telemetry header, one HPU event frame is 11 bytes.

## 5.3 HPU runtime configuration used by the GUI

The GUI configuration button writes:

```text
RX_CNFG  (0x48) = 0x02000100
AUX_CTRL (0x60) = 0x00000002
CTRL     (0x00) = 0x00002002
```

This enables the Auxiliary PAER path and the receive/event streaming configuration used in the project.

Current PAER data width:

```text
C_PAER_DSIZE = 9
```

Current PAER assumptions:

```text
REQ active low
ACK active low
sample delay = 1
ACK set       = 0
ACK release   = 2
```

## 5.4 HPU Auxiliary PAER pins

All use `LVCMOS18`.

```text
ADDR[0] = B1
ADDR[1] = C1
ADDR[2] = A1
ADDR[3] = A2
ADDR[4] = A4
ADDR[5] = B4
ADDR[6] = A8
ADDR[7] = A9
ADDR[8] = D9
REQ     = E9
ACK     = F7
```

---

# 6. AD7266 acquisition and ADC3 behavioral model

The current ADC3 test configuration can use a behavioral model instead of a physical AD7266 input.

The model in the captured Vivado source snapshot uses a 64-entry, 12-bit sine lookup table.

Current model parameters are:

```text
LUT length             = 64 samples
phase step             = 1 LUT entry / conversion
pair phase offset      = 3 LUT entries
DOUTB phase offset     = 16 LUT entries
```

A 16-entry offset corresponds to 90 degrees for a 64-entry LUT.

The Python GUI contains the exact same 64-value LUT so received ADC3 samples can be compared against the expected model sequence.

ADC telemetry payloads are decoded as two channel/value triplets:

```text
CHANNEL_A | SAMPLE_A_MSB | SAMPLE_A_LSB |
CHANNEL_B | SAMPLE_B_MSB | SAMPLE_B_LSB
```

The AD7266 sample is treated as a 12-bit code.

Default GUI conversion uses:

```text
VREF = 2.5 V
resolution = 12 bits
```

The GUI also supports the AD7266 range selection for `0..VREF` and `0..2*VREF` scaling.

---

# 7. Python GUI

Run:

```text
GUI/ethernet_tc_tm_gui.py
```

The GUI is written with Tkinter and Matplotlib.

Install the non-standard dependency with:

```bash
python -m pip install matplotlib
```

Tkinter must also be available in the Python installation.

## 7.1 Default connection

```text
Board IP = 192.168.1.50
UDP port = 5001
```

The current FPGA/Vitis firmware is UDP based. The GUI contains transport abstractions, but the validated firmware path is UDP.

## 7.2 GUI capabilities

The current GUI includes:

- SpikeUlike command construction
- DAC command generation
- ADC command/configuration controls
- HPU AXI-Lite register browser
- HPU register read/write operations
- HPU runtime configuration button
- HPU event decoding and recent-event table
- HPU 9-bit address histogram
- HPU event-rate graph
- ADC live plotting
- cumulative ADC history
- history-preserving plot compaction
- persistent rectangle/box zoom
- `Open selected` live capture
- CSV export
- HPU raw 32-bit binary export
- raw log saving

## 7.3 ADC time axis

The FPGA telemetry timestamp is coarse relative to the ADC frame rate, so several consecutive ADC frames can carry the same timestamp.

Plotting those raw timestamps directly produces vertical clusters and an incorrect waveform. The current GUI therefore:

1. unwraps the 16-bit FPGA timestamp,
2. uses real timestamp changes as time anchors,
3. preserves telemetry frame ordering,
4. reconstructs uniform sample locations between those anchors,
5. displays the x-axis in seconds rather than sample number.

This preserves a physically meaningful time axis while avoiding false vertical line segments caused by repeated frame timestamps.

## 7.4 Plot history and zoom

The GUI retains up to:

```text
250000 ADC values per channel
```

For responsive rendering, long histories are compacted while preserving extrema.

The main ADC grid and selected-channel window support persistent box zoom. A user-selected zoom region is not automatically lost when new live samples arrive.

---

# 8. Vitis application

The current application is under:

```text
Vitis/lwip_echo_server/
```

Validated target domain:

```text
standalone_psu_cortexa53_0
```

Validated Vitis workspace on the development machine:

```text
C:\vitis_dac8568
```

The final hardware platform was exported as:

```text
C:\vitis_dac8568\Mercury_XU5_HPU.xsa
```

The application ELF was built as:

```text
C:\vitis_dac8568\lwip_echo_server\build\lwip_echo_server.elf
```

## 8.1 Network configuration

Validated runtime configuration:

```text
IP address = 192.168.1.50
Netmask    = 255.255.255.0
Gateway    = 192.168.1.1
UDP port   = 5001
```

The PHY was detected as a Micrel KSZ9031 at PHY address 3 and autonegotiated to 1000 Mb/s during the validated boot.

## 8.2 DMA roles

The validated design uses:

```text
Command DMA base   = 0x80020000
Spike programmer   = 0x80030000
Telemetry DMA base = 0x80040000
```

The command DMA transfers the complete Ethernet command packet to PL. The PL router consumes the first four header bytes and forwards only the payload.

The telemetry DMA is continuously re-armed to receive the next `TLAST`-terminated telemetry frame.

The firmware also echoes the received UDP command back to the PC before/while the PL command is processed. This is useful for confirming network transport independently from the peripheral response.

---

# 9. Vivado source snapshot

The original working project path was:

```text
C:\xu5\Mercury_XU5_PE1_Reference_Design\Vivado\ME-XU5-5EV-2I-D12E\Mercury_XU5_PE1.xpr
```

The source archive:

```text
Vivado/src_snapshot.rar.b64
```

contains the captured custom `src` directory including:

- `ad7266_axis_driver.vhd`
- `ad7266_spi_sine_model.vhd`
- `axis_cmd_packet_router.vhd`
- `axis_dac8568_packet_parser.vhd`
- `axis_dac8568_waveform_driver.vhd`
- `axis_spike_programmer.vhd`
- `axis_telemetry_data_manager.vhd`
- DAC8568 scheduler/frame/init/SPI/memory blocks
- `fpga_timestamp_timer_16.vhd`
- Enclustra GMII-to-RGMII support files
- reference-design top-level/timing files

The HPU-specific sources developed later are included separately under `Vivado/src/`:

```text
axis_hpu_control_bridge.vhd
axis_hpu_telemetry_adapter.vhd
```

The final HPU and SpikeUlike pin constraints are under `Vivado/constraints/`.

`Vivado/Mercury_XU5_export.tcl` is the **historical October** Vivado 2025.1 block-design export from the development workspace, not the current Timestamp V3 entry point. It requires the module-reference source files to be added before sourcing it. The source archive plus the HPU overlay files are therefore kept together in this repository.

---

# 10. Recommended reproduction procedure

## 10.1 Prepare the reference design

Clone the pinned Enclustra revision:

```bash
git clone https://github.com/enclustra/Mercury_XU5_PE1_Reference_Design.git
cd Mercury_XU5_PE1_Reference_Design
git checkout e0be68be701cb4f48b0fc043bb6f7fcc881499e3
```

Use the `ME-XU5-5EV-2I-D12E` target.

Decode `Vivado/src_snapshot.rar.b64` to `src_snapshot.rar`, extract it, and overlay its `src` content onto the reference-design `src` directory.

Then copy the readable HPU integration sources and constraints from this repository into the corresponding project source/constraint locations.

## 10.2 Install the HPU IP repository

Clone the exact HPU revision:

```bash
git clone https://github.com/event-driven-robotics/HPU_Core.git
git -C HPU_Core checkout c4599a5f6c438788329e034e389e806f71ab9554
```

Add that repository to the Vivado IP repository path and refresh the IP catalog.

Expected IP identification:

```text
IIT:IIT_lib:HPU_Core:4.0
```

## 10.3 Vivado

Use Vivado 2025.1.

The design clock used by the custom command/telemetry logic is 100 MHz.

The last validated implementation completed successfully with positive timing margin; the recorded WNS was approximately:

```text
WNS = +0.494 ns
```

No unrouted nets remained in the validated implementation.

Export the hardware platform after generating the bitstream.

The final XSA used by Vitis was named:

```text
Mercury_XU5_HPU.xsa
```

## 10.4 Vitis

Use Vitis 2025.1.

Create/update a platform from `Mercury_XU5_HPU.xsa`, targeting:

```text
psu_cortexa53_0
standalone
```

Use the application sources under:

```text
Vitis/lwip_echo_server/src/
```

The current `echo.c` is the HPU-capable version and should replace older lwIP example copies.

Build the application and verify that `lwip_echo_server.elf` is produced.

## 10.5 Boot image

`Vitis/boot_image.bif` documents the final three partitions:

```text
FSBL
PL bitstream
lwip_echo_server.elf
```

The paths in a BIF are machine-specific. Update them when the workspace is moved.

The validated final development paths were:

```text
FSBL:
C:/vitis_dac8568/platform/export/platform/sw/boot/fsbl.elf

Bitstream:
C:/xu5/Mercury_XU5_PE1_Reference_Design/Vivado/ME-XU5-5EV-2I-D12E/Mercury_XU5_PE1.runs/impl_1/Mercury_XU5_wrapper.bit

Application:
C:/vitis_dac8568/lwip_echo_server/build/lwip_echo_server.elf
```

---

# 11. microSD boot and UART

The validated SD boot switch configuration on the PE1 was:

```text
CFG A = [1 OFF, 2 OFF, 3 OFF, 4 ON]
CFG B = [1 OFF, 2 OFF, 3 ON, 4 OFF]
```

UART settings:

```text
115200 baud
8 data bits
no parity
1 stop bit
no flow control
```

A boot log may print:

```text
PMU-FW is not running, certain applications may not be supported.
```

That warning was observed in the validated setup and did not prevent the standalone Ethernet/DMA application from running.

Successful startup should include:

- command DMA initialized,
- telemetry DMA initialized and armed,
- Spike programmer initialized,
- lwIP initialized,
- KSZ9031 detected,
- link autonegotiation completed,
- IP `192.168.1.50` assigned,
- UDP server started on port `5001`.

---

# 12. Quick SpikeUlike network test

Connect the PC Ethernet interface to the same subnet as `192.168.1.50`.

Open the GUI and use:

```text
Host      = 192.168.1.50
Port      = 5001
Transport = UDP
Source    = SpikeUlike / 0x00
```

For a first 1024-bit logic-analyzer test, send 128 alternating bytes:

```text
AA 55 AA 55 AA 55 AA 55 ...
```

The resulting packet generated by the GUI must be:

```text
01 <SEQ> 00 7F <128 bytes>
```

Expected external behavior:

1. `ENABLE` falls low.
2. `LATCH` falls low.
3. `CLK` outputs approximately 1032 pulses at 1 MHz.
4. `DATA` starts with the LSB-first `0xC5` marker.
5. Payload follows LSB first within each byte.
6. `Q` is sampled for marker readback.
7. `ENABLE` and `LATCH` return high.
8. `SPIKE_SUCCESS_LED` is asserted only when readback equals `0xC5`.

---

# 13. Notes about generated files

Large/generated build outputs are intentionally excluded from Git because they are tool-version-specific and can be rebuilt from source:

```text
Vivado .runs/.gen/.cache
.bit / .bin / .xsa
Vitis platform export
Vitis build directory
.elf
BOOT.BIN
```

Keeping source, configuration, constraints, packet protocols, and exact upstream revisions in Git makes the project reviewable and reproducible without committing transient implementation products.

---

# 14. Current validated state summary

The source snapshot represents the development state in which:

- Ethernet UDP command reception works.
- Command packets are routed by source ID.
- SpikeUlike programming logic is integrated.
- DAC command paths are integrated.
- ADC telemetry is received and plotted.
- ADC3 can be driven by the 64-sample sine behavioral model.
- HPU register reads/writes are transported through source ID `0x09`.
- HPU Auxiliary PAER is configured for 9-bit event addresses.
- HPU events and register responses use the shared telemetry path.
- GUI ADC plots use FPGA frame time with reconstruction for repeated timestamps.
- GUI plot history is retained and compacted as it grows.
- GUI supports persistent box zoom.
- `Open selected` starts the selected ADC live view immediately.
- Vivado synthesis/implementation/bitstream generation completed successfully in the validated setup.
- Vitis standalone lwIP application built successfully.
- The board booted from microSD and established a 1 Gb/s Ethernet link.

[Complete Windows release documentation](docs/phase2-windows-release-20261222.md)
