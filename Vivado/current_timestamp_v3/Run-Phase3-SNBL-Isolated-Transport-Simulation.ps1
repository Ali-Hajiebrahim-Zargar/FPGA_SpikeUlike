param([string]$VivadoBin='C:/Xilinx/2025.1/Vivado/bin',[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
if (Test-Path $Output) { throw 'Simulation output directory must be new' }
$Output = [IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Path $Output | Out-Null
function Invoke-Xilinx([string]$Tool,[string[]]$Arguments) {
    $exe = Join-Path $VivadoBin ($Tool + '.bat')
    if (!(Test-Path $exe)) { throw "Missing $exe" }
    & $exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed: $LASTEXITCODE" }
}
Push-Location $Output
try {
    $names=@('global_timestamp_64','snbl_rx_decoder','snbl_event_fifo','snbl_rx_buffered','snbl_pin_controller','snbl_address_mapper','snbl_control_backend','axis_snbl_command_interface','axis_snbl_telemetry_adapter','snbl_core','snbl_bd_isolated','axis_cmd_packet_router','axis_telemetry_data_manager')
    $sources=@($names | ForEach-Object { Join-Path $PSScriptRoot ("src/"+$_+".vhd") })
    $sources+=Join-Path $PSScriptRoot 'sim/tb_snbl_isolated_transport.vhd'
    Invoke-Xilinx 'xvhdl' (@('--2008')+$sources)
    foreach ($t in @(
        @{Name='tb_snbl_isolated_transport';Marker='SNBL_ISOLATED_TRANSPORT_TEST_PASS'}
    )) {
        Invoke-Xilinx 'xelab' @('--debug','typical',('work.'+$t.Name),'-s',$t.Name)
        $batch=$t.Name+'.tcl';$log=$t.Name+'.log'
        Set-Content -Encoding Ascii $batch @('run 200 us','quit')
        Invoke-Xilinx 'xsim' @($t.Name,'-tclbatch',$batch,'-log',$log)
        if ((Get-Content -LiteralPath $log) -cnotcontains ('Note: '+$t.Marker)) { throw "Missing pass marker in $log" }
        if (Select-String -Path $log -Pattern '(?i)\b(Failure:|Fatal:|ERROR:)' -Quiet) { throw "Simulation error in $log" }
    }
    Write-Host 'PHASE3_SNBL_ISOLATED_TRANSPORT_SIMULATION_PASS'
} finally { Pop-Location }
