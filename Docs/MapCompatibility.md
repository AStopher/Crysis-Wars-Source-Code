# Multiplayer maps and server setup

The GameDll exposes the installed map catalogue and the level's declared game types. A rebuilt mod can use the same calls as the standard SDK. Existing DLLs need a rebuild to gain these bindings. Map content that runs on a client still needs checking on that client.

## Loading descriptions

The loading screen reads the location and briefing from the map's descriptor. For stock translation keys and literal UTF-8 descriptions, it removes the old labeled “war zone size” or “battlefield size” player range before displaying the text. Map authors can keep existing translations and author credits.

## Stock and custom respawn rules

The host supplies the protection duration after a successful respawn. IA and TIA grant two seconds. Power Struggle grants one second in a registered capturable, non-default bunker and uses the configured duration elsewhere. Set `g_spawnProtectionTime 0` to turn the grant off. Normal nanosuit cancellation rules continue to apply.

For the stock v1.5 rules, run this from the public SDK with an existing, empty staging directory. Substitute the paths to your working copy and staging directory.

```powershell
.\Tools\New-SpawnProtectionPak.ps1 -InputPak 'D:\WarsHost\Game\ZPatch1.pak' -OutputPak 'D:\Stage\ZPatch1.pak'
```

Stop the host, back up its original PAK and place the generated file under the same filename in the working copy. The tool also recognizes the earlier stock script in `GameData.pak`. Choose the archive that actually supplies `Scripts/GameRules/InstantAction.lua` for this host. It verifies the script digest and writes to a new path. A mod that supplies its own respawn code can request the duration with `self.game:GetSpawnProtectionTime(groupId or NULL_ENTITY)` after a successful revive, then grant a positive result with `self.game:SetInvulnerability(player.id, true, seconds)`. This keeps manual grants from other SSM callbacks independent.

## Power Struggle base protection

The server enables `sv_psBaseProtection 1` by default. Set it to `0` to restore the old damage rules, for example if an SSM implements its own protection. The feature requires the rebuilt server DLL. It needs no map, PAK or network protocol changes. IA and TIA keep their normal rules.

The server ignores a distant player's attack on an enemy base. It checks direct hits, sleep and freeze attacks, projectile explosions and splash damage. A distant blast just outside the boundary can still affect exposed players, vehicles and explosives. The rule does not kick anyone. The client can still show predicted gunfire and hit effects.

* **Nuclear strikes**. The handheld TAC gun and the main TAC cannon on either team's TAC tank can strike from any distance. The server records the launcher and nuclear round at launch, so switching weapons or leaving the tank before impact does not cancel the exception. The stock HQ rules still require a lethal enemy TAC explosion. The tank's secondary weapons, ordinary tank shells and Fleet variant receive no exception.
* **Where the rule applies**. The stock maps have no shared base perimeter. The server uses 35 m around the HQ and the team's default spawn, plus the machine-gun radius of associated ground turrets capped at 45 m. AA guns cover their own mounting within 5 m. A turret belongs to its team's base if it stands within 160 m of either home marker or can reach the 35 m core. This excludes detached outposts on Beach and Shore.
* **When attacks are allowed**. An attacker can fight from inside either 35 m core or within the configured range of any suitable turret defending that base. Infantry use machine-gun range. Vehicles use the greater of machine-gun and rocket range. Only aircraft can use AA range. The server checks distance in three dimensions. Damage to a turret, its current direction, visibility and the shooter's cloak do not change this boundary.
* **Custom levels**. Keep the Power Struggle `hqs` and `turrets` arrays, team assignments and default spawn registration. If the default spawn is missing, only the HQ serves as a home marker. Without an HQ or any gun that can engage the attacker's type, the server leaves combat unchanged. Review the distances on custom maps before enabling the rule there.

After building SDKTests, check the ten original PS map layouts offline. The script reads XML from local archives without loading map scripts.

```powershell
.\Tests\Test-BaseProtectionMaps.ps1 -GameDirectory 'D:\WarsHost\Game' -SDKTests .\BinTemp\x64\Profile\Tests\SDKTests.exe
```

[The Mesa runtime fixture](../Tests/BaseProtectionTests.lua) requires an empty, disposable, network-isolated dedicated host. It creates synthetic actors and replaces server callbacks for the rest of that match. Never load it into a regular server. Once Mesa is ready, set the script global `PS_BASE_TEST_PASS` to false, execute the fixture, advance 12 game frames and call `PS_BASE_TEST_VERIFY()`. Require a true result in `PS_BASE_TEST_PASS` and discard the entire context. Use [the team fixture](../Tests/BaseProtectionTeams.lua) with the same procedure in a fresh context on each stock PS map to check both teams. The fixtures exercise the engine's server hit and explosion bindings. Remote weapon packets and client prediction require a separate connected-client test.

For a long-range regression test, use four more isolated Mesa matches. Run [BaseProtectionTAC.lua](../Tests/BaseProtectionTAC.lua) instead of the normal fixture, with `PS_BASE_TEST_PASS` initially false. Set `TEST_TAC_MODE` to 0 for the handheld launcher, 1 for the US TAC tank, 2 for the Asian TAC tank or 3 for the conventional US tank. After six frames for vehicle attachment, call [`cry::tests::FireObjectiveRound`](../Tests/BaseProtectionTAC.h) from the test host. Require a nonzero projectile ID, advance the simulation until that entity disappears, then advance another 12 frames and verify as above. The driver launches a real round from over 200 m above the HQ. Only the three nuclear cases should destroy it.

