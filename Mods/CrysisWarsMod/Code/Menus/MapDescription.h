#pragma once

#include <regex>
#include <string_view>

namespace cry::loading
{
	// Strip only the labeled capacity field. The same localized string also holds
	// the location and briefing, sometimes immediately after the closing parenthesis.
	template<class String>
	bool RemoveMapCapacity(String& description)
	{
		using namespace std::literals;
		static const std::wregex field(
			L"(?:(?:War zone size|Battlefield size|"
			L"Velikost válečné zóny|Velikost bojiště|Taille du champ de bataille|Größe des Kriegsgebietes|"
			L"A háborús zóna mérete|A harctér mérete|Zona di guerra|Campo di battaglia|Dimensioni teatro di guerra|"
			L"Wielkość strefy walki|Wielkość pola bitwy|Wielkość strefy|(?:Размер карты: )?Размер карты|"
			L"Tamaño de zona de guerra|Tamaño del campo de batalla)[ \t\u00a0]*:|Harci zóna mérete:?)"
			L"[^():;.!?\r\n\\\\|]{1,40}\\([ \t\u00a0]*(?:(?:de|da|od|от)[ \t\u00a0]+)?[0-9]{1,5}[ \t\u00a0]*"
			L"(?:to|až|à|bis|a|do|до|-|\u2013)[ \t\u00a0]*[0-9]{1,5}[ \t\u00a0]+"
			L"(?:soldiers|players|vojáků|soldats|Soldaten|katona|soldati|żołnierzy|игроков|soldados)\\)\\.?",
			std::regex_constants::icase | std::regex_constants::optimize);

		const std::wstring_view text(description.c_str(), description.size());
		std::wcmatch match;
		if (!std::regex_search(text.data(), text.data() + text.size(), match, field))
			return false;

		auto first = static_cast<size_t>(match.position());
		auto last = first + static_cast<size_t>(match.length());
		constexpr auto space = L" \t\u00a0"sv;
		while (first && space.find(text[first - 1]) != space.npos)
			--first;
		const auto before = text.substr(0, first);
		const auto breaks = {L"\r\n"sv, L"\n"sv, L"\r"sv, L"\\n"sv, L"|n"sv};
		std::wstring_view precedingBreak;
		for (auto lineBreak : breaks)
			if (before.ends_with(lineBreak)) { precedingBreak = lineBreak; break; }

		const bool ownLine = before.empty() || !precedingBreak.empty();
		// The Hungarian Outpost entry omits its period between location and size.
		if (!ownLine && before.back() != L'.' && !before.starts_with(L"Hely:"))
			return false;
		auto next = last;
		while (next < text.size() && space.find(text[next]) != space.npos)
			++next;
		const auto after = text.substr(next);
		if (ownLine || after.empty())
			last = next;
		for (auto lineBreak : breaks)
			if (after.starts_with(lineBreak)) { last = next + (ownLine ? lineBreak.size() : 0); break; }
		if (after.empty())
			first -= precedingBreak.size();
		description.erase(first, last - first);
		return true;
	}
}
