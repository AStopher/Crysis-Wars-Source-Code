#include "StdAfx.h"
#include "GameRules.h"
#include "GameCVars.h"
#include "GunTurret.h"
#include <IVehicleSystem.h>

using namespace cry::bases;

Origin CGameRules::AttackOrigin(EntityId shooter) const
{
	if (!shooter || !Enabled(gEnv->bServer, gEnv->bMultiplayer || gEnv->pSystem->IsDedicated(),
		g_pGameCVars->sv_psBaseProtection, GetEntity()->GetClass()->GetName()))
		return {};

	CActor* actor = GetActorByEntityId(shooter);
	const int team = GetTeam(shooter);
	if (!actor || !actor->IsPlayer() || !team)
		return {};

	if (IVehicle* vehicle = actor->GetLinkedVehicle())
	{
		auto* movement = vehicle->GetMovement();
		const bool air = movement && movement->GetMovementType() == IVehicleMovement::eVMT_Air;
		return {team, CGunTurret::TargetPoint(vehicle->GetEntity()), air ? Platform::Aircraft : Platform::Vehicle};
	}
	return {team, CGunTurret::TargetPoint(actor->GetEntity()), Platform::Infantry};
}

const Layout& CGameRules::BaseDefences()
{
	// GatherEntities provides dense, one-based arrays of entity handles. Refresh
	// on demand at most once per server frame, without retaining script pointers.
	const int64 frame = gEnv->pTimer->GetFrameStartTime().GetValue();
	if (m_baseLayoutFrame == frame)
		return m_baseLayout;
	m_baseLayoutFrame = frame;
	m_baseLayout.Clear();
	SmartScriptTable hqs, guns;
	if (!m_script.GetPtr() || !m_script->GetValue("hqs", hqs) || !m_script->GetValue("turrets", guns))
		return m_baseLayout;

	auto lookup = [this](IScriptTable* list, int index) -> IEntity*
	{
		ScriptHandle id;
		return list->GetAt(index, id) ? m_pEntitySystem->GetEntity(static_cast<EntityId>(id.n)) : nullptr;
	};
	for (int i = 1, count = hqs->Count(); i <= count; ++i)
	{
		IEntity* hq = lookup(hqs.GetPtr(), i);
		if (!hq || strcmp(hq->GetClass()->GetName(), "HQ") != 0)
			continue;
		const int team = GetTeam(hq->GetId());
		IEntity* spawn = m_pEntitySystem->GetEntity(GetTeamDefaultSpawnGroup(team));
		if (!spawn || GetTeam(spawn->GetId()) != team || !IsSpawnGroup(spawn->GetId()))
			spawn = hq;
		m_baseLayout.AddHome(team, hq->GetWorldPos(), spawn->GetWorldPos());
	}

	for (int i = 1, count = guns->Count(); i <= count; ++i)
	{
		IEntity* entity = lookup(guns.GetPtr(), i);
		if (!entity || !entity->GetScriptTable())
			continue;
		const std::string_view type(entity->GetClass()->GetName());
		if (type != "AutoTurret" && type != "AutoTurretAA")
			continue;
		SmartScriptTable props, gun;
		if (!entity->GetScriptTable()->GetValue("Properties", props) || !props->GetValue("GunTurret", gun))
			continue;
		int team = GetTeam(entity->GetId());
		const char* teamName = nullptr;
		if (!team && props->GetValue("teamName", teamName) && teamName && *teamName)
			team = GetTeamId(teamName);

		Vec3 position = entity->GetWorldPos();
		if (entity->IsSlotValid(CItem::eIGS_ThirdPerson))
			position = entity->GetSlotWorldTM(CItem::eIGS_ThirdPerson).GetTranslation();

		// The footprint is a property of the map. Damage and repairs must not
		// change the perimeter or leave the last turret impossible to approach.
		Turret turret{team, position, 0.f, 0.f, false, type == "AutoTurretAA"};
		gun->GetValue("MGRange", turret.gun);
		gun->GetValue("RocketRange", turret.rocket);
		gun->GetValue("bVehiclesOnly", turret.vehiclesOnly);
		gun->GetValue("bAirVehiclesOnly", turret.aircraftOnly);
		m_baseLayout.AddTurret(turret);
	}
	return m_baseLayout;
}

bool CGameRules::ProtectedTarget(const Origin& origin, EntityId target)
{
	if (!origin.team || !target || g_pGameCVars->sv_psBaseProtection <= 0)
		return false;
	IEntity* entity = m_pEntitySystem->GetEntity(target);
	return entity && BaseDefences().Blocks(origin, entity->GetWorldPos(), GetTeam(target));
}
