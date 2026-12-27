// Exercise the small-block allocator without loading CrySystem or a game DLL.
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>
#include <CryMemoryAllocator.h>
#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

// Same Windows primitive used by platform_impl.h in the game.
void* CryInterlockedCompareExchangePointer(void* volatile* dst, void* value, void* expected)
{
	return InterlockedCompareExchangePointer(dst, value, expected);
}

namespace
{
	constexpr int chunkSize = 64 * 1024;

	template<bool Locked>
	bool CheckHead()
	{
		using Lock = Node_Alloc_Lock<Locked, chunkSize>;
		Lock guard;
		_Node_alloc_obj first{}, second{};
		_Node_alloc_obj* volatile head = nullptr;
		__cas_new_head<_Node_alloc_obj, Locked, chunkSize>(&head, &first);
		__cas_new_head<_Node_alloc_obj, Locked, chunkSize>(&head, &second);
		if (head != &second || second._M_next != &first || first._M_next != nullptr)
			return false;

		if constexpr (sizeof(void*) > sizeof(long))
		{
			// Same low bits, different top half. Neither synthetic pointer is dereferenced.
			auto high = reinterpret_cast<_Node_alloc_obj*>(static_cast<std::uintptr_t>(0x100010000ULL));
			auto other = reinterpret_cast<_Node_alloc_obj*>(static_cast<std::uintptr_t>(0x200010000ULL));
			head = high;
			if (Lock::ATOMIC_CAS(&head, &first, other) || head != high)
				return false;
			if (!Lock::ATOMIC_CAS(&head, other, high) || head != other)
				return false;
		}
		return true;
	}
}

void TestNodeAllocator()
{
	if (!CheckHead<true>() || !CheckHead<false>())
	{
		std::fputs("Allocator pointer exchange failed.\n", stderr);
		std::exit(EXIT_FAILURE);
	}
	using Pool = node_alloc<eCryDefaultMalloc, true, chunkSize>;
	for (int round = 0; round < 2; ++round)
	{
		// Refill and pop one free list repeatedly, then unlink a returned chunk.
		unsigned char* blocks[73]{};
		for (int i = 0; i < 73; ++i)
		{
			blocks[i] = static_cast<unsigned char*>(Pool::allocate(48));
			if (!blocks[i])
				std::exit(EXIT_FAILURE);
			blocks[i][47] = static_cast<unsigned char>(i);
		}
		for (int i = 0; i < 73; ++i)
		{
			if (blocks[i][47] != i)
				std::exit(EXIT_FAILURE);
			Pool::deallocate(blocks[i], 48);
		}
		Pool::cleanup();
		if (Pool::get_heap_size() != 0)
		{
			std::fputs("Returned pool memory is still linked.\n", stderr);
			std::exit(EXIT_FAILURE);
		}
	}
}
