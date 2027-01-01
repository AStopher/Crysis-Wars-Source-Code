#pragma once

#include <Cry_Math.h>
#include <string_view>
#include <vector>

namespace cry::bases
{
	enum class Platform { Infantry, Vehicle, Aircraft };

	struct Origin
	{
		int team = 0;
		Vec3 position = Vec3(ZERO);
		Platform platform = Platform::Infantry;
		bool nuclearStrike = false;
	};

	// Match the two Power Struggle launchers and their own nuclear rounds.
	// The Fleet weapon also uses "tac" damage. A damage label alone is insufficient.
	constexpr bool IsNuclearStrike(std::string_view weapon, std::string_view ammo, std::string_view mount)
	{
		return (weapon == "TACGun" && ammo == "tacgunprojectile") ||
			(weapon == "TACCannon" && ammo == "tacprojectile" &&
				(mount == "US_tank" || mount == "Asian_tank"));
	}

	inline bool Enabled(bool server, bool multiplayer, int setting, std::string_view rules)
	{
		return server && multiplayer && setting > 0 && rules == "PowerStruggle";
	}

	struct Turret
	{
		int team;
		Vec3 position;
		float gun, rocket;
		bool vehiclesOnly, aircraftOnly;

		float Range(Platform platform) const
		{
			if ((aircraftOnly && platform != Platform::Aircraft) ||
				(vehiclesOnly && platform == Platform::Infantry))
				return 0.f;
			return platform == Platform::Infantry || gun > rocket ? gun : rocket;
		}
	};

	// PS has no common perimeter shape. Keep the defended area compact even on
	// maps with long-range guns. Only the attacker's range uses full reach.
	class Layout
	{
		static constexpr float HomeRadius = 35.f;
		static constexpr float GroundRadius = 45.f;

		struct Home
		{
			int team;
			Vec3 headquarters, spawn;

			bool Contains(const Vec3& point, float radius) const
			{
				return (point - headquarters).len2() <= radius * radius ||
					(point - spawn).len2() <= radius * radius;
			}
		};

		std::vector<Home> homes;
		std::vector<Turret> turrets;

	public:
		void Clear()
		{
			homes.clear();
			turrets.clear();
		}

		void AddHome(int team, const Vec3& headquarters, const Vec3& spawn)
		{
			if (team > 0 && headquarters.IsValid() && spawn.IsValid())
				homes.push_back({team, headquarters, spawn});
		}

		void AddTurret(const Turret& turret)
		{
			if (!turret.position.IsValid() || !(turret.gun >= 0.f) || !(turret.rocket >= 0.f))
				return;

			// Exclude detached outposts. Include longer-range defences that
			// can cover a home even if their mounting is outside the base.
			const float reach = turret.Range(Platform::Aircraft) + HomeRadius;
			for (const auto& home : homes)
			{
				if (home.team == turret.team && home.Contains(turret.position, reach > 160.f ? reach : 160.f))
				{
					turrets.push_back(turret);
					break;
				}
			}
		}

		bool Blocks(const Origin& from, const Vec3& point, int targetTeam = 0, float splash = 0.f) const
		{
			if (from.nuclearStrike || from.team <= 0 || targetTeam == from.team)
				return false;

			for (const auto& home : homes)
			{
				if (from.team == home.team || (targetTeam && targetTeam != home.team))
					continue;

				// An intruder already inside the HQ or spawn can fight back,
				// including in gaps between the guns on sparse maps.
				if (home.Contains(from.position, HomeRadius))
					continue;

				bool inside = home.Contains(point, HomeRadius + splash);
				bool defended = false;
				bool inRange = false;
				for (const auto& turret : turrets)
				{
					if (turret.team != home.team)
						continue;

					const float range = turret.Range(from.platform);
					if (range > 0.f)
					{
						defended = true;
						// Use the same squared-distance tolerance as CGunTurret.
						if ((from.position - turret.position).len2() <= range * range + 0.1f)
						{
							inRange = true;
							break;
						}
					}

					// An AA gun is a base asset, but its airspace is not a safe zone.
					const float radius = (turret.aircraftOnly ? 5.f :
						(turret.gun < GroundRadius ? turret.gun : GroundRadius)) + splash;
					if ((point - turret.position).len2() <= radius * radius)
						inside = true;
				}
				if (inside && defended && !inRange)
					return true;
			}
			return false;
		}
	};
}
