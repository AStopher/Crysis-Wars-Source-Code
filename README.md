# Crysis Wars x64 C++20 mod SDK

This branch builds the Crysis Wars game module and exposes the CryAction and CryCommon headers for mod development. The [original SDK snapshot](https://github.com/AStopher/Crysis-Wars-Source-Code/tree/9cfe9fa887f6583b72f3bf1dc3c5609077e44fc6) remains available for comparison.

[Server fair play](Docs/FairPlay.md) covers kick-only enforcement, movement and hit checks, server-controlled LAW rockets, and optional BasicActor comparison for matched builds.

## Build in Visual Studio

Install Visual Studio with **Desktop development with C++**, the x64 MSVC tools and a Windows 10 or 11 SDK. The solution selects v143 under Visual Studio 2022 and v145 under Visual Studio 2026.

Before building the solution, [prepare the four x64 DirectX libraries](Docs/WindowsLauncher.md#prepare-the-directx-libraries) in `BinTemp\DirectXRuntime` or set `WarsDirectXRuntimeDir` to a verified source directory. Every launcher build checks their hashes and stages them beside the executable. Building GameDll by itself does not require the launcher cache.

1. Open [CrysisWarsMod.sln](Mods/CrysisWarsMod/Code/CrysisWarsMod.sln).
2. Select **Profile** for a game build or **Debug** for development. Select **x64**, the only supported platform.
3. Choose **Build Solution**. GameDll produces the mod DLL. CryCommon and CryActionInterfaces expose the SDK sources in Solution Explorer. WarsLauncher builds a Windows 11 client and dedicated host. SDKTests builds a standalone test program.

From a Visual Studio Developer PowerShell at the repository root, the equivalent x64 Profile build is

```powershell
$solution = 'Mods\CrysisWarsMod\Code\CrysisWarsMod.sln'
MSBuild.exe $solution /m /p:Configuration=Profile /p:Platform=x64
```

| Target | x64 output |
| --- | --- |
| Profile mod | `Mods/CrysisWarsMod/Bin64/CrysisWarsMod.dll` |
| Debug mod | `Mods/CrysisWarsMod/Bin64/Debug/CrysisWarsMod.dll` |
| Profile launcher | `BinTemp/x64/Profile/Launcher/WarsLauncher.exe` and the four DirectX DLLs beside it |

For an engine test, put the matching Profile DLL in the corresponding mod folder in your own game installation. Keep a backup of the old DLL. Keep the original x64 game module for `-mod CrysisWarsMod`. The retail engine, game data, scripts and MSVC runtime are external dependencies. Build outputs stay separate from installed games.

See [Windows 11 startup](Docs/WindowsLauncher.md) for the x64 launcher, DirectX preflight and startup checks. To run without `-mod`, use the [base game target](Docs/BaseGame.md) in a separate copy. Rebuild older server mods from source for x64. A 32-bit DLL cannot load in an x64 process.

See [Windows launch checks and test copies](Docs/InstalledGame.md) to inspect your installed binaries, review dependencies and stage a smaller multiplayer copy.

## Verify a build

Run the tests for the configuration and platform just built. These commands use the x64 Profile paths.

```powershell
.\BinTemp\x64\Profile\Tests\SDKTests.exe
.\Tests\Test-GameDll.ps1 -Path .\Mods\CrysisWarsMod\Bin64\CrysisWarsMod.dll -Platform x64
```

The executable tests allocation, byte order, key comparisons, hash maps and gameplay event data without loading the game. The PowerShell check uses Visual Studio's DUMPBIN to read the PE architecture and exports. Add `-Reference <path-to-existing-dll>` to compare the two SDK entry points and their ordinals without executing either DLL.

See [migration notes and runtime checks](Docs/Modernization.md) before deploying a rebuilt mod.

## Server-side mods

Use the [server mod guide](Docs/ServerMods.md) to build the example, add C++20 callbacks or adapt older player callbacks. The solution can select a mod from a local MSBuild property sheet and keep its output separate.

For custom maps, use the [map compatibility guide](Docs/MapCompatibility.md) to check a ZIP before installation, query the level catalogue and register a trusted server setup.

## Loading screen

The [map loading animation](Docs/LoadingScreen.md) uses elapsed time for the circle and dots. In windowed mode Windows can continue animating the highlight during long asset reads. The client setting `cl_loadingAnimation` selects the default windowed ring (2), timed Flash only (1) or original progress-driven animation (0). No game package changes are needed.

## HTTPS map downloads

Set `net_mapDownloadURL` to a direct HTTPS ZIP on the server. Clients need the rebuilt GameDll. See [HTTPS setup and tests](Docs/HttpsMaps.md) for package layout, transfer checks and deployment instructions.

## Server player slots

Set `sv_maxplayers` in `server.cfg` or the server console after the mod loads and before starting a map. For example, to request 64 slots, use

```text
sv_maxplayers 64
```

The [original workaround](http://www.cryengine.com/community/viewtopic.php?t=66401) replaces the engine's change callback for the lifetime of the mod. It preserves an existing setting of 2 or higher and enforces a minimum of 2. It leaves the default unchanged. Reapply a setting that the engine already clamped during startup. Check the final value with `sv_maxplayers` after using the host menu.

The lobby uses a compact count such as `100/128` for three-digit values. This keeps both counts within the seven characters used for `99 / 99`. Quick Game excludes full and over-capacity servers. The engine, protocol, maps and UI assets can still impose limits. Test actual joins above 32, the scoreboard, map changes and performance on your target server before advertising extra slots.

The SDK exposes no getter for the prior callback. Stop and restart the process when switching back to the stock game.
