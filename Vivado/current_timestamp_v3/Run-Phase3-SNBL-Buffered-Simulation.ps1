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
    Invoke-Xilinx 'xvhdl' @('--2008',(Join-Path $PSScriptRoot 'src/global_timestamp_64.vhd'),(Join-Path $PSScriptRoot 'src/snbl_rx_decoder.vhd'),(Join-Path $PSScriptRoot 'src/snbl_event_fifo.vhd'),(Join-Path $PSScriptRoot 'src/snbl_rx_buffered.vhd'),(Join-Path $PSScriptRoot 'sim/tb_snbl_rx_buffered.vhd'))
    Invoke-Xilinx 'xelab' @('--debug','typical','work.tb_snbl_rx_buffered','-s','tb_snbl_rx_buffered')
    Set-Content -Encoding Ascii 'snbl_fifo.tcl' @('run 1 ms','quit')
    Invoke-Xilinx 'xsim' @('tb_snbl_rx_buffered','-tclbatch','snbl_fifo.tcl','-log','snbl_fifo.log')
    if (!(Select-String -Path 'snbl_fifo.log' -SimpleMatch 'SNBL_RX_BUFFERED_TEST_PASS' -Quiet)) { throw 'Missing pass marker' }
    if (Select-String -Path 'snbl_fifo.log' -Pattern '(?i)\b(Failure:|Fatal:|ERROR:)' -Quiet) { throw 'Simulation error' }
    Write-Host 'PHASE3_SNBL_BUFFERED_SIMULATION_PASS'
} finally { Pop-Location }
