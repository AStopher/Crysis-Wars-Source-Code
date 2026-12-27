// Standalone C++20 test. No game data, network, or SDK binary is required.
#include "../../Mods/CrysisWarsMod/Code/RocketAuthority.h"

#include <cmath>
#include <cstdio>
#include <limits>

namespace
{
	using namespace cry::rockets;

	static_assert(IsBallistic(true, "rocket"));
	static_assert(IsBallistic(true, "RoCkEt"));
	static_assert(!IsBallistic(false, "rocket"));
	static_assert(!IsBallistic(true, nullptr));
	static_assert(!IsBallistic(true, "rock"));
	static_assert(!IsBallistic(true, "rocket2"));
	static_assert(!IsBallistic(true, "turret_rocket"));
	static_assert(!IsBallistic(true, "dumbaamissile"));
	static_assert(!IsBallistic(true, "a2ahomingmissile"));
	static_assert(!IsBallistic(true, "a2ghomingmissile"));
	static_assert(!IsBallistic(true, "homingmissile"));

	struct Vec
	{
		float x, y, z;
		bool operator==(const Vec&) const = default;
		Vec operator+(Vec b) const { return {x+b.x, y+b.y, z+b.z}; }
		Vec operator-(Vec b) const { return {x-b.x, y-b.y, z-b.z}; }
		Vec operator*(float s) const { return {x*s, y*s, z*s}; }
		float len2() const { return x*x + y*y + z*z; }
		Vec GetNormalized() const { return *this * (1.0f / std::sqrt(len2())); }
	};

	struct Mode
	{
		float spread = 1.75f;
		Vec scattered = {0.0f, 1.0f, 0.0f};
		Vec velocity = {0.0f, 2.0f, 0.0f};

		float GetSpread() const { return spread; }
		Vec ApplySpread(Vec aim, float degrees) const
		{
			return aim.x > 0.999f && degrees == spread ? scattered : Vec{};
		}
		Vec GetFiringVelocity(Vec direction) const { return direction == scattered ? velocity : Vec{}; }
	};

	struct Shot
	{
		Vec pos, dir, vel, hit;
		float extra;
		int predictionHandle;
	};
}

#define CHECK(condition) do { if (!(condition)) { std::printf("Failed line %d\n", __LINE__); return 1; } } while (0)

int main()
{
	const Vec actor{120.0f, 140.0f, 2.0f};
	const Vec muzzle{120.0f, 140.0f, 3.6f};
	const Vec aim{1.0f, 0.0f, 0.0f};
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float inf = std::numeric_limits<float>::infinity();
	struct Launcher
	{
		float rate = 14.0f, wait = 0;
		bool reloading = false, empty = false;
		bool CanFire(bool ammo) const { return !reloading && (!ammo || !empty) && wait <= 0.f; }
		float GetFireRate() const { return rate; }
	} launcher;
	launcher.wait = LaunchInterval(launcher);
	CHECK(launcher.wait > 4.28f && launcher.wait < 4.29f);
	CHECK(LaunchInterval(launcher) == 0.f);
	launcher.wait = 0;
	launcher.reloading = true;
	CHECK(LaunchInterval(launcher) == 0.f);
	launcher.reloading = false;
	launcher.empty = true;
	CHECK(LaunchInterval(launcher) == 0.f);
	launcher.empty = false;
	CHECK(LaunchInterval(launcher) > 0.f);
	launcher.rate = nan;
	CHECK(LaunchInterval(launcher) == 0.f);
	launcher.rate = 0;
	CHECK(LaunchInterval(launcher) == 0.f);
	const Mode mode;
	Shot shot{{-90, 50, 10}, {0, 0, 1}, {0, -300, 0}, {0, 0, 90}, 99.0f, 42};
	CHECK(MakeLaunch(actor, muzzle, aim, mode, shot));
	CHECK(shot.pos == muzzle);
	CHECK(shot.dir == mode.scattered);
	CHECK(shot.vel == mode.velocity);
	CHECK(shot.hit == muzzle + mode.scattered * 5.0f);
	CHECK(shot.extra == 1.0f && shot.predictionHandle == 0);

	CHECK(!MakeLaunch(actor, Vec{}, aim, mode, shot));
	CHECK(!MakeLaunch(actor, muzzle, Vec{}, mode, shot));
	CHECK(!MakeLaunch(actor, muzzle, aim * 2.0f, mode, shot));
	CHECK(!MakeLaunch(Vec{inf, 0, 0}, muzzle, aim, mode, shot));
	CHECK(!MakeLaunch(actor, Vec{120, nan, 3}, aim, mode, shot));
	CHECK(!MakeLaunch(actor, muzzle, Vec{1, 0, inf}, mode, shot));
	CHECK(!MakeLaunch(actor, muzzle, aim, Mode{nan}, shot));
	CHECK(!MakeLaunch(actor, muzzle, aim, Mode{-1.0f}, shot));
	CHECK(!MakeLaunch(actor, muzzle, aim, Mode{1.0f, Vec{}}, shot));
	CHECK(!MakeLaunch(actor, muzzle, aim, Mode{1.0f, aim, Vec{nan, 0, 0}}, shot));

	std::puts("Rocket ammo selection and authoritative launch checks passed.");
}
