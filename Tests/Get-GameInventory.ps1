<#
.SYNOPSIS
    Inventory a local Crysis Wars installation without running game code.
.DESCRIPTION
    Use a Visual Studio Developer PowerShell with DUMPBIN available. This
    diagnostic reads imports, exports and package indexes without modifying the
    installation. Treat the size categories as review candidates only.
#>
[CmdletBinding()]
param([Parameter(Mandatory = $true)][string]$Root)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$base = (Get-Item -LiteralPath $Root -ErrorAction Stop).FullName.TrimEnd('\')
if (!(Test-Path -LiteralPath (Join-Path $base 'Game') -PathType Container)) {
    throw 'Choose the installation directory containing Game and Bin32 or Bin64.'
}
$dumpbin = (Get-Command dumpbin.exe -CommandType Application | Select-Object -First 1).Source
Add-Type -AssemblyName System.IO.Compression.FileSystem

# Assemblies in WinSxS still depend on the application's activation context.
# Record candidates separately from DLLs next to the game and in the system path.
$runtimeFolders = @{}
foreach ($cpu in 'x86', 'amd64') {
    $runtimeFolders[$cpu] = @(Get-ChildItem -LiteralPath (Join-Path $env:SystemRoot 'WinSxS') -Directory -Filter ($cpu + '_microsoft.vc80.crt_*') -ErrorAction SilentlyContinue)
}

function Read-Module($Item, $Platform) {
    $lines = @(& $dumpbin /nologo /headers /exports /dependents $Item.FullName)
    if ($LASTEXITCODE) { throw "Could not read the PE headers for $($Item.Name)." }
    $exports = [ordered]@{}
    $imports = [System.Collections.Generic.List[string]]::new()
    $machine = 'unknown'
    foreach ($line in $lines) {
        if ($line -match '^\s*(14C|8664)\s+machine\b') {
            $machine = if ($Matches[1] -eq '14C') { 'Win32' } else { 'x64' }
        }
        if ($line -cmatch '^\s*(\d+)\s+[a-fA-F0-9]+\s+[a-fA-F0-9]{8}\s+(CreateGameStartup|CreateEditorGame|CreateGame|CreateGameFramework|CryModuleGetMemoryInfo|CreateNetwork|CreateSystemInterface)(\s|$)') {
            $exports[$Matches[2]] = [int]$Matches[1]
        }
        if ($line -match '^\s+([a-z0-9_.+-]+\.dll)\s*$') {
            if (!$imports.Contains($Matches[1])) { $imports.Add($Matches[1]) }
        }
    }
    $system = if ($Platform -eq 'Win32' -and [Environment]::Is64BitOperatingSystem) { 'SysWOW64' } else { 'System32' }
    $systemRoot = Join-Path $env:SystemRoot $system
    $cpu = if ($Platform -eq 'Win32') { 'x86' } else { 'amd64' }
    $sideBySide = @($imports | Where-Object {
        if ($_ -match '^msvc[pr]80\.dll$') {
            foreach ($folder in $runtimeFolders[$cpu]) {
                if (Test-Path -LiteralPath (Join-Path $folder.FullName $_) -PathType Leaf) { return $true }
            }
        }
        return $false
    })
    $review = @($imports | Where-Object {
        $sideBySide -notcontains $_ -and
        $_ -match '^(cry|msvc|vcruntime|concrt|dxgi|d3d|d3dx|xinput|xaudio|xact|dinput|bink|fmod|mfc)' -and
        !(Test-Path -LiteralPath (Join-Path $Item.DirectoryName $_)) -and
        !(Test-Path -LiteralPath (Join-Path $systemRoot $_))
    })
    [pscustomobject]@{
        File = $Item.FullName.Substring($base.Length + 1)
        Machine = $machine
        ExpectedMachine = $Platform
        Version = $Item.VersionInfo.FileVersion
        Bytes = $Item.Length
        SHA256 = (Get-FileHash -LiteralPath $Item.FullName -Algorithm SHA256).Hash
        EntryPoints = $exports
        Imports = $imports.ToArray()
        SideBySideCandidates = $sideBySide
        DependenciesToReview = $review
    }
}

function Read-Package($Item) {
    $ui = [System.Collections.Generic.List[string]]::new()
    $count = 0
    $status = 'Indexed'
    try {
        $zip = [IO.Compression.ZipFile]::OpenRead($Item.FullName)
        try {
            $count = $zip.Entries.Count
            foreach ($entry in $zip.Entries) {
                if ($entry.FullName -match '\.(gfx|swf)$' -and $entry.FullName -notmatch '[\x00-\x1f]') {
                    $ui.Add($entry.FullName)
                }
            }
        } finally { $zip.Dispose() }
    } catch {
        $status = 'Index unavailable'
    }
    [pscustomobject]@{
        File = $Item.FullName.Substring($base.Length + 1)
        Bytes = $Item.Length
        Status = $status
        Entries = $count
        Flash = $ui.ToArray()
    }
}

$modules = @(foreach ($arch in 'Bin32', 'Bin64') {
    $folder = Join-Path $base $arch
    if (!(Test-Path -LiteralPath $folder -PathType Container)) { continue }
    $platform = if ($arch -eq 'Bin32') { 'Win32' } else { 'x64' }
    foreach ($image in (Get-ChildItem -LiteralPath $folder -File)) {
        if ($image.Name -match '^(Crysis.*\.exe|Cry(Game|System|Action|Network|ScriptSystem|Render.*)\.dll)$') {
            Read-Module $image $platform
        }
    }
})
if (!$modules.Count) { throw 'No matching game executables or DLLs were found.' }
$groups = [ordered]@{}
$packages = [System.Collections.Generic.List[object]]::new()
[long]$total = 0
foreach ($file in (Get-ChildItem -LiteralPath $base -File -Recurse -Force -Attributes !ReparsePoint)) {
    $relative = $file.FullName.Substring($base.Length + 1).Replace('\','/')
    $category = switch -Regex ($relative) {
        '^Bin32/' { '32-bit binaries'; break }
        '^Bin64/' { '64-bit binaries'; break }
        '^Game/Levels/Multiplayer/' { 'Multiplayer levels'; break }
        '^Game/Levels/' { 'Other level folders to review'; break }
        '^Game/Localized/' { 'Language resources'; break }
        '^Game/.*\.(bik|wmv|usm)$' { 'Video files to review'; break }
        '^Game/' { 'Other game content'; break }
        '^Mods/' { 'Installed mods'; break }
        '^(Support|redist|__Installer|_CommonRedist|Tools|Editor)/' { 'Installers and optional tools'; break }
        default { 'Other files' }
    }
    $groups[$category] = [long]$groups[$category] + $file.Length
    $total += $file.Length
    if ($relative -match '^Game/[^/]+\.pak$') { $packages.Add((Read-Package $file)) }
}
[pscustomobject]@{
    TotalBytes = $total
    Categories = $groups
    Modules = $modules
    Packages = $packages.ToArray()
}
