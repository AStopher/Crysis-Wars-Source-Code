#requires -Version 5.1
<#
.SYNOPSIS
    Create a working copy of a stock Crysis Wars PAK with the SDK respawn policy enabled.
.DESCRIPTION
    Specify the installed PAK that currently supplies Scripts/GameRules/InstantAction.lua.
    For retail v1.5 this is Game/ZPatch1.pak. GameData.pak is supported for the earlier
    script. Supply a new output path in a separate, existing directory. Install the result
    under the same original filename in a test copy or in your normal patch workflow.
    This preserves the usual map/mod precedence. A custom script must opt into the
    GetSpawnProtectionTime call at its own successful respawn site.
.EXAMPLE
    .\Tools\New-SpawnProtectionPak.ps1 -InputPak 'C:\Crysis Wars\Game\ZPatch1.pak' -OutputPak 'D:\Stage\ZPatch1.pak'
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $InputPak,
    [Parameter(Mandatory)][string] $OutputPak
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression

$source = (Get-Item -LiteralPath $InputPak).FullName
$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPak)
if (Test-Path -LiteralPath $destination) { throw 'Specify a new output PAK. Existing files are preserved.' }
$folder = [IO.Path]::GetDirectoryName($destination)
$staging = [IO.Path]::Combine($folder, ('.spawn-' + [guid]::NewGuid().ToString('N') + '.tmp'))
$known = @{
    '3ff34e776f21c07708faeecfb404f9dc30715ee5437d4ff9c864e5e124cc96c1' = '399a12c3ad733d4a093ea31f60e221b3a3ab48856f75fdd85a93e145669abe12'
    '76454d99b0ba828516939abd9b7dacdd90684bb367a775d015ebdf63cccaec4d' = 'bb532f7bfa1aaed7c39890a829763f62f9e0998bb105b5b9b79f100e128a689e'
}
$entryName = 'Scripts/GameRules/InstantAction.lua'
$old = 'local invuln = System.GetCVar("g_spawnProtectionTime");'
$new = 'local invuln = self.game.GetSpawnProtectionTime and self.game:GetSpawnProtectionTime(groupId or NULL_ENTITY) or System.GetCVar("g_spawnProtectionTime");'

# Work on a fresh copy in the destination directory. Publish it only after the
# exact output script digest has been verified and the ZIP index has been flushed.
$file = [IO.File]::Open($staging, 'CreateNew', 'ReadWrite', 'None')
try {
    try {
        $inputStream = [IO.File]::OpenRead($source)
        try { $inputStream.CopyTo($file) } finally { $inputStream.Dispose() }
        $file.Position = 0
        $archive = [IO.Compression.ZipArchive]::new($file, [IO.Compression.ZipArchiveMode]::Update, $true)
        try {
            $matches = @($archive.Entries | Where-Object { $_.FullName.Replace('\','/') -ieq $entryName })
            if ($matches.Count -ne 1) { throw "Expected exactly one $entryName." }
            $entry = $matches[0]
            if ($entry.Length -gt 128KB) { throw 'Unrecognized respawn script.' }
            $stream = $entry.Open()
            try {
                $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash.ToLowerInvariant()
                if (!$known.ContainsKey($hash) -and $hash -notin $known.Values) {
                    throw 'Unrecognized or customized respawn script. No output was produced.'
                }
                if ($known.ContainsKey($hash)) {
                    $stream.Position = 0
                    $encoding = [Text.Encoding]::GetEncoding(28591)
                    $reader = [IO.StreamReader]::new($stream, $encoding, $false, 4096, $true)
                    try { $script = $reader.ReadToEnd() } finally { $reader.Dispose() }
                    $bytes = $encoding.GetBytes($script.Replace($old, $new))
                    $stream.Position = 0
                    $stream.SetLength(0)
                    $stream.Write($bytes, 0, $bytes.Length)
                    $stream.Position = 0
                    if ((Get-FileHash -InputStream $stream -Algorithm SHA256).Hash -ine $known[$hash]) {
                        throw 'Unexpected script transform.'
                    }
                }
            } finally { $stream.Dispose() }
        } finally { $archive.Dispose() }
    } finally { $file.Dispose() }
    [IO.File]::Move($staging, $destination)
    Get-Item -LiteralPath $destination
} finally {
    if ([IO.File]::Exists($staging)) { [IO.File]::Delete($staging) }
}
