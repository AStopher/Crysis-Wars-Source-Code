// These entry points belong to one shared runtime for the entire Linux process.
// Keep libc allocation separate from the game module's malloc/new redirections.
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace
{
    // The original Linux allocator kept its payload size immediately before the
    // user block. Use a native-size prefix and preserve malloc's x64 alignment.
    struct alignas(std::max_align_t) Allocation
    {
        std::size_t requested;
    };

    Allocation* Header(void* block)
    {
        return static_cast<Allocation*>(block) - 1;
    }

    std::size_t Charge(const Allocation* header)
    {
        return sizeof(Allocation) + header->requested;
    }
}

#pragma GCC visibility push(default)
extern "C"
{
    void* CryMalloc(std::size_t size, std::size_t& allocated)
    {
        allocated = 0;
        if (size > std::numeric_limits<std::size_t>::max() - sizeof(Allocation))
            return nullptr;

        auto* header = static_cast<Allocation*>(std::malloc(sizeof(Allocation) + size));
        if (!header)
            return nullptr;

        header->requested = size;
        allocated = Charge(header);
        return header + 1;
    }

    std::size_t CryGetMemSize(void* block, std::size_t)
    {
        return block ? Charge(Header(block)) : 0;
    }

    std::size_t CryFree(void* block)
    {
        if (!block)
            return 0;

        auto* header = Header(block);
        const std::size_t allocated = Charge(header);
        std::free(header);
        return allocated;
    }

    void* CryRealloc(void* block, std::size_t size, std::size_t& allocated)
    {
        void* replacement = CryMalloc(size, allocated);
        if (replacement && block)
        {
            const std::size_t previous = Header(block)->requested;
            std::memcpy(replacement, block, previous < size ? previous : size);
            CryFree(block);
        }
        return replacement;
    }

    void* CrySystemCrtMalloc(std::size_t size)
    {
        return std::malloc(size);
    }

    void CrySystemCrtFree(void* block)
    {
        std::free(block);
    }

    std::size_t CrySystemCrtSize(void*)
    {
        // The original Linux CRT family does not expose allocation sizes.
        return 0;
    }
}
#pragma GCC visibility pop
