// Build as a standalone x64 C++20 console test. No engine or network needed.
#include "../../Mods/CrysisWarsMod/Code/ServerMovementGuard.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

namespace
{
	using namespace server_motion;
	constexpr Settings defaults{80, 80, 9.81f, 1};
	constexpr Sample airborne{0, 0, 8, 0, 9.81f, 80, 2, false, false};
	unsigned checks = 0;

	void Check(bool condition, int line)
	{
		++checks;
		if (!condition)
		{
			std::fprintf(stderr, "Movement check failed at line %d\n", line);
			std::exit(1);
		}
	}
#define CHECK(value) Check((value), __LINE__)

	Finding Step(Guard& guard, Sample sample, float dt = 0.25f, Settings settings = defaults)
	{
		return guard.Due(dt) ? guard.Observe(sample, settings) : Finding::None;
	}

	void SettingsChecks()
	{
		CHECK(defaults.Valid());
		CHECK(defaults.Matches(defaults));
		auto settings = defaults;
		settings.mass = 120;
		settings.multiplier = 1.5f;
		CHECK(!settings.Matches(defaults));
		CHECK(!settings.UnexpectedMass(180));
		CHECK(!settings.UnexpectedMass(80));
		CHECK(settings.UnexpectedMass(1));
		for (const float bad : {-1.0f, 1e30f, std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::quiet_NaN()})
		{
			settings = defaults;
			settings.gravity = bad;
			CHECK(!settings.Valid());
			CHECK(!settings.Matches(settings));
			settings = defaults;
			settings.mass = bad;
			CHECK(!settings.Valid());
			settings = defaults;
			settings.livingMass = bad;
			CHECK(!settings.Valid());
			settings = defaults;
			settings.multiplier = bad;
			CHECK(!settings.Valid());
		}
	}

	void NormalMovement()
	{
		Guard guard;
		Sample sample = airborne;
		sample.airborneSeconds = 0;
		sample.mass = 5;
		sample.gravity = 0;
		for (int i = 0; i < 40; ++i)
		{
			sample.x += 2.0f;
			CHECK(Step(guard, sample) == Finding::None); // server-side overrides alone
		}
		guard.Reset();
		sample = airborne;
		for (int i = 0; i < 80; ++i)
		{
			sample.nearbySurface = i % 5 == 0;
			sample.verticalSpeed = i % 5 == 0 ? 8.0f : 3.0f;
			sample.z += sample.verticalSpeed * 0.25f;
			CHECK(Step(guard, sample) == Finding::None); // chained wall kicks
		}
		guard.Reset();
		sample = airborne;
		sample.verticalSpeed = 30;
		for (int i = 0; i < 30; ++i)
		{
			sample.verticalSpeed -= 9.81f * 0.25f;
			sample.z += sample.verticalSpeed * 0.25f;
			CHECK(Step(guard, sample) == Finding::None); // high launch, apex and fall
		}
		sample = airborne;
		sample.nearbySurface = true;
		sample.coreEmbedded = true;
		for (int i = 0; i < 40; ++i)
			CHECK(Step(guard, sample) == Finding::None); // stationary in geometry
		guard.Reset();
		for (int i = 0; i < 30; ++i)
		{
			sample.x += 100;
			CHECK(Step(guard, sample) == Finding::None); // scripted teleports
		}
		for (int i = 0; i < 20; ++i)
		{
			CHECK(Step(guard, airborne, 0.3f) == Finding::None);
			CHECK(Step(guard, airborne, 0.05f) == Finding::None);
		}
	}

	void SustainedMotion(Finding expected, Sample sample)
	{
		Guard guard;
		unsigned reports = 0;
		int previous = -10;
		for (int i = 0; i < 40; ++i)
		{
			sample.x += 0.25f;
			const auto result = Step(guard, sample);
			if (result == Finding::None)
				continue;
			CHECK(result == expected);
			CHECK(i >= 12 && i - previous >= 3);
			previous = i;
			++reports;
		}
		CHECK(reports >= 2);
		guard.Reset();
		for (int i = 0; i < 12; ++i)
			CHECK(Step(guard, sample) == Finding::None);
	}

