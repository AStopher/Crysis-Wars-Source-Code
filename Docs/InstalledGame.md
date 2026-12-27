# Inspecting and staging an installed game

Run these commands from the repository root in a Visual Studio Developer PowerShell. Use your own installed game and a new test folder. Neither command executes game code.

```powershell
$install = 'D:\Games\Crysis Wars'
$report = .\Tests\Get-GameInventory.ps1 -Root $install
$report.Categories
$report.Modules | Format-Table File, Machine, ExpectedMachine, Version, DependenciesToReview
$report.Modules | Where-Object File -like '*CryGame.dll' | Select-Object File, EntryPoints
$report.Packages | Select-Object File, Status, Entries, @{Name='Movies';Expression={$_.Flash.Count}}
```

The inventory uses DUMPBIN to read Windows executable headers. It checks the machine type, imported DLL names and selected exports, then calculates SHA-256 for the inspected images. It also reads top-level Game package indexes for Flash files. An unreadable index remains a separate finding. Treat the dependency list as a starting point. The loader can resolve dependencies through manifests, side-by-side assemblies and other directories, and games can also load DLLs dynamically.

## Windows launch checks

Start with the [x64 launcher guide](WindowsLauncher.md). The inventory inspects the Bin64 input, sound, renderer, core engine, game and launcher images. An x86 DLL found in Bin64 is a mismatch. The size summary includes excluded source files, so its total can exceed the size of the test copy.

1. Match the executable, engine libraries and mod platform. Use an unmodified, known-working installation as the reference. Preserve any original configuration separately.
2. Check the graphics renderer you plan to run. The input module can require `XInput1_3.dll`. The renderers can require `d3dx9_34.dll` and `d3dx10_34.dll`. Windows can have a current DirectX version and still lack these legacy helpers. Microsoft provides the [DirectX End-User Runtimes](https://www.microsoft.com/en-us/download/details.aspx?id=8109) and [deployment guidance](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/directx-setup-for-game-developers). Use an official installer. Avoid downloading loose DLLs or renaming other versions.
3. Check Visual C++ runtime dependencies separately for the original engine and the rebuilt DLL. `SideBySideCandidates` lists matching VC80 filenames in WinSxS. A manifest still has to resolve the requested version. For the new Profile build, use a [supported MSVC redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist) at least as recent as the toolset used to build it.
4. Compare the stock dedicated server, an ordinary mod and the client independently. A dedicated server uses different renderer and input paths. Record the architecture, build, last startup milestone and exit code. A launch failure in a restricted environment may be specific to that environment. Keep platform security settings enabled.

## Make an optional smaller test copy

```powershell
$settings = @{
    Root = $install
    Destination = 'D:\Tests\Wars-English'
    Platform = 'x64'
    Language = 'English'
}
.\Tests\New-GameTestCopy.ps1 @settings -PlanOnly
.\Tests\New-GameTestCopy.ps1 @settings
```

Create the destination's parent beforehand. The tool refuses an existing destination, a target under the game directory or links in the selected content. The copy always uses Bin64. Omit `Language` to retain all languages. With a chosen language, the copy uses that pack's descriptor as `Default.lng` and retains numbered patch packs.

For a runtime-only test, preview the optional Sandbox project exclusion before creating the destination.

```powershell
.\Tests\New-GameTestCopy.ps1 @settings -SkipEditorProjects -PlanOnly
```

The default keeps editor projects. With `-SkipEditorProjects`, the copy skips a loose `.cry` file under `Game/Levels/Multiplayer` when its base name matches its containing directory and that directory also contains a `level.pak` file. For example, `PS/Mesa/Mesa.cry` qualifies when `PS/Mesa/level.pak` exists. Other project names, unexported projects, layers and game packages stay in the selection. No package is rewritten. Review `SkippedEditorProjects` and `SkippedEditorBytes`, then repeat without `-PlanOnly` to make the copy. Keep the original for Sandbox editing.

In a preview with 24 stock maps, x64 and English selected, omitting the 24 matching projects saved 175,260,469 bytes. The planned copy fell from 5,694,530,968 to 5,519,270,499 bytes. A preview measures file selection only. Test the exported maps in the reduced copy before relying on it.

The selection includes the game executables, runtime DLLs and manifests in Bin64, PB files if installed, shared game packages, configuration under Game and multiplayer levels. It skips launcher backups, logs, editor executables, support tools, top-level user configuration, other level folders and installed mods. A custom installation may need extra runtime files. Check those separately before testing. The original installation remains untouched, including its support resources and notices.

Keeping the shared packages avoids guessing which objects, animations, scripts, vehicles and sounds a custom multiplayer map will request. A filename or single-player script reference alone is insufficient evidence to remove an asset. Test each game mode, spectator entry, map rotation, low graphics settings, localization, voice and shutdown before using a reduced set. Keep an unmodified installation for rollback.

The copy tool does not isolate a process, block network traffic or redirect Windows profile writes. Use a separate offline environment for untrusted or modified engines. Do not redistribute retail game data, third-party DLLs, personal configuration or logs. Exercise the staging logic with `.\Tests\GameCopyTests.ps1`.

## Three-digit server counts

The original formatter wrote a string terminator at index two for both fields. The SDK now passes both full integers to Flash in argument four of `AddServer`. For example, `100/128` takes seven characters, as does `99 / 99`. Sorting and filtering use numeric values. No movie replacement is required for the formatter fix.

To check another distribution, inspect its active lobby assets and any package overrides. In the tested version the multiplayer movies are under `Libs/UI/FrontEnd` and `Libs/UI/FrontEnd_MP` in `GameData.pak`. The count uses the `Players` text field in both server row styles. Test selected and unselected rows at multiple resolutions with counts of 99, 100, 128 and 999. Rendering a count by itself makes no guarantee about server capacity.
