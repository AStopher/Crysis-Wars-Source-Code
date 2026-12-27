// Build as a standalone C++20 console test. No engine, map or server needed.
#include "../../Mods/CrysisWarsMod/Code/HitValidation.h"
#include <limits>

using namespace fairplay::hits;

struct Point
{
	float x = 0, y = 0, z = 0;

	constexpr Point operator+(Point v) const { return {x + v.x, y + v.y, z + v.z}; }
	constexpr Point operator-(Point v) const { return {x - v.x, y - v.y, z - v.z}; }
	constexpr bool operator==(const Point&) const = default;
};

struct Hit
{
	unsigned shooterId = 17, targetId = 24, weaponId = 75;
	int fmId = 0, type = 1, material = -1, partId = -1;
	float damage = 23, radius = 0;
	Point pos{120, 20, 4}, dir{1, 0, 0}, normal{-1, 0, 0};
};

static_assert(ValidHit(Hit{}));
static_assert(ValidHit(Hit{.fmId = 7, .type = 63, .material = 255, .partId = 255, .damage = 8191, .radius = 127}));
static_assert(!ValidHit(Hit{.fmId = -2}));
static_assert(!ValidHit(Hit{.type = 64}));
static_assert(!ValidHit(Hit{.partId = 256}));
static_assert(!ValidHit(Hit{.radius = -1}));
static_assert(!ValidHit(Hit{.damage = std::numeric_limits<float>::infinity()}));
static_assert(!ValidHit(Hit{.pos = {0, std::numeric_limits<float>::quiet_NaN(), 0}}));
static_assert(!ValidHit(Hit{.normal = {0, 0, 1.5f}}));
static_assert(ValidSimpleHit(0, 0) && ValidSimpleHit(1, 1) && ValidSimpleHit(0xe, .15f));
static_assert(!ValidSimpleHit(2, 0) && !ValidSimpleHit(0xe, -1));
static_assert(!ValidSimpleHit(1, std::numeric_limits<float>::quiet_NaN()));

constexpr Hit self{17, 17, 17, -1, 0};
static_assert(SelfHit(self, 17, 0) && SelfHit(self, 6, 17));
static_assert(!SelfHit(self, 6, 0) && !SelfHit(Hit{17, 24, 17, -1, 0}, 17, 0));

static_assert(SolidCover(7, 7, false, 50, 100, 2));
static_assert(!SolidCover(8, 7, false, 50, 100, 2));
static_assert(!SolidCover(0, 7, true, 50, 100, 2));
static_assert(!SolidCover(0, 7, false, 1, 100, 2));
static_assert(!SolidCover(0, 7, false, 98, 100, 2));

int main()
{
	// A single open route makes the shot inconclusive. Verify that the
	// samples differ and the first clear path ends the query immediately.
	constexpr Point starts[] = {{0, 0, 1}, {0, 0, 2}, {0, 1, 2}, {0, -1, 2}, {0, 0, 3}};
	constexpr Point ends[] = {{30, 0, 1}, {30, 0, 2}, {30, 1, 2}, {30, -1, 2}, {30, 0, 3}};
	for (int open = 0; open <= 5; ++open)
	{
		int calls = 0;
		bool correct = true;
		bool blocked = AllBlocked(starts[0], starts[1], ends[0], ends[1], Point{0, 1, 0}, Point{0, 0, 1},
			[&](Point from, Point to) {
				if (calls >= 5 || from != starts[calls] || to != ends[calls]) correct = false;
				return calls++ != open;
			});
		if (!correct || blocked != (open == 5) || calls != (open < 5 ? open + 1 : 5)) return 1;
	}
	volatile float invalid = std::numeric_limits<float>::quiet_NaN();
	return ValidHit(Hit{.damage = invalid}) ? 2 : 0;
}
