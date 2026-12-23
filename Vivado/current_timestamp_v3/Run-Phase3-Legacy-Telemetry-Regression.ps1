param([string]$VivadoBin='C:/Xilinx/2025.1/Vivado/bin',[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
if (Test-Path $Output) { throw 'Output directory must be new' }
$Output=[IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Path $Output | Out-Null
$Sources=@('global_timestamp_64','ad7266_axis_driver','ad7266_spi_sine_model','axis_hpu_control_bridge','axis_hpu_telemetry_adapter','axis_telemetry_data_manager')
$Tests=[ordered]@{
    'tb_global_timestamp_64'='GLOBAL_TIMESTAMP_TEST_PASS'
    'tb_adc_independent_sampling'='ADC_INDEPENDENT_SAMPLING_TEST_PASS'
    'tb_adc_status_bridge'='ADC_STATUS_BRIDGE_TEST_PASS'
    'tb_adc_telemetry_v4_integration'='ADC_TELEMETRY_V4_INTEGRATION_TEST_PASS'
    'tb_hpu_telemetry_timestamp'='HPU_TELEMETRY_TIMESTAMP_TEST_PASS'
    'tb_telemetry_manager_timestamp_v4'='TELEMETRY_MANAGER_V4_TEST_PASS'
}
function Invoke-Xilinx([string]$Tool,[string[]]$Arguments) {
    $exe=Join-Path $VivadoBin ($Tool+'.bat')
    if (!(Test-Path $exe -PathType Leaf)) { throw "Missing $exe" }
    & $exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed: $LASTEXITCODE" }
}
Push-Location $Output
try {
    $compile=@('--2008')
    foreach ($name in $Sources) { $compile += Join-Path $PSScriptRoot "src/$name.vhd" }
    foreach ($name in $Tests.Keys) { $compile += Join-Path $PSScriptRoot "sim/$name.vhd" }
    Invoke-Xilinx 'xvhdl' $compile
    @('run 250 us','quit') | Set-Content -LiteralPath 'regression_finite.tcl' -Encoding ASCII
    foreach ($name in $Tests.Keys) {
        Invoke-Xilinx 'xelab' @('--debug','typical',('work.'+$name),'-s',$name)
        $log=$name+'.log'
        Invoke-Xilinx 'xsim' @($name,'-tclbatch','regression_finite.tcl','-log',$log)
        $lines=Get-Content -LiteralPath $log
        if ($lines -cnotcontains ('Note: '+$Tests[$name])) { throw "Missing pass marker: $name" }
        if (Select-String -LiteralPath $log -Pattern '(?i)\b(Failure:|Fatal:|ERROR:)' -Quiet) { throw "Simulation error: $name" }
        Write-Host "SIM_PASS=$name"
    }
    Write-Host "SIMULATION_LOG_DIRECTORY=$Output"
    Write-Host 'PHASE3_LEGACY_TELEMETRY_REGRESSION_PASS'
} finally { Pop-Location }
