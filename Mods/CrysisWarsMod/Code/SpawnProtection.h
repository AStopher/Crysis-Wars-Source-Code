#pragma once

#include <string_view>

namespace cry::spawn
{
	// Used only by the successful respawn path. Other invulnerability grants
	// (including indefinite grants from an SSM) retain their caller's timeout.
	constexpr int ProtectionSeconds(std::string_view rules, int configured, bool bunker)
	{
		if (configured <= 0)
			return 0;
		if (rules == "InstantAction" || rules == "TeamInstantAction")
			return 2;
		if (rules == "PowerStruggle" && bunker)
			return 1;
		return configured;
	}
}
