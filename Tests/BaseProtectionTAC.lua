-- Disposable offline Mesa test. The driver fires through IFireMode::NetShootEx
-- using the actor, vehicle and HQ set up here. Use a new match for each case.
assert(PS_BASE_TEST_PASS == false)
local rules = assert(g_gameRules)
local game = rules.game
local mode = assert(TEST_TAC_MODE)
PS_TRACE = ""
local function say(s) PS_TRACE = PS_TRACE .. s .. "\n" end
local function check(ok, label)
    if not ok then
        say("FAIL "..label)
        error(label)
    end
    say("PASS "..label)
end
check(game:IsServer() and game:GetPlayerCount() == 0, "empty host")
check(game:GetCurrentLevel():lower() == "multiplayer/ps/mesa" and rules.class == "PowerStruggle", "Mesa PS")
check(System.GetCVar("sv_psBaseProtection")==1, "base protection enabled")
rules:GotoState("InGame")
local hq = System.GetEntity(rules.hqs[1])
local other = System.GetEntity(rules.hqs[2])
local team = game:GetTeam(other.id)
check(hq:GetHealth()==5000 and team>0 and game:GetTeam(hq.id)~=team, "enemy HQ at 5000 health")
local pos = hq:GetWorldPos()
pos.z = pos.z + 230
local zero = {x=0,y=0,z=0}
local actor = assert(game:SpawnPlayer(81, "Probe", "Player", pos, zero))
game:SetTeam(team,actor.id)
game:RevivePlayer(actor.id,pos,zero,team,false)
if mode>0 then
    local class = mode == 2 and "Asian_tank" or "US_tank"
    local modification = mode == 3 and "MP" or "TACCannon"
    local tank = assert(System.SpawnEntity({class=class, name="TrialTank", position=pos,
        properties={Modification=modification}}))
    game:SetTeam(team,tank.id)
    tank:EnterVehicle(actor.id,1,false)
    check(actor.actor:GetLinkedVehicleId()==tank.id, class.." "..modification.." driver")
end
TEST_TAC_OWNER = actor.id
TEST_TAC_TARGET = hq.id
local blasts, direct = 0, false
local original = rules.Server.InGame.OnExplosion or rules.Server.OnExplosion
local function onBlast(self, e)
    if e.shooterId == actor.id then
        blasts = blasts + 1
        direct = e.impact and e.impact_targetId == hq.id and e.type == "tac" and e.damage == 6000
        say("type="..tostring(e.type).." damage="..tostring(e.damage).." HQ impact="..tostring(e.impact_targetId==hq.id))
    end
    return original(self,e)
end
rules.Server.InGame.OnExplosion = onBlast
function PS_BASE_TEST_VERIFY()
    say("HQ health="..tostring(hq:GetHealth()).." blasts="..blasts)
    if mode == 3 then
        check(hq:GetHealth()==5000 and blasts==0, "ordinary tank blocked")
    else
        check(blasts==1 and direct and hq:GetHealth()<=0, "long-range nuclear strike destroyed HQ")
    end
    PS_BASE_TEST_PASS = true
end
