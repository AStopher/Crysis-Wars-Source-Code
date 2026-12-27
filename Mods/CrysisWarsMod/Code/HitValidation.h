#pragma once

#include <bit>
#include <cstdint>

namespace fairplay::hits
{
	// Reject non-finite wire values before doing floating-point
	// arithmetic, even when the optimizer assumes finite floating point.
	constexpr bool InRange(float value, float low, float high)
	{
		return (std::bit_cast<std::uint32_t>(value) & 0x7f800000u) != 0x7f800000u &&
			value >= low && value <= high;
	}

	constexpr bool VectorInRange(const auto& v, float limit)
	{
		return InRange(v.x, -limit, limit) && InRange(v.y, -limit, limit) && InRange(v.z, -limit, limit);
	}

	// Match the stock network policies for remote hit fields. Leave room for
	// map offsets and quantization. Zero vectors are legitimate for suicide.
	constexpr bool ValidHit(const auto& hit)
	{
		return hit.fmId >= -1 && hit.fmId <= 7 && hit.type >= 0 && hit.type <= 63 &&
			hit.material >= -1 && hit.material <= 255 && hit.partId >= -1 && hit.partId <= 255 &&
			InRange(hit.damage, 0, 8191) && InRange(hit.radius, 0, 127) &&
			VectorInRange(hit.pos, 8192) && VectorInRange(hit.dir, 1.001f) && VectorInRange(hit.normal, 1.001f);
	}

	constexpr bool ValidSimpleHit(int type, float value)
	{
		return (type == 0 || type == 1 || type == 0xe) && InRange(value, 0, 1);
	}

	constexpr bool SelfHit(const auto& hit, unsigned actor, unsigned vehicle)
	{
		return hit.shooterId && (hit.shooterId == actor || hit.shooterId == vehicle) &&
			hit.shooterId == hit.targetId && hit.shooterId == hit.weaponId && hit.type == 0 &&
			hit.fmId == -1 && hit.radius == 0;
	}

	// CBullet stops when the surface's pierceability is no higher than
	// the projectile's. Ignore cover close to either player and breakables.
	constexpr bool SolidCover(int surface, int projectile, bool breakable,
		float distance, float length, float margin)
	{
		return !breakable && surface >= 0 && surface <= projectile && projectile <= 15 &&
			distance > margin && distance < length - margin;
	}

	// The initial cast is the common clear-path case. Any plausible path
	// around the obstruction makes this inconclusive, even on later casts.
	template<class V, class Ray>
	bool AllBlocked(const V& muzzle, const V& eye, const V& impact, const V& targetEye,
		const V& side, const V& lift, Ray&& blocked)
	{
		return blocked(muzzle, impact) && blocked(eye, targetEye) &&
			blocked(eye + side, targetEye + side) && blocked(eye - side, targetEye - side) &&
			blocked(eye + lift, targetEye + lift);
	}
}
