#pragma once

#include <cstring>
#include <string_view>

namespace cry::launcher
{
	enum class Renderer { Default, Dx9, Dx10 };

	struct Options
	{
		Renderer renderer = Renderer::Default;
		bool dedicated = false;
		bool quiet = false;
		bool check = false;
		bool conflicting = false;

		void Read(std::wstring_view arg)
		{
			auto is = [arg](std::wstring_view flag) {
				if (arg.size() != flag.size())
					return false;
				for (size_t i = 0; i < flag.size(); ++i)
				{
					auto c = arg[i];
					if (c >= L'A' && c <= L'Z')
						c += L'a' - L'A';
					if (c != flag[i])
						return false;
				}
				return true;
			};
			if (is(L"-dedicated"))
				dedicated = true;
			else if (is(L"-nocrashdialog"))
				quiet = true;
			else if (is(L"-startupcheck"))
				check = true;
			else if (is(L"-dx9") || is(L"-dx10"))
			{
				const Renderer requested = is(L"-dx9") ? Renderer::Dx9 : Renderer::Dx10;
				conflicting |= renderer != Renderer::Default && renderer != requested;
				renderer = requested;
			}
		}

		// Keep the original quoting and argument order, including mod and console commands.
		template<size_t N>
		bool Build(char (&destination)[N], std::string_view arguments, bool retailName = false) const
		{
			using namespace std::literals;
			const bool dx9 = !dedicated && renderer == Renderer::Default;
			const auto prefix = retailName
				? (dx9 ? "Crysis.exe -dx9 "sv : "Crysis.exe "sv)
				: (dx9 ? "WarsLauncher.exe -dx9 "sv : "WarsLauncher.exe "sv);
			if (conflicting || prefix.size() >= N || arguments.size() >= N - prefix.size() ||
				arguments.find('\0') != arguments.npos)
				return false;
			std::memcpy(destination, prefix.data(), prefix.size());
			if (!arguments.empty())
				std::memcpy(destination + prefix.size(), arguments.data(), arguments.size());
			destination[prefix.size() + arguments.size()] = '\0';
			return true;
		}
	};
}
