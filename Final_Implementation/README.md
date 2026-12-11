# Final Implementation - Phase 1 UART OFF

Build date: December 10, 2026

## Hardware

- Enclustra Mercury XU5 / Mercury+ PE1
- AMD Vivado and Vitis 2025.1
- FPGA part: xczu5ev-sfvc784-2-i

## Implemented functionality

- 3371-bit ASIC programming
- 1 MHz serial programming clock
- 1 ms active-low LATCH pulse
- Marker-qualified sticky bias power activation
- Monitoring of 19 ASIC digital debug signals
- Monitoring of 32 DAC channel activity flags
- HPU RX_CNFG = 0x140A0203
- Ethernet KSZ9031 PHY delay correction
- UART standard output suppressed through BSP outbyte
- UDP address: 192.168.1.50:5001

## Files

- BOOT.BIN: final SD-card boot image
- Mercury_XU5_Phase1.xsa: exported hardware platform
- Mercury_XU5_wrapper.bit: implemented FPGA bitstream
- fsbl.elf: first-stage bootloader
- lwip_echo_server.elf: Ethernet application firmware
- boot.bif: portable Bootgen configuration
- SHA256SUMS.txt: artifact integrity manifest

## Validation

- FPGA behavioral simulations passed
- Synthesis and implementation completed
- Routed timing constraints passed
- Bitstream and XSA consistency verified
- Application outbyte disassembly verified
- Ethernet PHY patch preserved
- Bootgen generation and header inspection passed
- Physical board acceptance remains pending

## Regenerate BOOT.BIN

Run from this directory using Bootgen 2025.1:

bootgen -arch zynqmp -image boot.bif -o BOOT.BIN -w on

Preserve the original validated BOOT.BIN before regeneration.
