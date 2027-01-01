// Exercise both the server rule and the layouts read by Test-BaseProtectionMaps.ps1.
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include "../Mods/CrysisWarsMod/Code/BaseProtection.h"

namespace
{
	using namespace cry::bases;

	void Require(bool pass, int line)
	{
		if (!pass)
		{
			std::fprintf(stderr, "Base protection check failed at line %d\n", line);
			std::exit(EXIT_FAILURE);
		}
	}
#define REQUIRE(condition) Require(static_cast<bool>(condition), __LINE__)

	const Vec3 hq(0, 0, 0);
	const Vec3 spawn(-80, 0, 0);
	const Origin distant{2, Vec3(300, 0, 0)};
}

void TestBaseProtection()
{
	static_assert(IsNuclearStrike("TACGun", "tacgunprojectile", ""));
	static_assert(IsNuclearStrike("TACCannon", "tacprojectile", "US_tank"));
	static_assert(IsNuclearStrike("TACCannon", "tacprojectile", "Asian_tank"));
	static_assert(!IsNuclearStrike("TACGun_Fleet", "tacgunprojectileEx", ""));
	static_assert(!IsNuclearStrike("TACGun", "tacprojectile", ""));
	static_assert(!IsNuclearStrike("TACCannon", "tacgunprojectile", "US_tank"));
	static_assert(!IsNuclearStrike("TACCannon", "tacprojectile", ""));
	static_assert(!IsNuclearStrike("TACCannon", "tacprojectile", "US_ltv"));
	static_assert(!IsNuclearStrike("VehicleSingularity", "tacprojectile", "US_tank"));
	static_assert(!IsNuclearStrike("USCoaxialGun", "tacprojectile", "US_tank"));
	static_assert(!IsNuclearStrike("LAW", "tacgunprojectile", ""));
	static_assert(!IsNuclearStrike("TACGun", "tacbullet", ""));

	REQUIRE(Enabled(true, true, 1, "PowerStruggle"));
	REQUIRE(!Enabled(true, true, 0, "PowerStruggle"));
	REQUIRE(!Enabled(true, true, 1, "TeamInstantAction"));
	REQUIRE(!Enabled(true, true, 1, "InstantAction"));
	REQUIRE(!Enabled(false, true, 1, "PowerStruggle"));
	REQUIRE(!Enabled(true, false, 1, "PowerStruggle"));

	Layout map;
	map.AddHome(1, hq, spawn);
	map.AddTurret({1, Vec3(340, 0, 0), 45, 45, false, false}); // detached outpost
	REQUIRE(!map.Blocks(distant, hq));
	map.AddTurret({1, Vec3(100, 0, 0), 45, 70, false, false});
	map.AddTurret({1, Vec3(-60, 0, 0), 200, 200, true, true});
	map.AddHome(2, distant.position, Vec3(320, 0, 0));
	map.AddTurret({2, Vec3(295, 0, 0), 45, 45, false, false});
	REQUIRE(map.Blocks(distant, hq));
	REQUIRE(map.Blocks(distant, spawn, 1));
	REQUIRE(!map.Blocks(distant, spawn, 2));
	REQUIRE(!map.Blocks({}, hq));
	REQUIRE(!map.Blocks({1, distant.position}, spawn));
	REQUIRE(!map.Blocks({2, spawn}, hq));
	REQUIRE(!map.Blocks({2, Vec3(145, 0, 0)}, spawn));
	REQUIRE(map.Blocks({2, Vec3(145.01f, 0, 0)}, spawn));
	REQUIRE(map.Blocks({2, Vec3(100, 0, 46)}, spawn));
	REQUIRE(!map.Blocks({2, Vec3(170, 0, 0), Platform::Vehicle}, hq));
	REQUIRE(map.Blocks({2, Vec3(171, 0, 0), Platform::Vehicle}, hq));
	REQUIRE(map.Blocks({2, Vec3(-60, 0, 170), Platform::Vehicle}, hq));
	REQUIRE(!map.Blocks({2, Vec3(-60, 0, 170), Platform::Aircraft}, hq));
	REQUIRE(map.Blocks({2, Vec3(-60, 0, 201), Platform::Aircraft}, hq));
	REQUIRE(!map.Blocks(distant, Vec3(-60, 0, 90)));
	REQUIRE(!map.Blocks(distant, Vec3(150, 0, 0)));
	REQUIRE(map.Blocks(distant, Vec3(150, 0, 0), 0, 6.f));
	REQUIRE(map.Blocks(distant, Vec3(144, 0, 0), 1));
	REQUIRE(!map.Blocks(distant, Vec3(151, 0, 0), 1));

	map.Clear();
	REQUIRE(!map.Blocks(distant, hq));
	map.AddHome(1, hq, hq);
	map.AddTurret({1, Vec3(100, 0, 0), 170, 170, false, false});
	REQUIRE(!map.Blocks({2, Vec3(265, 0, 0)}, hq));
	REQUIRE(!map.Blocks(distant, Vec3(200, 0, 0)));
	map.Clear();
	map.AddHome(1, hq, hq);
	map.AddTurret({1, Vec3(100, 0, 0), 45, 70, true, false});
	REQUIRE(!map.Blocks(distant, hq)); // no gun configured for infantry
	REQUIRE(map.Blocks({2, distant.position, Platform::Vehicle}, hq));
	REQUIRE(!map.Blocks({2, Vec3(169, 0, 0), Platform::Vehicle}, hq));
}

