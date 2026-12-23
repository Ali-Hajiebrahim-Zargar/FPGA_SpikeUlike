param([string]$VivadoBin='C:/Xilinx/2025.1/Vivado/bin',[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
if (Test-Path $Output) { throw 'Synthesis output directory must be new' }
$Output = [IO.Path]::GetFullPath($Output)
$vivado=Join-Path $VivadoBin 'vivado.bat'
if (!(Test-Path $vivado)) { throw "Missing $vivado" }
New-Item -ItemType Directory -Path $Output | Out-Null
Push-Location $Output
try {
    & $vivado -mode batch -source (Join-Path $PSScriptRoot 'synth_snbl_core_ooc.tcl') -log snbl_ooc.log -journal snbl_ooc.jou
    if ($LASTEXITCODE -ne 0) { throw "Vivado synthesis failed: $LASTEXITCODE" }
    if (!(Select-String -Path 'snbl_ooc.log' -SimpleMatch 'PHASE3_SNBL_OOC_SYNTHESIS_PASS' -Quiet)) { throw 'Missing synthesis pass marker' }
    if (Select-String -Path 'snbl_ooc.log' -Pattern '^\s*ERROR:' -Quiet) { throw 'Vivado reported errors' }
    foreach ($file in @('snbl_ooc_utilization.rpt','snbl_ooc_hierarchical_utilization.rpt','snbl_ooc_timing_summary.rpt','snbl_core_ooc.dcp')) {
        if (!(Test-Path $file)) { throw "Missing $file" }
    }
    Write-Host '=== SNBL resource summary ==='
    Get-Content 'snbl_ooc_utilization.rpt' | Select-String -Pattern 'CLB LUTs|CLB Registers|Block RAM Tile|RAMB36|RAMB18|DSPs'
    Write-Host "REPORT_DIRECTORY=$Output"
    Write-Host 'PHASE3_SNBL_SYNTHESIS_GATE_PASS'
} finally { Pop-Location }
