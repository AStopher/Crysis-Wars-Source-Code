-- Optional multiplayer level extensions. The SSM chooses which trusted
-- definitions to register. This module never searches for or loads scripts.
if LevelSetup ~= nil then return end

local setups = {}
local current
local api = {}

local function key(name)
    if type(name) ~= "string" then return end
    name = string.lower(name):gsub("\\", "/"):gsub("^game/levels/", ""):gsub("^levels/", ""):gsub("/$", "")
    if not (name:match("^multiplayer/ia/.+") or name:match("^multiplayer/tia/.+") or name:match("^multiplayer/ps/.+")) then return end
    if name:find("//", 1, true) or name:find("[:%c]") or name:sub(-1) == "/" then return end
    for part in name:gmatch("[^/]+") do
        if part == "." or part == ".." then return end
    end
    return name
end

function api.Add(name, definition)
    name = key(name)
    if not name or type(definition) ~= "table" or setups[name] then return false end
    setups[name] = definition
    return true
end

local function report(problem)
    if System and System.LogAlways then
        System.LogAlways("LevelSetup: " .. problem)
    end
end

local function remove(rules, entity)
    if System.GetEntity(entity.id) ~= entity then return end
    if entity.class == "SpawnPoint" then
        rules.game:RemoveSpawnLocation(entity.id)
    end
    System.RemoveEntity(entity.id)
end

function api:SDKReset(rules)
    if not current or current.rules ~= rules then return end
    local old = current
    current = nil
    for i = #old.entities, 1, -1 do
        if not pcall(remove, rules, old.entities[i]) then
            report("could not remove a setup entity")
        end
    end
end

local function spawn(state, entry)
    local rules = state.rules
    local isSpawn = entry.class == "SpawnPoint" or entry.class == "SpawnGroup"
    if isSpawn and rules.class == "PowerStruggle" then return end
    local entity = System.SpawnEntity(entry)
    if not entity then
        report("entity spawn failed")
        return
    end
    table.insert(state.entities, entity)
    if (isSpawn or entity.vehicle) and entry.teamId and rules.class ~= "InstantAction" then
        rules.game:SetTeam(entry.teamId, entity.id)
    end
    if entity.vehicle then
        entity:AwakePhysics(1)
    elseif entry.class == "SpawnGroup" then
        entity:Enable(true)
    elseif entry.class == "SpawnPoint" then
        rules.game:AddSpawnLocation(entity.id)
    end
end

local function contextFor(rules)
    return {
        game = rules.game,
        rules = rules,
        GetCurrentLevel = function(self) return self.game:GetCurrentLevel() end,
        GetWorldDistance = function(self, a, b) return self.game:GetWorldDistance(a, b) end,
    }
end

function api:SDKStart(rules)
    if not rules or not rules.game then return false end
    local name = key(rules.game:GetCurrentLevel())
    local definition = name and setups[name]
    if current and (current.rules ~= rules or current.name ~= name or current.mode ~= rules.class) then
        self:SDKReset(current.rules)
    end
    if current or not definition or not rules.game:MapSupportsGameType(name, rules.class) then return false end

    local state = {rules = rules, name = name, mode = rules.class, entities = {}}
    current = state
    local first = definition[1]
    local implementation = type(first) == "table" and first.Implementation
    local context = contextFor(rules)
    if type(implementation) == "function" then
        if not pcall(implementation, context, nil) then
            report("setup callback failed")
            implementation = nil
        end
    end
    for _, entry in ipairs(definition) do
        if current ~= state then return false end
        if type(entry) == "table" and type(entry.class) == "string" then
            if not pcall(spawn, state, entry) then report("invalid setup entity") end
        end
    end
    if current == state and type(implementation) == "function" then
        if not pcall(implementation, context, true) then report("ready callback failed") end
    end
    return current == state
end

LevelSetup = setmetatable(api, {__index = setups})
