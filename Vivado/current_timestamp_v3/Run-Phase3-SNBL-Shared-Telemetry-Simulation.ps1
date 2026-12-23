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
    Invoke-Xilinx 'xvhdl' @('--2008',(Join-Path $PSScriptRoot 'src/axis_telemetry_data_manager.vhd'),(Join-Path $PSScriptRoot 'src/axis_snbl_telemetry_adapter.vhd'),(Join-Path $PSScriptRoot 'sim/tb_telemetry_manager_timestamp_v4.vhd'),(Join-Path $PSScriptRoot 'sim/tb_snbl_shared_telemetry.vhd'))
    foreach ($t in @(
        @{Name='tb_telemetry_manager_timestamp_v4';Marker='TELEMETRY_MANAGER_V4_TEST_PASS'},
        @{Name='tb_snbl_shared_telemetry';Marker='SNBL_SHARED_TELEMETRY_TEST_PASS'}
    )) {
        Invoke-Xilinx 'xelab' @('--debug','typical',('work.'+$t.Name),'-s',$t.Name)
        $batch=$t.Name+'.tcl';$log=$t.Name+'.log'
        Set-Content -Encoding Ascii $batch @('run 100 us','quit')
        Invoke-Xilinx 'xsim' @($t.Name,'-tclbatch',$batch,'-log',$log)
        if (!(Select-String -Path $log -SimpleMatch $t.Marker -Quiet)) { throw "Missing pass marker in $log" }
        if (Select-String -Path $log -Pattern '(?i)\b(Failure:|Fatal:|ERROR:)' -Quiet) { throw "Simulation error in $log" }
    }
    Write-Host 'PHASE3_SNBL_SHARED_TELEMETRY_SIMULATION_PASS'
} finally { Pop-Location }
