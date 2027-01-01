// Exercise the headers without loading the retail engine or a mod DLL.
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>
#include <Cry_Math.h>
#include <ISystem.h>
#include <IInput.h>
#include <IScriptSystem.h>
#include <IFlashPlayer.h>
#include <IGameplayRecorder.h>
#include <CryArray.h>
#include <StlUtils.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <type_traits>
#include <string_view>
#include <string>
#include "../Code/Launcher/LauncherOptions.h"
#include <ServerMod.h>
#include <ServerMaps.h>
#include "../Mods/CrysisWarsMod/Code/CoreStartup.h"
#include "../Mods/CrysisWarsMod/Code/DesktopWindow.h"
#include "../Mods/CrysisWarsMod/Code/BorderlessWindow.h"
#include "../Mods/CrysisWarsMod/Code/WindowGeometry.h"
#include "../Mods/CrysisWarsMod/Code/Menus/DisplayFormats.h"
#include "../Mods/CrysisWarsMod/Code/Menus/LoadingAnimation.h"
#include "../Mods/CrysisWarsMod/Code/Menus/MapDescription.h"
#include "../Mods/CrysisWarsMod/Code/Menus/ServerListOrder.h"
#include "../Mods/CrysisWarsMod/Code/ServerSlots.h"
#include "../Mods/CrysisWarsMod/Code/SpawnProtection.h"

