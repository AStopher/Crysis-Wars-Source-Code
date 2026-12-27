#pragma once

#include "HitValidation.h"
#include "RocketAuthority.h"
#include "ServerFairPlay.h"
#include "IMovementController.h"
#include "ISurfaceType.h"

// These checks apply only to the two client hit requests. Server-authored
// damage, script callbacks, explosions and existing shot pairing stay separate.
namespace fairplay::hits
{
	inline IActor* Sender(IGameFramework& framework, INetChannel* channel)
	{
		if (!channel || channel->GetChannelConnectionState() == eCCS_Disconnecting) return nullptr;
		const uint16 id = framework.GetGameChannelId(channel);
		if (!id || framework.GetNetChannel(id) != channel) return nullptr;

		IActor* actor = framework.GetIActorSystem()->GetActorByChannelId(id);
		return actor && actor->GetChannelId() == id && actor->GetHealth() > 0 ? actor : nullptr;
	}

	inline const SAmmoParams* Ammo(IFireMode& mode)
	{
		auto* system = g_pGame->GetWeaponSystem();
		auto* type = mode.GetAmmoType();
		return system && type ? system->GetAmmoParams(type) : nullptr;
	}

	inline bool ProjectileClass(const SAmmoParams* ammo, const char* expected)
	{
		const char* name = ammo && ammo->pItemParams ? ammo->pItemParams->GetAttribute("class") : nullptr;
		return name && !stricmp(name, expected);
	}

	// SimpleHitInfo has no mode index. Check the server's available modes
	// instead of assuming the current one is still selected at delivery.
	inline bool SupportsSimpleHit(IItemSystem& items, IItem& item, int type)
	{
		IWeapon* weapon = item.GetIWeapon();
		if (!weapon) return false;
		if (type == 0xe)
		{
			// CFreezingBeam inherits GetType from the ordinary beam.
			auto* params = items.GetItemParams(item.GetEntity()->GetClass()->GetName());
			auto* modes = params ? params->GetChild("firemodes") : nullptr;
			for (int i = 0; modes && i < modes->GetChildCount(); ++i)
			{
				auto* mode = modes->GetChild(i);
				const char* kind = mode ? mode->GetAttribute("type") : nullptr;
				if (kind && !stricmp(kind, "FreezingBeam")) return true;
			}
			return false;
		}

		for (int i = 0; i < weapon->GetNumOfFireModes(); ++i)
		{
			auto* mode = weapon->GetFireMode(i);
			if (mode && mode->IsEnabled() && ProjectileClass(Ammo(*mode), type ? "TacBullet" : "TagBullet"))
				return true;
		}
		return false;
	}

	inline bool Obstructed(const Vec3& start, const Vec3& end, int pierce, float margin)
	{
		const Vec3 ray = end - start;
		ray_hit hit{};
		const unsigned flags = rwi_ignore_noncolliding | rwi_ignore_back_faces | rwi_pierceability(pierce);
		auto& world = *gEnv->pPhysicalWorld;
		if (!world.RayWorldIntersection(start, ray, ent_static | ent_terrain, flags, &hit, 1) ||
			hit.dist <= 0 || hit.surface_idx < 0) return false;

		// Doors and scripted or dynamic obstacles may have moved. Do not
		// infer obstruction from non-solid hits, water, glass or breakables.
		if (!hit.bTerrain && (!hit.pCollider || hit.pCollider->GetType() != PE_STATIC ||
			hit.pCollider->GetForeignData(PHYS_FOREIGN_ID_ENTITY))) return false;
		auto* materials = gEnv->p3DEngine->GetMaterialManager();
		auto* surfaces = materials ? materials->GetSurfaceTypeManager() : nullptr;
		auto* surface = surfaces ? surfaces->GetSurfaceType(hit.surface_idx) : nullptr;
		if (!surface || surface->GetId() != hit.surface_idx) return false;

		float bounce = 0, friction = 0;
		unsigned properties = 0;
		if (!world.GetSurfaceParameters(hit.surface_idx, bounce, friction, properties)) return false;
		const bool breakable = (properties & sf_manually_breakable) || (properties >> sf_matbreakable_bit) ||
			surface->GetBreakability() > 0 || surface->GetBreakable2DParams() || surface->GetBreakEnergy() > 0;
		return SolidCover(properties & sf_pierceable_mask, pierce, breakable, hit.dist, ray.GetLength(), margin);
	}

