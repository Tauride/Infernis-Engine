<#
.SYNOPSIS
    Runs puddles.cfg: puts the fixture level.puddles into the game's Zaton folder for the run and removes it after.
    (The file system lists files when the game starts, so the scenario cannot write the file itself.)
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tests\autotest\run_puddles.ps1
#>
param(
    [string] $GameDir = ''      # default: engine_tests_infernis next to the sources folder
)
$ErrorActionPreference = 'Stop'
if (-not $GameDir) { $GameDir = Join-Path $PSScriptRoot '..\..\..\..\engine_tests_infernis' }
$target = Join-Path $GameDir 'gamedata\levels\zaton\level.puddles'
if (Test-Path $target) { throw "$target exists already: not mine to replace" }
if (Get-Process xrEngine -ErrorAction SilentlyContinue) { throw 'xrEngine.exe is already running. Close it first.' }
Copy-Item (Join-Path $PSScriptRoot 'fixtures\zaton_level.puddles') $target
try {
    & powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'run.ps1') (Join-Path $PSScriptRoot 'puddles.cfg') -GameDir $GameDir -Renderer r4
    $code = $LASTEXITCODE
} finally {
    Remove-Item $target -Force
}
exit $code
