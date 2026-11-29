<#
.SYNOPSIS
    Runs wet_mask.cfg on the SDK-built Cordon: puts a level.wetmask into the hidden addon pack 20_sdk_cordon for the
    run, shows the pack, and afterwards removes the file and hides the pack again.
    (The file system lists files when the game starts, so the scenario cannot place the file itself.)
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tests\autotest\run_wet_mask.ps1 -Mask C:\path\to\level.wetmask
#>
param(
    [Parameter(Mandatory = $true)] [string] $Mask,   # a level.wetmask made by the Level Editor for Cordon
    [string] $GameDir = ''                            # default: engine_tests_infernis next to the sources folder
)
$ErrorActionPreference = 'Stop'
if (-not $GameDir) { $GameDir = Join-Path $PSScriptRoot '..\..\..\..\engine_tests_infernis' }
$pack = Join-Path $GameDir 'addons\20_sdk_cordon'
$level = Join-Path $pack 'levels\l01_escape'
if (-not (Test-Path $level)) { throw "No SDK-built Cordon in $pack (run build_level.ps1 -Install)" }
if (-not (Test-Path $Mask)) { throw "No mask file: $Mask" }
if (Get-Process xrEngine -ErrorAction SilentlyContinue) { throw 'xrEngine.exe is already running. Close it first.' }
$target = Join-Path $level 'level.wetmask'
if (Test-Path $target) { throw "$target exists already: not mine to replace" }

$item = Get-Item $pack -Force
$wasHidden = [bool]($item.Attributes -band [IO.FileAttributes]::Hidden)
$item.Attributes = $item.Attributes -band (-bnot [IO.FileAttributes]::Hidden)
Copy-Item $Mask $target
try {
    & powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'run.ps1') (Join-Path $PSScriptRoot 'wet_mask.cfg') -GameDir $GameDir -Renderer r4
    $code = $LASTEXITCODE
} finally {
    Remove-Item $target -Force
    if ($wasHidden) { $item.Attributes = $item.Attributes -bor [IO.FileAttributes]::Hidden }
}
exit $code