## Check an archive before installing

From the SDK root, run the following on a ZIP containing one multiplayer map.

```powershell
.\Tests\Test-ServerMap.ps1 -Path .\island.zip -GameType PowerStruggle
```

The checker reads the archive in memory. It never installs content or executes the map. The expected root is `multiplayer/ps/<name>/`, `multiplayer/ia/<name>/` or `multiplayer/tia/<name>/`, optionally below `Levels` or `Game/Levels`. It expects a matching `<name>.xml` with multiplayer rules and a ZIP-format `level.pak` with `levelinfo.xml` and mission XML.

* Compare the package path, Sandbox level name and rules. Fix discrepancies in a separate copy before installing.
* Review mission scripts, embedded command nodes, engine test controls, missing graph nodes, extra code and files outside the level folder. Use `-ReportOnly` to receive all review findings in the result object. By default a finding fails the check.
* Invalid paths, case-insensitive duplicate entries, invalid XML and DTDs fail in either mode. Limits are 1 GiB for the ZIP, 256 MiB for the nested level archive, 8 MiB per inspected XML file, 16 missions and 30,000 entries per archive.
* Custom folder conventions, metadata or packed binary missions may require manual review. The checker only looks for specific problems. It cannot certify a map, validate every asset or simulate a game.

The rebuilt game module also vetoes changes to the engine crash-test console variable while multiplayer is active or the process is a dedicated server. The veto applies only where that module is loaded and the engine uses its console variable sinks. Check the archive separately, especially when connecting clients use older modules.

## Query levels from Lua

Use `local game = g_gameRules.game` with the following methods.

| Method | Result |
| --- | --- |
| `game:GetInstalledMapsCount()` | Size of the engine catalogue, zero if unavailable |
| `game:GetInstalledMapByIndex(i)` | One-based lookup, no value for an invalid index |
| `game:GetCurrentLevel()` | Current level key if available |
| `game:MapSupportsGameType(level, mode)` | Whether the installed level declares the requested game type |
| `game:GetWorldDistance(a, b)` | Three-dimensional distance between two positions |

Keys use lower-case ASCII and forward slashes. The SDK removes a leading `Game/Levels/` or `Levels/` and compares full keys. Two levels with the same final name can have different rules. The API uses the existing level system and does not open paths supplied by scripts.

```lua
local game = g_gameRules.game
for i = 1, game:GetInstalledMapsCount() do
    local level = game:GetInstalledMapByIndex(i)
    if level and game:MapSupportsGameType(level, "PowerStruggle") then
        System.LogAlways(level)
    end
end
```

## Register a trusted level extension

The server initializes the SDK's built-in [LevelSetup.lua](../Mods/CrysisWarsMod/Code/Server/LevelSetup.lua) from the DLL. A pre-existing `LevelSetup` global keeps its own implementation. On a dedicated server the SDK tries to initialize during game startup. It checks again when server game rules attach. Dedicated hosts can also run level callbacks in an offline `eGSF_LocalOnly` context, where the engine can report that network multiplayer is inactive. A client or a non-dedicated single-player session cannot activate the server setup. The module never searches the map archive or a plug-in folder for scripts to run.

Call `LevelSetup.Add` from your own trusted server initialization script once the API exists and before the start-game event. The optional [SSM initialization hook](ServerMods.md) runs after the API is available. This example registers an action for one map.

```lua
local registered = LevelSetup.Add("multiplayer/ps/island", {
    {
        Implementation = function(context, ready)
            if ready then
                System.LogAlways("Setup complete for " .. context:GetCurrentLevel())
            end
        end
    }
})
```

Registration returns false for a duplicate, invalid level key or non-table definition. A setup runs once per matching start and only when the level supports the current rules. If the first entry has an `Implementation` function, it receives the context and `nil` before spawning, then the context and `true` afterward. The context exposes `rules`, `game`, `GetCurrentLevel()` and `GetWorldDistance(a, b)`. Port any other mod-specific services separately.

Entries with a `class` are passed to `System.SpawnEntity`. Supply valid entity properties and map coordinates. The SDK registers spawn points, enables spawn groups, wakes vehicle physics and applies optional `teamId` to these entities outside Instant Action. Power Struggle keeps its own spawn groups and points. During reset it removes only entities it created that still match their original script objects. Code you run in callbacks remains responsible for its own changes.

## Verify on a server

1. Run the [SDK tests](../README.md), `.\Tests\ServerMapTests.ps1` and `lua Tests/LevelSetupTests.lua` with Lua 5.1 from the repository root. The latter uses stand-in game objects.
2. Keep the working map, mod and scripts together for rollback. Use a clean test installation, the same map files on both ends and only one copy of this level in the level catalogue.
3. Check the level key and declared rules. Connect a clean client, wait in spectator mode, join each team, respawn and reconnect. Check for unexpected overlays and script errors.
4. Restart the match, rotate to an unregistered map, return and shut down. Check that callbacks run once per start and that entities, teams and spawn points are neither duplicated nor left behind.
5. Repeat for every client and server combination you plan to support. Restore the original files together if a test fails.
