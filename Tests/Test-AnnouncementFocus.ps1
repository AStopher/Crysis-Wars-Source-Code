# Run with a local Crysis Wars 1.5 installation and a Lua 5.1 interpreter.
# Example: .\Tests\Test-AnnouncementFocus.ps1 -GameRoot 'C:\Crysis Wars' -Lua 'C:\Lua\lua.exe'
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $GameRoot,
    [string] $Lua = 'lua'
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

# Run the shipping capture and queue methods with in-memory sound and HUD substitutes.
# In the retail scripts, each method's outer 'end' starts at the left margin.
$methods = [ordered]@{
    InstantAction = @('InstantAction:QueueVoice', 'InstantAction:UpdateVoiceQueue',
        'InstantAction:PlayQueueFront', 'InstantAction:ClearVoiceQueue')
    TeamInstantAction = @('TeamInstantAction:PlayRadioAlert')
    PowerStruggleAlert = @('PowerStruggle:PlayRadioAlertCoord', 'PowerStruggle:PlayRadioCoord',
        'PowerStruggle.Client:OnCapture')
}
$chunk = [System.Text.StringBuilder]::new()
$archive = [System.IO.Compression.ZipFile]::OpenRead((Join-Path $GameRoot 'Game/ZPatch1.pak'))
try {
    foreach ($file in $methods.Keys) {
        $entry = $archive.GetEntry("Scripts/GameRules/$file.lua")
        if (!$entry) { throw "Missing $file.lua in ZPatch1.pak" }
        $reader = [System.IO.StreamReader]::new($entry.Open())
        try { $source = $reader.ReadToEnd().Replace("`r", '') } finally { $reader.Dispose() }
        foreach ($method in $methods[$file]) {
            $pattern = '(?ms)^function ' + [regex]::Escape($method) + '\(.*?^end[ \t]*$'
            $definition = [regex]::Match($source, $pattern)
            if (!$definition.Success) { throw "Missing retail definition for $method" }
            [void] $chunk.AppendLine($definition.Value)
        }
    }
} finally { $archive.Dispose() }

$gameRules = Join-Path $PSScriptRoot '../Mods/CrysisWarsMod/Code/GameRules.cpp'
$adapter = [regex]::Match([IO.File]::ReadAllText($gameRules), '(?s)char adapter\[\] = R"lua\((.*?)\)lua";')
if (!$adapter.Success) { throw 'Missing SDK announcement adapter in GameRules.cpp' }
[void] $chunk.AppendLine('function installAnnouncementFocus(...)')
[void] $chunk.AppendLine($adapter.Groups[1].Value)
[void] $chunk.AppendLine('end')

$chunk.ToString() | & $Lua (Join-Path $PSScriptRoot 'AnnouncementFocusTests.lua')
if ($LASTEXITCODE -ne 0) { throw "Announcement tests failed (Lua exit $LASTEXITCODE)" }
