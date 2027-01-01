#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <pthread.h>
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>

extern "C" void* PeerAllocate(size_t size, size_t& allocated);
extern "C" size_t PeerRelease(void* p);

namespace
{
    void Check(bool pass, int line)
    {
        if (!pass)
        {
            std::fprintf(stderr, "allocator check failed on line %d\n", line);
            std::abort();
        }
    }
#define CHECK(expr) Check((expr), __LINE__)

    void Exercise()
    {
        for (const size_t size : {0u, 1u, 7u, 16u, 508u, 512u, 513u, 65536u})
        {
            size_t original = 0;
            void* block = PeerAllocate(size, original);
            CHECK(block && reinterpret_cast<uintptr_t>(block) % alignof(std::max_align_t) == 0);
            CHECK(original > size && CryGetMemSize(block, 0) == original);
            CHECK(CryGetMemSize(block, size + 123) == original);
            std::memset(block, 0x5a, size);

            size_t grown = 0;
            void* larger = CryRealloc(block, size + 100, grown);
            CHECK(larger && grown == original + 100);
            for (size_t i = 0; i < size; ++i)
                CHECK(static_cast<unsigned char*>(larger)[i] == 0x5a);

            size_t shrunk = 0;
            void* smaller = CryRealloc(larger, size / 2, shrunk);
            CHECK(smaller && shrunk == original - (size - size / 2));
            for (size_t i = 0; i < size / 2; ++i)
                CHECK(static_cast<unsigned char*>(smaller)[i] == 0x5a);
            CHECK(PeerRelease(smaller) == shrunk);
        }
    }

    void* RunWorker(void*)
    {
        for (int i = 0; i < 64; ++i)
            Exercise();
        return nullptr;
    }
}

int main()
{
    CHECK(CryFree(nullptr) == 0 && CryGetMemSize(nullptr, 123) == 0);
    size_t allocated = 0;
    void* block = CryRealloc(nullptr, 32, allocated);
    CHECK(block && allocated > 32);
    const size_t charged = allocated;
    std::memset(block, 0x45, 32);

    const size_t impossible = std::numeric_limits<size_t>::max();
    CHECK(!CryMalloc(impossible, allocated) && allocated == 0);
    CHECK(!CryRealloc(block, impossible, allocated) && allocated == 0);
    CHECK(CryGetMemSize(block, 0) == charged);
    for (size_t i = 0; i < 32; ++i)
        CHECK(static_cast<unsigned char*>(block)[i] == 0x45);

    void* empty = CryRealloc(block, 0, allocated);
    CHECK(empty && allocated == charged - 32 && PeerRelease(empty) == allocated);

    void* crt = CrySystemCrtMalloc(257);
    CHECK(crt && CrySystemCrtSize(crt) == 0 && CrySystemCrtSize(nullptr) == 0);
    std::memset(crt, 0xce, 257);
    CrySystemCrtFree(crt);
    CrySystemCrtFree(nullptr);

    pthread_t workers[4];
    for (auto& worker : workers)
        CHECK(pthread_create(&worker, nullptr, &RunWorker, nullptr) == 0);
    for (auto& worker : workers)
        CHECK(pthread_join(worker, nullptr) == 0);
    std::puts("PASS: Linux allocator ABI, sizes, alignment, failure preservation, CRT and cross-DSO threads");
}
