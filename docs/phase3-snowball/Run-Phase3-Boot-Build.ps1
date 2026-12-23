param(
    [Parameter(Mandatory=$true)][string]$FpgaArtifacts,
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Phase2Workspace='C:/p2v_1215_181605_995',
    [string]$VitisBin='C:/Xilinx/2025.1/Vitis/bin',
    [switch]$ResumePlatform
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$FpgaArtifacts=(Resolve-Path $FpgaArtifacts).Path
$Output=[IO.Path]::GetFullPath($Output)
if ($ResumePlatform) {
    if (!(Test-Path -LiteralPath $Output -PathType Container)) { throw 'Resume output missing' }
} elseif (Test-Path -LiteralPath $Output) { throw 'Output must be new' }
$bit=Join-Path $FpgaArtifacts 'Mercury_XU5_Phase3.bit'
$xsa=Join-Path $FpgaArtifacts 'Mercury_XU5_Phase3.xsa'
$expectedBit='9D4EEB1A957E02149CB85B1365053B843B36E415AC0DA70EACB2ECF69551956A'
$expectedXsa='C115F2B9085A274188B3F49C830094F2B544F8C1BE6CD67D11EF27A35560B73C'
if ((Get-FileHash -LiteralPath $bit).Hash -ne $expectedBit -or (Get-FileHash -LiteralPath $xsa).Hash -ne $expectedXsa) { throw 'FPGA artifact hash mismatch' }
$oldInclude=Join-Path $Phase2Workspace 'platform/export/platform/sw/standalone_psu_cortexa53_0/include/lwipopts.h'
if (!(Test-Path $oldInclude)) { throw "Missing validated Phase2 reference: $oldInclude" }
$vitis=Join-Path $VitisBin 'vitis.bat'
if (!(Test-Path $vitis)) { throw "Missing $vitis" }
$bootgen=$null
foreach ($candidate in @((Join-Path $VitisBin 'bootgen.bat'),(Join-Path $VitisBin 'bootgen.exe'),'C:/Xilinx/2025.1/Vivado/bin/bootgen.bat','C:/Xilinx/2025.1/Vivado/bin/bootgen.exe')) {
    if (Test-Path -LiteralPath $candidate) { $bootgen=$candidate; break }
}
if (!$bootgen) { throw 'Bootgen 2025.1 executable not found' }
$ws=Join-Path $Output 'ws'
$release=Join-Path $Output 'release'
if ($ResumePlatform) {
    $platformLog=Join-Path $Output '01-platform.log'
    $ethernetLog=Join-Path $Output '02-ethernet.log'
    if (!(Test-Path -LiteralPath $platformLog) -or !(Test-Path -LiteralPath $ethernetLog)) { throw 'Missing prior stage logs' }
    if ((Get-Content -LiteralPath $platformLog) -cnotcontains 'PHASE3_PLATFORM_CREATED') { throw 'No completed platform creation' }
    $prior=Get-Content -LiteralPath $ethernetLog
    if ($prior -cnotcontains 'PHASE3_BSP_LIBRARY_SECTIONS_IMPORTED' -or ($prior -join "\n") -notmatch 'already in use' -or $prior -ccontains 'PHASE3_ETHERNET_BSP_READY') { throw 'Resume supported only after the reported workspace-lock failure' }
    if ((Test-Path -LiteralPath $release) -or (Test-Path -LiteralPath (Join-Path $Output '03-firmware.log')) -or (Test-Path -LiteralPath (Join-Path $ws 'lwip_echo_server'))) { throw 'Later build stage already exists; refusing this resume' }
    $bsp=Join-Path $ws 'platform/psu_cortexa53_0/standalone_psu_cortexa53_0/bsp'
    if (!(Test-Path -LiteralPath $bsp -PathType Container)) { throw 'Application BSP missing' }
    $backup=Join-Path $Output ('02-ethernet.before-resume-' + [guid]::NewGuid().ToString('N') + '.log')
    Copy-Item -LiteralPath $ethernetLog -Destination $backup
    Write-Host "PHASE3_RESUMING_PLATFORM=$ws"
} else {
    New-Item -ItemType Directory -Path $Output | Out-Null
}
$fw=Join-Path $root 'Vitis/timestamp_v3_uart_off'
$env:XU5_VITIS_WORKSPACE=$ws
$env:PHASE3_XSA=$xsa
$env:PHASE2_REFERENCE_WORKSPACE=$Phase2Workspace
$env:PHASE3_FIRMWARE_SOURCE=$fw
function Invoke-VitisStage([string]$Script,[string]$Marker,[string]$LogName) {
    $log=Join-Path $Output $LogName
    $saved=$ErrorActionPreference
    try {
        $ErrorActionPreference='Continue'
        & $vitis -s (Join-Path $PSScriptRoot $Script) 2>&1 | Tee-Object -FilePath $log
        $code=$LASTEXITCODE
    } finally { $ErrorActionPreference=$saved }
    if ($code -ne 0 -or (Get-Content -LiteralPath $log) -cnotcontains $Marker) { throw "Vitis stage failed: $Script" }
}
Push-Location $Output
try {
    if (!$ResumePlatform) {
        Invoke-VitisStage 'create_phase3_platform.py' 'PHASE3_PLATFORM_CREATED' '01-platform.log'
    }
    Invoke-VitisStage 'configure_phase3_ethernet.py' 'PHASE3_ETHERNET_BSP_READY' '02-ethernet.log'
    & (Join-Path $fw 'phy/Apply-XU5-PHY-Patch.ps1') -Workspace $ws -Install
    & (Join-Path $fw 'Disable-XU5-UART-Output.ps1') -Workspace $ws -Install
    & (Join-Path $root 'docs/phase2-release/Disable-Phase2-UART-Input.ps1') -Workspace $ws
    Invoke-VitisStage 'finish_phase3.py' 'PHASE3_VITIS_BUILD_PASS' '03-firmware.log'
    New-Item -ItemType Directory -Path $release | Out-Null
    Copy-Item -LiteralPath $bit,$xsa -Destination $release
    Copy-Item -LiteralPath (Join-Path $ws 'platform/export/platform/sw/boot/fsbl.elf') -Destination $release
    Copy-Item -LiteralPath (Join-Path $ws 'lwip_echo_server/build/lwip_echo_server.elf') -Destination $release
    foreach ($name in @('fsbl.elf','lwip_echo_server.elf','Mercury_XU5_Phase3.bit','Mercury_XU5_Phase3.xsa')) {
        if ((Get-Item -LiteralPath (Join-Path $release $name)).Length -le 0) { throw "Empty artifact: $name" }
    }
    Push-Location $release
    try {
        @'
the_ROM_image:
{
    [bootloader, destination_cpu=a53-0] fsbl.elf
    [destination_device=pl] Mercury_XU5_Phase3.bit
    [destination_cpu=a53-0, exception_level=el-3] lwip_echo_server.elf
}
'@ | Set-Content -LiteralPath 'phase3.bif' -Encoding ASCII
        & $bootgen -arch zynqmp -image phase3.bif -o BOOT.BIN -w on
        if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath 'BOOT.BIN')) { throw 'Bootgen failed' }
        if ((Get-Item -LiteralPath 'BOOT.BIN').Length -le 0) { throw 'Empty BOOT.BIN' }
        & $bootgen -arch zynqmp -read BOOT.BIN | Tee-Object -FilePath 'bootgen-read.txt'
        if ($LASTEXITCODE -ne 0) { throw 'Bootgen header read failed' }
        $hashes=Get-FileHash -LiteralPath 'BOOT.BIN','fsbl.elf','Mercury_XU5_Phase3.bit','Mercury_XU5_Phase3.xsa','lwip_echo_server.elf' -Algorithm SHA256
        $hashes | Format-Table -AutoSize
        $hashes | ForEach-Object { "$($_.Hash)  $([IO.Path]::GetFileName($_.Path))" } | Set-Content -LiteralPath 'SHA256SUMS.txt' -Encoding ASCII
        Write-Host "PHASE3_BOOT_IMAGE=$release\BOOT.BIN"
        Write-Host 'PHASE3_BOOTGEN_BUILD_PASS'
    } finally { Pop-Location }
} finally { Pop-Location }
