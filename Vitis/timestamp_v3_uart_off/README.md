# Vitis 2025.1 — modified-hardware Phase 1

Canonical C application: lwip_echo_server/src. No C executable logic changes were required for the Phase 1 HPU monitor because the existing source 09 transport forwards typed register responses unchanged. Do not import historical app.yaml absolute paths; preserve newly generated component metadata.

[Latest build and SHA256 record](../../docs/2026-12-10-modified-hardware-validation.md).

## Fresh workspace procedure (Windows Vitis Python CLI)
1. Create a standalone 64-bit gcc platform named platform from the Phase 1 XSA, psu_cortexa53_0, standalone_psu_cortexa53_0 domain. Generate FSBL domain.
2. Add lwip220 (v1_2) to application domain, raw API, IPv4, static IP, DHCP/IPv6 off, GEM0 link autodetect. Keep generated defaults used for the validated build. Finish BSP generation before patching.
3. Run phy/Apply-XU5-PHY-Patch.ps1 -Workspace C:/v3p1vitis (dry run), then with -Install. Exact hashes enforced. See [PHY guide](phy/README.md).
4. Run Disable-XU5-UART-Output.ps1 -Workspace C:/v3p1vitis (dry run), then with -Install. Patch only the two existing BSP outbyte functions; do not add a competing symbol. The actual December 10 build kept STDIN/STDOUT UART0 mapping and disabled outbyte, not standalone_stdout=None. Regeneration can undo changes.
5. Set environment variable XU5_VITIS_WORKSPACE to the workspace path, run vitis.bat -s Build-Phase1-Platform.py. Check result 0, both UART driver bodies, PHY source SHA and lwIP archive, FSBL export.
6. Create app lwip_echo_server using hello_world template, remove template helloworld.c, import canonical src files except app.yaml. Preserve generated metadata. Run vitis.bat -s Build-Phase1-App.py. Verify result 0, application outbyte disassembly ret only, PHY diagnostic strings and exact bit/XSA match. FSBL outbyte symbol may be removed by LTO.
7. Bootgen zynqmp: FSBL [bootloader,destination_cpu=a53-0], bitstream [destination_device=pl], app [destination_cpu=a53-0,exception_level=el-3]. Read header, verify three partitions, hash output, keep existing BOOT.BIN untouched. See latest build record for actual paths.

These helper scripts record the tested workflow but have not themselves been rerun. Use short paths and fresh output directories. UART silence and PHY register readback on the physical board are not yet proven. Old STEP228 scripts and old boot files are historical.
