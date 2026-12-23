# Mercury XU5 Timestamp V3: fresh Block Design reconstruction from repository RTL.
# Vivado 2025.1 only.
#
# Usage:
#   vivado -mode batch -source rebuild_bd_from_repo.tcl -tclargs <fresh-output-dir> <HPU_Core-ip-repository>
#
# This rebuilds/validates the Block Design only. It does NOT claim to reproduce
# a timing-closed bitstream or the published BOOT.BIN. No original XPR is modified.

if {$argc != 2} {
    error "Usage: -tclargs <fresh-output-dir> <HPU_Core-ip-repository>"
}
set xu5_script_dir [file dirname [file normalize [info script]]]
set xu5_rtl_dir [file join $xu5_script_dir src]
set xu5_bd_script [file join $xu5_script_dir block_designs Mercury_XU5.tcl]
set xu5_output_dir [file normalize [lindex $argv 0]]
set xu5_hpu_repo [file normalize [lindex $argv 1]]
set xu5_project_name XU5_TIMESTAMP_V3_BD_CHECK

if {![string match "2025.1*" [version -short]]} {
    error "Vivado 2025.1 is required; found [version -short]"
}
if {[llength [get_projects -quiet]] != 0} {
    error "A project is already open; run this script in a fresh Vivado batch session."
}
if {![file isdirectory $xu5_rtl_dir]} {
    error "Missing checked-in RTL directory: $xu5_rtl_dir"
}
if {![file isfile $xu5_bd_script]} {
    error "Missing current V3 Block Design Tcl: $xu5_bd_script"
}
if {![file isdirectory $xu5_hpu_repo]} {
    error "HPU Core IP repository not found: $xu5_hpu_repo"
}
# Require explicit acknowledgement of the external AH13 direction change.
# This does not substitute for checking the PCB and reset dependencies.
if {![info exists ::env(XU5_AH13_DEBUG_CONFIRMED)] || $::env(XU5_AH13_DEBUG_CONFIRMED) ne "1"} {
    error "AH13 formerly drove Rst_N; verify PCB and set XU5_AH13_DEBUG_CONFIRMED=1 before building."
}
# Fail closed on missing HPU reset patch.
set hpu_axilite [file join $xu5_hpu_repo src hdl neuserial_lib axilite.vhd]
if {![file isfile $hpu_axilite]} {error "Missing HPU axilite.vhd"}
set hpu_fd [open $hpu_axilite r]
set hpu_text [read $hpu_fd]
close $hpu_fd
if {![regexp {i_RX_CNFG_reg\s*<=\s*x"140A0203"\s*;} $hpu_text]} {
    error "HPU reset default not patched. Run Prepare-HPU-Phase1.ps1 first."
}
if {[file exists $xu5_output_dir]} {
    error "Output path must be new so no previous project is overwritten: $xu5_output_dir"
}

# Explicit entity/file map for the Phase 2 64-bit timestamp counter.
set xu5_module_files {
    {AXIS_CMD_PACKET_ROUTER axis_cmd_packet_router.vhd}
    {AXIS_SPIKE_PROGRAMMER axis_spike_programmer.vhd}
    {global_timestamp_64 global_timestamp_64.vhd}
    {AXIS_TELEMETRY_DATA_MANAGER axis_telemetry_data_manager.vhd}
    {AD7266_AXIS_DRIVER ad7266_axis_driver.vhd}
    {axis_dac8568_waveform_driver axis_dac8568_waveform_driver.vhd}
    {AXIS_HPU_CONTROL_BRIDGE axis_hpu_control_bridge.vhd}
    {AXIS_HPU_TELEMETRY_ADAPTER axis_hpu_telemetry_adapter.vhd}
    {AD7266_SPI_SINE_MODEL ad7266_spi_sine_model.vhd}
    {snbl_bd_isolated snbl_bd_isolated.vhd}
    {snbl_bd_physical snbl_bd_physical.vhd}
}

foreach xu5_pair $xu5_module_files {
    lassign $xu5_pair xu5_mod xu5_filename
    if {![file isfile [file join $xu5_rtl_dir $xu5_filename]]} {
        error "Required RTL missing for $xu5_mod: $xu5_filename"
    }
}

