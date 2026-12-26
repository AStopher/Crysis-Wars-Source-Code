<#
.SYNOPSIS
    Review one zipped multiplayer map without installing it or executing its scripts.
.DESCRIPTION
    Checks the package layout, rules, Sandbox level name, mission graphs and a few
    high-risk actions. A clean result still requires human review and a game test.
    ReportOnly returns review findings without failing. Invalid archives, invalid
    XML and resource limits always fail.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$Path,
    [string]$GameType,
    [switch]$ReportOnly
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$findings = [System.Collections.Generic.List[string]]::new()
function Add-Finding([string]$Message) {
    if (!$findings.Contains($Message)) {
        $findings.Add($Message)
    }
}

function Read-Index($Archive) {
    $index = [System.Collections.Generic.Dictionary[string,object]]::new([StringComparer]::OrdinalIgnoreCase)
    if ($Archive.Entries.Count -gt 30000) { throw 'Too many archive entries.' }
    foreach ($entry in $Archive.Entries) {
        $name = $entry.FullName.Replace('\', '/')
        if (!$name -or $name -match '(^/|//|[\x00-\x1f:<>|"?*]|[. ](/|$))') {
            throw 'Invalid or ambiguous archive path.'
        }
        if ($index.ContainsKey($name)) { throw 'Duplicate archive path.' }
        $index.Add($name, $entry)
        if ($name -match '\.(lua|luac|dll|exe|cmd|bat|ps1|vbs|js|cfg)$') {
            Add-Finding 'Review additional code or configuration files.'
        }
    }
    return $index
}

function Read-BoundedEntry($Entry, [long]$Limit) {
    if (!$Entry -or $Entry.Length -lt 1 -or $Entry.Length -gt $Limit) {
        throw 'A required entry is missing, empty or exceeds the size limit.'
    }
    $buffer = [byte[]]::new(65536)
    $result = [IO.MemoryStream]::new()
    $inputStream = $Entry.Open()
    try {
        while (($count = $inputStream.Read($buffer, 0, $buffer.Length)) -gt 0) {
            if ($result.Length + $count -gt $Entry.Length) { throw 'Invalid uncompressed size.' }
            $result.Write($buffer, 0, $count)
        }
        if ($result.Length -ne $Entry.Length) { throw 'Incomplete archive entry.' }
        $result.Position = 0
        return ,$result
    } catch {
        $result.Dispose()
        throw
    } finally {
        $inputStream.Dispose()
    }
}

function Read-MapXml($Entry) {
    $stream = Read-BoundedEntry $Entry 8MB
    $settings = [Xml.XmlReaderSettings]::new()
    $settings.DtdProcessing = [Xml.DtdProcessing]::Prohibit
    $settings.XmlResolver = $null
    $settings.MaxCharactersInDocument = 8MB
    try {
        $reader = [Xml.XmlReader]::Create($stream, $settings)
        try {
            $document = [Xml.XmlDocument]::new()
            $document.XmlResolver = $null
            $document.Load($reader)
            return ,$document
        } finally { $reader.Dispose() }
    } finally { $stream.Dispose() }
}

function Test-MissionGraph([Xml.XmlElement]$Graph) {
    $nodes = @{}
    foreach ($node in $Graph.SelectNodes('Nodes/Node')) {
        $nodeId = $node.GetAttribute('Id')
        if (!$nodeId -or $nodes.ContainsKey($nodeId)) {
            Add-Finding 'A graph has a duplicate or missing node ID.'
        }
        $nodes[$nodeId] = $true
        if ($node.GetAttribute('Class') -in 'Game:ScriptCommand', 'System:ConsoleCommand') {
            Add-Finding 'Review embedded command nodes in the Sandbox flow graphs.'
        }
        if ($node.OuterXml -match 'sys_crashtest') {
            Add-Finding 'A graph references an engine crash-test control.'
        }
    }
    foreach ($edge in $Graph.SelectNodes('Edges/Edge')) {
        if (!$nodes.ContainsKey($edge.GetAttribute('nodeIn')) -or !$nodes.ContainsKey($edge.GetAttribute('nodeOut'))) {
            Add-Finding 'A graph edge refers to a missing node.'
        }
    }
}

$file = Get-Item -LiteralPath $Path
if ($file.PSIsContainer -or $file.Length -gt 1GB) { throw 'Expected one ZIP file up to 1 GiB.' }
$outer = [IO.Compression.ZipFile]::OpenRead($file.FullName)
try {
    $package = Read-Index $outer
    $paths = @($package.Keys | Where-Object { $_ -match '(^|/)level\.pak$' })
    if ($paths.Count -ne 1 -or $paths[0] -notmatch '^((?:game/)?levels/)?(multiplayer/(ia|tia|ps)/([^/]+))/level\.pak$') {
        throw 'Expected one multiplayer/ia, multiplayer/tia or multiplayer/ps map with a level.pak.'
    }
    $level = $Matches[2].ToLowerInvariant()
    $folder = $Matches[3]
    $baseName = $Matches[4]
    $directory = $paths[0].Substring(0, $paths[0].Length - 'level.pak'.Length)
    foreach ($name in $package.Keys) {
        if (!$name.EndsWith('/') -and !$name.StartsWith($directory, [StringComparison]::OrdinalIgnoreCase)) {
            Add-Finding 'Review files outside the map directory.'
        }
    }
    $meta = Read-MapXml $package["$directory$baseName.xml"]
    $rules = @($meta.SelectNodes('/MetaData/Gamerules/@*') | Where-Object {
        $_.LocalName -match '^MP[0-9]+$' -and $_.Value
    } | ForEach-Object { $_.Value })
    if (!$rules.Count) { Add-Finding 'Multiplayer game rules are missing.' }
    if ($GameType -and $rules -cnotcontains $GameType) {
        Add-Finding 'The requested game type is absent from map metadata.'
    }
    if (($folder -eq 'ps' -and $rules -notcontains 'PowerStruggle') -or
        ($folder -eq 'tia' -and $rules -notcontains 'TeamInstantAction') -or
        ($folder -eq 'ia' -and $rules.Count -eq 1 -and $rules -contains 'PowerStruggle')) {
        Add-Finding 'The map folder and game rules disagree.'
    }
    $pakStream = Read-BoundedEntry $package[$paths[0]] 256MB
    try {
        $pak = [IO.Compression.ZipArchive]::new($pakStream, [IO.Compression.ZipArchiveMode]::Read)
        try {
            $files = Read-Index $pak
            $info = Read-MapXml $files['levelinfo.xml']
            $sandbox = $info.DocumentElement.GetAttribute('Name').Replace('\', '/') -replace '^(?:game/)?levels/', ''
            if ($sandbox.TrimEnd('/') -ne $level) {
                Add-Finding 'The Sandbox level name and package path disagree.'
            }
            foreach ($mission in $info.SelectNodes('/LevelInfo/Missions/Mission')) {
                if (!$files.ContainsKey('mission_' + $mission.GetAttribute('Name') + '.xml')) {
                    Add-Finding 'A declared mission is missing.'
                }
            }
            $missions = @($files.Keys | Where-Object { $_ -match '^mission_[^/]+\.xml$' })
            if (!$missions.Count -or $missions.Count -gt 16) { throw 'Expected 1 to 16 mission files.' }
            $graphs = 0
            $nodes = 0
            $edges = 0
            foreach ($mission in $missions) {
                $xml = Read-MapXml $files[$mission]
                if ($xml.DocumentElement.LocalName -ne 'Mission') { throw 'Unexpected mission XML.' }
                if ($xml.DocumentElement.GetAttribute('Script') -or $xml.DocumentElement.GetAttribute('MusicScript')) {
                    Add-Finding 'Review external mission scripts.'
                }
                foreach ($graph in $xml.SelectNodes('//FlowGraph')) {
                    ++$graphs
                    $nodes += $graph.SelectNodes('Nodes/Node').Count
                    $edges += $graph.SelectNodes('Edges/Edge').Count
                    Test-MissionGraph $graph
                }
            }
        } finally { $pak.Dispose() }
    } finally { $pakStream.Dispose() }
} finally { $outer.Dispose() }

[pscustomobject]@{
    LevelName = $level
    Rules = $rules
    Missions = $missions.Count
    Graphs = $graphs
    Nodes = $nodes
    Edges = $edges
    Findings = $findings.ToArray()
    Passed = ($findings.Count -eq 0)
}
if ($findings.Count -and !$ReportOnly) {
    throw ('Map review required. ' + ($findings -join ' '))
}
