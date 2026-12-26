#include "StdAfx.h"

#include "CoreStartup.h"
#include <IGameFramework.h>
#include <IGameStartup.h>
#include <cwchar>
#include <cstdio>
#include <iterator>
#include <Windows.h>

extern "C" IGame* CreateGame(IGameFramework* framework);

namespace
{
	HMODULE OpenFramework()
	{
		// Use the launcher directory even if the current directory is the game root.
		wchar_t path[MAX_PATH]{};
		const DWORD size = GetModuleFileNameW(nullptr, path, MAX_PATH);
		if (!size || size >= MAX_PATH)
			return nullptr;
		wchar_t* separator = std::wcsrchr(path, L'\\');
		if (!separator || (separator - path) + std::size(L"\\CryAction.dll") > std::size(path))
			return nullptr;
		wcscpy_s(separator, std::size(path) - (separator - path), L"\\CryAction.dll");
		return LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
	}

	class CoreStartup final : public IGameStartup
	{
	public:
		IGameRef Init(SSystemInitParams& params) override
		{
			if (m_action)
				return {};
			m_action = OpenFramework();
			if (!m_action)
				return {};
			auto create = reinterpret_cast<IGameFramework::TEntryFunction>(
				GetProcAddress(m_action, "CreateGameFramework"));
			if (!create || !m_session.Init(create(), params, CreateGame))
				return {};

			params.pSystem = gEnv->pSystem;
			CryLogAlways("C++20 GameDll initialized in base game mode.");
			gEnv->pSystem->ExecuteCommandLine();
			return IGameRef(m_session.Slot());
		}

		void Shutdown() override
		{
			m_session.Shutdown();
			if (auto module = std::exchange(m_action, nullptr))
				FreeLibrary(module);
		}

		int Update(bool focus, unsigned int flags) override
		{
			return m_session.Update(focus, flags);
		}

		bool GetRestartLevel(char** name) override
		{
			if (name)
				*name = nullptr;
			return false;
		}

		const char* GetPatch() const override { return nullptr; }

		bool GetRestartMod(char* name, int capacity) override
		{
			if (name && capacity > 0)
				name[0] = '\0';
			return false;
		}

		int Run(const char* level) override
		{
			if (!*m_session.Slot())
				return 1;
			if (level && *level)
			{
				if (!cry::startup::IsLevelName(level))
					return 1;
				char command[256]{};
				std::snprintf(command, sizeof(command), "map %s", level);
				gEnv->pConsole->ExecuteString(command);
			}

			const bool dedicated = gEnv->pSystem->IsDedicated();
			while (!gEnv->pSystem->IsQuitting())
			{
				MSG message;
				while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
				{
					if (message.message == WM_QUIT)
					{
						// Use the same shutdown path as the game menu.
						if (!gEnv->pSystem->IsQuitting())
							gEnv->pSystem->Quit();
						return 0;
					}
					TranslateMessage(&message);
					DispatchMessageW(&message);
				}
				if (!Update(dedicated || GetFocus() != nullptr, 0))
					break;
			}
			return 0;
		}

	private:
		HMODULE m_action = nullptr;
		cry::startup::Session<IGameFramework, IGame> m_session;
	};
}

extern "C" GAME_API IGameStartup* CreateGameStartup()
{
	static CoreStartup startup;
	return &startup;
}
