-- Test-AnnouncementFocus.ps1 supplies the retail callbacks and the SDK adapter on stdin.
assert(_VERSION == 'Lua 5.1', 'Use Lua 5.1 to match the game')
InstantAction = {}
TeamInstantAction = setmetatable({}, {__index = InstantAction})
PowerStruggle = setmetatable({Client = {}}, {__index = TeamInstantAction})
assert(loadstring(io.read('*a'), 'retail callbacks and SDK adapter'))()

local focused = true
local function newRules()
    return setmetatable({
        game = {
            HasAudioFocus = function() return focused end,
            GetTeam = function() return 1 end,
            GetTeamName = function() return 'test' end
        },
        contested = {}, capturing = {}, captureProgress = {}, progressUpdates = 0, battleLogUpdates = 0,
        SoundAlert = {Radio = {test = {factory_captured = 'ours', factory_enemycaptured = 'theirs', coord = '%s/%s'}}},
        GetAlertBuildingName = function() return 'factory', 'Factory', 'Factory' end,
        GetAlertGridCoord = function() return 'B', '3' end,
        UpdateCaptureProgress = function(self) self.progressUpdates = self.progressUpdates + 1 end,
        BLAlert = function(self) self.battleLogUpdates = self.battleLogUpdates + 1 end
    }, {__index = PowerStruggle})
end

local played, stopped = {}, {}
_time = 0
Sound = {
    Play = function(name) table.insert(played, name) return #played end,
    GetSoundLength = function() return 1 end,
    IsPlaying = function() return false end,
    StopSound = function(id) table.insert(stopped, id) end
}
MusicLogic = {SetEvent = function() end}
g_localActorId = 20
g_Vectors = {v000 = {}, temp_v1 = {}}
SOUND_LOAD_SYNCHRONOUSLY, SOUND_VOICE, SOUND_SEMANTIC_MP_CHAT = 1, 2, 3
bor = function(a, b) return a + b end -- These two fixture flags have disjoint bits.
local building = {id = 10, Properties = {}, GetWorldPos = function() return {x = 1, y = 1} end}
local function capture(rules, team)
    PowerStruggle.Client.OnCapture(rules, building, team)
end

local stock = newRules()
focused = false
capture(stock, 1)
assert(#stock.voiceQueue == 2, 'The retail control must queue an announcement and a coordinate')

focused = true
local rules = newRules()
installAnnouncementFocus(rules)
capture(rules, 1)
capture(rules, 2)
rules:UpdateVoiceQueue(0.02)
assert(played[1] == 'ours' and #rules.voiceQueue == 4, 'Expected one active and three pending cues')

focused = false
rules:SDKDiscardQueuedAnnouncements()
assert(#stopped == 1 and stopped[1] == 1, 'Losing focus must stop the active sound even if paused')
for i = 1, 6 do
    capture(rules, 2)
    rules:UpdateVoiceQueue(0.02)
end
assert(rules.progressUpdates == 8 and rules.battleLogUpdates == 8, 'Background captures must update gameplay and the HUD')
assert(not rules.voiceBusy and not rules.voiceQueue and #played == 1, 'No stale cues should be queued or played')

local nextMap = newRules()
installAnnouncementFocus(nextMap)
capture(nextMap, 1)
assert(not nextMap.voiceQueue, 'Rules created while unfocused must also drop announcements')

focused = true
rules:UpdateVoiceQueue(0.02)
assert(#played == 1, 'Returning to the game must not replay any background capture')
capture(rules, 2)
rules:UpdateVoiceQueue(0.02)
_time = 1
rules:UpdateVoiceQueue(0.02)
assert(#played == 3 and played[2] == 'theirs' and played[3] == 'B/3', 'Fresh speech and coordinates must play in order')
print('Passed announcement focus, background capture, map change and foreground playback checks.')
