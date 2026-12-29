# Starting Crysis Wars on Windows 11

Use a separate copy of Crysis Wars 1.5 and **Bin64**. Keep the original executables and engine DLLs. The SDK builds an additional host for the game's `CreateGameStartup` interface. It does not update the installed `Crysis.exe`. The launcher uses the network and account behavior of the installed game. For offline checks, isolate the copy and its profile from the network before starting it. The `-startupcheck` and `+sv_lanonly 1` options do not provide isolation.

## Prepare the DirectX libraries

The x64 client needs four older Microsoft components. Use Microsoft's [DirectX End-User Runtimes (June 2010)](https://www.microsoft.com/en-us/download/details.aspx?id=8109) or your game's authentic DirectX installer. Extract the official package and run `DXSETUP.exe` if needed. Avoid downloads of individual DLLs. A recent DirectX version alone may lack these files.

| x64 file | Used by |
| --- | --- |
| `xinput1_3.dll` | Input in both renderers |
| `d3dx9_34.dll` | Direct3D 9 |
| `d3dx10_34.dll` and `d3dcompiler_34.dll` | Direct3D 10 |

From a **64-bit PowerShell** at the repository root, seed the ignored build cache once. The example reads the installed x64 files from Windows. If a trusted game copy already contains the four matching libraries, set `$source` to that copy's `Bin64` directory instead.

```powershell
$source = Join-Path $env:WINDIR 'System32'
$cache = Join-Path $PWD 'BinTemp\DirectXRuntime'
.\Code\Launcher\Stage-DirectXRuntime.ps1 -Source $source -Destination $cache
```

