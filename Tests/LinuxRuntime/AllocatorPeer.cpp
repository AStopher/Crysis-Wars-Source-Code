// Separate consumer of the same runtime; the test allocates and frees across DSOs.
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>

extern "C" void* PeerAllocate(size_t size, size_t& allocated)
{
    return CryMalloc(size, allocated);
}

extern "C" size_t PeerRelease(void* p)
{
    return CryFree(p);
}
