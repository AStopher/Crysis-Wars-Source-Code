#include "../../Mods/CrysisWarsMod/Code/ServerFairPlay.h"
#include "../../Mods/CrysisWarsMod/Code/ServerRequestLimits.h"
#include <cstdio>
#include <limits>
#include <string>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Failed at %d\n", __LINE__); return 1; } } while (false)

int main()
{
    using namespace fairplay::limits;
    static_assert(Fits(0, 65535) && !Fits(0, 65536));
    static_assert(Fits(65532, 3) && !Fits(65532, 4));
    static_assert(!Fits(std::numeric_limits<std::size_t>::max(), 2));
    static_assert(!Fits(3, std::numeric_limits<std::size_t>::max()));
    static_assert(!Plain("", 10) && Plain("normal", 6) && !Plain("normal", 5));
    static_assert(!Plain(std::string_view("ab\0cd", 5), 5) && !Plain("ab\n", 8));
    static_assert(ValidTextCount(4) && !ValidTextCount(5) && !ValidTextCount(7));
    static_assert(ValidRadio(19,20) && !ValidRadio(-1,20) && !ValidRadio(20,20));
    CHECK(Plain(std::string(MaxChat, 'x'), MaxChat));
    CHECK(!Plain(std::string(MaxChat + 1, 'x'), MaxChat));
    CHECK(!Plain(std::string(65536, 'x'), 100000));
    fairplay::Evidence a, b;
    CHECK(!a.Observe(0));
    for (int t = 0; t < 500; ++t) CHECK(!a.Observe(t));
    CHECK(!a.Observe(500) && !a.Observe(1000));
    CHECK(!b.Observe(1500));
    CHECK(a.Observe(1500));
    CHECK(!a.Observe(30001) && a.count == 1);
    CHECK(!a.Observe(10) && a.count == 1);
    CHECK(!a.Observe(510) && !a.Observe(1010) && a.Observe(30010));
    std::puts("Passed message limits, burst, expiry and distinct evidence checks.");
}
