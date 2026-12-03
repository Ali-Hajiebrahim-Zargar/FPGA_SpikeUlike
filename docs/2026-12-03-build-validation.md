# Build validation, provenance and development history — 2026-12-03

## Current snapshot and status

Hardware source baseline: 3985082ef63e1cb5fd448845f54581374806ccff. Branch fix/spike-programmer-latch-1ms, draft PR #6. All December values below are from the developer's pasted Windows Vivado/Vitis/Bootgen outputs, not a second independent build performed by this documentation commit. No host identifiers or raw machine logs are published.

| Stage | Result / evidence |
|---|---|
| RTL active-low LATCH simulation | PASS; TB_PASS_SPIKE_3371: 422 bytes, 3379 clocks, C5 readback, ENABLE high, LATCH active-low 1 ms, overflow rejected; simulation time 4,428,360 ns |
| BD preflight | PASS; 9 unique module references, V3 version 03, HPU 09, max payload 256, tick divider 100, three constant ports |
| First v3l3 synthesis | FAILED in command FIFO, management wizard, TM manager OOC runs; internal Flex Scanner error; disk very low (5.08 GB at subsequent check); root cause not proven |
| Sequential recovery | PASS; three failed runs recovered; main synthesis 100%, 0 errors/critical warnings, 105 warnings. Disk after cleanup 274.69 GB |
| Implementation | PASS; 100%, 0 errors, 83 warnings, 16 critical warnings during implementation |
| Routed netlist | PASS; all 8 selected package assignments/directions/LVCMOS18; four constant outputs driven by VCC via OBUF; trace review count 0 |
| Final timing | WNS +0.446 ns, WHS +0.010 ns, WPWS +0.039 ns; TNS/THS/TPWS 0, zero failing endpoints |
| Route status | 77,426/77,426 routable nets fully routed, 0 routing errors |
| Bus skew | 4 constraints, slack 12.835/12.777/12.704/12.805 ns |
| DRC | 8 warnings, 0 errors/critical warnings |
| Bitstream | PASS; bitgen DRC 0 errors, 4 warnings, 0 critical warnings |
| XSA | PASS; embedded bit SHA matches standalone; routed DCP preserved |
| Compatibility | PASS for reuse of verified existing ELF files: 6 psu_init files identical, HWH differences only timestamps, clock-port order and new constant ports/module; Vitis platform XSA matches Nov24 |
| PHY audit | PASS source/library/app hashes, four MMD registers, MDC_DIV_224, actual compiled lwipopts.h auto-detect=1, valid Ninja dependencies; messages linked in both library/app |
| Bootgen | PASS; 3 images/partitions, A53 FSBL, PL bit, A53 app, original inputs preserved |
| SD update and hardware | PENDING: latest BOOT.BIN not yet verified on SD/board; no physical Ethernet/MDIO/ADC/DAC/HPU/pin waveform claim |

Resources: 34,219/117,120 LUTs (29.22%), 43,887/234,240 registers (18.74%), 7,937/14,640 CLBs (54.21%), 3,624 control sets. No internal unconstrained endpoints; 19 inputs and 48 outputs lack complete external delay definitions (42 high-severity output gaps, 2 false-path and 4 clock-output cases). A positive static timing report is not complete external I/O timing signoff.

Remaining DRC warnings: MIG-69 DDR4 reset I/O standard, PDCN-1569 LUT equation (4), REQP-1935 BRAM collision advisory (2), RTSTAT-10 no routable loads. Sixteen implementation critical warnings originate from scoped HPU FIFO XDCs for absent variant modules; active Zynq UltraScale+ HPU RX/TX FIFO constraints were read. Do not suppress warnings solely to obtain a clean report. Check DDR4 voltage compatibility, actual FIFO/CDC behavior and external timing in future qualification.

## Artifact manifest

All hashes are SHA-256, reported by local verification. Latest files are **not uploaded binary files in this branch**.

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| Mercury_XU5_wrapper.bit | 7797867 | 543CBF4EECEDB9F11C17FCDA755455D3540AB4869916E89329C6E5AEDDE87A7D |
| Mercury_XU5_timestamp_v3_const_pins.xsa | 2525763 | CC6290EE8C8C3D32A541195FBDB241FAB20BBD80BECE291709C531AE20F23208 |
| fsbl.elf | not remeasured | 83382B10FFD4769E97A090C44AAF3E651D17F754FE38AF47E760A82A696BD266 |
| lwip_echo_server.elf | 1002960 | 2434BE850863FEA8E93834E3FB248AB098F9C8BAC783162A4FF760C30C2D9051 |
| liblwip220.a | not remeasured | 182500EBAF87B200F57EB1B8CBF14A30107713F70595317E2881A440272034F3 |
| BOOT.BIN | 8096720 | D995DC34C3BEE532BA69987549D999A0B0BB501B33B26A98530557F67413A89D |

