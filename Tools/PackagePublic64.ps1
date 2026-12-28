<#
.SYNOPSIS
    Package the public x64 Profile launchers, DirectX dependencies and game modules.
.DESCRIPTION
    Run in Visual Studio Developer PowerShell after a clean build of all targets.
    Release output requires the exact clean Git revision. -ValidateOnly also works
    with local changes and checks a temporary ZIP without publishing it.
.EXAMPLE
    .\Tools\PackagePublic64.ps1 -Revision (git rev-parse HEAD) -OutputPath ..\WarsProfile.zip
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('\A[a-f0-9]{40}\z')][string]$Revision,
    [Parameter(Mandatory)][ValidateNotNullOrEmpty()][string]$OutputPath,
    [ValidateNotNullOrEmpty()][string[]]$ForbiddenText = @(),
    [switch]$ValidateOnly
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath)
$directory = [IO.Path]::GetDirectoryName($target)
if ([IO.Path]::GetExtension($target) -ne '.zip' -or !(Test-Path -LiteralPath $directory -PathType Container)) {
    throw 'Specify a new .zip file in an existing directory.'
}
if (Test-Path -LiteralPath $target) { throw "Distribution already exists: $target" }
$head = & git -C $root rev-parse --verify HEAD
if ($LASTEXITCODE -ne 0 -or $head -cne $Revision) { throw 'Revision must match the full Git HEAD.' }
$changes = & git -C $root status --porcelain --untracked-files=normal
if ($LASTEXITCODE -ne 0) { throw 'Could not check the working tree.' }
if ($changes -and !$ValidateOnly) { throw 'A release requires a clean working tree.' }

$launcher = 'BinTemp/x64/Profile/Launcher'
$paths = [ordered]@{
    'Bin64/WarsLauncher.exe'        = "$launcher/WarsLauncher.exe"
    'Bin64/WarsLauncherCompact.exe' = "$launcher/WarsLauncherCompact.exe"
}
$modules = [ordered]@{
    'Standard/Mods/CrysisWarsMod/Bin64/CrysisWarsMod.dll' = 'Mods/CrysisWarsMod/Bin64/CrysisWarsMod.dll'
    'ServerExample/Mods/ExampleSSM/Bin64/ExampleSSM.dll'   = 'BinTemp/x64/Profile/LegacyServer/ExampleSSM.dll'
    'ExperimentalBase/Bin64/CryGame.dll'                   = 'BinTemp/x64/Profile/BaseGame/CryGame.dll'
}
$hashes = Import-PowerShellDataFile -LiteralPath (Join-Path $root 'Code/Launcher/DirectXRuntime.psd1')
$required = 'xinput1_3.dll', 'd3dx9_34.dll', 'd3dx10_34.dll', 'd3dcompiler_34.dll'
if ($hashes.Count -ne $required.Count) { throw 'Expected exactly four DirectX runtime hashes.' }
foreach ($dll in $required) {
    if ($hashes[$dll] -isnot [string] -or $hashes[$dll] -notmatch '\A[a-f0-9]{64}\z') {
        throw "Missing or invalid SHA-256 for $dll"
    }
    $paths["Bin64/$dll"] = "$launcher/$dll"
}
foreach ($name in $modules.Keys) { $paths[$name] = $modules[$name] }