The [SHA-256 manifest](../Code/Launcher/DirectXRuntime.psd1) identifies the tested Microsoft x64 builds from the April 2007 XInput and June 2007 D3DX cabinets. A different version, an x86 file or a missing library fails the build. Check the source folder and installed versions if verification fails. Keep the verified hashes intact. The SDK does not download, install or commit Microsoft binaries. For redistribution, review [Microsoft's deployment guidance](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/directx-setup-for-game-developers) and applicable terms.

## Build and run

Build the [Visual Studio solution](../README.md) or run the following from the repository root in a Visual Studio Developer PowerShell.

```powershell
$project = 'Code\Launcher\WarsLauncher.vcxproj'
MSBuild.exe $project /p:Configuration=Profile /p:Platform=x64
MSBuild.exe $project /p:Configuration=Profile /p:Platform=x64 /p:CompactAddressSpace=true
```

To skip the cache, point MSBuild at a flat source folder containing the four verified files. This property works for both the project and the solution.

```powershell
MSBuild.exe $project /p:Configuration=Profile /p:Platform=x64 "/p:WarsDirectXRuntimeDir=D:\Build inputs\DirectX-x64"
```

Copy **the executable and all four DLLs** from `BinTemp\x64\Profile\Launcher` into your test copy's `Bin64` directory. Back up any existing files first. The optional x64 fallback, `WarsLauncherCompact.exe`, shares the same DLLs. Debug builds use `BinTemp\x64\Debug\Launcher`. Each build checks the source and restores missing or damaged output files. Cleaning one variant leaves the DLLs in place while the other executable exists. The launchers set the current directory to the game root. Keep `Game` beside `Bin64`.

To package the public Profile build, use [PackagePublic64.ps1](../Tools/PackagePublic64.ps1) from a Visual Studio Developer PowerShell after building both launchers, the standard mod, the base module and the legacy-ordinal ExampleSSM. The command checks all four runtime files before publishing the ZIP.

```powershell
.\Tools\PackagePublic64.ps1 -Revision (git rev-parse HEAD) -OutputPath ..\Crysis-Wars-Profile.zip
```

Start with the original `Bin64\CryGame.dll`. Launch `WarsLauncher.exe` for the default Direct3D 9 client. From the test game's root, these commands check the two graphics paths and the dedicated server individually.

```powershell
.\Bin64\WarsLauncher.exe -startupcheck -dx9 -windowed +r_Fullscreen 0
.\Bin64\WarsLauncher.exe -startupcheck -dx10 -windowed +r_Fullscreen 0
.\Bin64\WarsLauncher.exe -startupcheck -dedicated +sv_lanonly 1
```

Wait for each process to finish. Look for **WarsLauncher startup check passed** in `Game.log` or `Server.log` and a clean quit. The check requires eight updates. A client must also have the requested renderer, a window and an advancing frame counter. An engine quit can end the process itself, so check the log even if the process exits with zero. Omit `-startupcheck` to stay in the game. Use `-nocrashdialog` to suppress launcher dialogs during automated tests.

| Desired role | Game module and options |
| --- | --- |
| Original game | Original `CryGame.dll` |
| Standard SDK mod | Original `CryGame.dll` and `-mod CrysisWarsMod` |
| [Example server mod](ServerMods.md) | Original `CryGame.dll` and `-dedicated -mod ExampleSSM` |
| [Rebuilt base game](BaseGame.md) | SDK Profile `CryGame.dll` without `-mod` |

The rebuilt client also supports a [loading indicator](LoadingScreen.md) that can continue moving during synchronous asset reads in windowed mode.

Use one route per process. Mod DLLs belong in `Mods\<name>\Bin64`. Rebuild 32-bit mods from source. An x64 process cannot load a 32-bit mod.

## Optional Crysis.exe filename

The launcher uses the SDK's original Wars icon. The title shows the build date and time. The package keeps `Bin64\WarsLauncher.exe` alongside the retail executable. For a shortcut or tool that specifically requires `Bin64\Crysis.exe`, close the game and run the following in a separate game copy after extracting a trusted package, including its root `SHA256SUMS.txt` and `Tools` directory.

```powershell
.\Tools\Use-CrysisLauncher.ps1
```

The script checks the packaged launcher against its manifest, preserves the original as `Bin64\Crysis.retail-backup.exe` and records both hashes in `Bin64\Crysis.launcher-backup.txt`. Keep those files together. To return to the retail filename before updating or uninstalling the package, run the following.

```powershell
.\Tools\Use-CrysisLauncher.ps1 -Restore
```

Running either command twice is safe. A conflicting backup, changed replacement or damaged original stops the script. Preserve those files for manual recovery. This switch changes only the executable name used to start the game. It leaves the active game DLL, profiles and mod selection alone. SDK developers can exercise this flow with `Tests\LauncherInstallTests.ps1` using text fixtures.

## Desktop controls

WarsLauncher uses per-monitor DPI awareness. Windowed resolutions are measured in physical pixels. On a Windows 11 display at 125% scaling, the 1024×768 Graphics setting produced a 1024×768 client on both Direct3D 9 and Direct3D 10.

In the rebuilt base game, open **Options → System Settings → Graphics** to choose a render resolution. Check **Fullscreen**, select **Apply**, and confirm the change. Direct3D 9 and Direct3D 10 fill the monitor using a borderless window. The renderer keeps the selected resolution and presents the image across the monitor. Clearing **Fullscreen** centers the decorated window in the work area of the monitor that was displaying the game.

**Alt+Enter** switches to borderless fullscreen at the monitor's native resolution. Press it again to restore the previous window size, centered on that monitor. The profile stores the Fullscreen checkbox setting. The engine variable `r_Fullscreen` stays at zero in `game.cfg` so that the device starts in windowed mode. With either `-dx9` or `-dx10`, use `-windowed` to start in a window or `+r_Fullscreen 1` to start in borderless fullscreen.

Test both renderers, including accepting and declining a new resolution. In a text field, check typing, deleting and keyboard layouts. Switch to another application for several minutes and confirm that Flash resumes at normal speed, then exit and check application shortcuts. The SDK tests cover hidden window geometry, startup settings, input routing and elapsed-time calculations. Physical window focus and renderer behavior still depend on the installed engine and display.

## Why a client can disappear before a window opens

1. Inspect the [installation and dependencies](InstalledGame.md). A missing `xinput1_3.dll` prevents the input module from loading. Direct3D 9 needs `d3dx9_34.dll`. Direct3D 10 needs `d3dx10_34.dll` and `d3dcompiler_34.dll`. Use Microsoft's [DirectX End-User Runtimes](https://www.microsoft.com/en-us/download/details.aspx?id=8109). The launcher checks the selected client path before starting the game. A dedicated server skips these checks.
2. Check Visual C++ dependencies. The original DLLs can require a matching VC80 x64 side-by-side runtime. The rebuilt game module uses the current x64 Visual C++ runtime. A loader error of 126 can refer to a missing dependency of a DLL that exists.
3. A separate failure occurs during initialization of the original x64 `CrySystem.dll` on some address layouts. In an isolated 1.1.1.6729 test the loader returned 1114 before the game module initialized. A small-block allocation path lost the upper bits of a pointer. The SDK now preserves pointer width in its own allocator. The engine ships as a separate compiled DLL.
4. The new launcher requests ordinary address randomization with DEP and large-address support. It opts out of [high-entropy allocation](https://learn.microsoft.com/en-us/cpp/build/reference/highentropyva-support-64-bit-aslr) for its own image. This reduces the range of randomized addresses and cannot guarantee that all allocations will fit the legacy code. When Windows forces the incompatible layout, the launcher reports the problem. The compact fallback is still x64 and uses [a smaller address space](https://learn.microsoft.com/en-us/cpp/build/reference/largeaddressaware-handle-large-addresses). Its 2 GB limit can prevent large maps from loading. Prefer the ordinary launcher. Keep Windows exploit protection settings intact.
5. The rebuilt base module registers the window class required by the two renderers when the host supplies no window. The module forwards the main window's input, resize, focus and close events.

## Scope of verification

On Windows 11, isolated x64 tests of build 1.1.1.6729 used the original engine libraries with both the original game module and the SDK base build. Both rendered Direct3D 9 and 10 frames and completed dedicated updates. With the original game module, a dedicated check confirmed that the standard and example mod DLLs each owned the active game instance in their respective runs. A separate local client and server check loaded a Power Struggle level, reached spectator mode and closed through the window message loop.

The tested retail executables have fixed image addresses. Windows refused their creation in the isolated environment with error 623 before entry. That observation alone cannot identify the cause of a normal desktop launch failure. The alternative launcher leaves the original files unchanged. Extended play, other distributions, external connections and server capacity need separate testing.
