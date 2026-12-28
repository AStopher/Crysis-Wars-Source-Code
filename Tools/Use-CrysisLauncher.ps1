# Optional local filename compatibility. The package never contains the retail executable.
[CmdletBinding()]
param(
    [string]$GameRoot,
    [switch]$Restore
)
Set-StrictMode -Version 3
$ErrorActionPreference = 'Stop'
if (!$GameRoot) { $GameRoot = Split-Path -Parent $PSScriptRoot }
$root = (Get-Item -LiteralPath $GameRoot).FullName
$bin = Join-Path $root 'Bin64'
$game = Join-Path $bin 'Crysis.exe'
$source = Join-Path $bin 'WarsLauncher.exe'
$backup = Join-Path $bin 'Crysis.retail-backup.exe'
$record = Join-Path $bin 'Crysis.launcher-backup.txt'
$manifest = Join-Path $root 'SHA256SUMS.txt'

function Get-LauncherDigest([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

foreach ($path in @($root,$bin,$source,$game,$backup,$record,$manifest)) {
    if ((Test-Path -LiteralPath $path) -and
        ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing to modify a linked installation. Check $path."
    }
}

$installed = Test-Path -LiteralPath $record -PathType Leaf
if ($installed) {
    $hashes = @(Get-Content -LiteralPath $record)
    if ($hashes.Count -ne 2 -or $hashes[0] -cnotmatch '^[0-9a-f]{64}$' -or
        $hashes[1] -cnotmatch '^[0-9a-f]{64}$' -or $hashes[0] -eq $hashes[1]) {
        throw 'Invalid launcher backup record. Keep all files for manual recovery.'
    }
    if (!(Test-Path -LiteralPath $backup -PathType Leaf) -or (Get-LauncherDigest $backup) -ne $hashes[0]) {
        throw 'The original Crysis.exe backup is missing or changed. No files were replaced.'
    }
    if ((Test-Path -LiteralPath $game) -and (Get-LauncherDigest $game) -ne $hashes[1]) {
        throw 'Crysis.exe has changed since installation. Keep it and the backup for manual recovery.'
    }
} elseif (Test-Path -LiteralPath $backup) {
    throw 'An existing Crysis.retail-backup.exe cannot be overwritten. Check the backup first.'
}

# File.Move and File.Copy both refuse existing destinations. Only the script's
# verified temporary copies are discarded. Keep the original on any interruption.
$temporary = Join-Path $bin ('WarsLauncher-' + [guid]::NewGuid().ToString('N') + '.tmp')
if ($Restore) {
    if (!$installed) { Write-Output 'No launcher replacement is active.'; return }
    if (Test-Path -LiteralPath $game) { [IO.File]::Move($game,$temporary) }
    try {
        [IO.File]::Move($backup,$game)
    } catch {
        if (!(Test-Path -LiteralPath $game) -and (Test-Path -LiteralPath $temporary)) {
            [IO.File]::Move($temporary,$game)
        }
        throw
    }
    if ((Get-LauncherDigest $game) -ne $hashes[0]) { throw 'The restored file changed. Check the installation.' }
    if ((Test-Path -LiteralPath $temporary) -and (Get-LauncherDigest $temporary) -eq $hashes[1]) {
        Remove-Item -LiteralPath $temporary
    }
    Remove-Item -LiteralPath $record
    Write-Output 'Restored the original Bin64\Crysis.exe.'
    return
}

$entries = @(Get-Content -LiteralPath $manifest | Where-Object { $_ -cmatch '^[0-9a-f]{64}  Bin64/WarsLauncher\.exe$' })
if ($entries.Count -ne 1 -or (Get-LauncherDigest $source) -ne $entries[0].Substring(0,64)) {
    throw 'WarsLauncher.exe does not match the package manifest. Re-extract the trusted package.'
}
$expected = $entries[0].Substring(0,64)
if ($installed) {
    if ($hashes[1] -ne $expected -or !(Test-Path -LiteralPath $game)) {
        throw 'Run this script with -Restore before applying a different launcher.'
    }
    Write-Output 'The verified launcher is already installed as Crysis.exe.'
    return
}
$original = Get-LauncherDigest $game
if ($original -eq $expected) { throw 'The original Crysis.exe is required before creating a backup.' }
[IO.File]::Copy($source,$temporary)
try {
    if ((Get-LauncherDigest $temporary) -ne $expected) { throw 'Launcher changed during copy.' }
    $state = [IO.File]::Open($record, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    $moved = $false
    try {
        $bytes = [Text.Encoding]::ASCII.GetBytes("$original`r`n$expected`r`n")
        $state.Write($bytes, 0, $bytes.Length)
        $state.Flush($true)
        if ((Get-LauncherDigest $game) -ne $original) { throw 'Crysis.exe changed during installation.' }
        [IO.File]::Move($game,$backup)
        $moved = $true
        if ((Get-LauncherDigest $backup) -ne $original) { throw 'The backup changed during installation.' }
        [IO.File]::Move($temporary,$game)
    } finally {
        $state.Dispose()
        if (!$moved) { Remove-Item -LiteralPath $record }
    }
} finally {
    if ((Test-Path -LiteralPath $temporary) -and (Get-LauncherDigest $temporary) -eq $expected) {
        Remove-Item -LiteralPath $temporary
    }
}
Write-Output 'Installed the verified launcher as Bin64\Crysis.exe. The original is Bin64\Crysis.retail-backup.exe.'
