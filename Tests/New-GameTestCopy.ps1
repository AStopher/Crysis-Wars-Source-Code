<#
.SYNOPSIS
    Make a fresh multiplayer test copy without starting the game.
.DESCRIPTION
    Select the installed Game, PB and runtime binaries. Skip editor tools,
    backups, logs, top-level user configuration and installed mods. Keep all
    shared game packages and the existing multiplayer maps. This copies files,
    it does not provide isolation. Use a separate offline test environment.
.PARAMETER SkipEditorProjects
    Omit a loose multiplayer map's matching Sandbox .cry file only when
    level.pak exists beside it. Keep projects in the source installation.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Root,
    [Parameter(Mandatory = $true)][string]$Destination,
    [ValidateSet('Win32','x64','Both')][string]$Platform = 'Both',
    [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Language,
    [switch]$PlanOnly,
    [switch]$SkipEditorProjects
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Assert-LocalDirectory([IO.DirectoryInfo]$Directory) {
    while ($null -ne $Directory) {
        if (($Directory.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw 'Use a physical directory, without junctions or links.'
        }
        $Directory = $Directory.Parent
    }
}

function Read-Tree([IO.DirectoryInfo]$Directory) {
    foreach ($entry in $Directory.EnumerateFileSystemInfos()) {
        if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw 'The test copy does not follow links. Check the selected game files.'
        }
        if ($entry -is [IO.DirectoryInfo]) {
            Read-Tree $entry
        } else {
            $entry
        }
    }
}

$src = Get-Item -LiteralPath $Root
if (!$src.PSIsContainer) { throw 'Choose an installed game directory.' }
Assert-LocalDirectory $src
$base = $src.FullName.TrimEnd('\') + '\'
$target = [IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)).TrimEnd('\')
if ([string]::IsNullOrEmpty($target) -or (Test-Path -LiteralPath $target) -or
    $target.StartsWith($base, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a new directory outside the installation.'
}
$parent = Get-Item -LiteralPath ([IO.Path]::GetDirectoryName($target))
if (!$parent.PSIsContainer) { throw 'The destination parent must be a directory.' }
Assert-LocalDirectory $parent

$bins = switch ($Platform) {
    'Win32' { 'Bin32' }
    'x64'   { 'Bin64' }
    'Both'  { 'Bin32'; 'Bin64' }
}
$dirs = @('Game') + @($bins)
if (Test-Path -LiteralPath ($base + 'PB') -PathType Container) { $dirs += 'PB' }
foreach ($dir in $dirs) { Assert-LocalDirectory (Get-Item -LiteralPath ($base + $dir)) }
foreach ($bin in $bins) {
    if (!(Test-Path -LiteralPath ($base + "$bin\CryGame.dll") -PathType Leaf)) {
        throw "Missing $bin\CryGame.dll."
    }
}
$entries = [System.Collections.Generic.List[object]]::new()
[long]$total = 0
[int]$skippedProjects = 0
[long]$skippedBytes = 0
$seen = @{}
foreach ($dir in $dirs) {
    foreach ($item in (Read-Tree (Get-Item -LiteralPath ($base + $dir)))) {
        $key = $item.FullName.Substring($base.Length)
        if ($key -match '\.(patch[0-9]+|log|bak|dmp|tmp)$') { continue }
        if ($key -match '^Bin(32|64)\\' -and $key -notmatch '^Bin(32|64)\\([^\\]+\.dll|Crysis(WarsDedicatedServer)?\.exe|[^\\]+\.manifest)$') { continue }
        if ($key -match '^Game\\Levels\\' -and $key -notmatch '^Game\\Levels\\Multiplayer\\') { continue }
        if ($SkipEditorProjects -and $key -match '^Game\\Levels\\Multiplayer\\.+\\[^\\]+\.cry$' -and
            [IO.Path]::GetFileNameWithoutExtension($item.Name) -ieq $item.Directory.Name -and
            [IO.File]::Exists([IO.Path]::Combine($item.DirectoryName, 'level.pak'))) {
            $skippedProjects++
            $skippedBytes += $item.Length
            continue
        }
        if ($Language -and $key -match '^Game\\Localized\\') {
            if ($key -notmatch ("^Game\\Localized\\" + [regex]::Escape($Language) + '([0-9]*\.pak|\.lng)$')) { continue }
        }
        $seen[$key] = $item
        $entries.Add([pscustomobject]@{ Source = $item; Key = $key })
        $total += $item.Length
    }
}
if ($Language) {
    $lng = $seen["Game\Localized\$Language.lng"]
    if (!$lng -or !$seen["Game\Localized\$Language.pak"]) { throw 'The selected language pack is incomplete.' }
    $entries.Add([pscustomobject]@{ Source = $lng; Key = 'Game\Localized\Default.lng' })
    $total += $lng.Length
}
if (!$entries.Count) { throw 'The file selection is empty.' }
if (!$PlanOnly) {
    if ([IO.Directory]::Exists($target) -or [IO.File]::Exists($target)) { throw 'Destination already exists.' }
    [void](New-Item -Path $target -ItemType Directory -ErrorAction Stop)
    foreach ($entry in $entries) {
        $dest = [IO.Path]::Combine($target, $entry.Key)
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
        [IO.File]::Copy($entry.Source.FullName, $dest, $false)
        if ([IO.FileInfo]::new($dest).Length -ne $entry.Source.Length) { throw 'Incomplete copy.' }
    }
}
[pscustomobject]@{
    Destination = $target
    Platform = $Platform
    Language = $Language
    Files = $entries.Count
    Bytes = $total
    SkippedEditorProjects = $skippedProjects
    SkippedEditorBytes = $skippedBytes
    Copied = !$PlanOnly
}
