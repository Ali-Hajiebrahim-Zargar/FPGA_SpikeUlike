param([Parameter(Mandatory=$true)][string]$Workspace)
$ErrorActionPreference = 'Stop'
$Drivers = @(
    (Join-Path $Workspace 'platform/psu_cortexa53_0/standalone_psu_cortexa53_0/bsp/libsrc/uartps/src/xuartps_hw.c'),
    (Join-Path $Workspace 'platform/zynqmp_fsbl/zynqmp_fsbl_bsp/libsrc/uartps/src/xuartps_hw.c')
)
$Latin1 = [Text.Encoding]::GetEncoding(28591)
$Old = 'char\s+inbyte\s*\(\s*void\s*\)\s*\{\s*return\s+XUartPs_RecvByte\s*\(\s*STDIN_BASEADDRESS\s*\)\s*;\s*\}'
$New = 'char\s+inbyte\s*\(\s*void\s*\)\s*\{\s*return\s+0\s*;\s*\}'
$TX = 'void\s+outbyte\s*\(\s*char\s+c\s*\)\s*\{\s*\(void\)c;\s*\}'
$Changes = @{}
# Validate both files before modifying either.
foreach ($Driver in $Drivers) {
    $Text = $Latin1.GetString([IO.File]::ReadAllBytes($Driver))
    if ($Text -notmatch $TX) { throw "Apply existing UART output patch first: $Driver" }
    if ($Text -notmatch $New) {
        if ([regex]::Matches($Text,$Old).Count -ne 1) { throw "Unrecognized UART RX implementation: $Driver" }
        $Changes[$Driver] = [regex]::Replace($Text,$Old,'char inbyte(void) { return 0; }')
    }
}
foreach ($Driver in $Changes.Keys) {
    Copy-Item -LiteralPath $Driver -Destination ($Driver + '.before-phase2-rx-' + [guid]::NewGuid().ToString('N') + '.bak')
    [IO.File]::WriteAllBytes($Driver,$Latin1.GetBytes($Changes[$Driver]))
}
foreach ($Driver in $Drivers) {
    $Text = $Latin1.GetString([IO.File]::ReadAllBytes($Driver))
    if ($Text -notmatch $TX -or $Text -notmatch $New) { throw "UART TX/RX verification failed: $Driver" }
    Write-Host "UART_TX_RX_DISABLED=$Driver"
}