function Assert-PublicImage([string]$Name, [byte[]]$Bytes) {
    if ($Bytes.Length -lt 64 -or [BitConverter]::ToUInt16($Bytes, 0) -ne 0x5A4D) {
        throw "Expected an executable image for $Name"
    }
    $pe = [BitConverter]::ToInt32($Bytes, 60)
    if ($pe -lt 64 -or $pe -gt ($Bytes.Length - 26) -or
        [BitConverter]::ToUInt32($Bytes, $pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($Bytes, $pe + 4) -ne 0x8664 -or
        [BitConverter]::ToUInt16($Bytes, $pe + 24) -ne 0x20b) {
        throw "Expected an x64 PE image for $Name"
    }
    $flags = [BitConverter]::ToUInt16($Bytes, $pe + 22)
    if ([bool]($flags -band 0x2000) -ne ($Name -like '*.dll')) { throw "Wrong image type for $Name" }
    if ($Name -like '*.exe' -and [bool]($flags -band 0x20) -ne ($Name -eq 'Bin64/WarsLauncher.exe')) {
        throw "Wrong large address setting for $Name"
    }
    foreach ($encoding in [Text.Encoding]::ASCII, [Text.Encoding]::Unicode) {
        $text = $encoding.GetString($Bytes)
        if ($text -match 'OfflineLoadTrace11|Local QA|-offline-timing\.log|192\.168\.|[a-z]:[\\/]Users[\\/]') {
            throw "Diagnostic marker, local path or private address in $Name"
        }
        foreach ($marker in @($root) + $ForbiddenText) {
            if ($text.IndexOf($marker, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
                throw "Local build path or excluded text in $Name"
            }
        }
    }
}

function Get-PayloadHash([byte[]]$Bytes) {
    $inputStream = [IO.MemoryStream]::new($Bytes, $false)
    try { (Get-FileHash -InputStream $inputStream -Algorithm SHA256).Hash.ToLowerInvariant() }
    finally { $inputStream.Dispose() }
}

function Write-PackageEntry($Archive, [string]$Name, [byte[]]$Bytes) {
    $entry = $Archive.CreateEntry($Name, [IO.Compression.CompressionLevel]::Optimal)
    $output = $entry.Open()
    try { $output.Write($Bytes, 0, $Bytes.Length) }
    finally { $output.Dispose() }
}

$utf8 = [Text.UTF8Encoding]::new($false)
$template = [IO.File]::ReadAllText((Join-Path $root 'Docs/PublicProfile64.md'))
$readme = $utf8.GetBytes($template.Replace('@@REV@@', $Revision))
$expected = [ordered]@{}
$manifest = [Text.StringBuilder]::new()
Add-Type -AssemblyName System.IO.Compression
$temp = Join-Path $directory ('public-profile-' + [guid]::NewGuid().ToString('N') + '.zip')
$stream = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
try {
    $zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create, $true)
    try {
        foreach ($name in $paths.Keys) {
            $file = Join-Path $root $paths[$name]
            if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing build output: $file" }
            # Hold the input stable while DUMPBIN reads its export table.
            $source = [IO.File]::OpenRead($file)
            try {
                $data = [IO.File]::ReadAllBytes($file)
                $hash = Get-PayloadHash $data
                $leaf = [IO.Path]::GetFileName($name)
                if ($hashes.ContainsKey($leaf) -and $hash -ne $hashes[$leaf]) {
                    throw "Unexpected DirectX SHA-256 for $leaf"
                }
                Assert-PublicImage $name $data
                if ($modules.Contains($name)) {
                    $base = $name -like 'ExperimentalBase/*'
                    $exports = & (Join-Path $root 'Tests/Test-GameDll.ps1') -Path $file -BaseGame:$base
                    if ($name -like 'ServerExample/*' -and
                        ($exports.CreateGame -ne 2 -or $exports.CryModuleGetMemoryInfo -ne 3)) {
                        throw 'Build ExampleSSM with LegacyServerOrdinals=true.'
                    }
                }
            } finally { $source.Dispose() }
            Write-PackageEntry $zip $name $data
            $expected[$name] = $hash
        }
        $installer = 'Tools/Use-CrysisLauncher.ps1'
        $installerBytes = [IO.File]::ReadAllBytes((Join-Path $root $installer))
        Write-PackageEntry $zip $installer $installerBytes
        $expected[$installer] = Get-PayloadHash $installerBytes
        Write-PackageEntry $zip 'README.md' $readme
        $expected['README.md'] = Get-PayloadHash $readme
        foreach ($name in $expected.Keys) {
            [void]$manifest.AppendLine("$($expected[$name])  $name")
        }
        $sums = $utf8.GetBytes($manifest.ToString())
        Write-PackageEntry $zip 'SHA256SUMS.txt' $sums
        $expected['SHA256SUMS.txt'] = Get-PayloadHash $sums
    } finally { $zip.Dispose() }

    $stream.Position = 0
    $zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Read, $true)
    try {
        if ($zip.Entries.Count -ne $expected.Count) { throw 'Unexpected archive size.' }
        foreach ($name in $expected.Keys) {
            $entry = $zip.GetEntry($name)
            if (!$entry) { throw "Missing ZIP entry: $name" }
            $payload = $entry.Open()
            try {
                $actual = (Get-FileHash -Algorithm SHA256 -InputStream $payload).Hash
                if ($actual -ne $expected[$name]) { throw "ZIP hash mismatch for $name" }
            } finally { $payload.Dispose() }
        }
    } finally { $zip.Dispose() }
    $stream.Dispose()
    if ($ValidateOnly) {
        Write-Output "Validated $($expected.Count) ZIP entries. No release was written."
    } else {
        [IO.File]::Move($temp, $target)
        (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
        (Get-Item -LiteralPath $target).Length
    }
} finally {
    $stream.Dispose()
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
}
