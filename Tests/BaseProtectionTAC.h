#pragma once

// Test host only. Call after loading BaseProtectionTAC.lua into an isolated,
// disposable Mesa server. Each run consumes one round in a fresh match.
#include <IGameFramework.h>
#include <IActorSystem.h>
#include <IItemSystem.h>
#include <IItem.h>
#include <IWeapon.h>
#include <IVehicleSystem.h>
#include <IEntitySystem.h>
#include <IScriptSystem.h>
#include <string_view>

namespace cry::tests
{
	inline EntityId FireObjectiveRound(IGameFramework& framework, IEntitySystem& entities, IScriptSystem& script)
	{
		ScriptHandle owner, hq;
		int mode = -1;
		if (!script.GetGlobalValue("TEST_TAC_MODE", mode) || mode < 0 || mode > 3 ||
			!script.GetGlobalValue("TEST_TAC_OWNER", owner) || !script.GetGlobalValue("TEST_TAC_TARGET", hq))
			return 0;

		const auto playerId = static_cast<EntityId>(owner.n);
		IActor* actor = framework.GetIActorSystem()->GetActor(playerId);
		IEntity* target = entities.GetEntity(static_cast<EntityId>(hq.n));
		if (!actor || !actor->IsPlayer() || !target)
			return 0;

		IVehicle* tank = actor->GetLinkedVehicle();
		if ((mode == 0) != (tank == nullptr))
			return 0;
		IItemSystem* items = framework.GetIItemSystem();
		const EntityId itemId = tank ? tank->GetCurrentWeaponId(playerId) :
			items->GiveItem(actor, "TACGun", false, true, false);
		IItem* item = items->GetItem(itemId);
		if (!item || item->GetOwnerId() != playerId)
			return 0;

		IWeapon* weapon = item->GetIWeapon();
		IFireMode* fire = weapon ? weapon->GetFireMode(weapon->GetCurrentFireMode()) : nullptr;
		IEntityClass* ammo = fire ? fire->GetAmmoType() : nullptr;
		constexpr std::string_view weapons[] = {"TACGun", "TACCannon", "TACCannon", "USTankCannon"};
		constexpr std::string_view rounds[] = {"tacgunprojectile", "tacprojectile", "tacprojectile", "tank125"};
		if (!ammo || weapons[mode] != item->GetEntity()->GetClass()->GetName() ||
			rounds[mode] != ammo->GetName())
			return 0;

		if (tank)
			tank->SetAmmoCount(ammo, 1);
		else
		{
			IInventory* inventory = actor->GetInventory();
			if (!inventory)
				return 0;
			inventory->SetAmmoCapacity(ammo, 1);
			inventory->SetAmmoCount(ammo, 1);
		}

		// Aim down from clear air to avoid terrain and intervening cover.
		AABB bounds;
		target->GetWorldBounds(bounds);
		const Vec3 hit = bounds.GetCenter();
		const Vec3 position = (tank ? tank->GetEntity() : actor->GetEntity())->GetWorldPos() - Vec3(0, 0, 6);
		if (position.z - target->GetWorldPos().z < 200 || (position - hit).len2() < 200.f * 200.f)
			return 0;
		fire->NetShootEx(position, (hit - position).GetNormalized(), Vec3(ZERO), hit, 1.f, 0);
		const EntityId round = fire->GetProjectileId();
		return round && entities.GetEntity(round) ? round : 0;
	}
}
