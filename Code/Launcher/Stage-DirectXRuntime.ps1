# Only stage the four pinned Microsoft x64 components. This script never loads them.
[CmdletBinding()]
param(
    [string]$Source,
    [Parameter(Mandatory)][string]$Destination,
    [switch]$Clean
)
Set-StrictMode -Version 3
$ErrorActionPreference = 'Stop'
# MSBuild can inherit a module search path from another PowerShell edition.
Import-Module (Join-Path $PSHOME 'Modules\Microsoft.PowerShell.Utility\Microsoft.PowerShell.Utility.psd1')
$pins = Import-PowerShellDataFile -LiteralPath (Join-Path $PSScriptRoot 'DirectXRuntime.psd1')
$marker = Join-Path $Destination 'obj\WarsDirectXRuntime.txt'

function Test-RuntimeFile([string]$Path, [string]$Expected) {
    (Test-Path -LiteralPath $Path -PathType Leaf) -and
        (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -eq $Expected
}

# Both launcher variants use the same directory. Keep shared files until the last
# variant is cleaned, and only remove unchanged copies created by this script.
if ($Clean) {
    if (!(Test-Path -LiteralPath $marker) -or
        (Test-Path -LiteralPath (Join-Path $Destination 'WarsLauncher.exe')) -or
        (Test-Path -LiteralPath (Join-Path $Destination 'WarsLauncherCompact.exe'))) { return }
    $owned = Get-Content -LiteralPath $marker
    foreach ($name in $pins.Keys) {
        $path = Join-Path $Destination $name
        if ($name -in $owned -and (Test-RuntimeFile $path $pins[$name])) {
            Remove-Item -LiteralPath $path
        }
    }
    Remove-Item -LiteralPath $marker
    return
}

# Validate every source before changing any output, including on incremental builds.
if (!$Source) { $Source = Join-Path $PSScriptRoot '..\..\BinTemp\DirectXRuntime' }
$problems = foreach ($name in $pins.Keys) {
    $path = Join-Path $Source $name
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { "missing $name" }
    elseif (!(Test-RuntimeFile $path $pins[$name])) { "SHA-256 mismatch for $name" }
}
if ($problems) {
    throw "Invalid x64 DirectX runtime in '$Source' ($($problems -join ', ')). Populate BinTemp\DirectXRuntime or set /p:WarsDirectXRuntimeDir to a verified folder. See Docs/WindowsLauncher.md."
}

[void][IO.Directory]::CreateDirectory($Destination)
foreach ($name in $pins.Keys) {
    $target = Join-Path $Destination $name
    if (Test-RuntimeFile $target $pins[$name]) { continue }
    $new = !(Test-Path -LiteralPath $target)
    Copy-Item -LiteralPath (Join-Path $Source $name) -Destination $target
    if (!(Test-RuntimeFile $target $pins[$name])) { throw "Failed to verify $target after copying." }
    if ($new) {
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $marker))
        Add-Content -LiteralPath $marker -Value $name -Encoding Ascii
    }
}
Write-Output "Verified four x64 DirectX libraries in $Destination"
