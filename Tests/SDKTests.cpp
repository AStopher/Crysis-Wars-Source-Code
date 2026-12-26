// Exercise the headers without loading the retail engine or a mod DLL.
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>
#include <Cry_Math.h>
#include <ISystem.h>
#include <IInput.h>
#include <IGameplayRecorder.h>
#include <CryArray.h>
#include <StlUtils.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <type_traits>

static_assert(__cplusplus >= 202002L);
static_assert(sizeof(DynArray16<int>) == sizeof(void*));
static_assert(std::is_standard_layout_v<GameplayEvent>);
static_assert(sizeof(GameplayEvent) == (sizeof(void*) == 8 ? 32 : 16));
static_assert(offsetof(GameplayEvent, extra) == 3 * sizeof(void*));

#if defined(_DEBUG) && defined(USE_CRY_ASSERT)
// Replace the game's interactive assertion dialog with a failing exit code.
void CryAssertTrace(const char*, ...) {}
bool CryAssert(const char* condition, const char* file, unsigned int line, bool*)
{
	std::fprintf(stderr, "%s(%u): SDK assertion failed: %s\n", file, line, condition);
	std::exit(EXIT_FAILURE);
}
void CryDebugBreak()
{
	std::exit(EXIT_FAILURE);
}
#endif

namespace
{
	void Check(bool passed, const char* expression, int line)
	{
		if (!passed)
		{
			std::fprintf(stderr, "SDK check failed at line %d: %s\n", line, expression);
			std::exit(EXIT_FAILURE);
		}
	}

#define CHECK(expression) Check(static_cast<bool>(expression), #expression, __LINE__)

	void TestArrays()
	{
		struct alignas(16) Entry { int value; };
		DynArray16<Entry> entries;
		CHECK(entries.empty());
		entries.resize(2, Entry{17});
		CHECK(reinterpret_cast<std::uintptr_t>(entries.begin()) % 16 == 0);
		entries[1].value = 25;
		entries.reserve(13);
		entries.resize(17, Entry{45});
		CHECK(reinterpret_cast<std::uintptr_t>(entries.begin()) % 16 == 0);
		CHECK(entries[0].value == 17 && entries[1].value == 25 && entries.back().value == 45);
		entries.resize(1);
		CHECK(entries.size() == 1 && entries.front().value == 17);
		entries.push_back(Entry{31});
		CHECK(entries.size() == 2 && entries.back().value == 31);
		try
		{
			entries.resize(-1);
			CHECK(false);
		}
		catch (const std::bad_array_new_length&)
		{
			CHECK(entries.size() == 2);
		}
		entries.clear();
		CHECK(entries.capacity() == 0);

		auto* block = static_cast<unsigned char*>(FModuleAlloc16::Alloc(nullptr, 0, 128));
		for (unsigned char i = 0; i < 128; ++i)
			block[i] = i;
		block = static_cast<unsigned char*>(FModuleAlloc16::Alloc(block, 128, 16));
		for (int i = 0; i < 16; ++i)
			CHECK(block[i] == i);
		CHECK(FModuleAlloc16::Alloc(block, 16, 0) == nullptr);
	}

	void TestKeys()
	{
		const char key[] = "Test";
		const char copy[] = "Test";
		const char* lower = "test";
		using OldAllocator = std::allocator<std::pair<const char*, int>>;
		stl::hash_map<const char*, int, stl::hash_strcmp<const char*>, OldAllocator> sensitive;
		sensitive[key] = 1;
		CHECK(sensitive.at(copy) == 1 && !sensitive.contains(lower));
		stl::hash_map<const char*, int, stl::hash_stricmp<const char*>> folded;
		folded[key] = 1;
		folded[lower] = 2;
		CHECK(folded.size() == 1 && folded.at(copy) == 2);

		const TKeyName input(key);
		CHECK(input == lower && lower == input && "TEST" == input);
		CHECK("other" != input && input != "other");
		CHECK("Able" < input && input > "Able" && "Zulu" > input && input < "Zulu");
	}

	void TestByteOrder()
	{
		unsigned char data[] = {0, 0x80, 0xff};
		auto* cursor = data;
		int remaining = sizeof(data);
		const auto* bytes = StepData<char>(cursor, &remaining, 2);
		CHECK(bytes[0] == 0 && static_cast<unsigned char>(bytes[1]) == 0x80);
		CHECK(cursor == data + 2 && remaining == 1);
		CHECK(SwapEndianValue(*cursor) == 0xff);
	}

	void TestEventData()
	{
		for (const uint32 id : {0u, 1u, 0x80000000u, 0xffffffffu})
		{
			const GameplayEvent event(eGE_ItemDropped, nullptr, 0, GameplayEvent::EntityIdExtra(id));
			CHECK(event.GetExtraEntityId() == id);
		}
		int value = 1;
		const GameplayEvent pointerEvent(eGE_ItemDropped, nullptr, 0, &value);
		CHECK(pointerEvent.extra == &value);
	}
}

int main()
{
	TestArrays();
	TestKeys();
	TestByteOrder();
	TestEventData();
	std::puts("SDK checks passed.");
}
