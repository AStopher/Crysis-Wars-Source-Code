<#
.SYNOPSIS
    Build and run the four standalone x64 C++20 server checks offline.
.DESCRIPTION
    Uses Visual Studio 2022 or 2026 with Desktop development with C++.
    Run from Windows PowerShell or PowerShell 7. No game files are loaded.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$command = Get-Command MSBuild.exe -CommandType Application -ErrorAction SilentlyContinue |
    Select-Object -First 1
if ($command) {
    $msbuild = $command.Source
} else {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (!(Test-Path -LiteralPath $vswhere -PathType Leaf)) {
        throw 'Run from a Visual Studio Developer PowerShell with the x64 C++ tools installed.'
    }
    $install = & $vswhere -latest -products '*' -version '[17.0,19.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.Component.MSBuild -property installationPath
    if ($LASTEXITCODE -ne 0 -or !$install) {
        throw 'Visual Studio 2022 or 2026 with MSBuild and the x64 C++ tools is required.'
    }
    $msbuild = Join-Path $install 'MSBuild\Current\Bin\MSBuild.exe'
}

$suites = 'MovementGuard', 'HitValidation', 'RocketAuthority', 'FairPlay'
foreach ($suite in $suites) {
    $source = Join-Path $PSScriptRoot "$suite\$($suite)Tests.cpp"
    if (!(Test-Path -LiteralPath $source -PathType Leaf)) { throw "Missing test source $source" }
}

# Separate outputs for every suite and invocation. A stale executable can
# never turn a compiler failure into a passing result.
$temp = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\BinTemp'))
$buildRoot = [IO.Directory]::CreateDirectory($temp)
if ($buildRoot.Attributes -band [IO.FileAttributes]::ReparsePoint) {
    throw 'BinTemp must be a local directory.'
}
$work = [IO.Path]::GetFullPath((Join-Path $temp ('WarsFairPlay-' + [guid]::NewGuid().ToString('N'))))
$null = New-Item -ItemType Directory -Path $work
try {
    $project = Join-Path $work 'FairPlay.vcxproj'
    @'
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
    <ProjectConfiguration Include="Profile|x64">
      <Configuration>Profile</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
  </ItemGroup>
  <PropertyGroup Label="Globals">
    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
  <PropertyGroup Label="Configuration">
    <ConfigurationType>Application</ConfigurationType>
    <PlatformToolset Condition="'$(VisualStudioVersion)' == '17.0'">v143</PlatformToolset>
    <PlatformToolset Condition="'$(VisualStudioVersion)' == '18.0'">v145</PlatformToolset>
    <UseDebugLibraries>false</UseDebugLibraries>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.props" />
  <PropertyGroup>
    <TargetName>$(Suite)Tests</TargetName>
    <LinkIncremental>false</LinkIncremental>
    <OutDir>$(ProjectDir)bin\</OutDir>
    <IntDir>$(ProjectDir)obj\$(Suite)\</IntDir>
  </PropertyGroup>
  <ItemDefinitionGroup>
    <ClCompile>
      <LanguageStandard>stdcpp20</LanguageStandard>
      <ConformanceMode>true</ConformanceMode>
      <WarningLevel>Level4</WarningLevel>
      <Optimization>MaxSpeed</Optimization>
      <ExceptionHandling>Sync</ExceptionHandling>
      <DebugInformationFormat>None</DebugInformationFormat>
    </ClCompile>
    <Link>
      <SubSystem>Console</SubSystem>
      <GenerateDebugInformation>false</GenerateDebugInformation>
    </Link>
  </ItemDefinitionGroup>
  <ItemGroup>
    <ClCompile Include="$(TestRoot)\$(Suite)\$(Suite)Tests.cpp" />
  </ItemGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.targets" />
</Project>
'@ | Set-Content -LiteralPath $project -Encoding UTF8

    foreach ($suite in $suites) {
        Write-Output "Building $suite"
        & $msbuild $project /nologo /nr:false /verbosity:quiet /p:Configuration=Profile /p:Platform=x64 /p:PreferredToolArchitecture=x64 "/p:TestRoot=$PSScriptRoot" "/p:Suite=$suite"
        if ($LASTEXITCODE -ne 0) { throw "$suite build failed with exit code $LASTEXITCODE." }

        $exe = Join-Path $work "bin\$($suite)Tests.exe"
        if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw "MSBuild did not create $exe." }
        & $exe
        if ($LASTEXITCODE -ne 0) { throw "$suite failed with exit code $LASTEXITCODE." }
        Write-Output "Passed $suite"
    }
} finally {
    $dir = Get-Item -LiteralPath $work -Force
    if ($dir.FullName -ne $work -or $dir.Parent.FullName -ne $temp -or
        $dir.Name -notmatch '^WarsFairPlay-[0-9a-f]{32}$' -or
        ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Unexpected temporary build directory. Cleanup stopped.'
    }
    if ((Get-Item -LiteralPath $temp -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw 'The build root changed. Cleanup stopped.'
    }
    Remove-Item -LiteralPath $dir.FullName -Recurse -Force
}
