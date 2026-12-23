if {$argc != 2} {error "Expected project and release paths"}
set proj [file normalize [lindex $argv 0]]
set release [file normalize [lindex $argv 1]]
file mkdir $release
open_project $proj
update_compile_order -fileset sources_1
set bd [get_files -quiet Mercury_XU5.bd]
if {[llength $bd] != 1} {error "Missing BD"}
generate_target all $bd
launch_runs synth_1 -jobs 8
wait_on_run synth_1
if {[get_property PROGRESS [get_runs synth_1]] ne "100%"} {error "Synthesis incomplete"}
launch_runs impl_1 -to_step route_design -jobs 8
wait_on_run impl_1
if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {error "Route incomplete"}
if {![string match "*Complete*" [get_property STATUS [get_runs impl_1]]]} {error "Route status failed"}
open_run impl_1
report_utilization -file [file join $release utilization.rpt]
report_timing_summary -delay_type min_max -report_unconstrained -file [file join $release timing.rpt]
report_route_status -file [file join $release route.rpt]
report_drc -file [file join $release drc.rpt]
report_methodology -file [file join $release methodology.rpt]
report_cdc -file [file join $release cdc.rpt]
set snbl_ports [get_ports -quiet SNBL_*]
if {[llength $snbl_ports] != 19} {error "Expected 19 physical SNBL ports, found [llength $snbl_ports]"}
foreach port $snbl_ports {
    if {[get_property IOSTANDARD $port] ne "LVCMOS18" || [get_property PACKAGE_PIN $port] eq ""} {
        error "Invalid SNBL port constraints: $port"
    }
}
puts "PHASE3_SNBL_PHYSICAL_PORTS=19"
check_timing -verbose -file [file join $release check_timing.rpt]
foreach d {max min} {
    set p [get_timing_paths -quiet -delay_type $d -max_paths 1]
    if {[llength $p] != 1} {error "No constrained $d timing path"}
    set slack [get_property SLACK $p]
    puts "PHASE3_${d}_SLACK=$slack"
    if {$slack < 0} {error "Negative $d slack"}
}
set f [open [file join $release check_timing.rpt] r]
set check [read $f]
close $f
foreach name {loops latch_loops no_clock unconstrained_internal_endpoints} {
    if {![regexp [format {checking %s\s*\(0\)} $name] $check]} {error "Timing check failed: $name"}
}
foreach violation [get_drc_violations -quiet] {
    set severity [string tolower [get_property SEVERITY $violation]]
    if {$severity eq "error" || $severity eq "critical warning"} {error "DRC gate failed: $violation"}
}
set f [open [file join $release timing.rpt] r]
set timing [read $f]
close $f
if {![string match "*All user specified timing constraints are met*" $timing]} {error "Timing constraints not met"}
write_checkpoint -force [file join $release routed.dcp]
close_design
launch_runs impl_1 -to_step write_bitstream -jobs 8
wait_on_run impl_1
if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {error "Bitstream incomplete"}
set bits [glob -nocomplain -directory [get_property DIRECTORY [get_runs impl_1]] *.bit]
if {[llength $bits] != 1} {error "Expected one bitstream"}
file copy -force [lindex $bits 0] [file join $release Mercury_XU5_Phase3.bit]
open_run impl_1
write_hw_platform -fixed -include_bit -force -file [file join $release Mercury_XU5_Phase3.xsa]
puts "PHASE3_FPGA_BUILD_PASS"
close_project
