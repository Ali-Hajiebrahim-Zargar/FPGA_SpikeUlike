# Modified hardware — Phase 1 build record (2026-12-10)

This branch is based on the tested Phase 1 source commit `b1f3a891c2af1f244490c1e88b65c441653a07b6`. The following results were reported by the developer from the actual Windows Vivado/Vitis 2025.1 builds; generated files are local, not included in this branch. Comment/documentation and reproduction-script changes in this branch do not change the tested RTL or application C executable logic. The new helper scripts themselves have not been executed on the developer's machine. No physical board acceptance is claimed.

## Scope
- 3371 chip bits, 422-byte exact payload, 3379 serial clocks at default 1 MHz, C5 marker LSB-first; LATCH idle high, low for 1 ms. Invalid lengths are rejected. A marker mismatch still pulses LATCH but does not activate bias.
- W10 power_up_bias_gen starts low after PL configuration, rises after the first complete latch with valid marker, remains high through subsequent attempts and AXI reset until reconfiguration/power cycle. This success-only activation is the implemented policy, not proof of ASIC latch polarity or initial board electrical level.
- AF10 en_aer, AG10 en_taxel and Y9 SPIKE_CHIP_ENABLE high. AH13 now input debug 9 rather than external reset output (owner confirmed PCB use; internal reset preserved).
- 19 synchronized digital inputs and 32 DAC scheduler activity bits via Ethernet HPU source 09. C0 debug, C4 DAC activity, C8 programmer status, CC completed latches, D0 signature 534D0001. No UART debug-signal telemetry; no edge capture or analog measurement. See [register map](phase1-asic-monitor-20261206.md).
- HPU reset RX_CNFG 0x48=0x140A0203, active-high REQ/ACK, full WSTRB 0x0F when written by GUI. Preserve other HPU defaults. Physical polarity needs checking. HPU pinned c4599a5f6c438788329e034e389e806f71ab9554 with separate worktree patch; Enclustra pinned e0be68be701cb4f48b0fc043bb6f7fcc881499e3.
- GEM0 KSZ9031 PHY address 3, RGMII skew patch unchanged; lwIP220 raw API, static IPv4 192.168.1.50, UDP 5001.
- UART0 standard output suppressed through existing BSP outbyte implementation in both domains. STDIN/STDOUT remain mapped to 0xff000000; hardware UART0 is not disabled. Application outbyte disassembles to ret only. FSBL built with LTO and has no separate outbyte symbol; physical silence and other direct UART paths remain unverified. Debug printf formatting can still consume CPU time.
- Long arbitrary/DDR waveform playback is not implemented.

## Build evidence (developer-reported)
| Gate | Result |
|---|---|
| Router, programmer, HPU bridge XSIM | All three pass markers observed in manual runs (forward-slash Tcl paths); automated wrapper not yet rerun |
| Vivado synthesis and routed implementation | Completed; routed WNS +0.510 ns, WHS +0.011 ns, WPWS +0.039 ns (previously reported review); zero failing endpoints |
| Route / DRC / CDC | 77,658 fully routed nets, no black boxes, DRC 0 errors / 8 warnings, 19 two-flop debug paths audited; missing external I/O delays remain |
| Implementation warnings | 16 missing-module constraint warnings for apparently unused HPU FIFO variants; review active constraints; not a blanket waiver |
| Bitstream / XSA | Exported; embedded bit SHA matches standalone |
| PHY source / lwIP archive | Exact hashes retained after UART rebuild |
| Platform / app rebuild December 10 | Both result 0; FSBL and application rebuilt; application two unused-parameter warnings, FSBL macro redefinition/LTO warnings |
| Bootgen | Generation and header read successful, three partitions: A53-0 FSBL, PL bitstream, A53-0 EL3 application; PMUFW length zero as in previous image |
| Physical board acceptance | Pending |

## Latest local artifacts
| Artifact | SHA256 |
|---|---|
| Mercury_XU5_wrapper.bit | 1136D26F83843301163FEBED82D8BB6173BFA5B55E5431D095D7686740F9DA9F |
| Mercury_XU5_Phase1.xsa | D72A8D8B8290B9F6A5A4EB89D594CB851B722D86773C429579C79010C27E8524 |
| Patched xemacpsif_physpeed.c | 8258C184250C98F576E69EEA9148F89DD34B356BF48A8C3E097266716CD32648 |
| liblwip220.a | 8051855F56887B659BB39BECEAD71F4348556FEAC66644DD66637E08285BB8F7 |
| fsbl.elf (UART-off) | 148C6D950AB94EF348A0B78CA351DD7D986F86B7E25AD040A95DD0A6E3FDFB3E |
| lwip_echo_server.elf (UART-off) | DF8C7AE10282EE8CCE925A27EE97990750B1148E6E506FE89B590C974440E6C0 |
| BOOT.BIN (UART-off) | 88EC9D9CA9569A371AF3CF082CBFF8D8F2589B620ED6AD862D539264B497E5A9 |

BOOT.BIN: 8,096,720 bytes, `C:/FPGA/Exports/BOOT_PHASE1_UART_OFF_20261210_173616/BOOT.BIN`. Hardware project `C:/v3p1_build01/XU5_TIMESTAMP_V3_BD_CHECK.xpr`, XSA `C:/v3p1_build01/Mercury_XU5_Phase1.xsa`, Vitis workspace `C:/v3p1vitis`. Previous December 7 boot D5EE59730E0B6F2815CB06BFCBA775F80DB86ADFE863C347F434BBF622C030B6 had active application UART and is superseded, not overwritten. These hashes identify actual historical local builds, not a promise of bit-for-bit reproducibility on another machine.

## GUI handoff
Collaborator repository alfadi01/FPGA_SpikeUlike, platform-independent monitor commit 2bed30eed404352908cacf98210529c0b6ccf54c, Windows build commit 9a4a788ceecc5f413eeb411e40d9543fdc6b45c7. Windows build 12/12 CTest passed; GUI EXE SHA256 8DE73C30DD57B8626ADBBAFBD64B129319983D6719504CBF79D6036377992259. Linux integration pending. Latest collaborator feature/hardware-api at 217a17fd7ef9af20ea5e1daf935514fad4ad0bcc still uses old PAER 0x02000100 in automatic preset; update preset and preserve readback/recovery after confirming polarity. Do not copy old binaries from this repository's dist or Boot directories as current.
