#include "StdAfx.h"
#include "ServerFairPlay.h"
#include "Game.h"
#include "IActorSystem.h"
#include <chrono>
#include <map>

namespace fairplay
{
namespace
{
    constexpr const char* Reasons[] = {
        "Blocked shots", "Invalid hits", "Unsupported flight", "Inside solid geometry",
        "Invalid physical movement", "Invalid cloak", "Invalid weapon", "Invalid request"
    };
    static_assert(std::size(Reasons) == static_cast<size_t>(Violation::Count));

    struct Session
    {
        INetChannel* net = nullptr;
        TNetChannelID serial{};
        EntityId actor = 0;
        std::array<Evidence, std::size(Reasons)> evidence{};
        Violation pending = Violation::Count;

        bool Matches(INetChannel& remote, IActor& player) const
        {
            return net == &remote && serial == remote.GetLocalChannelID() && actor == player.GetEntityId();
        }
    };

    // Owned by the server game thread, never serialized or indexed by a public profile.
    std::map<int, Session> sessions;

    bool Remote(IGameFramework& fw, int id, INetChannel* peer, IActor* player)
    {
        return peer && player && id > 0 && !peer->IsLocal() && !peer->IsFakeChannel() &&
               peer->GetChannelConnectionState() != eCCS_Disconnecting &&
               fw.GetGameChannelId(peer) == id && player->GetChannelId() == id &&
               fw.GetIActorSystem()->GetActorByChannelId(id) == player;
    }
}

bool Enabled()
{
    if (!gEnv->bServer || !gEnv->bMultiplayer) return false;
    const auto* setting = gEnv->pConsole->GetCVar("sv_fairPlay");
    return setting && setting->GetIVal() != 0;
}

void Report(IActor& actor, Violation kind)
{
    if (!Enabled() || kind >= Violation::Count) return;
    auto& fw = *g_pGame->GetIGameFramework();
    const int id = actor.GetChannelId();
    auto* peer = fw.GetNetChannel(id);
    if (!Remote(fw, id, peer, &actor)) return;

    auto& s = sessions[id];
    if (!s.Matches(*peer, actor))
        s = Session{peer, peer->GetLocalChannelID(), actor.GetEntityId()};
    using namespace std::chrono;
    auto& observations = s.evidence[static_cast<size_t>(kind)];
    const auto now = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    if (observations.Observe(now)) s.pending = kind;
}

void Forget(int channel) { sessions.erase(channel); }
void Reset() { sessions.clear(); }

void Update(IGameFramework& fw)
{
    if (sessions.empty()) return;
    if (!Enabled()) { Reset(); return; }

    // Do not tear down a channel during physics, RMI dispatch or actor update.
    // Erase first because a disconnect may synchronously invalidate any iterator.
    for (auto it = sessions.begin(); it != sessions.end();)
    {
        const auto& s = it->second;
        if (s.pending == Violation::Count) { ++it; continue; }
        const int id = it->first;
        auto* peer = fw.GetNetChannel(id);
        auto* actor = fw.GetIActorSystem()->GetActorByChannelId(id);
        const bool current = Remote(fw, id, peer, actor) && s.Matches(*peer, *actor);
        const char* reason = Reasons[static_cast<size_t>(s.pending)];
        it = sessions.erase(it);
        if (current)
        {
            CryLogAlways("Server fair play kicked channel %d for repeated violations (%s)", id, reason);
            peer->Disconnect(eDC_Kicked, reason);
            break;
        }
    }
}
}
