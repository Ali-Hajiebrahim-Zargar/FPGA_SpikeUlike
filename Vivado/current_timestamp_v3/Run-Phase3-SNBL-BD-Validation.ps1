param([string]$VivadoBin='C:/Xilinx/2025.1/Vivado/bin',[string]$HpuRepo='C:/FPGA/HPU_Core',[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
if (Test-Path $Output) { throw 'Output directory must be new' }
$Output=[IO.Path]::GetFullPath($Output)
$HpuRepo=[IO.Path]::GetFullPath($HpuRepo)
$vivado=Join-Path $VivadoBin 'vivado.bat'
if (!(Test-Path $vivado)) { throw "Missing $vivado" }
if (!(Test-Path $HpuRepo)) { throw "Missing HPU repository: $HpuRepo" }
# Keep the existing Phase 1 acknowledgement guard; never set it here.
if ($env:XU5_AH13_DEBUG_CONFIRMED -ne '1') { throw 'Existing AH13 verification acknowledgement missing (XU5_AH13_DEBUG_CONFIRMED=1). See prior validated board setup.' }
New-Item -ItemType Directory -Path $Output | Out-Null
Push-Location $Output
try {
    # -tclargs consumes the remaining arguments; keep all Vivado options first.
    $vivadoArgs=@('-mode','batch','-log','snbl_bd.log','-journal','snbl_bd.jou','-source',(Join-Path $PSScriptRoot 'validate_snbl_isolated_bd.tcl'),'-tclargs',(Join-Path $Output 'project'),$HpuRepo)
    & $vivado @vivadoArgs
    if ($LASTEXITCODE -ne 0) { throw "Vivado BD validation failed: $LASTEXITCODE" }
    foreach ($marker in @('PHASE3_HPU_TIMESTAMP_CONNECTIVITY_PASS','PHASE3_SNBL_ISOLATED_BD_VALIDATION_PASS')) {
        if (!(Select-String -Path 'snbl_bd.log' -Pattern ('^'+[regex]::Escape($marker)+'\s*
    if (Select-String -Path 'snbl_bd.log' -Pattern '^\s*ERROR:' -Quiet) { throw 'Vivado reported errors' }
    Write-Host "REPORT_DIRECTORY=$Output"
    Write-Host 'PHASE3_SNBL_BD_GATE_PASS'
} finally { Pop-Location }
) -Quiet)) { throw "Missing $marker" }
    }
    if (Select-String -Path 'snbl_bd.log' -Pattern '^\s*CRITICAL WARNING:' -Quiet) { throw 'Vivado reported critical warnings; review before proceeding' }
    if (Select-String -Path 'snbl_bd.log' -Pattern '^\s*ERROR:' -Quiet) { throw 'Vivado reported errors' }
    Write-Host "REPORT_DIRECTORY=$Output"
    Write-Host 'PHASE3_SNBL_BD_GATE_PASS'
} finally { Pop-Location }
