param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$VivadoBin='C:/Xilinx/2025.1/Vivado/bin',
    [string]$HpuRepo='C:/FPGA/HPU_Core_Phase3_TS_20261223',
    [string]$EnclustraRepo='C:/FPGA/Mercury_XU5_PE1_Reference_Design'
)
$ErrorActionPreference='Stop'
$Output=[IO.Path]::GetFullPath($Output)
if (Test-Path $Output) { throw 'Output must be new' }
$Vivado=Join-Path $VivadoBin 'vivado.bat'
if (!(Test-Path $Vivado)) { throw "Missing $Vivado" }
$enHead=git -C $EnclustraRepo rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $enHead -ne 'e0be68be701cb4f48b0fc043bb6f7fcc881499e3') { throw 'Enclustra reference revision mismatch' }
$enDirty=git -C $EnclustraRepo status --porcelain --untracked-files=no
if ($LASTEXITCODE -ne 0 -or $enDirty) { throw 'Enclustra reference has tracked modifications' }
& (Join-Path $PSScriptRoot 'Prepare-HPU-Phase3.ps1') -Upstream 'C:/FPGA/HPU_Core' -Output $HpuRepo -VerifyExisting
if ($LASTEXITCODE -ne 0) { throw 'HPU verification failed' }
New-Item -ItemType Directory -Path $Output | Out-Null
$project=Join-Path $Output 'project'
$release=Join-Path $Output 'artifacts'
$env:XU5_AH13_DEBUG_CONFIRMED='1'
$env:XU5_SNBL_PHYSICAL_BUILD='1'
Push-Location $Output
try {
    & $Vivado -mode batch -log prepare.log -journal prepare.jou -source (Join-Path $PSScriptRoot 'rebuild_project_from_repo.tcl') -tclargs $project $HpuRepo $EnclustraRepo
    if ($LASTEXITCODE -ne 0) { throw 'Project preparation failed' }
    $lines=Get-Content -LiteralPath 'prepare.log'
    foreach ($marker in @('PHASE3_SNBL_PHYSICAL_BD_CONNECTED','PHASE3_SNBL_CONSTRAINTS_REGISTERED')) {
        if ($lines -cnotcontains $marker) { throw "Missing $marker" }
    }
    if (Select-String -Path 'prepare.log' -Pattern '^\s*(ERROR:|CRITICAL WARNING:)' -Quiet) { throw 'Project preparation diagnostic gate failed' }
    $xpr=Join-Path $project 'XU5_TIMESTAMP_V3_BD_CHECK.xpr'
    if (!(Test-Path $xpr)) { throw "Missing $xpr" }
    & $Vivado -mode batch -log implementation.log -journal implementation.jou -source (Join-Path $PSScriptRoot 'build_fpga_phase3.tcl') -tclargs $xpr $release
    if ($LASTEXITCODE -ne 0) { throw 'Implementation failed' }
    if ((Get-Content -LiteralPath 'implementation.log') -cnotcontains 'PHASE3_FPGA_BUILD_PASS') { throw 'Implementation marker missing' }
    foreach ($name in @('Mercury_XU5_Phase3.bit','Mercury_XU5_Phase3.xsa','timing.rpt','drc.rpt','cdc.rpt')) {
        if (!(Test-Path (Join-Path $release $name))) { throw "Missing $name" }
    }
    Get-FileHash (Join-Path $release 'Mercury_XU5_Phase3.bit'),(Join-Path $release 'Mercury_XU5_Phase3.xsa') -Algorithm SHA256
    Write-Host "PHASE3_BUILD_DIRECTORY=$Output"
    Write-Host 'PHASE3_FPGA_ARTIFACTS_PASS'
} finally {
    Remove-Item Env:XU5_SNBL_PHYSICAL_BUILD -ErrorAction SilentlyContinue
    Pop-Location
}
