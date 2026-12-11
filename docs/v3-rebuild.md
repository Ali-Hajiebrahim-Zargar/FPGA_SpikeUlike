# Reproducing the December Timestamp V3 candidate

> **Historical December 3 baseline only.** For modified-hardware use [Phase 1 guide](phase1-asic-monitor-20261206.md) and [December 10 validation](2026-12-10-modified-hardware-validation.md). W10 is no longer constant high; AH13 is now debug input, PAER reset is 0x140A0203, and a fresh Vitis BSP is required with both patches.

Start with [architecture](v3-architecture.md), [build evidence](2026-12-03-build-validation.md) and [PHY driver](../Vitis/timestamp_v3_uart_off/phy/README.md). AMD Vivado/Vitis/Bootgen 2025.1 (Windows), Git, appropriate Zynq UltraScale+ device support and licenses. Use a short fresh path outside the source checkout. Do not delete the only source copy or golden boot image. At least 30 GB free disk is a conservative operational recommendation, not an official minimum.

## 1. Dependencies and source-first hardware build

```powershell
git clone https://github.com/Ali-Hajiebrahim-Zargar/FPGA_SpikeUlike.git C:/FPGA/FPGA_SpikeUlike_V3
git -C C:/FPGA/FPGA_SpikeUlike_V3 switch fix/spike-programmer-latch-1ms
git clone https://github.com/enclustra/Mercury_XU5_PE1_Reference_Design.git C:/FPGA/Mercury_XU5_PE1_Reference_Design
git -C C:/FPGA/Mercury_XU5_PE1_Reference_Design checkout --detach e0be68be701cb4f48b0fc043bb6f7fcc881499e3
git clone https://github.com/event-driven-robotics/HPU_Core.git C:/FPGA/HPU_Core
git -C C:/FPGA/HPU_Core checkout --detach c4599a5f6c438788329e034e389e806f71ab9554
$vivado = "C:/Xilinx/2025.1/Vivado/bin/vivado.bat"
$repo = "C:/FPGA/FPGA_SpikeUlike_V3"
& $vivado -mode batch -source "$repo/Vivado/current_timestamp_v3/rebuild_project_from_repo.tcl" -tclargs C:/v3new C:/FPGA/HPU_Core C:/FPGA/Mercury_XU5_PE1_Reference_Design
```

Use existing pinned dependency clones if already present, verify their HEAD and clean state. Output must be a new directory. The script registers 16 sources and resolves nine distinct module references before sourcing current BD Tcl, generates wrapper, adds EDN/reference timing Tcl, board safety and constraints, verifies V3 generics and emits XU5_PROJECT_PREPARED. The old October Mercury_XU5_export.tcl and historical project_rebuild.tcl are **not** portable entry points. Output products and bitstream generation are separate steps. Dec3 actual project C:/v3l3 is already built; do not overwrite it.

For a new project, use Vivado Tcl (GUI Tcl console or batch after open_project). The following illustrates the validated sequence; verify each status and stop on error rather than executing the entire sequence regardless of outcome:

```tcl
open_project C:/v3new/XU5_TIMESTAMP_V3_BD_CHECK.xpr
set hook C:/v3new/local_inputs/settings_hook.tcl
if {![file isfile $hook]} {error "missing settings hook"}
if {[llength [get_files -quiet -of_objects [get_filesets utils_1] *settings_hook.tcl]] == 0} {
    add_files -norecurse -fileset utils_1 $hook
}
set_property STEPS.SYNTH_DESIGN.TCL.PRE $hook [get_runs synth_1]
set_property STEPS.INIT_DESIGN.TCL.PRE $hook [get_runs impl_1]
set bd [get_files Mercury_XU5.bd]
open_bd_design $bd
validate_bd_design
save_bd_design
generate_target all $bd
export_ip_user_files -of_objects $bd -no_script -sync -force -quiet
update_compile_order -fileset sources_1
report_ip_status
launch_runs synth_1 -jobs 1
wait_on_run synth_1
puts [get_property STATUS [get_runs synth_1]]
# Proceed only if synth_design Complete! and 100%.
launch_runs impl_1 -to_step route_design -jobs 1
wait_on_run impl_1
puts [get_property STATUS [get_runs impl_1]]
# Proceed only if route_design Complete! and 100%.
open_run impl_1
report_io
report_drc
report_timing_summary -report_unconstrained
report_route_status
report_bus_skew
report_utilization
close_design
# Only after review:
launch_runs impl_1 -to_step write_bitstream -jobs 1
wait_on_run impl_1
puts [get_property STATUS [get_runs impl_1]]
open_run impl_1
write_hw_platform -fixed -include_bit -force -file C:/v3new/Mercury_XU5_timestamp_v3_const_pins.xsa
```

The extra utils_1 registration was needed in the actual Windows run. This consolidated snippet is a reconstruction of individually executed steps, not newly executed here. If launch/wait fails, inspect the per-run runme.log rather than assuming an RTL error. Check RAM/disk, preserve logs, reset only failed OOC runs and parent synthesis as required, use jobs=1. Verify current source and all three constant ports before launch. Avoid rerunning successful routing for bitgen.

