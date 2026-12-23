# Phase 3 BOOT.BIN build validation — 2026-12-23

Owner-provided 1967-line console log for commit 984c009082a616fba15929ebd7ea8b92d59406fc. Vitis and Bootgen 2025.1. Workspace lock recovery succeeded: platform reused, BSP regeneration successful, lwip220 registered, exact KSZ9031 PHY source SHA verified, PHY installed, UART TX/RX patched in both domains. Subsequent firmware stage acquired workspace after 11 lock retries. PLATFORM_BUILD_RESULT 0 (line 1713), ETHERNET_AND_UART_PATCHES_VERIFIED, LWIP_CONFIGURATION_MATCH, APPLICATION_UART_REMOVED, PHASE3_SNBL_FIRMWARE_SOURCE_VERIFIED, APPLICATION_BUILD_RESULT 0 (1821), PHASE3_VITIS_BUILD_PASS (1826), Bootimage generated successfully (1835), PHASE3_BOOTGEN_BUILD_PASS (1967). Bootgen header lists exactly three images, one partition each: A53-0 FSBL at 0xfffc0000, PL bitstream, A53-0 EL3 application at 0x00000000. No separate PMUFW partition (length zero), consistent with prior boot procedure. No hardware boot or Ethernet test yet.

## Local artifacts

Directory: C:/p3v_20261223_183142/release

| Artifact | SHA256 |
|---|---|
| BOOT.BIN | A02A6CB9D3B6A061F858E2CCA0580F529A5CC0BA17AB3308FC17DC36269F537C |
| fsbl.elf | E3C2D96A27090B722E892F3BECD957714ADACDB1735234EE6574C71A50C92510 |
| Mercury_XU5_Phase3.bit | 9D4EEB1A957E02149CB85B1365053B843B36E415AC0DA70EACB2ECF69551956A |
| Mercury_XU5_Phase3.xsa | C115F2B9085A274188B3F49C830094F2B544F8C1BE6CD67D11EF27A35560B73C |
| lwip_echo_server.elf | 1B42F3FA1B3F6A05935D36673B81659B9DA12484BE928EDEA0E6951E4E572CA4 |

Bit/XSA hashes match prior routed artifacts. ELF hashes match Vitis output. PHY source SHA256 8258C184250C98F576E69EEA9148F89DD34B356BF48A8C3E097266716CD32648. RGMII values preserved as in Ethernet delay audit. Compiler warnings include generated EMAC config missing S1GDiv0 initializer, deprecated headers, implicit sys_timeout declaration in bridgeif_fdb.c, integer conversion in xtopology_g.c, FSBL macro redefinitions/LTO, unused variables/parameters. No blocking compiler error; not a blanket waiver of warnings. Build success is not hardware acceptance. SNBL ARM must remain inactive until electrical conditions verified; first hardware smoke test is legacy Ethernet reachability only. Prior Phase2 release remains unchanged. Binary remains on owner's Windows computer, not uploaded by assistant.
