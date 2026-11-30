<#
.SYNOPSIS
    Runs a wet mask scenario on the SDK-built Cordon: puts a level.wetmask into the hidden addon pack 20_sdk_cordon
    for the run, shows the pack, and afterwards removes the file and hides the pack again.
    (The file system lists files when the game starts, so the scenario cannot place the file itself.)
    Without -Mask it runs on the mask the pack already has (installed with the level by build_level.ps1 -Install).
    With -Mask and -Replace, a mask the pack already has is set aside for the run and put back after it.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tests\autotest\run_wet_mask.ps1 -Mask C:\path\to\level.wetmask
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tests\autotest\run_wet_mask.ps1
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tests\autotest\run_wet_mask.ps1 -Scenario wet_mask_steps.cfg -Mask C:\path\to\test.wetmask -Replace
#>
param(
    [string] $Mask = '',                    # a level.wetmask made by the Level Editor for Cordon; none: the pack's own
    [string] $Scenario = 'wet_mask.cfg',    # in this folder
    [switch] $Replace,                      # with -Mask: set the pack's own mask aside for the run
    [string] $GameDir = ''                  # default: engine_tests_infernis next to the sources folder
)
$ErrorActionPreference = 'Stop'
if (-not $GameDir) { $GameDir = Join-Path $PSScriptRoot '..\..\..\..\engine_tests_infernis' }
$pack = Join-Path $GameDir 'addons\20_sdk_cordon'
$level = Join-Path $pack 'levels\l01_escape'
$scenarioPath = Join-Path $PSScriptRoot $Scenario
if (-not (Test-Path $scenarioPath)) { throw "No scenario: $scenarioPath" }
if (-not (Test-Path $level)) { throw "No SDK-built Cordon in $pack (run build_level.ps1 -Install)" }
if ($Mask -and -not (Test-Path $Mask)) { throw "No mask file: $Mask" }
if (Get-Process xrEngine -ErrorAction SilentlyContinue) { throw 'xrEngine.exe is already running. Close it first.' }
$target = Join-Path $level 'level.wetmask'
$aside = "$target.aside"
if (Test-Path $aside) { throw "$aside is left from an earlier run: put it back as level.wetmask first" }
$own = Test-Path $target
if ($Mask -and $own -and -not $Replace) { throw "$target exists already: run without -Mask to use it, or add -Replace to set it aside for the run" }
if (-not $Mask -and -not $own) { throw 'The pack has no level.wetmask: give one with -Mask' }

$item = Get-Item $pack -Force
$wasHidden = [bool]($item.Attributes -band [IO.FileAttributes]::Hidden)
$item.Attributes = $item.Attributes -band (-bnot [IO.FileAttributes]::Hidden)
try {
    if ($Mask -and $own) { Move-Item $target $aside }
    if ($Mask) { Copy-Item $Mask $target }
    & powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'run.ps1') $scenarioPath -GameDir $GameDir -Renderer r4
    $code = $LASTEXITCODE
} finally {
    # (the test mask is there only if the copy went through; the pack's own goes back either way)
    if (Test-Path $aside) {
        if (Test-Path $target) { Remove-Item $target -Force }
        Move-Item $aside $target
    } elseif ($Mask -and (Test-Path $target)) { Remove-Item $target -Force }
    if ($wasHidden) { $item.Attributes = $item.Attributes -bor [IO.FileAttributes]::Hidden }
}
exit $code
