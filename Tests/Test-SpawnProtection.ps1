# Run after Tools/New-SpawnProtectionPak.ps1 with the original and resulting PAKs.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $StockPak,
    [Parameter(Mandatory)][string] $PatchedPak,
    [string] $Lua = 'lua'
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$methods = [Text.StringBuilder]::new()
foreach ($pair in @{ stock = $StockPak; patched = $PatchedPak }.GetEnumerator()) {
    $archive = [IO.Compression.ZipFile]::OpenRead((Get-Item -LiteralPath $pair.Value).FullName)
    try {
        $entry = $archive.GetEntry('Scripts/GameRules/InstantAction.lua')
        $reader = [IO.StreamReader]::new($entry.Open())
        try { $source = $reader.ReadToEnd().Replace("`r", '') } finally { $reader.Dispose() }
        # Retail top-level functions close with an unindented 'end'.
        $method = [regex]::Match($source, '(?ms)^function InstantAction:RevivePlayer\(.*?^end[ \t]*$')
        if (!$method.Success) { throw 'No stock RevivePlayer definition found.' }
        [void] $methods.AppendLine($method.Value)
        [void] $methods.AppendLine("$($pair.Key) = InstantAction.RevivePlayer")
    } finally { $archive.Dispose() }
}
$methods.ToString() | & $Lua (Join-Path $PSScriptRoot 'SpawnProtectionTests.lua')
if ($LASTEXITCODE) { throw "Spawn protection test failed (Lua exit $LASTEXITCODE)." }
