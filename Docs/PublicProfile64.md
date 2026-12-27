# Crysis Wars 1.5 x64 C++20 Profile

[Public source at this revision](https://github.com/AStopher/Crysis-Wars-Source-Code/tree/@@REV@@) · [Windows 11 launcher guide](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/@@REV@@/Docs/WindowsLauncher.md)

Use this development package for offline evaluation in a separate copy of Crysis Wars 1.5. Supply your own game data, original Bin64 engine and Visual C++ runtimes. Keep your original installation and player saves separate.

## Start in an isolated copy

1. Extract the ZIP outside the game. Compare the files with `SHA256SUMS.txt` using PowerShell's `Get-FileHash -Algorithm SHA256`. Stop the game and back up any existing files before copying.
2. Copy the contents of this archive's top-level `Bin64` into the test copy's `Bin64`. Keep the original game executable and try the original `CryGame.dll` first. Both launchers use the four Microsoft x64 runtime files listed below. Keep these files beside the launchers.
3. Isolate the test copy from the network. From the game root run `.\Bin64\WarsLauncher.exe -startupcheck -dx9 -windowed +r_Fullscreen 0`. Look for **WarsLauncher startup check passed** and a clean quit in `Game.log`. Change `-dx9` to `-dx10` for Direct3D 10. Omit `-startupcheck` to stay in the game. The launchers do not restrict network access.
4. If the engine cannot initialize with the ordinary launcher, try `WarsLauncherCompact.exe`. It is also x64. Its smaller address space can prevent larger maps from loading.

| Component | Files in Bin64 |
| --- | --- |
| Controller input | `xinput1_3.dll` |
| Direct3D 9 | `d3dx9_34.dll` |
| Direct3D 10 | `d3dx10_34.dll`, `d3dcompiler_34.dll` |

The [runtime manifest](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/@@REV@@/Code/Launcher/DirectXRuntime.psd1) lists the expected SHA-256 for each of these files.

## Choose one game module

Stop the game. Copy only the contents of the chosen folder into your test game, preserving the paths below.

| Folder | Relative path | Launcher arguments |
| --- | --- | --- |
| ExperimentalBase | `Bin64/CryGame.dll` | No mod argument |
| Standard | `Mods/CrysisWarsMod/Bin64/CrysisWarsMod.dll` | `-mod CrysisWarsMod` |
| ServerExample | `Mods/ExampleSSM/Bin64/ExampleSSM.dll` | `-dedicated -mod ExampleSSM` |

Keep the original game module for both mod routes. The example server uses legacy exports at ordinals 2 and 3. The [callback adapter](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/@@REV@@/Docs/ServerMods.md) supports porting from source. A 32-bit DLL cannot load in a 64-bit process. The experimental base module omits editor integration, patch installation and in-process mod switching.

## Check the changes

* Set `sv_maxplayers 128` after the module loads and before starting a map. Read back the value in the game console. Actual capacity above 32 needs a separate multi-client test.
* The rebuilt client reads `cl_loadingAnimation` at each map load. Mode 2 uses timed Flash clips with a Windows-composited sweep in a compatible window. Mode 1 uses just the timed clips. Mode 0 restores the movie's normal progress-driven animation. The percentage bar follows the map loader in every mode. See [loading-screen checks](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/@@REV@@/Docs/LoadingScreen.md) and [map compatibility](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/@@REV@@/Docs/MapCompatibility.md).
* The [HTTPS downloader](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/@@REV@@/Docs/HttpsMaps.md) requires a direct, compatible map download. Test only with an approved offline fixture.
* Review the [server fair play checks](https://github.com/AStopher/Crysis-Wars-Source-Code/blob/@@REV@@/Docs/FairPlay.md) before testing server-side modifications.

For rollback, stop the client and server. Restore the original game module and any backed-up runtime files. Remove only the launchers, libraries or mod folders added for this test.
