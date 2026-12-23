# Standalone synthesis only. No pin constraints, implementation or bitstream.
set root [file dirname [file normalize [info script]]]
set part xczu5ev-sfvc784-2-i
set sources {snbl_rx_decoder snbl_event_fifo snbl_rx_buffered snbl_pin_controller snbl_address_mapper snbl_control_backend axis_snbl_command_interface axis_snbl_telemetry_adapter snbl_core}
foreach name $sources {
    read_vhdl -vhdl2008 [file join $root src ${name}.vhd]
}
set f [open snbl_ooc_clock.xdc w]
puts $f {create_clock -name snbl_clk -period 10.000 [get_ports CLK_I]}
close $f
read_xdc snbl_ooc_clock.xdc
synth_design -top snbl_core -part $part -mode out_of_context -flatten_hierarchy rebuilt -generic G_FIFO_DEPTH=4096
report_utilization -file snbl_ooc_utilization.rpt
report_utilization -hierarchical -file snbl_ooc_hierarchical_utilization.rpt
report_timing_summary -file snbl_ooc_timing_summary.rpt
write_checkpoint -force snbl_core_ooc.dcp
set n36 [llength [get_cells -quiet -hierarchical -filter {REF_NAME =~ RAMB36*}]]
set n18 [llength [get_cells -quiet -hierarchical -filter {REF_NAME =~ RAMB18*}]]
set ram_bits [expr {$n36*36864+$n18*18432}]
set required_bits [expr {4096*136}]
puts "SNBL_PART=$part"
puts "SNBL_FIFO_DEPTH=4096"
puts "SNBL_RAMB36_COUNT=$n36"
puts "SNBL_RAMB18_COUNT=$n18"
puts "SNBL_BRAM_PHYSICAL_BITS=$ram_bits"
puts "SNBL_FIFO_LOGICAL_BITS=$required_bits"
if {$ram_bits < $required_bits} {
    error "Insufficient inferred block RAM capacity for full-depth FIFO"
}
puts "PHASE3_SNBL_OOC_SYNTHESIS_PASS"
