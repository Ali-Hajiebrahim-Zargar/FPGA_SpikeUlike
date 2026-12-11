# Mercury XU5 / PE1 — Timestamp V3 system architecture

> **Historical December 3 baseline only.** For modified-hardware use [Phase 1 guide](phase1-asic-monitor-20261206.md) and [December 10 validation](2026-12-10-modified-hardware-validation.md). W10 is no longer constant high; AH13 is now debug input, PAER reset is 0x140A0203, and a fresh Vitis BSP is required with both patches.

**Design baseline:** [3985082](https://github.com/Ali-Hajiebrahim-Zargar/FPGA_SpikeUlike/commit/3985082ef63e1cb5fd448845f54581374806ccff), built on Windows with Vivado/Vitis/Bootgen 2025.1, December 3, 2026. Target ME-XU5-5EV-2I-D12E, xczu5ev-sfvc784-2-i, Mercury+ PE1 carrier. The December image is a **build-validated hardware-test candidate**, not a hardware-certified release. See [validation and history](2026-12-03-build-validation.md) and [rebuild guide](v3-rebuild.md).

## 1. End-to-end architecture

```mermaid
flowchart LR
 PC["PC: Qt6 / Python / hardware API client"] <-->|"UDP 5001"| PHY["KSZ9031RNX PHY, MDIO 3"]
 PHY <-->|"RGMII via PS MIO"| PS["A53 standalone lwIP / GEM0"]
 PS <-->|"Buffers"| DDR["PS DDR"]
 DDR -->|MM2S| CMD["Command AXI DMA"]
 CMD --> W["32 to 8-bit converter"]
 W --> F["AXIS FIFO, 1024 entries"]
 F --> R["Command packet router"]
 R -->|00| S["SpikeUlike programmer"]
 R -->|01-04| DAC["4 DAC8568 drivers"]
 R -->|05-08| ADC["4 AD7266 drivers"]
 R -->|09| B["HPU AXI-Lite bridge"]
 B <-->|"Register transactions"| H["HPU Core 4.0"]
 S --> CHIP["SpikeUlike shift chain"]
 DAC --> D["4 physical DACs"]
 A["4 physical ADCs"] --> ADC
 PAER["Auxiliary PAER"] --> H
 H -->|32-bit events| T["HPU telemetry adapter"]
 B -->|Typed responses| T
 ADC --> M["Telemetry data manager"]
 T --> M
 TIM["32-bit 1 us timer"] --> M
 M -->|8-bit AXIS| RX["Telemetry AXI DMA S2MM"]
 RX --> DDR
 C["Constant logic 1"] --> EN["en_aer / en_taxel / power_up_bias_gen"]
```

The design is command/telemetry (TC/TM), not a direct TCP-controlled FPGA. PS runs the network stack, validates incoming UDP command lengths, linearizes chained pbufs into a DMA buffer, echoes valid packets and submits the **complete** command to PL. PL routes the payload. On the return path the manager adds timestamp/source/length and sends one TLAST-terminated frame to the telemetry DMA; the firmware forwards it to the most recent UDP sender. An echoed TC is a transport acknowledgement, not proof of DMA success, SPI completion, analog voltage, marker readback or an HPU register operation. Use only one active UDP client during a test.

PS GEM0 uses MIO 26–37, MDIO/MDC MIO 76–77 and 125 MHz GEM reference clock. GEM1 is disabled. A legacy GMII clock wizard and ETH clock/reset ports remain in the BD, but the live PS Ethernet path is not a PL GMII-to-RGMII converter. See [PHY configuration](../Vitis/timestamp_v3_uart_off/phy/README.md).

## 2. Clock, reset, buses and addresses

Custom logic, AXI DMA, command FIFO, HPU core/AXIS and both SmartConnect fabrics use PS pl_clk0 at 100 MHz. The PS reset controller produces peripheral_aresetn for active-low AXI resets and peripheral_reset for ADCs, timer and TM manager. Separate DDR4 reset/controller and clocking remain from the reference design; the PL DDR4 path is distinct from PS DDR buffers used by both DMAs. pl_clk1 feeds the legacy Ethernet clock wizard. Do not equate GEM0's 125 MHz reference clock with the 100 MHz PL domain or actual MDC frequency.

| PS address | Block | Address window |
|---|---|---|
| 0x80000000 | AXI GPIO LED | 64 KiB |
| 0x80010000 | System Management Wizard | 64 KiB |
| 0x80020000 | Command DMA AXI-Lite | 64 KiB |
| 0x80030000 | Spike programmer AXI-Lite | 64 KiB |
| 0x80040000 | Telemetry DMA AXI-Lite | 64 KiB |
| 0x000400000000 | PL DDR4 controller | 1 GiB |

PS M_AXI_HPM0_LPD -> smartconnect_00 -> five AXI-Lite peripherals. PS M_AXI_HPM0_FPD -> axi_interconnect_0 -> PL DDR4. Both DMA data masters -> cmd_smartconnect_data -> PS S_AXI_HPC0_FPD. DMA low-DDR mapping: base 0, range 0x80000000; command MM2S additionally has the mapped QSPI region 0xC0000000 / 0x20000000. Both DMAs use simple mode (scatter/gather disabled). Command MM2S is 32-bit, width conversion/FIFO/router use bytes, TM S2MM is 8-bit with TKEEP=1. The HPU bridge has its **own** 0x00000000–0x000000FF AXI address space; HPU registers are not the PS Spike programmer address window. DMA interrupt wiring and management interrupts are defined in the BD; consult that source for exact interrupt routing.

**Canonical connection source:** [Mercury_XU5.tcl](../Vivado/current_timestamp_v3/block_designs/Mercury_XU5.tcl). The three subordinate BD exports bd_3ad7, bd_c60d and bd_8825 describe generated SmartConnect and DDR4 MicroBlaze-related subsystems. They are retained for review, not separate top-level designs.

## 3. Complete custom RTL inventory

All 16 files are in [current_timestamp_v3/src](../Vivado/current_timestamp_v3/src/). The rebuild imports these sources before recreating module references. Nine distinct active module-reference entities are resolved in BD preflight (some have multiple instances); DAC submodules are hierarchical, not independent BD endpoints.

| RTL file | Active role / hierarchy |
|---|---|
| axis_cmd_packet_router.vhd | Byte-stream V1/V2 TC decoder and demultiplexer; strips outer header, routes payload, honors target backpressure, reports bad/short/invalid/extra bytes |
| axis_spike_programmer.vhd | Serial programmer, payload storage, AXI-Lite control/status, marker insertion/readback, 1 MHz shift clock, active-low 1 ms LATCH |
| ad7266_axis_driver.vhd | Four instances; select enabled ADC channel pairs, CS/SCLK/address, capture simultaneous DOUTA/DOUTB and emit 6-byte payload |
| axis_dac8568_waveform_driver.vhd | Four physical DAC controller instances; combines parser, memory, scheduler, init, frame builder, SPI master |
| axis_dac8568_packet_parser.vhd | Validates channel/flags/period/sample payloads and issues load/start/stop events |
| dac8568_waveform_memory.vhd | 8 x 128 x 16-bit waveform RAM per DAC, synchronous one-cycle read; valid descriptors external to RAM |
| dac8568_channel_scheduler.vhd | Per-channel run state, sample timing, repeat, pointer, due-channel batching, shared SPI and LDAC update; stop drives zero |
| dac8568_frame_builder.vhd | 32-bit serial word: zero prefix, control nibble, address nibble, 16-bit data, feature nibble |
| dac8568_init_controller.vhd | Waits 100 us at default clock, reset, internal reference off, power up eight channels, zero CLR code, zero/update all |
| dac8568_spi_master.vhd | Default 25 MHz SCLK, idle high; 32 falling-edge samples MSB-first; SYNC_N low during frame and minimum high gap |
| fpga_timestamp_timer_16.vhd | Historical entity name, now 32-bit counter; 100-cycle divider at 100 MHz gives 1 us |
| axis_telemetry_data_manager.vhd | Per-source payload buffering, round-robin whole-frame arbitration, timestamp, global sequence, V3 framing and DMA backpressure |
| axis_hpu_control_bridge.vhd | Converts byte commands to HPU AXI-Lite read/write, returns typed responses and protocol errors |
| axis_hpu_telemetry_adapter.vhd | 4096-event FIFO by default; converts 32-bit HPU beats to typed event frames, prioritizes register responses between complete events |
| ad7266_spi_sine_model.vhd | Historical simulation/test model, 64-entry 12-bit sine LUT; **not connected in current V3 BD** (ADC3 is physical) |
| Mercury_XU5_PE1.vhd | Retained Enclustra/reference top source; current synthesis top is generated Mercury_XU5_wrapper, not this legacy top |

Additional IP: zynq_ultra_ps_e (A53/PS peripherals), DDR4 MIG including calibration MicroBlaze, AXI interconnect, two SmartConnects, AXI GPIO, system management wizard, clock wizard, two proc_sys_reset blocks, two AXI DMAs, width converter, command FIFO, IRQ concat, HPU Core external IP, and xlconstant utility blocks. The latter supply unused HPU command input zeroes, disabled DAC TM inputs, timer enable, TKEEP and new external enables. HPU TX/event injection is deliberately disabled in this BD.

## 4. Wire protocol

All byte diagrams below use hex, multi-byte integers big-endian unless noted.

| Type | Header / length |
|---|---|
| TC V1 | 01 SEQ SOURCE (N-1) DATA; N=1..256 |
| TC V2 | 02 SEQ 00 LEN_HI LEN_LO DATA; encoded 16-bit N-1; firmware/GUI extended Spike payload 257..422 |
| TM V3 | 03 SEQ T31:24 T23:16 T15:8 T7:0 SOURCE (N-1) DATA; 8-byte header |
| Legacy TM V1 (receiver compatibility) | 01 SEQ T15:8 T7:0 SOURCE (N-1) DATA; 6-byte header, 1 ms tick |

Source IDs: 00 SpikeUlike; 01–04 DAC1–4; 05–08 ADC1–4; 09 HPU. Current telemetry manager has 9 slots (DAC, ADC, HPU); DAC slots are tied invalid in the BD, so no DAC response stream is implemented. No programmer status TM path is wired. The nominal manager maximum is 256 payload bytes, but the PS TM receive buffer is **64 bytes** including header; current ADC/HPU frames fit, do not introduce larger TM without revisiting firmware/DMA and clients. TC buffer maximum 427 bytes. V3 sequence wraps modulo 256 and is shared across sources; a per-source sequence skip is not necessarily a dropped packet.

### 4.1 SpikeUlike

Default 3371 chip bits = ceil(3371/8) = 422 payload bytes. Exact command: `02 SEQ 00 01 A5 <422 bytes>`. Do not send C5 as part of the payload: HDL prepends its own marker, sends marker and payload LSB-first within bytes, discards the five padding bits in the last byte, and shifts 3379 clocks total at default 1 MHz (100 MHz / (2 x 50)). Q is sampled for the returned marker; matching C5 means shift-chain readback success, not proof that analog biases or spikes are correct.

ENABLE is constant high. LATCH stays high during idle/shift, goes low for 100,000 PL clock cycles (1 ms) following the shift/check phase, then returns high. CLK and DATA idle low; no serial clocks during the latch pulse. Marker mismatch still results in a latch pulse, overflow is rejected; reset/abort may interrupt a pulse. This is post-configuration behavior, not a guarantee of I/O levels during power-up or FPGA configuration.

| Offset from 0x80030000 | Register |
|---|---|
| 0x00 | CONTROL: bit0 enable, bit1 clear status, bit2 abort |
| 0x04 | STATUS: bits 0 busy, 1 done, 2 success, 3 error, 4 overflow, 5 readback valid |
| 0x08 | SERIAL_DIV_HALF (default 50) |
| 0x0C | CHIP_BITS (3371 = 0xD2B) |
| 0x10 | MARKER_BYTE (0xC5) |
| 0x14 | READBACK_BYTE |
| 0x18 | PAYLOAD_BYTES (422 = 0x1A6) |
| 0x1C | TOTAL_SHIFT_BITS (3379 = 0xD33) |

Normal completed marker success expected status 0x26; marker failure expected 0x2A. Read via an appropriate PS/JTAG diagnostic, not HPU register commands. Existing UDP echo does not expose these values.

### 4.2 DAC8568 waveform generation

Each of four DAC8568A devices has 8 channels, independent SPI interface and waveform store. RTL assumptions: AVDD=3.3 V, external reference=1.8 V, internal reference disabled; verify actual board supplies/reference and DAC variant. One DAC's channels share a serial bus, so aggregate update bandwidth limits the requested rates.

| Payload command | Meaning |
|---|---|
| 00..07 FLAGS PERIOD[31:0] S0[15:0] ... | Load A..H, 1..125 samples, 32-bit nonzero period in 10 ns clock ticks |
| 08..0F | Stop A..H and zero |
| 10 MASK | Start selected valid/armed channels, bit0=A ... bit7=H |
| 11 MASK | Stop selected channels and zero |

FLAGS bit0 auto-start, bit1 arm-only, bit2 reset phase; bits7..3 reserved, do not set auto-start and arm-only together. Maximum load payload is 6+2*125=256 bytes. Parser invalidates/stops old channel on load begin and commits valid descriptor only after complete valid frame. Memory capacity 128 words/channel; max command 125. The scheduler writes input registers (control 0), pulses LDAC_N to synchronize channels due in a batch; LDAC low default 10 clock cycles, SYNC high minimum 8 cycles. SPI frame control/address/data as defined above. Init commands 07000000, 08000000, 040000FF, 05000000, 03F00000. GUI generates sine/cosine/pulse/triangle sample codes; voltage scaling and timing must be measured, not inferred from GUI FPS.

### 4.3 AD7266 acquisition

Four physical ADCs each expose six simultaneous channel pairs (12 channel labels). Command payload first byte is enable mask, bits 7..2 select pair 0..5, bits1..0 ignored; 0 stops acquisition. Pair i returns A channel i+1 and B channel i+7. E.g. `01 SEQ 05 00 80` enables first pair of ADC1. Default SPI half divider 4 (nominal 12.5 MHz SCLK), acquisition wait 16 PL cycles, 16 shifted bits per output, samples extracted as 12-bit code. Six-byte payload: CH_A, 0:sample_A[11:8], sample_A[7:0], CH_B, 0:sample_B[11:8], sample_B[7:0]; V3 total 14 bytes. Conversion time, active pair count, and backpressure determine actual per-channel sample rate. The two samples in a frame share a timestamp; no synthetic sub-microsecond times.

The earlier ADC3 model used 64 LUT samples, pair offset 3, DOUTB offset 16 (90 degrees). This remains useful for legacy simulation/GUI overlay, not proof of physical ADC behavior in the current BD. GUI supports 2.5 V default VREF and range scaling; use actual ADC mode/reference.

### 4.4 HPU Core and Auxiliary PAER

Pinned external IP IIT:IIT_lib:HPU_Core:4.0. Nine address bits (512 event addresses), active-low REQ/ACK assumptions, OnlyEventsRx=1. No PC event injection; bridge register access and event reception only. Apply project configuration in this order: RX_CNFG 0x48=0x02000100, AUX_CTRL 0x60=0x00000002, CTRL 0x00=0x00002002. Read back before collecting. Common poll offsets: 00,18,40,48,50,5C,60,A4,A8; last two are TLAST/TDATA counters. Consult HPU_Core for full register semantics.

| HPU source 09 payload | Format |
|---|---|
| Write | 01 ADDR WSTRB RESERVED DATA[31:0] (8 bytes) |
| Read | 02 ADDR (2 bytes) |
| Write response | 81 ADDR BRESP RESERVED (4 bytes) |
| Read response | 82 ADDR RRESP RESERVED DATA[31:0] (8 bytes) |
| Bridge error | E0 ERR ADDR RESERVED (4 bytes), 01 unknown command, 02 length, 03 TKEEP/overflow |
| Event | 40 EVENT[31:0] (5 bytes), one event per frame, V3 total 13 bytes |

AXI response codes are not the same as echo ACK. Adapter accepts each 32-bit HPU beat as one event and ignores input TLAST deliberately; FIFO full backpressures HPU. Event address extraction in GUI uses low 9 bits. The event FIFO is finite; end-to-end throughput/loss requires measurement.

### 4.5 Timestamp and telemetry

Timer increments every 100 cycles (1 us); wraps after 2^32 us = 4294.967296 seconds (~71.58 min). Manager stores TIME_I when a packet completes at the source buffer, not necessarily ADC sample aperture or PAER request edge. It arbitrates complete packets round-robin, transmits one header and payload at a time, obeys downstream ready and preserves frames. Host unwraps 32-bit time with reset/wrap awareness; use measured timing, not fabricated sample interpolation. Older 16-bit TM is kept in decoders for compatibility only.

## 5. Physical interface pin map

Package-ball names, **not PE1 connector pin numbers**. Check schematic/connector and voltage domains before connecting probes or external hardware. Canonical XDC files are linked below; routed verification covered the eight programmer/new-enable ports (not a physical voltage measurement). LVCMOS18 is the intended I/O standard; DAC standards are applied by the combined board/override/DAC XDCs.

| Spike / enable signal | Package pin | Direction / behavior |
|---|---|---|
| SPIKE_CHIP_CLK | AA11 | output 1 MHz during shift |
| SPIKE_CHIP_DATA | AD12 | output serial data |
| SPIKE_CHIP_LATCH | AC12 | output idle HIGH / LOW 1 ms |
| SPIKE_CHIP_ENABLE | Y9 | output HIGH |
| SPIKE_CHIP_Q | L7 | input |
| SPIKE_SUCCESS_LED | P9 | output status |
| en_aer | AF10 | output HIGH |
| en_taxel | AG10 | output HIGH |
| power_up_bias_gen | W10 | output HIGH |

Three enables are independent of programmer state/reset via xlconstant spike_en_const (CONST_VAL=1, CONST_WIDTH=1), fan-out to three external ports. Enclustra reference design maps AF10/AG10/W10 to IOB_D11_N/IOB_D8_P/IOB_D4_P. They were checked for existing assignments before addition. Routed netlist confirmed OBUF input from VCC for each and separate VCC for SPIKE_CHIP_ENABLE.

| ADC | CS | SCLK | DOUTA | DOUTB | A[0] | A[1] | A[2] |
|---|---|---|---|---|---|---|---|
| ADC1 | C6 | B6 | D7 | D6 | H1 | J1 | J4 |
| ADC2 | A7 | A6 | C9 | B9 | D5 | E5 | J2 |
| ADC3 | G8 | J7 | R6 | T6 | P6 | P7 | H7 |
| ADC4 | N6 | M6 | L5 | N7 | C2 | C3 | L3 |

| DAC | SYNC_N | SCLK | DIN | LDAC_N | CLR_N |
|---|---|---|---|---|---|
| DAC1 | F5 | G5 | A3 | B3 | A5 |
| DAC2 | B5 | B8 | C8 | E8 | F8 |
| DAC3 | F6 | G6 | K1 | L1 | H3 |
| DAC4 | H4 | H8 | H9 | L8 | M8 |

HPU AUX ADDR[0..8]: B1,C1,A1,A2,A4,B4,A8,A9,D9; REQ E9 input; ACK F7 output (DRIVE 8, SLEW SLOW). All PAER pins LVCMOS18.

Canonical constraints: [Spike](../Vivado/current_timestamp_v3/constraints/spike_programmer_pins.xdc), [ADC](../Vivado/current_timestamp_v3/constraints/ad7266_adc_pins.xdc), [DAC](../Vivado/current_timestamp_v3/constraints/dac8568_pins.xdc), [HPU](../Vivado/current_timestamp_v3/constraints/hpu_aux_paer.xdc), [bank override](../Vivado/current_timestamp_v3/constraints/bank66_lvcmos18_override.xdc), [board ports](../Vivado/current_timestamp_v3/constraints/board_fixed_current_ports.xdc), [DDR4](../Vivado/current_timestamp_v3/constraints/ddr4_pl_fixed_pins.xdc). The rebuild derives a cleaned ADC constraint copy and board-safety constraints; do not activate legacy board/PL GMII constraints indiscriminately.

## 6. Host and firmware modules

Current firmware is [Vitis/timestamp_v3_uart_off/lwip_echo_server/src](../Vitis/timestamp_v3_uart_off/lwip_echo_server/src/), not the legacy Vitis application. main.c initializes platform, static IP and lwIP netif; echo.c handles UDP, TC validation, DMA and telemetry forwarding; platform*.c handles processor/platform and timer/interrupt support; CMakeLists.txt, UserConfig.cmake and lscript.ld define build/linking. The retained example I2C/SFP/PHY reset/clock sources are not evidence that these other board paths are used. The current PHY implementation is a BSP driver patch, applied after BSP generation. UART-off is a generated-BSP change in both domains, not removal of all diagnostic strings.

Native [Qt6 GUI](../GUI/cpp_qt6_realtime_v1/) separates network worker and UI rendering; protocol.hpp encodes TC and decodes TM, capture.hpp holds samples/events/time and rings, hpu_regs.hpp maps registers, main.cpp implements UI. Per-channel ring up to 250,000 values, min/max envelopes for full history, raw recent samples, HPU rate bins, 50 ms target UI refresh, exports and diagnostics. Native C++ is not a lossless capture guarantee. Python GUI remains historical/alternative. Collaborator's hardware API branch is external and not merged here: https://github.com/alfadi01/FPGA_SpikeUlike/tree/feature/hardware-api. Use the actual API version and test its V2 packet against this firmware. Do not assume its executable belongs to this branch.

## 7. Source authority and limitations

Use the current BD/RTL, the pinned vendor and HPU repositories, and this December validation record ahead of older October/November examples. The legacy 1024-bit programmer, old package assignments, falling-ENABLE trigger, 16-bit timestamp and ADC3 internal sine wiring are not the latest design. Physical board/voltage, external timing, network link/UDP, ADC/DAC analog outputs, HPU event rate and real shift-chain result still require test. Full release binaries remain on the development PC until intentionally staged and license-reviewed.
