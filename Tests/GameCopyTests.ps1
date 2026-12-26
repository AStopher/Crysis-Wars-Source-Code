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
    $settings = @{Root = $source; Destination = $target; Platform = 'x64'; Language = 'English'}
    Assert-Rejected { & $copy -Root $source -Destination (Join-Path $source 'nested') }
    Assert-Rejected { & $copy -Root $source -Destination $target -Language 'Missing' }
    $plan = & $copy @settings -PlanOnly
    if ($plan.Copied -or (Test-Path -LiteralPath $target)) { throw 'The preview wrote files.' }
    $result = & $copy @settings
    if (!$result.Copied -or $plan.Bytes -ne $result.Bytes -or $result.Files -ne 8) { throw 'Unexpected file selection.' }
    Assert-Rejected { & $copy @settings }
    if ([IO.File]::ReadAllText((Join-Path $source 'Game\Localized\Default.lng')) -ne 'original' -or
        [IO.File]::ReadAllText((Join-Path $target 'Game\Localized\Default.lng')) -ne 'Language = "English"') {
        throw 'Language selection changed the source or did not update the copy.'
    }
    foreach ($file in 'Bin64\CryGame.dll','Game\Levels\Multiplayer\PS\Example\level.pak','Game\Localized\English1.pak','Game\Scripts.pak','PB\example.dll') {
        if (!(Test-Path -LiteralPath (Join-Path $target $file) -PathType Leaf)) { throw "Missing $file." }
    }
    foreach ($file in 'Bin32','Bin64\Editor.exe','Game\Levels\Other','Bin64\CryGame.dll.patch1','Game\Localized\Other.pak','Mods','system.cfg') {
        if (Test-Path -LiteralPath (Join-Path $target $file)) { throw "Unexpected $file." }
    }
    Write-Output 'Game copy checks passed.'
} finally {
    if ((Test-Path -LiteralPath $testRoot) -and
        [IO.Directory]::GetParent($testRoot).FullName.TrimEnd('\') -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
        [IO.Path]::GetFileName($testRoot) -match '^[a-f0-9-]{36}$') {
        Remove-Item -LiteralPath $testRoot -Force -Recurse
    }
}
