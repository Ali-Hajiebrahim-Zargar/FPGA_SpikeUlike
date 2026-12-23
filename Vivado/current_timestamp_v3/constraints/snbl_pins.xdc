# Phase 3: SpikeUlike Snowball (SNBL) physical pin constraints.
# Target: Enclustra Mercury XU5 ME-XU5-5EV-2I-D12E on Mercury+ PE1.
# Physical package assignments remain fixed; runtime logical mapping belongs in RTL.
# Bus indices follow ASIC rail numbers, not the printed order of a vector literal.
# PCB schematic revision: ce03e52af1a9aa3c1b2e11273d945616d3c70a66.
# FMC mapping: Enclustra reference e0be68be701cb4f48b0fc043bb6f7fcc881499e3.
# LVCMOS18 follows reference design; confirm actual I/O supply and pad levels.
# WARNING: D10/E10/D11/E12/AB9/AB10 share PE1 button/DIP/system-controller
# functions. Verify physical isolation and direction before enabling any drive.
# This file is intentionally not registered in the Phase 2 rebuild flow:
# add it only with the Phase 3 top-level ports and safe reset/output controls.
# Directions below are normal ASIC-interface roles; XDC does not set port direction.
# No pull-up/down is assumed. Do not use this file alone to energize hardware.

# Main receive interface via FMC J1 / baseboard J51 / daughterboard J42
# Inputs to FPGA
set_property -dict {PACKAGE_PIN H6 IOSTANDARD LVCMOS18} [get_ports {SNBL_LAST[0]}]
set_property -dict {PACKAGE_PIN J6 IOSTANDARD LVCMOS18} [get_ports {SNBL_LAST[1]}]
set_property -dict {PACKAGE_PIN J9 IOSTANDARD LVCMOS18} [get_ports {SNBL_LAST[2]}]
set_property -dict {PACKAGE_PIN K9 IOSTANDARD LVCMOS18} [get_ports {SNBL_LAST[3]}]
# Outputs from FPGA
set_property -dict {PACKAGE_PIN K2 IOSTANDARD LVCMOS18} [get_ports {SNBL_LAST_EN}]

# Auxiliary interface via daughterboard J4; owner-specified FPGA package pins
# Inputs to FPGA
set_property -dict {PACKAGE_PIN D11 IOSTANDARD LVCMOS18} [get_ports {SNBL_FIRST_EN}]
set_property -dict {PACKAGE_PIN AF11 IOSTANDARD LVCMOS18} [get_ports {SNBL_OBS[0]}]
set_property -dict {PACKAGE_PIN AE10 IOSTANDARD LVCMOS18} [get_ports {SNBL_OBS[1]}]
set_property -dict {PACKAGE_PIN AB10 IOSTANDARD LVCMOS18} [get_ports {SNBL_OBS[2]}]
set_property -dict {PACKAGE_PIN AH12 IOSTANDARD LVCMOS18} [get_ports {SNBL_OBS[3]}]
set_property -dict {PACKAGE_PIN E12 IOSTANDARD LVCMOS18} [get_ports {SNBL_OBS_EN}]
set_property -dict {PACKAGE_PIN Y10 IOSTANDARD LVCMOS18} [get_ports {SNBL_TE}]
# Outputs from FPGA
set_property -dict {PACKAGE_PIN D10 IOSTANDARD LVCMOS18} [get_ports {SNBL_FIRST[0]}]
set_property -dict {PACKAGE_PIN AH11 IOSTANDARD LVCMOS18} [get_ports {SNBL_FIRST[1]}]
set_property -dict {PACKAGE_PIN E10 IOSTANDARD LVCMOS18} [get_ports {SNBL_FIRST[2]}]
set_property -dict {PACKAGE_PIN AB9 IOSTANDARD LVCMOS18} [get_ports {SNBL_FIRST[3]}]
set_property -dict {PACKAGE_PIN AH10 IOSTANDARD LVCMOS18} [get_ports {SNBL_T0}]
set_property -dict {PACKAGE_PIN AG11 IOSTANDARD LVCMOS18} [get_ports {SNBL_T1}]
set_property -dict {PACKAGE_PIN AA8 IOSTANDARD LVCMOS18} [get_ports {SNBL_EXTRA_EN}]