Local Windows paths (examples, not repository paths):
- Vivado project: C:/v3l3/XU5_TIMESTAMP_V3_BD_CHECK.xpr
- Routed DCP: C:/v3l3/XU5_TIMESTAMP_V3_BD_CHECK.runs/impl_1/Mercury_XU5_wrapper_routed.dcp
- Reports: C:/v3l3/Final_Validation_20261203_063806
- Export: C:/FPGA/Exports/TIMESTAMP_V3_CONST_PINS_FINAL_20261203_065053
- XSA comparison: C:/FPGA/Exports/XSA_Compatibility_20261203_072851
- Boot image and three source inputs: C:/FPGA/Exports/BOOT_TIMESTAMP_V3_CONST_PINS_PHY_FIXED_20261203_073359/BOOT.BIN
- Vitis workspace: C:/v3vitis. Platform exports the prior XSA hash 31D1B52586F0A180CF03C217E961510957F133F61BF64E7C5E7D56BF46BC16BD; its six PS init files and all existing HWH hardware semantics match the new export. New three external constant ports do not require a PS driver.

Boot header: FSBL executes/loads at 0xFFFC0000 (a53-0, AArch64 EL3); PL partition destination PL; application entry/load 0x00000000 (a53-0). Three images, each one partition, no authentication/encryption or explicit PMUFW. This is the established three-partition format, not a claim that PMUFW is unnecessary for every ZynqMP design.

## Project evolution

This timeline summarizes the accessible project history and checked-in historical snapshots; it is not a verbatim transcript or an exhaustive audit of inaccessible early conversations.

| Phase | Work and rationale |
|---|---|
| Reference design bring-up | Mercury XU5 + PE1, AMD tools 2025.1, board constraints and PS GEM0 lwIP UDP Ethernet. Establish command and telemetry DMA paths instead of routing real-time data through UART. |
| Peripheral command architecture | V1 byte packet router, DMA width conversion and FIFO, separate source IDs for Spike, four DACs, four ADCs, later HPU. Keep UDP payload and peripheral logic decoupled. |
| DAC integration | Four independent DAC8568A SPI instances, eight waveform channels per device, parser/memory/scheduler/frame builder/init controller/SPI master. External reference configuration, arm/start/stop and shared LDAC batching. |
| ADC integration | Four AD7266 interfaces, simultaneous DOUTA/B, pair selection and six-byte channel/value telemetry. ADC3 sine LUT model for early debugging; physical ADC3 connected in current V3. |
| HPU integration | Pinned HPU Core, source 09 register bridge, AUX 9-bit PAER receive, typed event/response adapter with event FIFO and response priority. Host register controls and event plots/export. |
| SpikeUlike expansion | Earlier 1024-bit example replaced by 3371-bit chain, TC V2 length-minus-one for 422 bytes, 8 marker bits and Q readback, 3379 clocks. Updated physical pin assignments after disabling unused GEM1/IIC1 EMIO. |
| Telemetry timing | 16-bit legacy time to 32-bit 1 us V3; retained historical timer entity name. Decoder compatibility with old TM; no artificial time interpolation for V3. |
| Host GUI | Python/Tkinter plotting and HPU controls followed by C++17/Qt6 native network worker, bounded capture rings, min/max envelopes, and protocol unit tests. Windows GUI built using Qt6/MinGW; portable executable previously published. The external collaborator hardware-api GUI build is separate. |
| 2026-11-14/16 | UART output suppressed by standalone_stdout=None plus existing BSP outbyte no-op in app and FSBL. Published V3 test boot and current Vitis/BD sources; older boot kept intact. |
| 2026-11-24/25 | Source-first portable Vivado scripts; resolve missing module reference errors by loading 16 VHDL sources before BD creation; pin Enclustra and HPU revisions; add board safety and cleaned ADC XDC. Fresh project + full bit/XSA/ELF/boot build completed locally. Windows Ethernet network setup guide. Runtime not proven by build. |
| 2026-11-30 | Hardware API TC echoed but no spike observed: echo precedes DMA and is not programming acknowledgement. ENABLE held high, initial 1 ms active-high latch version implemented and simulated; scope setup adjusted. Commit 4112735f87283080141fac0fecfd8f30bcbdac20. |
| 2026-12-01 | Ethernet did not work after rebuilt boot. Audit found stock lwIP 2025.1 driver lacked KSZ9031 handling. Added XU5-specific PHY skew code based on Enclustra, rebuilt library/FSBL/application, verified linked diagnostics and no-op app outbyte. Generated candidate boot, copied to SD; actual Ethernet recovery not confirmed. |
| 2026-12-02 | Inverted LATCH to normally high / low 1 ms, updated testbench, PASS behavioral test. Commit 7b3f5aab512364cba5cc4ca2f76a89cbf37ca800. Added AF10/AG10/W10 permanently high (BD xlconstant and XDC), commit 3985082ef63e1cb5fd448845f54581374806ccff. |
| 2026-12-02/03 | Rebuilt v3l3, diagnosed OOC synthesis failures and low disk, retried sequentially, successful implementation and routed pin/timing checks. Generated bit/XSA, verified software compatibility and Ethernet PHY source/dependencies, generated latest BOOT.BIN. |
| This documentation update | Adds actual hash-verified PHY patch and installer instructions, current architecture/protocol/pin/module guide, build provenance and runtime checklist. No RTL change from December hardware baseline. No new hardware run or binary upload. |

