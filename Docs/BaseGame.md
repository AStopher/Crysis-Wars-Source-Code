# Running the SDK as CryGame

The standard build produces a mod. The optional `BaseGame` target produces an experimental `CryGame.dll` for a separate, offline installation of Crysis Wars 1.5. Its purpose is to test changes to the game module without requiring `-mod`. No installed files are changed by a build.

## Build and inspect

From a Visual Studio Developer PowerShell at the repository root, choose the platform of the launcher and the other engine DLLs.

```powershell
$platform = 'Win32'
$bin = if ($platform -eq 'Win32') { 'Bin32' } else { 'Bin64' }
$project = 'Mods\CrysisWarsMod\Code\GameDll.vcxproj'
MSBuild.exe $project /m /p:Configuration=Profile /p:Platform=$platform /p:BaseGame=true
$dll = ".\BinTemp\$platform\Profile\BaseGame\CryGame.dll"
.\Tests\Test-GameDll.ps1 -BaseGame -Platform $platform -Path $dll -Reference "D:\Games\Crysis Wars\$bin\CryGame.dll"
```

Use `x64` for a 64-bit build. Keep `ServerMod.local.props` out of this build and leave `ServerModProps` unset. Use the [server mod configuration](ServerMods.md) for standalone SSMs instead. Each target writes its own intermediates and DLL.

1. Make a [separate test copy](InstalledGame.md). Establish a baseline with the original game module in a network-isolated Windows environment.
2. With the test game stopped, copy **only** the generated Profile DLL over the matching test copy's `CryGame.dll`. Retain an untouched installation. Leave the executable, licensing, anti-cheat, network and engine binaries alone.
3. Start the matching test launcher without `-mod`. Check the log for `C++20 GameDll initialized in base game mode.` Confirm map loading, input, menu actions, game updates, map rotation and normal shutdown in the environment you plan to use.
4. Restore the original matching DLL from the untouched copy before comparing the mod route. Restart the process between tests.

## Startup contract

The game launcher needs `CreateGameStartup` in addition to `CreateGame` and `CryModuleGetMemoryInfo`. Separate platform definition files preserve the three game export ordinals for the tested build. The SDK obtains `CreateGameFramework` from the launcher's adjacent `CryAction.dll`, creates one game instance, completes framework and game initialization, and keeps a stable slot for `IGameRef`. Shutdown releases the game before the framework. The Windows message loop forwards a quit request to `ISystem::Quit`.

The shared header describes the 1.5 launcher parameter block. Zero-initialize it when writing a host. The layout is checked at compile time on both platforms. See the SDK's [startup interface](../Code/CryEngine/CryCommon/IGameStartup.h) and a [reference for the launcher fields](https://github.com/jedi95/cw-launcher/blob/f1151c9b60d17c2ec38d3eff5f962a56cae1c799/Code/CryCommon/CrySystem/ISystem.h). Hosts must call `Shutdown` even on initialization failure.

## Verification limits

`SDKTests` exercises the initialization and cleanup order, failure paths and restart level validation without a game installation. Export comparison only checks loader-facing names, architecture and ordinals.

In an offline Windows 11 test with version 1.1.1.6729, a 32-bit dedicated SDK host loaded this DLL without a mod argument, updated the game, loaded a Power Struggle map, queried its level via Lua, closed the context and exited through the engine's normal quit path. This used a test host inside a network-disabled AppContainer. The original dedicated launcher could not start in that container. The stock 64-bit system module also failed to initialize there. A host calling shutdown after a synthetic quit without the engine quit path hit an access violation with both original and rebuilt modules. Keep direct teardown, both retail launchers, renderer initialization, actual clients and multiplayer admission on the test checklist.

This target does not implement the editor factory, legacy patch installer, mod relaunch or switching to another GameDll. Continue using the original launcher and game module for those workflows. No retail binary or data pack is included.
