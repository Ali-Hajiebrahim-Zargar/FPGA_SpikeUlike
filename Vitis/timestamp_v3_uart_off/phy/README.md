# Enclustra KSZ9031RNX PHY configuration — Mercury XU5 GEM0

This directory preserves the actual December 1, 2026 driver modification used for the December 3 boot candidate. **Build-verified, runtime not yet verified on board.** This is a patch against the exact AMD lwIP 2025.1 generated BSP source, not a wholesale replacement with an older example.

References:
- Enclustra Mercury XU5 User Manual V09, table 31 (PS Ethernet PHY skew).
- [Enclustra GigabitEthernetAppNote, chapter 2](https://github.com/enclustra/GigabitEthernetAppNote/blob/master/Chapter-2-PHY_configuration.md).
- [Enclustra lwIP driver example](https://github.com/enclustra/GigabitEthernetAppNote/blob/master/code/RGMII/LWIPModifications/xemacpsif_physpeed.c#L726-L812).
- AMD [embeddedsw xilinx_v2025.1](https://github.com/Xilinx/embeddedsw/tree/xilinx_v2025.1/ThirdParty/sw_services/lwip220).

PS GEM0 RGMII MIO 26..37, MDIO MIO 76..77, PHY address 3, KSZ9031RNX ID1 0x0022, ID2 masked 0x1620. GEM1 disabled. PHY delay is set via MDIO, not by adding PL GMII-to-RGMII timing constraints. The retained Enclustra Mercury_XU5_timing.tcl is sourced by the rebuild, but is a board LED false-path constraint, not a PHY delay implementation.

| MMD device | Register | Mask | Value | Fields |
|---|---|---|---|---|
| 2 | 04 | 00FF | 0077 | RX/TX control 7/7 |
| 2 | 05 | FFFF | 7777 | RX data all 7 |
| 2 | 06 | FFFF | 7777 | TX data all 7 |
| 2 | 08 | 03FF | 03CF | RX clock 15, TX clock 30 |

Use MMD control reg 0D=0002, reg 0E=target, reg 0D=4002; read/modify/write reg 0E then reselect/read back masked fields. Values are register codes, not absolute picosecond delays. RX/TX data/control codes are neutral pad skew, RX clock code 15 neutral additional skew, TX clock 30 adds 900 ps relative to code 15 (PHY has its own internal timing). Do not apply a different board's FSBL example (clock codes 31/31) in addition to this lwIP configuration.

The patch detects Micrel ID, guards GEM0/PHY3/KSZ9031 model, resets before setting skew and polls reset bounded to five iterations; preserves reserved bits, checks MDIO return codes and readbacks, advertises 10/100/1000, clears isolate, restarts negotiation, reads latch-low BMSR twice with bounded wait (30 iterations), checks link and autonegotiation, decodes speed via register 1F bits 6/5/4. It does not silently fall back to Marvell status for this PHY. No additional reset follows skew programming. Original vendor copyright remains in the patched source; see [license notice](AMD-driver-license.txt).

## Exact source and installation

| File / identity | SHA256 |
|---|---|
| Stock xemacpsif_physpeed.c (52,350 bytes, LF) | B45BAD2D4C9E2543DB7EC8E70B7B450633D748DE749B8E67DC4F27894A63430D |
| [xu5_ksz9031_phy.patch](xu5_ksz9031_phy.patch) (LF) | DDD8924E78885C45513376251EE0EAAC0543CFC8008F804DE210C4702CF90632 |
| Patched source (57,059 bytes, LF) | 8258C184250C98F576E69EEA9148F89DD34B356BF48A8C3E097266716CD32648 |

The patch blob was verified against the original generated patch's Git blob SHA c2d620d0426b178a8c6297c0076fcd4ceaf9420d, and applying it to an exact stock source copy in a scratch directory reproduced the patched SHA. No full vendor driver is redistributed here.

```powershell
# In repository checkout, after BSP generation. Default is dry-run.
.\Vitis\timestamp_v3_uart_off\phy\Apply-XU5-PHY-Patch.ps1 -Workspace C:\v3vitis
# Install only after successful dry-run and while Vitis builds are stopped:
.\Vitis\timestamp_v3_uart_off\phy\Apply-XU5-PHY-Patch.ps1 -Workspace C:\v3vitis -Install
```

Installer validates stock/patched hashes, applies patch only in temporary scratch directory, validates output, backs up exact stock before optional install. The underlying git apply procedure was tested in scratch on the original source; the new PowerShell wrapper itself has not been executed on the Windows target. If driver hash differs, stop (no fuzzy patch). BSP regeneration may replace patched file; reapply and verify after generation before building. It is intentionally not an automatic mutation of an arbitrary BSP.

Actual local driver path: platform/psu_cortexa53_0/standalone_psu_cortexa53_0/bsp/libsrc/lwip220/src/lwip-2.2.0/contrib/ports/xilinx/netif/xemacpsif_physpeed.c under C:/v3vitis. The generated BSP's xemacpsif_hw.c calls XEmacPs_SetMdioDivisor(..., MDC_DIV_224); confirm MDC is within board's 2 MHz limit using actual source clock or measurement. Both generated lwipopts.h files have CONFIG_LINKSPEED_AUTODETECT=1. On December 3 the actual Ninja dependency was bsp/libsrc/build_configs/gen_bsp/include/lwipopts.h (VALID), and the compiler command listed that directory first. The generic contrib/ports/xilinx/include/lwipopts.h is not the selected header and has no corresponding macro, so its earlier audit failure was a false positive.

December 1 local build: patched source, lwIP library and app ELF verified; extracted helper mock tests (10 cases) reported PASS for speeds, ID/address guards, MDIO/readback/reset/link/speed failures. December 3 checked exact hashes and linked strings in library and app: Detected Micrel KSZ9031 PHY; Set PHY Delays on Addr; XU5 KSZ9031 skew readback OK. These strings are diagnostic code, **not** evidence of successful on-board readback. The app UART output is disabled. Check actual hardware after boot before claiming Ethernet fixed. See [validation record](../../../docs/2026-12-03-build-validation.md).