### Prior image provenance (do not confuse with latest)
- Original published November V3 test: [BOOT.BIN](../Boot/TIMESTAMP_V3_UART_OFF_20261114/BOOT.BIN), SHA B4AAB46FD459E4A9FB3A96BE7F6241C44B65090F999963F7367645BAF20C28CF. Original was reported working for Ethernet before later rebuild; preserve a verified copy.
- Earlier October golden SHA F7F923C492189299F45C1EDEDD88A4F769400B870209B16526C6765FCB7210AB. Never overwrite.
- Nov24 rebuilt candidate SHA 9ED799F5C6F59B1CA12D45F0DC261D331A94B84EE96614942E9D23298D681C16; not hardware-qualified.
- Nov30 active-high latch candidate SHA 4BD360123948CE6138C5313652F3106474242CA72DB4B68B77B2980CF390FD41; Ethernet failure reported.
- Dec1 active-high PHY-corrected candidate SHA 1A1C7F2C550A116D37C6287AF8D362B35A25E2CB1F06E13C7EE4D9196E597348; hardware test pending.
- Latest Dec3 active-low + constant pins + PHY-fixed candidate SHA D995DC34C3BEE532BA69987549D999A0B0BB501B33B26A98530557F67413A89D.

## Hardware acceptance checklist (not yet executed for latest image)

1. Verify SD label/drive and hash; backup previous BOOT.BIN to distinct directory and verify backup; copy latest and hash again, safely eject. Switch board power OFF before SD insertion; use established SD boot settings.
2. Check actual board supply, I/O bank voltage and external connector mapping; ensure attached circuit accepts 1.8 V logic and constant enables before energizing. Check link LED, Windows adapter status, IP 192.168.1.10/24 (no direct-link gateway required), board 192.168.1.50:5001, ARP and ping (ICMP support not guaranteed); then send a harmless valid UDP operation/read and verify actual telemetry. Do not infer success solely from ping or echoed TC.
3. If link/UDP fails, restore original known-working V3 backed-up image and power cycle with same PC/cable/port; compare, then inspect runtime PHY MMD registers and negotiated speed using a controlled diagnostic build or JTAG. UART-off suppresses strings, so compiled markers do not prove execution. Do not blindly apply PL timing or both different FSBL/lwIP skew examples.
4. With scope ground connected to board ground and correct probe attenuation, measure post-config ENABLE, AF10, AG10, W10 near 1.8 V; ensure no contention. Trigger on LATCH falling edge (~0.9 V), single capture around 1 ms/div, sufficient pretrigger for ~3.379 ms shift, verify 1 ms low, idle HIGH and CLK idle during pulse. At faster scale check 1 MHz and 3379 rising edges if equipment supports counting. Check programmer status/Q marker and repeat commands.
5. Verify DAC output levels and frequency on oscilloscope, load/start/stop all four paths without overstressing hardware; ADC pair/sample values and timestamp continuity with known stimulus; HPU readbacks after config, PAER event address/handshake and telemetry. Test simultaneous streams, packet loss and long-running wrap. Measure throughput before claiming real-time performance.
6. Record exact image hash, board revision, instruments, outcomes and any failure; keep PR draft until owner approves merge. 
