# Validate isolated SNBL integration using existing fresh BD rebuild.
puts "PHASE3_BD_ARGC=$argc"
if {$argc != 2} {
    error "Expected exactly two Tcl arguments (fresh project directory and HPU repository); received $argc. Keep -tclargs last in Vivado invocation."
}
set phase3_root [file dirname [file normalize [info script]]]
source [file join $phase3_root rebuild_bd_from_repo.tcl]
if {[llength [get_bd_cells -quiet snbl_core_0]] != 1} {error "Missing isolated SNBL module"}
foreach {a b} {
    axis_cmd_packet_router_0/M_SNBL snbl_core_0/S_AXIS
    snbl_core_0/M_AXIS axis_telemetry_data_manager_0/S_SNBL_I
} {
    set an [get_bd_intf_nets -quiet -of_objects [get_bd_intf_pins $a]]
    set bn [get_bd_intf_nets -quiet -of_objects [get_bd_intf_pins $b]]
    if {[llength $an] != 1 || $an ne $bn} {error "SNBL interface connection absent: $a -> $b"}
}
foreach {a b} {
    zynq_ultra_ps_e/pl_clk0 snbl_core_0/CLK_I
    ps_sys_rst/peripheral_reset snbl_core_0/RST_I
    global_timestamp_64_0/TIME_O snbl_core_0/TIME_I
    snbl_core_0/M_TIME_O axis_telemetry_data_manager_0/S_SNBL_TIME_I
    snbl_core_0/M_TIME_VALID_O axis_telemetry_data_manager_0/S_SNBL_TIME_VALID_I
    global_timestamp_64_0/TIME_O hpu_core_0/GlobalTime_i
    hpu_core_0/EventTime_o hpu_telemetry_adapter_0/S_HPU_EVENT_TIME
    hpu_core_0/EventValid_o hpu_telemetry_adapter_0/S_HPU_EVENT_VALID
    hpu_telemetry_adapter_0/M_EVENT_TIME axis_telemetry_data_manager_0/S_HPU_TIME_I
    hpu_telemetry_adapter_0/M_EVENT_TIME_VALID axis_telemetry_data_manager_0/S_HPU_TIME_VALID_I
} {
    set an [get_bd_nets -quiet -of_objects [get_bd_pins $a]]
    set bn [get_bd_nets -quiet -of_objects [get_bd_pins $b]]
    if {[llength $an] != 1 || $an ne $bn} {error "SNBL scalar connection absent: $a -> $b"}
}
if {[llength [get_bd_ports -quiet *SNBL*]] != 0 || [llength [get_bd_ports -quiet *snbl*]] != 0} {
    error "Isolated BD must not export SNBL ports"
}
validate_bd_design
save_bd_design
puts "PHASE3_HPU_TIMESTAMP_CONNECTIVITY_PASS"
puts "PHASE3_SNBL_ISOLATED_BD_VALIDATION_PASS"
close_project
