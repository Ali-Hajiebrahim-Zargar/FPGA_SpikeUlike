# Reproduce the exact tested source modification; default dry-run.
[CmdletBinding()]
param([string]$Workspace = "C:\v3vitis", [switch]$Install)
$ErrorActionPreference = "Stop"
$stock = "B45BAD2D4C9E2543DB7EC8E70B7B450633D748DE749B8E67DC4F27894A63430D"
$patched = "8258C184250C98F576E69EEA9148F89DD34B356BF48A8C3E097266716CD32648"
$patchHash = "DDD8924E78885C45513376251EE0EAAC0543CFC8008F804DE210C4702CF90632"
$driver = Join-Path $Workspace "platform\psu_cortexa53_0\standalone_psu_cortexa53_0\bsp\libsrc\lwip220\src\lwip-2.2.0\contrib\ports\xilinx\netif\xemacpsif_physpeed.c"
$patch = Join-Path $PSScriptRoot "xu5_ksz9031_phy.patch"
if (!(Test-Path -LiteralPath $driver -PathType Leaf)) { throw "Driver missing: $driver" }
$before = (Get-FileHash -LiteralPath $driver -Algorithm SHA256).Hash
if ($before -eq $patched) { Write-Host "PHY_PATCH_ALREADY_INSTALLED"; return }
if ($before -ne $stock) { throw "Unrecognized stock driver SHA256: $before" }
$scratch = Join-Path ([System.IO.Path]::GetTempPath()) ("xu5-phy-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $scratch | Out-Null
try {
    # Git checkout on Windows may convert LF to CRLF. Normalize only the ASCII patch.
    $localPatch = Join-Path $scratch "xu5.patch"
    $patchText = [System.IO.File]::ReadAllText($patch).Replace([string][char]13 + [char]10, [string][char]10)
    [System.IO.File]::WriteAllText($localPatch, $patchText, [System.Text.Encoding]::ASCII)
    if ((Get-FileHash -LiteralPath $localPatch -Algorithm SHA256).Hash -ne $patchHash) { throw "Patch hash mismatch" }
    # The original unified diff has a different destination filename.
    $candidate = Join-Path $scratch "xemacpsif_physpeed_XU5_KSZ9031.c"
    Copy-Item -LiteralPath $driver -Destination $candidate
    & git -c core.autocrlf=false -c core.eol=lf -C $scratch apply --no-index -p0 --whitespace=nowarn $localPatch
    if ($LASTEXITCODE -ne 0) { throw "Patch application failed" }
    # Preserve all byte values while normalizing line endings as in the successful manual audit.
    $latin1 = [Text.Encoding]::GetEncoding(28591)
    $candidateText = $latin1.GetString([IO.File]::ReadAllBytes($candidate)).Replace("`r`n","`n")
    [IO.File]::WriteAllBytes($candidate,$latin1.GetBytes($candidateText))
    if ((Get-FileHash -LiteralPath $candidate -Algorithm SHA256).Hash -ne $patched) { throw "Candidate hash mismatch" }
    Write-Host "PHY_PATCH_CANDIDATE_HASH_VERIFIED=$patched"
    if ($Install) {
        if ((Get-FileHash -LiteralPath $driver -Algorithm SHA256).Hash -ne $stock) { throw "Source changed during preparation" }
        $backup = "$driver.before-xu5-phy-$(Get-Date -Format yyyyMMdd_HHmmss)-$([guid]::NewGuid().ToString('N')).bak"
        Copy-Item -LiteralPath $driver -Destination $backup
        if ((Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -ne $stock) { throw "Backup verification failed" }
        Write-Host "BACKUP_VERIFIED=$backup"
        try {
            Copy-Item -LiteralPath $candidate -Destination $driver -Force
            if ((Get-FileHash -LiteralPath $driver -Algorithm SHA256).Hash -ne $patched) { throw "Installed hash mismatch" }
        } catch {
            Copy-Item -LiteralPath $backup -Destination $driver -Force
            if ((Get-FileHash -LiteralPath $driver -Algorithm SHA256).Hash -ne $stock) { throw "RESTORE_FAILED: $backup" }
            throw
        }
        Write-Host "PHY_PATCH_INSTALLED"
    } else {
        Write-Host "DRY_RUN_PASS: BSP not modified"
    }
} finally {
    Remove-Item -LiteralPath $scratch -Recurse -Force
}