	inline bool Blocked(IActor& shooter, IActor& target, const Vec3& impact, const SAmmoParams& ammo, float ping)
	{
		auto* from = shooter.GetMovementController();
		auto* to = target.GetMovementController();
		if (!from || !to || !gEnv->pPhysicalWorld || !gEnv->p3DEngine || !InRange(ping, 0, 0.25f) ||
			!ammo.pParticleParams || ammo.pExplosion || !ProjectileClass(&ammo, "Bullet") ||
			!InRange(ammo.speed, 300, 50000)) return false;
		const int pierce = ammo.pParticleParams->iPierceability;
		if (pierce < 0 || pierce > sf_max_pierceable) return false;

		SMovementState player, victim;
		from->GetMovementState(player);
		to->GetMovementState(victim);
		const Vec3 origin = shooter.GetEntity()->GetWorldPos();
		const Vec3 destination = target.GetEntity()->GetWorldPos();
		if (!VectorInRange(player.weaponPosition, 8192) || !VectorInRange(player.eyePosition, 8192) ||
			!VectorInRange(victim.eyePosition, 8192) ||
			(player.weaponPosition - origin).GetLengthSquared() > 9 ||
			(player.eyePosition - origin).GetLengthSquared() > 9 ||
			(victim.eyePosition - destination).GetLengthSquared() > 9) return false;

		// No authoritative pose history in this SDK. Allow travel time,
		// lateral movement and changes of stance, including jumps.
		const Vec3 delta = victim.eyePosition - player.eyePosition;
		const float flight = delta.GetLength() / ammo.speed;
		if (flight > 0.6f) return false;
		const float drift = 0.8f + 10.f * (ping + flight);
		const Vec3 side = Vec3(-delta.y, delta.x, 0).GetNormalizedSafe() * drift;
		const Vec3 lift(0, 0, drift);
		return AllBlocked(player.weaponPosition, player.eyePosition, impact, victim.eyePosition, side, lift,
			[=](const Vec3& a, const Vec3& b) { return Obstructed(a, b, pierce, drift + 1.f); });
	}

	inline bool Accept(IGameFramework& framework, INetChannel& channel, IActor& actor, const HitInfo& hit)
	{
		if (!ValidHit(hit))
		{
			Report(actor, Violation::InvalidHit);
			return false;
		}
		if (!hit.targetId || !gEnv->pEntitySystem->GetEntity(hit.targetId)) return false;
		IVehicle* vehicle = actor.GetLinkedVehicle();
		if (SelfHit(hit, actor.GetEntityId(), vehicle ? vehicle->GetEntityId() : 0)) return true;
		if (hit.shooterId != actor.GetEntityId())
		{
			if (framework.GetIActorSystem()->GetActor(hit.shooterId)) Report(actor, Violation::InvalidHit);
			return false;
		}

		auto* item = framework.GetIItemSystem()->GetItem(hit.weaponId);
		// A weapon can have been dropped or switched in flight. Reject
		// stale ownership without issuing a strike. Never trust raw damage.
		auto* weapon = item && item->GetOwnerId() == hit.shooterId ? item->GetIWeapon() : nullptr;
		if (!weapon) return false;
		auto* mode = weapon->GetFireMode(hit.fmId < 0 ? weapon->GetCurrentFireMode() : hit.fmId);
		if (!mode) return false;
		// The server observes LAW impacts. A client cannot add a second hit.
		const auto* projectile = mode->GetAmmoType();
		if (projectile && cry::rockets::IsBallistic(gEnv->bMultiplayer, projectile->GetName())) return false;
		// CWeapon deliberately disables the dedicated melee mode in the
		// selection list but still uses it for its quick melee action.
		const char* kind = mode->GetType();
		const bool melee = kind && !stricmp(kind, "Melee");
		if (!melee && !mode->IsEnabled()) return false;

		if (!Enabled() || vehicle || hit.shooterId == hit.targetId) return true;
		auto* target = framework.GetIActorSystem()->GetActor(hit.targetId);
		if (!target || !target->IsPlayer() || target->GetLinkedVehicle() || target->GetHealth() <= 0) return true;
		const float ping = channel.GetPing(true);
		if (InRange(ping, 0.f, 0.25f))
		{
			const Vec3 position = target->GetEntity()->GetWorldPos();
			const float tolerance = 12.f + 32.f * ping;
			if ((hit.pos - position).GetLengthSquared() > tolerance * tolerance ||
				(melee && (actor.GetEntity()->GetWorldPos() - position).GetLengthSquared() > tolerance * tolerance))
				return false; // Stale poses are not evidence for a strike.
		}
		auto* ammo = Ammo(*mode);
		if (!ammo) return true;
		if (Blocked(actor, *target, hit.pos, *ammo, ping))
		{
			Report(actor, Violation::BlockedShot);
			return false;
		}
		return true;
	}
}
