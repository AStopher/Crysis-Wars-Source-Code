#pragma once

#include <cstring>
#include <string>
#include <string_view>

namespace cry::maps
{
	// Local-only contexts can run multiplayer rules on a dedicated host while
	// the engine keeps its network multiplayer flag clear.
	constexpr bool CanRunServerSetup(bool server, bool multiplayer, bool dedicated)
	{
		return server && (multiplayer || dedicated);
	}

	// A multiplayer map has no reason to change an engine crash-test control.
	inline bool AllowsChange(bool multiplayer, const char* name)
	{
		return !multiplayer || !name || _stricmp(name, "sys_crashtest") != 0;
	}

	// Level names are lookup keys. Do not open a path supplied by a script.
	inline std::string LevelKey(const char* name)
	{
		if (!name || !*name)
			return {};
		std::string key(name);
		for (char& ch : key)
		{
			if (ch == '\\')
				ch = '/';
			else if (ch >= 'A' && ch <= 'Z')
				ch = static_cast<char>(ch + 'a' - 'A');
			else if (ch == ':' || static_cast<unsigned char>(ch) < 32)
				return {};
		}
		if (key.starts_with("game/levels/"))
			key.erase(0, 12);
		else if (key.starts_with("levels/"))
			key.erase(0, 7);
		if (key.ends_with('/'))
			key.pop_back();

		std::string_view remaining(key);
		for (;;)
		{
			const auto split = remaining.find('/');
			const auto component = remaining.substr(0, split);
			if (component.empty() || component == "." || component == "..")
				return {};
			if (split == std::string_view::npos)
				return key;
			remaining.remove_prefix(split + 1);
		}
	}

	template<class Levels>
	std::string ByIndex(Levels* levels, int index)
	{
		// The Lua API is one-based. The engine catalogue is zero-based.
		if (!levels || index < 1 || index > levels->GetLevelCount())
			return {};
		auto* info = levels->GetLevelInfo(index - 1);
		return info ? LevelKey(info->GetName()) : std::string{};
	}

	template<class Levels>
	bool Supports(Levels* levels, const char* name, const char* mode)
	{
		const auto key = LevelKey(name);
		if (!levels || key.empty() || !mode || !*mode)
			return false;

		// Use the engine's declared rules. A folder name alone cannot prove support.
		auto* info = levels->GetLevelInfo(key.c_str());
		if (info && LevelKey(info->GetName()) == key)
			return info->SupportsGameType(mode);

		// A catalogue may preserve the case and separators of the Sandbox export.
		const int count = levels->GetLevelCount();
		for (int i = 0; i < count; ++i)
		{
			info = levels->GetLevelInfo(i);
			if (info && LevelKey(info->GetName()) == key)
				return info->SupportsGameType(mode);
		}
		return false;
	}
}
