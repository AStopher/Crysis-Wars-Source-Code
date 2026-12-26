#pragma once

#include <IConsole.h>
#include <cstdio>

namespace cry::slots
{
	inline void EnforceMinimum(ICVar* variable)
	{
		// Set can call this function again. Stop as soon as the value is valid.
		if (variable->GetIVal() < 2)
			variable->Set(2);
	}

	inline ICVar* Install(ICVar* variable)
	{
		if (variable)
		{
			variable->SetOnChangeCallback(EnforceMinimum);
			EnforceMinimum(variable);
		}
		return variable;
	}

	inline void Detach(ICVar*& installed, ICVar* current)
	{
		// The engine owns this CVar and can replace it before module shutdown.
		if (installed && current == installed)
			installed->SetOnChangeCallback(nullptr);
		installed = nullptr;
	}

	constexpr bool HasRoom(int players, int capacity)
	{
		return players >= 0 && players < capacity;
	}

	inline void FormatCounts(char (&buffer)[32], int players, int capacity)
	{
		// Retain the two-column alignment for small counts without truncating larger ones.
		std::snprintf(buffer, sizeof(buffer), "%2d / %-2d", players, capacity);
	}
}