set xu5_all_vhd [lsort [glob -nocomplain -directory $xu5_rtl_dir *.vhd]]
if {[llength $xu5_all_vhd] < 16} {
    error "Expected at least 16 VHDL sources in repository; found [llength $xu5_all_vhd]"
}

# Project is only created after all filesystem preflight checks passed.
create_project $xu5_project_name $xu5_output_dir -part xczu5ev-sfvc784-2-i
set_property target_language VHDL [current_project]
set_property enable_vhdl_2008 1 [current_project]

set_property ip_repo_paths [list $xu5_hpu_repo] [get_filesets sources_1]
update_ip_catalog -rebuild
if {[llength [get_ipdefs -all -quiet IIT:IIT_lib:HPU_Core:4.0]] == 0} {
    error "Required custom IP IIT:IIT_lib:HPU_Core:4.0 is absent. Check -tclargs HPU_Core path and IP catalog."
}

# Critical order: add module-reference source files BEFORE the BD Tcl checks
# can_resolve_reference. Do not source the legacy Vivado/Mercury_XU5_export.tcl.
add_files -norecurse -fileset sources_1 $xu5_all_vhd

# Preserve VHDL-2008 file types captured in the original 2025.1 project export.
set xu5_vhdl2008_files {
    axis_dac8568_packet_parser.vhd
    dac8568_waveform_memory.vhd
    dac8568_channel_scheduler.vhd
    dac8568_frame_builder.vhd
    dac8568_init_controller.vhd
    dac8568_spi_master.vhd
}
foreach xu5_name $xu5_vhdl2008_files {
    set xu5_f [get_files -quiet [file join $xu5_rtl_dir $xu5_name]]
    if {[llength $xu5_f] != 1} {
        error "VHDL 2008 source missing from Vivado fileset: $xu5_name"
    }
    set_property file_type {VHDL 2008} $xu5_f
}
# Phase 2 waveform DDR modules require VHDL-2008.
set_property enable_vhdl_2008 1 [current_project]

foreach xu5_wf_name {
    waveform_ddr_pkg.vhd
    waveform_axi_read_engine.vhd
    waveform_sample_unpacker.vhd
    waveform_prefetch_bank.vhd
    waveform_prefetch_32ch.vhd
    waveform_ddr_controller.vhd
    waveform_descriptor_manager.vhd
    waveform_ddr_subsystem.vhd
} {
    set xu5_wf_file [get_files -quiet *$xu5_wf_name]

    if {[llength $xu5_wf_file] != 1} {
        error "Required waveform source missing or ambiguous: $xu5_wf_name"
    }

    if {$xu5_wf_name eq "waveform_ddr_subsystem.vhd"} {
        # Module Reference top level must use legacy VHDL.
        set_property FILE_TYPE VHDL $xu5_wf_file
    } else {
        set_property FILE_TYPE {VHDL 2008} $xu5_wf_file
    }
}

set xu5_wf_internal_count 0
set xu5_wf_wrapper_count 0

foreach xu5_wf_name {
    waveform_ddr_pkg.vhd
    waveform_axi_read_engine.vhd
    waveform_sample_unpacker.vhd
    waveform_prefetch_bank.vhd
    waveform_prefetch_32ch.vhd
    waveform_ddr_controller.vhd
    waveform_descriptor_manager.vhd
    waveform_ddr_subsystem.vhd
} {
    set xu5_wf_file [get_files -quiet *$xu5_wf_name]

    if {[llength $xu5_wf_file] != 1} {
        error "Unexpected waveform source count: $xu5_wf_name"
    }

    set xu5_wf_type [get_property FILE_TYPE $xu5_wf_file]

    puts "WAVEFORM_FILE_TYPE=$xu5_wf_name $xu5_wf_type"

    if {$xu5_wf_name eq "waveform_ddr_subsystem.vhd"} {

        if {$xu5_wf_type ne "VHDL"} {
            error "Incorrect waveform module reference file type"
        }

        incr xu5_wf_wrapper_count

    } else {

        if {$xu5_wf_type ne "VHDL 2008"} {
            error "Incorrect internal waveform source file type"
        }

        incr xu5_wf_internal_count
    }
}

if {$xu5_wf_internal_count != 7 ||
    $xu5_wf_wrapper_count != 1} {
    error "Unexpected waveform language configuration"
}

