-- Run by Test-SpawnProtection.ps1. SDKTests checks the native mode/timeout policy.
-- Here the stock and transformed Lua run against the same simulated authoritative clock.
assert(_VERSION == 'Lua 5.1')
InstantAction = {}
assert(loadstring(io.read('*a'), 'stock and patched revive functions'))()
NULL_ENTITY = 0
g_Vectors = {v000 = {}, temp_v1 = {}, temp_v2 = {}}
Log = function() end
local groupId, pointId, actorId = 17, 29, 45
local configured, selected, scriptedDuration = 5, pointId, 1
local selections, grants, revives = {}, {}, 0
local expires = 0
_time = 0
local point = {Spawned = function() end, GetWorldPos = function() return {z = 0} end, GetWorldAngles = function() return {} end}
System = {
    GetCVar = function(name) assert(name == 'g_spawnProtectionTime') return configured end,
    GetEntity = function(id) return id == pointId and point or nil end
}
local actor = {
    id = actorId, spawnGroupId = groupId, actor = {GetSpectatorMode = function() return 0 end},
    IsDead = function() return false end, GetName = function() return 'fixture' end, UpdateAreas = function() end
}
local rules = {
    USE_SPAWN_GROUPS = true, EquipPlayer = function() end,
    game = {
        GetTeam = function() return 1 end,
        GetSpawnLocation = function() return selected, 0 end,
        GetSpawnLocationTeam = function() return selected, 0 end,
        RevivePlayer = function(_, id) assert(id == actorId) revives = revives + 1 end,
        SetInvulnerability = function(_, id, state, seconds)
            assert(id == actorId and state)
            table.insert(grants, seconds)
            expires = _time + seconds
        end,
        GetSpawnProtectionTime = function(_, id)
            table.insert(selections, id)
            return scriptedDuration
        end
    }
}
local function spawn(callback) return callback(rules, 1, actor) end
local function protected() return _time < expires end
assert(spawn(stock) and grants[1] == configured and #selections == 0)
assert(spawn(patched) and grants[2] == 1 and selections[1] == groupId)
_time = 0.875
assert(protected())
_time = 1
assert(not protected())

-- A second successful revive starts a fresh interval. Failure must not extend it.
assert(spawn(patched))
_time = 1.5
assert(spawn(patched))
selected = nil
assert(not spawn(patched) and #grants == 4 and #selections == 3)
_time = 2.375
assert(protected())
_time = 2.5
assert(not protected())
selected = pointId

-- PS HQ/other groups pass the actual selected group to the SDK as well.
actor.spawnGroupId = groupId + 1
scriptedDuration = configured
assert(spawn(patched) and selections[#selections] == actor.spawnGroupId and grants[#grants] == configured)
rules.USE_SPAWN_GROUPS = false
actor.spawnGroupId = nil
for _, teamSpawns in ipairs({false, true}) do
    rules.TIA_SPAWN_LOCATIONS = teamSpawns
    scriptedDuration = 2
    assert(spawn(patched) and selections[#selections] == NULL_ENTITY)
    _time = _time + 1.875
    assert(protected())
    _time = _time + 0.125
    assert(not protected())
end

local previous = #grants
scriptedDuration = 0
assert(spawn(patched) and #grants == previous)
rules.game.GetSpawnProtectionTime = nil
assert(spawn(patched) and grants[#grants] == configured, 'Older SDK retains stock protection')
rules.game:SetInvulnerability(actorId, true, 21)
assert(grants[#grants] == 21, 'Independent mod grant retains its own timeout')
print('Passed stock, bunker, repeat, failure, HQ, IA/TIA, disable, legacy and mod grant checks.')
