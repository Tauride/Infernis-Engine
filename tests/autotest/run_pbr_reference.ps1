<#
.SYNOPSIS
    Runs pbr_reference.cfg: builds the addon pack with the PBR reference materials
    (fixtures\make_pbr_reference.py, needs Python 3) as the hidden pack addons\90_pbr_reference of the game folder,
    shows it for the run and removes it afterwards. The pack also turns PBR rendering on, for this run only.
    (The file system lists files when the game starts, so the scenario cannot make the pack itself.)
    The DX11 shader cache of the game folder is put aside for the run and put back afterwards: the cache does not
    notice edited shader sources, and a run on stale shaders would still pass. So every run compiles its shaders.
    A run that was killed leaves the pack and the cache put aside; the next run cleans both up.
    -Set runs with a copy of the player's settings (run.ps1 -UserSettings) and these lines changed, in a
    1280x720 window on the DX11 renderer: for the settings that need a restart, as MSAA or the G-buffer layout.
    -ExtraArgs goes to the game's command line: "-material_editor" for the material editor's scenario
    (-Scenario material_editor.cfg), which edits the pack's materials.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tests\autotest\run_pbr_reference.ps1
#>
param(
    [string] $Scenario = 'pbr_reference.cfg',   # in this folder, or a full path
    [string] $GameDir = '',                     # default: engine_tests_infernis next to the sources folder
    [string] $Python = 'python',
    [string] $Set = '',                         # settings lines for the run, ';' between them (see above)
    [string] $ExtraArgs = ''                    # more of the game's command line
)
$ErrorActionPreference = 'Stop'
if (-not $GameDir) { $GameDir = Join-Path $PSScriptRoot '..\..\..\..\engine_tests_infernis' }
$scenarioPath = if ([IO.Path]::IsPathRooted($Scenario)) { $Scenario } else { Join-Path $PSScriptRoot $Scenario }
if (-not (Test-Path $scenarioPath)) { throw "No scenario: $scenarioPath" }
$name = '90_pbr_reference'
$pack = Join-Path $GameDir "addons\$name"
$cache = Join-Path $GameDir 'userdata\shaders_cache\r4'
$cacheAside = Join-Path $GameDir 'userdata\shaders_cache\r4_aside_pbr_reference'
if (Get-Process xrEngine -ErrorAction SilentlyContinue) { throw 'xrEngine.exe is already running. Close it first.' }
if (Test-Path -LiteralPath $pack) {
    # what a killed run left; anything else with this name is not mine to replace
    if (-not (Test-Path -LiteralPath (Join-Path $pack 'pbr_reference_pack.txt'))) { throw "$pack exists already: not mine to replace" }
    Remove-Item -LiteralPath $pack -Recurse -Force
}
function Restore-ShaderCache {
    if (-not (Test-Path -LiteralPath $cacheAside)) { return }
    if (Test-Path -LiteralPath $cache) { Remove-Item -LiteralPath $cache -Recurse -Force }
    Rename-Item -LiteralPath $cacheAside -NewName 'r4'
}
Restore-ShaderCache
$code = 1
try {
    if (Test-Path -LiteralPath $cache) { Rename-Item -LiteralPath $cache -NewName (Split-Path $cacheAside -Leaf) }
    & $Python (Join-Path $PSScriptRoot 'fixtures\make_pbr_reference.py') $GameDir $pack
    if ($LASTEXITCODE -ne 0) { throw "make_pbr_reference.py failed ($LASTEXITCODE)" }
    $item = Get-Item $pack
    $item.Attributes = $item.Attributes -bor [IO.FileAttributes]::Hidden
    # run.ps1 in this process: a value that starts with "-" (-ExtraArgs "-material_editor") does not survive
    # another powershell's command line
    $run = @{ GameDir = $GameDir; Pack = $name; ExtraArgs = $ExtraArgs }
    if ($Set) {
        $run.UserSettings = $true
        $run.Set = "renderer renderer_r4;rs_screenmode screenmode_windowed;vid_mode 1280x720;$Set"
    } else {
        $run.Renderer = 'r4'
    }
    & (Join-Path $PSScriptRoot 'run.ps1') $scenarioPath @run
    $code = $LASTEXITCODE
} finally {
    if (Test-Path -LiteralPath $pack) { Remove-Item -LiteralPath $pack -Recurse -Force }
    Restore-ShaderCache
}
exit $code
