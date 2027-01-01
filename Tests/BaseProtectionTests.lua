-- Disposable Mesa dedicated host only. The host sets PS_BASE_TEST_PASS to false
-- before loading this script, advances 12 frames, calls PS_BASE_TEST_VERIFY()
-- and then discards the entire game context. The second phase replaces callbacks.
assert(PS_BASE_TEST_PASS == false, "Use a disposable SDK test host only")
local rules = assert(g_gameRules)
local game = assert(rules.game)
PS_TRACE = ""

local function say(text)
    PS_TRACE = PS_TRACE .. text .. "\n"
end

local function check(ok, label)
    if not ok then
        say("FAIL " .. label)
        error(label)
    end
    say("PASS " .. label)
end

check(game:IsServer() and game:GetPlayerCount() == 0, "empty test host")
check(string.lower(game:GetCurrentLevel()) == "multiplayer/ps/mesa", "Mesa")
check(rules.class == "PowerStruggle", "PowerStruggle rules")
check(System.GetCVar("sv_psBaseProtection") == 1, "enabled by default")
check(#rules.hqs == 2 and #rules.turrets == 28, "Mesa assets")
local hq = System.GetEntity(rules.hqs[1])
local other = System.GetEntity(rules.hqs[2])
if game:GetTeamName(game:GetTeam(hq.id)) ~= "black" then hq, other = other, hq end
local home, enemy = game:GetTeam(hq.id), game:GetTeam(other.id)
check(home > 0 and enemy > 0 and home ~= enemy, "HQ ownership")
local spawn = System.GetEntity(game:GetTeamDefaultSpawnGroup(home))
check(spawn and game:GetTeam(spawn.id) == home, "home spawn")
rules:GotoState("InGame")
check(rules:GetState() == "InGame", "active game")

local function overhead(height)
    local pos = hq:GetWorldPos()
    pos.z = pos.z + height
    return pos
end

local zero = {x=0, y=0, z=0}
local up = {x=0, y=0, z=1}
local function actor(channel, team, pos)
    local p = assert(game:SpawnPlayer(channel, "Probe"..channel, "Player", pos, zero))
    game:SetTeam(team, p.id)
    game:RevivePlayer(p.id, pos, zero, team, false)
    return p
end

local far = other:GetWorldPos()
local player = actor(77, enemy, far)
local inside = actor(78, home, overhead(30))
local outside = actor(79, home, overhead(42))
game:SetInvulnerability(inside.id, false, 0)
inside.actor:SetHealth(100)
inside.actor:SetNanoSuitEnergy(0)

-- Use the stock hit callback for an actual health change before instrumenting Lua.
local function healthTest()
    local hp = inside.actor:GetHealth()
    game:ServerHit(inside.id, player.id, NULL_ENTITY, 35, 0, 0, 0, game:GetHitTypeId("bullet"),
        overhead(30), {x=0,y=1,z=0}, {x=0,y=-1,z=0})
    local after = inside.actor:GetHealth()
    say("Defender health "..hp.." -> "..after)
    return hp - after
end
check(healthTest() == 0, "distant bullet leaves defender health unchanged")
player:SetWorldPos(hq:GetWorldPos())
check(healthTest() == 35, "close shot applies full damage")
player:SetWorldPos(far)

local function charge(name, height)
    local entity = assert(System.SpawnEntity({class="c4explosive", name=name, position=overhead(height)}))
    return assert(entity.id)
end
local insideCharge = charge("insideCharge", 32)
local outsideCharge = charge("outsideCharge", 43)
local hits, blasts, results = 0, 0, {}
local function onHit(self, hit)
    hits = hits + 1
end
local function onBlast(self, e)
    if e.shooterId ~= player.id then return end
    blasts = blasts + 1
    local row = {inside=false, outside=false}
    for _, entity in ipairs(e.AffectedEntities or {}) do
        if entity.id == inside.id then row.inside = true end
        if entity.id == outside.id then row.outside = true end
    end
    results[e.radius] = row
end
rules.Server.OnHit = onHit
rules.Server.OnExplosion = onBlast
rules.Server.InGame.OnHit = onHit
rules.Server.InGame.OnExplosion = onBlast

-- Deliberately give every hit the same inaccurate position. The target's
-- server entity must determine whether the hit reaches the script.
local function shoot(attacker, target, expected, description)
    local before = hits
    game:ServerHit(target.id, attacker.id, NULL_ENTITY, 50, 0, 0, 0, game:GetHitTypeId("bullet"), far, up, up)
    check(hits == before + expected, description)
end
shoot(player, other, 1, "same-team hit reaches script")
shoot(player, hq, 0, "distant enemy HQ hit denied")
-- A scripted damage label alone does not prove a nuclear launch.
game:ServerExplosion(player.id, NULL_ENTITY, 6000, hq:GetWorldPos(), up, 2, 0, 0, 0,
    "", 1, game:GetHitTypeId("tac"))
shoot(player, spawn, 0, "distant spawn hit denied")
local gun
for _, id in pairs(rules.turrets) do
    local entity = System.GetEntity(id)
    if entity and entity.class == "AutoTurret" and entity.Properties.teamName == game:GetTeamName(home) then
        gun = entity
        break
    end
end
check(gun, "matching gun found")
local near = gun:GetWorldPos()
near.z = near.z + 3
player:SetWorldPos(near)
shoot(player, hq, 1, "attacker in gun range allowed")

-- Move before the queue drains. Only one of the two HQ blasts should arrive.
-- Distinct radii identify which of the two edge blasts reached each defender.
game:ServerExplosion(player.id, NULL_ENTITY, 50, hq:GetWorldPos(), up, 2, 0, 0, 0)
game:ServerExplosion(player.id, NULL_ENTITY, 50, overhead(37), up, 14, 0, 0, 0)
player:SetWorldPos(far)
game:ServerExplosion(player.id, NULL_ENTITY, 50, hq:GetWorldPos(), up, 2, 0, 0, 0)
game:ServerExplosion(player.id, NULL_ENTITY, 3600, overhead(37), up, 15, 0, 0, 0)
shoot(player, gun, 0, "distant turret hit denied")
System.SetCVar("sv_psBaseProtection", 0)
shoot(player, hq, 1, "server switch disables blocking")
System.SetCVar("sv_psBaseProtection", 1)
shoot(player, hq, 0, "server switch re-enables blocking")

-- Both drivers are above the base, beyond the ground guns but within AA coverage.
local function driver(class, channel, height, expected)
    local pos = overhead(height)
    local p = actor(channel, enemy, pos)
    local vehicle = assert(System.SpawnEntity({class=class, name="Test"..class, position=pos}))
    game:SetTeam(enemy, vehicle.id)
    vehicle:EnterVehicle(p.id, 1, false)
    check(p.actor:GetLinkedVehicleId() == vehicle.id, "enter "..class)
    shoot(p, hq, expected, class.." and AA range")
end
driver("Asian_ltv", 80, 100, 0)
driver("Asian_helicopter", 81, 120, 1)

function PS_BASE_TEST_VERIFY()
    check(blasts == 3 and results[2], "only the nearby HQ blast reached Lua")
    check(results[14].inside and results[14].outside, "close shooter can affect both defenders")
    check(not results[15].inside and results[15].outside, "distant splash affects only the outside defender")
    check(System.GetEntity(insideCharge) ~= nil, "inside charge survives splash")
    check(System.GetEntity(outsideCharge) == nil, "outside charge detonates")
    PS_BASE_TEST_PASS = true
end
