param([Parameter(Mandatory=$true)][string]$Upstream,[Parameter(Mandatory=$true)][string]$Output,[switch]$VerifyExisting)
$ErrorActionPreference='Stop'
$pin='c4599a5f6c438788329e034e389e806f71ab9554'
$Output=[IO.Path]::GetFullPath($Output)
$Upstream=[IO.Path]::GetFullPath($Upstream)
$patch=Join-Path $PSScriptRoot 'patches/hpu_phase2_timestamp.patch'
if (!(Test-Path $patch -PathType Leaf)) { throw 'Missing checked-in full HPU timestamp patch' }
if ($VerifyExisting) {
    if (!(Test-Path $Output -PathType Container)) { throw 'Existing HPU worktree not found' }
} else {
    if (Test-Path $Output) { throw 'Output must not exist; keep existing HPU trees intact' }
    git -C $Upstream worktree add --detach $Output $pin
    if ($LASTEXITCODE -ne 0) { throw 'Cannot create pinned HPU worktree' }
    git -C $Output apply --check --whitespace=error $patch
    if ($LASTEXITCODE -ne 0) { throw 'Full timestamp patch preflight failed; no patch applied' }
    git -C $Output apply --whitespace=error $patch
    if ($LASTEXITCODE -ne 0) { throw 'Full timestamp patch failed' }
}
# Vivado-generated XCI uses CRLF. Permit CR only at end of line,
# retaining the other default whitespace checks for this invocation.
git -C $Output -c core.whitespace=cr-at-eol diff --check
if ($LASTEXITCODE -ne 0) { throw 'HPU patch diff check failed' }
git -C $Output -c core.whitespace=cr-at-eol apply --reverse --check $patch
if ($LASTEXITCODE -ne 0) { throw 'Full patch verification failed' }
$head=git -C $Output rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $head -ne $pin) { throw 'HPU base commit mismatch' }
$xml=Get-Content -Raw (Join-Path $Output 'component.xml')
foreach ($port in @('GlobalTime_i','EventTime_o','EventValid_o')) {
    if ($xml -notmatch ('<spirit:name>'+[regex]::Escape($port)+'</spirit:name>')) { throw "Missing packaged HPU port $port" }
}
$axilite=Get-Content -Raw (Join-Path $Output 'src/hdl/neuserial_lib/axilite.vhd')
if ($axilite -notmatch 'i_RX_CNFG_reg\s*<=\s*x"140A0203"\s*;') { throw 'HPU reset default mismatch' }
git -C $Output diff --stat
Write-Host "HPU_BASE=$head"
Write-Host "HPU_TIMESTAMP_WORKTREE=$Output"
Write-Host 'PHASE3_HPU_TIMESTAMP_PREPARATION_PASS'
