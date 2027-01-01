-- Checks immediate server callbacks on each side of a fresh, empty match.
assert(PS_BASE_TEST_PASS == false, "Use a disposable SDK test host only")
local rules = assert(g_gameRules)
local game = rules.game
PS_TRACE = game:GetCurrentLevel()
local function check(ok, text)
    if not ok then
        PS_TRACE = PS_TRACE.." FAIL "..text
        error(text)
    end
end
check(game:IsServer() and game:GetPlayerCount() == 0, "empty host")
check(rules.class == "PowerStruggle" and #rules.hqs == 2 and #rules.turrets >= 2, "rules")
rules:GotoState("InGame")
local count = 0
rules.Server.InGame.OnHit = function() count = count + 1 end
local up = {x=0,y=0,z=1}
local zero = {x=0,y=0,z=0}
for i=1,2 do
    local hq = System.GetEntity(rules.hqs[i])
    local other = System.GetEntity(rules.hqs[3-i])
    local team, enemy = game:GetTeam(hq.id), game:GetTeam(other.id)
    check(team > 0 and enemy > 0 and team ~= enemy, "teams")
    local spawn = System.GetEntity(game:GetTeamDefaultSpawnGroup(team))
    check(spawn and game:GetTeam(spawn.id) == team, "spawn")
    local far = other:GetWorldPos()
    local p = assert(game:SpawnPlayer(70+i, "Probe"..i, "Player", far, zero))
    game:SetTeam(enemy, p.id)
    game:RevivePlayer(p.id, far, zero, enemy, false)
    local function shoot(target, expected, text)
        local before = count
        game:ServerHit(target.id, p.id, NULL_ENTITY, 20, 0, 0, 0, game:GetHitTypeId("bullet"), far, up, up)
        check(count == before + expected, text)
    end
    shoot(other, 1, "same-team pass")
    shoot(hq, 0, "far HQ")
    shoot(spawn, 0, "far spawn")
    local gun, dist
    local pos = hq:GetWorldPos()
    for _, id in ipairs(rules.turrets) do
        local t = System.GetEntity(id)
        if t and t.class == "AutoTurret" and t.Properties.teamName == game:GetTeamName(team) then
            local point = t:GetWorldPos()
            local d = (pos.x-point.x)^2+(pos.y-point.y)^2+(pos.z-point.z)^2
            if not dist or d < dist then gun, dist = t, d end
        end
    end
    check(gun, "turret")
    shoot(gun, 0, "far turret")
    local near = gun:GetWorldPos()
    near.z = near.z + 3
    p:SetWorldPos(near)
    shoot(hq, 1, "near HQ")
    shoot(spawn, 1, "near spawn")
    PS_TRACE = PS_TRACE.." "..game:GetTeamName(team).." passed"
end
function PS_BASE_TEST_VERIFY()
    PS_BASE_TEST_PASS = true
end
