#pragma once

#include "DesktopWindow.h"
#include <cstring>
#include <optional>

namespace cry::desktop
{
	// The retail DX10 renderer can crash while changing exclusive modes.
	// Keep the device windowed. The SDK owns the logical fullscreen checkbox.
	struct Dx10Window
	{
		bool enabled = false;
		bool fullscreen = false;
		std::optional<bool> initial;
		DisplayMode windowed{};

		bool Handles(const char* name) const
		{
			return enabled && !_stricmp(name, "r_Fullscreen");
		}

		const char* Value() const { return fullscreen ? "1" : "0"; }

		void Load(bool saved)
		{
			fullscreen = initial.value_or(saved);
			initial.reset();
		}

		// Preserve the caller's quoting, including mod names containing spaces.
		// Force windowed device creation before the framework reads game.cfg.
		template<size_t N>
		bool Prepare(char (&line)[N])
		{
			const size_t size = strnlen(line, N);
			if (size >= N) return false;
			auto scan = [&line, size](auto visit)
			{
				std::string_view args(line, size);
				while (!args.empty())
				{
					const auto begin = args.find_first_not_of(" \t");
					if (begin == args.npos) break;
					args.remove_prefix(begin);
					const bool quoted = args.front() == '"';
					if (quoted) args.remove_prefix(1);
					const auto end = quoted ? args.find('"') : args.find_first_of(" \t");
					visit(args.substr(0, end));
					if (end == args.npos) break;
					args.remove_prefix(end + 1);
				}
			};
			auto equal = [](std::string_view arg, std::string_view flag) {
				return arg.size() == flag.size() && !_strnicmp(arg.data(), flag.data(), flag.size());
			};
			bool dx10 = false, windowFlag = false, expectFull = false;
			scan([&](std::string_view arg) {
				if (equal(arg, "-dx10")) dx10 = true;
				if (equal(arg, "-windowed")) windowFlag = true;
			});
			if (!dx10) return true;
			const std::string_view suffix = windowFlag ? " +r_Fullscreen 0" : " -windowed +r_Fullscreen 0";
			if (suffix.size() >= N - size) return false;
			scan([&](std::string_view arg) {
				constexpr std::string_view flag = "+r_Fullscreen";
				const auto split = arg.find_first_of("= \t");
				const bool combined = split != arg.npos && equal(arg.substr(0, split), flag);
				if (expectFull || combined)
				{
					auto value = combined ? arg.substr(split + 1) : arg;
					const auto pos = value.find_first_not_of(" \t\"");
					if (pos != value.npos && (value[pos] == '0' || value[pos] == '1'))
					{
						initial = value[pos] == '1';
						line[value.data() + pos - line] = '0';
					}
				}
				expectFull = equal(arg, flag);
			});
			if (windowFlag && !initial) initial = false;
			std::memcpy(line + size, suffix.data(), suffix.size() + 1);
			return true;
		}

		DisplayMode Requested(DisplayMode current, DisplayMode request, bool toggle, DisplayMode native)
		{
			if (toggle) fullscreen = !fullscreen;
			if (fullscreen && !current.fullscreen)
			{
				windowed = current;
				if (toggle && native.Valid()) request = native;
			}
			if (!fullscreen && current.fullscreen && windowed.Valid() &&
				request.width == current.width && request.height == current.height)
				request = windowed;
			request.fullscreen = fullscreen;
			return request;
		}
	};

	inline Dx10Window dx10Window;
}
