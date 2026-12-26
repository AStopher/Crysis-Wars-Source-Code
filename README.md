# Crysis Wars C++20 mod SDK

This branch builds the Crysis Wars game module and exposes the CryAction and CryCommon headers for mod development. The [original SDK snapshot](https://github.com/AStopher/Crysis-Wars-Source-Code/tree/9cfe9fa887f6583b72f3bf1dc3c5609077e44fc6) remains available for comparison.

## Build in Visual Studio

Install Visual Studio with **Desktop development with C++**, the x86 and x64 MSVC tools and a Windows 10 or 11 SDK. The solution selects v143 under Visual Studio 2022 and v145 under Visual Studio 2026.

1. Open [CrysisWarsMod.sln](Mods/CrysisWarsMod/Code/CrysisWarsMod.sln).
2. Select **Profile** for a game build or **Debug** for development. Choose **Win32** for a 32-bit host or **x64** for a 64-bit host.
3. Choose **Build Solution**. GameDll produces the mod DLL. CryCommon and CryActionInterfaces expose the SDK sources in Solution Explorer. SDKTests builds a standalone test program.

From a Visual Studio Developer PowerShell at the repository root, the equivalent x64 Profile build is

```powershell
$solution = 'Mods\CrysisWarsMod\Code\CrysisWarsMod.sln'
MSBuild.exe $solution /m /p:Configuration=Profile /p:Platform=x64
```

| Configuration | Win32 output | x64 output |
| --- | --- | --- |
| Profile | `Mods/CrysisWarsMod/Bin32/CrysisWarsMod.dll` | `Mods/CrysisWarsMod/Bin64/CrysisWarsMod.dll` |
| Debug | `Mods/CrysisWarsMod/Bin32/Debug/CrysisWarsMod.dll` | `Mods/CrysisWarsMod/Bin64/Debug/CrysisWarsMod.dll` |

For an engine test, put the matching Profile DLL in the corresponding mod folder in your own game installation. Keep a backup of the old DLL. Use the matching Crysis Wars executable with `-mod CrysisWarsMod`. The retail engine, game data, scripts and MSVC runtime are external dependencies. Build outputs stay separate from installed games.

## Verify a build

Run the tests for the configuration and platform just built. These commands use the x64 Profile paths.

```powershell
.\BinTemp\x64\Profile\Tests\SDKTests.exe
.\Tests\Test-GameDll.ps1 -Path .\Mods\CrysisWarsMod\Bin64\CrysisWarsMod.dll -Platform x64
```

The executable tests allocation, byte order, key comparisons, hash maps and gameplay event data without loading the game. The PowerShell check uses Visual Studio's DUMPBIN to read the PE architecture and exports. Add `-Reference <path-to-existing-dll>` to compare the two SDK entry points and their ordinals without executing either DLL.

See [migration notes and runtime checks](Docs/Modernization.md) before deploying a rebuilt mod.

## Server slot configuration

The [original README](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/9cfe9fa887f6583b72f3bf1dc3c5609077e44fc6/README.md) describes a separate change to the server player limit.