puts "WAVEFORM_VHDL2008_SOURCE_COUNT=7"
puts "WAVEFORM_WRAPPER_VHDL_COUNT=1"
puts "WAVEFORM_MIXED_LANGUAGE_CONFIGURATION_PASS"

# Phase 2 internal RTL may read output ports; only the board module is VHDL-93.
foreach name {
    waveform_ddr_lifecycle_subsystem.vhd
    waveform_lifecycle_controller.vhd
    waveform_playback_progress.vhd
    waveform_playback_progress_32ch.vhd
    dac_ddr_sample_interface.vhd
    dac_ddr_sample_interface_32ch.vhd
    dac_sample_source_selector.vhd
    dac8568_channel_scheduler_phase2.vhd
    dac8568_playback_core_phase2.vhd
    dac8568_playback_32ch_phase2.vhd
    dac8568_playback_managed_32ch_phase2.vhd
    waveform_atomic_start_controller.vhd
    waveform_dac_subsystem_phase2.vhd
} {
    set_property FILE_TYPE {VHDL 2008} [get_files -quiet *$name]
}
set_property FILE_TYPE VHDL [get_files -quiet *phase2_dac_board.vhd]
update_compile_order -fileset sources_1
if {![can_resolve_reference -verbose phase2_dac_board]} {
    error "Phase 2 board module unresolved"
}
puts "PHASE2_BOARD_MODULE_PREFLIGHT_PASS"

if {![can_resolve_reference -verbose waveform_ddr_subsystem]} {
    error "Waveform DDR subsystem module reference unresolved"
}

puts "WAVEFORM_MODULE_PREFLIGHT_PASS"


# SNBL internal VHDL-2008, with a legacy-language BD module reference.
foreach name {
    snbl_rx_decoder.vhd snbl_event_fifo.vhd snbl_rx_buffered.vhd
    snbl_pin_controller.vhd snbl_address_mapper.vhd snbl_control_backend.vhd
    axis_snbl_command_interface.vhd axis_snbl_telemetry_adapter.vhd snbl_core.vhd
} {
    set snbl_f [get_files -quiet [file join $xu5_rtl_dir $name]]
    if {[llength $snbl_f] != 1} {error "Missing SNBL RTL: $name"}
    set_property FILE_TYPE {VHDL 2008} $snbl_f
}
set_property FILE_TYPE VHDL [get_files -quiet [file join $xu5_rtl_dir snbl_bd_isolated.vhd]]
set_property FILE_TYPE VHDL [get_files -quiet [file join $xu5_rtl_dir snbl_bd_physical.vhd]]
update_compile_order -fileset sources_1

set xu5_missing_mods {}
foreach xu5_pair $xu5_module_files {
    set xu5_mod [lindex $xu5_pair 0]
    if {![can_resolve_reference $xu5_mod]} {
        lappend xu5_missing_mods $xu5_mod
    }
}
if {[llength $xu5_missing_mods]} {
    error "MODULE_PREFLIGHT_FAILED: $xu5_missing_mods. Inspect VHDL compile order and entity names."
}
puts "XU5_MODULE_PREFLIGHT_OK: [llength $xu5_module_files] unique entity references resolvable"

# Sourcing generated BD Tcl is now safe with respect to missing module refs.
# Tcl 'return 3' in an exported BD script can be a normal source return value,
# so inspect the resulting actual design, not merely a zero Tcl error status.
source $xu5_bd_script
# The generated script's final Tcl value may be nonempty even on success.
# Check the resulting BD objects and run validation, not that return value.
if {[llength [get_files -quiet Mercury_XU5.bd]] == 0} {
    error "BD creation failed: Mercury_XU5.bd is absent"
}
if {[llength [get_bd_cells -quiet]] == 0} {
    error "BD creation failed: design contains no cells"
}
validate_bd_design
save_bd_design
update_compile_order -fileset sources_1
puts "XU5_BD_REBUILD_OK: [get_property NAME [current_project]]"
puts "XU5_BD_OUTPUT_DIR=$xu5_output_dir"
puts "XU5_NOTE=Block Design validation only; complete original XDC/EDN/HPU dependencies and bitstream rebuild remain separate."
