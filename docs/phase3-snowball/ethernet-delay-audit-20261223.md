# Phase 3 Ethernet delay audit — 2026-12-23

Owner requested explicit consideration of Enclustra GigabitEthernetAppNote before BOOT.BIN generation.

## Sources
- Enclustra GigabitEthernetAppNote pinned commit b8642a439adf0c388545d83b5b534032ee0281a3, [Chapter 2.1.2.1](https://github.com/enclustra/GigabitEthernetAppNote/blob/b8642a439adf0c388545d83b5b534032ee0281a3/Chapter-2-PHY_configuration.md), and accompanying [lwIP source](https://github.com/enclustra/GigabitEthernetAppNote/blob/b8642a439adf0c388545d83b5b534032ee0281a3/code/RGMII/LWIPModifications/xemacpsif_physpeed.c).
- Mercury XU5 User Manual V09 (26-Mar-2025), page 50, Tables 30/31, visually checked against provided PDF.
- Existing [PHY patch](../../Vitis/timestamp_v3_uart_off/phy/xu5_ksz9031_phy.patch) and [installation instructions](../../Vitis/timestamp_v3_uart_off/phy/README.md).

## Result
Active PS GEM0 RGMII on MIO 26..37, MDIO on 76..77, KSZ9031RNX address 3, not the PL GMII-to-RGMII path. The app note explicitly requires board-specific values, rather than copying the generic FSBL example.

| Device 2 MMD register | Mask | Value | Fields |
|---|---|---|---|
| 04 | 00FF | 0077 | RX_DV/TX_EN both code 7, neutral pad skew |
| 05 | FFFF | 7777 | RXD0..3 code 7, neutral pad skew |
| 06 | FFFF | 7777 | TXD0..3 code 7, neutral pad skew |
| 08 | 03FF | 03CF | RX_CLK 15, GTX_CLK 30 |

RX_CLK code 15 contributes zero additional pad skew; PHY has its own nominal 1.2 ns RX clock delay. GTX_CLK code 30 contributes +900 ps relative to neutral code 15. This matches the manual exactly and the KSZ9031 lwIP example. No extra FSBL skew writes, no second clock-delay insertion, no PL timing constraint change needed for this active interface.

The Phase3 Boot launcher invokes the existing hash-locked PHY patch installer after BSP regeneration and before building the platform. finish_phase3.py verifies patched source SHA256 8258C184250C98F576E69EEA9148F89DD34B356BF48A8C3E097266716CD32648 before and after platform build and after application build. The patch resets the PHY before writing, preserves reserved bits, checks MDIO status and masked readback, then negotiates without a subsequent reset. The UART-disabled diagnostic strings are not evidence of physical readback. The manual also requires MDC <= 2 MHz; earlier generated driver used MDC_DIV_224, but actual new BSP clock/divisor and measured MDC are not independently validated here. Physical negotiation, actual register state and traffic remain to be tested. No source/bitstream modifications; no change to Phase2 release. Continue Task29 with existing FPGA artifacts and boot launcher.
