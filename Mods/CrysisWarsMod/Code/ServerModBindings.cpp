#include "StdAfx.h"
#include "ScriptBind_Actor.h"
#include "ScriptBind_GameRules.h"
#include "Actor.h"
#include "Game.h"
#include "GameRules.h"
#include "Player.h"
#include <IGameFramework.h>
#include <ILevelSystem.h>
#include <IItem.h>
#include <IWeapon.h>
#include <ServerMod.h>
#include <StringUtils.h>

// Compiled only into explicitly selected server mods. Do not expose channel
// identity on a client or manufacture an ID for a missing connection.
int CScriptBind_Actor::GetProfileId(IFunctionHandler* pH)
{
	auto* actor = GetActor(pH);
	if (!gEnv->bServer || !actor || !actor->IsPlayer())
		return pH->EndFunction();

	const auto client = cry::server::ReadClient(*m_pGameFW, actor->GetChannelId());
	if (client.profileId <= 0)
		return pH->EndFunction();
	return pH->EndFunction(client.ProfileText());
}

int CScriptBind_Actor::IsOnLadder(IFunctionHandler* pH)
{
	auto* actor = GetActor(pH);
	const auto* stats = actor ? actor->GetActorStats() : nullptr;
	return pH->EndFunction(stats && stats->isOnLadder);
}

int CScriptBind_Actor::ShouldSwim(IFunctionHandler* pH)
{
	auto* actor = GetActor(pH);
	return pH->EndFunction(actor && actor->ShouldSwim());
}

int CScriptBind_Actor::StopFire(IFunctionHandler* pH)
{
	auto* actor = GetActor(pH);
	auto* item = gEnv->bServer && actor ? actor->GetCurrentItem() : nullptr;
	if (auto* weapon = item ? item->GetIWeapon() : nullptr)
		weapon->StopFire();
	return pH->EndFunction();
}

int CScriptBind_Actor::RemoveAllExplosives(IFunctionHandler* pH)
{
	auto* actor = GetActor(pH);
	if (gEnv->bServer && actor && actor->GetActorClass() == CPlayer::GetActorClassType())
		static_cast<CPlayer*>(actor)->RemoveAllExplosives(0.0f);
	return pH->EndFunction();
}

int CScriptBind_GameRules::GetPlayerByProfileId(IFunctionHandler* pH)
{
	auto* rules = GetGameRules(pH);
	const char* text = nullptr;
	if (!gEnv->bServer || !rules || pH->GetParamCount() != 1 ||
	    pH->GetParamType(1) != svtString || !pH->GetParam(1, text) || !text)
		return pH->EndFunction();

	const int index = cry::server::FindProfile(text, rules->GetPlayerCount(), [&](int i)
	{
		auto* actor = GetActor(rules->GetPlayer(i));
		return actor ? cry::server::ReadClient(*m_pGameFW, actor->GetChannelId()).profileId : 0;
	});
	if (index >= 0)
	{
		if (auto* actor = GetActor(rules->GetPlayer(index)))
			return pH->EndFunction(actor->GetEntity()->GetScriptTable());
	}
	return pH->EndFunction();
}

int CScriptBind_GameRules::GetPlayerByPartialName(IFunctionHandler* pH, const char* name)
{
	auto* rules = GetGameRules(pH);
	if (!rules || !name || !*name)
		return pH->EndFunction();

	IEntity* match = nullptr;
	const int count = rules->GetPlayerCount();
	for (int i = 0; i < count; ++i)
	{
		auto* entity = gEnv->pEntitySystem->GetEntity(rules->GetPlayer(i));
		if (!entity || !CryStringUtils::stristr(entity->GetName(), name))
			continue;
		if (match)
			return pH->EndFunction(); // Ambiguous names must not select a player.
		match = entity;
	}
	return match ? pH->EndFunction(match->GetScriptTable()) : pH->EndFunction();
}
