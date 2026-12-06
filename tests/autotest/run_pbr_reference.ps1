<#
.SYNOPSIS
    Runs pbr_reference.cfg: builds the addon pack with the PBR reference materials
    (fixtures\make_pbr_reference.py, needs Python 3) as the hidden pack addons\90_pbr_reference of the game folder,
    shows it for the run and removes it afterwards. The pack also turns PBR rendering on, for this run only.
    (The file system lists files when the game starts, so the scenario cannot make the pack itself.)
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tests\autotest\run_pbr_reference.ps1
#>
param(
    [string] $Scenario = 'pbr_reference.cfg',   # in this folder, or a full path
    [string] $GameDir = '',                     # default: engine_tests_infernis next to the sources folder
    [string] $Python = 'python'
)
$ErrorActionPreference = 'Stop'
if (-not $GameDir) { $GameDir = Join-Path $PSScriptRoot '..\..\..\..\engine_tests_infernis' }
$scenarioPath = if ([IO.Path]::IsPathRooted($Scenario)) { $Scenario } else { Join-Path $PSScriptRoot $Scenario }
if (-not (Test-Path $scenarioPath)) { throw "No scenario: $scenarioPath" }
$name = '90_pbr_reference'
$pack = Join-Path $GameDir "addons\$name"
if (Test-Path $pack) { throw "$pack exists already: not mine to replace" }
if (Get-Process xrEngine -ErrorAction SilentlyContinue) { throw 'xrEngine.exe is already running. Close it first.' }
try {
    & $Python (Join-Path $PSScriptRoot 'fixtures\make_pbr_reference.py') $GameDir $pack
    if ($LASTEXITCODE -ne 0) { throw "make_pbr_reference.py failed ($LASTEXITCODE)" }
    $item = Get-Item $pack
    $item.Attributes = $item.Attributes -bor [IO.FileAttributes]::Hidden
    & powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'run.ps1') $scenarioPath -GameDir $GameDir -Renderer r4 -Pack $name
    $code = $LASTEXITCODE
} finally {
    if (Test-Path $pack) { Remove-Item $pack -Recurse -Force }
}
exit $code