	void StayWithoutEvidence(Guard& guard, Sample player, int ticks = 40)
	{
		for (int i = 0; i < ticks; ++i)
			CHECK(Step(guard, player) == Finding::None);
	}

	Sample WalkIntoWall(Guard& guard, float entryStep = 0.25f)
	{
		guard.Reset();
		Sample player = airborne;
		player.airborneSeconds = 0;
		for (int i = 0; i < 12; ++i)
		{
			player.x += 0.25f;
			CHECK(Step(guard, player) == Finding::None);
		}
		player.coreEmbedded = true;
		player.x += entryStep;
		CHECK(Step(guard, player) == Finding::None);
		return player;
	}

	void StationaryInsideWall()
	{
		Guard guard;
		Sample player = WalkIntoWall(guard);
		StayWithoutEvidence(guard, player, 23);
		CHECK(Step(guard, player) == Finding::InsideWall); // six seconds after entry
		StayWithoutEvidence(guard, player, 2);
		CHECK(Step(guard, player) == Finding::InsideWall);
		player.coreEmbedded = false;
		StayWithoutEvidence(guard, player);

		// A spawn in bad geometry, or a person already stuck there when the
		// game resumes checking, has no witnessed entry.
		guard.Reset();
		player.coreEmbedded = true;
		StayWithoutEvidence(guard, player);
		player = WalkIntoWall(guard);
		StayWithoutEvidence(guard, player, 23);
		guard.Reset(); // engine reported stuck, respawn or linked movement
		StayWithoutEvidence(guard, player);

		// Turning around, geometry appearing at rest, and corrections.
		for (const float step : {-0.25f, 0.0f, 0.01f, 5.0f, 100.0f})
		{
			player = WalkIntoWall(guard, step);
			StayWithoutEvidence(guard, player);
		}
		player = WalkIntoWall(guard);
		StayWithoutEvidence(guard, player, 23);
		CHECK(Step(guard, player, 0.3f) == Finding::None); // frame stall
		StayWithoutEvidence(guard, player);

		// Losing even one probe breaks continuity. An overlap without a
		// new approach must not inherit time from the previous entry.
		player = WalkIntoWall(guard);
		StayWithoutEvidence(guard, player, 23);
		player.coreEmbedded = false;
		CHECK(Step(guard, player) == Finding::None);
		player.x += 0.25f;
		player.coreEmbedded = true;
		StayWithoutEvidence(guard, player);
	}

	void Cloak()
	{
		CloakGuard cloak;
		for (int i = 0; i < 20; ++i)
			CHECK(!cloak.Tick(0.25f, true)); // depletion itself never reports
		CHECK(!cloak.Tick(0.25f, false));
		for (int i = 0; i < 10; ++i)
		{
			cloak.requested = true;
			CHECK(cloak.Tick(0.25f, true) == (i == 3 || i == 6 || i == 9));
		}
		cloak.requested = true;
		CHECK(!cloak.Tick(0.25f, false)); // regenerated energy
		CHECK(!cloak.Tick(0.25f, true));
	}
}

int main()
{
	SettingsChecks();
	NormalMovement();
	SustainedMotion(Finding::Flight, airborne);
	Sample wall = airborne;
	wall.nearbySurface = true;
	wall.coreEmbedded = true;
	SustainedMotion(Finding::InsideWall, wall);
	StationaryInsideWall();
	Sample weight = airborne;
	weight.mass = 1;
	SustainedMotion(Finding::Physics, weight);
	Sample gravity = airborne;
	gravity.gravity = 0;
	SustainedMotion(Finding::Physics, gravity);
	Cloak();
	std::printf("Passed %u movement and cloak checks.\n", checks);
}
