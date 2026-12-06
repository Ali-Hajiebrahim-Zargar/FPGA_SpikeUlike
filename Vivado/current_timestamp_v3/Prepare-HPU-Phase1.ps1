param([Parameter(Mandatory=$true)][string]$Upstream,[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference = 'Stop'
$pin = 'c4599a5f6c438788329e034e389e806f71ab9554'
if (Test-Path $Output) { throw 'Output must not exist' }
git -C $Upstream worktree add --detach $Output $pin
if ($LASTEXITCODE -ne 0) { throw 'Cannot create pinned HPU worktree' }
$p = Join-Path $Output 'src/hdl/neuserial_lib/axilite.vhd'
$s = [IO.File]::ReadAllText($p)
$old = "i_RX_CNFG_reg       <= ( 25 => '1', 8 => '1',others => '0');"
$new = 'i_RX_CNFG_reg       <= x"140A0203";'
if ([regex]::Matches($s,[regex]::Escape($old)).Count -ne 1) { throw 'Unexpected upstream reset expression' }
[IO.File]::WriteAllText($p,$s.Replace($old,$new),[Text.UTF8Encoding]::new($false))
git -C $Output diff --check
if ($LASTEXITCODE -ne 0) { throw 'HPU patch failed diff check' }
Write-Host "HPU Phase 1 worktree prepared: $Output"
