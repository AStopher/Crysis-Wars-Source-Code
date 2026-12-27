#pragma once

#include <bit>
#include <cstdint>
#include <string_view>

namespace cry::rockets
{
	// The stock LAW uses the "rocket" ammo class. Vehicles and turrets
	// share its HomingMissile implementation, but use other ammo classes.
	constexpr bool IsBallistic(bool multiplayer, const char* ammo)
	{
		constexpr std::string_view name = "rocket";
		if (!multiplayer || !ammo)
			return false;
		for (char lower : name)
		{
			if (*ammo != lower && *ammo != lower - 'a' + 'A')
				return false;
			++ammo;
		}
		return *ammo == '\0';
	}

	// Keep non-finite inputs out of physics even in /fp:fast builds.
	constexpr bool Finite(float value)
	{
		return (std::bit_cast<std::uint32_t>(value) & 0x7f800000u) != 0x7f800000u;
	}

	template<class Vector>
	constexpr bool FiniteVector(const Vector& v)
	{
		return Finite(v.x) && Finite(v.y) && Finite(v.z);
	}

	template<class Vector>
	bool UnitVector(const Vector& v)
	{
		if (!FiniteVector(v))
			return false;
		const float lengthSq = v.len2();
		return lengthSq >= 0.99f && lengthSq <= 1.01f;
	}

	// Remote fire-mode replication clears its normal timer. Require server
	// readiness and retain the configured interval after each accepted shot.
	template<class FireMode>
	float LaunchInterval(const FireMode& mode)
	{
		const float rate = mode.GetFireRate();
		if (!Finite(rate) || rate < 0.01f || rate > 60000.f || !mode.CanFire(true))
			return 0.f;
		return 60.f / rate;
	}

	// Only the server's current movement state, fire mode and physics
	// participate. The request supplies no launch geometry or speed.
	template<class Vector, class FireMode, class Shot>
	bool MakeLaunch(const Vector& actor, const Vector& muzzle, const Vector& aim,
		const FireMode& mode, Shot& shot)
	{
		if (!FiniteVector(actor) || !FiniteVector(muzzle) || !UnitVector(aim))
			return false;

		// A stale or uninitialised movement state must not create a rocket
		// away from its owner. Allow for stance, leaning and animation.
		if ((muzzle - actor).len2() > 9.0f)
			return false;

		const float spread = mode.GetSpread();
		if (!Finite(spread) || spread < 0.0f)
			return false;
		const Vector direction = mode.ApplySpread(aim.GetNormalized(), spread);
		if (!UnitVector(direction))
			return false;
		const Vector velocity = mode.GetFiringVelocity(direction);
		if (!FiniteVector(velocity) || !Finite(velocity.len2()))
			return false;

		shot.pos = muzzle;
		shot.dir = direction;
		shot.vel = velocity;
		shot.hit = muzzle + direction * 5.0f;
		shot.extra = 1.0f;
		shot.predictionHandle = 0;
		return true;
	}
}
