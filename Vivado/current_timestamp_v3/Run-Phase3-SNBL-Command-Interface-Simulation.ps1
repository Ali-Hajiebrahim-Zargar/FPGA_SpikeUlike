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
    Invoke-Xilinx 'xvhdl' @('--2008',(Join-Path $PSScriptRoot 'src/axis_snbl_command_interface.vhd'),(Join-Path $PSScriptRoot 'sim/tb_axis_snbl_command_interface.vhd'))
    Invoke-Xilinx 'xelab' @('--debug','typical','work.tb_axis_snbl_command_interface','-s','tb_axis_snbl_command_interface')
    Set-Content -Encoding Ascii 'snbl_ctrl.tcl' @('run 100 us','quit')
    Invoke-Xilinx 'xsim' @('tb_axis_snbl_command_interface','-tclbatch','snbl_ctrl.tcl','-log','snbl_ctrl.log')
    if (!(Select-String -Path 'snbl_ctrl.log' -SimpleMatch 'SNBL_COMMAND_INTERFACE_TEST_PASS' -Quiet)) { throw 'Missing pass marker' }
    if (Select-String -Path 'snbl_ctrl.log' -Pattern '(?i)\b(Failure:|Fatal:|ERROR:)' -Quiet) { throw 'Simulation error' }
    Write-Host 'PHASE3_SNBL_COMMAND_INTERFACE_SIMULATION_PASS'
} finally { Pop-Location }
