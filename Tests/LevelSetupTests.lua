-- Run with a Lua 5.1 interpreter from the repository root.
local source = "Mods/CrysisWarsMod/Code/Server/LevelSetup.lua"
local previous = {}
LevelSetup = previous
dofile(source)
assert(LevelSetup == previous)
LevelSetup = nil
dofile(source)
local setup = LevelSetup
dofile(source)
assert(LevelSetup == setup)

local spawned, removed, warnings, teams, points, groups, vehicles = 0, 0, 0, 0, 0, 0, 0
local entities = {}
System = {
    SpawnEntity = function(params)
        if params.class == "Missing" then return nil end
        spawned = spawned + 1
        local entity = {id = spawned, class = params.class, vehicle = params.class == "Vehicle"}
        function entity:Enable(on) assert(on) groups = groups + 1 end
        function entity:AwakePhysics(on) assert(on == 1) vehicles = vehicles + 1 end
        entities[spawned] = entity
        return entity
    end,
    GetEntity = function(id) return entities[id] end,
    RemoveEntity = function(id) assert(entities[id]) entities[id] = nil removed = removed + 1 end,
    LogAlways = function(text) warnings = warnings + 1 end
}
local name = "multiplayer/ia/test"
local supported = false
local game = {}
function game:GetCurrentLevel() return name end
function game:MapSupportsGameType(level, mode) return level == name and supported end
function game:SetTeam(team, id) assert(team == 2 and entities[id]) teams = teams + 1 end
function game:AddSpawnLocation(id) assert(entities[id]) points = points + 1 end
function game:RemoveSpawnLocation(id) assert(entities[id]) points = points - 1 end
local rules = {class = "TeamInstantAction", game = game}

local phases = {}
local function init(context, ready)
    assert(context:GetCurrentLevel() == name)
    phases[#phases + 1] = ready and "ready" or "setup"
end
local entries = {
    {Implementation = init}, {class = "SpawnPoint", teamId = 2},
    {class = "SpawnGroup", teamId = 2}, {class = "Vehicle", teamId = 2},
    {class = "Missing"}
}
assert(not setup.Add("multiplayer/ia/../private", entries))
assert(not setup.Add("multiplayer/ia/", entries))
assert(not setup.Add("multiplayer/ia//", entries))
assert(not setup.Add("multiplayer/ia/test//", entries))
assert(not setup.Add("multiplayer/ia/test\n", entries))
assert(not setup.Add("test", entries))
assert(not setup.Add(name, "not a table"))
assert(setup.Add("Game\\Levels\\MULTIPLAYER\\IA\\Test", entries))
assert(not setup.Add(name, entries))
assert(setup[name] == entries)
assert(not setup:SDKStart(rules) and spawned == 0)
supported = true
assert(setup:SDKStart(rules))
assert(not setup:SDKStart(rules))
assert(spawned == 3 and teams == 3 and points == 1 and vehicles == 1 and groups == 1)
assert(table.concat(phases, ",") == "setup,ready" and warnings == 1)
entities[3] = {id = 3} -- an engine ID can be reused between events
setup:SDKReset(rules)
setup:SDKReset(rules)
assert(removed == 2 and points == 0 and entities[3])

name = "multiplayer/ps/example"
rules.class = "PowerStruggle"
assert(setup.Add(name, entries))
assert(setup:SDKStart(rules))
assert(spawned == 4 and points == 0 and groups == 1 and vehicles == 2 and teams == 4)
setup:SDKReset(rules)
assert(removed == 3)
name = "multiplayer/ia/extra"
rules.class = "InstantAction"
assert(setup.Add(name, {{Implementation = function() error("test") end}, {class = "SpawnPoint", teamId = 2}}))
assert(setup:SDKStart(rules) and points == 1 and teams == 4)
assert(warnings == 3)
setup:SDKReset(rules)
assert(removed == 4 and points == 0)
assert(setup:SDKStart(rules))
name = "multiplayer/ia/unregistered"
assert(not setup:SDKStart(rules))
assert(removed == 5 and points == 0)
name = "multiplayer/tia/example"
rules.class = "TeamInstantAction"
assert(setup.Add(name, {{class = "SpawnPoint"}}))
assert(setup:SDKStart(rules) and points == 1)
setup:SDKReset(rules)
assert(removed == 6 and points == 0)
print("LevelSetup checks passed.")
