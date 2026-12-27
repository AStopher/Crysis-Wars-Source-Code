#include "StdAfx.h"
#include "ServerMapSupport.h"
#include "resource.h"
#include <IScriptSystem.h>
#include <ScriptHelpers.h>
#include <ServerMaps.h>
#include <Windows.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace cry::maps
{
	namespace
	{
		// The game has one active module. Register only for its lifetime.
		struct MultiplayerConsoleGuard final : IConsoleVarSink
		{
			bool OnBeforeVarChange(ICVar* variable, const char*) override
			{
				const bool active = gEnv && (gEnv->bMultiplayer || (gEnv->pSystem && gEnv->pSystem->IsDedicated()));
				return AllowsChange(active, variable ? variable->GetName() : nullptr);
			}
			void OnAfterVarChange(ICVar*) override {}
		};

		MultiplayerConsoleGuard guard;

		void Dispatch(IScriptSystem& scripts, IScriptTable* rules, const char* method)
		{
			SmartScriptTable setup;
			if (rules && scripts.GetGlobalValue("LevelSetup", setup) &&
			    setup.GetPtr() && setup->HaveValue(method))
				Script::CallMethod(setup.GetPtr(), method, rules);
		}
	}

	bool HasSetupContext()
	{
		return gEnv && CanRunServerSetup(gEnv->bServer, gEnv->bMultiplayer,
			gEnv->pSystem && gEnv->pSystem->IsDedicated());
	}

	void RegisterGuard(IConsole& console)
	{
		console.AddConsoleVarSink(&guard);
	}

	void UnregisterGuard(IConsole& console)
	{
		console.RemoveConsoleVarSink(&guard);
	}

	void InstallSetup(IScriptSystem& scripts)
	{
		// An SSM that already owns this global keeps its own implementation.
		ScriptAnyValue existing;
		if (scripts.GetGlobalAny("LevelSetup", existing) && existing.type != ANY_TNIL && existing.type != ANY_ANY)
			return;

		// Take the bootstrap from the built DLL, never from a map search path.
		const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
		HRSRC resource = FindResource(module, MAKEINTRESOURCE(IDR_SERVER_LEVEL_SETUP), RT_RCDATA);
		HGLOBAL loaded = resource ? LoadResource(module, resource) : nullptr;
		const auto* source = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
		if (!source || !scripts.ExecuteBuffer(source, SizeofResource(module, resource), "SDK LevelSetup"))
			GameWarning("Could not initialize the optional server level setup API");
	}

	void StartSetup(IScriptSystem& scripts, IScriptTable* rules)
	{
		Dispatch(scripts, rules, "SDKStart");
	}

	void ResetSetup(IScriptSystem& scripts, IScriptTable* rules)
	{
		Dispatch(scripts, rules, "SDKReset");
	}
}
