<#
.SYNOPSIS
    Check a Crysis Wars GameDll's machine type and named exports without loading it.
.DESCRIPTION
    Run from a Visual Studio developer shell. A reference DLL must be for the same
    platform. This checks the loader entry points only. It cannot check C++ object
    layouts, game behaviour or the Lua API provided by a particular server mod.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$Path,

    [ValidateSet('Win32', 'x64')]
    [string]$Platform,

    [string]$Reference,

    [switch]$BaseGame
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$dumpbin = (Get-Command dumpbin.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source

function Read-GameDllExports {
    param([Parameter(Mandatory = $true)][string]$File)
    $fullPath = (Get-Item -LiteralPath $File -ErrorAction Stop).FullName
    $lines = & $dumpbin /nologo /headers /exports $fullPath
    if ($LASTEXITCODE -ne 0) {
        throw "DUMPBIN failed for $fullPath"
    }

    $machine = $null
    $exports = @{}
    foreach ($line in $lines) {
        if ($line -match '^\s*(14C|8664)\s+machine\b') {
            $machine = if ($Matches[1] -eq '14C') { 'Win32' } else { 'x64' }
        }
        if ($line -cmatch '^\s*(\d+)\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]{8}\s+(CreateGame|CreateGameStartup|CryModuleGetMemoryInfo)(?:\s|$)') {
            $exports[$Matches[2]] = [int]$Matches[1]
        }
    }
    if (!$machine) { throw "$fullPath is not a supported x86 or x64 image." }
    $required = @('CreateGame', 'CryModuleGetMemoryInfo')
    if ($BaseGame) { $required += 'CreateGameStartup' }
    foreach ($name in $required) {
        if (!$exports.ContainsKey($name)) { throw "Missing export $name in $fullPath" }
    }
    [pscustomobject]@{
        File = $fullPath
        Platform = $machine
        CreateGame = $exports['CreateGame']
        CreateGameStartup = $exports['CreateGameStartup']
        CryModuleGetMemoryInfo = $exports['CryModuleGetMemoryInfo']
    }
}

$result = Read-GameDllExports -File $Path
if ($Platform -and $Platform -ne $result.Platform) {
    throw "Expected $Platform, found $($result.Platform)."
}
if ($Reference) {
    $other = Read-GameDllExports -File $Reference
    if ($other.Platform -ne $result.Platform) {
        throw "Reference and target have different architectures."
    }
    $compared = @('CreateGame', 'CryModuleGetMemoryInfo')
    if ($BaseGame) { $compared += 'CreateGameStartup' }
    foreach ($name in $compared) {
        if ($other.$name -ne $result.$name) {
            throw "$name export ordinals differ between the reference and target."
        }
    }
}
$result
