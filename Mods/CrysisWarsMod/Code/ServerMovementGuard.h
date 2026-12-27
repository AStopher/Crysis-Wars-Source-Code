#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

// No engine dependencies. Inputs other than the optional BasicActor report
// are observations made by the server, in seconds, metres and kilograms.
namespace server_motion
{
	inline bool Finite(float v)
	{
		// The game may be compiled with /fp:fast.
		return (std::bit_cast<std::uint32_t>(v) & 0x7f800000u) != 0x7f800000u;
	}

	struct Settings
	{
		float mass = 0;
		float livingMass = 0;
		float gravity = 0;
		float multiplier = 1;

		bool Valid() const
		{
			return Finite(mass) && Finite(livingMass) && Finite(gravity) && Finite(multiplier) &&
				mass > 0 && mass <= 10000 && livingMass > 0 && livingMass <= 10000 &&
				gravity >= 0 && gravity <= 1000 && multiplier > 0 && multiplier <= 100;
		}

		bool Matches(const Settings& other) const
		{
			return Valid() && other.Valid() &&
				std::abs(mass - other.mass) <= 0.01f &&
				std::abs(livingMass - other.livingMass) <= 0.01f &&
				std::abs(gravity - other.gravity) <= 0.01f &&
				std::abs(multiplier - other.multiplier) <= 0.001f;
		}

		bool UnexpectedMass(float kg) const
		{
			// CActor::Physicalize supplies both the scaled entity mass and
			// Living.mass. Different physics implementations can use either.
			return Valid() && Finite(kg) && kg > 0 &&
				std::abs(kg - livingMass) > livingMass * 0.25f &&
				std::abs(kg - mass * multiplier) > mass * multiplier * 0.25f;
		}
	};

	enum class Finding { None, Flight, InsideWall, Physics };

	struct Sample
	{
		float x, y, z;
		float verticalSpeed;
		float gravity;
		float mass;
		float airborneSeconds;
		bool nearbySurface;
		bool coreEmbedded;
	};

	class Guard
	{
	public:
		// Gate the expensive queries. Restart after spawns, linked movement,
		// bad timing and missing physics instead of charging unobserved time.
		bool Due(float dt)
		{
			if (!Finite(dt) || dt <= 0 || dt > 0.25f)
			{
				Reset();
				return false;
			}
			if (m_grace > 0)
			{
				m_grace -= dt;
				return false;
			}
			m_elapsed += dt;
			return m_elapsed >= 0.25f;
		}

		void Reset() { *this = Guard{}; }

		Finding Observe(const Sample& sample, const Settings& settings)
		{
			const float dt = m_elapsed;
			m_elapsed = 0;
			if (dt <= 0 || dt > 0.5f || !settings.Valid() ||
				!Finite(sample.x) || !Finite(sample.y) || !Finite(sample.z) ||
				!Finite(sample.verticalSpeed) || !Finite(sample.mass) ||
				!Finite(sample.gravity) || !Finite(sample.airborneSeconds))
			{
				Reset();
				return Finding::None;
			}

			const Sample last = m_previous;
			m_previous = sample;
			const float dx = sample.x - last.x;
			const float dy = sample.y - last.y;
			const float dz = sample.z - last.z;
			const float flat2 = dx * dx + dy * dy;
			const float distance2 = flat2 + dz * dz;
			if (!m_primed || distance2 > (60 * dt) * (60 * dt))
			{
				// Script teleports and large network corrections break continuity.
				m_primed = true;
				m_embed = m_air = m_physics = 0;
				m_clearDx = m_clearDy = 0;
				m_insideAfterEntry = -1;
				return Finding::None;
			}

			// A collision at the edges is normal. Require continued motion
			// while the *centre* of the torso intersects static player solids
			// at both heights, never just a contact or a single stuck frame.
			const bool embedded = sample.coreEmbedded && last.coreEmbedded &&
				flat2 > dt * dt * 0.04f;

			// A player can walk into a solid and stop. Require a clear approach
			// and a measured step in the same direction through the boundary.
			// Spawning inside, being pushed into it at rest, or taking a large
			// correction cannot start this timer. Both probes must stay blocked.
			const bool ordinaryStep = flat2 <= (12 * dt) * (12 * dt) && std::abs(dz) <= 4 * dt;
			const bool walking = ordinaryStep && flat2 > (0.5f * dt) * (0.5f * dt);
			if (!sample.coreEmbedded || !ordinaryStep)
				m_insideAfterEntry = -1;
			else if (!last.coreEmbedded)
				m_insideAfterEntry = walking && dx * m_clearDx + dy * m_clearDy > 0 ? 0.0f : -1.0f;
			else if (m_insideAfterEntry >= 0)
				m_insideAfterEntry += dt;
			const bool approach = walking && !sample.coreEmbedded && !last.coreEmbedded;
			m_clearDx = approach ? dx : 0;
			m_clearDy = approach ? dy : 0;

			// Successive wall jumps start at a nearby surface.
			// Allow the normal strength-jump arc, launches that are slowing
			// under gravity, and falls. Never infer flight from bFlying alone.
			const bool unsupported = !sample.nearbySurface && !last.nearbySurface &&
				sample.airborneSeconds >= 1.5f && last.airborneSeconds > 0 &&
				settings.gravity >= 3 && sample.verticalSpeed >= -0.5f && dz >= -0.5f * dt &&
				sample.verticalSpeed - last.verticalSpeed > -settings.gravity * dt * 0.3f;
			const bool wrongGravity = std::abs(sample.gravity - settings.gravity) > settings.gravity * 0.35f;
			const bool wrongMass = settings.UnexpectedMass(sample.mass);
			// Custom mass or gravity alone is not proof of a movement violation.
			const bool abnormal = (unsupported && (wrongGravity || wrongMass)) ||
				(wrongMass && !sample.nearbySurface && flat2 > (35 * dt) * (35 * dt));
			m_embed = embedded ? m_embed + dt : 0;
			m_air = unsupported && !abnormal ? m_air + dt : 0;
			m_physics = abnormal ? m_physics + dt : 0;
			m_cooldown -= dt;
			if (m_cooldown > 0)
				return Finding::None;
			const auto result = (m_embed >= 1.5f || m_insideAfterEntry >= 6.0f) ? Finding::InsideWall :
				m_physics >= 1.5f ? Finding::Physics :
				m_air >= 1.5f ? Finding::Flight : Finding::None;
			if (result != Finding::None)
				m_cooldown = 0.75f;
			return result;
		}

	private:
		Sample m_previous{};
		float m_elapsed = 0;
		float m_grace = 1.5f;
		float m_air = 0;
		float m_embed = 0;
		float m_clearDx = 0, m_clearDy = 0;
		float m_insideAfterEntry = -1;
		float m_physics = 0;
		float m_cooldown = 0;
		bool m_primed = false;
	};

	// A normal cloak can drain to zero. Only count continued requests from
	// the remote player after their server-side energy has stayed depleted.
	struct CloakGuard
	{
		bool requested = false;
		float depleted = 0;
		float cooldown = 0;

		bool Tick(float dt, bool empty)
		{
			const bool attempt = requested;
			requested = false;
			if (!Finite(dt) || dt <= 0 || dt > 0.25f || !empty)
			{
				depleted = cooldown = 0;
				return false;
			}
			depleted += dt;
			cooldown -= dt;
			if (!attempt || depleted < 1.0f || cooldown > 0)
				return false;
			cooldown = 0.75f;
			return true;
		}
	};
}
