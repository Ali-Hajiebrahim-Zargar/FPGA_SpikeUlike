# Patch the generated Vitis 2025.1 UART driver, not the hardware UART mapping.
# Default dry-run. Idempotent; refuse unknown implementations; keep backups.
[CmdletBinding()]
param([string]$Workspace = "C:/v3p1vitis", [switch]$Install)
$ErrorActionPreference = "Stop"
$root = Join-Path $Workspace "platform"
$drivers = @(
    "$root/psu_cortexa53_0/standalone_psu_cortexa53_0/bsp/libsrc/uartps/src/xuartps_hw.c",
    "$root/zynqmp_fsbl/zynqmp_fsbl_bsp/libsrc/uartps/src/xuartps_hw.c"
)
$phy = "$root/psu_cortexa53_0/standalone_psu_cortexa53_0/bsp/libsrc/lwip220/src/lwip-2.2.0/contrib/ports/xilinx/netif/xemacpsif_physpeed.c"
$expected = "8258C184250C98F576E69EEA9148F89DD34B356BF48A8C3E097266716CD32648"
if ((Get-FileHash -LiteralPath $phy -Algorithm SHA256).Hash -ne $expected) { throw "PHY patch missing or changed" }
$old = 'void\s+outbyte\s*\(\s*char\s+c\s*\)\s*\{\s*XUartPs_SendByte\s*\(\s*STDOUT_BASEADDRESS\s*,\s*c\s*\)\s*;\s*\}'
$new = 'void\s+outbyte\s*\(\s*char\s+c\s*\)\s*\{\s*\(void\)c;\s*\}'
$enc = [Text.Encoding]::GetEncoding(28591)
$plan = @()
foreach ($file in $drivers) {
    $source = $enc.GetString([IO.File]::ReadAllBytes($file))
    if ([regex]::Matches($source,$new).Count -eq 1 -and [regex]::Matches($source,$old).Count -eq 0) { Write-Host "ALREADY_PATCHED: $file"; continue }
    if ([regex]::Matches($source,$old).Count -ne 1 -or [regex]::Matches($source,$new).Count -ne 0) { throw "Unexpected outbyte: $file" }
    $nl = if ($source.Contains("`r`n")) { "`r`n" } else { "`n" }
    $modified = [regex]::Replace($source,$old,("void outbyte(char c) {" + $nl + "    (void)c;" + $nl + "}"))
    $plan += @{File=$file; Text=$modified; Hash=(Get-FileHash -LiteralPath $file).Hash; Backup="$file.before-uart-off-$([guid]::NewGuid().ToString('N')).bak"}
    Write-Host "CANDIDATE: $file"
}
if (!$Install) { Write-Host "UART_OFF_DRY_RUN_PASS"; return }
$backed = @()
try {
    foreach ($item in $plan) {
        if ((Get-FileHash -LiteralPath $item.File).Hash -ne $item.Hash) { throw "Source changed: $($item.File)" }
        Copy-Item -LiteralPath $item.File -Destination $item.Backup
        if ((Get-FileHash -LiteralPath $item.Backup).Hash -ne $item.Hash) { throw "Backup mismatch" }
        $backed += $item
        [IO.File]::WriteAllBytes($item.File,$enc.GetBytes($item.Text))
        if ([regex]::Matches($enc.GetString([IO.File]::ReadAllBytes($item.File)),$new).Count -ne 1) { throw "Patch verification failed" }
        Write-Host "PATCHED: $($item.File)"
        Write-Host "BACKUP: $($item.Backup)"
    }
    if ((Get-FileHash -LiteralPath $phy).Hash -ne $expected) { throw "PHY patch changed" }
} catch {
    foreach ($item in $backed) { Copy-Item -LiteralPath $item.Backup -Destination $item.File -Force }
    throw
}
Write-Host "PHASE1_UART_OUTBYTE_DISABLED"
