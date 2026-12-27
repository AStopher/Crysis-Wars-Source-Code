# Building a server-side mod

[ExampleSSM](../Mods/ExampleSSM/Code) is a small server-side mod (SSM). It compiles into a complete game DLL using the same solution and C++20 settings as the standard module. You can implement the hooks in your own folder and keep local source changes outside the SDK checkout.

## Try the example

From a Visual Studio Developer PowerShell at the root of the checkout, run

```powershell
$solution = 'Mods\CrysisWarsMod\Code\CrysisWarsMod.sln'
$mod = (Resolve-Path 'Mods\ExampleSSM\Code\ServerMod.props').Path
MSBuild.exe $solution /m /p:Platform=x64 /p:Configuration=Profile "/p:ServerModProps=$mod"
.\BinTemp\x64\Profile\Tests\SDKTests.exe
.\Tests\Test-GameDll.ps1 -Path .\Mods\ExampleSSM\Bin64\ExampleSSM.dll -Platform x64
```

Use an x64 server, an x64 GameDll and x64 dependencies. Rebuild any older 32-bit mod from source. The callback adapter works at source level. Debug outputs use an additional `Debug` directory. For an isolated runtime test, install the Profile DLL and the mod's own assets under the corresponding mod folder, start the matching dedicated server with `-mod ExampleSSM`, and check its log through a full connect, map change and disconnect.

To select a mod in the IDE, create `Mods/CrysisWarsMod/Code/ServerMod.local.props` with the following contents and reload the project.

```xml
<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <Import Project="..\..\ExampleSSM\Code\ServerMod.props" />
</Project>
```

This selector is ignored by Git. Import only trusted property sheets. MSBuild can run code during a build. A command-line selection takes precedence. Remove the local selector and omit the command-line property to build the standard SDK DLL again.

## Write a mod

1. Copy the example's `Code` directory into your own mod folder. Set a distinct `ServerModName` in `ServerMod.props`. Keep the trailing separator in `ServerModCode`, which points at the directory containing `ServerModConfig.h`.
2. List the additional source and header files in the property sheet. Give each source file a unique base name and include `StdAfx.h` first.
3. Set `cry::server::ActiveMod` to a default-constructible class implementing the [server callbacks](../Code/CryEngine/CryAction/ServerMod.h). The game rules own an instance for the lifetime of the multiplayer server rules. Instance state can change on a level transition.
4. Select the new property sheet and build. Intermediate files are separated by platform, configuration and target name. Keep the SDK and each mod in their own source control boundaries.

| Callback | When it runs |
| --- | --- |
| `Initialize()` | After the game rules script bindings are attached on the server |
| `OnConnect(const Client&, bool reset)` | After the connect script created an actor |
| `OnJoin(const Client&, bool reset)` | After the actor check, before the entered-game script |
| `OnDisconnect(const Client&, bool keepClient)` | Before disconnect cleanup, even if the actor has gone |

On a dedicated host, server initialization also runs in a local-only context (`eGSF_LocalOnly`). This lets you test [level setup callbacks](MapCompatibility.md) offline even when the engine reports multiplayer as inactive. An offline actor without a network channel cannot exercise authenticated player callbacks.

These are notifications. The connect callback runs after actor creation and cannot authorize admission. Treat the event and its `ProfileText()` pointer as borrowed until the callback returns. Copy any data that must live longer. A missing channel or non-positive profile has empty profile text. Channel numbers may be reused.

## Port an older mod

For source that has an `Initialize()` method and a short-lived nested `Player` with channel-only callbacks, the config can use

```cpp
#pragma once
#include <ServerMod.h>
#include "MyExistingMod.h"

namespace cry::server
{
    using ActiveMod = LegacyPlayerAdapter<MyExistingMod>;
}
```

A second template argument can name a separate player class. Each callback constructs a temporary player and passes the channel ID to `OnConnect(int)`, `OnJoin(int)` or `OnDisconnect(int)`. The adapter discards the flags. Implement the full interface for persistent per-player state or reset handling. Include the old implementation sources in the property sheet and remove duplicate game entry points.

A server mod build adds these Lua bindings to the existing actor and game rules tables.

| Call | Behaviour |
| --- | --- |
| `player.actor:GetProfileId()` | Exact decimal text from the server channel, or no result |
| `game:GetPlayerByProfileId(text)` | Unique connected player matching a canonical, positive decimal string |
| `game:GetPlayerByPartialName(text)` | Unique case-insensitive substring match, or no result |
| `player.actor:IsOnLadder()`, `player.actor:ShouldSwim()` | Actor movement checks |
| `player.actor:StopFire()`, `player.actor:RemoveAllExplosives()` | Server-side weapon and explosive cleanup |

Here `game` means `g_gameRules.game`. The existing Lua disconnect call also receives the reason string as its second argument when it runs. Treat that text as untrusted. Keep profile IDs as strings through Lua and Flash. A script number can lose precision. Never authorize a player from a name, client-supplied identifier or a missing ID.

## Existing DLLs

A complete older game DLL owns the game instance. Run one game DLL per process. The adapter requires source and does not chain-load older binaries or supply arbitrary mod-specific services.

To check a known working module, add `-Reference <path>` to the PowerShell DLL check above. The normal build exports `CreateGame` and `CryModuleGetMemoryInfo` at ordinals 1 and 2. If the reference uses 2 and 3, append `/p:LegacyServerOrdinals=true` to the example MSBuild command and recheck. That option applies to SSM builds only. It does not recreate private compiler exports, other APIs or an old CRT.

Follow the [runtime checklist](Modernization.md) before deployment. Verify the script callbacks, exact channel IDs, reconnects and clean shutdown on every target architecture.
