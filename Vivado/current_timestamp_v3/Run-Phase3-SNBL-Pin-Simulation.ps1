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
    Invoke-Xilinx 'xvhdl' @('--2008',(Join-Path $PSScriptRoot 'src/snbl_pin_controller.vhd'),(Join-Path $PSScriptRoot 'sim/tb_snbl_pin_controller.vhd'))
    Invoke-Xilinx 'xelab' @('--debug','typical','work.tb_snbl_pin_controller','-s','tb_snbl_pin_controller')
    Set-Content -Encoding Ascii 'snbl_pin.tcl' @('run 10 us','quit')
    Invoke-Xilinx 'xsim' @('tb_snbl_pin_controller','-tclbatch','snbl_pin.tcl','-log','snbl_pin.log')
    if (!(Select-String -Path 'snbl_pin.log' -SimpleMatch 'SNBL_PIN_CONTROLLER_TEST_PASS' -Quiet)) { throw 'Missing pass marker' }
    if (Select-String -Path 'snbl_pin.log' -Pattern '(?i)\b(Failure:|Fatal:|ERROR:)' -Quiet) { throw 'Simulation error' }
    Write-Host 'PHASE3_SNBL_PIN_SIMULATION_PASS'
} finally { Pop-Location }
