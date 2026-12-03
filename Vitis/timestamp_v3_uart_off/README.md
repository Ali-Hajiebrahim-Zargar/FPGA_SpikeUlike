# Vitis 2025.1 — current Timestamp V3 UART-off / PHY-fixed application

December 3 candidate uses verified C:/v3vitis app and FSBL ELFs originally rebuilt December 1, with Enclustra KSZ9031 RGMII skew configuration, generated header link auto-detection and UART output suppressed. These files were retained after XSA comparison: PS init identical, only timestamp/clock-port ordering/three constant output module differences in HWH. No fresh Vitis build is needed for this specific hardware-only change. Actual board Ethernet recovery is unverified.

- [PHY patch, exact hashes and install instructions](phy/README.md)
- [Architecture / wire protocol](../../docs/v3-architecture.md)
- [Build procedure](../../docs/v3-rebuild.md)
- [Latest validation and artifacts](../../docs/2026-12-03-build-validation.md)

Canonical app sources: lwip_echo_server/src. Legacy workspace C:/vitis_timestamp_v3 and STEP228_build_platform.py / STEP228_build_app.py are historical examples; adapt workspace path for current C:/v3vitis or new workspace. Vitis standalone A53-0 domain, lwIP220 raw API, UDP 5001 and static IPv4 192.168.1.50.

UART-off: set standalone_stdout=None in FSBL and app domains and modify only existing UARTPS driver outbyte(char c) body to (void)c; files:
- platform/zynqmp_fsbl/zynqmp_fsbl_bsp/libsrc/uartps/src/xuartps_hw.c
- platform/psu_cortexa53_0/standalone_psu_cortexa53_0/bsp/libsrc/uartps/src/xuartps_hw.c

Do not add another outbyte symbol; regeneration may undo both UART and PHY modifications. Reapply only after final BSP generation, build platform and app, verify actual headers/dependencies, hashes and linked PHY messages, disassemble application outbyte. FSBL and app UART silence at physical runtime remains unproven.

Bootgen uses relative three-partition BIF (FSBL, PL bit, application), not QEMU PMUFW. The original November test boot remains in Boot/TIMESTAMP_V3_UART_OFF_20261114/; the December image is local only, hash and path in validation record. Do not overwrite golden images or commit generated BSP/build folders.
