# No game installation, executable code or service connection is required.
Set-StrictMode -Version 3
$ErrorActionPreference = 'Stop'
$sdk = Split-Path -Parent $PSScriptRoot
$script = Join-Path $sdk 'Tools\Use-CrysisLauncher.ps1'
$root = Join-Path $sdk ('BinTemp\LauncherTests\Game ' + [guid]::NewGuid().ToString('N'))
$bin = Join-Path $root 'Bin64'
[void][IO.Directory]::CreateDirectory($bin)
$game = Join-Path $bin 'Crysis.exe'
$backup = Join-Path $bin 'Crysis.retail-backup.exe'
$record = Join-Path $bin 'Crysis.launcher-backup.txt'
$source = Join-Path $bin 'WarsLauncher.exe'
$manifest = Join-Path $root 'SHA256SUMS.txt'

function Assert-LauncherText([string]$Path,[string]$Text) {
    if ([IO.File]::ReadAllText($Path) -cne $Text) { throw "Unexpected contents in $Path" }
}
function Assert-LauncherRefused([switch]$Restore) {
    try { & $script -GameRoot $root -Restore:$Restore } catch { return }
    throw 'Unsafe launcher change was accepted.'
}
[IO.File]::WriteAllText($game,'retail')
[IO.File]::WriteAllText($source,'launcher')
$hash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText($manifest,"$hash  Bin64/WarsLauncher.exe")
[IO.File]::WriteAllText($source,'wrong package')
Assert-LauncherRefused
Assert-LauncherText $game 'retail'
[IO.File]::WriteAllText($source,'launcher')
[IO.File]::WriteAllText($backup,'existing backup')
Assert-LauncherRefused
Assert-LauncherText $backup 'existing backup'
Remove-Item -LiteralPath $backup
& $script -GameRoot $root
& $script -GameRoot $root
Assert-LauncherText $game 'launcher'
Assert-LauncherText $backup 'retail'
[IO.File]::WriteAllText($game,'changed game')
Assert-LauncherRefused
Assert-LauncherRefused -Restore
Assert-LauncherText $game 'changed game'
[IO.File]::WriteAllText($game,'launcher')
[IO.File]::WriteAllText($backup,'changed original')
Assert-LauncherRefused -Restore
Assert-LauncherText $backup 'changed original'
[IO.File]::WriteAllText($backup,'retail')
& $script -GameRoot $root -Restore
& $script -GameRoot $root -Restore
Assert-LauncherText $source 'launcher'
Assert-LauncherText $game 'retail'
if ((Test-Path -LiteralPath $record) -or (Test-Path -LiteralPath $backup)) { throw 'Rollback was incomplete.' }
Write-Output 'Launcher installation, manifest verification, collision, tampering and rollback checks passed.'
