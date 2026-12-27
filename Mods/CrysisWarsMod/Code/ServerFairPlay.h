#pragma once

#include <array>
#include <cstdint>

struct IActor;
struct IGameFramework;

namespace fairplay
{
enum class Violation : unsigned char
{
    BlockedShot, InvalidHit, Flight, InsideWall, Physics, Cloak, InvalidWeapon, InvalidRequest, Count
};

// Separate evidence by cause. Burst traffic in one simulation step counts once.
// A stale observation cannot combine with a later incident.
struct Evidence
{
    std::int64_t first = 0, last = 0;
    unsigned count = 0;

    bool Observe(std::int64_t ms)
    {
        if (!count || ms < last || ms - first > 30000)
        {
            first = last = ms;
            count = 1;
            return false;
        }
        if (ms - last < 500) return false;
        last = ms;
        return ++count >= 4;
    }
};

bool Enabled();
void Report(IActor& actor, Violation kind);
void Forget(int channel);
void Reset();
void Update(IGameFramework& framework);
}
