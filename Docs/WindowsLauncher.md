# Starting Crysis Wars on Windows 11

Use a separate copy of Crysis Wars 1.5 and **Bin64**. Keep the original executables and engine DLLs. The SDK builds an additional host for the game's `CreateGameStartup` interface. It does not update the installed `Crysis.exe`. The launcher uses the network and account behavior of the installed game. For offline checks, isolate the copy and its profile from the network before starting it. The `-startupcheck` and `+sv_lanonly 1` options do not provide isolation.

## Build and run

Build the [Visual Studio solution](../README.md) or run the following from the repository root in a Visual Studio Developer PowerShell.

```powershell
$project = 'Code\Launcher\WarsLauncher.vcxproj'
MSBuild.exe $project /p:Configuration=Profile /p:Platform=x64
MSBuild.exe $project /p:Configuration=Profile /p:Platform=x64 /p:CompactAddressSpace=true
```

Copy `WarsLauncher.exe` from `BinTemp\x64\Profile\Launcher` to the copy's `Bin64` directory. The second command builds an optional x64 fallback, `WarsLauncherCompact.exe`. The launchers set the current directory to the game root. Keep `Game` beside `Bin64`.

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

## Why a client can disappear before a window opens

1. Inspect the [installation and dependencies](InstalledGame.md). A missing `xinput1_3.dll` prevents the input module from loading. Direct3D 9 needs `d3dx9_34.dll`. Direct3D 10 needs `d3dx10_34.dll` and `d3dcompiler_34.dll`. Use Microsoft's [DirectX End-User Runtimes](https://www.microsoft.com/en-us/download/details.aspx?id=8109). The launcher checks the selected client path before starting the game. A dedicated server skips these checks.
2. Check Visual C++ dependencies. The original DLLs can require a matching VC80 x64 side-by-side runtime. The rebuilt game module uses the current x64 Visual C++ runtime. A loader error of 126 can refer to a missing dependency of a DLL that exists.
3. A separate failure occurs during initialization of the original x64 `CrySystem.dll` on some address layouts. In an isolated 1.1.1.6729 test the loader returned 1114 before the game module initialized. A small-block allocation path lost the upper bits of a pointer. The SDK now preserves pointer width in its own allocator. The engine ships as a separate compiled DLL.
4. The new launcher requests ordinary address randomization with DEP and large-address support. It opts out of [high-entropy allocation](https://learn.microsoft.com/en-us/cpp/build/reference/highentropyva-support-64-bit-aslr) for its own image. This reduces the range of randomized addresses and cannot guarantee that all allocations will fit the legacy code. When Windows forces the incompatible layout, the launcher reports the problem. The compact fallback is still x64 and uses [a smaller address space](https://learn.microsoft.com/en-us/cpp/build/reference/largeaddressaware-handle-large-addresses). Its 2 GB limit can prevent large maps from loading. Prefer the ordinary launcher. Keep Windows exploit protection settings intact.
5. The rebuilt base module registers the window class required by the two renderers when the host supplies no window. The module forwards the main window's input, resize, focus and close events.

## Scope of verification

On Windows 11, isolated x64 tests of build 1.1.1.6729 used the original engine libraries with both the original game module and the SDK base build. Both rendered Direct3D 9 and 10 frames and completed dedicated updates. With the original game module, a dedicated check confirmed that the standard and example mod DLLs each owned the active game instance in their respective runs. A separate local client and server check loaded a Power Struggle level, reached spectator mode and closed through the window message loop.

The tested retail executables have fixed image addresses. Windows refused their creation in the isolated environment with error 623 before entry. That observation alone cannot identify the cause of a normal desktop launch failure. The alternative launcher leaves the original files unchanged. Extended play, other distributions, external connections and server capacity need separate testing.