static_assert(__cplusplus >= 202002L);
static_assert(std::is_standard_layout_v<SSystemInitParams>);
static_assert(offsetof(SSystemInitParams, szSystemCmdLine) == 7 * sizeof(void*));
static_assert(offsetof(SSystemInitParams, bDedicatedServer) == 7 * sizeof(void*) + 2307);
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

	struct SlotVariable final : ICVar
	{
		int value = 0;
		int writes = 0;
		ConsoleVarFunc callback = nullptr;

		int GetIVal() const override { return value; }
		int GetRealIVal() const override { return value; }
		void Set(int v) override
		{
			CHECK(++writes <= 2);
			value = v;
			if (callback)
				callback(this);
		}
		void SetOnChangeCallback(ConsoleVarFunc f) override { callback = f; }
		void Release() override { std::abort(); }
		float GetFVal() const override { std::abort(); }
		const char* GetString() override { std::abort(); }
		void Set(const char*) override { std::abort(); }
		void Set(float) override { std::abort(); }
		void ForceSet(const char*) override { std::abort(); }
		void ClearFlags(int) override { std::abort(); }
		int GetFlags() override { std::abort(); }
		int SetFlags(int) override { std::abort(); }
		int GetType() override { std::abort(); }
		const char* GetName() const override { return "sv_maxplayers"; }
		const char* GetHelp() override { std::abort(); }
		void GetMemoryUsage(ICrySizer*) override { std::abort(); }
	};

	void TestServerSlots()
	{
		using namespace cry::slots;
		CHECK(!Install(nullptr));
		constexpr int values[] = {INT_MIN, -1, 0, 1, 2, 3, 16, 32, 33, 64, 99, 100, 128, 255, 256, 65535, INT_MAX};
		for (const int start : values)
		{
			SlotVariable slot;
			slot.value = start;
			auto* installed = Install(&slot);
			CHECK(installed == &slot && slot.callback);
			CHECK(slot.value == (start < 2 ? 2 : start));
			CHECK(slot.writes == (start < 2 ? 1 : 0));
			for (const int next : values)
			{
				slot.writes = 0;
				slot.Set(next);
				CHECK(slot.value == (next < 2 ? 2 : next));
				CHECK(slot.writes == (next < 2 ? 2 : 1));
			}
			Detach(installed, &slot);
			CHECK(!slot.callback && !installed);
		}

		SlotVariable first;
		SlotVariable replacement;
		replacement.callback = [](ICVar*) {};
		auto* installed = Install(&first);
		Detach(installed, &replacement);
		CHECK(!installed && replacement.callback);

		CHECK(ParseHostCapacity("1024", 32) == 1024 && ParseHostCapacity("65535", 32) == 65535);
		for (auto invalid : {"", "1", "-1", "2x", "65536", "123456789012345"})
			CHECK(ParseHostCapacity(invalid, 32) == 32);
		SlotVariable minimum;
		minimum.SetOnChangeCallback(BoundQuickMinimum);
		minimum.Set(-1);
		CHECK(minimum.value == 0);
		minimum.writes = 0;
		minimum.Set(999);
		CHECK(minimum.value == 999);
		minimum.writes = 0;
		minimum.Set(INT_MAX);
		CHECK(minimum.value == 65535);

		CHECK(HasRoom(0, 2) && HasRoom(100, 128));
		CHECK(!HasRoom(0, 0) && !HasRoom(64, 64) && !HasRoom(65, 64));
		CHECK(!HasRoom(-1, 64));
		char counts[32]{};
		FormatCounts(counts, 1, 9);
		CHECK(std::string_view(counts) == " 1 / 9 ");
		FormatCounts(counts, 99, 99);
		CHECK(std::string_view(counts) == "99 / 99");
		FormatCounts(counts, 0, 100);
		CHECK(std::string_view(counts) == "0/100");
		FormatCounts(counts, 100, 128);
		CHECK(std::string_view(counts) == "100/128");
		FormatCounts(counts, 999, 999);
		CHECK(std::string_view(counts) == "999/999");
		FormatCounts(counts, 100, 99);
		CHECK(std::string_view(counts) == "100/99");
		FormatCounts(counts, INT_MAX, INT_MAX);
		CHECK(std::string_view(counts) == "2147483647/2147483647");
	}

	struct TestChannel
	{
		int profile;
		int GetProfileId() const { return profile; }
	};

	struct TestFramework
	{
		TestChannel channel;
		TestChannel* GetNetChannel(int id) { return id == 17 ? &channel : nullptr; }
	};

	struct LegacyMod
	{
		static inline int stage = 0;
		static inline int players = 0;
		void Initialize() { CHECK(stage++ == 0); }

		struct Player
		{
			Player() { ++players; }
			~Player() { --players; }
			void OnConnect(int id) { CHECK(id == 17 && stage++ == 1); }
			void OnJoin(int id) { CHECK(id == 17 && stage++ == 2); }
			void OnDisconnect(int id) { CHECK(id == 17 && stage++ == 3); }
		};
	};

	void TestServerMod()
	{
		using namespace cry::server;
		TestFramework game{{16777216}};
		const Client first = ReadClient(game, 17);
		++game.channel.profile;
		const Client second = ReadClient(game, 17);
		CHECK(first.channelId == 17 && first.profileId == 16777216);
		CHECK(std::string_view(first.ProfileText()) == "16777216");
		CHECK(std::string_view(second.ProfileText()) == "16777217");
		CHECK(std::string_view(Client(17, INT_MAX).ProfileText()) == "2147483647");
		CHECK(std::string_view(Client(17, -1).ProfileText()).empty());
		const Client missing = ReadClient(game, 23);
		CHECK(missing.channelId == 23 && missing.profileId == 0 && !*missing.ProfileText());

		CHECK(ReadClient(game, 65536 + 17).profileId == 0);
		ScriptAnyValue scriptValue(second.ProfileText());
		const char* scriptText = nullptr;
		CHECK(scriptValue.CopyTo(scriptText) && std::string_view(scriptText) == "16777217");
		const SFlashVarValue flashValue(second.ProfileText());
		CHECK(std::string_view(flashValue.GetConstStrPtr()) == "16777217");

		const int profiles[] = {first.profileId, second.profileId, 0, INT_MAX, first.profileId};
		const auto lookup = [&](int i) { return profiles[i]; };
		CHECK(FindProfile("16777216", 4, lookup) == 0);
		CHECK(FindProfile("16777217", 4, lookup) == 1);
		CHECK(FindProfile("2147483647", 4, lookup) == 3);
		CHECK(FindProfile("16777216", 5, lookup) == -1);
		for (const auto* invalid : {"", "0", "1", "016777216", "-1", "16777216x", "1e8", "2147483648"})
			CHECK(FindProfile(invalid, 4, lookup) == -1);

		static_assert(ServerMod<LegacyPlayerAdapter<LegacyMod>>);
		LegacyPlayerAdapter<LegacyMod> adapter;
		adapter.Initialize();
		adapter.OnConnect(first, false);
		CHECK(LegacyMod::players == 0);
		adapter.OnJoin(first, true);
		adapter.OnDisconnect(first, false);
		CHECK(LegacyMod::stage == 4 && LegacyMod::players == 0);
	}

	struct TestLevel
	{
		const char* name;
		const char* mode;
		const char* GetName() const { return name; }
		bool SupportsGameType(const char* rule) const { return std::string_view(mode) == rule; }
	};

	struct TestLevels
	{
		TestLevel catalogue[2] = {
			{"Game\\Levels\\Multiplayer\\PS\\Island", "PowerStruggle"},
			{"multiplayer/ia/arena", "InstantAction"}
		};
		int GetLevelCount() const { return 2; }
		TestLevel* GetLevelInfo(int index)
		{
			CHECK(index >= 0 && index < GetLevelCount());
			return &catalogue[index];
		}
		TestLevel* GetLevelInfo(const char* name)
		{
			return std::string_view(name) == catalogue[1].name ? &catalogue[1] : nullptr;
		}
	};

	void TestMaps()
	{
		using namespace cry::maps;
		TestLevels levels;
		CHECK(CanRunServerSetup(true, false, true));
		CHECK(CanRunServerSetup(true, true, false));
		CHECK(!CanRunServerSetup(false, true, false));
		CHECK(!CanRunServerSetup(false, true, true));
		CHECK(!CanRunServerSetup(true, false, false));
		CHECK(AllowsChange(false, "sys_crashtest"));
		CHECK(!AllowsChange(true, "SYS_CrashTest"));
		CHECK(AllowsChange(true, "sv_maxplayers") && AllowsChange(true, nullptr));
		CHECK(ByIndex(&levels, 1) == "multiplayer/ps/island");
		CHECK(ByIndex(&levels, 2) == "multiplayer/ia/arena");
		CHECK(ByIndex(&levels, 0).empty() && ByIndex(&levels, 3).empty());
		CHECK(ByIndex<TestLevels>(nullptr, 1).empty());
		CHECK(Supports(&levels, "Levels/Multiplayer/ps/island/", "PowerStruggle"));
		CHECK(!Supports(&levels, "multiplayer/ia/island", "PowerStruggle"));
		CHECK(!Supports(&levels, "multiplayer/ps/island", "InstantAction"));
		CHECK(Supports(&levels, "MULTIPLAYER\\IA\\Arena", "InstantAction"));
		CHECK(!Supports(&levels, "multiplayer/ia/arena", "TeamInstantAction"));
		CHECK(!Supports(&levels, nullptr, "InstantAction"));
		CHECK(!Supports(&levels, "multiplayer/ia/arena", nullptr));
		for (const char* bad : {"", "../island", "a//b", "a/./b", "a/../b", "/root", "c:/levels/test"})
			CHECK(LevelKey(bad).empty());
	}


	struct StartupFramework
	{
		int fail;
		std::string order;

		bool Init(int& marker) { order += 'F'; return marker == 123 && fail != 1; }
		bool CompleteInit() { order += 'C'; return fail != 4; }
		void Shutdown() { order += 'f'; }
	};

	struct StartupGame
	{
		StartupFramework* framework = nullptr;

		bool Init(StartupFramework* owner)
		{
			framework = owner;
			owner->order += 'G';
			return owner->fail != 3;
		}

		bool CompleteInit()
		{
			framework->order += 'D';
			return framework->fail != 5;
		}

		int Update(bool focus, unsigned int flags)
		{
			framework->order += 'U';
			return focus && flags == 42;
		}

		void Shutdown() { framework->order += 'g'; }
	};

	void TestSpawnProtection()
	{
		using cry::spawn::ProtectionSeconds;
		CHECK(ProtectionSeconds("PowerStruggle", 2, true) == 1);
		CHECK(ProtectionSeconds("PowerStruggle", 5, false) == 5);
		CHECK(ProtectionSeconds("InstantAction", 5, false) == 2);
		CHECK(ProtectionSeconds("TeamInstantAction", 5, false) == 2);
		CHECK(ProtectionSeconds("CustomSSM", 5, true) == 5);
		for (const auto* mode : { "InstantAction", "TeamInstantAction", "PowerStruggle", "CustomSSM" })
			CHECK(ProtectionSeconds(mode, 0, true) == 0);
	}

	void TestMapDescription()
	{
		for (const auto& [source, expected] : std::initializer_list<std::pair<std::wstring_view, std::wstring_view>>{
			{L"Location: Pier. War zone size: large (16 to 32 soldiers)  \nHold the dock.", L"Location: Pier.\nHold the dock."},
			{L"Location: Hill. Battlefield size: small ( 8 to 16 soldiers) Same line.", L"Location: Hill. Same line."},
			{L"War zone size: large (20-100 players)\r\nMap credits", L"Map credits"},
			{L"Credits\\nWar zone size: small (12 to 20 soldiers)", L"Credits"},
			{L"Dock. Taille du champ de bataille\u00a0: petite (de 8 \u00e0 16\u00a0soldats)\nBriefing.", L"Dock.\nBriefing."},
			{L"Port. Tama\u00f1o de zona de guerra: grande (de 16 a 32 soldados) Texto.", L"Port. Texto."},
			{L"Map by Alice", L"Map by Alice"},
			{L"The war zone size: variable (8 to 16 soldiers) is discussed below.", L"The war zone size: variable (8 to 16 soldiers) is discussed below."},
			{L"Battlefield size: 4 km (12 landmarks)", L"Battlefield size: 4 km (12 landmarks)"}
		})
		{
			std::wstring actual(source);
			CHECK(cry::loading::RemoveMapCapacity(actual) == (source != expected));
			CHECK(actual == expected);
		}
	}

	void TestLoadingAnimation()
	{
		using namespace cry::loading;
		using namespace std::chrono_literals;
		MovieClock clock;
		const auto start = MovieClock::Clock::time_point{} + 2h;
		clock.Reset(start);
		auto frame = clock.Sample(start);
		CHECK(frame.delta == 0 && frame.circle == 1 && frame.dots == 1);
		frame = clock.Sample(start + 33333us);
		CHECK(frame.circle == 1 && frame.dots == 1);
		frame = clock.Sample(start + 33334us);
		CHECK(frame.circle == 2 && frame.dots == 2);
		// Equal percentage notifications, bursts and long gaps must not change the speed.
		frame = clock.Sample(start + 800ms);
		CHECK(frame.circle == 25 && frame.dots == 1 && frame.delta == 0.1f);
		frame = clock.Sample(start + 800ms);
		CHECK(frame.circle == 25 && frame.dots == 1 && frame.delta == 0);
		frame = clock.Sample(start + 790ms);
		CHECK(frame.circle == 25 && frame.dots == 1 && frame.delta == 0);
		frame = clock.Sample(start + 2s);
		CHECK(frame.circle == 1 && frame.dots == 13);
		frame = clock.Sample(start + 4250ms);
		CHECK(frame.circle == 8 && frame.dots == 8 && frame.delta == 0.1f);

		MovieClock sparse;
		sparse.Reset(start);
		const auto single = sparse.Sample(start + 4250ms);
		CHECK(single.circle == frame.circle && single.dots == frame.dots);
		clock.Reset(start + 5s);
		frame = clock.Sample(start + 5s);
		CHECK(frame.delta == 0 && frame.circle == 1 && frame.dots == 1);

		CHECK(Percentage(-1, 100) == 0);
		CHECK(Percentage(25, 0) == 0);
		CHECK(Percentage(25, -1) == 0);
		CHECK(Percentage(50, 200) == 25);
		CHECK(Percentage(865, 865) == 100);
		CHECK(Percentage(1514, 865) == 100);
	}

	void TestBorderlessWindow()
	{
		using namespace cry::desktop;
		BorderlessWindow state{};
		char dx9[160] = "WarsLauncher.exe -dx9 -mod \"test -dx10 mod\" +r_Fullscreen 1";
		CHECK(state.Prepare(dx9));
		CHECK(std::string_view(dx9) == "WarsLauncher.exe -dx9 -mod \"test -dx10 mod\" +r_Fullscreen 0 -windowed +r_Fullscreen 0");
		state.Load(false);
		CHECK(state.fullscreen);
		char defaultRenderer[128] = "Crysis.exe +r_Fullscreen 1";
		CHECK(state.Prepare(defaultRenderer) && std::string_view(defaultRenderer).ends_with("-windowed +r_Fullscreen 0"));
		state.Load(false);
		CHECK(state.fullscreen);
		CHECK(!state.Handles("r_Fullscreen"));
		char tooLong[] = "WarsLauncher.exe -dx10 +r_Fullscreen 1";
		CHECK(!state.Prepare(tooLong) && std::string_view(tooLong).ends_with(" 1"));
		char saved[128] = "WarsLauncher.exe -dx10";
		CHECK(state.Prepare(saved));
		CHECK(std::string_view(saved) == "WarsLauncher.exe -dx10 -windowed +r_Fullscreen 0");
		state.enabled = true;
		CHECK(state.Handles("R_FULLSCREEN") && !state.Handles("r_Width"));
		state.Load(true);
		CHECK(state.fullscreen && std::string_view(state.Value()) == "1");
		state.Load(false);
		CHECK(!state.fullscreen && std::string_view(state.Value()) == "0");

		char explicitOn[192] = "Crysis.exe -DX10 -windowed -mod \"my mod\" +r_Fullscreen 0 \"+R_FULLSCREEN\"\t \"1\"";
		CHECK(state.Prepare(explicitOn));
		CHECK(std::string_view(explicitOn) ==
			"Crysis.exe -DX10 -windowed -mod \"my mod\" +r_Fullscreen 0 \"+R_FULLSCREEN\"\t \"0\" +r_Fullscreen 0");
		state.Load(false);
		CHECK(state.fullscreen);
		char explicitOff[192] = "Crysis.exe -dx10 +r_Fullscreen=1 +r_Fullscreen 0";
		CHECK(state.Prepare(explicitOff) && std::string_view(explicitOff).find("=1") == std::string_view::npos);
		state.Load(true);
		CHECK(!state.fullscreen);
		char windowed[128] = "Crysis.exe -dx10 -windowed";
		CHECK(state.Prepare(windowed));
		state.Load(true);
		CHECK(!state.fullscreen);

		const DisplayMode normal{1024, 768, false}, native{1920, 1080, true};
		const DisplayMode borderless{1024, 768, true};
		state.fullscreen = true;
		CHECK(state.Requested(normal, normal, false, {}) == borderless);
		CHECK(!state.NeedsDeviceChange(normal, borderless));
		CHECK(state.NeedsDeviceChange(normal, native));
		state.fullscreen = false;
		CHECK(state.Requested(borderless, borderless, false, {}) == normal);
		CHECK(!state.NeedsDeviceChange(borderless, normal));
		const BorderlessWindow::CursorScale stretched{1024, 768, 1536, 864};
		int cx = 1080, cy = 378;
		stretched.ToRender(cx, cy);
		CHECK(cx == 720 && cy == 336);
		float rx = static_cast<float>(cx), ry = static_cast<float>(cy);
		stretched.ToClient(rx, ry);
		CHECK(rx == 1080.0f && ry == 378.0f);
		cx = -1; cy = -1;
		stretched.ToRender(cx, cy);
		CHECK(cx == -1 && cy == -1);
		CHECK(state.Requested(normal, normal, true, native) == native);
		CHECK(state.Requested(native, native, false, {}) == native);
		CHECK(state.Requested(native, native, true, {}) == normal);
		// Options can select an independent size and exit without Alt+Enter.
		state.fullscreen = true;
		const DisplayMode selected{1280, 720, true}, modified{800, 600, false};
		CHECK(state.Requested(normal, {1280, 720, false}, false, {}) == selected);
		state.fullscreen = false;
		CHECK(state.Requested(selected, modified, false, {}) == modified);
	}

	LRESULT CALLBACK GeometryWndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
	{
		return DefWindowProcW(window, message, wparam, lparam);
	}

	void TestDisplayFormats()
	{
		using cry::desktop::DisplayMode;
		using cry::desktop::MenuResolutions;
		struct RendererFixture
		{
			std::vector<SDispFormat> formats;
			int capacity = 0, written = 0, fillCalls = 0;
			int EnumDisplayFormats(SDispFormat* buffer)
			{
				if (!buffer)
					return capacity;
				++fillCalls;
				CHECK(static_cast<int>(formats.size()) <= capacity);
				std::copy(formats.begin(), formats.end(), buffer);
				return written;
			}
		};

		// The retail D3D9 renderer reported each of these sizes in two formats.
		const std::vector<DisplayMode> nativeSizes{
			{800,600}, {1024,768}, {1152,864}, {1280,600}, {1280,720}, {1280,768},
			{1280,800}, {1280,960}, {1280,1024}, {1360,768}, {1366,768}, {1400,1050},
			{1440,900}, {1600,900}, {1680,1050}, {1920,1080}
		};
		RendererFixture retail{{{640,480,8}, {640,480,10}}};
		for (const auto& mode : nativeSizes)
			for (const int bpp : {8, 10})
				retail.formats.push_back({mode.width, mode.height, bpp});
		retail.capacity = retail.written = static_cast<int>(retail.formats.size());
		CHECK(MenuResolutions(retail) == nativeSizes);

		RendererFixture interleaved{{
			{3440,1440,8}, {3840,2160,8}, {3440,1440,10}, {3840,1600,8},
			{3840,2160,10}, {640,480,8}, {1920,0,8}, {1920,16385,8}, {5120,1440,10}
		}};
		interleaved.capacity = interleaved.written = static_cast<int>(interleaved.formats.size());
		const std::vector<DisplayMode> expected{{3440,1440}, {3840,2160}, {3840,1600}, {5120,1440}};
		CHECK(MenuResolutions(interleaved) == expected);
		interleaved.written = 2;
		CHECK(MenuResolutions(interleaved) == std::vector<DisplayMode>(expected.begin(), expected.begin() + 2));
		for (int invalid : {0, -1, interleaved.capacity + 1})
		{
			interleaved.written = invalid;
			CHECK(MenuResolutions(interleaved).empty());
		}
		RendererFixture empty;
		CHECK(MenuResolutions(empty).empty() && empty.fillCalls == 0);
		empty.capacity = -1;
		CHECK(MenuResolutions(empty).empty() && empty.fillCalls == 0);

		int width = 0, height = 0;
		CHECK(cry::desktop::ParseSize("3840x2160", width, height));
		CHECK(!cry::desktop::ParseSize("3440x1440abc", width, height));
		CHECK(width == 3840 && height == 2160);
	}

	void TestWindowGeometry()
	{
		// All windows stay hidden. Use real non-client margins at the test machine's DPI.
		WNDCLASSW wc{};
		wc.hInstance = GetModuleHandleW(nullptr);
		wc.lpfnWndProc = GeometryWndProc;
		wc.lpszClassName = L"WarsSDKGeometry";
		CHECK(RegisterClassW(&wc));
		auto makeWindow = [&](DWORD style, HWND parent = nullptr) {
			return CreateWindowExW(WS_EX_CLIENTEDGE, wc.lpszClassName, L"", style,
				65, 72, 1280, 720, parent, nullptr, wc.hInstance, nullptr);
		};
		HWND window = makeWindow(WS_OVERLAPPEDWINDOW);
		cry::desktop::WindowGeometry geometry(wc.hInstance, wc.lpfnWndProc);
		CHECK(geometry.NativeMode(window).Valid());
		RECT outer{}, client{};
		CHECK(window && GetWindowRect(window, &outer) && GetClientRect(window, &client));
		const UINT flags = SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE;
		CHECK(SetWindowPos(window, nullptr, 0, 0, outer.right - outer.left + 1270 - client.right,
			outer.bottom - outer.top + 710 - client.bottom, flags));
		CHECK(GetClientRect(window, &client) && client.right == 1270 && client.bottom == 710);
		CHECK(geometry.Fit(window, {1280, 720, false}));
		CHECK(GetClientRect(window, &client) && client.right == 1280 && client.bottom == 720);
		CHECK(geometry.Fit(window, {1024, 768, false}));
		CHECK(GetClientRect(window, &client) && client.right == 1024 && client.bottom == 768);
		RECT normal{};
		CHECK(GetWindowRect(window, &normal) && normal.left == outer.left && normal.top == outer.top);
		const auto style = GetWindowLongW(window, GWL_STYLE);
		const auto edges = GetWindowLongW(window, GWL_EXSTYLE);
		geometry.Remember(window);
		MONITORINFO info{sizeof(info)};
		const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
		CHECK(GetMonitorInfoW(monitor, &info));
		for (int i = 0; i < 2; ++i)
		{
			CHECK(geometry.Fit(window, {1920, 1080, true}));
			CHECK(GetClientRect(window, &client));
			POINT start{}, end{client.right, client.bottom};
			CHECK(ClientToScreen(window, &start) && ClientToScreen(window, &end));
			CHECK(start.x == info.rcMonitor.left && start.y == info.rcMonitor.top);
			CHECK(end.x == info.rcMonitor.right && end.y == info.rcMonitor.bottom);
			CHECK(!IsWindowVisible(window));
			if (!i) CHECK(SetWindowPos(window, nullptr, 0, 0, 1030, 797, flags));
		}
		CHECK(geometry.Fit(window, {1024, 768, false}, monitor));
		CHECK(GetClientRect(window, &client) && client.right == 1024 && client.bottom == 768);
		CHECK(GetWindowRect(window, &outer));
		CHECK(outer.right - outer.left == normal.right - normal.left);
		CHECK(outer.bottom - outer.top == normal.bottom - normal.top);
		CHECK(abs((outer.left - info.rcWork.left) - (info.rcWork.right - outer.right)) <= 1);
		CHECK(abs((outer.top - info.rcWork.top) - (info.rcWork.bottom - outer.bottom)) <= 1);
		CHECK(geometry.Fit(window, {800, 600, false}));
		CHECK(GetWindowRect(window, &normal) && normal.left == outer.left && normal.top == outer.top);
		CHECK(GetWindowLongW(window, GWL_STYLE) == style && GetWindowLongW(window, GWL_EXSTYLE) == edges);
		CHECK(!geometry.Fit(window, {0, 720, false}));
		HWND child = makeWindow(WS_CHILD, window);
		HWND iconic = makeWindow(WS_OVERLAPPEDWINDOW | WS_MINIMIZE);
		HWND maximized = makeWindow(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE);
		HWND foreign = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 12, 19, nullptr, nullptr, wc.hInstance, nullptr);
		CHECK(child && iconic && maximized && foreign && IsIconic(iconic) && IsZoomed(maximized));
		for (auto other : {child, iconic, maximized, foreign})
		{
			CHECK(GetWindowRect(other, &outer));
			CHECK(!geometry.Fit(other, {1920, 1080, true}));
			CHECK(GetWindowRect(other, &normal) && EqualRect(&normal, &outer));
			CHECK(DestroyWindow(other));
		}
		CHECK(DestroyWindow(window) && UnregisterClassW(wc.lpszClassName, wc.hInstance));
	}

	void TestServerListOrder()
	{
		struct Row
		{
			std::string_view m_hostName;
			unsigned m_publicIP;
			int m_numPlayers, m_ping;
			std::string_view m_mapName{}, m_gameType{};
			bool m_private{}, m_favorite{}, m_official{}, m_anticheat{};
		};
		const Row rows[] = {
			{"Beta", 2, 128, 10000}, {"", 3, 0, 23}, {"Alpha", 7, 7, 23},
			{"Beta", 1, 128, 10000}, {"", 3, 0, 9999}, {"", 1, 128, -1}
		};
		auto check = [&](ESortColumn column, ESortType direction, std::vector<int> expected) {
			cry::lobby::ServerListOrder before{column, direction};
			std::vector<int> indices{0, 1, 2, 3, 4, 5};
			for (const auto& a : rows)
			{
				CHECK(!before(a, a));
				for (const auto& b : rows)
					CHECK(!before(a, b) || !before(b, a));
			}
			std::stable_sort(indices.begin(), indices.end(), [&](int i, int j) { return before(rows[i], rows[j]); });
			CHECK(indices == expected);
		};
		check(eSC_name, eST_ascending, {2, 0, 3, 5, 1, 4});
		check(eSC_name, eST_descending, {1, 4, 5, 0, 3, 2});
		check(eSC_ping, eST_ascending, {5, 1, 2, 4, 0, 3});
		check(eSC_ping, eST_descending, {0, 3, 4, 1, 2, 5});
		check(eSC_players, eST_ascending, {1, 4, 2, 0, 3, 5});
		check(eSC_players, eST_descending, {0, 3, 5, 2, 1, 4});
		for (auto column : {eSC_none, eSC_map, eSC_mode, eSC_private, eSC_favorite, eSC_official, eSC_anticheat})
			for (auto direction : {eST_ascending, eST_descending})
				check(column, direction, {0, 1, 2, 3, 4, 5});
	}

	void TestDesktopWindow()
	{
		using namespace cry::desktop;
		using namespace std::chrono_literals;
		int width{}, height{};
		CHECK(ParseSize("2560x1440", width, height) && width == 2560 && height == 1440);
		CHECK(ParseSize("1280X720", width, height) && width == 1280 && height == 720);
		for (auto invalid : {"", "0x768", "1280", "800x", "-1x640", "2560x1440;quit", "20000x900", "4294967296x720"})
			CHECK(!ParseSize(invalid, width, height) && width == 1280 && height == 720);
		CHECK(ToggleRequested(1u << 29) && !ToggleRequested(3u << 29) && !ToggleRequested(0));
		TextInput input;
		CHECK(input.Read('a') == 'a' && input.Read(' ') == 32 && input.Read(0xe9) == 0xe9);
		CHECK(!input.Read(8) && !input.Read(9) && !input.Read(13) && !input.Read(27));
		CHECK(!input.Read(0xd83d) && input.Read(0xde80) == 0x1f680);
		CHECK(!input.Read(0xdc00) && !input.Read(0xd800) && input.Read('x') == 'x');
		struct TextListener
		{
			bool active = true;
			unsigned characters = 0;
			bool IsActive() const { return active; }
			void OnInputEventUI(const SInputEvent& e)
			{
				CHECK(e.state == eIS_UI && e.keyId == eKI_Unknown && e.timestamp == 'W');
				++characters;
			}
		} menu, chat;
		struct Keyboard
		{
			TextListener* exclusive = nullptr;
			unsigned queued = 0;
			TextListener* GetExclusiveListener() { return exclusive; }
			void PostInputEvent(const SInputEvent&) { ++queued; }
		} keyboard;
		SInputEvent text;
		text.state = eIS_UI;
		text.timestamp = input.Read('W');
		DispatchText(keyboard, &menu, text);
		CHECK(menu.characters == 1 && !keyboard.queued);
		keyboard.exclusive = &chat;
		DispatchText(keyboard, &menu, text);
		CHECK(chat.characters == 1 && menu.characters == 1 && !keyboard.queued);
		keyboard.exclusive = nullptr;
		menu.active = false;
		DispatchText(keyboard, &menu, text);
		CHECK(chat.characters == 1 && menu.characters == 1 && keyboard.queued == 1);
		MenuClock clock;
		const auto now = MenuClock::Clock::time_point{};
		CHECK(clock.Sample(now) == 0 && clock.Sample(now + 10ms) > 0);
		clock.Focus(false);
		CHECK(clock.Sample(now + 30s) == 0);
		clock.Focus(true);
		CHECK(clock.Sample(now + 90s) == 0);
		CHECK(clock.Sample(now + 90s + 120ms) <= 0.05f);
		CHECK(clock.Sample(now + 3min) == 0 && clock.Sample(now + 3min + 16ms) > 0);
	}

	void TestLauncher()
	{
		using namespace cry::launcher;
		Options client;
		char command[2048]{};
		CHECK(client.Build(command, "-windowed", true));
		CHECK(std::string_view(command) == "Crysis.exe -dx9 -windowed");
		CHECK(client.Build(command, "-mod \"Example SSM\" +r_Width 1024"));
		CHECK(std::string_view(command) == "WarsLauncher.exe -dx9 -mod \"Example SSM\" +r_Width 1024");
		client.Read(L"-dX10");
		client.Read(L"-NOCRASHDIALOG");
		client.Read(L"-StartupCheck");
		CHECK(client.quiet && client.check && !client.dedicated);
		CHECK(client.Build(command, "-dX10"));
		CHECK(std::string_view(command) == "WarsLauncher.exe -dX10");
		client.Read(L"-dx9");
		CHECK(!client.Build(command, "-dx9 -dX10"));

		Options server;
		server.Read(L"-dedicated");
		CHECK(server.dedicated && !server.check);
		CHECK(server.Build(command, "-dedicated +exec server.cfg"));
		CHECK(std::string_view(command) == "WarsLauncher.exe -dedicated +exec server.cfg");
		const std::string longest(sizeof(command) - sizeof("WarsLauncher.exe "), 'a');
		CHECK(server.Build(command, longest));
		CHECK(std::strlen(command) == sizeof(command) - 1);
		CHECK(!server.Build(command, longest + 'a'));
		CHECK(!server.Build(command, std::string_view("abc\0def", 7)));
		char tiny[8]{};
		CHECK(!server.Build(tiny, ""));
	}

	void TestCoreStartup()
	{
		using namespace cry::startup;
		for (const char* level : {"Mesa", "multiplayer/ps/Island", "Multiplayer\\IA\\test_map-1.2"})
			CHECK(IsLevelName(level));
		for (const char* invalid : {"", ".", "..", "A/../B", "/root", "c:/x", "map;quit", "map\nquit", "map arg", "empty//folder", "end/"})
			CHECK(!IsLevelName(invalid));
		CHECK(!IsLevelName(std::string(241, 'x')));

		const char* expected[] = {"FGCDUgf", "Ff", "Ff", "FGgf", "FGCgf", "FGCDgf"};
		for (int fail = 0; fail < 6; ++fail)
		{
			Session<StartupFramework, StartupGame> session;
			StartupFramework framework{fail, {}};
			StartupGame game;
			auto create = [&](StartupFramework* owner) { return owner->fail == 2 ? nullptr : &game; };
			auto slot = session.Slot();
			int marker = 123;
			CHECK(!*slot && !session.Update(true, 42));
			CHECK(!session.Init(nullptr, marker, create));
			CHECK(session.Init(&framework, marker, create) == (fail == 0));
			CHECK(!session.Init(&framework, marker, create));
			CHECK(*slot == (fail == 1 || fail == 2 ? nullptr : &game));
			CHECK(session.Update(true, 42) == (fail == 0));
			session.Shutdown();
			session.Shutdown();
			CHECK(!*slot && !session.Update(true, 42));
			CHECK(framework.order == expected[fail]);
		}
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

void TestBaseProtection();
void TestStockBaseLayouts();
void TestNodeAllocator();
void TestMapDownloads(int argc, char** argv);

int main(int argc, char** argv)
{
	TestBaseProtection();
	if (argc == 2 && std::string_view(argv[1]) == "--ps-layout")
	{
		TestStockBaseLayouts();
		return EXIT_SUCCESS;
	}
	try { TestMapDownloads(argc, argv); }
	catch (const std::exception&) { return EXIT_FAILURE; }
	TestNodeAllocator();
	TestArrays();
	TestKeys();
	TestByteOrder();
	TestEventData();
	TestLauncher();
	TestDesktopWindow();
	TestBorderlessWindow();
	TestDisplayFormats();
	TestServerListOrder();
	TestWindowGeometry();
	TestLoadingAnimation();
	TestMapDescription();
	TestSpawnProtection();
	TestCoreStartup();
	TestServerSlots();
	TestServerMod();
	TestMaps();
	std::puts("SDK checks passed.");
}
