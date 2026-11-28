# Level Editor scenario: group templates and scripted mouse input.
#   1. -template_check: the template link of groups step by step (save as template, detach, revert, ...), leaving
#      one template with its thumbnail behind (-template_check_keep).
#   2. -input templates_drag.input: the Templates window is opened from the menu, the template's tile is clicked and
#      then dragged into the viewport, with the camera put above the floor next to the check's group.
# Passes when the log has every expected line; the template files are removed afterwards. The scene is not saved.
#
#   .\run_templates_drag.ps1 [-Workspace <editor workspace>] [-Level <scene under $maps$>] [-Editor <LevelEditor.exe>]
# The level needs three scene objects that are in no group, standing on something.
param(
    [string]$Workspace = (Join-Path $PSScriptRoot '..\..\..\..\sdk_infernis'),
    [string]$Level = '!FinalSP\labx8',
    [string]$Editor = (Join-Path $PSScriptRoot '..\..\build-editors\out\bin\x64\LevelEditor.exe'),
    [int]$TimeoutSeconds = 300
)
$ErrorActionPreference = 'Stop'
$Workspace = (Resolve-Path $Workspace).Path
$Editor = (Resolve-Path $Editor).Path
$Script = Join-Path $PSScriptRoot 'templates_drag.input'
$Failures = @()

function Invoke-Editor([string[]]$Arguments) {
    # (Start-Process joins the arguments with spaces and quotes none: a path with a space has to come quoted)
    $Quoted = $Arguments | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
    $Process = Start-Process -FilePath $Editor -WorkingDirectory $Workspace -ArgumentList $Quoted -PassThru
    if (-not $Process.WaitForExit($TimeoutSeconds * 1000)) {
        $Process.Kill()
        throw "LevelEditor did not finish in $TimeoutSeconds s: $Arguments"
    }
    $Log = Get-ChildItem (Join-Path $Workspace 'logs') -Filter 'level_*.log' | Sort-Object LastWriteTime | Select-Object -Last 1
    return [pscustomobject]@{ ExitCode = $Process.ExitCode; Log = (Get-Content $Log.FullName) }
}

function Test-Line($Run, [string]$Pattern, [string]$What) {
    if ($Run.Log -match $Pattern) { Write-Host "  ok      $What" }
    else { Write-Host "  FAILED  $What"; $script:Failures += $What }
}

try {
    Write-Host "1. template check ($Level)"
    $Check = Invoke-Editor @('-level', $Level, '-template_check', '-template_check_keep', '-frames', '12')
    Test-Line $Check '-template_check: all steps ok' 'every step of -template_check'
    $Check.Log | Where-Object { $_ -match '^! -template_check' } | ForEach-Object { Write-Host "          $_" }

    $Position = $Check.Log | Select-String 'the group is at (-?[\d.]+), (-?[\d.]+), (-?[\d.]+)' | Select-Object -First 1
    if (-not $Position) { throw 'the check did not log its group position' }
    $X, $Y, $Z = $Position.Matches[0].Groups[1..3] | ForEach-Object { [double]::Parse($_.Value, [cultureinfo]::InvariantCulture) }
    # above and behind the group, looking down at the floor in front of it
    $Camera = [string]::Format([cultureinfo]::InvariantCulture, '{0:0.##},{1:0.##},{2:0.##},0,-0.5', $X, ($Y + 2.05), ($Z - 4.6))

    Write-Host "2. mouse input (camera $Camera)"
    $Played = Invoke-Editor @('-level', $Level, '-camera', $Camera, '-input', $Script)
    Test-Line $Played '-input: line \d+: click "Scene"' 'the Scene menu was clicked'
    Test-Line $Played '-input: line \d+: click "Templates" at' 'the Templates menu item was clicked'
    Test-Line $Played "template_check_kept' is the Group tool's current object" 'a click on the tile made it the current object'
    Test-Line $Played "template_check_kept' placed as group .* \(2 members\)" 'the drag placed the template in the scene'
    Test-Line $Played "saved as template '_check\\typed\\template_check_typed'" 'the dialog saved the group under the typed category and name'
    Test-Line $Played '-input: done, 0 command\(s\) failed' 'every command of the script ran'
    $Played.Log | Where-Object { $_ -match '^! (-input|Drop)' } | ForEach-Object { Write-Host "          $_" }
    if ($Played.ExitCode -ne 0) { $Failures += "the editor's exit code ($($Played.ExitCode))" }
}
finally {
    $Kept = Join-Path $Workspace 'rawdata\groups\_check'
    if (Test-Path $Kept) {
        Remove-Item (Join-Path $Kept 'template_check_kept*') -ErrorAction SilentlyContinue
        $Typed = Join-Path $Kept 'typed' # the template the dialog step saves
        if (Test-Path $Typed) {
            Remove-Item (Join-Path $Typed 'template_check_typed.group'), (Join-Path $Typed 'template_check_typed.thm') -ErrorAction SilentlyContinue
            if (-not (Get-ChildItem $Typed)) { Remove-Item $Typed }
        }
        if (-not (Get-ChildItem $Kept)) { Remove-Item $Kept }
    }
}

if ($Failures.Count) { Write-Host "FAILED: $($Failures.Count) check(s)"; exit 1 }
Write-Host 'PASSED'
exit 0
