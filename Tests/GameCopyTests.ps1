# Offline fixtures. Only temporary files created here are removed.
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$copy = Join-Path $PSScriptRoot 'New-GameTestCopy.ps1'
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
$source = Join-Path $testRoot 'sample'
$target = Join-Path $testRoot 'copy'
function Write-Fixture([string]$Name, [string]$Text) {
    $path = Join-Path $source $Name
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    [IO.File]::WriteAllText($path, $Text)
}

function Assert-Rejected([scriptblock]$Operation) {
    $rejected = $false
    try { $null = & $Operation } catch { $rejected = $true }
    if (!$rejected) { throw 'The copy tool accepted an invalid request.' }
}

try {
    foreach ($arch in 'Bin32','Bin64') {
        Write-Fixture "$arch\CryGame.dll" 'test'
        Write-Fixture "$arch\CryGame.dll.patch1" 'old'
        Write-Fixture "$arch\WarsLauncher.exe" 'launcher'
        Write-Fixture "$arch\WarsLauncherCompact.exe" 'compact'
        Write-Fixture "$arch\WarsLauncherBackup.exe" 'old'
        Write-Fixture "$arch\Editor.exe" 'tool'
    }
    Write-Fixture 'Game\Levels\Multiplayer\PS\Example\level.pak' 'abc'
    Write-Fixture 'Game\Levels\Other\level.pak' 'ab'
    Write-Fixture 'Game\Localized\English.lng' 'Language = "English"'
    Write-Fixture 'Game\Localized\English.pak' 'base'
    Write-Fixture 'Game\Localized\English1.pak' 'patch'
    Write-Fixture 'Game\Localized\Default.lng' 'original'
    Write-Fixture 'Game\Localized\Other.pak' 'other'
    Write-Fixture 'Game\Scripts.pak' 'shared'
    Write-Fixture 'PB\example.dll' 'keep'
    Write-Fixture 'system.cfg' 'local'
    Write-Fixture 'Mods\Example\other.dll' 'skip'
    $settings = @{Root = $source; Destination = $target; Language = 'English'}
    Assert-Rejected { & $copy -Root $source -Destination (Join-Path $source 'nested') }
    Assert-Rejected { & $copy -Root $source -Destination $target -Language 'Missing' }
    Assert-Rejected { & $copy @settings -Platform Win32 -PlanOnly }
    Assert-Rejected { & $copy @settings -Platform Both -PlanOnly }
    $plan = & $copy @settings -PlanOnly
    if ($plan.Copied -or (Test-Path -LiteralPath $target)) { throw 'The preview wrote files.' }
    $result = & $copy @settings
    if (!$result.Copied -or $plan.Bytes -ne $result.Bytes -or $result.Files -ne 10) { throw 'Unexpected file selection.' }
    Assert-Rejected { & $copy @settings }
    if ([IO.File]::ReadAllText((Join-Path $source 'Game\Localized\Default.lng')) -ne 'original' -or
        [IO.File]::ReadAllText((Join-Path $target 'Game\Localized\Default.lng')) -ne 'Language = "English"') {
        throw 'Language selection changed the source or did not update the copy.'
    }
    foreach ($file in 'Bin64\WarsLauncher.exe','Bin64\WarsLauncherCompact.exe','Bin64\CryGame.dll','Game\Levels\Multiplayer\PS\Example\level.pak','Game\Localized\English1.pak','Game\Scripts.pak','PB\example.dll') {
        if (!(Test-Path -LiteralPath (Join-Path $target $file) -PathType Leaf)) { throw "Missing $file." }
    }
    foreach ($file in 'Bin32','Bin64\WarsLauncherBackup.exe','Bin64\Editor.exe','Game\Levels\Other','Bin64\CryGame.dll.patch1','Game\Localized\Other.pak','Mods','system.cfg') {
        if (Test-Path -LiteralPath (Join-Path $target $file)) { throw "Unexpected $file." }
    }
    $project = 'Game\Levels\Multiplayer\PS\Example\example.CRY'
    Write-Fixture $project 'editor'
    $keep = @(
        'Game\Levels\Multiplayer\PS\Example\other.cry',
        'Game\Levels\Multiplayer\PS\Example\Example.cry.xml',
        'Game\Levels\Multiplayer\PS\Example\terraintexture.pak',
        'Game\Levels\Multiplayer\PS\Example\Layers\Setup.lyr',
        'Game\Levels\Multiplayer\IA\Draft\Draft.cry',
        'Game\Other\Other.cry',
        'Game\Other\level.pak'
    )
    foreach ($file in $keep) { Write-Fixture $file 'keep' }
    $settings.Destination = Join-Path $testRoot 'with-projects'
    $normal = & $copy @settings
    if ($normal.SkippedEditorProjects -ne 0 -or $normal.SkippedEditorBytes -ne 0 -or
        !(Test-Path -LiteralPath (Join-Path $settings.Destination $project) -PathType Leaf)) {
        throw 'The default copy omitted a Sandbox project.'
    }

    $settings.Destination = Join-Path $testRoot 'without-projects'
    $preview = & $copy @settings -SkipEditorProjects -PlanOnly
    if ($preview.Copied -or (Test-Path -LiteralPath $settings.Destination) -or
        $preview.SkippedEditorProjects -ne 1 -or $preview.SkippedEditorBytes -ne 6 -or
        $preview.Files -ne ($normal.Files - 1) -or $preview.Bytes -ne ($normal.Bytes - 6)) {
        throw 'Incorrect Sandbox project preview.'
    }
    $reduced = & $copy @settings -SkipEditorProjects
    if (!$reduced.Copied -or $reduced.Files -ne $preview.Files -or $reduced.Bytes -ne $preview.Bytes -or
        (Test-Path -LiteralPath (Join-Path $settings.Destination $project)) -or
        [IO.File]::ReadAllText((Join-Path $source $project)) -ne 'editor') {
        throw 'The reduced copy changed the source or disagrees with its preview.'
    }
    foreach ($file in ($keep + 'Game\Levels\Multiplayer\PS\Example\level.pak')) {
        if (!(Test-Path -LiteralPath (Join-Path $settings.Destination $file) -PathType Leaf)) {
            throw "The reduced copy omitted $file."
        }
    }
    Write-Output 'Game copy checks passed.'
} finally {
    if ((Test-Path -LiteralPath $testRoot) -and
        [IO.Directory]::GetParent($testRoot).FullName.TrimEnd('\') -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
        [IO.Path]::GetFileName($testRoot) -match '^[a-f0-9-]{36}$') {
        Remove-Item -LiteralPath $testRoot -Force -Recurse
    }
}