Verification: synth and route completed, zero routed errors, DRC review, timing all specified constraints met (external missing delays still a gap); selected pins via get_ports/PACKAGE_PIN/IOSTANDARD/DIRECTION; follow get_nets -segments and leaf output driver to OBUF I and VCC for all four constant-high outputs. Hash DCP before/after bitgen; verify bit embedded in XSA matches standalone .bit. Behavioral xsim testbench sim/tb_axis_spike_programmer.vhd checks 422 bytes, 3379 clocks and 1 ms active-low LATCH; run 7 ms, expected TB_PASS_SPIKE_3371 marker. sim/tb_axis_cmd_packet_router.vhd is the additional router testbench.

## 2. Software platform and application

For an entirely new Vitis workspace, create standalone platform from the exported XSA, CPU psu_cortexa53_0, standalone_psu_cortexa53_0 domain, with boot BSP enabled. Add lwip220_v1_2 to the standalone domain, raw API, IPv4/static IP, GEM0 auto link speed, UDP/TCP as needed (current app uses UDP), DHCP/IPv6 off. The old workspace was C:/vitis_timestamp_v3; current validated candidate reuses C:/v3vitis. Use Vitis 2025.1 Python client or UI; repository [Vitis staging notes](../Vitis/timestamp_v3_uart_off/README.md) and STEP228 scripts describe historical workspace, adjust paths.

After final BSP generation:
- Both app and FSBL domains: standalone_stdout=None, patch the **existing** UARTPS outbyte(char c) body to (void)c; preserve original file backup and copyright. Do not define a second symbol. Regeneration can undo changes; verify post-build.
- Apply the [exact KSZ9031 patch](../Vitis/timestamp_v3_uart_off/phy/README.md) only to the compatible generated app BSP driver. Do not wholesale replace newer vendor driver with older example. Verify two generated headers and actual compiler/Ninja dependency, not an unused generic lwipopts.h.
- Build platform, verify patch survives, liblwip220.a and FSBL ELF created. Create/import empty application against platform.xpfm, copy canonical Vitis/timestamp_v3_uart_off/lwip_echo_server/src (retain actual generated app.yaml and platform metadata if using UI-generated component). Build; verify application contains PHY diagnostic markers and outbyte disassembles to a no-op return. Strings do not confirm hardware execution.
- Check actual generated BSP options and source hashes; if source differs from known exact input, stop and port/revalidate rather than forcing patch.

For this **specific** December candidate, six psu_init files match the November XSA byte-for-byte, HWH changes are timestamps, reordering and additions of constant outputs/module only, AXI/interrupt/PS unchanged. Existing FSBL and application ELF hashes match the December 1 PHY-patched build. Reuse these verified ELFs with new bitstream; no unnecessary platform regeneration. Do not generalize reuse to different hardware designs.

## 3. Bootgen and SD

Copy verified bitstream and both ELFs into a new output directory; verify SHA-256 against source and manifest. Use this relative BIF (no extra firmware/OS partitions):

```
the_ROM_image:
{
    [bootloader, destination_cpu=a53-0] "fsbl.elf"
    [destination_device=pl] "Mercury_XU5_wrapper.bit"
    [destination_cpu=a53-0] "lwip_echo_server.elf"
}
```

```powershell
$bootgen = "C:/Xilinx/2025.1/Vivado/bin/bootgen.bat"
# Run from the new output directory containing the three exact files and boot.bif
& $bootgen -arch zynqmp -image boot.bif -o BOOT.BIN
if ($LASTEXITCODE -ne 0) { throw "Bootgen failed" }
& $bootgen -arch zynqmp -read BOOT.BIN
if ($LASTEXITCODE -ne 0) { throw "Boot header read failed" }
Get-FileHash BOOT.BIN -Algorithm SHA256
```

Verify three image headers/partitions and destinations. Bitstream generation can produce different bytes even for same functional source; hashes identify the exact reported candidate, not an expected universal deterministic build. Never overwrite historical golden files. SD card was previously D: system-boot FAT32 removable; drive letter can change. Identify current device, backup/hash old boot first, copy candidate, hash card copy, eject. See the [acceptance checklist](2026-12-03-build-validation.md#hardware-acceptance-checklist-not-yet-executed-for-latest-image).

## 4. Network / GUI and repository hygiene

[Windows Ethernet setup](windows-ethernet-setup.md): dedicated adapter 192.168.1.10/24, board 192.168.1.50 UDP 5001, avoid conflicting subnet routes and multiple UDP clients. Use native Qt6 source/build guide or previously validated client. The repository's portable GUI and November boot are historical artifacts; do not confuse them with the current boot candidate. Corporate antivirus/endpoint restrictions must be handled through approved IT process, not bypassed.

Source-control canonical VHDL/Tcl/XDC/testbenches, Vitis app source and BSP patch/manifest. Generated .xpr, .runs, .gen, .cache, checkpoint, log and Vitis build folders are excluded. Review redistributability before publishing generated proprietary IP, bit/XSA/ELF/BOOT.BIN or third-party builds. The exact December binary files live on the development PC; this commit does not upload them. Use a separate intentional release after hardware testing and owner approval.
