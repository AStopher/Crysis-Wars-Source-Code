# Standalone fixtures for Test-ServerMap.ps1. No engine or game assets required.
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
$checker = Join-Path $PSScriptRoot 'Test-ServerMap.ps1'
$path = [IO.Path]::GetTempFileName()

function Write-Entry($Archive, [string]$Name, [byte[]]$Data) {
    $output = $Archive.CreateEntry($Name).Open()
    try { $output.Write($Data, 0, $Data.Length) } finally { $output.Dispose() }
}

function Write-XmlEntry($Archive, [string]$Name, [string]$Xml) {
    Write-Entry $Archive $Name ([Text.Encoding]::UTF8.GetBytes($Xml))
}

function Write-Example([string]$Variant) {
    $folder = if ($Variant -eq 'Folder') { 'ia' } elseif ($Variant -like 'Team*') { 'tia' } else { 'ps' }
    $level = if ($folder -eq 'tia') { 'TIA' } else { 'PS' }
    $rule = if ($Variant -eq 'Team') { 'TeamInstantAction' } else { 'PowerStruggle' }
    $dir = "multiplayer/$folder/island/"
    $pak = [IO.MemoryStream]::new()
    try {
        $inner = [IO.Compression.ZipArchive]::new($pak, [IO.Compression.ZipArchiveMode]::Create, $true)
        try {
            Write-XmlEntry $inner 'levelinfo.xml' ('<LevelInfo Name="Game\Levels\Multiplayer\' + $level + '\Island"><Missions><Mission Name="Mission0"/></Missions></LevelInfo>')
            $target = if ($Variant -eq 'Edge') { 7 } else { 2 }
            $xml = '<Mission><FlowGraph><Nodes><Node Id="1"/><Node Id="2"/></Nodes><Edges><Edge nodeIn="1" nodeOut="' + $target + '"/></Edges></FlowGraph></Mission>'
            if ($Variant -eq 'DTD') { $xml = '<!DOCTYPE Mission []>' + $xml }
            Write-XmlEntry $inner 'mission_mission0.xml' $xml
            if ($Variant -eq 'Duplicate') { Write-XmlEntry $inner 'LEVELINFO.XML' '<LevelInfo/>' }
            if ($Variant -eq 'Script') { Write-Entry $inner 'scripts/level.lua' ([byte[]]@(32)) }
        } finally { $inner.Dispose() }
        $stream = [IO.File]::Open($path, [IO.FileMode]::Truncate)
        try {
            $outer = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
            try {
                Write-XmlEntry $outer ($dir + 'island.xml') ('<MetaData><Gamerules MP1="' + $rule + '"/></MetaData>')
                Write-Entry $outer ($dir + 'level.pak') $pak.ToArray()
                if ($Variant -eq 'Path') { Write-XmlEntry $outer '../file.xml' '<File/>' }
            } finally { $outer.Dispose() }
        } finally { $stream.Dispose() }
    } finally { $pak.Dispose() }
}

try {
    Write-Example 'Valid'
    $result = & $checker $path -GameType PowerStruggle
    if (!$result.Passed -or $result.Graphs -ne 1 -or $result.Nodes -ne 2 -or $result.Edges -ne 1) {
        throw 'Expected one intact graph.'
    }
    $result = & $checker $path -GameType InstantAction -ReportOnly
    if ($result.Passed -or $result.Findings.Count -ne 1) { throw 'Wrong game type accepted.' }

    Write-Example 'Team'
    $result = & $checker $path -GameType TeamInstantAction
    if (!$result.Passed) { throw 'Team Instant Action map rejected.' }

    foreach ($variant in 'Folder', 'TeamWrongRule', 'Edge', 'Script') {
        Write-Example $variant
        $result = & $checker $path -ReportOnly
        if ($result.Passed -or !$result.Findings.Count) { throw "Missed $variant issue." }
        $failed = $false
        try { $null = & $checker $path } catch { $failed = $true }
        if (!$failed) { throw "Expected review failure for $variant." }
    }
    foreach ($variant in 'Duplicate', 'Path', 'DTD') {
        Write-Example $variant
        $failed = $false
        try { $null = & $checker $path -ReportOnly } catch { $failed = $true }
        if (!$failed) { throw "Accepted an invalid archive for $variant." }
    }
    Write-Output 'Server map checks passed.'
} finally {
    [IO.File]::Delete($path)
}