void TestStockBaseLayouts()
{
	struct Target { int team; Vec3 pos; };
	int maps = 0, teamPoints = 0, neutralPoints = 0, objectives = 0, guns = 0;
	std::string kind, name;
	while (std::cin >> kind)
	{
		REQUIRE(kind == "map" && (std::cin >> name));
		std::array<Vec3, 3> headquarters{}, spawns{};
		std::array<bool, 3> hasHq{}, hasSpawn{};
		std::vector<Turret> turrets;
		std::vector<Target> targets;
		while ((std::cin >> kind) && kind != "end")
		{
			int team;
			Vec3 pos;
			REQUIRE(std::cin >> team >> pos.x >> pos.y >> pos.z);
			REQUIRE(team >= 0 && team <= 2);
			if (kind == "hq" || kind == "spawn")
			{
				REQUIRE(team != 0);
				auto& present = kind == "hq" ? hasHq : hasSpawn;
				REQUIRE(!present[team]);
				present[team] = true;
				(kind == "hq" ? headquarters : spawns)[team] = pos;
			}
			else if (kind == "turret")
			{
				Turret turret{team, pos};
				REQUIRE(std::cin >> turret.gun >> turret.rocket >> turret.vehiclesOnly >> turret.aircraftOnly);
				turrets.push_back(turret);
				++guns;
			}
			else
			{
				REQUIRE(kind == "point" || (kind == "objective" && team == 0));
				if (kind == "objective") ++objectives;
				else if (team) ++teamPoints;
				else ++neutralPoints;
				targets.push_back({team, pos});
			}
		}
		REQUIRE(kind == "end");
		Layout map;
		for (int team : {1, 2})
		{
			REQUIRE(hasHq[team] && hasSpawn[team]);
			map.AddHome(team, headquarters[team], spawns[team]);
		}
		for (const auto& turret : turrets)
			map.AddTurret(turret);

		for (int team : {1, 2})
		{
			const Origin attacker{3 - team, headquarters[3 - team]};
			REQUIRE(map.Blocks(attacker, headquarters[team], team));
			REQUIRE(map.Blocks(attacker, spawns[team], team));
			for (const auto platform : {Platform::Infantry, Platform::Vehicle})
			{
				const Origin nuclear{attacker.team, attacker.position, platform, true};
				REQUIRE(!map.Blocks(nuclear, headquarters[team]));
				REQUIRE(!map.Blocks(nuclear, headquarters[team], team));
				REQUIRE(!map.Blocks(nuclear, headquarters[team], 0, 100.f));
				REQUIRE(map.Blocks({attacker.team, attacker.position, platform}, headquarters[team]));
			}
			for (const auto& target : targets)
				REQUIRE(map.Blocks(attacker, target.pos, target.team) == (target.team == team));
		}
		++maps;
		std::printf("%s passed\n", name.c_str());
	}
	REQUIRE(maps == 10 && guns == 148 && teamPoints == 404 && neutralPoints == 600 && objectives == 75);
	std::printf("%d maps, %d turrets, %d team spawns, %d neutral spawns, %d contested objectives passed.\n",
		maps, guns, teamPoints, neutralPoints, objectives);
}
