# Server fair play

The x64 game DLL checks remote multiplayer requests. The default build keeps the stock network protocol. Set `sv_fairPlay 1` on the server to enable behaviour checks. This is the default. With `sv_fairPlay 0`, the optional movement and bullet obstruction checks and automatic kicks stop. Input bounds, ownership checks and server control of LAW rockets remain in effect.

## Server settings

The SDK no longer starts PunkBuster from old profiles, the options screen or Create Game. The server operator controls fair play through `sv_fairPlay`. The browser keeps the advertised anti-cheat value for sorting, filters and details. Its original shield flag required a legacy client that cannot run on x64, so the game leaves that flag off. A legacy server can still reject a connection. Remove explicit PunkBuster startup commands from custom configuration files when upgrading.

## Enforcement

Four observations of the same issue within 30 seconds queue a kick. Observations less than 500 ms apart count once. The server checks the current actor, channel and local channel serial again at the game update before calling `Disconnect(eDC_Kicked)`. Disconnects and new rules clear the records. Nothing is written to a ban list. The checks exclude local and fake channels from enforcement. Invalid actions can be dropped without a strike.

* A remote hit must have a valid sender, weapon and fields. The existing damage and shot pairing rules still apply. For fast bullets between players on foot the server checks several paths through static geometry and terrain. A blocked result requires all paths to fail. The guard allows for stance, travel time and latency, and ignores uncertain surfaces, breakable cover and possible penetration. It skips this geometry decision above 250 ms smoothed ping or 600 ms estimated travel time. It cannot reconstruct historical poses.
* The movement guard samples at most four times per second. It checks unsupported movement against the server's physics settings. Torso probes check static solids at two heights. Sustained motion inside a wall or a measured entry followed by six seconds inside can count. Spawning stuck or arriving by a scripted teleport does not establish entry. The guard allows for nearby walls, normal jumps and falls, ladders, vehicles, moving supports, swimming, special gravity, scripted movement and bad timing. Test custom jump impulses with the actual mod before deployment.
* The server computes suit drain and exits cloak at zero energy. Only continued invalid cloak requests after depletion are evidence. Normal depletion alone never earns a strike.
* The ordinary multiplayer LAW uses the server's launcher state, spread, velocity and projectile physics. Client aim updates cannot steer a rocket after launch. The stock ammo definition allowed steering. This is a gameplay change. Use matching builds to avoid old prediction behaviour. Other guided ammunition retains its own rules.
* The game limits decoded chat, radio, names, text parameters and weapon inputs. It uses the live sender for player actions and accepts only the stock kick and next-map votes from remote clients. It ignores client-supplied vote captions. Server script and console operations remain separate.

## Optional comparison of BasicActor settings

Use the same MSBuild option for **every client and server** in a matched deployment. The extra remote method changes the protocol. Leave it off for the default SDK and legacy peers.

```powershell
MSBuild.exe .\Mods\CrysisWarsMod\Code\GameDll.vcxproj /m /p:Configuration=Profile /p:Platform=x64 /p:BaseGame=true /p:BasicActorSync=true
```

Every five seconds the local actor reports its entity mass, living mass, gravity and mass multiplier. The server binds the request to the live actor and compares it with the actor's own server Lua table. A valid mismatch produces a diagnostic once per actor. Reports can be forged or missing. A mismatch on its own cannot kick a player. Physics observations are independent of the report.

## Verification and limits

Run `Tests\Run-FairPlayTests.ps1` on Windows with the Visual Studio x64 C++ tools. The four programs test the decisions and numerical boundaries without starting a game. Before enabling on a public server, exercise real movement, repeated wall jumps, jumping near vehicles, breakable cover, latency and actual rocket flight with multiple players. Verify that a normal cloak cycle and a map transition do not trigger enforcement.

CryNetwork owns raw receive, fragmentation and reassembly. This SDK sees decoded fields after that stage. The tests include 65,535 and 65,536 byte boundaries for SDK data. They cannot establish whether the proprietary transport safely handles oversized input. A transport-level fix or verification needs the matching networking source or a supported pre-decode interface.
