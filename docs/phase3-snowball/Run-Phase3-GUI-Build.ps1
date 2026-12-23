param(
    [string]$Qt='C:\Qt\6.12.0\mingw_64',
    [string]$MinGW='C:\Qt\Tools\mingw1310_64\bin',
    [string]$Boost='C:\SpikeUlike_GUI\Dependencies\Boost_Install',
    [Parameter(Mandatory=$true)][string]$Output
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$Output=[IO.Path]::GetFullPath($Output)
if (Test-Path -LiteralPath $Output) { throw 'Output must be new' }
foreach ($p in @("$Qt\bin\windeployqt.exe","$MinGW\g++.exe",$Boost,'C:\Qt\Tools\Ninja')) {
    if (!(Test-Path -LiteralPath $p)) { throw "Missing build dependency: $p" }
}
$env:Path="$Qt\bin;$MinGW;C:\Qt\Tools\Ninja;$env:Path"
$build=Join-Path $Output 'build'
$dist=Join-Path $Output 'release'
& cmake -S $root -B $build -G Ninja "-DCMAKE_CXX_COMPILER=$MinGW\g++.exe" "-DCMAKE_PREFIX_PATH=$Qt;$Boost" -DCMAKE_BUILD_TYPE=Release -DXU5_BUILD_GUI=ON -DXU5_BUILD_CLI=ON -DXU5_WEB_CHIP_EDITOR=OFF -DXU5_BUILD_BENCHMARKS=OFF -DBUILD_TESTING=ON
if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }
& cmake --build $build --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'Compile failed' }
& ctest --test-dir $build --output-on-failure --no-tests=error
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
$exe=Join-Path $build 'bin/Mercury_XU5_GUI.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Missing executable' }
New-Item -ItemType Directory -Path $dist | Out-Null
Copy-Item -LiteralPath $exe -Destination $dist
$exe=Join-Path $dist 'Mercury_XU5_GUI.exe'
& "$Qt\bin\windeployqt.exe" --release --compiler-runtime $exe
if ($LASTEXITCODE -ne 0) { throw 'Runtime deployment failed' }
$hash=Get-FileHash -LiteralPath $exe -Algorithm SHA256
$hash | Format-List
Write-Host "PHASE3_GUI_EXE=$exe"
Write-Host 'PHASE3_GUI_BUILD_PASS'
