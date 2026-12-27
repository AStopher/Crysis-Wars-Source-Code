#pragma once

struct IConsole;
struct IScriptSystem;
struct IScriptTable;

namespace cry::maps
{
	bool HasSetupContext();
	void RegisterGuard(IConsole& console);
	void UnregisterGuard(IConsole& console);
	void InstallSetup(IScriptSystem& scripts);
	void StartSetup(IScriptSystem& scripts, IScriptTable* rules);
	void ResetSetup(IScriptSystem& scripts, IScriptTable* rules);
}
