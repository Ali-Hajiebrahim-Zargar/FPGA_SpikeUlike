param([string]$VivadoBin='C:/Xilinx/2025.1/Vivado/bin',[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
if (Test-Path $Output) { throw 'Simulation output directory must be new' }
$Output = [IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Path $Output | Out-Null
$root = $PSScriptRoot
function Invoke-Xilinx([string]$Tool,[string[]]$Arguments) {
    $exe = Join-Path $VivadoBin ($Tool + '.bat')
    if (!(Test-Path $exe)) { throw "Missing $exe" }
    & $exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed: $LASTEXITCODE" }
}
Push-Location $Output
try {
    foreach ($t in @(
        @{Rtl='axis_cmd_packet_router'; Tb='tb_axis_cmd_packet_router'; Time='25 us'; Marker='TB_PASS_ROUTER'},
        @{Rtl='axis_spike_programmer'; Tb='tb_axis_spike_programmer'; Time='18 ms'; Marker='TB_PASS_SPIKE_3371'},
        @{Rtl='axis_hpu_control_bridge'; Tb='tb_axis_hpu_status_bridge'; Time='11 us'; Marker='TB_PASS_HPU_STATUS'}
    )) {
        $rtl = Join-Path $root ("src/" + $t.Rtl + ".vhd")
        $tb = Join-Path $root ("sim/" + $t.Tb + ".vhd")
        Invoke-Xilinx 'xvhdl' @('--2008',$rtl,$tb)
        Invoke-Xilinx 'xelab' @('--debug','typical',('work.'+$t.Tb),'-s',$t.Tb)
        $batch = Join-Path $Output ($t.Tb+'.tcl')
        $log = Join-Path $Output ($t.Tb+'.log')
        Set-Content -Encoding Ascii $batch @("run $($t.Time)",'quit')
        Invoke-Xilinx 'xsim' @($t.Tb,'-tclbatch',($t.Tb+'.tcl'),'-log',($t.Tb+'.log'))
        if (!(Select-String -Path $log -SimpleMatch $t.Marker -Quiet)) { throw "Missing pass marker in $log" }
        if (Select-String -Path $log -Pattern '(?i)\b(Failure:|Fatal:|ERROR:)' -Quiet) { throw "Simulation error in $log" }
    }
    Write-Host 'PHASE1_SIMULATIONS_PASS'
} finally { Pop-Location }
