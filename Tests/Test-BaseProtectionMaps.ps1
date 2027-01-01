# Exercise the SDK's Power Struggle protection on retail maps without extracting game data.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $GameDirectory,
    [Parameter(Mandatory)][string] $SDKTests
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Read-MapXml([string] $Pak, [string] $EntryName) {
    $archive = [IO.Compression.ZipFile]::OpenRead((Get-Item -LiteralPath $Pak).FullName)
    try {
        $entry = $archive.GetEntry($EntryName)
        if (!$entry) { throw "Missing $EntryName in $Pak" }
        $settings = [Xml.XmlReaderSettings]::new()
        $settings.CloseInput = $true
        $settings.MaxCharactersInDocument = 16777216
        $reader = [Xml.XmlReader]::Create($entry.Open(), $settings)
        try {
            $doc = [Xml.XmlDocument]::new()
            $doc.Load($reader)
            return $doc
        } finally { $reader.Dispose() }
    } finally { $archive.Dispose() }
}

function Get-StockLayouts {
    $library = Read-MapXml (Join-Path $GameDirectory 'GameData.pak') 'Libs/EntityArchetypes/Props.xml'
    $archetypes = @{}
    foreach ($item in $library.EntityPrototypeLibrary.EntityPrototype) {
        if ($item.Class -in 'AutoTurret', 'AutoTurretAA') {
            $archetypes["Props.$($item.Name)"] = $item.Properties
        }
    }

    $teams = @{ '' = 0; black = 1; tan = 2 }
    $maps = 'Beach', 'Crossroads', 'Desolation', 'Frost', 'Mesa', 'Plantation', 'Refinery', 'Shore', 'Tarmac', 'Training'
    foreach ($map in $maps) {
        $pak = Join-Path $GameDirectory "Levels\Multiplayer\PS\$map\level.pak"
        $mission = Read-MapXml $pak 'mission_mission0.xml'
        "map $map"
        foreach ($entity in $mission.Mission.Objects.Entity) {
            $class = $entity.EntityClass
            if ($class -notin 'HQ', 'SpawnGroup', 'AutoTurret', 'AutoTurretAA', 'SpawnPoint', 'Factory', 'AlienEnergyPoint') { continue }
            $props = $entity.Properties
            # Retail turrets inherit team and weapon properties from their archetype.
            if (!$props -and $entity.Archetype) { $props = $archetypes[$entity.Archetype] }
            if (!$props -or !$teams.ContainsKey([string]$props.teamName)) {
                throw "Missing properties or unknown team for $class on $map."
            }
            $team = $teams[[string]$props.teamName]
            $pos = $entity.Pos.Replace(',', ' ')
            if ($class -eq 'HQ') {
                "hq $team $pos"
            } elseif ($class -eq 'SpawnGroup' -and $props.bDefault -eq '1' -and $props.bCapturable -eq '0') {
                "spawn $team $pos"
            } elseif ($class -in 'AutoTurret', 'AutoTurretAA') {
                $gun = $props.GunTurret
                "turret $team $pos $($gun.MGRange) $($gun.RocketRange) $($gun.bVehiclesOnly) $($gun.bAirVehiclesOnly)"
            } elseif ($class -eq 'SpawnPoint') {
                "point $team $pos"
            } elseif ($props.bCapturable -eq '1') {
                "objective 0 $pos"
            }
        }
        'end'
    }
}

Get-StockLayouts | & $SDKTests --ps-layout
if ($LASTEXITCODE) { throw "Power Struggle layout checks failed (SDKTests exit $LASTEXITCODE)." }
